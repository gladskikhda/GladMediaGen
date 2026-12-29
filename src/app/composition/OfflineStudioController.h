#pragma once

#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <memory>

#include "app/jobs/DiagnosticLog.h"
#include "app/jobs/GenerationEngine.h"
#include "catalog/DeclarativeAdapter.h"
#include "providers/http/HttpTransport.h"
#include "providers/mock/MockTransport.h"

namespace gladmediagen::storage {
class WorkspaceStore;
class ChatStore;
}

namespace gladmediagen::media {
class MediaStore;
}

namespace gladmediagen::catalog {
class ModelCatalog;
}

namespace gladmediagen::presentation {
class WorkspaceViewModel;
class ComposerViewModel;
class CatalogViewModel;
class InspectorViewModel;
class HistoryViewModel;
}

namespace gladmediagen::app::composition {

// Complete offline desktop studio composition root using MockTransport
// (0 external network calls). Demo results are explicitly labeled as such.
class OfflineStudioController final : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool demoMode READ demoMode CONSTANT)
    Q_PROPERTY(QString demoBadgeText READ demoBadgeText CONSTANT)
    Q_PROPERTY(int activeJobCount READ activeJobCount NOTIFY jobsChanged)
    Q_PROPERTY(bool hasActiveJobs READ hasActiveJobs NOTIFY jobsChanged)
    Q_PROPERTY(int externalNetworkCallCount READ externalNetworkCallCount NOTIFY jobsChanged)
    Q_PROPERTY(int mockPostCount READ mockPostCount NOTIFY jobsChanged)
    Q_PROPERTY(int mockGetCount READ mockGetCount NOTIFY jobsChanged)
    Q_PROPERTY(QString lastStatusMessage READ lastStatusMessage NOTIFY statusChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY statusChanged)
    Q_PROPERTY(QVariantList recoverableJobs READ recoverableJobs NOTIFY jobsChanged)

public:
    OfflineStudioController(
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
        bool demoMode = true,
        QObject *parent = nullptr);

    bool demoMode() const { return demoMode_; }
    QString demoBadgeText() const;
    int activeJobCount() const { return trackedJobs_.size(); }
    bool hasActiveJobs() const { return !trackedJobs_.isEmpty(); }
    int externalNetworkCallCount() const { return externalNetworkCallCount_; }
    int mockPostCount() const { return mockTransport_.postCallCount(); }
    int mockGetCount() const { return mockTransport_.getCallCount(); }
    QString lastStatusMessage() const { return lastStatusMessage_; }
    QString lastError() const { return lastError_; }
    QVariantList recoverableJobs() const { return recoverableJobs_; }

    Q_INVOKABLE void clearError();

    Q_INVOKABLE bool loadDemoProfiles();
    Q_INVOKABLE QString enqueueFromComposer(const QString &chatId, qint64 draftRevision);
    Q_INVOKABLE void stepOnce();
    Q_INVOKABLE bool stopJob(const QString &jobId);
    Q_INVOKABLE bool resumeJob(const QString &jobId);
    Q_INVOKABLE bool retryDownload(const QString &jobId, const QString &outputId);
    Q_INVOKABLE int recoverStartupJobs();

    void runUntilIdleForTests(int maxSteps = 50);

    const app::jobs::DiagnosticLog &diagnosticLog() const { return diagnosticLog_; }
    app::jobs::GenerationEngine &engine() { return engine_; }
    providers::mock::MockTransport &mockTransport() { return mockTransport_; }
    providers::http::HttpTransport &httpTransport() { return httpTransport_; }

signals:
    void jobsChanged();
    void statusChanged();

private:
    void setStatus(const QString &msg);
    void setError(const QString &msg);
    void syncInspectorAndComposer();
    void onJobEvent(const app::jobs::JobEvent &event);
    QString findProviderIdForJob(const QString &jobId) const;
    QString credentialRefForProvider(const QString &providerId) const;

    storage::WorkspaceStore &workspace_;
    storage::ChatStore &chatStore_;
    catalog::ModelCatalog &catalog_;
    domain::IClock &clock_;
    presentation::WorkspaceViewModel &workspaceVm_;
    presentation::ComposerViewModel &composerVm_;
    presentation::CatalogViewModel &catalogVm_;
    presentation::InspectorViewModel &inspectorVm_;
    presentation::HistoryViewModel &historyVm_;
    bool demoMode_ = true;
    int externalNetworkCallCount_ = 0;

    app::jobs::DiagnosticLog diagnosticLog_;
    catalog::DeclarativeAdapter adapter_;
    providers::mock::MockTransport mockTransport_;
    providers::http::HttpTransport httpTransport_;
    std::unique_ptr<domain::ITransportPort> routingTransport_;
    app::jobs::GenerationEngine engine_;
    QTimer stepTimer_;

    QSet<QString> trackedJobs_;
    QVariantList recoverableJobs_;
    QString lastStatusMessage_;
    QString lastError_;
    bool syncingSelection_ = false;
    bool stepping_ = false;
};

}  // namespace gladmediagen::app::composition
