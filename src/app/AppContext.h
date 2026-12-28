#pragma once

#include "app/SystemClock.h"
#include "app/UuidGenerator.h"
#include "domain/ports/IAdapterPort.h"
#include "domain/ports/ICatalogPort.h"
#include "domain/ports/IChatStorePort.h"
#include "domain/ports/IGenerationPort.h"
#include "domain/ports/IMediaStorePort.h"
#include "domain/ports/ITransportPort.h"
#include "domain/ports/IWorkspacePort.h"

namespace gladmediagen::app {

// Composition root for domain ports. In G02 no concrete storage, catalog,
// media, or HTTP transport implementations are wired; networkEnabled() is false.
class AppContext {
public:
    AppContext();

    domain::IClock &clock();
    const domain::IClock &clock() const;
    domain::IIdGenerator &idGenerator();

    bool networkEnabled() const;

    domain::IWorkspacePort *workspace() const;
    domain::IChatStorePort *chatStore() const;
    domain::IMediaStorePort *mediaStore() const;
    domain::ICatalogPort *catalog() const;
    domain::IAdapterPort *adapter() const;
    domain::ITransportPort *transport() const;
    domain::IGenerationPort *generation() const;

private:
    SystemClock clock_;
    UuidGenerator idGenerator_;

    domain::IWorkspacePort *workspace_ = nullptr;
    domain::IChatStorePort *chatStore_ = nullptr;
    domain::IMediaStorePort *mediaStore_ = nullptr;
    domain::ICatalogPort *catalog_ = nullptr;
    domain::IAdapterPort *adapter_ = nullptr;
    domain::ITransportPort *transport_ = nullptr;
    domain::IGenerationPort *generation_ = nullptr;
};

}  // namespace gladmediagen::app
