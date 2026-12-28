#include "media/AtomicMediaFile.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStorageInfo>

namespace gladmediagen::media {

namespace {

constexpr qint64 kCopyChunkBytes = 64 * 1024;

bool isSameCanonicalPath(const QString &a, const QString &b)
{
    const QString ca = QFileInfo(a).canonicalFilePath();
    const QString cb = QFileInfo(b).canonicalFilePath();
    if (!ca.isEmpty() && !cb.isEmpty())
        return ca == cb;
    return QDir::cleanPath(QFileInfo(a).absoluteFilePath())
           == QDir::cleanPath(QFileInfo(b).absoluteFilePath());
}

domain::Status publishPartFile(const QString &partPath, const QString &targetPath, bool allowOverwrite)
{
    if (QFileInfo::exists(targetPath)) {
        if (!allowOverwrite) {
            QFile::remove(partPath);
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::Conflict,
                std::nullopt,
                QStringLiteral("Destination file already exists"),
                domain::RetryKind::UserDecision,
            });
        }
        const QString backupPath = targetPath + QStringLiteral(".replace-bak");
        QFile::remove(backupPath);
        if (!QFile::rename(targetPath, backupPath)) {
            QFile::remove(partPath);
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::PermissionDenied,
                std::nullopt,
                QStringLiteral("Unable to replace existing destination file"),
                domain::RetryKind::Never,
            });
        }
        if (!QFile::rename(partPath, targetPath)) {
            QFile::rename(backupPath, targetPath);
            QFile::remove(partPath);
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::Internal,
                std::nullopt,
                QStringLiteral("Failed to publish copied media file"),
                domain::RetryKind::UserDecision,
            });
        }
        QFile::remove(backupPath);
        return domain::Status::success();
    }

    if (!QFile::rename(partPath, targetPath)) {
        QFile::remove(partPath);
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::Internal,
            std::nullopt,
            QStringLiteral("Failed to publish copied media file"),
            domain::RetryKind::UserDecision,
        });
    }
    return domain::Status::success();
}

}  // namespace

domain::Result<CopyResult> copyFileAtomic(
    const QString &sourcePath,
    const QString &targetPath,
    bool allowOverwrite,
    std::atomic<bool> *cancelFlag,
    const storage::IWritePolicy *writePolicy)
{
    const QFileInfo srcInfo(sourcePath);
    if (!srcInfo.exists() || !srcInfo.isFile()) {
        return domain::Result<CopyResult>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            std::nullopt,
            QStringLiteral("Source file does not exist"),
            domain::RetryKind::Never,
        });
    }

    if (isSameCanonicalPath(sourcePath, targetPath)) {
        return domain::Result<CopyResult>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            std::nullopt,
            QStringLiteral("Cannot overwrite a file with itself"),
            domain::RetryKind::Never,
        });
    }

    if (!allowOverwrite && QFileInfo::exists(targetPath)) {
        return domain::Result<CopyResult>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            std::nullopt,
            QStringLiteral("Target file already exists"),
            domain::RetryKind::UserDecision,
        });
    }

    if (cancelFlag && cancelFlag->load()) {
        return domain::Result<CopyResult>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            std::nullopt,
            QStringLiteral("Media copy was cancelled"),
            domain::RetryKind::UserDecision,
        });
    }

    if (writePolicy) {
        const auto policyStatus = writePolicy->checkBeforeWrite(targetPath, srcInfo.size());
        if (!policyStatus.ok())
            return domain::Result<CopyResult>::failure(policyStatus.error());
    }

    const QFileInfo dstInfo(targetPath);
    if (!QDir().mkpath(dstInfo.absolutePath())) {
        return domain::Result<CopyResult>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Unable to create destination directory"),
            domain::RetryKind::Never,
        });
    }

    const QStorageInfo storage(dstInfo.absolutePath());
    if (storage.isValid() && storage.isReady() && storage.bytesAvailable() >= 0
        && storage.bytesAvailable() < srcInfo.size()) {
        return domain::Result<CopyResult>::failure(domain::Error{
            domain::ErrorCode::DiskFull,
            std::nullopt,
            QStringLiteral("Not enough disk space to copy media file"),
            domain::RetryKind::UserDecision,
        });
    }

    QFile src(sourcePath);
    if (!src.open(QIODevice::ReadOnly)) {
        return domain::Result<CopyResult>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Unable to open source media file for reading"),
            domain::RetryKind::Never,
        });
    }

    const QString partPath = targetPath + QStringLiteral(".part");
    QFile::remove(partPath);
    QFile part(partPath);
    if (!part.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return domain::Result<CopyResult>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Unable to create temporary .part file"),
            domain::RetryKind::Never,
        });
    }

    QCryptographicHash hasher(QCryptographicHash::Sha256);
    qint64 totalBytes = 0;
    QByteArray buffer;
    buffer.resize(kCopyChunkBytes);

    while (!src.atEnd()) {
        if (cancelFlag && cancelFlag->load()) {
            part.close();
            QFile::remove(partPath);
            return domain::Result<CopyResult>::failure(domain::Error{
                domain::ErrorCode::Conflict,
                std::nullopt,
                QStringLiteral("Media copy was cancelled"),
                domain::RetryKind::UserDecision,
            });
        }

        const qint64 readCount = src.read(buffer.data(), kCopyChunkBytes);
        if (readCount < 0) {
            part.close();
            QFile::remove(partPath);
            return domain::Result<CopyResult>::failure(domain::Error{
                domain::ErrorCode::Internal,
                std::nullopt,
                QStringLiteral("Failed while reading source media file"),
                domain::RetryKind::Never,
            });
        }
        if (readCount == 0)
            break;

        const qint64 written = part.write(buffer.constData(), readCount);
        if (written != readCount) {
            const auto code = part.error() == QFileDevice::ResourceError
                                  ? domain::ErrorCode::DiskFull
                                  : domain::ErrorCode::Internal;
            part.close();
            QFile::remove(partPath);
            return domain::Result<CopyResult>::failure(domain::Error{
                code,
                std::nullopt,
                QStringLiteral("Failed while writing media copy"),
                domain::RetryKind::UserDecision,
            });
        }
        hasher.addData(QByteArrayView(buffer.constData(), static_cast<qsizetype>(readCount)));
        totalBytes += readCount;
    }

    if (!part.flush()) {
        part.close();
        QFile::remove(partPath);
        return domain::Result<CopyResult>::failure(domain::Error{
            domain::ErrorCode::DiskFull,
            std::nullopt,
            QStringLiteral("Failed to flush copied media file"),
            domain::RetryKind::UserDecision,
        });
    }
    part.close();

    if (cancelFlag && cancelFlag->load()) {
        QFile::remove(partPath);
        return domain::Result<CopyResult>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            std::nullopt,
            QStringLiteral("Media copy was cancelled"),
            domain::RetryKind::UserDecision,
        });
    }

    const auto pubStatus = publishPartFile(partPath, targetPath, allowOverwrite);
    if (!pubStatus.ok())
        return domain::Result<CopyResult>::failure(pubStatus.error());

    return domain::Result<CopyResult>::success(CopyResult{
        totalBytes,
        QString::fromLatin1(hasher.result().toHex()),
    });
}

