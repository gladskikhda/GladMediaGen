#include "app/composition/OfflineStudioController.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QVariantMap>

#include "catalog/ModelCatalog.h"
#include "domain/DomainRules.h"
#include "media/MediaStore.h"
#include "presentation/catalog/CatalogViewModel.h"
#include "presentation/catalog/InspectorViewModel.h"
#include "presentation/composer/ComposerViewModel.h"
#include "presentation/history/HistoryViewModel.h"
#include "presentation/workspace/WorkspaceViewModel.h"
#include "storage/ChatStore.h"
#include "storage/WorkspaceStore.h"

namespace gladmediagen::app::composition {

namespace {

constexpr const char *kDemoImageProfileJson = R"JSON({
  "schemaVersion": 1,
  "revision": 1,
  "enabled": true,
  "provider": {
    "id": "demo",
    "origin": "https://demo.invalid",
    "auth": "none",
    "timeoutSec": 30
  },
  "model": {
    "id": "demo/image",
    "kind": "image",
    "modes": [
      {
        "id": "text",
        "fields": [
          { "key": "ratio", "label": "Соотношение сторон", "type": "enum", "options": ["1:1", "16:9"], "default": "16:9", "required": true },
          { "key": "format", "label": "Формат файла", "type": "enum", "options": ["png", "jpeg"], "default": "png", "required": true }
        ],
        "inputs": []
      }
    ]
  },
  "protocol": {
    "type": "sync",
    "submit": "/demo/image",
    "body": { "model": "$model", "prompt": "$prompt", "ratio": "$fields.ratio", "format": "$fields.format" },
    "result": "base64",
    "resultPath": "data[].b64_json"
  }
})JSON";

constexpr const char *kDemoVideoProfileJson = R"JSON({
  "schemaVersion": 1,
  "revision": 1,
  "enabled": true,
  "provider": {
    "id": "demo",
    "origin": "https://demo.invalid",
    "auth": "none",
    "timeoutSec": 30
  },
  "model": {
    "id": "demo/video",
    "kind": "video",
    "modes": [
      {
        "id": "reference",
        "fields": [
          { "key": "ratio", "label": "Соотношение сторон", "type": "enum", "options": ["1:1", "16:9"], "default": "16:9", "required": true },
          { "key": "duration", "label": "Длительность (с)", "type": "int", "min": 2, "max": 8, "step": 2, "default": 4, "required": true },
          { "key": "audio", "label": "Нативное аудио", "type": "bool", "default": false, "required": false }
        ],
        "inputs": [
          { "kind": "image", "role": "reference", "min": 1, "max": 2, "maxBytes": 5000000 }
        ]
      }
    ]
  },
  "protocol": {
    "type": "async",
    "submit": "/demo/video",
    "body": { "model": "$model", "prompt": "$prompt", "ratio": "$fields.ratio", "seconds": "$fields.duration", "sound": "$fields.audio", "references": "$references" },
    "codec": "typedDataUri",
    "poll": "/demo/jobs/{id}",
    "download": "/demo/jobs/{id}/file",
    "idPath": "id",
    "statusPath": "status",
    "states": { "pending": ["waiting", "running"], "ready": ["done"], "failed": ["error"] },
    "result": "binary"
  }
})JSON";

bool isTrackedState(domain::JobState state)
{
    return state == domain::JobState::Queued
           || state == domain::JobState::Submitting
           || state == domain::JobState::Polling
           || state == domain::JobState::Downloading
           || state == domain::JobState::Saving;
}

domain::AuthKind authKindFromString(const QString &s)
{
    if (s == QLatin1String("bearer"))
        return domain::AuthKind::Bearer;
    if (s == QLatin1String("apiKeyHeader"))
        return domain::AuthKind::ApiKeyHeader;
    return domain::AuthKind::None;
}

bool isDemoOrigin(const QString &origin)
{
    const QString normalized = providers::http::HttpTransport::normalizeOrigin(QUrl(origin));
    return normalized == QLatin1String("https://demo.invalid");
}

class RoutingTransport final : public domain::ITransportPort {
public:
    RoutingTransport(
        bool demoMode,
        providers::mock::MockTransport &mockTransport,
        providers::http::HttpTransport &httpTransport,
        int &externalCallCount)
        : demoMode_(demoMode)
        , mockTransport_(mockTransport)
        , httpTransport_(httpTransport)
        , externalCallCount_(externalCallCount)
    {
    }

