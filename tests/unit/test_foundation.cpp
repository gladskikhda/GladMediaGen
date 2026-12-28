#include <QFileInfo>
#include <QTest>
#include <QTimeZone>

#include "DeterministicIdGenerator.h"
#include "FakeClock.h"
#include "FakeTransport.h"
#include "TempDirGuard.h"
#include "app/AppContext.h"
#include "domain/DomainRules.h"
#include "domain/Error.h"

using namespace gladmediagen;

class TestFoundation : public QObject {
    Q_OBJECT

private slots:
    void testFakeClockAdvanceAndSet()
    {
        testsupport::FakeClock clock;
        const QDateTime start(QDate(2026, 12, 29), QTime(10, 0, 0), QTimeZone::UTC);
        clock.setNowUtc(start);
        QCOMPARE(clock.nowUtc(), start);

        clock.advanceSec(30);
        QCOMPARE(clock.nowUtc(), start.addSecs(30));

        clock.advanceMs(500);
        QCOMPARE(clock.nowUtc(), start.addMSecs(30500));
    }

    void testDeterministicIdGeneratorSequenceAndReset()
    {
        testsupport::DeterministicIdGenerator ids(QStringLiteral("req"));
        QCOMPARE(ids.nextId(), QStringLiteral("req-0001"));
        QCOMPARE(ids.nextId(), QStringLiteral("req-0002"));
        ids.reset();
        QCOMPARE(ids.nextId(), QStringLiteral("req-0001"));
    }

    void testTempDirGuardUnicodeAndCleanup()
    {
        QString createdFilePath;
        {
            testsupport::TempDirGuard tmp;
            QVERIFY(tmp.isValid());

            const QString rel = QStringLiteral("Мой проект с пробелами/Чат 1/note.txt");
            const QByteArray payload("synthetic-test-payload");
            QVERIFY(tmp.writeFile(rel, payload));

            bool ok = false;
            QCOMPARE(tmp.readFile(rel, &ok), payload);
            QVERIFY(ok);
            createdFilePath = tmp.filePath(rel);
            QVERIFY(QFileInfo::exists(createdFilePath));
        }
        QVERIFY(!QFileInfo::exists(createdFilePath));
    }

    void testFakeTransportRecordsCallsAndCounters()
    {
        testsupport::FakeTransport transport;
        transport.enqueueHttpReply(200, R"({"status":"ok"})");
        transport.enqueueTimeout();
        transport.enqueueError(domain::Error{
            domain::ErrorCode::RateLimit,
            std::nullopt,
            QStringLiteral("Too many requests"),
            domain::RetryKind::ReadOnly,
        });

        domain::RequestPlan getPlan;
        getPlan.operationId = QStringLiteral("op-get-1");
        getPlan.requestId = QStringLiteral("req-1");
        getPlan.method = domain::HttpMethod::Get;
        getPlan.origin = QStringLiteral("https://demo.invalid");
        getPlan.path = QStringLiteral("/jobs/1");

        const auto getReply = transport.execute(getPlan, QStringLiteral("cred-ref-1"));
        QVERIFY(getReply.ok());
        QCOMPARE(getReply.value().httpStatus, 200);
        QCOMPARE(getReply.value().body, QByteArray(R"({"status":"ok"})"));

        domain::RequestPlan postPlan;
        postPlan.operationId = QStringLiteral("op-post-1");
        postPlan.requestId = QStringLiteral("req-2");
        postPlan.method = domain::HttpMethod::Post;
        postPlan.origin = QStringLiteral("https://demo.invalid");
        postPlan.path = QStringLiteral("/generate");
        postPlan.isPaidSubmit = true;

        const auto postReply = transport.execute(postPlan, QStringLiteral("cred-ref-1"));
        QVERIFY(postReply.ok());
        QVERIFY(postReply.value().timedOut);
        QVERIFY(postReply.value().transportError.has_value());
        QCOMPARE(postReply.value().transportError->code, domain::ErrorCode::TransportUnknown);
        QCOMPARE(postReply.value().transportError->retryKind, domain::RetryKind::UserDecision);

        const auto errReply = transport.execute(getPlan, QStringLiteral("cred-ref-1"));
        QVERIFY(!errReply.ok());
        QCOMPARE(errReply.error().code, domain::ErrorCode::RateLimit);

        transport.abortLocal(postPlan.operationId);

        QCOMPARE(transport.totalCallCount(), 3);
        QCOMPARE(transport.getCallCount(), 2);
        QCOMPARE(transport.postCallCount(), 1);
        QCOMPARE(transport.paidSubmitCallCount(), 1);
        QCOMPARE(transport.abortedOperationIds(), QStringList{QStringLiteral("op-post-1")});

        // Exhausting scripted responses fails safely without hitting the network.
        const auto emptyReply = transport.execute(getPlan, QStringLiteral("cred-ref-1"));
        QVERIFY(!emptyReply.ok());
        QCOMPARE(emptyReply.error().code, domain::ErrorCode::Internal);
    }

