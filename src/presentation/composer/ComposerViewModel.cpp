#include "presentation/composer/ComposerViewModel.h"

#include <QBuffer>
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QImage>
#include <QSet>
#include <QtConcurrent>

#include "domain/workspace/PathSafety.h"
#include "media/AtomicMediaFile.h"
#include "media/MediaInspector.h"
#include "media/MediaStore.h"
#include "presentation/composer/PromptTagParser.h"
#include "storage/ChatStore.h"
#include "storage/WorkspaceStore.h"

namespace gladmediagen::presentation {

namespace {

QString kindToString(domain::AssetKind kind)
{
    switch (kind) {
    case domain::AssetKind::Image:
        return QStringLiteral("image");
    case domain::AssetKind::Video:
        return QStringLiteral("video");
    case domain::AssetKind::Audio:
        return QStringLiteral("audio");
    }
    return QStringLiteral("image");
}

QString roleToString(domain::InputRole role)
{
    switch (role) {
    case domain::InputRole::Reference:
        return QStringLiteral("reference");
    case domain::InputRole::FirstFrame:
        return QStringLiteral("first_frame");
    case domain::InputRole::LastFrame:
        return QStringLiteral("last_frame");
    case domain::InputRole::SourceVideo:
        return QStringLiteral("source_video");
    case domain::InputRole::SourceAudio:
        return QStringLiteral("source_audio");
    }
    return QStringLiteral("reference");
}

domain::InputRole roleFromString(const QString &str)
{
    if (str == QLatin1String("first_frame"))
        return domain::InputRole::FirstFrame;
    if (str == QLatin1String("last_frame"))
        return domain::InputRole::LastFrame;
    if (str == QLatin1String("source_video"))
        return domain::InputRole::SourceVideo;
    if (str == QLatin1String("source_audio"))
        return domain::InputRole::SourceAudio;
    return domain::InputRole::Reference;
}

struct IngestWorkerResult {
    bool ok = false;
    bool cancelled = false;
    domain::Error error;
    domain::Asset asset;
};

}  // namespace

ComposerViewModel::ComposerViewModel(
    storage::WorkspaceStore &workspace,
    storage::ChatStore &chatStore,
    media::MediaStore &mediaStore,
    domain::IIdGenerator &ids,
    QObject *parent)
    : QObject(parent)
    , workspace_(workspace)
    , chatStore_(chatStore)
    , mediaStore_(mediaStore)
    , ids_(ids)
{
    ingestPool_.setMaxThreadCount(2);
    autosaveTimer_.setSingleShot(true);
    autosaveTimer_.setInterval(400);
    connect(&autosaveTimer_, &QTimer::timeout, this, &ComposerViewModel::flushDraft);
}

ComposerViewModel::~ComposerViewModel()
{
    autosaveTimer_.stop();
    cancelAllImports();
    ingestPool_.waitForDone();
}

void ComposerViewModel::setModelAvailabilityChecker(ModelAvailabilityChecker checker)
{
    modelAvailabilityChecker_ = std::move(checker);
}

void ComposerViewModel::setEnsureChatCallback(EnsureChatCallback callback)
{
    ensureChatCallback_ = std::move(callback);
}

void ComposerViewModel::setAutosaveIntervalMs(int ms)
{
    autosaveTimer_.setInterval(qMax(10, ms));
}

void ComposerViewModel::setPrompt(const QString &text)
{
    if (!canEdit() || draft_.prompt == text)
        return;
    draft_.prompt = text;
    emit promptChanged();
    markDirty();
    recomputeValidation();
}

QString ComposerViewModel::draftStateText() const
{
    if (activeChatId_.isEmpty()) {
        if (!activeProjectId_.isEmpty() && !isReadOnly_)
            return tr("Новый чат");
        return tr("Чат не выбран");
    }
    if (isReadOnly_)
        return tr("Только чтение");
    if (hasConflict_)
        return tr("Конфликт черновика");
    if (!lastSaveError_.isEmpty())
        return tr("Ошибка сохранения");
    if (dirty_)
        return tr("Не сохранено…");
    return tr("Черновик сохранён");
}

void ComposerViewModel::setActiveChat(const QString &chatId)
{
    const domain::ProjectId projectId = chatId.isEmpty() ? QString() : workspace_.projectIdForChat(chatId);
    setActiveContext(projectId, chatId);
}

void ComposerViewModel::setActiveContext(const QString &projectId, const QString &chatId)
{
    if (ensuringChat_)
        return;

    if (projectId == activeProjectId_ && chatId == activeChatId_) {
        const domain::ProjectId pid = !chatId.isEmpty() ? workspace_.projectIdForChat(chatId) : projectId;
        const bool newRo = pid.isEmpty() ? false : workspace_.isProjectReadOnly(pid);
        if (newRo != isReadOnly_) {
            isReadOnly_ = newRo;
            emit chatChanged();
            recomputeValidation();
        }
        return;
    }

    if (!activeChatId_.isEmpty() && dirty_ && !hasConflict_)
        flushDraft();

    autosaveTimer_.stop();
    cancelAllImports();
    errorEntries_.clear();
    pendingRerun_.reset();
    lastSubmittedRevision_ = -1;
    hasConflict_ = false;
    conflictMessage_.clear();
    lastSaveError_.clear();
    ++chatEpoch_;

    activeProjectId_ = projectId;
    activeChatId_ = chatId;

    if (activeChatId_.isEmpty()) {
        isReadOnly_ = activeProjectId_.isEmpty() ? false : workspace_.isProjectReadOnly(activeProjectId_);
        draft_ = {};
        assetsById_.clear();
        missingModelError_.clear();
        dirty_ = false;
        ensureNextTagCounters(draft_);
        emit chatChanged();
        emit promptChanged();
        emit selectionParamsChanged();
        emit draftStateChanged();
        rebuildAttachmentLists();
        rebuildPendingAndErrorLists();
        recomputeValidation();
        return;
    }

    const domain::ProjectId resolvedProject = workspace_.projectIdForChat(activeChatId_);
    if (!resolvedProject.isEmpty())
        activeProjectId_ = resolvedProject;
    isReadOnly_ = activeProjectId_.isEmpty() ? true : workspace_.isProjectReadOnly(activeProjectId_);
    loadDraftForActiveChat();
    emit chatChanged();
    emit promptChanged();
    emit selectionParamsChanged();
    emit draftStateChanged();
    rebuildAttachmentLists();
    rebuildPendingAndErrorLists();
    recomputeValidation();
}

bool ComposerViewModel::ensureActiveChatForPendingDraft()
{
    if (!activeChatId_.isEmpty())
        return true;
    if (activeProjectId_.isEmpty() || isReadOnly_ || !ensureChatCallback_)
        return false;

    const domain::Draft pendingDraft = draft_;
    ensuringChat_ = true;
    const QString newChatId = ensureChatCallback_(activeProjectId_);
    ensuringChat_ = false;

    if (newChatId.isEmpty())
        return false;

    activeChatId_ = newChatId;
    loadDraftForActiveChat();
    draft_.prompt = pendingDraft.prompt;
    if (!pendingDraft.providerId.isEmpty())
        draft_.providerId = pendingDraft.providerId;
    if (!pendingDraft.modelId.isEmpty())
        draft_.modelId = pendingDraft.modelId;
    if (!pendingDraft.mode.isEmpty())
        draft_.mode = pendingDraft.mode;
    if (!pendingDraft.values.isEmpty())
        draft_.values = pendingDraft.values;
    dirty_ = true;
    flushDraft();
    emit chatChanged();
    emit promptChanged();
    emit selectionParamsChanged();
    emit draftStateChanged();
    rebuildAttachmentLists();
    recomputeValidation();
    return true;
}

void ComposerViewModel::loadDraftForActiveChat()
{
    draft_ = {};
    assetsById_.clear();
    missingModelError_.clear();
    dirty_ = false;
    hasConflict_ = false;
    conflictMessage_.clear();

    const QString chatPath = workspace_.chatDir(activeChatId_);
    if (chatPath.isEmpty())
        return;

    const QString draftFile = QDir(chatPath).filePath(QStringLiteral("draft.json"));
    if (QFileInfo::exists(draftFile)) {
        const auto res = chatStore_.loadDraft(activeChatId_);
        if (res.ok()) {
            draft_ = res.value();
        } else {
            lastSaveError_ = res.error().safeMessage;
        }
    }

    ensureNextTagCounters(draft_);
    resolveAssetsForDraft(draft_, assetsById_);

    if (modelAvailabilityChecker_
        && (!draft_.providerId.isEmpty() || !draft_.modelId.isEmpty())
        && !modelAvailabilityChecker_(draft_.providerId, draft_.modelId)) {
        missingModelError_ = tr("Модель «%1 / %2» недоступна. Выберите другую модель явно.")
                                 .arg(draft_.providerId, draft_.modelId);
    }
}

void ComposerViewModel::resolveAssetsForDraft(
    const domain::Draft &draft,
    QHash<QString, AssetMeta> &targetMap)
{
    const QString chatPath = workspace_.chatDir(activeChatId_);
    for (const auto &b : draft.bindings) {
        if (targetMap.contains(b.assetId))
            continue;

        AssetMeta meta;
        const auto existingPath = mediaStore_.resolveAssetPath(b.assetId);
        if (existingPath.ok() && QFileInfo::exists(existingPath.value())) {
            const auto inspected = media::inspectFile(existingPath.value(), media::kDefaultMaxIngestBytes);
            const auto sha = media::computeFileSha256(existingPath.value());
            if (inspected.ok()) {
                meta.asset.id = b.assetId;
                meta.asset.kind = inspected.value().kind;
                meta.asset.relPath = QDir(chatPath).relativeFilePath(existingPath.value());
                meta.asset.originalName = QFileInfo(existingPath.value()).fileName();
                meta.asset.mime = inspected.value().mime;
                meta.asset.bytes = inspected.value().bytes;
                meta.asset.durationMs = inspected.value().durationMs;
                meta.asset.sha256 = sha.ok() ? sha.value() : QString();
                meta.missing = false;
                targetMap.insert(b.assetId, meta);
                requestThumbnailForAsset(b.assetId);
                continue;
            }
        }

        const QString foundPath = findExistingAssetFile(chatPath, b.assetId);
        if (!foundPath.isEmpty()) {
            const auto inspected = media::inspectFile(foundPath, media::kDefaultMaxIngestBytes);
            const auto sha = media::computeFileSha256(foundPath);
            if (inspected.ok()) {
                meta.asset.id = b.assetId;
                meta.asset.kind = inspected.value().kind;
                meta.asset.relPath = QDir(chatPath).relativeFilePath(foundPath);
                meta.asset.originalName = QFileInfo(foundPath).fileName();
                meta.asset.mime = inspected.value().mime;
                meta.asset.bytes = inspected.value().bytes;
                meta.asset.durationMs = inspected.value().durationMs;
                meta.asset.sha256 = sha.ok() ? sha.value() : QString();
                meta.missing = false;
                mediaStore_.registerAsset(activeChatId_, meta.asset);
                targetMap.insert(b.assetId, meta);
                requestThumbnailForAsset(b.assetId);
                continue;
            }
        }

        // Asset file missing on disk — keep binding visible and block submit.
        domain::AssetKind fallbackKind = domain::AssetKind::Image;
        PromptTagParser::parseTagNumber(b.tag, &fallbackKind);
        meta.asset.id = b.assetId;
        meta.asset.kind = fallbackKind;
        meta.asset.originalName = b.assetId;
        meta.missing = true;
        targetMap.insert(b.assetId, meta);
    }
}

QString ComposerViewModel::findExistingAssetFile(
    const QString &chatDir,
    const domain::AssetId &assetId) const
{
    if (chatDir.isEmpty() || assetId.isEmpty())
        return {};
    const QDir assetsDir(QDir(chatDir).filePath(QStringLiteral("assets")));
    if (!assetsDir.exists())
        return {};
    const QFileInfoList entries = assetsDir.entryInfoList(
        {assetId + QStringLiteral(".*")},
        QDir::Files | QDir::NoDotAndDotDot);
    if (entries.isEmpty())
        return {};
    const QString candidate = entries.first().absoluteFilePath();
    if (!domain::isPathWithinRoot(chatDir, candidate))
        return {};
    return candidate;
}

void ComposerViewModel::ensureNextTagCounters(domain::Draft &draft)
{
    for (const auto kind : {domain::AssetKind::Image, domain::AssetKind::Video, domain::AssetKind::Audio}) {
        if (!draft.nextTags.contains(kind) || draft.nextTags.value(kind) < 1)
            draft.nextTags.insert(kind, 1);
    }
    for (const auto &b : draft.bindings) {
        domain::AssetKind kind = domain::AssetKind::Image;
        const int num = PromptTagParser::parseTagNumber(b.tag, &kind);
        if (num > 0 && draft.nextTags.value(kind) <= num)
            draft.nextTags.insert(kind, num + 1);
    }
}

QString ComposerViewModel::allocateNextTag(domain::AssetKind kind)
{
    ensureNextTagCounters(draft_);
    const int num = draft_.nextTags.value(kind, 1);
    draft_.nextTags.insert(kind, num + 1);
    return PromptTagParser::formatTag(kind, num);
}

void ComposerViewModel::compactAndRenumberBindings(const QSet<QString> &removedTags)
{
    QMap<domain::AssetKind, int> counters;
    QMap<QString, QString> oldToNew;

    for (auto &b : draft_.bindings) {
        domain::AssetKind kind = domain::AssetKind::Image;
        const auto ait = assetsById_.constFind(b.assetId);
        if (ait != assetsById_.constEnd())
            kind = ait.value().asset.kind;
        else
            PromptTagParser::parseTagNumber(b.tag, &kind);

        const int nextNum = counters.value(kind, 0) + 1;
        counters.insert(kind, nextNum);
        const QString newTag = PromptTagParser::formatTag(kind, nextNum);
        if (newTag != b.tag)
            oldToNew.insert(b.tag, newTag);
        b.tag = newTag;
    }

    for (const auto kind : {domain::AssetKind::Image, domain::AssetKind::Video, domain::AssetKind::Audio})
        draft_.nextTags.insert(kind, counters.value(kind, 0) + 1);

    const QString rewritten = PromptTagParser::rewriteTagsAfterRemoval(draft_.prompt, removedTags, oldToNew);
    if (rewritten != draft_.prompt) {
        draft_.prompt = rewritten;
        emit promptChanged();
    }
}

void ComposerViewModel::requestThumbnailForAsset(const domain::AssetId &assetId)
{
    const auto it = assetsById_.constFind(assetId);
    if (it == assetsById_.constEnd() || it.value().missing)
        return;

    const quint64 epoch = chatEpoch_;
    if (it.value().asset.kind == domain::AssetKind::Video) {
        const auto pathRes = mediaStore_.resolveAssetPath(assetId);
        if (!pathRes.ok())
            return;
        const QUrl cached = mediaStore_.cachedVideoThumbnail(it.value().asset.sha256, 160);
        if (!cached.isEmpty()) {
            assetsById_[assetId].thumbnailUrl = cached;
            rebuildAttachmentLists();
            return;
        }
        mediaStore_.requestVideoThumbnail(
            pathRes.value(),
            it.value().asset.sha256,
            160,
            [this, assetId, epoch](const QUrl &url) {
                if (epoch != chatEpoch_ || url.isEmpty())
                    return;
                auto mutIt = assetsById_.find(assetId);
                if (mutIt == assetsById_.end())
                    return;
                mutIt.value().thumbnailUrl = url;
                rebuildAttachmentLists();
            });
        return;
    }

    if (it.value().asset.kind != domain::AssetKind::Image)
        return;

    auto future = mediaStore_.thumbnailAsync(assetId, 96);
    auto *watcher = new QFutureWatcher<domain::Result<QUrl>>(this);
    connect(watcher, &QFutureWatcher<domain::Result<QUrl>>::finished, this, [this, watcher, assetId, epoch]() {
        const auto res = watcher->result();
        watcher->deleteLater();
        if (epoch != chatEpoch_ || !res.ok())
            return;
        auto mutIt = assetsById_.find(assetId);
        if (mutIt == assetsById_.end())
            return;
        mutIt.value().thumbnailUrl = res.value();
        rebuildAttachmentLists();
    });
    watcher->setFuture(future);
}

void ComposerViewModel::markDirty()
{
    lastSubmittedRevision_ = -1;
    if (!dirty_) {
        dirty_ = true;
        emit draftStateChanged();
    }
    if (!hasConflict_ && canEdit())
        autosaveTimer_.start();
}

QHash<domain::AssetId, domain::Asset> ComposerViewModel::currentAssetsById() const
{
    QHash<domain::AssetId, domain::Asset> out;
    for (auto it = assetsById_.constBegin(); it != assetsById_.constEnd(); ++it) {
        if (!it.value().missing)
            out.insert(it.key(), it.value().asset);
    }
    return out;
}

void ComposerViewModel::resetSubmittedRevision()
{
    lastSubmittedRevision_ = -1;
}

bool ComposerViewModel::flushDraft()
{
    autosaveTimer_.stop();
    if (activeChatId_.isEmpty() || isReadOnly_)
        return false;
    if (!dirty_)
        return !hasConflict_;
    if (hasConflict_)
        return false;

    const auto res = chatStore_.saveDraft(activeChatId_, draft_.revision, draft_);
    if (!res.ok()) {
        if (res.error().code == domain::ErrorCode::Conflict) {
            hasConflict_ = true;
            conflictMessage_ = tr("Черновик изменён на диске. Новая версия не перезаписана.");
        } else {
            lastSaveError_ = res.error().safeMessage;
        }
        emit draftStateChanged();
        recomputeValidation();
        return false;
    }

    draft_.revision = res.value();
    dirty_ = false;
    lastSaveError_.clear();
    emit draftStateChanged();
    recomputeValidation();
    return true;
}

void ComposerViewModel::reloadFromDisk()
{
    if (activeChatId_.isEmpty())
        return;
    autosaveTimer_.stop();
    loadDraftForActiveChat();
    lastSaveError_.clear();
    emit promptChanged();
    emit selectionParamsChanged();
    emit draftStateChanged();
    rebuildAttachmentLists();
    recomputeValidation();
}

void ComposerViewModel::attachFiles(const QStringList &pathsOrUrls)
{
    if (!canEdit())
        return;
    if (!ensureActiveChatForPendingDraft())
        return;

    for (const QString &raw : pathsOrUrls) {
        const QString sourcePath = normalizeLocalPath(raw);
        if (sourcePath.isEmpty())
            continue;
        const QString fileName = media::sanitizeOriginalFileName(QFileInfo(sourcePath).fileName());
        const QString importId = ids_.nextId();
        auto cancelFlag = std::make_shared<std::atomic<bool>>(false);
        activeImports_.append({importId, fileName, activeChatId_, cancelFlag});
        startImportWorker(
            importId, activeChatId_, fileName, sourcePath, {}, cancelFlag,
            domain::InputRole::Reference, framesModeActive_);
    }
    rebuildPendingAndErrorLists();
}

void ComposerViewModel::attachFileToFrameSlot(const QString &roleStr, const QString &pathOrUrl)
{
    if (!canEdit())
        return;
    if (!ensureActiveChatForPendingDraft())
        return;

    const domain::InputRole role = roleFromString(roleStr);
    if (role != domain::InputRole::FirstFrame && role != domain::InputRole::LastFrame)
        return;

    const QString sourcePath = normalizeLocalPath(pathOrUrl);
    if (sourcePath.isEmpty())
        return;
    const QString fileName = media::sanitizeOriginalFileName(QFileInfo(sourcePath).fileName());
    const QString importId = ids_.nextId();
    auto cancelFlag = std::make_shared<std::atomic<bool>>(false);
    activeImports_.append({importId, fileName, activeChatId_, cancelFlag});
    startImportWorker(importId, activeChatId_, fileName, sourcePath, {}, cancelFlag, role, true);
    rebuildPendingAndErrorLists();
}

bool ComposerViewModel::swapFrameSlots()
{
    if (!canEdit())
        return false;
    bool changed = false;
    for (auto &b : draft_.bindings) {
        if (b.role == domain::InputRole::FirstFrame) {
            b.role = domain::InputRole::LastFrame;
            changed = true;
        } else if (b.role == domain::InputRole::LastFrame) {
            b.role = domain::InputRole::FirstFrame;
            changed = true;
        }
    }
    if (!changed)
        return false;

    std::stable_sort(draft_.bindings.begin(), draft_.bindings.end(), [](const domain::Binding &a, const domain::Binding &b) {
        auto rank = [](domain::InputRole r) {
            if (r == domain::InputRole::FirstFrame)
                return 0;
            if (r == domain::InputRole::LastFrame)
                return 1;
            return 2;
        };
        return rank(a.role) < rank(b.role);
    });
    compactAndRenumberBindings({});
    rebuildAttachmentLists();
    markDirty();
    recomputeValidation();
    return true;
}

bool ComposerViewModel::clearFrameSlot(const QString &roleStr)
{
    if (!canEdit())
        return false;
    const domain::InputRole role = roleFromString(roleStr);
    QSet<QString> removedTags;
    for (int i = draft_.bindings.size() - 1; i >= 0; --i) {
        if (draft_.bindings.at(i).role == role) {
            removedTags.insert(draft_.bindings.at(i).tag);
            draft_.bindings.removeAt(i);
        }
    }
    if (removedTags.isEmpty())
        return false;
    compactAndRenumberBindings(removedTags);
    rebuildAttachmentLists();
    markDirty();
    recomputeValidation();
    return true;
}

void ComposerViewModel::syncFramesMode(bool isFramesMode)
{
    if (framesModeActive_ == isFramesMode && !isFramesMode)
        return;
    framesModeActive_ = isFramesMode;

    if (draft_.bindings.isEmpty()) {
        rebuildAttachmentLists();
        return;
    }

    if (isFramesMode) {
        QList<domain::Binding> kept;
        QSet<QString> removedTags;
        int imgCount = 0;
        for (auto b : draft_.bindings) {
            domain::AssetKind kind = domain::AssetKind::Image;
            const auto ait = assetsById_.constFind(b.assetId);
            if (ait != assetsById_.constEnd())
                kind = ait.value().asset.kind;
            else
                PromptTagParser::parseTagNumber(b.tag, &kind);

            if (kind == domain::AssetKind::Image && imgCount < 2) {
                b.role = (imgCount == 0) ? domain::InputRole::FirstFrame : domain::InputRole::LastFrame;
                kept.append(b);
                ++imgCount;
            } else {
                removedTags.insert(b.tag);
            }
        }
        if (removedTags.isEmpty() && kept.size() == draft_.bindings.size()) {
            bool rolesChanged = false;
            for (int i = 0; i < kept.size(); ++i) {
                if (kept[i].role != draft_.bindings[i].role)
                    rolesChanged = true;
            }
            if (!rolesChanged)
                return;
        }
        draft_.bindings = std::move(kept);
        compactAndRenumberBindings(removedTags);
    } else {
        bool rolesChanged = false;
        for (auto &b : draft_.bindings) {
            if (b.role == domain::InputRole::FirstFrame || b.role == domain::InputRole::LastFrame) {
                b.role = domain::InputRole::Reference;
                rolesChanged = true;
            }
        }
        if (!rolesChanged)
            return;
    }

    rebuildAttachmentLists();
    if (canEdit())
        markDirty();
    recomputeValidation();
}

void ComposerViewModel::startImportWorker(
    const QString &importId,
    const QString &chatId,
    const QString &fileName,
    const QString &sourcePath,
    const QByteArray &inlinePngBytes,
    const std::shared_ptr<std::atomic<bool>> &cancelFlag,
    domain::InputRole targetRole,
    bool restrictToImage)
{
    const QString chatPath = workspace_.chatDir(chatId);
    const domain::ProjectId projectId = workspace_.projectIdForChat(chatId);
    const QString projectRoot = workspace_.projectRoot(projectId);
    const QString assetId = ids_.nextId();
    const quint64 epoch = chatEpoch_;

    auto *watcher = new QFutureWatcher<IngestWorkerResult>(this);
    connect(watcher, &QFutureWatcher<IngestWorkerResult>::finished, this, [this, watcher, importId, chatId, fileName, epoch, targetRole, restrictToImage]() {
        const IngestWorkerResult result = watcher->result();
        watcher->deleteLater();

        for (int i = 0; i < activeImports_.size(); ++i) {
            if (activeImports_.at(i).id == importId) {
                activeImports_.removeAt(i);
                break;
            }
        }

        if (epoch != chatEpoch_ || chatId != activeChatId_) {
            rebuildPendingAndErrorLists();
            return;
        }

        if (result.cancelled) {
            rebuildPendingAndErrorLists();
            return;
        }

        if (!result.ok) {
            errorEntries_.append({ids_.nextId(), fileName, result.error.safeMessage});
            rebuildPendingAndErrorLists();
            return;
        }

        if (restrictToImage && result.asset.kind != domain::AssetKind::Image) {
            errorEntries_.append({ids_.nextId(), fileName, tr("В режиме кадров поддерживаются только изображения.")});
            rebuildPendingAndErrorLists();
            return;
        }

        mediaStore_.registerAsset(chatId, result.asset);
        AssetMeta meta;
        meta.asset = result.asset;
        meta.missing = false;
        assetsById_.insert(result.asset.id, meta);

        domain::InputRole effectiveRole = targetRole;
        QSet<QString> removedTags;
        if (effectiveRole == domain::InputRole::Reference && framesModeActive_) {
            bool hasFirst = false;
            bool hasLast = false;
            for (const auto &existing : draft_.bindings) {
                if (existing.role == domain::InputRole::FirstFrame)
                    hasFirst = true;
                else if (existing.role == domain::InputRole::LastFrame)
                    hasLast = true;
            }
            if (!hasFirst)
                effectiveRole = domain::InputRole::FirstFrame;
            else if (!hasLast)
                effectiveRole = domain::InputRole::LastFrame;
            else
                effectiveRole = domain::InputRole::LastFrame;
        }

        if (effectiveRole == domain::InputRole::FirstFrame || effectiveRole == domain::InputRole::LastFrame) {
            for (int i = draft_.bindings.size() - 1; i >= 0; --i) {
                if (draft_.bindings.at(i).role == effectiveRole) {
                    removedTags.insert(draft_.bindings.at(i).tag);
                    draft_.bindings.removeAt(i);
                }
            }
        }

        domain::Binding b;
        b.tag = allocateNextTag(result.asset.kind);
        b.assetId = result.asset.id;
        b.role = effectiveRole;
        draft_.bindings.append(b);

        if (effectiveRole == domain::InputRole::FirstFrame || effectiveRole == domain::InputRole::LastFrame) {
            std::stable_sort(draft_.bindings.begin(), draft_.bindings.end(), [](const domain::Binding &a, const domain::Binding &c) {
                auto rank = [](domain::InputRole r) {
                    if (r == domain::InputRole::FirstFrame)
                        return 0;
                    if (r == domain::InputRole::LastFrame)
                        return 1;
                    return 2;
                };
                return rank(a.role) < rank(c.role);
            });
            compactAndRenumberBindings(removedTags);
        }

        if (result.asset.kind == domain::AssetKind::Image || result.asset.kind == domain::AssetKind::Video)
            requestThumbnailForAsset(result.asset.id);

        rebuildPendingAndErrorLists();
        rebuildAttachmentLists();
        markDirty();
        recomputeValidation();
    });

    auto future = QtConcurrent::run(
        &ingestPool_,
        [chatPath, projectRoot, assetId, fileName, sourcePath, inlinePngBytes, cancelFlag]() -> IngestWorkerResult {
            IngestWorkerResult out;
            if (cancelFlag && cancelFlag->load()) {
                out.cancelled = true;
                return out;
            }
            const QString assetsDir = QDir(chatPath).filePath(QStringLiteral("assets"));
            if (!QDir().mkpath(assetsDir)
                || !domain::isPathWithinRoot(projectRoot, assetsDir)
                || domain::containsSymlinkEscape(projectRoot, assetsDir)) {
                out.error = domain::Error{
                    domain::ErrorCode::PermissionDenied,
                    std::nullopt,
                    QStringLiteral("Не удалось безопасно сохранить файл в папку чата."),
                    domain::RetryKind::Never,
                };
                return out;
            }

            if (!inlinePngBytes.isEmpty()) {
                const auto inspectRes = media::inspectBytes(inlinePngBytes, media::kDefaultMaxIngestBytes);
                if (!inspectRes.ok()) {
                    out.error = inspectRes.error();
                    return out;
                }
                const QString fileOnDisk = QStringLiteral("%1.%2").arg(assetId, inspectRes.value().extension);
                const QString targetPath = QDir(assetsDir).filePath(fileOnDisk);
                const auto writeRes = media::writeBytesAtomic(inlinePngBytes, targetPath, false);
                if (!writeRes.ok()) {
                    out.error = writeRes.error();
                    return out;
                }
                if (cancelFlag && cancelFlag->load()) {
                    QFile::remove(targetPath);
                    out.cancelled = true;
                    return out;
                }
                out.ok = true;
                out.asset.id = assetId;
                out.asset.kind = inspectRes.value().kind;
                out.asset.relPath = QStringLiteral("assets/%1").arg(fileOnDisk);
                out.asset.originalName = fileName;
                out.asset.mime = inspectRes.value().mime;
                out.asset.bytes = writeRes.value().bytes;
                out.asset.sha256 = writeRes.value().sha256;
                out.asset.durationMs = inspectRes.value().durationMs;
                return out;
            }

            const auto inspectRes = media::inspectFile(sourcePath, media::kDefaultMaxIngestBytes);
            if (!inspectRes.ok()) {
                out.error = inspectRes.error();
                return out;
            }
            const QString fileOnDisk = QStringLiteral("%1.%2").arg(assetId, inspectRes.value().extension);
            const QString targetPath = QDir(assetsDir).filePath(fileOnDisk);
            const auto copyRes = media::copyFileAtomic(sourcePath, targetPath, false, cancelFlag.get());
            if (!copyRes.ok()) {
                if (cancelFlag && cancelFlag->load()) {
                    out.cancelled = true;
                    return out;
                }
                out.error = copyRes.error();
                return out;
            }
            out.ok = true;
            out.asset.id = assetId;
            out.asset.kind = inspectRes.value().kind;
            out.asset.relPath = QStringLiteral("assets/%1").arg(fileOnDisk);
            out.asset.originalName = fileName;
            out.asset.mime = inspectRes.value().mime;
            out.asset.bytes = copyRes.value().bytes;
            out.asset.sha256 = copyRes.value().sha256;
            out.asset.durationMs = inspectRes.value().durationMs;
            return out;
        });

    watcher->setFuture(future);
}

void ComposerViewModel::cancelImport(const QString &importId)
{
    for (auto &entry : activeImports_) {
        if (entry.id == importId && entry.cancelFlag) {
            entry.cancelFlag->store(true);
            return;
        }
    }
}

void ComposerViewModel::cancelAllImports()
{
    for (auto &entry : activeImports_) {
        if (entry.cancelFlag)
            entry.cancelFlag->store(true);
    }
}

void ComposerViewModel::dismissImportError(const QString &errorId)
{
    for (int i = 0; i < errorEntries_.size(); ++i) {
        if (errorEntries_.at(i).id == errorId) {
            errorEntries_.removeAt(i);
            rebuildPendingAndErrorLists();
            return;
        }
    }
}

bool ComposerViewModel::clipboardHasImage() const
{
    const QClipboard *cb = QGuiApplication::clipboard();
    return cb && !cb->image().isNull();
}

bool ComposerViewModel::pasteImageFromClipboard()
{
    if (!canEdit())
        return false;
    if (!ensureActiveChatForPendingDraft())
        return false;
    const QClipboard *cb = QGuiApplication::clipboard();
    if (!cb)
        return false;
    const QImage img = cb->image();
    if (img.isNull())
        return false;

    QByteArray pngBytes;
    QBuffer buffer(&pngBytes);
    buffer.open(QIODevice::WriteOnly);
    if (!img.save(&buffer, "PNG"))
        return false;

    const QString fileName = QStringLiteral("clipboard.png");
    const QString importId = ids_.nextId();
    auto cancelFlag = std::make_shared<std::atomic<bool>>(false);
    activeImports_.append({importId, fileName, activeChatId_, cancelFlag});
    startImportWorker(importId, activeChatId_, fileName, {}, pngBytes, cancelFlag);
    rebuildPendingAndErrorLists();
    return true;
}

bool ComposerViewModel::removeAttachment(const QString &tag)
{
    if (!canEdit())
        return false;
    for (int i = 0; i < draft_.bindings.size(); ++i) {
        if (draft_.bindings.at(i).tag == tag) {
            draft_.bindings.removeAt(i);
            compactAndRenumberBindings({tag});
            rebuildAttachmentLists();
            markDirty();
            recomputeValidation();
            return true;
        }
    }
    return false;
}

bool ComposerViewModel::clearDraft()
{
    if (!canEdit())
        return false;

    const bool hasAnything = !draft_.prompt.isEmpty()
                             || !draft_.bindings.isEmpty()
                             || !assetsById_.isEmpty()
                             || !activeImports_.isEmpty()
                             || !errorEntries_.isEmpty();
    if (!hasAnything)
        return false;

    cancelAllImports();
    activeImports_.clear();
    errorEntries_.clear();
    draft_.prompt.clear();
    draft_.bindings.clear();
    assetsById_.clear();

    for (const auto kind : {domain::AssetKind::Image, domain::AssetKind::Video, domain::AssetKind::Audio})
        draft_.nextTags.insert(kind, 1);

    rebuildPendingAndErrorLists();
    rebuildAttachmentLists();
    emit promptChanged();
    markDirty();
    recomputeValidation();
    return true;
}

bool ComposerViewModel::setAttachmentRole(const QString &tag, const QString &roleStr)
{
    if (!canEdit())
        return false;
    const domain::InputRole newRole = roleFromString(roleStr);
    bool found = false;
    for (const auto &b : draft_.bindings) {
        if (b.tag == tag) {
            found = true;
            break;
        }
    }
    if (!found)
        return false;

    for (auto &b : draft_.bindings) {
        if (b.tag == tag) {
            b.role = newRole;
        } else if ((newRole == domain::InputRole::FirstFrame || newRole == domain::InputRole::LastFrame)
                   && b.role == newRole) {
            b.role = domain::InputRole::Reference;
        }
    }

    rebuildAttachmentLists();
    markDirty();
    return true;
}

void ComposerViewModel::removeBrokenTagFromPrompt(const QString &tag)
{
    if (!canEdit())
        return;
    const QString updated = PromptTagParser::removeTagReferences(draft_.prompt, tag);
    if (updated != draft_.prompt) {
        draft_.prompt = updated;
        emit promptChanged();
        markDirty();
    }
    recomputeValidation();
}

void ComposerViewModel::replaceBrokenTagInPrompt(const QString &oldTag, const QString &newTag)
{
    if (!canEdit() || newTag.isEmpty())
        return;
    const QString updated = PromptTagParser::replaceTagReferences(draft_.prompt, oldTag, newTag);
    if (updated != draft_.prompt) {
        draft_.prompt = updated;
        emit promptChanged();
        markDirty();
    }
    recomputeValidation();
}

QString ComposerViewModel::firstTagForKind(const QString &kindStr) const
{
    for (const auto &b : draft_.bindings) {
        domain::AssetKind kind = domain::AssetKind::Image;
        if (PromptTagParser::parseTagNumber(b.tag, &kind) > 0 && kindToString(kind) == kindStr)
            return b.tag;
    }
    return {};
}

QVariantMap ComposerViewModel::autocompleteForCursor(const QString &text, int cursorPos) const
{
    QVariantMap out;
    const AutocompleteContext ctx = PromptTagParser::detectAutocomplete(text, cursorPos);
    if (!ctx.active) {
        out.insert(QStringLiteral("active"), false);
        out.insert(QStringLiteral("suggestions"), QVariantList{});
        return out;
    }

    QVariantList suggestions;
    for (const auto &b : draft_.bindings) {
        const QString bare = b.tag.mid(1);
        if (ctx.prefix.isEmpty() || bare.startsWith(ctx.prefix, Qt::CaseInsensitive)) {
            const AssetMeta meta = assetsById_.value(b.assetId);
            domain::AssetKind kind = meta.asset.kind;
            if (meta.asset.id.isEmpty())
                PromptTagParser::parseTagNumber(b.tag, &kind);
            QVariantMap item;
            item.insert(QStringLiteral("tag"), b.tag);
            item.insert(QStringLiteral("name"), meta.asset.originalName);
            item.insert(QStringLiteral("kind"), kindToString(kind));
            item.insert(QStringLiteral("thumbnailUrl"), meta.thumbnailUrl.toString());
            suggestions.append(item);
        }
    }
    out.insert(QStringLiteral("active"), !suggestions.isEmpty());
    out.insert(QStringLiteral("triggerPos"), ctx.triggerPos);
    out.insert(QStringLiteral("prefix"), ctx.prefix);
    out.insert(QStringLiteral("suggestions"), suggestions);
    return out;
}

void ComposerViewModel::updateModelSelection(
    const QString &providerId,
    const QString &modelId,
    const QString &mode,
    const QVariantMap &values)
{
    if (draft_.providerId == providerId
        && draft_.modelId == modelId
        && draft_.mode == mode
        && draft_.values == values) {
        return;
    }
    draft_.providerId = providerId;
    draft_.modelId = modelId;
    draft_.mode = mode;
    draft_.values = values;
    missingModelError_.clear();
    emit selectionParamsChanged();
    if (canEdit())
        markDirty();
    recomputeValidation();
}

QVariantMap ComposerViewModel::prepareRerunFromSnapshot(const domain::RequestSnapshot &snapshot)
{
    QVariantMap result;
    if (!canEdit()) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("needsConfirmation"), false);
        return result;
    }

    // R04: build complete candidate draft without touching current draft_.
    PendingRerun candidate;
    candidate.draft.revision = draft_.revision;
    candidate.draft.prompt = snapshot.prompt;
    candidate.draft.bindings = snapshot.bindings;
    candidate.draft.providerId = snapshot.providerId;
    candidate.draft.modelId = snapshot.modelId;
    candidate.draft.mode = snapshot.mode;
    candidate.draft.values = snapshot.values;
    ensureNextTagCounters(candidate.draft);

    QHash<QString, domain::Asset> snapshotAssetsById;
    for (const auto &a : snapshot.assets)
        snapshotAssetsById.insert(a.id, a);

    QStringList missingFiles;
    const QString chatPath = workspace_.chatDir(activeChatId_);
    for (const auto &b : candidate.draft.bindings) {
        AssetMeta meta;
        const domain::Asset snapAsset = snapshotAssetsById.value(b.assetId);
        meta.asset = snapAsset;
        if (meta.asset.id.isEmpty()) {
            domain::AssetKind k = domain::AssetKind::Image;
            PromptTagParser::parseTagNumber(b.tag, &k);
            meta.asset.id = b.assetId;
            meta.asset.kind = k;
            meta.asset.originalName = b.assetId;
        }
        const QString expectedPath = !meta.asset.relPath.isEmpty()
                                         ? QDir(chatPath).filePath(meta.asset.relPath)
                                         : findExistingAssetFile(chatPath, b.assetId);
        if (expectedPath.isEmpty() || !QFileInfo::exists(expectedPath)) {
            meta.missing = true;
            missingFiles.append(meta.asset.originalName.isEmpty() ? b.tag : meta.asset.originalName);
        } else {
            meta.missing = false;
            mediaStore_.registerAsset(activeChatId_, meta.asset);
        }
        candidate.assets.insert(b.assetId, meta);
    }

    if (modelAvailabilityChecker_
        && !snapshot.modelId.isEmpty()
        && !modelAvailabilityChecker_(snapshot.providerId, snapshot.modelId)) {
        candidate.missingModelError = tr("Модель «%1 / %2» больше недоступна. Выберите другую модель явно.")
                                          .arg(snapshot.providerId, snapshot.modelId);
    }

    const bool hasExistingContent = !draft_.prompt.trimmed().isEmpty() || !draft_.bindings.isEmpty();
    pendingRerun_ = std::move(candidate);

    result.insert(QStringLiteral("ok"), true);
    result.insert(QStringLiteral("needsConfirmation"), hasExistingContent);
    result.insert(QStringLiteral("missingFiles"), missingFiles);
    result.insert(QStringLiteral("missingModel"), pendingRerun_->missingModelError);

    if (hasExistingContent) {
        emit rerunConfirmationRequested();
    } else {
        applyPendingRerun();
    }
    return result;
}

