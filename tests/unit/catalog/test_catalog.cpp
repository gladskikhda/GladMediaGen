#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include "TempDirGuard.h"
#include "catalog/ModelCatalog.h"
#include "catalog/ProfileValidator.h"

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

QJsonObject buildVideoR06Profile()
{
    const QJsonObject ratioField{
        {QStringLiteral("key"), QStringLiteral("ratio")},
        {QStringLiteral("label"), QStringLiteral("Соотношение сторон")},
        {QStringLiteral("type"), QStringLiteral("enum")},
        {QStringLiteral("options"), QJsonArray{QStringLiteral("16:9"), QStringLiteral("9:16"), QStringLiteral("1:1")}},
        {QStringLiteral("default"), QStringLiteral("16:9")},
        {QStringLiteral("required"), true},
    };
    const QJsonObject durationField{
        {QStringLiteral("key"), QStringLiteral("duration")},
        {QStringLiteral("label"), QStringLiteral("Длительность")},
        {QStringLiteral("type"), QStringLiteral("int")},
        {QStringLiteral("min"), 2},
        {QStringLiteral("max"), 10},
        {QStringLiteral("step"), 2},
        {QStringLiteral("default"), 4},
        {QStringLiteral("required"), true},
    };
    const QJsonObject resolutionField{
        {QStringLiteral("key"), QStringLiteral("resolution")},
        {QStringLiteral("label"), QStringLiteral("Разрешение")},
        {QStringLiteral("type"), QStringLiteral("enum")},
        {QStringLiteral("options"), QJsonArray{QStringLiteral("720p"), QStringLiteral("1080p")}},
        {QStringLiteral("default"), QStringLiteral("720p")},
        {QStringLiteral("required"), true},
    };
    const QJsonObject audioField{
        {QStringLiteral("key"), QStringLiteral("audio")},
        {QStringLiteral("label"), QStringLiteral("Нативное аудио")},
        {QStringLiteral("type"), QStringLiteral("bool")},
        {QStringLiteral("default"), false},
        {QStringLiteral("required"), false},
    };
    const QJsonObject voiceStyleField{
        {QStringLiteral("key"), QStringLiteral("voiceStyle")},
        {QStringLiteral("label"), QStringLiteral("Стиль звука")},
        {QStringLiteral("type"), QStringLiteral("enum")},
        {QStringLiteral("options"), QJsonArray{QStringLiteral("ambient"), QStringLiteral("speech")}},
        {QStringLiteral("default"), QStringLiteral("ambient")},
        {QStringLiteral("required"), true},
        {QStringLiteral("when"), QJsonObject{{QStringLiteral("audio"), true}}},
    };

    const QJsonArray allFields{ratioField, durationField, resolutionField, audioField, voiceStyleField};

    return QJsonObject{
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("revision"), 1},
        {QStringLiteral("enabled"), false},
        {QStringLiteral("provider"), QJsonObject{
            {QStringLiteral("id"), QStringLiteral("demo")},
            {QStringLiteral("origin"), QStringLiteral("https://demo.invalid")},
            {QStringLiteral("auth"), QStringLiteral("bearer")},
            {QStringLiteral("timeoutSec"), 60},
        }},
        {QStringLiteral("model"), QJsonObject{
            {QStringLiteral("id"), QStringLiteral("demo/video-r06")},
            {QStringLiteral("kind"), QStringLiteral("video")},
            {QStringLiteral("modes"), QJsonArray{
                QJsonObject{
                    {QStringLiteral("id"), QStringLiteral("text")},
                    {QStringLiteral("fields"), allFields},
                    {QStringLiteral("inputs"), QJsonArray{}},
                },
                QJsonObject{
                    {QStringLiteral("id"), QStringLiteral("reference")},
                    {QStringLiteral("fields"), allFields},
                    {QStringLiteral("inputs"), QJsonArray{
                        QJsonObject{
                            {QStringLiteral("kind"), QStringLiteral("image")},
                            {QStringLiteral("role"), QStringLiteral("reference")},
                            {QStringLiteral("min"), 1},
                            {QStringLiteral("max"), 3},
                            {QStringLiteral("maxBytes"), 1024},
                        },
                    }},
                },
                QJsonObject{
                    {QStringLiteral("id"), QStringLiteral("frames")},
                    {QStringLiteral("fields"), allFields},
                    {QStringLiteral("inputs"), QJsonArray{
                        QJsonObject{
                            {QStringLiteral("kind"), QStringLiteral("image")},
                            {QStringLiteral("role"), QStringLiteral("first_frame")},
                            {QStringLiteral("min"), 1},
                            {QStringLiteral("max"), 1},
                            {QStringLiteral("maxBytes"), 1024},
                        },
                        QJsonObject{
                            {QStringLiteral("kind"), QStringLiteral("image")},
                            {QStringLiteral("role"), QStringLiteral("last_frame")},
                            {QStringLiteral("min"), 1},
                            {QStringLiteral("max"), 1},
                            {QStringLiteral("maxBytes"), 1024},
                        },
                    }},
                },
                QJsonObject{
                    {QStringLiteral("id"), QStringLiteral("edit")},
                    {QStringLiteral("fields"), allFields},
                    {QStringLiteral("inputs"), QJsonArray{
                        QJsonObject{
                            {QStringLiteral("kind"), QStringLiteral("video")},
                            {QStringLiteral("role"), QStringLiteral("source_video")},
                            {QStringLiteral("min"), 1},
                            {QStringLiteral("max"), 1},
                            {QStringLiteral("maxBytes"), 4096},
                        },
                    }},
                },
                QJsonObject{
                    {QStringLiteral("id"), QStringLiteral("extend")},
                    {QStringLiteral("fields"), allFields},
                    {QStringLiteral("inputs"), QJsonArray{
                        QJsonObject{
                            {QStringLiteral("kind"), QStringLiteral("video")},
                            {QStringLiteral("role"), QStringLiteral("source_video")},
                            {QStringLiteral("min"), 1},
                            {QStringLiteral("max"), 1},
                            {QStringLiteral("maxBytes"), 4096},
                        },
                    }},
                },
            }},
        }},
        {QStringLiteral("protocol"), QJsonObject{
            {QStringLiteral("type"), QStringLiteral("async")},
            {QStringLiteral("submit"), QStringLiteral("/v1/video")},
            {QStringLiteral("body"), QJsonObject{
                {QStringLiteral("model"), QStringLiteral("$model")},
                {QStringLiteral("prompt"), QStringLiteral("$prompt")},
                {QStringLiteral("opts.ratio"), QStringLiteral("$fields.ratio")},
                {QStringLiteral("opts.duration"), QStringLiteral("$fields.duration")},
                {QStringLiteral("opts.audio"), QStringLiteral("$fields.audio")},
                {QStringLiteral("opts.voice"), QStringLiteral("$fields.voiceStyle")},
                {QStringLiteral("refs"), QStringLiteral("$references")},
                {QStringLiteral("frames"), QStringLiteral("$frames")},
            }},
            {QStringLiteral("codec"), QStringLiteral("typedDataUri")},
            {QStringLiteral("poll"), QStringLiteral("/v1/jobs/{id}")},
            {QStringLiteral("download"), QStringLiteral("/v1/jobs/{id}/file")},
            {QStringLiteral("idPath"), QStringLiteral("id")},
            {QStringLiteral("statusPath"), QStringLiteral("status")},
            {QStringLiteral("states"), QJsonObject{
                {QStringLiteral("pending"), QJsonArray{QStringLiteral("pending")}},
                {QStringLiteral("ready"), QJsonArray{QStringLiteral("ready")}},
                {QStringLiteral("failed"), QJsonArray{QStringLiteral("failed")}},
            }},
            {QStringLiteral("result"), QStringLiteral("binary")},
        }},
    };
}

}  // namespace

