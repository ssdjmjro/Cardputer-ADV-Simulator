# WAVE OS simulator (Cardputer ADV)

Runs the **real WAVE OS firmware source** (`../WaveOS`) on a Linux PC, inside a drawn Cardputer ADV:
same screen pixels (the real M5GFX library), same apps, same sounds (the real MP3 / FLAC / AAC decoders),
same keyboard layout. Good for showing the firmware off, trying changes without flashing, and screenshots.

```
git clone https://github.com/ssdjmjro/WaveOS.git
cd WaveOS
git clone https://github.com/ssdjmjro/Cardputer-ADV-Simulator.git sim
cd sim
make run          # first build takes ~30 s; also puts 3 demo songs on the virtual SD card
```

The simulator builds the firmware from `../WaveOS` (the sketch folder next to it). To use another
copy: `make FW=/path/to/WaveOS/WaveOS run`.

`make desktop` adds a **WAVE OS Simulator** icon to the desktop and the app menu (it rebuilds
automatically when the firmware changed, then starts).

Needs `g++`, `python3` and the SDL2 runtime (`libsdl2-2.0-0`, already installed on most desktops).
SDL2 headers (zlib license, see `third_party/SDL2/COPYRIGHT.txt`) are included in `third_party/`, so no root / dev packages are needed. The M5GFX and
ESP8266Audio libraries are taken from `~/Arduino/libraries` (override with `make LIBS_DIR=...`).

## Run any Cardputer ADV firmware (.bin)

The **Cardputer ADV Emulator** desktop icon (or `./waveos-sim firmware.bin [--sd card.img]`) runs a real
compiled firmware in an emulated ESP32-S3: Espressif's QEMU plus a Cardputer ADV board added by this
project (`qemu/cardputer-adv.patch`):

- **screen**: ST7789 on the shared SPI bus (with DMA), and the ID read M5GFX uses to recognise the board
- **keyboard**: the TCA8418 keyboard chip on I2C, with its interrupt line (your PC keys / mouse as usual)
- **SD card**: a FAT32 **image file** (`sdcard.img`, 256 MB, made on first run) on SPI; add files with
  `mcopy -i sdcard.img song.mp3 ::/music/` or mount it
- **G0** button, GPIO pull-ups / open-drain, the ADC calibration, both I2C controllers
- the firmware's flash (settings, NVS) is kept in `.simstate/flash-<name>.bin` until the .bin changes
- a full merged image (bootloader at 0x0) is used as is; an app-only .bin gets a bootloader + 8 MB
  partition table around it

Not emulated (yet): sound, microphone, Wi-Fi / Bluetooth, USB serial (UART0 output is printed in the
terminal), the backlight dimming. Build the emulator once with `tools/build_qemu.sh` (needs
`libglib2.0-dev libpixman-1-dev libgcrypt20-dev ninja-build`).

## Controls

| PC | Cardputer |
|---|---|
| letters, digits, symbols, Space, Tab, Enter, Shift, Ctrl, Alt | same key |
| Esc | `` ` `` (back / escape) |
| arrow keys | Fn + `;` `.` `,` `/` |
| Backspace / Delete | del / Fn + del |
| Caps Lock, Right Ctrl, Right Alt | Fn (hold) |
| Left Win, Menu | opt |
| F1, or click **BTN 0** on the StampS3A | G0 button (also wakes it from deep sleep) |
| F5 | shake (shake-to-shuffle, pet, ...) |
| F6 F7 F8 F9 (hold) | tilt left / right / forward / back (LEVEL, SAND tilt, ...) |
| F10 / F11 / F12 | side panel / fullscreen / screenshot (`screenshots/`) |
| mouse | click keys on the device; fn / shift / ctrl / alt / opt stay held until the next key |

The device is drawn to scale from the Cardputer ADV front (84 x 54 mm), so its 1.14" screen is small; the
side panel shows a zoomed copy. The window can be resized; the screen stays sharp at any size.

## What is simulated

- **SD card** = the `sdcard/` folder (case-insensitive like FAT). Drop music into `sdcard/music/`.
  Use another folder with `WAVEOS_SD=/path/to/folder ./waveos-sim`, e.g. a copy of your real card.
- **Sleep**: Fn+L / auto sleep turns the screen off until a key is pressed; deep sleep waits for G0
  (F1) and then restarts the firmware, like the device.
- **Watchdog**: if the main loop hangs for 15 s the firmware restarts, like the device.
- **Clock**: starts at PC time; setting it in CLOCK only changes the simulator's clock.
- **Microphone** (WAVE OS 2 MIC apps, Pixel Pet `V`): the PC's default recording device. For tests,
  `WAVEOS_SIM_MICTONE=110 ./waveos-sim` feeds a 110 Hz plucked-string tone instead.
- **Motion sensor**: flat on a desk, plus F5 / F6-F9.
- **Battery**: a steady ~4.1 V.
- Not simulated: IR (sending does nothing, nothing is received) and the GPIO pins (METER reads nothing connected).

Serial output (the `[mem]`, `[perf]` logs) goes to the terminal, and typed lines go to the firmware's
serial dev commands. Lines starting with `!` are for scripts: `!key Up 120`, `!shot file.png`
(`!shot ...win...png` saves the whole window), `!btn 1..4` (G0, shake, photo, reset).

## How it works

`shim/` holds small PC versions of the Arduino / ESP-IDF / FreeRTOS / M5Cardputer APIs the firmware
uses (tasks are threads, the speaker is an SDL audio queue, the display is an M5GFX sprite in memory).
`src/main.cpp` draws the device and copies the display memory to the window ~60 times a second.
`tools/ino2cpp.py` adds the function prototypes the Arduino builder would add to `WaveOS.ino`.
The firmware itself is compiled unchanged.
