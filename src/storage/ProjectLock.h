#pragma once

#include <QLockFile>
#include <QString>

namespace gladmediagen::storage {

class ProjectLock {
public:
    explicit ProjectLock(const QString &lockFilePath);
    ~ProjectLock();

    ProjectLock(const ProjectLock &) = delete;
    ProjectLock &operator=(const ProjectLock &) = delete;

    bool tryLock(int timeoutMs = 0);
    void unlock();
    bool isLocked() const;
    QString lockFilePath() const;

private:
    QString lockFilePath_;
    QLockFile lockFile_;
};

}  // namespace gladmediagen::storage
