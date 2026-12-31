#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>

#include "TempDirGuard.h"
#include "presentation/UiController.h"
#include "presentation/WindowPlacement.h"

using namespace gladmediagen;

class TestVisualBase : public QObject {
    Q_OBJECT

private slots:
    void testWindowPlacementMultiMonitorAndDisconnectedScreen()
    {
        using WP = presentation::WindowPlacement;
        const QList<WP::Screen> dualScreens = {
            {QRect(0, 0, 1920, 1080), QRect(0, 24, 1920, 1056), true},
            {QRect(1920, 0, 1920, 1080), QRect(1920, 24, 1920, 1056), false},
        };
        const QMargins frame(0, 28, 0, 0);

        const QRect first = WP::firstStartOn(QSize(1200, 760), frame, dualScreens);
        QVERIFY(WP::reachableOn(first, frame, dualScreens));

        // Window saved on second monitor stays there when both monitors are present.
        const QRect onSecond(2100, 120, 1200, 760);
        QVERIFY(WP::reachableOn(onSecond, frame, dualScreens));
        QCOMPARE(WP::restoreOn(onSecond, frame, dualScreens).topLeft(), onSecond.topLeft());

        // When second monitor is disconnected, window must be pulled back onto primary screen.
        const QList<WP::Screen> primaryOnly = {dualScreens.first()};
        QVERIFY(!WP::reachableOn(onSecond, frame, primaryOnly));
        const QRect rescued = WP::restoreOn(onSecond, frame, primaryOnly);
        QVERIFY(WP::reachableOn(rescued, frame, primaryOnly));
        QVERIFY(primaryOnly.first().available.contains(rescued.center()));
    }

    void testUiControllerThemeAndLayoutPersistence()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString iniPath = tmp.filePath(QStringLiteral("ui.ini"));

        {
            presentation::UiController ui(iniPath);
            QCOMPARE(ui.leftPanelWidth(), 250);
            QCOMPARE(ui.rightPanelWidth(), 300);
            QVERIFY(ui.leftPanelVisible());
            QVERIFY(ui.rightPanelVisible());

            QSignalSpy darkSpy(&ui, &presentation::UiController::darkChanged);
            ui.setMode(presentation::UiController::Dark);
            QVERIFY(ui.dark());
            QVERIFY(darkSpy.count() >= 1);

            ui.setLeftPanelVisible(false);
            ui.setLeftPanelWidth(280);
            ui.setRightPanelWidth(340);
            ui.setComposerHeight(260);
            ui.saveWindowGeometry(100, 80, 1300, 820);
        }

        // Reload from same INI file.
        {
            presentation::UiController reloaded(iniPath);
            QCOMPARE(reloaded.mode(), presentation::UiController::Dark);
            QVERIFY(reloaded.dark());
            QVERIFY(!reloaded.leftPanelVisible());
            QCOMPARE(reloaded.leftPanelWidth(), 280);
            QCOMPARE(reloaded.rightPanelWidth(), 340);
            QCOMPARE(reloaded.composerHeight(), 260);
            QVERIFY(reloaded.hasSavedWindowGeometry());
            QCOMPARE(reloaded.windowWidth(), 1300);
            QCOMPARE(reloaded.windowHeight(), 820);

            reloaded.resetLayout();
            QVERIFY(reloaded.leftPanelVisible());
            QVERIFY(reloaded.rightPanelVisible());
            QCOMPARE(reloaded.leftPanelWidth(), 250);
            QCOMPARE(reloaded.rightPanelWidth(), 300);
            QCOMPARE(reloaded.composerHeight(), 200);
        }
    }

    void testNoHardcodedColorsOutsideThemeQml()
    {
        const QString qmlRoot = QString::fromUtf8(QML_SOURCE_DIR);
        const QStringList files = {
            QDir(qmlRoot).filePath(QStringLiteral("Main.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("MainWindow/Header.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("MainWindow/Footer.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("Common/RerunConfirmDialog.qml")),
        };
        static const QRegularExpression hexColorRe(QStringLiteral("#[0-9a-fA-F]{3,8}\\b"));
        for (const QString &path : files) {
            QFile f(path);
            QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(path));
            const QString text = QString::fromUtf8(f.readAll());
            QVERIFY2(!hexColorRe.match(text).hasMatch(),
                     qPrintable(QStringLiteral("Hardcoded hex color found in %1").arg(path)));
        }
    }

    void testMainWindowChromeAlignmentAndDialogOverlay()
    {
        const QString qmlRoot = QString::fromUtf8(QML_SOURCE_DIR);

        QFile mainFile(QDir(qmlRoot).filePath(QStringLiteral("Main.qml")));
        QVERIFY(mainFile.open(QIODevice::ReadOnly));
        const QString mainText = QString::fromUtf8(mainFile.readAll());
        QVERIFY(mainText.contains(QStringLiteral("parent: Overlay.overlay")));

        QFile headerFile(QDir(qmlRoot).filePath(QStringLiteral("MainWindow/Header.qml")));
        QVERIFY(headerFile.open(QIODevice::ReadOnly));
        const QString headerText = QString::fromUtf8(headerFile.readAll());
        QVERIFY(headerText.contains(QStringLiteral("leftPadding: Theme.spacingMedium")));
        QVERIFY(headerText.contains(QStringLiteral("rightPadding: Theme.spacingMedium")));
    }

    void testSmokeLaunchLightAndDarkThemes()
    {
        const QString appBin = QString::fromUtf8(APP_BINARY_PATH);
        for (const QString &theme : {QStringLiteral("light"), QStringLiteral("dark")}) {
            QProcess proc;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
            proc.setProcessEnvironment(env);
            proc.start(appBin, {QStringLiteral("--smoke-exit"), QStringLiteral("--theme"), theme});
            QVERIFY(proc.waitForStarted(5000));
            QVERIFY(proc.waitForFinished(10000));
            const QString stderrOut = QString::fromUtf8(proc.readAllStandardError());
            QCOMPARE(proc.exitCode(), 0);
            QVERIFY2(!stderrOut.contains(QStringLiteral("QQmlApplicationEngine failed")),
                     qPrintable(stderrOut));
            QVERIFY2(!stderrOut.contains(QStringLiteral("ReferenceError")),
                     qPrintable(stderrOut));
            QVERIFY2(!stderrOut.contains(QStringLiteral("TypeError")),
                     qPrintable(stderrOut));
        }
    }
};

QTEST_MAIN(TestVisualBase)
#include "test_visual_base.moc"
