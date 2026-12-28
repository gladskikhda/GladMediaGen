#include "FakeClock.h"

#include <QTimeZone>

namespace gladmediagen::testsupport {

FakeClock::FakeClock(QDateTime initialUtc)
    : nowUtc_(initialUtc.toUTC())
{
}

QDateTime FakeClock::nowUtc() const
{
    return nowUtc_;
}

void FakeClock::setNowUtc(const QDateTime &utc)
{
    nowUtc_ = utc.toUTC();
}

void FakeClock::advanceMs(qint64 ms)
{
    nowUtc_ = nowUtc_.addMSecs(ms);
}

void FakeClock::advanceSec(qint64 sec)
{
    nowUtc_ = nowUtc_.addSecs(sec);
}

}  // namespace gladmediagen::testsupport
