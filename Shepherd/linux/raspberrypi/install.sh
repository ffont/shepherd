#!/usr/bin/env bash
#
# Sets up a Raspberry Pi (64-bit Raspberry Pi OS, Pi 4 or 5) to run Shepherd headless: the Push is the UI, the sound
# goes to the default ALSA device (or the one chosen on the Push: Setup > Audio). Run it as the user that will run
# Shepherd, from the folder of the Linux arm64 build (Shepherd and SoundFonts), or give that folder:
#
#   ./install.sh [<folder of the build>]
#
# It installs the libraries Shepherd needs, the udev rule of the Push's display, real-time priority for the audio
# group, and a systemd service that starts Shepherd at boot (systemctl status/stop/start shepherd; its log:
# journalctl -u shepherd -f). Sessions and settings are in ~/Documents/Shepherd.

set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_DIR="$(cd "${1:-$SCRIPT_DIR}" && pwd)"
[[ -x "$APP_DIR/Shepherd" ]] || { echo "No Shepherd binary in $APP_DIR" >&2; exit 1; }
USER_NAME="$(id -un)"

echo "==> Libraries"
sudo apt-get update -qq
sudo apt-get install -y -qq libasound2 libfreetype6 libfontconfig1 libcurl4 libx11-6 libxext6 libxrandr2 \
    libxinerama1 libxcursor1 libxrender1 libgl1 fonts-dejavu-core > /dev/null

echo "==> The Push's display (udev) and real-time audio"
sudo install -m 644 "$SCRIPT_DIR/50-ableton-push.rules" /etc/udev/rules.d/
sudo udevadm control --reload-rules && sudo udevadm trigger
sudo usermod -aG audio "$USER_NAME"
printf '@audio - rtprio 95\n@audio - memlock unlimited\n' | sudo tee /etc/security/limits.d/90-shepherd-audio.conf > /dev/null

echo "==> Service (starts at boot)"
sed -e "s|@USER@|$USER_NAME|" -e "s|@DIR@|$APP_DIR|" "$SCRIPT_DIR/shepherd.service" | sudo tee /etc/systemd/system/shepherd.service > /dev/null
sudo systemctl daemon-reload
sudo systemctl enable --now shepherd
echo "    Started. Log: journalctl -u shepherd -f"
