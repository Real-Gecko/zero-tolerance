#include "sc55.hpp"

#ifndef ZT_SC55

struct Sc55::Impl {};
Sc55::Sc55() = default;
Sc55::~Sc55() = default;
bool Sc55::built() { return false; }
bool Sc55::open(const std::string&, int) { return false; }
void Sc55::play(const std::string&) {}
void Sc55::stop() {}
void Sc55::effect_on(int, int, int) {}
void Sc55::effect_off(int) {}
void Sc55::render(float*, int) {}

#else

#include "midi_song.hpp"
#include "sc55/core.hpp"

#include <SDL3/SDL.h>

#include <initializer_list>
#include <map>

namespace {

constexpr float kGain = 5.0f; // against the FM music and the WAV effects
constexpr int kChunk = 256;
// The effects have a drum part of their own, on MIDI channel 11.
constexpr int kEffects = 10;
// The SC-55's SFX set has the CM-32L's effects, two octaves lower.
constexpr int kKeyOffset = -24;

void send(uint32_t msg) {
    const int kind = msg >> 4 & 15;
    sc55::midi(uint8_t(msg));
    sc55::midi(uint8_t(msg >> 8));
    if (kind != 0xC && kind != 0xD) sc55::midi(uint8_t(msg >> 16));
}

void send(int status, int a, int b = 0) { send(uint32_t(status | a << 8 | b << 16)); }

void skip(double seconds) {
    int16_t buf[kChunk * 2];
    for (int n = int(seconds * sc55::kRate); n > 0; n -= kChunk) sc55::generate(buf, kChunk);
}

} // namespace

struct Sc55::Impl {
    SDL_AudioStream* resample = nullptr;
    std::map<std::string, Song> songs;
    SongPlayer player;
    int keys[16] = {};

    ~Impl() {
        if (resample) SDL_DestroyAudioStream(resample);
    }

    void silence() {
        for (int ch = 0; ch < 10; ch++) {
            send(0xB0 | ch, 64, 0);  // hold off
            send(0xB0 | ch, 120, 0); // all sound off
            send(0xB0 | ch, 121, 0); // controllers to their defaults
        }
    }
};

Sc55::Sc55() = default;
Sc55::~Sc55() = default;
bool Sc55::built() { return true; }

bool Sc55::open(const std::string& rom_dir, int out_rate) {
    if (impl_) return true;
    if (!sc55::load(rom_dir)) return false;
    auto impl = std::make_unique<Impl>();
    const SDL_AudioSpec from{SDL_AUDIO_S16, 2, sc55::kRate}, to{SDL_AUDIO_F32, 2, out_rate};
    impl->resample = SDL_CreateAudioStream(&from, &to);
    if (!impl->resample) return false;
    skip(3.0); // start-up
    // GS: part 11 becomes a drum part (map 2), with the SFX set.
    for (uint8_t b : {0xF0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x1A, 0x15, 0x02, 0x0F, 0xF7}) sc55::midi(b);
    skip(0.2);
    send(0xC0 | kEffects, 56);
    skip(0.1);
    impl_ = std::move(impl);
    return true;
}

void Sc55::play(const std::string& path) {
    if (!impl_) return;
    auto it = impl_->songs.find(path);
    if (it == impl_->songs.end()) it = impl_->songs.emplace(path, load_midi(path, false)).first;
    impl_->silence();
    impl_->player.set(&it->second);
    if (it->second.events.empty()) SDL_Log("cannot load %s", path.c_str());
}

void Sc55::stop() {
    if (!impl_) return;
    impl_->silence();
    impl_->player.set(nullptr);
}

void Sc55::effect_on(int channel, int key, int velocity) {
    if (!impl_) return;
    effect_off(channel);
    impl_->keys[channel & 15] = key + kKeyOffset;
    send(0x90 | kEffects, key + kKeyOffset, velocity);
}

void Sc55::effect_off(int channel) {
    if (!impl_) return;
    int& key = impl_->keys[channel & 15];
    if (key) send(0x80 | kEffects, key, 0);
    key = 0;
}

void Sc55::render(float* out, int frames) {
    Impl& m = *impl_;
    const int bytes = frames * 2 * int(sizeof(float));
    int16_t buf[kChunk * 2];
    while (SDL_GetAudioStreamAvailable(m.resample) < bytes) {
        const int n = m.player.advance(kChunk, sc55::kRate, [](uint32_t msg) { send(msg); });
        sc55::generate(buf, n);
        SDL_PutAudioStreamData(m.resample, buf, n * 4);
    }
    SDL_GetAudioStreamData(m.resample, out, bytes);
    for (int i = 0; i < frames * 2; i++) out[i] *= kGain;
}

#endif
