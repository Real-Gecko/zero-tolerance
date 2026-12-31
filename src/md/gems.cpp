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

// CM-32L rhythm keys (the SC-55 follows them) for the effects the game's code shows a use for.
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

// How loud footsteps are against the other effects: on the synthesisers and
// for the samples.
constexpr int kFootstepVelocity = 60;
constexpr float kFootstepGain = 0.35f;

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

namespace {

constexpr const char* kMusicNames[] = {"FM", "MT-32", "SC-55"};
// Effects choices in menu order.
constexpr const char* kEffectNames[] = {"CM-32L", "SC-55", "RESTORED", "ORIGINAL"};

int effects_index() {
    if (audio && audio->effects() == Audio::Effects::CM32L) return 0;
    if (audio && audio->effects() == Audio::Effects::SC55) return 1;
    return restored_on ? 2 : 3;
}

void set_effects_index(int i) {
    if (i >= 2) restored_on = i == 2;
    else restored_on = true; // what plays if the synthesiser is missing
    if (audio)
        audio->set_effects(i == 0 ? Audio::Effects::CM32L : i == 1 ? Audio::Effects::SC55 : Audio::Effects::Samples);
}

std::string labelled(const char* name, const char* missing) {
    return missing ? std::string(name) + " - " + missing : std::string(name);
}

} // namespace

std::string music_label() {
    if (!audio) return "FM";
    const Audio::Music m = audio->music();
    return labelled(kMusicNames[int(m)], audio->missing(m));
}

std::string effects_label() {
    const int i = effects_index();
    return labelled(kEffectNames[i], audio && i < 2 ? audio->missing(audio->effects()) : nullptr);
}

void next_music() {
    if (audio) audio->set_music(Audio::Music((int(audio->music()) + 1) % 3));
}

void next_effects() { set_effects_index((effects_index() + 1) % 4); }

bool select_music(const std::string& name) {
    const char* keys[] = {"fm", "mt32", "sc55"};
    for (int i = 0; i < 3; i++)
        if (name == keys[i]) {
            if (audio) audio->set_music(Audio::Music(i));
            return true;
        }
    return false;
}

bool select_effects(const std::string& name) {
    const char* keys[] = {"cm32l", "sc55", "restored", "original"};
    for (int i = 0; i < 4; i++)
        if (name == keys[i]) {
            set_effects_index(i);
            return true;
        }
    return false;
}

bool synth_effect(int ch, int key, int velocity) {
    return audio && audio->play_synth_effect(ch & 15, key, velocity);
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
    const int key = cm32l_key(name);
    // Footsteps repeat all the time while walking, so they are kept low.
    const bool footstep = key == 80 || key == 81;
    if (key && synth_effect(ch, key, footstep ? kFootstepVelocity : 127)) return;
    std::string path = dir + name;
    // tools/restore_sfx.py: the same names under sfx/hd.
    if (restored_on && ch == 15) {
        std::string fixed = dir + "sfx/hd/" + (name + 4);
        if (exists(fixed)) path = fixed;
    }
    // DGen's levels: a full-scale DAC sample is 0.375 of the output; the FM
    // effects were recorded in MAME, which is 4 times quieter.
    float gain = ch == 15 ? 0.375f : 4.0f;
    if (footstep) gain *= kFootstepGain;
    if (exists(path)) audio->play_sfx(path, ch, gain);
}

void note_off(int ch, int) {
    if (audio && (ch & 15) != 15) audio->stop_sfx(ch & 15);
}

} // namespace md::gems
