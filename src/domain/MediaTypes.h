#pragma once

#include <QString>
#include <QtGlobal>
#include <optional>

#include "domain/Ids.h"

namespace gladmediagen::domain {

enum class AssetKind {
    Image,
    Video,
    Audio,
};

enum class InputRole {
    Reference,
    FirstFrame,
    LastFrame,
    SourceVideo,
    SourceAudio,
};

struct Asset {
    AssetId id;
    AssetKind kind = AssetKind::Image;
    QString relPath;
    QString originalName;
    QString mime;
    qint64 bytes = 0;
    QString sha256;
    std::optional<qint64> durationMs;
};

struct Binding {
    QString tag;
    AssetId assetId;
    InputRole role = InputRole::Reference;
};

struct Output {
    OutputId id;
    QString relPath;
    QString mime;
    qint64 bytes = 0;
    QString sha256;
};

}  // namespace gladmediagen::domain
