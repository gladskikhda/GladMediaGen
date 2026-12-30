#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include "domain/CatalogTypes.h"
#include "domain/MediaTypes.h"

namespace gladmediagen::presentation {

class CatalogViewModel;

class InspectorViewModel final : public QObject {
    Q_OBJECT

    Q_PROPERTY(QVariantList availableProviders READ availableProviders NOTIFY inspectorChanged)
    Q_PROPERTY(QVariantList availableModels READ availableModels NOTIFY inspectorChanged)
    Q_PROPERTY(QVariantList availableModes READ availableModes NOTIFY inspectorChanged)
    Q_PROPERTY(QString selectedProviderId READ selectedProviderId NOTIFY inspectorChanged)
    Q_PROPERTY(QString selectedModelId READ selectedModelId NOTIFY inspectorChanged)
    Q_PROPERTY(QString selectedMode READ selectedMode NOTIFY inspectorChanged)
    Q_PROPERTY(bool hasSelectedProfile READ hasSelectedProfile NOTIFY inspectorChanged)
    Q_PROPERTY(bool isFramesMode READ isFramesMode NOTIFY inspectorChanged)
    Q_PROPERTY(QVariantList visibleFields READ visibleFields NOTIFY inspectorChanged)
    Q_PROPERTY(QVariantMap currentValues READ currentValues NOTIFY inspectorChanged)
    Q_PROPERTY(QVariantList inputWarnings READ inputWarnings NOTIFY inspectorChanged)
    Q_PROPERTY(bool hasBlockingIssues READ hasBlockingIssues NOTIFY inspectorChanged)
    Q_PROPERTY(QString blockingSummary READ blockingSummary NOTIFY inspectorChanged)

public:
    explicit InspectorViewModel(CatalogViewModel &catalogVm, QObject *parent = nullptr);

    QVariantList availableProviders() const { return availableProviders_; }
    QVariantList availableModels() const { return availableModels_; }
    QVariantList availableModes() const { return availableModes_; }
    QString selectedProviderId() const { return selectedProviderId_; }
    QString selectedModelId() const { return selectedModelId_; }
    QString selectedMode() const { return selectedMode_; }
    bool hasSelectedProfile() const { return hasSelectedProfile_; }
    bool isFramesMode() const { return isFramesMode_; }
    QVariantList visibleFields() const { return visibleFields_; }
    QVariantMap currentValues() const { return filteredValues_; }
    QVariantList inputWarnings() const { return inputWarnings_; }
    bool hasBlockingIssues() const { return hasBlockingIssues_; }
    QString blockingSummary() const { return blockingSummary_; }

    void setDraftAttachmentsForValidation(
        const QList<domain::Binding> &bindings,
        const QHash<domain::AssetId, domain::Asset> &assets);

    Q_INVOKABLE void selectProvider(const QString &providerId);
    Q_INVOKABLE void selectModel(const QString &modelId);
    Q_INVOKABLE void selectMode(const QString &modeId);
    Q_INVOKABLE void setFieldValue(const QString &key, const QVariant &value);
    Q_INVOKABLE void resetCurrentMode();
    Q_INVOKABLE void syncFromDraft(
        const QString &providerId,
        const QString &modelId,
        const QString &mode,
        const QVariantMap &values);
    Q_INVOKABLE QVariantMap filteredVisibleValues() const { return filteredValues_; }

signals:
    void inspectorChanged();
    void selectionEdited(
        const QString &providerId,
        const QString &modelId,
        const QString &mode,
        const QVariantMap &visibleValues);

private:
    void rebuild(bool emitEdited);
    void applyDefaultsForCurrentMode();
    const domain::ModelProfile *currentProfile(domain::ModelProfile *storage) const;

    CatalogViewModel &catalogVm_;
    QString selectedProviderId_;
    QString selectedModelId_;
    QString selectedMode_;
    QVariantMap rawValues_;

    QList<domain::Binding> draftBindings_;
    QHash<domain::AssetId, domain::Asset> draftAssets_;

    QVariantList availableProviders_;
    QVariantList availableModels_;
    QVariantList availableModes_;
    bool hasSelectedProfile_ = false;
    bool isFramesMode_ = false;
    QVariantList visibleFields_;
    QVariantMap filteredValues_;
    QVariantList inputWarnings_;
    bool hasBlockingIssues_ = false;
    QString blockingSummary_;
    bool syncingFromDraft_ = false;
};

}  // namespace gladmediagen::presentation
