#include <QBuffer>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include "DeterministicIdGenerator.h"
#include "FakeClock.h"
#include "FakeTransport.h"
#include "TempDirGuard.h"
#include "app/jobs/DiagnosticLog.h"
#include "app/jobs/GenerationEngine.h"
#include "catalog/DeclarativeAdapter.h"
#include "catalog/ModelCatalog.h"
#include "catalog/ProfileValidator.h"
#include "config/SecretStore.h"
#include "media/MediaStore.h"
#include "storage/ChatStore.h"
#include "storage/WorkspaceStore.h"

using namespace gladmediagen;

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

QJsonObject loadKodikProfileJson(const QString &filename)
{
    const QString path = QDir(QString::fromUtf8(KODIKROUTER_PROFILES_DIR)).filePath(filename);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

QByteArray syntheticPngBytes()
{
    QImage img(8, 8, QImage::Format_RGB32);
    img.fill(QColor(20, 120, 220));
    QByteArray out;
    QBuffer buf(&out);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    return out;
}

QByteArray syntheticMp4Bytes()
{
    const char ftyp[] = {
        0x00, 0x00, 0x00, 0x18, 'f', 't', 'y', 'p',
        'i', 's', 'o', 'm', 0x00, 0x00, 0x02, 0x00,
        'i', 's', 'o', 'm', 'i', 's', 'o', '2',
        0x00, 0x00, 0x00, 0x08, 'm', 'o', 'o', 'v',
    };
    return QByteArray(ftyp, sizeof(ftyp));
}

struct KodikEnv {
    testsupport::TempDirGuard tmp;
    testsupport::FakeClock clock;
    testsupport::DeterministicIdGenerator ids{QStringLiteral("kr")};
    storage::WorkspaceStore workspace;
    storage::ChatStore chatStore;
    catalog::ModelCatalog modelCatalog;
    media::MediaStore mediaStore;
    catalog::DeclarativeAdapter adapter;
    testsupport::FakeTransport transport;
    app::jobs::DiagnosticLog log;
    QString projectId;
    QString chatId;

    KodikEnv()
        : workspace(tmp.filePath(QStringLiteral("app")), clock, ids)
        , chatStore(workspace, clock)
        , mediaStore(workspace, ids, tmp.filePath(QStringLiteral("cache")))
        , adapter([this](const domain::Asset &a) { return mediaStore.readAssetBytes(a); })
    {
        projectId = workspace.createProject(tmp.filePath(QStringLiteral("projects")), QStringLiteral("Kodik")).value().id;
        chatId = workspace.createChat(projectId, QStringLiteral("Test")).value().id;

        const auto imgProf = catalog::parseAndValidateProfile(loadKodikProfileJson(QStringLiteral("seedream-5-5.json")));
        const auto vidProf = catalog::parseAndValidateProfile(loadKodikProfileJson(QStringLiteral("seedance-2.6.json")));
        if (imgProf.ok())
            modelCatalog.upsertProfile(imgProf.value());
        if (vidProf.ok())
            modelCatalog.upsertProfile(vidProf.value());
    }

    domain::Revision saveImageDraft(const QString &prompt)
    {
        const auto cur = chatStore.loadDraft(chatId);
        domain::Draft d;
        d.prompt = prompt;
        d.providerId = QStringLiteral("kodikrouter");
        d.modelId = QStringLiteral("bytedance-seed/seedream-5-5");
        d.mode = QStringLiteral("text");
        d.values = {
            {QStringLiteral("aspect_ratio"), QStringLiteral("16:9")},
            {QStringLiteral("resolution"), QStringLiteral("2K")},
            {QStringLiteral("output_format"), QStringLiteral("png")},
            {QStringLiteral("n"), 1},
        };
        return chatStore.saveDraft(chatId, cur.value().revision, d).value();
    }

    domain::Revision saveVideoReferenceDraft(const QString &prompt, const QString &fixturePath = {})
    {
        const QString imgPath = fixturePath.isEmpty()
                                    ? QDir(QString::fromUtf8(MEDIA_FIXTURES_DIR)).filePath(QStringLiteral("sample.png"))
                                    : fixturePath;
        const auto asset = mediaStore.ingest(chatId, imgPath);
        const auto cur = chatStore.loadDraft(chatId);
        domain::Draft d;
        d.prompt = prompt;
        d.providerId = QStringLiteral("kodikrouter");
        d.modelId = QStringLiteral("bytedance/seedance-2.6");
        d.mode = QStringLiteral("reference");
        d.bindings.append({QStringLiteral("@image1"), asset.value().id, domain::InputRole::Reference});
        d.values = {
            {QStringLiteral("aspect_ratio"), QStringLiteral("16:9")},
            {QStringLiteral("duration"), 5},
            {QStringLiteral("resolution"), QStringLiteral("720p")},
        };
        return chatStore.saveDraft(chatId, cur.value().revision, d).value();
    }
};

}  // namespace

