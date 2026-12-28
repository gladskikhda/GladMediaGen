#include "TempDirGuard.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace gladmediagen::testsupport {

TempDirGuard::TempDirGuard() = default;

bool TempDirGuard::isValid() const
{
    return dir_.isValid();
}

QString TempDirGuard::path() const
{
    return dir_.path();
}

QString TempDirGuard::filePath(const QString &relativePath) const
{
    return dir_.filePath(relativePath);
}

bool TempDirGuard::mkpath(const QString &relativeDir) const
{
    return QDir(dir_.path()).mkpath(relativeDir);
}

bool TempDirGuard::writeFile(const QString &relativePath, const QByteArray &data) const
{
    const QString fullPath = filePath(relativePath);
    QFileInfo info(fullPath);
    if (!QDir().mkpath(info.absolutePath()))
        return false;

    QFile file(fullPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    const qint64 written = file.write(data);
    return written == data.size() && file.flush();
}

QByteArray TempDirGuard::readFile(const QString &relativePath, bool *ok) const
{
    QFile file(filePath(relativePath));
    if (!file.open(QIODevice::ReadOnly)) {
        if (ok)
            *ok = false;
        return {};
    }
    const QByteArray bytes = file.readAll();
    if (ok)
        *ok = (file.error() == QFileDevice::NoError);
    return bytes;
}

}  // namespace gladmediagen::testsupport
