#pragma once

#include <QList>
#include <QString>
#include <optional>

#include "domain/ChatTypes.h"
#include "domain/Error.h"
#include "domain/Ids.h"

namespace gladmediagen::domain {

class IChatStorePort {
public:
    virtual ~IChatStorePort() = default;

    virtual Result<QList<HistoryEntry>> page(
        const ChatId &chatId,
        const std::optional<RequestId> &before,
        int limit) = 0;
    virtual Result<Revision> saveDraft(
        const ChatId &chatId,
        Revision expectedRevision,
        const Draft &draft) = 0;
    virtual Result<RequestId> commitRequest(const RequestSnapshot &snapshot) = 0;
    virtual Result<Job> transition(
        const RequestId &id,
        JobState expectedState,
        JobState newState,
        const JobPatch &patch) = 0;
};

}  // namespace gladmediagen::domain
