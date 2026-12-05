// WAVE OS simulator - the window: a Cardputer ADV drawn on screen, running the real firmware.
//
// The device body is drawn once with M5GFX (at 2x, scaled down smoothly). Each frame the LCD memory the
// firmware draws into is copied to the screen area, and pressed keys are copied from a second "all keys
// pressed" picture of the body.
#include <M5Cardputer.h>
#include "sim.h"
#include "emu.h"
#include "common.h"   // from the firmware folder (FW in the Makefile)
#include <SDL2/SDL.h>
#include <sys/stat.h>
#include <map>
#include <unistd.h>
#include <vector>

extern Settings cfg;

namespace {
// ------------------------------------------------------------------ layout (logical units)
// The device is drawn from the front photo of the Cardputer ADV: 84 x 54 mm = 1100 x 706 units.
constexpr int K = 2;                    // the body is drawn at 2x for smooth edges
constexpr int DX = 40, DY = 52, DW = 1100, DH = 706;      // device body
constexpr int LW_NOPANEL = DX + DW + 40;                  // 1180
constexpr int PX = 1200, PY = 40, PW = 470;               // side panel
constexpr int LW = PX + PW + 30, LH = DY + DH + 52;       // 1700 x 810
constexpr int SCRW = 320, SCRH = 180;                     // the 1.14" LCD (24.9 x 14 mm)
constexpr int SX = DX + 276, SY = DY + 44;
constexpr int KPX0 = DX + 64;                             // first key centre
constexpr float KPX = 75.3f;                              // key pitch
constexpr int STRIP0 = DY + 283, ROWP = 97;               // legend strip top of row 0, row pitch
constexpr int STRIPH = 46, PILLY = 53, PILLW = 56, PILLH = 34;  // pill top = strip top + PILLY
constexpr int G0X = DX + 889, G0Y = DY + 64, G0W = 37, G0H = 95;  // "BTN 0" on the StampS3A sticker = G0

// colours
constexpr uint32_t C_BG0 = 0x1a1d24, C_BG1 = 0x0c0d11;
constexpr uint32_t C_FACE = 0xdcdde0, C_PLATE = 0xe9eaec, C_STRIP = 0xf8f8f8, C_PILL = 0x1c1c1e;
constexpr uint32_t C_INK = 0x141414, C_BLUE = 0x2470d0, C_ORANGE = 0xf26b2a, C_GREEN = 0x33c98d;
constexpr uint32_t C_GREYBOX = 0xd2d3d6, C_CYAN = 0x18a8dc, C_ACC = 0x38d6ff;

inline uint32_t mix(uint32_t a, uint32_t b, float t) {
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  int r = ((a >> 16) & 255) + (((int)((b >> 16) & 255) - (int)((a >> 16) & 255)) * t);
  int g = ((a >> 8) & 255) + (((int)((b >> 8) & 255) - (int)((a >> 8) & 255)) * t);
  int bl = (a & 255) + (((int)(b & 255) - (int)(a & 255)) * t);
  return (r << 16) | (g << 8) | bl;
}

// legends printed on the strip above each key: main (black), shifted (blue, small)
const char* MAIN[4][14] = {
    {"`", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=", ""},
    {"", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "[", "]", "\\"},
    {"", "", "A", "S", "D", "F", "G", "H", "J", "K", "L", ";", "'", ""},
    {"", "", "", "Z", "X", "C", "V", "B", "N", "M", ",", ".", "/", ""}};
const char* SHIFT[4][14] = {
    {"~", "!", "@", "#", "$", "%", "^", "&", "*", "(", ")", "_", "+", ""},
    {"", "", "", "", "", "", "", "", "", "", "", "{", "}", "|"},
    {"", "", "", "", "", "", "", "", "", "", "", ":", "\"", ""},
    {"", "", "", "", "", "", "", "", "", "", "<", ">", "?", ""}};
int arrowOf(int r, int c) {
  if (r == 2 && c == 11) return 1;
  if (r == 3 && c == 11) return 2;
  if (r == 3 && c == 10) return 3;
  if (r == 3 && c == 12) return 4;
  return 0;
}

lgfx::LGFX_Sprite* newCanvas(int w, int h) {
  auto* s = new lgfx::LGFX_Sprite();
  s->setColorDepth(24);
  s->setPsram(false);
  s->createSprite(w, h);
  return s;
}

// ------------------------------------------------------------------ drawing helpers at K x
struct Painter {
  lgfx::LGFX_Sprite& s;
  void rrect(float x, float y, float w, float h, float r, uint32_t c) { s.fillSmoothRoundRect(x * K, y * K, w * K, h * K, r * K, c); }
  void rect(float x, float y, float w, float h, uint32_t c) { s.fillRect(x * K, y * K, w * K, h * K, c); }
  void vgrad(float x, float y, float w, float h, float r, uint32_t c0, uint32_t c1) {
    rrect(x, y, w, h, r, c0);
    int X = x * K, Y = y * K, W = w * K, H = h * K, R = r * K;
    for (int j = 0; j < H; j++) {
      int inset = 0;
      if (j < R) inset = R - (int)sqrtf((float)R * R - (float)(R - j) * (R - j));
      else if (j > H - R) inset = R - (int)sqrtf(std::max(0.0f, (float)R * R - (float)(j - (H - R)) * (j - (H - R))));
      inset += 1;
      if (W - 2 * inset > 0) s.drawFastHLine(X + inset, Y + j, W - 2 * inset, mix(c0, c1, (float)j / H));
    }
  }
  void circle(float x, float y, float r, uint32_t c) { s.fillSmoothCircle(x * K, y * K, r * K, c); }
  void text(const char* t, float x, float y, const lgfx::IFont* f, uint32_t c, int datum, float size = 1) {
    s.setFont(f);
    s.setTextSize(size * K);
    s.setTextDatum(datum);
    s.setTextColor(c);
    s.drawString(t, x * K, y * K);
  }
  void tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t c) {
    s.fillTriangle(x0 * K, y0 * K, x1 * K, y1 * K, x2 * K, y2 * K, c);
  }
  // text turned 90 degrees (reads bottom to top), drawn on a background colour
  void textUp(const char* t, float cx, float cy, const lgfx::IFont* f, uint32_t c, float size, uint32_t bg) {
    lgfx::LGFX_Sprite tmp;
    tmp.setColorDepth(24);
    tmp.setFont(f);
    tmp.setTextSize(size * K);
    int w = tmp.textWidth(t) + 4, h = tmp.fontHeight() + 2;
    if (!tmp.createSprite(w, h)) return;
    tmp.fillScreen(bg);
    tmp.setTextColor(c);
    tmp.setTextDatum(middle_center);
    tmp.drawString(t, w / 2, h / 2);
    tmp.pushRotateZoom(&s, cx * K, cy * K, -90, 1, 1);
  }
  void line(float x0, float y0, float x1, float y1, float w, uint32_t c) { s.drawWideLine(x0 * K, y0 * K, x1 * K, y1 * K, w * K, c); }
};
const lgfx::IFont* BOLD = &fonts::FreeSansBold18pt7b;   // cap height ~25 px at size 1
const lgfx::IFont* REG = &fonts::FreeSans18pt7b;

float keyCX(int c) { return KPX0 + c * KPX; }
void keyRect(int r, int c, int& x, int& y, int& w, int& h) {  // the black pill
  x = (int)(keyCX(c) - PILLW / 2); y = STRIP0 + r * ROWP + PILLY; w = PILLW; h = PILLH;
}

// a coloured label box on the legend strip (fn, Aa, tab, ctrl, opt, alt)
void labelBox(Painter& p, int r, int c, uint32_t bg, const char* t, uint32_t fg) {
  float cx = keyCX(c), y = STRIP0 + r * ROWP;
  p.rect(cx - 37, y + 4, 74, STRIPH - 8, bg);
  p.text(t, cx, y + STRIPH / 2.0f + 1, BOLD, fg, middle_center, 0.8f);
}

void drawLegends(Painter& p) {
  for (int r = 0; r < 4; r++) {
    float y = STRIP0 + r * ROWP;
    p.rrect(DX + 18, y, DW - 36, STRIPH, 5, C_STRIP);
    for (int c = 0; c < 14; c++) {
      float cx = keyCX(c), cy = y + STRIPH / 2.0f + 2;
      const char* m = MAIN[r][c];
      const char* sh = SHIFT[r][c];
      if (int a = arrowOf(r, c)) {  // orange arrow with the symbol on it
        uint32_t o = C_ORANGE;
        float ax = cx - 6, ay = cy;
        if (a == 1) p.tri(ax - 18, ay + 10, ax + 18, ay + 10, ax, ay - 12, o);
        if (a == 2) p.tri(ax - 18, ay - 10, ax + 18, ay - 10, ax, ay + 12, o);
        if (a == 3) p.tri(ax + 12, ay - 14, ax + 12, ay + 14, ax - 16, ay, o);
        if (a == 4) p.tri(ax - 12, ay - 14, ax - 12, ay + 14, ax + 16, ay, o);
        p.text(m, ax, cy + 1, BOLD, C_INK, middle_center, 1.0f);
        p.text(sh, cx + 18, y + 14, BOLD, C_BLUE, middle_center, 0.74f);
        continue;
      }
      if (*m) {
        p.text(m, cx - (*sh ? 8 : 0), cy + 1, BOLD, C_INK, middle_center, 1.0f);
        if (*sh) p.text(sh, cx + 13, y + 15, BOLD, C_BLUE, middle_center, 0.74f);
      }
    }
  }
  // special keys
  float y0 = STRIP0;
  {  // esc: orange tab over ` ~
    float cx = keyCX(0);
    p.rect(cx - 38, y0 + 2, 50, 20, C_ORANGE);
    p.text("esc", cx - 13, y0 + 12, BOLD, 0xffffff, middle_center, 0.62f);
  }
  {  // del: black box, orange tab, white arrow
    float cx = keyCX(13);
    p.rect(cx - 37, y0 + 4, 74, STRIPH - 8, C_INK);
    p.rect(cx - 2, y0 + 4, 39, 17, C_ORANGE);
    p.text("del", cx + 17, y0 + 12, BOLD, 0xffffff, middle_center, 0.6f);
    p.tri(cx - 26, y0 + 31, cx - 12, y0 + 22, cx - 12, y0 + 40, 0xffffff);
    p.rect(cx - 13, y0 + 27, 22, 8, 0xffffff);
  }
  labelBox(p, 1, 0, C_GREYBOX, "tab", C_INK);
  labelBox(p, 2, 0, C_ORANGE, "fn", 0xffffff);
  labelBox(p, 2, 1, 0x2e6db4, "Aa", 0xffffff);
  labelBox(p, 3, 0, C_GREYBOX, "ctrl", C_INK);
  labelBox(p, 3, 1, C_GREEN, "opt", C_INK);
  labelBox(p, 3, 2, C_GREYBOX, "alt", C_INK);
  {  // ok: black box, return arrow
    float cx = keyCX(13), y = STRIP0 + 2 * ROWP;
    p.rect(cx - 37, y + 4, 74, STRIPH - 8, C_INK);
    p.text("ok", cx - 15, y + 14, BOLD, 0xffffff, middle_center, 0.62f);
    p.rect(cx + 18, y + 10, 7, 20, 0xffffff);
    p.rect(cx - 4, y + 24, 29, 7, 0xffffff);
    p.tri(cx - 16, y + 27, cx - 2, y + 18, cx - 2, y + 37, 0xffffff);
  }
  {  // space: a bracket
    float cx = keyCX(13), y = STRIP0 + 3 * ROWP + STRIPH / 2.0f;
    p.rect(cx - 22, y + 4, 44, 6, C_INK);
    p.rect(cx - 22, y - 6, 6, 14, C_INK);
    p.rect(cx + 16, y - 6, 6, 14, C_INK);
  }
}

void drawPill(Painter& p, int r, int c, bool down) {
  int x, y, w, h;
  keyRect(r, c, x, y, w, h);
  if (!down) {
    p.rrect(x - 1, y + 1, w + 2, h + 1, h / 2.0f, 0xb3b5b9);           // shadow on the face
    p.vgrad(x, y, w, h, h / 2.0f, 0x29292b, 0x111112);                 // matte black rubber
    p.vgrad(x + 6, y + 2, w - 12, h / 3.0f, h / 6.0f, 0x2f2f32, 0x29292b);
  } else {  // pushed in: lower, darker edge, lit from the side panel colour so you can see it
    p.rrect(x - 2, y - 1, w + 4, h + 4, (h + 3) / 2.0f, 0xbfc1c5);
    p.vgrad(x, y + 2, w, h, h / 2.0f, 0x46484e, 0x2a2b2f);
    p.s.drawRoundRect((x - 1) * K, (y + 1) * K, (w + 2) * K, (h + 2) * K, (h / 2 + 1) * K, C_ACC);
  }
}

void drawScrew(Painter& p, float x, float y) {
  p.circle(x, y + 1, 15, 0xb9bbbf);
  p.circle(x, y, 14, 0xc7c9cd);
  p.circle(x, y, 11, 0xa7aaaf);
  p.circle(x - 1, y - 1, 10, 0xdadcdf);
  p.circle(x, y, 4.5f, 0x55585e);
}

// The StampS3A pin-out sticker, laid out from the product photo. Positions are given in "photo units"
// (P) of a 3x zoomed crop and converted here; most of the sticker is printed sideways (angle -90, reads
// bottom to top) and the LCD-port list upside down (180).
struct Stamp {
  Painter& p;
  static constexpr float U = 0.4314f;  // photo px -> device units
  float X(float px) const { return DX + 745 + px * U; }
  float Y(float py) const { return DY + 10 + py * U; }
  // text that fits a box: len = along the text, cap = letter height (both in photo px)
  void txt(const char* t, float px, float py, const lgfx::IFont* f, uint32_t c, uint32_t bg, float len, float cap, float angle = -90) {
    lgfx::LGFX_Sprite tmp;
    tmp.setColorDepth(24);
    tmp.setFont(f);
    tmp.setTextSize(1);
    float fh = tmp.fontHeight(), tw = tmp.textWidth(t);
    if (tw <= 0) return;
    float sz = cap * U * K / (0.62f * fh);       // cap height ~ 62% of the line height
    sz = std::max(0.2f, sz);
    int isz = std::max(1, (int)ceilf(sz * 2));  // draw a little big, shrink while rotating (smooth)
    tmp.setTextSize(isz / 2.0f);
    int w = tmp.textWidth(t) + 6, h = tmp.fontHeight() + 4;
    if (!tmp.createSprite(w, h)) return;
    tmp.fillScreen(bg);
    tmp.setTextColor(c);
    tmp.setTextDatum(middle_center);
    tmp.drawString(t, w / 2, h / 2 + 1);
    float zy = sz / (isz / 2.0f);
    float zx = len > 0 ? (len * U * K) / (tmp.textWidth(t)) : zy;
    tmp.pushRotateZoomWithAA(&p.s, X(px) * K, Y(py) * K, angle, zx, zy, bg);
  }
  void circ(float px, float py, float pr, uint32_t c) { p.circle(X(px), Y(py), pr * U, c); }
  void box(float x0, float y0, float x1, float y1, float r, uint32_t c) { p.rrect(X(x0), Y(y0), (x1 - x0) * U, (y1 - y0) * U, r * U, c); }
  void ring(float x0, float y0, float x1, float y1, float r, uint32_t c) {
    p.s.drawRoundRect(X(x0) * K, Y(y0) * K, (x1 - x0) * U * K, (y1 - y0) * U * K, r * U * K, c);
  }
  // a numbered pin dot with the number turned sideways
  void pin(float px, float py, const char* n, uint32_t c, uint32_t ink = 0x111111) {
    circ(px, py, 21, c);
    txt(n, px, py, BOLD, ink, c, strlen(n) > 1 ? 26 : 13, 22);
  }
  // a small sideways label under / next to a pin
  void lab(float px, float py, const char* t, float len, float cap = 13, uint32_t c = 0x222222) { txt(t, px, py, BOLD, c, 0xf3f3f2, len, cap); }
};

void drawStamp(Painter& p, bool pressed) {
  Stamp st{p};
  const uint32_t W = 0xf3f3f2, BLUE = 0x1aa3e8, SKY = 0x3cc0f0, RED = 0xe2312b, YEL = 0xe8d630, GRN = 0x3cc87a;
  // module: black frame, white sticker, USB-C peeking out on the right
  p.rrect(DX + DW - 18, DY + 84, 22, 90, 6, 0x8d9095);
  p.rrect(DX + DW - 13, DY + 96, 13, 66, 4, 0x5f6266);
  st.box(28, 18, 790, 566, 40, 0x1b1b1c);
  st.box(52, 34, 770, 552, 22, W);
  // dashed boxes
  for (int i = 0; i < 40; i++) {  // around STAMP / ESP32
    float y = 55 + i * 10;
    if (y < 440) { p.rect(st.X(62), st.Y(y), 1.2f, 4 * Stamp::U, 0xb8b8b8); p.rect(st.X(213), st.Y(y), 1.2f, 4 * Stamp::U, 0xb8b8b8); }
  }
  for (int i = 0; i < 16; i++) { p.rect(st.X(62 + i * 10), st.Y(48), 4 * Stamp::U, 1.2f, 0xb8b8b8); p.rect(st.X(62 + i * 10), st.Y(445), 4 * Stamp::U, 1.2f, 0xb8b8b8); }
  for (int i = 0; i < 18; i++) { p.rect(st.X(600 + i * 9), st.Y(168), 4 * Stamp::U, 1.2f, 0xb8b8b8); p.rect(st.X(600 + i * 9), st.Y(430), 4 * Stamp::U, 1.2f, 0xb8b8b8); }
  for (int i = 0; i < 28; i++) p.rect(st.X(596), st.Y(170 + i * 9), 1.2f, 4 * Stamp::U, 0xb8b8b8);
  // STAMP S3A, ESP32 / S3FN8 / 3D-ANT
  st.txt("STAMP", 108, 338, REG, 0x1e1e1e, W, 205, 52);
  st.txt("S3A", 108, 142, BOLD, RED, W, 175, 58);
  st.txt("ESP32", 162, 285, REG, RED, W, 90, 30);
  st.txt("S3FN8", 194, 290, BOLD, 0x1f6fd1, W, 108, 30);
  st.txt("3D-ANT", 192, 137, REG, 0x1e1e1e, W, 155, 32);
  st.box(127, 358, 207, 438, 12, 0xe2532a);                         // espressif logo
  for (int i = 0; i < 3; i++) p.s.drawCircle(st.X(150) * K, st.Y(415) * K, (14 + i * 11) * Stamp::U * K, W);
  p.circle(st.X(150), st.Y(415), 4 * Stamp::U, W);
  // M5 STACK, model text, certification marks
  st.txt("M5", 250, 90, REG, 0x1f6fd1, W, 70, 42);
  st.txt("STACK", 285, 95, BOLD, 0x1e1e1e, W, 50, 13);
  st.txt("Model Name: M5Cardputer", 232, 262, REG, 0x333333, W, 170, 13);
  st.txt("FCC ID:2AN3WM5CARDPUTER", 254, 268, REG, 0x333333, W, 214, 13);
  st.txt("219-249271", 300, 222, REG, 0x1e1e1e, W, 160, 26);
  p.s.drawCircle(st.X(300) * K, st.Y(330) * K, 13 * Stamp::U * K, 0x333333);
  st.txt("R", 300, 330, BOLD, 0x333333, W, 0, 14);
  p.s.drawCircle(st.X(298) * K, st.Y(388) * K, 20 * Stamp::U * K, 0x333333);  // (Japanese mark)
  p.s.drawCircle(st.X(298) * K, st.Y(388) * K, 9 * Stamp::U * K, 0x333333);
  // crossed-out bin
  p.s.drawRect(st.X(352) * K, st.Y(362) * K, 40 * Stamp::U * K, 44 * Stamp::U * K, 0x333333);
  p.line(st.X(340), st.Y(352), st.X(410), st.Y(420), 0.8f, 0x333333);
  p.line(st.X(410), st.Y(352), st.X(340), st.Y(420), 0.8f, 0x333333);
  // BTN 0 (= G0): black pill, orange 0, yellow DOWNLOAD MODE
  float off = pressed ? 2 : 0;
  p.rrect(G0X, G0Y + off, G0W, G0H, 16, pressed ? 0x2a2a2c : 0x151516);
  p.circle(G0X + G0W / 2.0f, G0Y + 21 + off, 15, 0xf2702a);
  st.txt("0", 377, 175 + off / Stamp::U, REG, W, 0xf2702a, 0, 42);
  st.txt("BTN", 364, 290 + off / Stamp::U, BOLD, W, pressed ? 0x2a2a2c : 0x151516, 78, 34);
  st.txt("DOWNLOAD", 395, 275 + off / Stamp::U, BOLD, 0xf2d03a, pressed ? 0x2a2a2c : 0x151516, 100, 10);
  st.txt("MODE", 409, 275 + off / Stamp::U, BOLD, 0xf2d03a, pressed ? 0x2a2a2c : 0x151516, 44, 10);
  if (pressed) p.s.drawRoundRect((G0X - 2) * K, G0Y * K, (G0W + 4) * K, (G0H + 4) * K, 17 * K, C_ACC);
  // CE, FCC, USB, D-/D+, OTG/SERIAL
  st.txt("CE", 472, 192, REG, 0x111111, W, 100, 58);
  st.txt("FCC", 472, 295, BOLD, 0x111111, W, 96, 52);
  p.rect(st.X(440), st.Y(355), 8 * Stamp::U, 65 * Stamp::U, 0x111111);
  st.txt("USB", 547, 352, BOLD, 0x111111, W, 132, 50);
  st.txt("D-:G19", 527, 215, REG, 0x111111, W, 100, 22);
  st.txt("D+:G20", 555, 215, REG, 0x111111, W, 100, 22);
  st.box(562, 283, 600, 448, 18, 0xe8327c);
  st.txt("OTG/SERIAL", 581, 365, BOLD, W, 0xe8327c, 150, 22);
  st.txt("M5Stack", 478, 395, REG, 0x555555, W, 40, 9);
  st.txt("Technology", 490, 398, REG, 0x555555, W, 56, 9);
  st.txt("Co., Ltd", 502, 395, REG, 0x555555, W, 40, 9);
  // top row of pins
  st.box(302, 42, 342, 94, 18, 0xe24a2a); st.txt("3V3", 322, 68, BOLD, W, 0xe24a2a, 40, 16);
  st.pin(355, 105, "46", GRN);  st.lab(360, 65, "GP", 24);
  st.pin(402, 70, "43", SKY);   st.lab(404, 118, "U0TX", 28, 10);
  st.pin(440, 120, "42", YEL);  st.lab(440, 72, "MMS", 30, 10);
  st.pin(480, 70, "44", SKY);   st.lab(483, 118, "U0Rx", 32, 11);
  st.pin(516, 122, "41", YEL);  st.lab(518, 72, "MDI", 30, 11);
  st.circ(553, 68, 21, 0xa040d8); st.txt("EN", 553, 68, BOLD, W, 0xa040d8, 22, 18); st.lab(556, 118, "RST", 30, 11);
  st.pin(592, 122, "40", YEL);  st.lab(594, 72, "MDO", 30, 11);
  st.box(612, 92, 652, 152, 18, 0xf4b6bd); st.lab(632, 120, "GPIO", 34, 12);
  st.circ(632, 66, 21, 0xf2702a); st.txt("0", 632, 66, REG, W, 0xf2702a, 0, 26);
  st.pin(680, 70, "39", YEL);   st.lab(672, 125, "G21", 30, 12); st.lab(688, 125, "RGB", 28, 11, 0xe2312b);
  st.lab(703, 125, "STATUS", 32, 8);
  st.box(712, 70, 750, 130, 18, 0x1b1b1c); st.txt("GND", 731, 100, BOLD, W, 0x1b1b1c, 40, 18);
  // LCD port list (printed upside down)
  const char* lcd[] = {"12-G37/CS", "11-3V3", "10-G36/SCK", "9-G35/DAT", "8-G34/RS", "7-G33/RST", "6-GND",
                       "5-BL-G38", "4-G16", "3-G17", "2-G18", "1-5V"};
  const uint32_t lc[] = {0x1f6fd1, 0xe2312b, 0x1f6fd1, 0x1f6fd1, 0x1f6fd1, 0x1f6fd1, 0x111111, 0xe2312b, 0x1e9a55, 0x1e9a55, 0x1e9a55, 0xe2312b};
  st.box(716, 172, 758, 428, 4, 0xf4b6bd);
  for (int i = 0; i < 12; i++) {
    float y = 184 + i * 20.5f;
    if (i < 8) st.box(604, y - 9, 714, y + 9, 2, i == 1 ? 0xfde3e6 : W);
    float len = 11.5f * strlen(lcd[i]);
    st.txt(lcd[i], 712 - len / 2, y, BOLD, lc[i], i == 1 ? 0xfde3e6 : W, len, 11, 180);
  }
  st.txt("LCD.PORT", 737, 255, BOLD, 0x6a1020, 0xf4b6bd, 110, 15, 90);
  st.txt("Ext.", 737, 395, BOLD, 0x6a1020, 0xf4b6bd, 38, 15, 90);
  st.txt("BACKSIDE", 590, 372, BOLD, 0x1f6fd1, W, 58, 9, -60);
  // GPIO+ADC with the numbered pins along the bottom
  st.txt("GPIO+ADC", 300, 448, BOLD, 0x1e1e1e, W, 120, 16, 180);
  p.line(st.X(95), st.Y(462), st.X(440), st.Y(462), 0.5f, 0xb8b8b8);
  const float bx[] = {90, 130, 165, 205, 245, 280, 320, 355, 395, 430};
  for (int i = 0; i < 10; i++) {
    char n[4]; snprintf(n, sizeof n, "%d", i + 1);
    st.circ(bx[i], (i & 1) ? 490 : 525, 21, SKY);
    st.txt(n, bx[i], (i & 1) ? 490 : 525, BOLD, 0x10335a, SKY, i == 9 ? 26 : 13, 22);
  }
  st.box(458, 470, 496, 532, 18, 0x1b1b1c); st.txt("GND", 477, 500, BOLD, W, 0x1b1b1c, 40, 18);
  st.pin(515, 462, "11", GRN);  st.lab(522, 520, "GPIO", 36, 12);
  st.box(533, 485, 571, 555, 18, 0xe24a2a); st.txt("5V", 552, 520, BOLD, W, 0xe24a2a, 26, 22);
  st.pin(590, 462, "12", GRN);  st.lab(596, 520, "GPIO", 36, 12);
  st.pin(632, 525, "13", YEL);  st.lab(632, 468, "SDA", 34, 13);
  st.pin(670, 462, "14", GRN);  st.lab(676, 520, "GPIO", 36, 12);
  st.pin(710, 520, "15", 0xc8c8c8); st.lab(712, 466, "SCL", 32, 13);
}

void drawBody(lgfx::LGFX_Sprite& s, bool pressed) {
  Painter p{s};
  // background + soft shadow
  for (int j = 0; j < LH * K; j++) s.drawFastHLine(0, j, LW_NOPANEL * K, mix(C_BG0, C_BG1, (float)j / (LH * K)));
  for (int i = 16; i >= 1; i--)
    p.rrect(DX - i + 8, DY - i + 22, DW + 2 * i - 16, DH + 2 * i - 12, 26 + i, mix(0x030304, C_BG0, i / 16.0f));
  // dark grey back shell peeking out under the white front
  p.rrect(DX + 6, DY + 14, DW - 12, DH + 4, 22, 0x3d4045);
  p.rrect(DX + 6, DY + 14, DW - 12, DH - 2, 22, 0x55595f);
  // white front
  p.rrect(DX - 1, DY - 1, DW + 2, DH + 2, 25, 0xbfc1c5);
  p.vgrad(DX, DY, DW, DH, 24, 0xf1f2f3, 0xd7d8db);
  // top plate around the screen and the keyboard base
  p.vgrad(DX + 10, DY + 272, DW - 20, DH - 282, 16, 0xcfd0d3, 0xd6d7da);
  p.rrect(DX + 8, DY + 12, DW - 16, 262, 18, 0xbdbfc3);              // shadow of the raised top
  p.vgrad(DX + 8, DY + 8, DW - 16, 260, 18, 0xf0f1f2, 0xe2e3e6);
  // CARDPUTER ADV label
  p.rrect(DX + 17, DY + 17, 236, 232, 10, 0xd6d7da);
  p.rrect(DX + 18, DY + 18, 234, 230, 9, 0xf4f4f5);
  float lx0 = DX + 32, ly0 = DY + 30, lx1 = DX + 240, ly1 = DY + 158;
  for (int i = 0; i < 4; i++) {  // cyan corner brackets
    float cx = i & 1 ? lx1 : lx0, cy = i & 2 ? ly1 : ly0;
    float sx = i & 1 ? -1 : 1, sy = i & 2 ? -1 : 1;
    p.rect(std::min(cx, cx + sx * 16), cy - (sy < 0 ? 3 : 0), 16, 3, C_CYAN);
    p.rect(cx - (sx < 0 ? 3 : 0), std::min(cy, cy + sy * 16), 3, 16, C_CYAN);
  }
  p.text("CARDPUTER", DX + 136, DY + 64, REG, 0x262626, middle_center, 0.74f);
  p.text("ADV", DX + 136, DY + 117, BOLD, 0x111111, middle_center, 1.62f);
  // mic: orange microphone icon + two slots
  float mx = DX + 116, my = DY + 176;
  p.rrect(mx - 7, my - 16, 14, 24, 7, C_ORANGE);
  p.line(mx - 12, my + 1, mx - 10, my + 9, 2.5f, C_ORANGE);
  p.line(mx + 12, my + 1, mx + 10, my + 9, 2.5f, C_ORANGE);
  p.line(mx - 10, my + 9, mx + 10, my + 9, 2.5f, C_ORANGE);
  p.line(mx, my + 10, mx, my + 18, 3, C_ORANGE);
  p.rrect(mx - 11, my + 50, 5, 20, 2, 0x222222);
  p.rrect(mx + 3, my + 50, 5, 20, 2, 0x222222);
  drawScrew(p, DX + 170, DY + 232);
  drawScrew(p, DX + 716, DY + 230);
  // screen: black glass bezel, LCD almost edge to edge
  p.rrect(DX + 264, DY + 32, 344, 206, 15, 0x0a0a0b);
  p.vgrad(DX + 266, DY + 34, 340, 202, 14, 0x232326, 0x111113);
  p.rect(SX - 2, SY - 2, SCRW + 4, SCRH + 4, 0x050506);
  // embossed M5
  p.text("M5", DX + 680, DY + 76, REG, 0xfdfdfd, middle_center, 2.7f);
  p.text("M5", DX + 683, DY + 79, REG, 0xcacbcf, middle_center, 2.7f);
  p.text("M5", DX + 681.5f, DY + 77.5f, REG, 0xe7e8ea, middle_center, 2.7f);
  drawStamp(p, pressed);
  // keyboard
  drawLegends(p);
  for (int r = 0; r < 4; r++)
    for (int c = 0; c < 14; c++) drawPill(p, r, c, pressed);
}

// ------------------------------------------------------------------ window state
SDL_Window* win;
SDL_Renderer* ren;
SDL_Texture *texBody, *texPressed, *texLcd, *texLcdBig, *texGlare, *texPanel;
bool showPanel = true, fullscreen = false;
float scale = 1, offX = 0, offY = 0;
int heldMouseKey = -1;               // key index held with the mouse
std::map<int, int> holdCount;        // key index -> number of sources holding it
std::vector<int> latched;            // modifier keys latched by mouse clicks
bool g0Mouse = false, g0Kbd = false;
int lcdMap[240 * 135];               // landscape pixel -> index in the panel buffer
std::string status;

int keyIndex(int r, int c) { return r * 14 + c; }
bool isModifier(int k) { return k == keyIndex(2, 0) || k == keyIndex(2, 1) || k == keyIndex(3, 0) || k == keyIndex(3, 1) || k == keyIndex(3, 2); }

void press(int k) { if (holdCount[k]++ == 0) sim::keyEvent(k % 14, k / 14, true); }
void release(int k) {
  auto it = holdCount.find(k);
  if (it == holdCount.end() || it->second <= 0) return;
  if (--it->second == 0) sim::keyEvent(k % 14, k / 14, false);
}
void releaseLatched() { for (int k : latched) release(k); latched.clear(); }

int layoutWidth() { return showPanel ? LW : LW_NOPANEL; }
void updateScale() {
  int w, h;
  SDL_GetRendererOutputSize(ren, &w, &h);
  scale = std::min((float)w / layoutWidth(), (float)h / LH);
  offX = (w - layoutWidth() * scale) / 2;
  offY = (h - LH * scale) / 2;
}
SDL_FRect toWin(float x, float y, float w, float h) { return {offX + x * scale, offY + y * scale, w * scale, h * scale}; }

void computeLcdMap() {
  // find where the panel memory keeps each landscape pixel (setRotation(1), as the firmware uses)
  lgfx::LGFX_Sprite t;
  t.setColorDepth(16);
  t.createSprite(135, 240);
  t.setRotation(1);
  auto idx = [&](int x, int y) {
    t.fillScreen(0);
    t.drawPixel(x, y, 0xffff);
    auto* b = (uint16_t*)t.getBuffer();
    for (int i = 0; i < 135 * 240; i++) if (b[i]) return i;
    return 0;
  };
  int i00 = idx(0, 0), i10 = idx(1, 0), i01 = idx(0, 1);
  int bx0 = i00 % 135, by0 = i00 / 135;
  int dxx = i10 % 135 - bx0, dxy = i10 / 135 - by0, dyx = i01 % 135 - bx0, dyy = i01 / 135 - by0;
  for (int y = 0; y < 135; y++)
    for (int x = 0; x < 240; x++) lcdMap[y * 240 + x] = (by0 + x * dxy + y * dyy) * 135 + bx0 + x * dxx + y * dyx;
  t.deleteSprite();
}

SDL_Texture* upload(lgfx::LGFX_Sprite& s, bool linear) {
  SDL_Texture* t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_BGR24, SDL_TEXTUREACCESS_STATIC, s.width(), s.height());
  // LGFX keeps 24-bit pixels as bytes r,g,b in memory
  SDL_UpdateTexture(t, nullptr, s.getBuffer(), s.width() * 3);
  SDL_SetTextureScaleMode(t, linear ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
  return t;
}

void buildGlare() {
  // a faint diagonal reflection on the glass
  const int w = 256, h = 144;
  std::vector<uint32_t> px(w * h);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      float d = (x * 0.55f + y) / (w * 0.55f + h);
      float a = d < 0.42f ? 0.075f * (1 - d / 0.42f) + 0.015f : 0.0f;
      float edge = std::max(0.0f, 1 - std::min({x, y, w - 1 - x, h - 1 - y}) / 3.0f) * 0.10f;
      px[y * w + x] = ((uint32_t)((a + edge) * 255) << 24) | 0xffffff;
    }
  texGlare = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
  SDL_UpdateTexture(texGlare, nullptr, px.data(), w * 4);
  SDL_SetTextureBlendMode(texGlare, SDL_BLENDMODE_BLEND);
  SDL_SetTextureScaleMode(texGlare, SDL_ScaleModeLinear);
}

