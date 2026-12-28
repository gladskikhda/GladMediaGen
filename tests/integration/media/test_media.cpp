#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTest>
#include <atomic>

#include "DeterministicIdGenerator.h"
#include "FakeClock.h"
#include "TempDirGuard.h"
#include "media/AtomicMediaFile.h"
#include "media/MediaInspector.h"
#include "media/MediaStore.h"
#include "media/ThumbnailPool.h"
#include "storage/WorkspaceStore.h"

using namespace gladmediagen;

namespace {

class RejectingWritePolicy final : public storage::IWritePolicy {
public:
    bool reject = false;
    domain::Status checkBeforeWrite(const QString &, qint64) const override
    {
        if (reject) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::DiskFull,
                std::nullopt,
                QStringLiteral("Simulated disk full"),
                domain::RetryKind::UserDecision,
            });
        }
        return domain::Status::success();
    }
};

class RecordingOpener final : public media::IExternalFileOpener {
public:
    QStringList revealed;
    QStringList opened;

    domain::Status revealInFolder(const QString &filePath) override
    {
        if (!QFileInfo::exists(filePath)) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::MissingAsset,
                std::nullopt,
                QStringLiteral("Missing"),
                domain::RetryKind::Never,
            });
        }
        revealed.append(filePath);
        return domain::Status::success();
    }

    domain::Status openExternally(const QString &filePath) override
    {
        if (!QFileInfo::exists(filePath)) {
            return domain::Status::failure(domain::Error{
                domain::ErrorCode::MissingAsset,
                std::nullopt,
                QStringLiteral("Missing"),
                domain::RetryKind::Never,
            });
        }
        opened.append(filePath);
        return domain::Status::success();
    }
};

QByteArray readFixture(const QString &name)
{
    const QString path = QDir(QString::fromUtf8(MEDIA_FIXTURES_DIR)).filePath(name);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

}  // namespace

