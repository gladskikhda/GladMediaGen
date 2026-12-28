#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

#include "app/jobs/DiagnosticLog.h"
#include "catalog/ModelCatalog.h"
#include "domain/ports/IAdapterPort.h"
#include "domain/ports/IGenerationPort.h"
#include "domain/ports/ITransportPort.h"
#include "media/MediaStore.h"
#include "storage/ChatStore.h"
#include "storage/WorkspaceStore.h"

namespace gladmediagen::app::jobs {

struct JobEvent {
    domain::ChatId chatId;
    domain::RequestId requestId;
    domain::Revision draftRevision = 0;
    domain::Job job;
};

class GenerationEngine final : public domain::IGenerationPort {
public:
    using EventCallback = std::function<void(const JobEvent &)>;

    static constexpr int kMaxTransientGetRetries = 5;

    GenerationEngine(
        storage::WorkspaceStore &workspace,
        storage::ChatStore &chatStore,
        catalog::ModelCatalog &catalog,
        media::MediaStore &mediaStore,
        domain::IAdapterPort &adapter,
        domain::ITransportPort &transport,
        domain::IClock &clock,
        domain::IIdGenerator &ids,
        DiagnosticLog *diagnosticLog = nullptr);

    void setEventCallback(EventCallback callback);

    // IGenerationPort
    domain::Result<domain::JobId> enqueue(const domain::ChatId &chatId, domain::Revision draftRevision) override;
    domain::Status resume(const domain::JobId &jobId) override;
    domain::Status stopTracking(const domain::JobId &jobId) override;
    domain::Status retryDownload(const domain::JobId &jobId, const domain::OutputId &outputId) override;

    // Deterministic step execution (usable by tests and UI scheduler in G12).
    domain::Result<domain::Job> submitJob(const domain::JobId &jobId, const QString &credentialRef);
    domain::Result<domain::Job> pollOnce(const domain::JobId &jobId, const QString &credentialRef);
    domain::Result<domain::Job> downloadOutputs(
        const domain::JobId &jobId,
        const QString &credentialRef,
        const QStringList &expectedPathsOverride = {});

    // Crash/restart recovery: submitting -> unknown; polling/downloading/saving -> paused.
    // Never issues any network call or automatic POST.
    QList<domain::Job> recoverOnStartup(const domain::ChatId &chatId);

    // Missing outputs recorded for partial jobs so retryDownload can fetch only the missing one.
    QStringList missingOutputIds(const domain::JobId &jobId) const;
    QString activeOperationId(const domain::JobId &jobId) const;
    domain::Result<domain::Job> currentJob(const domain::JobId &jobId) const;

    static int nextBackoffSec(int consecutiveErrors);
    static bool appliesToActiveChat(const JobEvent &event, const domain::ChatId &activeChatId);

private:
    struct PendingDownload {
        domain::OutputId outputId;
        QString path;
        bool completed = false;
    };

    struct JobRuntime {
        domain::ChatId chatId;
        domain::ProviderId providerId;
        domain::ModelProfile profile;
        domain::RequestSnapshot snapshot;
        domain::OperationId activeOpId;
        int consecutiveTransientErrors = 0;
        QList<PendingDownload> downloads;
    };

    domain::Result<JobRuntime *> ensureRuntimeLoaded(const domain::JobId &jobId);
    bool isProviderBusy(const domain::ProviderId &providerId, const domain::JobId &excludeJobId) const;
    domain::Result<domain::Output> persistVerifiedOutput(
        const JobRuntime &rt,
        const domain::OutputId &outputId,
        const QByteArray &bytes);
    void emitEvent(const JobRuntime &rt, const domain::Job &job);
    void logPhase(const domain::RequestId &requestId, const QString &phase, std::optional<domain::ErrorCode> err, int retries);
    domain::Status downloadSingleOutput(
        JobRuntime &rt,
        domain::Job &job,
        PendingDownload &target,
        const QString &credentialRef);
    int parseRetryAfterSec(const QMap<QString, QString> &headers) const;

    storage::WorkspaceStore &workspace_;
    storage::ChatStore &chatStore_;
    catalog::ModelCatalog &catalog_;
    media::MediaStore &mediaStore_;
    domain::IAdapterPort &adapter_;
    domain::ITransportPort &transport_;
    domain::IClock &clock_;
    domain::IIdGenerator &ids_;
    DiagnosticLog *diagnosticLog_;
    EventCallback eventCallback_;

    QHash<domain::JobId, JobRuntime> runtimes_;
    QString activeCredentialRef_;
};

}  // namespace gladmediagen::app::jobs
