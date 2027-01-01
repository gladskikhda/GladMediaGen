#include <QDir>
#include <QFile>
#include <QHash>
#include <QProcess>
#include <QRegularExpression>
#include <QTest>

#include "TempDirGuard.h"
#include "catalog/ModelCatalog.h"
#include "config/SecretStore.h"
#include "presentation/catalog/CatalogViewModel.h"
#include "presentation/catalog/InspectorViewModel.h"

using namespace gladmediagen;

namespace {

class FakeSecretBackend final : public config::SecretStore::IBackend {
public:
    QHash<QString, QString> items;
    bool isAvailable() override { return true; }
    QString backendName() override { return QStringLiteral("FakeKeychain"); }
    config::SecretStore::Status exists(const QString &id) override
    {
        return items.contains(id) ? config::SecretStore::Status::Ok : config::SecretStore::Status::NotFound;
    }
    config::SecretStore::Status read(const QString &id, QString *value) override
    {
        if (!items.contains(id))
            return config::SecretStore::Status::NotFound;
        if (value)
            *value = items.value(id);
        return config::SecretStore::Status::Ok;
    }
    config::SecretStore::Status write(const QString &id, const QString &value) override
    {
        items.insert(id, value);
        return config::SecretStore::Status::Ok;
    }
    config::SecretStore::Status remove(const QString &id) override
    {
        items.remove(id);
        return config::SecretStore::Status::Ok;
    }
};

QString readExample(const QString &name)
{
    QFile f(QDir(QString::fromUtf8(EXAMPLES_DIR)).filePath(name));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.readAll());
}

}  // namespace

