#pragma once

#include <QByteArray>
#include <QHash>
#include <QStringList>

#include "domain/ports/ITransportPort.h"

namespace gladmediagen::providers::mock {

// Fully offline demonstration transport (0 external network calls).
// Marks every response with header "X-GladMediaGen-Demo: true" so demo results
// are never mistaken for live cloud generations.
class MockTransport final : public domain::ITransportPort {
public:
    MockTransport();

    domain::Result<domain::TransportReply> execute(
        const domain::RequestPlan &plan,
        const QString &credentialRef) override;

    void abortLocal(const domain::OperationId &operationId) override;

    int totalCallCount() const;
    int postCallCount() const;
    int getCallCount() const;
    const QStringList &abortedOperationIds() const;

    static QByteArray syntheticPngBytes();
    static QByteArray syntheticMp4Bytes();

private:
    int totalCalls_ = 0;
    int postCalls_ = 0;
    int getCalls_ = 0;
    int jobCounter_ = 0;
    QHash<QString, int> pollCounts_;
    QStringList abortedIds_;
};

}  // namespace gladmediagen::providers::mock
