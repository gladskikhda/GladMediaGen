#include "app/jobs/DiagnosticLog.h"

#include <QStringList>

namespace gladmediagen::app::jobs {

DiagnosticLog::DiagnosticLog(int maxEntries)
    : maxEntries_(maxEntries > 0 ? maxEntries : 500)
{
}

void DiagnosticLog::record(
    const domain::RequestId &requestId,
    const QString &phase,
    std::optional<domain::ErrorCode> errorCode,
    qint64 durationMs,
    int retries,
    const QString &adapterVersion,
    const QDateTime &timestampUtc)
{
    if (entries_.size() >= maxEntries_)
        entries_.removeFirst();
    entries_.append(DiagnosticEntry{
        requestId,
        phase,
        errorCode,
        durationMs,
        retries,
        adapterVersion,
        timestampUtc.toUTC(),
    });
}

QList<DiagnosticEntry> DiagnosticLog::entries() const
{
    return entries_;
}

QString DiagnosticLog::exportSafeText() const
{
    QStringList lines;
    lines.reserve(entries_.size());
    for (const auto &e : entries_) {
        const QString codeStr = e.errorCode.has_value()
                                    ? QString::number(static_cast<int>(*e.errorCode))
                                    : QStringLiteral("none");
        lines.append(QStringLiteral("%1 requestId=%2 phase=%3 error=%4 durationMs=%5 retries=%6 adapter=%7")
                         .arg(e.timestampUtc.toString(Qt::ISODateWithMs),
                              e.requestId,
                              e.phase,
                              codeStr)
                         .arg(e.durationMs)
                         .arg(e.retries)
                         .arg(e.adapterVersion));
    }
    return lines.join(QLatin1Char('\n'));
}

void DiagnosticLog::clear()
{
    entries_.clear();
}

}  // namespace gladmediagen::app::jobs
