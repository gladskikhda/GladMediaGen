#include "catalog/ModelCatalog.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QSet>
#include <cmath>

#include "catalog/ProfileValidator.h"
#include "storage/AtomicJson.h"

namespace gladmediagen::catalog {

namespace {

bool scalarEquals(const QVariant &a, const QVariant &b)
{
    if (!a.isValid() || !b.isValid())
        return false;
    if (a.typeId() == QMetaType::Bool || b.typeId() == QMetaType::Bool)
        return a.typeId() == b.typeId() && a.toBool() == b.toBool();
    if (a.typeId() == QMetaType::QString || b.typeId() == QMetaType::QString)
        return a.typeId() == b.typeId() && a.toString() == b.toString();
    bool okA = false;
    bool okB = false;
    const double da = a.toDouble(&okA);
    const double db = b.toDouble(&okB);
    return okA && okB && da == db;
}

bool isNumericVariant(const QVariant &v, double *out = nullptr)
{
    if (!v.isValid() || v.typeId() == QMetaType::Bool || v.typeId() == QMetaType::QString)
        return false;
    bool ok = false;
    const double d = v.toDouble(&ok);
    if (!ok || !std::isfinite(d))
        return false;
    if (out)
        *out = d;
    return true;
}

bool isIntegerVariant(const QVariant &v, qint64 *out = nullptr)
{
    double d = 0.0;
    if (!isNumericVariant(v, &d))
        return false;
    if (std::floor(d) != d)
        return false;
    if (out)
        *out = static_cast<qint64>(d);
    return true;
}

std::optional<domain::AssetKind> kindFromTagPrefix(const QString &tag)
{
    if (tag.startsWith(QStringLiteral("@image")))
        return domain::AssetKind::Image;
    if (tag.startsWith(QStringLiteral("@video")))
        return domain::AssetKind::Video;
    if (tag.startsWith(QStringLiteral("@audio")))
        return domain::AssetKind::Audio;
    return std::nullopt;
}

const domain::ModeSpec *findMode(const domain::ModelProfile &profile, const QString &modeId)
{
    for (const auto &m : profile.modes) {
        if (m.id == modeId)
            return &m;
    }
    return nullptr;
}

}  // namespace

QString ModelCatalog::profileKey(const domain::ProviderId &providerId, const domain::ModelId &modelId)
{
    return providerId + QLatin1Char('\0') + modelId;
}

domain::Result<domain::ModelProfile> ModelCatalog::resolve(
    const domain::ProviderId &providerId,
    const domain::ModelId &modelId,
    int revision)
{
    const QString key = profileKey(providerId, modelId);
    const auto it = profiles_.constFind(key);
    if (it == profiles_.constEnd() || it.value().isEmpty()) {
        return domain::Result<domain::ModelProfile>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            QStringLiteral("modelId"),
            QStringLiteral("Model profile not found in catalog"),
            domain::RetryKind::Never,
        });
    }

    const auto &revs = it.value();
    if (revision <= 0)
        return domain::Result<domain::ModelProfile>::success(revs.last());

    const auto rit = revs.constFind(revision);
    if (rit == revs.constEnd()) {
        return domain::Result<domain::ModelProfile>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            QStringLiteral("revision"),
            QStringLiteral("Requested profile revision not found"),
            domain::RetryKind::Never,
        });
    }
    return domain::Result<domain::ModelProfile>::success(rit.value());
}

domain::Result<QList<domain::FieldSpec>> ModelCatalog::computeVisibleFields(
    const domain::ModelProfile &profile,
    const QString &mode,
    const QVariantMap &values)
{
    const domain::ModeSpec *modeSpec = findMode(profile, mode);
    if (!modeSpec) {
        return domain::Result<QList<domain::FieldSpec>>::failure(domain::Error{
            domain::ErrorCode::InvalidProfile,
            QStringLiteral("mode"),
            QStringLiteral("Mode is not defined in model profile"),
            domain::RetryKind::Never,
        });
    }

    QHash<QString, const domain::FieldSpec *> byKey;
    for (const auto &f : modeSpec->fields)
        byKey.insert(f.key, &f);

    QHash<QString, bool> visibleMemo;
    QSet<QString> visiting;

    auto effectiveValue = [&](const domain::FieldSpec &spec) -> QVariant {
        if (values.contains(spec.key) && values.value(spec.key).isValid())
            return values.value(spec.key);
        return spec.defaultValue;
    };

    std::function<bool(const QString &)> isVisible = [&](const QString &key) -> bool {
        if (visibleMemo.contains(key))
            return visibleMemo.value(key);
        if (visiting.contains(key))
            return false;
        const auto *spec = byKey.value(key, nullptr);
        if (!spec)
            return false;
        visiting.insert(key);
        bool visible = true;
        for (auto wit = spec->when.begin(); wit != spec->when.end(); ++wit) {
            if (!isVisible(wit.key())) {
                visible = false;
                break;
            }
            const auto *depSpec = byKey.value(wit.key(), nullptr);
            if (!depSpec || !scalarEquals(effectiveValue(*depSpec), wit.value())) {
                visible = false;
                break;
            }
        }
        visiting.remove(key);
        visibleMemo.insert(key, visible);
        return visible;
    };

    QList<domain::FieldSpec> result;
    for (const auto &f : modeSpec->fields) {
        if (isVisible(f.key))
            result.append(f);
    }
    return domain::Result<QList<domain::FieldSpec>>::success(result);
}

