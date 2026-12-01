// WAVE OS simulator - a small Arduino core for the PC build
#pragma once
#ifndef __cplusplus
#include "pgmspace.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#else
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <ctype.h>
#include <string>
#include <algorithm>
#include <cmath>
#include "freertos_shim.h"

#ifndef PROGMEM
#define PROGMEM
#endif
#define PGM_P const char*
#define pgm_read_byte(p) (*(const uint8_t*)(p))
#define pgm_read_word(p) (*(const uint16_t*)(p))
#define pgm_read_dword(p) (*(const uint32_t*)(p))
#define pgm_read_ptr(p) (*(void* const*)(p))
#define strlen_P strlen
#define strcpy_P strcpy
#define strncpy_P strncpy
#define snprintf_P snprintf
#define sprintf_P sprintf
#define PSTR(s) (s)
#define F(s) (s)
#define IRAM_ATTR
#define SET_LOOP_TASK_STACK_SIZE(sz) static_assert(true, "")
#define DRAM_ATTR
#define RTC_DATA_ATTR
#define RTC_NOINIT_ATTR
#define EXT_RAM_ATTR

#define HIGH 1
#define LOW 0
#define INPUT 0x01
#define OUTPUT 0x03
#define INPUT_PULLUP 0x05
#define INPUT_PULLDOWN 0x09
#define OUTPUT_OPEN_DRAIN 0x13
#define RISING 0x01
#define FALLING 0x02
#define CHANGE 0x03
#define LSBFIRST 0
#define MSBFIRST 1
#define DEC 10
#define HEX 16
#define OCT 8
#define BIN 2

#ifndef PI
#define PI 3.1415926535897932384626433832795
#endif
#define HALF_PI 1.5707963267948966192313216916398
#define TWO_PI 6.283185307179586476925286766559
#define DEG_TO_RAD 0.017453292519943295769236907684886
#define RAD_TO_DEG 57.295779513082320876798154814105

#define bit(b) (1UL << (b))
#define bitRead(value, b) (((value) >> (b)) & 0x01)
#define bitSet(value, b) ((value) |= (1UL << (b)))
#define bitClear(value, b) ((value) &= ~(1UL << (b)))
#define lowByte(w) ((uint8_t)((w) & 0xff))
#define highByte(w) ((uint8_t)((w) >> 8))
#define sq(x) ((x) * (x))
#define radians(deg) ((deg) * DEG_TO_RAD)
#define degrees(rad) ((rad) * RAD_TO_DEG)

using std::min;
using std::max;
using std::isnan;
using std::isinf;
using std::abs;
#define constrain(amt, low, high) ((amt) < (low) ? (low) : ((amt) > (high) ? (high) : (amt)))

typedef uint8_t byte;
typedef bool boolean;
typedef unsigned int word;

uint32_t millis();
uint32_t micros();
void delay(uint32_t ms);
void delayMicroseconds(uint32_t us);
void yield();
long random(long max);
long random(long min, long max);
void randomSeed(unsigned long);
uint32_t esp_random();
long map(long x, long in_min, long in_max, long out_min, long out_max);

void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t val);
int digitalRead(uint8_t pin);
uint16_t analogRead(uint8_t pin);
uint32_t analogReadMilliVolts(uint8_t pin);
void analogSetPinAttenuation(uint8_t pin, int att);
enum adc_attenuation_t { ADC_0db, ADC_2_5db, ADC_6db, ADC_11db };
void attachInterrupt(uint8_t pin, void (*fn)(), int mode);
void attachInterruptArg(uint8_t pin, void (*fn)(void*), void* arg, int mode);
void detachInterrupt(uint8_t pin);
bool setCpuFrequencyMhz(uint32_t mhz);
uint32_t getCpuFrequencyMhz();
float temperatureRead();
void* ps_malloc(size_t n);
void* ps_calloc(size_t n, size_t s);
#define digitalPinToInterrupt(p) (p)
inline void interrupts() {}
inline void noInterrupts() {}

