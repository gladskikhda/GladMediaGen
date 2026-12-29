#include "presentation/catalog/CatalogViewModel.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QUrl>

#include "catalog/DeclarativeAdapter.h"
#include "catalog/ModelCatalog.h"
#include "catalog/ProfileValidator.h"
#include "config/SecretStore.h"
#include "storage/AtomicJson.h"

namespace gladmediagen::presentation {

namespace {

domain::AuthKind authFromString(const QString &s)
{
    if (s == QLatin1String("bearer"))
        return domain::AuthKind::Bearer;
    if (s == QLatin1String("apiKeyHeader"))
        return domain::AuthKind::ApiKeyHeader;
    return domain::AuthKind::None;
}

QString authToString(domain::AuthKind a)
{
    switch (a) {
    case domain::AuthKind::Bearer:
        return QStringLiteral("bearer");
    case domain::AuthKind::ApiKeyHeader:
        return QStringLiteral("apiKeyHeader");
    case domain::AuthKind::None:
        return QStringLiteral("none");
    }
    return QStringLiteral("none");
}

domain::ModelKind modelKindFromString(const QString &s)
{
    return s == QLatin1String("video") ? domain::ModelKind::Video : domain::ModelKind::Image;
}

QString modelKindToString(domain::ModelKind k)
{
    return k == domain::ModelKind::Video ? QStringLiteral("video") : QStringLiteral("image");
}

domain::FieldType fieldTypeFromString(const QString &s)
{
    if (s == QLatin1String("enum"))
        return domain::FieldType::Enum;
    if (s == QLatin1String("int"))
        return domain::FieldType::Int;
    if (s == QLatin1String("number"))
        return domain::FieldType::Number;
    if (s == QLatin1String("bool"))
        return domain::FieldType::Bool;
    return domain::FieldType::String;
}

QString fieldTypeToString(domain::FieldType t)
{
    switch (t) {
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

domain::AssetKind assetKindFromString(const QString &s)
{
    if (s == QLatin1String("video"))
        return domain::AssetKind::Video;
    if (s == QLatin1String("audio"))
        return domain::AssetKind::Audio;
    return domain::AssetKind::Image;
}

QString assetKindToString(domain::AssetKind k)
{
    switch (k) {
    case domain::AssetKind::Video:
        return QStringLiteral("video");
    case domain::AssetKind::Audio:
        return QStringLiteral("audio");
    case domain::AssetKind::Image:
        return QStringLiteral("image");
    }
    return QStringLiteral("image");
}

domain::InputRole roleFromString(const QString &s)
{
    if (s == QLatin1String("first_frame"))
        return domain::InputRole::FirstFrame;
    if (s == QLatin1String("last_frame"))
        return domain::InputRole::LastFrame;
    if (s == QLatin1String("source_video"))
        return domain::InputRole::SourceVideo;
    if (s == QLatin1String("source_audio"))
        return domain::InputRole::SourceAudio;
    return domain::InputRole::Reference;
}

QString roleToString(domain::InputRole r)
{
    switch (r) {
    case domain::InputRole::FirstFrame:
        return QStringLiteral("first_frame");
    case domain::InputRole::LastFrame:
        return QStringLiteral("last_frame");
    case domain::InputRole::SourceVideo:
        return QStringLiteral("source_video");
    case domain::InputRole::SourceAudio:
        return QStringLiteral("source_audio");
    case domain::InputRole::Reference:
        return QStringLiteral("reference");
    }
    return QStringLiteral("reference");
}

bool isValidHttpsOrigin(const QString &origin)
{
    const QUrl url(origin);
    return url.isValid()
           && url.scheme().compare(QLatin1String("https"), Qt::CaseInsensitive) == 0
           && !url.host().isEmpty()
           && url.path().isEmpty()
           && !url.hasQuery()
           && !url.hasFragment();
}

}  // namespace

CatalogViewModel::CatalogViewModel(
    catalog::ModelCatalog &catalog,
    QString configDir,
    QObject *parent)
    : QObject(parent)
    , catalog_(catalog)
    , configDir_(QDir::cleanPath(std::move(configDir)))
{
    QDir().mkpath(configDir_);
    reload();
}

void CatalogViewModel::setProfileUsageChecker(ProfileUsageChecker checker)
{
    profileUsageChecker_ = std::move(checker);
}

QString CatalogViewModel::providersJsonPath() const
{
    return QDir(configDir_).filePath(QStringLiteral("providers.json"));
}

QString CatalogViewModel::catalogJsonPath() const
{
    return QDir(configDir_).filePath(QStringLiteral("catalog.json"));
}

QString CatalogViewModel::credentialRefFor(const QString &providerId)
{
    return QStringLiteral("provider:%1").arg(providerId);
}

QString CatalogViewModel::normalizeLocalPath(const QString &pathOrUrl)
{
    const QString trimmed = pathOrUrl.trimmed();
    if (trimmed.isEmpty())
        return {};
    if (trimmed.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
        const QUrl url(trimmed);
        if (url.isLocalFile())
            return QDir::cleanPath(url.toLocalFile());
    }
    return QDir::cleanPath(trimmed);
}

void CatalogViewModel::setError(const QString &msg)
{
    lastError_ = msg;
    if (!msg.isEmpty())
        lastNotice_.clear();
    emit messageChanged();
}

void CatalogViewModel::setNotice(const QString &msg)
{
    lastNotice_ = msg;
    if (!msg.isEmpty())
        lastError_.clear();
    emit messageChanged();
}

void CatalogViewModel::clearMessages()
{
    lastError_.clear();
    lastNotice_.clear();
    emit messageChanged();
}

void CatalogViewModel::reload()
{
    loadProviders();
    if (QFileInfo::exists(catalogJsonPath())) {
        const auto status = catalog_.loadFromFile(catalogJsonPath());
        if (!status.ok())
            setError(status.error().safeMessage);
    }
    for (const auto &p : catalog_.listProfiles())
        ensureProviderForProfile(p);
    emit catalogChanged();
}

bool CatalogViewModel::loadProviders()
{
    providers_.clear();
    const QString path = providersJsonPath();
    if (!QFileInfo::exists(path))
        return true;

    const auto res = storage::readJsonObject(path);
    if (!res.ok()) {
        setError(res.error().safeMessage);
        return false;
    }

    const QJsonObject root = res.value();
    if (root.value(QStringLiteral("schemaVersion")).toInt(0) != 1) {
        setError(tr("Неподдерживаемая версия файла providers.json."));
        return false;
    }

    const QJsonArray arr = root.value(QStringLiteral("providers")).toArray();
    for (const QJsonValue &val : arr) {
        if (!val.isObject())
            continue;
        const QJsonObject obj = val.toObject();
        ProviderRecord rec;
        rec.id = obj.value(QStringLiteral("id")).toString();
        rec.origin = obj.value(QStringLiteral("origin")).toString();
        rec.auth = obj.value(QStringLiteral("auth")).toString(QStringLiteral("none"));
        rec.headerName = obj.value(QStringLiteral("headerName")).toString();
        rec.timeoutSec = obj.value(QStringLiteral("timeoutSec")).toInt(30);
        rec.enabled = obj.value(QStringLiteral("enabled")).toBool(true);
        rec.trustedOrigin = obj.value(QStringLiteral("trustedOrigin")).toString();
        rec.credentialRef = obj.value(QStringLiteral("credentialRef")).toString(credentialRefFor(rec.id));
        if (!rec.id.isEmpty())
            providers_.append(std::move(rec));
    }
    return true;
}

bool CatalogViewModel::saveProviders()
{
    QJsonArray arr;
    for (const auto &rec : providers_) {
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), rec.id);
        obj.insert(QStringLiteral("origin"), rec.origin);
        obj.insert(QStringLiteral("auth"), rec.auth);
        if (!rec.headerName.isEmpty())
            obj.insert(QStringLiteral("headerName"), rec.headerName);
        obj.insert(QStringLiteral("timeoutSec"), rec.timeoutSec);
        obj.insert(QStringLiteral("enabled"), rec.enabled);
        if (!rec.trustedOrigin.isEmpty())
            obj.insert(QStringLiteral("trustedOrigin"), rec.trustedOrigin);
        // Only store the reference name — NEVER the secret value itself!
        obj.insert(QStringLiteral("credentialRef"),
                   rec.credentialRef.isEmpty() ? credentialRefFor(rec.id) : rec.credentialRef);
        arr.append(obj);
    }

    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(QStringLiteral("providers"), arr);

