#include <QDir>
#include <QFile>
#include <QFileInfo>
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
#include "media/MediaStore.h"
#include "providers/mock/MockTransport.h"
#include "storage/ChatStore.h"
#include "storage/WorkspaceStore.h"

using namespace gladmediagen;

namespace {

QJsonObject loadExampleJson(const QString &filename)
{
    const QString path = QDir(QString::fromUtf8(EXAMPLES_DIR)).filePath(filename);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

struct TestEnv {
    testsupport::TempDirGuard tmp;
    testsupport::FakeClock clock;
    testsupport::DeterministicIdGenerator ids{QStringLiteral("j")};
    storage::WorkspaceStore workspace;
    storage::ChatStore chatStore;
    catalog::ModelCatalog modelCatalog;
    media::MediaStore mediaStore;
    catalog::DeclarativeAdapter adapter;
    app::jobs::DiagnosticLog log;
    QString projectId;
    QString chatId;
    QString chat2Id;

    TestEnv()
        : workspace(tmp.filePath(QStringLiteral("app")), clock, ids)
        , chatStore(workspace, clock)
        , mediaStore(workspace, ids, tmp.filePath(QStringLiteral("cache")))
        , adapter([this](const domain::Asset &a) { return mediaStore.readAssetBytes(a); })
    {
        const auto p = workspace.createProject(tmp.filePath(QStringLiteral("projects")), QStringLiteral("Тест"));
        projectId = p.value().id;
        chatId = workspace.createChat(projectId, QStringLiteral("Чат А")).value().id;
        chat2Id = workspace.createChat(projectId, QStringLiteral("Чат Б")).value().id;

        const auto imgProf = catalog::parseAndValidateProfile(loadExampleJson(QStringLiteral("image.json")));
        modelCatalog.upsertProfile(imgProf.value());
        const auto vidProf = catalog::parseAndValidateProfile(loadExampleJson(QStringLiteral("video.json")));
        modelCatalog.upsertProfile(vidProf.value());
    }

    domain::Revision saveImageDraft(const QString &targetChatId, const QString &prompt)
    {
        const auto cur = chatStore.loadDraft(targetChatId);
        domain::Draft d;
        d.prompt = prompt;
        d.providerId = QStringLiteral("demo");
        d.modelId = QStringLiteral("demo/image");
        d.mode = QStringLiteral("text");
        d.values = {{QStringLiteral("ratio"), QStringLiteral("16:9")}, {QStringLiteral("format"), QStringLiteral("png")}};
        return chatStore.saveDraft(targetChatId, cur.value().revision, d).value();
    }

    domain::Revision saveVideoDraft(const QString &targetChatId, const QString &prompt)
    {
        const QString pngPath = tmp.filePath(QStringLiteral("ref.png"));
        tmp.writeFile(QStringLiteral("ref.png"), providers::mock::MockTransport::syntheticPngBytes());
        const auto asset = mediaStore.ingest(targetChatId, pngPath);

        const auto cur = chatStore.loadDraft(targetChatId);
        domain::Draft d;
        d.prompt = prompt;
        d.providerId = QStringLiteral("demo");
        d.modelId = QStringLiteral("demo/video");
        d.mode = QStringLiteral("reference");
        d.bindings.append({QStringLiteral("@image1"), asset.value().id, domain::InputRole::Reference});
        d.values = {
            {QStringLiteral("ratio"), QStringLiteral("16:9")},
            {QStringLiteral("duration"), 4},
            {QStringLiteral("audio"), false},
        };
        return chatStore.saveDraft(targetChatId, cur.value().revision, d).value();
    }
};

}  // namespace

class TestJobEngine : public QObject {
    Q_OBJECT

private slots:
    void testTimeoutAndCrashAfterPostBecomeUnknownAndNeverResubmit()
    {
        TestEnv env;
        testsupport::FakeTransport fake;
        app::jobs::GenerationEngine engine(
            env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
            env.adapter, fake, env.clock, env.ids, &env.log);

        const auto rev = env.saveImageDraft(env.chatId, QStringLiteral("Sunset"));
        const auto enq = engine.enqueue(env.chatId, rev);
        QVERIFY(enq.ok());
        const QString jobId = enq.value();

        // Duplicate enqueue of same draft revision must be rejected (0 POST).
        const auto dupEnq = engine.enqueue(env.chatId, rev);
        QVERIFY(!dupEnq.ok());
        QCOMPARE(dupEnq.error().code, domain::ErrorCode::Conflict);

        // Draft was cleared after durable commit.
        QVERIFY(env.chatStore.loadDraft(env.chatId).value().prompt.isEmpty());

        // Timeout on POST -> unknown; POST count == 1.
        fake.enqueueTimeout();
        const auto subRes = engine.submitJob(jobId, QStringLiteral("cred-1"));
        QVERIFY(subRes.ok());
        QCOMPARE(subRes.value().state, domain::JobState::Unknown);
        QCOMPARE(fake.postCallCount(), 1);

        // Attempting to resubmit or resume unknown job must NOT trigger another POST.
        QVERIFY(!engine.submitJob(jobId, QStringLiteral("cred-1")).ok());
        QVERIFY(!engine.resume(jobId).ok());
        QCOMPARE(fake.postCallCount(), 1);

        // Simulated crash while in Submitting -> recoverOnStartup transitions to Unknown.
        const auto rev2 = env.saveImageDraft(env.chatId, QStringLiteral("Mountain"));
        const auto enq2 = engine.enqueue(env.chatId, rev2);
        QVERIFY(enq2.ok());
        QVERIFY(env.chatStore.transition(enq2.value(), domain::JobState::Queued, domain::JobState::Submitting, {}).ok());
        const auto recovered = engine.recoverOnStartup(env.chatId);
        QCOMPARE(recovered.size(), 1);
        QCOMPARE(recovered[0].requestId, enq2.value());
        QCOMPARE(recovered[0].state, domain::JobState::Unknown);
        QCOMPARE(fake.postCallCount(), 1);
    }

