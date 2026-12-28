#include "media/MediaInspector.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QtEndian>
#include <algorithm>

namespace gladmediagen::media {

namespace {

constexpr int kImageAllocationLimitMb = 128;

struct DetectedFormat {
    domain::AssetKind kind;
    QString mime;
    QString extension;
};

bool hasPrefix(const QByteArray &data, const char *sig, int len)
{
    return data.size() >= len && memcmp(data.constData(), sig, static_cast<size_t>(len)) == 0;
}

std::optional<qint64> parseWavDurationMs(const QByteArray &data)
{
    if (data.size() < 44)
        return std::nullopt;
    if (!hasPrefix(data, "RIFF", 4) || data.mid(8, 4) != QByteArrayLiteral("WAVE"))
        return std::nullopt;

    quint32 byteRate = 0;
    quint32 dataSize = 0;
    int offset = 12;
    while (offset + 8 <= data.size()) {
        const QByteArray chunkId = data.mid(offset, 4);
        const quint32 chunkSize = qFromLittleEndian<quint32>(
            reinterpret_cast<const uchar *>(data.constData() + offset + 4));
        const int payloadStart = offset + 8;

        if (chunkId == QByteArrayLiteral("fmt ") && chunkSize >= 16 && payloadStart + 16 <= data.size()) {
            byteRate = qFromLittleEndian<quint32>(
                reinterpret_cast<const uchar *>(data.constData() + payloadStart + 8));
        } else if (chunkId == QByteArrayLiteral("data")) {
            dataSize = chunkSize;
            break;
        }

        const qint64 step = 8LL + chunkSize + (chunkSize & 1U);
        if (step <= 0 || offset + step > data.size())
            break;
        offset += static_cast<int>(step);
    }

    if (byteRate == 0)
        return std::nullopt;
    return static_cast<qint64>((static_cast<double>(dataSize) * 1000.0) / static_cast<double>(byteRate) + 0.5);
}

std::optional<DetectedFormat> detectFormatByMagic(const QByteArray &header)
{
    // --- Images ---
    static const char kPngSig[] = "\x89PNG\r\n\x1a\n";
    if (hasPrefix(header, kPngSig, 8))
        return DetectedFormat{domain::AssetKind::Image, QStringLiteral("image/png"), QStringLiteral("png")};

    static const char kJpegSig[] = "\xFF\xD8\xFF";
    if (hasPrefix(header, kJpegSig, 3))
        return DetectedFormat{domain::AssetKind::Image, QStringLiteral("image/jpeg"), QStringLiteral("jpg")};

    if (header.size() >= 12 && hasPrefix(header, "RIFF", 4) && header.mid(8, 4) == QByteArrayLiteral("WEBP"))
        return DetectedFormat{domain::AssetKind::Image, QStringLiteral("image/webp"), QStringLiteral("webp")};

    if (hasPrefix(header, "GIF87a", 6) || hasPrefix(header, "GIF89a", 6))
        return DetectedFormat{domain::AssetKind::Image, QStringLiteral("image/gif"), QStringLiteral("gif")};

    if (header.size() >= 2 && header[0] == 'B' && header[1] == 'M')
        return DetectedFormat{domain::AssetKind::Image, QStringLiteral("image/bmp"), QStringLiteral("bmp")};

    // --- Audio ---
    if (header.size() >= 12 && hasPrefix(header, "RIFF", 4) && header.mid(8, 4) == QByteArrayLiteral("WAVE"))
        return DetectedFormat{domain::AssetKind::Audio, QStringLiteral("audio/wav"), QStringLiteral("wav")};

    if (hasPrefix(header, "ID3", 3)
        || (header.size() >= 2 && static_cast<uchar>(header[0]) == 0xFF
            && (static_cast<uchar>(header[1]) & 0xE0) == 0xE0)) {
        return DetectedFormat{domain::AssetKind::Audio, QStringLiteral("audio/mpeg"), QStringLiteral("mp3")};
    }

    if (hasPrefix(header, "OggS", 4))
        return DetectedFormat{domain::AssetKind::Audio, QStringLiteral("audio/ogg"), QStringLiteral("ogg")};

    if (hasPrefix(header, "fLaC", 4))
        return DetectedFormat{domain::AssetKind::Audio, QStringLiteral("audio/flac"), QStringLiteral("flac")};

    // --- ISO BMFF containers (M4A vs MP4/MOV) ---
    if (header.size() >= 12 && header.mid(4, 4) == QByteArrayLiteral("ftyp")) {
        const QByteArray brand = header.mid(8, 4);
        if (brand == QByteArrayLiteral("M4A ") || brand == QByteArrayLiteral("M4B "))
            return DetectedFormat{domain::AssetKind::Audio, QStringLiteral("audio/mp4"), QStringLiteral("m4a")};
        if (brand == QByteArrayLiteral("qt  "))
            return DetectedFormat{domain::AssetKind::Video, QStringLiteral("video/quicktime"), QStringLiteral("mov")};
        if (brand == QByteArrayLiteral("isom") || brand == QByteArrayLiteral("iso2")
            || brand == QByteArrayLiteral("mp41") || brand == QByteArrayLiteral("mp42")
            || brand == QByteArrayLiteral("avc1") || brand == QByteArrayLiteral("M4V ")) {
            return DetectedFormat{domain::AssetKind::Video, QStringLiteral("video/mp4"), QStringLiteral("mp4")};
        }
    }

    // --- Other Video ---
    static const char kEbmlSig[] = "\x1A\x45\xDF\xA3";
    if (hasPrefix(header, kEbmlSig, 4))
        return DetectedFormat{domain::AssetKind::Video, QStringLiteral("video/webm"), QStringLiteral("webm")};

    if (header.size() >= 12 && hasPrefix(header, "RIFF", 4) && header.mid(8, 4) == QByteArrayLiteral("AVI "))
        return DetectedFormat{domain::AssetKind::Video, QStringLiteral("video/x-msvideo"), QStringLiteral("avi")};

    return std::nullopt;
}

domain::Result<QSize> verifyImageDecodable(QIODevice &device)
{
    QImageReader::setAllocationLimit(kImageAllocationLimitMb);
    QImageReader reader(&device);
    if (!reader.canRead()) {
        return domain::Result<QSize>::failure(domain::Error{
            domain::ErrorCode::InvalidMedia,
            std::nullopt,
            QStringLiteral("Image file is corrupted or unreadable"),
            domain::RetryKind::Never,
        });
    }
    const QImage img = reader.read();
    if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
        return domain::Result<QSize>::failure(domain::Error{
            domain::ErrorCode::InvalidMedia,
            std::nullopt,
            QStringLiteral("Failed to decode image contents"),
            domain::RetryKind::Never,
        });
    }
    return domain::Result<QSize>::success(img.size());
}

}  // namespace

