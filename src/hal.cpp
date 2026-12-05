// WAVE OS simulator - Arduino core, FreeRTOS, ESP-IDF bits (time, sleep, watchdog, reset), GPIO
#include <Arduino.h>
#include <esp_system.h>
#include <esp_sleep.h>
#include <esp_task_wdt.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <IRremote.hpp>
#include "sim.h"
#include <chrono>
#include <deque>
#include <random>
#include <thread>
#include <vector>
#include <poll.h>
#include <errno.h>
#include <unistd.h>
#include <limits.h>
#include <sys/stat.h>

using Clock = std::chrono::steady_clock;
static const Clock::time_point t0 = Clock::now();

uint32_t millis() { return (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count(); }
uint32_t micros() { return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - t0).count(); }
void delay(uint32_t ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void delayMicroseconds(uint32_t us) { if (us > 50) std::this_thread::sleep_for(std::chrono::microseconds(us)); }
void yield() { std::this_thread::yield(); }

static std::mt19937 rng(std::random_device{}());
static std::mutex rngMx;
uint32_t esp_random() { std::lock_guard<std::mutex> l(rngMx); return rng(); }
long random(long mx) { return mx <= 0 ? 0 : (long)(esp_random() % (uint32_t)mx); }
long random(long mn, long mx) { return mx <= mn ? mn : mn + random(mx - mn); }
void randomSeed(unsigned long s) { std::lock_guard<std::mutex> l(rngMx); if (s) rng.seed(s); }
long map(long x, long a, long b, long c, long d) { return b == a ? c : (x - a) * (d - c) / (b - a) + c; }

// ------------------------------------------------------------------ GPIO: nothing is wired to the pins
static uint8_t pull[64];  // 1 up, 2 down
static uint8_t outLevel[64];
void pinMode(uint8_t p, uint8_t m) { if (p < 64) pull[p] = m == INPUT_PULLUP ? 1 : m == INPUT_PULLDOWN ? 2 : 0; }
void digitalWrite(uint8_t p, uint8_t v) { if (p < 64) outLevel[p] = v; }
int digitalRead(uint8_t p) { return p == 0 ? !sim::g0Down() : (p < 64 && pull[p] == 1); }
uint16_t analogRead(uint8_t p) { return random(0, 30); }
uint32_t analogReadMilliVolts(uint8_t p) {
  if (p < 64 && pull[p] == 1) return 3300 - random(0, 8);
  return random(0, 25);  // floating input: a little noise
}
void analogSetPinAttenuation(uint8_t, int) {}
void attachInterrupt(uint8_t, void (*)(), int) {}
void attachInterruptArg(uint8_t, void (*)(void*), void*, int) {}
void detachInterrupt(uint8_t) {}
esp_err_t gpio_pullup_en(gpio_num_t g) { if (g >= 0 && g < 64) pull[g] = 1; return ESP_OK; }
esp_err_t gpio_pullup_dis(gpio_num_t g) { if (g >= 0 && g < 64 && pull[g] == 1) pull[g] = 0; return ESP_OK; }
esp_err_t gpio_pulldown_en(gpio_num_t g) { if (g >= 0 && g < 64) pull[g] = 2; return ESP_OK; }
esp_err_t gpio_pulldown_dis(gpio_num_t g) { if (g >= 0 && g < 64 && pull[g] == 2) pull[g] = 0; return ESP_OK; }
int gpio_get_level(gpio_num_t g) { return g == 0 ? !sim::g0Down() : (g >= 0 && g < 64 && pull[g] == 1); }
esp_err_t rtc_gpio_pullup_en(gpio_num_t g) { return gpio_pullup_en(g); }
esp_err_t rtc_gpio_pullup_dis(gpio_num_t g) { return gpio_pullup_dis(g); }
esp_err_t rtc_gpio_pulldown_en(gpio_num_t g) { return gpio_pulldown_en(g); }
esp_err_t rtc_gpio_pulldown_dis(gpio_num_t g) { return gpio_pulldown_dis(g); }

static std::atomic<uint32_t> cpuFreq{240};
bool setCpuFrequencyMhz(uint32_t m) { cpuFreq = m; return true; }
uint32_t getCpuFrequencyMhz() { return cpuFreq; }
uint32_t sim::cpuMHz() { return cpuFreq; }
float temperatureRead() { return 41.5f; }
void* ps_malloc(size_t n) { return malloc(n); }
void* ps_calloc(size_t n, size_t s) { return calloc(n, s); }

// ------------------------------------------------------------------ IR (no hardware)
IRsend IrSender;
IRrecv IrReceiver;
const char* getProtocolString(decode_type_t p) {
  static const char* n[] = {"UNKNOWN", "PulseWidth", "PulseDistance", "Apple", "Denon", "JVC", "LG", "LG2", "NEC", "NEC2",
                            "Onkyo", "Panasonic", "Kaseikyo", "Kaseikyo_Denon", "Kaseikyo_Sharp", "Kaseikyo_JVC",
                            "Kaseikyo_Mitsubishi", "RC5", "RC6", "RC6A", "Samsung", "SamsungLG", "Samsung48", "Sharp",
                            "Sony", "Bang&Olufsen", "BoseWave", "Lego", "MagiQuest", "Whynter", "FAST"};
  return (unsigned)p < sizeof(n) / sizeof(n[0]) ? n[p] : "UNKNOWN";
}

// ------------------------------------------------------------------ Serial = this terminal (stdin works too)
HWCDC Serial;
static std::mutex outMx;
size_t HWCDC::write(uint8_t c) { std::lock_guard<std::mutex> l(outMx); fputc(c, stdout); if (c == '\n') fflush(stdout); return 1; }
size_t HWCDC::write(const uint8_t* b, size_t n) { std::lock_guard<std::mutex> l(outMx); fwrite(b, 1, n, stdout); fflush(stdout); return n; }
void HWCDC::flush() { std::lock_guard<std::mutex> l(outMx); fflush(stdout); }
static std::mutex inMx;
static std::deque<uint8_t> inBuf;
static std::deque<std::string> shotReq;
static void stdinThread() {
  // lines starting with "!" are simulator commands, everything else goes to the firmware (dev commands)
  std::string line;
  for (;;) {
    int c = getchar();
    if (c == EOF) {
      if (getenv("WAVEOS_SIM_DEBUGIO")) fprintf(stderr, "[io] EOF feof=%d err=%d\n", feof(stdin), errno);
      if (feof(stdin)) return;      // really closed
      clearerr(stdin);              // EAGAIN: stdin was made non-blocking (the emulator's stdio): try again
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
      continue;
    }
    line += (char)c;
    if (c != '\n') continue;
    if (getenv("WAVEOS_SIM_DEBUGIO")) fprintf(stderr, "[io] line %s", line.c_str());
    std::lock_guard<std::mutex> l(inMx);
    if (line.rfind("!shot ", 0) == 0 || line.rfind("!key ", 0) == 0 || line.rfind("!btn ", 0) == 0) { std::string p = line.substr(line[1] == 's' ? 6 : 1); while (!p.empty() && isspace((uint8_t)p.back())) p.pop_back(); shotReq.push_back(p); }
    else if (line.rfind("!nfc ", 0) == 0) { std::string v = line.substr(5); while (!v.empty() && isspace((uint8_t)v.back())) v.pop_back(); sim::nfcTag(v.c_str()); }
    else for (char ch : line) inBuf.push_back((uint8_t)ch);
    line.clear();
  }
}
bool sim::takeScreenshotRequest(std::string& p) {
  std::lock_guard<std::mutex> l(inMx);
  if (shotReq.empty()) return false;
  p = shotReq.front(); shotReq.pop_front(); return true;
}
int HWCDC::available() { std::lock_guard<std::mutex> l(inMx); return inBuf.size(); }
int HWCDC::read() { std::lock_guard<std::mutex> l(inMx); if (inBuf.empty()) return -1; int c = inBuf.front(); inBuf.pop_front(); return c; }

// ------------------------------------------------------------------ ESP
EspClass ESP;
uint32_t EspClass::getFreeHeap() { return 182000 + random(0, 900); }
uint32_t EspClass::getMinFreeHeap() { return 151000; }
uint32_t EspClass::getMaxAllocHeap() { return 110580; }
void EspClass::restart() { esp_restart(); }
void esp_restart() { sim::reboot("sw", nullptr); }
esp_reset_reason_t esp_reset_reason() {
  const char* r = getenv("WAVEOS_SIM_RESET");
  if (!r) return ESP_RST_POWERON;
  std::string s = r;
  return s == "sw" ? ESP_RST_SW : s == "wdt" ? ESP_RST_TASK_WDT : s == "deepsleep" ? ESP_RST_DEEPSLEEP : ESP_RST_POWERON;
}

// ------------------------------------------------------------------ the device clock (PC time + offset)
static std::atomic<long long> clockOffset{0};
static void loadClock() {
  FILE* f = fopen((sim::dataDir() + "/rtc.txt").c_str(), "r");
  long long o = 0;
  if (f) { if (fscanf(f, "%lld", &o) == 1) clockOffset = o; fclose(f); }
}
time_t simTime(time_t* t) {
  time_t v = ::time(nullptr) + (time_t)clockOffset.load();
  if (t) *t = v;
  return v;
}
int simSetTimeOfDay(const struct timeval* tv, const void*) {
  if (!tv) return -1;
  clockOffset = (long long)tv->tv_sec - (long long)::time(nullptr);
  FILE* f = fopen((sim::dataDir() + "/rtc.txt").c_str(), "w");
  if (f) { fprintf(f, "%lld\n", (long long)clockOffset.load()); fclose(f); }
  return 0;
}

// ------------------------------------------------------------------ FreeRTOS on std::thread
struct SimTask { std::thread::id id; std::string name; };
struct TaskExit {};
static thread_local SimTask* curTask = nullptr;
TaskHandle_t loopTaskHandle = nullptr;
bool loopTaskWDTEnabled = false;

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char* name, uint32_t, void* arg, UBaseType_t, TaskHandle_t* out, BaseType_t) {
  SimTask* t = new SimTask{std::thread::id(), name ? name : "task"};
  std::thread th([t, fn, arg] {
    curTask = t;
    try { fn(arg); } catch (TaskExit&) {}
  });
  t->id = th.get_id();
  th.detach();
  if (out) *out = t;
  return pdPASS;
}
BaseType_t xTaskCreate(TaskFunction_t fn, const char* name, uint32_t st, void* arg, UBaseType_t pr, TaskHandle_t* out) {
  return xTaskCreatePinnedToCore(fn, name, st, arg, pr, out, 0);
}
void vTaskDelete(TaskHandle_t t) {
  if (t == nullptr || t == curTask) throw TaskExit();
}
void vTaskDelay(TickType_t ticks) {
  if (ticks == 0) std::this_thread::yield();
  else std::this_thread::sleep_for(std::chrono::milliseconds(ticks));
}
TaskHandle_t xTaskGetCurrentTaskHandle() { return curTask; }
TickType_t xTaskGetTickCount() { return millis(); }
void vTaskSuspend(TaskHandle_t) {}
void vTaskResume(TaskHandle_t) {}
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t) { return 2048; }
void taskYIELD() { std::this_thread::yield(); }

