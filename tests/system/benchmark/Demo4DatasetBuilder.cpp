#include "Demo4DatasetBuilder.h"

#include <QBuffer>
#include <QColor>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFont>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLinearGradient>
#include <QPainter>
#include <QTimeZone>

#include "app/UuidGenerator.h"
#include "catalog/ModelCatalog.h"
#include "catalog/ProfileValidator.h"
#include "domain/ChatTypes.h"
#include "domain/Ids.h"
#include "media/AtomicMediaFile.h"
#include "media/MediaStore.h"
#include "storage/AtomicJson.h"
#include "storage/ChatStore.h"
#include "storage/WorkspaceStore.h"

namespace gladmediagen::benchmark {

namespace {

class SeqClock final : public domain::IClock {
public:
    explicit SeqClock(QDateTime base)
        : now_(std::move(base))
    {
    }
    QDateTime nowUtc() const override { return now_; }
    void advanceSec(qint64 s) { now_ = now_.addSecs(s); }

private:
    QDateTime now_;
};

class SeqIds final : public domain::IIdGenerator {
public:
    explicit SeqIds(QString prefix)
        : prefix_(std::move(prefix))
    {
    }
    QString nextId() override { return QStringLiteral("%1-%2").arg(prefix_).arg(++n_, 5, 10, QLatin1Char('0')); }

private:
    QString prefix_;
    int n_ = 0;
};

QByteArray renderSyntheticPng(int index)
{
    const bool wide = (index % 3 != 0);
    const int w = wide ? 320 : 220;
    const int h = wide ? 180 : 220;
    QImage img(w, h, QImage::Format_RGB32);

    const QColor c1 = QColor::fromHsv((index * 29) % 360, 170, 225);
    const QColor c2 = QColor::fromHsv((index * 29 + 110) % 360, 190, 95);
    QLinearGradient grad(0, 0, w, h);
    grad.setColorAt(0.0, c1);
    grad.setColorAt(1.0, c2);

    QPainter p(&img);
    p.fillRect(img.rect(), grad);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 55));
    const int radius = 24 + (index % 5) * 10;
    p.drawEllipse(QPoint(w / 3 + (index % 7) * 12, h / 2), radius, radius);

    p.setPen(QColor(255, 255, 255, 230));
    QFont font;
    font.setPixelSize(22);
    font.setBold(true);
    p.setFont(font);
    p.drawText(img.rect(), Qt::AlignCenter, QStringLiteral("#%1").arg(index + 1, 3, 10, QLatin1Char('0')));
    p.end();

    QByteArray out;
    QBuffer buf(&out);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    return out;
}

QByteArray minimalMp4Bytes()
{
    const char ftyp[] = {
        0x00, 0x00, 0x00, 0x18, 'f', 't', 'y', 'p',
        'i', 's', 'o', 'm', 0x00, 0x00, 0x02, 0x00,
        'i', 's', 'o', 'm', 'i', 's', 'o', '2',
        0x00, 0x00, 0x00, 0x08, 'm', 'o', 'o', 'v',
    };
    return QByteArray(ftyp, sizeof(ftyp));
}

QByteArray loadVideoBytes(const QString &videoFixturePath)
{
    if (!videoFixturePath.isEmpty()) {
        QFile f(videoFixturePath);
        if (f.open(QIODevice::ReadOnly)) {
            const QByteArray bytes = f.readAll();
            if (!bytes.isEmpty())
                return bytes;
        }
    }
    return minimalMp4Bytes();
}