QVariantMap ComposerViewModel::prepareRerunFromEntry(const QString &requestId)
{
    if (activeChatId_.isEmpty() || requestId.isEmpty())
        return {{QStringLiteral("ok"), false}};

    const auto pageRes = chatStore_.page(activeChatId_, std::nullopt, 500);
    if (!pageRes.ok())
        return {{QStringLiteral("ok"), false}};

    for (const auto &entry : pageRes.value()) {
        if (entry.request.requestId == requestId)
            return prepareRerunFromSnapshot(entry.request);
    }
    return {{QStringLiteral("ok"), false}};
}

bool ComposerViewModel::applyPendingRerun()
{
    if (!pendingRerun_.has_value())
        return false;

    const PendingRerun applied = std::move(*pendingRerun_);
    pendingRerun_.reset();

    draft_.prompt = applied.draft.prompt;
    draft_.bindings = applied.draft.bindings;
    draft_.nextTags = applied.draft.nextTags;
    draft_.providerId = applied.draft.providerId;
    draft_.modelId = applied.draft.modelId;
    draft_.mode = applied.draft.mode;
    draft_.values = applied.draft.values;
    assetsById_ = applied.assets;
    missingModelError_ = applied.missingModelError;

    for (auto it = assetsById_.constBegin(); it != assetsById_.constEnd(); ++it) {
        if (!it.value().missing
            && (it.value().asset.kind == domain::AssetKind::Image || it.value().asset.kind == domain::AssetKind::Video)) {
            requestThumbnailForAsset(it.key());
        }
    }

    emit promptChanged();
    emit selectionParamsChanged();
    rebuildAttachmentLists();
    markDirty();
    recomputeValidation();
    return true;
}

