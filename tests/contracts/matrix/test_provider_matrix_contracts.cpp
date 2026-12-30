#include <QBuffer>
#include <QColor>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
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
#include "presentation/catalog/CatalogViewModel.h"
#include "presentation/catalog/InspectorViewModel.h"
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

struct ProfileEntry {
    QString relPath;
    QString providerId;
    QString origin;
    QString modelId;
    domain::ModelKind kind;
};

QList<ProfileEntry> allMatrixProfiles()
{
    return {
        {QStringLiteral("kodikrouter/seedream-5-5.json"), QStringLiteral("kodikrouter"), QStringLiteral("https://api.kodikrouter.ru"), QStringLiteral("bytedance-seed/seedream-5-5"), domain::ModelKind::Image},
        {QStringLiteral("kodikrouter/gemini-nano-banana-3.json"), QStringLiteral("kodikrouter"), QStringLiteral("https://api.kodikrouter.ru"), QStringLiteral("google/gemini-nano-banana-3"), domain::ModelKind::Image},
        {QStringLiteral("kodikrouter/happywan.json"), QStringLiteral("kodikrouter"), QStringLiteral("https://api.kodikrouter.ru"), QStringLiteral("alibaba/happywan"), domain::ModelKind::Video},
        {QStringLiteral("kodikrouter/seedance-2.6.json"), QStringLiteral("kodikrouter"), QStringLiteral("https://api.kodikrouter.ru"), QStringLiteral("bytedance/seedance-2.6"), domain::ModelKind::Video},
        {QStringLiteral("routerai/seedream-5-5.json"), QStringLiteral("routerai"), QStringLiteral("https://routerai.ru"), QStringLiteral("bytedance-seed/seedream-5-5"), domain::ModelKind::Image},
        {QStringLiteral("routerai/gemini-nano-banana-3.json"), QStringLiteral("routerai"), QStringLiteral("https://routerai.ru"), QStringLiteral("google/gemini-nano-banana-3"), domain::ModelKind::Image},
        {QStringLiteral("routerai/happywan.json"), QStringLiteral("routerai"), QStringLiteral("https://routerai.ru"), QStringLiteral("alibaba/happywan"), domain::ModelKind::Video},
        {QStringLiteral("routerai/seedance-2.6-flash.json"), QStringLiteral("routerai"), QStringLiteral("https://routerai.ru"), QStringLiteral("bytedance/seedance-2.6-flash"), domain::ModelKind::Video},
    };
}

