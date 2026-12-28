#include "app/SystemClock.h"

namespace gladmediagen::app {

QDateTime SystemClock::nowUtc() const
{
    return QDateTime::currentDateTimeUtc();
}

}  // namespace gladmediagen::app
