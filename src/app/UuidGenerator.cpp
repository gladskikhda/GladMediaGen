#include "app/UuidGenerator.h"

#include <QUuid>

namespace gladmediagen::app {

QString UuidGenerator::nextId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

}  // namespace gladmediagen::app
