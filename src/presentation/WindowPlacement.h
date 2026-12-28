#pragma once

#include <QList>
#include <QMargins>
#include <QObject>
#include <QRect>
#include <QSize>

namespace gladmediagen::presentation {

// Adapted from GladTranslate@554764fe (src/app/WindowPlacement.h).
// Keeps the main window frame reachable on a screen after monitor changes.
class WindowPlacement final : public QObject {
    Q_OBJECT

public:
    struct Screen {
        QRect geometry;
        QRect available;
        bool primary = false;
    };

    explicit WindowPlacement(QObject *parent = nullptr);

    static QRect firstStartOn(const QSize &requested, const QMargins &frame, const QList<Screen> &screens);
    static QRect restoreOn(const QRect &requested, const QMargins &frame, const QList<Screen> &screens);
    static bool reachableOn(const QRect &client, const QMargins &frame, const QList<Screen> &screens);

    Q_INVOKABLE QRect firstStart(QObject *window, int width, int height) const;
    Q_INVOKABLE QRect restore(QObject *window, int x, int y, int width, int height) const;
    Q_INVOKABLE bool isReachable(QObject *window) const;

private:
    static QMargins frameMargins(const QObject *window);
};

}  // namespace gladmediagen::presentation