QString sha256Hex(const QByteArray &bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

void writeDemoConfig(const QString &configDir)
{
    QDir().mkpath(configDir);

    const QJsonObject providersRoot{
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("providers"), QJsonArray{
            QJsonObject{
                {QStringLiteral("id"), QStringLiteral("demo")},
                {QStringLiteral("origin"), QStringLiteral("https://demo.invalid")},
                {QStringLiteral("auth"), QStringLiteral("none")},
                {QStringLiteral("timeoutSec"), 30},
                {QStringLiteral("enabled"), true},
                {QStringLiteral("trustedOrigin"), QStringLiteral("https://demo.invalid")},
                {QStringLiteral("credentialRef"), QStringLiteral("provider:demo")},
            },
        }},
    };
    storage::writeJsonAtomic(QDir(configDir).filePath(QStringLiteral("providers.json")), providersRoot);

    const QByteArray imgProfile = R"JSON({
      "schemaVersion": 1,
      "revision": 1,
      "enabled": true,
      "provider": { "id": "demo", "origin": "https://demo.invalid", "auth": "none", "timeoutSec": 30 },
      "model": {
        "id": "demo/image",
        "kind": "image",
        "modes": [{
          "id": "text",
          "fields": [
            { "key": "ratio", "label": "Соотношение сторон", "type": "enum", "options": ["1:1", "16:9"], "default": "16:9", "required": true },
            { "key": "format", "label": "Формат файла", "type": "enum", "options": ["png", "jpeg"], "default": "png", "required": true }
          ],
          "inputs": []
        }]
      },
      "protocol": {
        "type": "sync",
        "submit": "/demo/image",
        "body": { "model": "$model", "prompt": "$prompt", "ratio": "$fields.ratio", "format": "$fields.format" },
        "result": "base64",
        "resultPath": "data[].b64_json"
      }
    })JSON";

    const QByteArray vidProfile = R"JSON({
      "schemaVersion": 1,
      "revision": 1,
      "enabled": true,
      "provider": { "id": "demo", "origin": "https://demo.invalid", "auth": "none", "timeoutSec": 30 },
      "model": {
        "id": "demo/video",
        "kind": "video",
        "modes": [{
          "id": "reference",
          "fields": [
            { "key": "ratio", "label": "Соотношение сторон", "type": "enum", "options": ["1:1", "16:9"], "default": "16:9", "required": true },
            { "key": "duration", "label": "Длительность (с)", "type": "int", "min": 2, "max": 8, "step": 2, "default": 4, "required": true },
            { "key": "audio", "label": "Нативное аудио", "type": "bool", "default": false, "required": false }
          ],
          "inputs": [{ "kind": "image", "role": "reference", "min": 1, "max": 2, "maxBytes": 5000000 }]
        }]
      },
      "protocol": {
        "type": "async",
        "submit": "/demo/video",
        "body": { "model": "$model", "prompt": "$prompt", "ratio": "$fields.ratio", "seconds": "$fields.duration", "sound": "$fields.audio", "references": "$references" },
        "codec": "typedDataUri",
        "poll": "/demo/jobs/{id}",
        "download": "/demo/jobs/{id}/file",
        "idPath": "id",
        "statusPath": "status",
        "states": { "pending": ["waiting", "running"], "ready": ["done"], "failed": ["error"] },
        "result": "binary"
      }
    })JSON";

    catalog::ModelCatalog catalog;
    const auto ip = catalog::parseAndValidateProfile(QJsonDocument::fromJson(imgProfile).object());
    const auto vp = catalog::parseAndValidateProfile(QJsonDocument::fromJson(vidProfile).object());
    if (ip.ok())
        catalog.upsertProfile(ip.value());
    if (vp.ok())
        catalog.upsertProfile(vp.value());
    catalog.saveToFile(QDir(configDir).filePath(QStringLiteral("catalog.json")));
}

}  // namespace

