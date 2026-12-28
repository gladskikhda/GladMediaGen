#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QTimer>

#include "app/AppContext.h"
#include "presentation/AppShellViewModel.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("gladmediagen"));
    QCoreApplication::setApplicationName(QStringLiteral("GladMediaGen"));
    QQuickStyle::setStyle(QStringLiteral("Fusion"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("GladMediaGen"));
    parser.addHelpOption();
    const QCommandLineOption smokeExitOption(
        QStringLiteral("smoke-exit"),
        QStringLiteral("Load QML shell and exit immediately (offline smoke test)."));
    parser.addOption(smokeExitOption);
    parser.process(app);

    gladmediagen::app::AppContext context;
    gladmediagen::presentation::AppShellViewModel shellVm(context);

    QQmlApplicationEngine engine;
    qmlRegisterSingletonInstance("GladMediaGen", 1, 0, "AppShell", &shellVm);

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
