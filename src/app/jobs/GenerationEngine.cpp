#include "app/jobs/GenerationEngine.h"

#include <QDir>
#include <QUrl>

#include "catalog/ProfileValidator.h"
#include "domain/DomainRules.h"
#include "media/AtomicMediaFile.h"
#include "media/MediaInspector.h"

namespace gladmediagen::app::jobs {

namespace {

constexpr const char *kAdapterVersion = "declarative-v1";
constexpr qint64 kMaxOutputBytes = 512LL * 1024 * 1024;

QString substituteJobId(const QString &pathTemplate, const QString &remoteId)
{
    QString path = pathTemplate;
    const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(remoteId));
    path.replace(QStringLiteral("{id}"), encoded);
    return path;
}

bool isActiveProviderState(domain::JobState state)
{
    return state == domain::JobState::Submitting
           || state == domain::JobState::Polling
           || state == domain::JobState::Downloading
           || state == domain::JobState::Saving;
}

}  // namespace

GenerationEngine::GenerationEngine(
    storage::WorkspaceStore &workspace,
    storage::ChatStore &chatStore,
    catalog::ModelCatalog &catalog,
    media::MediaStore &mediaStore,
    domain::IAdapterPort &adapter,
    domain::ITransportPort &transport,
    domain::IClock &clock,
    domain::IIdGenerator &ids,
    DiagnosticLog *diagnosticLog)
    : workspace_(workspace)
    , chatStore_(chatStore)
    , catalog_(catalog)
    , mediaStore_(mediaStore)
    , adapter_(adapter)
    , transport_(transport)
    , clock_(clock)
    , ids_(ids)
    , diagnosticLog_(diagnosticLog)
{
}

void GenerationEngine::setEventCallback(EventCallback callback)
{
    eventCallback_ = std::move(callback);
}

int GenerationEngine::nextBackoffSec(int consecutiveErrors)
{
    switch (consecutiveErrors) {
    case 1:
        return 2;
    case 2:
        return 4;
    case 3:
        return 8;
    case 4:
        return 16;
    default:
        return 30;
    }
}

bool GenerationEngine::appliesToActiveChat(const JobEvent &event, const domain::ChatId &activeChatId)
{
    return !activeChatId.isEmpty() && event.chatId == activeChatId;
}

void GenerationEngine::emitEvent(const JobRuntime &rt, const domain::Job &job)
{
    if (eventCallback_)
        eventCallback_(JobEvent{rt.chatId, job.requestId, rt.snapshot.draftRevision, job});
}

void GenerationEngine::logPhase(
    const domain::RequestId &requestId,
    const QString &phase,
    std::optional<domain::ErrorCode> err,
    int retries)
{
    if (diagnosticLog_) {
        diagnosticLog_->record(
            requestId,
            phase,
            err,
            0,
            retries,
            QString::fromLatin1(kAdapterVersion),
            clock_.nowUtc());
    }
}

int GenerationEngine::parseRetryAfterSec(const QMap<QString, QString> &headers) const
{
    for (auto it = headers.constBegin(); it != headers.constEnd(); ++it) {
        if (it.key().compare(QStringLiteral("Retry-After"), Qt::CaseInsensitive) == 0) {
            bool ok = false;
            const int secs = it.value().trimmed().toInt(&ok);
            if (ok && secs > 0)
                return secs;
        }
    }
    return 0;
}

bool GenerationEngine::isProviderBusy(
    const domain::ProviderId &providerId,
    const domain::JobId &excludeJobId) const
{
    for (auto it = runtimes_.constBegin(); it != runtimes_.constEnd(); ++it) {
        if (it.key() == excludeJobId || it.value().providerId != providerId)
            continue;
        const auto cur = currentJob(it.key());
        if (cur.ok() && isActiveProviderState(cur.value().state))
            return true;
    }
    return false;
}

domain::Result<domain::Job> GenerationEngine::currentJob(const domain::JobId &jobId) const
{
    const auto it = runtimes_.constFind(jobId);
    if (it != runtimes_.constEnd()) {
        const auto pageRes = chatStore_.page(it.value().chatId, std::nullopt, 0);
        if (pageRes.ok()) {
            for (const auto &entry : pageRes.value()) {
                if (entry.request.requestId == jobId)
                    return domain::Result<domain::Job>::success(entry.job);
            }
        }
    }

    for (const auto &proj : workspace_.listProjects()) {
        for (const auto &chat : workspace_.listChats(proj.id)) {
            const auto pageRes = chatStore_.page(chat.id, std::nullopt, 0);
            if (!pageRes.ok())
                continue;
            for (const auto &entry : pageRes.value()) {
                if (entry.request.requestId == jobId)
                    return domain::Result<domain::Job>::success(entry.job);
            }
        }
    }

    return domain::Result<domain::Job>::failure(domain::Error{
        domain::ErrorCode::MissingAsset,
        QStringLiteral("jobId"),
        QStringLiteral("Job not found"),
        domain::RetryKind::Never,
    });
}