    const auto status = storage::writeJsonAtomic(providersJsonPath(), root);
    if (!status.ok()) {
        setError(status.error().safeMessage);
        return false;
    }
    return true;
}

bool CatalogViewModel::saveCatalog()
{
    const auto status = catalog_.saveToFile(catalogJsonPath());
    if (!status.ok()) {
        setError(status.error().safeMessage);
        return false;
    }
    return true;
}

ProviderRecord *CatalogViewModel::findProviderMutable(const QString &id)
{
    for (auto &rec : providers_) {
        if (rec.id == id)
            return &rec;
    }
    return nullptr;
}

const ProviderRecord *CatalogViewModel::findProvider(const QString &id) const
{
    for (const auto &rec : providers_) {
        if (rec.id == id)
            return &rec;
    }
    return nullptr;
}

void CatalogViewModel::ensureProviderForProfile(const domain::ModelProfile &profile)
{
    if (findProvider(profile.provider.id))
        return;
    ProviderRecord rec;
    rec.id = profile.provider.id;
    rec.origin = profile.provider.origin;
    rec.auth = authToString(profile.provider.auth);
    rec.headerName = profile.provider.headerName;
    rec.timeoutSec = profile.provider.timeoutSec;
    rec.enabled = true;
    rec.trustedOrigin.clear();
    rec.credentialRef = credentialRefFor(rec.id);
    providers_.append(std::move(rec));
}

QVariantList CatalogViewModel::providers() const
{
    QVariantList out;
    const QString backend = config::SecretStore::backendName();
    for (const auto &rec : providers_) {
        const QString ref = rec.credentialRef.isEmpty() ? credentialRefFor(rec.id) : rec.credentialRef;
        QVariantMap m;
        m.insert(QStringLiteral("id"), rec.id);
        m.insert(QStringLiteral("origin"), rec.origin);
        m.insert(QStringLiteral("auth"), rec.auth);
        m.insert(QStringLiteral("headerName"), rec.headerName);
        m.insert(QStringLiteral("timeoutSec"), rec.timeoutSec);
        m.insert(QStringLiteral("enabled"), rec.enabled);
        m.insert(QStringLiteral("trustedOrigin"), rec.trustedOrigin);
        m.insert(QStringLiteral("requiresTrust"), rec.trustedOrigin != rec.origin);
        m.insert(QStringLiteral("hasApiKey"), config::SecretStore::exists(ref));
        m.insert(QStringLiteral("keySessionOnly"), config::SecretStore::isSessionOnly(ref));
        m.insert(QStringLiteral("secretBackendName"), backend);
        out.append(m);
    }
    return out;
}

QVariantList CatalogViewModel::profiles() const
{
    QVariantList out;
    for (const auto &p : catalog_.listProfiles()) {
        const auto expRes = catalog_.exportProfileJson(p.provider.id, p.modelId, p.revision);
        const QString rawJson = expRes.ok()
                                    ? QString::fromUtf8(QJsonDocument(expRes.value()).toJson(QJsonDocument::Indented))
                                    : QString();
        QVariantMap m;
        m.insert(QStringLiteral("providerId"), p.provider.id);
        m.insert(QStringLiteral("modelId"), p.modelId);
        m.insert(QStringLiteral("kind"), modelKindToString(p.kind));
        m.insert(QStringLiteral("revision"), p.revision);
        m.insert(QStringLiteral("enabled"), p.enabled);
        m.insert(QStringLiteral("modesCount"), p.modes.size());
        m.insert(QStringLiteral("protocolType"),
                 p.protocol.type == domain::ProtocolType::Async ? QStringLiteral("async") : QStringLiteral("sync"));
        m.insert(QStringLiteral("rawJson"), rawJson);
        m.insert(QStringLiteral("formData"), profileToFormData(p));
        out.append(m);
    }
    return out;
}

QString CatalogViewModel::secretBackendName() const
{
    const QString name = config::SecretStore::backendName();
    return name.isEmpty() ? tr("Недоступно (только на сессию)") : name;
}

QString CatalogViewModel::secretStoreWarning() const
{
    if (!config::SecretStore::isAvailable()) {
        return tr("Системное хранилище ключей недоступно. Введённые ключи сохраняются только в памяти до закрытия приложения.");
    }
    if (config::SecretStore::hasAnySessionOnlyKeys()) {
        return tr("Один или несколько ключей не удалось записать в системное хранилище — они активны только до выхода.");
    }
    return {};
}

bool CatalogViewModel::isProviderTrusted(const QString &providerId) const
{
    const auto *rec = findProvider(providerId);
    return rec && !rec->origin.isEmpty() && rec->trustedOrigin == rec->origin;
}

bool CatalogViewModel::hasEnabledModel(const QString &providerId, const QString &modelId) const
{
    const auto *prov = findProvider(providerId);
    if (prov && !prov->enabled)
        return false;
    for (const auto &p : catalog_.listProfiles()) {
        if (p.provider.id == providerId && p.modelId == modelId)
            return p.enabled;
    }
    return false;
}

QVariantMap CatalogViewModel::saveProvider(const QVariantMap &form)
{
    const QString id = form.value(QStringLiteral("id")).toString().trimmed();
    const QString origin = form.value(QStringLiteral("origin")).toString().trimmed();
    const QString auth = form.value(QStringLiteral("auth"), QStringLiteral("none")).toString().trimmed();
    const QString headerName = form.value(QStringLiteral("headerName")).toString().trimmed();
    const int timeoutSec = form.value(QStringLiteral("timeoutSec"), 30).toInt();
    const bool enabled = form.value(QStringLiteral("enabled"), true).toBool();

    if (id.isEmpty()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("field"), QStringLiteral("id")},
                {QStringLiteral("error"), tr("Укажите идентификатор провайдера.")}};
    }
    if (!isValidHttpsOrigin(origin)) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("field"), QStringLiteral("origin")},
                {QStringLiteral("error"), tr("Origin должен быть HTTPS-адресом без пути и параметров (например https://api.example.com).")}};
    }
    if (auth != QLatin1String("none") && auth != QLatin1String("bearer") && auth != QLatin1String("apiKeyHeader")) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("field"), QStringLiteral("auth")},
                {QStringLiteral("error"), tr("Неподдерживаемый тип аутентификации.")}};
    }
    if (auth == QLatin1String("apiKeyHeader") && headerName.isEmpty()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("field"), QStringLiteral("headerName")},
                {QStringLiteral("error"), tr("Укажите имя HTTP-заголовка для apiKeyHeader.")}};
    }
    if (timeoutSec < 5 || timeoutSec > 600) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("field"), QStringLiteral("timeoutSec")},
                {QStringLiteral("error"), tr("Таймаут должен быть от 5 до 600 секунд.")}};
    }

    bool originChanged = false;
    if (auto *existing = findProviderMutable(id)) {
        if (existing->origin != origin) {
            existing->trustedOrigin.clear();
            originChanged = true;
        }
        existing->origin = origin;
        existing->auth = auth;
        existing->headerName = (auth == QLatin1String("apiKeyHeader")) ? headerName : QString();
        existing->timeoutSec = timeoutSec;
        existing->enabled = enabled;
    } else {
        ProviderRecord rec;
        rec.id = id;
        rec.origin = origin;
        rec.auth = auth;
        rec.headerName = (auth == QLatin1String("apiKeyHeader")) ? headerName : QString();
        rec.timeoutSec = timeoutSec;
        rec.enabled = enabled;
        rec.trustedOrigin.clear();
        rec.credentialRef = credentialRefFor(id);
        providers_.append(std::move(rec));
    }

    if (!saveProviders()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), lastError_}};
    }

    if (form.contains(QStringLiteral("apiKey"))) {
        const QString plainKey = form.value(QStringLiteral("apiKey")).toString();
        if (!plainKey.isEmpty())
            setProviderApiKey(id, plainKey);
    }

    // Keep provider metadata in sync for profiles pointing to this provider.
    bool catalogUpdated = false;
    const auto allProfiles = catalog_.listProfiles();
    for (const auto &p : allProfiles) {
        if (p.provider.id != id)
            continue;
        domain::ModelProfile updated = p;
        updated.provider.origin = origin;
        updated.provider.auth = authFromString(auth);
        updated.provider.headerName = (auth == QLatin1String("apiKeyHeader")) ? headerName : QString();
        updated.provider.timeoutSec = timeoutSec;
        const auto revs = catalog_.revisionsFor(p.provider.id, p.modelId);
        updated.revision = revs.isEmpty() ? 1 : revs.last() + 1;
        if (catalog_.upsertProfile(updated).ok())
            catalogUpdated = true;
    }
    if (catalogUpdated)
        saveCatalog();

    setNotice(originChanged
                  ? tr("Провайдер сохранён. Изменён origin — требуется повторное подтверждение доверия.")
                  : tr("Провайдер сохранён."));
    emit catalogChanged();
    return {{QStringLiteral("ok"), true}, {QStringLiteral("originChanged"), originChanged}};
}

