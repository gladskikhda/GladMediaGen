#include "domain/workspace/PathSafety.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QStringList>

namespace gladmediagen::domain {

namespace {

QStringList splitNormalizedComponents(const QString &path)
{
    const QString cleaned = QDir::cleanPath(QDir::fromNativeSeparators(path));
    return cleaned.split(QLatin1Char('/'), Qt::SkipEmptyParts);
}

bool hasComponentPrefix(const QStringList &rootParts, const QStringList &candidateParts)
{
    if (candidateParts.size() < rootParts.size())
        return false;
    for (int i = 0; i < rootParts.size(); ++i) {
#ifdef Q_OS_WIN
        if (rootParts[i].compare(candidateParts[i], Qt::CaseInsensitive) != 0)
            return false;
#else
        if (rootParts[i] != candidateParts[i])
            return false;
#endif
    }
    return true;
}

QString resolveCanonicalOrAncestor(const QString &path)
{
    if (path.isEmpty())
        return {};

    const QString absPath = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    QFileInfo directInfo(absPath);
    if (directInfo.exists() || directInfo.isSymLink()) {
        const QString canonical = directInfo.canonicalFilePath();
        return canonical.isEmpty() ? QString() : canonical;
    }

    QStringList trailing;
    QString current = absPath;
    while (true) {
        const QFileInfo info(current);
        if (info.exists() || info.isSymLink()) {
            const QString canonicalBase = info.canonicalFilePath();
            if (canonicalBase.isEmpty())
                return {};
            QString combined = canonicalBase;
            for (int i = trailing.size() - 1; i >= 0; --i)
                combined = QDir(combined).filePath(trailing[i]);
            return QDir::cleanPath(combined);
        }
        const QString name = info.fileName();
        const QString parent = info.absolutePath();
        if (parent == current || name.isEmpty())
            return {};
        trailing.append(name);
        current = parent;
    }
}

}  // namespace

bool isSafePathSegment(const QString &segment)
{
    if (segment.isEmpty() || segment == QLatin1String(".") || segment == QLatin1String(".."))
        return false;
    for (const QChar ch : segment) {
        if (ch == QLatin1Char('/') || ch == QLatin1Char('\\') || ch == QLatin1Char('\0'))
            return false;
    }
    return true;
}

bool isPathWithinRoot(const QString &rootPath, const QString &candidatePath)
{
    if (rootPath.isEmpty() || candidatePath.isEmpty())
        return false;

    const QString canonicalRoot = QFileInfo(rootPath).canonicalFilePath();
    if (canonicalRoot.isEmpty())
        return false;

    const QString normalizedInput = QDir::fromNativeSeparators(candidatePath);
    if (normalizedInput.contains(QLatin1Char('\0')))
        return false;

    // Reject explicit ".." path segments even before resolution when candidate is relative.
    if (QDir::isRelativePath(candidatePath)) {
        const QStringList rawParts = normalizedInput.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        if (rawParts.contains(QStringLiteral("..")))
            return false;
    }

    const QString resolvedCandidate = resolveCanonicalOrAncestor(
        QDir::isRelativePath(candidatePath) ? QDir(canonicalRoot).filePath(candidatePath)
                                            : candidatePath);
    if (resolvedCandidate.isEmpty())
        return false;

    const QStringList rootParts = splitNormalizedComponents(canonicalRoot);
    const QStringList candidateParts = splitNormalizedComponents(resolvedCandidate);
    return hasComponentPrefix(rootParts, candidateParts);
}

bool containsSymlinkEscape(const QString &rootPath, const QString &dirPath)
{
    const QFileInfo rootInfo(rootPath);
    const QString canonicalRoot = rootInfo.canonicalFilePath();
    if (canonicalRoot.isEmpty())
        return true;

    const QFileInfo dirInfo(dirPath);
    if (dirInfo.isSymLink()) {
        const QString target = dirInfo.symLinkTarget();
        if (target.isEmpty() || !isPathWithinRoot(canonicalRoot, target))
            return true;
    }

    if (!isPathWithinRoot(canonicalRoot, dirPath))
        return true;

    if (!dirInfo.isDir())
        return false;

    QDirIterator it(
        dirPath,
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
        QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QFileInfo entry = it.fileInfo();
        if (entry.isSymLink()) {
            const QString target = entry.symLinkTarget();
            if (target.isEmpty() || !isPathWithinRoot(canonicalRoot, target))
                return true;
        }
    }
    return false;
}

QString makeSafeDirName(const QString &title, const QString &id)
{
    QString base;
    base.reserve(title.size());
    for (const QChar ch : title) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('-') || ch == QLatin1Char('_')) {
            base.append(ch);
        } else if (ch.isSpace()) {
            if (!base.isEmpty() && base.back() != QLatin1Char('-'))
                base.append(QLatin1Char('-'));
        }
    }
    while (base.startsWith(QLatin1Char('-')) || base.startsWith(QLatin1Char('.')))
        base.remove(0, 1);
    while (base.endsWith(QLatin1Char('-')) || base.endsWith(QLatin1Char('.')))
        base.chop(1);

    if (base.size() > 32)
        base.truncate(32);
    while (base.endsWith(QLatin1Char('-')))
        base.chop(1);

    if (base.isEmpty())
        base = QStringLiteral("item");

    QString safeId;
    for (const QChar ch : id) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('-') || ch == QLatin1Char('_'))
            safeId.append(ch);
    }
    if (safeId.size() > 12)
        safeId = safeId.right(12);
    if (safeId.isEmpty())
        safeId = QStringLiteral("0");

    return QStringLiteral("%1-%2").arg(base, safeId);
}

}  // namespace gladmediagen::domain
