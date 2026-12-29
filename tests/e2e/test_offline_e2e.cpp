#include <QDir>
#include <QFile>
#include <QHash>
#include <QTest>
#include <QUrl>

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
#include "presentation/history/HistoryListModel.h"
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

QByteArray readAll(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

QString mediaFixture(const QString &name)
{
    return QDir(QString::fromUtf8(MEDIA_FIXTURES_DIR)).filePath(name);
}

struct Stack {
    testsupport::FakeClock clock;
    testsupport::DeterministicIdGenerator ids;
    storage::WorkspaceStore workspace;
    storage::ChatStore chatStore;
    media::MediaStore mediaStore;
    catalog::ModelCatalog catalog;
    presentation::WorkspaceViewModel workspaceVm;
    presentation::CatalogViewModel catalogVm;
    presentation::InspectorViewModel inspectorVm;
    presentation::ComposerViewModel composerVm;
    presentation::HistoryViewModel historyVm;
    app::composition::OfflineStudioController studio;

    Stack(const QString &appData, const QString &cfgDir, const QString &thumbsDir, const QString &iniPath, const QString &idPrefix)
        : ids(idPrefix)
        , workspace(appData, clock, ids)
        , chatStore(workspace, clock)
        , mediaStore(workspace, ids, thumbsDir)
        , workspaceVm(workspace, iniPath)
        , catalogVm(catalog, cfgDir)
        , inspectorVm(catalogVm)
        , composerVm(workspace, chatStore, mediaStore, ids)
        , historyVm(workspace, chatStore, mediaStore)
        , studio(workspace, chatStore, mediaStore, catalog, clock, ids,
                 workspaceVm, composerVm, catalogVm, inspectorVm, historyVm)
    {
        composerVm.setModelAvailabilityChecker([this](const QString &p, const QString &m) {
            return catalogVm.hasEnabledModel(p, m);
        });
        QObject::connect(&inspectorVm, &presentation::InspectorViewModel::selectionEdited, &composerVm,
                         &presentation::ComposerViewModel::updateModelSelection);
        QObject::connect(&workspaceVm, &presentation::WorkspaceViewModel::selectionChanged, &composerVm, [this]() {
            composerVm.setActiveChat(workspaceVm.selectedChatId());
            historyVm.setActiveChat(workspaceVm.selectedChatId());
        });
        QObject::connect(&historyVm, &presentation::HistoryViewModel::rerunRequested, &composerVm,
                         &presentation::ComposerViewModel::prepareRerunFromEntry);
        composerVm.setActiveChat(workspaceVm.selectedChatId());
        historyVm.setActiveChat(workspaceVm.selectedChatId());
    }
};

}  // namespace

class TestOfflineE2E : public QObject {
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

    void testDemo1FullOfflineLifecycleAndMovedProject()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString appData = tmp.filePath(QStringLiteral("app data"));
        const QString cfgDir = tmp.filePath(QStringLiteral("cfg"));
        const QString thumbsDir = tmp.filePath(QStringLiteral("thumbs"));
        const QString iniPath = tmp.filePath(QStringLiteral("ui.ini"));
        const QString projectsRoot = tmp.filePath(QStringLiteral("Проекты с пробелами"));
        const QString movedRoot = tmp.filePath(QStringLiteral("Перемещённые проекты"));

        QString projId;
        QString origProjDir;
        QString chat1Id;
        QString chat2Id;
        QByteArray exportedImgBytes;
        QByteArray exportedVidBytes;