// ------------------------------------------------------------------ side panel
constexpr int MX = PX, MY = PY + 150, MW = 448, MH = 252;  // zoomed copy of the screen
struct Btn { const char* label; int x, y, w, h; int id; };
const Btn buttons[] = {{"G0", PX + 0, PY + 680, 84, 44, 1}, {"SHAKE", PX + 94, PY + 680, 110, 44, 2},
                       {"PHOTO", PX + 214, PY + 680, 102, 44, 3}, {"RESET", PX + 326, PY + 680, 84, 44, 4}};
int btnFlash = 0; uint32_t btnFlashT = 0;

void drawPanel() {
  static lgfx::LGFX_Sprite* s = nullptr;
  const int O = LW_NOPANEL, W = LW - O, H = LH;  // the panel picture starts right after the device picture
  if (!s) s = newCanvas(W * K, H * K);
  Painter p{*s};
  for (int j = 0; j < H * K; j++) s->drawFastHLine(0, j, W * K, mix(C_BG0, C_BG1, (float)j / (H * K)));
  auto T = [&](const char* t, int x, int y, const lgfx::IFont* f, uint32_t c, float sz = 1, int d = top_left) { p.text(t, x - O, y, f, c, d, sz); };
  T(emu::active ? "EMULATOR" : "WAVE OS", PX, PY + 2, &fonts::FreeSansBold24pt7b, 0xffffff, 0.95f);
  char v[96];
  if (emu::active) snprintf(v, sizeof v, "%s  -  Cardputer ADV (ESP32-S3)", emu::name().c_str());
  else snprintf(v, sizeof v, "firmware %s  -  Cardputer ADV simulator", FW_VER);
  T(v, PX, PY + 52, &fonts::FreeSans12pt7b, 0x8a93a0, 0.6f);
  // status pill
  uint32_t sc = sim::power == sim::RUNNING ? 0x3ddc84 : sim::power == sim::LIGHT_SLEEP ? 0xffc14a : 0x7d8590;
  p.rrect(PX - O, PY + 84, MW, 40, 12, 0x161a22);
  p.circle(PX - O + 22, PY + 104, 7, sc);
  T(status.c_str(), PX + 40, PY + 104, &fonts::FreeSansBold12pt7b, 0xe6e9ee, 0.62f, middle_left);
  // frame for the zoomed screen (the picture itself is drawn every frame)
  p.rrect(MX - O - 6, MY - 6, MW + 12, MH + 12, 10, 0x2a3040);
  p.rrect(MX - O - 4, MY - 4, MW + 8, MH + 8, 8, 0x050506);
  T("ZOOMED SCREEN", PX, MY + MH + 12, &fonts::FreeSansBold12pt7b, 0x5d6672, 0.45f);
  // key help, two columns
  struct Row { const char* a; const char* b; };
  const Row rows[] = {{"Esc", "back"},        {"F1", "G0 button"},
                      {"Arrows", "Fn + ; . , /"}, {"F5", "shake"},
                      {"Backspace", "del"},   {"F6-F9", "tilt"},
                      {"Delete", "Fn + del"}, {"F10", "hide this panel"},
                      {"Caps Lock", "Fn"},    {"F11", "fullscreen"},
                      {"Left Win", "opt"},    {"F12", "screenshot"},
                      {"Mouse", "click keys"}, {"Fn/Shift click", "stays held"}};
  int y0 = PY + 450;
  T("CONTROLS", PX, y0, &fonts::FreeSansBold12pt7b, C_ACC, 0.55f);
  for (int i = 0; i < 14; i++) {
    int x = PX + (i & 1) * 236, y = y0 + 26 + (i / 2) * 25;
    T(rows[i].a, x, y, &fonts::FreeSansBold12pt7b, 0xd0d4da, 0.52f);
    T(rows[i].b, x + 102, y, &fonts::FreeSans12pt7b, 0x9aa3ae, 0.52f);
  }
  char info[160];
  if (emu::active) snprintf(info, sizeof info, "emulated ESP32-S3  -  no sound / Wi-Fi in this mode");
  else snprintf(info, sizeof info, "sound %s   backlight %d%%   cpu %u MHz", cfg.mute ? "muted (Fn+M)" : "on",
           M5Cardputer.Display.getBrightness() * 100 / 255, (unsigned)sim::cpuMHz());
  T(info, PX, PY + 654, &fonts::FreeSans12pt7b, 0x7d8794, 0.5f);
  for (auto& b : buttons) {
    bool fl = btnFlash == b.id && millis() - btnFlashT < 180;
    p.rrect(b.x - O, b.y, b.w, b.h, 12, fl ? 0x2b6f86 : 0x1d222c);
    p.s.drawRoundRect((b.x - O) * K, b.y * K, b.w * K, b.h * K, 12 * K, fl ? C_ACC : 0x343b48);
    T(b.label, b.x + b.w / 2, b.y + b.h / 2 + 1, &fonts::FreeSansBold12pt7b, fl ? 0xffffff : 0xcfd6df, 0.6f, middle_center);
  }
  std::string sd = "SD card: " + (emu::active ? emu::sdImage() : sim::sdRoot());
  if (sd.size() > 60) sd = "SD card: ..." + sd.substr(sd.size() - 48);
  T(sd.c_str(), PX, PY + 738, &fonts::FreeSans12pt7b, 0x6f7986, 0.48f);
  if (texPanel) SDL_DestroyTexture(texPanel);
  texPanel = upload(*s, true);
}