// ------------------------------------------------------------------ String
class String {
 public:
  std::string s;
  String() {}
  String(const char* c) : s(c ? c : "") {}
  String(const std::string& x) : s(x) {}
  String(char c) : s(1, c) {}
  String(int v, int base = 10) { fromLong(v, base); }
  String(unsigned int v, int base = 10) { fromULong(v, base); }
  String(long v, int base = 10) { fromLong(v, base); }
  String(unsigned long v, int base = 10) { fromULong(v, base); }
  String(long long v) : s(std::to_string(v)) {}
  String(unsigned long long v) : s(std::to_string(v)) {}
  String(float v, int dec = 2) { fromD(v, dec); }
  String(double v, int dec = 2) { fromD(v, dec); }
  const char* c_str() const { return s.c_str(); }
  unsigned length() const { return s.size(); }
  bool isEmpty() const { return s.empty(); }
  bool reserve(size_t n) { s.reserve(n); return true; }
  char charAt(unsigned i) const { return i < s.size() ? s[i] : 0; }
  void setCharAt(unsigned i, char c) { if (i < s.size()) s[i] = c; }
  char operator[](unsigned i) const { return i < s.size() ? s[i] : 0; }
  char& operator[](unsigned i) { return s[i]; }
  String substring(unsigned a) const { return a >= s.size() ? String() : String(s.substr(a)); }
  String substring(unsigned a, unsigned b) const {
    if (a > b) std::swap(a, b);
    if (a >= s.size()) return String();
    return String(s.substr(a, std::min<size_t>(b, s.size()) - a));
  }
  int indexOf(char c, unsigned from = 0) const { auto p = s.find(c, from); return p == std::string::npos ? -1 : (int)p; }
  int indexOf(const String& x, unsigned from = 0) const { auto p = s.find(x.s, from); return p == std::string::npos ? -1 : (int)p; }
  int indexOf(const char* x, unsigned from = 0) const { auto p = s.find(x, from); return p == std::string::npos ? -1 : (int)p; }
  int lastIndexOf(char c) const { auto p = s.rfind(c); return p == std::string::npos ? -1 : (int)p; }
  int lastIndexOf(char c, unsigned from) const { auto p = s.rfind(c, from); return p == std::string::npos ? -1 : (int)p; }
  int lastIndexOf(const String& x) const { auto p = s.rfind(x.s); return p == std::string::npos ? -1 : (int)p; }
  int lastIndexOf(const char* x) const { auto p = s.rfind(x); return p == std::string::npos ? -1 : (int)p; }
  bool startsWith(const String& x) const { return s.compare(0, x.s.size(), x.s) == 0; }
  bool startsWith(const String& x, unsigned off) const { return off <= s.size() && s.compare(off, x.s.size(), x.s) == 0; }
  bool endsWith(const String& x) const { return s.size() >= x.s.size() && s.compare(s.size() - x.s.size(), x.s.size(), x.s) == 0; }
  bool equals(const String& x) const { return s == x.s; }
  bool equalsIgnoreCase(const String& x) const {
    if (s.size() != x.s.size()) return false;
    for (size_t i = 0; i < s.size(); i++) if (tolower((uint8_t)s[i]) != tolower((uint8_t)x.s[i])) return false;
    return true;
  }
  int compareTo(const String& x) const { return s.compare(x.s); }
  void trim() {
    size_t a = 0, b = s.size();
    while (a < b && isspace((uint8_t)s[a])) a++;
    while (b > a && isspace((uint8_t)s[b - 1])) b--;
    s = s.substr(a, b - a);
  }
  void toUpperCase() { for (auto& c : s) c = toupper((uint8_t)c); }
  void toLowerCase() { for (auto& c : s) c = tolower((uint8_t)c); }
  void replace(const String& a, const String& b) {
    if (a.s.empty()) return;
    size_t p = 0;
    while ((p = s.find(a.s, p)) != std::string::npos) { s.replace(p, a.s.size(), b.s); p += b.s.size(); }
  }
  void replace(char a, char b) { for (auto& c : s) if (c == a) c = b; }
  void remove(unsigned i) { if (i < s.size()) s.erase(i); }
  void remove(unsigned i, unsigned n) { if (i < s.size()) s.erase(i, n); }
  long toInt() const { return atol(s.c_str()); }
  float toFloat() const { return atof(s.c_str()); }
  double toDouble() const { return atof(s.c_str()); }
  bool concat(const String& x) { s += x.s; return true; }
  bool concat(char c) { s += c; return true; }
  String& operator+=(const String& x) { s += x.s; return *this; }
  String& operator+=(const char* x) { s += x ? x : ""; return *this; }
  String& operator+=(char c) { s += c; return *this; }
  String& operator+=(int v) { s += std::to_string(v); return *this; }
  String& operator+=(unsigned v) { s += std::to_string(v); return *this; }
  String& operator+=(long v) { s += std::to_string(v); return *this; }
  String& operator+=(unsigned long v) { s += std::to_string(v); return *this; }
  String& operator+=(float v) { return *this += String(v); }
  String& operator+=(double v) { return *this += String(v); }
  bool operator==(const String& x) const { return s == x.s; }
  bool operator==(const char* x) const { return s == (x ? x : ""); }
  bool operator!=(const String& x) const { return s != x.s; }
  bool operator!=(const char* x) const { return s != (x ? x : ""); }
  bool operator<(const String& x) const { return s < x.s; }
  bool operator>(const String& x) const { return s > x.s; }
  bool operator<=(const String& x) const { return s <= x.s; }
  bool operator>=(const String& x) const { return s >= x.s; }
  void toCharArray(char* buf, unsigned n, unsigned idx = 0) const {
    if (!n) return;
    size_t k = idx < s.size() ? std::min<size_t>(n - 1, s.size() - idx) : 0;
    memcpy(buf, s.data() + idx, k); buf[k] = 0;
  }
  void getBytes(uint8_t* buf, unsigned n) const { toCharArray((char*)buf, n); }
  const char* begin() const { return s.data(); }
  const char* end() const { return s.data() + s.size(); }

