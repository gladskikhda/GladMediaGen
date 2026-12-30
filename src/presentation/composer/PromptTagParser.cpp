#include "presentation/composer/PromptTagParser.h"

#include <QRegularExpression>

namespace gladmediagen::presentation {

namespace {

bool isEmailPrefixChar(QChar ch)
{
    return ch.isLetterOrNumber() || ch == QLatin1Char('.') || ch == QLatin1Char('_')
           || ch == QLatin1Char('%') || ch == QLatin1Char('+') || ch == QLatin1Char('-');
}

bool isWordSuffixChar(QChar ch)
{
    return ch.isLetterOrNumber() || ch == QLatin1Char('_');
}

domain::AssetKind kindFromString(const QString &s)
{
    if (s == QLatin1String("video"))
        return domain::AssetKind::Video;
    if (s == QLatin1String("audio"))
        return domain::AssetKind::Audio;
    return domain::AssetKind::Image;
}

}  // namespace

QString PromptTagParser::kindPrefix(domain::AssetKind kind)
{
    switch (kind) {
    case domain::AssetKind::Image:
        return QStringLiteral("image");
    case domain::AssetKind::Video:
        return QStringLiteral("video");
    case domain::AssetKind::Audio:
        return QStringLiteral("audio");
    }
    return QStringLiteral("image");
}

QString PromptTagParser::formatTag(domain::AssetKind kind, int number)
{
    return QStringLiteral("@%1%2").arg(kindPrefix(kind)).arg(number);
}

int PromptTagParser::parseTagNumber(const QString &tag, domain::AssetKind *outKind)
{
    static const QRegularExpression re(QStringLiteral("^@(image|video|audio)([1-9][0-9]*)$"));
    const QRegularExpressionMatch m = re.match(tag);
    if (!m.hasMatch())
        return 0;
    if (outKind)
        *outKind = kindFromString(m.captured(1));
    return m.captured(2).toInt();
}

QList<TagMatch> PromptTagParser::findTags(const QString &prompt)
{
    static const QRegularExpression re(QStringLiteral("@(image|video|audio)([1-9][0-9]*)"));
    QList<TagMatch> matches;
    auto it = re.globalMatch(prompt);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const int start = static_cast<int>(m.capturedStart(0));
        const int length = static_cast<int>(m.capturedLength(0));
        const int end = start + length;

        if (start > 0 && isEmailPrefixChar(prompt.at(start - 1)))
            continue;
        if (end < prompt.size() && isWordSuffixChar(prompt.at(end)))
            continue;

        TagMatch tm;
        tm.start = start;
        tm.length = length;
        tm.tag = m.captured(0);
        tm.kind = kindFromString(m.captured(1));
        tm.number = m.captured(2).toInt();
        matches.append(std::move(tm));
    }
    return matches;
}

QStringList PromptTagParser::findBrokenTags(const QString &prompt, const QSet<QString> &attachedTags)
{
    QStringList broken;
    QSet<QString> seen;
    const QList<TagMatch> matches = findTags(prompt);
    for (const auto &m : matches) {
        if (!attachedTags.contains(m.tag) && !seen.contains(m.tag)) {
            seen.insert(m.tag);
            broken.append(m.tag);
        }
    }
    return broken;
}

QString PromptTagParser::removeTagReferences(const QString &prompt, const QString &tagToRemove)
{
    const QList<TagMatch> matches = findTags(prompt);
    QString result = prompt;
    for (int i = matches.size() - 1; i >= 0; --i) {
        const TagMatch &m = matches.at(i);
        if (m.tag != tagToRemove)
            continue;
        result.remove(m.start, m.length);
        // Collapse double horizontal spaces left by removing an inline token.
        if (m.start > 0 && m.start < result.size()
            && result.at(m.start - 1) == QLatin1Char(' ')
            && result.at(m.start) == QLatin1Char(' ')) {
            result.remove(m.start, 1);
        }
    }
    return result.trimmed();
}

QString PromptTagParser::replaceTagReferences(
    const QString &prompt,
    const QString &oldTag,
    const QString &newTag)
{
    const QList<TagMatch> matches = findTags(prompt);
    QString result = prompt;
    for (int i = matches.size() - 1; i >= 0; --i) {
        const TagMatch &m = matches.at(i);
        if (m.tag == oldTag)
            result.replace(m.start, m.length, newTag);
    }
    return result;
}

QString PromptTagParser::rewriteTagsAfterRemoval(
    const QString &prompt,
    const QSet<QString> &removedTags,
    const QMap<QString, QString> &oldToNewTag)
{
    if (prompt.isEmpty() || (removedTags.isEmpty() && oldToNewTag.isEmpty()))
        return prompt;

    const QList<TagMatch> matches = findTags(prompt);
    QString result = prompt;
    bool removedAny = false;
    for (int i = matches.size() - 1; i >= 0; --i) {
        const TagMatch &m = matches.at(i);
        if (removedTags.contains(m.tag)) {
            removedAny = true;
            result.remove(m.start, m.length);
            if (m.start > 0 && m.start < result.size()
                && result.at(m.start - 1) == QLatin1Char(' ')
                && result.at(m.start) == QLatin1Char(' ')) {
                result.remove(m.start, 1);
            }
        } else {
            const auto it = oldToNewTag.constFind(m.tag);
            if (it != oldToNewTag.constEnd() && it.value() != m.tag)
                result.replace(m.start, m.length, it.value());
        }
    }
    return removedAny ? result.trimmed() : result;
}

AutocompleteContext PromptTagParser::detectAutocomplete(const QString &prompt, int cursorPos)
{
    AutocompleteContext ctx;
    if (cursorPos < 0 || cursorPos > prompt.size())
        return ctx;

    int pos = cursorPos - 1;
    while (pos >= 0) {
        const QChar ch = prompt.at(pos);
        if (ch.isSpace())
            return ctx;
        if (ch == QLatin1Char('@')) {
            if (pos > 0 && isEmailPrefixChar(prompt.at(pos - 1)))
                return ctx;
            ctx.active = true;
            ctx.triggerPos = pos;
            ctx.prefix = prompt.mid(pos + 1, cursorPos - pos - 1);
            return ctx;
        }
        --pos;
    }
    return ctx;
}

DenseRewriteResult PromptTagParser::buildDenseTagCopy(
    const QString &prompt,
    const QList<domain::Binding> &bindings)
{
    DenseRewriteResult out;
    QMap<domain::AssetKind, int> counters;
    for (const auto &b : bindings) {
        domain::AssetKind kind = domain::AssetKind::Image;
        if (parseTagNumber(b.tag, &kind) <= 0)
            continue;
        if (out.oldToDenseTag.contains(b.tag))
            continue;
        const int next = counters.value(kind, 0) + 1;
        counters.insert(kind, next);
        out.oldToDenseTag.insert(b.tag, formatTag(kind, next));
    }

    const QList<TagMatch> matches = findTags(prompt);
    QString rewritten = prompt;
    for (int i = matches.size() - 1; i >= 0; --i) {
        const TagMatch &m = matches.at(i);
        const auto it = out.oldToDenseTag.constFind(m.tag);
        if (it != out.oldToDenseTag.constEnd())
            rewritten.replace(m.start, m.length, it.value());
    }
    out.rewrittenPrompt = std::move(rewritten);
    return out;
}

}  // namespace gladmediagen::presentation