    domain::Result<domain::TransportReply> execute(
        const domain::RequestPlan &plan,
        const QString &credentialRef) override
    {
        if (demoMode_ || isDemoOrigin(plan.origin))
            return mockTransport_.execute(plan, credentialRef);
        ++externalCallCount_;
        return httpTransport_.execute(plan, credentialRef);
    }

    void abortLocal(const domain::OperationId &operationId) override
    {
        mockTransport_.abortLocal(operationId);
        httpTransport_.abortLocal(operationId);
    }

private:
    bool demoMode_;
    providers::mock::MockTransport &mockTransport_;
    providers::http::HttpTransport &httpTransport_;
    int &externalCallCount_;
};

}  // namespace

OfflineStudioController::OfflineStudioController(
    storage::WorkspaceStore &workspace,
    storage::ChatStore &chatStore,
    media::MediaStore &mediaStore,
    catalog::ModelCatalog &catalog,
    domain::IClock &clock,
    domain::IIdGenerator &ids,
    presentation::WorkspaceViewModel &workspaceVm,
    presentation::ComposerViewModel &composerVm,
    presentation::CatalogViewModel &catalogVm,
    presentation::InspectorViewModel &inspectorVm,
    presentation::HistoryViewModel &historyVm,
    bool demoMode,
    QObject *parent)
    : QObject(parent)
    , workspace_(workspace)
    , chatStore_(chatStore)
    , catalog_(catalog)
    , clock_(clock)
    , workspaceVm_(workspaceVm)
    , composerVm_(composerVm)
    , catalogVm_(catalogVm)
    , inspectorVm_(inspectorVm)
    , historyVm_(historyVm)
    , demoMode_(demoMode)
    , adapter_([&mediaStore](const domain::Asset &asset) {
        return mediaStore.readAssetBytes(asset);
    })
    , httpTransport_(providers::http::HttpTransportOptions{})
    , routingTransport_(std::make_unique<RoutingTransport>(
          demoMode_, mockTransport_, httpTransport_, externalNetworkCallCount_))
    , engine_(workspace, chatStore, catalog, mediaStore, adapter_, *routingTransport_, clock, ids, &diagnosticLog_)
{
    httpTransport_.setAuthResolver([this](const QString &credentialRef)
                                       -> std::optional<providers::http::ProviderAuthBinding> {
        for (const auto &rec : catalogVm_.providerRecords()) {
            const QString recCredRef = rec.credentialRef.isEmpty()
                                           ? QStringLiteral("provider:%1").arg(rec.id)
                                           : rec.credentialRef;
            if (recCredRef != credentialRef)
                continue;
            if (!rec.enabled || rec.origin.isEmpty() || rec.trustedOrigin != rec.origin)
                return std::nullopt;
            providers::http::ProviderAuthBinding binding;
            binding.origin = rec.origin;
            binding.auth = authKindFromString(rec.auth);
            binding.headerName = rec.headerName;
            return binding;
        }
        return std::nullopt;
    });

    stepTimer_.setInterval(150);
    connect(&stepTimer_, &QTimer::timeout, this, &OfflineStudioController::stepOnce);

    engine_.setEventCallback([this](const app::jobs::JobEvent &event) {
        onJobEvent(event);
    });

    connect(
        &composerVm_,
        &presentation::ComposerViewModel::submitRequested,
        this,
        &OfflineStudioController::enqueueFromComposer);

    connect(
        &historyVm_,
        &presentation::HistoryViewModel::stopTrackingRequested,
        this,
        &OfflineStudioController::stopJob);

    connect(
        &historyVm_,
        &presentation::HistoryViewModel::resumeJobRequested,
        this,
        &OfflineStudioController::resumeJob);

    connect(
        &historyVm_,
        &presentation::HistoryViewModel::retryDownloadRequested,
        this,
        &OfflineStudioController::retryDownload);

    connect(&composerVm_, &presentation::ComposerViewModel::chatChanged, this, [this]() {
        clearError();
        syncInspectorAndComposer();
    });
    connect(&composerVm_, &presentation::ComposerViewModel::attachmentsChanged, this, [this]() {
        clearError();
        syncInspectorAndComposer();
    });
    connect(&composerVm_, &presentation::ComposerViewModel::promptChanged, this, [this]() {
        clearError();
    });
    connect(&catalogVm_, &presentation::CatalogViewModel::catalogChanged, this, [this]() {
        syncInspectorAndComposer();
    });
    connect(
        &inspectorVm_,
        &presentation::InspectorViewModel::selectionEdited,
        this,
        [this](const QString &, const QString &, const QString &, const QVariantMap &) {
            clearError();
            composerVm_.syncFramesMode(inspectorVm_.isFramesMode());
        });
    connect(
        &inspectorVm_,
        &presentation::InspectorViewModel::inspectorChanged,
        this,
        [this]() {
            if (!syncingSelection_)
                composerVm_.syncFramesMode(inspectorVm_.isFramesMode());
        });
}

