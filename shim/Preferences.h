// WAVE OS simulator - NVS = a small text file next to the SD folder
#pragma once
#include "Arduino.h"
class Preferences {
  std::string ns;
 public:
  bool begin(const char* name, bool readOnly = false) { ns = name; return true; }
  void end() {}
  int32_t getInt(const char* key, int32_t def = 0);
  size_t putInt(const char* key, int32_t v);
  uint32_t getUInt(const char* key, uint32_t def = 0) { return (uint32_t)getInt(key, (int32_t)def); }
  size_t putUInt(const char* key, uint32_t v) { return putInt(key, (int32_t)v); }
  bool getBool(const char* key, bool def = false) { return getInt(key, def) != 0; }
  size_t putBool(const char* key, bool v) { return putInt(key, v); }
  uint8_t getUChar(const char* key, uint8_t def = 0) { return (uint8_t)getInt(key, def); }
  size_t putUChar(const char* key, uint8_t v) { return putInt(key, v); }
  bool remove(const char* key) { return true; }
  bool clear() { return true; }
};