    void testCrashAfterRemoteIdResumesGetOnlyWithoutNewPost()
    {
        TestEnv env;
        testsupport::FakeTransport fake;
        QString jobId;

        {
            app::jobs::GenerationEngine engine(
                env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
                env.adapter, fake, env.clock, env.ids, &env.log);

            const auto rev = env.saveVideoDraft(env.chatId, QStringLiteral("Waves @image1"));
            const auto enq = engine.enqueue(env.chatId, rev);
            QVERIFY(enq.ok());
            jobId = enq.value();

            fake.enqueueHttpReply(200, R"({"id":"remote-vid-77"})");
            const auto subRes = engine.submitJob(jobId, QStringLiteral("cred-1"));
            QVERIFY(subRes.ok());
            QCOMPARE(subRes.value().state, domain::JobState::Polling);
            QCOMPARE(subRes.value().remoteId, std::optional<QString>(QStringLiteral("remote-vid-77")));
            QCOMPARE(fake.postCallCount(), 1);
        }

        // Simulated restart with fresh GenerationEngine instance.
        app::jobs::GenerationEngine restarted(
            env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
            env.adapter, fake, env.clock, env.ids, &env.log);

        const auto recovered = restarted.recoverOnStartup(env.chatId);
        QCOMPARE(recovered.size(), 1);
        QCOMPARE(recovered[0].state, domain::JobState::Paused);
        QCOMPARE(fake.postCallCount(), 1);

        // User explicitly resumes -> GET-only polling & download.
        QVERIFY(restarted.resume(jobId).ok());
        fake.enqueueHttpReply(200, R"({"status":"waiting"})");
        fake.enqueueHttpReply(200, R"({"status":"done"})");
        fake.enqueueHttpReply(200, providers::mock::MockTransport::syntheticMp4Bytes());

        auto p1 = restarted.pollOnce(jobId, QStringLiteral("cred-1"));
        QVERIFY(p1.ok());
        QCOMPARE(p1.value().state, domain::JobState::Polling);

        auto p2 = restarted.pollOnce(jobId, QStringLiteral("cred-1"));
        QVERIFY(p2.ok());
        QCOMPARE(p2.value().state, domain::JobState::Downloading);

        auto dl = restarted.downloadOutputs(jobId, QStringLiteral("cred-1"));
        QVERIFY(dl.ok());
        QCOMPARE(dl.value().state, domain::JobState::Succeeded);
        QCOMPARE(dl.value().outputs.size(), 1);

        QCOMPARE(fake.postCallCount(), 1);
        QCOMPARE(fake.getCallCount(), 3);
    }