std::string statusText() {
  if (emu::active) {
    bool on; uint32_t frames;
    emu::frame(on, frames);
    if (!emu::running()) return "EMULATOR STOPPED - press RESET";
    return frames ? (on ? "RUNNING " + emu::name() : "SCREEN OFF - running") : "BOOTING " + emu::name() + "...";
  }
  switch ((int)sim::power) {
    case sim::LIGHT_SLEEP: return "SLEEPING - press any key";
    case sim::DEEP_SLEEP: return "POWERED DOWN - press G0 (F1)";
    case sim::REBOOTING: return "RESTARTING...";
  }
  if (!M5Cardputer.Display.getBuffer()) return "BOOTING...";
  if (M5Cardputer.Display.asleep() || M5Cardputer.Display.getBrightness() == 0) return "SCREEN OFF - running";
  return "RUNNING";
}

// ------------------------------------------------------------------ frame
uint32_t lcdPx[240 * 135];

void renderLcd() {
  if (emu::active) {  // the emulated panel: 135 x 240 portrait, shown turned to landscape
    bool on; uint32_t frames;
    const uint16_t* fb = emu::frame(on, frames);
    for (int i = 0; i < 240 * 135; i++) {
      uint32_t c = 0x050607;
      if (fb && on && frames) {
        int X = i % 240, Y = i / 240;
        uint16_t v = fb[X * 135 + (134 - Y)];
        int r = ((v >> 11) & 31) * 255 / 31, g = ((v >> 5) & 63) * 255 / 63, bl = (v & 31) * 255 / 31;
        c = (std::max(r, 5) << 16) | (std::max(g, 6) << 8) | std::max(bl, 7);
      }
      lcdPx[i] = c;
    }
    SDL_UpdateTexture(texLcd, nullptr, lcdPx, 240 * 4);
    SDL_SetRenderTarget(ren, texLcdBig);
    SDL_RenderCopy(ren, texLcd, nullptr, nullptr);
    SDL_SetRenderTarget(ren, nullptr);
    return;
  }
  auto* buf = (const uint16_t*)M5Cardputer.Display.getBuffer();
  bool on = buf && sim::power == sim::RUNNING && !M5Cardputer.Display.asleep();
  int b = M5Cardputer.Display.getBrightness();
  float lvl = !on || b == 0 ? 0 : 0.30f + 0.70f * powf(b / 255.0f, 0.7f);
  int L = (int)(lvl * 256);
  for (int i = 0; i < 240 * 135; i++) {
    uint32_t c = 0x050607;
    if (L) {
      uint16_t v = buf[lcdMap[i]];
      v = (uint16_t)((v >> 8) | (v << 8));
      int r = ((v >> 11) & 31) * 255 / 31, g = ((v >> 5) & 63) * 255 / 63, bl = (v & 31) * 255 / 31;
      r = r * L >> 8; g = g * L >> 8; bl = bl * L >> 8;
      // an LCD's black is never fully black (per channel: pure blues have no red at all)
      c = (std::max(r, 5) << 16) | (std::max(g, 6) << 8) | std::max(bl, 7);
    }
    lcdPx[i] = c;
  }
  SDL_UpdateTexture(texLcd, nullptr, lcdPx, 240 * 4);
  // crisp pixels: blow up 4x with no smoothing, then scale that smoothly to the window
  SDL_SetRenderTarget(ren, texLcdBig);
  SDL_RenderCopy(ren, texLcd, nullptr, nullptr);
  SDL_SetRenderTarget(ren, nullptr);
}

