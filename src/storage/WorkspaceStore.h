#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <memory>
#include <vector>

#include "domain/Ids.h"
#include "domain/ports/IWorkspacePort.h"
#include "storage/AtomicJson.h"
#include "storage/ITrashBackend.h"
#include "storage/ProjectLock.h"
#include "storage/SystemTrashBackend.h"

namespace gladmediagen::storage {

class WorkspaceStore final : public domain::IWorkspacePort {
public:
    WorkspaceStore(
        QString appDataDir,
        domain::IClock &clock,
        domain::IIdGenerator &ids,
        ITrashBackend *trashBackend = nullptr,
        const IWritePolicy *writePolicy = nullptr);
    ~WorkspaceStore() override;

    domain::Result<domain::Project> createProject(const QString &parentDir, const QString &title) override;
    domain::Result<domain::Project> open(const QString &projectDir) override;
    domain::Result<domain::Chat> createChat(const domain::ProjectId &projectId, const QString &title) override;
    domain::Status reorder(const QString &parentId, const QString &id, const QString &beforeId) override;
    domain::Status setPinned(const QString &id, bool pinned) override;
    domain::Status trash(const QString &id) override;

    domain::Status renameProject(const domain::ProjectId &projectId, const QString &newTitle);
    domain::Status renameChat(const domain::ChatId &chatId, const QString &newTitle);
    domain::Status detachProject(const domain::ProjectId &projectId);

    QList<domain::Project> listProjects() const;
    QList<domain::Chat> listChats(const domain::ProjectId &projectId) const;
    QString projectRoot(const domain::ProjectId &projectId) const;
    QString chatDir(const domain::ChatId &chatId) const;
    bool isProjectReadOnly(const domain::ProjectId &projectId) const;
    domain::ProjectId projectIdForChat(const domain::ChatId &chatId) const;

    QStringList orphanChatDirs(const domain::ProjectId &projectId) const;
    domain::Result<domain::Chat> recoverChat(const domain::ProjectId &projectId, const QString &dirName);
    QStringList detectUnknownFiles(const QString &id) const;
    bool hasActiveJobs(const QString &id) const;

    const IWritePolicy *writePolicy() const { return writePolicy_; }
    ITrashBackend *trashBackend() const { return trashBackend_; }
    domain::IClock &clock() const { return clock_; }

private:
    struct ProjectRecord {
        domain::Project project;
        QList<domain::Chat> chats;
        std::unique_ptr<ProjectLock> lock;
    };

    QString workspaceJsonPath() const;
    QString workspaceLockPath() const;
    domain::Status loadWorkspaceIndex();
    domain::Status saveWorkspaceIndexLocked();
    domain::Status saveProjectManifest(const ProjectRecord &rec);
    domain::Status loadProjectChats(ProjectRecord &rec, bool readOnly);
    bool isChatActive(const QString &chatDirPath) const;
    QStringList unknownFilesInChatDir(const QString &chatDirPath) const;
    QStringList unknownFilesInProjectDir(const ProjectRecord &rec) const;
    QString findUniqueDir(const QString &parentDir, const QString &baseName) const;

    QString appDataDir_;
    domain::IClock &clock_;
    domain::IIdGenerator &ids_;
    SystemTrashBackend defaultTrash_;
    ITrashBackend *trashBackend_;
    const IWritePolicy *writePolicy_;

    qint64 workspaceRevision_ = 0;
    std::vector<ProjectRecord> projects_;
    bool indexLoaded_ = false;
};

}  // namespace gladmediagen::storage
