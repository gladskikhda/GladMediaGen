#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QtGlobal>
#include <optional>

#include "domain/Error.h"
#include "domain/Ids.h"

namespace gladmediagen::app::jobs {

// Safe diagnostic record (docs/ARCH.md §9): NEVER contains API keys, prompts,
// local file paths, base64 payloads, signed URLs, or raw API response bodies.
struct DiagnosticEntry {
    domain::RequestId requestId;
    QString phase;
    std::optional<domain::ErrorCode> errorCode;
    qint64 durationMs = 0;
    int retries = 0;
    QString adapterVersion;
    QDateTime timestampUtc;
};

class DiagnosticLog {
public:
    explicit DiagnosticLog(int maxEntries = 500);

    void record(
        const domain::RequestId &requestId,
        const QString &phase,
        std::optional<domain::ErrorCode> errorCode,
        qint64 durationMs,
        int retries,
        const QString &adapterVersion,
        const QDateTime &timestampUtc);

    QList<DiagnosticEntry> entries() const;
    QString exportSafeText() const;
    void clear();

private:
    int maxEntries_;
    QList<DiagnosticEntry> entries_;
};

}  // namespace gladmediagen::app::jobs
