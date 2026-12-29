#include "providers/http/HttpTransport.h"

#include <QEventLoop>
#include <QMetaObject>
#include <QMutexLocker>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSet>
#include <QSslError>
#include <QTimer>
#include <algorithm>

namespace gladmediagen::providers::http {

namespace {

bool containsControlOrLineBreak(const QString &value)
{
    for (const QChar ch : value) {
        if (ch.unicode() <= 0x1F || ch.unicode() == 0x7F)
            return true;
    }
    return false;
}

bool isValidHeaderName(const QString &name)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9-]+$"));
    return !name.isEmpty() && re.match(name).hasMatch();
}

bool isForbiddenCallerHeader(const QString &lowerName, const QString &boundHeaderLower)
{
    static const QSet<QString> forbidden = {
        QStringLiteral("authorization"),
        QStringLiteral("proxy-authorization"),
        QStringLiteral("cookie"),
        QStringLiteral("x-api-key"),
        QStringLiteral("api-key"),
    };
    if (forbidden.contains(lowerName))
        return true;
    if (!boundHeaderLower.isEmpty() && lowerName == boundHeaderLower)
        return true;
    return false;
}

bool isRedirectStatus(int status)
{
    return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

bool isSafeReplyHeader(const QString &lowerName)
{
    static const QSet<QString> safe = {
        QStringLiteral("content-type"),
        QStringLiteral("retry-after"),
        QStringLiteral("content-length"),
        QStringLiteral("x-request-id"),
    };
    return safe.contains(lowerName);
}

QMap<QString, QString> extractSafeHeaders(QNetworkReply *reply)
{
    QMap<QString, QString> out;
    if (!reply)
        return out;
    for (const auto &pair : reply->rawHeaderPairs()) {
        const QString name = QString::fromLatin1(pair.first);
        if (isSafeReplyHeader(name.toLower()))
            out.insert(name, QString::fromLatin1(pair.second));
    }
    return out;
}

}  // namespace

HttpTransport::HttpTransport(HttpTransportOptions options)
    : options_(options)
    , secretReader_([](const QString &credentialRef) {
        return config::SecretStore::read(credentialRef);
    })
{
}

void HttpTransport::setAuthResolver(AuthResolver resolver)
{
    QMutexLocker locker(&mutex_);
    authResolver_ = std::move(resolver);
}

void HttpTransport::registerAuthBinding(const QString &credentialRef, ProviderAuthBinding binding)
{
    QMutexLocker locker(&mutex_);
    bindings_.insert(credentialRef, std::move(binding));
}

void HttpTransport::clearAuthBindings()
{
    QMutexLocker locker(&mutex_);
    bindings_.clear();
}

void HttpTransport::setSecretReader(SecretReader reader)
{
    QMutexLocker locker(&mutex_);
    if (reader) {
        secretReader_ = std::move(reader);
    } else {
        secretReader_ = [](const QString &credentialRef) {
            return config::SecretStore::read(credentialRef);
        };
    }
}

QString HttpTransport::normalizeOrigin(const QUrl &url)
{
    if (!url.isValid())
        return {};
    const QString scheme = url.scheme().toLower();
    if (scheme.isEmpty())
        return {};
    QString host = url.host().toLower();
    if (host.isEmpty())
        return {};
    if (host.contains(QLatin1Char(':')) && !host.startsWith(QLatin1Char('[')))
        host = QStringLiteral("[%1]").arg(host);

    const int port = url.port(-1);
    const bool isDefaultPort = (scheme == QLatin1String("https") && port == 443)
                               || (scheme == QLatin1String("http") && port == 80);
    if (port > 0 && !isDefaultPort)
        return QStringLiteral("%1://%2:%3").arg(scheme, host).arg(port);
    return QStringLiteral("%1://%2").arg(scheme, host);
}