void ComposerViewModel::cancelPendingRerun()
{
    pendingRerun_.reset();
}

bool ComposerViewModel::requestSubmit()
{
    if (!canSubmit_)
        return false;
    if (!ensureActiveChatForPendingDraft())
        return false;
    if (dirty_ && !flushDraft())
        return false;
    if (lastSubmittedRevision_ == draft_.revision && !dirty_)
        return false;

    lastSubmittedRevision_ = draft_.revision;
    emit submitRequested(activeChatId_, draft_.revision);
    return true;
}

void ComposerViewModel::rebuildAttachmentLists()
{
    imageAttachments_.clear();
    videoAttachments_.clear();
    audioAttachments_.clear();
    allAttachments_.clear();
    firstFrameAttachment_.clear();
    lastFrameAttachment_.clear();

    for (const auto &b : draft_.bindings) {
        const AssetMeta meta = assetsById_.value(b.assetId);
        domain::AssetKind kind = meta.asset.kind;
        if (meta.asset.id.isEmpty())
            PromptTagParser::parseTagNumber(b.tag, &kind);

        const QString sizeStr = formatByteSize(meta.asset.bytes);
        const QString durStr = meta.asset.durationMs.has_value()
                                   ? formatDuration(*meta.asset.durationMs)
                                   : QString();
        QString tooltip;
        if (meta.missing) {
            tooltip = tr("%1 · Файл отсутствует на диске").arg(meta.asset.originalName);
        } else {
            tooltip = durStr.isEmpty()
                          ? QStringLiteral("%1 · %2").arg(meta.asset.originalName, sizeStr)
                          : QStringLiteral("%1 · %2 · %3").arg(meta.asset.originalName, sizeStr, durStr);
        }

        QVariantMap item;
        item.insert(QStringLiteral("tag"), b.tag);
        item.insert(QStringLiteral("assetId"), b.assetId);
        item.insert(QStringLiteral("kind"), kindToString(kind));
        item.insert(QStringLiteral("role"), roleToString(b.role));
        item.insert(QStringLiteral("originalName"), meta.asset.originalName);
        item.insert(QStringLiteral("formattedSize"), sizeStr);
        item.insert(QStringLiteral("formattedDuration"), durStr);
        item.insert(QStringLiteral("tooltipText"), tooltip);
        item.insert(QStringLiteral("thumbnailUrl"), meta.thumbnailUrl.toString());
        item.insert(QStringLiteral("missing"), meta.missing);

        if (kind == domain::AssetKind::Image)
            imageAttachments_.append(item);
        else if (kind == domain::AssetKind::Video)
            videoAttachments_.append(item);
        else
            audioAttachments_.append(item);

        if (b.role == domain::InputRole::FirstFrame)
            firstFrameAttachment_ = item;
        else if (b.role == domain::InputRole::LastFrame)
            lastFrameAttachment_ = item;
    }

    // Strict grouped order in a single horizontal carousel: Images -> Video -> Audio.
    allAttachments_.append(imageAttachments_);
    allAttachments_.append(videoAttachments_);
    allAttachments_.append(audioAttachments_);

    emit attachmentsChanged();
}

