#include "media/ThumbnailPool.h"

#include <QBuffer>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QThread>
#include <QtConcurrent>

#include "media/AtomicMediaFile.h"

namespace gladmediagen::media {

namespace {

QImage renderMediaPlaceholder(domain::AssetKind kind, int sizePx)
{
    QImage img(sizePx, sizePx, QImage::Format_ARGB32);
    img.fill(QColor(46, 52, 64));

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QColor(216, 222, 233));
    const QString label = kind == domain::AssetKind::Video
                              ? QStringLiteral("VIDEO")
                              : QStringLiteral("AUDIO");
    painter.drawRect(img.rect().adjusted(4, 4, -5, -5));
    painter.drawText(img.rect(), Qt::AlignCenter, label);
    return img;
}

domain::Result<QByteArray> encodePng(const QImage &image)
{
    QByteArray out;
    QBuffer buf(&out);
    if (!buf.open(QIODevice::WriteOnly) || !image.save(&buf, "PNG")) {
        return domain::Result<QByteArray>::failure(domain::Error{
            domain::ErrorCode::InvalidMedia,
            std::nullopt,
            QStringLiteral("Failed to encode thumbnail PNG"),
            domain::RetryKind::Never,
        });
    }
    return domain::Result<QByteArray>::success(out);
}

}  // namespace

ThumbnailPool::ThumbnailPool(QString cacheDir, int maxThreads)
    : cacheDir_(QDir::cleanPath(cacheDir))
    , shutdownFlag_(std::make_shared<std::atomic<bool>>(false))
{
    const int threads = maxThreads > 0
                            ? maxThreads
                            : qBound(1, QThread::idealThreadCount(), 4);
    pool_.setMaxThreadCount(threads);
    QDir().mkpath(QDir(cacheDir_).filePath(QStringLiteral("thumbs")));
}

ThumbnailPool::~ThumbnailPool()
{
    shutdownFlag_->store(true);
    pool_.clear();
    pool_.waitForDone();
}

QString ThumbnailPool::cachePathFor(const QString &sha256, int sizePx) const
{
    const QString safeHash = sha256.isEmpty() ? QStringLiteral("unknown") : sha256.left(32);
    return QDir(QDir(cacheDir_).filePath(QStringLiteral("thumbs")))
        .filePath(QStringLiteral("%1-%2.png").arg(safeHash).arg(sizePx));
}

QFuture<domain::Result<QUrl>> ThumbnailPool::requestThumbnail(
    const domain::Asset &asset,
    const QString &assetAbsPath,
    int sizePx,
    std::shared_ptr<std::atomic<bool>> cancelToken)
{
    const int clampedSize = qBound(32, sizePx, 1024);
    const QString targetCache = cachePathFor(asset.sha256, clampedSize);
    const auto shutdown = shutdownFlag_;

    return QtConcurrent::run(&pool_, [asset, assetAbsPath, clampedSize, targetCache, cancelToken, shutdown]() -> domain::Result<QUrl> {
        if (shutdown->load() || (cancelToken && cancelToken->load())) {
            return domain::Result<QUrl>::failure(domain::Error{
                domain::ErrorCode::Conflict,
                std::nullopt,
                QStringLiteral("Thumbnail request cancelled"),
                domain::RetryKind::UserDecision,
            });
        }

        if (QFileInfo::exists(targetCache) && QFileInfo(targetCache).size() > 0)
            return domain::Result<QUrl>::success(QUrl::fromLocalFile(targetCache));

        if (!QFileInfo::exists(assetAbsPath)) {
            return domain::Result<QUrl>::failure(domain::Error{
                domain::ErrorCode::MissingAsset,
                std::nullopt,
                QStringLiteral("Asset file is missing on disk"),
                domain::RetryKind::Never,
            });
        }

        QImage thumb;
        if (asset.kind == domain::AssetKind::Image) {
            QImageReader::setAllocationLimit(128);
            QImageReader reader(assetAbsPath);
            reader.setAutoTransform(true);
            if (!reader.canRead()) {
                return domain::Result<QUrl>::failure(domain::Error{
                    domain::ErrorCode::InvalidMedia,
                    std::nullopt,
                    QStringLiteral("Unable to decode image for thumbnail"),
                    domain::RetryKind::Never,
                });
            }
            const QSize origSize = reader.size();
            if (origSize.isValid() && origSize.width() > 0 && origSize.height() > 0)
                reader.setScaledSize(origSize.scaled(clampedSize, clampedSize, Qt::KeepAspectRatio));
            thumb = reader.read();
            if (thumb.isNull()) {
                return domain::Result<QUrl>::failure(domain::Error{
                    domain::ErrorCode::InvalidMedia,
                    std::nullopt,
                    QStringLiteral("Decoded image thumbnail is empty"),
                    domain::RetryKind::Never,
                });
            }
        } else {
            // Audio/video deterministic placeholder (no external decoders invoked).
            thumb = renderMediaPlaceholder(asset.kind, clampedSize);
        }

        if (shutdown->load() || (cancelToken && cancelToken->load())) {
            return domain::Result<QUrl>::failure(domain::Error{
                domain::ErrorCode::Conflict,
                std::nullopt,
                QStringLiteral("Thumbnail request cancelled"),
                domain::RetryKind::UserDecision,
            });
        }

        const auto pngRes = encodePng(thumb);
        if (!pngRes.ok())
            return domain::Result<QUrl>::failure(pngRes.error());

        const auto writeRes = writeBytesAtomic(pngRes.value(), targetCache, true);
        if (!writeRes.ok())
            return domain::Result<QUrl>::failure(writeRes.error());

        return domain::Result<QUrl>::success(QUrl::fromLocalFile(targetCache));
    });
}

}  // namespace gladmediagen::media
