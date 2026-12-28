#pragma once

#include <QJsonObject>

#include "domain/CatalogTypes.h"
#include "domain/Error.h"

namespace gladmediagen::catalog {

domain::Result<domain::ModelProfile> parseAndValidateProfile(const QJsonObject &json);

QJsonObject serializeProfile(const domain::ModelProfile &profile);

// Exposed helpers for catalog/UI validation and tests.
bool containsForbiddenSecretKey(const QJsonValue &value, QString *foundPath = nullptr, const QString &path = {});

}  // namespace gladmediagen::catalog
