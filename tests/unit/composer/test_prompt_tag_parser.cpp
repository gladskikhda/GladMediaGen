#include <QSet>
#include <QTest>

#include "presentation/composer/PromptTagParser.h"

using namespace gladmediagen;
using presentation::PromptTagParser;

class TestPromptTagParser : public QObject {
    Q_OBJECT

private slots:
    void testFindTagsDisambiguatesEmailAndSuffix()
    {
        const QString prompt = QStringLiteral(
            "Compare @image1 with @image10, ignore user@image1.com and @image1_extra, use @video2 and @audio3.");
        const auto matches = PromptTagParser::findTags(prompt);
        QCOMPARE(matches.size(), 4);
        QCOMPARE(matches[0].tag, QStringLiteral("@image1"));
        QCOMPARE(matches[0].kind, domain::AssetKind::Image);
        QCOMPARE(matches[0].number, 1);
        QCOMPARE(matches[1].tag, QStringLiteral("@image10"));
        QCOMPARE(matches[1].number, 10);
        QCOMPARE(matches[2].tag, QStringLiteral("@video2"));
        QCOMPARE(matches[2].kind, domain::AssetKind::Video);
        QCOMPARE(matches[3].tag, QStringLiteral("@audio3"));
        QCOMPARE(matches[3].kind, domain::AssetKind::Audio);
    }

    void testBrokenTagsRemoveAndReplaceWithoutTouchingImage10()
    {
        const QString prompt = QStringLiteral("Use @image1 and @image10 and email a@image1.org");
        const QSet<QString> attached{QStringLiteral("@image10")};
        QCOMPARE(PromptTagParser::findBrokenTags(prompt, attached), (QStringList{QStringLiteral("@image1")}));

        const QString removed = PromptTagParser::removeTagReferences(prompt, QStringLiteral("@image1"));
        QVERIFY(!removed.contains(QStringLiteral("@image1 ")));
        QVERIFY(removed.contains(QStringLiteral("@image10")));
        QVERIFY(removed.contains(QStringLiteral("a@image1.org")));

        const QString replaced = PromptTagParser::replaceTagReferences(
            prompt, QStringLiteral("@image1"), QStringLiteral("@image2"));
        QVERIFY(replaced.contains(QStringLiteral("Use @image2 and @image10")));
        QVERIFY(replaced.contains(QStringLiteral("a@image1.org")));
    }

    void testAutocompleteDetection()
    {
        const auto active = PromptTagParser::detectAutocomplete(QStringLiteral("Mix @im"), 7);
        QVERIFY(active.active);
        QCOMPARE(active.triggerPos, 4);
        QCOMPARE(active.prefix, QStringLiteral("im"));

        const auto email = PromptTagParser::detectAutocomplete(QStringLiteral("mail@im"), 7);
        QVERIFY(!email.active);

        const auto space = PromptTagParser::detectAutocomplete(QStringLiteral("Mix @im text"), 12);
        QVERIFY(!space.active);
    }

    void testDenseTagCopy()
    {
        QList<domain::Binding> bindings{
            {QStringLiteral("@image2"), QStringLiteral("a2"), domain::InputRole::Reference},
            {QStringLiteral("@image10"), QStringLiteral("a10"), domain::InputRole::Reference},
            {QStringLiteral("@video3"), QStringLiteral("v3"), domain::InputRole::Reference},
        };
        const QString prompt = QStringLiteral("Blend @image2 with @image10 and @video3 (skip foo@image2.com)");
        const auto dense = PromptTagParser::buildDenseTagCopy(prompt, bindings);
        QCOMPARE(dense.rewrittenPrompt,
                 QStringLiteral("Blend @image1 with @image2 and @video1 (skip foo@image2.com)"));
        QCOMPARE(dense.oldToDenseTag.value(QStringLiteral("@image10")), QStringLiteral("@image2"));
        QCOMPARE(dense.oldToDenseTag.value(QStringLiteral("@video3")), QStringLiteral("@video1"));
    }

    void testRewriteTagsAfterRemoval()
    {
        const QString prompt = QStringLiteral(
            "Keep @image2, drop @image1, shift @image10 and keep mail@image1.org and @image1_extra");
        const QSet<QString> removed{QStringLiteral("@image1")};
        const QMap<QString, QString> remap{
            {QStringLiteral("@image2"), QStringLiteral("@image1")},
            {QStringLiteral("@image10"), QStringLiteral("@image2")},
        };
        const QString out = PromptTagParser::rewriteTagsAfterRemoval(prompt, removed, remap);
        QVERIFY(out.contains(QStringLiteral("Keep @image1")));
        QVERIFY(out.contains(QStringLiteral("shift @image2")));
        QVERIFY(!out.contains(QStringLiteral("drop @image1")));
        QVERIFY(out.contains(QStringLiteral("mail@image1.org")));
        QVERIFY(out.contains(QStringLiteral("@image1_extra")));
    }
};

QTEST_MAIN(TestPromptTagParser)
#include "test_prompt_tag_parser.moc"