domain::Result<GenerationEngine::JobRuntime *> GenerationEngine::ensureRuntimeLoaded(const domain::JobId &jobId)
{
    if (runtimes_.contains(jobId))
        return domain::Result<JobRuntime *>::success(&runtimes_[jobId]);

    for (const auto &proj : workspace_.listProjects()) {
        for (const auto &chat : workspace_.listChats(proj.id)) {
            const auto pageRes = chatStore_.page(chat.id, std::nullopt, 0);
            if (!pageRes.ok())
                continue;
            for (const auto &entry : pageRes.value()) {
                if (entry.request.requestId != jobId)
                    continue;
                const auto profRes = catalog::parseAndValidateProfile(entry.request.profileSnapshot);
                if (!profRes.ok())
                    return domain::Result<JobRuntime *>::failure(profRes.error());

                JobRuntime rt;
                rt.chatId = chat.id;
                rt.providerId = entry.request.providerId;
                rt.profile = profRes.value();
                rt.snapshot = entry.request;
                runtimes_.insert(jobId, rt);
                return domain::Result<JobRuntime *>::success(&runtimes_[jobId]);
            }
        }
    }

    return domain::Result<JobRuntime *>::failure(domain::Error{
        domain::ErrorCode::MissingAsset,
        QStringLiteral("jobId"),
        QStringLiteral("Job runtime entry not found"),
        domain::RetryKind::Never,
    });
}

domain::Result<domain::JobId> GenerationEngine::enqueue(
    const domain::ChatId &chatId,
    domain::Revision draftRevision)
{
    // Idempotency: never enqueue or submit the same draft revision twice.
    if (chatStore_.hasCommittedDraftRevision(chatId, draftRevision)) {
        return domain::Result<domain::JobId>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            QStringLiteral("draftRevision"),
            QStringLiteral("This draft revision was already submitted"),
            domain::RetryKind::Never,
        });
    }

    const auto draftRes = chatStore_.loadDraft(chatId);
    if (!draftRes.ok())
        return domain::Result<domain::JobId>::failure(draftRes.error());

    const domain::Draft &draft = draftRes.value();
    if (draft.revision != draftRevision) {
        return domain::Result<domain::JobId>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            QStringLiteral("draftRevision"),
            QStringLiteral("Draft revision changed; reload before submitting"),
            domain::RetryKind::UserDecision,
        });
    }

    const auto profRes = catalog_.resolve(draft.providerId, draft.modelId, 0);
    if (!profRes.ok())
        return domain::Result<domain::JobId>::failure(profRes.error());
    const domain::ModelProfile &profile = profRes.value();

    QHash<domain::AssetId, domain::Asset> assetsById;
    QList<domain::Asset> snapshotAssets;
    for (const auto &b : draft.bindings) {
        const auto pathRes = mediaStore_.resolveAssetPath(b.assetId);
        if (!pathRes.ok())
            return domain::Result<domain::JobId>::failure(pathRes.error());
        const auto inspectRes = media::inspectFile(pathRes.value(), 512LL * 1024 * 1024);
        if (!inspectRes.ok())
            return domain::Result<domain::JobId>::failure(inspectRes.error());
        const auto shaRes = media::computeFileSha256(pathRes.value());
        if (!shaRes.ok())
            return domain::Result<domain::JobId>::failure(shaRes.error());

        domain::Asset a;
        a.id = b.assetId;
        a.kind = inspectRes.value().kind;
        a.relPath = QStringLiteral("assets/%1.%2").arg(a.id, inspectRes.value().extension);
        a.mime = inspectRes.value().mime;
        a.bytes = inspectRes.value().bytes;
        a.sha256 = shaRes.value();
        a.durationMs = inspectRes.value().durationMs;
        assetsById.insert(a.id, a);
        snapshotAssets.append(a);
    }

    const auto issues = catalog_.validateWithAssets(draft, profile, assetsById);
    for (const auto &issue : issues) {
        if (issue.blocking) {
            return domain::Result<domain::JobId>::failure(domain::Error{
                domain::ErrorCode::ValidationFailed,
                issue.field,
                issue.safeMessage,
                domain::RetryKind::Never,
            });
        }
    }

    const domain::RequestId requestId = ids_.nextId();
    domain::RequestSnapshot snap;
    snap.requestId = requestId;
    snap.chatId = chatId;
    snap.draftRevision = draftRevision;
    snap.createdUtc = clock_.nowUtc();
    snap.prompt = draft.prompt;
    snap.bindings = draft.bindings;
    snap.assets = snapshotAssets;
    snap.providerId = draft.providerId;
    snap.modelId = draft.modelId;
    snap.mode = draft.mode;
    snap.values = draft.values;
    snap.profileSnapshot = catalog::serializeProfile(profile);
    snap.adapterVersion = QString::fromLatin1(kAdapterVersion);

    const auto commitRes = chatStore_.commitRequest(snap);
    if (!commitRes.ok())
        return domain::Result<domain::JobId>::failure(commitRes.error());

    // Clear the matching draft revision only AFTER durable entry publication.
    domain::Draft cleared = draft;
    cleared.prompt.clear();
    cleared.bindings.clear();
    cleared.nextTags.clear();
    chatStore_.saveDraft(chatId, draftRevision, cleared);

    JobRuntime rt;
    rt.chatId = chatId;
    rt.providerId = snap.providerId;
    rt.profile = profile;
    rt.snapshot = snap;
    runtimes_.insert(requestId, rt);

    domain::Job initialJob;
    initialJob.requestId = requestId;
    initialJob.state = domain::JobState::Queued;
    initialJob.updatedUtc = clock_.nowUtc();
    emitEvent(rt, initialJob);
    logPhase(requestId, QStringLiteral("queued"), std::nullopt, 0);

    return domain::Result<domain::JobId>::success(requestId);
}

