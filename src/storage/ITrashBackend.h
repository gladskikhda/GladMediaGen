#pragma once

#include <QString>

#include "domain/Error.h"

namespace gladmediagen::storage {

class ITrashBackend {
public:
    virtual ~ITrashBackend() = default;
    // Moves path to the OS trash. Must NEVER permanently delete on refusal.
    virtual domain::Status moveToTrash(const QString &path) = 0;
};

}  // namespace gladmediagen::storage