QByteArray loadProfileBytes(const QString &relPath)
{
    QFile f(QDir(QString::fromUtf8(PROFILES_ROOT_DIR)).filePath(relPath));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

QJsonObject loadProfileJson(const QString &relPath)
{
    return QJsonDocument::fromJson(loadProfileBytes(relPath)).object();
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

}  // namespace

class TestProviderMatrixContracts : public QObject {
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

    void testAllEightProfilesValidDisabledAndDistinctContracts()
    {
        const auto entries = allMatrixProfiles();
        QCOMPARE(entries.size(), 8);

        QHash<QString, domain::ModelProfile> byRel;
        for (const auto &e : entries) {
            const QJsonObject json = loadProfileJson(e.relPath);
            QVERIFY2(!json.isEmpty(), qPrintable(e.relPath));
            QVERIFY2(!catalog::containsForbiddenSecretKey(json), qPrintable(e.relPath));

            const auto res = catalog::parseAndValidateProfile(json);
            QVERIFY2(res.ok(), qPrintable(e.relPath + QStringLiteral(": ") + (res.ok() ? QString() : res.error().safeMessage)));

            const auto &p = res.value();
            QVERIFY2(!p.enabled, qPrintable(e.relPath));
            QCOMPARE(p.provider.id, e.providerId);
            QCOMPARE(p.provider.origin, e.origin);
            QCOMPARE(p.provider.auth, domain::AuthKind::Bearer);
            QCOMPARE(p.modelId, e.modelId);
            QCOMPARE(p.kind, e.kind);
            byRel.insert(e.relPath, p);
        }

        // Verify KodikRouter and RouterAI remain strictly distinct.
        const auto &krImg = byRel[QStringLiteral("kodikrouter/seedream-5-5.json")];
        const auto &raImg = byRel[QStringLiteral("routerai/seedream-5-5.json")];
        QVERIFY(krImg.provider.origin != raImg.provider.origin);
        QCOMPARE(krImg.protocol.submitPath, QStringLiteral("/v1/images/generations"));
        QCOMPARE(raImg.protocol.submitPath, QStringLiteral("/api/v1/images"));

        const auto &krVid = byRel[QStringLiteral("kodikrouter/seedance-2.6.json")];
        const auto &raVid = byRel[QStringLiteral("routerai/seedance-2.6-flash.json")];
        QVERIFY(krVid.modelId != raVid.modelId);
        QCOMPARE(krVid.protocol.submitPath, QStringLiteral("/v1/videos"));
        QCOMPARE(raVid.protocol.submitPath, QStringLiteral("/api/v1/videos"));
        QVERIFY(krVid.provider.origin != raVid.provider.origin);
    }

    void testAllEightProfilesExecuteOfflineContracts()
    {
        const QByteArray png = syntheticPngBytes();
        const QByteArray mp4 = syntheticMp4Bytes();
        const QString secretCanary = QStringLiteral("CANARY_MATRIX_SECRET_98765");
        const QString promptCanary = QStringLiteral("CANARY_MATRIX_PROMPT_54321");

        for (const auto &e : allMatrixProfiles()) {
            testsupport::TempDirGuard tmp;
            testsupport::FakeClock clock;
            testsupport::DeterministicIdGenerator ids(QStringLiteral("mx"));
            storage::WorkspaceStore workspace(tmp.filePath(QStringLiteral("app")), clock, ids);
            storage::ChatStore chatStore(workspace, clock);
            catalog::ModelCatalog modelCatalog;
            media::MediaStore mediaStore(workspace, ids, tmp.filePath(QStringLiteral("cache")));
            catalog::DeclarativeAdapter adapter([&mediaStore](const domain::Asset &a) {
                return mediaStore.readAssetBytes(a);
            });
            testsupport::FakeTransport transport;
            app::jobs::DiagnosticLog log;

            const QString credRef = QStringLiteral("provider:%1").arg(e.providerId);
            backend_.items.insert(credRef, secretCanary);

            const auto profRes = catalog::parseAndValidateProfile(loadProfileJson(e.relPath));
            QVERIFY2(profRes.ok(), qPrintable(e.relPath));
            QVERIFY(modelCatalog.upsertProfile(profRes.value()).ok());

            const QString projId = workspace.createProject(tmp.filePath(QStringLiteral("projects")), QStringLiteral("M")).value().id;
            const QString chatId = workspace.createChat(projId, QStringLiteral("C")).value().id;

            const auto cur = chatStore.loadDraft(chatId);
            domain::Draft d;
            d.prompt = promptCanary;
            d.providerId = e.providerId;
            d.modelId = e.modelId;
            d.mode = QStringLiteral("text");
            const auto rev = chatStore.saveDraft(chatId, cur.value().revision, d).value();

            app::jobs::GenerationEngine engine(
                workspace, chatStore, modelCatalog, mediaStore,
                adapter, transport, clock, ids, &log);

            const auto enq = engine.enqueue(chatId, rev);
            QVERIFY2(enq.ok(), qPrintable(e.relPath + QStringLiteral(": ") + (enq.ok() ? QString() : enq.error().safeMessage)));

            if (e.kind == domain::ModelKind::Image) {
                const QByteArray body = QJsonDocument(QJsonObject{
                    {QStringLiteral("data"), QJsonArray{
                        QJsonObject{{QStringLiteral("b64_json"), QString::fromLatin1(png.toBase64())}},
                    }},
                }).toJson(QJsonDocument::Compact);
                transport.enqueueHttpReply(200, body, {{QStringLiteral("Content-Type"), QStringLiteral("application/json")}});

                const auto res = engine.submitJob(enq.value(), credRef);
                QVERIFY2(res.ok(), qPrintable(e.relPath));
                QCOMPARE(res.value().state, domain::JobState::Succeeded);
                QCOMPARE(res.value().outputs.size(), 1);
                const auto outPath = mediaStore.resolveOutputPath(res.value().outputs[0].id);
                QVERIFY(outPath.ok());
                QFile saved(outPath.value());
                QVERIFY(saved.open(QIODevice::ReadOnly));
                QCOMPARE(saved.readAll(), png);
            } else {
                transport.enqueueHttpReply(
                    202,
                    QJsonDocument(QJsonObject{
                        {QStringLiteral("id"), QStringLiteral("job-mx-1")},
                        {QStringLiteral("status"), QStringLiteral("queued")},
                    }).toJson(QJsonDocument::Compact));
                transport.enqueueHttpReply(
                    200,
                    QJsonDocument(QJsonObject{
                        {QStringLiteral("id"), QStringLiteral("job-mx-1")},
                        {QStringLiteral("status"), QStringLiteral("completed")},
                    }).toJson(QJsonDocument::Compact));
                transport.enqueueHttpReply(
                    200,
                    mp4,
                    {{QStringLiteral("Content-Type"), QStringLiteral("video/mp4")}});

                const auto sub = engine.submitJob(enq.value(), credRef);
                QVERIFY2(sub.ok(), qPrintable(e.relPath));
                QCOMPARE(sub.value().state, domain::JobState::Polling);
                const auto poll = engine.pollOnce(enq.value(), credRef);
                QVERIFY(poll.ok());
                QCOMPARE(poll.value().state, domain::JobState::Downloading);
                const auto dl = engine.downloadOutputs(enq.value(), credRef);
                QVERIFY(dl.ok());
                QCOMPARE(dl.value().state, domain::JobState::Succeeded);
                QCOMPARE(dl.value().outputs.size(), 1);
                const auto outPath = mediaStore.resolveOutputPath(dl.value().outputs[0].id);
                QVERIFY(outPath.ok());
                QFile saved(outPath.value());
                QVERIFY(saved.open(QIODevice::ReadOnly));
                QCOMPARE(saved.readAll(), mp4);
            }

            const auto sent = QJsonDocument::fromJson(transport.recordedCalls()[0].plan.body).object();
            QCOMPARE(sent.value(QStringLiteral("model")).toString(), e.modelId);
            QCOMPARE(transport.recordedCalls()[0].plan.origin, e.origin);
            QCOMPARE(transport.paidSubmitCallCount(), 1);

            const QString exportedLog = log.exportSafeText();
            QVERIFY(!exportedLog.contains(secretCanary));
            QVERIFY(!exportedLog.contains(promptCanary));
        }
    }

    void testGuiHotAddAndSwitchWithoutRestart()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        catalog::ModelCatalog catalog;
        presentation::CatalogViewModel catVm(catalog, tmp.filePath(QStringLiteral("config")));
        presentation::InspectorViewModel inspVm(catVm);

        const auto impKr = catVm.importProfileJsonText(QString::fromUtf8(loadProfileBytes(QStringLiteral("kodikrouter/seedream-5-5.json"))));
        const auto impRa = catVm.importProfileJsonText(QString::fromUtf8(loadProfileBytes(QStringLiteral("routerai/happywan.json"))));
        QVERIFY(impKr.value(QStringLiteral("ok")).toBool());
        QVERIFY(impRa.value(QStringLiteral("ok")).toBool());

        // Disabled imports must not appear in the inspector until explicitly enabled.
        QCOMPARE(inspVm.availableProviders().size(), 0);

        QVERIFY(catVm.setProfileEnabled(QStringLiteral("kodikrouter"), QStringLiteral("bytedance-seed/seedream-5-5"), true));
        QVERIFY(catVm.setProfileEnabled(QStringLiteral("routerai"), QStringLiteral("alibaba/happywan"), true));

        // Inspector updates immediately without restart.
        QCOMPARE(inspVm.availableProviders().size(), 2);

        inspVm.selectProvider(QStringLiteral("kodikrouter"));
        inspVm.selectModel(QStringLiteral("bytedance-seed/seedream-5-5"));
        QCOMPARE(inspVm.availableModes().size(), 2);
        QCOMPARE(inspVm.visibleFields().size(), 4);

        inspVm.selectProvider(QStringLiteral("routerai"));
        inspVm.selectModel(QStringLiteral("alibaba/happywan"));
        QCOMPARE(inspVm.availableModes().size(), 3);
        QCOMPARE(inspVm.visibleFields().size(), 3);
    }

    void testZeroModelIdBranchingInCoreAndQml()
    {
        const QString srcRoot = QString::fromUtf8(SRC_ROOT_DIR);
        const QStringList forbiddenTokens = {
            QStringLiteral("seedream"),
            QStringLiteral("seedance"),
            QStringLiteral("happywan"),
            QStringLiteral("nano-banana"),
            QStringLiteral("routerai"),
        };

        QDirIterator it(srcRoot, {QStringLiteral("*.h"), QStringLiteral("*.cpp"), QStringLiteral("*.qml")},
                        QDir::Files, QDirIterator::Subdirectories);
        int scannedFiles = 0;
        while (it.hasNext()) {
            const QString path = it.next();
            QFile f(path);
            QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(path));
            const QString text = QString::fromUtf8(f.readAll()).toLower();
            ++scannedFiles;

            for (const QString &tok : forbiddenTokens) {
                QVERIFY2(!text.contains(tok),
                         qPrintable(QStringLiteral("Hardcoded model/provider token '%1' found in %2").arg(tok, path)));
            }

            // kodikrouter is permitted only inside UI placeholderText hints, never in branching logic.
            if (text.contains(QStringLiteral("kodikrouter"))) {
                const QStringList lines = text.split(QLatin1Char('\n'));
                for (const QString &line : lines) {
                    if (line.contains(QStringLiteral("kodikrouter"))) {
                        QVERIFY2(line.contains(QStringLiteral("placeholdertext")),
                                 qPrintable(QStringLiteral("Unexpected kodikrouter reference in %1: %2").arg(path, line.trimmed())));
                    }
                }
            }
        }
        QVERIFY(scannedFiles > 20);
    }

    void testMultimodalVideoAndAudioReferencesSerialization()
    {
        const auto profRes = catalog::parseAndValidateProfile(loadProfileJson(QStringLiteral("kodikrouter/happywan.json")));
        QVERIFY(profRes.ok());
        const domain::ModelProfile &prof = profRes.value();

        const QByteArray png = syntheticPngBytes();
        const QByteArray mp4 = syntheticMp4Bytes();
        const QByteArray wav = QByteArrayLiteral("RIFF\x24\x00\x00\x00WAVEfmt ");

        QHash<domain::AssetId, domain::Asset> assets;
        assets.insert(QStringLiteral("a-img"), {QStringLiteral("a-img"), domain::AssetKind::Image, QStringLiteral("assets/1.png"), QStringLiteral("1.png"), QStringLiteral("image/png"), png.size(), QStringLiteral("h1"), std::nullopt});
        assets.insert(QStringLiteral("a-vid"), {QStringLiteral("a-vid"), domain::AssetKind::Video, QStringLiteral("assets/2.mp4"), QStringLiteral("2.mp4"), QStringLiteral("video/mp4"), mp4.size(), QStringLiteral("h2"), 2000});
        assets.insert(QStringLiteral("a-aud"), {QStringLiteral("a-aud"), domain::AssetKind::Audio, QStringLiteral("assets/3.wav"), QStringLiteral("3.wav"), QStringLiteral("audio/wav"), wav.size(), QStringLiteral("h3"), 1000});

        domain::Draft draft;
        draft.providerId = prof.provider.id;
        draft.modelId = prof.modelId;
        draft.mode = QStringLiteral("reference");
        draft.prompt = QStringLiteral("Use @image1 @video1 @audio1");
        draft.bindings = {
            {QStringLiteral("@image1"), QStringLiteral("a-img"), domain::InputRole::Reference},
            {QStringLiteral("@video1"), QStringLiteral("a-vid"), domain::InputRole::Reference},
            {QStringLiteral("@audio1"), QStringLiteral("a-aud"), domain::InputRole::Reference},
        };

        catalog::ModelCatalog cat;
        const auto issues = cat.validateWithAssets(draft, prof, assets);
        QVERIFY2(issues.isEmpty(), qPrintable(issues.isEmpty() ? QString() : issues.first().safeMessage));

        catalog::DeclarativeAdapter adapter([&](const domain::Asset &a) -> domain::Result<QByteArray> {
            if (a.kind == domain::AssetKind::Image) return domain::Result<QByteArray>::success(png);
            if (a.kind == domain::AssetKind::Video) return domain::Result<QByteArray>::success(mp4);
            return domain::Result<QByteArray>::success(wav);
        });
        domain::RequestSnapshot snap;
        snap.requestId = QStringLiteral("req-mm-1");
        snap.prompt = draft.prompt;
        snap.mode = draft.mode;
        snap.bindings = draft.bindings;
        snap.assets = {assets.value(QStringLiteral("a-img")), assets.value(QStringLiteral("a-vid")), assets.value(QStringLiteral("a-aud"))};

        const auto planRes = adapter.build(snap, prof);
        QVERIFY(planRes.ok());
        const QJsonObject body = QJsonDocument::fromJson(planRes.value().body).object();
        const QJsonArray refs = body.value(QStringLiteral("input_references")).toArray();
        QCOMPARE(refs.size(), 3);
        QCOMPARE(refs[0].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("image_url"));
        QCOMPARE(refs[1].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("video_url"));
        QCOMPARE(refs[2].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("audio_url"));
    }
};

QTEST_MAIN(TestProviderMatrixContracts)
#include "test_provider_matrix_contracts.moc"
