#pragma once

#include "domain/CatalogTypes.h"
#include "domain/ChatTypes.h"
#include "domain/Error.h"
#include "domain/TransportTypes.h"

namespace gladmediagen::domain {

class IAdapterPort {
public:
    virtual ~IAdapterPort() = default;

    virtual Result<RequestPlan> build(
        const RequestSnapshot &snapshot,
        const ModelProfile &profile) = 0;
    virtual Result<SubmitOutcome> parseSubmit(
        const TransportReply &reply,
        const ModelProfile &profile) = 0;
    virtual Result<PollOutcome> parsePoll(
        const TransportReply &reply,
        const ModelProfile &profile) = 0;
};

}  // namespace gladmediagen::domain
