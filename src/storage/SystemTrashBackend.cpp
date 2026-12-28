#include "storage/SystemTrashBackend.h"

#include <QFile>

namespace gladmediagen::storage {

domain::Status SystemTrashBackend::moveToTrash(const QString &path)
{
    QString trashedPath;
    if (!QFile::moveToTrash(path, &trashedPath)) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            std::nullopt,
            QStringLiteral("System trash rejected removal; nothing was permanently deleted"),
            domain::RetryKind::UserDecision,
        });
    }
    return domain::Status::success();
}

}  // namespace gladmediagen::storage
