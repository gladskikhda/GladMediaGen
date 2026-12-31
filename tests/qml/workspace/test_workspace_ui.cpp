#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QTest>
#include <QUrl>

#include "DeterministicIdGenerator.h"
#include "FakeClock.h"
#include "TempDirGuard.h"
#include "presentation/workspace/WorkspaceTreeModel.h"
#include "presentation/workspace/WorkspaceViewModel.h"
#include "storage/ITrashBackend.h"
#include "storage/WorkspaceStore.h"

using namespace gladmediagen;

namespace {

class RecordingTrashBackend final : public storage::ITrashBackend {
public:
    bool failNext = false;
    QStringList trashedPaths;

    domain::Status moveToTrash(const QString &path) override
    {
        if (failNext) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::PermissionDenied,
                std::nullopt,
                QStringLiteral("Simulated trash refusal"),
                domain::RetryKind::UserDecision,
            });
        }
        trashedPaths.append(path);
        if (!QDir(path).removeRecursively()) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::PermissionDenied,
                std::nullopt,
                QStringLiteral("Failed to remove simulated trash target"),
                domain::RetryKind::Never,
            });
        }
        return domain::Status::success();
    }
};

QStringList collectIds(const QAbstractItemModel *model, bool projectsOnly = false)
{
    QStringList ids;
    for (int i = 0; i < model->rowCount(); ++i) {
        const QModelIndex idx = model->index(i, 0);
        if (projectsOnly && !idx.data(presentation::WorkspaceTreeModel::IsProjectRole).toBool())
            continue;
        ids.append(idx.data(presentation::WorkspaceTreeModel::IdRole).toString());
    }
    return ids;
}

QStringList collectChatIds(const QAbstractItemModel *model, const QString &projectId)
{
    QStringList ids;
    for (int i = 0; i < model->rowCount(); ++i) {
        const QModelIndex idx = model->index(i, 0);
        if (!idx.data(presentation::WorkspaceTreeModel::IsProjectRole).toBool()
            && idx.data(presentation::WorkspaceTreeModel::ParentIdRole).toString() == projectId) {
            ids.append(idx.data(presentation::WorkspaceTreeModel::IdRole).toString());
        }
    }
    return ids;
}

bool writeTextFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    return f.write(data) == data.size();
}

}  // namespace

