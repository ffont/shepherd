#!/usr/bin/env bash
#
# Builds the Windows version of Shepherd (standalone app, x64) in Release mode with Visual Studio and packages it in a
# zip file in dist/. Runs in Git Bash (used by the GitHub Actions release workflow). Needs Visual Studio 2022 (C++
# workload), CMake and 7-Zip.
#
# Environment variables: BUILD_DIR (default build-windows), DIST_DIR (default dist), CMAKE_ARGS (e.g.
# -DSHEPHERD_FREESOUND_API_KEY=...).

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$PROJECT_DIR/build-windows}"
DIST_DIR="${DIST_DIR:-$PROJECT_DIR/dist}"
VERSION=$(sed -n 's/^project(Shepherd VERSION \([0-9.]*\).*/\1/p' "$PROJECT_DIR/CMakeLists.txt")
ARCH="x64"

echo "==> Configuring Shepherd $VERSION (Windows $ARCH)"
# shellcheck disable=SC2086
cmake -S "$PROJECT_DIR" -B "$BUILD_DIR" -G "Visual Studio 17 2022" -A x64 ${CMAKE_ARGS:-}

echo "==> Building"
cmake --build "$BUILD_DIR" --config Release --parallel --target Shepherd

echo "==> Packaging"
APP="$BUILD_DIR/Shepherd_artefacts/Release/Shepherd.exe"
[[ -f "$APP" ]] || { echo "Missing build: $APP" >&2; exit 1; }
mkdir -p "$DIST_DIR"
ZIP="$DIST_DIR/Shepherd-$VERSION-windows-$ARCH.zip"
rm -f "$ZIP"
(cd "$(dirname "$APP")" && 7z a -tzip -bso0 -bsp0 "$ZIP" "$(basename "$APP")" SoundFonts)  # (SoundFonts: the SoundFont Player's)
(cd "$DIST_DIR" && sha256sum "$(basename "$ZIP")" > "Shepherd-$VERSION-windows-$ARCH-SHA256.txt")
echo "    $(basename "$ZIP")"