bool CatalogViewModel::setProviderApiKey(const QString &providerId, const QString &plainKey)
{
    const auto *rec = findProvider(providerId);
    if (!rec)
        return false;
    const QString ref = rec->credentialRef.isEmpty() ? credentialRefFor(providerId) : rec->credentialRef;
    bool ok = false;
    if (plainKey.isEmpty()) {
        ok = config::SecretStore::remove(ref);
    } else {
        ok = config::SecretStore::write(ref, plainKey);
    }
    if (!ok && config::SecretStore::isSessionOnly(ref)) {
        setNotice(tr("Ключ сохранён только на текущую сессию (системное хранилище недоступно или отказало)."));
    } else if (!ok) {
        setError(config::SecretStore::lastError());
    }
    emit catalogChanged();
    return ok;
}

bool CatalogViewModel::confirmOriginTrust(const QString &providerId)
{
    auto *rec = findProviderMutable(providerId);
    if (!rec)
        return false;
    rec->trustedOrigin = rec->origin;
    if (!saveProviders())
        return false;
    setNotice(tr("Доверие к адресу %1 подтверждено.").arg(rec->origin));
    emit catalogChanged();
    return true;
}

QVariantMap CatalogViewModel::duplicateProvider(const QString &sourceId, const QString &newId)
{
    const auto *src = findProvider(sourceId);
    if (!src)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("Исходный провайдер не найден.")}};
    const QString trimmed = newId.trimmed();
    if (trimmed.isEmpty())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("Укажите новый идентификатор.")}};
    if (findProvider(trimmed))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("Провайдер с таким ID уже существует.")}};

    ProviderRecord copy;
    copy.id = trimmed;
    copy.origin = src->origin;
    copy.auth = src->auth;
    copy.headerName = src->headerName;
    copy.timeoutSec = src->timeoutSec;
    copy.enabled = false;
    copy.trustedOrigin.clear();
    copy.credentialRef = credentialRefFor(trimmed);
    providers_.append(std::move(copy));

    if (!saveProviders())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), lastError_}};
    setNotice(tr("Провайдер дублирован без ключа и доверия."));
    emit catalogChanged();
    return {{QStringLiteral("ok"), true}};
}

