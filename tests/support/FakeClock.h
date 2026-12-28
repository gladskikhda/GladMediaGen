#pragma once

#include <QTimeZone>

#include "domain/Ids.h"

namespace gladmediagen::testsupport {

class FakeClock final : public domain::IClock {
public:
    explicit FakeClock(QDateTime initialUtc = QDateTime(QDate(2026, 1, 1), QTime(0, 0, 0), QTimeZone::UTC));

    QDateTime nowUtc() const override;
    void setNowUtc(const QDateTime &utc);
    void advanceMs(qint64 ms);
    void advanceSec(qint64 sec);

private:
    QDateTime nowUtc_;
};

}  // namespace gladmediagen::testsupport