class TestSettingsInspector : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        backend_.items.clear();
        config::SecretStore::setBackendOverrideForTests(&backend_);
    }

    void cleanup()
    {
        config::SecretStore::setBackendOverrideForTests(nullptr);
    }

    void testDemoProfilesLiveInspectorAndSecretIsolation()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString cfgDir = tmp.filePath(QStringLiteral("config"));

        catalog::ModelCatalog catalog;
        presentation::CatalogViewModel catVm(catalog, cfgDir);
        presentation::InspectorViewModel inspVm(catVm);

        const QString secretValue = QStringLiteral("sk-SUPER-SECRET-NEVER-DISK");
        const auto provRes = catVm.saveProvider({
            {QStringLiteral("id"), QStringLiteral("demo")},
            {QStringLiteral("origin"), QStringLiteral("https://demo.invalid")},
            {QStringLiteral("auth"), QStringLiteral("bearer")},
            {QStringLiteral("timeoutSec"), 30},
            {QStringLiteral("enabled"), true},
            {QStringLiteral("apiKey"), secretValue},
        });
        QVERIFY(provRes.value(QStringLiteral("ok")).toBool());
        QVERIFY(!catVm.isProviderTrusted(QStringLiteral("demo")));
        QVERIFY(catVm.confirmOriginTrust(QStringLiteral("demo")));
        QVERIFY(catVm.isProviderTrusted(QStringLiteral("demo")));

        // Add both demo profiles from scratch via JSON save.
        QVERIFY(catVm.saveProfileJson(readExample(QStringLiteral("image.json"))).value(QStringLiteral("ok")).toBool());
        QVERIFY(catVm.saveProfileJson(readExample(QStringLiteral("video.json"))).value(QStringLiteral("ok")).toBool());
        QVERIFY(catVm.setProfileEnabled(QStringLiteral("demo"), QStringLiteral("demo/image"), true));
        QVERIFY(catVm.setProfileEnabled(QStringLiteral("demo"), QStringLiteral("demo/video"), true));

        // Live inspector updates without restart!
        QCOMPARE(inspVm.availableProviders().size(), 1);
        QCOMPARE(inspVm.availableModels().size(), 2);
        inspVm.selectProvider(QStringLiteral("demo"));
        inspVm.selectModel(QStringLiteral("demo/image"));
        QCOMPARE(inspVm.visibleFields().size(), 2);

        // Changing origin must revoke trust!
        const auto changed = catVm.saveProvider({
            {QStringLiteral("id"), QStringLiteral("demo")},
            {QStringLiteral("origin"), QStringLiteral("https://demo2.invalid")},
            {QStringLiteral("auth"), QStringLiteral("bearer")},
            {QStringLiteral("timeoutSec"), 30},
            {QStringLiteral("enabled"), true},
        });
        QVERIFY(changed.value(QStringLiteral("originChanged")).toBool());
        QVERIFY(!catVm.isProviderTrusted(QStringLiteral("demo")));

        // Secret must NEVER appear in providers.json, catalog.json, export, or preview.
        for (const QString &fname : {QStringLiteral("providers.json"), QStringLiteral("catalog.json")}) {
            QFile f(QDir(cfgDir).filePath(fname));
            QVERIFY(f.open(QIODevice::ReadOnly));
            QVERIFY(!QString::fromUtf8(f.readAll()).contains(secretValue));
        }
        const QString exported = catVm.exportProfileJsonText(QStringLiteral("demo"), QStringLiteral("demo/image"));
        QVERIFY(!exported.contains(secretValue));
        const QVariantMap preview = catVm.buildRequestPreview(
            QStringLiteral("demo"), QStringLiteral("demo/image"), QStringLiteral("text"),
            inspVm.filteredVisibleValues(), QStringLiteral("hello"));
        QVERIFY(preview.value(QStringLiteral("ok")).toBool());
        QVERIFY(!preview.value(QStringLiteral("bodyJson")).toString().contains(secretValue));
        QCOMPARE(preview.value(QStringLiteral("headers")).toMap().value(QStringLiteral("Authorization")).toString(),
                 QStringLiteral("Bearer ••••••••"));

        // Duplicate provider must NOT copy API key or trust.
        QVERIFY(catVm.duplicateProvider(QStringLiteral("demo"), QStringLiteral("demo-copy")).value(QStringLiteral("ok")).toBool());
        QVERIFY(!catVm.isProviderTrusted(QStringLiteral("demo-copy")));
        QVERIFY(!config::SecretStore::exists(QStringLiteral("provider:demo-copy")));
    }

    void testConditionalWhenInvalidFormProtectionAndMaliciousImport()
    {
        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        catalog::ModelCatalog catalog;
        presentation::CatalogViewModel catVm(catalog, tmp.filePath(QStringLiteral("config")));
        presentation::InspectorViewModel inspVm(catVm);

        const QString conditionalProfile = QStringLiteral(
            "{"
            "\"schemaVersion\": 1,"
            "\"revision\": 1,"
            "\"enabled\": true,"
            "\"provider\": { \"id\": \"cond\", \"origin\": \"https://cond.invalid\", \"auth\": \"none\", \"timeoutSec\": 30 },"
            "\"model\": {"
            "  \"id\": \"cond/model\","
            "  \"kind\": \"image\","
            "  \"modes\": [{"
            "    \"id\": \"gen\","
            "    \"fields\": ["
            "      { \"key\": \"modeFlag\", \"label\": \"Flag\", \"type\": \"bool\", \"default\": false },"
            "      { \"key\": \"detail\", \"label\": \"Detail\", \"type\": \"string\", \"default\": \"high\", \"when\": { \"modeFlag\": true } }"
            "    ],"
            "    \"inputs\": []"
            "  }]"
            "},"
            "\"protocol\": {"
            "  \"type\": \"sync\","
            "  \"submit\": \"/gen\","
            "  \"body\": { \"model\": \"$model\", \"prompt\": \"$prompt\", \"flag\": \"$fields.modeFlag\", \"detail\": \"$fields.detail\" },"
            "  \"result\": \"base64\","
            "  \"resultPath\": \"data[].b64_json\""
            "}"
            "}");
        QVERIFY(catVm.saveProfileJson(conditionalProfile).value(QStringLiteral("ok")).toBool());
        inspVm.selectProvider(QStringLiteral("cond"));
        inspVm.selectModel(QStringLiteral("cond/model"));
        // Hidden field must not be visible or sent when modeFlag == false.
        QCOMPARE(inspVm.visibleFields().size(), 1);
        QVERIFY(!inspVm.filteredVisibleValues().contains(QStringLiteral("detail")));

        const QVariantMap previewHidden = catVm.buildRequestPreview(
            QStringLiteral("cond"), QStringLiteral("cond/model"), QStringLiteral("gen"),
            inspVm.filteredVisibleValues(), QStringLiteral("hi"));
        QVERIFY(!previewHidden.value(QStringLiteral("bodyJson")).toString().contains(QStringLiteral("detail")));

        // Toggle modeFlag == true -> detail appears immediately.
        inspVm.setFieldValue(QStringLiteral("modeFlag"), true);
        QCOMPARE(inspVm.visibleFields().size(), 2);
        inspVm.setFieldValue(QStringLiteral("detail"), QStringLiteral("ultra"));
        inspVm.resetCurrentMode();
        QCOMPARE(inspVm.filteredVisibleValues().value(QStringLiteral("modeFlag")).toBool(), false);

        // Invalid JSON update must NOT break existing profile revision.
        QVERIFY(!catVm.saveProfileJson(QStringLiteral("{broken")).value(QStringLiteral("ok")).toBool());
        QCOMPARE(catalog.revisionsFor(QStringLiteral("cond"), QStringLiteral("cond/model")), (QList<int>{1}));

        // Deleting a profile currently in use must be blocked.
        catVm.setProfileUsageChecker([](const QString &p, const QString &m) {
            return p == QLatin1String("cond") && m == QLatin1String("cond/model");
        });
        QVERIFY(!catVm.deleteProfile(QStringLiteral("cond"), QStringLiteral("cond/model")).value(QStringLiteral("ok")).toBool());

        // Malicious import with embedded apiKey or HTTP must be rejected.
        const QString malicious = QStringLiteral(
            "{"
            "\"schemaVersion\": 1, \"revision\": 1, \"enabled\": true,"
            "\"provider\": { \"id\": \"evil\", \"origin\": \"http://evil.invalid\", \"auth\": \"bearer\", \"apiKey\": \"stolen\" },"
            "\"model\": { \"id\": \"evil/m\", \"kind\": \"image\", \"modes\": [{\"id\":\"t\",\"fields\":[],\"inputs\":[]}] },"
            "\"protocol\": { \"type\": \"sync\", \"submit\": \"/x\", \"body\": {\"prompt\":\"$prompt\"}, \"result\": \"base64\", \"resultPath\": \"a\" }"
            "}");
        QVERIFY(!catVm.importProfileJsonText(malicious).value(QStringLiteral("ok")).toBool());
    }

    void testSettingsQmlAuditAndSmokeLaunch()
    {
        const QString qmlRoot = QString::fromUtf8(QML_SOURCE_DIR);
        const QString gladuiQmlRoot = QString::fromUtf8(GLADUI_QML_DIR);
        const QStringList files = {
            QDir(qmlRoot).filePath(QStringLiteral("Common/AspectRatioComboBox.qml")),
            QDir(gladuiQmlRoot).filePath(QStringLiteral("SliderNumberField.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("Inspector/InspectorPanel.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("Settings/SettingsWindow.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("Settings/ProvidersSection.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("Settings/ModelsSection.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("Settings/RequestParamsSection.qml")),
            QDir(qmlRoot).filePath(QStringLiteral("Settings/InterfaceSection.qml")),
        };
        static const QRegularExpression hexColorRe(QStringLiteral("#[0-9a-fA-F]{3,8}\\b"));
        static const QRegularExpression directFsRe(QStringLiteral("\\b(FolderListModel|XMLHttpRequest|FileIO)\\b"));
        static const QRegularExpression multiArgRe(QStringLiteral("\\.arg\\([^)]*,"));
        for (const QString &path : files) {
            QFile f(path);
            QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(path));
            const QString text = QString::fromUtf8(f.readAll());
            QVERIFY2(!hexColorRe.match(text).hasMatch(), qPrintable(path));
            QVERIFY2(!directFsRe.match(text).hasMatch(), qPrintable(path));
            QVERIFY2(!multiArgRe.match(text).hasMatch(), qPrintable(path));
        }

        // Regression: GladSpinBox stepper arrows must emit valueModified() so inspector updates draft values.
        {
            QFile spinFile(QDir(gladuiQmlRoot).filePath(QStringLiteral("GladSpinBox.qml")));
            QVERIFY(spinFile.open(QIODevice::ReadOnly));
            const QString spinText = QString::fromUtf8(spinFile.readAll());
            QVERIFY(spinText.contains(QStringLiteral("arrow.box.valueModified()")));
        }

        // Regression: SliderNumberField must have explicit height and commit on release so drags never drop grab.
        {
            QFile sliderFile(QDir(gladuiQmlRoot).filePath(QStringLiteral("SliderNumberField.qml")));
            QVERIFY(sliderFile.open(QIODevice::ReadOnly));
            const QString sliderText = QString::fromUtf8(sliderFile.readAll());
            QVERIFY(sliderText.contains(QStringLiteral("Layout.preferredHeight: 24")));
            QVERIFY(sliderText.contains(QStringLiteral("implicitHeight: 24")));
            QVERIFY(sliderText.contains(QStringLiteral("onPressedChanged")));
        }

        // Regression: Settings polish — responsive providers form, 300s SliderNumberField,
        // framed lists in Providers/Models, and RequestParamsSection moved into Models dialog.
        {
            QFile provFile(QDir(qmlRoot).filePath(QStringLiteral("Settings/ProvidersSection.qml")));
            QVERIFY(provFile.open(QIODevice::ReadOnly));
            const QString provText = QString::fromUtf8(provFile.readAll());
            QVERIFY(!provText.contains(QStringLiteral("secretBackendName")));
            QVERIFY(!provText.contains(QStringLiteral("width: 360")));
            QVERIFY(provText.contains(QStringLiteral("contentWidth: availableWidth")));
            QVERIFY(provText.contains(QStringLiteral("SliderNumberField")));
            QVERIFY(provText.contains(QStringLiteral("value: 300")));
            QVERIFY(provText.contains(QStringLiteral("color: Theme.surfaceAlt")));

            QFile modelsFile(QDir(qmlRoot).filePath(QStringLiteral("Settings/ModelsSection.qml")));
            QVERIFY(modelsFile.open(QIODevice::ReadOnly));
            const QString modelsText = QString::fromUtf8(modelsFile.readAll());
            QVERIFY(modelsText.contains(QStringLiteral("RequestParamsSection")));
            QVERIFY(modelsText.contains(QStringLiteral("color: Theme.surfaceAlt")));

            QFile winFile(QDir(qmlRoot).filePath(QStringLiteral("Settings/SettingsWindow.qml")));
            QVERIFY(winFile.open(QIODevice::ReadOnly));
            const QString winText = QString::fromUtf8(winFile.readAll());
            QVERIFY(!winText.contains(QStringLiteral("id: \"request\"")));
            QVERIFY(winText.contains(QStringLiteral("Theme.subheadingSize")));

            // Cohesion checks across Inspector and Settings sections:
            QVERIFY(!provText.contains(QStringLiteral("subtle: true")));
            QVERIFY(provText.contains(QStringLiteral("revealed:")));
            QVERIFY(!modelsText.contains(QStringLiteral("subtle: true")));
            QVERIFY(modelsText.contains(QStringLiteral("leftPadding: Theme.spacingMedium")));

            QFile ifaceFile(QDir(qmlRoot).filePath(QStringLiteral("Settings/InterfaceSection.qml")));
            QVERIFY(ifaceFile.open(QIODevice::ReadOnly));
            const QString ifaceText = QString::fromUtf8(ifaceFile.readAll());
            QVERIFY(ifaceText.contains(QStringLiteral("SegmentedControl")));
            QVERIFY(!ifaceText.contains(QStringLiteral("subtle: true")));

            QFile inspFile(QDir(qmlRoot).filePath(QStringLiteral("Inspector/InspectorPanel.qml")));
            QVERIFY(inspFile.open(QIODevice::ReadOnly));
            const QString inspText = QString::fromUtf8(inspFile.readAll());
            QVERIFY(inspText.contains(QStringLiteral("Theme.panelMenuHeight")));
            QVERIFY(!inspText.contains(QStringLiteral("root.width - Theme.spacingMedium * 2")));
            QVERIFY(!inspText.contains(QStringLiteral("subtle: true")));
        }

        testsupport::TempDirGuard tmp;
        QVERIFY(tmp.isValid());
        const QString appBin = QString::fromUtf8(APP_BINARY_PATH);
        for (const QString &theme : {QStringLiteral("light"), QStringLiteral("dark")}) {
            QProcess proc;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
            proc.setProcessEnvironment(env);
            proc.start(appBin, {
                QStringLiteral("--smoke-exit"),
                QStringLiteral("--theme"), theme,
                QStringLiteral("--data-dir"), tmp.filePath(QStringLiteral("smoke_") + theme),
            });
            QVERIFY(proc.waitForStarted(5000));
            QVERIFY(proc.waitForFinished(10000));
            const QString stderrOut = QString::fromUtf8(proc.readAllStandardError());
            QCOMPARE(proc.exitCode(), 0);
            QVERIFY2(!stderrOut.contains(QStringLiteral("QQmlApplicationEngine failed")), qPrintable(stderrOut));
            QVERIFY2(!stderrOut.contains(QStringLiteral("ReferenceError")), qPrintable(stderrOut));
            QVERIFY2(!stderrOut.contains(QStringLiteral("TypeError")), qPrintable(stderrOut));
            QVERIFY2(!stderrOut.contains(QStringLiteral("SF Pro Text")), qPrintable(stderrOut));
            QVERIFY2(!stderrOut.contains(QStringLiteral("Only binding to one of multiple key bindings")), qPrintable(stderrOut));
            QVERIFY2(!stderrOut.contains(QStringLiteral("String.arg(): Invalid arguments")), qPrintable(stderrOut));
        }
    }

private:
    FakeSecretBackend backend_;
};

QTEST_MAIN(TestSettingsInspector)
#include "test_settings_inspector.moc"
