#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <atomic>
#include <functional>
#include <memory>
#include <optional>

#include "domain/ChatTypes.h"
#include "domain/Ids.h"
#include "domain/MediaTypes.h"

namespace gladmediagen::storage {
class WorkspaceStore;
class ChatStore;
}

namespace gladmediagen::media {
class MediaStore;
}

namespace gladmediagen::presentation {

class ComposerViewModel final : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString activeChatId READ activeChatId NOTIFY chatChanged)
    Q_PROPERTY(bool canEdit READ canEdit NOTIFY chatChanged)
    Q_PROPERTY(QString prompt READ prompt WRITE setPrompt NOTIFY promptChanged)
    Q_PROPERTY(qint64 draftRevision READ draftRevision NOTIFY draftStateChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY draftStateChanged)
    Q_PROPERTY(bool hasConflict READ hasConflict NOTIFY draftStateChanged)
    Q_PROPERTY(QString conflictMessage READ conflictMessage NOTIFY draftStateChanged)
    Q_PROPERTY(QString draftStateText READ draftStateText NOTIFY draftStateChanged)

    Q_PROPERTY(QVariantList imageAttachments READ imageAttachments NOTIFY attachmentsChanged)
    Q_PROPERTY(QVariantList videoAttachments READ videoAttachments NOTIFY attachmentsChanged)
    Q_PROPERTY(QVariantList audioAttachments READ audioAttachments NOTIFY attachmentsChanged)
    Q_PROPERTY(QVariantList allAttachments READ allAttachments NOTIFY attachmentsChanged)
    Q_PROPERTY(QVariantMap firstFrameAttachment READ firstFrameAttachment NOTIFY attachmentsChanged)
    Q_PROPERTY(QVariantMap lastFrameAttachment READ lastFrameAttachment NOTIFY attachmentsChanged)
    Q_PROPERTY(QVariantList pendingImports READ pendingImports NOTIFY attachmentsChanged)
    Q_PROPERTY(QVariantList importErrors READ importErrors NOTIFY attachmentsChanged)

    Q_PROPERTY(QStringList brokenTags READ brokenTags NOTIFY validationChanged)
    Q_PROPERTY(QVariantList missingAttachments READ missingAttachments NOTIFY validationChanged)
    Q_PROPERTY(QString missingModelError READ missingModelError NOTIFY validationChanged)
    Q_PROPERTY(bool canSubmit READ canSubmit NOTIFY validationChanged)
    Q_PROPERTY(QString submitBlockReason READ submitBlockReason NOTIFY validationChanged)

    Q_PROPERTY(QString selectedProviderId READ selectedProviderId NOTIFY selectionParamsChanged)
    Q_PROPERTY(QString selectedModelId READ selectedModelId NOTIFY selectionParamsChanged)
    Q_PROPERTY(QString selectedMode READ selectedMode NOTIFY selectionParamsChanged)
    Q_PROPERTY(QVariantMap parameterValues READ parameterValues NOTIFY selectionParamsChanged)

public:
    using ModelAvailabilityChecker = std::function<bool(const QString &providerId, const QString &modelId)>;
    using EnsureChatCallback = std::function<QString(const QString &projectId)>;

    ComposerViewModel(
        storage::WorkspaceStore &workspace,
        storage::ChatStore &chatStore,
        media::MediaStore &mediaStore,
        domain::IIdGenerator &ids,
        QObject *parent = nullptr);
    ~ComposerViewModel() override;

    void setModelAvailabilityChecker(ModelAvailabilityChecker checker);
    void setEnsureChatCallback(EnsureChatCallback callback);
    void setAutosaveIntervalMs(int ms);

    QString activeChatId() const { return activeChatId_; }
    QString activeProjectId() const { return activeProjectId_; }
    bool canEdit() const { return (!activeChatId_.isEmpty() || !activeProjectId_.isEmpty()) && !isReadOnly_; }
    QString prompt() const { return draft_.prompt; }
    void setPrompt(const QString &text);
    qint64 draftRevision() const { return draft_.revision; }
    bool dirty() const { return dirty_; }
    bool hasConflict() const { return hasConflict_; }
    QString conflictMessage() const { return conflictMessage_; }
    QString draftStateText() const;

    QVariantList imageAttachments() const { return imageAttachments_; }
    QVariantList videoAttachments() const { return videoAttachments_; }
    QVariantList audioAttachments() const { return audioAttachments_; }
    QVariantList allAttachments() const { return allAttachments_; }
    QVariantMap firstFrameAttachment() const { return firstFrameAttachment_; }
    QVariantMap lastFrameAttachment() const { return lastFrameAttachment_; }
    QVariantList pendingImports() const { return pendingImports_; }
    QVariantList importErrors() const { return importErrors_; }

    QStringList brokenTags() const { return brokenTags_; }
    QVariantList missingAttachments() const { return missingAttachments_; }
    QString missingModelError() const { return missingModelError_; }
    bool canSubmit() const { return canSubmit_; }
    QString submitBlockReason() const { return submitBlockReason_; }

    QString selectedProviderId() const { return draft_.providerId; }
    QString selectedModelId() const { return draft_.modelId; }
    QString selectedMode() const { return draft_.mode; }
    QVariantMap parameterValues() const { return draft_.values; }

    domain::Draft currentDraft() const { return draft_; }
    QHash<domain::AssetId, domain::Asset> currentAssetsById() const;
    int activeImportCount() const { return activeImports_.size(); }
    Q_INVOKABLE void resetSubmittedRevision();

    Q_INVOKABLE void setActiveChat(const QString &chatId);
    Q_INVOKABLE void setActiveContext(const QString &projectId, const QString &chatId);
    Q_INVOKABLE void syncFramesMode(bool isFramesMode);
    Q_INVOKABLE bool flushDraft();
    Q_INVOKABLE void reloadFromDisk();

    Q_INVOKABLE void attachFiles(const QStringList &pathsOrUrls);
    Q_INVOKABLE void attachFileToFrameSlot(const QString &roleStr, const QString &pathOrUrl);
    Q_INVOKABLE bool swapFrameSlots();
    Q_INVOKABLE bool clearFrameSlot(const QString &roleStr);
    Q_INVOKABLE void cancelImport(const QString &importId);
    Q_INVOKABLE void dismissImportError(const QString &errorId);
    Q_INVOKABLE bool clipboardHasImage() const;
    Q_INVOKABLE bool pasteImageFromClipboard();

    Q_INVOKABLE bool removeAttachment(const QString &tag);
    Q_INVOKABLE bool clearDraft();
    Q_INVOKABLE bool setAttachmentRole(const QString &tag, const QString &roleStr);
    Q_INVOKABLE void removeBrokenTagFromPrompt(const QString &tag);
    Q_INVOKABLE void replaceBrokenTagInPrompt(const QString &oldTag, const QString &newTag);
    Q_INVOKABLE QString firstTagForKind(const QString &kindStr) const;
    Q_INVOKABLE QVariantMap autocompleteForCursor(const QString &text, int cursorPos) const;

    Q_INVOKABLE void updateModelSelection(
        const QString &providerId,
        const QString &modelId,
        const QString &mode,
        const QVariantMap &values);

    QVariantMap prepareRerunFromSnapshot(const domain::RequestSnapshot &snapshot);
    Q_INVOKABLE QVariantMap prepareRerunFromEntry(const QString &requestId);
    Q_INVOKABLE bool applyPendingRerun();
    Q_INVOKABLE void cancelPendingRerun();

    Q_INVOKABLE bool requestSubmit();