void ComposerViewModel::rebuildPendingAndErrorLists()
{
    pendingImports_.clear();
    for (const auto &p : activeImports_) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), p.id);
        item.insert(QStringLiteral("fileName"), p.fileName);
        pendingImports_.append(item);
    }

    importErrors_.clear();
    for (const auto &e : errorEntries_) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), e.id);
        item.insert(QStringLiteral("fileName"), e.fileName);
        item.insert(QStringLiteral("message"), e.message);
        importErrors_.append(item);
    }
    emit attachmentsChanged();
}

void ComposerViewModel::recomputeValidation()
{
    QSet<QString> attachedTags;
    QVariantList missing;
    for (const auto &b : draft_.bindings) {
        attachedTags.insert(b.tag);
        const AssetMeta meta = assetsById_.value(b.assetId);
        if (meta.missing) {
            QVariantMap m;
            m.insert(QStringLiteral("tag"), b.tag);
            m.insert(QStringLiteral("name"), meta.asset.originalName);
            missing.append(m);
        }
    }

    brokenTags_ = PromptTagParser::findBrokenTags(draft_.prompt, attachedTags);
    missingAttachments_ = std::move(missing);

    QString reason;
    if (!canEdit()) {
        reason = activeProjectId_.isEmpty() ? tr("Выберите или создайте проект") : tr("Проект открыт только для чтения");
    } else if (hasConflict_) {
        reason = tr("Разрешите конфликт черновика перед отправкой");
    } else if (!missingModelError_.isEmpty()) {
        reason = missingModelError_;
    } else if (!missingAttachments_.isEmpty()) {
        reason = tr("Отсутствуют файлы вложений (%1)").arg(missingAttachments_.size());
    } else if (!brokenTags_.isEmpty()) {
        reason = tr("Исправьте удалённые ссылки: %1").arg(brokenTags_.join(QStringLiteral(", ")));
    } else if (draft_.prompt.trimmed().isEmpty() && draft_.bindings.isEmpty()) {
        reason = tr("Введите запрос или прикрепите файл");
    }

    submitBlockReason_ = reason;
    canSubmit_ = reason.isEmpty();
    emit validationChanged();
}

