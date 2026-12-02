// WAVE OS simulator - Cardputer ADV hardware: keyboard, G0 button, display memory, speaker, IMU, battery
#include <M5Cardputer.h>
#include "sim.h"
#include <SDL2/SDL.h>
#include <deque>
#include <mutex>

M5_CARDPUTER M5Cardputer;
m5::M5Unified M5(M5Cardputer.Display);

const KeyValue_t _key_value_map[4][14] = {
    {{'`', '~'}, {'1', '!'}, {'2', '@'}, {'3', '#'}, {'4', '$'}, {'5', '%'}, {'6', '^'}, {'7', '&'}, {'8', '*'}, {'9', '('},
     {'0', ')'}, {'-', '_'}, {'=', '+'}, {KEY_BACKSPACE, KEY_BACKSPACE}},
    {{KEY_TAB, KEY_TAB}, {'q', 'Q'}, {'w', 'W'}, {'e', 'E'}, {'r', 'R'}, {'t', 'T'}, {'y', 'Y'}, {'u', 'U'}, {'i', 'I'},
     {'o', 'O'}, {'p', 'P'}, {'[', '{'}, {']', '}'}, {'\\', '|'}},
    {{(char)KEY_FN, (char)KEY_FN}, {(char)KEY_LEFT_SHIFT, (char)KEY_LEFT_SHIFT}, {'a', 'A'}, {'s', 'S'}, {'d', 'D'}, {'f', 'F'},
     {'g', 'G'}, {'h', 'H'}, {'j', 'J'}, {'k', 'K'}, {'l', 'L'}, {';', ':'}, {'\'', '\"'}, {KEY_ENTER, KEY_ENTER}},
    {{(char)KEY_LEFT_CTRL, (char)KEY_LEFT_CTRL}, {KEY_OPT, KEY_OPT}, {(char)KEY_LEFT_ALT, (char)KEY_LEFT_ALT}, {'z', 'Z'},
     {'x', 'X'}, {'c', 'C'}, {'v', 'V'}, {'b', 'B'}, {'n', 'N'}, {'m', 'M'}, {',', '<'}, {'.', '>'}, {'/', '?'}, {' ', ' '}}};

// ------------------------------------------------------------------ input from the window
namespace sim {
std::atomic<int> power{RUNNING};
std::mutex wakeMx;
std::condition_variable wakeCv;
std::atomic<uint32_t> g0Presses{0};
std::atomic<int> audioLevel{0};
static std::mutex keyMx;
struct KEv { int x, y; bool down; };
static std::deque<KEv> keyQ;
static std::atomic<bool> g0{false};

void notifyWake() { { std::lock_guard<std::mutex> l(wakeMx); } wakeCv.notify_all(); }
void keyEvent(int x, int y, bool down) {
  { std::lock_guard<std::mutex> l(keyMx); keyQ.push_back({x, y, down}); }
  notifyWake();
}
bool popKeyEvent(int& x, int& y, bool& down) {
  std::lock_guard<std::mutex> l(keyMx);
  if (keyQ.empty()) return false;
  x = keyQ.front().x; y = keyQ.front().y; down = keyQ.front().down;
  keyQ.pop_front();
  return true;
}
bool keyEventsPending() { std::lock_guard<std::mutex> l(keyMx); return !keyQ.empty(); }
void setG0(bool d) { if (d && !g0) g0Presses++; g0 = d; notifyWake(); }
bool g0Down() { return g0; }

// ---- motion: resting flat on a desk = 1 g down the z axis
static std::mutex imuMx;
static float tiltX = 0, tiltY = 0, tgtX = 0, tgtY = 0;
static uint32_t shakeT = 0, imuT = 0;
void shake() { std::lock_guard<std::mutex> l(imuMx); shakeT = millis(); }
void setTilt(float x, float y) { std::lock_guard<std::mutex> l(imuMx); tgtX = x; tgtY = y; }
void accel(float& x, float& y, float& z) {
  std::lock_guard<std::mutex> l(imuMx);
  uint32_t now = millis();
  float dt = std::min(0.1f, (now - imuT) / 1000.0f);
  imuT = now;
  float k = std::min(1.0f, dt * 6);  // the hand moves smoothly
  tiltX += (tgtX - tiltX) * k;
  tiltY += (tgtY - tiltY) * k;
  x = sinf(tiltX * 1.2f);
  y = sinf(tiltY * 1.2f);
  z = sqrtf(std::max(0.0f, 1 - x * x - y * y));
  x += (random(-100, 100)) / 9000.0f;  // sensor noise
  y += (random(-100, 100)) / 9000.0f;
  z += (random(-100, 100)) / 9000.0f;
  if (shakeT && now - shakeT < 1500) {  // a vigorous shake: big jolts back and forth
    int ph = (now - shakeT) / 70;
    float s = (ph & 1) ? 3.6f : -3.4f;
    x += s;
    y += s * 0.4f;
  }
}

// ------------------------------------------------------------------ speaker: SDL audio queue
static SDL_AudioDeviceID dev = 0;
static std::mutex audMx;
void audioInit() {
  std::lock_guard<std::mutex> l(audMx);
  if (dev || getenv("WAVEOS_SIM_MUTE")) return;
  SDL_AudioSpec want{}, have{};
  want.freq = 32000;
  want.format = AUDIO_S16SYS;
  want.channels = 1;
  want.samples = 512;
  dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
  if (!dev) { printf("[sim] no audio output: %s\n", SDL_GetError()); return; }
  SDL_PauseAudioDevice(dev, 0);
}
void audioClose() {
  std::lock_guard<std::mutex> l(audMx);
  if (dev) { SDL_CloseAudioDevice(dev); dev = 0; }
}
}  // namespace sim

