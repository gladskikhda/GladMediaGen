#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QProcess>
#include <QTest>
#include <QTimeZone>

#include "DeterministicIdGenerator.h"
#include "FakeClock.h"
#include "TempDirGuard.h"
#include "domain/workspace/PathSafety.h"
#include "storage/AtomicJson.h"
#include "storage/ChatStore.h"
#include "storage/ITrashBackend.h"
#include "storage/StorageMigration.h"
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
        const bool removed = QDir(path).removeRecursively();
        if (!removed) {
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

class RejectingWritePolicy final : public storage::IWritePolicy {
public:
    bool reject = false;
    domain::ErrorCode errorCode = domain::ErrorCode::DiskFull;

    domain::Status checkBeforeWrite(const QString &, qint64) const override
    {
        if (reject) {
            return domain::Status::failure(domain::Error{
                errorCode,
                std::nullopt,
                QStringLiteral("Simulated disk full"),
                domain::RetryKind::UserDecision,
            });
        }
        return domain::Status::success();
    }
};

QByteArray readFixture(const QString &name)
{
    const QString path = QDir(QString::fromUtf8(STORAGE_FIXTURES_DIR)).filePath(name);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

}  // namespace

class TestStorage : public QObject {
    Q_OBJECT

private slots:
    void testCreateTwoProjectsThreeChatsCyrillicAndRestart()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString appData = tmp.filePath(QStringLiteral("Данные приложения"));
        const QString root = tmp.filePath(QStringLiteral("Мои проекты с пробелами"));

        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("obj"));

        QString proj1Id;
        QString proj2Id;
        QString chat1Id;
        QString chat2Id;
        QString chat3Id;
        QString proj1Dir;

        {
            storage::WorkspaceStore ws(appData, clock, ids);
            const auto p1 = ws.createProject(root, QStringLiteral("Каталог"));
            QVERIFY(p1.ok());
            proj1Id = p1.value().id;
            proj1Dir = p1.value().rootPath;

            const auto p2 = ws.createProject(root, QStringLiteral("Эскизы"));
            QVERIFY(p2.ok());
            proj2Id = p2.value().id;

            const auto c1 = ws.createChat(proj1Id, QStringLiteral("Обложка"));
            const auto c2 = ws.createChat(proj1Id, QStringLiteral("Ролик"));
            const auto c3 = ws.createChat(proj2Id, QStringLiteral("Тест"));
            QVERIFY(c1.ok() && c2.ok() && c3.ok());
            chat1Id = c1.value().id;
            chat2Id = c2.value().id;
            chat3Id = c3.value().id;

            // Pin second project and second chat; they should move to front of their groups.
            QVERIFY(ws.setPinned(proj2Id, true).ok());
            QVERIFY(ws.setPinned(chat2Id, true).ok());
            // Rename without renaming directories.
            QVERIFY(ws.renameProject(proj1Id, QStringLiteral("Каталог переименован")).ok());
            QCOMPARE(ws.projectRoot(proj1Id), proj1Dir);

            // Moving a chat to another project is forbidden.
            const auto badMove = ws.reorder(proj2Id, chat1Id, QString());
            QVERIFY(!badMove.ok());
            QCOMPARE(badMove.error().code, domain::ErrorCode::Conflict);
        }

        // Restart: new WorkspaceStore reads workspace.json and manifests.
        {
            storage::WorkspaceStore ws(appData, clock, ids);
            const auto projects = ws.listProjects();
            QCOMPARE(projects.size(), 2);
            QCOMPARE(projects[0].id, proj2Id);
            QVERIFY(projects[0].pinned);
            QCOMPARE(projects[1].id, proj1Id);
            QCOMPARE(projects[1].title, QStringLiteral("Каталог переименован"));

            const auto chatsP1 = ws.listChats(proj1Id);
            QCOMPARE(chatsP1.size(), 2);
            QCOMPARE(chatsP1[0].id, chat2Id);
            QVERIFY(chatsP1[0].pinned);
            QCOMPARE(chatsP1[1].id, chat1Id);

            const auto chatsP2 = ws.listChats(proj2Id);
            QCOMPARE(chatsP2.size(), 1);
            QCOMPARE(chatsP2[0].id, chat3Id);
        }
    }

    void testCrossProcessLockEnforcesReadOnly()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString appData = tmp.filePath(QStringLiteral("appdata"));
        const QString root = tmp.filePath(QStringLiteral("projects"));

        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("lock"));

        QString projDir;
        {
            storage::WorkspaceStore ws(appData, clock, ids);
            const auto p = ws.createProject(root, QStringLiteral("LockedProject"));
            QVERIFY(p.ok());
            projDir = p.value().rootPath;
        }

        const QString lockPath = QDir(projDir).filePath(QStringLiteral(".gladmediagen.lock"));
        QProcess helper;
        helper.start(QString::fromUtf8(LOCK_HOLDER_HELPER_PATH), QStringList{lockPath});
        QVERIFY(helper.waitForStarted(3000));
        QVERIFY(helper.waitForReadyRead(3000));
        const QByteArray line = helper.readAllStandardOutput().trimmed();
        QCOMPARE(line, QByteArray("LOCKED"));

        {
            storage::WorkspaceStore ws2(appData, clock, ids);
            const auto opened = ws2.open(projDir);
            QVERIFY(opened.ok());
            QVERIFY(opened.value().readOnly);

            const auto chatRes = ws2.createChat(opened.value().id, QStringLiteral("ShouldFail"));
            QVERIFY(!chatRes.ok());
            QCOMPARE(chatRes.error().code, domain::ErrorCode::Conflict);

            const auto renameRes = ws2.renameProject(opened.value().id, QStringLiteral("ShouldFail"));
            QVERIFY(!renameRes.ok());
            QCOMPARE(renameRes.error().code, domain::ErrorCode::Conflict);
        }

        helper.write("q\n");
        helper.closeWriteChannel();
        QVERIFY(helper.waitForFinished(3000));

        // After lock release, reopening gives write access again.
        storage::WorkspaceStore ws3(appData, clock, ids);
        const auto reopened = ws3.open(projDir);
        QVERIFY(reopened.ok());
        QVERIFY(!reopened.value().readOnly);
        QVERIFY(ws3.createChat(reopened.value().id, QStringLiteral("NowWritable")).ok());
    }

    void testPathSafetyRejectsTraversalAndSymlinks()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.filePath(QStringLiteral("root"));
        const QString outside = tmp.filePath(QStringLiteral("outside"));
        QVERIFY(tmp.mkpath(QStringLiteral("root/sub")));
        QVERIFY(tmp.mkpath(QStringLiteral("outside")));
        QVERIFY(tmp.writeFile(QStringLiteral("outside/secret.txt"), "keep-me"));

        QVERIFY(domain::isPathWithinRoot(root, QDir(root).filePath(QStringLiteral("sub"))));
        QVERIFY(!domain::isPathWithinRoot(root, QStringLiteral("../outside")));
        QVERIFY(!domain::isPathWithinRoot(root, outside));
        QVERIFY(!domain::isSafePathSegment(QStringLiteral("..")));
        QVERIFY(!domain::isSafePathSegment(QStringLiteral("a/b")));
        QVERIFY(!domain::isSafePathSegment(QStringLiteral(".")));

        const QString linkPath = QDir(root).filePath(QStringLiteral("sub/escape-link"));
        QVERIFY(QFile::link(outside, linkPath));
        QVERIFY(!domain::isPathWithinRoot(root, linkPath));
        QVERIFY(domain::containsSymlinkEscape(root, root));

        // External file must remain intact.
        bool ok = false;
        QCOMPARE(tmp.readFile(QStringLiteral("outside/secret.txt"), &ok), QByteArray("keep-me"));
        QVERIFY(ok);
    }

    void testUnknownFilesAndRefusedTrashBlockRemoval()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString appData = tmp.filePath(QStringLiteral("appdata"));
        const QString root = tmp.filePath(QStringLiteral("projects"));
        const QString externalFile = tmp.filePath(QStringLiteral("external.bin"));
        QVERIFY(tmp.writeFile(QStringLiteral("external.bin"), "untouched"));

        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("tr"));
        RecordingTrashBackend trash;

        storage::WorkspaceStore ws(appData, clock, ids, &trash);
        const auto p = ws.createProject(root, QStringLiteral("CleanProject"));
        QVERIFY(p.ok());
        const auto c = ws.createChat(p.value().id, QStringLiteral("Chat1"));
        QVERIFY(c.ok());

        // Add unknown file inside chat -> trash must be blocked.
        const QString chatPath = ws.chatDir(c.value().id);
        const QString unknownFile = QDir(chatPath).filePath(QStringLiteral("stray-notes.txt"));
        QFile uf(unknownFile);
        QVERIFY(uf.open(QIODevice::WriteOnly));
        uf.write("user data");
        uf.close();

        QVERIFY(!ws.detectUnknownFiles(c.value().id).isEmpty());
        const auto blockedRes = ws.trash(c.value().id);
        QVERIFY(!blockedRes.ok());
        QCOMPARE(blockedRes.error().code, domain::ErrorCode::Conflict);
        QVERIFY(QFileInfo::exists(unknownFile));

        // Remove unknown file, then simulate trash refusal -> must NOT permanently delete.
        QVERIFY(QFile::remove(unknownFile));
        trash.failNext = true;
        const auto refusedRes = ws.trash(c.value().id);
        QVERIFY(!refusedRes.ok());
        QCOMPARE(refusedRes.error().code, domain::ErrorCode::PermissionDenied);
        QVERIFY(QFileInfo::exists(chatPath));
        QCOMPARE(ws.listChats(p.value().id).size(), 1);

        // Allow trash -> chat removed, external file untouched.
        trash.failNext = false;
        QVERIFY(ws.trash(c.value().id).ok());
        QCOMPARE(ws.listChats(p.value().id).size(), 0);
        QVERIFY(QFileInfo::exists(externalFile));
        bool ok = false;
        QCOMPARE(tmp.readFile(QStringLiteral("external.bin"), &ok), QByteArray("untouched"));
        QVERIFY(ok);
    }

    void testDetachProjectLeavesDiskUntouched()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("det"));
        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);

        const auto p = ws.createProject(tmp.filePath(QStringLiteral("p")), QStringLiteral("KeepOnDisk"));
        QVERIFY(p.ok());
        const QString projPath = p.value().rootPath;

        QVERIFY(ws.detachProject(p.value().id).ok());
        QCOMPARE(ws.listProjects().size(), 0);
        QVERIFY(QFileInfo::exists(QDir(projPath).filePath(QStringLiteral("project.json"))));
    }

    void testDraftConflictDiskFullAndActiveJobBlocksTrash()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        RejectingWritePolicy writePolicy;
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("dr"));

        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids, nullptr, &writePolicy);
        storage::ChatStore chats(ws, clock);

        const auto p = ws.createProject(tmp.filePath(QStringLiteral("p")), QStringLiteral("Drafts"));
        QVERIFY(p.ok());
        const auto c = ws.createChat(p.value().id, QStringLiteral("Main"));
        QVERIFY(c.ok());

        domain::Draft d;
        d.prompt = QStringLiteral("First prompt");
        const auto rev1 = chats.saveDraft(c.value().id, 0, d);
        QVERIFY(rev1.ok());
        QCOMPARE(rev1.value(), domain::Revision(1));

        // Stale revision returns conflict without overwriting newer draft.
        d.prompt = QStringLiteral("Stale overwrite");
        const auto conflict = chats.saveDraft(c.value().id, 0, d);
        QVERIFY(!conflict.ok());
        QCOMPARE(conflict.error().code, domain::ErrorCode::Conflict);

        // Simulated disk full leaves previous valid draft intact.
        writePolicy.reject = true;
        d.prompt = QStringLiteral("Should fail on disk full");
        const auto diskFull = chats.saveDraft(c.value().id, 1, d);
        QVERIFY(!diskFull.ok());
        QCOMPARE(diskFull.error().code, domain::ErrorCode::DiskFull);
        writePolicy.reject = false;

        const auto loaded = chats.loadDraft(c.value().id);
        QVERIFY(loaded.ok());
        QCOMPARE(loaded.value().revision, domain::Revision(1));
        QCOMPARE(loaded.value().prompt, QStringLiteral("First prompt"));

        // Immutable history + staging + job transitions.
        domain::RequestSnapshot snap;
        snap.requestId = QStringLiteral("req-0001");
        snap.chatId = c.value().id;
        snap.draftRevision = 1;
        snap.createdUtc = clock.nowUtc();
        snap.prompt = QStringLiteral("First prompt");
        snap.providerId = QStringLiteral("demo");
        snap.modelId = QStringLiteral("demo/image");
        snap.mode = QStringLiteral("text");
        snap.adapterVersion = QStringLiteral("1");

        QVERIFY(chats.commitRequest(snap).ok());
        QVERIFY(chats.hasCommittedDraftRevision(c.value().id, 1));

        // Duplicate requestId must fail (history is immutable).
        const auto dup = chats.commitRequest(snap);
        QVERIFY(!dup.ok());
        QCOMPARE(dup.error().code, domain::ErrorCode::Conflict);

        // Active (queued) job blocks trash.
        QVERIFY(ws.hasActiveJobs(c.value().id));
        const auto trashActive = ws.trash(c.value().id);
        QVERIFY(!trashActive.ok());
        QCOMPARE(trashActive.error().code, domain::ErrorCode::Conflict);

        // Transition queued -> submitting -> unknown (non-active) -> check wrong expected state.
        const auto badTrans = chats.transition(
            snap.requestId,
            domain::JobState::Polling,
            domain::JobState::Succeeded,
            {});
        QVERIFY(!badTrans.ok());
        QCOMPARE(badTrans.error().code, domain::ErrorCode::Conflict);

        QVERIFY(chats.transition(snap.requestId, domain::JobState::Queued, domain::JobState::Submitting, {}).ok());
        QVERIFY(chats.transition(snap.requestId, domain::JobState::Submitting, domain::JobState::Unknown, {}).ok());
        QVERIFY(!ws.hasActiveJobs(c.value().id));

        // Ignore leftover .staging-* directory when paging history.
        const QString fakeStaging = QDir(ws.chatDir(c.value().id))
                                        .filePath(QStringLiteral("entries/.staging-incomplete"));
        QVERIFY(QDir().mkpath(fakeStaging));
        const auto page = chats.page(c.value().id, std::nullopt, 10);
        QVERIFY(page.ok());
        QCOMPARE(page.value().size(), 1);
        QCOMPARE(page.value()[0].request.requestId, QStringLiteral("req-0001"));
        QCOMPARE(page.value()[0].job.state, domain::JobState::Unknown);
    }

    void testMigrationV0ToV1AndFutureVersionRejection()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString appData = tmp.filePath(QStringLiteral("app"));
        const QString projPath = tmp.filePath(QStringLiteral("legacy-proj"));
        const QString chatPath = QDir(projPath).filePath(QStringLiteral("chat-v0-1"));
        QVERIFY(QDir().mkpath(chatPath));

        QVERIFY(tmp.writeFile(QStringLiteral("legacy-proj/project.json"), readFixture(QStringLiteral("project_v0.json"))));
        QVERIFY(tmp.writeFile(QStringLiteral("legacy-proj/chat-v0-1/chat.json"), readFixture(QStringLiteral("chat_v0.json"))));
        QVERIFY(tmp.writeFile(QStringLiteral("legacy-proj/chat-v0-1/draft.json"), readFixture(QStringLiteral("draft_v0.json"))));

        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("mig"));
        storage::WorkspaceStore ws(appData, clock, ids);
        storage::ChatStore chats(ws, clock);

        const auto opened = ws.open(projPath);
        QVERIFY(opened.ok());
        QCOMPARE(opened.value().id, QStringLiteral("proj-v0-legacy"));
        QVERIFY(QFileInfo::exists(QDir(projPath).filePath(QStringLiteral("project.json.bak"))));

        const auto draft = chats.loadDraft(QStringLiteral("chat-v0-1"));
        QVERIFY(draft.ok());
        QCOMPARE(draft.value().revision, domain::Revision(3));
        QCOMPARE(draft.value().prompt, QStringLiteral("Сохраненный черновик из старой версии v0"));
        QVERIFY(QFileInfo::exists(QDir(chatPath).filePath(QStringLiteral("draft.json.bak"))));

        // Re-running migration is idempotent.
        const auto second = storage::loadAndMigrateJson(
            QDir(projPath).filePath(QStringLiteral("project.json")),
            storage::DocumentKind::Project,
            false);
        QVERIFY(second.ok());
        QVERIFY(!second.value().migrated);
        QCOMPARE(second.value().fromVersion, 1);

        // Future schemaVersion (99) is rejected without overwriting.
        const QByteArray futureJson = R"({"schemaVersion": 99, "id": "future", "title": "Future"})";
        QVERIFY(tmp.writeFile(QStringLiteral("future-proj/project.json"), futureJson));
        const auto futureRes = ws.open(tmp.filePath(QStringLiteral("future-proj")));
        QVERIFY(!futureRes.ok());
        QCOMPARE(futureRes.error().code, domain::ErrorCode::Conflict);
        bool ok = false;
        QCOMPARE(tmp.readFile(QStringLiteral("future-proj/project.json"), &ok), futureJson);
        QVERIFY(ok);
    }

    void testCorruptedJsonOrphanChatAndMovedProject()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("rec"));

        // Corrupted JSON.
        QVERIFY(tmp.writeFile(QStringLiteral("bad/project.json"), "{not valid json"));
        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        const auto badOpen = ws.open(tmp.filePath(QStringLiteral("bad")));
        QVERIFY(!badOpen.ok());
        QCOMPARE(badOpen.error().code, domain::ErrorCode::InvalidProfile);

        // Orphan chat recovery.
        const auto p = ws.createProject(tmp.filePath(QStringLiteral("root")), QStringLiteral("Proj"));
        QVERIFY(p.ok());
        const QString orphanDir = QDir(p.value().rootPath).filePath(QStringLiteral("orphan-chat"));
        QVERIFY(QDir().mkpath(orphanDir));
        const QJsonObject orphanManifest{
            {QStringLiteral("schemaVersion"), 1},
            {QStringLiteral("id"), QStringLiteral("chat-orphan-1")},
            {QStringLiteral("title"), QStringLiteral("Recovered Chat")},
            {QStringLiteral("projectId"), p.value().id},
        };
        QVERIFY(storage::writeJsonAtomic(
                    QDir(orphanDir).filePath(QStringLiteral("chat.json")),
                    orphanManifest)
                    .ok());
        QCOMPARE(ws.orphanChatDirs(p.value().id), QStringList{QStringLiteral("orphan-chat")});
        const auto rec = ws.recoverChat(p.value().id, QStringLiteral("orphan-chat"));
        QVERIFY(rec.ok());
        QCOMPARE(rec.value().id, QStringLiteral("chat-orphan-1"));
        QVERIFY(ws.orphanChatDirs(p.value().id).isEmpty());

        // Duplicate UUID at another existing path must fail (no auto-merge).
        const QString dupDir = tmp.filePath(QStringLiteral("dup-copy"));
        QVERIFY(QDir().mkpath(dupDir));
        QFile::copy(
            QDir(p.value().rootPath).filePath(QStringLiteral("project.json")),
            QDir(dupDir).filePath(QStringLiteral("project.json")));
        const auto dupRes = ws.open(dupDir);
        QVERIFY(!dupRes.ok());
        QCOMPARE(dupRes.error().code, domain::ErrorCode::Conflict);

        // Moved project (original path gone) rebinds by UUID.
        const QString movedDir = tmp.filePath(QStringLiteral("moved-proj"));
        QVERIFY(QDir().rename(p.value().rootPath, movedDir));
        const auto movedRes = ws.open(movedDir);
        QVERIFY(movedRes.ok());
        QCOMPARE(movedRes.value().id, p.value().id);
        QCOMPARE(movedRes.value().rootPath, QFileInfo(movedDir).canonicalFilePath());
    }
};

QTEST_MAIN(TestStorage)
#include "test_storage.moc"
