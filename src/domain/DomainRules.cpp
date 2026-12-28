#include "domain/DomainRules.h"

namespace gladmediagen::domain {

QString jobStateToString(JobState state)
{
    switch (state) {
    case JobState::Queued:
        return QStringLiteral("queued");
    case JobState::Submitting:
        return QStringLiteral("submitting");
    case JobState::Unknown:
        return QStringLiteral("unknown");
    case JobState::Polling:
        return QStringLiteral("polling");
    case JobState::Downloading:
        return QStringLiteral("downloading");
    case JobState::Saving:
        return QStringLiteral("saving");
    case JobState::Paused:
        return QStringLiteral("paused");
    case JobState::Partial:
        return QStringLiteral("partial");
    case JobState::Succeeded:
        return QStringLiteral("succeeded");
    case JobState::Failed:
        return QStringLiteral("failed");
    }
    return QStringLiteral("unknown");
}

std::optional<JobState> jobStateFromString(const QString &str)
{
    if (str == QLatin1String("queued"))
        return JobState::Queued;
    if (str == QLatin1String("submitting"))
        return JobState::Submitting;
    if (str == QLatin1String("unknown"))
        return JobState::Unknown;
    if (str == QLatin1String("polling"))
        return JobState::Polling;
    if (str == QLatin1String("downloading"))
        return JobState::Downloading;
    if (str == QLatin1String("saving"))
        return JobState::Saving;
    if (str == QLatin1String("paused"))
        return JobState::Paused;
    if (str == QLatin1String("partial"))
        return JobState::Partial;
    if (str == QLatin1String("succeeded"))
        return JobState::Succeeded;
    if (str == QLatin1String("failed"))
        return JobState::Failed;
    return std::nullopt;
}

bool isTerminalJobState(JobState state)
{
    return state == JobState::Succeeded || state == JobState::Failed;
}

bool canAutoRetry(const RequestPlan &plan)
{
    if (plan.method == HttpMethod::Post || plan.isPaidSubmit)
        return false;
    return plan.allowAutoRetry;
}

}  // namespace gladmediagen::domain
