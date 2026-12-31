// Optional MT-32 style sound through Munt (libmt32emu) and the CM-32L ROMs:
// the MIDI versions of the music, and the CM-32L's built-in sound effects.
// Without the library at build time, or the ROMs at run time, open() fails.
#pragma once

#include <memory>
#include <string>

class Mt32 {
public:
    Mt32();
    ~Mt32();
    static bool built();
    bool open(const std::string& rom_dir, int out_rate);
    void play(const std::string& midi_path); // loops
    void stop();
    void effect_on(int channel, int key, int velocity); // a channel holds one effect at a time
    void effect_off(int channel);
    // Both advance by `frames` stereo frames; the buffers are overwritten.
    void render(float* music, float* effects, int frames);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
