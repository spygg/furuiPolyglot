#!/usr/bin/env bash
# ============================================================================
#  FuruiFrench - Linux desktop build (Qt 6 / CMake / Ninja)
#
#  Output:
#    bin_linux/FuruiFrench-linux-x86_64.AppImage   (default, self-contained)
#    bin_linux/FuruiFrench                         (--no-appimage, needs Qt at runtime)
#
#  Options:
#    --qt <dir>       Qt kit prefix (default: $QT_ROOT_DIR, then ~/Qt/6.11.1/gcc_64)
#    --debug          Debug build
#    --clean          remove the build directory first
#    --no-appimage    build a plain binary instead of an AppImage
#    --no-deploy      build only, do not run linuxdeploy
#
#  The AppImage step mirrors .github/workflows/release.yml: linuxdeploy +
#  linuxdeploy-plugin-qt + appimagetool, unpacked locally because CI runners
#  have no FUSE. The tools are cached in build-linux/.tools and reused.
# ============================================================================
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$ROOT/build-linux"
BIN="$ROOT/bin_linux"
CFG="Release"
DO_APPIMAGE=1
DO_DEPLOY=1
DO_CLEAN=0
QT_PREFIX="${QT_ROOT_DIR:-}"

while [ $# -gt 0 ]; do
    case "$1" in
        --qt)          shift; QT_PREFIX="${1:-}";;
        --debug)       CFG="Debug";;
        --clean)       DO_CLEAN=1;;
        --no-appimage) DO_APPIMAGE=0;;
        --no-deploy)   DO_DEPLOY=0; DO_APPIMAGE=0;;
        -h|--help)
            sed -n '2,22p' "${BASH_SOURCE[0]}"; exit 0;;
        *) echo "[error] unknown option: $1"; exit 2;;
    esac
    shift
done

# --------------------------------------------------------------------- Qt ---
if [ -n "$QT_PREFIX" ] && [ ! -x "$QT_PREFIX/bin/qmake" ]; then
    QT_PREFIX=""
fi
if [ -z "$QT_PREFIX" ]; then
    for candidate in \
        "$HOME/Qt/6.11.1/gcc_64" \
        "/opt/Qt/6.11.1/gcc_64" \
        "$HOME/Qt/6.10.1/gcc_64" \
        "/usr/lib/qt6"; do
        if [ -x "$candidate/bin/qmake" ]; then QT_PREFIX="$candidate"; break; fi
    done
fi
[ -n "$QT_PREFIX" ] || {
    echo "[error] Qt kit not found. Pass --qt <dir> (e.g. ~/Qt/6.11.1/gcc_64)."
    exit 1
}
echo "[qt]    $QT_PREFIX"

# ------------------------------------------------------------------ clean ---
if [ "$DO_CLEAN" = "1" ] && [ -d "$BUILD" ]; then
    echo "[clean] removing $BUILD"
    rm -rf "$BUILD"
fi

# -------------------------------------------------------------- configure ---
echo
echo "[cmake] configure ($CFG)"
cmake -S "$ROOT" -B "$BUILD" -G Ninja \
    -DCMAKE_BUILD_TYPE="$CFG" \
    -DCMAKE_PREFIX_PATH="$QT_PREFIX"

echo
echo "[cmake] build"
cmake --build "$BUILD" --parallel

EXE="$BUILD/src/FuruiFrench"
[ -x "$EXE" ] || EXE="$BUILD/FuruiFrench"
[ -x "$EXE" ] || { echo "[error] FuruiFrench binary not found under $BUILD"; exit 1; }
echo "[exe]   $EXE"

mkdir -p "$BIN"

if [ "$DO_DEPLOY" = "0" ]; then
    cp -f "$EXE" "$BIN/FuruiFrench"
    echo "[done] build only: $BIN/FuruiFrench"
    exit 0
fi

if [ "$DO_APPIMAGE" = "0" ]; then
    cp -f "$EXE" "$BIN/FuruiFrench"
    echo
    echo "=================================================================="
    echo " Binary ready: $BIN/FuruiFrench"
    echo " It still needs the Qt runtime from $QT_PREFIX (LD_LIBRARY_PATH)."
    echo " Re-run without --no-appimage to get a self-contained AppImage."
    echo "=================================================================="
    exit 0
fi

# ------------------------------------------------------- linuxdeploy tools ---
TOOLS="$BUILD/.tools"
mkdir -p "$TOOLS"
cd "$TOOLS"

