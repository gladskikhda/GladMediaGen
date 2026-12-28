#pragma once

#include <QFuture>
#include <QString>
#include <QThreadPool>
#include <QUrl>
#include <atomic>
#include <memory>

#include "domain/Error.h"
#include "domain/MediaTypes.h"

namespace gladmediagen::media {

class ThumbnailPool {
public:
    explicit ThumbnailPool(QString cacheDir, int maxThreads = 0);
    ~ThumbnailPool();

    ThumbnailPool(const ThumbnailPool &) = delete;
    ThumbnailPool &operator=(const ThumbnailPool &) = delete;

    QString cachePathFor(const QString &sha256, int sizePx) const;

    QFuture<domain::Result<QUrl>> requestThumbnail(
        const domain::Asset &asset,
        const QString &assetAbsPath,
        int sizePx,
        std::shared_ptr<std::atomic<bool>> cancelToken = nullptr);

private:
    QString cacheDir_;
    std::shared_ptr<std::atomic<bool>> shutdownFlag_;
    QThreadPool pool_;
};

}  // namespace gladmediagen::media
