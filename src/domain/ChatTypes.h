#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QVariantMap>
#include <optional>

#include "domain/Error.h"
#include "domain/Ids.h"
#include "domain/MediaTypes.h"

namespace gladmediagen::domain {

enum class JobState {
    Queued,
    Submitting,
    Unknown,
    Polling,
    Downloading,
    Saving,
    Paused,
    Partial,
    Succeeded,
    Failed,
};

struct Draft {
    Revision revision = 0;
    QString prompt;
    QList<Binding> bindings;
    QMap<AssetKind, int> nextTags;
    ProviderId providerId;
    ModelId modelId;
    QString mode;
    QVariantMap values;
};

struct RequestSnapshot {
    RequestId requestId;
    ChatId chatId;
    Revision draftRevision = 0;
    QDateTime createdUtc;
    QString prompt;
    QList<Binding> bindings;
    QList<Asset> assets;
    ProviderId providerId;
    ModelId modelId;
    QString mode;
    QVariantMap values;
    QJsonObject profileSnapshot;
    QString adapterVersion;
};

struct JobPatch {
    std::optional<QString> remoteId;
    std::optional<QList<Output>> outputs;
    std::optional<Error> safeError;
    std::optional<QDateTime> nextPollUtc;
};

struct Job {
    RequestId requestId;
    JobState state = JobState::Queued;
    std::optional<QString> remoteId;
    QDateTime updatedUtc;
    QList<Output> outputs;
    std::optional<Error> safeError;
    std::optional<QDateTime> nextPollUtc;
};

struct HistoryEntry {
    RequestSnapshot request;
    Job job;
};

}  // namespace gladmediagen::domain
