#pragma once

#include "domain/Ids.h"

namespace gladmediagen::app {

class UuidGenerator final : public domain::IIdGenerator {
public:
    QString nextId() override;
};

}  // namespace gladmediagen::app
