#pragma once

#include <QByteArray>
#include <QSize>
#include <QString>
#include <QtGlobal>
#include <optional>

#include "domain/Error.h"
#include "domain/MediaTypes.h"

namespace gladmediagen::media {

struct InspectedMedia {
    domain::AssetKind kind = domain::AssetKind::Image;
    QString mime;
    QString extension;
    qint64 bytes = 0;
    std::optional<qint64> durationMs;
    QSize dimensions;
};

QString sanitizeOriginalFileName(const QString &rawName, int maxLength = 180);

domain::Result<InspectedMedia> inspectBytes(
    const QByteArray &data,
    qint64 maxBytes);

domain::Result<InspectedMedia> inspectFile(
    const QString &filePath,
    qint64 maxBytes);

}  // namespace gladmediagen::media
