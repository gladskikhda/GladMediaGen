#include <QFutureWatcher>
#include <QHash>
#include <QHostAddress>
#include <QMap>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QTimer>
#include <QtConcurrent>
#include <atomic>
#include <functional>

#include "config/SecretStore.h"
#include "providers/http/HttpTransport.h"

using namespace gladmediagen;
using providers::http::HttpTransport;
using providers::http::HttpTransportOptions;
using providers::http::ProviderAuthBinding;

namespace {

class FakeSecretBackend final : public config::SecretStore::IBackend {
public:
    QHash<QString, QString> items;
    bool isAvailable() override { return true; }
    QString backendName() override { return QStringLiteral("FakeKeychain"); }
    config::SecretStore::Status exists(const QString &id) override
    {
        return items.contains(id) ? config::SecretStore::Status::Ok : config::SecretStore::Status::NotFound;
    }
    config::SecretStore::Status read(const QString &id, QString *value) override
    {
        if (!items.contains(id))
            return config::SecretStore::Status::NotFound;
        if (value)
            *value = items.value(id);
        return config::SecretStore::Status::Ok;
    }
    config::SecretStore::Status write(const QString &id, const QString &value) override
    {
        items.insert(id, value);
        return config::SecretStore::Status::Ok;
    }
    config::SecretStore::Status remove(const QString &id) override
    {
        items.remove(id);
        return config::SecretStore::Status::Ok;
    }
};

struct CapturedRequest {
    QString requestLine;
    QMap<QString, QString> lowerHeaders;
    QByteArray body;
};

struct MiniHttpServer {
    QTcpServer server;
    QList<CapturedRequest> requests;
    std::function<QByteArray(const CapturedRequest &req, QTcpSocket *sock)> handler;

    bool start()
    {
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this]() {
            while (QTcpSocket *sock = server.nextPendingConnection()) {
                auto buf = std::make_shared<QByteArray>();
                auto handled = std::make_shared<bool>(false);
                QObject::connect(sock, &QTcpSocket::readyRead, sock, [this, sock, buf, handled]() {
                    if (*handled)
                        return;
                    buf->append(sock->readAll());
                    const int hdrEnd = buf->indexOf("\r\n\r\n");
                    if (hdrEnd < 0)
                        return;

                    const QByteArray hdrPart = buf->left(hdrEnd);
                    const QList<QByteArray> lines = hdrPart.split('\n');
                    CapturedRequest req;
                    if (!lines.isEmpty())
                        req.requestLine = QString::fromLatin1(lines[0]).trimmed();
                    int contentLength = 0;
                    for (int i = 1; i < lines.size(); ++i) {
                        const QByteArray line = lines[i].trimmed();
                        const int colon = line.indexOf(':');
                        if (colon > 0) {
                            const QString k = QString::fromLatin1(line.left(colon)).trimmed().toLower();
                            const QString v = QString::fromLatin1(line.mid(colon + 1)).trimmed();
                            req.lowerHeaders.insert(k, v);
                            if (k == QLatin1String("content-length"))
                                contentLength = v.toInt();
                        }
                    }

                    const int bodyStart = hdrEnd + 4;
                    if (buf->size() - bodyStart < contentLength)
                        return;
                    req.body = buf->mid(bodyStart, contentLength);
                    *handled = true;
                    requests.append(req);

                    if (handler) {
                        const QByteArray resp = handler(req, sock);
                        if (!resp.isEmpty()) {
                            sock->write(resp);
                            sock->flush();
                            sock->disconnectFromHost();
                        }
                    }
                });
                QObject::connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
            }
        });
        return server.listen(QHostAddress::LocalHost, 0);
    }

    QString origin() const
    {
        return QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
    }

    int port() const { return server.serverPort(); }
};

QByteArray httpResponse(
    int status,
    const QByteArray &reason,
    const QList<QPair<QByteArray, QByteArray>> &headers,
    const QByteArray &body = {})
{
    QByteArray out = "HTTP/1.1 " + QByteArray::number(status) + " " + reason + "\r\n";
    for (const auto &h : headers)
        out += h.first + ": " + h.second + "\r\n";
    out += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    out += "Connection: close\r\n\r\n";
    out += body;
    return out;
}

