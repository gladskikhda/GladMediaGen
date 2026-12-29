#include "presentation/workspace/WorkspaceTreeModel.h"

namespace gladmediagen::presentation {

WorkspaceTreeModel::WorkspaceTreeModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int WorkspaceTreeModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return rows_.size();
}

QVariant WorkspaceTreeModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= rows_.size())
        return {};

    const Row &row = rows_.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case TitleRole:
        return row.title;
    case IdRole:
        return row.id;
    case ParentIdRole:
        return row.parentId;
    case IsProjectRole:
        return row.isProject;
    case PinnedRole:
        return row.pinned;
    case ReadOnlyRole:
        return row.readOnly;
    case ExpandedRole:
        return row.expanded;
    case SelectedRole:
        return row.selected;
    case RootPathRole:
        return row.rootPath;
    case ChatCountRole:
        return row.chatCount;
    case HasActiveJobsRole:
        return row.hasActiveJobs;
    case CanMoveUpRole:
        return row.canMoveUp;
    case CanMoveDownRole:
        return row.canMoveDown;
    case OrphanCountRole:
        return row.orphanCount;
    case MissingRole:
        return row.missing;
    default:
        return {};
    }
}

QHash<int, QByteArray> WorkspaceTreeModel::roleNames() const
{
    return {
        {IdRole, "itemId"},
        {ParentIdRole, "parentId"},
        {TitleRole, "title"},
        {IsProjectRole, "isProject"},
        {PinnedRole, "pinned"},
        {ReadOnlyRole, "readOnly"},
        {ExpandedRole, "expanded"},
        {SelectedRole, "selected"},
        {RootPathRole, "rootPath"},
        {ChatCountRole, "chatCount"},
        {HasActiveJobsRole, "hasActiveJobs"},
        {CanMoveUpRole, "canMoveUp"},
        {CanMoveDownRole, "canMoveDown"},
        {OrphanCountRole, "orphanCount"},
        {MissingRole, "missing"},
    };
}

void WorkspaceTreeModel::setRows(QList<Row> rows)
{
    beginResetModel();
    rows_ = std::move(rows);
    endResetModel();
}

int WorkspaceTreeModel::indexOfId(const QString &id, bool isProject) const
{
    for (int i = 0; i < rows_.size(); ++i) {
        if (rows_[i].isProject == isProject && rows_[i].id == id)
            return i;
    }
    return -1;
}

}  // namespace gladmediagen::presentation
