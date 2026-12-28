#pragma once

#include <QString>

#include "domain/Error.h"

namespace gladmediagen::media {

class IExternalFileOpener {
public:
    virtual ~IExternalFileOpener() = default;
    virtual domain::Status revealInFolder(const QString &filePath) = 0;
    virtual domain::Status openExternally(const QString &filePath) = 0;
};

class SystemExternalFileOpener final : public IExternalFileOpener {
public:
    domain::Status revealInFolder(const QString &filePath) override;
    domain::Status openExternally(const QString &filePath) override;
};

}  // namespace gladmediagen::media