template <typename T>
T runOffMainThread(std::function<T()> work)
{
    QFuture<T> fut = QtConcurrent::run(std::move(work));
    QFutureWatcher<T> watcher;
    QEventLoop loop;
    QObject::connect(&watcher, &QFutureWatcher<T>::finished, &loop, &QEventLoop::quit);
    watcher.setFuture(fut);
    if (!fut.isFinished())
        loop.exec();
    return fut.result();
}

}  // namespace

class TestHttpTransport : public QObject {
    Q_OBJECT

private:
    FakeSecretBackend backend_;

private slots:
    void initTestCase()
    {
        config::SecretStore::setBackendOverrideForTests(&backend_);
    }

    void cleanupTestCase()
    {
        config::SecretStore::setBackendOverrideForTests(nullptr);
    }

    void init()
    {
        backend_.items.clear();
    }

    void testPlainHttpRejectedWhenTestFlagOff()
    {
        MiniHttpServer srv;
        QVERIFY(srv.start());
        srv.handler = [](const CapturedRequest &, QTcpSocket *) {
            return httpResponse(200, "OK", {{"Content-Type", "application/json"}}, "{\"ok\":true}");
        };

        HttpTransportOptions opts;
        opts.allowLoopbackHttpForTests = false;
        HttpTransport transport(opts);

        domain::RequestPlan plan;
        plan.operationId = QStringLiteral("op-http-blocked");
        plan.method = domain::HttpMethod::Get;
        plan.origin = srv.origin();
        plan.path = QStringLiteral("/ping");

        const auto res = runOffMainThread<domain::Result<domain::TransportReply>>([&]() {
            return transport.execute(plan, {});
        });
        QVERIFY(!res.ok());
        QCOMPARE(res.error().code, domain::ErrorCode::PermissionDenied);
        QCOMPARE(srv.requests.size(), 0);
    }

