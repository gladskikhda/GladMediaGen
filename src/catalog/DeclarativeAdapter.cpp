#include "catalog/DeclarativeAdapter.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSet>

#include "catalog/ModelCatalog.h"

namespace gladmediagen::catalog {

namespace {

void setNestedValue(QJsonObject &root, const QString &dottedPath, const QJsonValue &value)
{
    const QStringList parts = dottedPath.split(QLatin1Char('.'), Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return;
    if (parts.size() == 1) {
        root.insert(parts[0], value);
        return;
    }

    QJsonObject sub = root.value(parts[0]).toObject();
    setNestedValue(sub, parts.mid(1).join(QLatin1Char('.')), value);
    root.insert(parts[0], sub);
}

QList<QJsonValue> readPathValues(const QJsonValue &current, const QStringList &segments, int idx)
{
    if (idx >= segments.size())
        return {current};

    QString seg = segments[idx];
    bool expandArray = false;
    if (seg.endsWith(QStringLiteral("[]"))) {
        expandArray = true;
        seg.chop(2);
    }

    if (!current.isObject())
        return {};
    const QJsonValue next = current.toObject().value(seg);
    if (next.isUndefined() || next.isNull())
        return {};

    if (!expandArray)
        return readPathValues(next, segments, idx + 1);

    if (!next.isArray())
        return {};

    QList<QJsonValue> results;
    const QJsonArray arr = next.toArray();
    for (const QJsonValue &item : arr)
        results.append(readPathValues(item, segments, idx + 1));
    return results;
}

QString frameTypeString(domain::InputRole role)
{
    if (role == domain::InputRole::FirstFrame)
        return QStringLiteral("first");
    if (role == domain::InputRole::LastFrame)
        return QStringLiteral("last");
    return {};
}

QJsonObject buildTypedDataUriItem(
    const domain::Asset &asset,
    const QByteArray &bytes,
    const QString &frameType = {})
{
    const QString mime = asset.mime.isEmpty() ? QStringLiteral("application/octet-stream") : asset.mime;
    const QString dataUri = QStringLiteral("data:%1;base64,%2")
                                .arg(mime, QString::fromLatin1(bytes.toBase64()));
    QJsonObject item;
    QString typeKey = QStringLiteral("image_url");
    if (asset.kind == domain::AssetKind::Video)
        typeKey = QStringLiteral("video_url");
    else if (asset.kind == domain::AssetKind::Audio)
        typeKey = QStringLiteral("audio_url");
    item.insert(QStringLiteral("type"), typeKey);
    item.insert(typeKey, QJsonObject{{QStringLiteral("url"), dataUri}});
    if (!frameType.isEmpty())
        item.insert(QStringLiteral("frame_type"), frameType);
    return item;
}

QString sanitizeProviderMessage(const QString &raw)
{
    QString s = raw;
    for (QChar &ch : s) {
        if (ch.unicode() < 0x20 || ch.unicode() == 0x7F)
            ch = QLatin1Char(' ');
    }
    static const QRegularExpression multiSpaceRe(QStringLiteral("\\s+"));
    static const QRegularExpression dataUriRe(
        QStringLiteral("data:[A-Za-z0-9.+/=-]+;base64,[A-Za-z0-9+/=_-]+"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression bearerRe(
        QStringLiteral("Bearer\\s+\\S+"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression skRe(QStringLiteral("\\bsk-[A-Za-z0-9._-]+"));
    static const QRegularExpression urlRe(
        QStringLiteral("https?://\\S+"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression macPathRe(QStringLiteral("/Users/\\S+"));
    static const QRegularExpression winPathRe(
        QStringLiteral("[A-Za-z]:\\\\\\S+"));

    s.replace(dataUriRe, QStringLiteral("[data-uri]"));
    s.replace(bearerRe, QStringLiteral("Bearer [redacted]"));
    s.replace(skRe, QStringLiteral("[key-redacted]"));
    s.replace(urlRe, QStringLiteral("[url]"));
    s.replace(macPathRe, QStringLiteral("[path]"));
    s.replace(winPathRe, QStringLiteral("[path]"));
    s = s.trimmed().replace(multiSpaceRe, QStringLiteral(" "));
    if (s.size() > 200)
        s = s.left(197) + QStringLiteral("...");
    return s;
}

bool isSafeFieldToken(const QString &field)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_.-]{1,64}$"));
    return re.match(field).hasMatch();
}

QString extractSafeProviderError(const domain::TransportReply &reply, std::optional<QString> *outField)
{
    if (outField)
        outField->reset();

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(reply.body, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return {};

    const QJsonObject obj = doc.object();
    QString rawMsg;
    QString rawField;

    const QJsonValue errVal = obj.value(QStringLiteral("error"));
    if (errVal.isObject()) {
        const QJsonObject errObj = errVal.toObject();
        if (errObj.value(QStringLiteral("message")).isString())
            rawMsg = errObj.value(QStringLiteral("message")).toString();
        if (errObj.value(QStringLiteral("param")).isString())
            rawField = errObj.value(QStringLiteral("param")).toString();
        else if (errObj.value(QStringLiteral("field")).isString())
            rawField = errObj.value(QStringLiteral("field")).toString();
    } else if (errVal.isString()) {
        rawMsg = errVal.toString();
    }

    if (rawMsg.isEmpty() && obj.value(QStringLiteral("message")).isString())
        rawMsg = obj.value(QStringLiteral("message")).toString();

    if (rawMsg.isEmpty()) {
        const QJsonValue detailVal = obj.value(QStringLiteral("detail"));
        if (detailVal.isString()) {
            rawMsg = detailVal.toString();
        } else if (detailVal.isArray() && !detailVal.toArray().isEmpty()) {
            const QJsonValue first = detailVal.toArray().first();
            if (first.isObject()) {
                const QJsonObject firstObj = first.toObject();
                if (firstObj.value(QStringLiteral("msg")).isString())
                    rawMsg = firstObj.value(QStringLiteral("msg")).toString();
                if (rawField.isEmpty() && firstObj.value(QStringLiteral("loc")).isArray()) {
                    const QJsonArray loc = firstObj.value(QStringLiteral("loc")).toArray();
                    if (!loc.isEmpty() && loc.last().isString())
                        rawField = loc.last().toString();
                }
            }
        }
    }

    if (outField && isSafeFieldToken(rawField))
        *outField = rawField;

    return sanitizeProviderMessage(rawMsg);
}

QString formatHttpError(int status, const QString &safeDetail, const QString &fallback)
{
    const QString detail = safeDetail.isEmpty() ? fallback : safeDetail;
    return QStringLiteral("HTTP %1: %2").arg(status).arg(detail);
}

domain::Result<QJsonObject> parseJsonReplyBody(const domain::TransportReply &reply)
{
    if (reply.transportError.has_value())
        return domain::Result<QJsonObject>::failure(*reply.transportError);
    if (reply.timedOut) {
        return domain::Result<QJsonObject>::failure(domain::Error{
            domain::ErrorCode::TransportUnknown,
            std::nullopt,
            QStringLiteral("Request timed out; check remote job status manually"),
            domain::RetryKind::UserDecision,
        });
    }
    if (reply.httpStatus == 401 || reply.httpStatus == 403) {
        std::optional<QString> field;
        const QString msg = extractSafeProviderError(reply, &field);
        return domain::Result<QJsonObject>::failure(domain::Error{
            domain::ErrorCode::Credentials,
            field,
            formatHttpError(
                reply.httpStatus,
                msg,
                QStringLiteral("Authentication failed; check provider credentials")),
            domain::RetryKind::Never,
        });
    }
    if (reply.httpStatus == 429) {
        std::optional<QString> field;
        const QString msg = extractSafeProviderError(reply, &field);
        return domain::Result<QJsonObject>::failure(domain::Error{
            domain::ErrorCode::RateLimit,
            field,
            formatHttpError(
                reply.httpStatus,
                msg,
                QStringLiteral("Provider rate limit exceeded")),
            domain::RetryKind::ReadOnly,
        });
    }
    if (reply.httpStatus == 404 || reply.httpStatus == 410) {
        std::optional<QString> field;
        const QString msg = extractSafeProviderError(reply, &field);
        return domain::Result<QJsonObject>::failure(domain::Error{
            domain::ErrorCode::Expired,
            field,
            formatHttpError(
                reply.httpStatus,
                msg,
                QStringLiteral("Remote job or result is no longer available")),
            domain::RetryKind::Never,
        });
    }
    if (reply.httpStatus < 200 || reply.httpStatus >= 300) {
        std::optional<QString> field;
        const QString msg = extractSafeProviderError(reply, &field);
        return domain::Result<QJsonObject>::failure(domain::Error{
            domain::ErrorCode::ValidationFailed,
            field,
            formatHttpError(
                reply.httpStatus,
                msg,
                QStringLiteral("Provider returned non-success status")),
            domain::RetryKind::Never,
        });
    }

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(reply.body, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return domain::Result<QJsonObject>::failure(domain::Error{
            domain::ErrorCode::InvalidProfile,
            std::nullopt,
            QStringLiteral("Provider response is not a valid JSON object"),
            domain::RetryKind::Never,
        });
    }
    return domain::Result<QJsonObject>::success(doc.object());
}

}  // namespace

DeclarativeAdapter::DeclarativeAdapter(AssetBytesLoader bytesLoader)
    : bytesLoader_(std::move(bytesLoader))
{
}

domain::Result<domain::RequestPlan> DeclarativeAdapter::build(
    const domain::RequestSnapshot &snapshot,
    const domain::ModelProfile &profile)
{
    const auto visibleRes = ModelCatalog::computeVisibleFields(profile, snapshot.mode, snapshot.values);
    if (!visibleRes.ok())
        return domain::Result<domain::RequestPlan>::failure(visibleRes.error());

    QHash<QString, domain::FieldSpec> visibleByKey;
    for (const auto &f : visibleRes.value())
        visibleByKey.insert(f.key, f);

    QHash<domain::AssetId, domain::Asset> assetsById;
    for (const auto &a : snapshot.assets)
        assetsById.insert(a.id, a);

    auto encodeAssets = [&](bool framesOnly) -> domain::Result<QJsonArray> {
        QJsonArray arr;
        for (const auto &binding : snapshot.bindings) {
            const bool isFrame = (binding.role == domain::InputRole::FirstFrame
                                  || binding.role == domain::InputRole::LastFrame);
            if (framesOnly != isFrame)
                continue;

            const auto ait = assetsById.constFind(binding.assetId);
            if (ait == assetsById.constEnd()) {
                return domain::Result<QJsonArray>::failure(domain::Error{
                    domain::ErrorCode::MissingAsset,
                    binding.tag,
                    QStringLiteral("Referenced attachment '%1' not found in snapshot").arg(binding.tag),
                    domain::RetryKind::Never,
                });
            }

            QByteArray rawBytes;
            if (bytesLoader_) {
                const auto loaded = bytesLoader_(ait.value());
                if (!loaded.ok())
                    return domain::Result<QJsonArray>::failure(loaded.error());
                rawBytes = loaded.value();
            } else {
                return domain::Result<QJsonArray>::failure(domain::Error{
                    domain::ErrorCode::MissingAsset,
                    binding.tag,
                    QStringLiteral("No asset byte loader configured for attachment encoding"),
                    domain::RetryKind::Never,
                });
            }

            arr.append(buildTypedDataUriItem(
                ait.value(),
                rawBytes,
                framesOnly ? frameTypeString(binding.role) : QString()));
        }
        return domain::Result<QJsonArray>::success(arr);
    };

    QJsonObject body;
    for (auto it = profile.protocol.bodyMapping.constBegin();
         it != profile.protocol.bodyMapping.constEnd();
         ++it) {
        const QString &destPath = it.key();
        const QVariant &spec = it.value();

        if (spec.typeId() == QMetaType::QVariantMap) {
            const QVariantMap constMap = spec.toMap();
            setNestedValue(body, destPath, QJsonValue::fromVariant(constMap.value(QStringLiteral("const"))));
            continue;
        }

        const QString src = spec.toString();
        if (src == QLatin1String("$model")) {
            setNestedValue(body, destPath, profile.modelId);
        } else if (src == QLatin1String("$prompt")) {
            setNestedValue(body, destPath, snapshot.prompt);
        } else if (src == QLatin1String("$references")) {
            const auto refRes = encodeAssets(false);
            if (!refRes.ok())
                return domain::Result<domain::RequestPlan>::failure(refRes.error());
            if (!refRes.value().isEmpty())
                setNestedValue(body, destPath, refRes.value());
        } else if (src == QLatin1String("$frames")) {
            const auto frameRes = encodeAssets(true);
            if (!frameRes.ok())
                return domain::Result<domain::RequestPlan>::failure(frameRes.error());
            if (!frameRes.value().isEmpty())
                setNestedValue(body, destPath, frameRes.value());
        } else if (src.startsWith(QStringLiteral("$fields."))) {
            const QString fieldKey = src.mid(QStringLiteral("$fields.").size());
            // Hidden fields are never serialized into the outbound request plan.
            if (!visibleByKey.contains(fieldKey))
                continue;
            const auto &fieldSpec = visibleByKey[fieldKey];
            QVariant value;
            if (snapshot.values.contains(fieldKey) && snapshot.values.value(fieldKey).isValid())
                value = snapshot.values.value(fieldKey);
            else
                value = fieldSpec.defaultValue;

            if (!value.isValid() || value.isNull()) {
                if (fieldSpec.required) {
                    return domain::Result<domain::RequestPlan>::failure(domain::Error{
                        domain::ErrorCode::ValidationFailed,
                        fieldKey,
                        QStringLiteral("Required field '%1' is missing").arg(fieldKey),
                        domain::RetryKind::Never,
                    });
                }
                continue;
            }
            // Preserve false and 0 explicitly.
            setNestedValue(body, destPath, QJsonValue::fromVariant(value));
        } else {
            return domain::Result<domain::RequestPlan>::failure(domain::Error{
                domain::ErrorCode::InvalidProfile,
                destPath,
                QStringLiteral("Unsupported body mapping source"),
                domain::RetryKind::Never,
            });
        }
    }

    domain::RequestPlan plan;
    plan.operationId = snapshot.requestId + QStringLiteral("-submit");
    plan.requestId = snapshot.requestId;
    plan.method = domain::HttpMethod::Post;
    plan.origin = profile.provider.origin;
    plan.path = profile.protocol.submitPath;
    plan.headers.insert(QStringLiteral("Content-Type"), QStringLiteral("application/json"));
    plan.body = QJsonDocument(body).toJson(QJsonDocument::Compact);
    plan.timeoutSec = profile.provider.timeoutSec;
    plan.isPaidSubmit = true;
    plan.allowAutoRetry = false;
    return domain::Result<domain::RequestPlan>::success(plan);
}

domain::Result<domain::SubmitOutcome> DeclarativeAdapter::parseSubmit(
    const domain::TransportReply &reply,
    const domain::ModelProfile &profile)
{
    const auto jsonRes = parseJsonReplyBody(reply);
    if (!jsonRes.ok())
        return domain::Result<domain::SubmitOutcome>::failure(jsonRes.error());

    const QJsonObject root = jsonRes.value();
    domain::SubmitOutcome outcome;

    if (profile.protocol.type == domain::ProtocolType::Async) {
        const QStringList segs = profile.protocol.idPath.split(QLatin1Char('.'), Qt::SkipEmptyParts);
        const auto values = readPathValues(root, segs, 0);
        if (values.isEmpty() || !values[0].isString() || values[0].toString().isEmpty()) {
            return domain::Result<domain::SubmitOutcome>::failure(domain::Error{
                domain::ErrorCode::InvalidProfile,
                profile.protocol.idPath,
                QStringLiteral("Async submit response is missing remote job id"),
                domain::RetryKind::Never,
            });
        }
        outcome.isAsync = true;
        outcome.remoteId = values[0].toString();
        return domain::Result<domain::SubmitOutcome>::success(outcome);
    }

    // Sync base64 outputs.
    const QStringList segs = profile.protocol.resultPath.split(QLatin1Char('.'), Qt::SkipEmptyParts);
    const auto values = readPathValues(root, segs, 0);
    if (values.isEmpty()) {
        return domain::Result<domain::SubmitOutcome>::failure(domain::Error{
            domain::ErrorCode::InvalidMedia,
            profile.protocol.resultPath,
            QStringLiteral("Submit response contains no outputs at resultPath"),
            domain::RetryKind::Never,
        });
    }

    outcome.isAsync = false;
    for (const QJsonValue &v : values) {
        if (!v.isString()) {
            return domain::Result<domain::SubmitOutcome>::failure(domain::Error{
                domain::ErrorCode::InvalidMedia,
                profile.protocol.resultPath,
                QStringLiteral("Expected base64 string output"),
                domain::RetryKind::Never,
            });
        }
        const QByteArray b64 = v.toString().toLatin1();
        const auto decoded = QByteArray::fromBase64Encoding(b64);
        if (!decoded || decoded.decoded.isEmpty()) {
            return domain::Result<domain::SubmitOutcome>::failure(domain::Error{
                domain::ErrorCode::InvalidMedia,
                profile.protocol.resultPath,
                QStringLiteral("Output payload is not valid base64"),
                domain::RetryKind::Never,
            });
        }
        outcome.rawOutputs.append(decoded.decoded);
    }
    return domain::Result<domain::SubmitOutcome>::success(outcome);
}

domain::Result<domain::PollOutcome> DeclarativeAdapter::parsePoll(
    const domain::TransportReply &reply,
    const domain::ModelProfile &profile)
{
    const auto jsonRes = parseJsonReplyBody(reply);
    if (!jsonRes.ok())
        return domain::Result<domain::PollOutcome>::failure(jsonRes.error());

    const QStringList segs = profile.protocol.statusPath.split(QLatin1Char('.'), Qt::SkipEmptyParts);
    const auto values = readPathValues(jsonRes.value(), segs, 0);
    if (values.isEmpty() || !values[0].isString()) {
        return domain::Result<domain::PollOutcome>::failure(domain::Error{
            domain::ErrorCode::InvalidProfile,
            profile.protocol.statusPath,
            QStringLiteral("Poll response is missing status string"),
            domain::RetryKind::UserDecision,
        });
    }

    const QString state = values[0].toString();
    domain::PollOutcome outcome;
    if (profile.protocol.pendingStates.contains(state)) {
        outcome.status = domain::PollStatus::Pending;
        return domain::Result<domain::PollOutcome>::success(outcome);
    }
    if (profile.protocol.readyStates.contains(state)) {
        outcome.status = domain::PollStatus::Ready;
        return domain::Result<domain::PollOutcome>::success(outcome);
    }
    if (profile.protocol.failedStates.contains(state)) {
        outcome.status = domain::PollStatus::Failed;
        outcome.safeError = domain::Error{
            domain::ErrorCode::Internal,
            std::nullopt,
            QStringLiteral("Remote generation job reported failure"),
            domain::RetryKind::Never,
        };
        return domain::Result<domain::PollOutcome>::success(outcome);
    }

    return domain::Result<domain::PollOutcome>::failure(domain::Error{
        domain::ErrorCode::TransportUnknown,
        profile.protocol.statusPath,
        QStringLiteral("Unrecognized remote job status; pausing for user inspection"),
        domain::RetryKind::UserDecision,
    });
}

}  // namespace gladmediagen::catalog