struct SimSem {
  std::mutex m;
  std::condition_variable cv;
  int count, maxCount;
};
static bool semWait(SimSem* s, TickType_t wait) {
  std::unique_lock<std::mutex> l(s->m);
  if (wait == portMAX_DELAY) s->cv.wait(l, [s] { return s->count > 0; });
  else if (!s->cv.wait_for(l, std::chrono::milliseconds(wait), [s] { return s->count > 0; })) return false;
  s->count--;
  return true;
}
SemaphoreHandle_t xSemaphoreCreateMutex() { auto* s = new SimSem; s->count = 1; s->maxCount = 1; return s; }
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex() { return xSemaphoreCreateMutex(); }
SemaphoreHandle_t xSemaphoreCreateBinary() { auto* s = new SimSem; s->count = 0; s->maxCount = 1; return s; }
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t w) { return s && semWait(s, w) ? pdTRUE : pdFALSE; }
BaseType_t xSemaphoreGive(SemaphoreHandle_t s) {
  if (!s) return pdFALSE;
  { std::lock_guard<std::mutex> l(s->m); if (s->count >= s->maxCount) return pdFALSE; s->count++; }
  s->cv.notify_one();
  return pdTRUE;
}
BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t s, BaseType_t*) { return xSemaphoreGive(s); }
void vSemaphoreDelete(SemaphoreHandle_t s) { delete s; }