bool HttpTransport::isLoopbackHost(const QString &host)
{
    const QString h = host.trimmed().toLower();
    return h == QLatin1String("127.0.0.1")
           || h == QLatin1String("localhost")
           || h == QLatin1String("::1")
           || h == QLatin1String("[::1]");
}

bool HttpTransport::isSafeRelativePath(const QString &path)
{
    if (path.isEmpty() || !path.startsWith(QLatin1Char('/')) || path.startsWith(QStringLiteral("//")))
        return false;
    if (path.contains(QLatin1Char('\\')) || path.contains(QLatin1Char('#')))
        return false;
    for (const QChar ch : path) {
        if (ch.unicode() <= 0x20 || ch.unicode() == 0x7F)
            return false;
    }

    const int queryPos = path.indexOf(QLatin1Char('?'));
    const QString pathOnly = (queryPos >= 0) ? path.left(queryPos) : path;
    const QString decoded = QUrl::fromPercentEncoding(pathOnly.toUtf8());
    if (decoded.contains(QLatin1Char('\\')) || containsControlOrLineBreak(decoded))
        return false;

    const QStringList segments = decoded.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString &seg : segments) {
        if (seg == QLatin1String(".."))
            return false;
    }
    return true;
}

QString HttpTransport::sanitizeSafeError(QNetworkReply::NetworkError error)
{
    switch (error) {
    case QNetworkReply::ConnectionRefusedError:
        return QStringLiteral("Connection refused by provider host");
    case QNetworkReply::RemoteHostClosedError:
        return QStringLiteral("Remote host closed the connection unexpectedly");
    case QNetworkReply::HostNotFoundError:
        return QStringLiteral("Provider host could not be resolved");
    case QNetworkReply::TimeoutError:
        return QStringLiteral("Network request timed out");
    case QNetworkReply::OperationCanceledError:
        return QStringLiteral("Network operation was canceled");
    case QNetworkReply::SslHandshakeFailedError:
        return QStringLiteral("TLS certificate verification or handshake failed");
    case QNetworkReply::TemporaryNetworkFailureError:
    case QNetworkReply::NetworkSessionFailedError:
        return QStringLiteral("Temporary network failure");
    case QNetworkReply::ProxyConnectionRefusedError:
    case QNetworkReply::ProxyConnectionClosedError:
    case QNetworkReply::ProxyNotFoundError:
    case QNetworkReply::ProxyTimeoutError:
    case QNetworkReply::ProxyAuthenticationRequiredError:
        return QStringLiteral("Proxy error prevented connecting to provider");
    case QNetworkReply::ProtocolUnknownError:
    case QNetworkReply::ProtocolInvalidOperationError:
    case QNetworkReply::ProtocolFailure:
        return QStringLiteral("HTTP protocol error from provider");
    default:
        return QStringLiteral("Network transport error");
    }
}

bool HttpTransport::isAllowedUrl(const QUrl &url) const
{
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty())
        return false;
    const QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("https"))
        return true;
    if (scheme == QLatin1String("http")
        && options_.allowLoopbackHttpForTests
        && isLoopbackHost(url.host())) {
        return true;
    }
    return false;
}

bool HttpTransport::isHostAllowed(const QString &host, const QStringList &allowedHosts) const
{
    const QString normalizedHost = host.trimmed().toLower();
    if (normalizedHost.isEmpty())
        return false;
    for (const QString &entry : allowedHosts) {
        QString candidate = entry.trimmed().toLower();
        if (candidate.startsWith(QLatin1Char('.')))
            candidate.remove(0, 1);
        if (candidate.isEmpty())
            continue;
        if (normalizedHost == candidate
            || normalizedHost.endsWith(QLatin1Char('.') + candidate)) {
            return true;
        }
    }
    return false;
}

std::optional<ProviderAuthBinding> HttpTransport::resolveAuthBinding(const QString &credentialRef) const
{
    AuthResolver resolver;
    std::optional<ProviderAuthBinding> direct;
    {
        QMutexLocker locker(&mutex_);
        resolver = authResolver_;
        if (bindings_.contains(credentialRef))
            direct = bindings_.value(credentialRef);
    }
    if (resolver) {
        if (auto resolved = resolver(credentialRef))
            return resolved;
    }
    return direct;
}

