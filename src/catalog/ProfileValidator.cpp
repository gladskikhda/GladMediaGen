#include "catalog/ProfileValidator.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <cmath>

namespace gladmediagen::catalog {

namespace {

domain::Result<domain::ModelProfile> invalid(const QString &field, const QString &message)
{
    return domain::Result<domain::ModelProfile>::failure(domain::Error{
        domain::ErrorCode::InvalidProfile,
        field,
        message,
        domain::RetryKind::Never,
    });
}

bool checkAllowedKeys(const QJsonObject &obj, const QSet<QString> &allowed, const QString &prefix, QString *badKey)
{
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (!allowed.contains(it.key())) {
            if (badKey)
                *badKey = prefix.isEmpty() ? it.key() : QStringLiteral("%1.%2").arg(prefix, it.key());
            return false;
        }
    }
    return true;
}

bool isExactInt(const QJsonValue &val, qint64 *out = nullptr)
{
    if (!val.isDouble())
        return false;
    const double d = val.toDouble();
    if (!std::isfinite(d) || std::floor(d) != d)
        return false;
    if (out)
        *out = static_cast<qint64>(d);
    return true;
}

bool isValidHttpRelativePath(const QString &path)
{
    if (path.isEmpty() || !path.startsWith(QLatin1Char('/')) || path.startsWith(QStringLiteral("//")))
        return false;
    if (path.contains(QStringLiteral("..")) || path.contains(QLatin1Char(' ')))
        return false;
    return true;
}

bool isValidDottedBodyPath(const QString &path)
{
    static const QRegularExpression re(QStringLiteral("^[a-zA-Z0-9_]+(\\.[a-zA-Z0-9_]+)*$"));
    return re.match(path).hasMatch();
}

bool isValidReadPath(const QString &path, bool allowArrayBracket)
{
    static const QRegularExpression reNoArray(QStringLiteral("^[a-zA-Z0-9_]+(\\.[a-zA-Z0-9_]+)*$"));
    static const QRegularExpression reArray(QStringLiteral("^[a-zA-Z0-9_]+(\\[\\])?(\\.[a-zA-Z0-9_]+(\\[\\])?)*$"));
    return allowArrayBracket ? reArray.match(path).hasMatch() : reNoArray.match(path).hasMatch();
}

bool bodyPathsOverlap(const QStringList &paths, QString *conflictField)
{
    for (int i = 0; i < paths.size(); ++i) {
        const QString &a = paths[i];
        for (int j = i + 1; j < paths.size(); ++j) {
            const QString &b = paths[j];
            if (a == b || b.startsWith(a + QLatin1Char('.')) || a.startsWith(b + QLatin1Char('.'))) {
                if (conflictField)
                    *conflictField = QStringLiteral("protocol.body.%1").arg(b);
                return true;
            }
        }
    }
    return false;
}

bool variantEquals(const QVariant &a, const QVariant &b)
{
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

bool hasWhenCycle(const QList<domain::FieldSpec> &fields, QString *cycleField)
{
    QHash<QString, const domain::FieldSpec *> byKey;
    for (const auto &f : fields)
        byKey.insert(f.key, &f);

    // 0 = unvisited, 1 = visiting, 2 = visited
    QHash<QString, int> state;
    std::function<bool(const QString &)> dfs = [&](const QString &key) -> bool {
        state[key] = 1;
        const auto *spec = byKey.value(key, nullptr);
        if (spec) {
            for (auto it = spec->when.begin(); it != spec->when.end(); ++it) {
                const QString &dep = it.key();
                if (state.value(dep, 0) == 1) {
                    if (cycleField)
                        *cycleField = key;
                    return true;
                }
                if (state.value(dep, 0) == 0 && dfs(dep))
                    return true;
            }
        }
        state[key] = 2;
        return false;
    };

    for (const auto &f : fields) {
        if (state.value(f.key, 0) == 0 && dfs(f.key))
            return true;
    }
    return false;
}

QString authKindToString(domain::AuthKind auth)
{
    switch (auth) {
    case domain::AuthKind::None:
        return QStringLiteral("none");
    case domain::AuthKind::Bearer:
        return QStringLiteral("bearer");
    case domain::AuthKind::ApiKeyHeader:
        return QStringLiteral("apiKeyHeader");
    }
    return QStringLiteral("none");
}

QString modelKindToString(domain::ModelKind kind)
{
    return kind == domain::ModelKind::Video ? QStringLiteral("video") : QStringLiteral("image");
}

QString fieldTypeToString(domain::FieldType type)
{
    switch (type) {
    case domain::FieldType::Enum:
        return QStringLiteral("enum");
    case domain::FieldType::Int:
        return QStringLiteral("int");
    case domain::FieldType::Number:
        return QStringLiteral("number");
    case domain::FieldType::Bool:
        return QStringLiteral("bool");
    case domain::FieldType::String:
        return QStringLiteral("string");
    }
    return QStringLiteral("string");
}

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

}  // namespace

bool containsForbiddenSecretKey(const QJsonValue &value, QString *foundPath, const QString &path)
{
    static const QRegularExpression secretRe(
        QStringLiteral("(api[_-]?key|secret|password|access[_-]?token|refresh[_-]?token)"),
        QRegularExpression::CaseInsensitiveOption);

    if (value.isObject()) {
        const QJsonObject obj = value.toObject();
        for (auto it = obj.begin(); it != obj.end(); ++it) {
            const QString childPath = path.isEmpty() ? it.key() : QStringLiteral("%1.%2").arg(path, it.key());
            if (secretRe.match(it.key()).hasMatch()) {
                if (foundPath)
                    *foundPath = childPath;
                return true;
            }
            if (containsForbiddenSecretKey(it.value(), foundPath, childPath))
                return true;
        }
    } else if (value.isArray()) {
        const QJsonArray arr = value.toArray();
        for (int i = 0; i < arr.size(); ++i) {
            const QString childPath = QStringLiteral("%1[%2]").arg(path).arg(i);
            if (containsForbiddenSecretKey(arr[i], foundPath, childPath))
                return true;
        }
    }
    return false;
}

domain::Result<domain::ModelProfile> parseAndValidateProfile(const QJsonObject &json)
{
    QString secretPath;
    if (containsForbiddenSecretKey(json, &secretPath))
        return invalid(secretPath, QStringLiteral("Profiles must not contain secrets or API key fields"));

    static const QSet<QString> rootAllowed = {
        QStringLiteral("schemaVersion"),
        QStringLiteral("revision"),
        QStringLiteral("enabled"),
        QStringLiteral("provider"),
        QStringLiteral("model"),
        QStringLiteral("protocol"),
    };
    QString badKey;
    if (!checkAllowedKeys(json, rootAllowed, {}, &badKey))
        return invalid(badKey, QStringLiteral("Unexpected top-level field in profile"));

    for (const auto &req : rootAllowed) {
        if (!json.contains(req))
            return invalid(req, QStringLiteral("Missing required profile field"));
    }

    qint64 schemaVer = 0;
    if (!isExactInt(json.value(QStringLiteral("schemaVersion")), &schemaVer) || schemaVer != 1)
        return invalid(QStringLiteral("schemaVersion"), QStringLiteral("Only profile schemaVersion 1 is supported"));

    qint64 revision = 0;
    if (!isExactInt(json.value(QStringLiteral("revision")), &revision) || revision < 1)
        return invalid(QStringLiteral("revision"), QStringLiteral("Profile revision must be an integer >= 1"));

    if (!json.value(QStringLiteral("enabled")).isBool())
        return invalid(QStringLiteral("enabled"), QStringLiteral("Field 'enabled' must be boolean"));

    domain::ModelProfile profile;
    profile.schemaVersion = static_cast<int>(schemaVer);
    profile.revision = static_cast<int>(revision);
    profile.enabled = json.value(QStringLiteral("enabled")).toBool();

    // --- provider ---
    if (!json.value(QStringLiteral("provider")).isObject())
        return invalid(QStringLiteral("provider"), QStringLiteral("Provider must be an object"));
    const QJsonObject provObj = json.value(QStringLiteral("provider")).toObject();
    static const QSet<QString> provAllowed = {
        QStringLiteral("id"),
        QStringLiteral("origin"),
        QStringLiteral("auth"),
        QStringLiteral("timeoutSec"),
        QStringLiteral("headerName"),
    };
    if (!checkAllowedKeys(provObj, provAllowed, QStringLiteral("provider"), &badKey))
        return invalid(badKey, QStringLiteral("Unexpected field in provider"));

    static const QRegularExpression provIdRe(QStringLiteral("^[a-z0-9][a-z0-9._-]*$"));
    profile.provider.id = provObj.value(QStringLiteral("id")).toString();
    if (!provIdRe.match(profile.provider.id).hasMatch())
        return invalid(QStringLiteral("provider.id"), QStringLiteral("Invalid provider id"));

    const QString origin = provObj.value(QStringLiteral("origin")).toString();
    const QUrl originUrl(origin);
    if (!origin.startsWith(QStringLiteral("https://"))
        || !originUrl.isValid()
        || originUrl.host().isEmpty()
        || !originUrl.userInfo().isEmpty()
        || (!originUrl.path().isEmpty() && originUrl.path() != QStringLiteral("/"))
        || originUrl.hasQuery()
        || originUrl.hasFragment()) {
        return invalid(QStringLiteral("provider.origin"), QStringLiteral("Provider origin must be a clean HTTPS origin"));
    }
    profile.provider.origin = origin;

    const QString authStr = provObj.value(QStringLiteral("auth")).toString();
    if (authStr == QLatin1String("none")) {
        profile.provider.auth = domain::AuthKind::None;
    } else if (authStr == QLatin1String("bearer")) {
        profile.provider.auth = domain::AuthKind::Bearer;
    } else if (authStr == QLatin1String("apiKeyHeader")) {
        profile.provider.auth = domain::AuthKind::ApiKeyHeader;
    } else {
        return invalid(QStringLiteral("provider.auth"), QStringLiteral("Unsupported auth kind"));
    }

    qint64 timeoutSec = 0;
    if (!isExactInt(provObj.value(QStringLiteral("timeoutSec")), &timeoutSec) || timeoutSec < 1 || timeoutSec > 600)
        return invalid(QStringLiteral("provider.timeoutSec"), QStringLiteral("timeoutSec must be integer in 1..600"));
    profile.provider.timeoutSec = static_cast<int>(timeoutSec);

    if (provObj.contains(QStringLiteral("headerName"))) {
        static const QRegularExpression hdrRe(QStringLiteral("^[A-Za-z0-9-]+$"));
        const QString hdr = provObj.value(QStringLiteral("headerName")).toString();
        if (!hdrRe.match(hdr).hasMatch())
            return invalid(QStringLiteral("provider.headerName"), QStringLiteral("Invalid HTTP header name"));
        profile.provider.headerName = hdr;
    }
    if (profile.provider.auth == domain::AuthKind::ApiKeyHeader && profile.provider.headerName.isEmpty()) {
        return invalid(
            QStringLiteral("provider.headerName"),
            QStringLiteral("headerName is required when auth is apiKeyHeader"));
    }

    // --- model ---
    if (!json.value(QStringLiteral("model")).isObject())
        return invalid(QStringLiteral("model"), QStringLiteral("Model must be an object"));
    const QJsonObject modelObj = json.value(QStringLiteral("model")).toObject();
    static const QSet<QString> modelAllowed = {
        QStringLiteral("id"),
        QStringLiteral("kind"),
        QStringLiteral("modes"),
    };
    if (!checkAllowedKeys(modelObj, modelAllowed, QStringLiteral("model"), &badKey))
        return invalid(badKey, QStringLiteral("Unexpected field in model"));

    static const QRegularExpression modelIdRe(QStringLiteral("^[a-z0-9][a-z0-9._/-]*$"));
    profile.modelId = modelObj.value(QStringLiteral("id")).toString();
    if (!modelIdRe.match(profile.modelId).hasMatch())
        return invalid(QStringLiteral("model.id"), QStringLiteral("Invalid model id"));

    const QString kindStr = modelObj.value(QStringLiteral("kind")).toString();
    if (kindStr == QLatin1String("image"))
        profile.kind = domain::ModelKind::Image;
    else if (kindStr == QLatin1String("video"))
        profile.kind = domain::ModelKind::Video;
    else
        return invalid(QStringLiteral("model.kind"), QStringLiteral("Model kind must be image or video"));

    if (!modelObj.value(QStringLiteral("modes")).isArray())
        return invalid(QStringLiteral("model.modes"), QStringLiteral("model.modes must be an array"));
    const QJsonArray modesArr = modelObj.value(QStringLiteral("modes")).toArray();
    if (modesArr.isEmpty())
        return invalid(QStringLiteral("model.modes"), QStringLiteral("At least one mode is required"));

    static const QRegularExpression modeIdRe(QStringLiteral("^[a-z][a-z0-9_-]*$"));
    static const QRegularExpression fieldKeyRe(QStringLiteral("^[a-z][a-zA-Z0-9_]*$"));
    static const QSet<QString> modeAllowed = {QStringLiteral("id"), QStringLiteral("fields"), QStringLiteral("inputs")};
    static const QSet<QString> fieldAllowed = {
        QStringLiteral("key"),
        QStringLiteral("label"),
        QStringLiteral("type"),
        QStringLiteral("default"),
        QStringLiteral("required"),
        QStringLiteral("options"),
        QStringLiteral("min"),
        QStringLiteral("max"),
        QStringLiteral("step"),
        QStringLiteral("when"),
    };
    static const QSet<QString> inputAllowed = {
        QStringLiteral("kind"),
        QStringLiteral("role"),
        QStringLiteral("min"),
        QStringLiteral("max"),
        QStringLiteral("maxBytes"),
    };

    QSet<QString> seenModes;
    QSet<QString> allFieldKeys;

    for (int mIdx = 0; mIdx < modesArr.size(); ++mIdx) {
        if (!modesArr[mIdx].isObject())
            return invalid(QStringLiteral("model.modes[%1]").arg(mIdx), QStringLiteral("Mode must be an object"));
        const QJsonObject modeObj = modesArr[mIdx].toObject();
        const QString modePrefix = QStringLiteral("model.modes[%1]").arg(mIdx);
        if (!checkAllowedKeys(modeObj, modeAllowed, modePrefix, &badKey))
            return invalid(badKey, QStringLiteral("Unexpected field in mode"));

        domain::ModeSpec mode;
        mode.id = modeObj.value(QStringLiteral("id")).toString();
        if (!modeIdRe.match(mode.id).hasMatch())
            return invalid(modePrefix + QStringLiteral(".id"), QStringLiteral("Invalid mode id"));
        if (seenModes.contains(mode.id))
            return invalid(modePrefix + QStringLiteral(".id"), QStringLiteral("Duplicate mode id"));
        seenModes.insert(mode.id);

        if (!modeObj.value(QStringLiteral("fields")).isArray())
            return invalid(modePrefix + QStringLiteral(".fields"), QStringLiteral("Mode fields must be an array"));
        const QJsonArray fieldsArr = modeObj.value(QStringLiteral("fields")).toArray();
        QSet<QString> seenFieldKeys;

        for (int fIdx = 0; fIdx < fieldsArr.size(); ++fIdx) {
            if (!fieldsArr[fIdx].isObject())
                return invalid(QStringLiteral("%1.fields[%2]").arg(modePrefix).arg(fIdx), QStringLiteral("Field must be an object"));
            const QJsonObject fObj = fieldsArr[fIdx].toObject();
            const QString fPrefix = QStringLiteral("%1.fields[%2]").arg(modePrefix).arg(fIdx);
            if (!checkAllowedKeys(fObj, fieldAllowed, fPrefix, &badKey))
                return invalid(badKey, QStringLiteral("Unexpected attribute in field definition"));

            domain::FieldSpec field;
            field.key = fObj.value(QStringLiteral("key")).toString();
            if (!fieldKeyRe.match(field.key).hasMatch())
                return invalid(fPrefix + QStringLiteral(".key"), QStringLiteral("Invalid field key"));
            if (seenFieldKeys.contains(field.key))
                return invalid(field.key, QStringLiteral("Duplicate field key in mode"));
            seenFieldKeys.insert(field.key);
            allFieldKeys.insert(field.key);

            field.label = fObj.value(QStringLiteral("label")).toString();
            if (field.label.trimmed().isEmpty())
                return invalid(fPrefix + QStringLiteral(".label"), QStringLiteral("Field label must not be empty"));

            const QString typeStr = fObj.value(QStringLiteral("type")).toString();
            if (typeStr == QLatin1String("enum"))
                field.type = domain::FieldType::Enum;
            else if (typeStr == QLatin1String("int"))
                field.type = domain::FieldType::Int;
            else if (typeStr == QLatin1String("number"))
                field.type = domain::FieldType::Number;
            else if (typeStr == QLatin1String("bool"))
                field.type = domain::FieldType::Bool;
            else if (typeStr == QLatin1String("string"))
                field.type = domain::FieldType::String;
            else
                return invalid(fPrefix + QStringLiteral(".type"), QStringLiteral("Unsupported field type"));

            field.required = fObj.value(QStringLiteral("required")).toBool(false);
            if (fObj.contains(QStringLiteral("default")))
                field.defaultValue = fObj.value(QStringLiteral("default")).toVariant();

            if (field.type == domain::FieldType::Enum) {
                if (!fObj.value(QStringLiteral("options")).isArray())
                    return invalid(field.key, QStringLiteral("Enum field requires options array"));
                const QJsonArray opts = fObj.value(QStringLiteral("options")).toArray();
                if (opts.isEmpty())
                    return invalid(field.key, QStringLiteral("Enum options must not be empty"));
                for (const QJsonValue &ov : opts) {
                    if (!ov.isString() && !ov.isDouble() && !ov.isBool())
                        return invalid(field.key, QStringLiteral("Enum option must be string, number, or bool"));
                    const QVariant var = ov.toVariant();
                    for (const auto &existing : field.options) {
                        if (variantEquals(existing, var))
                            return invalid(field.key, QStringLiteral("Duplicate value in enum options"));
                    }
                    field.options.append(var);
                }
                if (fObj.contains(QStringLiteral("default"))) {
                    bool found = false;
                    for (const auto &opt : field.options) {
                        if (variantEquals(opt, field.defaultValue)) {
                            found = true;
                            break;
                        }
                    }
                    if (!found)
                        return invalid(field.key, QStringLiteral("Enum default value must be listed in options"));
                }
            } else if (field.type == domain::FieldType::Int || field.type == domain::FieldType::Number) {
                if (!fObj.contains(QStringLiteral("min")) || !fObj.contains(QStringLiteral("max"))
                    || !fObj.value(QStringLiteral("min")).isDouble()
                    || !fObj.value(QStringLiteral("max")).isDouble()) {
                    return invalid(field.key, QStringLiteral("Numeric field requires numeric min and max"));
                }
                field.min = fObj.value(QStringLiteral("min")).toDouble();
                field.max = fObj.value(QStringLiteral("max")).toDouble();
                if (*field.min > *field.max)
                    return invalid(field.key, QStringLiteral("Field min must not exceed max"));
                if (fObj.contains(QStringLiteral("step"))) {
                    if (!fObj.value(QStringLiteral("step")).isDouble()
                        || fObj.value(QStringLiteral("step")).toDouble() <= 0.0) {
                        return invalid(field.key, QStringLiteral("Field step must be positive"));
                    }
                    field.step = fObj.value(QStringLiteral("step")).toDouble();
                }
                if (fObj.contains(QStringLiteral("default"))) {
                    if (field.type == domain::FieldType::Int) {
                        qint64 dv = 0;
                        if (!isExactInt(fObj.value(QStringLiteral("default")), &dv))
                            return invalid(field.key, QStringLiteral("Default value of int field must be an integer"));
                        if (static_cast<double>(dv) < *field.min || static_cast<double>(dv) > *field.max)
                            return invalid(field.key, QStringLiteral("Default value out of [min, max] range"));
                    } else {
                        if (!fObj.value(QStringLiteral("default")).isDouble())
                            return invalid(field.key, QStringLiteral("Default value of number field must be numeric"));
                        const double dv = fObj.value(QStringLiteral("default")).toDouble();
                        if (dv < *field.min || dv > *field.max)
                            return invalid(field.key, QStringLiteral("Default value out of [min, max] range"));
                    }
                }
            } else if (field.type == domain::FieldType::Bool) {
                if (fObj.contains(QStringLiteral("default")) && !fObj.value(QStringLiteral("default")).isBool())
                    return invalid(field.key, QStringLiteral("Default value of bool field must be boolean"));
            }

            if (fObj.contains(QStringLiteral("when"))) {
                if (!fObj.value(QStringLiteral("when")).isObject())
                    return invalid(field.key, QStringLiteral("Field 'when' must be an object"));
                const QJsonObject whenObj = fObj.value(QStringLiteral("when")).toObject();
                for (auto wit = whenObj.begin(); wit != whenObj.end(); ++wit) {
                    if (!wit.value().isString() && !wit.value().isDouble() && !wit.value().isBool())
                        return invalid(field.key, QStringLiteral("Field 'when' values must be scalar"));
                    field.when.insert(wit.key(), wit.value().toVariant());
                }
            }

            mode.fields.append(field);
        }

        // Verify all when references exist and dependency graph is acyclic.
        for (const auto &f : mode.fields) {
            for (auto wit = f.when.begin(); wit != f.when.end(); ++wit) {
                if (!seenFieldKeys.contains(wit.key()))
                    return invalid(f.key, QStringLiteral("Field 'when' references unknown key '%1'").arg(wit.key()));
                if (wit.key() == f.key)
                    return invalid(f.key, QStringLiteral("Field 'when' cannot reference itself"));
            }
        }
        QString cycleKey;
        if (hasWhenCycle(mode.fields, &cycleKey))
            return invalid(cycleKey, QStringLiteral("Cyclic 'when' dependency detected"));

        // --- inputs ---
        if (!modeObj.value(QStringLiteral("inputs")).isArray())
            return invalid(modePrefix + QStringLiteral(".inputs"), QStringLiteral("Mode inputs must be an array"));
        const QJsonArray inputsArr = modeObj.value(QStringLiteral("inputs")).toArray();
        QSet<QString> seenInputPairs;
        for (int iIdx = 0; iIdx < inputsArr.size(); ++iIdx) {
            if (!inputsArr[iIdx].isObject())
                return invalid(QStringLiteral("%1.inputs[%2]").arg(modePrefix).arg(iIdx), QStringLiteral("Input spec must be an object"));
            const QJsonObject iObj = inputsArr[iIdx].toObject();
            const QString iPrefix = QStringLiteral("%1.inputs[%2]").arg(modePrefix).arg(iIdx);
            if (!checkAllowedKeys(iObj, inputAllowed, iPrefix, &badKey))
                return invalid(badKey, QStringLiteral("Unexpected field in input specification"));

            domain::InputSpec spec;
            const QString ik = iObj.value(QStringLiteral("kind")).toString();
            if (ik == QLatin1String("image"))
                spec.kind = domain::AssetKind::Image;
            else if (ik == QLatin1String("video"))
                spec.kind = domain::AssetKind::Video;
            else if (ik == QLatin1String("audio"))
                spec.kind = domain::AssetKind::Audio;
            else
                return invalid(iPrefix + QStringLiteral(".kind"), QStringLiteral("Unsupported input asset kind"));

            const QString ir = iObj.value(QStringLiteral("role")).toString();
            if (ir == QLatin1String("reference"))
                spec.role = domain::InputRole::Reference;
            else if (ir == QLatin1String("first_frame"))
                spec.role = domain::InputRole::FirstFrame;
            else if (ir == QLatin1String("last_frame"))
                spec.role = domain::InputRole::LastFrame;
            else if (ir == QLatin1String("source_video"))
                spec.role = domain::InputRole::SourceVideo;
            else if (ir == QLatin1String("source_audio"))
                spec.role = domain::InputRole::SourceAudio;
            else
                return invalid(iPrefix + QStringLiteral(".role"), QStringLiteral("Unsupported input role"));

            const QString pairKey = ik + QLatin1Char(':') + ir;
            if (seenInputPairs.contains(pairKey))
                return invalid(iPrefix, QStringLiteral("Duplicate (kind, role) input specification"));
            seenInputPairs.insert(pairKey);

            qint64 minC = 0;
            qint64 maxC = 0;
            qint64 maxB = 0;
            if (!isExactInt(iObj.value(QStringLiteral("min")), &minC) || minC < 0)
                return invalid(iPrefix + QStringLiteral(".min"), QStringLiteral("Input min must be integer >= 0"));
            if (!isExactInt(iObj.value(QStringLiteral("max")), &maxC) || maxC < 1)
                return invalid(iPrefix + QStringLiteral(".max"), QStringLiteral("Input max must be integer >= 1"));
            if (minC > maxC)
                return invalid(iPrefix + QStringLiteral(".min"), QStringLiteral("Input min must not exceed max"));
            if (!isExactInt(iObj.value(QStringLiteral("maxBytes")), &maxB) || maxB < 1)
                return invalid(iPrefix + QStringLiteral(".maxBytes"), QStringLiteral("Input maxBytes must be integer >= 1"));
            spec.minCount = static_cast<int>(minC);
            spec.maxCount = static_cast<int>(maxC);
            spec.maxBytes = maxB;
            mode.inputs.append(spec);
        }

        profile.modes.append(mode);
    }

    // --- protocol ---
    if (!json.value(QStringLiteral("protocol")).isObject())
        return invalid(QStringLiteral("protocol"), QStringLiteral("Protocol must be an object"));
    const QJsonObject protoObj = json.value(QStringLiteral("protocol")).toObject();
    static const QSet<QString> protoAllowed = {
        QStringLiteral("type"),
        QStringLiteral("submit"),
        QStringLiteral("body"),
        QStringLiteral("result"),
        QStringLiteral("resultPath"),
        QStringLiteral("codec"),
        QStringLiteral("poll"),
        QStringLiteral("download"),
        QStringLiteral("idPath"),
        QStringLiteral("statusPath"),
        QStringLiteral("states"),
    };
    if (!checkAllowedKeys(protoObj, protoAllowed, QStringLiteral("protocol"), &badKey))
        return invalid(badKey, QStringLiteral("Unexpected field in protocol"));

    const QString protoTypeStr = protoObj.value(QStringLiteral("type")).toString();
    if (protoTypeStr == QLatin1String("sync"))
        profile.protocol.type = domain::ProtocolType::Sync;
    else if (protoTypeStr == QLatin1String("async"))
        profile.protocol.type = domain::ProtocolType::Async;
    else
        return invalid(QStringLiteral("protocol.type"), QStringLiteral("Protocol type must be sync or async"));

    profile.protocol.submitPath = protoObj.value(QStringLiteral("submit")).toString();
    if (!isValidHttpRelativePath(profile.protocol.submitPath))
        return invalid(QStringLiteral("protocol.submit"), QStringLiteral("submit path must start with a single '/'"));

    const QString resultStr = protoObj.value(QStringLiteral("result")).toString();
    if (resultStr == QLatin1String("base64"))
        profile.protocol.resultKind = domain::ResultKind::Base64;
    else if (resultStr == QLatin1String("binary"))
        profile.protocol.resultKind = domain::ResultKind::Binary;
    else
        return invalid(QStringLiteral("protocol.result"), QStringLiteral("Protocol result must be base64 or binary"));

    if (!protoObj.value(QStringLiteral("body")).isObject())
        return invalid(QStringLiteral("protocol.body"), QStringLiteral("protocol.body must be an object"));
    const QJsonObject bodyObj = protoObj.value(QStringLiteral("body")).toObject();
    QStringList bodyPaths;
    for (auto bit = bodyObj.begin(); bit != bodyObj.end(); ++bit) {
        if (!isValidDottedBodyPath(bit.key()))
            return invalid(QStringLiteral("protocol.body.%1").arg(bit.key()), QStringLiteral("Invalid dotted destination path"));
        bodyPaths.append(bit.key());

        const QJsonValue bv = bit.value();
        if (bv.isString()) {
            const QString src = bv.toString();
            const bool isKnownBuiltin = (src == QLatin1String("$model")
                                         || src == QLatin1String("$prompt")
                                         || src == QLatin1String("$references")
                                         || src == QLatin1String("$frames"));
            if (isKnownBuiltin) {
                profile.protocol.bodyMapping.insert(bit.key(), src);
            } else if (src.startsWith(QStringLiteral("$fields."))) {
                const QString fKey = src.mid(QStringLiteral("$fields.").size());
                if (!allFieldKeys.contains(fKey)) {
                    return invalid(
                        QStringLiteral("protocol.body.%1").arg(bit.key()),
                        QStringLiteral("Body mapping references unknown field '%1'").arg(fKey));
                }
                profile.protocol.bodyMapping.insert(bit.key(), src);
            } else {
                return invalid(
                    QStringLiteral("protocol.body.%1").arg(bit.key()),
                    QStringLiteral("Unsupported or unsafe body source expression"));
            }
        } else if (bv.isObject()) {
            const QJsonObject constObj = bv.toObject();
            if (constObj.size() != 1 || !constObj.contains(QStringLiteral("const"))) {
                return invalid(
                    QStringLiteral("protocol.body.%1").arg(bit.key()),
                    QStringLiteral("Object body value must contain only 'const'"));
            }
            profile.protocol.bodyMapping.insert(bit.key(), constObj.toVariantMap());
        } else {
            return invalid(
                QStringLiteral("protocol.body.%1").arg(bit.key()),
                QStringLiteral("Body value must be a source string or {\"const\": value}"));
        }
    }

    QString overlapField;
    if (bodyPathsOverlap(bodyPaths, &overlapField))
        return invalid(overlapField, QStringLiteral("Overlapping parent/child paths in protocol.body"));

    if (protoObj.contains(QStringLiteral("resultPath"))) {
        profile.protocol.resultPath = protoObj.value(QStringLiteral("resultPath")).toString();
        if (!isValidReadPath(profile.protocol.resultPath, true))
            return invalid(QStringLiteral("protocol.resultPath"), QStringLiteral("Invalid resultPath"));
    }
    if (protoObj.contains(QStringLiteral("codec"))) {
        profile.protocol.codec = protoObj.value(QStringLiteral("codec")).toString();
        if (profile.protocol.codec != QLatin1String("typedDataUri"))
            return invalid(QStringLiteral("protocol.codec"), QStringLiteral("Unsupported attachment codec"));
    }
    if (protoObj.contains(QStringLiteral("poll"))) {
        profile.protocol.pollPath = protoObj.value(QStringLiteral("poll")).toString();
        if (!isValidHttpRelativePath(profile.protocol.pollPath))
            return invalid(QStringLiteral("protocol.poll"), QStringLiteral("poll path must start with a single '/'"));
    }
    if (protoObj.contains(QStringLiteral("download"))) {
        profile.protocol.downloadPath = protoObj.value(QStringLiteral("download")).toString();
        if (!isValidHttpRelativePath(profile.protocol.downloadPath))
            return invalid(QStringLiteral("protocol.download"), QStringLiteral("download path must start with a single '/'"));
    }
    if (protoObj.contains(QStringLiteral("idPath"))) {
        profile.protocol.idPath = protoObj.value(QStringLiteral("idPath")).toString();
        if (!isValidReadPath(profile.protocol.idPath, false))
            return invalid(QStringLiteral("protocol.idPath"), QStringLiteral("Invalid idPath"));
    }
    if (protoObj.contains(QStringLiteral("statusPath"))) {
        profile.protocol.statusPath = protoObj.value(QStringLiteral("statusPath")).toString();
        if (!isValidReadPath(profile.protocol.statusPath, false))
            return invalid(QStringLiteral("protocol.statusPath"), QStringLiteral("Invalid statusPath"));
    }

    if (profile.protocol.type == domain::ProtocolType::Sync && profile.protocol.resultPath.isEmpty())
        return invalid(QStringLiteral("protocol.resultPath"), QStringLiteral("sync protocol requires resultPath"));
    if (profile.protocol.resultKind == domain::ResultKind::Binary && profile.protocol.downloadPath.isEmpty())
        return invalid(QStringLiteral("protocol.download"), QStringLiteral("binary result requires download path"));

    if (profile.protocol.type == domain::ProtocolType::Async) {
        if (profile.protocol.codec.isEmpty())
            return invalid(QStringLiteral("protocol.codec"), QStringLiteral("async protocol requires codec"));
        if (profile.protocol.pollPath.isEmpty())
            return invalid(QStringLiteral("protocol.poll"), QStringLiteral("async protocol requires poll path"));
        if (profile.protocol.downloadPath.isEmpty())
            return invalid(QStringLiteral("protocol.download"), QStringLiteral("async protocol requires download path"));
        if (profile.protocol.idPath.isEmpty())
            return invalid(QStringLiteral("protocol.idPath"), QStringLiteral("async protocol requires idPath"));
        if (profile.protocol.statusPath.isEmpty())
            return invalid(QStringLiteral("protocol.statusPath"), QStringLiteral("async protocol requires statusPath"));
        if (!protoObj.value(QStringLiteral("states")).isObject())
            return invalid(QStringLiteral("protocol.states"), QStringLiteral("async protocol requires states object"));

        const QJsonObject stObj = protoObj.value(QStringLiteral("states")).toObject();
        static const QSet<QString> stAllowed = {
            QStringLiteral("pending"),
            QStringLiteral("ready"),
            QStringLiteral("failed"),
        };
        if (!checkAllowedKeys(stObj, stAllowed, QStringLiteral("protocol.states"), &badKey))
            return invalid(badKey, QStringLiteral("Unexpected field in protocol.states"));

        auto readStateList = [&](const QString &key, QStringList &target) -> bool {
            if (!stObj.value(key).isArray())
                return false;
            const QJsonArray arr = stObj.value(key).toArray();
            if (arr.isEmpty())
                return false;
            for (const QJsonValue &v : arr) {
                const QString s = v.toString();
                if (s.isEmpty())
                    return false;
                target.append(s);
            }
            return true;
        };

        if (!readStateList(QStringLiteral("pending"), profile.protocol.pendingStates))
            return invalid(QStringLiteral("protocol.states.pending"), QStringLiteral("Non-empty pending states required"));
        if (!readStateList(QStringLiteral("ready"), profile.protocol.readyStates))
            return invalid(QStringLiteral("protocol.states.ready"), QStringLiteral("Non-empty ready states required"));
        if (!readStateList(QStringLiteral("failed"), profile.protocol.failedStates))
            return invalid(QStringLiteral("protocol.states.failed"), QStringLiteral("Non-empty failed states required"));

        QSet<QString> usedStates;
        for (const QString &s : profile.protocol.pendingStates + profile.protocol.readyStates + profile.protocol.failedStates) {
            if (usedStates.contains(s))
                return invalid(QStringLiteral("protocol.states"), QStringLiteral("Duplicate state '%1' across groups").arg(s));
            usedStates.insert(s);
        }
    }

    return domain::Result<domain::ModelProfile>::success(profile);
}

QJsonObject serializeProfile(const domain::ModelProfile &profile)
{
    QJsonObject provObj;
    provObj.insert(QStringLiteral("id"), profile.provider.id);
    provObj.insert(QStringLiteral("origin"), profile.provider.origin);
    provObj.insert(QStringLiteral("auth"), authKindToString(profile.provider.auth));
    provObj.insert(QStringLiteral("timeoutSec"), profile.provider.timeoutSec);
    if (!profile.provider.headerName.isEmpty())
        provObj.insert(QStringLiteral("headerName"), profile.provider.headerName);

    QJsonArray modesArr;
    for (const auto &mode : profile.modes) {
        QJsonArray fieldsArr;
        for (const auto &f : mode.fields) {
            QJsonObject fObj;
            fObj.insert(QStringLiteral("key"), f.key);
            fObj.insert(QStringLiteral("label"), f.label);
            fObj.insert(QStringLiteral("type"), fieldTypeToString(f.type));
            if (f.defaultValue.isValid())
                fObj.insert(QStringLiteral("default"), QJsonValue::fromVariant(f.defaultValue));
            fObj.insert(QStringLiteral("required"), f.required);
            if (!f.options.isEmpty())
                fObj.insert(QStringLiteral("options"), QJsonArray::fromVariantList(f.options));
            if (f.min.has_value())
                fObj.insert(QStringLiteral("min"), *f.min);
            if (f.max.has_value())
                fObj.insert(QStringLiteral("max"), *f.max);
            if (f.step.has_value())
                fObj.insert(QStringLiteral("step"), *f.step);
            if (!f.when.isEmpty())
                fObj.insert(QStringLiteral("when"), QJsonObject::fromVariantMap(f.when));
            fieldsArr.append(fObj);
        }

        QJsonArray inputsArr;
        for (const auto &inp : mode.inputs) {
            QJsonObject iObj;
            iObj.insert(QStringLiteral("kind"), assetKindToString(inp.kind));
            iObj.insert(QStringLiteral("role"), inputRoleToString(inp.role));
            iObj.insert(QStringLiteral("min"), inp.minCount);
            iObj.insert(QStringLiteral("max"), inp.maxCount);
            iObj.insert(QStringLiteral("maxBytes"), inp.maxBytes);
            inputsArr.append(iObj);
        }

        QJsonObject modeObj;
        modeObj.insert(QStringLiteral("id"), mode.id);
        modeObj.insert(QStringLiteral("fields"), fieldsArr);
        modeObj.insert(QStringLiteral("inputs"), inputsArr);
        modesArr.append(modeObj);
    }

    QJsonObject modelObj;
    modelObj.insert(QStringLiteral("id"), profile.modelId);
    modelObj.insert(QStringLiteral("kind"), modelKindToString(profile.kind));
    modelObj.insert(QStringLiteral("modes"), modesArr);

    QJsonObject protoObj;
    protoObj.insert(
        QStringLiteral("type"),
        profile.protocol.type == domain::ProtocolType::Async ? QStringLiteral("async") : QStringLiteral("sync"));
    protoObj.insert(QStringLiteral("submit"), profile.protocol.submitPath);
    protoObj.insert(QStringLiteral("body"), QJsonObject::fromVariantMap(profile.protocol.bodyMapping));
    protoObj.insert(
        QStringLiteral("result"),
        profile.protocol.resultKind == domain::ResultKind::Binary ? QStringLiteral("binary") : QStringLiteral("base64"));
    if (!profile.protocol.resultPath.isEmpty())
        protoObj.insert(QStringLiteral("resultPath"), profile.protocol.resultPath);
    if (!profile.protocol.codec.isEmpty())
        protoObj.insert(QStringLiteral("codec"), profile.protocol.codec);
    if (!profile.protocol.pollPath.isEmpty())
        protoObj.insert(QStringLiteral("poll"), profile.protocol.pollPath);
    if (!profile.protocol.downloadPath.isEmpty())
        protoObj.insert(QStringLiteral("download"), profile.protocol.downloadPath);
    if (!profile.protocol.idPath.isEmpty())
        protoObj.insert(QStringLiteral("idPath"), profile.protocol.idPath);
    if (!profile.protocol.statusPath.isEmpty())
        protoObj.insert(QStringLiteral("statusPath"), profile.protocol.statusPath);
    if (profile.protocol.type == domain::ProtocolType::Async) {
        QJsonObject stObj;
        stObj.insert(QStringLiteral("pending"), QJsonArray::fromStringList(profile.protocol.pendingStates));
        stObj.insert(QStringLiteral("ready"), QJsonArray::fromStringList(profile.protocol.readyStates));
        stObj.insert(QStringLiteral("failed"), QJsonArray::fromStringList(profile.protocol.failedStates));
        protoObj.insert(QStringLiteral("states"), stObj);
    }

    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), profile.schemaVersion);
    root.insert(QStringLiteral("revision"), profile.revision);
    root.insert(QStringLiteral("enabled"), profile.enabled);
    root.insert(QStringLiteral("provider"), provObj);
    root.insert(QStringLiteral("model"), modelObj);
    root.insert(QStringLiteral("protocol"), protoObj);
    return root;
}

}  // namespace gladmediagen::catalog
