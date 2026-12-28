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
// PC: where the music and effects come from (pause menu), as labels for it.
std::string music_label();   // "FM", "MT-32", "SC-55 - NO ROMS", ...
std::string effects_label(); // "CM-32L", "SC-55", "RESTORED", "ORIGINAL", ...
void next_music();
void next_effects();
// By name, for the command line; false if there is no such source.
bool select_music(const std::string& name);   // fm, mt32, sc55
bool select_effects(const std::string& name); // original, restored, cm32l, sc55
// Plays the synthesiser's effect (by CM-32L key) in place of the game's own,
// if one is chosen and there.
bool synth_effect(int ch, int key, int velocity = 127);
void note_on(int ch, int note);
void note_off(int ch, int note);

} // namespace md::gems
