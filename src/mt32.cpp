#include "mt32.hpp"

#include "midi_song.hpp"

#ifndef ZT_MT32

struct Mt32::Impl {};
Mt32::Mt32() = default;
Mt32::~Mt32() = default;
bool Mt32::built() { return false; }
bool Mt32::open(const std::string&, int) { return false; }
void Mt32::play(const std::string&) {}
void Mt32::stop() {}
void Mt32::effect_on(int, int, int) {}
void Mt32::effect_off(int) {}
void Mt32::render(float*, float*, int) {}

#else

#include <SDL3/SDL.h>
#include <mt32emu/mt32emu.h>

#include <cstdint>
#include <map>
#include <vector>

namespace {

using namespace MT32Emu;

// Output levels, against the FM music and the WAV effects.
constexpr float kMusicGain = 4.0f;
constexpr float kEffectGain = 1.5f;

} // namespace

struct Mt32::Impl {
    // One emulator for the music and one for the effects, so that neither
    // takes voices from the other.
    struct Unit {
        Synth synth;
        std::unique_ptr<SampleRateConverter> out;
    };
    Unit music, effects;
    FileStream control_file, pcm_file;
    const ROMImage* control = nullptr;
    const ROMImage* pcm = nullptr;
    int rate = 0;
    std::map<std::string, Song> songs;
    SongPlayer player;
    int keys[16] = {};

    ~Impl() {
        music.out.reset();
        effects.out.reset();
        music.synth.close();
        effects.synth.close();
        if (control) ROMImage::freeROMImage(control);
        if (pcm) ROMImage::freeROMImage(pcm);
    }

    // Finds the CM-32L control and PCM ROMs by their contents, not their names.
    bool load_roms(const std::string& dir) {
        int count = 0;
        char** names = SDL_GlobDirectory(dir.c_str(), nullptr, 0, &count);
        if (!names) return false;
        std::string control_path, pcm_path, version;
        for (int i = 0; i < count; i++) {
            const std::string path = dir + "/" + names[i];
            FileStream file;
            if (!file.open(path.c_str())) continue;
            const ROMImage* image = ROMImage::makeROMImage(&file);
            if (const ROMInfo* info = image->getROMInfo()) {
                const std::string id = info->shortName;
                if (id == "pcm_cm32l") pcm_path = path;
                // v1.02 if there is one, else any other CM-32L.
                if (id.rfind("ctrl_cm32l_", 0) == 0 && (control_path.empty() || id > version)) {
                    control_path = path;
                    version = id;
                }
            }
            ROMImage::freeROMImage(image);
        }
        SDL_free(names);
        if (control_path.empty() || pcm_path.empty()) return false;
        if (!control_file.open(control_path.c_str()) || !pcm_file.open(pcm_path.c_str())) return false;
        control = ROMImage::makeROMImage(&control_file);
        pcm = ROMImage::makeROMImage(&pcm_file);
        return true;
    }

    bool open_unit(Unit& u) {
        if (!u.synth.open(*control, *pcm, AnalogOutputMode_ACCURATE)) return false;
        u.out = std::make_unique<SampleRateConverter>(u.synth, rate, SamplerateConversionQuality_GOOD);
        return true;
    }

    void silence() {
        for (int ch = 1; ch <= 9; ch++) {
            music.synth.playMsgNow(uint32_t(0xB0 | ch | 0x40 << 8));   // hold off
            music.synth.playMsgNow(uint32_t(0xB0 | ch | 0x7B << 8));   // all notes off
        }
    }
};

Mt32::Mt32() : impl_(std::make_unique<Impl>()) {}
Mt32::~Mt32() = default;

bool Mt32::built() { return true; }

bool Mt32::open(const std::string& rom_dir, int out_rate) {
    impl_->rate = out_rate;
    return impl_->load_roms(rom_dir) && impl_->open_unit(impl_->music) && impl_->open_unit(impl_->effects);
}

void Mt32::play(const std::string& path) {
    Impl& m = *impl_;
    if (!m.music.out) return;
    auto it = m.songs.find(path);
    if (it == m.songs.end()) it = m.songs.emplace(path, load_midi(path, true)).first;
    m.silence();
    m.player.set(&it->second);
    if (it->second.events.empty()) SDL_Log("cannot load %s", path.c_str());
}

void Mt32::stop() {
    if (!impl_->music.out) return;
    impl_->silence();
    impl_->player.set(nullptr);
}

void Mt32::effect_on(int channel, int key, int velocity) {
    effect_off(channel);
    impl_->keys[channel & 15] = key;
    impl_->effects.synth.playMsgNow(uint32_t(0x99 | key << 8 | velocity << 16));
}

void Mt32::effect_off(int channel) {
    if (!impl_->effects.out) return;
    int& key = impl_->keys[channel & 15];
    if (key) impl_->effects.synth.playMsgNow(uint32_t(0x89 | key << 8));
    key = 0;
}

void Mt32::render(float* music, float* effects, int frames) {
    Impl& m = *impl_;
    for (int done = 0; done < frames;) {
        const int n = m.player.advance(frames - done, m.rate, [&](uint32_t msg) { m.music.synth.playMsgNow(msg); });
        m.music.out->getOutputSamples(music + done * 2, unsigned(n));
        done += n;
    }
    m.effects.out->getOutputSamples(effects, unsigned(frames));
    for (int i = 0; i < frames * 2; i++) {
        music[i] *= kMusicGain;
        effects[i] *= kEffectGain;
    }
}

#endif
