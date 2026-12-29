#include <QHash>
#include <QTest>

#include "config/SecretStore.h"

using gladmediagen::config::SecretStore;

namespace {

class FakeSecretBackend final : public SecretStore::IBackend {
public:
    bool available = true;
    bool refuseWrites = false;
    QHash<QString, QString> items;

    bool isAvailable() override { return available; }
    QString backendName() override { return QStringLiteral("FakeKeychain"); }

    SecretStore::Status exists(const QString &id) override
    {
        if (!available)
            return SecretStore::Status::Unavailable;
        return items.contains(id) ? SecretStore::Status::Ok : SecretStore::Status::NotFound;
    }

    SecretStore::Status read(const QString &id, QString *value) override
    {
        if (!available)
            return SecretStore::Status::Unavailable;
        const auto it = items.constFind(id);
        if (it == items.constEnd())
            return SecretStore::Status::NotFound;
        if (value)
            *value = it.value();
        return SecretStore::Status::Ok;
    }

    SecretStore::Status write(const QString &id, const QString &value) override
    {
        if (!available)
            return SecretStore::Status::Unavailable;
        if (refuseWrites)
            return SecretStore::Status::Refused;
        items.insert(id, value);
        return SecretStore::Status::Ok;
    }

    SecretStore::Status remove(const QString &id) override
    {
        if (!available)
            return SecretStore::Status::Unavailable;
        items.remove(id);
        return SecretStore::Status::Ok;
    }
};

}  // namespace

class TestSecretStore : public QObject {
    Q_OBJECT

private slots:
    void cleanup()
    {
        SecretStore::setBackendOverrideForTests(nullptr);
    }

    void testHealthyBackendRoundTrip()
    {
        FakeSecretBackend backend;
        SecretStore::setBackendOverrideForTests(&backend);

        QVERIFY(SecretStore::isAvailable());
        QCOMPARE(SecretStore::backendName(), QStringLiteral("FakeKeychain"));
        QVERIFY(!SecretStore::exists(QStringLiteral("provider:demo")));
        QVERIFY(SecretStore::write(QStringLiteral("provider:demo"), QStringLiteral("sk-test-123")));
        QVERIFY(!SecretStore::isSessionOnly(QStringLiteral("provider:demo")));
        QVERIFY(SecretStore::exists(QStringLiteral("provider:demo")));

        QString out;
        QVERIFY(SecretStore::read(QStringLiteral("provider:demo"), &out));
        QCOMPARE(out, QStringLiteral("sk-test-123"));

        QVERIFY(SecretStore::remove(QStringLiteral("provider:demo")));
        QVERIFY(!SecretStore::exists(QStringLiteral("provider:demo")));
    }

    void testUnavailableAndRefusedFallBackToSessionOnly()
    {
        FakeSecretBackend backend;
        backend.available = false;
        SecretStore::setBackendOverrideForTests(&backend);

        QVERIFY(!SecretStore::isAvailable());
        QVERIFY(!SecretStore::write(QStringLiteral("provider:temp"), QStringLiteral("ephemeral-1")));
        QVERIFY(SecretStore::isSessionOnly(QStringLiteral("provider:temp")));
        QVERIFY(SecretStore::hasAnySessionOnlyKeys());

        QString cached;
        QVERIFY(SecretStore::read(QStringLiteral("provider:temp"), &cached));
        QCOMPARE(cached, QStringLiteral("ephemeral-1"));

        // Clear cache -> session-only secret is gone.
        SecretStore::forgetAllCached();
        QVERIFY(!SecretStore::hasAnySessionOnlyKeys());
        QVERIFY(!SecretStore::read(QStringLiteral("provider:temp"), &cached));

        // Refused write also falls back to session-only.
        backend.available = true;
        backend.refuseWrites = true;
        SecretStore::setBackendOverrideForTests(&backend);
        QVERIFY(!SecretStore::write(QStringLiteral("provider:refused"), QStringLiteral("ephemeral-2")));
        QVERIFY(SecretStore::isSessionOnly(QStringLiteral("provider:refused")));
    }
};

QTEST_MAIN(TestSecretStore)
#include "test_secret_store.moc"
