#include "storage/ChatStore.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <algorithm>

#include "domain/DomainRules.h"
#include "domain/workspace/PathSafety.h"
#include "storage/AtomicJson.h"
#include "storage/StorageMigration.h"

namespace gladmediagen::storage {

namespace {

QString assetKindToString(domain::AssetKind kind)
{
    switch (kind) {
    case domain::AssetKind::Image:
        return QStringLiteral("image");
    case domain::AssetKind::Video:
        return QStringLiteral("video");
    case domain::AssetKind::Audio:
        return QStringLiteral("audio");
    }
    return QStringLiteral("image");
}

domain::AssetKind assetKindFromString(const QString &str)
{
    if (str == QLatin1String("video"))
        return domain::AssetKind::Video;
    if (str == QLatin1String("audio"))
        return domain::AssetKind::Audio;
    return domain::AssetKind::Image;
}

QString inputRoleToString(domain::InputRole role)
{
    switch (role) {
    case domain::InputRole::Reference:
        return QStringLiteral("reference");
    case domain::InputRole::FirstFrame:
        return QStringLiteral("first_frame");
    case domain::InputRole::LastFrame:
        return QStringLiteral("last_frame");
    case domain::InputRole::SourceVideo:
        return QStringLiteral("source_video");
    case domain::InputRole::SourceAudio:
        return QStringLiteral("source_audio");
    }
    return QStringLiteral("reference");
}

domain::InputRole inputRoleFromString(const QString &str)
{
    if (str == QLatin1String("first_frame"))
        return domain::InputRole::FirstFrame;
    if (str == QLatin1String("last_frame"))
        return domain::InputRole::LastFrame;
    if (str == QLatin1String("source_video"))
        return domain::InputRole::SourceVideo;
    if (str == QLatin1String("source_audio"))
        return domain::InputRole::SourceAudio;
    return domain::InputRole::Reference;
}

QString retryKindToString(domain::RetryKind kind)
{
    switch (kind) {
    case domain::RetryKind::Never:
        return QStringLiteral("never");
    case domain::RetryKind::ReadOnly:
        return QStringLiteral("readOnly");
    case domain::RetryKind::UserDecision:
        return QStringLiteral("userDecision");
    }
    return QStringLiteral("never");
}

domain::RetryKind retryKindFromString(const QString &str)
{
    if (str == QLatin1String("readOnly"))
        return domain::RetryKind::ReadOnly;
    if (str == QLatin1String("userDecision"))
        return domain::RetryKind::UserDecision;
    return domain::RetryKind::Never;
}

QJsonArray serializeBindings(const QList<domain::Binding> &bindings)
{
    QJsonArray arr;
    for (const auto &b : bindings) {
        QJsonObject obj;
        obj.insert(QStringLiteral("tag"), b.tag);
        obj.insert(QStringLiteral("assetId"), b.assetId);
        obj.insert(QStringLiteral("role"), inputRoleToString(b.role));
        arr.append(obj);
    }
    return arr;
}

QList<domain::Binding> parseBindings(const QJsonArray &arr)
{
    QList<domain::Binding> result;
    for (const QJsonValue &val : arr) {
        if (!val.isObject())
            continue;
        const QJsonObject obj = val.toObject();
        domain::Binding b;
        b.tag = obj.value(QStringLiteral("tag")).toString();
        b.assetId = obj.value(QStringLiteral("assetId")).toString();
        b.role = inputRoleFromString(obj.value(QStringLiteral("role")).toString());
        result.append(b);
    }
    return result;
}

QJsonArray serializeAssets(const QList<domain::Asset> &assets)
{
    QJsonArray arr;
    for (const auto &a : assets) {
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), a.id);
        obj.insert(QStringLiteral("kind"), assetKindToString(a.kind));
        obj.insert(QStringLiteral("relPath"), a.relPath);
        obj.insert(QStringLiteral("originalName"), a.originalName);
        obj.insert(QStringLiteral("mime"), a.mime);
        obj.insert(QStringLiteral("bytes"), a.bytes);
        obj.insert(QStringLiteral("sha256"), a.sha256);
        if (a.durationMs.has_value())
            obj.insert(QStringLiteral("durationMs"), *a.durationMs);
        arr.append(obj);
    }
    return arr;
}