domain::Result<domain::Output> GenerationEngine::persistVerifiedOutput(
    const JobRuntime &rt,
    const domain::OutputId &outputId,
    const QByteArray &bytes)
{
    const auto inspectRes = media::inspectBytes(bytes, kMaxOutputBytes);
    if (!inspectRes.ok())
        return domain::Result<domain::Output>::failure(inspectRes.error());

    const QString chatPath = workspace_.chatDir(rt.chatId);
    const QString fileName = QStringLiteral("%1.%2").arg(outputId, inspectRes.value().extension);
    const QString relPath = QStringLiteral("outputs/%1").arg(fileName);
    const QString absPath = QDir(chatPath).filePath(
        QStringLiteral("entries/%1/%2").arg(rt.snapshot.requestId, relPath));

    const auto writeRes = media::writeBytesAtomic(bytes, absPath, true, workspace_.writePolicy());
    if (!writeRes.ok())
        return domain::Result<domain::Output>::failure(writeRes.error());

    domain::Output out;
    out.id = outputId;
    out.relPath = relPath;
    out.mime = inspectRes.value().mime;
    out.bytes = writeRes.value().bytes;
    out.sha256 = writeRes.value().sha256;
    mediaStore_.registerOutput(rt.chatId, rt.snapshot.requestId, out);
    return domain::Result<domain::Output>::success(out);
}

