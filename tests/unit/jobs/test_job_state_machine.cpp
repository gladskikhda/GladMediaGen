#include <QTest>
#include <QTimeZone>

#include "FakeClock.h"
#include "app/jobs/DiagnosticLog.h"
#include "app/jobs/GenerationEngine.h"

using namespace gladmediagen;

class TestJobStateMachine : public QObject {
    Q_OBJECT

private slots:
    void testBackoffScheduleMatchesArchSpec()
    {
        QCOMPARE(app::jobs::GenerationEngine::nextBackoffSec(1), 2);
        QCOMPARE(app::jobs::GenerationEngine::nextBackoffSec(2), 4);
        QCOMPARE(app::jobs::GenerationEngine::nextBackoffSec(3), 8);
        QCOMPARE(app::jobs::GenerationEngine::nextBackoffSec(4), 16);
        QCOMPARE(app::jobs::GenerationEngine::nextBackoffSec(5), 30);
        QCOMPARE(app::jobs::GenerationEngine::nextBackoffSec(9), 30);
    }

    void testDiagnosticLogFormatAndSafety()
    {
        testsupport::FakeClock clock;
        app::jobs::DiagnosticLog log;
        log.record(
            QStringLiteral("req-42"),
            QStringLiteral("submitting"),
            domain::ErrorCode::TransportUnknown,
            125,
            0,
            QStringLiteral("declarative-v1"),
            clock.nowUtc());

        const QString exported = log.exportSafeText();
        QVERIFY(exported.contains(QStringLiteral("requestId=req-42")));
        QVERIFY(exported.contains(QStringLiteral("phase=submitting")));
        QVERIFY(exported.contains(QStringLiteral("adapter=declarative-v1")));
        QVERIFY(!exported.contains(QStringLiteral("Bearer")));
    }

    void testChatEventIsolationHelper()
    {
        app::jobs::JobEvent ev;
        ev.chatId = QStringLiteral("chat-A");
        ev.requestId = QStringLiteral("req-1");
        ev.draftRevision = 2;

        QVERIFY(app::jobs::GenerationEngine::appliesToActiveChat(ev, QStringLiteral("chat-A")));
        QVERIFY(!app::jobs::GenerationEngine::appliesToActiveChat(ev, QStringLiteral("chat-B")));
        QVERIFY(!app::jobs::GenerationEngine::appliesToActiveChat(ev, QString()));
    }
};

QTEST_MAIN(TestJobStateMachine)
#include "test_job_state_machine.moc"