class TestCatalog : public QObject {
    Q_OBJECT

private slots:
    void testExamplesImageAndVideoValid()
    {
        const auto imgJson = loadExampleJson(QStringLiteral("image.json"));
        QVERIFY(!imgJson.isEmpty());
        const auto imgRes = catalog::parseAndValidateProfile(imgJson);
        QVERIFY2(imgRes.ok(), qPrintable(imgRes.ok() ? QString() : imgRes.error().safeMessage));
        QCOMPARE(imgRes.value().modelId, QStringLiteral("demo/image"));
        QCOMPARE(imgRes.value().kind, domain::ModelKind::Image);
        QCOMPARE(imgRes.value().enabled, false);

        const auto vidJson = loadExampleJson(QStringLiteral("video.json"));
        QVERIFY(!vidJson.isEmpty());
        const auto vidRes = catalog::parseAndValidateProfile(vidJson);
        QVERIFY2(vidRes.ok(), qPrintable(vidRes.ok() ? QString() : vidRes.error().safeMessage));
        QCOMPARE(vidRes.value().modelId, QStringLiteral("demo/video"));
        QCOMPARE(vidRes.value().kind, domain::ModelKind::Video);
        QCOMPARE(vidRes.value().protocol.type, domain::ProtocolType::Async);
    }