domain::Result<domain::Job> GenerationEngine::submitJob(
    const domain::JobId &jobId,
    const QString &credentialRef)
{
    activeCredentialRef_ = credentialRef;
    const auto rtRes = ensureRuntimeLoaded(jobId);
    if (!rtRes.ok())
        return domain::Result<domain::Job>::failure(rtRes.error());
    JobRuntime &rt = *rtRes.value();

    const auto curRes = currentJob(jobId);
    if (!curRes.ok())
        return curRes;
    if (curRes.value().state != domain::JobState::Queued) {
        return domain::Result<domain::Job>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            QStringLiteral("state"),
            QStringLiteral("Only queued jobs may be submitted; automatic POST retry is forbidden"),
            domain::RetryKind::Never,
        });
    }

    if (isProviderBusy(rt.providerId, jobId)) {
        return domain::Result<domain::Job>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            QStringLiteral("providerId"),
            QStringLiteral("Another cloud job is already active for this provider"),
            domain::RetryKind::ReadOnly,
        });
    }

    const auto planRes = adapter_.build(rt.snapshot, rt.profile);
    if (!planRes.ok())
        return domain::Result<domain::Job>::failure(planRes.error());
    domain::RequestPlan plan = planRes.value();
    plan.isPaidSubmit = true;
    plan.allowAutoRetry = false;

    // Persist state=submitting BEFORE issuing the paid POST.
    // If disk write fails, do NOT call transport_.execute().
    const auto submittingRes = chatStore_.transition(
        jobId,
        domain::JobState::Queued,
        domain::JobState::Submitting,
        {});
    if (!submittingRes.ok())
        return submittingRes;

    rt.activeOpId = plan.operationId;
    emitEvent(rt, submittingRes.value());
    logPhase(jobId, QStringLiteral("submitting"), std::nullopt, 0);

    const auto replyRes = transport_.execute(plan, credentialRef);
    rt.activeOpId.clear();

    if (!replyRes.ok()) {
        // Transport failure after submitting -> UNKNOWN (never auto-retry POST).
        const auto unkRes = chatStore_.transition(
            jobId,
            domain::JobState::Submitting,
            domain::JobState::Unknown,
            domain::JobPatch{std::nullopt, std::nullopt, replyRes.error(), std::nullopt});
        if (unkRes.ok())
            emitEvent(rt, unkRes.value());
        logPhase(jobId, QStringLiteral("unknown"), replyRes.error().code, 0);
        return unkRes;
    }

    const domain::TransportReply &reply = replyRes.value();
    if (reply.timedOut || reply.transportError.has_value() || reply.httpStatus >= 500 || reply.httpStatus == 0) {
        const domain::Error err = reply.transportError.value_or(domain::Error{
            domain::ErrorCode::TransportUnknown,
            std::nullopt,
            QStringLiteral("Submit outcome unknown; check job at provider before retrying"),
            domain::RetryKind::UserDecision,
        });
        const auto unkRes = chatStore_.transition(
            jobId,
            domain::JobState::Submitting,
            domain::JobState::Unknown,
            domain::JobPatch{std::nullopt, std::nullopt, err, std::nullopt});
        if (unkRes.ok())
            emitEvent(rt, unkRes.value());
        logPhase(jobId, QStringLiteral("unknown"), err.code, 0);
        return unkRes;
    }

    const auto submitRes = adapter_.parseSubmit(reply, rt.profile);
    if (!submitRes.ok()) {
        const auto failRes = chatStore_.transition(
            jobId,
            domain::JobState::Submitting,
            domain::JobState::Failed,
            domain::JobPatch{std::nullopt, std::nullopt, submitRes.error(), std::nullopt});
        if (failRes.ok())
            emitEvent(rt, failRes.value());
        logPhase(jobId, QStringLiteral("failed"), submitRes.error().code, 0);
        return failRes;
    }

    if (submitRes.value().isAsync) {
        // Immediately persist remoteId before any polling begins.
        const auto pollRes = chatStore_.transition(
            jobId,
            domain::JobState::Submitting,
            domain::JobState::Polling,
            domain::JobPatch{submitRes.value().remoteId, std::nullopt, std::nullopt, clock_.nowUtc()});
        if (pollRes.ok())
            emitEvent(rt, pollRes.value());
        logPhase(jobId, QStringLiteral("polling"), std::nullopt, 0);
        return pollRes;
    }

    // Synchronous outputs: transition to saving, verify and persist each output.
    const auto savingRes = chatStore_.transition(
        jobId,
        domain::JobState::Submitting,
        domain::JobState::Saving,
        {});
    if (!savingRes.ok())
        return savingRes;
    emitEvent(rt, savingRes.value());

    QList<domain::Output> saved;
    std::optional<domain::Error> lastErr;
    for (const QByteArray &raw : submitRes.value().rawOutputs) {
        const domain::OutputId outId = ids_.nextId();
        const auto outRes = persistVerifiedOutput(rt, outId, raw);
        if (outRes.ok())
            saved.append(outRes.value());
        else
            lastErr = outRes.error();
    }

    domain::JobState finalState = domain::JobState::Failed;
    if (!saved.isEmpty() && !lastErr.has_value())
        finalState = domain::JobState::Succeeded;
    else if (!saved.isEmpty() && lastErr.has_value())
        finalState = domain::JobState::Partial;

    const auto doneRes = chatStore_.transition(
        jobId,
        domain::JobState::Saving,
        finalState,
        domain::JobPatch{std::nullopt, saved, lastErr, std::nullopt});
    if (doneRes.ok())
        emitEvent(rt, doneRes.value());
    logPhase(jobId, domain::jobStateToString(finalState), lastErr ? std::optional<domain::ErrorCode>(lastErr->code) : std::nullopt, 0);
    return doneRes;
}

