// WAVE OS simulator - the Cardputer ADV hardware, implemented on the PC.
// Graphics are the real M5GFX library drawing into memory; the simulator window shows that memory.
#pragma once
#include "driver/i2c.h"
#include "Arduino.h"
#include <M5GFX.h>
#include <vector>

// ------------------------------------------------------------------ keyboard (same map as M5Cardputer)
#define KEY_LEFT_CTRL  0x80
#define KEY_LEFT_SHIFT 0x81
#define KEY_LEFT_ALT   0x82
#define KEY_FN  0xff
#define KEY_OPT 0x00
#define KEY_BACKSPACE 0x2a
#define KEY_TAB       0x2b
#define KEY_ENTER     0x28

struct Point2D_t { int x; int y; };
struct KeyValue_t { const char value_first; const char value_second; };
extern const KeyValue_t _key_value_map[4][14];

class Keyboard_Class {
 public:
  void begin() {}
  void updateKeyList();                       // takes the press / release events the simulator window queued
  const std::vector<Point2D_t>& keyList() { return _list; }
  KeyValue_t getKeyValue(const Point2D_t& p) { return _key_value_map[p.y][p.x]; }
  bool isChange() { bool c = _changed; _changed = false; return c; }
  uint8_t isPressed() { return _list.size(); }
  bool capslocked() { return _caps; }
  void setCapsLocked(bool c) { _caps = c; }
 private:
  std::vector<Point2D_t> _list;
  bool _caps = false, _changed = false;
};

struct SimButton {
  bool isPressed();
  bool wasPressed();
  bool wasReleased() { return false; }
  bool isReleased() { return !isPressed(); }
  bool _prev = false, _was = false;
};

// ------------------------------------------------------------------ display
class SimDisplay : public lgfx::LGFX_Sprite {
 public:
  SimDisplay() : LGFX_Sprite() {}
  void initPanel();                        // 135 x 240 like the ST7789 panel (landscape after setRotation(1))
  void setBrightness(uint8_t b) { _bright = b; }
  uint8_t getBrightness() const { return _bright; }
  void sleep() { _asleep = true; }
  void wakeup() { _asleep = false; }
  bool asleep() const { return _asleep; }
  void waitDisplay() {}
  void* getPanel() { return nullptr; }
  volatile uint8_t _bright = 128;
  volatile bool _asleep = false;
};

// ------------------------------------------------------------------ M5Unified parts the firmware uses
namespace m5 {
enum class board_t { board_unknown = 0, board_M5Cardputer = 13, board_M5CardputerADV = 147 };
struct config_t { bool serial_baudrate = true; int clear_display = 1; };

struct Speaker_Class {
  bool begin();
  void end();
  void stop();
  void setVolume(uint8_t v);
  uint8_t getVolume() const { return _vol; }
  bool playRaw(const int16_t* data, size_t len, uint32_t rate, bool stereo = false, uint32_t repeat = 1, int ch = -1, bool stop = false);
  size_t isPlaying(uint8_t ch) const;
  bool isPlaying() const { return isPlaying(0); }
  bool tone(float, uint32_t, int = -1, bool = true) { return true; }
  volatile uint8_t _vol = 64;
};

// microphone: the PC's default recording device (or a test tone: WAVEOS_SIM_MICTONE=<Hz>)
struct mic_config_t {
  int pin_data_in = 46, pin_bck = 41, pin_ws = 43, pin_mck = -1;
  uint32_t sample_rate = 16000;
  bool stereo = false;
  int input_offset = 0;
  uint8_t over_sampling = 2;
  uint8_t magnification = 16;
  uint8_t noise_filter_level = 0;
  bool use_adc = false;
  size_t dma_buf_len = 128, dma_buf_count = 8;
  uint8_t task_priority = 2, task_pinned_core = 255;
};
struct Mic_Class {
  mic_config_t config() const { return _cfg; }
  void config(const mic_config_t& c) { _cfg = c; }
  bool begin();
  void end();
  bool isEnabled() const { return true; }
  bool isRunning() const { return _running; }
  size_t isRecording() const { return 0; }
  void setSampleRate(uint32_t r) { _cfg.sample_rate = r; }
  bool record(int16_t* d, size_t n, uint32_t rate, bool stereo = false);
  bool record(int16_t* d, size_t n) { return record(d, n, _cfg.sample_rate); }
  mic_config_t _cfg;
  bool _running = false;
};

struct Imu_Class {
  bool isEnabled() const { return true; }
  bool update() { return true; }
  bool getAccel(float* x, float* y, float* z);
};

struct Power_Class {
  int16_t getBatteryVoltage();
  int32_t getBatteryLevel();
  bool isCharging() { return false; }
};

struct I2C_Class {
  bool ext = false;  // the Grove port: a simulated PN532 NFC module can sit there (src/nfc_sim.cpp)
  uint8_t readRegister8(uint8_t, uint8_t, uint32_t) { return 0; }
  bool writeRegister8(uint8_t, uint8_t, uint8_t, uint32_t) { return true; }
  int sda = -1, scl = -1;
  bool begin();
  bool begin(int port, int sda_, int scl_) { sda = sda_; scl = scl_; return begin(); }
  int getPort() const { return ext ? 0 : 1; }
  bool scanID(uint8_t addr, uint32_t freq = 100000) const { bool ok = start(addr, false, freq); stop(); return ok; }
  bool release() const { return true; }
  bool start(uint8_t addr, bool read, uint32_t freq) const;
  bool restart(uint8_t addr, bool read, uint32_t freq) const { return start(addr, read, freq); }
  bool stop() const;
  bool write(uint8_t d) const { return write(&d, 1); }
  bool write(const uint8_t* d, size_t n) const;
  bool read(uint8_t* d, size_t n, bool last_nack = false) const;
};

struct M5Unified {
  config_t config() { return config_t(); }
  board_t getBoard() const { return board_t::board_M5CardputerADV; }
  Speaker_Class Speaker;
  Imu_Class Imu;
  Mic_Class Mic;
  Power_Class Power;
  I2C_Class In_I2C;
  I2C_Class Ex_I2C{true};
  SimDisplay& Display;
  M5Unified(SimDisplay& d) : Display(d) {}
};
}  // namespace m5

class M5_CARDPUTER {
 public:
  SimDisplay Display;
  Keyboard_Class Keyboard;
  SimButton BtnA;
  void begin(m5::config_t cfg = m5::config_t(), bool enableKeyboard = true);
  void update();
};
extern M5_CARDPUTER M5Cardputer;
extern m5::M5Unified M5;