class TestKodikRouterContracts : public QObject {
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

    void testProfilesValidDisabledAndNoSecrets()
    {
        const QJsonObject imgJson = loadKodikProfileJson(QStringLiteral("seedream-5-5.json"));
        const QJsonObject vidJson = loadKodikProfileJson(QStringLiteral("seedance-2.6.json"));
        QVERIFY(!imgJson.isEmpty());
        QVERIFY(!vidJson.isEmpty());

        QVERIFY(!catalog::containsForbiddenSecretKey(imgJson));
        QVERIFY(!catalog::containsForbiddenSecretKey(vidJson));

        const auto imgRes = catalog::parseAndValidateProfile(imgJson);
        QVERIFY2(imgRes.ok(), qPrintable(imgRes.ok() ? QString() : imgRes.error().safeMessage));
        QVERIFY(!imgRes.value().enabled);
        QCOMPARE(imgRes.value().provider.origin, QStringLiteral("https://api.kodikrouter.ru"));
        QCOMPARE(imgRes.value().provider.auth, domain::AuthKind::Bearer);
        QCOMPARE(imgRes.value().protocol.submitPath, QStringLiteral("/v1/images/generations"));

        const auto vidRes = catalog::parseAndValidateProfile(vidJson);
        QVERIFY2(vidRes.ok(), qPrintable(vidRes.ok() ? QString() : vidRes.error().safeMessage));
        QVERIFY(!vidRes.value().enabled);
        QCOMPARE(vidRes.value().provider.origin, QStringLiteral("https://api.kodikrouter.ru"));
        QCOMPARE(vidRes.value().provider.auth, domain::AuthKind::Bearer);
        QCOMPARE(vidRes.value().protocol.submitPath, QStringLiteral("/v1/videos"));
        QCOMPARE(vidRes.value().protocol.pollPath, QStringLiteral("/v1/videos/{id}"));
        QCOMPARE(vidRes.value().protocol.downloadPath, QStringLiteral("/v1/videos/{id}/content"));
    }

