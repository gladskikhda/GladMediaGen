#pragma once

#include <QList>
#include <QQueue>
#include <QString>
#include <QStringList>

#include "domain/ports/ITransportPort.h"

namespace gladmediagen::testsupport {

class FakeTransport final : public domain::ITransportPort {
public:
    struct RecordedCall {
        domain::RequestPlan plan;
        QString credentialRef;
    };

    void enqueueReply(domain::Result<domain::TransportReply> reply);
    void enqueueHttpReply(int statusCode, const QByteArray &body, const QMap<QString, QString> &headers = {});
    void enqueueTimeout();
    void enqueueError(domain::Error error);

    domain::Result<domain::TransportReply> execute(
        const domain::RequestPlan &plan,
        const QString &credentialRef) override;
    void abortLocal(const domain::OperationId &operationId) override;

    int totalCallCount() const;
    int getCallCount() const;
    int postCallCount() const;
    int paidSubmitCallCount() const;

    const QList<RecordedCall> &recordedCalls() const;
    const QStringList &abortedOperationIds() const;
    void clear();

private:
    QQueue<domain::Result<domain::TransportReply>> responses_;
    QList<RecordedCall> calls_;
    QStringList abortedIds_;
};

}  // namespace gladmediagen::testsupport
