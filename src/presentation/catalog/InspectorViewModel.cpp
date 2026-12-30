#include "presentation/catalog/InspectorViewModel.h"

#include <QHash>
#include <QSet>

#include "catalog/ModelCatalog.h"
#include "domain/ChatTypes.h"
#include "presentation/catalog/CatalogViewModel.h"

namespace gladmediagen::presentation {

namespace {

QString fieldTypeToString(domain::FieldType t)
{
    switch (t) {
    case domain::FieldType::Enum:
        return QStringLiteral("enum");
    case domain::FieldType::Int:
        return QStringLiteral("int");
    case domain::FieldType::Number:
        return QStringLiteral("number");
    case domain::FieldType::Bool:
        return QStringLiteral("bool");
    case domain::FieldType::String:
        return QStringLiteral("string");
    }
    return QStringLiteral("string");
}

}  // namespace

InspectorViewModel::InspectorViewModel(CatalogViewModel &catalogVm, QObject *parent)
    : QObject(parent)
    , catalogVm_(catalogVm)
{
    connect(&catalogVm_, &CatalogViewModel::catalogChanged, this, [this]() {
        rebuild(false);
    });
    rebuild(false);
}

const domain::ModelProfile *InspectorViewModel::currentProfile(domain::ModelProfile *storage) const
{
    if (selectedProviderId_.isEmpty() || selectedModelId_.isEmpty())
        return nullptr;
    const auto revs = catalogVm_.catalog().revisionsFor(selectedProviderId_, selectedModelId_);
    if (revs.isEmpty())
        return nullptr;
    const auto res = catalogVm_.catalog().resolve(selectedProviderId_, selectedModelId_, revs.last());
    if (!res.ok())
        return nullptr;
    *storage = res.value();
    return storage;
}

void InspectorViewModel::setDraftAttachmentsForValidation(
    const QList<domain::Binding> &bindings,
    const QHash<domain::AssetId, domain::Asset> &assets)
{
    draftBindings_ = bindings;
    draftAssets_ = assets;
    rebuild(false);
}

void InspectorViewModel::selectProvider(const QString &providerId)
{
    if (selectedProviderId_ == providerId)
        return;
    selectedProviderId_ = providerId;
    selectedModelId_.clear();
    selectedMode_.clear();
    rawValues_.clear();
    rebuild(true);
}

void InspectorViewModel::selectModel(const QString &modelId)
{
    if (selectedModelId_ == modelId)
        return;
    selectedModelId_ = modelId;
    selectedMode_.clear();
    rawValues_.clear();
    rebuild(true);
}

void InspectorViewModel::selectMode(const QString &modeId)
{
    if (selectedMode_ == modeId)
        return;
    selectedMode_ = modeId;
    applyDefaultsForCurrentMode();
    rebuild(true);
}

void InspectorViewModel::setFieldValue(const QString &key, const QVariant &value)
{
    if (key.isEmpty())
        return;
    if (rawValues_.value(key) == value)
        return;
    rawValues_.insert(key, value);
    rebuild(true);
}

void InspectorViewModel::resetCurrentMode()
{
    domain::ModelProfile storage;
    const auto *profile = currentProfile(&storage);
    if (!profile)
        return;
    for (const auto &m : profile->modes) {
        if (m.id != selectedMode_)
            continue;
        for (const auto &f : m.fields) {
            if (f.defaultValue.isValid())
                rawValues_.insert(f.key, f.defaultValue);
            else
                rawValues_.remove(f.key);
        }
        break;
    }
    rebuild(true);
}

void InspectorViewModel::syncFromDraft(
    const QString &providerId,
    const QString &modelId,
    const QString &mode,
    const QVariantMap &values)
{
    if (selectedProviderId_ == providerId
        && selectedModelId_ == modelId
        && selectedMode_ == mode
        && rawValues_ == values) {
        return;
    }
    syncingFromDraft_ = true;
    selectedProviderId_ = providerId;
    selectedModelId_ = modelId;
    selectedMode_ = mode;
    rawValues_ = values;
    rebuild(false);
    syncingFromDraft_ = false;
}

void InspectorViewModel::applyDefaultsForCurrentMode()
{
    domain::ModelProfile storage;
    const auto *profile = currentProfile(&storage);
    if (!profile)
        return;
    for (const auto &m : profile->modes) {
        if (m.id != selectedMode_)
            continue;
        for (const auto &f : m.fields) {
            if (!rawValues_.contains(f.key) && f.defaultValue.isValid())
                rawValues_.insert(f.key, f.defaultValue);
        }
        break;
    }
}

void InspectorViewModel::rebuild(bool emitEdited)
{
    const auto profiles = catalogVm_.catalog().listProfiles();

    // Build provider list from catalog profiles and configured providers.
    QSet<QString> seenProviders;
    availableProviders_.clear();
    for (const auto &p : profiles) {
        if (!p.enabled)
            continue;
        if (!seenProviders.contains(p.provider.id)) {
            seenProviders.insert(p.provider.id);
            availableProviders_.append(QVariantMap{
                {QStringLiteral("id"), p.provider.id},
                {QStringLiteral("label"), p.provider.id},
            });
        }
    }

    if (selectedProviderId_.isEmpty() && !availableProviders_.isEmpty())
        selectedProviderId_ = availableProviders_.first().toMap().value(QStringLiteral("id")).toString();

    // Models for selected provider.
    availableModels_.clear();
    for (const auto &p : profiles) {
        if (!p.enabled || p.provider.id != selectedProviderId_)
            continue;
        availableModels_.append(QVariantMap{
            {QStringLiteral("id"), p.modelId},
            {QStringLiteral("label"), p.modelId},
        });
    }

    bool modelValid = false;
    for (const auto &m : availableModels_) {
        if (m.toMap().value(QStringLiteral("id")).toString() == selectedModelId_) {
            modelValid = true;
            break;
        }
    }
    if (!modelValid)
        selectedModelId_ = availableModels_.isEmpty()
                               ? QString()
                               : availableModels_.first().toMap().value(QStringLiteral("id")).toString();

    availableModes_.clear();
    visibleFields_.clear();
    filteredValues_.clear();
    inputWarnings_.clear();
    hasSelectedProfile_ = false;
    isFramesMode_ = false;
    hasBlockingIssues_ = false;
    blockingSummary_.clear();

    domain::ModelProfile storage;
    const auto *profile = currentProfile(&storage);
    if (profile) {
        hasSelectedProfile_ = true;
        for (const auto &m : profile->modes) {
            availableModes_.append(QVariantMap{
                {QStringLiteral("id"), m.id},
                {QStringLiteral("label"), m.id},
            });
        }

        bool modeValid = false;
        for (const auto &m : profile->modes) {
            if (m.id == selectedMode_) {
                modeValid = true;
                break;
            }
        }
        if (!modeValid && !profile->modes.isEmpty())
            selectedMode_ = profile->modes.first().id;

        for (const auto &m : profile->modes) {
            if (m.id != selectedMode_)
                continue;
            for (const auto &inp : m.inputs) {
                if (inp.role == domain::InputRole::FirstFrame || inp.role == domain::InputRole::LastFrame) {
                    isFramesMode_ = true;
                    break;
                }
            }
            break;
        }

        applyDefaultsForCurrentMode();

        const auto visRes = catalog::ModelCatalog::computeVisibleFields(*profile, selectedMode_, rawValues_);
        QHash<QString, QString> fieldErrors;

        domain::Draft draftForValidation;
        draftForValidation.providerId = selectedProviderId_;
        draftForValidation.modelId = selectedModelId_;
        draftForValidation.mode = selectedMode_;
        draftForValidation.values = rawValues_;
        draftForValidation.bindings = draftBindings_;
        const auto issues = catalogVm_.catalog().validateWithAssets(draftForValidation, *profile, draftAssets_);
        for (const auto &issue : issues) {
            if (issue.blocking)
                hasBlockingIssues_ = true;

            QString displayMsg = issue.safeMessage;
            if (issue.code == QLatin1String("incompatible_input")) {
                displayMsg = tr("Вложение %1 не поддерживается в режиме «%2». Удалите его или переключите модель/режим.")
                                 .arg(issue.field, selectedMode_);
            } else if (issue.code == QLatin1String("missing_required_input")) {
                displayMsg = tr("Для режима «%1» прикрепите файл-референс.").arg(selectedMode_);
            } else if (issue.code == QLatin1String("too_many_inputs")) {
                displayMsg = tr("Для режима «%1» прикреплено слишком много файлов.").arg(selectedMode_);
            } else if (issue.code == QLatin1String("missing_asset")) {
                displayMsg = tr("Файл для %1 отсутствует на диске.").arg(issue.field);
            } else if (issue.code == QLatin1String("asset_too_large")) {
                displayMsg = tr("Файл %1 превышает допустимый размер.").arg(issue.field);
            }

            if (issue.blocking && blockingSummary_.isEmpty())
                blockingSummary_ = displayMsg;

            const bool isInputOrModeIssue =
                issue.field.startsWith(QLatin1String("inputs"))
                || issue.field == QLatin1String("mode")
                || issue.code == QLatin1String("incompatible_input")
                || issue.code == QLatin1String("missing_asset")
                || issue.code == QLatin1String("asset_too_large")
                || issue.code == QLatin1String("missing_required_input")
                || issue.code == QLatin1String("too_many_inputs");

            if (isInputOrModeIssue) {
                inputWarnings_.append(QVariantMap{
                    {QStringLiteral("code"), issue.code},
                    {QStringLiteral("message"), displayMsg},
                    {QStringLiteral("blocking"), issue.blocking},
                    {QStringLiteral("isRequirementHint"), issue.code == QLatin1String("missing_required_input")},
                });
            } else {
                fieldErrors.insert(issue.field, displayMsg);
            }
        }

        if (visRes.ok()) {
            for (const auto &f : visRes.value()) {
                const QVariant val = rawValues_.contains(f.key) ? rawValues_.value(f.key) : f.defaultValue;
                if (val.isValid() && !val.isNull())
                    filteredValues_.insert(f.key, val);

                QVariantMap fm;
                fm.insert(QStringLiteral("key"), f.key);
                fm.insert(QStringLiteral("label"), f.label.isEmpty() ? f.key : f.label);
                fm.insert(QStringLiteral("type"), fieldTypeToString(f.type));
                fm.insert(QStringLiteral("value"), val);
                fm.insert(QStringLiteral("defaultValue"), f.defaultValue);
                fm.insert(QStringLiteral("required"), f.required);
                fm.insert(QStringLiteral("options"), f.options);
                fm.insert(QStringLiteral("hasMin"), f.min.has_value());
                fm.insert(QStringLiteral("min"), f.min.value_or(0.0));
                fm.insert(QStringLiteral("hasMax"), f.max.has_value());
                fm.insert(QStringLiteral("max"), f.max.value_or(100.0));
                fm.insert(QStringLiteral("step"), f.step.value_or(1.0));
                fm.insert(QStringLiteral("error"), fieldErrors.value(f.key));
                visibleFields_.append(fm);
            }
        }
    }

    emit inspectorChanged();
    if (emitEdited && !syncingFromDraft_)
        emit selectionEdited(selectedProviderId_, selectedModelId_, selectedMode_, filteredValues_);
}

}  // namespace gladmediagen::presentation