bool CatalogViewModel::setProviderEnabled(const QString &providerId, bool enabled)
{
    auto *rec = findProviderMutable(providerId);
    if (!rec)
        return false;
    rec->enabled = enabled;
    const bool ok = saveProviders();
    if (ok)
        emit catalogChanged();
    return ok;
}

QVariantMap CatalogViewModel::deleteProvider(const QString &providerId)
{
    for (const auto &p : catalog_.listProfiles()) {
        if (p.provider.id == providerId) {
            return {{QStringLiteral("ok"), false},
                    {QStringLiteral("error"),
                     tr("Провайдер используется моделью «%1». Сначала удалите или переназначьте модель.")
                         .arg(p.modelId)}};
        }
    }

    for (int i = 0; i < providers_.size(); ++i) {
        if (providers_.at(i).id == providerId) {
            const QString ref = providers_.at(i).credentialRef.isEmpty()
                                    ? credentialRefFor(providerId)
                                    : providers_.at(i).credentialRef;
            config::SecretStore::remove(ref);
            providers_.removeAt(i);
            if (!saveProviders())
                return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), lastError_}};
            setNotice(tr("Провайдер удалён."));
            emit catalogChanged();
            return {{QStringLiteral("ok"), true}};
        }
    }
    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("Провайдер не найден.")}};
}

QVariantMap CatalogViewModel::saveProfileFromForm(const QVariantMap &form)
{
    const QString providerId = form.value(QStringLiteral("providerId")).toString().trimmed();
    const QString modelId = form.value(QStringLiteral("modelId")).toString().trimmed();
    if (providerId.isEmpty() || modelId.isEmpty()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("field"), providerId.isEmpty() ? QStringLiteral("providerId") : QStringLiteral("modelId")},
                {QStringLiteral("error"), tr("Укажите провайдера и идентификатор модели.")}};
    }

    const auto *prov = findProvider(providerId);
    if (!prov) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("field"), QStringLiteral("providerId")},
                {QStringLiteral("error"), tr("Сначала добавьте провайдера «%1».").arg(providerId)}};
    }

    const auto revs = catalog_.revisionsFor(providerId, modelId);
    const int nextRev = revs.isEmpty() ? 1 : revs.last() + 1;
    domain::ModelProfile profile = formDataToProfile(form, *prov, nextRev);

    const auto validated = catalog::parseAndValidateProfile(catalog::serializeProfile(profile));
    if (!validated.ok()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("field"), validated.error().field.value_or(QString())},
                {QStringLiteral("error"), validated.error().safeMessage}};
    }

    const auto status = catalog_.upsertProfile(validated.value());
    if (!status.ok()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), status.error().safeMessage}};
    }
    if (!saveCatalog())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), lastError_}};

    setNotice(tr("Сохранена ревизия %1 профиля %2 / %3.").arg(nextRev).arg(providerId, modelId));
    emit catalogChanged();
    return {{QStringLiteral("ok"), true}, {QStringLiteral("revision"), nextRev}};
}

