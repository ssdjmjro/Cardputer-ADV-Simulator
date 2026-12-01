#pragma once
#include "FS.h"
#include "SPI.h"

class SDFS : public fs::FS {
 public:
  bool begin(uint8_t ss = 0, SPIClass& spi = SPI, uint32_t freq = 4000000, const char* mount = "/sd", uint8_t maxFiles = 5, bool fmt = false);
  void end() {}
  sdcard_type_t cardType() { return CARD_SDHC; }
  uint64_t cardSize();
  uint64_t totalBytes();
  uint64_t usedBytes();
};
extern SDFS SD;