QList<domain::Asset> parseAssets(const QJsonArray &arr)
{
    QList<domain::Asset> result;
    for (const QJsonValue &val : arr) {
        if (!val.isObject())
            continue;
        const QJsonObject obj = val.toObject();
        domain::Asset a;
        a.id = obj.value(QStringLiteral("id")).toString();
        a.kind = assetKindFromString(obj.value(QStringLiteral("kind")).toString());
        a.relPath = obj.value(QStringLiteral("relPath")).toString();
        a.originalName = obj.value(QStringLiteral("originalName")).toString();
        a.mime = obj.value(QStringLiteral("mime")).toString();
        a.bytes = obj.value(QStringLiteral("bytes")).toInteger(0);
        a.sha256 = obj.value(QStringLiteral("sha256")).toString();
        if (obj.contains(QStringLiteral("durationMs")))
            a.durationMs = obj.value(QStringLiteral("durationMs")).toInteger(0);
        result.append(a);
    }
    return result;
}

QJsonArray serializeOutputs(const QList<domain::Output> &outputs)
{
    QJsonArray arr;
    for (const auto &o : outputs) {
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), o.id);
        obj.insert(QStringLiteral("relPath"), o.relPath);
        obj.insert(QStringLiteral("mime"), o.mime);
        obj.insert(QStringLiteral("bytes"), o.bytes);
        obj.insert(QStringLiteral("sha256"), o.sha256);
        arr.append(obj);
    }
    return arr;
}

QList<domain::Output> parseOutputs(const QJsonArray &arr)
{
    QList<domain::Output> result;
    for (const QJsonValue &val : arr) {
        if (!val.isObject())
            continue;
        const QJsonObject obj = val.toObject();
        domain::Output o;
        o.id = obj.value(QStringLiteral("id")).toString();
        o.relPath = obj.value(QStringLiteral("relPath")).toString();
        o.mime = obj.value(QStringLiteral("mime")).toString();
        o.bytes = obj.value(QStringLiteral("bytes")).toInteger(0);
        o.sha256 = obj.value(QStringLiteral("sha256")).toString();
        result.append(o);
    }
    return result;
}

QJsonObject serializeJob(const domain::Job &job)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("schemaVersion"), kCurrentSchemaVersion);
    obj.insert(QStringLiteral("requestId"), job.requestId);
    obj.insert(QStringLiteral("state"), domain::jobStateToString(job.state));
    if (job.remoteId.has_value())
        obj.insert(QStringLiteral("remoteId"), *job.remoteId);
    obj.insert(QStringLiteral("updatedUtc"), job.updatedUtc.toUTC().toString(Qt::ISODateWithMs));
    obj.insert(QStringLiteral("outputs"), serializeOutputs(job.outputs));
    if (job.safeError.has_value()) {
        QJsonObject errObj;
        errObj.insert(QStringLiteral("code"), static_cast<int>(job.safeError->code));
        if (job.safeError->field.has_value())
            errObj.insert(QStringLiteral("field"), *job.safeError->field);
        errObj.insert(QStringLiteral("safeMessage"), job.safeError->safeMessage);
        errObj.insert(QStringLiteral("retryKind"), retryKindToString(job.safeError->retryKind));
        obj.insert(QStringLiteral("safeError"), errObj);
    }
    if (job.nextPollUtc.has_value())
        obj.insert(QStringLiteral("nextPollUtc"), job.nextPollUtc->toUTC().toString(Qt::ISODateWithMs));
    return obj;
}