    void testCorruptedProfilesReportFieldErrors()
    {
        const QJsonObject base = loadExampleJson(QStringLiteral("image.json"));

        // Unknown schemaVersion.
        {
            QJsonObject bad = base;
            bad.insert(QStringLiteral("schemaVersion"), 2);
            const auto res = catalog::parseAndValidateProfile(bad);
            QVERIFY(!res.ok());
            QCOMPARE(res.error().field, std::optional<QString>(QStringLiteral("schemaVersion")));
        }
        // Insecure http:// origin.
        {
            QJsonObject bad = base;
            auto p = bad.value(QStringLiteral("provider")).toObject();
            p.insert(QStringLiteral("origin"), QStringLiteral("http://demo.invalid"));
            bad.insert(QStringLiteral("provider"), p);
            const auto res = catalog::parseAndValidateProfile(bad);
            QVERIFY(!res.ok());
            QCOMPARE(res.error().field, std::optional<QString>(QStringLiteral("provider.origin")));
        }
        // apiKeyHeader without headerName.
        {
            QJsonObject bad = base;
            auto p = bad.value(QStringLiteral("provider")).toObject();
            p.insert(QStringLiteral("auth"), QStringLiteral("apiKeyHeader"));
            bad.insert(QStringLiteral("provider"), p);
            const auto res = catalog::parseAndValidateProfile(bad);
            QVERIFY(!res.ok());
            QCOMPARE(res.error().field, std::optional<QString>(QStringLiteral("provider.headerName")));
        }
        // Overlapping body paths (parent/child).
        {
            QJsonObject bad = base;
            auto proto = bad.value(QStringLiteral("protocol")).toObject();
            auto body = proto.value(QStringLiteral("body")).toObject();
            body.insert(QStringLiteral("extra"), QJsonObject{{QStringLiteral("const"), 1}});
            body.insert(QStringLiteral("extra.nested"), QJsonObject{{QStringLiteral("const"), 2}});
            proto.insert(QStringLiteral("body"), body);
            bad.insert(QStringLiteral("protocol"), proto);
            const auto res = catalog::parseAndValidateProfile(bad);
            QVERIFY(!res.ok());
            QVERIFY(res.error().field.has_value());
            QVERIFY(res.error().field->contains(QStringLiteral("extra")));
        }
        // Executable/JS expression in body rejected.
        {
            QJsonObject bad = base;
            auto proto = bad.value(QStringLiteral("protocol")).toObject();
            auto body = proto.value(QStringLiteral("body")).toObject();
            body.insert(QStringLiteral("prompt"), QStringLiteral("$eval(1+1)"));
            proto.insert(QStringLiteral("body"), body);
            bad.insert(QStringLiteral("protocol"), proto);
            const auto res = catalog::parseAndValidateProfile(bad);
            QVERIFY(!res.ok());
            QCOMPARE(res.error().field, std::optional<QString>(QStringLiteral("protocol.body.prompt")));
        }
        // Forbidden secret key inside profile.
        {
            QJsonObject bad = base;
            auto p = bad.value(QStringLiteral("provider")).toObject();
            p.insert(QStringLiteral("apiKey"), QStringLiteral("SYNTHETIC-NO-REAL-KEY"));
            bad.insert(QStringLiteral("provider"), p);
            const auto res = catalog::parseAndValidateProfile(bad);
            QVERIFY(!res.ok());
            QVERIFY(res.error().field->contains(QStringLiteral("apiKey")));
        }
        // Cyclic 'when' dependency.
        {
            QJsonObject bad = base;
            auto model = bad.value(QStringLiteral("model")).toObject();
            QJsonArray modes = model.value(QStringLiteral("modes")).toArray();
            QJsonObject mode0 = modes[0].toObject();
            QJsonArray fields = mode0.value(QStringLiteral("fields")).toArray();
            fields.append(QJsonObject{
                {QStringLiteral("key"), QStringLiteral("optA")},
                {QStringLiteral("label"), QStringLiteral("A")},
                {QStringLiteral("type"), QStringLiteral("bool")},
                {QStringLiteral("default"), true},
                {QStringLiteral("when"), QJsonObject{{QStringLiteral("optB"), true}}},
            });
            fields.append(QJsonObject{
                {QStringLiteral("key"), QStringLiteral("optB")},
                {QStringLiteral("label"), QStringLiteral("B")},
                {QStringLiteral("type"), QStringLiteral("bool")},
                {QStringLiteral("default"), true},
                {QStringLiteral("when"), QJsonObject{{QStringLiteral("optA"), true}}},
            });
            mode0.insert(QStringLiteral("fields"), fields);
            modes[0] = mode0;
            model.insert(QStringLiteral("modes"), modes);
            bad.insert(QStringLiteral("model"), model);
            const auto res = catalog::parseAndValidateProfile(bad);
            QVERIFY(!res.ok());
            QVERIFY(res.error().safeMessage.contains(QStringLiteral("Cyclic")));
        }
        // submit path starting with '//'.
        {
            QJsonObject bad = base;
            auto proto = bad.value(QStringLiteral("protocol")).toObject();
            proto.insert(QStringLiteral("submit"), QStringLiteral("//evil.invalid/x"));
            bad.insert(QStringLiteral("protocol"), proto);
            const auto res = catalog::parseAndValidateProfile(bad);
            QVERIFY(!res.ok());
            QCOMPARE(res.error().field, std::optional<QString>(QStringLiteral("protocol.submit")));
        }
    }

