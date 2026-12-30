#pragma once

#include <QList>
#include <optional>

#include "domain/ports/IChatStorePort.h"
#include "storage/WorkspaceStore.h"

namespace gladmediagen::storage {

class ChatStore final : public domain::IChatStorePort {
public:
    ChatStore(WorkspaceStore &workspace, domain::IClock &clock);

    domain::Result<QList<domain::HistoryEntry>> page(
        const domain::ChatId &chatId,
        const std::optional<domain::RequestId> &before,
        int limit) override;

    domain::Result<domain::Revision> saveDraft(
        const domain::ChatId &chatId,
        domain::Revision expectedRevision,
        const domain::Draft &draft) override;

    domain::Result<domain::RequestId> commitRequest(
        const domain::RequestSnapshot &snapshot) override;

    domain::Result<domain::Job> transition(
        const domain::RequestId &id,
        domain::JobState expectedState,
        domain::JobState newState,
        const domain::JobPatch &patch) override;

    domain::Result<domain::Draft> loadDraft(const domain::ChatId &chatId) const;
    domain::Status trashEntry(const domain::ChatId &chatId, const domain::RequestId &requestId);
    bool hasCommittedDraftRevision(const domain::ChatId &chatId, domain::Revision revision) const;

private:
    QString findEntryDir(const domain::RequestId &requestId, domain::ProjectId *outProjectId = nullptr) const;

    WorkspaceStore &workspace_;
    domain::IClock &clock_;
};

}  // namespace gladmediagen::storage
