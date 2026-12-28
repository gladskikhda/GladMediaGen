#pragma once

#include <QString>

#include "domain/Error.h"
#include "domain/Ids.h"
#include "domain/TransportTypes.h"

namespace gladmediagen::domain {

class ITransportPort {
public:
    virtual ~ITransportPort() = default;

    virtual Result<TransportReply> execute(
        const RequestPlan &plan,
        const QString &credentialRef) = 0;
    virtual void abortLocal(const OperationId &operationId) = 0;
};

}  // namespace gladmediagen::domain
