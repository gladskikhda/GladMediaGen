#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QHash>
#include <QProcess>
#include <QTest>

#include "DeterministicIdGenerator.h"
#include "FakeClock.h"
#include "TempDirGuard.h"
#include "app/composition/OfflineStudioController.h"
#include "catalog/ModelCatalog.h"
#include "config/SecretStore.h"
#include "media/MediaStore.h"
#include "presentation/catalog/CatalogViewModel.h"
#include "presentation/catalog/InspectorViewModel.h"
#include "presentation/composer/ComposerViewModel.h"
#include "presentation/history/HistoryViewModel.h"
#include "presentation/workspace/WorkspaceViewModel.h"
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

}  // namespace

class TestOfflineResilience : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        backend_.items.clear();
        config::SecretStore::setBackendOverrideForTests(&backend_);
    }

    void cleanup()
    {
        config::SecretStore::setBackendOverrideForTests(nullptr);
    }

    void testDemo2StartupRecoveryNeverAutoPosts()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString appData = tmp.filePath(QStringLiteral("app"));
        const QString cfgDir = tmp.filePath(QStringLiteral("cfg"));
        const QString thumbsDir = tmp.filePath(QStringLiteral("thumbs"));
        const QString iniPath = tmp.filePath(QStringLiteral("ui.ini"));

        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("rec"));
        storage::WorkspaceStore ws(appData, clock, ids);
        storage::ChatStore cs(ws, clock);
        media::MediaStore ms(ws, ids, thumbsDir);
        catalog::ModelCatalog catalog;
        presentation::WorkspaceViewModel wsVm(ws, iniPath);
        presentation::CatalogViewModel catVm(catalog, cfgDir);
        presentation::InspectorViewModel inspVm(catVm);
        presentation::ComposerViewModel compVm(ws, cs, ms, ids);
        presentation::HistoryViewModel histVm(ws, cs, ms);
        app::composition::OfflineStudioController studio(
            ws, cs, ms, catalog, clock, ids, wsVm, compVm, catVm, inspVm, histVm);

        QVERIFY(wsVm.createProject(tmp.filePath(QStringLiteral("P")), QStringLiteral("Recovery")));
        QVERIFY(wsVm.createChat(wsVm.selectedProjectId(), QStringLiteral("C")));
        const QString chatId = wsVm.selectedChatId();

        // Job stuck in submitting -> must become unknown with 0 POSTs.
        domain::RequestSnapshot subSnap;
        subSnap.requestId = QStringLiteral("req-sub");
        subSnap.chatId = chatId;
        subSnap.draftRevision = 1;
        subSnap.createdUtc = clock.nowUtc();
        subSnap.prompt = QStringLiteral("Interrupted submit");
        subSnap.providerId = QStringLiteral("demo");
        subSnap.modelId = QStringLiteral("demo/image");
        subSnap.mode = QStringLiteral("text");
        QVERIFY(cs.commitRequest(subSnap).ok());
        QVERIFY(cs.transition(QStringLiteral("req-sub"), domain::JobState::Queued, domain::JobState::Submitting, {}).ok());

        // Job stuck in polling -> must become paused with 0 POSTs.
        domain::RequestSnapshot pollSnap = subSnap;
        pollSnap.requestId = QStringLiteral("req-poll");
        pollSnap.draftRevision = 2;
        QVERIFY(cs.commitRequest(pollSnap).ok());
        QVERIFY(cs.transition(QStringLiteral("req-poll"), domain::JobState::Queued, domain::JobState::Submitting, {}).ok());
        QVERIFY(cs.transition(QStringLiteral("req-poll"), domain::JobState::Submitting, domain::JobState::Polling,
                              domain::JobPatch{QStringLiteral("job-remote-1"), std::nullopt, std::nullopt, std::nullopt}).ok());

        const int recovered = studio.recoverStartupJobs();
        QCOMPARE(recovered, 2);
        QCOMPARE(studio.mockPostCount(), 0);
        QCOMPARE(studio.externalNetworkCallCount(), 0);
        QCOMPARE(studio.engine().currentJob(QStringLiteral("req-sub")).value().state, domain::JobState::Unknown);
        QCOMPARE(studio.engine().currentJob(QStringLiteral("req-poll")).value().state, domain::JobState::Paused);
    }

    void testDemo3PrivacySentinelNeverLeaksToFilesExportsOrLogs()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString sentinel = QStringLiteral("sk-DEMO3-SENTINEL-SECRET-98765");

        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("priv"));
        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        storage::ChatStore cs(ws, clock);
        media::MediaStore ms(ws, ids, tmp.filePath(QStringLiteral("thumbs")));
        catalog::ModelCatalog catalog;
        presentation::WorkspaceViewModel wsVm(ws, tmp.filePath(QStringLiteral("ui.ini")));
        presentation::CatalogViewModel catVm(catalog, tmp.filePath(QStringLiteral("cfg")));
        presentation::InspectorViewModel inspVm(catVm);
        presentation::ComposerViewModel compVm(ws, cs, ms, ids);
        presentation::HistoryViewModel histVm(ws, cs, ms);
        app::composition::OfflineStudioController studio(
            ws, cs, ms, catalog, clock, ids, wsVm, compVm, catVm, inspVm, histVm);

        QVERIFY(studio.loadDemoProfiles());
        QVERIFY(catVm.saveProvider({
            {QStringLiteral("id"), QStringLiteral("private")},
            {QStringLiteral("origin"), QStringLiteral("https://private.invalid")},
            {QStringLiteral("auth"), QStringLiteral("bearer")},
            {QStringLiteral("timeoutSec"), 30},
            {QStringLiteral("enabled"), true},
            {QStringLiteral("apiKey"), sentinel},
        }).value(QStringLiteral("ok")).toBool());

        const QString exported = catVm.exportProfileJsonText(QStringLiteral("demo"), QStringLiteral("demo/image"));
        QVERIFY(!exported.contains(sentinel));

        for (const auto &entry : studio.diagnosticLog().entries()) {
            QVERIFY(!entry.phase.contains(sentinel));
            QVERIFY(!entry.requestId.contains(sentinel));
        }

        // Scan every single file inside temp dir.
        QDirIterator it(tmp.path(), QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString filePath = it.next();
            QFile f(filePath);
            if (!f.open(QIODevice::ReadOnly))
                continue;
            QVERIFY2(!f.readAll().contains(sentinel.toUtf8()), qPrintable(filePath));
        }
    }

    void testDemoSmokeLaunchLightAndDark()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString appBin = QString::fromUtf8(APP_BINARY_PATH);
        for (const QString &theme : {QStringLiteral("light"), QStringLiteral("dark")}) {
            QProcess proc;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
            proc.setProcessEnvironment(env);
            proc.start(appBin, {
                QStringLiteral("--demo"),
                QStringLiteral("--smoke-exit"),
                QStringLiteral("--theme"), theme,
                QStringLiteral("--data-dir"), tmp.filePath(QStringLiteral("demo_") + theme),
            });
            QVERIFY(proc.waitForStarted(5000));
            QVERIFY(proc.waitForFinished(10000));
            const QString stderrOut = QString::fromUtf8(proc.readAllStandardError());
            QCOMPARE(proc.exitCode(), 0);
            QVERIFY2(!stderrOut.contains(QStringLiteral("QQmlApplicationEngine failed")), qPrintable(stderrOut));
            QVERIFY2(!stderrOut.contains(QStringLiteral("ReferenceError")), qPrintable(stderrOut));
            QVERIFY2(!stderrOut.contains(QStringLiteral("TypeError")), qPrintable(stderrOut));
        }
    }

private:
    FakeSecretBackend backend_;
};

QTEST_MAIN(TestOfflineResilience)
#include "test_offline_resilience.moc"
