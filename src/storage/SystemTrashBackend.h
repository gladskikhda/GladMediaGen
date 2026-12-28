#pragma once

#include "storage/ITrashBackend.h"

namespace gladmediagen::storage {

class SystemTrashBackend final : public ITrashBackend {
public:
    domain::Status moveToTrash(const QString &path) override;
};

}  // namespace gladmediagen::storage
