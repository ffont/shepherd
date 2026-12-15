#!/usr/bin/env bash
#
# Builds the Linux version of Shepherd (standalone app) in Release mode and packages it in a zip file in dist/. Used by
# the GitHub Actions release workflow and by build_in_docker.sh. Needs the packages listed in linux/dependencies.txt.
#
# Environment variables: BUILD_DIR (default build-linux-<arch>), DIST_DIR (default dist), CMAKE_ARGS (e.g.
# -DSHEPHERD_FREESOUND_API_KEY=...).

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
ARCH="$(uname -m)"
[[ "$ARCH" == "aarch64" ]] && ARCH="arm64"
BUILD_DIR="${BUILD_DIR:-$PROJECT_DIR/build-linux-$ARCH}"
DIST_DIR="${DIST_DIR:-$PROJECT_DIR/dist}"
VERSION=$(sed -n 's/^project(Shepherd VERSION \([0-9.]*\).*/\1/p' "$PROJECT_DIR/CMakeLists.txt")

echo "==> Configuring Shepherd $VERSION ($ARCH)"
# shellcheck disable=SC2086
cmake -S "$PROJECT_DIR" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release ${CMAKE_ARGS:-}

echo "==> Building"
cmake --build "$BUILD_DIR" --target Shepherd

echo "==> Packaging"
APP="$BUILD_DIR/Shepherd_artefacts/Release/Shepherd"
[[ -f "$APP" ]] || { echo "Missing build: $APP" >&2; exit 1; }
mkdir -p "$DIST_DIR"
ZIP="$DIST_DIR/Shepherd-$VERSION-linux-$ARCH.zip"
rm -f "$ZIP"
(cd "$(dirname "$APP")" && zip -qry "$ZIP" "$(basename "$APP")" SoundFonts)  # (SoundFonts: the SoundFont Player's)
zip -qj "$ZIP" "$SCRIPT_DIR"/raspberrypi/*  # Headless setup (a Raspberry Pi: install.sh)
(cd "$DIST_DIR" && sha256sum "$(basename "$ZIP")" > "Shepherd-$VERSION-linux-$ARCH-SHA256.txt")
echo "    $(basename "$ZIP")"