QString OfflineStudioController::demoBadgeText() const
{
    return tr("ДЕМО · офлайн (без сети)");
}

void OfflineStudioController::setStatus(const QString &msg)
{
    if (lastStatusMessage_ == msg)
        return;
    lastStatusMessage_ = msg;
    emit statusChanged();
}

void OfflineStudioController::setError(const QString &msg)
{
    lastError_ = msg;
    lastStatusMessage_ = msg;
    emit statusChanged();
}

void OfflineStudioController::clearError()
{
    if (lastError_.isEmpty())
        return;
    lastError_.clear();
    emit statusChanged();
}

void OfflineStudioController::syncInspectorAndComposer()
{
    if (syncingSelection_)
        return;
    syncingSelection_ = true;

    const domain::Draft draft = composerVm_.currentDraft();
    inspectorVm_.setDraftAttachmentsForValidation(draft.bindings, composerVm_.currentAssetsById());
    composerVm_.syncFramesMode(inspectorVm_.isFramesMode());

    const bool selectionMissingOrDisabled =
        composerVm_.selectedProviderId().isEmpty()
        || composerVm_.selectedModelId().isEmpty()
        || !catalogVm_.hasEnabledModel(composerVm_.selectedProviderId(), composerVm_.selectedModelId());

    if (composerVm_.canEdit() && selectionMissingOrDisabled) {
        if (inspectorVm_.hasSelectedProfile()) {
            composerVm_.updateModelSelection(
                inspectorVm_.selectedProviderId(),
                inspectorVm_.selectedModelId(),
                inspectorVm_.selectedMode(),
                inspectorVm_.filteredVisibleValues());
        } else if (!composerVm_.selectedProviderId().isEmpty()
                   || !composerVm_.selectedModelId().isEmpty()) {
            composerVm_.updateModelSelection({}, {}, {}, {});
        }
    }

    syncingSelection_ = false;
}

void OfflineStudioController::onJobEvent(const app::jobs::JobEvent &event)
{
    if (isTrackedState(event.job.state))
        trackedJobs_.insert(event.requestId);
    else
        trackedJobs_.remove(event.requestId);

    // Strictly isolate job events from unrelated chats.
    if (app::jobs::GenerationEngine::appliesToActiveChat(event, historyVm_.activeChatId()))
        historyVm_.refreshEntry(event.requestId);

    emit jobsChanged();
}

bool OfflineStudioController::loadDemoProfiles()
{
    const auto provRes = catalogVm_.saveProvider({
        {QStringLiteral("id"), QStringLiteral("demo")},
        {QStringLiteral("origin"), QStringLiteral("https://demo.invalid")},
        {QStringLiteral("auth"), QStringLiteral("none")},
        {QStringLiteral("timeoutSec"), 30},
        {QStringLiteral("enabled"), true},
    });
    if (!provRes.value(QStringLiteral("ok")).toBool()) {
        setStatus(provRes.value(QStringLiteral("error")).toString());
        return false;
    }
    catalogVm_.confirmOriginTrust(QStringLiteral("demo"));

    const auto imgRes = catalogVm_.saveProfileJson(QString::fromUtf8(kDemoImageProfileJson), false);
    const auto vidRes = catalogVm_.saveProfileJson(QString::fromUtf8(kDemoVideoProfileJson), false);
    if (!imgRes.value(QStringLiteral("ok")).toBool() || !vidRes.value(QStringLiteral("ok")).toBool()) {
        setStatus(tr("Не удалось загрузить демонстрационные профили."));
        return false;
    }

    catalogVm_.setProfileEnabled(QStringLiteral("demo"), QStringLiteral("demo/image"), true);
    catalogVm_.setProfileEnabled(QStringLiteral("demo"), QStringLiteral("demo/video"), true);
    syncInspectorAndComposer();
    setStatus(tr("Загружены офлайн демо-профили (demo/image, demo/video). Сеть не используется."));
    return true;
}

