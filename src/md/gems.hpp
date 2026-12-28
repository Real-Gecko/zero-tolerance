// High-level stand-in for the GEMS sound driver on the Z80. The game's GEMS
// command wrappers call these instead of writing to the Z80 command FIFO.
#pragma once

#include <string>

class Audio;

namespace md::gems {

void init(Audio* audio, const std::string& data_dir);
void tempo(int bpm);
void start_seq(int seq);
void stop_seq(int seq);
void stop_all();
void program(int ch, int patch);
void dac_rate(int ch, int rate);
// PC: play the restored copies in sfx/hd where there are any (pause menu).
void set_restored(bool on);
bool restored();
// PC: the MT-32 switches (audio.hpp); false without the ROMs.
bool has_mt32();
bool mt32_music();
bool mt32_effects();
void set_mt32_music(bool on);
void set_mt32_effects(bool on);
// Plays the CM-32L effect in place of the game's own, if effects are on.
bool mt32_effect(int ch, int key);
void note_on(int ch, int note);
void note_off(int ch, int note);

} // namespace md::gems