bool HttpTransport::wasAborted(const domain::OperationId &operationId) const
{
    if (operationId.isEmpty())
        return false;
    QMutexLocker locker(&mutex_);
    return abortedOps_.contains(operationId);
}

void HttpTransport::registerActiveReply(const domain::OperationId &operationId, QNetworkReply *reply)
{
    if (operationId.isEmpty())
        return;
    QMutexLocker locker(&mutex_);
    activeReplies_.insert(operationId, reply);
}

void HttpTransport::unregisterActiveReply(const domain::OperationId &operationId)
{
    if (operationId.isEmpty())
        return;
    QMutexLocker locker(&mutex_);
    activeReplies_.remove(operationId);
}

void HttpTransport::clearAbortedFlag(const domain::OperationId &operationId)
{
    if (operationId.isEmpty())
        return;
    QMutexLocker locker(&mutex_);
    abortedOps_.remove(operationId);
}

void HttpTransport::abortLocal(const domain::OperationId &operationId)
{
    if (operationId.isEmpty())
        return;
    QPointer<QNetworkReply> reply;
    {
        QMutexLocker locker(&mutex_);
        abortedOps_.insert(operationId);
        reply = activeReplies_.value(operationId);
    }
    if (reply) {
        QMetaObject::invokeMethod(reply.data(), "abort", Qt::QueuedConnection);
    }
}

