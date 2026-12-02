#!/bin/sh
# Build the ESP32-S3 emulator used by "any firmware" mode: Espressif's QEMU + the Cardputer ADV board
# (qemu/cardputer-adv.patch). Needs: git, gcc, python3, ninja, and the dev packages
#   sudo apt install libglib2.0-dev libpixman-1-dev libgcrypt20-dev ninja-build
# Result: qemu/qemu-system-xtensa next to waveos-sim.
set -e
SIM="$(cd "$(dirname "$0")/.." && pwd)"
SRC="${ESP_QEMU_SRC:-$HOME/esp-qemu}"
REV=093b0c343e5457f16ead57d89cf2a75361cf3acf   # the esp-develop commit the patch was made against
if [ ! -d "$SRC/.git" ]; then
  git clone https://github.com/espressif/qemu.git "$SRC"
fi
cd "$SRC"
if ! grep -q cardputer hw/xtensa/esp32s3.c 2>/dev/null; then
  git fetch origin "$REV" 2>/dev/null || true
  git checkout -q "$REV" 2>/dev/null || echo "(could not check out $REV, trying the patch on the current tree)"
  git apply "$SIM/qemu/cardputer-adv.patch"
fi
mkdir -p build && cd build
[ -f build.ninja ] || ../configure --target-list=xtensa-softmmu --enable-gcrypt --disable-sdl --disable-gtk --disable-vnc \
  --disable-slirp --disable-docs --disable-tools --disable-capstone --disable-werror --disable-user --disable-libudev \
  --disable-curl --disable-gnutls --disable-nettle --disable-strip
ninja qemu-system-xtensa
mkdir -p "$SIM/qemu"
cp qemu-system-xtensa "$SIM/qemu/qemu-system-xtensa"
cp ../pc-bios/esp32s3*.bin "$SIM/qemu/"
echo "Built: $SIM/qemu/qemu-system-xtensa"
