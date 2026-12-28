#include "FakeTransport.h"

namespace gladmediagen::testsupport {

void FakeTransport::enqueueReply(domain::Result<domain::TransportReply> reply)
{
    responses_.enqueue(std::move(reply));
}

void FakeTransport::enqueueHttpReply(
    int statusCode,
    const QByteArray &body,
    const QMap<QString, QString> &headers)
{
    domain::TransportReply reply;
    reply.httpStatus = statusCode;
    reply.body = body;
    reply.headers = headers;
    responses_.enqueue(domain::Result<domain::TransportReply>::success(std::move(reply)));
}

void FakeTransport::enqueueTimeout()
{
    domain::TransportReply reply;
    reply.timedOut = true;
    reply.transportError = domain::Error{
        domain::ErrorCode::TransportUnknown,
        std::nullopt,
        QStringLiteral("Request timed out; outcome unknown"),
        domain::RetryKind::UserDecision,
    };
    responses_.enqueue(domain::Result<domain::TransportReply>::success(std::move(reply)));
}

void FakeTransport::enqueueError(domain::Error error)
{
    responses_.enqueue(domain::Result<domain::TransportReply>::failure(std::move(error)));
}

domain::Result<domain::TransportReply> FakeTransport::execute(
    const domain::RequestPlan &plan,
    const QString &credentialRef)
{
    calls_.append(RecordedCall{plan, credentialRef});
    if (responses_.isEmpty()) {
        return domain::Result<domain::TransportReply>::failure(domain::Error{
            domain::ErrorCode::Internal,
            std::nullopt,
            QStringLiteral("FakeTransport has no scripted response"),
            domain::RetryKind::Never,
        });
    }
    return responses_.dequeue();
}

void FakeTransport::abortLocal(const domain::OperationId &operationId)
{
    abortedIds_.append(operationId);
}

int FakeTransport::totalCallCount() const
{
    return calls_.size();
}

int FakeTransport::getCallCount() const
{
    int count = 0;
    for (const auto &call : calls_) {
        if (call.plan.method == domain::HttpMethod::Get)
            ++count;
    }
    return count;
}

int FakeTransport::postCallCount() const
{
    int count = 0;
    for (const auto &call : calls_) {
        if (call.plan.method == domain::HttpMethod::Post)
            ++count;
    }
    return count;
}

int FakeTransport::paidSubmitCallCount() const
{
    int count = 0;
    for (const auto &call : calls_) {
        if (call.plan.isPaidSubmit)
            ++count;
    }
    return count;
}

const QList<FakeTransport::RecordedCall> &FakeTransport::recordedCalls() const
{
    return calls_;
}

const QStringList &FakeTransport::abortedOperationIds() const
{
    return abortedIds_;
}

void FakeTransport::clear()
{
    responses_.clear();
    calls_.clear();
    abortedIds_.clear();
}

}  // namespace gladmediagen::testsupport