QVariantMap CatalogViewModel::saveProfileJson(const QString &jsonText, bool bumpRevision)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonText.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), tr("Некорректный JSON: %1").arg(err.errorString())}};
    }

    const auto validated = catalog::parseAndValidateProfile(doc.object());
    if (!validated.ok()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("field"), validated.error().field.value_or(QString())},
                {QStringLiteral("error"), validated.error().safeMessage}};
    }

    domain::ModelProfile profile = validated.value();
    if (bumpRevision) {
        const auto revs = catalog_.revisionsFor(profile.provider.id, profile.modelId);
        if (!revs.isEmpty() && profile.revision <= revs.last())
            profile.revision = revs.last() + 1;
    }

    ensureProviderForProfile(profile);
    if (!saveProviders())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), lastError_}};

    const auto status = catalog_.upsertProfile(profile);
    if (!status.ok())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), status.error().safeMessage}};

    if (!saveCatalog())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), lastError_}};

    setNotice(tr("Профиль сохранён (ревизия %1).").arg(profile.revision));
    emit catalogChanged();
    return {{QStringLiteral("ok"), true},
            {QStringLiteral("revision"), profile.revision},
            {QStringLiteral("providerId"), profile.provider.id},
            {QStringLiteral("modelId"), profile.modelId}};
}

QVariantMap CatalogViewModel::duplicateProfile(
    const QString &providerId,
    const QString &modelId,
    const QString &newModelId)
{
    const QString trimmed = newModelId.trimmed();
    if (trimmed.isEmpty())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("Укажите новый ID модели.")}};

    const auto revs = catalog_.revisionsFor(providerId, modelId);
    if (revs.isEmpty())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("Исходный профиль не найден.")}};
    const auto res = catalog_.resolve(providerId, modelId, revs.last());
    if (!res.ok())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), res.error().safeMessage}};

    domain::ModelProfile copy = res.value();
    copy.modelId = trimmed;
    copy.revision = 1;
    copy.enabled = false;
    const auto status = catalog_.upsertProfile(copy);
    if (!status.ok())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), status.error().safeMessage}};
    if (!saveCatalog())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), lastError_}};

    setNotice(tr("Профиль дублирован (отключён до проверки)."));
    emit catalogChanged();
    return {{QStringLiteral("ok"), true}};
}

bool CatalogViewModel::setProfileEnabled(const QString &providerId, const QString &modelId, bool enabled)
{
    const auto revs = catalog_.revisionsFor(providerId, modelId);
    if (revs.isEmpty())
        return false;
    const auto res = catalog_.resolve(providerId, modelId, revs.last());
    if (!res.ok())
        return false;
    domain::ModelProfile updated = res.value();
    updated.enabled = enabled;
    if (!catalog_.upsertProfile(updated).ok())
        return false;
    const bool ok = saveCatalog();
    if (ok) {
        setNotice(enabled ? tr("Модель включена.") : tr("Модель отключена."));
        emit catalogChanged();
    }
    return ok;
}

QVariantMap CatalogViewModel::deleteProfile(const QString &providerId, const QString &modelId)
{
    if (profileUsageChecker_ && profileUsageChecker_(providerId, modelId)) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"),
                 tr("Профиль используется в активном черновике. Отключите его или выберите другую модель перед удалением.")}};
    }
    if (!catalog_.removeProfile(providerId, modelId))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("Профиль не найден.")}};
    if (!saveCatalog())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), lastError_}};
    setNotice(tr("Профиль удалён."));
    emit catalogChanged();
    return {{QStringLiteral("ok"), true}};
}

QVariantMap CatalogViewModel::importProfileJsonText(const QString &jsonText)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonText.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), tr("Импорт отклонён: некорректный JSON.")}};
    }

    bool hadConflict = false;
    const auto res = catalog_.importProfileJson(doc.object(), &hadConflict);
    if (!res.ok()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("field"), res.error().field.value_or(QString())},
                {QStringLiteral("error"), res.error().safeMessage}};
    }

    ensureProviderForProfile(res.value());
    if (!saveProviders() || !saveCatalog())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), lastError_}};

    setNotice(hadConflict
                  ? tr("Профиль импортирован (выключен по умолчанию). Обнаружен конфликт — проверьте ревизию.")
                  : tr("Профиль импортирован без секретов (выключен до подтверждения)."));
    emit catalogChanged();
    return {{QStringLiteral("ok"), true},
            {QStringLiteral("hadConflict"), hadConflict},
            {QStringLiteral("providerId"), res.value().provider.id},
            {QStringLiteral("modelId"), res.value().modelId},
            {QStringLiteral("revision"), res.value().revision}};
}

QVariantMap CatalogViewModel::importProfileFromFile(const QString &pathOrUrl)
{
    const QString local = normalizeLocalPath(pathOrUrl);
    QFile f(local);
    if (!f.open(QIODevice::ReadOnly))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("Не удалось открыть файл профиля.")}};
    if (f.size() > 1024 * 1024)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("Файл профиля слишком велик (максимум 1 МБ).")}};
    return importProfileJsonText(QString::fromUtf8(f.readAll()));
}

QString CatalogViewModel::exportProfileJsonText(const QString &providerId, const QString &modelId) const
{
    const auto revs = catalog_.revisionsFor(providerId, modelId);
    if (revs.isEmpty())
        return {};
    const auto res = catalog_.exportProfileJson(providerId, modelId, revs.last());
    if (!res.ok())
        return {};
    return QString::fromUtf8(QJsonDocument(res.value()).toJson(QJsonDocument::Indented));
}

bool CatalogViewModel::exportProfileToFile(
    const QString &providerId,
    const QString &modelId,
    const QString &targetPathOrUrl)
{
    const auto revs = catalog_.revisionsFor(providerId, modelId);
    if (revs.isEmpty())
        return false;
    const auto res = catalog_.exportProfileJson(providerId, modelId, revs.last());
    if (!res.ok())
        return false;
    const QString target = normalizeLocalPath(targetPathOrUrl);
    const auto status = storage::writeJsonAtomic(target, res.value());
    if (!status.ok()) {
        setError(status.error().safeMessage);
        return false;
    }
    setNotice(tr("Профиль экспортирован без секретов."));
    return true;
}