struct SimQueue {
  std::mutex m;
  std::condition_variable cv;
  std::deque<std::vector<uint8_t>> q;
  size_t len, item;
};
QueueHandle_t xQueueCreate(UBaseType_t len, UBaseType_t item) { auto* q = new SimQueue; q->len = len; q->item = item; return q; }
BaseType_t xQueueSend(QueueHandle_t q, const void* it, TickType_t wait) {
  std::unique_lock<std::mutex> l(q->m);
  auto room = [q] { return q->q.size() < q->len; };
  if (wait == portMAX_DELAY) q->cv.wait(l, room);
  else if (!q->cv.wait_for(l, std::chrono::milliseconds(wait), room)) return pdFALSE;
  q->q.emplace_back((const uint8_t*)it, (const uint8_t*)it + q->item);
  q->cv.notify_all();
  return pdTRUE;
}
BaseType_t xQueueSendFromISR(QueueHandle_t q, const void* it, BaseType_t*) { return xQueueSend(q, it, 0); }
BaseType_t xQueueReceive(QueueHandle_t q, void* it, TickType_t wait) {
  std::unique_lock<std::mutex> l(q->m);
  auto has = [q] { return !q->q.empty(); };
  if (wait == portMAX_DELAY) q->cv.wait(l, has);
  else if (!q->cv.wait_for(l, std::chrono::milliseconds(wait), has)) return pdFALSE;
  memcpy(it, q->q.front().data(), q->item);
  q->q.pop_front();
  q->cv.notify_all();
  return pdTRUE;
}
UBaseType_t uxQueueMessagesWaiting(QueueHandle_t q) { std::lock_guard<std::mutex> l(q->m); return q->q.size(); }
BaseType_t xQueueReset(QueueHandle_t q) { std::lock_guard<std::mutex> l(q->m); q->q.clear(); q->cv.notify_all(); return pdPASS; }
void vQueueDelete(QueueHandle_t q) { delete q; }

