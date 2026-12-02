#!/bin/sh
# Pick a Cardputer ADV firmware (.bin) and an SD card image, then run it in the emulator (desktop icon).
cd "$(dirname "$(readlink -f "$0")")" || exit 1
make -s waveos-sim > build.log 2>&1 || { notify-send "Cardputer emulator" "Build failed - see $PWD/build.log" 2>/dev/null; exit 1; }
BIN="$1"
if [ -z "$BIN" ]; then
  if command -v kdialog >/dev/null; then BIN=$(kdialog --title "Run a Cardputer ADV firmware" --getopenfilename "$HOME" "*.bin|Firmware (*.bin)")
  elif command -v zenity >/dev/null; then BIN=$(zenity --file-selection --title="Run a Cardputer ADV firmware" --file-filter="*.bin")
  fi
fi
[ -n "$BIN" ] || exit 0
SD="${2:-$PWD/sdcard.img}"
exec ./waveos-sim "$BIN" --sd "$SD"