void frame() {
  updateScale();
  SDL_SetRenderDrawColor(ren, 7, 8, 11, 255);
  SDL_RenderClear(ren);
  SDL_FRect d = toWin(0, 0, LW_NOPANEL, LH);
  SDL_Rect src{0, 0, LW_NOPANEL * K, LH * K};
  SDL_RenderCopyF(ren, texBody, &src, &d);
  // pressed keys come from the "pressed" picture
  for (auto& kv : holdCount) {
    if (kv.second <= 0) continue;
    int x, y, w, h;
    keyRect(kv.first / 14, kv.first % 14, x, y, w, h);
    SDL_Rect s{(x - 4) * K, (y - 3) * K, (w + 8) * K, (h + 9) * K};
    SDL_FRect dd = toWin(x - 4, y - 3, w + 8, h + 9);
    SDL_RenderCopyF(ren, texPressed, &s, &dd);
  }
  if (sim::g0Down()) {
    SDL_Rect s{(G0X - 4) * K, (G0Y - 4) * K, (G0W + 8) * K, (G0H + 10) * K};
    SDL_FRect dd = toWin(G0X - 4, G0Y - 4, G0W + 8, G0H + 10);
    SDL_RenderCopyF(ren, texPressed, &s, &dd);
  }
  renderLcd();
  SDL_FRect ld = toWin(SX, SY, SCRW, SCRH);
  SDL_RenderCopyF(ren, texLcdBig, nullptr, &ld);
  SDL_RenderCopyF(ren, texGlare, nullptr, &ld);
  if (showPanel) {
    std::string st = statusText();
    static uint32_t lastPanel = 0;
    if (st != status || millis() - lastPanel > 1000 || (btnFlash && millis() - btnFlashT < 400)) {
      status = st;
      lastPanel = millis();
      drawPanel();
      if (millis() - btnFlashT >= 400) btnFlash = 0;
    }
    SDL_FRect pd = toWin(LW_NOPANEL, 0, LW - LW_NOPANEL, LH);
    SDL_RenderCopyF(ren, texPanel, nullptr, &pd);
    SDL_FRect md = toWin(MX, MY, MW, MH);
    SDL_RenderCopyF(ren, texLcdBig, nullptr, &md);
  }
  SDL_RenderPresent(ren);
}