// ------------------------------------------------------------------ watchdog (the loop task must check in every 15 s)
static std::atomic<uint32_t> wdtTimeout{15000};
static std::atomic<uint32_t> lastFeed{0};
esp_err_t esp_task_wdt_reconfigure(const esp_task_wdt_config_t* c) { if (c && c->timeout_ms) wdtTimeout = c->timeout_ms; return ESP_OK; }
esp_err_t esp_task_wdt_reset() { lastFeed = millis(); return ESP_OK; }
void enableLoopWDT() { lastFeed = millis(); loopTaskWDTEnabled = true; }
void disableLoopWDT() { loopTaskWDTEnabled = false; }
void feedLoopWDT() { lastFeed = millis(); }
static void watchdogThread() {
  for (;;) {
    delay(500);
    if (!loopTaskWDTEnabled || sim::power != sim::RUNNING || getenv("WAVEOS_SIM_NOWDT")) continue;
    if (millis() - lastFeed > wdtTimeout) {
      printf("\n[sim] TASK WATCHDOG: the loop task did not check in for %u ms - restarting like the device would\n", (unsigned)wdtTimeout);
      sim::reboot("wdt", nullptr);
    }
  }
}

// ------------------------------------------------------------------ sleep
static uint64_t timerWakeUs = 0;
static esp_sleep_wakeup_cause_t lastWake = ESP_SLEEP_WAKEUP_UNDEFINED;
esp_err_t esp_sleep_enable_timer_wakeup(uint64_t us) { timerWakeUs = us; return ESP_OK; }
esp_err_t esp_sleep_disable_wakeup_source(esp_sleep_source_t) { timerWakeUs = 0; return ESP_OK; }
esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause() {
  if (lastWake != ESP_SLEEP_WAKEUP_UNDEFINED) return lastWake;
  const char* w = getenv("WAVEOS_SIM_WAKE");
  if (!w) return ESP_SLEEP_WAKEUP_UNDEFINED;
  return std::string(w) == "timer" ? ESP_SLEEP_WAKEUP_TIMER : ESP_SLEEP_WAKEUP_EXT0;
}
esp_err_t esp_light_sleep_start() {
  // wakes on G0, on any key (the keyboard chip's interrupt line) or on the timer
  sim::power = sim::LIGHT_SLEEP;
  uint32_t g0Start = sim::g0Presses;
  auto deadline = Clock::now() + std::chrono::microseconds(timerWakeUs ? timerWakeUs : (uint64_t)1 << 40);
  std::unique_lock<std::mutex> l(sim::wakeMx);
  bool woke = sim::wakeCv.wait_until(l, deadline, [&] { return sim::keyEventsPending() || sim::g0Down() || sim::g0Presses != g0Start; });
  lastWake = woke ? ESP_SLEEP_WAKEUP_GPIO : ESP_SLEEP_WAKEUP_TIMER;
  sim::power = sim::RUNNING;
  lastFeed = millis();
  return ESP_OK;
}
void esp_deep_sleep_start() {
  // only G0 (or the alarm timer) wakes the chip, and waking is a full restart
  sim::power = sim::DEEP_SLEEP;
  sim::audioClose();
  printf("[sim] deep sleep - press G0 (F1 or the button on the device) to wake\n");
  fflush(stdout);
  uint32_t g0Start = sim::g0Presses;
  auto deadline = Clock::now() + std::chrono::microseconds(timerWakeUs ? timerWakeUs : (uint64_t)1 << 40);
  std::unique_lock<std::mutex> l(sim::wakeMx);
  bool woke = sim::wakeCv.wait_until(l, deadline, [&] { return sim::g0Presses != g0Start; });
  l.unlock();
  // wait for G0 to be released so the new boot doesn't see it held
  while (sim::g0Down()) delay(10);
  sim::reboot("deepsleep", woke ? "ext0" : "timer");
}