domain::Result<domain::Job> GenerationEngine::pollOnce(
    const domain::JobId &jobId,
    const QString &credentialRef)
{
    activeCredentialRef_ = credentialRef;
    const auto rtRes = ensureRuntimeLoaded(jobId);
    if (!rtRes.ok())
        return domain::Result<domain::Job>::failure(rtRes.error());
    JobRuntime &rt = *rtRes.value();

    const auto curRes = currentJob(jobId);
    if (!curRes.ok())
        return curRes;
    const domain::Job curJob = curRes.value();
    if (curJob.state != domain::JobState::Polling || !curJob.remoteId.has_value()) {
        return domain::Result<domain::Job>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            QStringLiteral("state"),
            QStringLiteral("Job is not in polling state with a saved remoteId"),
            domain::RetryKind::Never,
        });
    }

    domain::RequestPlan pollPlan;
    pollPlan.operationId = ids_.nextId();
    pollPlan.requestId = jobId;
    pollPlan.method = domain::HttpMethod::Get;
    pollPlan.origin = rt.profile.provider.origin;
    pollPlan.path = substituteJobId(rt.profile.protocol.pollPath, *curJob.remoteId);
    pollPlan.timeoutSec = rt.profile.provider.timeoutSec;
    pollPlan.isPaidSubmit = false;
    pollPlan.allowAutoRetry = true;

    rt.activeOpId = pollPlan.operationId;
    const auto replyRes = transport_.execute(pollPlan, credentialRef);
    rt.activeOpId.clear();

    auto handleTransientError = [&](const domain::Error &err, int retryAfterSec) -> domain::Result<domain::Job> {
        ++rt.consecutiveTransientErrors;
        const int delaySec = retryAfterSec > 0 ? retryAfterSec : nextBackoffSec(rt.consecutiveTransientErrors);
        const QDateTime nextPoll = clock_.nowUtc().addSecs(delaySec);
        if (rt.consecutiveTransientErrors >= kMaxTransientGetRetries) {
            const auto pauseRes = chatStore_.transition(
                jobId,
                domain::JobState::Polling,
                domain::JobState::Paused,
                domain::JobPatch{std::nullopt, std::nullopt, err, nextPoll});
            if (pauseRes.ok())
                emitEvent(rt, pauseRes.value());
            logPhase(jobId, QStringLiteral("paused"), err.code, rt.consecutiveTransientErrors);
            return pauseRes;
        }
        const auto stayRes = chatStore_.transition(
            jobId,
            domain::JobState::Polling,
            domain::JobState::Polling,
            domain::JobPatch{std::nullopt, std::nullopt, err, nextPoll});
        if (stayRes.ok())
            emitEvent(rt, stayRes.value());
        logPhase(jobId, QStringLiteral("polling_retry"), err.code, rt.consecutiveTransientErrors);
        return stayRes;
    };

    if (!replyRes.ok()) {
        return handleTransientError(replyRes.error(), 0);
    }

    const domain::TransportReply &reply = replyRes.value();
    if (reply.httpStatus == 429) {
        const int retryAfter = parseRetryAfterSec(reply.headers);
        return handleTransientError(
            domain::Error{
                domain::ErrorCode::RateLimit,
                std::nullopt,
                QStringLiteral("Rate limited while polling job status"),
                domain::RetryKind::ReadOnly,
            },
            retryAfter);
    }
    if (reply.timedOut || reply.httpStatus >= 500 || reply.httpStatus == 0) {
        return handleTransientError(
            domain::Error{
                domain::ErrorCode::TransportUnknown,
                std::nullopt,
                QStringLiteral("Temporary error while polling remote job status"),
                domain::RetryKind::ReadOnly,
            },
            0);
    }

    const auto pollOutcome = adapter_.parsePoll(reply, rt.profile);
    if (!pollOutcome.ok()) {
        const auto pauseRes = chatStore_.transition(
            jobId,
            domain::JobState::Polling,
            domain::JobState::Paused,
            domain::JobPatch{std::nullopt, std::nullopt, pollOutcome.error(), std::nullopt});
        if (pauseRes.ok())
            emitEvent(rt, pauseRes.value());
        logPhase(jobId, QStringLiteral("paused"), pollOutcome.error().code, rt.consecutiveTransientErrors);
        return pauseRes;
    }

    rt.consecutiveTransientErrors = 0;

    if (pollOutcome.value().status == domain::PollStatus::Pending) {
        const auto nextRes = chatStore_.transition(
            jobId,
            domain::JobState::Polling,
            domain::JobState::Polling,
            domain::JobPatch{std::nullopt, std::nullopt, std::nullopt, clock_.nowUtc().addSecs(2)});
        if (nextRes.ok())
            emitEvent(rt, nextRes.value());
        return nextRes;
    }

    if (pollOutcome.value().status == domain::PollStatus::Failed) {
        const domain::JobState target = curJob.outputs.isEmpty()
                                            ? domain::JobState::Failed
                                            : domain::JobState::Partial;
        const auto failRes = chatStore_.transition(
            jobId,
            domain::JobState::Polling,
            target,
            domain::JobPatch{std::nullopt, std::nullopt, pollOutcome.value().safeError, std::nullopt});
        if (failRes.ok())
            emitEvent(rt, failRes.value());
        logPhase(jobId, domain::jobStateToString(target), std::nullopt, 0);
        return failRes;
    }

    // Ready -> Downloading.
    const auto dlStateRes = chatStore_.transition(
        jobId,
        domain::JobState::Polling,
        domain::JobState::Downloading,
        {});
    if (dlStateRes.ok())
        emitEvent(rt, dlStateRes.value());
    logPhase(jobId, QStringLiteral("downloading"), std::nullopt, 0);
    return dlStateRes;
}