// ------------------------------------------------------------------ screenshots
void savePng(const std::string& path, bool whole) {
  lgfx::LGFX_Sprite s;
  s.setColorDepth(24);
  if (whole) {
    int w, h;
    SDL_GetRendererOutputSize(ren, &w, &h);
    std::vector<uint8_t> px(w * h * 3);
    SDL_RenderReadPixels(ren, nullptr, SDL_PIXELFORMAT_BGR24, px.data(), w * 3);
    s.createSprite(w, h);
    memcpy(s.getBuffer(), px.data(), px.size());
  } else {  // the LCD alone, at 2x like the window shows it
    s.createSprite(480, 270);
    for (int y = 0; y < 270; y++)
      for (int x = 0; x < 480; x++) {
        uint32_t c = lcdPx[(y / 2) * 240 + x / 2];
        s.writePixel(x, y, lgfx::color888(c >> 16, (c >> 8) & 255, c & 255));
      }
  }
  size_t len = 0;
  void* png = s.createPng(&len, 0, 0, s.width(), s.height());
  if (!png) printf("[sim] screenshot failed\n");
  if (png) {
    if (FILE* f = fopen(path.c_str(), "wb")) { fwrite(png, 1, len, f); fclose(f); printf("[sim] saved %s\n", path.c_str()); }
    free(png);
  }
}
void screenshot() {
  std::string dir = sim::exeDir() + "/screenshots";
  mkdir(dir.c_str(), 0755);
  char name[64];
  time_t t = time(nullptr);
  strftime(name, sizeof name, "/waveos-%Y%m%d-%H%M%S.png", localtime(&t));
  savePng(dir + name, false);
}

