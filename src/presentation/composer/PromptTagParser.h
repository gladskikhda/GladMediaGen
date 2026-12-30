#pragma once

#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>

#include "domain/MediaTypes.h"

namespace gladmediagen::presentation {

struct TagMatch {
    int start = 0;
    int length = 0;
    QString tag;
    domain::AssetKind kind = domain::AssetKind::Image;
    int number = 0;
};

struct AutocompleteContext {
    bool active = false;
    int triggerPos = -1;
    QString prefix;
};

struct DenseRewriteResult {
    QString rewrittenPrompt;
    QMap<QString, QString> oldToDenseTag;
};

class PromptTagParser {
public:
    static QString kindPrefix(domain::AssetKind kind);
    static QString formatTag(domain::AssetKind kind, int number);
    static int parseTagNumber(const QString &tag, domain::AssetKind *outKind = nullptr);

    static QList<TagMatch> findTags(const QString &prompt);
    static QStringList findBrokenTags(const QString &prompt, const QSet<QString> &attachedTags);
    static QString removeTagReferences(const QString &prompt, const QString &tagToRemove);
    static QString replaceTagReferences(const QString &prompt, const QString &oldTag, const QString &newTag);
    static QString rewriteTagsAfterRemoval(
        const QString &prompt,
        const QSet<QString> &removedTags,
        const QMap<QString, QString> &oldToNewTag);
    static AutocompleteContext detectAutocomplete(const QString &prompt, int cursorPos);
    static DenseRewriteResult buildDenseTagCopy(const QString &prompt, const QList<domain::Binding> &bindings);
};

}  // namespace gladmediagen::presentation