domain::Status GenerationEngine::downloadSingleOutput(
    JobRuntime &rt,
    domain::Job &job,
    PendingDownload &target,
    const QString &credentialRef)
{
    domain::RequestPlan dlPlan;
    dlPlan.operationId = ids_.nextId();
    dlPlan.requestId = job.requestId;
    dlPlan.method = domain::HttpMethod::Get;
    dlPlan.origin = rt.profile.provider.origin;
    dlPlan.path = target.path;
    dlPlan.timeoutSec = rt.profile.provider.timeoutSec;
    dlPlan.isPaidSubmit = false;
    dlPlan.allowAutoRetry = true;

    rt.activeOpId = dlPlan.operationId;
    const auto replyRes = transport_.execute(dlPlan, credentialRef);
    rt.activeOpId.clear();

    if (!replyRes.ok())
        return domain::Status::failure(replyRes.error());

    const domain::TransportReply &reply = replyRes.value();
    if (reply.timedOut || reply.transportError.has_value() || reply.httpStatus < 200 || reply.httpStatus >= 300) {
        const domain::ErrorCode code = (reply.httpStatus == 404 || reply.httpStatus == 410)
                                           ? domain::ErrorCode::Expired
                                           : domain::ErrorCode::TransportUnknown;
        return domain::Status::failure(reply.transportError.value_or(domain::Error{
            code,
            target.outputId,
            QStringLiteral("Failed to download output file; read-only retry allowed"),
            domain::RetryKind::ReadOnly,
        }));
    }

    const auto outRes = persistVerifiedOutput(rt, target.outputId, reply.body);
    if (!outRes.ok())
        return domain::Status::failure(outRes.error());

    target.completed = true;
    job.outputs.append(outRes.value());
    return domain::Status::success();
}

