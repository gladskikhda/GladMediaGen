#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>
#include <QUrl>

#include "DeterministicIdGenerator.h"
#include "FakeClock.h"
#include "TempDirGuard.h"
#include "media/MediaStore.h"
#include "presentation/composer/ComposerViewModel.h"
#include "storage/ChatStore.h"
#include "storage/WorkspaceStore.h"

using namespace gladmediagen;

namespace {

QString fixturePath(const QString &name)
{
    return QDir(QString::fromUtf8(MEDIA_FIXTURES_DIR)).filePath(name);
}

bool waitForImports(presentation::ComposerViewModel &vm, int timeoutMs = 5000)
{
    return QTest::qWaitFor([&vm]() { return vm.activeImportCount() == 0; }, timeoutMs);
}

}  // namespace

class TestComposerUi : public QObject {
    Q_OBJECT

private slots:
    void testDisabledWithoutActiveChat()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("c"));
        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        storage::ChatStore cs(ws, clock);
        media::MediaStore ms(ws, ids, tmp.filePath(QStringLiteral("thumbs")));
        presentation::ComposerViewModel vm(ws, cs, ms, ids);

        QVERIFY(!vm.canEdit());
        QVERIFY(!vm.canSubmit());
        vm.setPrompt(QStringLiteral("Should be ignored"));
        QVERIFY(vm.prompt().isEmpty());
    }

    void testTenImagesVideoAudioGroupingAndStableCounters()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("mix"));
        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        storage::ChatStore cs(ws, clock);
        media::MediaStore ms(ws, ids, tmp.filePath(QStringLiteral("thumbs")));
        presentation::ComposerViewModel vm(ws, cs, ms, ids);

        const auto proj = ws.createProject(tmp.filePath(QStringLiteral("Projects")), QStringLiteral("Mix"));
        QVERIFY(proj.ok());
        const auto chat = ws.createChat(proj.value().id, QStringLiteral("Main"));
        QVERIFY(chat.ok());
        vm.setActiveChat(chat.value().id);
        QVERIFY(vm.canEdit());

        QStringList files;
        for (int i = 0; i < 10; ++i)
            files.append(fixturePath(QStringLiteral("sample.png")));
        files.append(fixturePath(QStringLiteral("sample.mp4")));
        files.append(fixturePath(QStringLiteral("sample.wav")));
        vm.attachFiles(files);
        QVERIFY(waitForImports(vm, 10000));

        QCOMPARE(vm.imageAttachments().size(), 10);
        QCOMPARE(vm.videoAttachments().size(), 1);
        QCOMPARE(vm.audioAttachments().size(), 1);
        QCOMPARE(vm.imageAttachments().first().toMap().value(QStringLiteral("tag")).toString(),
                 QStringLiteral("@image1"));
        QCOMPARE(vm.imageAttachments().last().toMap().value(QStringLiteral("tag")).toString(),
                 QStringLiteral("@image10"));
        QCOMPARE(vm.videoAttachments().first().toMap().value(QStringLiteral("tag")).toString(),
                 QStringLiteral("@video1"));
        QCOMPARE(vm.audioAttachments().first().toMap().value(QStringLiteral("tag")).toString(),
                 QStringLiteral("@audio1"));

        vm.setPrompt(QStringLiteral("Combine @image1 and @image10 with @video1 and @audio1"));
        QVERIFY(vm.canSubmit());
        QCOMPARE(vm.allAttachments().size(), 12);
        QCOMPARE(vm.allAttachments().first().toMap().value(QStringLiteral("kind")).toString(), QStringLiteral("image"));
        QCOMPARE(vm.allAttachments().at(10).toMap().value(QStringLiteral("kind")).toString(), QStringLiteral("video"));
        QCOMPARE(vm.allAttachments().last().toMap().value(QStringLiteral("kind")).toString(), QStringLiteral("audio"));

        // Delete @image1 -> remaining images renumber densely to @image1..@image9 and prompt tags rewrite automatically.
        QVERIFY(vm.removeAttachment(QStringLiteral("@image1")));
        QCOMPARE(vm.imageAttachments().size(), 9);
        QCOMPARE(vm.imageAttachments().first().toMap().value(QStringLiteral("tag")).toString(),
                 QStringLiteral("@image1"));
        QCOMPARE(vm.imageAttachments().last().toMap().value(QStringLiteral("tag")).toString(),
                 QStringLiteral("@image9"));
        QVERIFY(vm.brokenTags().isEmpty());
        QVERIFY(vm.prompt().contains(QStringLiteral("@image9")));
        QVERIFY(!vm.prompt().contains(QStringLiteral("@image10")));
        QVERIFY(vm.canSubmit());

        // Next imported image receives dense @image10.
        vm.attachFiles({fixturePath(QStringLiteral("sample.png"))});
        QVERIFY(waitForImports(vm));
        QCOMPARE(vm.imageAttachments().last().toMap().value(QStringLiteral("tag")).toString(),
                 QStringLiteral("@image10"));

        // Removing all images resets image counter back to @image1.
        while (!vm.imageAttachments().isEmpty()) {
            const QString tag = vm.imageAttachments().first().toMap().value(QStringLiteral("tag")).toString();
            QVERIFY(vm.removeAttachment(tag));
        }
        vm.attachFiles({fixturePath(QStringLiteral("sample.png"))});
        QVERIFY(waitForImports(vm));
        QCOMPARE(vm.imageAttachments().first().toMap().value(QStringLiteral("tag")).toString(),
                 QStringLiteral("@image1"));

        // Explicit First/Last frame role assignment stays unique.
        vm.attachFiles({fixturePath(QStringLiteral("sample.png"))});
        QVERIFY(waitForImports(vm));
        QVERIFY(vm.setAttachmentRole(QStringLiteral("@image1"), QStringLiteral("first_frame")));
        QVERIFY(vm.setAttachmentRole(QStringLiteral("@image2"), QStringLiteral("first_frame")));
        int firstCount = 0;
        for (const auto &v : vm.imageAttachments()) {
            if (v.toMap().value(QStringLiteral("role")).toString() == QLatin1String("first_frame"))
                ++firstCount;
        }
        QCOMPARE(firstCount, 1);
    }

    void testPendingProjectComposerAutoCreatesChat()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("lazy"));
        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        storage::ChatStore cs(ws, clock);
        media::MediaStore ms(ws, ids, tmp.filePath(QStringLiteral("thumbs")));
        presentation::ComposerViewModel vm(ws, cs, ms, ids);

        const auto proj = ws.createProject(tmp.filePath(QStringLiteral("Projects")), QStringLiteral("Lazy"));
        QVERIFY(proj.ok());
        int createdCount = 0;
        vm.setEnsureChatCallback([&](const QString &pid) -> QString {
            ++createdCount;
            const auto c = ws.createChat(pid, QStringLiteral("Новый чат"));
            return c.ok() ? c.value().id : QString();
        });

        vm.setActiveContext(proj.value().id, QString());
        QVERIFY(vm.canEdit());
        vm.setPrompt(QStringLiteral("First prompt"));
        QVERIFY(vm.canSubmit());
        QVERIFY(vm.requestSubmit());
        QCOMPARE(createdCount, 1);
        QVERIFY(!vm.activeChatId().isEmpty());
        QCOMPARE(cs.loadDraft(vm.activeChatId()).value().prompt, QStringLiteral("First prompt"));
    }

    void testFramesModeSlotsPromoteAndSwap()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("frm"));
        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        storage::ChatStore cs(ws, clock);
        media::MediaStore ms(ws, ids, tmp.filePath(QStringLiteral("thumbs")));
        presentation::ComposerViewModel vm(ws, cs, ms, ids);

        const auto p = ws.createProject(tmp.filePath(QStringLiteral("P")), QStringLiteral("Frames"));
        const auto c = ws.createChat(p.value().id, QStringLiteral("C"));
        vm.setActiveChat(c.value().id);

        vm.attachFiles({
            fixturePath(QStringLiteral("sample.png")),
            fixturePath(QStringLiteral("sample.png")),
            fixturePath(QStringLiteral("sample.png")),
            fixturePath(QStringLiteral("sample.mp4")),
        });
        QVERIFY(waitForImports(vm, 10000));
        QCOMPARE(vm.imageAttachments().size(), 3);
        QCOMPARE(vm.videoAttachments().size(), 1);

        // Switching to frames mode keeps only first 2 images as first/last frame and drops the rest.
        vm.syncFramesMode(true);
        QCOMPARE(vm.imageAttachments().size(), 2);
        QCOMPARE(vm.videoAttachments().size(), 0);
        QCOMPARE(vm.firstFrameAttachment().value(QStringLiteral("role")).toString(), QStringLiteral("first_frame"));
        QCOMPARE(vm.lastFrameAttachment().value(QStringLiteral("role")).toString(), QStringLiteral("last_frame"));
        const QString firstAssetBefore = vm.firstFrameAttachment().value(QStringLiteral("assetId")).toString();
        const QString lastAssetBefore = vm.lastFrameAttachment().value(QStringLiteral("assetId")).toString();

        QVERIFY(vm.swapFrameSlots());
        QCOMPARE(vm.firstFrameAttachment().value(QStringLiteral("assetId")).toString(), lastAssetBefore);
        QCOMPARE(vm.lastFrameAttachment().value(QStringLiteral("assetId")).toString(), firstAssetBefore);

        QVERIFY(vm.clearFrameSlot(QStringLiteral("last_frame")));
        QVERIFY(vm.lastFrameAttachment().isEmpty());
        QCOMPARE(vm.imageAttachments().size(), 1);
    }

    void testClearDraftAndAutocompleteMetadata()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("clr"));
        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        storage::ChatStore cs(ws, clock);
        media::MediaStore ms(ws, ids, tmp.filePath(QStringLiteral("thumbs")));
        presentation::ComposerViewModel vm(ws, cs, ms, ids);

        const auto p = ws.createProject(tmp.filePath(QStringLiteral("P")), QStringLiteral("Clear"));
        const auto c = ws.createChat(p.value().id, QStringLiteral("C"));
        vm.setActiveChat(c.value().id);

        vm.updateModelSelection(
            QStringLiteral("demo"),
            QStringLiteral("demo/video"),
            QStringLiteral("reference"),
            {{QStringLiteral("duration"), 5}});
        vm.attachFiles({
            fixturePath(QStringLiteral("sample.png")),
            fixturePath(QStringLiteral("sample.mp4")),
        });
        QVERIFY(waitForImports(vm, 10000));
        vm.setPrompt(QStringLiteral("Use @image1 and @video1"));

        const QVariantMap ac = vm.autocompleteForCursor(QStringLiteral("@"), 1);
        QVERIFY(ac.value(QStringLiteral("active")).toBool());
        const QVariantList suggestions = ac.value(QStringLiteral("suggestions")).toList();
        QCOMPARE(suggestions.size(), 2);
        QSet<QString> kinds;
        for (const auto &v : suggestions) {
            const QVariantMap item = v.toMap();
            kinds.insert(item.value(QStringLiteral("kind")).toString());
            QVERIFY(item.contains(QStringLiteral("thumbnailUrl")));
        }
        QVERIFY(kinds.contains(QStringLiteral("image")));
        QVERIFY(kinds.contains(QStringLiteral("video")));

        QVERIFY(vm.clearDraft());
        QVERIFY(vm.prompt().isEmpty());
        QVERIFY(vm.allAttachments().isEmpty());
        QVERIFY(!vm.clearDraft());

        // Model selection and parameters stay intact after clearing draft.
        QCOMPARE(vm.selectedProviderId(), QStringLiteral("demo"));
        QCOMPARE(vm.selectedModelId(), QStringLiteral("demo/video"));
        QCOMPARE(vm.selectedMode(), QStringLiteral("reference"));
        QCOMPARE(vm.parameterValues().value(QStringLiteral("duration")).toInt(), 5);

        // Next attached image resets cleanly to @image1.
        vm.attachFiles({fixturePath(QStringLiteral("sample.png"))});
        QVERIFY(waitForImports(vm));
        QCOMPARE(vm.imageAttachments().first().toMap().value(QStringLiteral("tag")).toString(),
                 QStringLiteral("@image1"));
    }

    void testAutosaveSwitchRestartAndConflictSafety()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString appData = tmp.filePath(QStringLiteral("app"));
        const QString root = tmp.filePath(QStringLiteral("Projects"));
        const QString thumbs = tmp.filePath(QStringLiteral("thumbs"));

        QString chat1Id;
        QString chat2Id;
        {
            testsupport::FakeClock clock;
            testsupport::DeterministicIdGenerator ids(QStringLiteral("save"));
            storage::WorkspaceStore ws(appData, clock, ids);
            storage::ChatStore cs(ws, clock);
            media::MediaStore ms(ws, ids, thumbs);
            presentation::ComposerViewModel vm(ws, cs, ms, ids);
            vm.setAutosaveIntervalMs(50);

            const auto p = ws.createProject(root, QStringLiteral("Drafts"));
            QVERIFY(p.ok());
            chat1Id = ws.createChat(p.value().id, QStringLiteral("C1")).value().id;
            chat2Id = ws.createChat(p.value().id, QStringLiteral("C2")).value().id;

            vm.setActiveChat(chat1Id);
            vm.setPrompt(QStringLiteral("Draft one"));
            vm.attachFiles({fixturePath(QStringLiteral("sample.png"))});
            QVERIFY(waitForImports(vm));

            // Switch chat -> must flush dirty draft immediately.
            vm.setActiveChat(chat2Id);
            vm.setPrompt(QStringLiteral("Draft two"));
            QTest::qWait(120);  // autosave triggers
            QVERIFY(!vm.dirty());
        }

        // Restart and verify both drafts restored cleanly.
        {
            testsupport::FakeClock clock;
            testsupport::DeterministicIdGenerator ids(QStringLiteral("save2"));
            storage::WorkspaceStore ws(appData, clock, ids);
            storage::ChatStore cs(ws, clock);
            media::MediaStore ms(ws, ids, thumbs);
            presentation::ComposerViewModel vm(ws, cs, ms, ids);

            vm.setActiveChat(chat1Id);
            QCOMPARE(vm.prompt(), QStringLiteral("Draft one"));
            QCOMPARE(vm.imageAttachments().size(), 1);
            QCOMPARE(vm.imageAttachments().first().toMap().value(QStringLiteral("missing")).toBool(), false);

            // Simulate external newer revision on disk -> conflict must NOT overwrite newer text.
            domain::Draft newer = vm.currentDraft();
            newer.prompt = QStringLiteral("External newer text");
            const auto saved = cs.saveDraft(chat1Id, newer.revision, newer);
            QVERIFY(saved.ok());

            vm.setPrompt(QStringLiteral("Stale local edit"));
            QVERIFY(!vm.flushDraft());
            QVERIFY(vm.hasConflict());
            QCOMPARE(cs.loadDraft(chat1Id).value().prompt, QStringLiteral("External newer text"));

            // Reload recovers newer text cleanly.
            vm.reloadFromDisk();
            QVERIFY(!vm.hasConflict());
            QCOMPARE(vm.prompt(), QStringLiteral("External newer text"));

            vm.setActiveChat(chat2Id);
            QCOMPARE(vm.prompt(), QStringLiteral("Draft two"));
        }
    }

    void testCorruptedImportReportsPerFileError()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("err"));
        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        storage::ChatStore cs(ws, clock);
        media::MediaStore ms(ws, ids, tmp.filePath(QStringLiteral("thumbs")));
        presentation::ComposerViewModel vm(ws, cs, ms, ids);

        const auto p = ws.createProject(tmp.filePath(QStringLiteral("P")), QStringLiteral("Err"));
        const auto c = ws.createChat(p.value().id, QStringLiteral("C"));
        vm.setActiveChat(c.value().id);

        vm.attachFiles({fixturePath(QStringLiteral("corrupted.png"))});
        QVERIFY(waitForImports(vm));
        QVERIFY(vm.imageAttachments().isEmpty());
        QCOMPARE(vm.importErrors().size(), 1);
        QCOMPARE(vm.importErrors().first().toMap().value(QStringLiteral("fileName")).toString(),
                 QStringLiteral("corrupted.png"));

        vm.dismissImportError(vm.importErrors().first().toMap().value(QStringLiteral("id")).toString());
        QVERIFY(vm.importErrors().isEmpty());
    }

    void testSafeRerunR04ConfirmationMissingModelAndMissingFile()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("rr"));
        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        storage::ChatStore cs(ws, clock);
        media::MediaStore ms(ws, ids, tmp.filePath(QStringLiteral("thumbs")));
        presentation::ComposerViewModel vm(ws, cs, ms, ids);
        vm.setModelAvailabilityChecker([](const QString &, const QString &modelId) {
            return modelId != QLatin1String("removed-model");
        });

        const auto p = ws.createProject(tmp.filePath(QStringLiteral("P")), QStringLiteral("Rerun"));
        const auto c = ws.createChat(p.value().id, QStringLiteral("C"));
        vm.setActiveChat(c.value().id);
        vm.setPrompt(QStringLiteral("Keep me"));
        QSignalSpy confirmSpy(&vm, &presentation::ComposerViewModel::rerunConfirmationRequested);

        domain::RequestSnapshot snap;
        snap.requestId = QStringLiteral("req-1");
        snap.chatId = c.value().id;
        snap.prompt = QStringLiteral("Old prompt with @image1");
        snap.providerId = QStringLiteral("prov");
        snap.modelId = QStringLiteral("removed-model");
        snap.mode = QStringLiteral("text-to-image");
        snap.bindings.append({QStringLiteral("@image1"), QStringLiteral("missing-asset"), domain::InputRole::Reference});
        domain::Asset missingAsset;
        missingAsset.id = QStringLiteral("missing-asset");
        missingAsset.kind = domain::AssetKind::Image;
        missingAsset.relPath = QStringLiteral("assets/missing-asset.png");
        missingAsset.originalName = QStringLiteral("gone.png");
        snap.assets.append(missingAsset);

        const QVariantMap prep = vm.prepareRerunFromSnapshot(snap);
        QVERIFY(prep.value(QStringLiteral("ok")).toBool());
        QVERIFY(prep.value(QStringLiteral("needsConfirmation")).toBool());
        QCOMPARE(confirmSpy.count(), 1);
        QCOMPARE(prep.value(QStringLiteral("missingFiles")).toStringList(), (QStringList{QStringLiteral("gone.png")}));
        QVERIFY(!prep.value(QStringLiteral("missingModel")).toString().isEmpty());

        // Cancel / Esc keeps existing draft completely untouched.
        vm.cancelPendingRerun();
        QCOMPARE(vm.prompt(), QStringLiteral("Keep me"));
        QVERIFY(vm.imageAttachments().isEmpty());

        // Apply replaces draft atomically but blocks submit due to missing model & file.
        vm.prepareRerunFromSnapshot(snap);
        QVERIFY(vm.applyPendingRerun());
        QCOMPARE(vm.prompt(), QStringLiteral("Old prompt with @image1"));
        QCOMPARE(vm.selectedModelId(), QStringLiteral("removed-model"));
        QVERIFY(!vm.missingModelError().isEmpty());
        QCOMPARE(vm.missingAttachments().size(), 1);
        QVERIFY(!vm.canSubmit());
    }

    void testComposerQmlAuditAndSmokeLaunch()
    {
        const QString qmlRoot = QString::fromUtf8(QML_SOURCE_DIR);
        const QStringList files = {
            QDir(qmlRoot).filePath(QStringLiteral("Composer/AttachmentCard.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("Composer/FramesSlotsBar.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("Composer/ComposerPanel.qml")),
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

        // Cohesion checks: framed action buttons (no naked subtle buttons) and muted placeholder color.
        {
            QFile compFile(QDir(qmlRoot).filePath(QStringLiteral("Composer/ComposerPanel.qml")));
            QVERIFY(compFile.open(QIODevice::ReadOnly));
            const QString compText = QString::fromUtf8(compFile.readAll());
            QVERIFY(!compText.contains(QStringLiteral("subtle: true")));
            QVERIFY(compText.contains(QStringLiteral("placeholderTextColor: Theme.textMuted")));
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
};

QTEST_MAIN(TestComposerUi)
#include "test_composer_ui.moc"