QString ComposerViewModel::normalizeLocalPath(const QString &pathOrUrl)
{
    const QString trimmed = pathOrUrl.trimmed();
    if (trimmed.isEmpty())
        return {};
    if (trimmed.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
        const QUrl url(trimmed);
        if (url.isLocalFile())
            return QDir::cleanPath(url.toLocalFile());
    }
    return QDir::cleanPath(trimmed);
}

QString ComposerViewModel::formatByteSize(qint64 bytes)
{
    if (bytes < 0)
        bytes = 0;
    if (bytes < 1024)
        return tr("%1 Б").arg(bytes);
    const double kb = static_cast<double>(bytes) / 1024.0;
    if (kb < 1024.0)
        return tr("%1 КБ").arg(QString::number(kb, 'f', 1));
    const double mb = kb / 1024.0;
    return tr("%1 МБ").arg(QString::number(mb, 'f', 1));
}

QString ComposerViewModel::formatDuration(qint64 durationMs)
{
    if (durationMs <= 0)
        return {};
    const qint64 totalSec = durationMs / 1000;
    const qint64 min = totalSec / 60;
    const qint64 sec = totalSec % 60;
    if (min > 0)
        return QStringLiteral("%1:%2").arg(min).arg(sec, 2, 10, QLatin1Char('0'));
    return tr("%1 с").arg(QString::number(static_cast<double>(durationMs) / 1000.0, 'f', 1));
}

}  // namespace gladmediagen::presentation