QString OfflineStudioController::enqueueFromComposer(const QString &chatId, qint64 draftRevision)
{
    clearError();
    if (chatId.isEmpty()) {
        setError(tr("Выберите или создайте чат."));
        composerVm_.resetSubmittedRevision();
        return {};
    }

    // Ensure default inspector selection is written into draft before enqueueing.
    if (composerVm_.activeChatId() == chatId
        && (composerVm_.selectedProviderId().isEmpty() || composerVm_.selectedModelId().isEmpty())
        && inspectorVm_.hasSelectedProfile()) {
        composerVm_.updateModelSelection(
            inspectorVm_.selectedProviderId(),
            inspectorVm_.selectedModelId(),
            inspectorVm_.selectedMode(),
            inspectorVm_.filteredVisibleValues());
        if (composerVm_.flushDraft())
            draftRevision = composerVm_.draftRevision();
    }

    // Check origin trust before enqueueing non-demo cloud requests.
    if (!demoMode_) {
        QString providerId;
        if (composerVm_.activeChatId() == chatId) {
            providerId = composerVm_.selectedProviderId();
        } else {
            const auto draftRes = chatStore_.loadDraft(chatId);
            if (draftRes.ok())
                providerId = draftRes.value().providerId;
        }
        if (!providerId.isEmpty()
            && providerId != QLatin1String("demo")
            && !catalogVm_.isProviderTrusted(providerId)) {
            setError(tr("Домен провайдера не подтверждён. Откройте «Настройки → Провайдеры» и подтвердите доверие к origin перед отправкой."));
            composerVm_.resetSubmittedRevision();
            return {};
        }
    }

    const auto enqRes = engine_.enqueue(chatId, draftRevision);
    if (!enqRes.ok()) {
        QString msg = enqRes.error().safeMessage;
        if (msg.contains(QLatin1String("not allowed in mode"), Qt::CaseInsensitive)) {
            msg = tr("Прикреплённое вложение не поддерживается в выбранном режиме. Удалите его или переключите модель (например demo/video → reference).");
        } else if (msg.contains(QLatin1String("requires at least"), Qt::CaseInsensitive)) {
            msg = tr("Для выбранного режима необходимо прикрепить файл.");
        } else if (msg.contains(QLatin1String("Model profile not found"), Qt::CaseInsensitive)) {
            msg = tr("Не выбрана доступная модель. Выберите провайдера и модель в правой панели.");
        }
        setError(msg);
        composerVm_.resetSubmittedRevision();
        return {};
    }

    const QString jobId = enqRes.value();
    trackedJobs_.insert(jobId);
    if (composerVm_.activeChatId() == chatId)
        composerVm_.reloadFromDisk();
    if (historyVm_.activeChatId() == chatId)
        historyVm_.refreshLatest();
    workspaceVm_.reload();
    if (!stepTimer_.isActive())
        stepTimer_.start();
    emit jobsChanged();
    setStatus(demoMode_
                  ? tr("Демо-задача добавлена в локальную очередь (без сети).")
                  : tr("Задача добавлена в очередь."));
    return jobId;
}

QString OfflineStudioController::findProviderIdForJob(const QString &jobId) const
{
    for (const auto &proj : workspace_.listProjects()) {
        for (const auto &chat : workspace_.listChats(proj.id)) {
            const auto pageRes = chatStore_.page(chat.id, std::nullopt, 0);
            if (!pageRes.ok())
                continue;
            for (const auto &entry : pageRes.value()) {
                if (entry.request.requestId == jobId)
                    return entry.request.providerId;
            }
        }
    }
    return {};
}

QString OfflineStudioController::credentialRefForProvider(const QString &providerId) const
{
    if (providerId.isEmpty() || providerId == QLatin1String("demo"))
        return {};
    for (const auto &rec : catalogVm_.providerRecords()) {
        if (rec.id != providerId)
            continue;
        if (authKindFromString(rec.auth) == domain::AuthKind::None)
            return {};
        return rec.credentialRef.isEmpty()
                   ? QStringLiteral("provider:%1").arg(rec.id)
                   : rec.credentialRef;
    }
    return QStringLiteral("provider:%1").arg(providerId);
}