    void testTwoOutputsOneFailsProducesPartialAndRetryDownloadsOnlyMissing()
    {
        TestEnv env;
        testsupport::FakeTransport fake;
        app::jobs::GenerationEngine engine(
            env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
            env.adapter, fake, env.clock, env.ids, &env.log);

        const auto rev = env.saveVideoDraft(env.chatId, QStringLiteral("Dual output @image1"));
        const QString jobId = engine.enqueue(env.chatId, rev).value();

        fake.enqueueHttpReply(200, R"({"id":"dual-9"})");
        QVERIFY(engine.submitJob(jobId, QStringLiteral("cred-1")).ok());
        fake.enqueueHttpReply(200, R"({"status":"done"})");
        QVERIFY(engine.pollOnce(jobId, QStringLiteral("cred-1")).ok());

        // First output succeeds, second fails with 503.
        fake.enqueueHttpReply(200, providers::mock::MockTransport::syntheticPngBytes());
        fake.enqueueHttpReply(503, "temporary error");
        const auto dlRes = engine.downloadOutputs(
            jobId,
            QStringLiteral("cred-1"),
            {QStringLiteral("/demo/jobs/dual-9/out1"), QStringLiteral("/demo/jobs/dual-9/out2")});
        QVERIFY(dlRes.ok());
        QCOMPARE(dlRes.value().state, domain::JobState::Partial);
        QCOMPARE(dlRes.value().outputs.size(), 1);

        // First saved output must exist on disk and be valid.
        const auto firstPath = env.mediaStore.resolveOutputPath(dlRes.value().outputs[0].id);
        QVERIFY(firstPath.ok() && QFileInfo::exists(firstPath.value()));

        const QStringList missing = engine.missingOutputIds(jobId);
        QCOMPARE(missing.size(), 1);

        const int getsBefore = fake.getCallCount();
        fake.enqueueHttpReply(200, providers::mock::MockTransport::syntheticPngBytes());
        QVERIFY(engine.retryDownload(jobId, missing[0]).ok());

        QCOMPARE(fake.postCallCount(), 1);
        QCOMPARE(fake.getCallCount(), getsBefore + 1);

        const auto finalJob = engine.currentJob(jobId);
        QVERIFY(finalJob.ok());
        QCOMPARE(finalJob.value().state, domain::JobState::Succeeded);
        QCOMPARE(finalJob.value().outputs.size(), 2);
    }

    void testTransientGetBackoffPausesAfterFiveErrorsAndStopTracking()
    {
        TestEnv env;
        testsupport::FakeTransport fake;
        app::jobs::GenerationEngine engine(
            env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
            env.adapter, fake, env.clock, env.ids, &env.log);

        const auto rev = env.saveVideoDraft(env.chatId, QStringLiteral("Retry test @image1"));
        const QString jobId = engine.enqueue(env.chatId, rev).value();

        fake.enqueueHttpReply(200, R"({"id":"backoff-1"})");
        QVERIFY(engine.submitJob(jobId, QStringLiteral("cred-1")).ok());

        // 429 with Retry-After=12, then 4 more 503 errors -> paused on 5th.
        fake.enqueueHttpReply(429, "", {{QStringLiteral("Retry-After"), QStringLiteral("12")}});
        auto r1 = engine.pollOnce(jobId, QStringLiteral("cred-1"));
        QVERIFY(r1.ok());
        QCOMPARE(r1.value().state, domain::JobState::Polling);
        QCOMPARE(r1.value().nextPollUtc, std::optional<QDateTime>(env.clock.nowUtc().addSecs(12)));

        for (int i = 0; i < 3; ++i) {
            fake.enqueueHttpReply(503, "");
            auto ri = engine.pollOnce(jobId, QStringLiteral("cred-1"));
            QVERIFY(ri.ok());
            QCOMPARE(ri.value().state, domain::JobState::Polling);
        }

        fake.enqueueHttpReply(503, "");
        auto r5 = engine.pollOnce(jobId, QStringLiteral("cred-1"));
        QVERIFY(r5.ok());
        QCOMPARE(r5.value().state, domain::JobState::Paused);
        QCOMPARE(fake.postCallCount(), 1);
    }