QString sanitizeOriginalFileName(const QString &rawName, int maxLength)
{
    QString base = QFileInfo(rawName).fileName();
    QString clean;
    clean.reserve(base.size());
    for (const QChar ch : base) {
        if (ch.unicode() < 32 || ch == QLatin1Char('/') || ch == QLatin1Char('\\')
            || ch == QLatin1Char(':') || ch == QLatin1Char('*') || ch == QLatin1Char('?')
            || ch == QLatin1Char('"') || ch == QLatin1Char('<') || ch == QLatin1Char('>')
            || ch == QLatin1Char('|')) {
            clean.append(QLatin1Char('_'));
        } else {
            clean.append(ch);
        }
    }
    clean = clean.trimmed();
    if (clean.isEmpty() || clean == QLatin1String(".") || clean == QLatin1String(".."))
        clean = QStringLiteral("attachment");
    if (maxLength > 0 && clean.size() > maxLength)
        clean.truncate(maxLength);
    return clean;
}

domain::Result<InspectedMedia> inspectBytes(const QByteArray &data, qint64 maxBytes)
{
    if (data.isEmpty()) {
        return domain::Result<InspectedMedia>::failure(domain::Error{
            domain::ErrorCode::InvalidMedia,
            std::nullopt,
            QStringLiteral("Media file is empty"),
            domain::RetryKind::Never,
        });
    }
    if (maxBytes > 0 && data.size() > maxBytes) {
        return domain::Result<InspectedMedia>::failure(domain::Error{
            domain::ErrorCode::InvalidMedia,
            std::nullopt,
            QStringLiteral("Media file exceeds maximum allowed size"),
            domain::RetryKind::Never,
        });
    }

    const auto detected = detectFormatByMagic(data);
    if (!detected.has_value()) {
        return domain::Result<InspectedMedia>::failure(domain::Error{
            domain::ErrorCode::InvalidMedia,
            std::nullopt,
            QStringLiteral("Unsupported or unrecognized media file signature"),
            domain::RetryKind::Never,
        });
    }

    InspectedMedia info;
    info.kind = detected->kind;
    info.mime = detected->mime;
    info.extension = detected->extension;
    info.bytes = data.size();

    if (info.kind == domain::AssetKind::Image) {
        QByteArray copy = data;
        QBuffer buf(&copy);
        if (!buf.open(QIODevice::ReadOnly)) {
            return domain::Result<InspectedMedia>::failure(domain::Error{
                domain::ErrorCode::InvalidMedia,
                std::nullopt,
                QStringLiteral("Unable to inspect image buffer"),
                domain::RetryKind::Never,
            });
        }
        const auto dimRes = verifyImageDecodable(buf);
        if (!dimRes.ok())
            return domain::Result<InspectedMedia>::failure(dimRes.error());
        info.dimensions = dimRes.value();
    } else if (info.kind == domain::AssetKind::Audio && info.extension == QLatin1String("wav")) {
        info.durationMs = parseWavDurationMs(data);
    }

    return domain::Result<InspectedMedia>::success(info);
}