domain::Result<domain::Job> parseJob(const QJsonObject &obj)
{
    const auto state = domain::jobStateFromString(obj.value(QStringLiteral("state")).toString());
    if (!state.has_value()) {
        return domain::Result<domain::Job>::failure(domain::Error{
            domain::ErrorCode::InvalidProfile,
            QStringLiteral("state"),
            QStringLiteral("Unknown job state in job.json"),
            domain::RetryKind::Never,
        });
    }

    domain::Job job;
    job.requestId = obj.value(QStringLiteral("requestId")).toString();
    job.state = *state;
    if (obj.contains(QStringLiteral("remoteId")))
        job.remoteId = obj.value(QStringLiteral("remoteId")).toString();
    job.updatedUtc = QDateTime::fromString(
        obj.value(QStringLiteral("updatedUtc")).toString(),
        Qt::ISODateWithMs);
    job.outputs = parseOutputs(obj.value(QStringLiteral("outputs")).toArray());
    if (obj.contains(QStringLiteral("safeError")) && obj.value(QStringLiteral("safeError")).isObject()) {
        const QJsonObject errObj = obj.value(QStringLiteral("safeError")).toObject();
        domain::Error err;
        err.code = static_cast<domain::ErrorCode>(errObj.value(QStringLiteral("code")).toInt(
            static_cast<int>(domain::ErrorCode::Internal)));
        if (errObj.contains(QStringLiteral("field")))
            err.field = errObj.value(QStringLiteral("field")).toString();
        err.safeMessage = errObj.value(QStringLiteral("safeMessage")).toString();
        err.retryKind = retryKindFromString(errObj.value(QStringLiteral("retryKind")).toString());
        job.safeError = err;
    }
    if (obj.contains(QStringLiteral("nextPollUtc"))) {
        job.nextPollUtc = QDateTime::fromString(
            obj.value(QStringLiteral("nextPollUtc")).toString(),
            Qt::ISODateWithMs);
    }
    return domain::Result<domain::Job>::success(job);
}

QJsonObject serializeRequest(const domain::RequestSnapshot &snapshot)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("schemaVersion"), kCurrentSchemaVersion);
    obj.insert(QStringLiteral("requestId"), snapshot.requestId);
    obj.insert(QStringLiteral("chatId"), snapshot.chatId);
    obj.insert(QStringLiteral("draftRevision"), snapshot.draftRevision);
    obj.insert(QStringLiteral("createdUtc"), snapshot.createdUtc.toUTC().toString(Qt::ISODateWithMs));
    obj.insert(QStringLiteral("prompt"), snapshot.prompt);
    obj.insert(QStringLiteral("bindings"), serializeBindings(snapshot.bindings));
    obj.insert(QStringLiteral("assets"), serializeAssets(snapshot.assets));
    obj.insert(QStringLiteral("providerId"), snapshot.providerId);
    obj.insert(QStringLiteral("modelId"), snapshot.modelId);
    obj.insert(QStringLiteral("mode"), snapshot.mode);
    obj.insert(QStringLiteral("values"), QJsonObject::fromVariantMap(snapshot.values));
    obj.insert(QStringLiteral("profileSnapshot"), snapshot.profileSnapshot);
    obj.insert(QStringLiteral("adapterVersion"), snapshot.adapterVersion);
    return obj;
}

domain::RequestSnapshot parseRequest(const QJsonObject &obj)
{
    domain::RequestSnapshot snap;
    snap.requestId = obj.value(QStringLiteral("requestId")).toString();
    snap.chatId = obj.value(QStringLiteral("chatId")).toString();
    snap.draftRevision = obj.value(QStringLiteral("draftRevision")).toInteger(0);
    snap.createdUtc = QDateTime::fromString(
        obj.value(QStringLiteral("createdUtc")).toString(),
        Qt::ISODateWithMs);
    snap.prompt = obj.value(QStringLiteral("prompt")).toString();
    snap.bindings = parseBindings(obj.value(QStringLiteral("bindings")).toArray());
    snap.assets = parseAssets(obj.value(QStringLiteral("assets")).toArray());
    snap.providerId = obj.value(QStringLiteral("providerId")).toString();
    snap.modelId = obj.value(QStringLiteral("modelId")).toString();
    snap.mode = obj.value(QStringLiteral("mode")).toString();
    snap.values = obj.value(QStringLiteral("values")).toObject().toVariantMap();
    snap.profileSnapshot = obj.value(QStringLiteral("profileSnapshot")).toObject();
    snap.adapterVersion = obj.value(QStringLiteral("adapterVersion")).toString();
    return snap;
}

}  // namespace

ChatStore::ChatStore(WorkspaceStore &workspace, domain::IClock &clock)
    : workspace_(workspace), clock_(clock)
{
}

