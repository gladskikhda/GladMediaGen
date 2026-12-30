#include "media/VideoThumbnailExtractor.h"

#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QMediaPlayer>
#include <QVideoFrame>
#include <QVideoSink>

#include "media/AtomicMediaFile.h"

namespace gladmediagen::media {

namespace {
constexpr qint64 kMinVideoBytesForDecode = 512;
constexpr int kExtractTimeoutMs = 2000;
}  // namespace

VideoThumbnailExtractor::VideoThumbnailExtractor(QString cacheDir, QObject *parent)
    : QObject(parent)
    , cacheDir_(QDir::cleanPath(std::move(cacheDir)))
{
    QDir().mkpath(QDir(cacheDir_).filePath(QStringLiteral("thumbs")));
    timeoutTimer_.setSingleShot(true);
    timeoutTimer_.setInterval(kExtractTimeoutMs);
    connect(&timeoutTimer_, &QTimer::timeout, this, [this]() {
        finishCurrent({});
    });
}

VideoThumbnailExtractor::~VideoThumbnailExtractor()
{
    timeoutTimer_.stop();
    queue_.clear();
    if (player_) {
        player_->stop();
        player_->setSource({});
        player_->setVideoSink(nullptr);
    }
}

QString VideoThumbnailExtractor::cachePathFor(const QString &sha256, int sizePx) const
{
    const int clamped = qBound(32, sizePx, 1024);
    const QString safeHash = sha256.isEmpty() ? QStringLiteral("unknown") : sha256.left(32);
    return QDir(QDir(cacheDir_).filePath(QStringLiteral("thumbs")))
        .filePath(QStringLiteral("vf-%1-%2.png").arg(safeHash).arg(clamped));
}

QUrl VideoThumbnailExtractor::cachedUrlIfExists(const QString &sha256, int sizePx) const
{
    if (sha256.isEmpty())
        return {};
    const QString path = cachePathFor(sha256, sizePx);
    const QFileInfo fi(path);
    if (fi.exists() && fi.size() > 0)
        return QUrl::fromLocalFile(path);
    return {};
}

void VideoThumbnailExtractor::requestThumbnail(
    const QString &absPath,
    const QString &sha256,
    int sizePx,
    Callback callback)
{
    if (absPath.isEmpty() || !callback)
        return;

    const QUrl cached = cachedUrlIfExists(sha256, sizePx);
    if (!cached.isEmpty()) {
        callback(cached);
        return;
    }

    const QFileInfo fi(absPath);
    if (!fi.exists() || !fi.isFile() || fi.size() < kMinVideoBytesForDecode) {
        callback({});
        return;
    }

    const int clamped = qBound(32, sizePx, 1024);
    const QString cacheKey = sha256.isEmpty()
                                 ? QString::number(qHash(absPath), 16)
                                 : sha256;
    const QString targetCache = cachePathFor(cacheKey, clamped);
    const QFileInfo existing(targetCache);
    if (existing.exists() && existing.size() > 0) {
        callback(QUrl::fromLocalFile(targetCache));
        return;
    }

    queue_.append(Job{absPath, targetCache, clamped, std::move(callback)});
    if (!active_)
        startNext();
}

void VideoThumbnailExtractor::ensurePlayer()
{
    if (player_)
        return;

    sink_ = new QVideoSink(this);
    player_ = new QMediaPlayer(this);
    player_->setVideoSink(sink_);

    connect(sink_, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
        if (!active_ || captured_ || !frame.isValid())
            return;

        const QImage img = frame.toImage();
        if (img.isNull() || img.width() <= 0 || img.height() <= 0)
            return;

        captured_ = true;
        timeoutTimer_.stop();
        player_->stop();
        player_->setSource({});

        const QImage scaled = (img.width() > current_.sizePx || img.height() > current_.sizePx)
                                  ? img.scaled(current_.sizePx, current_.sizePx, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                                  : img;
        QByteArray pngBytes;
        QBuffer buf(&pngBytes);
        if (buf.open(QIODevice::WriteOnly) && scaled.save(&buf, "PNG")) {
            const auto writeRes = writeBytesAtomic(pngBytes, current_.cachePath, true);
            if (writeRes.ok()) {
                finishCurrent(QUrl::fromLocalFile(current_.cachePath));
                return;
            }
        }
        finishCurrent({});
    });

    connect(player_, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &) {
        if (active_ && !captured_)
            finishCurrent({});
    });
}

void VideoThumbnailExtractor::startNext()
{
    if (queue_.isEmpty()) {
        active_ = false;
        return;
    }

    current_ = queue_.takeFirst();
    active_ = true;
    captured_ = false;

    const QFileInfo existing(current_.cachePath);
    if (existing.exists() && existing.size() > 0) {
        finishCurrent(QUrl::fromLocalFile(current_.cachePath));
        return;
    }

    ensurePlayer();
    timeoutTimer_.start();
    player_->setSource(QUrl::fromLocalFile(current_.absPath));
    player_->pause();
}

void VideoThumbnailExtractor::finishCurrent(const QUrl &url)
{
    timeoutTimer_.stop();
    if (player_) {
        player_->stop();
        player_->setSource({});
    }
    Callback cb = std::move(current_.callback);
    current_ = {};
    active_ = false;
    captured_ = false;

    if (cb)
        cb(url);

    if (!queue_.isEmpty())
        startNext();
}

}  // namespace gladmediagen::media