domain::Result<domain::Job> GenerationEngine::downloadOutputs(
    const domain::JobId &jobId,
    const QString &credentialRef,
    const QStringList &expectedPathsOverride)
{
    activeCredentialRef_ = credentialRef;
    const auto rtRes = ensureRuntimeLoaded(jobId);
    if (!rtRes.ok())
        return domain::Result<domain::Job>::failure(rtRes.error());
    JobRuntime &rt = *rtRes.value();

    const auto curRes = currentJob(jobId);
    if (!curRes.ok())
        return curRes;
    domain::Job job = curRes.value();
    if (job.state != domain::JobState::Downloading) {
        return domain::Result<domain::Job>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            QStringLiteral("state"),
            QStringLiteral("Job is not in downloading state"),
            domain::RetryKind::Never,
        });
    }

    if (rt.downloads.isEmpty()) {
        if (!expectedPathsOverride.isEmpty()) {
            for (const QString &p : expectedPathsOverride)
                rt.downloads.append(PendingDownload{ids_.nextId(), p, false});
        } else if (job.remoteId.has_value()) {
            const QString path = substituteJobId(rt.profile.protocol.downloadPath, *job.remoteId);
            rt.downloads.append(PendingDownload{ids_.nextId(), path, false});
        } else {
            return domain::Result<domain::Job>::failure(domain::Error{
                domain::ErrorCode::MissingAsset,
                QStringLiteral("downloadPath"),
                QStringLiteral("No download path available for job outputs"),
                domain::RetryKind::Never,
            });
        }
    }

    std::optional<domain::Error> lastErr;
    for (PendingDownload &dl : rt.downloads) {
        if (dl.completed)
            continue;
        const auto status = downloadSingleOutput(rt, job, dl, credentialRef);
        if (!status.ok())
            lastErr = status.error();
    }

    bool allDone = true;
    bool anyDone = !job.outputs.isEmpty();
    for (const auto &dl : rt.downloads) {
        if (!dl.completed)
            allDone = false;
    }

    domain::JobState nextState = domain::JobState::Failed;
    if (allDone && anyDone)
        nextState = domain::JobState::Succeeded;
    else if (anyDone)
        nextState = domain::JobState::Partial;

    const auto updRes = chatStore_.transition(
        jobId,
        domain::JobState::Downloading,
        nextState,
        domain::JobPatch{std::nullopt, job.outputs, lastErr, std::nullopt});
    if (updRes.ok())
        emitEvent(rt, updRes.value());
    logPhase(jobId, domain::jobStateToString(nextState), lastErr ? std::optional<domain::ErrorCode>(lastErr->code) : std::nullopt, 0);
    return updRes;
}

domain::Status GenerationEngine::resume(const domain::JobId &jobId)
{
    const auto rtRes = ensureRuntimeLoaded(jobId);
    if (!rtRes.ok())
        return domain::Status::failure(rtRes.error());
    JobRuntime &rt = *rtRes.value();

    const auto curRes = currentJob(jobId);
    if (!curRes.ok())
        return domain::Status::failure(curRes.error());
    const domain::Job &job = curRes.value();

    if (job.state == domain::JobState::Unknown) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::Conflict,
            QStringLiteral("state"),
            QStringLiteral("Job outcome is unknown; automatic POST resubmit is forbidden"),
            domain::RetryKind::UserDecision,
        });
    }

    if (job.state == domain::JobState::Paused) {
        if (!job.remoteId.has_value() && rt.downloads.isEmpty()) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::Conflict,
                QStringLiteral("remoteId"),
                QStringLiteral("Paused job has no remoteId to resume read-only polling"),
                domain::RetryKind::UserDecision,
            });
        }
        const bool hasIncompleteDownloads = !rt.downloads.isEmpty();
        const domain::JobState target = hasIncompleteDownloads
                                            ? domain::JobState::Downloading
                                            : domain::JobState::Polling;
        const auto res = chatStore_.transition(jobId, domain::JobState::Paused, target, {});
        if (!res.ok())
            return domain::Status::failure(res.error());
        rt.consecutiveTransientErrors = 0;
        emitEvent(rt, res.value());
        return domain::Status::success();
    }

    if (job.state == domain::JobState::Partial) {
        if (rt.downloads.isEmpty() && !job.remoteId.has_value()) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::Conflict,
                QStringLiteral("remoteId"),
                QStringLiteral("Partial job has no read-only download path available"),
                domain::RetryKind::UserDecision,
            });
        }
        const auto res = chatStore_.transition(jobId, domain::JobState::Partial, domain::JobState::Downloading, {});
        if (!res.ok())
            return domain::Status::failure(res.error());
        emitEvent(rt, res.value());
        return domain::Status::success();
    }

    return domain::Status::failure(domain::Error{
        domain::ErrorCode::Conflict,
        QStringLiteral("state"),
        QStringLiteral("Job cannot be resumed from current state"),
        domain::RetryKind::Never,
    });
}

domain::Status GenerationEngine::stopTracking(const domain::JobId &jobId)
{
    const auto rtRes = ensureRuntimeLoaded(jobId);
    if (!rtRes.ok())
        return domain::Status::failure(rtRes.error());
    JobRuntime &rt = *rtRes.value();

    const auto curRes = currentJob(jobId);
    if (!curRes.ok())
        return domain::Status::failure(curRes.error());
    const domain::JobState state = curRes.value().state;

    if (state != domain::JobState::Polling && state != domain::JobState::Downloading) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::Conflict,
            QStringLiteral("state"),
            QStringLiteral("Only polling or downloading jobs can stop tracking"),
            domain::RetryKind::Never,
        });
    }

    if (!rt.activeOpId.isEmpty()) {
        transport_.abortLocal(rt.activeOpId);
        rt.activeOpId.clear();
    }

    const auto res = chatStore_.transition(jobId, state, domain::JobState::Paused, {});
    if (!res.ok())
        return domain::Status::failure(res.error());
    emitEvent(rt, res.value());
    logPhase(jobId, QStringLiteral("paused_by_user"), std::nullopt, 0);
    return domain::Status::success();
}

