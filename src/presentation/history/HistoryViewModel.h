#pragma once

#include <QAbstractItemModel>
#include <QObject>
#include <QString>

#include "domain/ChatTypes.h"
#include "presentation/history/HistoryListModel.h"

namespace gladmediagen::storage {
class WorkspaceStore;
class ChatStore;
}

namespace gladmediagen::media {
class MediaStore;
}

namespace gladmediagen::presentation {

class HistoryViewModel final : public QObject {
    Q_OBJECT

    Q_PROPERTY(QAbstractItemModel *entriesModel READ entriesModel CONSTANT)
    Q_PROPERTY(QString activeChatId READ activeChatId NOTIFY chatChanged)
    Q_PROPERTY(bool hasMoreOlder READ hasMoreOlder NOTIFY historyChanged)
    Q_PROPERTY(int totalLoadedCount READ totalLoadedCount NOTIFY historyChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY messageChanged)
    Q_PROPERTY(QString lastNotice READ lastNotice NOTIFY messageChanged)

public:
    HistoryViewModel(
        storage::WorkspaceStore &workspace,
        storage::ChatStore &chatStore,
        media::MediaStore &mediaStore,
        QObject *parent = nullptr);

    QAbstractItemModel *entriesModel() { return &model_; }
    QString activeChatId() const { return activeChatId_; }
    bool hasMoreOlder() const { return hasMoreOlder_; }
    int totalLoadedCount() const { return model_.rowCount(); }
    QString lastError() const { return lastError_; }
    QString lastNotice() const { return lastNotice_; }

    void setPageSize(int pageSize);

    Q_INVOKABLE void setActiveChat(const QString &chatId);
    Q_INVOKABLE bool loadOlder();
    Q_INVOKABLE void refreshLatest();
    Q_INVOKABLE void refreshEntry(const QString &requestId);

    Q_INVOKABLE bool exportOutputAs(
        const QString &outputId,
        const QString &targetPathOrUrl,
        bool allowOverwrite = true);
    Q_INVOKABLE bool revealOutputInFolder(const QString &absPath);
    Q_INVOKABLE bool openOutputExternally(const QString &absPath);
    Q_INVOKABLE bool copyOutputFileToClipboard(const QString &absPath);
    Q_INVOKABLE void copyTextToClipboard(const QString &text);
    Q_INVOKABLE bool recoverMissingOutput(
        const QString &requestId,
        const QString &outputId,
        const QString &candidatePathOrUrl);
    Q_INVOKABLE QVariantMap prepareTrashEntry(const QString &requestId) const;
    Q_INVOKABLE bool trashEntry(const QString &requestId);

    Q_INVOKABLE void requestRerun(const QString &requestId);
    Q_INVOKABLE void requestStopTracking(const QString &requestId);
    Q_INVOKABLE void requestResumeJob(const QString &requestId);
    Q_INVOKABLE void requestRetryDownload(const QString &requestId, const QString &outputId);
    Q_INVOKABLE void clearMessages();

signals:
    void chatChanged();
    void historyChanged();
    void messageChanged();
    void newEntryArrived(const QString &requestId);
    void rerunRequested(const QString &requestId);
    void stopTrackingRequested(const QString &requestId);
    void resumeJobRequested(const QString &requestId);
    void retryDownloadRequested(const QString &requestId, const QString &outputId);

private:
    HistoryListModel::EntryItem buildEntryItem(const domain::HistoryEntry &entry);
    void setError(const QString &msg);
    void setNotice(const QString &msg);
    static QString normalizeLocalPath(const QString &pathOrUrl);
    static QString formatByteSize(qint64 bytes);
    static QString formatParamsSummary(const QVariantMap &values);
    static QString stateLabelFor(domain::JobState state);
    static QString outputKindFromMime(const QString &mime, const QString &relPath);

    storage::WorkspaceStore &workspace_;
    storage::ChatStore &chatStore_;
    media::MediaStore &mediaStore_;
    HistoryListModel model_;

    QString activeChatId_;
    quint64 chatEpoch_ = 0;
    int pageSize_ = 25;
    bool hasMoreOlder_ = false;
    QString oldestLoadedRequestId_;
    QString lastError_;
    QString lastNotice_;
};

}  // namespace gladmediagen::presentation