QVariantMap CatalogViewModel::getProfileFormData(const QString &providerId, const QString &modelId) const
{
    const auto revs = catalog_.revisionsFor(providerId, modelId);
    if (revs.isEmpty())
        return {};
    const auto res = catalog_.resolve(providerId, modelId, revs.last());
    if (!res.ok())
        return {};
    return profileToFormData(res.value());
}

QVariantMap CatalogViewModel::createDemoTemplateForm(const QString &kind) const
{
    if (kind == QLatin1String("video")) {
        return {
            {QStringLiteral("providerId"), QStringLiteral("demo")},
            {QStringLiteral("modelId"), QStringLiteral("demo/video")},
            {QStringLiteral("kind"), QStringLiteral("video")},
            {QStringLiteral("enabled"), false},
            {QStringLiteral("modes"), QVariantList{
                QVariantMap{
                    {QStringLiteral("id"), QStringLiteral("reference")},
                    {QStringLiteral("fields"), QVariantList{
                        QVariantMap{{QStringLiteral("key"), QStringLiteral("ratio")}, {QStringLiteral("label"), tr("Соотношение сторон")}, {QStringLiteral("type"), QStringLiteral("enum")}, {QStringLiteral("options"), QVariantList{QStringLiteral("1:1"), QStringLiteral("16:9")}}, {QStringLiteral("defaultValue"), QStringLiteral("16:9")}, {QStringLiteral("required"), true}},
                        QVariantMap{{QStringLiteral("key"), QStringLiteral("duration")}, {QStringLiteral("label"), tr("Длительность (с)")}, {QStringLiteral("type"), QStringLiteral("int")}, {QStringLiteral("min"), 2}, {QStringLiteral("max"), 8}, {QStringLiteral("step"), 2}, {QStringLiteral("defaultValue"), 4}, {QStringLiteral("required"), true}},
                        QVariantMap{{QStringLiteral("key"), QStringLiteral("audio")}, {QStringLiteral("label"), tr("Нативное аудио")}, {QStringLiteral("type"), QStringLiteral("bool")}, {QStringLiteral("defaultValue"), false}, {QStringLiteral("required"), false}},
                    }},
                    {QStringLiteral("inputs"), QVariantList{
                        QVariantMap{{QStringLiteral("kind"), QStringLiteral("image")}, {QStringLiteral("role"), QStringLiteral("reference")}, {QStringLiteral("min"), 1}, {QStringLiteral("max"), 2}, {QStringLiteral("maxBytes"), 5000000}},
                    }},
                },
            }},
            {QStringLiteral("protocol"), QVariantMap{
                {QStringLiteral("type"), QStringLiteral("async")},
                {QStringLiteral("submit"), QStringLiteral("/demo/video")},
                {QStringLiteral("body"), QVariantMap{
                    {QStringLiteral("model"), QStringLiteral("$model")},
                    {QStringLiteral("prompt"), QStringLiteral("$prompt")},
                    {QStringLiteral("ratio"), QStringLiteral("$fields.ratio")},
                    {QStringLiteral("seconds"), QStringLiteral("$fields.duration")},
                    {QStringLiteral("sound"), QStringLiteral("$fields.audio")},
                    {QStringLiteral("references"), QStringLiteral("$references")},
                }},
                {QStringLiteral("codec"), QStringLiteral("typedDataUri")},
                {QStringLiteral("poll"), QStringLiteral("/demo/jobs/{id}")},
                {QStringLiteral("download"), QStringLiteral("/demo/jobs/{id}/file")},
                {QStringLiteral("idPath"), QStringLiteral("id")},
                {QStringLiteral("statusPath"), QStringLiteral("status")},
                {QStringLiteral("pendingStates"), QStringList{QStringLiteral("waiting"), QStringLiteral("running")}},
                {QStringLiteral("readyStates"), QStringList{QStringLiteral("done")}},
                {QStringLiteral("failedStates"), QStringList{QStringLiteral("error")}},
                {QStringLiteral("result"), QStringLiteral("binary")},
            }},
        };
    }

    return {
        {QStringLiteral("providerId"), QStringLiteral("demo")},
        {QStringLiteral("modelId"), QStringLiteral("demo/image")},
        {QStringLiteral("kind"), QStringLiteral("image")},
        {QStringLiteral("enabled"), false},
        {QStringLiteral("modes"), QVariantList{
            QVariantMap{
                {QStringLiteral("id"), QStringLiteral("text")},
                {QStringLiteral("fields"), QVariantList{
                    QVariantMap{{QStringLiteral("key"), QStringLiteral("ratio")}, {QStringLiteral("label"), tr("Соотношение сторон")}, {QStringLiteral("type"), QStringLiteral("enum")}, {QStringLiteral("options"), QVariantList{QStringLiteral("1:1"), QStringLiteral("16:9")}}, {QStringLiteral("defaultValue"), QStringLiteral("16:9")}, {QStringLiteral("required"), true}},
                    QVariantMap{{QStringLiteral("key"), QStringLiteral("format")}, {QStringLiteral("label"), tr("Формат файла")}, {QStringLiteral("type"), QStringLiteral("enum")}, {QStringLiteral("options"), QVariantList{QStringLiteral("png"), QStringLiteral("jpeg")}}, {QStringLiteral("defaultValue"), QStringLiteral("png")}, {QStringLiteral("required"), true}},
                }},
                {QStringLiteral("inputs"), QVariantList{}},
            },
        }},
        {QStringLiteral("protocol"), QVariantMap{
            {QStringLiteral("type"), QStringLiteral("sync")},
            {QStringLiteral("submit"), QStringLiteral("/demo/image")},
            {QStringLiteral("body"), QVariantMap{
                {QStringLiteral("model"), QStringLiteral("$model")},
                {QStringLiteral("prompt"), QStringLiteral("$prompt")},
                {QStringLiteral("ratio"), QStringLiteral("$fields.ratio")},
                {QStringLiteral("format"), QStringLiteral("$fields.format")},
            }},
            {QStringLiteral("result"), QStringLiteral("base64")},
            {QStringLiteral("resultPath"), QStringLiteral("data[].b64_json")},
        }},
    };
}

