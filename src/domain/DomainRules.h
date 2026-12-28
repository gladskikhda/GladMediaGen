#pragma once

#include <QString>
#include <optional>

#include "domain/ChatTypes.h"
#include "domain/TransportTypes.h"

namespace gladmediagen::domain {

QString jobStateToString(JobState state);
std::optional<JobState> jobStateFromString(const QString &str);
bool isTerminalJobState(JobState state);

// Invariant: paid submits and any HTTP POST request must never be retried automatically.
bool canAutoRetry(const RequestPlan &plan);

}  // namespace gladmediagen::domain
