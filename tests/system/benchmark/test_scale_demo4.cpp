#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFuture>
#include <QHash>
#include <QSysInfo>
#include <QTest>
#include <QTextStream>

#include "Demo4DatasetBuilder.h"
#include "TempDirGuard.h"
#include "app/SystemClock.h"
#include "app/UuidGenerator.h"
#include "config/SecretStore.h"
#include "media/MediaStore.h"
#include "media/ThumbnailPool.h"
#include "presentation/history/HistoryViewModel.h"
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

class TestScaleDemo4 : public QObject {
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

    void testDemo4ThousandEntriesHundredThumbnailsAndLazyPlayer()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());

        const QString videoFixture = QDir(QString::fromUtf8(MEDIA_FIXTURES_DIR)).filePath(QStringLiteral("sample.mp4"));
        const auto summary = benchmark::buildDemo4Workspace(tmp.path(), videoFixture, 1000, 100);
        QCOMPARE(summary.totalEntries, 1000);
        QCOMPARE(summary.distinctImageOutputs, 100);
        QCOMPARE(summary.distinctImages.size(), 100);
        QVERIFY(summary.videoOutputs > 0);

        // Cold reopen measuring time to first visible screen (first page of 100 entries).
        QElapsedTimer coldTimer;
        coldTimer.start();

        app::SystemClock clock;
        app::UuidGenerator ids;
        storage::WorkspaceStore workspace(summary.dataDir, clock, ids);
        storage::ChatStore chatStore(workspace, clock);
        media::MediaStore mediaStore(workspace, ids, QDir(summary.dataDir).filePath(QStringLiteral("thumbs")));
        presentation::HistoryViewModel historyVm(workspace, chatStore, mediaStore);
        historyVm.setPageSize(100);
        historyVm.setActiveChat(summary.mainChatId);

        const qint64 firstScreenMs = coldTimer.elapsed();
        QCOMPARE(historyVm.totalLoadedCount(), 100);
        QVERIFY(historyVm.hasMoreOlder());

        // Paginate through all 1000 entries.
        QElapsedTimer pageTimer;
        pageTimer.start();
        int pageLoads = 0;
        while (historyVm.hasMoreOlder() && pageLoads < 20) {
            QVERIFY(historyVm.loadOlder());
            ++pageLoads;
        }
        const qint64 allPagesMs = pageTimer.elapsed();
        QCOMPARE(pageLoads, 9);
        QCOMPARE(historyVm.totalLoadedCount(), 1000);
        QVERIFY(!historyVm.hasMoreOlder());

        // Switch chats and return (no crash, predictable reload).
        historyVm.setActiveChat(summary.draftChatId);
        historyVm.setActiveChat(summary.mainChatId);
        QCOMPARE(historyVm.totalLoadedCount(), 100);

        // Async thumbnail generation for all 100 distinct PNG outputs.
        media::ThumbnailPool pool(QDir(summary.dataDir).filePath(QStringLiteral("thumbs-bench")), 4);
        QElapsedTimer thumbTimer;
        thumbTimer.start();
        QList<QFuture<domain::Result<QUrl>>> futures;
        futures.reserve(summary.distinctImages.size());
        for (const auto &ref : summary.distinctImages)
            futures.append(pool.requestThumbnail(ref.asset, ref.absPath, 160));
        for (auto &f : futures) {
            f.waitForFinished();
            QVERIFY(f.result().ok());
        }
        const qint64 thumbsColdMs = thumbTimer.elapsed();

        // Warm cache lookup should be fast and reuse cached thumbnails.
        QElapsedTimer cacheTimer;
        cacheTimer.start();
        QList<QFuture<domain::Result<QUrl>>> warmFutures;
        warmFutures.reserve(summary.distinctImages.size());
        for (const auto &ref : summary.distinctImages)
            warmFutures.append(pool.requestThumbnail(ref.asset, ref.absPath, 160));
        for (auto &f : warmFutures) {
            f.waitForFinished();
            QVERIFY(f.result().ok());
        }
        const qint64 thumbsWarmMs = cacheTimer.elapsed();

        // Static check guaranteeing zero autoplay and lazy teardown in VideoAudioPlayer.qml.
        QFile playerFile(QDir(QString::fromUtf8(QML_SOURCE_DIR)).filePath(QStringLiteral("History/VideoAudioPlayer.qml")));
        QVERIFY(playerFile.open(QIODevice::ReadOnly));
        const QString playerText = QString::fromUtf8(playerFile.readAll());
        QVERIFY(playerText.contains(QStringLiteral("active: root.playerActive")));
        QVERIFY(playerText.contains(QStringLiteral("property bool playerActive: false")));
        QVERIFY(playerText.contains(QStringLiteral("Component.onDestruction")));
        QVERIFY(playerText.contains(QStringLiteral("mediaPlayer.stop()")));
        QVERIFY(!playerText.contains(QStringLiteral("autoPlay: true")));

        QTextStream out(stdout);
        out << "DEMO4_ENV os=" << QSysInfo::prettyProductName()
            << " arch=" << QSysInfo::currentCpuArchitecture()
            << " qt=" << qVersion() << "\n";
        out << "DEMO4_METRICS buildMs=" << summary.buildElapsedMs
            << " firstScreenMs=" << firstScreenMs
            << " allPagesMs=" << allPagesMs
            << " thumbsColdMs=" << thumbsColdMs
            << " thumbsWarmMs=" << thumbsWarmMs
            << " entries=" << summary.totalEntries
            << " distinctImages=" << summary.distinctImageOutputs
            << " videos=" << summary.videoOutputs << "\n";
        out.flush();

        // Target from docs/QA.md §3: first visible screen <= 2000 ms on local SSD.
        QVERIFY2(firstScreenMs <= 2000,
                 qPrintable(QStringLiteral("First screen took %1 ms (limit 2000 ms)").arg(firstScreenMs)));
    }
};

QTEST_MAIN(TestScaleDemo4)
#include "test_scale_demo4.moc"