    void testAllFiveVideoModesR06WhenVisibilityAndImageR07()
    {
        const auto vidRes = catalog::parseAndValidateProfile(buildVideoR06Profile());
        QVERIFY2(vidRes.ok(), qPrintable(vidRes.ok() ? QString() : vidRes.error().safeMessage));
        const auto &prof = vidRes.value();
        QCOMPARE(prof.modes.size(), 5);

        catalog::ModelCatalog cat;
        // When audio is false, voiceStyle is hidden.
        const auto hiddenFields = cat.fields(prof, QStringLiteral("text"), {{QStringLiteral("audio"), false}});
        QVERIFY(hiddenFields.ok());
        QCOMPARE(hiddenFields.value().size(), 4);

        // When audio is true, voiceStyle becomes visible.
        const auto shownFields = cat.fields(prof, QStringLiteral("text"), {{QStringLiteral("audio"), true}});
        QVERIFY(shownFields.ok());
        QCOMPARE(shownFields.value().size(), 5);

        // Validate R07 image profile with all 4 fields: ratio, format, detail, resolution.
        QJsonObject imgR07 = loadExampleJson(QStringLiteral("image.json"));
        auto model = imgR07.value(QStringLiteral("model")).toObject();
        auto modes = model.value(QStringLiteral("modes")).toArray();
        auto mode0 = modes[0].toObject();
        auto fields = mode0.value(QStringLiteral("fields")).toArray();
        fields.append(QJsonObject{
            {QStringLiteral("key"), QStringLiteral("detail")},
            {QStringLiteral("label"), QStringLiteral("Детализация")},
            {QStringLiteral("type"), QStringLiteral("enum")},
            {QStringLiteral("options"), QJsonArray{QStringLiteral("standard"), QStringLiteral("high")}},
            {QStringLiteral("default"), QStringLiteral("high")},
            {QStringLiteral("required"), true},
        });
        fields.append(QJsonObject{
            {QStringLiteral("key"), QStringLiteral("resolution")},
            {QStringLiteral("label"), QStringLiteral("Разрешение")},
            {QStringLiteral("type"), QStringLiteral("enum")},
            {QStringLiteral("options"), QJsonArray{QStringLiteral("1k"), QStringLiteral("2k")}},
            {QStringLiteral("default"), QStringLiteral("1k")},
            {QStringLiteral("required"), true},
        });
        mode0.insert(QStringLiteral("fields"), fields);
        modes[0] = mode0;
        model.insert(QStringLiteral("modes"), modes);
        imgR07.insert(QStringLiteral("model"), model);

        const auto imgRes = catalog::parseAndValidateProfile(imgR07);
        QVERIFY(imgRes.ok());
        const auto imgFields = cat.fields(imgRes.value(), QStringLiteral("text"), {});
        QVERIFY(imgFields.ok());
        QCOMPARE(imgFields.value().size(), 4);
    }