domain::Result<domain::Draft> ChatStore::loadDraft(const domain::ChatId &chatId) const
{
    const QString chatPath = workspace_.chatDir(chatId);
    if (chatPath.isEmpty()) {
        return domain::Result<domain::Draft>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            QStringLiteral("chatId"),
            QStringLiteral("Chat not found"),
            domain::RetryKind::Never,
        });
    }

    const domain::ProjectId projectId = workspace_.projectIdForChat(chatId);
    const bool readOnly = workspace_.isProjectReadOnly(projectId);
    const QString draftPath = QDir(chatPath).filePath(QStringLiteral("draft.json"));

    const auto migRes = loadAndMigrateJson(draftPath, DocumentKind::Draft, readOnly, workspace_.writePolicy());
    if (!migRes.ok())
        return domain::Result<domain::Draft>::failure(migRes.error());

    const QJsonObject obj = migRes.value().object;
    domain::Draft draft;
    draft.revision = obj.value(QStringLiteral("revision")).toInteger(0);
    draft.prompt = obj.value(QStringLiteral("prompt")).toString();
    draft.bindings = parseBindings(obj.value(QStringLiteral("bindings")).toArray());
    draft.providerId = obj.value(QStringLiteral("providerId")).toString();
    draft.modelId = obj.value(QStringLiteral("modelId")).toString();
    draft.mode = obj.value(QStringLiteral("mode")).toString();
    draft.values = obj.value(QStringLiteral("values")).toObject().toVariantMap();

    const QJsonObject tagsObj = obj.value(QStringLiteral("nextTags")).toObject();
    for (auto it = tagsObj.begin(); it != tagsObj.end(); ++it)
        draft.nextTags.insert(assetKindFromString(it.key()), it.value().toInt(1));

    return domain::Result<domain::Draft>::success(draft);
}

domain::Result<domain::Revision> ChatStore::saveDraft(
    const domain::ChatId &chatId,
    domain::Revision expectedRevision,
    const domain::Draft &draft)
{
    const QString chatPath = workspace_.chatDir(chatId);
    if (chatPath.isEmpty()) {
        return domain::Result<domain::Revision>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            QStringLiteral("chatId"),
            QStringLiteral("Chat not found"),
            domain::RetryKind::Never,
        });
    }

    const domain::ProjectId projectId = workspace_.projectIdForChat(chatId);
    if (workspace_.isProjectReadOnly(projectId)) {
        return domain::Result<domain::Revision>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            std::nullopt,
            QStringLiteral("Project is opened read-only; draft cannot be saved"),
            domain::RetryKind::Never,
        });
    }

    const QString draftPath = QDir(chatPath).filePath(QStringLiteral("draft.json"));
    if (QFileInfo::exists(draftPath)) {
        const auto curRes = readJsonObject(draftPath);
        if (!curRes.ok())
            return domain::Result<domain::Revision>::failure(curRes.error());
        const int curSchema = curRes.value().value(QStringLiteral("schemaVersion")).toInt(0);
        if (curSchema > kCurrentSchemaVersion) {
            return domain::Result<domain::Revision>::failure(domain::Error{
                domain::ErrorCode::Conflict,
                QStringLiteral("schemaVersion"),
                QStringLiteral("Draft schemaVersion is newer than this application supports"),
                domain::RetryKind::Never,
            });
        }
        const domain::Revision diskRev = curRes.value().value(QStringLiteral("revision")).toInteger(0);
        if (diskRev != expectedRevision) {
            return domain::Result<domain::Revision>::failure(domain::Error{
                domain::ErrorCode::Conflict,
                QStringLiteral("revision"),
                QStringLiteral("Draft revision conflict; refusing to overwrite newer draft"),
                domain::RetryKind::UserDecision,
            });
        }
    } else if (expectedRevision != 0) {
        return domain::Result<domain::Revision>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            QStringLiteral("revision"),
            QStringLiteral("Draft revision mismatch"),
            domain::RetryKind::UserDecision,
        });
    }

    const domain::Revision newRevision = expectedRevision + 1;
    QJsonObject tagsObj;
    for (auto it = draft.nextTags.begin(); it != draft.nextTags.end(); ++it)
        tagsObj.insert(assetKindToString(it.key()), it.value());

    QJsonObject obj;
    obj.insert(QStringLiteral("schemaVersion"), kCurrentSchemaVersion);
    obj.insert(QStringLiteral("revision"), newRevision);
    obj.insert(QStringLiteral("prompt"), draft.prompt);
    obj.insert(QStringLiteral("bindings"), serializeBindings(draft.bindings));
    obj.insert(QStringLiteral("nextTags"), tagsObj);
    obj.insert(QStringLiteral("providerId"), draft.providerId);
    obj.insert(QStringLiteral("modelId"), draft.modelId);
    obj.insert(QStringLiteral("mode"), draft.mode);
    obj.insert(QStringLiteral("values"), QJsonObject::fromVariantMap(draft.values));

    const auto status = writeJsonAtomic(draftPath, obj, workspace_.writePolicy());
    if (!status.ok())
        return domain::Result<domain::Revision>::failure(status.error());

    return domain::Result<domain::Revision>::success(newRevision);
}