// ------------------------------------------------------------------ input
int keyAt(float lx, float ly) {
  for (int r = 0; r < 4; r++)
    for (int c = 0; c < 14; c++) {
      int x, y, w, h;
      keyRect(r, c, x, y, w, h);
      if (lx >= x - 7 && lx < x + w + 7 && ly >= y - PILLY && ly < y + h + 6) return keyIndex(r, c);
    }
  return -1;
}

std::vector<int> mapKey(SDL_Keycode k, SDL_Scancode sc) {
  const int FN = keyIndex(2, 0);
  switch (sc) {
    case SDL_SCANCODE_UP: return {FN, keyIndex(2, 11)};
    case SDL_SCANCODE_DOWN: return {FN, keyIndex(3, 11)};
    case SDL_SCANCODE_LEFT: return {FN, keyIndex(3, 10)};
    case SDL_SCANCODE_RIGHT: return {FN, keyIndex(3, 12)};
    case SDL_SCANCODE_ESCAPE: return {keyIndex(0, 0)};
    case SDL_SCANCODE_BACKSPACE: return {keyIndex(0, 13)};
    case SDL_SCANCODE_DELETE: return {FN, keyIndex(0, 13)};
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return {keyIndex(2, 13)};
    case SDL_SCANCODE_TAB: return {keyIndex(1, 0)};
    case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: return {keyIndex(2, 1)};
    case SDL_SCANCODE_LCTRL: return {keyIndex(3, 0)};
    case SDL_SCANCODE_LALT: return {keyIndex(3, 2)};
    case SDL_SCANCODE_RCTRL: case SDL_SCANCODE_CAPSLOCK: case SDL_SCANCODE_RALT: return {FN};
    case SDL_SCANCODE_LGUI: case SDL_SCANCODE_APPLICATION: return {keyIndex(3, 1)};
    case SDL_SCANCODE_SPACE: return {keyIndex(3, 13)};
    default: break;
  }
  // printable keys: find the Cardputer key with the same unshifted character
  if (k > 0 && k < 128) {
    char ch = (char)k;
    for (int r = 0; r < 4; r++)
      for (int c = 0; c < 14; c++)
        if (_key_value_map[r][c].value_first == ch && ch != (char)KEY_OPT) return {keyIndex(r, c)};
  }
  return {};
}

