// SPDX-License-Identifier: GPL-2.0-or-later
// generate() follows the work thread of Nuked-SC55's mcu.cpp,
// Copyright (C) 2021, 2024 nukeykt.
#include "core.hpp"

#include "lcd.h"
#include "mcu.h"
#include "mcu_interrupt.h"
#include "mcu_timer.h"
#include "midi.h"
#include "pcm.h"
#include "submcu.h"

#include <cstdio>
#include <cstring>
#include <vector>

// Parts of mcu.cpp, pcm.cpp and submcu.cpp that their headers do not declare.
extern uint8_t rom1[];
extern uint8_t rom2[];
extern int rom2_mask;
extern uint8_t waverom1[];
extern uint8_t waverom2[];
extern uint8_t sm_rom[];
void MCU_Init(void);
void MCU_Reset(void);
void MCU_PatchROM(void);
void MCU_ReadInstruction(void);
void MCU_UpdateAnalog(uint64_t cycles);
void unscramble(uint8_t* src, uint8_t* dst, int len);

// The front panel and MIDI ports of the program are not here.
int lcd_width, lcd_height;
uint32_t lcd_col1, lcd_col2;
void LCD_Init(void) {}
void LCD_UnInit(void) {}
void LCD_SetBackPath(const std::string&) {}
void LCD_Write(uint32_t, uint8_t) {}
void LCD_Enable(uint32_t) {}
void LCD_Sync(void) {}
void LCD_Update(void) {}
bool LCD_QuitRequested() { return false; }
int MIDI_Init(int) { return 0; }
void MIDI_Quit(void) {}

namespace {
std::vector<int16_t> samples; // produced and not yet taken
size_t taken = 0;
} // namespace

// Takes the place of the one in mcu.cpp (renamed there by the build).
void MCU_PostSample(int* sample) {
    for (int i = 0; i < 2; i++) {
        int v = sample[i] >> 15;
        samples.push_back(int16_t(v < INT16_MIN ? INT16_MIN : v > INT16_MAX ? INT16_MAX : v));
    }
}

namespace sc55 {

bool load(const std::string& dir) {
    auto read = [&](const char* name, std::vector<uint8_t>& data, size_t size) {
        FILE* f = std::fopen((dir + "/" + name).c_str(), "rb");
        if (!f) return false;
        data.assign(size, 0);
        const bool ok = std::fread(data.data(), 1, size, f) == size;
        std::fclose(f);
        return ok;
    };
    std::vector<uint8_t> r1, r2, w1, w2, sm;
    if (!read("rom1.bin", r1, 0x8000) || !read("rom2.bin", r2, 0x80000) || !read("waverom1.bin", w1, 0x200000) ||
        !read("waverom2.bin", w2, 0x100000) || !read("rom_sm.bin", sm, 0x1000))
        return false;
    romset = ROM_SET_MK2;
    mcu_mk1 = mcu_cm300 = mcu_st = mcu_jv880 = mcu_scb55 = mcu_sc155 = 0;
    std::memset(&mcu, 0, sizeof mcu);
    std::memcpy(rom1, r1.data(), r1.size());
    std::memcpy(rom2, r2.data(), r2.size());
    rom2_mask = int(r2.size()) - 1;
    unscramble(w1.data(), waverom1, int(w1.size()));
    unscramble(w2.data(), waverom2, int(w2.size()));
    std::memcpy(sm_rom, sm.data(), sm.size());
    MCU_Init();
    MCU_PatchROM();
    MCU_Reset();
    SM_Reset();
    PCM_Reset();
    return true;
}

void midi(uint8_t byte) { MCU_PostUART(byte); }

// The body of the emulator's work thread.
void generate(int16_t* out, int frames) {
    const size_t wanted = size_t(frames) * 2;
    while (samples.size() - taken < wanted) {
        if (!mcu.ex_ignore)
            MCU_Interrupt_Handle();
        else
            mcu.ex_ignore = 0;
        if (!mcu.sleep) MCU_ReadInstruction();
        mcu.cycles += 12;
        PCM_Update(mcu.cycles);
        TIMER_Clock(mcu.cycles);
        SM_Update(mcu.cycles);
        MCU_UpdateAnalog(mcu.cycles);
    }
    std::memcpy(out, samples.data() + taken, wanted * sizeof(int16_t));
    taken += wanted;
    if (taken > 8192) {
        samples.erase(samples.begin(), samples.begin() + long(taken));
        taken = 0;
    }
}

} // namespace sc55