void Keyboard_Class::updateKeyList() {
  int x, y; bool down;
  while (sim::popKeyEvent(x, y, down)) {
    auto it = std::find_if(_list.begin(), _list.end(), [&](const Point2D_t& p) { return p.x == x && p.y == y; });
    if (down && it == _list.end()) _list.push_back({x, y});
    if (!down && it != _list.end()) _list.erase(it);
    _changed = true;
  }
}

bool SimButton::isPressed() { return sim::g0Down(); }
bool SimButton::wasPressed() { bool w = _was; _was = false; return w; }

void M5_CARDPUTER::begin(m5::config_t, bool) {
  Display.initPanel();
}
void M5_CARDPUTER::update() {
  Keyboard.updateKeyList();
  static uint32_t seen = 0;
  uint32_t n = sim::g0Presses;
  if (n != seen) { seen = n; BtnA._was = true; }
}

void SimDisplay::initPanel() {
  setColorDepth(16);
  createSprite(135, 240);  // the panel is portrait; setRotation(1) makes it 240 x 135
  fillScreen(0);
}

// ------------------------------------------------------------------ speaker
static float spkGain = 0.5f;
bool m5::Speaker_Class::begin() { sim::audioInit(); return true; }
void m5::Speaker_Class::end() { sim::audioClose(); }
void m5::Speaker_Class::stop() { std::lock_guard<std::mutex> l(sim::audMx); if (sim::dev) SDL_ClearQueuedAudio(sim::dev); }
void m5::Speaker_Class::setVolume(uint8_t v) { _vol = v; spkGain = v / 255.0f; }
bool m5::Speaker_Class::playRaw(const int16_t* d, size_t n, uint32_t, bool, uint32_t, int, bool) {
  std::lock_guard<std::mutex> l(sim::audMx);
  static int16_t buf[4096];
  int peak = 0;
  n = std::min<size_t>(n, 4096);
  for (size_t i = 0; i < n; i++) {
    int v = (int)(d[i] * spkGain);
    buf[i] = (int16_t)constrain(v, -32768, 32767);
    peak = std::max(peak, abs(v));
  }
  sim::audioLevel = std::min(peak, 32767);
  if (!sim::dev) { delay(n * 1000 / 32000); return true; }  // no sound card: keep the same pace
  SDL_QueueAudio(sim::dev, buf, n * 2);
  return true;
}
size_t m5::Speaker_Class::isPlaying(uint8_t) const {
  std::lock_guard<std::mutex> l(sim::audMx);
  if (!sim::dev) return 0;
  uint32_t q = SDL_GetQueuedAudioSize(sim::dev) / 1024;  // 512-sample blocks waiting
  return q >= 2 ? 2 : q ? 1 : 0;
}

bool m5::Imu_Class::getAccel(float* x, float* y, float* z) { sim::accel(*x, *y, *z); return true; }

int16_t m5::Power_Class::getBatteryVoltage() { return 4120 + random(-6, 6); }
int32_t m5::Power_Class::getBatteryLevel() { return 86; }

// ------------------------------------------------------------------ microphone
static SDL_AudioDeviceID capDev = 0;
static uint32_t capRate = 16000;
static double tonePhase = 0;
bool m5::Mic_Class::begin() {
  end();
  capRate = _cfg.sample_rate ? _cfg.sample_rate : 16000;
  if (!getenv("WAVEOS_SIM_MICTONE")) {
    SDL_AudioSpec want{}, have{};
    want.freq = capRate; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 256;
    capDev = SDL_OpenAudioDevice(nullptr, 1, &want, &have, 0);
    if (!capDev) { printf("[sim] no microphone on this PC: %s\n", SDL_GetError()); return false; }
    SDL_PauseAudioDevice(capDev, 0);
  }
  _running = true;
  return true;
}
void m5::Mic_Class::end() {
  if (capDev) { SDL_CloseAudioDevice(capDev); capDev = 0; }
  _running = false;
}
bool m5::Mic_Class::record(int16_t* d, size_t n, uint32_t rate, bool) {
  if (!_running) return false;
  float g = _cfg.magnification / 16.0f;
  if (const char* t = getenv("WAVEOS_SIM_MICTONE")) {  // a test signal: a plucked string at that pitch + room noise
    double f = atof(t);
    delay(n * 1000 / capRate);
    for (size_t i = 0; i < n; i++) {
      double v = sin(tonePhase) * 6000 + sin(tonePhase * 2) * 2500 + sin(tonePhase * 3) * 1200 + random(-300, 300);
      tonePhase += 2 * PI * f / capRate;
      d[i] = (int16_t)constrain((int)(v * g), -32768, 32767);
    }
    return true;
  }
  size_t got = 0;
  uint32_t t0 = millis();
  while (got < n && _running && millis() - t0 < 1000) {
    uint32_t b = SDL_DequeueAudio(capDev, d + got, (n - got) * 2);
    got += b / 2;
    if (got < n) delay(2);
  }
  for (size_t i = 0; i < got; i++) d[i] = (int16_t)constrain((int)(d[i] * g), -32768, 32767);
  for (size_t i = got; i < n; i++) d[i] = 0;
  return true;
}
