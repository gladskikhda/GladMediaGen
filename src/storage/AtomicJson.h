#pragma once

#include <QJsonObject>
#include <QString>
#include <QtGlobal>

#include "domain/Error.h"

namespace gladmediagen::storage {

inline constexpr qint64 kMaxMetadataBytes = 16 * 1024 * 1024;

// Optional write policy used by tests to simulate disk-full or denied writes deterministically.
class IWritePolicy {
public:
    virtual ~IWritePolicy() = default;
    virtual domain::Status checkBeforeWrite(const QString &filePath, qint64 payloadBytes) const = 0;
};

domain::Status writeJsonAtomic(
    const QString &filePath,
    const QJsonObject &object,
    const IWritePolicy *writePolicy = nullptr);

domain::Result<QJsonObject> readJsonObject(const QString &filePath);

domain::Status backupFile(const QString &filePath, const QString &backupPath);

}  // namespace gladmediagen::storage
