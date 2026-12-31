#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFont>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QStandardPaths>
#include <QTimer>

#include "app/AppContext.h"
#include "app/composition/OfflineStudioController.h"
#include "catalog/ModelCatalog.h"
#include "media/MediaStore.h"
#include "presentation/AppShellViewModel.h"
#include "presentation/UiController.h"
#include "presentation/WindowPlacement.h"
#include "presentation/catalog/CatalogViewModel.h"
#include "presentation/catalog/InspectorViewModel.h"
#include "presentation/composer/ComposerViewModel.h"
#include "presentation/history/HistoryViewModel.h"
#include "presentation/workspace/WorkspaceViewModel.h"
#include "storage/ChatStore.h"
#include "storage/WorkspaceStore.h"

namespace {

void applyUiFont(QGuiApplication &app)
{
#ifdef Q_OS_MACOS
    // Leave macOS default system font (.AppleSystemUIFont / San Francisco) untouched
    // to avoid QPA font alias scanning cost and missing "SF Pro Text" warnings.
    Q_UNUSED(app);
#elif defined(Q_OS_WIN)
    QFont uiFont;
    uiFont.setFamilies({QStringLiteral("Segoe UI")});
    app.setFont(uiFont);
#else
    QFont uiFont;
    uiFont.setFamilies({QStringLiteral("Ubuntu"), QStringLiteral("Cantarell"), QStringLiteral("Roboto")});
    app.setFont(uiFont);
#endif
}

}  // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("gladmediagen"));
    QCoreApplication::setApplicationName(QStringLiteral("GladMediaGen"));
    QQuickStyle::setStyle(QStringLiteral("Fusion"));
    applyUiFont(app);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("GladMediaGen"));
    parser.addHelpOption();
    const QCommandLineOption smokeExitOption(
        QStringLiteral("smoke-exit"),
        QStringLiteral("Load QML shell and exit immediately (offline smoke test)."));
    const QCommandLineOption themeOption(
        QStringLiteral("theme"),
        QStringLiteral("Override theme mode (system|light|dark)."),
        QStringLiteral("mode"));
    const QCommandLineOption dataDirOption(
        QStringLiteral("data-dir"),
        QStringLiteral("Override local app data directory (isolated workspace/settings)."),
        QStringLiteral("path"));
    const QCommandLineOption demoOption(
        QStringLiteral("demo"),
        QStringLiteral("Load offline demo profiles (demo/image, demo/video) using MockTransport (0 external calls)."));
    parser.addOption(smokeExitOption);
    parser.addOption(themeOption);
    parser.addOption(dataDirOption);
    parser.addOption(demoOption);
    parser.process(app);

    const QString dataDir = parser.isSet(dataDirOption)
                                ? QDir::cleanPath(parser.value(dataDirOption))
                                : QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString settingsPath = parser.isSet(dataDirOption)
                                     ? QDir(dataDir).filePath(QStringLiteral("ui.ini"))
                                     : QString();

    const QString cacheDir = parser.isSet(dataDirOption)
                                 ? QDir(dataDir).filePath(QStringLiteral("thumbs"))
                                 : QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
                                       .filePath(QStringLiteral("thumbs"));
    const QString configDir = parser.isSet(dataDirOption)
                                  ? QDir(dataDir).filePath(QStringLiteral("config"))
                                  : QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);

    gladmediagen::app::AppContext context;
    gladmediagen::storage::WorkspaceStore workspaceStore(dataDir, context.clock(), context.idGenerator());
    gladmediagen::storage::ChatStore chatStore(workspaceStore, context.clock());
    gladmediagen::media::MediaStore mediaStore(workspaceStore, context.idGenerator(), cacheDir);
    gladmediagen::catalog::ModelCatalog modelCatalog;
    gladmediagen::presentation::AppShellViewModel shellVm(context);
    gladmediagen::presentation::UiController uiController(settingsPath);
    gladmediagen::presentation::WorkspaceViewModel workspaceVm(workspaceStore, settingsPath);
    gladmediagen::presentation::CatalogViewModel catalogVm(modelCatalog, configDir);
    gladmediagen::presentation::InspectorViewModel inspectorVm(catalogVm);
    gladmediagen::presentation::ComposerViewModel composerVm(
        workspaceStore, chatStore, mediaStore, context.idGenerator());
    gladmediagen::presentation::HistoryViewModel historyVm(
        workspaceStore, chatStore, mediaStore);
    gladmediagen::app::composition::OfflineStudioController studioController(
        workspaceStore, chatStore, mediaStore, modelCatalog,
        context.clock(), context.idGenerator(),
        workspaceVm, composerVm, catalogVm, inspectorVm, historyVm,
        parser.isSet(demoOption));
    gladmediagen::presentation::WindowPlacement windowPlacement;

    studioController.recoverStartupJobs();
    if (parser.isSet(demoOption))
        studioController.loadDemoProfiles();

    composerVm.setModelAvailabilityChecker([&catalogVm](const QString &providerId, const QString &modelId) {
        return catalogVm.hasEnabledModel(providerId, modelId);
    });
    composerVm.setEnsureChatCallback([&workspaceVm](const QString &projectId) -> QString {
        if (!workspaceVm.createChat(projectId, QObject::tr("Новый чат")))
            return {};
        return workspaceVm.selectedChatId();
    });
    catalogVm.setProfileUsageChecker([&catalogVm, &composerVm](const QString &providerId, const QString &modelId) {
        return catalogVm.hasEnabledModel(providerId, modelId)
               && composerVm.selectedProviderId() == providerId
               && composerVm.selectedModelId() == modelId;
    });

    QObject::connect(
        &inspectorVm,
        &gladmediagen::presentation::InspectorViewModel::selectionEdited,
        &composerVm,
        &gladmediagen::presentation::ComposerViewModel::updateModelSelection);
    QObject::connect(
        &composerVm,
        &gladmediagen::presentation::ComposerViewModel::chatChanged,
        &inspectorVm,
        [&composerVm, &inspectorVm]() {
            inspectorVm.syncFromDraft(
                composerVm.selectedProviderId(),
                composerVm.selectedModelId(),
                composerVm.selectedMode(),
                composerVm.parameterValues());
        });
    QObject::connect(
        &composerVm,
        &gladmediagen::presentation::ComposerViewModel::selectionParamsChanged,
        &inspectorVm,
        [&composerVm, &inspectorVm]() {
            inspectorVm.syncFromDraft(
                composerVm.selectedProviderId(),
                composerVm.selectedModelId(),
                composerVm.selectedMode(),
                composerVm.parameterValues());
        });

    QObject::connect(
        &workspaceVm,
        &gladmediagen::presentation::WorkspaceViewModel::selectionChanged,
        &composerVm,
        [&workspaceVm, &composerVm, &historyVm]() {
            composerVm.setActiveContext(workspaceVm.selectedProjectId(), workspaceVm.selectedChatId());
            historyVm.setActiveChat(workspaceVm.selectedChatId());
        });
    composerVm.setActiveContext(workspaceVm.selectedProjectId(), workspaceVm.selectedChatId());
    historyVm.setActiveChat(workspaceVm.selectedChatId());

    QObject::connect(
        &historyVm,
        &gladmediagen::presentation::HistoryViewModel::rerunRequested,
        &composerVm,
        &gladmediagen::presentation::ComposerViewModel::prepareRerunFromEntry);

    QObject::connect(
        &app,
        &QCoreApplication::aboutToQuit,
        &composerVm,
        &gladmediagen::presentation::ComposerViewModel::flushDraft);

    if (parser.isSet(themeOption)) {
        const QString mode = parser.value(themeOption).toLower();
        if (mode == QLatin1String("light"))
            uiController.setMode(gladmediagen::presentation::UiController::Light);
        else if (mode == QLatin1String("dark"))
            uiController.setMode(gladmediagen::presentation::UiController::Dark);
        else if (mode == QLatin1String("system"))
            uiController.setMode(gladmediagen::presentation::UiController::System);
    }

    QQmlApplicationEngine engine;
    qmlRegisterSingletonInstance("GladMediaGen", 1, 0, "AppShell", &shellVm);
    qmlRegisterSingletonInstance("GladMediaGen", 1, 0, "UiController", &uiController);
    qmlRegisterSingletonInstance("GladMediaGen", 1, 0, "Workspace", &workspaceVm);
    qmlRegisterSingletonInstance("GladMediaGen", 1, 0, "Composer", &composerVm);
    qmlRegisterSingletonInstance("GladMediaGen", 1, 0, "History", &historyVm);
    qmlRegisterSingletonInstance("GladMediaGen", 1, 0, "Catalog", &catalogVm);
    qmlRegisterSingletonInstance("GladMediaGen", 1, 0, "Inspector", &inspectorVm);
    qmlRegisterSingletonInstance("GladMediaGen", 1, 0, "Studio", &studioController);
    qmlRegisterSingletonInstance("GladMediaGen", 1, 0, "WindowPlacement", &windowPlacement);

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(1); },
        Qt::QueuedConnection);

    engine.loadFromModule("GladMediaGen", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;

    if (parser.isSet(smokeExitOption))
        QTimer::singleShot(0, &app, &QCoreApplication::quit);

    return app.exec();
}