domain::Result<domain::RequestId> ChatStore::commitRequest(const domain::RequestSnapshot &snapshot)
{
    if (!domain::isSafePathSegment(snapshot.requestId)) {
        return domain::Result<domain::RequestId>::failure(domain::Error{
            domain::ErrorCode::ValidationFailed,
            QStringLiteral("requestId"),
            QStringLiteral("Invalid requestId"),
            domain::RetryKind::Never,
        });
    }

    const QString chatPath = workspace_.chatDir(snapshot.chatId);
    if (chatPath.isEmpty()) {
        return domain::Result<domain::RequestId>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            QStringLiteral("chatId"),
            QStringLiteral("Chat not found"),
            domain::RetryKind::Never,
        });
    }

    const domain::ProjectId projectId = workspace_.projectIdForChat(snapshot.chatId);
    if (workspace_.isProjectReadOnly(projectId)) {
        return domain::Result<domain::RequestId>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            std::nullopt,
            QStringLiteral("Project is opened read-only"),
            domain::RetryKind::Never,
        });
    }

    const QString entriesPath = QDir(chatPath).filePath(QStringLiteral("entries"));
    QDir().mkpath(entriesPath);

    const QString finalDir = QDir(entriesPath).filePath(snapshot.requestId);
    if (!domain::isPathWithinRoot(entriesPath, finalDir)) {
        return domain::Result<domain::RequestId>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            QStringLiteral("requestId"),
            QStringLiteral("Entry path escapes entries directory"),
            domain::RetryKind::Never,
        });
    }

    // History is immutable: refuse to overwrite an existing request entry.
    if (QFileInfo::exists(finalDir)) {
        return domain::Result<domain::RequestId>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            QStringLiteral("requestId"),
            QStringLiteral("History entry already exists and is immutable"),
            domain::RetryKind::Never,
        });
    }

    const QString stagingDir = QDir(entriesPath).filePath(QStringLiteral(".staging-") + snapshot.requestId);
    QDir(stagingDir).removeRecursively();
    if (!QDir().mkpath(QDir(stagingDir).filePath(QStringLiteral("outputs")))) {
        return domain::Result<domain::RequestId>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Unable to create staging directory for request"),
            domain::RetryKind::Never,
        });
    }

    domain::RequestSnapshot toWrite = snapshot;
    if (!toWrite.createdUtc.isValid())
        toWrite.createdUtc = clock_.nowUtc();

    const auto reqStatus = writeJsonAtomic(
        QDir(stagingDir).filePath(QStringLiteral("request.json")),
        serializeRequest(toWrite),
        workspace_.writePolicy());
    if (!reqStatus.ok()) {
        QDir(stagingDir).removeRecursively();
        return domain::Result<domain::RequestId>::failure(reqStatus.error());
    }

    domain::Job initialJob;
    initialJob.requestId = toWrite.requestId;
    initialJob.state = domain::JobState::Queued;
    initialJob.updatedUtc = clock_.nowUtc();

    const auto jobStatus = writeJsonAtomic(
        QDir(stagingDir).filePath(QStringLiteral("job.json")),
        serializeJob(initialJob),
        workspace_.writePolicy());
    if (!jobStatus.ok()) {
        QDir(stagingDir).removeRecursively();
        return domain::Result<domain::RequestId>::failure(jobStatus.error());
    }

    if (!QDir().rename(stagingDir, finalDir)) {
        QDir(stagingDir).removeRecursively();
        return domain::Result<domain::RequestId>::failure(domain::Error{
            domain::ErrorCode::Internal,
            std::nullopt,
            QStringLiteral("Failed to publish staged request entry"),
            domain::RetryKind::UserDecision,
        });
    }

    return domain::Result<domain::RequestId>::success(toWrite.requestId);
}