class TestMedia : public QObject {
    Q_OBJECT

private slots:
    void testIngestSurvivesSourceDeletionAndPreservesMetadata()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("m"));

        const QString srcDir = QStringLiteral("Исходные файлы с пробелами");
        const QByteArray pngBytes = readFixture(QStringLiteral("sample.png"));
        const QByteArray wavBytes = readFixture(QStringLiteral("sample.wav"));
        const QByteArray mp4Bytes = readFixture(QStringLiteral("sample.mp4"));
        QVERIFY(!pngBytes.isEmpty() && !wavBytes.isEmpty() && !mp4Bytes.isEmpty());

        QVERIFY(tmp.writeFile(srcDir + QStringLiteral("/картинка.png"), pngBytes));
        QVERIFY(tmp.writeFile(srcDir + QStringLiteral("/звук.wav"), wavBytes));
        QVERIFY(tmp.writeFile(srcDir + QStringLiteral("/видео.mp4"), mp4Bytes));

        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        const auto p = ws.createProject(tmp.filePath(QStringLiteral("projects")), QStringLiteral("Медиа"));
        QVERIFY(p.ok());
        const auto c = ws.createChat(p.value().id, QStringLiteral("Чат 1"));
        QVERIFY(c.ok());

        media::MediaStore store(ws, ids, tmp.filePath(QStringLiteral("cache")));

        const auto aPng = store.ingest(c.value().id, tmp.filePath(srcDir + QStringLiteral("/картинка.png")));
        QVERIFY(aPng.ok());
        QCOMPARE(aPng.value().kind, domain::AssetKind::Image);
        QCOMPARE(aPng.value().mime, QStringLiteral("image/png"));
        QCOMPARE(aPng.value().bytes, pngBytes.size());

        const auto aWav = store.ingest(c.value().id, tmp.filePath(srcDir + QStringLiteral("/звук.wav")));
        QVERIFY(aWav.ok());
        QCOMPARE(aWav.value().kind, domain::AssetKind::Audio);
        QCOMPARE(aWav.value().mime, QStringLiteral("audio/wav"));
        QVERIFY(aWav.value().durationMs.has_value());
        QCOMPARE(*aWav.value().durationMs, qint64(100));

        const auto aMp4 = store.ingest(c.value().id, tmp.filePath(srcDir + QStringLiteral("/видео.mp4")));
        QVERIFY(aMp4.ok());
        QCOMPARE(aMp4.value().kind, domain::AssetKind::Video);
        QCOMPARE(aMp4.value().mime, QStringLiteral("video/mp4"));

        // Delete original source files; internal copies must still read identically.
        QVERIFY(QFile::remove(tmp.filePath(srcDir + QStringLiteral("/картинка.png"))));
        QVERIFY(QFile::remove(tmp.filePath(srcDir + QStringLiteral("/звук.wav"))));
        QVERIFY(QFile::remove(tmp.filePath(srcDir + QStringLiteral("/видео.mp4"))));

        const auto rPng = store.readAssetBytes(aPng.value());
        QVERIFY(rPng.ok());
        QCOMPARE(rPng.value(), pngBytes);
        const auto rWav = store.readAssetBytes(aWav.value());
        QVERIFY(rWav.ok());
        QCOMPARE(rWav.value(), wavBytes);
        const auto rMp4 = store.readAssetBytes(aMp4.value());
        QVERIFY(rMp4.ok());
        QCOMPARE(rMp4.value(), mp4Bytes);
    }

    void testCorruptedAndTruncatedFilesRejectedWithoutPartLeftovers()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("bad"));

        QVERIFY(tmp.writeFile(QStringLiteral("bad/corrupted.png"), readFixture(QStringLiteral("corrupted.png"))));
        QVERIFY(tmp.writeFile(QStringLiteral("bad/truncated.png"), QByteArray("\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR", 16)));
        // Valid PNG disguised with wrong extension .txt must still be detected as image/png.
        QVERIFY(tmp.writeFile(QStringLiteral("bad/disguised.txt"), readFixture(QStringLiteral("sample.png"))));

        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        const auto p = ws.createProject(tmp.filePath(QStringLiteral("p")), QStringLiteral("Proj"));
        QVERIFY(p.ok());
        const auto c = ws.createChat(p.value().id, QStringLiteral("Chat"));
        QVERIFY(c.ok());

        media::MediaStore store(ws, ids, tmp.filePath(QStringLiteral("cache")));

        const auto r1 = store.ingest(c.value().id, tmp.filePath(QStringLiteral("bad/corrupted.png")));
        QVERIFY(!r1.ok());
        QCOMPARE(r1.error().code, domain::ErrorCode::InvalidMedia);

        const auto r2 = store.ingest(c.value().id, tmp.filePath(QStringLiteral("bad/truncated.png")));
        QVERIFY(!r2.ok());
        QCOMPARE(r2.error().code, domain::ErrorCode::InvalidMedia);

        const QDir assetsDir(QDir(ws.chatDir(c.value().id)).filePath(QStringLiteral("assets")));
        QVERIFY(assetsDir.entryList(QDir::Files).isEmpty());

        const auto r3 = store.ingest(c.value().id, tmp.filePath(QStringLiteral("bad/disguised.txt")));
        QVERIFY(r3.ok());
        QCOMPARE(r3.value().mime, QStringLiteral("image/png"));
        QVERIFY(r3.value().relPath.endsWith(QStringLiteral(".png")));
    }

    void testCancellationAndDiskFullLeaveNoPartFiles()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("cn"));
        RejectingWritePolicy writePolicy;

        const QString src = tmp.filePath(QStringLiteral("src/sample.png"));
        QVERIFY(tmp.writeFile(QStringLiteral("src/sample.png"), readFixture(QStringLiteral("sample.png"))));

        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        const auto p = ws.createProject(tmp.filePath(QStringLiteral("p")), QStringLiteral("Proj"));
        QVERIFY(p.ok());
        const auto c = ws.createChat(p.value().id, QStringLiteral("Chat"));
        QVERIFY(c.ok());

        media::MediaStore store(ws, ids, tmp.filePath(QStringLiteral("cache")), &writePolicy);

        // Pre-cancelled ingest leaves no file and no .part.
        std::atomic<bool> cancelled{true};
        const auto rCancel = store.ingestCancellable(c.value().id, src, &cancelled);
        QVERIFY(!rCancel.ok());
        QCOMPARE(rCancel.error().code, domain::ErrorCode::Conflict);

        // Simulated disk full leaves no file and no .part.
        writePolicy.reject = true;
        const auto rDisk = store.ingest(c.value().id, src);
        QVERIFY(!rDisk.ok());
        QCOMPARE(rDisk.error().code, domain::ErrorCode::DiskFull);

        const QDir assetsDir(QDir(ws.chatDir(c.value().id)).filePath(QStringLiteral("assets")));
        QVERIFY(assetsDir.entryList(QDir::Files).isEmpty());
    }

    void testExportCopySelfOverwriteAndHashRecovery()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("ex"));
        RecordingOpener opener;

        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        const auto p = ws.createProject(tmp.filePath(QStringLiteral("p")), QStringLiteral("Proj"));
        QVERIFY(p.ok());
        const auto c = ws.createChat(p.value().id, QStringLiteral("Chat"));
        QVERIFY(c.ok());

        media::MediaStore store(ws, ids, tmp.filePath(QStringLiteral("cache")), nullptr, &opener);

        const QByteArray pngBytes = readFixture(QStringLiteral("sample.png"));
        const QString outPath = QDir(ws.chatDir(c.value().id))
                                    .filePath(QStringLiteral("entries/req-1/outputs/out-1.png"));
        const auto written = media::writeBytesAtomic(pngBytes, outPath, false);
        QVERIFY(written.ok());

        domain::Output out;
        out.id = QStringLiteral("out-1");
        out.relPath = QStringLiteral("outputs/out-1.png");
        out.mime = QStringLiteral("image/png");
        out.bytes = written.value().bytes;
        out.sha256 = written.value().sha256;
        store.registerOutput(c.value().id, QStringLiteral("req-1"), out);

        // Overwriting original with itself must be rejected.
        const auto selfRes = store.exportCopyWithOptions(out.id, outPath, true);
        QVERIFY(!selfRes.ok());
        QCOMPARE(selfRes.error().code, domain::ErrorCode::Conflict);

        // Byte-exact export.
        const QString exportPath = tmp.filePath(QStringLiteral("exported/result.png"));
        QVERIFY(store.exportCopy(out.id, exportPath).ok());
        const auto expHash = media::computeFileSha256(exportPath);
        QVERIFY(expHash.ok());
        QCOMPARE(expHash.value(), out.sha256);

        // Reveal in folder works via opener; missing file fails gracefully.
        QVERIFY(store.revealInFolder(exportPath).ok());
        QCOMPARE(opener.revealed.size(), 1);
        QVERIFY(!store.revealInFolder(tmp.filePath(QStringLiteral("nope.png"))).ok());

        // Hash recovery rejects wrong file and accepts matching file.
        QVERIFY(tmp.writeFile(QStringLiteral("cand/wrong.png"), readFixture(QStringLiteral("corrupted.png"))));
        const QString recoverDst = tmp.filePath(QStringLiteral("recovered/out-1.png"));
        const auto badRec = store.recoverMissingFile(
            out.sha256,
            tmp.filePath(QStringLiteral("cand/wrong.png")),
            recoverDst);
        QVERIFY(!badRec.ok());
        QCOMPARE(badRec.error().code, domain::ErrorCode::ValidationFailed);
        QVERIFY(!QFileInfo::exists(recoverDst));

        QVERIFY(store.recoverMissingFile(out.sha256, exportPath, recoverDst).ok());
        QVERIFY(QFileInfo::exists(recoverDst));
    }

    void testAsyncThumbnailPoolCachesAndReleasesCleanly()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("th"));

        QVERIFY(tmp.writeFile(QStringLiteral("src/sample.png"), readFixture(QStringLiteral("sample.png"))));
        QVERIFY(tmp.writeFile(QStringLiteral("src/sample.mp4"), readFixture(QStringLiteral("sample.mp4"))));
        QVERIFY(tmp.writeFile(QStringLiteral("src/sample.wav"), readFixture(QStringLiteral("sample.wav"))));

        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        const auto p = ws.createProject(tmp.filePath(QStringLiteral("p")), QStringLiteral("Proj"));
        QVERIFY(p.ok());
        const auto c = ws.createChat(p.value().id, QStringLiteral("Chat"));
        QVERIFY(c.ok());

        {
            media::MediaStore store(ws, ids, tmp.filePath(QStringLiteral("cache")));
            const auto aPng = store.ingest(c.value().id, tmp.filePath(QStringLiteral("src/sample.png")));
            const auto aMp4 = store.ingest(c.value().id, tmp.filePath(QStringLiteral("src/sample.mp4")));
            const auto aWav = store.ingest(c.value().id, tmp.filePath(QStringLiteral("src/sample.wav")));
            QVERIFY(aPng.ok() && aMp4.ok() && aWav.ok());

            auto f1 = store.thumbnailAsync(aPng.value().id, 64);
            auto f2 = store.thumbnailAsync(aMp4.value().id, 64);
            auto f3 = store.thumbnailAsync(aWav.value().id, 64);
            f1.waitForFinished();
            f2.waitForFinished();
            f3.waitForFinished();

            QVERIFY(f1.result().ok() && QFileInfo::exists(f1.result().value().toLocalFile()));
            QVERIFY(f2.result().ok() && QFileInfo::exists(f2.result().value().toLocalFile()));
            QVERIFY(f3.result().ok() && QFileInfo::exists(f3.result().value().toLocalFile()));

            // Second request hits cache.
            const auto cached = store.thumbnail(aPng.value().id, 64);
            QVERIFY(cached.ok());
            QCOMPARE(cached.value(), f1.result().value());

            // Pre-cancelled thumbnail fails cleanly.
            auto cancel = std::make_shared<std::atomic<bool>>(true);
            auto fCancel = store.thumbnailAsync(aPng.value().id, 128, cancel);
            fCancel.waitForFinished();
            QVERIFY(!fCancel.result().ok());
        }
        // Pool destructor waited cleanly with no crash or hang.
    }

    void testSymlinkEscapeBlockedAndExternalUntouched()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        testsupport::FakeClock clock;
        testsupport::DeterministicIdGenerator ids(QStringLiteral("sy"));

        QVERIFY(tmp.mkpath(QStringLiteral("outside")));
        QVERIFY(tmp.writeFile(QStringLiteral("outside/secret.txt"), "safe"));
        QVERIFY(tmp.writeFile(QStringLiteral("src/sample.png"), readFixture(QStringLiteral("sample.png"))));

        storage::WorkspaceStore ws(tmp.filePath(QStringLiteral("app")), clock, ids);
        const auto p = ws.createProject(tmp.filePath(QStringLiteral("p")), QStringLiteral("Proj"));
        QVERIFY(p.ok());
        const auto c = ws.createChat(p.value().id, QStringLiteral("Chat"));
        QVERIFY(c.ok());

        // Replace assets dir with a symlink pointing outside project root.
        const QString assetsDir = QDir(ws.chatDir(c.value().id)).filePath(QStringLiteral("assets"));
        QVERIFY(QDir(assetsDir).removeRecursively());
        QVERIFY(QFile::link(tmp.filePath(QStringLiteral("outside")), assetsDir));

        media::MediaStore store(ws, ids, tmp.filePath(QStringLiteral("cache")));
        const auto res = store.ingest(c.value().id, tmp.filePath(QStringLiteral("src/sample.png")));
        QVERIFY(!res.ok());
        QCOMPARE(res.error().code, domain::ErrorCode::PermissionDenied);

        bool ok = false;
        QCOMPARE(tmp.readFile(QStringLiteral("outside/secret.txt"), &ok), QByteArray("safe"));
        QVERIFY(ok);
    }
};

QTEST_MAIN(TestMedia)
#include "test_media.moc"
