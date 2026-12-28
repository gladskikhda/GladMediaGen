#pragma once

#include <QList>
#include <QString>
#include <QVariantMap>

#include "domain/CatalogTypes.h"
#include "domain/ChatTypes.h"
#include "domain/Error.h"
#include "domain/Ids.h"

namespace gladmediagen::domain {

class ICatalogPort {
public:
    virtual ~ICatalogPort() = default;

    virtual Result<ModelProfile> resolve(
        const ProviderId &providerId,
        const ModelId &modelId,
        int revision) = 0;
    virtual Result<QList<FieldSpec>> fields(
        const ModelProfile &profile,
        const QString &mode,
        const QVariantMap &values) = 0;
    virtual QList<ValidationIssue> validate(
        const Draft &draft,
        const ModelProfile &profile) = 0;
};

}  // namespace gladmediagen::domain
