// The Nuked-SC55 emulation core (an SC-55mk2) without its program around it.
// One instance only: the emulator keeps its state in globals.
#pragma once

#include <cstdint>
#include <string>

namespace sc55 {

constexpr int kRate = 66207; // the SC-55mk2's output rate

bool load(const std::string& rom_dir); // the five mk2 ROM files
void midi(uint8_t byte);
void generate(int16_t* stereo, int frames);

} // namespace sc55