domain::Result<CopyResult> writeBytesAtomic(
    const QByteArray &data,
    const QString &targetPath,
    bool allowOverwrite,
    const storage::IWritePolicy *writePolicy)
{
    if (!allowOverwrite && QFileInfo::exists(targetPath)) {
        return domain::Result<CopyResult>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            std::nullopt,
            QStringLiteral("Target file already exists"),
            domain::RetryKind::UserDecision,
        });
    }

    if (writePolicy) {
        const auto policyStatus = writePolicy->checkBeforeWrite(targetPath, data.size());
        if (!policyStatus.ok())
            return domain::Result<CopyResult>::failure(policyStatus.error());
    }

    const QFileInfo dstInfo(targetPath);
    if (!QDir().mkpath(dstInfo.absolutePath())) {
        return domain::Result<CopyResult>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Unable to create destination directory"),
            domain::RetryKind::Never,
        });
    }

    const QStorageInfo storage(dstInfo.absolutePath());
    if (storage.isValid() && storage.isReady() && storage.bytesAvailable() >= 0
        && storage.bytesAvailable() < data.size()) {
        return domain::Result<CopyResult>::failure(domain::Error{
            domain::ErrorCode::DiskFull,
            std::nullopt,
            QStringLiteral("Not enough disk space to save output file"),
            domain::RetryKind::UserDecision,
        });
    }

    const QString partPath = targetPath + QStringLiteral(".part");
    QFile::remove(partPath);
    QFile part(partPath);
    if (!part.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return domain::Result<CopyResult>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Unable to create temporary .part file"),
            domain::RetryKind::Never,
        });
    }

    if (part.write(data) != data.size() || !part.flush()) {
        part.close();
        QFile::remove(partPath);
        return domain::Result<CopyResult>::failure(domain::Error{
            domain::ErrorCode::DiskFull,
            std::nullopt,
            QStringLiteral("Failed to write output bytes"),
            domain::RetryKind::UserDecision,
        });
    }
    part.close();

    const auto pubStatus = publishPartFile(partPath, targetPath, allowOverwrite);
    if (!pubStatus.ok())
        return domain::Result<CopyResult>::failure(pubStatus.error());

    const QString sha = QString::fromLatin1(
        QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
    return domain::Result<CopyResult>::success(CopyResult{data.size(), sha});
}

domain::Result<QString> computeFileSha256(const QString &filePath)
{
    QFile file(filePath);
    if (!file.exists()) {
        return domain::Result<QString>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            std::nullopt,
            QStringLiteral("File not found for checksum verification"),
            domain::RetryKind::Never,
        });
    }
    if (!file.open(QIODevice::ReadOnly)) {
        return domain::Result<QString>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Unable to read file for checksum verification"),
            domain::RetryKind::Never,
        });
    }

    QCryptographicHash hasher(QCryptographicHash::Sha256);
    if (!hasher.addData(&file)) {
        return domain::Result<QString>::failure(domain::Error{
            domain::ErrorCode::Internal,
            std::nullopt,
            QStringLiteral("Failed to compute file checksum"),
            domain::RetryKind::Never,
        });
    }
    return domain::Result<QString>::success(QString::fromLatin1(hasher.result().toHex()));
}

}  // namespace gladmediagen::media