void OfflineStudioController::stepOnce()
{
    if (stepping_)
        return;
    struct SteppingGuard {
        bool &flag;
        ~SteppingGuard() { flag = false; }
    } guard{stepping_};
    stepping_ = true;

    const QStringList jobs = trackedJobs_.values();
    if (jobs.isEmpty()) {
        stepTimer_.stop();
        return;
    }

    bool anyActiveChanged = false;
    for (const QString &jobId : jobs) {
        const auto curRes = engine_.currentJob(jobId);
        if (!curRes.ok()) {
            trackedJobs_.remove(jobId);
            anyActiveChanged = true;
            continue;
        }

        const domain::JobState state = curRes.value().state;
        const QString providerId = findProviderIdForJob(jobId);
        const QString credRef = (demoMode_ || providerId == QLatin1String("demo"))
                                    ? QString()
                                    : credentialRefForProvider(providerId);

        if (state == domain::JobState::Queued) {
            const auto res = engine_.submitJob(jobId, credRef);
            if (!res.ok() || !isTrackedState(res.value().state)) {
                trackedJobs_.remove(jobId);
                anyActiveChanged = true;
            }
        } else if (state == domain::JobState::Polling) {
            if (!demoMode_
                && providerId != QLatin1String("demo")
                && curRes.value().nextPollUtc.has_value()
                && clock_.nowUtc() < *curRes.value().nextPollUtc) {
                continue;
            }
            const auto res = engine_.pollOnce(jobId, credRef);
            if (!res.ok()) {
                trackedJobs_.remove(jobId);
                anyActiveChanged = true;
            } else if (res.value().state == domain::JobState::Downloading) {
                const auto dlRes = engine_.downloadOutputs(jobId, credRef);
                if (!dlRes.ok() || !isTrackedState(dlRes.value().state)) {
                    trackedJobs_.remove(jobId);
                    anyActiveChanged = true;
                }
            } else if (!isTrackedState(res.value().state)) {
                trackedJobs_.remove(jobId);
                anyActiveChanged = true;
            }
        } else if (state == domain::JobState::Downloading) {
            const auto dlRes = engine_.downloadOutputs(jobId, credRef);
            if (!dlRes.ok() || !isTrackedState(dlRes.value().state)) {
                trackedJobs_.remove(jobId);
                anyActiveChanged = true;
            }
        } else if (!isTrackedState(state)) {
            trackedJobs_.remove(jobId);
            anyActiveChanged = true;
        }
    }

    if (trackedJobs_.isEmpty())
        stepTimer_.stop();
    if (anyActiveChanged)
        workspaceVm_.reload();
    emit jobsChanged();
}

void OfflineStudioController::runUntilIdleForTests(int maxSteps)
{
    for (int i = 0; i < maxSteps && !trackedJobs_.isEmpty(); ++i)
        stepOnce();
}

bool OfflineStudioController::stopJob(const QString &jobId)
{
    const auto status = engine_.stopTracking(jobId);
    trackedJobs_.remove(jobId);
    if (trackedJobs_.isEmpty())
        stepTimer_.stop();
    historyVm_.refreshEntry(jobId);
    workspaceVm_.reload();
    emit jobsChanged();
    if (!status.ok()) {
        setStatus(status.error().safeMessage);
        return false;
    }
    setStatus(tr("Наблюдение за задачей остановлено."));
    return true;
}

bool OfflineStudioController::resumeJob(const QString &jobId)
{
    const auto status = engine_.resume(jobId);
    if (!status.ok()) {
        setStatus(status.error().safeMessage);
        return false;
    }
    trackedJobs_.insert(jobId);
    if (!stepTimer_.isActive())
        stepTimer_.start();
    historyVm_.refreshEntry(jobId);
    workspaceVm_.reload();
    emit jobsChanged();
    setStatus(tr("Проверка статуса возобновлена (только GET, без повторного POST)."));
    return true;
}

bool OfflineStudioController::retryDownload(const QString &jobId, const QString &outputId)
{
    const auto status = engine_.retryDownload(jobId, outputId);
    historyVm_.refreshEntry(jobId);
    emit jobsChanged();
    if (!status.ok()) {
        setStatus(status.error().safeMessage);
        return false;
    }
    return true;
}

int OfflineStudioController::recoverStartupJobs()
{
    recoverableJobs_.clear();
    int total = 0;
    for (const auto &proj : workspace_.listProjects()) {
        for (const auto &chat : workspace_.listChats(proj.id)) {
            const QList<domain::Job> recovered = engine_.recoverOnStartup(chat.id);
            for (const auto &job : recovered) {
                ++total;
                recoverableJobs_.append(QVariantMap{
                    {QStringLiteral("chatId"), chat.id},
                    {QStringLiteral("requestId"), job.requestId},
                    {QStringLiteral("state"), domain::jobStateToString(job.state)},
                });
            }
        }
    }
    if (total > 0) {
        setStatus(tr("Найдено прерванных задач после перезапуска: %1. Автоповтор POST отключён.").arg(total));
    }
    emit jobsChanged();
    return total;
}

}  // namespace gladmediagen::app::composition
