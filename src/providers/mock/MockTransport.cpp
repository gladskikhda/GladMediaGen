#include "providers/mock/MockTransport.h"

#include <QBuffer>
#include <QColor>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace gladmediagen::providers::mock {

MockTransport::MockTransport() = default;

QByteArray MockTransport::syntheticPngBytes()
{
    QImage img(16, 16, QImage::Format_RGB32);
    img.fill(QColor(59, 130, 246));
    QByteArray out;
    QBuffer buf(&out);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    return out;
}

QByteArray MockTransport::syntheticMp4Bytes()
{
    // Minimal valid ISO BMFF ftyp+moov synthetic video bytes.
    const char ftyp[] = {
        0x00, 0x00, 0x00, 0x18, 'f', 't', 'y', 'p',
        'i', 's', 'o', 'm', 0x00, 0x00, 0x02, 0x00,
        'i', 's', 'o', 'm', 'i', 's', 'o', '2',
        0x00, 0x00, 0x00, 0x08, 'm', 'o', 'o', 'v',
    };
    return QByteArray(ftyp, sizeof(ftyp));
}

domain::Result<domain::TransportReply> MockTransport::execute(
    const domain::RequestPlan &plan,
    const QString &)
{
    ++totalCalls_;
    if (plan.method == domain::HttpMethod::Post)
        ++postCalls_;
    else
        ++getCalls_;

    domain::TransportReply reply;
    reply.httpStatus = 200;
    reply.headers.insert(QStringLiteral("X-GladMediaGen-Demo"), QStringLiteral("true"));

    if (plan.method == domain::HttpMethod::Post && plan.path.contains(QStringLiteral("image"))) {
        const QByteArray b64 = syntheticPngBytes().toBase64();
        reply.headers.insert(QStringLiteral("Content-Type"), QStringLiteral("application/json"));
        reply.body = QJsonDocument(QJsonObject{
            {QStringLiteral("demo"), true},
            {QStringLiteral("data"), QJsonArray{
                QJsonObject{{QStringLiteral("b64_json"), QString::fromLatin1(b64)}},
            }},
        }).toJson(QJsonDocument::Compact);
        return domain::Result<domain::TransportReply>::success(reply);
    }

    if (plan.method == domain::HttpMethod::Post) {
        ++jobCounter_;
        const QString remoteId = QStringLiteral("demo-job-%1").arg(jobCounter_);
        pollCounts_.insert(remoteId, 0);
        reply.headers.insert(QStringLiteral("Content-Type"), QStringLiteral("application/json"));
        reply.body = QJsonDocument(QJsonObject{
            {QStringLiteral("demo"), true},
            {QStringLiteral("id"), remoteId},
            {QStringLiteral("status"), QStringLiteral("waiting")},
        }).toJson(QJsonDocument::Compact);
        return domain::Result<domain::TransportReply>::success(reply);
    }

    // Async download GET.
    if (plan.path.endsWith(QStringLiteral("/file")) || plan.path.endsWith(QStringLiteral("/content"))) {
        reply.headers.insert(QStringLiteral("Content-Type"), QStringLiteral("video/mp4"));
        reply.body = syntheticMp4Bytes();
        return domain::Result<domain::TransportReply>::success(reply);
    }

    // Async poll GET: first poll -> waiting, second+ -> done.
    const QString key = plan.path.section(QLatin1Char('/'), -1);
    const int count = pollCounts_.value(key, 0) + 1;
    pollCounts_.insert(key, count);
    const QString status = (count < 2) ? QStringLiteral("waiting") : QStringLiteral("done");
    reply.headers.insert(QStringLiteral("Content-Type"), QStringLiteral("application/json"));
    reply.body = QJsonDocument(QJsonObject{
        {QStringLiteral("demo"), true},
        {QStringLiteral("status"), status},
    }).toJson(QJsonDocument::Compact);
    return domain::Result<domain::TransportReply>::success(reply);
}

void MockTransport::abortLocal(const domain::OperationId &operationId)
{
    abortedIds_.append(operationId);
}

int MockTransport::totalCallCount() const
{
    return totalCalls_;
}

int MockTransport::postCallCount() const
{
    return postCalls_;
}

int MockTransport::getCallCount() const
{
    return getCalls_;
}

const QStringList &MockTransport::abortedOperationIds() const
{
    return abortedIds_;
}

}  // namespace gladmediagen::providers::mock
