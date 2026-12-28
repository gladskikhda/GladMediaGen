#include "storage/AtomicJson.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>
#include <QStorageInfo>

namespace gladmediagen::storage {

domain::Status writeJsonAtomic(
    const QString &filePath,
    const QJsonObject &object,
    const IWritePolicy *writePolicy)
{
    const QByteArray payload = QJsonDocument(object).toJson(QJsonDocument::Indented);
    if (payload.size() > kMaxMetadataBytes) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::ValidationFailed,
            std::nullopt,
            QStringLiteral("Metadata document exceeds maximum allowed size"),
            domain::RetryKind::Never,
        });
    }

    if (writePolicy) {
        const auto policyStatus = writePolicy->checkBeforeWrite(filePath, payload.size());
        if (!policyStatus.ok())
            return policyStatus;
    }

    const QFileInfo info(filePath);
    if (!QDir().mkpath(info.absolutePath())) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Unable to create parent directory for metadata file"),
            domain::RetryKind::Never,
        });
    }

    const QStorageInfo storage(info.absolutePath());
    if (storage.isValid() && storage.isReady() && storage.bytesAvailable() >= 0
        && storage.bytesAvailable() < payload.size()) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::DiskFull,
            std::nullopt,
            QStringLiteral("Not enough free disk space to save file"),
            domain::RetryKind::UserDecision,
        });
    }

    QSaveFile file(filePath);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        const auto err = file.error() == QFileDevice::ResourceError
                             ? domain::ErrorCode::DiskFull
                             : domain::ErrorCode::PermissionDenied;
        return domain::Status::failure(domain::Error{
            err,
            std::nullopt,
            QStringLiteral("Unable to open metadata file for atomic write"),
            domain::RetryKind::Never,
        });
    }

    const qint64 written = file.write(payload);
    if (written != payload.size()) {
        const auto err = file.error() == QFileDevice::ResourceError
                             ? domain::ErrorCode::DiskFull
                             : domain::ErrorCode::Internal;
        file.cancelWriting();
        return domain::Status::failure(domain::Error{
            err,
            std::nullopt,
            QStringLiteral("Failed to write complete metadata payload"),
            domain::RetryKind::UserDecision,
        });
    }

    if (!file.commit()) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::Internal,
            std::nullopt,
            QStringLiteral("Failed to atomically commit metadata file"),
            domain::RetryKind::UserDecision,
        });
    }

    return domain::Status::success();
}

domain::Result<QJsonObject> readJsonObject(const QString &filePath)
{
    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile()) {
        return domain::Result<QJsonObject>::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            std::nullopt,
            QStringLiteral("Metadata file does not exist"),
            domain::RetryKind::Never,
        });
    }
    if (info.size() > kMaxMetadataBytes) {
        return domain::Result<QJsonObject>::failure(domain::Error{
            domain::ErrorCode::ValidationFailed,
            std::nullopt,
            QStringLiteral("Metadata file exceeds maximum allowed size"),
            domain::RetryKind::Never,
        });
    }

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return domain::Result<QJsonObject>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Unable to read metadata file"),
            domain::RetryKind::Never,
        });
    }

    const QByteArray bytes = file.readAll();
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return domain::Result<QJsonObject>::failure(domain::Error{
            domain::ErrorCode::InvalidProfile,
            std::nullopt,
            QStringLiteral("Metadata file contains invalid JSON object"),
            domain::RetryKind::Never,
        });
    }

    return domain::Result<QJsonObject>::success(doc.object());
}

domain::Status backupFile(const QString &filePath, const QString &backupPath)
{
    if (!QFileInfo::exists(filePath)) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            std::nullopt,
            QStringLiteral("Source file for backup does not exist"),
            domain::RetryKind::Never,
        });
    }
    QFile source(filePath);
    if (!source.open(QIODevice::ReadOnly)) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Unable to open source file for backup"),
            domain::RetryKind::Never,
        });
    }
    const QByteArray bytes = source.readAll();
    if (source.error() != QFileDevice::NoError) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::Internal,
            std::nullopt,
            QStringLiteral("Failed to read source file for backup"),
            domain::RetryKind::Never,
        });
    }

    QSaveFile target(backupPath);
    target.setDirectWriteFallback(false);
    if (!target.open(QIODevice::WriteOnly)) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("Unable to create backup file"),
            domain::RetryKind::Never,
        });
    }
    if (target.write(bytes) != bytes.size() || !target.commit()) {
        target.cancelWriting();
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::DiskFull,
            std::nullopt,
            QStringLiteral("Failed to write backup file"),
            domain::RetryKind::UserDecision,
        });
    }
    return domain::Status::success();
}

}  // namespace gladmediagen::storage
