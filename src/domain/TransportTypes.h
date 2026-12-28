#pragma once

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QString>
#include <optional>

#include "domain/Error.h"
#include "domain/Ids.h"

namespace gladmediagen::domain {

enum class HttpMethod {
    Get,
    Post,
};

struct RequestPlan {
    OperationId operationId;
    RequestId requestId;
    HttpMethod method = HttpMethod::Get;
    QString origin;
    QString path;
    QMap<QString, QString> headers;
    QByteArray body;
    int timeoutSec = 30;
    bool isPaidSubmit = false;
    bool allowAutoRetry = false;
};

struct TransportReply {
    int httpStatus = 0;
    QMap<QString, QString> headers;
    QByteArray body;
    std::optional<Error> transportError;
    bool timedOut = false;
};

struct SubmitOutcome {
    bool isAsync = false;
    QString remoteId;
    QList<QByteArray> rawOutputs;
    QString mimeHint;
};

enum class PollStatus {
    Pending,
    Ready,
    Failed,
};

struct PollOutcome {
    PollStatus status = PollStatus::Pending;
    std::optional<Error> safeError;
    std::optional<QString> downloadPathOverride;
};

}  // namespace gladmediagen::domain
