// Cardputer ADV simulator - "any firmware" mode: runs a real .bin in the Espressif QEMU (ESP32-S3) with the
// Cardputer ADV board added (screen, keyboard, SD card image, G0). The window shows the emulated screen and
// sends your keys to the emulated keyboard chip, through a shared memory file.
#include "emu.h"
#include "sim.h"
#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>

namespace emu {
static constexpr int W = 135, H = 240;
struct Shm {  // must match hw/misc/cardputer.c
  uint32_t magic;
  volatile uint32_t frame, backlight, flags;
  uint16_t fb[W * H];
  volatile uint32_t kw, kr;
  volatile uint8_t keys[256];
  volatile uint32_t g0;
  volatile uint32_t alive;
};
static Shm* shm = nullptr;
static std::string shmPath, flashPath, sdPath, qemuPath, binPath;
static pid_t child = -1;
bool active = false;

static bool readFile(const std::string& p, std::vector<uint8_t>& out) {
  FILE* f = fopen(p.c_str(), "rb");
  if (!f) return false;
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  out.resize(n > 0 ? n : 0);
  size_t r = n > 0 ? fread(out.data(), 1, n, f) : 0;
  fclose(f);
  return r == out.size();
}
static bool fileExists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }
static time_t mtime(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 ? st.st_mtime : 0; }

// A full image (bootloader at 0, partition table at 0x8000) is used as it is; an app-only .bin gets
// WAVE OS's bootloader + 8 MB partition table around it. Either way the result is padded to 8 MB.
static bool makeFlash(std::string& err) {
  std::vector<uint8_t> bin;
  if (!readFile(binPath, bin) || bin.size() < 64) { err = "can't read " + binPath; return false; }
  if (bin[0] != 0xE9) { err = "not an ESP32 firmware image (no 0xE9 header)"; return false; }
  bool full = bin.size() > 0x8002 && bin[0x8000] == 0xAA && bin[0x8001] == 0x50;
  size_t size = 8u << 20;
  if (bin.size() > size) size = 16u << 20;
  std::vector<uint8_t> img(size, 0xFF);
  if (full) {
    memcpy(img.data(), bin.data(), std::min(bin.size(), size));
  } else {
    std::string a = sim::exeDir() + "/assets/esp32s3/";
    std::vector<uint8_t> boot, part, otad;
    if (!readFile(a + "bootloader.bin", boot) || !readFile(a + "partitions.bin", part) || !readFile(a + "boot_app0.bin", otad)) {
      err = "missing assets/esp32s3 (bootloader, partitions, boot_app0)"; return false;
    }
    if (bin.size() > 0x330000) { err = "app is bigger than the 3.2 MB app partition"; return false; }
    memcpy(img.data(), boot.data(), boot.size());
    memcpy(img.data() + 0x8000, part.data(), part.size());
    memcpy(img.data() + 0xE000, otad.data(), otad.size());
    memcpy(img.data() + 0x10000, bin.data(), bin.size());
  }
  FILE* f = fopen(flashPath.c_str(), "wb");
  if (!f) { err = "can't write " + flashPath; return false; }
  fwrite(img.data(), 1, img.size(), f);
  fclose(f);
  printf("[emu] flash image %s (%s, %zu MB)\n", flashPath.c_str(), full ? "full image" : "app + WAVE OS bootloader", size >> 20);
  return true;
}

static bool makeSd(std::string& err) {
  if (fileExists(sdPath)) return true;
  // a 256 MB FAT32 card image (sparse file)
  std::string cmd = "truncate -s 256M '" + sdPath + "' && (mkfs.fat -F 32 -n CARDPUTER '" + sdPath + "' || /usr/sbin/mkfs.fat -F 32 -n CARDPUTER '" + sdPath + "') > /dev/null";
  if (system(cmd.c_str()) != 0) { err = "can't make the SD image (needs mkfs.fat / dosfstools)"; unlink(sdPath.c_str()); return false; }
  printf("[emu] made a new 256 MB SD card image: %s\n", sdPath.c_str());
  return true;
}

static std::string findQemu() {
  if (const char* e = getenv("CARDPUTER_QEMU")) return e;
  std::string c[] = {sim::exeDir() + "/qemu/qemu-system-xtensa", std::string(getenv("HOME") ? getenv("HOME") : "") + "/esp-qemu/build/qemu-system-xtensa"};
  for (auto& p : c) if (access(p.c_str(), X_OK) == 0) return p;
  return "";
}