    void testCompetingChatsConcurrencyAndTrashBlock()
    {
        TestEnv env;
        testsupport::FakeTransport fake;
        QList<app::jobs::JobEvent> events;
        app::jobs::GenerationEngine engine(
            env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
            env.adapter, fake, env.clock, env.ids, &env.log);
        engine.setEventCallback([&](const app::jobs::JobEvent &ev) { events.append(ev); });

        const auto revA = env.saveVideoDraft(env.chatId, QStringLiteral("Chat A @image1"));
        const QString jobA = engine.enqueue(env.chatId, revA).value();
        const auto revB = env.saveImageDraft(env.chat2Id, QStringLiteral("Chat B"));
        const QString jobB = engine.enqueue(env.chat2Id, revB).value();

        fake.enqueueHttpReply(200, R"({"id":"active-a"})");
        QVERIFY(engine.submitJob(jobA, QStringLiteral("cred-1")).ok());

        // Provider concurrency limit: 1 active cloud job per provider.
        const auto busyRes = engine.submitJob(jobB, QStringLiteral("cred-1"));
        QVERIFY(!busyRes.ok());
        QCOMPARE(busyRes.error().code, domain::ErrorCode::Conflict);

        // Active job blocks trash of chat A.
        QVERIFY(!env.workspace.trash(env.chatId).ok());

        // Events emitted for chat A must not apply when chat B is open.
        QVERIFY(!events.isEmpty());
        QVERIFY(!app::jobs::GenerationEngine::appliesToActiveChat(events.last(), env.chat2Id));

        // Stopping tracking pauses chat A without new POST.
        QVERIFY(engine.stopTracking(jobA).ok());
        QCOMPARE(engine.currentJob(jobA).value().state, domain::JobState::Paused);
        QCOMPARE(fake.postCallCount(), 1);
    }

    void testMockTransportOfflineDemoSyncAndAsync()
    {
        TestEnv env;
        providers::mock::MockTransport mock;
        app::jobs::GenerationEngine engine(
            env.workspace, env.chatStore, env.modelCatalog, env.mediaStore,
            env.adapter, mock, env.clock, env.ids, &env.log);

        // Sync image demo.
        const auto imgRev = env.saveImageDraft(env.chatId, QStringLiteral("Demo image"));
        const QString imgJob = engine.enqueue(env.chatId, imgRev).value();
        const auto imgDone = engine.submitJob(imgJob, QString());
        QVERIFY(imgDone.ok());
        QCOMPARE(imgDone.value().state, domain::JobState::Succeeded);
        QCOMPARE(imgDone.value().outputs.size(), 1);
        QCOMPARE(imgDone.value().outputs[0].mime, QStringLiteral("image/png"));

        // Async video demo.
        const auto vidRev = env.saveVideoDraft(env.chat2Id, QStringLiteral("Demo video @image1"));
        const QString vidJob = engine.enqueue(env.chat2Id, vidRev).value();
        QCOMPARE(engine.submitJob(vidJob, QString()).value().state, domain::JobState::Polling);
        QCOMPARE(engine.pollOnce(vidJob, QString()).value().state, domain::JobState::Polling);
        QCOMPARE(engine.pollOnce(vidJob, QString()).value().state, domain::JobState::Downloading);
        const auto vidDone = engine.downloadOutputs(vidJob, QString());
        QVERIFY(vidDone.ok());
        QCOMPARE(vidDone.value().state, domain::JobState::Succeeded);
        QCOMPARE(vidDone.value().outputs[0].mime, QStringLiteral("video/mp4"));
        QCOMPARE(mock.postCallCount(), 2);
        QCOMPARE(mock.getCallCount(), 3);
    }
};

QTEST_MAIN(TestJobEngine)
#include "test_job_engine.moc"
