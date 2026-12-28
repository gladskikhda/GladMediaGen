#include "domain/workspace/WorkspaceOrdering.h"

#include <algorithm>

namespace gladmediagen::domain {

namespace {

int findItemIndex(const QList<OrderItem> &items, const QString &id)
{
    for (int i = 0; i < items.size(); ++i) {
        if (items[i].id == id)
            return i;
    }
    return -1;
}

void renumberGroup(QList<OrderItem> &group)
{
    for (int i = 0; i < group.size(); ++i)
        group[i].rank = i;
}

}  // namespace

QList<OrderItem> normalizeOrder(QList<OrderItem> items)
{
    QList<OrderItem> pinned;
    QList<OrderItem> unpinned;
    for (const auto &item : items) {
        if (item.pinned)
            pinned.append(item);
        else
            unpinned.append(item);
    }

    auto byRankThenId = [](const OrderItem &a, const OrderItem &b) {
        if (a.rank != b.rank)
            return a.rank < b.rank;
        return a.id < b.id;
    };

    std::stable_sort(pinned.begin(), pinned.end(), byRankThenId);
    std::stable_sort(unpinned.begin(), unpinned.end(), byRankThenId);

    renumberGroup(pinned);
    renumberGroup(unpinned);

    pinned.append(unpinned);
    return pinned;
}

QList<OrderItem> applySetPinned(QList<OrderItem> items, const QString &id, bool pinned)
{
    QList<OrderItem> normalized = normalizeOrder(std::move(items));
    const int idx = findItemIndex(normalized, id);
    if (idx < 0)
        return normalized;

    if (normalized[idx].pinned == pinned)
        return normalized;

    OrderItem moved = normalized.takeAt(idx);
    moved.pinned = pinned;

    int maxRank = -1;
    for (const auto &item : normalized) {
        if (item.pinned == pinned && item.rank > maxRank)
            maxRank = item.rank;
    }
    moved.rank = maxRank + 1;
    normalized.append(moved);
    return normalizeOrder(std::move(normalized));
}

QList<OrderItem> applyReorder(QList<OrderItem> items, const QString &id, const QString &beforeId)
{
    QList<OrderItem> normalized = normalizeOrder(std::move(items));
    const int idx = findItemIndex(normalized, id);
    if (idx < 0)
        return normalized;

    const bool groupPinned = normalized[idx].pinned;
    QList<OrderItem> group;
    QList<OrderItem> other;
    for (const auto &item : normalized) {
        if (item.pinned == groupPinned)
            group.append(item);
        else
            other.append(item);
    }

    const int srcInGroup = findItemIndex(group, id);
    if (srcInGroup < 0)
        return normalized;

    OrderItem moved = group.takeAt(srcInGroup);
    int dstInGroup = group.size();
    if (!beforeId.isEmpty() && beforeId != id) {
        const int foundBefore = findItemIndex(group, beforeId);
        if (foundBefore >= 0)
            dstInGroup = foundBefore;
    }
    group.insert(dstInGroup, moved);
    renumberGroup(group);

    QList<OrderItem> result;
    if (groupPinned) {
        result.append(group);
        result.append(other);
    } else {
        result.append(other);
        result.append(group);
    }
    return result;
}

}  // namespace gladmediagen::domain
