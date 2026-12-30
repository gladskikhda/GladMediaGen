#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QUrl>
#include <QVariantList>

namespace gladmediagen::presentation {

class HistoryListModel final : public QAbstractListModel {
    Q_OBJECT

public:
    struct EntryItem {
        QString requestId;
        QString chatId;
        QString createdLocalText;
        QString prompt;
        QString providerId;
        QString modelId;
        QString modelShortName;
        QString mode;
        QString paramsSummary;
        QString aspectRatio;
        QString resolution;
        QString durationText;
        QVariantList attachments;
        QString state;
        QString stateLabel;
        QString safeError;
        bool isActive = false;
        bool isUnknown = false;
        bool isPartial = false;
        bool isPaused = false;
        QVariantList outputs;
    };

    enum Role : int {
        RequestIdRole = Qt::UserRole + 1,
        CreatedLocalRole,
        PromptRole,
        ProviderIdRole,
        ModelIdRole,
        ModelShortNameRole,
        ModeRole,
        ParamsSummaryRole,
        AspectRatioRole,
        ResolutionRole,
        DurationTextRole,
        AttachmentsRole,
        StateRole,
        StateLabelRole,
        SafeErrorRole,
        IsActiveRole,
        IsUnknownRole,
        IsPartialRole,
        IsPausedRole,
        OutputsRole,
    };
    Q_ENUM(Role)

    explicit HistoryListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void resetEntries(QList<EntryItem> chronological);
    void prependOlderEntries(QList<EntryItem> chronologicalOlder);
    // Returns true if item was newly appended; false if updated in place.
    bool upsertEntry(const EntryItem &item);
    bool removeEntry(const QString &requestId);
    bool updateOutputThumbnail(const QString &requestId, const QString &outputId, const QUrl &thumbUrl);
    int indexOfRequest(const QString &requestId) const;
    const QList<EntryItem> &items() const { return items_; }

private:
    QList<EntryItem> items_;
};

}  // namespace gladmediagen::presentation
