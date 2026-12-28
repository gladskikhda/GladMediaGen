#pragma once

#include <QString>

namespace gladmediagen::domain {

// Checks by canonical path components that candidatePath lies inside (or equals) rootPath.
// Resolves existing symlinks and walks up to the nearest existing ancestor for non-existent paths.
// Rejects ".." traversal and symlink/junction escapes outside rootPath.
bool isPathWithinRoot(const QString &rootPath, const QString &candidatePath);

// Checks whether dirPath itself or any entry inside it is a symlink pointing outside rootPath.
// Returns true if an escape or unreadable symlink is detected.
bool containsSymlinkEscape(const QString &rootPath, const QString &dirPath);

// Returns true if id/segment is a single safe filename component (no separators, ".", "..", NUL).
bool isSafePathSegment(const QString &segment);

// Produces a safe short directory name with an id suffix (no path separators, no "..").
QString makeSafeDirName(const QString &title, const QString &id);

}  // namespace gladmediagen::domain
