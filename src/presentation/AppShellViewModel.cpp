#include "presentation/AppShellViewModel.h"

#include "app/AppContext.h"

namespace gladmediagen::presentation {

AppShellViewModel::AppShellViewModel(app::AppContext &context, QObject *parent)
    : QObject(parent), context_(context)
{
}

QString AppShellViewModel::applicationTitle() const
{
    return tr("GladMediaGen");
}

bool AppShellViewModel::offlineMode() const
{
    return !context_.networkEnabled();
}

QString AppShellViewModel::statusText() const
{
    return offlineMode()
               ? tr("Offline workspace ready (no active network connections)")
               : tr("Connected");
}

}  // namespace gladmediagen::presentation
