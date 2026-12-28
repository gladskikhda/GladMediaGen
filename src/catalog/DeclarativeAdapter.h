#pragma once

#include <QByteArray>
#include <functional>

#include "domain/Error.h"
#include "domain/MediaTypes.h"
#include "domain/ports/IAdapterPort.h"

namespace gladmediagen::catalog {

class DeclarativeAdapter final : public domain::IAdapterPort {
public:
    using AssetBytesLoader = std::function<domain::Result<QByteArray>(const domain::Asset &asset)>;

    explicit DeclarativeAdapter(AssetBytesLoader bytesLoader = {});

    domain::Result<domain::RequestPlan> build(
        const domain::RequestSnapshot &snapshot,
        const domain::ModelProfile &profile) override;

    domain::Result<domain::SubmitOutcome> parseSubmit(
        const domain::TransportReply &reply,
        const domain::ModelProfile &profile) override;

    domain::Result<domain::PollOutcome> parsePoll(
        const domain::TransportReply &reply,
        const domain::ModelProfile &profile) override;

private:
    AssetBytesLoader bytesLoader_;
};

}  // namespace gladmediagen::catalog
