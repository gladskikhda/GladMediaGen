#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QSignalSpy>
#include <QTest>
#include <QUrl>

#include "DeterministicIdGenerator.h"
#include "FakeClock.h"
#include "TempDirGuard.h"
#include "media/FileReveal.h"
#include "media/MediaStore.h"
#include "presentation/history/HistoryListModel.h"
#include "presentation/history/HistoryViewModel.h"
#include "storage/ChatStore.h"
#include "storage/WorkspaceStore.h"

using namespace gladmediagen;

namespace {

class RecordingOpener final : public media::IExternalFileOpener {
public:
    QStringList revealed;
    QStringList opened;

    domain::Status revealInFolder(const QString &filePath) override
    {
        revealed.append(filePath);
        return domain::Status::success();
    }

    domain::Status openExternally(const QString &filePath) override
    {
        opened.append(filePath);
        return domain::Status::success();
    }
};

QByteArray readFileBytes(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

QString sha256Hex(const QByteArray &bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

QString mediaFixture(const QString &name)
{
    return QDir(QString::fromUtf8(MEDIA_FIXTURES_DIR)).filePath(name);
}

bool writeFileBytes(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    return f.write(data) == data.size();
}

}  // namespace

class TestHistoryUi : public QObject {
    Q_OBJECT

private slots:
    void testHundredEntriesPaginationAndSnapshotParams()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("h"));
        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        storage::ChatStore cs(ws, clock);
        media::MediaStore ms(ws, ids, tmp.filePath(QStringLiteral("thumbs")));
        presentation::HistoryViewModel vm(ws, cs, ms);
        vm.setPageSize(25);

        const auto proj = ws.createProject(tmp.filePath(QStringLiteral("P")), QStringLiteral("History"));
        const auto chat = ws.createChat(proj.value().id, QStringLiteral("Main"));
        const QString chatId = chat.value().id;

        for (int i = 0; i < 100; ++i) {
            clock.advanceSec(10);
            domain::RequestSnapshot snap;
            snap.requestId = QStringLiteral("req-%1").arg(i, 3, 10, QLatin1Char('0'));
            snap.chatId = chatId;
            snap.draftRevision = i + 1;
            snap.createdUtc = clock.nowUtc();
            snap.prompt = QStringLiteral("Prompt %1").arg(i);
            snap.providerId = QStringLiteral("demo");
            snap.modelId = QStringLiteral("demo/image");
            snap.mode = QStringLiteral("text");
            snap.values = {{QStringLiteral("ratio"), i % 2 == 0 ? QStringLiteral("16:9") : QStringLiteral("1:1")}};
            QVERIFY(cs.commitRequest(snap).ok());
        }

        vm.setActiveChat(chatId);
        QCOMPARE(vm.totalLoadedCount(), 25);
        QVERIFY(vm.hasMoreOlder());
        // Verify snapshot param & structured metadata pill roles are stored per card.
        const auto lastIdx = vm.entriesModel()->index(24, 0);
        QCOMPARE(lastIdx.data(presentation::HistoryListModel::RequestIdRole).toString(), QStringLiteral("req-099"));
        QVERIFY(lastIdx.data(presentation::HistoryListModel::ParamsSummaryRole).toString().contains(QStringLiteral("1:1")));
        QCOMPARE(lastIdx.data(presentation::HistoryListModel::ModelShortNameRole).toString(), QStringLiteral("image"));
        QCOMPARE(lastIdx.data(presentation::HistoryListModel::AspectRatioRole).toString(), QStringLiteral("1:1"));

        QVERIFY(vm.loadOlder());
        QCOMPARE(vm.totalLoadedCount(), 50);
        QVERIFY(vm.hasMoreOlder());
        QVERIFY(vm.loadOlder());
        QCOMPARE(vm.totalLoadedCount(), 75);
        QVERIFY(vm.hasMoreOlder());
        QVERIFY(vm.loadOlder());
        QCOMPARE(vm.totalLoadedCount(), 100);
        QVERIFY(!vm.hasMoreOlder());

        QSet<QString> uniqueIds;
        for (int i = 0; i < 100; ++i)
            uniqueIds.insert(vm.entriesModel()->index(i, 0).data(presentation::HistoryListModel::RequestIdRole).toString());
        QCOMPARE(uniqueIds.size(), 100);

        // New entry arrival appends via rowsInserted (NOT modelReset) and emits newEntryArrived.
        QSignalSpy resetSpy(vm.entriesModel(), &QAbstractItemModel::modelReset);
        QSignalSpy insertSpy(vm.entriesModel(), &QAbstractItemModel::rowsInserted);
        QSignalSpy arrivedSpy(&vm, &presentation::HistoryViewModel::newEntryArrived);
        clock.advanceSec(10);
        domain::RequestSnapshot extra;
        extra.requestId = QStringLiteral("req-100");
        extra.chatId = chatId;
        extra.draftRevision = 101;
        extra.createdUtc = clock.nowUtc();
        extra.prompt = QStringLiteral("Newest");
        extra.providerId = QStringLiteral("demo");
        extra.modelId = QStringLiteral("demo/image");
        extra.mode = QStringLiteral("text");
        QVERIFY(cs.commitRequest(extra).ok());
        vm.refreshLatest();
        QCOMPARE(resetSpy.count(), 0);
        QCOMPARE(insertSpy.count(), 1);
        QCOMPARE(arrivedSpy.count(), 1);
        QCOMPARE(vm.totalLoadedCount(), 101);
    }