        {
            Stack s(appData, cfgDir, thumbsDir, iniPath, QStringLiteral("e2e"));
            QVERIFY(s.studio.demoMode());
            QCOMPARE(s.studio.externalNetworkCallCount(), 0);
            QVERIFY(s.studio.loadDemoProfiles());

            QVERIFY(s.workspaceVm.createProject(projectsRoot, QStringLiteral("Каталог Демо")));
            projId = s.workspaceVm.selectedProjectId();
            origProjDir = s.workspace.projectRoot(projId);
            QVERIFY(s.workspaceVm.createChat(projId, QStringLiteral("Чат 1")));
            chat1Id = s.workspaceVm.selectedChatId();
            QVERIFY(s.workspaceVm.createChat(projId, QStringLiteral("Чат 2")));
            chat2Id = s.workspaceVm.selectedChatId();
            s.workspaceVm.selectItem(chat1Id, false);

            // Submit sync demo/image job (text mode has inputs: []).
            s.composerVm.updateModelSelection(
                QStringLiteral("demo"), QStringLiteral("demo/image"), QStringLiteral("text"),
                {{QStringLiteral("ratio"), QStringLiteral("16:9")}, {QStringLiteral("format"), QStringLiteral("png")}});
            s.composerVm.setPrompt(QStringLiteral("Studio photo of a lighthouse"));
            QVERIFY(s.composerVm.canSubmit());
            QVERIFY(s.composerVm.requestSubmit());
            s.studio.runUntilIdleForTests();

            QCOMPARE(s.studio.externalNetworkCallCount(), 0);
            QCOMPARE(s.studio.mockPostCount(), 1);
            QCOMPARE(s.historyVm.totalLoadedCount(), 1);
            // Submitted draft was cleared and synced with disk revision.
            QVERIFY(s.composerVm.prompt().isEmpty());
            const QString imgReqId = s.historyVm.entriesModel()->index(0, 0)
                                         .data(presentation::HistoryListModel::RequestIdRole).toString();
            const QString imgOutId = s.historyVm.entriesModel()->index(0, 0)
                                         .data(presentation::HistoryListModel::OutputsRole).toList().first().toMap()
                                         .value(QStringLiteral("id")).toString();

            // R04 Rerun: No keeps draft; Yes restores snapshot; POST count stays 1!
            s.composerVm.setPrompt(QStringLiteral("Unrelated edit"));
            const QVariantMap prepNo = s.composerVm.prepareRerunFromEntry(imgReqId);
            QVERIFY(prepNo.value(QStringLiteral("needsConfirmation")).toBool());
            s.composerVm.cancelPendingRerun();
            QCOMPARE(s.composerVm.prompt(), QStringLiteral("Unrelated edit"));
            QCOMPARE(s.studio.mockPostCount(), 1);

            s.composerVm.prepareRerunFromEntry(imgReqId);
            QVERIFY(s.composerVm.applyPendingRerun());
            QCOMPARE(s.composerVm.prompt(), QStringLiteral("Studio photo of a lighthouse"));
            QCOMPARE(s.studio.mockPostCount(), 1);

            // Attach image and start async demo/video job -> step once into polling -> chat trash blocked!
            s.composerVm.attachFiles({mediaFixture(QStringLiteral("sample.png"))});
            QVERIFY(QTest::qWaitFor([&s]() { return s.composerVm.activeImportCount() == 0; }, 5000));
            s.composerVm.updateModelSelection(
                QStringLiteral("demo"), QStringLiteral("demo/video"), QStringLiteral("reference"),
                {{QStringLiteral("ratio"), QStringLiteral("16:9")}, {QStringLiteral("duration"), 4}, {QStringLiteral("audio"), false}});
            s.composerVm.setPrompt(QStringLiteral("Animate @image1"));
            QVERIFY(s.composerVm.requestSubmit());
            s.studio.stepOnce();  // queued -> polling
            QVERIFY(s.studio.hasActiveJobs());
            QVERIFY(s.workspaceVm.inspectTrashTarget(chat1Id, false).value(QStringLiteral("blocked")).toBool());
            QVERIFY(!s.workspaceVm.confirmTrash(chat1Id));

            // Switch to Chat 2 while video job finishes in Chat 1 -> strict isolation!
            s.workspaceVm.selectItem(chat2Id, false);
            QCOMPARE(s.historyVm.totalLoadedCount(), 0);
            s.studio.runUntilIdleForTests();
            QCOMPARE(s.historyVm.totalLoadedCount(), 0);
            QVERIFY(!s.studio.hasActiveJobs());

            // Return to Chat 1 and export both outputs byte-for-byte.
            s.workspaceVm.selectItem(chat1Id, false);
            QCOMPARE(s.historyVm.totalLoadedCount(), 2);
            const QVariantMap vidOut = s.historyVm.entriesModel()->index(1, 0)
                                           .data(presentation::HistoryListModel::OutputsRole).toList().first().toMap();
            const QString vidOutId = vidOut.value(QStringLiteral("id")).toString();

            const QString imgExport = tmp.filePath(QStringLiteral("export_img.png"));
            const QString vidExport = tmp.filePath(QStringLiteral("export_vid.mp4"));
            QVERIFY(s.historyVm.exportOutputAs(imgOutId, QUrl::fromLocalFile(imgExport).toString()));
            QVERIFY(s.historyVm.exportOutputAs(vidOutId, QUrl::fromLocalFile(vidExport).toString()));
            exportedImgBytes = readAll(imgExport);
            exportedVidBytes = readAll(vidExport);
            QVERIFY(!exportedImgBytes.isEmpty());
            QVERIFY(!exportedVidBytes.isEmpty());
        }

