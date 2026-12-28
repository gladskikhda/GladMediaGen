#include "DeterministicIdGenerator.h"

namespace gladmediagen::testsupport {

DeterministicIdGenerator::DeterministicIdGenerator(QString prefix)
    : prefix_(std::move(prefix))
{
}

QString DeterministicIdGenerator::nextId()
{
    ++counter_;
    return QStringLiteral("%1-%2").arg(prefix_).arg(counter_, 4, 10, QLatin1Char('0'));
}

void DeterministicIdGenerator::reset()
{
    counter_ = 0;
}

}  // namespace gladmediagen::testsupport
