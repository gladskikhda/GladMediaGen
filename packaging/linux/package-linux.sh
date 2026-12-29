#!/usr/bin/env bash
# Build a portable Linux archive for GladMediaGen (Release + Qt Multimedia plugins).
# Run on a Linux host (e.g. Ubuntu 24.04) with Qt 6.10.3 installed.
#
# Usage:
#   packaging/linux/package-linux.sh [--qt-prefix PATH] [--build-dir PATH] [--out-dir PATH]

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
QT_PREFIX="${QT_PREFIX:-}"
BUILD_DIR="$REPO_ROOT/build/linux-release"
OUT_DIR="$REPO_ROOT/dist/linux"
JOBS="$(nproc 2>/dev/null || echo 4)"

while [[ $# -gt 0 ]]; do
    case "$1" in
        --qt-prefix) QT_PREFIX="$2"; shift 2 ;;
        --build-dir) BUILD_DIR="$2"; shift 2 ;;
        --out-dir)   OUT_DIR="$2"; shift 2 ;;
        -j)          JOBS="$2"; shift 2 ;;
        -h|--help)   sed -n '2,7p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *)           echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done

VERSION="$(sed -nE 's/^[[:space:]]*VERSION[[:space:]]+([0-9]+\.[0-9]+\.[0-9]+).*/\1/p' "$REPO_ROOT/CMakeLists.txt" | head -n 1)"
VERSION="${VERSION:-0.1.0}"
ARCH="$(uname -m)"

CMAKE_ARGS=(-S "$REPO_ROOT" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF)
if [[ -n "$QT_PREFIX" ]]; then
    CMAKE_ARGS+=(-DCMAKE_PREFIX_PATH="$QT_PREFIX")
fi

cmake "${CMAKE_ARGS[@]}"
cmake --build "$BUILD_DIR" --target gladmediagen -j "$JOBS"

STAGE="$OUT_DIR/gladmediagen-${VERSION}-linux-${ARCH}"
rm -rf "$STAGE"
mkdir -p "$STAGE/bin" "$STAGE/share/applications" "$STAGE/share/licenses"

cp "$BUILD_DIR/bin/gladmediagen" "$STAGE/bin/gladmediagen"
cp "$REPO_ROOT/LICENSE" "$STAGE/share/licenses/LICENSE"
cp "$REPO_ROOT/THIRD_PARTY_NOTICES.md" "$STAGE/share/licenses/THIRD_PARTY_NOTICES.md"

cat > "$STAGE/share/applications/org.gladmediagen.app.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=GladMediaGen
Comment=Local desktop studio for cloud image and video generation
Exec=gladmediagen
Terminal=false
Categories=Graphics;AudioVideo;
EOF

# Bundle Qt libraries, QML imports, and plugins (including multimedia) when QT_PREFIX is available.
if [[ -n "$QT_PREFIX" && -d "$QT_PREFIX" ]]; then
    mkdir -p "$STAGE/lib" "$STAGE/plugins" "$STAGE/qml"
    for dir in plugins/platforms plugins/multimedia plugins/imageformats plugins/tls; do
        if [[ -d "$QT_PREFIX/$dir" ]]; then
            mkdir -p "$STAGE/$(dirname "$dir")"
            cp -a "$QT_PREFIX/$dir" "$STAGE/$dir"
        fi
    done
    cp -a "$QT_PREFIX/qml/QtQuick" "$QT_PREFIX/qml/QtMultimedia" "$STAGE/qml/" 2>/dev/null || true
    cp -a "$QT_PREFIX"/lib/libQt6*.so* "$STAGE/lib/" 2>/dev/null || true
    cat > "$STAGE/qt.conf" <<'EOF'
[Paths]
Plugins = plugins
QmlImports = qml
EOF
    cat > "$STAGE/gladmediagen.sh" <<'EOF'
#!/usr/bin/env bash
HERE="$(cd "$(dirname "$0")" && pwd)"
export LD_LIBRARY_PATH="$HERE/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$HERE/plugins"
export QML_IMPORT_PATH="$HERE/qml"
exec "$HERE/bin/gladmediagen" "$@"
EOF
    chmod +x "$STAGE/gladmediagen.sh"
fi

ARCHIVE="$OUT_DIR/GladMediaGen-${VERSION}-linux-${ARCH}.tar.gz"
rm -f "$ARCHIVE"
tar -C "$OUT_DIR" -czf "$ARCHIVE" "$(basename "$STAGE")"
echo "==> Linux package ready: $ARCHIVE"
