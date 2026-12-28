#pragma once

#include "domain/Ids.h"

namespace gladmediagen::app {

class SystemClock final : public domain::IClock {
public:
    QDateTime nowUtc() const override;
};

}  // namespace gladmediagen::app