QVariantMap CatalogViewModel::buildRequestPreview(
    const QString &providerId,
    const QString &modelId,
    const QString &mode,
    const QVariantMap &values,
    const QString &samplePrompt) const
{
    const auto revs = catalog_.revisionsFor(providerId, modelId);
    if (revs.isEmpty())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("Профиль не найден.")}};

    const auto profRes = catalog_.resolve(providerId, modelId, revs.last());
    if (!profRes.ok())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), profRes.error().safeMessage}};

    const domain::ModelProfile &profile = profRes.value();
    const QString chosenMode = mode.isEmpty() && !profile.modes.isEmpty() ? profile.modes.first().id : mode;

    domain::RequestSnapshot snap;
    snap.requestId = QStringLiteral("preview");
    snap.prompt = samplePrompt.isEmpty() ? tr("Пример запроса (офлайн-предпросмотр)") : samplePrompt;
    snap.providerId = providerId;
    snap.modelId = modelId;
    snap.mode = chosenMode;
    snap.values = values;

    catalog::DeclarativeAdapter adapter;
    const auto planRes = adapter.build(snap, profile);
    if (!planRes.ok())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), planRes.error().safeMessage}};

    const domain::RequestPlan &plan = planRes.value();
    QVariantMap headers;
    for (auto it = plan.headers.constBegin(); it != plan.headers.constEnd(); ++it) {
        if (it.key().compare(QLatin1String("authorization"), Qt::CaseInsensitive) == 0
            || (!profile.provider.headerName.isEmpty()
                && it.key().compare(profile.provider.headerName, Qt::CaseInsensitive) == 0)
            || it.key().contains(QLatin1String("key"), Qt::CaseInsensitive)
            || it.key().contains(QLatin1String("token"), Qt::CaseInsensitive)) {
            headers.insert(it.key(), QStringLiteral("••••••••"));
        } else {
            headers.insert(it.key(), it.value());
        }
    }
    if (profile.provider.auth == domain::AuthKind::Bearer) {
        headers.insert(QStringLiteral("Authorization"), QStringLiteral("Bearer ••••••••"));
    } else if (profile.provider.auth == domain::AuthKind::ApiKeyHeader && !profile.provider.headerName.isEmpty()) {
        headers.insert(profile.provider.headerName, QStringLiteral("••••••••"));
    }

    const QJsonDocument bodyDoc = QJsonDocument::fromJson(plan.body);
    const QString prettyBody = bodyDoc.isNull()
                                   ? QString::fromUtf8(plan.body)
                                   : QString::fromUtf8(bodyDoc.toJson(QJsonDocument::Indented));

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("method"), plan.method == domain::HttpMethod::Post ? QStringLiteral("POST") : QStringLiteral("GET")},
        {QStringLiteral("url"), plan.origin + plan.path},
        {QStringLiteral("headers"), headers},
        {QStringLiteral("bodyJson"), prettyBody},
    };
}

QVariantMap CatalogViewModel::profileToFormData(const domain::ModelProfile &profile)
{
    QVariantList modesList;
    for (const auto &m : profile.modes) {
        QVariantList fieldsList;
        for (const auto &f : m.fields) {
            QVariantMap fm;
            fm.insert(QStringLiteral("key"), f.key);
            fm.insert(QStringLiteral("label"), f.label);
            fm.insert(QStringLiteral("type"), fieldTypeToString(f.type));
            fm.insert(QStringLiteral("defaultValue"), f.defaultValue);
            fm.insert(QStringLiteral("required"), f.required);
            fm.insert(QStringLiteral("options"), f.options);
            if (f.min.has_value())
                fm.insert(QStringLiteral("min"), *f.min);
            if (f.max.has_value())
                fm.insert(QStringLiteral("max"), *f.max);
            if (f.step.has_value())
                fm.insert(QStringLiteral("step"), *f.step);
            if (!f.when.isEmpty())
                fm.insert(QStringLiteral("when"), f.when);
            fieldsList.append(fm);
        }
        QVariantList inputsList;
        for (const auto &in : m.inputs) {
            inputsList.append(QVariantMap{
                {QStringLiteral("kind"), assetKindToString(in.kind)},
                {QStringLiteral("role"), roleToString(in.role)},
                {QStringLiteral("min"), in.minCount},
                {QStringLiteral("max"), in.maxCount},
                {QStringLiteral("maxBytes"), in.maxBytes},
            });
        }
        modesList.append(QVariantMap{
            {QStringLiteral("id"), m.id},
            {QStringLiteral("fields"), fieldsList},
            {QStringLiteral("inputs"), inputsList},
        });
    }

    const QVariantMap proto{
        {QStringLiteral("type"), profile.protocol.type == domain::ProtocolType::Async ? QStringLiteral("async") : QStringLiteral("sync")},
        {QStringLiteral("submit"), profile.protocol.submitPath},
        {QStringLiteral("body"), profile.protocol.bodyMapping},
        {QStringLiteral("result"), profile.protocol.resultKind == domain::ResultKind::Binary ? QStringLiteral("binary") : QStringLiteral("base64")},
        {QStringLiteral("resultPath"), profile.protocol.resultPath},
        {QStringLiteral("codec"), profile.protocol.codec},
        {QStringLiteral("poll"), profile.protocol.pollPath},
        {QStringLiteral("download"), profile.protocol.downloadPath},
        {QStringLiteral("idPath"), profile.protocol.idPath},
        {QStringLiteral("statusPath"), profile.protocol.statusPath},
        {QStringLiteral("pendingStates"), profile.protocol.pendingStates},
        {QStringLiteral("readyStates"), profile.protocol.readyStates},
        {QStringLiteral("failedStates"), profile.protocol.failedStates},
    };

    return {
        {QStringLiteral("providerId"), profile.provider.id},
        {QStringLiteral("modelId"), profile.modelId},
        {QStringLiteral("kind"), modelKindToString(profile.kind)},
        {QStringLiteral("revision"), profile.revision},
        {QStringLiteral("enabled"), profile.enabled},
        {QStringLiteral("modes"), modesList},
        {QStringLiteral("protocol"), proto},
    };
}