class TestWorkspaceUi : public QObject {
    Q_OBJECT

private slots:
    void testEmptyStateWithoutKey()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("ws"));
        storage::WorkspaceStore store(tmp.filePath(QStringLiteral("app")), clock, ids);
        presentation::WorkspaceViewModel vm(store, tmp.filePath(QStringLiteral("ui.ini")));

        QVERIFY(!vm.hasProjects());
        QVERIFY(!vm.hasActiveChat());
        QCOMPARE(vm.treeModel()->rowCount(), 0);
        QVERIFY(vm.activeChatPath().isEmpty());
        QVERIFY(!vm.contextBreadcrumb().isEmpty());
        QVERIFY(!vm.selectedProjectReadOnly());
    }

    void testCreateOpenUrlAndPreviewPath()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString appData = tmp.filePath(QStringLiteral("app"));
        const QString parentDir = tmp.filePath(QStringLiteral("Projects"));
        const QString parentUrl = QUrl::fromLocalFile(parentDir).toString();
        const QString uiIni = tmp.filePath(QStringLiteral("ui.ini"));

        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("p"));
        storage::WorkspaceStore store(appData, clock, ids);
        presentation::WorkspaceViewModel vm(store, uiIni);

        const QString preview = vm.previewProjectPath(parentUrl, QStringLiteral("Каталог"));
        QVERIFY(preview.startsWith(parentDir));

        QVERIFY(vm.createProject(parentUrl, QStringLiteral("Каталог")));
        QVERIFY(vm.hasProjects());
        QVERIFY(!vm.hasActiveChat());
        const QString projId = vm.selectedProjectId();
        const QString projPath = store.projectRoot(projId);
        QVERIFY(vm.lastNoticeMessage().isEmpty());
        QVERIFY(vm.createChat(projId, QStringLiteral("Обложка")));
        QVERIFY(vm.hasActiveChat());
        QVERIFY(vm.contextBreadcrumb().contains(QStringLiteral("Каталог")));
        QVERIFY(vm.contextBreadcrumb().contains(QStringLiteral("Обложка")));

        // Detach without deleting files, then reopen via file:// URL.
        QVERIFY(vm.detachProject(projId));
        QVERIFY(!vm.hasProjects());
        QVERIFY(QFileInfo::exists(projPath));
        QVERIFY(vm.openProject(QUrl::fromLocalFile(projPath).toString()));
        QVERIFY(vm.hasProjects());
        QCOMPARE(vm.selectedProjectId(), projId);
    }

    void testPinReorderAndPersistAcrossRestartWithoutRenamingDirs()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString appData = tmp.filePath(QStringLiteral("app"));
        const QString root = tmp.filePath(QStringLiteral("Root"));
        const QString uiIni = tmp.filePath(QStringLiteral("ui.ini"));

        QString p1, p2, p3, c1, c2, c3;
        QString c1DirBefore, c2DirBefore, c3DirBefore, p1DirBefore;

        {
            testsupport::FakeClock clock;
            testsupport::DeterministicIdGenerator ids(QStringLiteral("ord"));
            storage::WorkspaceStore store(appData, clock, ids);
            presentation::WorkspaceViewModel vm(store, uiIni);

            QVERIFY(vm.createProject(root, QStringLiteral("Первый")));
            p1 = vm.selectedProjectId();
            p1DirBefore = store.projectRoot(p1);
            QVERIFY(vm.createProject(root, QStringLiteral("Второй")));
            p2 = vm.selectedProjectId();
            QVERIFY(vm.createProject(root, QStringLiteral("Третий")));
            p3 = vm.selectedProjectId();

            QVERIFY(vm.createChat(p1, QStringLiteral("Чат А")));
            c1 = vm.selectedChatId();
            c1DirBefore = store.chatDir(c1);
            QVERIFY(vm.createChat(p1, QStringLiteral("Чат Б")));
            c2 = vm.selectedChatId();
            c2DirBefore = store.chatDir(c2);
            QVERIFY(vm.createChat(p1, QStringLiteral("Чат В")));
            c3 = vm.selectedChatId();
            c3DirBefore = store.chatDir(c3);

            // Pin p3 and p2 -> p3 must be first, p2 appended to end of pinned group.
            QVERIFY(vm.setPinned(p3, true));
            QVERIFY(vm.setPinned(p2, true));
            QCOMPARE(collectIds(vm.treeModel(), true), (QStringList{p3, p2, p1}));

            // Move p2 up inside pinned group.
            QVERIFY(vm.moveUp(p2, true));
            QCOMPARE(collectIds(vm.treeModel(), true), (QStringList{p2, p3, p1}));

            // Pin c3, reorder unpinned c2 above c1.
            QVERIFY(vm.setPinned(c3, true));
            QCOMPARE(collectChatIds(vm.treeModel(), p1), (QStringList{c3, c1, c2}));
            QVERIFY(vm.reorderByDrop(c2, false, p1, c1, false, p1, false));
            QCOMPARE(collectChatIds(vm.treeModel(), p1), (QStringList{c3, c2, c1}));

            // Directories must NEVER be renamed by reorder/pin.
            QCOMPARE(store.projectRoot(p1), p1DirBefore);
            QCOMPARE(store.chatDir(c1), c1DirBefore);
            QCOMPARE(store.chatDir(c2), c2DirBefore);
            QCOMPARE(store.chatDir(c3), c3DirBefore);

            // Select c2 so restart restores it.
            vm.selectItem(c2, false);
        }

        // Simulate restart.
        {
            testsupport::FakeClock clock;
            testsupport::DeterministicIdGenerator ids(QStringLiteral("ord2"));
            storage::WorkspaceStore store(appData, clock, ids);
            presentation::WorkspaceViewModel vm(store, uiIni);

            QCOMPARE(collectIds(vm.treeModel(), true), (QStringList{p2, p3, p1}));
            QCOMPARE(collectChatIds(vm.treeModel(), p1), (QStringList{c3, c2, c1}));
            QCOMPARE(vm.selectedProjectId(), p1);
            QCOMPARE(vm.selectedChatId(), c2);
        }
    }

    void testRejectCrossProjectAndCrossGroupDrops()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("drop"));
        storage::WorkspaceStore store(tmp.filePath(QStringLiteral("app")), clock, ids);
        presentation::WorkspaceViewModel vm(store, tmp.filePath(QStringLiteral("ui.ini")));
        const QString root = tmp.filePath(QStringLiteral("Root"));

        QVERIFY(vm.createProject(root, QStringLiteral("P1")));
        const QString p1 = vm.selectedProjectId();
        QVERIFY(vm.createProject(root, QStringLiteral("P2")));
        const QString p2 = vm.selectedProjectId();

        QVERIFY(vm.createChat(p1, QStringLiteral("C1")));
        const QString c1 = vm.selectedChatId();
        QVERIFY(vm.createChat(p1, QStringLiteral("C2")));
        const QString c2 = vm.selectedChatId();
        QVERIFY(vm.createChat(p2, QStringLiteral("C3")));
        const QString c3 = vm.selectedChatId();

        // Cross-project chat drop must fail.
        QVERIFY(!vm.reorderByDrop(c1, false, p1, c3, false, p2, false));
        QVERIFY(!vm.lastErrorMessage().isEmpty());
        QCOMPARE(collectChatIds(vm.treeModel(), p1), (QStringList{c1, c2}));
        QCOMPARE(collectChatIds(vm.treeModel(), p2), (QStringList{c3}));

        // Cross-group (pinned vs unpinned) drop must fail.
        QVERIFY(vm.setPinned(c1, true));
        QVERIFY(!vm.reorderByDrop(c2, false, p1, c1, false, p1, false));
        QVERIFY(!vm.lastErrorMessage().isEmpty());
        QCOMPARE(collectChatIds(vm.treeModel(), p1), (QStringList{c1, c2}));

        // Project onto chat drop must fail.
        QVERIFY(!vm.reorderByDrop(p1, true, {}, c3, false, p2, false));
        QVERIFY(!vm.lastErrorMessage().isEmpty());
    }

    void testReadOnlyLockedProjectBlocksMutations()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString appData = tmp.filePath(QStringLiteral("app"));
        const QString root = tmp.filePath(QStringLiteral("Root"));
        QString projPath;
        QString projId;

        {
            testsupport::FakeClock clock;
            testsupport::DeterministicIdGenerator ids(QStringLiteral("ro"));
            storage::WorkspaceStore store(appData, clock, ids);
            presentation::WorkspaceViewModel vm(store, tmp.filePath(QStringLiteral("ui.ini")));
            QVERIFY(vm.createProject(root, QStringLiteral("Занятый")));
            projId = vm.selectedProjectId();
            projPath = store.projectRoot(projId);
            QVERIFY(vm.createChat(projId, QStringLiteral("Чат")));
        }

        const QString lockPath = QDir(projPath).filePath(QStringLiteral(".gladmediagen.lock"));
        QProcess helper;
        helper.start(QString::fromUtf8(LOCK_HOLDER_HELPER_PATH), {lockPath});
        QVERIFY(helper.waitForStarted(5000));
        QVERIFY(helper.waitForReadyRead(5000));
        const QByteArray ack = helper.readAllStandardOutput();
        QVERIFY2(ack.contains("LOCKED"), ack.constData());

        {
            testsupport::FakeClock clock;
            testsupport::DeterministicIdGenerator ids(QStringLiteral("ro2"));
            storage::WorkspaceStore store(appData, clock, ids);
            presentation::WorkspaceViewModel vm(store, tmp.filePath(QStringLiteral("ui.ini")));

            QVERIFY(vm.selectedProjectReadOnly());
            QVERIFY(vm.readOnlyBannerText().contains(projPath));
            QVERIFY(!vm.createChat(projId, QStringLiteral("Заблокирован")));
            QVERIFY(!vm.lastErrorMessage().isEmpty());

            const QVariantMap info = vm.inspectTrashTarget(projId, true);
            QVERIFY(info.value(QStringLiteral("blocked")).toBool());
            QVERIFY(info.value(QStringLiteral("readOnly")).toBool());
            QVERIFY(!vm.confirmTrash(projId));
        }

        helper.write("\n");
        helper.waitForFinished(5000);
    }

    void testTrashInspectBlocksAndRefusalSafety()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString appData = tmp.filePath(QStringLiteral("app"));
        const QString root = tmp.filePath(QStringLiteral("Root"));
        RecordingTrashBackend trash;
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("tr"));
        storage::WorkspaceStore store(appData, clock, ids, &trash);
        presentation::WorkspaceViewModel vm(store, tmp.filePath(QStringLiteral("ui.ini")));

        QVERIFY(vm.createProject(root, QStringLiteral("Удаление")));
        const QString projId = vm.selectedProjectId();
        QVERIFY(vm.createChat(projId, QStringLiteral("Активный")));
        const QString chatId = vm.selectedChatId();
        const QString chatPath = store.chatDir(chatId);

        // Add active job -> trash must be blocked.
        const QString jobPath = QDir(chatPath).filePath(QStringLiteral("entries/req1/job.json"));
        const QJsonObject jobObj{
            {QStringLiteral("schemaVersion"), 1},
            {QStringLiteral("requestId"), QStringLiteral("req1")},
            {QStringLiteral("state"), QStringLiteral("polling")},
        };
        QVERIFY(writeTextFile(jobPath, QJsonDocument(jobObj).toJson()));

        QVariantMap activeInfo = vm.inspectTrashTarget(chatId, false);
        QVERIFY(activeInfo.value(QStringLiteral("blocked")).toBool());
        QVERIFY(activeInfo.value(QStringLiteral("hasActiveJobs")).toBool());
        QVERIFY(activeInfo.value(QStringLiteral("totalBytes")).toLongLong() > 0);
        QVERIFY(!vm.confirmTrash(chatId));

        // Finish job, add unknown file -> trash must still be blocked and report unknownFiles.
        const QJsonObject doneJob{
            {QStringLiteral("schemaVersion"), 1},
            {QStringLiteral("requestId"), QStringLiteral("req1")},
            {QStringLiteral("state"), QStringLiteral("succeeded")},
        };
        QVERIFY(writeTextFile(jobPath, QJsonDocument(doneJob).toJson()));
        const QString unknownFile = QDir(chatPath).filePath(QStringLiteral("notes.txt"));
        QVERIFY(writeTextFile(unknownFile, QByteArrayLiteral("user note")));

        QVariantMap unknownInfo = vm.inspectTrashTarget(chatId, false);
        QVERIFY(unknownInfo.value(QStringLiteral("blocked")).toBool());
        QVERIFY(!unknownInfo.value(QStringLiteral("unknownFiles")).toStringList().isEmpty());
        QVERIFY(!vm.confirmTrash(chatId));

        // Remove unknown file; simulate trash backend refusal -> nothing deleted.
        QVERIFY(QFile::remove(unknownFile));
        QVariantMap okInfo = vm.inspectTrashTarget(chatId, false);
        QVERIFY(!okInfo.value(QStringLiteral("blocked")).toBool());
        trash.failNext = true;
        QVERIFY(!vm.confirmTrash(chatId));
        QVERIFY(QFileInfo::exists(chatPath));
        QVERIFY(trash.trashedPaths.isEmpty());

        // Allow trash -> chat removed, selection cleared cleanly.
        trash.failNext = false;
        QVERIFY(vm.confirmTrash(chatId));
        QVERIFY(!QFileInfo::exists(chatPath));
        QCOMPARE(trash.trashedPaths.size(), 1);
        QVERIFY(!vm.hasActiveChat());
    }

    void testWorkspaceQmlAuditAndSmokeLaunch()
    {
        const QString qmlRoot = QString::fromUtf8(QML_SOURCE_DIR);
        const QStringList files = {
            QDir(qmlRoot).filePath(QStringLiteral("Workspace/WorkspacePanel.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("Workspace/CreateProjectDialog.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("Workspace/NamePromptDialog.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("Workspace/TrashConfirmDialog.qml")),
        };
        static const QRegularExpression hexColorRe(QStringLiteral("#[0-9a-fA-F]{3,8}\\b"));
        static const QRegularExpression directFsRe(QStringLiteral("\\b(FolderListModel|XMLHttpRequest|FileIO)\\b"));
        for (const QString &path : files) {
            QFile f(path);
            QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(path));
            const QString text = QString::fromUtf8(f.readAll());
            QVERIFY2(!hexColorRe.match(text).hasMatch(), qPrintable(path));
            QVERIFY2(!directFsRe.match(text).hasMatch(), qPrintable(path));
        }

        // Cohesion checks: unified panel header strip, framed action buttons, and Overlay-centered dialogs.
        {
            QFile panelFile(QDir(qmlRoot).filePath(QStringLiteral("Workspace/WorkspacePanel.qml")));
            QVERIFY(panelFile.open(QIODevice::ReadOnly));
            const QString panelText = QString::fromUtf8(panelFile.readAll());
            QVERIFY(panelText.contains(QStringLiteral("Theme.panelMenuHeight")));
            QVERIFY(!panelText.contains(QStringLiteral("subtle: true")));
            QVERIFY(!panelText.contains(QStringLiteral("Theme.spacingLarge + Theme.spacingSmall")));

            for (const QString &dlgName : {
                     QStringLiteral("Workspace/CreateProjectDialog.qml"),
                     QStringLiteral("Workspace/NamePromptDialog.qml"),
                     QStringLiteral("Workspace/TrashConfirmDialog.qml")}) {
                QFile dlgFile(QDir(qmlRoot).filePath(dlgName));
                QVERIFY(dlgFile.open(QIODevice::ReadOnly));
                const QString dlgText = QString::fromUtf8(dlgFile.readAll());
                QVERIFY2(dlgText.contains(QStringLiteral("parent: Overlay.overlay")), qPrintable(dlgName));
            }
        }

        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString appBin = QString::fromUtf8(APP_BINARY_PATH);
        for (const QString &theme : {QStringLiteral("light"), QStringLiteral("dark")}) {
            QProcess proc;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
            proc.setProcessEnvironment(env);
            proc.start(appBin, {
                QStringLiteral("--smoke-exit"),
                QStringLiteral("--theme"), theme,
                QStringLiteral("--data-dir"), tmp.filePath(QStringLiteral("smoke_") + theme),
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

    void testDuplicateChatNamesSwitchEmitsSelectionChanged()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("dup"));
        storage::WorkspaceStore store(tmp.filePath(QStringLiteral("app")), clock, ids);
        presentation::WorkspaceViewModel vm(store, tmp.filePath(QStringLiteral("ui.ini")));

        QVERIFY(vm.createProject(tmp.filePath(QStringLiteral("Root")), QStringLiteral("Proj")));
        const QString projId = vm.selectedProjectId();
        QVERIFY(vm.createChat(projId, QStringLiteral("Новый чат")));
        const QString chatA = vm.selectedChatId();
        QVERIFY(vm.createChat(projId, QStringLiteral("Новый чат")));
        const QString chatB = vm.selectedChatId();
        QVERIFY(chatA != chatB);

        QStringList seenChatIds;
        QObject::connect(&vm, &presentation::WorkspaceViewModel::selectionChanged, &vm, [&]() {
            seenChatIds.append(vm.selectedChatId());
        });

        vm.selectItem(chatA, false);
        QCOMPARE(vm.selectedChatId(), chatA);
        vm.selectItem(chatB, false);
        QCOMPARE(vm.selectedChatId(), chatB);
        QCOMPARE(seenChatIds, (QStringList{chatA, chatB}));
    }

    void testOpenItemFolderInvokesOpenerAndRowInfo()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("fld"));
        storage::WorkspaceStore store(tmp.filePath(QStringLiteral("app")), clock, ids);
        presentation::WorkspaceViewModel vm(store, tmp.filePath(QStringLiteral("ui.ini")));

        QStringList opened;
        vm.setFolderOpenerForTests([&opened](const QString &path) {
            opened.append(path);
            return true;
        });

        QVERIFY(vm.createProject(tmp.filePath(QStringLiteral("Root")), QStringLiteral("Папка")));
        const QString projId = vm.selectedProjectId();
        QVERIFY(vm.openItemFolder(projId, true));
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.first(), store.projectRoot(projId));

        const QVariantMap info = vm.rowInfo(0);
        QCOMPARE(info.value(QStringLiteral("itemId")).toString(), projId);
        QVERIFY(info.value(QStringLiteral("isProject")).toBool());
    }
};

QTEST_MAIN(TestWorkspaceUi)
#include "test_workspace_ui.moc"
