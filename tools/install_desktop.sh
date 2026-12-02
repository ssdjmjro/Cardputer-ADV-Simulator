#!/bin/sh
# Add the WAVE OS simulator to the app menu and the desktop.
set -e
SIM="$(cd "$(dirname "$0")/.." && pwd)"
APPS="$HOME/.local/share/applications"
ICONS="$HOME/.local/share/icons/hicolor/256x256/apps"
DESK="$(xdg-user-dir DESKTOP 2>/dev/null || echo "$HOME/Desktop")"
mkdir -p "$APPS" "$ICONS" "$DESK"
cp "$SIM/assets/icon.png" "$ICONS/waveos-sim.png"
cat > "$APPS/waveos-sim.desktop" <<EOD
[Desktop Entry]
Version=1.5
Type=Application
Name=WAVE OS Simulator
GenericName=Cardputer ADV simulator
Comment=Runs the WAVE OS firmware on a virtual M5Stack Cardputer ADV
Exec=$SIM/launch.sh
Path=$SIM
Icon=waveos-sim
Terminal=false
StartupNotify=true
StartupWMClass=waveos-sim
Categories=Development;Emulator;
Keywords=Cardputer;M5Stack;ESP32;Firmware;Simulator;
EOD
chmod +x "$APPS/waveos-sim.desktop"
cat > "$APPS/cardputer-emu.desktop" <<EOD
[Desktop Entry]
Version=1.5
Type=Application
Name=Cardputer ADV Emulator
GenericName=Run any Cardputer ADV firmware (.bin)
Comment=Runs a Cardputer ADV .bin in an emulated ESP32-S3 with an SD card image
Exec=$SIM/run_bin.sh %f
Path=$SIM
Icon=waveos-sim
Terminal=false
StartupNotify=true
StartupWMClass=waveos-sim
MimeType=application/octet-stream;
Categories=Development;Emulator;
EOD
chmod +x "$APPS/cardputer-emu.desktop"
cp "$APPS/cardputer-emu.desktop" "$DESK/Cardputer ADV Emulator.desktop"
chmod +x "$DESK/Cardputer ADV Emulator.desktop"
gio set "$DESK/Cardputer ADV Emulator.desktop" metadata::trusted true 2>/dev/null || true
cp "$APPS/waveos-sim.desktop" "$DESK/WAVE OS Simulator.desktop"
chmod +x "$DESK/WAVE OS Simulator.desktop"
gio set "$DESK/WAVE OS Simulator.desktop" metadata::trusted true 2>/dev/null || true
command -v update-desktop-database >/dev/null && update-desktop-database "$APPS" 2>/dev/null || true
command -v kbuildsycoca6 >/dev/null && kbuildsycoca6 >/dev/null 2>&1 || command -v kbuildsycoca5 >/dev/null && kbuildsycoca5 >/dev/null 2>&1 || true
echo "Added: $DESK/WAVE OS Simulator.desktop (and the app menu)"