        // Move project folder to a new location and reopen (UUID rebind).
        QDir().mkpath(movedRoot);
        const QString movedProjDir = QDir(movedRoot).filePath(QFileInfo(origProjDir).fileName());
        QVERIFY(QDir().rename(origProjDir, movedProjDir));

        {
            Stack s2(appData, cfgDir, thumbsDir, iniPath, QStringLiteral("e2e2"));
            QVERIFY(s2.workspaceVm.openProject(movedProjDir));
            QCOMPARE(s2.workspaceVm.selectedProjectId(), projId);
            s2.workspaceVm.selectItem(chat1Id, false);
            QCOMPARE(s2.historyVm.totalLoadedCount(), 2);
            QCOMPARE(s2.studio.externalNetworkCallCount(), 0);
            const QString imgAbs = s2.historyVm.entriesModel()->index(0, 0)
                                       .data(presentation::HistoryListModel::OutputsRole).toList().first().toMap()
                                       .value(QStringLiteral("absPath")).toString();
            const QString vidAbs = s2.historyVm.entriesModel()->index(1, 0)
                                       .data(presentation::HistoryListModel::OutputsRole).toList().first().toMap()
                                       .value(QStringLiteral("absPath")).toString();
            QCOMPARE(readAll(imgAbs), exportedImgBytes);
            QCOMPARE(readAll(vidAbs), exportedVidBytes);
        }
    }

    void testDefaultInspectorSelectionSubmitsWithoutManualComboChange()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        Stack s(
            tmp.filePath(QStringLiteral("app")),
            tmp.filePath(QStringLiteral("cfg")),
            tmp.filePath(QStringLiteral("thumbs")),
            tmp.filePath(QStringLiteral("ui.ini")),
            QStringLiteral("def"));

        QVERIFY(s.studio.loadDemoProfiles());
        QVERIFY(s.workspaceVm.createProject(tmp.filePath(QStringLiteral("Projects")), QStringLiteral("ВидеоГен")));
        QVERIFY(s.workspaceVm.createChat(s.workspaceVm.selectedProjectId(), QStringLiteral("Пузырь")));

        // Without touching inspector combos, default demo/image must be synced into composer draft.
        QCOMPARE(s.composerVm.selectedProviderId(), QStringLiteral("demo"));
        QCOMPARE(s.composerVm.selectedModelId(), QStringLiteral("demo/image"));

        // Attaching an image in text-only demo/image mode must show a blocking warning and not jam submit.
        s.composerVm.attachFiles({mediaFixture(QStringLiteral("sample.png"))});
        QVERIFY(QTest::qWaitFor([&s]() { return s.composerVm.activeImportCount() == 0; }, 5000));
        QVERIFY(s.inspectorVm.hasBlockingIssues());
        QVERIFY(!s.inspectorVm.blockingSummary().isEmpty());
        s.composerVm.setPrompt(QStringLiteral("Огромный мыльный пузырь @image1"));
        QVERIFY(s.composerVm.requestSubmit());
        QVERIFY(!s.studio.lastError().isEmpty());
        QCOMPARE(s.studio.mockPostCount(), 0);

        // Removing the incompatible attachment fixes the warning and submits on the next click.
        QVERIFY(s.composerVm.removeAttachment(QStringLiteral("@image1")));
        s.composerVm.removeBrokenTagFromPrompt(QStringLiteral("@image1"));
        QVERIFY(!s.inspectorVm.hasBlockingIssues());
        QVERIFY(s.composerVm.canSubmit());
        QVERIFY(s.composerVm.requestSubmit());
        s.studio.runUntilIdleForTests();
        QVERIFY(s.studio.lastError().isEmpty());
        QCOMPARE(s.studio.mockPostCount(), 1);
        QCOMPARE(s.historyVm.totalLoadedCount(), 1);

        // Video reference mode: calm requirement hint when empty, clears immediately when file attached.
        s.inspectorVm.selectModel(QStringLiteral("demo/video"));
        QCOMPARE(s.inspectorVm.inputWarnings().size(), 1);
        QVERIFY(s.inspectorVm.inputWarnings().first().toMap().value(QStringLiteral("isRequirementHint")).toBool());

        s.composerVm.attachFiles({mediaFixture(QStringLiteral("sample.png"))});
        QVERIFY(QTest::qWaitFor([&s]() { return s.composerVm.activeImportCount() == 0; }, 5000));
        QVERIFY(s.inspectorVm.inputWarnings().isEmpty());
        QVERIFY(!s.inspectorVm.hasBlockingIssues());

        s.composerVm.setPrompt(QStringLiteral("Мыльный пузырь раздувается @image1"));
        QVERIFY(s.composerVm.requestSubmit());
        s.studio.runUntilIdleForTests();
        QCOMPARE(s.studio.mockPostCount(), 2);
        QCOMPARE(s.historyVm.totalLoadedCount(), 2);
        // After send clears draft, only the calm requirement hint remains (not an error banner).
        QCOMPARE(s.inspectorVm.inputWarnings().size(), 1);
        QVERIFY(s.inspectorVm.inputWarnings().first().toMap().value(QStringLiteral("isRequirementHint")).toBool());
    }

    void testDisablingSelectedProfileClearsOrReassignsDraftAndAllowsDelete()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        Stack s(
            tmp.filePath(QStringLiteral("app")),
            tmp.filePath(QStringLiteral("cfg")),
            tmp.filePath(QStringLiteral("thumbs")),
            tmp.filePath(QStringLiteral("ui.ini")),
            QStringLiteral("del"));

        s.catalogVm.setProfileUsageChecker([&s](const QString &providerId, const QString &modelId) {
            return s.catalogVm.hasEnabledModel(providerId, modelId)
                   && s.composerVm.selectedProviderId() == providerId
                   && s.composerVm.selectedModelId() == modelId;
        });

        QVERIFY(s.studio.loadDemoProfiles());
        QVERIFY(s.workspaceVm.createProject(tmp.filePath(QStringLiteral("Projects")), QStringLiteral("P")));
        QVERIFY(s.workspaceVm.createChat(s.workspaceVm.selectedProjectId(), QStringLiteral("C")));

        // demo/image is selected by default; deleting it while enabled must be blocked.
        QCOMPARE(s.composerVm.selectedModelId(), QStringLiteral("demo/image"));
        QVERIFY(!s.catalogVm.deleteProfile(QStringLiteral("demo"), QStringLiteral("demo/image")).value(QStringLiteral("ok")).toBool());

        // Disabling demo/image reassigns draft to demo/video and allows deletion.
        QVERIFY(s.catalogVm.setProfileEnabled(QStringLiteral("demo"), QStringLiteral("demo/image"), false));
        QCOMPARE(s.composerVm.selectedModelId(), QStringLiteral("demo/video"));
        QVERIFY(s.catalogVm.deleteProfile(QStringLiteral("demo"), QStringLiteral("demo/image")).value(QStringLiteral("ok")).toBool());

        // Disabling the last remaining enabled model clears the draft selection and allows deletion.
        QVERIFY(s.catalogVm.setProfileEnabled(QStringLiteral("demo"), QStringLiteral("demo/video"), false));
        QVERIFY(s.composerVm.selectedProviderId().isEmpty());
        QVERIFY(s.composerVm.selectedModelId().isEmpty());
        QVERIFY(s.catalogVm.deleteProfile(QStringLiteral("demo"), QStringLiteral("demo/video")).value(QStringLiteral("ok")).toBool());
    }

private:
    FakeSecretBackend backend_;
};

QTEST_MAIN(TestOfflineE2E)
#include "test_offline_e2e.moc"
