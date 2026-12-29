#include "config/SecretStore.h"

#include <QCoreApplication>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QSet>

namespace gladmediagen::config {

namespace {

thread_local QString g_lastError;
thread_local SecretStore::Status g_lastStatus = SecretStore::Status::Ok;

QMutex g_cacheMutex;
QHash<QString, QString> g_cache;
QSet<QString> g_sessionOnlyIds;
SecretStore::IBackend *g_backendOverride = nullptr;

bool activeAvailable()
{
    return g_backendOverride ? g_backendOverride->isAvailable() : secretStoreBackendAvailable();
}

QString activeBackendName()
{
    return g_backendOverride ? g_backendOverride->backendName() : secretStoreBackendName();
}

SecretStore::Status activeExists(const QString &id)
{
    return g_backendOverride ? g_backendOverride->exists(id) : secretStoreBackendExists(id);
}

SecretStore::Status activeRead(const QString &id, QString *value)
{
    return g_backendOverride ? g_backendOverride->read(id, value) : secretStoreBackendRead(id, value);
}

SecretStore::Status activeWrite(const QString &id, const QString &value)
{
    return g_backendOverride ? g_backendOverride->write(id, value) : secretStoreBackendWrite(id, value);
}

SecretStore::Status activeRemove(const QString &id)
{
    return g_backendOverride ? g_backendOverride->remove(id) : secretStoreBackendRemove(id);
}

}  // namespace

void secretStoreSetError(const QString &message)
{
    g_lastError = message;
}

void SecretStore::setBackendOverrideForTests(IBackend *backend)
{
    QMutexLocker locker(&g_cacheMutex);
    g_backendOverride = backend;
    g_cache.clear();
    g_sessionOnlyIds.clear();
    g_lastError.clear();
    g_lastStatus = Status::Ok;
}

QString SecretStore::backendName()
{
    return activeAvailable() ? activeBackendName() : QString();
}

bool SecretStore::isAvailable()
{
    return activeAvailable();
}

bool SecretStore::exists(const QString &id)
{
    {
        QMutexLocker locker(&g_cacheMutex);
        const auto cached = g_cache.constFind(id);
        if (cached != g_cache.constEnd() && !cached.value().isEmpty())
            return true;
    }
    const Status status = activeExists(id);
    g_lastStatus = status;
    return status == Status::Ok;
}

bool SecretStore::isSessionOnly(const QString &id)
{
    QMutexLocker locker(&g_cacheMutex);
    return g_sessionOnlyIds.contains(id);
}

bool SecretStore::hasAnySessionOnlyKeys()
{
    QMutexLocker locker(&g_cacheMutex);
    return !g_sessionOnlyIds.isEmpty();
}

bool SecretStore::read(const QString &id, QString *value, QString *error)
{
    if (id.isEmpty()) {
        secretStoreSetError(QCoreApplication::translate("SecretStore", "The secret has no name"));
        g_lastStatus = Status::Failed;
        if (error)
            *error = g_lastError;
        return false;
    }

    {
        QMutexLocker locker(&g_cacheMutex);
        const auto cached = g_cache.constFind(id);
        if (cached != g_cache.constEnd()) {
            if (value)
                *value = cached.value();
            secretStoreSetError(QString());
            g_lastStatus = cached.value().isEmpty() ? Status::NotFound : Status::Ok;
            if (error)
                error->clear();
            return !cached.value().isEmpty();
        }
    }

    QString stored;
    const Status status = activeRead(id, &stored);
    g_lastStatus = status;
    if (status != Status::Ok) {
        if (error)
            *error = g_lastError;
        return false;
    }

    {
        QMutexLocker locker(&g_cacheMutex);
        g_cache.insert(id, stored);
        g_sessionOnlyIds.remove(id);
    }
    if (value)
        *value = stored;
    secretStoreSetError(QString());
    if (error)
        error->clear();
    return true;
}

SecretStore::ReadResult SecretStore::read(const QString &id)
{
    ReadResult result;
    read(id, &result.value, &result.error);
    result.status = g_lastStatus;
    return result;
}

bool SecretStore::write(const QString &id, const QString &value)
{
    if (id.isEmpty()) {
        secretStoreSetError(QCoreApplication::translate("SecretStore", "The secret has no name"));
        g_lastStatus = Status::Failed;
        return false;
    }

    const Status status = activeWrite(id, value);
    g_lastStatus = status;

    {
        QMutexLocker locker(&g_cacheMutex);
        g_cache.insert(id, value);
        if (status != Status::Ok)
            g_sessionOnlyIds.insert(id);
        else
            g_sessionOnlyIds.remove(id);
    }

    if (status != Status::Ok)
        return false;

    // Read directly from backend to verify the store persisted a readable item.
    QString readBack;
    const Status back = activeRead(id, &readBack);
    if (back != Status::Ok || readBack != value) {
        {
            QMutexLocker locker(&g_cacheMutex);
            g_sessionOnlyIds.insert(id);
        }
        g_lastStatus = Status::Failed;
        secretStoreSetError(QCoreApplication::translate(
            "SecretStore", "The secret store accepted the key but could not read it back"));
        return false;
    }

    secretStoreSetError(QString());
    return true;
}

bool SecretStore::remove(const QString &id)
{
    if (id.isEmpty()) {
        secretStoreSetError(QCoreApplication::translate("SecretStore", "The secret has no name"));
        g_lastStatus = Status::Failed;
        return false;
    }

    {
        QMutexLocker locker(&g_cacheMutex);
        g_cache.remove(id);
        g_sessionOnlyIds.remove(id);
    }

    const Status status = activeRemove(id);
    g_lastStatus = status;
    if (status != Status::Ok && status != Status::NotFound)
        return false;

    secretStoreSetError(QString());
    return true;
}

bool SecretStore::readFirst(const QStringList &ids, QString *value, QString *error)
{
    for (const QString &id : ids) {
        if (read(id, value, error))
            return true;
    }
    return false;
}

QString SecretStore::lastError()
{
    return g_lastError;
}

SecretStore::Status SecretStore::lastStatus()
{
    return g_lastStatus;
}

void SecretStore::forgetAllCached()
{
    QMutexLocker locker(&g_cacheMutex);
    g_cache.clear();
    g_sessionOnlyIds.clear();
}

}  // namespace gladmediagen::config
