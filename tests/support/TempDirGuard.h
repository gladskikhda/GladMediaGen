#pragma once

#include <QByteArray>
#include <QString>
#include <QTemporaryDir>

namespace gladmediagen::testsupport {

class TempDirGuard {
public:
    TempDirGuard();

    bool isValid() const;
    QString path() const;
    QString filePath(const QString &relativePath) const;
    bool mkpath(const QString &relativeDir) const;
    bool writeFile(const QString &relativePath, const QByteArray &data) const;
    QByteArray readFile(const QString &relativePath, bool *ok = nullptr) const;

private:
    QTemporaryDir dir_;
};

}  // namespace gladmediagen::testsupport
