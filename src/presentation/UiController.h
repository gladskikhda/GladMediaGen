#pragma once

#include <QObject>
#include <QSettings>
#include <QString>
#include <memory>

namespace gladmediagen::presentation {

// Adapted from GladTranslate@554764fe (src/app/UiController.h).
// Stores ONLY visual preferences (theme, language, panel layout, window geometry).
// Never stores API keys, tokens, prompts, or project media.
class UiController final : public QObject {
    Q_OBJECT

    Q_PROPERTY(Mode mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(bool dark READ dark NOTIFY darkChanged)
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(bool leftPanelVisible READ leftPanelVisible WRITE setLeftPanelVisible NOTIFY leftPanelVisibleChanged)
    Q_PROPERTY(bool rightPanelVisible READ rightPanelVisible WRITE setRightPanelVisible NOTIFY rightPanelVisibleChanged)
    Q_PROPERTY(int leftPanelWidth READ leftPanelWidth WRITE setLeftPanelWidth NOTIFY leftPanelWidthChanged)
    Q_PROPERTY(int rightPanelWidth READ rightPanelWidth WRITE setRightPanelWidth NOTIFY rightPanelWidthChanged)
    Q_PROPERTY(int composerHeight READ composerHeight WRITE setComposerHeight NOTIFY composerHeightChanged)
    Q_PROPERTY(int windowX READ windowX NOTIFY windowGeometryChanged)
    Q_PROPERTY(int windowY READ windowY NOTIFY windowGeometryChanged)
    Q_PROPERTY(int windowWidth READ windowWidth NOTIFY windowGeometryChanged)
    Q_PROPERTY(int windowHeight READ windowHeight NOTIFY windowGeometryChanged)
    Q_PROPERTY(bool hasSavedWindowGeometry READ hasSavedWindowGeometry NOTIFY windowGeometryChanged)

public:
    enum Mode : int {
        System = 0,
        Light = 1,
        Dark = 2,
    };
    Q_ENUM(Mode)

    static constexpr int kDefaultLeftPanelWidth = 250;
    static constexpr int kDefaultRightPanelWidth = 300;
    static constexpr int kDefaultComposerHeight = 200;
    static constexpr int kDefaultWindowWidth = 1200;
    static constexpr int kDefaultWindowHeight = 760;

    explicit UiController(const QString &settingsFilePath = {}, QObject *parent = nullptr);

    Mode mode() const { return mode_; }
    void setMode(Mode mode);

    bool dark() const;

    QString language() const { return language_; }
    void setLanguage(const QString &language);

    bool leftPanelVisible() const { return leftPanelVisible_; }
    void setLeftPanelVisible(bool visible);

    bool rightPanelVisible() const { return rightPanelVisible_; }
    void setRightPanelVisible(bool visible);

    int leftPanelWidth() const { return leftPanelWidth_; }
    void setLeftPanelWidth(int width);

    int rightPanelWidth() const { return rightPanelWidth_; }
    void setRightPanelWidth(int width);

    int composerHeight() const { return composerHeight_; }
    void setComposerHeight(int height);

    int windowX() const { return windowX_; }
    int windowY() const { return windowY_; }
    int windowWidth() const { return windowWidth_; }
    int windowHeight() const { return windowHeight_; }
    bool hasSavedWindowGeometry() const { return hasSavedWindowGeometry_; }

    Q_INVOKABLE void saveWindowGeometry(int x, int y, int width, int height);
    Q_INVOKABLE void resetLayout();
    Q_INVOKABLE void toggleDarkLight();

signals:
    void modeChanged();
    void darkChanged();
    void languageChanged();
    void leftPanelVisibleChanged();
    void rightPanelVisibleChanged();
    void leftPanelWidthChanged();
    void rightPanelWidthChanged();
    void composerHeightChanged();
    void windowGeometryChanged();

private:
    void load();
    void applyColorScheme() const;

    std::unique_ptr<QSettings> settings_;
    Mode mode_ = System;
    QString language_ = QStringLiteral("ru");
    bool leftPanelVisible_ = true;
    bool rightPanelVisible_ = true;
    int leftPanelWidth_ = kDefaultLeftPanelWidth;
    int rightPanelWidth_ = kDefaultRightPanelWidth;
    int composerHeight_ = kDefaultComposerHeight;
    int windowX_ = 0;
    int windowY_ = 0;
    int windowWidth_ = kDefaultWindowWidth;
    int windowHeight_ = kDefaultWindowHeight;
    bool hasSavedWindowGeometry_ = false;
};

}  // namespace gladmediagen::presentation