 private:
  void fromLong(long v, int base) { if (base == 10) s = std::to_string(v); else fromULong((unsigned long)v, base); }
  void fromULong(unsigned long v, int base) {
    if (base == 10) { s = std::to_string(v); return; }
    char b[70]; int i = 69; b[i] = 0;
    do { int d = v % base; b[--i] = d < 10 ? '0' + d : 'a' + d - 10; v /= base; } while (v);
    s = b + i;
  }
  void fromD(double v, unsigned dec) { char b[64]; snprintf(b, sizeof b, "%.*f", (int)dec, v); s = b; }
};
inline String operator+(const String& a, const String& b) { return String(a.s + b.s); }
inline String operator+(const String& a, const char* b) { return String(a.s + (b ? b : "")); }
inline String operator+(const char* a, const String& b) { return String(std::string(a ? a : "") + b.s); }
inline String operator+(const String& a, char b) { return String(a.s + b); }
inline String operator+(char a, const String& b) { return String(std::string(1, a) + b.s); }
inline String operator+(const String& a, int b) { return a + String(b); }
inline String operator+(const String& a, unsigned b) { return a + String(b); }
inline String operator+(const String& a, long b) { return a + String(b); }
inline String operator+(const String& a, unsigned long b) { return a + String(b); }
inline String operator+(const String& a, float b) { return a + String(b); }
inline String operator+(const String& a, double b) { return a + String(b); }
inline bool operator==(const char* a, const String& b) { return b == a; }