Demo4Summary buildDemo4Workspace(
    const QString &dataDir,
    const QString &videoFixturePath,
    int totalEntries,
    int distinctImages)
{
    QElapsedTimer timer;
    timer.start();

    QDir().mkpath(dataDir);
    const QString projectsRoot = QDir(dataDir).filePath(QStringLiteral("projects"));
    const QString thumbsDir = QDir(dataDir).filePath(QStringLiteral("thumbs"));
    const QString configDir = QDir(dataDir).filePath(QStringLiteral("config"));
    QDir().mkpath(projectsRoot);
    QDir().mkpath(thumbsDir);

    SeqClock clock(QDateTime(QDate(2026, 12, 1), QTime(8, 0, 0), QTimeZone::UTC));
    SeqIds ids(QStringLiteral("d4"));
    storage::WorkspaceStore workspace(dataDir, clock, ids);
    storage::ChatStore chatStore(workspace, clock);
    media::MediaStore mediaStore(workspace, ids, thumbsDir);

    writeDemoConfig(configDir);

    Demo4Summary summary;
    summary.dataDir = QDir::cleanPath(dataDir);

    const auto mainProjRes = workspace.createProject(projectsRoot, QStringLiteral("Демо 4 · Нагрузка"));
    const auto archProjRes = workspace.createProject(projectsRoot, QStringLiteral("Архив референсов"));
    if (!mainProjRes.ok() || !archProjRes.ok())
        return summary;

    summary.mainProjectId = mainProjRes.value().id;
    summary.archiveProjectId = archProjRes.value().id;

    const auto mainChatRes = workspace.createChat(summary.mainProjectId, QStringLiteral("История 1000 записей"));
    const auto draftChatRes = workspace.createChat(summary.mainProjectId, QStringLiteral("Черновик с вложениями"));
    const auto archChatRes = workspace.createChat(summary.archiveProjectId, QStringLiteral("Референсы"));
    if (!mainChatRes.ok() || !draftChatRes.ok() || !archChatRes.ok())
        return summary;

    summary.mainChatId = mainChatRes.value().id;
    summary.draftChatId = draftChatRes.value().id;
    workspace.setPinned(summary.draftChatId, true);

    const QString mainChatDir = workspace.chatDir(summary.mainChatId);
    const QByteArray mp4Bytes = loadVideoBytes(videoFixturePath);
    const QString mp4Sha = sha256Hex(mp4Bytes);

    // Pre-generate distinct PNG payloads so we can guarantee exactly `distinctImages`
    // unique thumbnails spread across the latest entries (immediately visible on load).
    QList<QByteArray> pngPayloads;
    QList<QString> pngShas;
    pngPayloads.reserve(distinctImages);
    pngShas.reserve(distinctImages);
    for (int k = 0; k < distinctImages; ++k) {
        const QByteArray bytes = renderSyntheticPng(k);
        pngPayloads.append(bytes);
        pngShas.append(sha256Hex(bytes));
    }

    const QStringList prompts = {
        QStringLiteral("Минималистичная настольная лампа в утреннем свете, мягкие тени"),
        QStringLiteral("Большой мыльный пузырь над зелёным полем в солнечный день"),
        QStringLiteral("Архитектурный разрез деревянного дома у северного озера, кинематографично"),
        QStringLiteral("Очень длинное описание сцены для проверки переноса строк и высоты карточки в ленте истории: ночной дождь на тихой улице, отражения фонарей на мокром асфальте, лёгкий туман у горизонта"),
        QStringLiteral("Плавный пролёт камеры вдоль стеклянного фасада на закате @image1"),
    };

    const QString imgProfileJson = QStringLiteral("{\"schemaVersion\":1,\"revision\":1,\"enabled\":true,\"provider\":{\"id\":\"demo\",\"origin\":\"https://demo.invalid\",\"auth\":\"none\",\"timeoutSec\":30},\"model\":{\"id\":\"demo/image\",\"kind\":\"image\",\"modes\":[{\"id\":\"text\",\"fields\":[{\"key\":\"ratio\",\"label\":\"Соотношение сторон\",\"type\":\"enum\",\"options\":[\"1:1\",\"16:9\"],\"default\":\"16:9\",\"required\":true},{\"key\":\"format\",\"label\":\"Формат файла\",\"type\":\"enum\",\"options\":[\"png\",\"jpeg\"],\"default\":\"png\",\"required\":true}],\"inputs\":[]}]},\"protocol\":{\"type\":\"sync\",\"submit\":\"/demo/image\",\"body\":{\"model\":\"$model\",\"prompt\":\"$prompt\"},\"result\":\"base64\",\"resultPath\":\"data[].b64_json\"}}");
    const QJsonObject imgProfileObj = QJsonDocument::fromJson(imgProfileJson.toUtf8()).object();

    int placedDistinct = 0;
    const int distinctStartIdx = std::max(0, totalEntries - distinctImages);

    for (int i = 0; i < totalEntries; ++i) {
        clock.advanceSec(15);
        const QString reqId = QStringLiteral("req-%1").arg(i + 1, 4, 10, QLatin1Char('0'));
        const bool isDistinctSlot = (i >= distinctStartIdx && placedDistinct < distinctImages);
        const bool isVideo = (!isDistinctSlot && (i % 10 == 3));
        const bool isFailed = (!isDistinctSlot && !isVideo && (i % 20 == 7));
        const bool isPaused = (!isDistinctSlot && !isVideo && !isFailed && (i % 33 == 11));
        const bool isUnknown = (!isDistinctSlot && !isVideo && !isFailed && !isPaused && (i % 50 == 17));
        const bool isPartial = (!isDistinctSlot && !isVideo && !isFailed && !isPaused && !isUnknown && (i % 50 == 23));

        domain::RequestSnapshot snap;
        snap.requestId = reqId;
        snap.chatId = summary.mainChatId;
        snap.draftRevision = i + 1;
        snap.createdUtc = clock.nowUtc();
        snap.prompt = QStringLiteral("[%1] %2").arg(i + 1).arg(prompts.at(i % prompts.size()));
        snap.providerId = QStringLiteral("demo");
        snap.modelId = isVideo ? QStringLiteral("demo/video") : QStringLiteral("demo/image");
        snap.mode = isVideo ? QStringLiteral("reference") : QStringLiteral("text");
        if (isVideo) {
            snap.values = {
                {QStringLiteral("ratio"), (i % 2 == 0) ? QStringLiteral("16:9") : QStringLiteral("1:1")},
                {QStringLiteral("duration"), 4},
                {QStringLiteral("audio"), (i % 4 == 0)},
            };
        } else {
            snap.values = {
                {QStringLiteral("ratio"), (i % 3 == 0) ? QStringLiteral("1:1") : QStringLiteral("16:9")},
                {QStringLiteral("format"), QStringLiteral("png")},
            };
        }
        snap.profileSnapshot = imgProfileObj;
        snap.adapterVersion = QStringLiteral("declarative-v1");

        const auto commitRes = chatStore.commitRequest(snap);
        if (!commitRes.ok())
            continue;

        chatStore.transition(reqId, domain::JobState::Queued, domain::JobState::Submitting, {});

        if (isDistinctSlot) {
            const int imgIdx = placedDistinct++;
            const QByteArray &bytes = pngPayloads.at(imgIdx);
            const QString outId = QStringLiteral("out-img-%1").arg(imgIdx + 1, 3, 10, QLatin1Char('0'));
            const QString relPath = QStringLiteral("outputs/%1.png").arg(outId);
            const QString absPath = QDir(mainChatDir).filePath(QStringLiteral("entries/%1/%2").arg(reqId, relPath));
            media::writeBytesAtomic(bytes, absPath, true, workspace.writePolicy());

            domain::Output out;
            out.id = outId;
            out.relPath = relPath;
            out.mime = QStringLiteral("image/png");
            out.bytes = bytes.size();
            out.sha256 = pngShas.at(imgIdx);
            mediaStore.registerOutput(summary.mainChatId, reqId, out);

            chatStore.transition(
                reqId,
                domain::JobState::Submitting,
                domain::JobState::Succeeded,
                domain::JobPatch{std::nullopt, QList<domain::Output>{out}, std::nullopt, std::nullopt});

            domain::Asset asAsset;
            asAsset.id = outId;
            asAsset.kind = domain::AssetKind::Image;
            asAsset.relPath = relPath;
            asAsset.originalName = QStringLiteral("%1.png").arg(outId);
            asAsset.mime = out.mime;
            asAsset.bytes = out.bytes;
            asAsset.sha256 = out.sha256;
            summary.distinctImages.append(Demo4ImageRef{asAsset, absPath});
            ++summary.distinctImageOutputs;
        } else if (isVideo) {
            const QString outId = QStringLiteral("out-vid-%1").arg(i + 1, 4, 10, QLatin1Char('0'));
            const QString relPath = QStringLiteral("outputs/%1.mp4").arg(outId);
            const QString absPath = QDir(mainChatDir).filePath(QStringLiteral("entries/%1/%2").arg(reqId, relPath));
            media::writeBytesAtomic(mp4Bytes, absPath, true, workspace.writePolicy());

            domain::Output out;
            out.id = outId;
            out.relPath = relPath;
            out.mime = QStringLiteral("video/mp4");
            out.bytes = mp4Bytes.size();
            out.sha256 = mp4Sha;
            mediaStore.registerOutput(summary.mainChatId, reqId, out);

            chatStore.transition(
                reqId,
                domain::JobState::Submitting,
                domain::JobState::Polling,
                domain::JobPatch{QStringLiteral("demo-vid-%1").arg(i + 1), std::nullopt, std::nullopt, clock.nowUtc()});
            chatStore.transition(
                reqId,
                domain::JobState::Polling,
                domain::JobState::Succeeded,
                domain::JobPatch{std::nullopt, QList<domain::Output>{out}, std::nullopt, std::nullopt});
            ++summary.videoOutputs;
        } else if (isFailed) {
            chatStore.transition(
                reqId,
                domain::JobState::Submitting,
                domain::JobState::Failed,
                domain::JobPatch{
                    std::nullopt,
                    std::nullopt,
                    domain::Error{
                        domain::ErrorCode::ValidationFailed,
                        QStringLiteral("resolution"),
                        QStringLiteral("HTTP 400: Demo validation error example"),
                        domain::RetryKind::Never,
                    },
                    std::nullopt,
                });
        } else if (isPaused) {
            chatStore.transition(
                reqId,
                domain::JobState::Submitting,
                domain::JobState::Polling,
                domain::JobPatch{QStringLiteral("demo-paused-%1").arg(i + 1), std::nullopt, std::nullopt, clock.nowUtc()});
            chatStore.transition(
                reqId,
                domain::JobState::Polling,
                domain::JobState::Paused,
                domain::JobPatch{
                    std::nullopt,
                    std::nullopt,
                    domain::Error{
                        domain::ErrorCode::RateLimit,
                        std::nullopt,
                        QStringLiteral("HTTP 429: Paused after retries"),
                        domain::RetryKind::ReadOnly,
                    },
                    std::nullopt,
                });
        } else if (isUnknown) {
            chatStore.transition(
                reqId,
                domain::JobState::Submitting,
                domain::JobState::Unknown,
                domain::JobPatch{
                    std::nullopt,
                    std::nullopt,
                    domain::Error{
                        domain::ErrorCode::TransportUnknown,
                        std::nullopt,
                        QStringLiteral("Request timed out; check remote job status manually"),
                        domain::RetryKind::UserDecision,
                    },
                    std::nullopt,
                });
        } else if (isPartial) {
            const QByteArray &bytes = pngPayloads.at(i % pngPayloads.size());
            const QString outId = QStringLiteral("out-part-%1").arg(i + 1, 4, 10, QLatin1Char('0'));
            const QString relPath = QStringLiteral("outputs/%1.png").arg(outId);
            const QString absPath = QDir(mainChatDir).filePath(QStringLiteral("entries/%1/%2").arg(reqId, relPath));
            media::writeBytesAtomic(bytes, absPath, true, workspace.writePolicy());

            domain::Output out;
            out.id = outId;
            out.relPath = relPath;
            out.mime = QStringLiteral("image/png");
            out.bytes = bytes.size();
            out.sha256 = pngShas.at(i % pngShas.size());
            mediaStore.registerOutput(summary.mainChatId, reqId, out);

            chatStore.transition(
                reqId,
                domain::JobState::Submitting,
                domain::JobState::Partial,
                domain::JobPatch{
                    std::nullopt,
                    QList<domain::Output>{out},
                    domain::Error{
                        domain::ErrorCode::Expired,
                        std::nullopt,
                        QStringLiteral("Second output expired before download"),
                        domain::RetryKind::ReadOnly,
                    },
                    std::nullopt,
                });
        } else {
            chatStore.transition(
                reqId,
                domain::JobState::Submitting,
                domain::JobState::Succeeded,
                domain::JobPatch{std::nullopt, QList<domain::Output>{}, std::nullopt, std::nullopt});
        }
        ++summary.totalEntries;
    }

    // Secondary chat with an active draft and 2 attachments for composer review.
    const QString tmpRef1 = QDir(dataDir).filePath(QStringLiteral("seed_ref1.png"));
    const QString tmpRef2 = QDir(dataDir).filePath(QStringLiteral("seed_ref2.png"));
    media::writeBytesAtomic(pngPayloads.value(0), tmpRef1, true, workspace.writePolicy());
    media::writeBytesAtomic(pngPayloads.value(1), tmpRef2, true, workspace.writePolicy());
    const auto a1 = mediaStore.ingest(summary.draftChatId, tmpRef1);
    const auto a2 = mediaStore.ingest(summary.draftChatId, tmpRef2);
    QFile::remove(tmpRef1);
    QFile::remove(tmpRef2);

    const auto draftCur = chatStore.loadDraft(summary.draftChatId);
    if (draftCur.ok() && a1.ok() && a2.ok()) {
        domain::Draft d;
        d.prompt = QStringLiteral("Проверка карусели вложений @image1 и @image2 в композере");
        d.providerId = QStringLiteral("demo");
        d.modelId = QStringLiteral("demo/video");
        d.mode = QStringLiteral("reference");
        d.bindings.append({QStringLiteral("@image1"), a1.value().id, domain::InputRole::Reference});
        d.bindings.append({QStringLiteral("@image2"), a2.value().id, domain::InputRole::Reference});
        d.values = {
            {QStringLiteral("ratio"), QStringLiteral("16:9")},
            {QStringLiteral("duration"), 4},
            {QStringLiteral("audio"), false},
        };
        chatStore.saveDraft(summary.draftChatId, draftCur.value().revision, d);
    }

    // Also add 1 entry in the archive project chat so switching projects shows real content.
    domain::RequestSnapshot archSnap;
    archSnap.requestId = QStringLiteral("arch-0001");
    archSnap.chatId = archChatRes.value().id;
    archSnap.draftRevision = 1;
    archSnap.createdUtc = clock.nowUtc();
    archSnap.prompt = QStringLiteral("Эталонная карточка в архивном проекте");
    archSnap.providerId = QStringLiteral("demo");
    archSnap.modelId = QStringLiteral("demo/image");
    archSnap.mode = QStringLiteral("text");
    archSnap.profileSnapshot = imgProfileObj;
    archSnap.adapterVersion = QStringLiteral("declarative-v1");
    if (chatStore.commitRequest(archSnap).ok()) {
        chatStore.transition(archSnap.requestId, domain::JobState::Queued, domain::JobState::Succeeded, {});
    }

    summary.buildElapsedMs = timer.elapsed();
    return summary;
}

}  // namespace gladmediagen::benchmark
