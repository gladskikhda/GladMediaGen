#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <QtGlobal>
#include <optional>

#include "domain/Ids.h"
#include "domain/MediaTypes.h"

namespace gladmediagen::domain {

enum class ModelKind {
    Image,
    Video,
};

enum class AuthKind {
    None,
    Bearer,
    ApiKeyHeader,
};

enum class ProtocolType {
    Sync,
    Async,
};

enum class ResultKind {
    Base64,
    Binary,
};

enum class FieldType {
    Enum,
    Int,
    Number,
    Bool,
    String,
};

struct ProviderConfig {
    ProviderId id;
    QString origin;
    AuthKind auth = AuthKind::None;
    int timeoutSec = 300;
    QString headerName;
};

struct FieldSpec {
    QString key;
    QString label;
    FieldType type = FieldType::String;
    QVariant defaultValue;
    bool required = false;
    QVariantList options;
    std::optional<double> min;
    std::optional<double> max;
    std::optional<double> step;
    QVariantMap when;
};

struct InputSpec {
    AssetKind kind = AssetKind::Image;
    InputRole role = InputRole::Reference;
    int minCount = 0;
    int maxCount = 1;
    qint64 maxBytes = 0;
};

struct ModeSpec {
    QString id;
    QList<FieldSpec> fields;
    QList<InputSpec> inputs;
};

struct ProtocolSpec {
    ProtocolType type = ProtocolType::Sync;
    QString submitPath;
    QVariantMap bodyMapping;
    ResultKind resultKind = ResultKind::Base64;
    QString resultPath;
    QString codec;
    QString pollPath;
    QString downloadPath;
    QString idPath;
    QString statusPath;
    QStringList pendingStates;
    QStringList readyStates;
    QStringList failedStates;
};

struct ModelProfile {
    int schemaVersion = 1;
    int revision = 1;
    bool enabled = false;
    ProviderConfig provider;
    ModelId modelId;
    ModelKind kind = ModelKind::Image;
    QList<ModeSpec> modes;
    ProtocolSpec protocol;
};

struct ValidationIssue {
    QString code;
    QString field;
    QString safeMessage;
    bool blocking = true;
};

}  // namespace gladmediagen::domain
