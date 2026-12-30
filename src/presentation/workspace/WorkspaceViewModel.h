#pragma once

#include <QAbstractItemModel>
#include <QObject>
#include <QSet>
#include <QSettings>
#include <QString>
#include <QVariantMap>
#include <functional>
#include <memory>

#include "presentation/workspace/WorkspaceTreeModel.h"

namespace gladmediagen::storage {
class WorkspaceStore;
}

namespace gladmediagen::presentation {

class WorkspaceViewModel final : public QObject {
    Q_OBJECT

    Q_PROPERTY(QAbstractItemModel *treeModel READ treeModel CONSTANT)
    Q_PROPERTY(bool hasProjects READ hasProjects NOTIFY workspaceChanged)
    Q_PROPERTY(bool hasActiveChat READ hasActiveChat NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedProjectId READ selectedProjectId NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedChatId READ selectedChatId NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedProjectTitle READ selectedProjectTitle NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedChatTitle READ selectedChatTitle NOTIFY selectionChanged)
    Q_PROPERTY(QString contextBreadcrumb READ contextBreadcrumb NOTIFY selectionChanged)
    Q_PROPERTY(QString activeChatPath READ activeChatPath NOTIFY selectionChanged)
    Q_PROPERTY(bool selectedProjectReadOnly READ selectedProjectReadOnly NOTIFY selectionChanged)
    Q_PROPERTY(QString readOnlyBannerText READ readOnlyBannerText NOTIFY selectionChanged)
    Q_PROPERTY(QString lastErrorMessage READ lastErrorMessage NOTIFY lastErrorChanged)
    Q_PROPERTY(QString lastNoticeMessage READ lastNoticeMessage NOTIFY lastNoticeChanged)
    Q_PROPERTY(QString defaultProjectsDir READ defaultProjectsDir CONSTANT)

public:
    using FolderOpener = std::function<bool(const QString &)>;

    explicit WorkspaceViewModel(
        storage::WorkspaceStore &store,
        const QString &settingsFilePath = {},
        QObject *parent = nullptr);

    void setFolderOpenerForTests(FolderOpener opener);

    QAbstractItemModel *treeModel() { return &treeModel_; }
    bool hasProjects() const { return hasProjects_; }
    bool hasActiveChat() const { return !selectedChatId_.isEmpty(); }
    QString selectedProjectId() const { return selectedProjectId_; }
    QString selectedChatId() const { return selectedChatId_; }
    QString selectedProjectTitle() const { return selectedProjectTitle_; }
    QString selectedChatTitle() const { return selectedChatTitle_; }
    QString contextBreadcrumb() const;
    QString activeChatPath() const;
    bool selectedProjectReadOnly() const { return selectedProjectReadOnly_; }
    QString readOnlyBannerText() const;
    QString lastErrorMessage() const { return lastErrorMessage_; }
    QString lastNoticeMessage() const { return lastNoticeMessage_; }
    QString defaultProjectsDir() const;

    static QString normalizeLocalPath(const QString &pathOrUrl);
    static qint64 computeDirectorySizeSafe(const QString &dirPath);
    static QString formatByteSize(qint64 bytes);

    Q_INVOKABLE void reload();
    Q_INVOKABLE void selectItem(const QString &itemId, bool isProject);
    Q_INVOKABLE void toggleExpanded(const QString &projectId);
    Q_INVOKABLE bool createProject(const QString &parentDirOrUrl, const QString &title);
    Q_INVOKABLE bool openProject(const QString &projectDirOrUrl);
    Q_INVOKABLE bool createChat(const QString &projectId, const QString &title);
    Q_INVOKABLE bool renameItem(const QString &itemId, bool isProject, const QString &newTitle);
    Q_INVOKABLE bool setPinned(const QString &itemId, bool pinned);
    Q_INVOKABLE bool moveUp(const QString &itemId, bool isProject);
    Q_INVOKABLE bool moveDown(const QString &itemId, bool isProject);
    Q_INVOKABLE bool reorderByDrop(
        const QString &draggedId,
        bool draggedIsProject,
        const QString &draggedParentId,
        const QString &targetId,
        bool targetIsProject,
        const QString &targetParentId,
        bool dropAfter);
    Q_INVOKABLE bool detachProject(const QString &projectId);
    Q_INVOKABLE QVariantMap inspectTrashTarget(const QString &itemId, bool isProject) const;
    Q_INVOKABLE bool confirmTrash(const QString &itemId);
    Q_INVOKABLE bool recoverOrphanChats(const QString &projectId);
    Q_INVOKABLE void clearMessages();
    Q_INVOKABLE int rowIndexForSelection() const;
    Q_INVOKABLE int parentRowIndex(int rowIndex) const;
    Q_INVOKABLE QVariantMap rowInfo(int rowIndex) const;
    Q_INVOKABLE bool openItemFolder(const QString &itemId, bool isProject);
    Q_INVOKABLE QString previewProjectPath(const QString &parentDirOrUrl, const QString &title) const;

signals:
    void workspaceChanged();
    void selectionChanged();
    void lastErrorChanged();
    void lastNoticeChanged();

private:
    void loadSettings();
    void saveSettings() const;
    void reconcileSelection();
    void rebuildModel();
    void setError(const QString &message);
    void setNotice(const QString &message);

    storage::WorkspaceStore &store_;
    std::unique_ptr<QSettings> settings_;
    WorkspaceTreeModel treeModel_;

    bool hasProjects_ = false;
    QString selectedProjectId_;
    QString selectedChatId_;
    QString selectedProjectTitle_;
    QString selectedChatTitle_;
    bool selectedProjectReadOnly_ = false;
    QString emittedProjectId_;
    QString emittedChatId_;
    QString emittedProjectTitle_;
    QString emittedChatTitle_;
    bool emittedReadOnly_ = false;
    QSet<QString> expandedProjectIds_;
    FolderOpener folderOpener_;

    QString lastErrorMessage_;
    QString lastNoticeMessage_;
};

}  // namespace gladmediagen::presentation