    void testAuthHeadersSentOnlyOnMatchingOrigin()
    {
        const QString canary = QStringLiteral("CANARY_SECRET_BEARER_918273");
        backend_.items.insert(QStringLiteral("provider:kodik"), canary);

        MiniHttpServer srvA;
        MiniHttpServer srvB;
        QVERIFY(srvA.start());
        QVERIFY(srvB.start());
        srvA.handler = [](const CapturedRequest &, QTcpSocket *) {
            return httpResponse(200, "OK", {{"Content-Type", "application/json"}}, "{\"ok\":true}");
        };
        srvB.handler = [](const CapturedRequest &, QTcpSocket *) {
            return httpResponse(200, "OK", {{"Content-Type", "application/json"}}, "{\"ok\":true}");
        };

        HttpTransportOptions opts;
        opts.allowLoopbackHttpForTests = true;
        HttpTransport transport(opts);
        transport.registerAuthBinding(
            QStringLiteral("provider:kodik"),
            ProviderAuthBinding{srvA.origin(), domain::AuthKind::Bearer, {}, {}});

        // Matching origin receives Bearer header.
        domain::RequestPlan okPlan;
        okPlan.operationId = QStringLiteral("op-auth-ok");
        okPlan.method = domain::HttpMethod::Post;
        okPlan.origin = srvA.origin();
        okPlan.path = QStringLiteral("/v1/images/generations");
        okPlan.headers.insert(QStringLiteral("Content-Type"), QStringLiteral("application/json"));
        okPlan.headers.insert(QStringLiteral("Authorization"), QStringLiteral("Bearer SPOOFED"));
        okPlan.body = QByteArrayLiteral("{}");
        okPlan.isPaidSubmit = true;

        const auto okRes = runOffMainThread<domain::Result<domain::TransportReply>>([&]() {
            return transport.execute(okPlan, QStringLiteral("provider:kodik"));
        });
        QVERIFY(okRes.ok());
        QCOMPARE(okRes.value().httpStatus, 200);
        QCOMPARE(srvA.requests.size(), 1);
        QCOMPARE(
            srvA.requests[0].lowerHeaders.value(QStringLiteral("authorization")),
            QStringLiteral("Bearer %1").arg(canary));

        // Mismatched origin on paid POST is refused with 0 connections.
        domain::RequestPlan badPlan = okPlan;
        badPlan.operationId = QStringLiteral("op-auth-bad");
        badPlan.origin = srvB.origin();
        const auto badRes = runOffMainThread<domain::Result<domain::TransportReply>>([&]() {
            return transport.execute(badPlan, QStringLiteral("provider:kodik"));
        });
        QVERIFY(!badRes.ok());
        QCOMPARE(badRes.error().code, domain::ErrorCode::PermissionDenied);
        QCOMPARE(srvB.requests.size(), 0);
        QVERIFY(!badRes.error().safeMessage.contains(canary));

        // ApiKeyHeader binding also works on exact matching origin.
        const QString apiKeyCanary = QStringLiteral("CANARY_CUSTOM_HEADER_445566");
        backend_.items.insert(QStringLiteral("provider:hdr"), apiKeyCanary);
        transport.registerAuthBinding(
            QStringLiteral("provider:hdr"),
            ProviderAuthBinding{srvA.origin(), domain::AuthKind::ApiKeyHeader, QStringLiteral("X-Kodik-Key"), {}});

        domain::RequestPlan hdrPlan = okPlan;
        hdrPlan.operationId = QStringLiteral("op-hdr-ok");
        hdrPlan.headers.insert(QStringLiteral("X-Kodik-Key"), QStringLiteral("SPOOFED"));
        const auto hdrRes = runOffMainThread<domain::Result<domain::TransportReply>>([&]() {
            return transport.execute(hdrPlan, QStringLiteral("provider:hdr"));
        });
        QVERIFY(hdrRes.ok());
        QCOMPARE(srvA.requests.size(), 2);
        QCOMPARE(srvA.requests[1].lowerHeaders.value(QStringLiteral("x-kodik-key")), apiKeyCanary);
    }

    void testGetRedirectStripsAuthorizationAndApiKeyHeaders()
    {
        const QString canary = QStringLiteral("CANARY_REDIRECT_TOKEN_778899");
        backend_.items.insert(QStringLiteral("provider:redir"), canary);

        MiniHttpServer srvApi;
        MiniHttpServer srvCdn;
        QVERIFY(srvApi.start());
        QVERIFY(srvCdn.start());

        srvApi.handler = [&srvCdn](const CapturedRequest &, QTcpSocket *) {
            const QByteArray loc = (srvCdn.origin() + QStringLiteral("/cdn/file.mp4")).toUtf8();
            return httpResponse(302, "Found", {{"Location", loc}});
        };
        srvCdn.handler = [](const CapturedRequest &, QTcpSocket *) {
            return httpResponse(200, "OK", {{"Content-Type", "video/mp4"}}, "MP4DATA");
        };

        HttpTransportOptions opts;
        opts.allowLoopbackHttpForTests = true;
        HttpTransport transport(opts);
        transport.registerAuthBinding(
            QStringLiteral("provider:redir"),
            ProviderAuthBinding{srvApi.origin(), domain::AuthKind::Bearer, {}, {}});

        domain::RequestPlan plan;
        plan.operationId = QStringLiteral("op-redir-get");
        plan.method = domain::HttpMethod::Get;
        plan.origin = srvApi.origin();
        plan.path = QStringLiteral("/v1/videos/job-1/content");

        const auto res = runOffMainThread<domain::Result<domain::TransportReply>>([&]() {
            return transport.execute(plan, QStringLiteral("provider:redir"));
        });
        QVERIFY(res.ok());
        QCOMPARE(res.value().httpStatus, 200);
        QCOMPARE(res.value().body, QByteArrayLiteral("MP4DATA"));

        QCOMPARE(srvApi.requests.size(), 1);
        QCOMPARE(
            srvApi.requests[0].lowerHeaders.value(QStringLiteral("authorization")),
            QStringLiteral("Bearer %1").arg(canary));

        QCOMPARE(srvCdn.requests.size(), 1);
        QVERIFY(!srvCdn.requests[0].lowerHeaders.contains(QStringLiteral("authorization")));
        QVERIFY(!srvCdn.requests[0].lowerHeaders.contains(QStringLiteral("x-api-key")));
        QVERIFY(!srvCdn.requests[0].lowerHeaders.contains(QStringLiteral("cookie")));
    }