signals:
    void chatChanged();
    void promptChanged();
    void draftStateChanged();
    void attachmentsChanged();
    void validationChanged();
    void selectionParamsChanged();
    void rerunConfirmationRequested();
    void submitRequested(const QString &chatId, qint64 draftRevision);

private:
    struct AssetMeta {
        domain::Asset asset;
        bool missing = false;
        QUrl thumbnailUrl;
    };

    struct PendingImportEntry {
        QString id;
        QString fileName;
        QString chatId;
        std::shared_ptr<std::atomic<bool>> cancelFlag;
    };

    struct ImportErrorEntry {
        QString id;
        QString fileName;
        QString message;
    };

    struct PendingRerun {
        domain::Draft draft;
        QHash<QString, AssetMeta> assets;
        QString missingModelError;
    };

    void markDirty();
    void loadDraftForActiveChat();
    void resolveAssetsForDraft(const domain::Draft &draft, QHash<QString, AssetMeta> &targetMap);
    void ensureNextTagCounters(domain::Draft &draft);
    QString allocateNextTag(domain::AssetKind kind);
    void compactAndRenumberBindings(const QSet<QString> &removedTags);
    bool ensureActiveChatForPendingDraft();
    void requestThumbnailForAsset(const domain::AssetId &assetId);
    void rebuildAttachmentLists();
    void rebuildPendingAndErrorLists();
    void recomputeValidation();
    void cancelAllImports();
    void startImportWorker(
        const QString &importId,
        const QString &chatId,
        const QString &fileName,
        const QString &sourcePath,
        const QByteArray &inlinePngBytes,
        const std::shared_ptr<std::atomic<bool>> &cancelFlag,
        domain::InputRole targetRole = domain::InputRole::Reference,
        bool restrictToImage = false);
    QString findExistingAssetFile(const QString &chatDir, const domain::AssetId &assetId) const;
    static QString normalizeLocalPath(const QString &pathOrUrl);
    static QString formatByteSize(qint64 bytes);
    static QString formatDuration(qint64 durationMs);

    storage::WorkspaceStore &workspace_;
    storage::ChatStore &chatStore_;
    media::MediaStore &mediaStore_;
    domain::IIdGenerator &ids_;
    ModelAvailabilityChecker modelAvailabilityChecker_;
    EnsureChatCallback ensureChatCallback_;

    QThreadPool ingestPool_;
    QTimer autosaveTimer_;

    QString activeProjectId_;
    QString activeChatId_;
    bool isReadOnly_ = false;
    bool framesModeActive_ = false;
    bool ensuringChat_ = false;
    domain::Draft draft_;
    QHash<QString, AssetMeta> assetsById_;

    bool dirty_ = false;
    bool hasConflict_ = false;
    QString conflictMessage_;
    QString lastSaveError_;
    qint64 lastSubmittedRevision_ = -1;
    quint64 chatEpoch_ = 0;

    QVariantList imageAttachments_;
    QVariantList videoAttachments_;
    QVariantList audioAttachments_;
    QVariantList allAttachments_;
    QVariantMap firstFrameAttachment_;
    QVariantMap lastFrameAttachment_;
    QVariantList pendingImports_;
    QVariantList importErrors_;

    QList<PendingImportEntry> activeImports_;
    QList<ImportErrorEntry> errorEntries_;

    QStringList brokenTags_;
    QVariantList missingAttachments_;
    QString missingModelError_;
    bool canSubmit_ = false;
    QString submitBlockReason_;

    std::optional<PendingRerun> pendingRerun_;
};

}  // namespace gladmediagen::presentation
