// WAVE OS simulator - a pretend PN532 NFC module on the Grove port (I2C address 0x24), with one virtual tag.
// WAVEOS_SIM_NFC=ntag|classic|none|off picks what is there at start; stdin "!nfc <kind>" changes it live.
// Speaks the PN532 I2C framing (status byte, ACK frame, answer frame) for the commands WAVE OS uses:
// GetFirmwareVersion, SAMConfiguration, RFConfiguration, InListPassiveTarget, InDataExchange (READ 0x30,
// WRITE 0xA2, MIFARE AUTH 0x60/0x61).
#include "M5Cardputer.h"
#include "sim.h"
#include <mutex>
#include <string>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

namespace {
std::mutex mx;
enum Tag { NONE, NTAG, CLASSIC };
bool module = false;
Tag tag = NONE;
uint8_t mem[1024];
int authSector = -1;
bool ackNext = false;
std::vector<uint8_t> answer;
bool curRead = false;
std::vector<uint8_t> wbuf;
bool inited = false;

const uint8_t NUID[7] = {0x04, 0x5A, 0x3C, 0x92, 0x41, 0x6B, 0x80};
const uint8_t CUID[4] = {0xDE, 0xAD, 0xBE, 0xEF};
const uint8_t KFF[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}, KD3[6] = {0xD3, 0xF7, 0xD3, 0xF7, 0xD3, 0xF7}, KX[6] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};

void setTag(Tag t) {
  tag = t; authSector = -1;
  memset(mem, 0, sizeof(mem));
  if (t == NTAG) {  // NTAG215 with a link
    memcpy(mem, NUID, 3); mem[3] = 0x88 ^ NUID[0] ^ NUID[1] ^ NUID[2]; memcpy(mem + 4, NUID + 3, 4);
    mem[8] = NUID[3] ^ NUID[4] ^ NUID[5] ^ NUID[6]; mem[9] = 0x48;
    const uint8_t cc[4] = {0xE1, 0x10, 0x3E, 0x00}; memcpy(mem + 12, cc, 4);
    const char* url = "example.com/waveos";
    int l = strlen(url), i = 16;
    mem[i++] = 0x03; mem[i++] = 5 + l; mem[i++] = 0xD1; mem[i++] = 1; mem[i++] = 1 + l; mem[i++] = 'U'; mem[i++] = 4;
    memcpy(mem + i, url, l); i += l; mem[i++] = 0xFE;
  } else if (t == CLASSIC) {  // MIFARE Classic 1K: sectors 0-3 factory key, 4-7 NFC key, the rest a private key
    memcpy(mem, CUID, 4); mem[4] = CUID[0] ^ CUID[1] ^ CUID[2] ^ CUID[3]; mem[5] = 0x08; mem[6] = 0x04; memcpy(mem + 8, "WAVEOSIM", 8);
    memcpy(mem + 4 * 16, "HELLO FROM WAVE ", 16);
    memcpy(mem + 5 * 16, "OS SIMULATOR :) ", 16);
    for (int s = 0; s < 16; s++) {
      uint8_t* tr = mem + (s * 4 + 3) * 16;
      const uint8_t* k = s < 4 ? KFF : s < 8 ? KD3 : KX;
      memcpy(tr, k, 6); tr[6] = 0xFF; tr[7] = 0x07; tr[8] = 0x80; tr[9] = 0x69; memcpy(tr + 10, k, 6);
    }
  }
}
void init() {
  if (inited) return;
  inited = true;
  const char* e = getenv("WAVEOS_SIM_NFC");
  std::string v = e ? e : "off";
  module = v != "off";
  setTag(v == "ntag" ? NTAG : v == "classic" ? CLASSIC : NONE);
}
std::vector<uint8_t> frame(uint8_t cmd, const std::vector<uint8_t>& d) {
  std::vector<uint8_t> f = {0x01, 0x00, 0x00, 0xFF};  // status: ready
  uint8_t len = d.size() + 2, sum = 0xD5 + cmd + 1;
  f.push_back(len); f.push_back((uint8_t)-len); f.push_back(0xD5); f.push_back(cmd + 1);
  for (uint8_t b : d) { f.push_back(b); sum += b; }
  f.push_back((uint8_t)-sum); f.push_back(0);
  return f;
}
std::vector<uint8_t> exchange(const uint8_t* c, int n) {
  if (tag == NONE || n < 1) return {0x01};  // timeout
  if (c[0] == 0x30 && n >= 2) {
    int p = c[1];
    if (tag == NTAG) {
      std::vector<uint8_t> r = {0};
      for (int i = 0; i < 16; i++) r.push_back(mem[(p * 4 + i) % (135 * 4)]);
      return r;
    }
    if (p / 4 != authSector) return {0x14};
    std::vector<uint8_t> r = {0};
    for (int i = 0; i < 16; i++) r.push_back(mem[p * 16 + i]);
    if (p % 4 == 3) for (int i = 0; i < 6; i++) r[1 + i] = 0;  // key A reads as zeros
    return r;
  }
  if (c[0] == 0xA2 && n >= 6 && tag == NTAG) {
    if (c[1] < 4 || c[1] >= 130) return {0x14};
    memcpy(mem + c[1] * 4, c + 2, 4);
    return {0};
  }
  if ((c[0] == 0x60 || c[0] == 0x61) && n >= 12 && tag == CLASSIC) {
    int s = c[1] / 4;
    const uint8_t* k = mem + (s * 4 + 3) * 16 + (c[0] == 0x60 ? 0 : 10);
    if (!memcmp(k, c + 2, 6)) { authSector = s; return {0}; }
    authSector = -1;
    return {0x14};
  }
  return {0x27};
}
void command(const uint8_t* f, int n) {
  // 00 00 FF LEN LCS D4 CMD ... DCS 00
  if (n < 8 || f[0] != 0 || f[1] != 0 || f[2] != 0xFF || f[5] != 0xD4) return;
  int len = f[3];
  if (n < 5 + len) return;
  const uint8_t* d = f + 6;
  int dn = len - 1;
  uint8_t cmd = d[0];
  std::vector<uint8_t> out;
  switch (cmd) {
    case 0x02: out = {0x32, 0x01, 0x06, 0x07}; break;
    case 0x14: case 0x32: break;
    case 0x4A:
      authSector = -1;
      if (tag == NTAG) { out = {1, 1, 0x00, 0x44, 0x00, 7}; out.insert(out.end(), NUID, NUID + 7); }
      else if (tag == CLASSIC) { out = {1, 1, 0x00, 0x04, 0x08, 4}; out.insert(out.end(), CUID, CUID + 4); }
      else out = {0};
      break;
    case 0x40: out = exchange(d + 2, dn - 2); break;
    case 0x52: out = {0}; break;
    default: return;
  }
  answer = frame(cmd, out);
  ackNext = true;
}
}  // namespace

