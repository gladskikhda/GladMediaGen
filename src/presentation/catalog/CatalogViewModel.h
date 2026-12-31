#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

#include "domain/CatalogTypes.h"

namespace gladmediagen::catalog {
class ModelCatalog;
}

namespace gladmediagen::presentation {

struct ProviderRecord {
    QString id;
    QString origin;
    QString auth = QStringLiteral("none");
    QString headerName;
    int timeoutSec = 300;
    bool enabled = true;
    QString trustedOrigin;
    QString credentialRef;
};

class CatalogViewModel final : public QObject {
    Q_OBJECT

    Q_PROPERTY(QVariantList providers READ providers NOTIFY catalogChanged)
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY catalogChanged)
    Q_PROPERTY(QString secretBackendName READ secretBackendName NOTIFY catalogChanged)
    Q_PROPERTY(QString secretStoreWarning READ secretStoreWarning NOTIFY catalogChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY messageChanged)
    Q_PROPERTY(QString lastNotice READ lastNotice NOTIFY messageChanged)

public:
    using ProfileUsageChecker = std::function<bool(const QString &providerId, const QString &modelId)>;

    CatalogViewModel(
        catalog::ModelCatalog &catalog,
        QString configDir,
        QObject *parent = nullptr);

    void setProfileUsageChecker(ProfileUsageChecker checker);

    catalog::ModelCatalog &catalog() { return catalog_; }
    const catalog::ModelCatalog &catalog() const { return catalog_; }

    QVariantList providers() const;
    QVariantList profiles() const;
    QString secretBackendName() const;
    QString secretStoreWarning() const;
    QString lastError() const { return lastError_; }
    QString lastNotice() const { return lastNotice_; }

    QList<ProviderRecord> providerRecords() const { return providers_; }
    bool isProviderTrusted(const QString &providerId) const;
    bool hasEnabledModel(const QString &providerId, const QString &modelId) const;

    // Provider management
    Q_INVOKABLE QVariantMap saveProvider(const QVariantMap &form);
    Q_INVOKABLE bool setProviderApiKey(const QString &providerId, const QString &plainKey);
    Q_INVOKABLE bool confirmOriginTrust(const QString &providerId);
    Q_INVOKABLE QVariantMap duplicateProvider(const QString &sourceId, const QString &newId);
    Q_INVOKABLE bool setProviderEnabled(const QString &providerId, bool enabled);
    Q_INVOKABLE QVariantMap deleteProvider(const QString &providerId);

    // Model profile management
    Q_INVOKABLE QVariantMap saveProfileFromForm(const QVariantMap &form);
    Q_INVOKABLE QVariantMap saveProfileJson(const QString &jsonText, bool bumpRevision = true);
    Q_INVOKABLE QVariantMap duplicateProfile(
        const QString &providerId,
        const QString &modelId,
        const QString &newModelId);
    Q_INVOKABLE bool setProfileEnabled(const QString &providerId, const QString &modelId, bool enabled);
    Q_INVOKABLE QVariantMap deleteProfile(const QString &providerId, const QString &modelId);

    // Import / export without secrets
    Q_INVOKABLE QVariantMap importProfileJsonText(const QString &jsonText);
    Q_INVOKABLE QVariantMap importProfileFromFile(const QString &pathOrUrl);
    Q_INVOKABLE QString exportProfileJsonText(const QString &providerId, const QString &modelId) const;
    Q_INVOKABLE bool exportProfileToFile(
        const QString &providerId,
        const QString &modelId,
        const QString &targetPathOrUrl);

    // Helpers & offline preview
    Q_INVOKABLE QVariantMap getProfileFormData(const QString &providerId, const QString &modelId) const;
    Q_INVOKABLE QVariantMap createDemoTemplateForm(const QString &kind) const;
    Q_INVOKABLE QVariantMap buildRequestPreview(
        const QString &providerId,
        const QString &modelId,
        const QString &mode,
        const QVariantMap &values,
        const QString &samplePrompt = {}) const;
    Q_INVOKABLE void clearMessages();
    Q_INVOKABLE void reload();

signals:
    void catalogChanged();
    void messageChanged();

private:
    QString providersJsonPath() const;
    QString catalogJsonPath() const;
    bool loadProviders();
    bool saveProviders();
    bool saveCatalog();
    ProviderRecord *findProviderMutable(const QString &id);
    const ProviderRecord *findProvider(const QString &id) const;
    void ensureProviderForProfile(const domain::ModelProfile &profile);
    void setError(const QString &msg);
    void setNotice(const QString &msg);
    static QString credentialRefFor(const QString &providerId);
    static QString normalizeLocalPath(const QString &pathOrUrl);
    static QVariantMap profileToFormData(const domain::ModelProfile &profile);
    static domain::ModelProfile formDataToProfile(const QVariantMap &form, const ProviderRecord &provider, int revision);

    catalog::ModelCatalog &catalog_;
    QString configDir_;
    ProfileUsageChecker profileUsageChecker_;
    QList<ProviderRecord> providers_;
    QString lastError_;
    QString lastNotice_;
};

}  // namespace gladmediagen::presentation
