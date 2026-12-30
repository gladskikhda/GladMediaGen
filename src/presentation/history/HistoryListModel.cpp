#include "presentation/history/HistoryListModel.h"

namespace gladmediagen::presentation {

HistoryListModel::HistoryListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int HistoryListModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return items_.size();
}

QVariant HistoryListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= items_.size())
        return {};

    const EntryItem &item = items_.at(index.row());
    switch (role) {
    case RequestIdRole:
        return item.requestId;
    case CreatedLocalRole:
        return item.createdLocalText;
    case Qt::DisplayRole:
    case PromptRole:
        return item.prompt;
    case ProviderIdRole:
        return item.providerId;
    case ModelIdRole:
        return item.modelId;
    case ModelShortNameRole:
        return item.modelShortName;
    case ModeRole:
        return item.mode;
    case ParamsSummaryRole:
        return item.paramsSummary;
    case AspectRatioRole:
        return item.aspectRatio;
    case ResolutionRole:
        return item.resolution;
    case DurationTextRole:
        return item.durationText;
    case AttachmentsRole:
        return item.attachments;
    case StateRole:
        return item.state;
    case StateLabelRole:
        return item.stateLabel;
    case SafeErrorRole:
        return item.safeError;
    case IsActiveRole:
        return item.isActive;
    case IsUnknownRole:
        return item.isUnknown;
    case IsPartialRole:
        return item.isPartial;
    case IsPausedRole:
        return item.isPaused;
    case OutputsRole:
        return item.outputs;
    default:
        return {};
    }
}

QHash<int, QByteArray> HistoryListModel::roleNames() const
{
    return {
        {RequestIdRole, "requestId"},
        {CreatedLocalRole, "createdLocalText"},
        {PromptRole, "prompt"},
        {ProviderIdRole, "providerId"},
        {ModelIdRole, "modelId"},
        {ModelShortNameRole, "modelShortName"},
        {ModeRole, "mode"},
        {ParamsSummaryRole, "paramsSummary"},
        {AspectRatioRole, "aspectRatio"},
        {ResolutionRole, "resolution"},
        {DurationTextRole, "durationText"},
        {AttachmentsRole, "attachments"},
        {StateRole, "state"},
        {StateLabelRole, "stateLabel"},
        {SafeErrorRole, "safeError"},
        {IsActiveRole, "isActive"},
        {IsUnknownRole, "isUnknown"},
        {IsPartialRole, "isPartial"},
        {IsPausedRole, "isPaused"},
        {OutputsRole, "outputs"},
    };
}

void HistoryListModel::resetEntries(QList<EntryItem> chronological)
{
    beginResetModel();
    items_ = std::move(chronological);
    endResetModel();
}

void HistoryListModel::prependOlderEntries(QList<EntryItem> chronologicalOlder)
{
    if (chronologicalOlder.isEmpty())
        return;
    const int count = chronologicalOlder.size();
    beginInsertRows(QModelIndex(), 0, count - 1);
    for (int i = count - 1; i >= 0; --i)
        items_.prepend(std::move(chronologicalOlder[i]));
    endInsertRows();
}

bool HistoryListModel::upsertEntry(const EntryItem &item)
{
    const int idx = indexOfRequest(item.requestId);
    if (idx >= 0) {
        items_[idx] = item;
        const QModelIndex mi = index(idx, 0);
        emit dataChanged(mi, mi);
        return false;
    }
    const int row = items_.size();
    beginInsertRows(QModelIndex(), row, row);
    items_.append(item);
    endInsertRows();
    return true;
}

bool HistoryListModel::removeEntry(const QString &requestId)
{
    const int idx = indexOfRequest(requestId);
    if (idx < 0)
        return false;
    beginRemoveRows(QModelIndex(), idx, idx);
    items_.removeAt(idx);
    endRemoveRows();
    return true;
}

bool HistoryListModel::updateOutputThumbnail(
    const QString &requestId,
    const QString &outputId,
    const QUrl &thumbUrl)
{
    const int idx = indexOfRequest(requestId);
    if (idx < 0)
        return false;
    auto &outs = items_[idx].outputs;
    for (int i = 0; i < outs.size(); ++i) {
        QVariantMap m = outs[i].toMap();
        if (m.value(QStringLiteral("id")).toString() == outputId) {
            if (m.value(QStringLiteral("thumbnailUrl")).toString() == thumbUrl.toString())
                return false;
            m.insert(QStringLiteral("thumbnailUrl"), thumbUrl.toString());
            outs[i] = m;
            const QModelIndex mi = index(idx, 0);
            emit dataChanged(mi, mi, {OutputsRole});
            return true;
        }
    }
    return false;
}

int HistoryListModel::indexOfRequest(const QString &requestId) const
{
    for (int i = 0; i < items_.size(); ++i) {
        if (items_[i].requestId == requestId)
            return i;
    }
    return -1;
}

}  // namespace gladmediagen::presentation
