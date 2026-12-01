#!/bin/sh
# WAVE OS simulator launcher (used by the desktop icon): rebuilds if the firmware changed, then starts.
cd "$(dirname "$(readlink -f "$0")")" || exit 1
if ! make -s waveos-sim sdcard/.demo > build.log 2>&1; then
  notify-send -i "$PWD/assets/icon.png" "WAVE OS simulator" "Build failed - see $PWD/build.log" 2>/dev/null
  exit 1
fi
exec ./waveos-sim "$@"
