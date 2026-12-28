#pragma once

#include "domain/Error.h"
#include "domain/Ids.h"

namespace gladmediagen::domain {

class IGenerationPort {
public:
    virtual ~IGenerationPort() = default;

    virtual Result<JobId> enqueue(const ChatId &chatId, Revision draftRevision) = 0;
    virtual Status resume(const JobId &jobId) = 0;
    virtual Status stopTracking(const JobId &jobId) = 0;
    virtual Status retryDownload(const JobId &jobId, const OutputId &outputId) = 0;
};

}  // namespace gladmediagen::domain