    void testExportRecoveryRevealAndRerun()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        RecordingOpener opener;
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("exp"));
        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        storage::ChatStore cs(ws, clock);
        media::MediaStore ms(ws, ids, tmp.filePath(QStringLiteral("thumbs")), nullptr, &opener);
        presentation::HistoryViewModel vm(ws, cs, ms);

        const auto proj = ws.createProject(tmp.filePath(QStringLiteral("P")), QStringLiteral("Media"));
        const auto chat = ws.createChat(proj.value().id, QStringLiteral("C"));
        const QString chatId = chat.value().id;
        const QString chatPath = ws.chatDir(chatId);

        const QByteArray pngBytes = readFileBytes(mediaFixture(QStringLiteral("sample.png")));
        QVERIFY(!pngBytes.isEmpty());
        const QString outRel = QStringLiteral("outputs/out1.png");
        const QString outAbs = QDir(chatPath).filePath(QStringLiteral("entries/req-1/") + outRel);

        domain::RequestSnapshot snap;
        snap.requestId = QStringLiteral("req-1");
        snap.chatId = chatId;
        snap.draftRevision = 1;
        snap.createdUtc = clock.nowUtc();
        snap.prompt = QStringLiteral("Test output");
        snap.providerId = QStringLiteral("demo");
        snap.modelId = QStringLiteral("demo/image");
        snap.mode = QStringLiteral("text");
        QVERIFY(cs.commitRequest(snap).ok());
        QVERIFY(writeFileBytes(outAbs, pngBytes));

        domain::Output out;
        out.id = QStringLiteral("out1");
        out.relPath = outRel;
        out.mime = QStringLiteral("image/png");
        out.bytes = pngBytes.size();
        out.sha256 = sha256Hex(pngBytes);
        QVERIFY(cs.transition(QStringLiteral("req-1"), domain::JobState::Queued, domain::JobState::Succeeded,
                              domain::JobPatch{std::nullopt, QList<domain::Output>{out}, std::nullopt, std::nullopt}).ok());

        vm.setActiveChat(chatId);
        const QVariantList outputs = vm.entriesModel()->index(0, 0).data(presentation::HistoryListModel::OutputsRole).toList();
        QCOMPARE(outputs.size(), 1);
        QVERIFY(!outputs.first().toMap().value(QStringLiteral("missing")).toBool());

        // Byte-for-byte export via file:// URL.
        const QString exportPath = tmp.filePath(QStringLiteral("exported.png"));
        QVERIFY(vm.exportOutputAs(QStringLiteral("out1"), QUrl::fromLocalFile(exportPath).toString(), true));
        QCOMPARE(readFileBytes(exportPath), pngBytes);

        // Reveal and open externally delegate to opener.
        QVERIFY(vm.revealOutputInFolder(outAbs));
        QVERIFY(vm.openOutputExternally(outAbs));
        QCOMPARE(opener.revealed.size(), 1);
        QCOMPARE(opener.opened.size(), 1);

        // Rerun emits signal without mutating history.
        QSignalSpy rerunSpy(&vm, &presentation::HistoryViewModel::rerunRequested);
        vm.requestRerun(QStringLiteral("req-1"));
        QCOMPARE(rerunSpy.count(), 1);
        QCOMPARE(vm.totalLoadedCount(), 1);

        // Delete output file -> missing == true; wrong-hash recovery rejected; valid backup restores it.
        QVERIFY(QFile::remove(outAbs));
        vm.refreshEntry(QStringLiteral("req-1"));
        const QVariantList missingOuts = vm.entriesModel()->index(0, 0).data(presentation::HistoryListModel::OutputsRole).toList();
        QVERIFY(missingOuts.first().toMap().value(QStringLiteral("missing")).toBool());

        const QString badCandidate = tmp.filePath(QStringLiteral("wrong.png"));
        QVERIFY(writeFileBytes(badCandidate, QByteArrayLiteral("not the right bytes")));
        QVERIFY(!vm.recoverMissingOutput(QStringLiteral("req-1"), QStringLiteral("out1"), badCandidate));
        QVERIFY(!QFileInfo::exists(outAbs));

        QVERIFY(vm.recoverMissingOutput(QStringLiteral("req-1"), QStringLiteral("out1"), QUrl::fromLocalFile(exportPath).toString()));
        const QVariantList restoredOuts = vm.entriesModel()->index(0, 0).data(presentation::HistoryListModel::OutputsRole).toList();
        QVERIFY(!restoredOuts.first().toMap().value(QStringLiteral("missing")).toBool());
        QCOMPARE(readFileBytes(outAbs), pngBytes);
    }

    void testHistoryQmlAuditAndSmokeLaunch()
    {
        const QString qmlRoot = QString::fromUtf8(QML_SOURCE_DIR);
        const QStringList files = {
            QDir(qmlRoot).filePath(QStringLiteral("History/ImageViewerDialog.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("History/VideoAudioPlayer.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("History/HistoryEntryCard.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("History/HistoryPanel.qml")),
        };
        static const QRegularExpression hexColorRe(QStringLiteral("#[0-9a-fA-F]{3,8}\\b"));
        static const QRegularExpression directFsRe(QStringLiteral("\\b(FolderListModel|XMLHttpRequest|FileIO)\\b"));
        for (const QString &path : files) {
            QFile f(path);
            QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(path));
            const QString text = QString::fromUtf8(f.readAll());
            QVERIFY2(!hexColorRe.match(text).hasMatch(), qPrintable(path));
            QVERIFY2(!directFsRe.match(text).hasMatch(), qPrintable(path));
            QVERIFY2(!text.contains(QStringLiteral("autoPlay: true")), qPrintable(path));
        }

        QFile playerFile(QDir(qmlRoot).filePath(QStringLiteral("History/VideoAudioPlayer.qml")));
        QVERIFY(playerFile.open(QIODevice::ReadOnly));
        const QString playerText = QString::fromUtf8(playerFile.readAll());
        QVERIFY(playerText.contains(QStringLiteral("Component.onDestruction")));
        QVERIFY(playerText.contains(QStringLiteral("activePlayerKey")));
        QVERIFY(playerText.contains(QStringLiteral("inViewport")));

        QFile viewerFile(QDir(qmlRoot).filePath(QStringLiteral("History/ImageViewerDialog.qml")));
        QVERIFY(viewerFile.open(QIODevice::ReadOnly));
        const QString viewerText = QString::fromUtf8(viewerFile.readAll());
        QVERIFY(viewerText.contains(QStringLiteral("Window {")));
        QVERIFY(viewerText.contains(QStringLiteral("StandardKey.Cancel")));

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

QTEST_MAIN(TestHistoryUi)
#include "test_history_ui.moc"