    void testGetRedirectBlockedWhenHostNotInAllowedCdnList()
    {
        backend_.items.insert(QStringLiteral("provider:cdn"), QStringLiteral("CANARY_CDN_KEY"));

        MiniHttpServer srvApi;
        MiniHttpServer srvEvil;
        QVERIFY(srvApi.start());
        QVERIFY(srvEvil.start());

        srvApi.handler = [&srvEvil](const CapturedRequest &, QTcpSocket *) {
            const QByteArray loc = (srvEvil.origin() + QStringLiteral("/evil.mp4")).toUtf8();
            return httpResponse(302, "Found", {{"Location", loc}});
        };
        srvEvil.handler = [](const CapturedRequest &, QTcpSocket *) {
            return httpResponse(200, "OK", {{"Content-Type", "video/mp4"}}, "BAD");
        };

        HttpTransportOptions opts;
        opts.allowLoopbackHttpForTests = true;
        HttpTransport transport(opts);
        transport.registerAuthBinding(
            QStringLiteral("provider:cdn"),
            ProviderAuthBinding{
                srvApi.origin(),
                domain::AuthKind::Bearer,
                {},
                {QStringLiteral("cdn.trusted.example")},
            });

        domain::RequestPlan plan;
        plan.operationId = QStringLiteral("op-redir-cdn-block");
        plan.method = domain::HttpMethod::Get;
        plan.origin = srvApi.origin();
        plan.path = QStringLiteral("/v1/videos/job-1/content");

        const auto res = runOffMainThread<domain::Result<domain::TransportReply>>([&]() {
            return transport.execute(plan, QStringLiteral("provider:cdn"));
        });
        QVERIFY(!res.ok());
        QCOMPARE(res.error().code, domain::ErrorCode::PermissionDenied);
        QCOMPARE(srvApi.requests.size(), 1);
        QCOMPARE(srvEvil.requests.size(), 0);
    }

    void testPaidPostRedirectNeverFollowed()
    {
        backend_.items.insert(QStringLiteral("provider:post"), QStringLiteral("CANARY_POST_KEY"));

        MiniHttpServer srvApi;
        MiniHttpServer srvOther;
        QVERIFY(srvApi.start());
        QVERIFY(srvOther.start());

        srvApi.handler = [&srvOther](const CapturedRequest &, QTcpSocket *) {
            const QByteArray loc = (srvOther.origin() + QStringLiteral("/v1/videos")).toUtf8();
            return httpResponse(307, "Temporary Redirect", {{"Location", loc}});
        };

        HttpTransportOptions opts;
        opts.allowLoopbackHttpForTests = true;
        HttpTransport transport(opts);
        transport.registerAuthBinding(
            QStringLiteral("provider:post"),
            ProviderAuthBinding{srvApi.origin(), domain::AuthKind::Bearer, {}, {}});

        domain::RequestPlan plan;
        plan.operationId = QStringLiteral("op-post-redir");
        plan.method = domain::HttpMethod::Post;
        plan.origin = srvApi.origin();
        plan.path = QStringLiteral("/v1/videos");
        plan.headers.insert(QStringLiteral("Content-Type"), QStringLiteral("application/json"));
        plan.body = QByteArrayLiteral("{\"prompt\":\"x\"}");
        plan.isPaidSubmit = true;

        const auto res = runOffMainThread<domain::Result<domain::TransportReply>>([&]() {
            return transport.execute(plan, QStringLiteral("provider:post"));
        });
        QVERIFY(!res.ok());
        QCOMPARE(res.error().code, domain::ErrorCode::TransportUnknown);
        QCOMPARE(res.error().retryKind, domain::RetryKind::UserDecision);
        QCOMPARE(srvApi.requests.size(), 1);
        QCOMPARE(srvOther.requests.size(), 0);
    }

