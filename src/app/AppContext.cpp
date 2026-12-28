#include "app/AppContext.h"

namespace gladmediagen::app {

AppContext::AppContext() = default;

domain::IClock &AppContext::clock()
{
    return clock_;
}

const domain::IClock &AppContext::clock() const
{
    return clock_;
}

domain::IIdGenerator &AppContext::idGenerator()
{
    return idGenerator_;
}

bool AppContext::networkEnabled() const
{
    return transport_ != nullptr;
}

domain::IWorkspacePort *AppContext::workspace() const
{
    return workspace_;
}

domain::IChatStorePort *AppContext::chatStore() const
{
    return chatStore_;
}

domain::IMediaStorePort *AppContext::mediaStore() const
{
    return mediaStore_;
}

domain::ICatalogPort *AppContext::catalog() const
{
    return catalog_;
}

domain::IAdapterPort *AppContext::adapter() const
{
    return adapter_;
}

domain::ITransportPort *AppContext::transport() const
{
    return transport_;
}

domain::IGenerationPort *AppContext::generation() const
{
    return generation_;
}

}  // namespace gladmediagen::app