domain::Status GenerationEngine::retryDownload(
    const domain::JobId &jobId,
    const domain::OutputId &outputId)
{
    const auto rtRes = ensureRuntimeLoaded(jobId);
    if (!rtRes.ok())
        return domain::Status::failure(rtRes.error());
    JobRuntime &rt = *rtRes.value();

    const auto curRes = currentJob(jobId);
    if (!curRes.ok())
        return domain::Status::failure(curRes.error());
    domain::Job job = curRes.value();

    if (job.state != domain::JobState::Partial && job.state != domain::JobState::Paused) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::Conflict,
            QStringLiteral("state"),
            QStringLiteral("Retry download is only allowed for partial or paused jobs"),
            domain::RetryKind::Never,
        });
    }

    PendingDownload *target = nullptr;
    for (auto &dl : rt.downloads) {
        if (dl.outputId == outputId) {
            target = &dl;
            break;
        }
    }
    if (!target || target->completed) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            QStringLiteral("outputId"),
            QStringLiteral("Missing output id not found for read-only retry"),
            domain::RetryKind::Never,
        });
    }

    const auto dlStateRes = chatStore_.transition(jobId, job.state, domain::JobState::Downloading, {});
    if (!dlStateRes.ok())
        return domain::Status::failure(dlStateRes.error());

    const auto status = downloadSingleOutput(rt, job, *target, activeCredentialRef_);
    bool allDone = true;
    for (const auto &dl : rt.downloads) {
        if (!dl.completed)
            allDone = false;
    }

    const domain::JobState nextState = allDone ? domain::JobState::Succeeded : domain::JobState::Partial;
    const std::optional<domain::Error> errOpt = status.ok() ? std::nullopt : std::optional<domain::Error>(status.error());
    const auto finalRes = chatStore_.transition(
        jobId,
        domain::JobState::Downloading,
        nextState,
        domain::JobPatch{std::nullopt, job.outputs, errOpt, std::nullopt});
    if (finalRes.ok())
        emitEvent(rt, finalRes.value());

    return status;
}

QList<domain::Job> GenerationEngine::recoverOnStartup(const domain::ChatId &chatId)
{
    QList<domain::Job> recovered;
    const auto pageRes = chatStore_.page(chatId, std::nullopt, 0);
    if (!pageRes.ok())
        return recovered;

    for (const auto &entry : pageRes.value()) {
        const domain::JobState st = entry.job.state;
        if (st == domain::JobState::Submitting) {
            const domain::Error err{
                domain::ErrorCode::TransportUnknown,
                std::nullopt,
                QStringLiteral("Application stopped after submit; check job status at provider"),
                domain::RetryKind::UserDecision,
            };
            const auto res = chatStore_.transition(
                entry.request.requestId,
                domain::JobState::Submitting,
                domain::JobState::Unknown,
                domain::JobPatch{std::nullopt, std::nullopt, err, std::nullopt});
            if (res.ok()) {
                recovered.append(res.value());
                logPhase(entry.request.requestId, QStringLiteral("recovered_unknown"), err.code, 0);
            }
        } else if (st == domain::JobState::Polling
                   || st == domain::JobState::Downloading
                   || st == domain::JobState::Saving) {
            const auto res = chatStore_.transition(
                entry.request.requestId,
                st,
                domain::JobState::Paused,
                {});
            if (res.ok()) {
                recovered.append(res.value());
                logPhase(entry.request.requestId, QStringLiteral("recovered_paused"), std::nullopt, 0);
            }
        }
    }
    return recovered;
}

QStringList GenerationEngine::missingOutputIds(const domain::JobId &jobId) const
{
    QStringList missing;
    const auto it = runtimes_.constFind(jobId);
    if (it == runtimes_.constEnd())
        return missing;
    for (const auto &dl : it.value().downloads) {
        if (!dl.completed)
            missing.append(dl.outputId);
    }
    return missing;
}

QString GenerationEngine::activeOperationId(const domain::JobId &jobId) const
{
    const auto it = runtimes_.constFind(jobId);
    return it == runtimes_.constEnd() ? QString() : it.value().activeOpId;
}

}  // namespace gladmediagen::app::jobs
