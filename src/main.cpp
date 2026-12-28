#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFont>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QTimer>

#include "app/AppContext.h"
#include "presentation/AppShellViewModel.h"
#include "presentation/UiController.h"
#include "presentation/WindowPlacement.h"

namespace {

void applyUiFont(QGuiApplication &app)
{
#ifdef Q_OS_MACOS
    const QStringList families = {QStringLiteral("SF Pro Text"), QStringLiteral("SF Pro Display")};
#elif defined(Q_OS_WIN)
    const QStringList families = {QStringLiteral("Segoe UI")};
#else
    const QStringList families = {QStringLiteral("Ubuntu"), QStringLiteral("Cantarell"), QStringLiteral("Roboto")};
#endif
    QFont uiFont;
    uiFont.setFamilies(families);
    app.setFont(uiFont);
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
    parser.addOption(smokeExitOption);
    parser.addOption(themeOption);
    parser.process(app);

    gladmediagen::app::AppContext context;
    gladmediagen::presentation::AppShellViewModel shellVm(context);
    gladmediagen::presentation::UiController uiController;
    gladmediagen::presentation::WindowPlacement windowPlacement;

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
