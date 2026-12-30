#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <functional>

class QMediaPlayer;
class QVideoSink;

namespace gladmediagen::media {

class VideoThumbnailExtractor final : public QObject {
    Q_OBJECT

public:
    using Callback = std::function<void(const QUrl &)>;

    explicit VideoThumbnailExtractor(QString cacheDir, QObject *parent = nullptr);
    ~VideoThumbnailExtractor() override;

    VideoThumbnailExtractor(const VideoThumbnailExtractor &) = delete;
    VideoThumbnailExtractor &operator=(const VideoThumbnailExtractor &) = delete;

    QString cachePathFor(const QString &sha256, int sizePx) const;
    QUrl cachedUrlIfExists(const QString &sha256, int sizePx) const;

    void requestThumbnail(
        const QString &absPath,
        const QString &sha256,
        int sizePx,
        Callback callback);

private:
    struct Job {
        QString absPath;
        QString cachePath;
        int sizePx = 160;
        Callback callback;
    };

    void ensurePlayer();
    void startNext();
    void finishCurrent(const QUrl &url);

    QString cacheDir_;
    QList<Job> queue_;
    bool active_ = false;
    bool captured_ = false;
    Job current_;

    QMediaPlayer *player_ = nullptr;
    QVideoSink *sink_ = nullptr;
    QTimer timeoutTimer_;
};

}  // namespace gladmediagen::media
