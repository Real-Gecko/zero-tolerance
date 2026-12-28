// Optional Roland SC-55 sound through the Nuked-SC55 emulation core: the MIDI
// versions of the music, and the sound effects of its SFX drum set. Without
// the emulator at build time (tools/fetch_sc55.sh), or the SC-55mk2 ROMs at
// run time, open() fails. One instance only.
#pragma once

#include <memory>
#include <string>

class Sc55 {
public:
    Sc55();
    ~Sc55();
    static bool built();
    bool open(const std::string& rom_dir, int out_rate); // takes about a second
    void play(const std::string& midi_path); // loops
    void stop();
    // key is the CM-32L one for the effect; a channel holds one at a time.
    void effect_on(int channel, int key, int velocity);
    void effect_off(int channel);
    void render(float* out, int frames); // stereo, overwritten

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
