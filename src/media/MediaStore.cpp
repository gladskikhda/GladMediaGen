#include "media/MediaStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include "domain/workspace/PathSafety.h"
#include "media/AtomicMediaFile.h"
#include "media/MediaInspector.h"

namespace gladmediagen::media {

MediaStore::MediaStore(
    storage::WorkspaceStore &workspace,
    domain::IIdGenerator &ids,
    QString cacheDir,
    const storage::IWritePolicy *writePolicy,
    IExternalFileOpener *fileOpener,
    qint64 maxIngestBytes)
    : workspace_(workspace)
    , ids_(ids)
    , thumbPool_(cacheDir)
    , videoThumbExtractor_(cacheDir)
    , writePolicy_(writePolicy)
    , fileOpener_(fileOpener ? fileOpener : &defaultOpener_)
    , maxIngestBytes_(maxIngestBytes)
{
}

domain::Result<domain::Asset> MediaStore::ingest(
    const domain::ChatId &chatId,
    const QString &sourcePath)
{
    return ingestCancellable(chatId, sourcePath, nullptr);
}

domain::Result<domain::Asset> MediaStore::ingestCancellable(
    const domain::ChatId &chatId,
    const QString &sourcePath,
    std::atomic<bool> *cancelFlag)
{
    const QString chatPath = workspace_.chatDir(chatId);
    if (chatPath.isEmpty()) {
        return domain::Result<domain::Asset>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            QStringLiteral("chatId"),
            QStringLiteral("Chat not found"),
            domain::RetryKind::Never,
        });
    }

    const domain::ProjectId projectId = workspace_.projectIdForChat(chatId);
    if (workspace_.isProjectReadOnly(projectId)) {
        return domain::Result<domain::Asset>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            std::nullopt,
            QStringLiteral("Project is opened read-only; cannot ingest media"),
            domain::RetryKind::Never,
        });
    }

    const QString projectRoot = workspace_.projectRoot(projectId);
    const QString assetsDir = QDir(chatPath).filePath(QStringLiteral("assets"));
    if (!QDir().mkpath(assetsDir)) {
        return domain::Result<domain::Asset>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Unable to access chat assets directory"),
            domain::RetryKind::Never,
        });
    }

    if (!domain::isPathWithinRoot(projectRoot, assetsDir)
        || domain::containsSymlinkEscape(projectRoot, assetsDir)) {
        return domain::Result<domain::Asset>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Assets directory escapes project root via symlink"),
            domain::RetryKind::Never,
        });
    }

    const auto inspectRes = inspectFile(sourcePath, maxIngestBytes_);
    if (!inspectRes.ok())
        return domain::Result<domain::Asset>::failure(inspectRes.error());

    const InspectedMedia &info = inspectRes.value();
    const domain::AssetId assetId = ids_.nextId();
    const QString fileName = QStringLiteral("%1.%2").arg(assetId, info.extension);
    const QString relPath = QStringLiteral("assets/%1").arg(fileName);
    const QString targetPath = QDir(assetsDir).filePath(fileName);

    if (!domain::isPathWithinRoot(assetsDir, targetPath)) {
        return domain::Result<domain::Asset>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Generated asset destination escapes assets directory"),
            domain::RetryKind::Never,
        });
    }

    const auto copyRes = copyFileAtomic(sourcePath, targetPath, false, cancelFlag, writePolicy_);
    if (!copyRes.ok())
        return domain::Result<domain::Asset>::failure(copyRes.error());

    domain::Asset asset;
    asset.id = assetId;
    asset.kind = info.kind;
    asset.relPath = relPath;
    asset.originalName = sanitizeOriginalFileName(QFileInfo(sourcePath).fileName());
    asset.mime = info.mime;
    asset.bytes = copyRes.value().bytes;
    asset.sha256 = copyRes.value().sha256;
    asset.durationMs = info.durationMs;

    assets_.insert(asset.id, RegisteredAsset{chatId, asset});
    return domain::Result<domain::Asset>::success(asset);
}

void MediaStore::registerAsset(const domain::ChatId &chatId, const domain::Asset &asset)
{
    assets_.insert(asset.id, RegisteredAsset{chatId, asset});
}

void MediaStore::registerOutput(
    const domain::ChatId &chatId,
    const domain::RequestId &requestId,
    const domain::Output &output)
{
    outputs_.insert(output.id, RegisteredOutput{chatId, requestId, output});
}

domain::Result<QString> MediaStore::resolveAssetPath(const domain::AssetId &assetId) const
{
    const auto it = assets_.constFind(assetId);
    if (it == assets_.constEnd()) {
        return domain::Result<QString>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            QStringLiteral("assetId"),
            QStringLiteral("Asset not found in media store"),
            domain::RetryKind::Never,
        });
    }
    const QString chatPath = workspace_.chatDir(it.value().chatId);
    if (chatPath.isEmpty()) {
        return domain::Result<QString>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            QStringLiteral("chatId"),
            QStringLiteral("Parent chat not found"),
            domain::RetryKind::Never,
        });
    }
    const QString absPath = QDir(chatPath).filePath(it.value().asset.relPath);
    if (!domain::isPathWithinRoot(chatPath, absPath)) {
        return domain::Result<QString>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            QStringLiteral("relPath"),
            QStringLiteral("Asset path escapes chat root"),
            domain::RetryKind::Never,
        });
    }
    return domain::Result<QString>::success(absPath);
}

