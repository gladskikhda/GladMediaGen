#pragma once

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>

#include "domain/ports/ICatalogPort.h"

namespace gladmediagen::catalog {

class ModelCatalog final : public domain::ICatalogPort {
public:
    ModelCatalog() = default;

    domain::Result<domain::ModelProfile> resolve(
        const domain::ProviderId &providerId,
        const domain::ModelId &modelId,
        int revision) override;

    domain::Result<QList<domain::FieldSpec>> fields(
        const domain::ModelProfile &profile,
        const QString &mode,
        const QVariantMap &values) override;

    QList<domain::ValidationIssue> validate(
        const domain::Draft &draft,
        const domain::ModelProfile &profile) override;

    QList<domain::ValidationIssue> validateWithAssets(
        const domain::Draft &draft,
        const domain::ModelProfile &profile,
        const QHash<domain::AssetId, domain::Asset> &assetsById) const;

    domain::Status upsertProfile(const domain::ModelProfile &profile);
    bool removeProfile(const domain::ProviderId &providerId, const domain::ModelId &modelId);
    domain::Result<domain::ModelProfile> importProfileJson(
        const QJsonObject &json,
        bool *hadConflict = nullptr);
    domain::Result<QJsonObject> exportProfileJson(
        const domain::ProviderId &providerId,
        const domain::ModelId &modelId,
        int revision) const;

    QList<domain::ModelProfile> listProfiles() const;
    QList<int> revisionsFor(const domain::ProviderId &providerId, const domain::ModelId &modelId) const;

    domain::Status saveToFile(const QString &catalogJsonPath) const;
    domain::Status loadFromFile(const QString &catalogJsonPath);

    static domain::Result<QList<domain::FieldSpec>> computeVisibleFields(
        const domain::ModelProfile &profile,
        const QString &mode,
        const QVariantMap &values);

private:
    static QString profileKey(const domain::ProviderId &providerId, const domain::ModelId &modelId);

    // key -> (revision -> ModelProfile)
    QMap<QString, QMap<int, domain::ModelProfile>> profiles_;
};

}  // namespace gladmediagen::catalog