    void testPaidPostNeverAutoRetries()
    {
        domain::RequestPlan getPlan;
        getPlan.method = domain::HttpMethod::Get;
        getPlan.isPaidSubmit = false;
        getPlan.allowAutoRetry = true;
        QVERIFY(domain::canAutoRetry(getPlan));

        getPlan.allowAutoRetry = false;
        QVERIFY(!domain::canAutoRetry(getPlan));

        domain::RequestPlan postPlan;
        postPlan.method = domain::HttpMethod::Post;
        postPlan.isPaidSubmit = false;
        postPlan.allowAutoRetry = true;
        QVERIFY(!domain::canAutoRetry(postPlan));

        domain::RequestPlan paidGetPlan;
        paidGetPlan.method = domain::HttpMethod::Get;
        paidGetPlan.isPaidSubmit = true;
        paidGetPlan.allowAutoRetry = true;
        QVERIFY(!domain::canAutoRetry(paidGetPlan));
    }

    void testJobStateRoundTripAndTerminalFlags()
    {
        const QList<domain::JobState> states = {
            domain::JobState::Queued,
            domain::JobState::Submitting,
            domain::JobState::Unknown,
            domain::JobState::Polling,
            domain::JobState::Downloading,
            domain::JobState::Saving,
            domain::JobState::Paused,
            domain::JobState::Partial,
            domain::JobState::Succeeded,
            domain::JobState::Failed,
        };
        for (const auto state : states) {
            const QString str = domain::jobStateToString(state);
            const auto parsed = domain::jobStateFromString(str);
            QVERIFY(parsed.has_value());
            QCOMPARE(*parsed, state);
        }
        QVERIFY(!domain::jobStateFromString(QStringLiteral("bogus")).has_value());

        QVERIFY(domain::isTerminalJobState(domain::JobState::Succeeded));
        QVERIFY(domain::isTerminalJobState(domain::JobState::Failed));
        QVERIFY(!domain::isTerminalJobState(domain::JobState::Unknown));
        QVERIFY(!domain::isTerminalJobState(domain::JobState::Partial));
        QVERIFY(!domain::isTerminalJobState(domain::JobState::Polling));
    }

    void testResultAndOfflineAppContext()
    {
        const auto okVal = domain::Result<int>::success(42);
        QVERIFY(okVal.ok());
        QCOMPARE(okVal.value(), 42);

        const auto failVal = domain::Result<int>::failure(domain::Error{
            domain::ErrorCode::InvalidProfile,
            QStringLiteral("origin"),
            QStringLiteral("Invalid HTTPS origin"),
            domain::RetryKind::Never,
        });
        QVERIFY(!failVal.ok());
        QCOMPARE(failVal.error().code, domain::ErrorCode::InvalidProfile);
        QCOMPARE(failVal.error().field, std::optional<QString>(QStringLiteral("origin")));

        app::AppContext context;
        QVERIFY(!context.networkEnabled());
        QVERIFY(context.transport() == nullptr);
        QVERIFY(!context.idGenerator().nextId().isEmpty());
        QVERIFY(context.clock().nowUtc().isValid());
    }
};

QTEST_MAIN(TestFoundation)
#include "test_foundation.moc"