std::map<SDL_Scancode, std::vector<int>> pcHeld;

void onButton(int id) {
  btnFlash = id; btnFlashT = millis();
  if (id == 1) { sim::setG0(true); SDL_Delay(60); sim::setG0(false); }
  if (id == 2) sim::shake();
  if (id == 3) screenshot();
  if (id == 4) { if (emu::active) emu::restart(); else sim::reboot("poweron", nullptr); }
}

void updateTilt() {
  const Uint8* ks = SDL_GetKeyboardState(nullptr);
  float x = (ks[SDL_SCANCODE_F7] ? 0.6f : 0) - (ks[SDL_SCANCODE_F6] ? 0.6f : 0);
  float y = (ks[SDL_SCANCODE_F8] ? 0.6f : 0) - (ks[SDL_SCANCODE_F9] ? 0.6f : 0);
  sim::setTilt(x, y);
}

void handle(const SDL_Event& e) {
  switch (e.type) {
    case SDL_QUIT: fflush(stdout); _exit(0);
    case SDL_KEYDOWN: {
      if (e.key.repeat) break;  // the firmware does its own key repeat
      SDL_Scancode sc = e.key.keysym.scancode;
      if (sc == SDL_SCANCODE_F1) { g0Kbd = true; sim::setG0(true); break; }
      if (sc == SDL_SCANCODE_F5) { onButton(2); break; }
      if (sc == SDL_SCANCODE_F10) { showPanel = !showPanel; break; }
      if (sc == SDL_SCANCODE_F11) { fullscreen = !fullscreen; SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); break; }
      if (sc == SDL_SCANCODE_F12) { onButton(3); break; }
      if (sc >= SDL_SCANCODE_F6 && sc <= SDL_SCANCODE_F9) { updateTilt(); break; }
      auto keys = mapKey(e.key.keysym.sym, sc);
      if (keys.empty() || pcHeld.count(sc)) break;
      for (int k : keys) press(k);
      pcHeld[sc] = keys;
      break;
    }
    case SDL_KEYUP: {
      SDL_Scancode sc = e.key.keysym.scancode;
      if (sc == SDL_SCANCODE_F1) { g0Kbd = false; if (!g0Mouse) sim::setG0(false); break; }
      if (sc >= SDL_SCANCODE_F6 && sc <= SDL_SCANCODE_F9) { updateTilt(); break; }
      auto it = pcHeld.find(sc);
      if (it == pcHeld.end()) break;
      for (auto k = it->second.rbegin(); k != it->second.rend(); ++k) release(*k);
      pcHeld.erase(it);
      break;
    }
    case SDL_MOUSEBUTTONDOWN: {
      if (e.button.button != SDL_BUTTON_LEFT) break;
      float lx = (e.button.x - offX) / scale, ly = (e.button.y - offY) / scale;
      if (lx >= G0X - 6 && lx < G0X + G0W + 6 && ly >= G0Y - 8 && ly < G0Y + G0H + 10) { g0Mouse = true; sim::setG0(true); break; }
      if (showPanel)
        for (auto& b : buttons)
          if (lx >= b.x && lx < b.x + b.w && ly >= b.y && ly < b.y + b.h) { onButton(b.id); return; }
      int k = keyAt(lx, ly);
      if (k < 0) break;
      if (isModifier(k)) {  // click once = held for the next key, click again = let go
        auto it = std::find(latched.begin(), latched.end(), k);
        if (it != latched.end()) { latched.erase(it); release(k); }
        else { latched.push_back(k); press(k); }
        break;
      }
      heldMouseKey = k;
      press(k);
      break;
    }
    case SDL_MOUSEBUTTONUP: {
      if (e.button.button != SDL_BUTTON_LEFT) break;
      if (g0Mouse) { g0Mouse = false; if (!g0Kbd) sim::setG0(false); }
      if (heldMouseKey >= 0) { release(heldMouseKey); heldMouseKey = -1; releaseLatched(); }
      break;
    }
    case SDL_WINDOWEVENT:
      if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {  // don't leave keys stuck down
        for (auto& kv : pcHeld) for (int k : kv.second) release(k);
        pcHeld.clear();
        if (g0Kbd) { g0Kbd = false; sim::setG0(false); }
        sim::setTilt(0, 0);
      }
      break;
  }
}
}  // namespace

