// WAVE OS simulator - IR stub (no IR hardware on a PC: sending does nothing, nothing is ever received)
#pragma once
#include "Arduino.h"
enum decode_type_t { UNKNOWN = 0, PULSE_WIDTH, PULSE_DISTANCE, APPLE, DENON, JVC, LG, LG2, NEC, NEC2, ONKYO, PANASONIC,
                     KASEIKYO, KASEIKYO_DENON, KASEIKYO_SHARP, KASEIKYO_JVC, KASEIKYO_MITSUBISHI, RC5, RC6, RC6A,
                     SAMSUNG, SAMSUNGLG, SAMSUNG48, SHARP, SONY, BANG_OLUFSEN, BOSEWAVE, LEGO_PF, MAGIQUEST, WHYNTER, FAST };
#define IRDATA_FLAGS_IS_REPEAT 0x01
#define MICROS_PER_TICK 50
#define MARK_EXCESS_MICROS 20
struct IRData {
  decode_type_t protocol = UNKNOWN;
  uint16_t address = 0, command = 0, extra = 0, numberOfBits = 0;
  uint8_t flags = 0;
  uint32_t decodedRawData = 0;
};
struct irparams_struct { uint16_t rawlen = 0; uint16_t rawbuf[402] = {}; };
const char* getProtocolString(decode_type_t p);
typedef uint16_t IrSenderRaw;
class IRsend {
 public:
  void begin(uint8_t pin) {}
  void sendRaw(const uint16_t*, uint_fast16_t, uint_fast8_t) {}
  size_t write(IRData*, int_fast8_t) { return 1; }
  void sendNEC(uint16_t, uint8_t, int_fast8_t) {}
  void sendNECRaw(uint32_t, int_fast8_t) {}
  void sendSamsung(uint16_t, uint16_t, int_fast8_t) {}
  void sendSony(uint16_t, uint8_t, int_fast8_t, uint8_t) {}
  void sendRC5(uint8_t, uint8_t, int_fast8_t, bool) {}
  void sendRC6(uint8_t, uint8_t, int_fast8_t, bool) {}
  void sendSharp(uint8_t, uint8_t, int_fast8_t) {}
  void sendJVC(uint8_t, uint8_t, int_fast8_t) {}
  void sendPanasonic(uint16_t, uint8_t, int_fast8_t) {}
};
class IRrecv {
 public:
  irparams_struct irparams;
  IRData decodedIRData;
  void begin(uint8_t pin, bool led = false) {}
  void stop() {}
  bool decode() { return false; }
  void resume() {}
};
extern IRsend IrSender;
extern IRrecv IrReceiver;
