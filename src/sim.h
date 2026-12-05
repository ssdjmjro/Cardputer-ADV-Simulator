// WAVE OS simulator - state shared between the window (main thread) and the firmware threads
#pragma once
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <stdint.h>

namespace sim {
// ---- power state shown by the window
enum Power { RUNNING, LIGHT_SLEEP, DEEP_SLEEP, REBOOTING };
extern std::atomic<int> power;

// ---- input from the window
void keyEvent(int x, int y, bool down);          // a key on the 4 x 14 matrix
bool popKeyEvent(int& x, int& y, bool& down);
bool keyEventsPending();
void setG0(bool down);
bool g0Down();
extern std::atomic<uint32_t> g0Presses;          // counts presses so short clicks are never missed

// ---- motion sensor
void shake();
void setTilt(float x, float y);                  // target tilt in g (-1..1)
void accel(float& x, float& y, float& z);

// ---- wakeups (sleep waits here)
extern std::mutex wakeMx;
extern std::condition_variable wakeCv;
void notifyWake();

// ---- misc
extern int argc;
extern char** argv;
std::string exeDir();
std::string sdRoot();                            // the virtual SD card folder
std::string dataDir();                           // simulator-only state (clock, NVS)
[[noreturn]] void reboot(const char* resetReason, const char* wakeCause);
void startFirmware();                            // runs setup() + loop() on the "loopTask" thread
void startIO();                                  // stdin test commands only
uint32_t cpuMHz();
void audioInit();
void audioClose();
extern std::atomic<int> audioLevel;              // last output peak 0..32767 (for the speaker glow)
bool takeScreenshotRequest(std::string& path);   // stdin "!shot <file>" (testing)
void nfcTag(const char* kind);                   // simulated PN532: "ntag", "classic", "none" (no tag) or "off" (no module)
}  // namespace sim
