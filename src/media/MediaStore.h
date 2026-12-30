#pragma once

#include <QFuture>
#include <QHash>
#include <QString>
#include <QtGlobal>
#include <atomic>
#include <functional>
#include <memory>

#include "domain/Ids.h"
#include "domain/ports/IMediaStorePort.h"
#include "media/FileReveal.h"
#include "media/ThumbnailPool.h"
#include "media/VideoThumbnailExtractor.h"
#include "storage/AtomicJson.h"
#include "storage/WorkspaceStore.h"

namespace gladmediagen::media {

inline constexpr qint64 kDefaultMaxIngestBytes = 512LL * 1024 * 1024;

class MediaStore final : public domain::IMediaStorePort {
public:
    MediaStore(
        storage::WorkspaceStore &workspace,
        domain::IIdGenerator &ids,
        QString cacheDir,
        const storage::IWritePolicy *writePolicy = nullptr,
        IExternalFileOpener *fileOpener = nullptr,
        qint64 maxIngestBytes = kDefaultMaxIngestBytes);

    domain::Result<domain::Asset> ingest(
        const domain::ChatId &chatId,
        const QString &sourcePath) override;

    domain::Result<domain::Asset> ingestCancellable(
        const domain::ChatId &chatId,
        const QString &sourcePath,
        std::atomic<bool> *cancelFlag);

    domain::Result<QUrl> thumbnail(const domain::AssetId &assetId, int size) override;

    QFuture<domain::Result<QUrl>> thumbnailAsync(
        const domain::AssetId &assetId,
        int size,
        std::shared_ptr<std::atomic<bool>> cancelToken = nullptr);

    QUrl cachedVideoThumbnail(const QString &sha256, int sizePx) const;
    void requestVideoThumbnail(
        const QString &absPath,
        const QString &sha256,
        int sizePx,
        std::function<void(const QUrl &)> callback);

    domain::Status exportCopy(const domain::OutputId &outputId, const QString &targetPath) override;

    domain::Status exportCopyWithOptions(
        const domain::OutputId &outputId,
        const QString &targetPath,
        bool allowOverwrite);

    void registerAsset(const domain::ChatId &chatId, const domain::Asset &asset);
    void registerOutput(
        const domain::ChatId &chatId,
        const domain::RequestId &requestId,
        const domain::Output &output);

    domain::Result<QString> resolveAssetPath(const domain::AssetId &assetId) const;
    domain::Result<QString> resolveOutputPath(const domain::OutputId &outputId) const;
    domain::Result<QByteArray> readAssetBytes(const domain::Asset &asset) const;

    domain::Status recoverMissingFile(
        const QString &expectedSha256,
        const QString &candidateSourcePath,
        const QString &destinationPath);

    domain::Status revealInFolder(const QString &filePath) const;
    domain::Status openExternally(const QString &filePath) const;

private:
    struct RegisteredAsset {
        domain::ChatId chatId;
        domain::Asset asset;
    };

    struct RegisteredOutput {
        domain::ChatId chatId;
        domain::RequestId requestId;
        domain::Output output;
    };

    storage::WorkspaceStore &workspace_;
    domain::IIdGenerator &ids_;
    ThumbnailPool thumbPool_;
    VideoThumbnailExtractor videoThumbExtractor_;
    const storage::IWritePolicy *writePolicy_;
    SystemExternalFileOpener defaultOpener_;
    IExternalFileOpener *fileOpener_;
    qint64 maxIngestBytes_;

    QHash<domain::AssetId, RegisteredAsset> assets_;
    QHash<domain::OutputId, RegisteredOutput> outputs_;
};

}  // namespace gladmediagen::media