domain::Result<InspectedMedia> inspectFile(const QString &filePath, qint64 maxBytes)
{
    const QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile()) {
        return domain::Result<InspectedMedia>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            std::nullopt,
            QStringLiteral("Source media file does not exist"),
            domain::RetryKind::Never,
        });
    }
    if (fi.size() <= 0) {
        return domain::Result<InspectedMedia>::failure(domain::Error{
            domain::ErrorCode::InvalidMedia,
            std::nullopt,
            QStringLiteral("Source media file is empty"),
            domain::RetryKind::Never,
        });
    }
    if (maxBytes > 0 && fi.size() > maxBytes) {
        return domain::Result<InspectedMedia>::failure(domain::Error{
            domain::ErrorCode::InvalidMedia,
            std::nullopt,
            QStringLiteral("Source media file exceeds maximum allowed size"),
            domain::RetryKind::Never,
        });
    }

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return domain::Result<InspectedMedia>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Unable to read source media file"),
            domain::RetryKind::Never,
        });
    }

    const QByteArray header = file.read(64);
    const auto detected = detectFormatByMagic(header);
    if (!detected.has_value()) {
        return domain::Result<InspectedMedia>::failure(domain::Error{
            domain::ErrorCode::InvalidMedia,
            std::nullopt,
            QStringLiteral("Unsupported or unrecognized media file signature"),
            domain::RetryKind::Never,
        });
    }

    InspectedMedia info;
    info.kind = detected->kind;
    info.mime = detected->mime;
    info.extension = detected->extension;
    info.bytes = fi.size();

    if (info.kind == domain::AssetKind::Image) {
        file.seek(0);
        const auto dimRes = verifyImageDecodable(file);
        if (!dimRes.ok())
            return domain::Result<InspectedMedia>::failure(dimRes.error());
        info.dimensions = dimRes.value();
    } else if (info.kind == domain::AssetKind::Audio && info.extension == QLatin1String("wav")) {
        file.seek(0);
        const QByteArray wavHeader = file.read(std::min<qint64>(fi.size(), 65536));
        info.durationMs = parseWavDurationMs(wavHeader);
    }

    return domain::Result<InspectedMedia>::success(info);
}

}  // namespace gladmediagen::media