domain::ModelProfile CatalogViewModel::formDataToProfile(
    const QVariantMap &form,
    const ProviderRecord &provider,
    int revision)
{
    domain::ModelProfile p;
    p.schemaVersion = 1;
    p.revision = revision;
    p.enabled = form.value(QStringLiteral("enabled"), false).toBool();
    p.provider.id = provider.id;
    p.provider.origin = provider.origin;
    p.provider.auth = authFromString(provider.auth);
    p.provider.headerName = provider.headerName;
    p.provider.timeoutSec = provider.timeoutSec;
    p.modelId = form.value(QStringLiteral("modelId")).toString().trimmed();
    p.kind = modelKindFromString(form.value(QStringLiteral("kind")).toString());

    const QVariantList modesList = form.value(QStringLiteral("modes")).toList();
    for (const QVariant &mv : modesList) {
        const QVariantMap mm = mv.toMap();
        domain::ModeSpec mode;
        mode.id = mm.value(QStringLiteral("id")).toString().trimmed();
        for (const QVariant &fv : mm.value(QStringLiteral("fields")).toList()) {
            const QVariantMap fm = fv.toMap();
            domain::FieldSpec field;
            field.key = fm.value(QStringLiteral("key")).toString().trimmed();
            field.label = fm.value(QStringLiteral("label")).toString().trimmed();
            field.type = fieldTypeFromString(fm.value(QStringLiteral("type")).toString());
            field.defaultValue = fm.value(QStringLiteral("defaultValue"));
            field.required = fm.value(QStringLiteral("required"), false).toBool();
            field.options = fm.value(QStringLiteral("options")).toList();
            if (fm.contains(QStringLiteral("min")) && fm.value(QStringLiteral("min")).isValid())
                field.min = fm.value(QStringLiteral("min")).toDouble();
            if (fm.contains(QStringLiteral("max")) && fm.value(QStringLiteral("max")).isValid())
                field.max = fm.value(QStringLiteral("max")).toDouble();
            if (fm.contains(QStringLiteral("step")) && fm.value(QStringLiteral("step")).isValid())
                field.step = fm.value(QStringLiteral("step")).toDouble();
            if (fm.contains(QStringLiteral("when")) && fm.value(QStringLiteral("when")).toMap().size() > 0)
                field.when = fm.value(QStringLiteral("when")).toMap();
            mode.fields.append(std::move(field));
        }
        for (const QVariant &iv : mm.value(QStringLiteral("inputs")).toList()) {
            const QVariantMap im = iv.toMap();
            domain::InputSpec in;
            in.kind = assetKindFromString(im.value(QStringLiteral("kind")).toString());
            in.role = roleFromString(im.value(QStringLiteral("role")).toString());
            in.minCount = im.value(QStringLiteral("min"), 0).toInt();
            in.maxCount = im.value(QStringLiteral("max"), 1).toInt();
            in.maxBytes = im.value(QStringLiteral("maxBytes"), 0).toLongLong();
            mode.inputs.append(std::move(in));
        }
        p.modes.append(std::move(mode));
    }

    const QVariantMap proto = form.value(QStringLiteral("protocol")).toMap();
    p.protocol.type = proto.value(QStringLiteral("type")).toString() == QLatin1String("async")
                          ? domain::ProtocolType::Async
                          : domain::ProtocolType::Sync;
    p.protocol.submitPath = proto.value(QStringLiteral("submit")).toString().trimmed();
    p.protocol.bodyMapping = proto.value(QStringLiteral("body")).toMap();
    p.protocol.resultKind = proto.value(QStringLiteral("result")).toString() == QLatin1String("binary")
                                ? domain::ResultKind::Binary
                                : domain::ResultKind::Base64;
    p.protocol.resultPath = proto.value(QStringLiteral("resultPath")).toString().trimmed();
    p.protocol.codec = proto.value(QStringLiteral("codec")).toString().trimmed();
    p.protocol.pollPath = proto.value(QStringLiteral("poll")).toString().trimmed();
    p.protocol.downloadPath = proto.value(QStringLiteral("download")).toString().trimmed();
    p.protocol.idPath = proto.value(QStringLiteral("idPath")).toString().trimmed();
    p.protocol.statusPath = proto.value(QStringLiteral("statusPath")).toString().trimmed();
    p.protocol.pendingStates = proto.value(QStringLiteral("pendingStates")).toStringList();
    p.protocol.readyStates = proto.value(QStringLiteral("readyStates")).toStringList();
    p.protocol.failedStates = proto.value(QStringLiteral("failedStates")).toStringList();
    return p;
}

}  // namespace gladmediagen::presentation