domain::Result<QString> MediaStore::resolveOutputPath(const domain::OutputId &outputId) const
{
    const auto it = outputs_.constFind(outputId);
    if (it != outputs_.constEnd()) {
        const QString chatPath = workspace_.chatDir(it.value().chatId);
        if (!chatPath.isEmpty()) {
            const QString entryPath = QDir(QDir(chatPath).filePath(QStringLiteral("entries")))
                                          .filePath(it.value().requestId);
            const QString absPath = QDir(entryPath).filePath(it.value().output.relPath);
            if (domain::isPathWithinRoot(chatPath, absPath))
                return domain::Result<QString>::success(absPath);
        }
    }

    // Fallback scan across registered chats/entries/outputs.
    for (const auto &proj : workspace_.listProjects()) {
        for (const auto &chat : workspace_.listChats(proj.id)) {
            const QString chatPath = workspace_.chatDir(chat.id);
            const QDir entriesDir(QDir(chatPath).filePath(QStringLiteral("entries")));
            for (const QFileInfo &entry : entriesDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                if (entry.fileName().startsWith(QStringLiteral(".staging-")))
                    continue;
                const QDir outputsDir(QDir(entry.filePath()).filePath(QStringLiteral("outputs")));
                for (const QFileInfo &f : outputsDir.entryInfoList(QDir::Files)) {
                    if (f.fileName().endsWith(QStringLiteral(".part")))
                        continue;
                    if (f.completeBaseName() == outputId
                        && domain::isPathWithinRoot(chatPath, f.filePath())) {
                        return domain::Result<QString>::success(f.filePath());
                    }
                }
            }
        }
    }

    return domain::Result<QString>::failure(domain::Error{
        domain::ErrorCode::MissingAsset,
        QStringLiteral("outputId"),
        QStringLiteral("Output file not found"),
        domain::RetryKind::Never,
    });
}

domain::Result<QByteArray> MediaStore::readAssetBytes(const domain::Asset &asset) const
{
    const auto pathRes = resolveAssetPath(asset.id);
    if (!pathRes.ok())
        return domain::Result<QByteArray>::failure(pathRes.error());
    QFile file(pathRes.value());
    if (!file.open(QIODevice::ReadOnly)) {
        return domain::Result<QByteArray>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            asset.id,
            QStringLiteral("Unable to read asset file"),
            domain::RetryKind::Never,
        });
    }
    return domain::Result<QByteArray>::success(file.readAll());
}

QFuture<domain::Result<QUrl>> MediaStore::thumbnailAsync(
    const domain::AssetId &assetId,
    int size,
    std::shared_ptr<std::atomic<bool>> cancelToken)
{
    const auto it = assets_.constFind(assetId);
    if (it == assets_.constEnd()) {
        return QtFuture::makeReadyValueFuture(domain::Result<QUrl>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            QStringLiteral("assetId"),
            QStringLiteral("Asset not found"),
            domain::RetryKind::Never,
        }));
    }
    const auto pathRes = resolveAssetPath(assetId);
    if (!pathRes.ok())
        return QtFuture::makeReadyValueFuture(domain::Result<QUrl>::failure(pathRes.error()));

    return thumbPool_.requestThumbnail(it.value().asset, pathRes.value(), size, std::move(cancelToken));
}

domain::Result<QUrl> MediaStore::thumbnail(const domain::AssetId &assetId, int size)
{
    auto future = thumbnailAsync(assetId, size);
    future.waitForFinished();
    return future.result();
}

QUrl MediaStore::cachedVideoThumbnail(const QString &sha256, int sizePx) const
{
    return videoThumbExtractor_.cachedUrlIfExists(sha256, sizePx);
}

void MediaStore::requestVideoThumbnail(
    const QString &absPath,
    const QString &sha256,
    int sizePx,
    std::function<void(const QUrl &)> callback)
{
    videoThumbExtractor_.requestThumbnail(absPath, sha256, sizePx, std::move(callback));
}

domain::Status MediaStore::exportCopy(const domain::OutputId &outputId, const QString &targetPath)
{
    return exportCopyWithOptions(outputId, targetPath, false);
}

domain::Status MediaStore::exportCopyWithOptions(
    const domain::OutputId &outputId,
    const QString &targetPath,
    bool allowOverwrite)
{
    const auto srcRes = resolveOutputPath(outputId);
    if (!srcRes.ok())
        return domain::Status::failure(srcRes.error());

    const auto copyRes = copyFileAtomic(srcRes.value(), targetPath, allowOverwrite, nullptr, writePolicy_);
    if (!copyRes.ok())
        return domain::Status::failure(copyRes.error());
    return domain::Status::success();
}

domain::Status MediaStore::recoverMissingFile(
    const QString &expectedSha256,
    const QString &candidateSourcePath,
    const QString &destinationPath)
{
    const auto hashRes = computeFileSha256(candidateSourcePath);
    if (!hashRes.ok())
        return domain::Status::failure(hashRes.error());

    if (hashRes.value().compare(expectedSha256, Qt::CaseInsensitive) != 0) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::ValidationFailed,
            QStringLiteral("sha256"),
            QStringLiteral("Selected file checksum does not match the missing file"),
            domain::RetryKind::UserDecision,
        });
    }

    const auto copyRes = copyFileAtomic(candidateSourcePath, destinationPath, false, nullptr, writePolicy_);
    if (!copyRes.ok())
        return domain::Status::failure(copyRes.error());
    return domain::Status::success();
}

domain::Status MediaStore::revealInFolder(const QString &filePath) const
{
    return fileOpener_->revealInFolder(filePath);
}

domain::Status MediaStore::openExternally(const QString &filePath) const
{
    return fileOpener_->openExternally(filePath);
}

}  // namespace gladmediagen::media
