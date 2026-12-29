#pragma once

#include <QList>
#include <QString>
#include <QtGlobal>

#include "domain/MediaTypes.h"

namespace gladmediagen::benchmark {

struct Demo4ImageRef {
    domain::Asset asset;
    QString absPath;
};

struct Demo4Summary {
    QString dataDir;
    QString mainProjectId;
    QString mainChatId;
    QString draftChatId;
    QString archiveProjectId;
    int totalEntries = 0;
    int distinctImageOutputs = 0;
    int videoOutputs = 0;
    qint64 buildElapsedMs = 0;
    QList<Demo4ImageRef> distinctImages;
};

// Generates a realistic Demo 4 workspace (1000 history entries, 100 distinct
// PNG thumbnails, video cards, failed/paused/unknown/partial states, multiple
// Cyrillic+space projects/chats, and a secondary chat with an attachment draft).
Demo4Summary buildDemo4Workspace(
    const QString &dataDir,
    const QString &videoFixturePath = {},
    int totalEntries = 1000,
    int distinctImages = 100);

}  // namespace gladmediagen::benchmark
