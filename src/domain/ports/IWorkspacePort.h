#pragma once

#include <QString>

#include "domain/Error.h"
#include "domain/Ids.h"
#include "domain/WorkspaceTypes.h"

namespace gladmediagen::domain {

class IWorkspacePort {
public:
    virtual ~IWorkspacePort() = default;

    virtual Result<Project> createProject(const QString &path, const QString &title) = 0;
    virtual Result<Project> open(const QString &path) = 0;
    virtual Result<Chat> createChat(const ProjectId &projectId, const QString &title) = 0;
    virtual Status reorder(const QString &parentId, const QString &id, const QString &beforeId) = 0;
    virtual Status setPinned(const QString &id, bool pinned) = 0;
    virtual Status trash(const QString &id) = 0;
};

}  // namespace gladmediagen::domain
