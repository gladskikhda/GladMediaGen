#include <QDir>
#include <QGuiApplication>
#include <QHash>
#include <QTextStream>

#include "Demo4DatasetBuilder.h"
#include "config/SecretStore.h"

using namespace gladmediagen;

namespace {

class NoopSecretBackend final : public config::SecretStore::IBackend {
public:
    bool isAvailable() override { return true; }
    QString backendName() override { return QStringLiteral("DemoNoopStore"); }
    config::SecretStore::Status exists(const QString &) override { return config::SecretStore::Status::NotFound; }
    config::SecretStore::Status read(const QString &, QString *) override { return config::SecretStore::Status::NotFound; }
    config::SecretStore::Status write(const QString &, const QString &) override { return config::SecretStore::Status::Ok; }
    config::SecretStore::Status remove(const QString &) override { return config::SecretStore::Status::Ok; }
};

}  // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() < 2) {
        QTextStream(stderr) << "Usage: demo4_seeder <target-data-dir>\n";
        return 2;
    }

    NoopSecretBackend noopBackend;
    config::SecretStore::setBackendOverrideForTests(&noopBackend);

    const QString targetDir = QDir::cleanPath(args.at(1));
    QDir dir(targetDir);
    if (dir.exists())
        dir.removeRecursively();

    const QString videoFixture = QDir(QString::fromUtf8(MEDIA_FIXTURES_DIR)).filePath(QStringLiteral("sample.mp4"));
    const auto summary = benchmark::buildDemo4Workspace(targetDir, videoFixture, 1000, 100);

    QTextStream out(stdout);
    out << "Demo 4 workspace created at: " << summary.dataDir << "\n";
    out << "Entries: " << summary.totalEntries
        << " | Distinct PNG outputs: " << summary.distinctImageOutputs
        << " | Video outputs: " << summary.videoOutputs
        << " | Build time: " << summary.buildElapsedMs << " ms\n";
    out << "Launch command:\n";
    out << "  ./build/bin/gladmediagen --demo --data-dir " << summary.dataDir << "\n";
    return (summary.totalEntries == 1000 && summary.distinctImageOutputs == 100) ? 0 : 1;
}