int main(int argc, char** argv) {
  sim::argc = argc;
  sim::argv = argv;
  setvbuf(stdout, nullptr, _IOLBF, 0);
  SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0");
  setenv("SDL_VIDEO_X11_WMCLASS", "waveos-sim", 0);      // so the desktop matches the window to its icon
  setenv("SDL_VIDEO_WAYLAND_WMCLASS", "waveos-sim", 0);
  // any-firmware mode: waveos-sim firmware.bin [--sd card.img]
  {
    const char* bin = nullptr; const char* sd = nullptr;
    for (int i = 1; i < argc; i++) {
      std::string a = argv[i];
      if ((a == "--bin" || a == "-b") && i + 1 < argc) bin = argv[++i];
      else if ((a == "--sd" || a == "-s") && i + 1 < argc) sd = argv[++i];
      else if (a.size() > 4 && a.substr(a.size() - 4) == ".bin") bin = argv[i];
      else if (a == "--help" || a == "-h") {
        printf("usage: waveos-sim                      run WAVE OS (built from source)\n"
               "       waveos-sim firmware.bin [--sd card.img]   run any Cardputer ADV firmware in the emulator\n");
        return 0;
      }
    }
    if (bin) {
      std::string err;
      if (!emu::start(bin, sd, err)) { fprintf(stderr, "[emu] %s\n", err.c_str()); return 1; }
    }
  }
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) {
    fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
    return 1;
  }
  // window size: as large as fits comfortably on this screen
  SDL_Rect usable{0, 0, 1600, 900};
  SDL_GetDisplayUsableBounds(0, &usable);
  float s0 = std::min(usable.w * 0.92f / LW, usable.h * 0.90f / LH);
  if (getenv("WAVEOS_SIM_SCALE")) s0 = atof(getenv("WAVEOS_SIM_SCALE"));
  s0 = std::max(0.4f, std::min(s0, 1.6f));
  std::string title = emu::active ? "Cardputer ADV - " + emu::name() : std::string("WAVE OS - Cardputer ADV simulator");
  win = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, (int)(LW * s0),
                         (int)(LH * s0), SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
  if (!win) { fprintf(stderr, "window: %s\n", SDL_GetError()); return 1; }
  ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC | SDL_RENDERER_TARGETTEXTURE);
  if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE | SDL_RENDERER_TARGETTEXTURE);
  SDL_SetWindowMinimumSize(win, 480, 300);
  {  // window icon: a little wave on a dark tile
    lgfx::LGFX_Sprite ic;
    ic.setColorDepth(24);
    ic.createSprite(64, 64);
    ic.fillScreen(0);
    ic.fillSmoothRoundRect(2, 2, 60, 60, 14, 0x1b2030);
    for (int x = 10; x < 54; x++) {
      float y = 32 + sinf((x - 10) / 44.0f * 6.283f) * 13;
      ic.fillSmoothCircle(x, y, 3, mix(C_ACC, 0xb05cff, (x - 10) / 44.0f));
    }
    SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormatFrom(ic.getBuffer(), 64, 64, 24, 64 * 3, SDL_PIXELFORMAT_BGR24);
    if (sf) { SDL_SetWindowIcon(win, sf); SDL_FreeSurface(sf); }
  }

  computeLcdMap();
  {
    auto* body = newCanvas(LW_NOPANEL * K, LH * K);
    drawBody(*body, false);
    texBody = upload(*body, true);
    drawBody(*body, true);
    texPressed = upload(*body, true);
    body->deleteSprite();
    delete body;
  }
  texLcd = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, 240, 135);
  SDL_SetTextureScaleMode(texLcd, SDL_ScaleModeNearest);
  texLcdBig = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_TARGET, 960, 540);
  SDL_SetTextureScaleMode(texLcdBig, SDL_ScaleModeLinear);
  buildGlare();
  status = "BOOTING...";
  drawPanel();
  frame();

  if (emu::active) sim::startIO();  // the emulator runs the firmware; keep the stdin test commands
  else {
    printf("[sim] WAVE OS simulator - SD card folder: %s\n", sim::sdRoot().c_str());
    sim::startFirmware();
  }

  uint32_t lastFrame = 0;
  for (;;) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) handle(e);
    if (emu::active) emu::pumpInput();
    std::string shot;
    while (sim::takeScreenshotRequest(shot)) {
      if (shot.rfind("key ", 0) == 0) {  // "!key Up 120": press a PC key (for scripted tests)
        char name[64] = ""; int ms = 120;
        sscanf(shot.c_str() + 4, "%63s %d", name, &ms);
        SDL_Scancode sc = SDL_GetScancodeFromName(name);
        if (sc == SDL_SCANCODE_UNKNOWN) { printf("[sim] unknown key %s\n", name); continue; }
        SDL_Event ev{}; ev.type = SDL_KEYDOWN; ev.key.keysym.scancode = sc; ev.key.keysym.sym = SDL_GetKeyFromScancode(sc);
        handle(ev);
        uint32_t t = SDL_GetTicks();
        while (SDL_GetTicks() - t < (uint32_t)ms) {
          if (emu::active) emu::pumpInput();
          frame();
          SDL_Delay(5);
          std::string sub;  // screenshots asked for while the key is down
          if (sim::takeScreenshotRequest(sub) && sub.rfind("key ", 0) && sub.rfind("btn ", 0)) savePng(sub, sub.find("win") != std::string::npos);
        }
        ev.type = SDL_KEYUP; handle(ev);
      } else if (shot.rfind("btn ", 0) == 0) onButton(atoi(shot.c_str() + 4));  // "!btn 4" = side panel button
      else savePng(shot, shot.find("win") != std::string::npos);
    }
    uint32_t now = SDL_GetTicks();
    if (now - lastFrame < 15) { SDL_Delay(2); continue; }
    lastFrame = now;
    frame();
  }
}
