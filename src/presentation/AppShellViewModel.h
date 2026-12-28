#pragma once

#include <QObject>
#include <QString>

namespace gladmediagen::app {
class AppContext;
}

namespace gladmediagen::presentation {

class AppShellViewModel final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString applicationTitle READ applicationTitle CONSTANT)
    Q_PROPERTY(bool offlineMode READ offlineMode CONSTANT)
    Q_PROPERTY(QString statusText READ statusText CONSTANT)

public:
    explicit AppShellViewModel(app::AppContext &context, QObject *parent = nullptr);

    QString applicationTitle() const;
    bool offlineMode() const;
    QString statusText() const;

private:
    app::AppContext &context_;
};

}  // namespace gladmediagen::presentation
