#include "storage/StorageMigration.h"

#include <QJsonArray>
#include <QJsonValue>

namespace gladmediagen::storage {

namespace {

QJsonObject migrateV0ToV1(QJsonObject obj, DocumentKind kind)
{
    obj.insert(QStringLiteral("schemaVersion"), 1);

    switch (kind) {
    case DocumentKind::Workspace:
        if (!obj.contains(QStringLiteral("revision")))
            obj.insert(QStringLiteral("revision"), 0);
        if (!obj.contains(QStringLiteral("projects")))
            obj.insert(QStringLiteral("projects"), QJsonArray{});
        break;
    case DocumentKind::Project:
        if (!obj.contains(QStringLiteral("chats")))
            obj.insert(QStringLiteral("chats"), QJsonArray{});
        break;
    case DocumentKind::Chat:
        break;
    case DocumentKind::Draft:
        if (!obj.contains(QStringLiteral("revision")))
            obj.insert(QStringLiteral("revision"), 0);
        if (!obj.contains(QStringLiteral("prompt")))
            obj.insert(QStringLiteral("prompt"), QString());
        if (!obj.contains(QStringLiteral("bindings")))
            obj.insert(QStringLiteral("bindings"), QJsonArray{});
        if (!obj.contains(QStringLiteral("nextTags")))
            obj.insert(QStringLiteral("nextTags"), QJsonObject{});
        if (!obj.contains(QStringLiteral("values")))
            obj.insert(QStringLiteral("values"), QJsonObject{});
        break;
    }

    return obj;
}

}  // namespace

domain::Result<MigrationResult> loadAndMigrateJson(
    const QString &filePath,
    DocumentKind kind,
    bool readOnly,
    const IWritePolicy *writePolicy)
{
    const auto readRes = readJsonObject(filePath);
    if (!readRes.ok())
        return domain::Result<MigrationResult>::failure(readRes.error());

    const QJsonObject raw = readRes.value();
    int version = 0;
    if (raw.contains(QStringLiteral("schemaVersion"))) {
        const QJsonValue v = raw.value(QStringLiteral("schemaVersion"));
        if (!v.isDouble()) {
            return domain::Result<MigrationResult>::failure(domain::Error{
                domain::ErrorCode::InvalidProfile,
                QStringLiteral("schemaVersion"),
                QStringLiteral("Invalid schemaVersion field"),
                domain::RetryKind::Never,
            });
        }
        version = v.toInt(-1);
        if (version < 0) {
            return domain::Result<MigrationResult>::failure(domain::Error{
                domain::ErrorCode::InvalidProfile,
                QStringLiteral("schemaVersion"),
                QStringLiteral("Negative schemaVersion is not supported"),
                domain::RetryKind::Never,
            });
        }
    }

    if (version > kCurrentSchemaVersion) {
        return domain::Result<MigrationResult>::failure(domain::Error{
            domain::ErrorCode::Conflict,
            QStringLiteral("schemaVersion"),
            QStringLiteral("File schemaVersion is newer than this application supports"),
            domain::RetryKind::Never,
        });
    }

    if (version == kCurrentSchemaVersion)
        return domain::Result<MigrationResult>::success(MigrationResult{raw, false, version});

    // v0 -> v1 migration
    QJsonObject migrated = migrateV0ToV1(raw, kind);
    if (!readOnly) {
        const QString backupPath = filePath + QStringLiteral(".bak");
        const auto backupStatus = backupFile(filePath, backupPath);
        if (!backupStatus.ok())
            return domain::Result<MigrationResult>::failure(backupStatus.error());

        const auto writeStatus = writeJsonAtomic(filePath, migrated, writePolicy);
        if (!writeStatus.ok())
            return domain::Result<MigrationResult>::failure(writeStatus.error());
    }

    return domain::Result<MigrationResult>::success(MigrationResult{migrated, true, version});
}

}  // namespace gladmediagen::storage