    void testSyncImageBase64SuccessAndOfflineReopen()
    {
        KodikEnv env;
        const domain::Revision rev = env.saveImageDraft(QStringLiteral("Warm studio lamp"));
        app::jobs::GenerationEngine engine(
            env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
            env.adapter, env.transport, env.clock, env.ids, &env.log);

        const QByteArray png = syntheticPngBytes();
        const QByteArray body = QJsonDocument(QJsonObject{
            {QStringLiteral("data"), QJsonArray{
                QJsonObject{{QStringLiteral("b64_json"), QString::fromLatin1(png.toBase64())}},
            }},
        }).toJson(QJsonDocument::Compact);
        env.transport.enqueueHttpReply(200, body, {{QStringLiteral("Content-Type"), QStringLiteral("application/json")}});

        const auto enq = engine.enqueue(env.chatId, rev);
        QVERIFY(enq.ok());
        const auto res = engine.submitJob(enq.value(), QStringLiteral("provider:kodikrouter"));
        QVERIFY(res.ok());
        QCOMPARE(res.value().state, domain::JobState::Succeeded);
        QCOMPARE(res.value().outputs.size(), 1);
        QCOMPARE(env.transport.paidSubmitCallCount(), 1);

        // Verify payload sent matches KodikRouter contract.
        const QJsonObject sent = QJsonDocument::fromJson(env.transport.recordedCalls()[0].plan.body).object();
        QCOMPARE(sent.value(QStringLiteral("model")).toString(), QStringLiteral("bytedance-seed/seedream-5-5"));
        QCOMPARE(sent.value(QStringLiteral("response_format")).toString(), QStringLiteral("b64_json"));
        QCOMPARE(sent.value(QStringLiteral("aspect_ratio")).toString(), QStringLiteral("16:9"));
        QCOMPARE(sent.value(QStringLiteral("resolution")).toString(), QStringLiteral("2K"));
        QCOMPARE(sent.value(QStringLiteral("output_format")).toString(), QStringLiteral("png"));
        QCOMPARE(sent.value(QStringLiteral("n")).toInt(), 1);
        QVERIFY(!sent.contains(QStringLiteral("input_references")));

        // Verify output is readable offline from disk.
        const auto outPath = env.mediaStore.resolveOutputPath(res.value().outputs[0].id);
        QVERIFY(outPath.ok());
        QFile saved(outPath.value());
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), png);
    }

    void testAsyncVideoSubmitPollDownloadSuccess()
    {
        KodikEnv env;
        const domain::Revision rev = env.saveVideoReferenceDraft(QStringLiteral("Gentle waves @image1"));
        app::jobs::GenerationEngine engine(
            env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
            env.adapter, env.transport, env.clock, env.ids, &env.log);

        const QByteArray mp4 = syntheticMp4Bytes();
        env.transport.enqueueHttpReply(
            202,
            QJsonDocument(QJsonObject{
                {QStringLiteral("id"), QStringLiteral("vid-job-42")},
                {QStringLiteral("status"), QStringLiteral("queued")},
            }).toJson(QJsonDocument::Compact));
        env.transport.enqueueHttpReply(
            200,
            QJsonDocument(QJsonObject{
                {QStringLiteral("id"), QStringLiteral("vid-job-42")},
                {QStringLiteral("status"), QStringLiteral("processing")},
            }).toJson(QJsonDocument::Compact));
        env.transport.enqueueHttpReply(
            200,
            QJsonDocument(QJsonObject{
                {QStringLiteral("id"), QStringLiteral("vid-job-42")},
                {QStringLiteral("status"), QStringLiteral("completed")},
            }).toJson(QJsonDocument::Compact));
        env.transport.enqueueHttpReply(
            200,
            mp4,
            {{QStringLiteral("Content-Type"), QStringLiteral("video/mp4")}});

        const auto enq = engine.enqueue(env.chatId, rev);
        QVERIFY(enq.ok());
        const auto sub = engine.submitJob(enq.value(), QStringLiteral("provider:kodikrouter"));
        QVERIFY(sub.ok());
        QCOMPARE(sub.value().state, domain::JobState::Polling);
        QCOMPARE(sub.value().remoteId.value_or(QString()), QStringLiteral("vid-job-42"));

        const auto sent = QJsonDocument::fromJson(env.transport.recordedCalls()[0].plan.body).object();
        QCOMPARE(sent.value(QStringLiteral("model")).toString(), QStringLiteral("bytedance/seedance-2.6"));
        QCOMPARE(sent.value(QStringLiteral("duration")).toInt(), 5);
        QCOMPARE(sent.value(QStringLiteral("resolution")).toString(), QStringLiteral("720p"));
        QVERIFY(sent.contains(QStringLiteral("input_references")));
        QVERIFY(!sent.contains(QStringLiteral("frame_images")));

        const auto p1 = engine.pollOnce(enq.value(), QStringLiteral("provider:kodikrouter"));
        QVERIFY(p1.ok());
        QCOMPARE(p1.value().state, domain::JobState::Polling);

        const auto p2 = engine.pollOnce(enq.value(), QStringLiteral("provider:kodikrouter"));
        QVERIFY(p2.ok());
        QCOMPARE(p2.value().state, domain::JobState::Downloading);

        const auto dl = engine.downloadOutputs(enq.value(), QStringLiteral("provider:kodikrouter"));
        QVERIFY(dl.ok());
        QCOMPARE(dl.value().state, domain::JobState::Succeeded);
        QCOMPARE(dl.value().outputs.size(), 1);
        QCOMPARE(env.transport.paidSubmitCallCount(), 1);
        QCOMPARE(env.transport.recordedCalls()[1].plan.path, QStringLiteral("/v1/videos/vid-job-42"));
        QCOMPARE(env.transport.recordedCalls()[3].plan.path, QStringLiteral("/v1/videos/vid-job-42/content"));
    }

    void testAuthErrors401And403()
    {
        for (const int code : {401, 403}) {
            KodikEnv env;
            const domain::Revision rev = env.saveImageDraft(QStringLiteral("Auth fail test"));
            app::jobs::GenerationEngine engine(
                env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
                env.adapter, env.transport, env.clock, env.ids, &env.log);
            env.transport.enqueueHttpReply(code, QByteArrayLiteral("{\"error\":\"unauthorized\"}"));

            const auto enq = engine.enqueue(env.chatId, rev);
            QVERIFY(enq.ok());
            const auto res = engine.submitJob(enq.value(), QStringLiteral("provider:kodikrouter"));
            QVERIFY(res.ok());
            QCOMPARE(res.value().state, domain::JobState::Failed);
            QVERIFY(res.value().safeError.has_value());
            QCOMPARE(res.value().safeError->code, domain::ErrorCode::Credentials);
            QCOMPARE(env.transport.paidSubmitCallCount(), 1);
        }
    }

    void testValidationErrors400And422()
    {
        for (const int code : {400, 422}) {
            KodikEnv env;
            const domain::Revision rev = env.saveImageDraft(QStringLiteral("Bad params test"));
            app::jobs::GenerationEngine engine(
                env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
                env.adapter, env.transport, env.clock, env.ids, &env.log);
            env.transport.enqueueHttpReply(code, QByteArrayLiteral("{\"error\":\"invalid parameter\"}"));

            const auto enq = engine.enqueue(env.chatId, rev);
            QVERIFY(enq.ok());
            const auto res = engine.submitJob(enq.value(), QStringLiteral("provider:kodikrouter"));
            QVERIFY(res.ok());
            QCOMPARE(res.value().state, domain::JobState::Failed);
            QVERIFY(res.value().safeError.has_value());
            QCOMPARE(res.value().safeError->code, domain::ErrorCode::ValidationFailed);
            QVERIFY(res.value().safeError->safeMessage.contains(QStringLiteral("HTTP %1").arg(code)));
            QCOMPARE(env.transport.paidSubmitCallCount(), 1);
        }

        // Sanitized provider error message and field must be surfaced without leaking secrets or URLs.
        {
            KodikEnv env;
            const domain::Revision rev = env.saveImageDraft(QStringLiteral("Sanitized error test"));
            app::jobs::GenerationEngine engine(
                env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
                env.adapter, env.transport, env.clock, env.ids, &env.log);
            const QByteArray payload = QJsonDocument(QJsonObject{
                {QStringLiteral("error"), QJsonObject{
                    {QStringLiteral("message"),
                     QStringLiteral("Invalid duration for https://cdn.example/x?sig=SECRET_TOK Bearer sk-BADKEY")},
                    {QStringLiteral("param"), QStringLiteral("duration")},
                }},
            }).toJson(QJsonDocument::Compact);
            env.transport.enqueueHttpReply(400, payload);

            const auto enq = engine.enqueue(env.chatId, rev);
            QVERIFY(enq.ok());
            const auto res = engine.submitJob(enq.value(), QStringLiteral("provider:kodikrouter"));
            QVERIFY(res.ok());
            QCOMPARE(res.value().state, domain::JobState::Failed);
            QVERIFY(res.value().safeError.has_value());
            QCOMPARE(res.value().safeError->code, domain::ErrorCode::ValidationFailed);
            QCOMPARE(res.value().safeError->field.value_or(QString()), QStringLiteral("duration"));
            const QString msg = res.value().safeError->safeMessage;
            QVERIFY2(msg.contains(QStringLiteral("HTTP 400")), qPrintable(msg));
            QVERIFY2(msg.contains(QStringLiteral("Invalid duration")), qPrintable(msg));
            QVERIFY2(!msg.contains(QStringLiteral("SECRET_TOK")), qPrintable(msg));
            QVERIFY2(!msg.contains(QStringLiteral("sk-BADKEY")), qPrintable(msg));
            QVERIFY2(!msg.contains(QStringLiteral("https://cdn.example")), qPrintable(msg));
        }
    }

    void testRateLimit429SubmitAndPollRetryAfter()
    {
        // Submit 429 -> Failed with RateLimit, never auto-retry POST.
        {
            KodikEnv env;
            const domain::Revision rev = env.saveImageDraft(QStringLiteral("Rate limit submit"));
            app::jobs::GenerationEngine engine(
                env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
                env.adapter, env.transport, env.clock, env.ids, &env.log);
            env.transport.enqueueHttpReply(
                429,
                QByteArrayLiteral("{\"error\":\"rate limit\"}"),
                {{QStringLiteral("Retry-After"), QStringLiteral("17")}});

            const auto enq = engine.enqueue(env.chatId, rev);
            QVERIFY(enq.ok());
            const auto res = engine.submitJob(enq.value(), QStringLiteral("provider:kodikrouter"));
            QVERIFY(res.ok());
            QCOMPARE(res.value().state, domain::JobState::Failed);
            QVERIFY(res.value().safeError.has_value());
            QCOMPARE(res.value().safeError->code, domain::ErrorCode::RateLimit);
            QCOMPARE(env.transport.paidSubmitCallCount(), 1);
        }

        // Poll 429 respects Retry-After and pauses after 5 consecutive errors.
        {
            KodikEnv env;
            const domain::Revision rev = env.saveVideoReferenceDraft(QStringLiteral("Rate limit poll @image1"));
            app::jobs::GenerationEngine engine(
                env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
                env.adapter, env.transport, env.clock, env.ids, &env.log);
            env.transport.enqueueHttpReply(
                202,
                QByteArrayLiteral("{\"id\":\"vid-rl\",\"status\":\"pending\"}"));
            for (int i = 0; i < 5; ++i) {
                env.transport.enqueueHttpReply(
                    429,
                    QByteArrayLiteral("{\"error\":\"too many requests\"}"),
                    {{QStringLiteral("Retry-After"), QStringLiteral("17")}});
            }

            const auto enq = engine.enqueue(env.chatId, rev);
            QVERIFY(enq.ok());
            const auto sub = engine.submitJob(enq.value(), QStringLiteral("provider:kodikrouter"));
            QVERIFY(sub.ok());
            QCOMPARE(sub.value().state, domain::JobState::Polling);

            const QDateTime before = env.clock.nowUtc();
            const auto p1 = engine.pollOnce(enq.value(), QStringLiteral("provider:kodikrouter"));
            QVERIFY(p1.ok());
            QCOMPARE(p1.value().state, domain::JobState::Polling);
            QVERIFY(p1.value().nextPollUtc.has_value());
            QCOMPARE(*p1.value().nextPollUtc, before.addSecs(17));

            domain::Job last;
            for (int i = 1; i < 5; ++i) {
                const auto pi = engine.pollOnce(enq.value(), QStringLiteral("provider:kodikrouter"));
                QVERIFY(pi.ok());
                last = pi.value();
            }
            QCOMPARE(last.state, domain::JobState::Paused);
            QVERIFY(last.safeError.has_value());
            QCOMPARE(last.safeError->code, domain::ErrorCode::RateLimit);
            QCOMPARE(env.transport.paidSubmitCallCount(), 1);
        }
    }

    void testPostTimeoutBecomesUnknownWithoutRetry()
    {
        KodikEnv env;
        const domain::Revision rev = env.saveImageDraft(QStringLiteral("Timeout POST"));
        app::jobs::GenerationEngine engine(
            env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
            env.adapter, env.transport, env.clock, env.ids, &env.log);
        env.transport.enqueueTimeout();

        const auto enq = engine.enqueue(env.chatId, rev);
        QVERIFY(enq.ok());
        const auto res = engine.submitJob(enq.value(), QStringLiteral("provider:kodikrouter"));
        QVERIFY(res.ok());
        QCOMPARE(res.value().state, domain::JobState::Unknown);
        QVERIFY(res.value().safeError.has_value());
        QCOMPARE(res.value().safeError->code, domain::ErrorCode::TransportUnknown);
        QCOMPARE(env.transport.paidSubmitCallCount(), 1);

        // Resubmit and auto-resume must be refused.
        QVERIFY(!engine.resume(enq.value()).ok());
        QVERIFY(!engine.submitJob(enq.value(), QStringLiteral("provider:kodikrouter")).ok());
        QCOMPARE(env.transport.paidSubmitCallCount(), 1);
    }

    void testExpiredResult404PollAnd410Download()
    {
        // 404 on poll -> Paused with Expired.
        {
            KodikEnv env;
            const domain::Revision rev = env.saveVideoReferenceDraft(QStringLiteral("Expired poll @image1"));
            app::jobs::GenerationEngine engine(
                env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
                env.adapter, env.transport, env.clock, env.ids, &env.log);
            env.transport.enqueueHttpReply(202, QByteArrayLiteral("{\"id\":\"vid-404\",\"status\":\"pending\"}"));
            env.transport.enqueueHttpReply(404, QByteArrayLiteral("{\"error\":\"not found\"}"));

            const auto enq = engine.enqueue(env.chatId, rev);
            QVERIFY(enq.ok());
            QVERIFY(engine.submitJob(enq.value(), QStringLiteral("provider:kodikrouter")).ok());
            const auto poll = engine.pollOnce(enq.value(), QStringLiteral("provider:kodikrouter"));
            QVERIFY(poll.ok());
            QCOMPARE(poll.value().state, domain::JobState::Paused);
            QVERIFY(poll.value().safeError.has_value());
            QCOMPARE(poll.value().safeError->code, domain::ErrorCode::Expired);
        }

        // 410 on download -> Failed with Expired.
        {
            KodikEnv env;
            const domain::Revision rev = env.saveVideoReferenceDraft(QStringLiteral("Expired dl @image1"));
            app::jobs::GenerationEngine engine(
                env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
                env.adapter, env.transport, env.clock, env.ids, &env.log);
            env.transport.enqueueHttpReply(202, QByteArrayLiteral("{\"id\":\"vid-410\",\"status\":\"pending\"}"));
            env.transport.enqueueHttpReply(200, QByteArrayLiteral("{\"id\":\"vid-410\",\"status\":\"completed\"}"));
            env.transport.enqueueHttpReply(410, QByteArrayLiteral("{\"error\":\"gone\"}"));

            const auto enq = engine.enqueue(env.chatId, rev);
            QVERIFY(enq.ok());
            QVERIFY(engine.submitJob(enq.value(), QStringLiteral("provider:kodikrouter")).ok());
            QCOMPARE(engine.pollOnce(enq.value(), QStringLiteral("provider:kodikrouter")).value().state,
                     domain::JobState::Downloading);
            const auto dl = engine.downloadOutputs(enq.value(), QStringLiteral("provider:kodikrouter"));
            QVERIFY(dl.ok());
            QCOMPARE(dl.value().state, domain::JobState::Failed);
            QVERIFY(dl.value().safeError.has_value());
            QCOMPARE(dl.value().safeError->code, domain::ErrorCode::Expired);
        }
    }

    void testInvalidMimeOrPayloadRejected()
    {
        // Sync image returning base64-encoded HTML instead of PNG/JPEG/WEBP.
        {
            KodikEnv env;
            const domain::Revision rev = env.saveImageDraft(QStringLiteral("Invalid mime sync"));
            app::jobs::GenerationEngine engine(
                env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
                env.adapter, env.transport, env.clock, env.ids, &env.log);
            const QByteArray fakeHtml = QByteArrayLiteral("<html>error</html>");
            const QByteArray body = QJsonDocument(QJsonObject{
                {QStringLiteral("data"), QJsonArray{
                    QJsonObject{{QStringLiteral("b64_json"), QString::fromLatin1(fakeHtml.toBase64())}},
                }},
            }).toJson(QJsonDocument::Compact);
            env.transport.enqueueHttpReply(200, body);

            const auto enq = engine.enqueue(env.chatId, rev);
            QVERIFY(enq.ok());
            const auto res = engine.submitJob(enq.value(), QStringLiteral("provider:kodikrouter"));
            QVERIFY(res.ok());
            QCOMPARE(res.value().state, domain::JobState::Failed);
            QVERIFY(res.value().safeError.has_value());
            QCOMPARE(res.value().safeError->code, domain::ErrorCode::InvalidMedia);
            QVERIFY(res.value().outputs.isEmpty());
        }

        // Async video download returning HTML instead of MP4.
        {
            KodikEnv env;
            const domain::Revision rev = env.saveVideoReferenceDraft(QStringLiteral("Invalid mime async @image1"));
            app::jobs::GenerationEngine engine(
                env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
                env.adapter, env.transport, env.clock, env.ids, &env.log);
            env.transport.enqueueHttpReply(202, QByteArrayLiteral("{\"id\":\"vid-bad\",\"status\":\"pending\"}"));
            env.transport.enqueueHttpReply(200, QByteArrayLiteral("{\"id\":\"vid-bad\",\"status\":\"completed\"}"));
            env.transport.enqueueHttpReply(
                200,
                QByteArrayLiteral("<html><body>not a video</body></html>"),
                {{QStringLiteral("Content-Type"), QStringLiteral("text/html")}});

            const auto enq = engine.enqueue(env.chatId, rev);
            QVERIFY(enq.ok());
            QVERIFY(engine.submitJob(enq.value(), QStringLiteral("provider:kodikrouter")).ok());
            QCOMPARE(engine.pollOnce(enq.value(), QStringLiteral("provider:kodikrouter")).value().state,
                     domain::JobState::Downloading);
            const auto dl = engine.downloadOutputs(enq.value(), QStringLiteral("provider:kodikrouter"));
            QVERIFY(dl.ok());
            QCOMPARE(dl.value().state, domain::JobState::Failed);
            QVERIFY(dl.value().safeError.has_value());
            QCOMPARE(dl.value().safeError->code, domain::ErrorCode::InvalidMedia);
            QVERIFY(dl.value().outputs.isEmpty());
        }
    }

    void testNoSecretsPromptsPathsOrSignedUrlsInLogs()
    {
        const QString secretCanary = QStringLiteral("CANARY_KODIK_SECRET_001122");
        const QString promptCanary = QStringLiteral("PRIVATE_PROMPT_MARKER_334455");
        const QString signedUrlCanary = QStringLiteral("https://cdn.example/video.mp4?sig=SIGNED_CANARY_667788");
        backend_.items.insert(QStringLiteral("provider:kodikrouter"), secretCanary);

        KodikEnv env;
        const domain::Revision rev = env.saveVideoReferenceDraft(promptCanary + QStringLiteral(" @image1"));
        app::jobs::GenerationEngine engine(
            env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
            env.adapter, env.transport, env.clock, env.ids, &env.log);

        env.transport.enqueueHttpReply(
            202,
            QJsonDocument(QJsonObject{
                {QStringLiteral("id"), QStringLiteral("vid-log-1")},
                {QStringLiteral("status"), QStringLiteral("queued")},
                {QStringLiteral("signed_url"), signedUrlCanary},
            }).toJson(QJsonDocument::Compact));
        env.transport.enqueueHttpReply(
            200,
            QJsonDocument(QJsonObject{
                {QStringLiteral("id"), QStringLiteral("vid-log-1")},
                {QStringLiteral("status"), QStringLiteral("failed")},
                {QStringLiteral("error"), QStringLiteral("bad ") + signedUrlCanary},
            }).toJson(QJsonDocument::Compact));

        const auto enq = engine.enqueue(env.chatId, rev);
        QVERIFY(enq.ok());
        QVERIFY(engine.submitJob(enq.value(), QStringLiteral("provider:kodikrouter")).ok());
        const auto poll = engine.pollOnce(enq.value(), QStringLiteral("provider:kodikrouter"));
        QVERIFY(poll.ok());
        QCOMPARE(poll.value().state, domain::JobState::Failed);

        const QString exportedLog = env.log.exportSafeText();
        QVERIFY(!exportedLog.isEmpty());
        QVERIFY(!exportedLog.contains(secretCanary));
        QVERIFY(!exportedLog.contains(promptCanary));
        QVERIFY(!exportedLog.contains(signedUrlCanary));
        QVERIFY(!exportedLog.contains(QStringLiteral("SIGNED_CANARY_667788")));
        QVERIFY(!exportedLog.contains(env.tmp.path()));

        // Verify stored profile snapshot and project tree contain no secret canary.
        const QString requestJsonPath = QDir(env.workspace.chatDir(env.chatId))
                                            .filePath(QStringLiteral("entries/%1/request.json").arg(enq.value()));
        QFile reqFile(requestJsonPath);
        QVERIFY(reqFile.open(QIODevice::ReadOnly));
        const QByteArray reqBytes = reqFile.readAll();
        QVERIFY(!reqBytes.contains(secretCanary.toUtf8()));
    }
};

QTEST_MAIN(TestKodikRouterContracts)
#include "test_kodikrouter_contracts.moc"