// ------------------------------------------------------------------ Print / Stream
class Print {
 public:
  virtual size_t write(uint8_t c) = 0;
  virtual size_t write(const uint8_t* b, size_t n) { size_t k = 0; while (n--) k += write(*b++); return k; }
  size_t write(const char* s) { return s ? write((const uint8_t*)s, strlen(s)) : 0; }
  size_t write(const char* s, size_t n) { return write((const uint8_t*)s, n); }
  size_t printf(const char* fmt, ...) __attribute__((format(printf, 2, 3))) {
    char sb[256]; va_list ap; va_start(ap, fmt);
    int n = vsnprintf(sb, sizeof sb, fmt, ap); va_end(ap);
    if (n < 0) return 0;
    if ((size_t)n < sizeof sb) return write((const uint8_t*)sb, n);
    std::string big(n + 1, 0); va_start(ap, fmt); vsnprintf(&big[0], n + 1, fmt, ap); va_end(ap);
    return write((const uint8_t*)big.data(), n);
  }
  template <class... A> size_t printf_P(const char* f, A... a) { return printf(f, a...); }
  size_t print(const String& s) { return write((const uint8_t*)s.c_str(), s.length()); }
  size_t print(const char* s) { return write(s); }
  size_t print(char c) { return write((uint8_t)c); }
  size_t print(int v, int b = DEC) { return print(String(v, b)); }
  size_t print(unsigned v, int b = DEC) { return print(String(v, b)); }
  size_t print(long v, int b = DEC) { return print(String(v, b)); }
  size_t print(unsigned long v, int b = DEC) { return print(String(v, b)); }
  size_t print(double v, int d = 2) { return print(String(v, d)); }
  size_t println() { return write((const uint8_t*)"\r\n", 2); }
  template <class T> size_t println(const T& v) { size_t n = print(v); return n + println(); }
  template <class T> size_t println(const T& v, int b) { size_t n = print(v, b); return n + println(); }
  virtual void flush() {}
  virtual ~Print() {}
};
class Stream : public Print {
 public:
  virtual int available() = 0;
  virtual int read() = 0;
  virtual int peek() { return -1; }
  unsigned long _timeout = 1000;
  void setTimeout(unsigned long t) { _timeout = t; }
  size_t readBytes(uint8_t* b, size_t n) { size_t k = 0; while (k < n) { int c = read(); if (c < 0) break; b[k++] = c; } return k; }
  size_t readBytes(char* b, size_t n) { return readBytes((uint8_t*)b, n); }
  String readStringUntil(char t) { std::string r; int c; while ((c = read()) >= 0 && c != t) r += (char)c; return String(r); }
  String readString() { std::string r; int c; while ((c = read()) >= 0) r += (char)c; return String(r); }
  size_t readBytesUntil(char t, char* b, size_t n) { size_t k = 0; int c; while (k < n && (c = read()) >= 0 && c != t) b[k++] = c; return k; }
};

class HWCDC : public Stream {
 public:
  void begin(unsigned long = 115200) {}
  void end() {}
  size_t write(uint8_t c) override;
  size_t write(const uint8_t* b, size_t n) override;
  using Print::write;
  int available() override;
  int read() override;
  void flush() override;
  bool isPlugged() { return true; }
  void setTxTimeoutMs(uint32_t) {}
  void setRxBufferSize(size_t) {}
  void setTxBufferSize(size_t) {}
  operator bool() const { return true; }
};
extern HWCDC Serial;

class EspClass {
 public:
  uint32_t getFreeHeap();
  uint32_t getMinFreeHeap();
  uint32_t getMaxAllocHeap();
  uint32_t getHeapSize() { return 320 * 1024; }
  uint32_t getPsramSize() { return 0; }
  uint32_t getFreePsram() { return 0; }
  uint32_t getCpuFreqMHz() { return getCpuFrequencyMhz(); }
  const char* getChipModel() { return "ESP32-S3 (sim)"; }
  uint32_t getFlashChipSize() { return 8 * 1024 * 1024; }
  uint64_t getEfuseMac() { return 0x5A1A0C0FFEEull; }
  void restart();
};
extern EspClass ESP;

void setup();
void loop();
#endif  // __cplusplus