QString ChatStore::findEntryDir(const domain::RequestId &requestId, domain::ProjectId *outProjectId) const
{
    if (!domain::isSafePathSegment(requestId))
        return {};
    for (const auto &proj : workspace_.listProjects()) {
        for (const auto &chat : workspace_.listChats(proj.id)) {
            const QString chatPath = workspace_.chatDir(chat.id);
            const QString candidate = QDir(QDir(chatPath).filePath(QStringLiteral("entries"))).filePath(requestId);
            if (QFileInfo::exists(QDir(candidate).filePath(QStringLiteral("job.json")))) {
                if (outProjectId)
                    *outProjectId = proj.id;
                return candidate;
            }
        }
    }
    return {};
}

domain::Result<domain::Job> ChatStore::transition(
    const domain::RequestId &id,
    domain::JobState expectedState,
    domain::JobState newState,
    const domain::JobPatch &patch)
{
    domain::ProjectId projectId;
    const QString entryDir = findEntryDir(id, &projectId);
    if (entryDir.isEmpty()) {
        return domain::Result<domain::Job>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            QStringLiteral("requestId"),
            QStringLiteral("Job entry not found"),
            domain::RetryKind::Never,
        });
    }

    if (workspace_.isProjectReadOnly(projectId)) {
        return domain::Result<domain::Job>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            std::nullopt,
            QStringLiteral("Project is opened read-only"),
            domain::RetryKind::Never,
        });
    }

    const QString jobPath = QDir(entryDir).filePath(QStringLiteral("job.json"));
    const auto readRes = readJsonObject(jobPath);
    if (!readRes.ok())
        return domain::Result<domain::Job>::failure(readRes.error());

    const auto parsedRes = parseJob(readRes.value());
    if (!parsedRes.ok())
        return parsedRes;

    domain::Job job = parsedRes.value();
    if (job.state != expectedState) {
        return domain::Result<domain::Job>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            QStringLiteral("state"),
            QStringLiteral("Job state transition conflict"),
            domain::RetryKind::UserDecision,
        });
    }

    job.state = newState;
    job.updatedUtc = clock_.nowUtc();
    if (patch.remoteId.has_value())
        job.remoteId = patch.remoteId;
    if (patch.outputs.has_value())
        job.outputs = *patch.outputs;
    if (patch.safeError.has_value())
        job.safeError = patch.safeError;
    if (patch.nextPollUtc.has_value())
        job.nextPollUtc = patch.nextPollUtc;

    const auto writeStatus = writeJsonAtomic(jobPath, serializeJob(job), workspace_.writePolicy());
    if (!writeStatus.ok())
        return domain::Result<domain::Job>::failure(writeStatus.error());

    return domain::Result<domain::Job>::success(job);
}