fetch_tool() {   # $1 = url, $2 = local file name
    [ -s "$2" ] && return 0
    echo "[fetch] $2"
    if command -v wget >/dev/null 2>&1; then
        wget -q --tries=5 --retry-connrefused --waitretry=3 --timeout=30 -O "$2" "$1"
    else
        curl -fL --retry 5 --retry-delay 3 --max-time 120 -o "$2" "$1"
    fi
}

fetch_tool "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage" \
           "linuxdeploy-x86_64.AppImage"
fetch_tool "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20240109-1/linuxdeploy-plugin-qt-x86_64.AppImage" \
           "linuxdeploy-plugin-qt-x86_64.AppImage"
fetch_tool "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage" \
           "appimagetool-x86_64.AppImage"

for f in linuxdeploy-x86_64.AppImage linuxdeploy-plugin-qt-x86_64.AppImage appimagetool-x86_64.AppImage; do
    [ -s "$f" ] || { echo "[error] could not download $f (no network?)"; exit 1; }
done

chmod +x ./*.AppImage
# Runners and minimal desktops usually have no FUSE: unpack every tool and run
# its AppRun, exactly like the CI deploy step does.
for f in linuxdeploy-x86_64.AppImage linuxdeploy-plugin-qt-x86_64.AppImage appimagetool-x86_64.AppImage; do
    d="${f%.AppImage}.dir"
    if [ ! -d "$d" ]; then
        ./"$f" --appimage-extract >/dev/null
        mv squashfs-root "$d"
    fi
done
# linuxdeploy picks up *-plugin-*.AppImage from the cwd and executes it (needs
# FUSE); move the archives away and expose the unpacked binaries via PATH.
mkdir -p "$TOOLS/archives"
mv -f ./*.AppImage "$TOOLS/archives/" 2>/dev/null || true
cp -f linuxdeploy-plugin-qt-x86_64.dir/AppRun linuxdeploy-plugin-qt-x86_64.dir/linuxdeploy-plugin-qt
cp -f appimagetool-x86_64.dir/AppRun appimagetool-x86_64.dir/appimagetool
chmod +x linuxdeploy-x86_64.dir/AppRun linuxdeploy-plugin-qt-x86_64.dir/linuxdeploy-plugin-qt appimagetool-x86_64.dir/appimagetool
export PATH="$TOOLS/linuxdeploy-plugin-qt-x86_64.dir:$TOOLS/appimagetool-x86_64.dir:$PATH"

# ------------------------------------------------------------- AppDir/AppImage ---
WORK="$BUILD/appimage"
rm -rf "$WORK"
mkdir -p "$WORK/AppDir/usr/share/applications" "$WORK/AppDir/usr/share/icons/hicolor/256x256/apps"
cat > "$WORK/AppDir/usr/share/applications/FuruiFrench.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=FuruiFrench
Comment=Learn French: news, TV, radio, graded reading and vocabulary
Exec=FuruiFrench
Icon=FuruiFrench
Categories=Education;AudioVideo;
EOF

ICON="$ROOT/src/platform/icons/app-256.png"
if [ -f "$ICON" ]; then
    cp -f "$ICON" "$WORK/AppDir/usr/share/icons/hicolor/256x256/apps/FuruiFrench.png"
fi

export QMAKE="$QT_PREFIX/bin/qmake"
export QML_SOURCES_PATHS="$ROOT/src/ui/qml"

cd "$WORK"
"$TOOLS/linuxdeploy-x86_64.dir/AppRun" --appdir AppDir \
    --executable "$EXE" \
    --desktop-file AppDir/usr/share/applications/FuruiFrench.desktop \
    --icon-file "$WORK/AppDir/usr/share/icons/hicolor/256x256/apps/FuruiFrench.png" \
    --plugin qt --output appimage

APPIMAGE="$(ls -1 ./*.AppImage 2>/dev/null | head -1)"
[ -n "$APPIMAGE" ] || { echo "[error] linuxdeploy did not produce an AppImage"; exit 1; }
mv -f "$APPIMAGE" "$BIN/FuruiFrench-linux-x86_64.AppImage"
chmod +x "$BIN/FuruiFrench-linux-x86_64.AppImage"

echo
echo "=================================================================="
echo " AppImage ready: $BIN/FuruiFrench-linux-x86_64.AppImage"
echo "=================================================================="