    void testTimeoutReturnsTimedOutReply()
    {
        MiniHttpServer srv;
        QVERIFY(srv.start());
        // Intentionally never responds.
        srv.handler = [](const CapturedRequest &, QTcpSocket *) { return QByteArray{}; };

        HttpTransportOptions opts;
        opts.allowLoopbackHttpForTests = true;
        HttpTransport transport(opts);

        domain::RequestPlan plan;
        plan.operationId = QStringLiteral("op-timeout");
        plan.method = domain::HttpMethod::Post;
        plan.origin = srv.origin();
        plan.path = QStringLiteral("/slow");
        plan.timeoutSec = 1;
        plan.isPaidSubmit = true;

        const auto res = runOffMainThread<domain::Result<domain::TransportReply>>([&]() {
            return transport.execute(plan, {});
        });
        QVERIFY(res.ok());
        QVERIFY(res.value().timedOut);
        QCOMPARE(srv.requests.size(), 1);
    }

    void testAbortLocalCancelsInFlightRequest()
    {
        MiniHttpServer srv;
        QVERIFY(srv.start());
        std::atomic<bool> arrived{false};
        srv.handler = [&arrived](const CapturedRequest &, QTcpSocket *) {
            arrived.store(true);
            return QByteArray{};
        };

        HttpTransportOptions opts;
        opts.allowLoopbackHttpForTests = true;
        HttpTransport transport(opts);

        domain::RequestPlan plan;
        plan.operationId = QStringLiteral("op-abort-me");
        plan.method = domain::HttpMethod::Get;
        plan.origin = srv.origin();
        plan.path = QStringLiteral("/hang");
        plan.timeoutSec = 30;

        QFuture<domain::Result<domain::TransportReply>> fut = QtConcurrent::run([&]() {
            return transport.execute(plan, {});
        });
        QFutureWatcher<domain::Result<domain::TransportReply>> watcher;
        QEventLoop loop;
        connect(&watcher, &QFutureWatcher<domain::Result<domain::TransportReply>>::finished, &loop, &QEventLoop::quit);
        watcher.setFuture(fut);

        QTRY_VERIFY_WITH_TIMEOUT(arrived.load(), 3000);
        transport.abortLocal(plan.operationId);

        QTimer safety;
        safety.setSingleShot(true);
        connect(&safety, &QTimer::timeout, &loop, &QEventLoop::quit);
        safety.start(5000);
        if (!fut.isFinished())
            loop.exec();
        QVERIFY(fut.isFinished());

        const auto res = fut.result();
        QVERIFY(!res.ok());
        QCOMPARE(res.error().code, domain::ErrorCode::TransportUnknown);
    }

    void testMaxResponseBytesAbortsOversizedReply()
    {
        MiniHttpServer srv;
        QVERIFY(srv.start());
        srv.handler = [](const CapturedRequest &, QTcpSocket *) {
            return httpResponse(
                200,
                "OK",
                {{"Content-Type", "application/octet-stream"}},
                QByteArray(4096, 'A'));
        };

        HttpTransportOptions opts;
        opts.allowLoopbackHttpForTests = true;
        opts.maxResponseBytes = 512;
        HttpTransport transport(opts);

        domain::RequestPlan plan;
        plan.operationId = QStringLiteral("op-too-big");
        plan.method = domain::HttpMethod::Get;
        plan.origin = srv.origin();
        plan.path = QStringLiteral("/huge");

        const auto res = runOffMainThread<domain::Result<domain::TransportReply>>([&]() {
            return transport.execute(plan, {});
        });
        QVERIFY(!res.ok());
        QCOMPARE(res.error().code, domain::ErrorCode::InvalidMedia);
    }

