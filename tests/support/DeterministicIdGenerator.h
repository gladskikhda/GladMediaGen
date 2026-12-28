#pragma once

#include <QString>

#include "domain/Ids.h"

namespace gladmediagen::testsupport {

class DeterministicIdGenerator final : public domain::IIdGenerator {
public:
    explicit DeterministicIdGenerator(QString prefix = QStringLiteral("id"));

    QString nextId() override;
    void reset();

private:
    QString prefix_;
    int counter_ = 0;
};

}  // namespace gladmediagen::testsupport
