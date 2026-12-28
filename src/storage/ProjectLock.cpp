#include "storage/ProjectLock.h"

namespace gladmediagen::storage {

ProjectLock::ProjectLock(const QString &lockFilePath)
    : lockFilePath_(lockFilePath), lockFile_(lockFilePath)
{
    lockFile_.setStaleLockTime(0);
}

ProjectLock::~ProjectLock()
{
    unlock();
}

bool ProjectLock::tryLock(int timeoutMs)
{
    if (lockFile_.isLocked())
        return true;
    return lockFile_.tryLock(timeoutMs);
}

void ProjectLock::unlock()
{
    if (lockFile_.isLocked())
        lockFile_.unlock();
}

bool ProjectLock::isLocked() const
{
    return lockFile_.isLocked();
}

QString ProjectLock::lockFilePath() const
{
    return lockFilePath_;
}

}  // namespace gladmediagen::storage
