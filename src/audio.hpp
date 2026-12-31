// Audio: the GEMS music on an emulated YM2612 (ymfm) plus WAV sound effects,
// mixed into one SDL audio stream.
#pragma once

#include <memory>
#include <string>

class Audio {
public:
    Audio();
    ~Audio();
    bool init(const std::string& data_dir);
    void music_tempo(int bpm);
    void play_music(int seq);
    void stop_music(int seq);
    void stop_music();
    void play_sfx(const std::string& wav_path, int channel = -1, float gain = 1.0f); // a channel holds one sound at a time
    void stop_sfx(int channel);
    // Where the music and the effects come from. A synthesiser is there only
    // if it was built in and its ROMs are in mt32/ or sc55/ beside data/; a
    // choice that is missing stays chosen but plays FM or the samples.
    enum class Music { FM, MT32, SC55 };
    enum class Effects { Samples, CM32L, SC55 };
    Music music() const;
    Effects effects() const;
    void set_music(Music m);     // looks for missing ROMs again
    void set_effects(Effects e); // likewise
    // nullptr if it can be played, else why not: "NO ROMS" or "NOT BUILT".
    const char* missing(Music m) const;
    const char* missing(Effects e) const;
    // Plays the effect (by CM-32L key) on the chosen synthesiser; false if the
    // samples are to be played.
    bool play_synth_effect(int channel, int key, int velocity);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
