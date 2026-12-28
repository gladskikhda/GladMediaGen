#pragma once

#include <QByteArray>
#include <QString>
#include <QtGlobal>
#include <atomic>

#include "domain/Error.h"
#include "storage/AtomicJson.h"

namespace gladmediagen::media {

struct CopyResult {
    qint64 bytes = 0;
    QString sha256;
};

domain::Result<CopyResult> copyFileAtomic(
    const QString &sourcePath,
    const QString &targetPath,
    bool allowOverwrite,
    std::atomic<bool> *cancelFlag = nullptr,
    const storage::IWritePolicy *writePolicy = nullptr);

domain::Result<CopyResult> writeBytesAtomic(
    const QByteArray &data,
    const QString &targetPath,
    bool allowOverwrite,
    const storage::IWritePolicy *writePolicy = nullptr);

domain::Result<QString> computeFileSha256(const QString &filePath);

}  // namespace gladmediagen::media