void sim::nfcTag(const char* kind) {
  std::lock_guard<std::mutex> l(mx);
  init();
  std::string v = kind;
  module = v != "off";
  setTag(v == "ntag" ? NTAG : v == "classic" ? CLASSIC : NONE);
  printf("[nfc] module=%d tag=%s\n", module, v.c_str());
}

namespace m5 {
bool I2C_Class::begin() { std::lock_guard<std::mutex> l(mx); init(); return true; }
bool I2C_Class::start(uint8_t addr, bool read, uint32_t) const {
  std::lock_guard<std::mutex> l(mx);
  init();
  if (!ext || !module || addr != 0x24) return false;
  {  // the pretend module sits on Grove G2/G1 unless WAVEOS_SIM_NFC_PINS="sda,scl" says otherwise
    int ws = 2, wc = 1;
    if (const char* e = getenv("WAVEOS_SIM_NFC_PINS")) sscanf(e, "%d,%d", &ws, &wc);
    if ((sda >= 0 || scl >= 0) && (sda != ws || scl != wc)) return false;
  }
  curRead = read; wbuf.clear();
  return true;
}
bool I2C_Class::write(const uint8_t* d, size_t n) const {
  std::lock_guard<std::mutex> l(mx);
  if (!ext || !module) return false;
  wbuf.insert(wbuf.end(), d, d + n);
  return true;
}
bool I2C_Class::stop() const {
  std::lock_guard<std::mutex> l(mx);
  if (ext && module && !curRead && !wbuf.empty()) command(wbuf.data(), wbuf.size());
  wbuf.clear();
  return true;
}
bool I2C_Class::read(uint8_t* d, size_t n, bool) const {
  std::lock_guard<std::mutex> l(mx);
  if (!ext || !module) return false;
  memset(d, 0, n);
  if (ackNext) {
    if (n == 1) { d[0] = 1; return true; }  // just the status byte
    const uint8_t ack[7] = {1, 0, 0, 0xFF, 0, 0xFF, 0};
    memcpy(d, ack, std::min(n, (size_t)7));
    ackNext = false;
    return true;
  }
  if (!answer.empty()) {
    if (n == 1) { d[0] = 1; return true; }
    memcpy(d, answer.data(), std::min(n, answer.size()));
    answer.clear();
    return true;
  }
  return true;  // status 0: busy / nothing to say
}
}  // namespace m5
