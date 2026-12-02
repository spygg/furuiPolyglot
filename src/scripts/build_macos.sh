#!/usr/bin/env bash
# ============================================================================
#  FuruiFrench - macOS desktop build (Qt 6 / CMake / Ninja / macdeployqt)
#
#  Output:
#    bin_macos/FuruiFrench.app                       (deployed bundle)
#    bin_macos/FuruiFrench-macos-x86_64.zip          (zipped app, Release)
#
#  Options:
#    --qt <dir>    Qt kit prefix (default: $QT_ROOT_DIR, then ~/Qt/6.11.1/macos)
#    --debug       Debug build
#    --clean       remove the build directory first
#    --no-zip      keep the .app folder, skip the zip
#    --no-deploy   build only, do not run macdeployqt
# ============================================================================
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$ROOT/build-macos"
BIN="$ROOT/bin_macos"
CFG="Release"
DO_ZIP=1
DO_DEPLOY=1
DO_CLEAN=0
QT_PREFIX="${QT_ROOT_DIR:-}"

while [ $# -gt 0 ]; do
    case "$1" in
        --qt)        shift; QT_PREFIX="${1:-}";;
        --debug)     CFG="Debug";;
        --clean)     DO_CLEAN=1;;
        --no-zip)    DO_ZIP=0;;
        --no-deploy) DO_DEPLOY=0;;
        -h|--help)   sed -n '2,16p' "${BASH_SOURCE[0]}"; exit 0;;
        *) echo "[error] unknown option: $1"; exit 2;;
    esac
    shift
done

if [ -n "$QT_PREFIX" ] && [ ! -x "$QT_PREFIX/bin/qmake" ]; then
    QT_PREFIX=""
fi
if [ -z "$QT_PREFIX" ]; then
    for candidate in \
        "$HOME/Qt/6.11.1/macos" \
        "/opt/Qt/6.11.1/macos" \
        "$HOME/Qt/6.10.1/macos"; do
        if [ -x "$candidate/bin/qmake" ]; then QT_PREFIX="$candidate"; break; fi
    done
fi
[ -n "$QT_PREFIX" ] || {
    echo "[error] Qt kit not found. Pass --qt <dir> (e.g. ~/Qt/6.11.1/macos)."
    exit 1
}
echo "[qt]    $QT_PREFIX"

if [ "$DO_CLEAN" = "1" ] && [ -d "$BUILD" ]; then
    echo "[clean] removing $BUILD"
    rm -rf "$BUILD"
fi

echo
echo "[cmake] configure ($CFG)"
cmake -S "$ROOT" -B "$BUILD" -G Ninja \
    -DCMAKE_BUILD_TYPE="$CFG" \
    -DCMAKE_PREFIX_PATH="$QT_PREFIX"

echo
echo "[cmake] build"
cmake --build "$BUILD" --parallel

APP="$BUILD/src/FuruiFrench.app"
[ -d "$APP" ] || APP="$BUILD/FuruiFrench.app"
[ -d "$APP" ] || { echo "[error] FuruiFrench.app not found under $BUILD"; exit 1; }
echo "[app]   $APP"

mkdir -p "$BIN"
rm -rf "$BIN/FuruiFrench.app"
cp -R "$APP" "$BIN/FuruiFrench.app"

if [ "$DO_DEPLOY" = "1" ]; then
    echo
    echo "[deploy] macdeployqt"
    # QML lives in the qrc; -qmldir is what makes macdeployqt copy the QtQuick
    # modules and the QML plugins into the bundle.
    macdeployqt "$BIN/FuruiFrench.app" -qmldir="$ROOT/src/ui/qml" -verbose=1
    [ -d "$BIN/FuruiFrench.app/Contents/Frameworks" ] || {
        echo "[error] macdeployqt did not populate Contents/Frameworks"; exit 1;
    }
fi

if [ "$DO_ZIP" = "1" ]; then
    echo
    echo "[zip]   packaging"
    rm -f "$BIN/FuruiFrench-macos-x86_64.zip"
    ditto -c -k --sequesterRsrc --keepParent "$BIN/FuruiFrench.app" \
        "$BIN/FuruiFrench-macos-x86_64.zip"
fi

echo
echo "=================================================================="
echo " App ready: $BIN/FuruiFrench.app"
[ "$DO_ZIP" = "1" ] && echo " Package  : $BIN/FuruiFrench-macos-x86_64.zip"
echo "=================================================================="
