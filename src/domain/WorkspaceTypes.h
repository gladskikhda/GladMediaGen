#pragma once

#include <QString>

#include "domain/Ids.h"

namespace gladmediagen::domain {

struct Project {
    ProjectId id;
    QString title;
    QString rootPath;
    bool pinned = false;
    int rank = 0;
    bool readOnly = false;
};

struct Chat {
    ChatId id;
    ProjectId projectId;
    QString title;
    QString dirName;
    bool pinned = false;
    int rank = 0;
};

}  // namespace gladmediagen::domain