    void testAttachmentLimitsIncompatibleAndExtraInputs()
    {
        const auto vidRes = catalog::parseAndValidateProfile(buildVideoR06Profile());
        QVERIFY(vidRes.ok());
        const auto &prof = vidRes.value();
        catalog::ModelCatalog cat;

        QHash<domain::AssetId, domain::Asset> assets;
        assets.insert(QStringLiteral("img1"), domain::Asset{
            QStringLiteral("img1"), domain::AssetKind::Image, QStringLiteral("assets/img1.png"),
            QStringLiteral("a.png"), QStringLiteral("image/png"), 500, QStringLiteral("h1"), std::nullopt});
        assets.insert(QStringLiteral("imgBig"), domain::Asset{
            QStringLiteral("imgBig"), domain::AssetKind::Image, QStringLiteral("assets/big.png"),
            QStringLiteral("big.png"), QStringLiteral("image/png"), 5000, QStringLiteral("h2"), std::nullopt});
        assets.insert(QStringLiteral("aud1"), domain::Asset{
            QStringLiteral("aud1"), domain::AssetKind::Audio, QStringLiteral("assets/a.wav"),
            QStringLiteral("a.wav"), QStringLiteral("audio/wav"), 200, QStringLiteral("h3"), 1000});

        // Extra attachment in text mode.
        domain::Draft textDraft;
        textDraft.mode = QStringLiteral("text");
        textDraft.bindings.append({QStringLiteral("@image1"), QStringLiteral("img1"), domain::InputRole::Reference});
        const auto textIssues = cat.validateWithAssets(textDraft, prof, assets);
        QVERIFY(!textIssues.isEmpty());
        QCOMPARE(textIssues[0].code, QStringLiteral("incompatible_input"));

        // Wrong asset kind in reference mode.
        domain::Draft badKindDraft;
        badKindDraft.mode = QStringLiteral("reference");
        badKindDraft.bindings.append({QStringLiteral("@audio1"), QStringLiteral("aud1"), domain::InputRole::Reference});
        const auto badKindIssues = cat.validateWithAssets(badKindDraft, prof, assets);
        QVERIFY(!badKindIssues.isEmpty());

        // Oversized asset in reference mode.
        domain::Draft bigDraft;
        bigDraft.mode = QStringLiteral("reference");
        bigDraft.bindings.append({QStringLiteral("@image1"), QStringLiteral("imgBig"), domain::InputRole::Reference});
        const auto bigIssues = cat.validateWithAssets(bigDraft, prof, assets);
        QVERIFY(!bigIssues.isEmpty());
        QCOMPARE(bigIssues[0].code, QStringLiteral("asset_too_large"));

        // Missing last_frame in frames mode.
        domain::Draft framesDraft;
        framesDraft.mode = QStringLiteral("frames");
        framesDraft.bindings.append({QStringLiteral("@image1"), QStringLiteral("img1"), domain::InputRole::FirstFrame});
        const auto frameIssues = cat.validateWithAssets(framesDraft, prof, assets);
        QVERIFY(!frameIssues.isEmpty());
        QCOMPARE(frameIssues[0].code, QStringLiteral("missing_required_input"));
    }