domain::Result<QList<domain::HistoryEntry>> ChatStore::page(
    const domain::ChatId &chatId,
    const std::optional<domain::RequestId> &before,
    int limit)
{
    const QString chatPath = workspace_.chatDir(chatId);
    if (chatPath.isEmpty()) {
        return domain::Result<QList<domain::HistoryEntry>>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            QStringLiteral("chatId"),
            QStringLiteral("Chat not found"),
            domain::RetryKind::Never,
        });
    }

    const QDir entriesDir(QDir(chatPath).filePath(QStringLiteral("entries")));
    if (!entriesDir.exists())
        return domain::Result<QList<domain::HistoryEntry>>::success({});

    QList<domain::HistoryEntry> all;
    for (const QFileInfo &info : entriesDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (info.fileName().startsWith(QStringLiteral(".staging-")))
            continue;
        if (!domain::isPathWithinRoot(entriesDir.path(), info.filePath()))
            continue;

        const auto reqRes = readJsonObject(QDir(info.filePath()).filePath(QStringLiteral("request.json")));
        const auto jobRes = readJsonObject(QDir(info.filePath()).filePath(QStringLiteral("job.json")));
        if (!reqRes.ok() || !jobRes.ok())
            continue;

        const auto parsedJob = parseJob(jobRes.value());
        if (!parsedJob.ok())
            continue;

        all.append(domain::HistoryEntry{parseRequest(reqRes.value()), parsedJob.value()});
    }

    std::sort(all.begin(), all.end(), [](const domain::HistoryEntry &a, const domain::HistoryEntry &b) {
        if (a.request.createdUtc != b.request.createdUtc)
            return a.request.createdUtc > b.request.createdUtc;
        return a.request.requestId > b.request.requestId;
    });

    int startIdx = 0;
    if (before.has_value() && !before->isEmpty()) {
        for (int i = 0; i < all.size(); ++i) {
            if (all[i].request.requestId == *before) {
                startIdx = i + 1;
                break;
            }
        }
    }

    const int capped = limit > 0 ? limit : all.size();
    return domain::Result<QList<domain::HistoryEntry>>::success(all.mid(startIdx, capped));
}

domain::Status ChatStore::trashEntry(const domain::ChatId &chatId, const domain::RequestId &requestId)
{
    if (!domain::isSafePathSegment(requestId)) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::ValidationFailed,
            QStringLiteral("requestId"),
            QStringLiteral("Invalid requestId"),
            domain::RetryKind::Never,
        });
    }

    const QString chatPath = workspace_.chatDir(chatId);
    if (chatPath.isEmpty()) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            QStringLiteral("chatId"),
            QStringLiteral("Chat not found"),
            domain::RetryKind::Never,
        });
    }

    const domain::ProjectId projectId = workspace_.projectIdForChat(chatId);
    if (workspace_.isProjectReadOnly(projectId)) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::Conflict,
            std::nullopt,
            QStringLiteral("Проект открыт только для чтения."),
            domain::RetryKind::Never,
        });
    }

    const QString entriesPath = QDir(chatPath).filePath(QStringLiteral("entries"));
    const QString entryDir = QDir(entriesPath).filePath(requestId);
    if (!domain::isPathWithinRoot(entriesPath, entryDir)
        || domain::containsSymlinkEscape(entriesPath, entryDir)) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            QStringLiteral("requestId"),
            QStringLiteral("Entry path escapes entries directory"),
            domain::RetryKind::Never,
        });
    }

    if (!QFileInfo::exists(entryDir)) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            QStringLiteral("requestId"),
            QStringLiteral("Запись истории не найдена на диске."),
            domain::RetryKind::Never,
        });
    }

    const QString jobPath = QDir(entryDir).filePath(QStringLiteral("job.json"));
    if (QFileInfo::exists(jobPath)) {
        const auto jobRead = readJsonObject(jobPath);
        if (jobRead.ok()) {
            const auto parsedJob = parseJob(jobRead.value());
            if (parsedJob.ok()) {
                const auto s = parsedJob.value().state;
                const bool isActive = (s == domain::JobState::Queued
                                       || s == domain::JobState::Submitting
                                       || s == domain::JobState::Polling
                                       || s == domain::JobState::Downloading
                                       || s == domain::JobState::Saving);
                if (isActive) {
                    return domain::Status::failure(domain::Error{
                        domain::ErrorCode::Conflict,
                        QStringLiteral("state"),
                        QStringLiteral("Нельзя удалить активную задачу. Сначала остановите наблюдение."),
                        domain::RetryKind::Never,
                    });
                }
            }
        }
    }

    return workspace_.trashBackend()->moveToTrash(entryDir);
}

bool ChatStore::hasCommittedDraftRevision(
    const domain::ChatId &chatId,
    domain::Revision revision) const
{
    const auto entriesRes = const_cast<ChatStore *>(this)->page(chatId, std::nullopt, 0);
    if (!entriesRes.ok())
        return false;
    for (const auto &entry : entriesRes.value()) {
        if (entry.request.draftRevision == revision)
            return true;
    }
    return false;
}

}  // namespace gladmediagen::storage
