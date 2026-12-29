#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>

namespace gladmediagen::presentation {

class WorkspaceTreeModel final : public QAbstractListModel {
    Q_OBJECT

public:
    struct Row {
        QString id;
        QString parentId;
        QString title;
        bool isProject = false;
        bool pinned = false;
        bool readOnly = false;
        bool expanded = false;
        bool selected = false;
        QString rootPath;
        int chatCount = 0;
        bool hasActiveJobs = false;
        bool canMoveUp = false;
        bool canMoveDown = false;
        int orphanCount = 0;
        bool missing = false;
    };

    enum Role : int {
        IdRole = Qt::UserRole + 1,
        ParentIdRole,
        TitleRole,
        IsProjectRole,
        PinnedRole,
        ReadOnlyRole,
        ExpandedRole,
        SelectedRole,
        RootPathRole,
        ChatCountRole,
        HasActiveJobsRole,
        CanMoveUpRole,
        CanMoveDownRole,
        OrphanCountRole,
        MissingRole,
    };
    Q_ENUM(Role)

    explicit WorkspaceTreeModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setRows(QList<Row> rows);
    int indexOfId(const QString &id, bool isProject) const;
    const QList<Row> &rows() const { return rows_; }

private:
    QList<Row> rows_;
};

}  // namespace gladmediagen::presentation
