// Cardputer ADV simulator - "any firmware" mode (see emu.cpp)
#pragma once
#include <stdint.h>
#include <string>

namespace emu {
extern bool active;
bool start(const char* bin, const char* sdImage, std::string& err);
void restart();
void stop();
bool running();
const uint16_t* frame(bool& on, uint32_t& frames);  // 135 x 240 portrait panel picture, RGB565
void pumpInput();                                    // keys + G0 from the window to the emulator
std::string name();
std::string sdImage();
}
