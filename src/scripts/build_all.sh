#!/usr/bin/env bash
# ============================================================================
#  FuruiFrench - build on the current Unix host.
#
#    Linux  -> bin_linux/FuruiFrench-linux-x86_64.AppImage
#    macOS  -> bin_macos/FuruiFrench-macos-x86_64.zip
#
#  Options are forwarded to the platform script:
#    --qt <dir>  --clean  --no-deploy  --no-appimage / --no-zip
# ============================================================================
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

case "$(uname -s)" in
    Linux)
        exec bash "$ROOT/src/scripts/build_linux.sh" "$@"
        ;;
    Darwin)
        exec bash "$ROOT/src/scripts/build_macos.sh" "$@"
        ;;
    *)
        echo "[error] unsupported host: $(uname -s). Use build_windows.bat on Windows."
        exit 1
        ;;
esac
