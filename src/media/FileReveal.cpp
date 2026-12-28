#include "media/FileReveal.h"

#include <QDesktopServices>
#include <QFileInfo>
#include <QProcess>
#include <QUrl>

namespace gladmediagen::media {

domain::Status SystemExternalFileOpener::revealInFolder(const QString &filePath)
{
    const QFileInfo info(filePath);
    if (!info.exists()) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            std::nullopt,
            QStringLiteral("File no longer exists on disk"),
            domain::RetryKind::Never,
        });
    }

#ifdef Q_OS_MACOS
    if (QProcess::startDetached(QStringLiteral("open"), {QStringLiteral("-R"), info.absoluteFilePath()}))
        return domain::Status::success();
#elif defined(Q_OS_WIN)
    if (QProcess::startDetached(QStringLiteral("explorer"), {QStringLiteral("/select,"), QDir::toNativeSeparators(info.absoluteFilePath())}))
        return domain::Status::success();
#endif

    if (QDesktopServices::openUrl(QUrl::fromLocalFile(info.absolutePath())))
        return domain::Status::success();

    return domain::Status::failure(domain::Error{
        domain::ErrorCode::PermissionDenied,
        std::nullopt,
        QStringLiteral("Unable to reveal file in system file manager"),
        domain::RetryKind::Never,
    });
}

domain::Status SystemExternalFileOpener::openExternally(const QString &filePath)
{
    const QFileInfo info(filePath);
    if (!info.exists()) {
        return domain::Status::failure(domain::Error{
            domain::ErrorCode::MissingAsset,
            std::nullopt,
            QStringLiteral("File no longer exists on disk"),
            domain::RetryKind::Never,
        });
    }

    if (QDesktopServices::openUrl(QUrl::fromLocalFile(info.absoluteFilePath())))
        return domain::Status::success();

    return domain::Status::failure(domain::Error{
        domain::ErrorCode::PermissionDenied,
        std::nullopt,
        QStringLiteral("Unable to open file in default system application"),
        domain::RetryKind::Never,
    });
}

}  // namespace gladmediagen::media