// ------------------------------------------------------------------ paths, reboot, firmware thread
std::string sim::exeDir() {
  char b[PATH_MAX]; ssize_t n = readlink("/proc/self/exe", b, sizeof b - 1);
  if (n <= 0) return ".";
  b[n] = 0; std::string s = b;
  return s.substr(0, s.rfind('/'));
}
std::string sim::sdRoot() {
  static std::string r = [] {
    const char* e = getenv("WAVEOS_SD");
    std::string p = e && *e ? e : exeDir() + "/sdcard";
    mkdir(p.c_str(), 0755);
    return p;
  }();
  return r;
}
std::string sim::dataDir() {
  static std::string r = [] { std::string p = sdRoot() + "/../.simstate"; mkdir(p.c_str(), 0755); return p; }();
  return r;
}
int sim::argc = 0;
char** sim::argv = nullptr;
void sim::reboot(const char* reason, const char* wake) {
  sim::power = sim::REBOOTING;
  fflush(stdout);
  audioClose();
  setenv("WAVEOS_SIM_RESET", reason, 1);
  if (wake) setenv("WAVEOS_SIM_WAKE", wake, 1); else unsetenv("WAVEOS_SIM_WAKE");
  setenv("WAVEOS_SIM_REBOOTED", "1", 1);
  delay(250);  // the screen goes dark for a moment, like a real reset
  execv("/proc/self/exe", sim::argv);
  perror("[sim] restart failed");
  _exit(1);
}
void sim::startIO() { std::thread(stdinThread).detach(); }
void sim::startFirmware() {
  loadClock();
  startIO();
  std::thread(watchdogThread).detach();
  std::thread([] {
    curTask = new SimTask{std::this_thread::get_id(), "loopTask"};
    loopTaskHandle = curTask;
    setup();
    for (;;) {
      loop();
      if (loopTaskWDTEnabled) lastFeed = millis();  // the Arduino core feeds the watchdog after every loop()
      std::this_thread::yield();
    }
  }).detach();
}