domain::Result<QList<domain::FieldSpec>> ModelCatalog::fields(
    const domain::ModelProfile &profile,
    const QString &mode,
    const QVariantMap &values)
{
    return computeVisibleFields(profile, mode, values);
}

QList<domain::ValidationIssue> ModelCatalog::validate(
    const domain::Draft &draft,
    const domain::ModelProfile &profile)
{
    return validateWithAssets(draft, profile, {});
}

QList<domain::ValidationIssue> ModelCatalog::validateWithAssets(
    const domain::Draft &draft,
    const domain::ModelProfile &profile,
    const QHash<domain::AssetId, domain::Asset> &assetsById) const
{
    QList<domain::ValidationIssue> issues;

    const domain::ModeSpec *modeSpec = findMode(profile, draft.mode);
    if (!modeSpec) {
        issues.append({
            QStringLiteral("unknown_mode"),
            QStringLiteral("mode"),
            QStringLiteral("Selected mode is not supported by this model profile"),
            true,
        });
        return issues;
    }

    const auto visibleRes = computeVisibleFields(profile, draft.mode, draft.values);
    if (!visibleRes.ok()) {
        issues.append({
            QStringLiteral("invalid_profile"),
            visibleRes.error().field.value_or(QStringLiteral("mode")),
            visibleRes.error().safeMessage,
            true,
        });
        return issues;
    }

    for (const auto &field : visibleRes.value()) {
        const bool hasExplicit = draft.values.contains(field.key) && draft.values.value(field.key).isValid();
        const QVariant val = hasExplicit ? draft.values.value(field.key) : field.defaultValue;

        if (!val.isValid() || val.isNull()) {
            if (field.required) {
                issues.append({
                    QStringLiteral("required_field"),
                    field.key,
                    QStringLiteral("Required field '%1' is missing").arg(field.key),
                    true,
                });
            }
            continue;
        }

        switch (field.type) {
        case domain::FieldType::Enum: {
            bool matched = false;
            for (const auto &opt : field.options) {
                if (scalarEquals(opt, val)) {
                    matched = true;
                    break;
                }
            }
            if (!matched) {
                issues.append({
                    QStringLiteral("invalid_enum"),
                    field.key,
                    QStringLiteral("Value for '%1' is not in allowed options").arg(field.key),
                    true,
                });
            }
            break;
        }
        case domain::FieldType::Int: {
            qint64 iv = 0;
            if (!isIntegerVariant(val, &iv)) {
                issues.append({
                    QStringLiteral("invalid_int"),
                    field.key,
                    QStringLiteral("Field '%1' must be an integer").arg(field.key),
                    true,
                });
                break;
            }
            if ((field.min.has_value() && static_cast<double>(iv) < *field.min)
                || (field.max.has_value() && static_cast<double>(iv) > *field.max)) {
                issues.append({
                    QStringLiteral("out_of_range"),
                    field.key,
                    QStringLiteral("Field '%1' is outside allowed range").arg(field.key),
                    true,
                });
                break;
            }
            if (field.step.has_value() && field.min.has_value() && *field.step > 0.0) {
                const double delta = static_cast<double>(iv) - *field.min;
                const double ratio = delta / *field.step;
                if (std::abs(ratio - std::round(ratio)) > 1e-6) {
                    issues.append({
                        QStringLiteral("invalid_step"),
                        field.key,
                        QStringLiteral("Field '%1' does not match required step").arg(field.key),
                        true,
                    });
                }
            }
            break;
        }
        case domain::FieldType::Number: {
            double dv = 0.0;
            if (!isNumericVariant(val, &dv)) {
                issues.append({
                    QStringLiteral("invalid_number"),
                    field.key,
                    QStringLiteral("Field '%1' must be a number").arg(field.key),
                    true,
                });
                break;
            }
            if ((field.min.has_value() && dv < *field.min) || (field.max.has_value() && dv > *field.max)) {
                issues.append({
                    QStringLiteral("out_of_range"),
                    field.key,
                    QStringLiteral("Field '%1' is outside allowed range").arg(field.key),
                    true,
                });
            }
            break;
        }
        case domain::FieldType::Bool:
            if (val.typeId() != QMetaType::Bool) {
                issues.append({
                    QStringLiteral("invalid_bool"),
                    field.key,
                    QStringLiteral("Field '%1' must be boolean").arg(field.key),
                    true,
                });
            }
            break;
        case domain::FieldType::String:
            if (val.typeId() != QMetaType::QString) {
                issues.append({
                    QStringLiteral("invalid_string"),
                    field.key,
                    QStringLiteral("Field '%1' must be a string").arg(field.key),
                    true,
                });
            } else if (field.required && val.toString().isEmpty()) {
                issues.append({
                    QStringLiteral("required_field"),
                    field.key,
                    QStringLiteral("Required field '%1' is empty").arg(field.key),
                    true,
                });
            }
            break;
        }
    }

    // --- Validate attachments against mode.inputs ---
    QHash<int, int> matchedCounts;
    for (const auto &binding : draft.bindings) {
        std::optional<domain::AssetKind> kind;
        qint64 assetBytes = -1;

        if (!assetsById.isEmpty()) {
            const auto ait = assetsById.constFind(binding.assetId);
            if (ait == assetsById.constEnd()) {
                issues.append({
                    QStringLiteral("missing_asset"),
                    binding.tag,
                    QStringLiteral("Referenced attachment '%1' is missing").arg(binding.tag),
                    true,
                });
                continue;
            }
            kind = ait.value().kind;
            assetBytes = ait.value().bytes;
        } else {
            kind = kindFromTagPrefix(binding.tag);
        }

        int matchedIdx = -1;
        for (int i = 0; i < modeSpec->inputs.size(); ++i) {
            const auto &spec = modeSpec->inputs[i];
            if (spec.role != binding.role)
                continue;
            if (!kind.has_value() || spec.kind == *kind) {
                matchedIdx = i;
                break;
            }
        }

        if (matchedIdx < 0) {
            issues.append({
                QStringLiteral("incompatible_input"),
                binding.tag,
                QStringLiteral("Attachment '%1' is not allowed in mode '%2'").arg(binding.tag, modeSpec->id),
                true,
            });
            continue;
        }

        const auto &spec = modeSpec->inputs[matchedIdx];
        if (assetBytes >= 0 && assetBytes > spec.maxBytes) {
            issues.append({
                QStringLiteral("asset_too_large"),
                binding.tag,
                QStringLiteral("Attachment '%1' exceeds maximum size limit").arg(binding.tag),
                true,
            });
        }
        matchedCounts[matchedIdx] = matchedCounts.value(matchedIdx, 0) + 1;
    }

    bool allOptionalRefs = !modeSpec->inputs.isEmpty();
    int totalRefCount = 0;
    for (int i = 0; i < modeSpec->inputs.size(); ++i) {
        const auto &spec = modeSpec->inputs[i];
        const int count = matchedCounts.value(i, 0);
        if (spec.role != domain::InputRole::Reference || spec.minCount > 0)
            allOptionalRefs = false;
        if (spec.role == domain::InputRole::Reference)
            totalRefCount += count;
        if (count < spec.minCount) {
            issues.append({
                QStringLiteral("missing_required_input"),
                QStringLiteral("inputs[%1]").arg(i),
                QStringLiteral("Mode '%1' requires at least %2 attachment(s) for slot %3")
                    .arg(modeSpec->id)
                    .arg(spec.minCount)
                    .arg(i),
                true,
            });
        }
        if (count > spec.maxCount) {
            issues.append({
                QStringLiteral("too_many_inputs"),
                QStringLiteral("inputs[%1]").arg(i),
                QStringLiteral("Mode '%1' allows at most %2 attachment(s) for slot %3")
                    .arg(modeSpec->id)
                    .arg(spec.maxCount)
                    .arg(i),
                true,
            });
        }
    }
    if (allOptionalRefs && totalRefCount == 0) {
        issues.append({
            QStringLiteral("missing_required_input"),
            QStringLiteral("inputs[0]"),
            QStringLiteral("Mode '%1' requires at least 1 reference attachment").arg(modeSpec->id),
            true,
        });
    }

    return issues;
}

