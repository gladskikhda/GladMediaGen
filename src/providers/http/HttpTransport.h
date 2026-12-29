#pragma once

#include <QHash>
#include <QMutex>
#include <QNetworkReply>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <functional>
#include <optional>

#include "config/SecretStore.h"
#include "domain/CatalogTypes.h"
#include "domain/ports/ITransportPort.h"

namespace gladmediagen::providers::http {

struct ProviderAuthBinding {
    QString origin;
    domain::AuthKind auth = domain::AuthKind::None;
    QString headerName;
    QStringList allowedCdnHosts;
};

struct HttpTransportOptions {
    // Must stay false in production. Allows plain http:// ONLY for loopback
    // hosts (127.0.0.1, localhost, ::1) during local QTcpServer tests.
    bool allowLoopbackHttpForTests = false;
    qint64 maxResponseBytes = 512LL * 1024 * 1024;
    int maxRedirects = 5;
    int defaultTimeoutSec = 30;
    bool enforceAllowedCdnHostsWhenConfigured = true;
};

class HttpTransport final : public domain::ITransportPort {
public:
    using AuthResolver = std::function<std::optional<ProviderAuthBinding>(const QString &credentialRef)>;
    using SecretReader = std::function<config::SecretStore::ReadResult(const QString &credentialRef)>;

    explicit HttpTransport(HttpTransportOptions options = {});

    void setAuthResolver(AuthResolver resolver);
    void registerAuthBinding(const QString &credentialRef, ProviderAuthBinding binding);
    void clearAuthBindings();
    void setSecretReader(SecretReader reader);

    domain::Result<domain::TransportReply> execute(
        const domain::RequestPlan &plan,
        const QString &credentialRef) override;
    void abortLocal(const domain::OperationId &operationId) override;

    static QString normalizeOrigin(const QUrl &url);
    static bool isLoopbackHost(const QString &host);
    static bool isSafeRelativePath(const QString &path);
    static QString sanitizeSafeError(QNetworkReply::NetworkError error);

private:
    bool isAllowedUrl(const QUrl &url) const;
    bool isHostAllowed(const QString &host, const QStringList &allowedHosts) const;
    std::optional<ProviderAuthBinding> resolveAuthBinding(const QString &credentialRef) const;
    bool wasAborted(const domain::OperationId &operationId) const;
    void registerActiveReply(const domain::OperationId &operationId, QNetworkReply *reply);
    void unregisterActiveReply(const domain::OperationId &operationId);
    void clearAbortedFlag(const domain::OperationId &operationId);

    HttpTransportOptions options_;
    mutable QMutex mutex_;
    AuthResolver authResolver_;
    SecretReader secretReader_;
    QHash<QString, ProviderAuthBinding> bindings_;
    QHash<domain::OperationId, QPointer<QNetworkReply>> activeReplies_;
    QSet<domain::OperationId> abortedOps_;
};

}  // namespace gladmediagen::providers::http
