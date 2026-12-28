#pragma once

#include <QList>
#include <QString>

namespace gladmediagen::domain {

struct OrderItem {
    QString id;
    bool pinned = false;
    int rank = 0;
};

// Normalizes order so pinned items precede unpinned items, each group sorted by rank
// and renumbered 0..N-1.
QList<OrderItem> normalizeOrder(QList<OrderItem> items);

// Changes pinned state; if group changes, places item at the end of its new group.
QList<OrderItem> applySetPinned(QList<OrderItem> items, const QString &id, bool pinned);

// Reorders item within its own pinned/unpinned group, placed before beforeId
// (or at the end of its group when beforeId is empty or not in the same group).
QList<OrderItem> applyReorder(QList<OrderItem> items, const QString &id, const QString &beforeId);

}  // namespace gladmediagen::domain
