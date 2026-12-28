#include "gems.hpp"

#include "../audio.hpp"

#include <SDL3/SDL.h>

#include <cstdio>
#include <map>

namespace md::gems {

static Audio* audio = nullptr;
static std::string dir;
static int patch[16];
static int rate[16];
static bool restored_on = true;

// CM-32L rhythm keys for the effects the game's code shows a use for.
static int cm32l_key(const std::string& name) {
    static const std::map<std::string, int> keys = {
        // punches: swing and grenade throw, wall, hits on enemies
        {"sfx/dac04.wav", 78}, {"sfx/dac05.wav", 78}, {"sfx/dac00.wav", 78}, {"sfx/dac03.wav", 78},
        {"sfx/dac02.wav", 96},                                // handgun: pistol
        {"sfx/dac07.wav", 98},                                // laser guns
        {"sfx/dac01.wav", 99}, {"sfx/dac01_r5.wav", 99},      // explosions, lightning strike
        {"sfx/fm_p20_n21.wav", 84},                           // door
        {"sfx/fm_p19_n40.wav", 80}, {"sfx/fm_p19_n41.wav", 81}, // footsteps
    };
    auto it = keys.find(name);
    return it != keys.end() ? it->second : 0;
}

static bool exists(const std::string& path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path.c_str(), &info);
}

void init(Audio* a, const std::string& data_dir) {
    audio = a;
    dir = data_dir + "/";
    for (int& r : rate) r = 4;
}

void tempo(int bpm) {
    if (audio) audio->music_tempo(bpm);
}

void start_seq(int seq) {
    if (audio) audio->play_music(seq);
}

void stop_seq(int seq) {
    if (audio) audio->stop_music(seq);
}

void stop_all() {
    if (audio) audio->stop_music();
}

void set_restored(bool on) { restored_on = on; }
bool restored() { return restored_on; }

bool has_mt32() { return audio && audio->has_mt32(); }
bool mt32_music() { return audio && audio->mt32_music(); }
bool mt32_effects() { return audio && audio->mt32_effects(); }
void set_mt32_music(bool on) { if (audio) audio->set_mt32_music(on); }
void set_mt32_effects(bool on) { if (audio) audio->set_mt32_effects(on); }

bool mt32_effect(int ch, int key) {
    if (!mt32_effects()) return false;
    audio->play_mt32_effect(ch & 15, key);
    return true;
}

void program(int ch, int p) { patch[ch & 15] = p; }
void dac_rate(int ch, int r) { rate[ch & 15] = r; }

// Effects were recorded or extracted by tools/extract_sound.py: channel 15 is
// the DAC (note selects the sample), other channels play FM/PSG patches.
void note_on(int ch, int note) {
    if (!audio) return;
    ch &= 15;
    char name[48];
    if (ch == 15) {
        int sample = note < 48 ? note + 48 : note - 48;
        if (rate[ch] == 4) std::snprintf(name, sizeof name, "sfx/dac%02d.wav", sample);
        else std::snprintf(name, sizeof name, "sfx/dac%02d_r%d.wav", sample, rate[ch]);
    } else {
        std::snprintf(name, sizeof name, "sfx/fm_p%02d_n%02d.wav", patch[ch], note);
    }
    if (int key = cm32l_key(name); key && mt32_effect(ch, key)) return;
    std::string path = dir + name;
    // tools/restore_sfx.py: the same names under sfx/hd.
    if (restored_on && ch == 15) {
        std::string fixed = dir + "sfx/hd/" + (name + 4);
        if (exists(fixed)) path = fixed;
    }
    // DGen's levels: a full-scale DAC sample is 0.375 of the output; the FM
    // effects were recorded in MAME, which is 4 times quieter.
    float gain = ch == 15 ? 0.375f : 4.0f;
    if (exists(path)) audio->play_sfx(path, ch, gain);
}

void note_off(int ch, int) {
    if (audio && (ch & 15) != 15) audio->stop_sfx(ch & 15);
}

} // namespace md::gems