    void testRevisionsPersistenceAndUntrustedImport()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString catalogFile = tmp.filePath(QStringLiteral("catalog.json"));

        catalog::ModelCatalog cat;
        QJsonObject rev1Json = loadExampleJson(QStringLiteral("image.json"));
        rev1Json.insert(QStringLiteral("enabled"), true);
        bool hadConflict = false;
        const auto imp1 = cat.importProfileJson(rev1Json, &hadConflict);
        QVERIFY(imp1.ok());
        QVERIFY(!hadConflict);
        // Untrusted import is forced disabled.
        QCOMPARE(imp1.value().enabled, false);

        QJsonObject rev2Json = rev1Json;
        rev2Json.insert(QStringLiteral("revision"), 2);
        const auto imp2 = cat.importProfileJson(rev2Json, &hadConflict);
        QVERIFY(imp2.ok());
        QVERIFY(hadConflict);

        // Re-importing a file with revision 1 after revision 2 must bump to revision 3 (not be shadowed).
        QJsonObject updatedRev1 = rev1Json;
        QJsonObject modelObj = updatedRev1.value(QStringLiteral("model")).toObject();
        QJsonArray modesArr = modelObj.value(QStringLiteral("modes")).toArray();
        QJsonObject mode0 = modesArr[0].toObject();
        QJsonArray fieldsArr = mode0.value(QStringLiteral("fields")).toArray();
        fieldsArr.append(QJsonObject{
            {QStringLiteral("key"), QStringLiteral("resolution")},
            {QStringLiteral("label"), QStringLiteral("Разрешение")},
            {QStringLiteral("type"), QStringLiteral("enum")},
            {QStringLiteral("options"), QJsonArray{QStringLiteral("1K"), QStringLiteral("2K")}},
            {QStringLiteral("default"), QStringLiteral("2K")},
            {QStringLiteral("required"), false},
        });
        mode0.insert(QStringLiteral("fields"), fieldsArr);
        modesArr[0] = mode0;
        modelObj.insert(QStringLiteral("modes"), modesArr);
        updatedRev1.insert(QStringLiteral("model"), modelObj);

        const auto imp3 = cat.importProfileJson(updatedRev1, &hadConflict);
        QVERIFY(imp3.ok());
        QVERIFY(hadConflict);
        QCOMPARE(imp3.value().revision, 3);
        QCOMPARE(imp3.value().enabled, false);

        QVERIFY(cat.saveToFile(catalogFile).ok());

        catalog::ModelCatalog reloaded;
        QVERIFY(reloaded.loadFromFile(catalogFile).ok());
        QCOMPARE(reloaded.revisionsFor(QStringLiteral("demo"), QStringLiteral("demo/image")), (QList<int>{1, 2, 3}));
        const auto r1 = reloaded.resolve(QStringLiteral("demo"), QStringLiteral("demo/image"), 1);
        QVERIFY(r1.ok());
        QCOMPARE(r1.value().revision, 1);
        const auto latest = reloaded.resolve(QStringLiteral("demo"), QStringLiteral("demo/image"), 0);
        QVERIFY(latest.ok());
        QCOMPARE(latest.value().revision, 3);
        QCOMPARE(latest.value().enabled, false);
        QCOMPARE(latest.value().modes[0].fields.size(), 3);
    }
};

QTEST_MAIN(TestCatalog)
#include "test_catalog.moc"
