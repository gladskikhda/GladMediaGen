#pragma once

#include <QDateTime>
#include <QString>
#include <QtGlobal>

namespace gladmediagen::domain {

using ProjectId = QString;
using ChatId = QString;
using AssetId = QString;
using RequestId = QString;
using OutputId = QString;
using JobId = QString;
using ProviderId = QString;
using ModelId = QString;
using OperationId = QString;
using Revision = qint64;

class IClock {
public:
    virtual ~IClock() = default;
    virtual QDateTime nowUtc() const = 0;
};

class IIdGenerator {
public:
    virtual ~IIdGenerator() = default;
    virtual QString nextId() = 0;
};

}  // namespace gladmediagen::domain