domain::Status ModelCatalog::upsertProfile(const domain::ModelProfile &profile)
{
    const QJsonObject json = serializeProfile(profile);
    const auto validated = parseAndValidateProfile(json);
    if (!validated.ok())
        return domain::Status::failure(validated.error());

    const QString key = profileKey(validated.value().provider.id, validated.value().modelId);
    profiles_[key].insert(validated.value().revision, validated.value());
    return domain::Status::success();
}

bool ModelCatalog::removeProfile(const domain::ProviderId &providerId, const domain::ModelId &modelId)
{
    return profiles_.remove(profileKey(providerId, modelId)) > 0;
}

domain::Result<domain::ModelProfile> ModelCatalog::importProfileJson(
    const QJsonObject &json,
    bool *hadConflict)
{
    const auto validated = parseAndValidateProfile(json);
    if (!validated.ok())
        return validated;

    domain::ModelProfile imported = validated.value();
    // Untrusted imports are always disabled by default until verified and confirmed (docs/API.md §3).
    imported.enabled = false;

    const QString key = profileKey(imported.provider.id, imported.modelId);
    const bool conflict = profiles_.contains(key);
    if (hadConflict)
        *hadConflict = conflict;

    // Never let a re-imported lower/equal revision be shadowed by an existing higher revision.
    if (conflict && !profiles_[key].isEmpty() && imported.revision <= profiles_[key].lastKey())
        imported.revision = profiles_[key].lastKey() + 1;

    profiles_[key].insert(imported.revision, imported);
    return domain::Result<domain::ModelProfile>::success(imported);
}