domain::Result<domain::TransportReply> HttpTransport::execute(
    const domain::RequestPlan &plan,
    const QString &credentialRef)
{
    struct CleanupGuard {
        HttpTransport *self;
        domain::OperationId opId;
        ~CleanupGuard()
        {
            self->unregisterActiveReply(opId);
            self->clearAbortedFlag(opId);
        }
    } cleanup{this, plan.operationId};

    const QUrl originUrl(plan.origin);
    if (!isAllowedUrl(originUrl)
        || (!originUrl.path().isEmpty() && originUrl.path() != QStringLiteral("/"))
        || originUrl.hasQuery()
        || originUrl.hasFragment()) {
        return domain::Result<domain::TransportReply>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            QStringLiteral("origin"),
            QStringLiteral("Disallowed or insecure provider origin"),
            domain::RetryKind::Never,
        });
    }

    if (!isSafeRelativePath(plan.path)) {
        return domain::Result<domain::TransportReply>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            QStringLiteral("path"),
            QStringLiteral("Unsafe or invalid relative request path"),
            domain::RetryKind::Never,
        });
    }

    const QString originNormalized = normalizeOrigin(originUrl);
    QUrl currentUrl = originUrl.resolved(QUrl(plan.path));
    if (!isAllowedUrl(currentUrl) || normalizeOrigin(currentUrl) != originNormalized) {
        return domain::Result<domain::TransportReply>::failure(domain::Error{
            domain::ErrorCode::PermissionDenied,
            QStringLiteral("path"),
            QStringLiteral("Resolved request URL escapes the configured provider origin"),
            domain::RetryKind::Never,
        });
    }

    std::optional<ProviderAuthBinding> binding;
    QString boundOrigin;
    QString boundHeaderLower;
    QString secretValue;

    if (!credentialRef.isEmpty()) {
        binding = resolveAuthBinding(credentialRef);
        if (!binding.has_value()) {
            return domain::Result<domain::TransportReply>::failure(domain::Error{
                domain::ErrorCode::Credentials,
                QStringLiteral("credentialRef"),
                QStringLiteral("No trusted origin binding found for provider credentials"),
                domain::RetryKind::Never,
            });
        }

        if (binding->auth != domain::AuthKind::None) {
            const QUrl boundUrl(binding->origin);
            if (!isAllowedUrl(boundUrl)) {
                return domain::Result<domain::TransportReply>::failure(domain::Error{
                    domain::ErrorCode::PermissionDenied,
                    QStringLiteral("origin"),
                    QStringLiteral("Credential binding origin is insecure or invalid"),
                    domain::RetryKind::Never,
                });
            }
            boundOrigin = normalizeOrigin(boundUrl);
            if (binding->auth == domain::AuthKind::ApiKeyHeader) {
                if (!isValidHeaderName(binding->headerName)) {
                    return domain::Result<domain::TransportReply>::failure(domain::Error{
                        domain::ErrorCode::Credentials,
                        QStringLiteral("headerName"),
                        QStringLiteral("Invalid API key header name in provider configuration"),
                        domain::RetryKind::Never,
                    });
                }
                boundHeaderLower = binding->headerName.toLower();
            }

            if (boundOrigin != originNormalized) {
                if (plan.isPaidSubmit || plan.method == domain::HttpMethod::Post) {
                    return domain::Result<domain::TransportReply>::failure(domain::Error{
                        domain::ErrorCode::PermissionDenied,
                        QStringLiteral("origin"),
                        QStringLiteral("Refused to send authenticated POST to an untrusted origin"),
                        domain::RetryKind::Never,
                    });
                }
                if (options_.enforceAllowedCdnHostsWhenConfigured
                    && !binding->allowedCdnHosts.isEmpty()
                    && !isHostAllowed(currentUrl.host(), binding->allowedCdnHosts)) {
                    return domain::Result<domain::TransportReply>::failure(domain::Error{
                        domain::ErrorCode::PermissionDenied,
                        QStringLiteral("cdn"),
                        QStringLiteral("Download host is not in the provider allowed CDN list"),
                        domain::RetryKind::Never,
                    });
                }
            } else {
                SecretReader reader;
                {
                    QMutexLocker locker(&mutex_);
                    reader = secretReader_;
                }
                const auto secRes = reader(credentialRef);
                if (secRes.status != config::SecretStore::Status::Ok || secRes.value.isEmpty()) {
                    return domain::Result<domain::TransportReply>::failure(domain::Error{
                        domain::ErrorCode::Credentials,
                        QStringLiteral("credentialRef"),
                        QStringLiteral("Provider API key is missing or unavailable in secret store"),
                        domain::RetryKind::Never,
                    });
                }
                if (containsControlOrLineBreak(secRes.value)) {
                    return domain::Result<domain::TransportReply>::failure(domain::Error{
                        domain::ErrorCode::Credentials,
                        QStringLiteral("credentialRef"),
                        QStringLiteral("Provider API key contains invalid control characters"),
                        domain::RetryKind::Never,
                    });
                }
                secretValue = secRes.value;
            }
        }
    }

    QNetworkAccessManager nam;
    const int timeoutSec = std::max(1, plan.timeoutSec > 0 ? plan.timeoutSec : options_.defaultTimeoutSec);
    int redirectsFollowed = 0;

    while (true) {
        if (wasAborted(plan.operationId)) {
            return domain::Result<domain::TransportReply>::failure(domain::Error{
                domain::ErrorCode::TransportUnknown,
                QStringLiteral("abort"),
                QStringLiteral("Request was canceled locally"),
                domain::RetryKind::UserDecision,
            });
        }

        const QString currentOrigin = normalizeOrigin(currentUrl);
        const bool isBoundOriginHop = !boundOrigin.isEmpty() && currentOrigin == boundOrigin && !secretValue.isEmpty();

        QNetworkRequest request(currentUrl);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);

        // Apply caller headers only after stripping all credential/cookie headers.
        for (auto it = plan.headers.constBegin(); it != plan.headers.constEnd(); ++it) {
            const QString name = it.key().trimmed();
            const QString val = it.value();
            if (!isValidHeaderName(name) || containsControlOrLineBreak(val))
                continue;
            const QString lower = name.toLower();
            if (isForbiddenCallerHeader(lower, boundHeaderLower))
                continue;
            if (plan.method == domain::HttpMethod::Get && lower == QLatin1String("content-type"))
                continue;
            request.setRawHeader(name.toLatin1(), val.toLatin1());
        }

        // Attach credentials strictly when hopping to the exact bound provider origin.
        if (isBoundOriginHop && binding.has_value()) {
            if (binding->auth == domain::AuthKind::Bearer) {
                request.setRawHeader(
                    QByteArrayLiteral("Authorization"),
                    QByteArrayLiteral("Bearer ") + secretValue.toUtf8());
            } else if (binding->auth == domain::AuthKind::ApiKeyHeader) {
                request.setRawHeader(
                    binding->headerName.toLatin1(),
                    secretValue.toUtf8());
            }
        }

        QNetworkReply *reply = nullptr;
        if (plan.method == domain::HttpMethod::Post)
            reply = nam.post(request, plan.body);
        else
            reply = nam.get(request);

        registerActiveReply(plan.operationId, reply);

        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);

        bool timedOut = false;
        bool sslFailed = false;
        bool sizeExceeded = false;
        QByteArray body;

        QObject::connect(&timer, &QTimer::timeout, reply, [&]() {
            timedOut = true;
            reply->abort();
        });

        QObject::connect(reply, &QNetworkReply::sslErrors, reply, [&](const QList<QSslError> &) {
            // Strict TLS: never ignore SSL errors.
            sslFailed = true;
            reply->abort();
        });

        QObject::connect(reply, &QNetworkReply::metaDataChanged, reply, [&]() {
            const QVariant lenVar = reply->header(QNetworkRequest::ContentLengthHeader);
            if (lenVar.isValid()) {
                bool ok = false;
                const qint64 contentLen = lenVar.toLongLong(&ok);
                if (ok && contentLen > options_.maxResponseBytes) {
                    sizeExceeded = true;
                    reply->abort();
                }
            }
        });

        QObject::connect(reply, &QNetworkReply::readyRead, reply, [&]() {
            if (sizeExceeded)
                return;
            const QByteArray chunk = reply->readAll();
            if (chunk.isEmpty())
                return;
            if (static_cast<qint64>(body.size()) + static_cast<qint64>(chunk.size()) > options_.maxResponseBytes) {
                sizeExceeded = true;
                body.clear();
                reply->abort();
                return;
            }
            body.append(chunk);
        });

        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);

        if (wasAborted(plan.operationId)) {
            reply->abort();
        } else {
            timer.start(timeoutSec * 1000);
            loop.exec();
        }
        timer.stop();

        if (!sizeExceeded && reply->bytesAvailable() > 0) {
            const QByteArray tail = reply->readAll();
            if (static_cast<qint64>(body.size()) + static_cast<qint64>(tail.size()) > options_.maxResponseBytes) {
                sizeExceeded = true;
                body.clear();
            } else {
                body.append(tail);
            }
        }

        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError netErr = reply->error();
        const QMap<QString, QString> safeHeaders = extractSafeHeaders(reply);
        const QString locationHeader = QString::fromUtf8(reply->rawHeader(QByteArrayLiteral("Location"))).trimmed();

        unregisterActiveReply(plan.operationId);
        reply->deleteLater();

        if (sslFailed || netErr == QNetworkReply::SslHandshakeFailedError) {
            return domain::Result<domain::TransportReply>::failure(domain::Error{
                domain::ErrorCode::Credentials,
                QStringLiteral("tls"),
                QStringLiteral("TLS certificate verification failed; connection aborted"),
                domain::RetryKind::Never,
            });
        }

        if (sizeExceeded) {
            return domain::Result<domain::TransportReply>::failure(domain::Error{
                domain::ErrorCode::InvalidMedia,
                QStringLiteral("response"),
                QStringLiteral("Provider response exceeded maximum allowed size"),
                domain::RetryKind::Never,
            });
        }

        if (timedOut) {
            return domain::Result<domain::TransportReply>::success(domain::TransportReply{
                0,
                {},
                {},
                std::nullopt,
                true,
            });
        }

        if (wasAborted(plan.operationId)) {
            return domain::Result<domain::TransportReply>::failure(domain::Error{
                domain::ErrorCode::TransportUnknown,
                QStringLiteral("abort"),
                QStringLiteral("Request was canceled locally"),
                domain::RetryKind::UserDecision,
            });
        }

        if (httpStatus > 0 && isRedirectStatus(httpStatus)) {
            if (plan.method == domain::HttpMethod::Post || plan.isPaidSubmit) {
                return domain::Result<domain::TransportReply>::failure(domain::Error{
                    domain::ErrorCode::TransportUnknown,
                    QStringLiteral("redirect"),
                    QStringLiteral("Refused to follow redirect on paid POST request"),
                    domain::RetryKind::UserDecision,
                });
            }

            if (redirectsFollowed >= options_.maxRedirects) {
                return domain::Result<domain::TransportReply>::failure(domain::Error{
                    domain::ErrorCode::TransportUnknown,
                    QStringLiteral("redirect"),
                    QStringLiteral("Too many redirects while fetching resource"),
                    domain::RetryKind::Never,
                });
            }

            if (locationHeader.isEmpty() || containsControlOrLineBreak(locationHeader)) {
                return domain::Result<domain::TransportReply>::failure(domain::Error{
                    domain::ErrorCode::TransportUnknown,
                    QStringLiteral("redirect"),
                    QStringLiteral("Redirect response did not contain a valid Location header"),
                    domain::RetryKind::Never,
                });
            }

            const QUrl nextUrl = currentUrl.resolved(QUrl(locationHeader));
            const bool isDowngrade = currentUrl.scheme().compare(QLatin1String("https"), Qt::CaseInsensitive) == 0
                                     && nextUrl.scheme().compare(QLatin1String("http"), Qt::CaseInsensitive) == 0;
            if (!isAllowedUrl(nextUrl) || (isDowngrade && !isLoopbackHost(nextUrl.host()))) {
                return domain::Result<domain::TransportReply>::failure(domain::Error{
                    domain::ErrorCode::PermissionDenied,
                    QStringLiteral("redirect"),
                    QStringLiteral("Redirect target uses an insecure or disallowed URL scheme"),
                    domain::RetryKind::Never,
                });
            }

            const QString nextOrigin = normalizeOrigin(nextUrl);
            if (nextOrigin != boundOrigin
                && binding.has_value()
                && options_.enforceAllowedCdnHostsWhenConfigured
                && !binding->allowedCdnHosts.isEmpty()
                && !isHostAllowed(nextUrl.host(), binding->allowedCdnHosts)) {
                return domain::Result<domain::TransportReply>::failure(domain::Error{
                    domain::ErrorCode::PermissionDenied,
                    QStringLiteral("redirect"),
                    QStringLiteral("Redirect target host is not in the allowed CDN list"),
                    domain::RetryKind::Never,
                });
            }

            currentUrl = nextUrl;
            ++redirectsFollowed;
            continue;
        }

        if (httpStatus > 0) {
            return domain::Result<domain::TransportReply>::success(domain::TransportReply{
                httpStatus,
                safeHeaders,
                body,
                std::nullopt,
                false,
            });
        }

        // Network failure before receiving any HTTP status.
        // Never leak raw reply->errorString() (it may contain signed URLs or query strings).
        return domain::Result<domain::TransportReply>::failure(domain::Error{
            domain::ErrorCode::TransportUnknown,
            QStringLiteral("network"),
            sanitizeSafeError(netErr),
            plan.isPaidSubmit ? domain::RetryKind::UserDecision : domain::RetryKind::ReadOnly,
        });
    }
}

}  // namespace gladmediagen::providers::http
