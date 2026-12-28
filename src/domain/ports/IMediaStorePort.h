#pragma once

#include <QString>
#include <QUrl>

#include "domain/Error.h"
#include "domain/Ids.h"
#include "domain/MediaTypes.h"

namespace gladmediagen::domain {

class IMediaStorePort {
public:
    virtual ~IMediaStorePort() = default;

    virtual Result<Asset> ingest(const ChatId &chatId, const QString &sourcePath) = 0;
    virtual Result<QUrl> thumbnail(const AssetId &assetId, int size) = 0;
    virtual Status exportCopy(const OutputId &outputId, const QString &targetPath) = 0;
};

}  // namespace gladmediagen::domain