domain::Result<QJsonObject> ModelCatalog::exportProfileJson(
    const domain::ProviderId &providerId,
    const domain::ModelId &modelId,
    int revision) const
{
    const auto res = const_cast<ModelCatalog *>(this)->resolve(providerId, modelId, revision);
    if (!res.ok())
        return domain::Result<QJsonObject>::failure(res.error());
    return domain::Result<QJsonObject>::success(serializeProfile(res.value()));
}

QList<domain::ModelProfile> ModelCatalog::listProfiles() const
{
    QList<domain::ModelProfile> result;
    for (auto it = profiles_.constBegin(); it != profiles_.constEnd(); ++it) {
        if (!it.value().isEmpty())
            result.append(it.value().last());
    }
    return result;
}

QList<int> ModelCatalog::revisionsFor(
    const domain::ProviderId &providerId,
    const domain::ModelId &modelId) const
{
    const auto it = profiles_.constFind(profileKey(providerId, modelId));
    if (it == profiles_.constEnd())
        return {};
    return it.value().keys();
}

domain::Status ModelCatalog::saveToFile(const QString &catalogJsonPath) const
{
    QJsonArray arr;
    for (auto it = profiles_.constBegin(); it != profiles_.constEnd(); ++it) {
        for (auto rit = it.value().constBegin(); rit != it.value().constEnd(); ++rit)
            arr.append(serializeProfile(rit.value()));
    }

    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(QStringLiteral("profiles"), arr);
    return storage::writeJsonAtomic(catalogJsonPath, root);
}

domain::Status ModelCatalog::loadFromFile(const QString &catalogJsonPath)
{
    if (!QFileInfo::exists(catalogJsonPath))
        return domain::Status::success();

    const auto readRes = storage::readJsonObject(catalogJsonPath);
    if (!readRes.ok())
        return domain::Status::failure(readRes.error());

    const QJsonObject root = readRes.value();
    if (root.value(QStringLiteral("schemaVersion")).toInt(0) != 1) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::InvalidProfile,
            QStringLiteral("schemaVersion"),
            QStringLiteral("Unsupported catalog schemaVersion"),
            domain::RetryKind::Never,
        });
    }

    QMap<QString, QMap<int, domain::ModelProfile>> loaded;
    const QJsonArray arr = root.value(QStringLiteral("profiles")).toArray();
    for (const QJsonValue &val : arr) {
        if (!val.isObject()) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::InvalidProfile,
                QStringLiteral("profiles"),
                QStringLiteral("Catalog profile entry must be an object"),
                domain::RetryKind::Never,
            });
        }
        const auto parsed = parseAndValidateProfile(val.toObject());
        if (!parsed.ok())
            return domain::Status::failure(parsed.error());
        const QString key = profileKey(parsed.value().provider.id, parsed.value().modelId);
        loaded[key].insert(parsed.value().revision, parsed.value());
    }

    profiles_ = std::move(loaded);
    return domain::Status::success();
}

}  // namespace gladmediagen::catalog