static void spawn() {
  if (shm) { shm->kw = shm->kr = 0; shm->frame = 0; shm->flags = 0; memset((void*)shm->fb, 0, sizeof(shm->fb)); }
  child = fork();
  if (child == 0) {
    prctl(PR_SET_PDEATHSIG, SIGTERM);  // the emulator ends with the window
    int nul = open("/dev/null", O_RDONLY);  // the window keeps stdin (test commands); the emulator only prints
    if (nul >= 0) { dup2(nul, 0); close(nul); }
    setenv("CARDPUTER", "1", 1);
    setenv("CARDPUTER_SHM", shmPath.c_str(), 1);
    std::string drv = "file=" + flashPath + ",if=mtd,format=raw";
    std::string sd = "file=" + sdPath + ",if=sd,format=raw";
    std::string dir = qemuPath.substr(0, qemuPath.rfind('/'));  // the ESP32-S3 ROM image sits next to it
    bool romHere = access((dir + "/esp32s3_rev0_rom.bin").c_str(), R_OK) == 0;
    execl(qemuPath.c_str(), qemuPath.c_str(), romHere ? "-L" : "-display", romHere ? dir.c_str() : "none", "-display", "none", "-machine", "esp32s3", "-drive", drv.c_str(), "-drive", sd.c_str(),
          "-serial", "file:/dev/stdout", "-monitor", "none", (char*)nullptr);
    perror("[emu] can't start the emulator");
    _exit(127);
  }
}

bool start(const char* bin, const char* sd, std::string& err) {
  binPath = bin;
  qemuPath = findQemu();
  if (qemuPath.empty()) { err = "emulator not found: build it with tools/build_qemu.sh (or set CARDPUTER_QEMU)"; return false; }
  std::string base = binPath.substr(binPath.rfind('/') + 1);
  mkdir(sim::dataDir().c_str(), 0755);
  flashPath = sim::dataDir() + "/flash-" + base;
  // keep the emulated flash (NVS, saved settings) unless the .bin is newer
  if (!fileExists(flashPath) || mtime(binPath) > mtime(flashPath)) { if (!makeFlash(err)) return false; }
  sdPath = sd && *sd ? sd : sim::exeDir() + "/sdcard.img";
  if (!makeSd(err)) return false;
  shmPath = "/dev/shm/cardputer-emu-" + std::to_string(getpid());
  int fd = open(shmPath.c_str(), O_RDWR | O_CREAT | O_TRUNC, 0600);
  if (fd < 0 || ftruncate(fd, 128 * 1024) != 0) { err = "can't make " + shmPath; return false; }
  shm = (Shm*)mmap(nullptr, sizeof(Shm), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  close(fd);
  if (shm == MAP_FAILED) { shm = nullptr; err = "mmap failed"; return false; }
  spawn();
  active = true;
  atexit(stop);
  printf("[emu] running %s in %s (SD card image: %s)\n", bin, qemuPath.c_str(), sdPath.c_str());
  return true;
}

void restart() {
  if (child > 0) { kill(child, SIGTERM); waitpid(child, nullptr, 0); }
  spawn();
}

void stop() {
  if (child > 0) { kill(child, SIGTERM); waitpid(child, nullptr, 0); child = -1; }
  if (!shmPath.empty()) unlink(shmPath.c_str());
}

bool running() {
  if (child <= 0) return false;
  int st;
  return waitpid(child, &st, WNOHANG) == 0;
}

const uint16_t* frame(bool& on, uint32_t& frames) {
  if (!shm || shm->magic != 0x43415244u) { on = false; frames = 0; return nullptr; }
  on = shm->flags & 1;
  frames = shm->frame;
  return shm->fb;
}

void pumpInput() {
  if (!shm) return;
  int x, y; bool down;
  while (sim::popKeyEvent(x, y, down)) {
    shm->keys[shm->kw % 256] = (uint8_t)(x | (y << 4) | (down ? 0x80 : 0));
    __sync_synchronize();
    shm->kw++;
  }
  shm->g0 = sim::g0Down();
  shm->alive++;
}

std::string name() { return binPath.substr(binPath.rfind('/') + 1); }
std::string sdImage() { return sdPath; }
}  // namespace emu
