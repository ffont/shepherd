#!/usr/bin/env bash
#
# Builds the iPad app (signed for development, as build_ios.sh --device does) and serves it over the tailnet for an
# over-the-air install, for an iPad that is not connected to this Mac or on its network.
#
# Usage:
#   TEAM_ID=ABCDE12345 ./ota_ios.sh        Builds the Release app for devices, packs it as an .ipa and serves it
#   ./ota_ios.sh --no-build                Serves the app built last (build-ios, or BUILD_DIR), without building
#   ./ota_ios.sh --ipa FILE                Serves an .ipa made before
#   ./ota_ios.sh --port N                  Serves from local port N (default 8766)
#
# On the iPad, with Tailscale on, open https://<this Mac's tailnet name>/ in Safari and tap Install. The iPad must be
# among the devices of the team's development profiles (it is once the app has been run on it from Xcode or with
# build_ios.sh --device --install), and the tailnet needs MagicDNS and HTTPS certificates on (admin console > DNS);
# the first `tailscale serve` may print a link to allow Serve. Ctrl+C stops serving and removes the Serve entry
# (HTTPS, port 443: one such script at a time). The Push display driver comes with the app (turn it on in the iPad's
# Settings the first time).

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${BUILD_DIR:-$SCRIPT_DIR/build-ios}"
FOLDER="$BUILD_DIR/ota"
BUILD=1
IPA=""
PORT=8766

while [[ $# -gt 0 ]]; do
    case "$1" in
        --no-build) BUILD=0 ;;
        --ipa)      IPA="${2:?--ipa needs a file}"; BUILD=0; shift ;;
        --port)     PORT="${2:?--port needs a number}"; shift ;;
        -h|--help)  sed -n '2,19p' "$0"; exit 0 ;;
        *) echo "Unknown option: $1" >&2; exit 2 ;;
    esac
    shift
done

TS=$(command -v tailscale || echo /Applications/Tailscale.app/Contents/MacOS/Tailscale)
[[ -x "$TS" ]] || { echo "The Tailscale command line tool was not found." >&2; exit 1; }
HOST=$("$TS" status --json | python3 -c 'import json, sys; print(json.load(sys.stdin)["Self"]["DNSName"].rstrip("."))')
[[ -n "$HOST" ]] || { echo "This Mac's tailnet name is unknown: is Tailscale up, with MagicDNS on?" >&2; exit 1; }

if [[ $BUILD -eq 1 ]]; then
    [[ -n "${TEAM_ID:-}" ]] || { echo "TEAM_ID is required to build for devices" >&2; exit 1; }
    BUILD_DIR="$BUILD_DIR" "$SCRIPT_DIR/build_ios.sh" --device
fi
mkdir -p "$FOLDER"
if [[ -z "$IPA" ]]; then
    APP="$BUILD_DIR/Shepherd_artefacts/Release/Shepherd.app"
    [[ -d "$APP" ]] || { echo "No app at $APP: build it first (without --no-build)" >&2; exit 1; }
    echo "==> Packing $APP"
    rm -rf "$FOLDER/Payload" "$FOLDER/Shepherd.ipa"
    mkdir "$FOLDER/Payload"
    ditto "$APP" "$FOLDER/Payload/Shepherd.app"
    (cd "$FOLDER" && zip -qry Shepherd.ipa Payload)
    rm -rf "$FOLDER/Payload"
    IPA="$FOLDER/Shepherd.ipa"
fi
[[ -f "$IPA" ]] || { echo "No such file: $IPA" >&2; exit 1; }

# The app's identifier and version, from the .ipa's Info.plist
TEMPORARY=$(mktemp -d)
unzip -q -o "$IPA" 'Payload/*.app/Info.plist' -d "$TEMPORARY"
PLIST=$(ls "$TEMPORARY"/Payload/*.app/Info.plist | head -1)
value() { /usr/libexec/PlistBuddy -c "Print :$1" "$PLIST" 2>/dev/null || true; }
IDENTIFIER=$(value CFBundleIdentifier)
VERSION=$(value CFBundleShortVersionString)
rm -rf "$TEMPORARY"
COMMIT=$(git -C "$SCRIPT_DIR" rev-parse --short HEAD)
[[ -z "$(git -C "$SCRIPT_DIR" status --porcelain)" ]] || COMMIT+="+"  # Uncommitted changes

# Names with the time in them, so the iPad never installs a build it has cached
SERVE="$FOLDER/serve"
rm -rf "$SERVE"
mkdir -p "$SERVE"
STAMP=$(date +%Y%m%d%H%M%S)
cp "$IPA" "$SERVE/Shepherd-$STAMP.ipa"
cat > "$SERVE/manifest-$STAMP.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>items</key>
    <array>
        <dict>
            <key>assets</key>
            <array>
                <dict>
                    <key>kind</key><string>software-package</string>
                    <key>url</key><string>https://$HOST/Shepherd-$STAMP.ipa</string>
                </dict>
            </array>
            <key>metadata</key>
            <dict>
                <key>bundle-identifier</key><string>$IDENTIFIER</string>
                <key>bundle-version</key><string>$VERSION</string>
                <key>kind</key><string>software</string>
                <key>title</key><string>Shepherd</string>
            </dict>
        </dict>
    </array>
</dict>
</plist>
EOF
cat > "$SERVE/index.html" <<EOF
<!DOCTYPE html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Install Shepherd</title>
<style>body{font:18px -apple-system,sans-serif;text-align:center;padding:3em}
a{display:inline-block;padding:.8em 1.6em;background:#f08000;color:#fff;border-radius:12px;text-decoration:none}</style>
</head><body>
<h1>Shepherd</h1>
<p>Version $VERSION ($COMMIT) &middot; built $(date -r "$IPA" '+%-d %B %Y, %H:%M')</p>
<p><a href="itms-services://?action=download-manifest&amp;url=https://$HOST/manifest-$STAMP.plist">Install</a></p>
</body></html>
EOF

stop() {
    echo
    echo "==> Stopping; removing the Serve entry"
    "$TS" serve --https=443 off >/dev/null 2>&1 || true
}
trap stop EXIT
"$TS" serve --bg --https=443 "http://127.0.0.1:$PORT"

echo
echo "  Shepherd $VERSION ($COMMIT)  [$IDENTIFIER]"
echo "  On the iPad, with Tailscale on, open https://$HOST/ in Safari and tap Install."
echo "  Ctrl+C to stop."
echo
python3 -m http.server "$PORT" --bind 127.0.0.1 --directory "$SERVE"
