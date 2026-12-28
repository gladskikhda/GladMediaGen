#pragma once

#include <QJsonObject>
#include <QString>

#include "domain/Error.h"
#include "storage/AtomicJson.h"

namespace gladmediagen::storage {

inline constexpr int kCurrentSchemaVersion = 1;

enum class DocumentKind {
    Workspace,
    Project,
    Chat,
    Draft,
};

struct MigrationResult {
    QJsonObject object;
    bool migrated = false;
    int fromVersion = kCurrentSchemaVersion;
};

// Reads and validates schemaVersion. If version is 0/missing, backs up file to <path>.bak
// and migrates v0 -> v1 atomically (unless readOnly is true). If version > kCurrentSchemaVersion,
// returns an error without modifying the file.
domain::Result<MigrationResult> loadAndMigrateJson(
    const QString &filePath,
    DocumentKind kind,
    bool readOnly,
    const IWritePolicy *writePolicy = nullptr);

}  // namespace gladmediagen::storage
