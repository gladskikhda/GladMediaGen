#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include "catalog/DeclarativeAdapter.h"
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

}  // namespace

class TestCatalogContracts : public QObject {
    Q_OBJECT

private slots:
    void testImageExampleRequestPlanAndMultiOutputSubmit()
    {
        const auto profRes = catalog::parseAndValidateProfile(loadExampleJson(QStringLiteral("image.json")));
        QVERIFY(profRes.ok());

        domain::RequestSnapshot snap;
        snap.requestId = QStringLiteral("req-img-1");
        snap.chatId = QStringLiteral("chat-1");
        snap.prompt = QStringLiteral("Minimal studio lamp");
        snap.providerId = QStringLiteral("demo");
        snap.modelId = QStringLiteral("demo/image");
        snap.mode = QStringLiteral("text");
        snap.values.insert(QStringLiteral("ratio"), QStringLiteral("1:1"));
        snap.values.insert(QStringLiteral("format"), QStringLiteral("png"));
        // Extra/hidden field must NOT appear in outbound request body.
        snap.values.insert(QStringLiteral("hiddenSecret"), QStringLiteral("must-not-leak"));

        catalog::DeclarativeAdapter adapter;
        const auto planRes = adapter.build(snap, profRes.value());
        QVERIFY(planRes.ok());
        const auto &plan = planRes.value();
        QCOMPARE(plan.method, domain::HttpMethod::Post);
        QVERIFY(plan.isPaidSubmit);
        QVERIFY(!plan.allowAutoRetry);
        QCOMPARE(plan.path, QStringLiteral("/demo/image"));

        const QJsonObject body = QJsonDocument::fromJson(plan.body).object();
        QCOMPARE(body.value(QStringLiteral("model")).toString(), QStringLiteral("demo/image"));
        QCOMPARE(body.value(QStringLiteral("ratio")).toString(), QStringLiteral("1:1"));
        QCOMPARE(body.value(QStringLiteral("format")).toString(), QStringLiteral("png"));
        QVERIFY(!body.contains(QStringLiteral("hiddenSecret")));

        const QByteArray payload1("PNGDATA1");
        const QByteArray payload2("PNGDATA2");
        domain::TransportReply reply;
        reply.httpStatus = 200;
        reply.body = QJsonDocument(QJsonObject{
            {QStringLiteral("data"), QJsonArray{
                QJsonObject{{QStringLiteral("b64_json"), QString::fromLatin1(payload1.toBase64())}},
                QJsonObject{{QStringLiteral("b64_json"), QString::fromLatin1(payload2.toBase64())}},
            }},
        }).toJson(QJsonDocument::Compact);

        const auto submitRes = adapter.parseSubmit(reply, profRes.value());
        QVERIFY(submitRes.ok());
        QVERIFY(!submitRes.value().isAsync);
        QCOMPARE(submitRes.value().rawOutputs.size(), 2);
        QCOMPARE(submitRes.value().rawOutputs[0], payload1);
        QCOMPARE(submitRes.value().rawOutputs[1], payload2);
    }

    void testVideoExampleRequestPlanPreservesFalseAndParsesAsyncPoll()
    {
        const auto profRes = catalog::parseAndValidateProfile(loadExampleJson(QStringLiteral("video.json")));
        QVERIFY(profRes.ok());

        domain::RequestSnapshot snap;
        snap.requestId = QStringLiteral("req-vid-1");
        snap.chatId = QStringLiteral("chat-1");
        snap.prompt = QStringLiteral("Waves @image1");
        snap.providerId = QStringLiteral("demo");
        snap.modelId = QStringLiteral("demo/video");
        snap.mode = QStringLiteral("reference");
        snap.values.insert(QStringLiteral("ratio"), QStringLiteral("16:9"));
        snap.values.insert(QStringLiteral("duration"), 6);
        snap.values.insert(QStringLiteral("audio"), false);
        snap.values.insert(QStringLiteral("unusedField"), QStringLiteral("ignore-me"));
        snap.bindings.append({QStringLiteral("@image1"), QStringLiteral("a1"), domain::InputRole::Reference});
        snap.assets.append(domain::Asset{
            QStringLiteral("a1"),
            domain::AssetKind::Image,
            QStringLiteral("assets/a1.png"),
            QStringLiteral("a1.png"),
            QStringLiteral("image/png"),
            4,
            QStringLiteral("hash"),
            std::nullopt,
        });

        catalog::DeclarativeAdapter adapter([](const domain::Asset &) {
            return domain::Result<QByteArray>::success(QByteArray("FAKE"));
        });

        const auto planRes = adapter.build(snap, profRes.value());
        QVERIFY(planRes.ok());
        const QJsonObject body = QJsonDocument::fromJson(planRes.value().body).object();
        // False value must be preserved explicitly.
        QVERIFY(body.contains(QStringLiteral("sound")));
        QCOMPARE(body.value(QStringLiteral("sound")).toBool(true), false);
        QCOMPARE(body.value(QStringLiteral("seconds")).toInt(), 6);
        QVERIFY(!body.contains(QStringLiteral("unusedField")));

        const QJsonArray refs = body.value(QStringLiteral("references")).toArray();
        QCOMPARE(refs.size(), 1);
        const QString url = refs[0].toObject().value(QStringLiteral("image_url")).toObject().value(QStringLiteral("url")).toString();
        QVERIFY(url.startsWith(QStringLiteral("data:image/png;base64,")));

        // Async submit response.
        domain::TransportReply submitReply;
        submitReply.httpStatus = 200;
        submitReply.body = R"({"id":"job-xyz-42"})";
        const auto submitRes = adapter.parseSubmit(submitReply, profRes.value());
        QVERIFY(submitRes.ok());
        QVERIFY(submitRes.value().isAsync);
        QCOMPARE(submitRes.value().remoteId, QStringLiteral("job-xyz-42"));

        // Poll statuses: waiting -> Pending, done -> Ready, error -> Failed, unknown -> error.
        domain::TransportReply pollReply;
        pollReply.httpStatus = 200;

        pollReply.body = R"({"status":"waiting"})";
        auto p = adapter.parsePoll(pollReply, profRes.value());
        QVERIFY(p.ok());
        QCOMPARE(p.value().status, domain::PollStatus::Pending);

        pollReply.body = R"({"status":"done"})";
        p = adapter.parsePoll(pollReply, profRes.value());
        QVERIFY(p.ok());
        QCOMPARE(p.value().status, domain::PollStatus::Ready);

        pollReply.body = R"({"status":"error"})";
        p = adapter.parsePoll(pollReply, profRes.value());
        QVERIFY(p.ok());
        QCOMPARE(p.value().status, domain::PollStatus::Failed);

        pollReply.body = R"({"status":"weird-unknown-state"})";
        p = adapter.parsePoll(pollReply, profRes.value());
        QVERIFY(!p.ok());
        QCOMPARE(p.error().code, domain::ErrorCode::TransportUnknown);
    }
};

QTEST_MAIN(TestCatalogContracts)
#include "test_catalog_contracts.moc"
