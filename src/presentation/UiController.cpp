#include "presentation/UiController.h"

#include <QGuiApplication>
#include <QStyleHints>
#include <algorithm>

namespace gladmediagen::presentation {

UiController::UiController(const QString &settingsFilePath, QObject *parent)
    : QObject(parent)
{
    if (!settingsFilePath.isEmpty())
        settings_ = std::make_unique<QSettings>(settingsFilePath, QSettings::IniFormat);
    else
        settings_ = std::make_unique<QSettings>();

    load();

    if (auto *hints = QGuiApplication::styleHints()) {
        connect(hints, &QStyleHints::colorSchemeChanged, this, &UiController::darkChanged);
    }
    applyColorScheme();
}

void UiController::load()
{
    const int storedMode = settings_->value(QStringLiteral("ui/themeMode"), static_cast<int>(System)).toInt();
    if (storedMode == Light || storedMode == Dark || storedMode == System)
        mode_ = static_cast<Mode>(storedMode);

    language_ = settings_->value(QStringLiteral("ui/language"), QStringLiteral("ru")).toString();
    leftPanelVisible_ = settings_->value(QStringLiteral("layout/leftPanelVisible"), true).toBool();
    rightPanelVisible_ = settings_->value(QStringLiteral("layout/rightPanelVisible"), true).toBool();
    leftPanelWidth_ = std::clamp(
        settings_->value(QStringLiteral("layout/leftPanelWidth"), kDefaultLeftPanelWidth).toInt(),
        180,
        480);
    rightPanelWidth_ = std::clamp(
        settings_->value(QStringLiteral("layout/rightPanelWidth"), kDefaultRightPanelWidth).toInt(),
        220,
        520);
    composerHeight_ = std::clamp(
        settings_->value(QStringLiteral("layout/composerHeight"), kDefaultComposerHeight).toInt(),
        120,
        520);

    const int w = settings_->value(QStringLiteral("window/width"), 0).toInt();
    const int h = settings_->value(QStringLiteral("window/height"), 0).toInt();
    if (w > 0 && h > 0) {
        hasSavedWindowGeometry_ = true;
        windowX_ = settings_->value(QStringLiteral("window/x"), 0).toInt();
        windowY_ = settings_->value(QStringLiteral("window/y"), 0).toInt();
        windowWidth_ = w;
        windowHeight_ = h;
    }
}

void UiController::applyColorScheme() const
{
    auto *hints = QGuiApplication::styleHints();
    if (!hints)
        return;
    const auto scheme = mode_ == Light ? Qt::ColorScheme::Light
                        : mode_ == Dark ? Qt::ColorScheme::Dark
                                        : Qt::ColorScheme::Unknown;
    hints->setColorScheme(scheme);
}

void UiController::setMode(Mode mode)
{
    if (mode_ == mode)
        return;
    mode_ = mode;
    settings_->setValue(QStringLiteral("ui/themeMode"), static_cast<int>(mode_));
    settings_->sync();
    applyColorScheme();
    emit modeChanged();
    emit darkChanged();
}

bool UiController::dark() const
{
    switch (mode_) {
    case Light:
        return false;
    case Dark:
        return true;
    case System:
        break;
    }
    if (auto *hints = QGuiApplication::styleHints())
        return hints->colorScheme() == Qt::ColorScheme::Dark;
    return false;
}

void UiController::setLanguage(const QString &language)
{
    if (language.isEmpty() || language_ == language)
        return;
    language_ = language;
    settings_->setValue(QStringLiteral("ui/language"), language_);
    settings_->sync();
    emit languageChanged();
}

void UiController::setLeftPanelVisible(bool visible)
{
    if (leftPanelVisible_ == visible)
        return;
    leftPanelVisible_ = visible;
    settings_->setValue(QStringLiteral("layout/leftPanelVisible"), visible);
    settings_->sync();
    emit leftPanelVisibleChanged();
}

void UiController::setRightPanelVisible(bool visible)
{
    if (rightPanelVisible_ == visible)
        return;
    rightPanelVisible_ = visible;
    settings_->setValue(QStringLiteral("layout/rightPanelVisible"), visible);
    settings_->sync();
    emit rightPanelVisibleChanged();
}

void UiController::setLeftPanelWidth(int width)
{
    const int clamped = std::clamp(width, 180, 480);
    if (leftPanelWidth_ == clamped)
        return;
    leftPanelWidth_ = clamped;
    settings_->setValue(QStringLiteral("layout/leftPanelWidth"), clamped);
    settings_->sync();
    emit leftPanelWidthChanged();
}

void UiController::setRightPanelWidth(int width)
{
    const int clamped = std::clamp(width, 220, 520);
    if (rightPanelWidth_ == clamped)
        return;
    rightPanelWidth_ = clamped;
    settings_->setValue(QStringLiteral("layout/rightPanelWidth"), clamped);
    settings_->sync();
    emit rightPanelWidthChanged();
}

void UiController::setComposerHeight(int height)
{
    const int clamped = std::clamp(height, 120, 520);
    if (composerHeight_ == clamped)
        return;
    composerHeight_ = clamped;
    settings_->setValue(QStringLiteral("layout/composerHeight"), clamped);
    settings_->sync();
    emit composerHeightChanged();
}

void UiController::saveWindowGeometry(int x, int y, int width, int height)
{
    if (width <= 0 || height <= 0)
        return;
    windowX_ = x;
    windowY_ = y;
    windowWidth_ = width;
    windowHeight_ = height;
    hasSavedWindowGeometry_ = true;

    settings_->setValue(QStringLiteral("window/x"), x);
    settings_->setValue(QStringLiteral("window/y"), y);
    settings_->setValue(QStringLiteral("window/width"), width);
    settings_->setValue(QStringLiteral("window/height"), height);
    settings_->sync();
    emit windowGeometryChanged();
}

void UiController::resetLayout()
{
    setLeftPanelVisible(true);
    setRightPanelVisible(true);
    setLeftPanelWidth(kDefaultLeftPanelWidth);
    setRightPanelWidth(kDefaultRightPanelWidth);
    setComposerHeight(kDefaultComposerHeight);
}

void UiController::toggleDarkLight()
{
    setMode(dark() ? Light : Dark);
}

}  // namespace gladmediagen::presentation