    void testErrorMessagesNeverLeakSecretsOrSignedUrls()
    {
        const QString secretCanary = QStringLiteral("CANARY_ERR_SECRET_123");
        const QString sigCanary = QStringLiteral("SUPER_SIGNED_TOKEN_XYZ");
        backend_.items.insert(QStringLiteral("provider:leak"), secretCanary);

        MiniHttpServer srv;
        QVERIFY(srv.start());
        // Close socket immediately without HTTP status to trigger network error path.
        srv.handler = [](const CapturedRequest &, QTcpSocket *sock) {
            sock->abort();
            return QByteArray{};
        };

        HttpTransportOptions opts;
        opts.allowLoopbackHttpForTests = true;
        HttpTransport transport(opts);
        transport.registerAuthBinding(
            QStringLiteral("provider:leak"),
            ProviderAuthBinding{srv.origin(), domain::AuthKind::Bearer, {}, {}});

        domain::RequestPlan plan;
        plan.operationId = QStringLiteral("op-leak-check");
        plan.method = domain::HttpMethod::Get;
        plan.origin = srv.origin();
        plan.path = QStringLiteral("/asset?sig=%1").arg(sigCanary);

        const auto res = runOffMainThread<domain::Result<domain::TransportReply>>([&]() {
            return transport.execute(plan, QStringLiteral("provider:leak"));
        });
        QVERIFY(!res.ok());
        QVERIFY(!res.error().safeMessage.contains(secretCanary));
        QVERIFY(!res.error().safeMessage.contains(sigCanary));
    }

    void testTlsHandshakeFailureAbortsWithoutSendingAuthOrBody()
    {
        const QString secretCanary = QStringLiteral("CANARY_TLS_SECRET_999");
        backend_.items.insert(QStringLiteral("provider:tls"), secretCanary);

        QTcpServer plainTcpSrv;
        QVERIFY(plainTcpSrv.listen(QHostAddress::LocalHost, 0));
        QByteArray receivedRaw;
        QObject::connect(&plainTcpSrv, &QTcpServer::newConnection, &plainTcpSrv, [&]() {
            while (QTcpSocket *sock = plainTcpSrv.nextPendingConnection()) {
                QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, &receivedRaw]() {
                    receivedRaw.append(sock->readAll());
                    sock->write("NOT_A_TLS_HANDSHAKE\r\n");
                    sock->flush();
                    sock->disconnectFromHost();
                });
                QObject::connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
            }
        });

        const QString httpsOrigin = QStringLiteral("https://127.0.0.1:%1").arg(plainTcpSrv.serverPort());
        HttpTransport transport(HttpTransportOptions{});
        transport.registerAuthBinding(
            QStringLiteral("provider:tls"),
            ProviderAuthBinding{httpsOrigin, domain::AuthKind::Bearer, {}, {}});

        domain::RequestPlan plan;
        plan.operationId = QStringLiteral("op-tls-fail");
        plan.method = domain::HttpMethod::Post;
        plan.origin = httpsOrigin;
        plan.path = QStringLiteral("/v1/images/generations");
        plan.headers.insert(QStringLiteral("Content-Type"), QStringLiteral("application/json"));
        plan.body = QByteArrayLiteral("{\"prompt\":\"PRIVATE_PROMPT_CANARY\"}");
        plan.timeoutSec = 5;
        plan.isPaidSubmit = true;

        const auto res = runOffMainThread<domain::Result<domain::TransportReply>>([&]() {
            return transport.execute(plan, QStringLiteral("provider:tls"));
        });
        QVERIFY(!res.ok());
        QVERIFY(res.error().code == domain::ErrorCode::Credentials
                || res.error().code == domain::ErrorCode::TransportUnknown);
        QVERIFY(!receivedRaw.contains(secretCanary.toUtf8()));
        QVERIFY(!receivedRaw.contains("PRIVATE_PROMPT_CANARY"));
        QVERIFY(!res.error().safeMessage.contains(secretCanary));
    }
};

QTEST_MAIN(TestHttpTransport)
#include "test_http_transport.moc"
