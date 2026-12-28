#include "audio.hpp"
#include "mt32.hpp"
#include "music.hpp"
#include "sc55.hpp"

#include <SDL3/SDL.h>

#include <cstdio>
#include <fstream>
#include <map>
#include <vector>

namespace {

constexpr uint32_t kChipClock = 7670453; // NTSC 68000 clock

std::vector<uint8_t> load(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) SDL_Log("cannot load %s", path.c_str());
    return {std::istreambuf_iterator<char>(f), {}};
}

} // namespace

struct Audio::Impl {
    SDL_AudioStream* stream = nullptr;
    SDL_Mutex* mutex = nullptr;
    ymfm::ymfm_interface chip_intf;
    ymfm::ym2612 chip{chip_intf};
    std::unique_ptr<::Music> music;
    std::string dir;
    int rate = 0;      // the chip's sample rate, clock / 144
    int tick_phase = 0; // the driver runs its sequencer at 60 Hz
    struct Voice {
        std::shared_ptr<std::vector<float>> data; // stereo float at rate
        size_t pos = 0;
        int channel = -1;
        float gain = 1.0f;
    };
    std::vector<Voice> voices;
    std::map<std::string, std::shared_ptr<std::vector<float>>> cache;
    std::vector<float> buf;
    Mt32 mt32;
    Sc55 sc55;
    bool mt32_ok = false, sc55_ok = false;
    Audio::Music music_from = Audio::Music::FM;
    Audio::Effects effects_from = Audio::Effects::Samples;
    int song = -1;          // the sequence playing, for the MIDI players
    std::string song_path;  // and its MIDI file
    std::vector<float> mt_music, mt_fx, sc_out;

    bool sc55_in_use() const {
        return sc55_ok && (music_from == Audio::Music::SC55 || effects_from == Audio::Effects::SC55);
    }
    // Opens what was not there before: ROMs may have been added since.
    void look_for_roms() {
        if (!mt32_ok) {
            mt32_ok = mt32.open(dir + "../mt32", rate);
            if (mt32_ok && !song_path.empty()) mt32.play(song_path);
        }
    }
    void look_for_sc55() {
        if (!sc55_ok) sc55_ok = sc55.open(dir + "../sc55", rate);
    }

    static void SDLCALL callback(void* userdata, SDL_AudioStream* s, int additional, int) {
        Impl* self = static_cast<Impl*>(userdata);
        int frames = additional / int(sizeof(float) * 2);
        if (frames <= 0)
            return;
        self->buf.assign(size_t(frames) * 2, 0.0f);
        SDL_LockMutex(self->mutex);
        for (int i = 0; i < frames; i++) {
            if ((self->tick_phase += 60) >= self->rate) {
                self->tick_phase -= self->rate;
                self->music->tick();
            }
            ymfm::ym2612::output_data out;
            self->chip.generate(&out);
            // The music level of DGen (4 times MAME's). Silent while a
            // synthesiser has the music; the chip keeps running meanwhile.
            const float level = self->sc55_ok && self->music_from == Audio::Music::SC55 ? 0.0f : 1.0f / 16384.0f;
            self->buf[i * 2] = out.data[0] * level;
            self->buf[i * 2 + 1] = out.data[1] * level;
        }
        if (self->mt32_ok) {
            // The FM chip and the MT-32 song both keep running, so that either
            // can be switched to in mid song.
            self->mt_music.resize(size_t(frames) * 2);
            self->mt_fx.resize(size_t(frames) * 2);
            self->mt32.render(self->mt_music.data(), self->mt_fx.data(), frames);
            for (size_t i = 0; i < self->buf.size(); i++)
                self->buf[i] = (self->music_from == Audio::Music::MT32 ? self->mt_music[i] : self->buf[i]) +
                               self->mt_fx[i];
        }
        if (self->sc55_in_use()) {
            self->sc_out.resize(size_t(frames) * 2);
            self->sc55.render(self->sc_out.data(), frames);
            for (size_t i = 0; i < self->buf.size(); i++)
                self->buf[i] += self->sc_out[i];
        }
        for (auto& v : self->voices) {
            size_t n = std::min(self->buf.size(), v.data->size() - v.pos);
            for (size_t i = 0; i < n; i++)
                self->buf[i] += (*v.data)[v.pos + i] * v.gain;
            v.pos += n;
        }
        std::erase_if(self->voices, [](const Voice& v) { return v.pos >= v.data->size(); });
        SDL_UnlockMutex(self->mutex);
        SDL_PutAudioStreamData(s, self->buf.data(), int(self->buf.size() * sizeof(float)));
    }
};

Audio::Audio() : impl_(std::make_unique<Impl>()) {}

Audio::~Audio() {
    if (impl_->stream)
        SDL_DestroyAudioStream(impl_->stream);
    if (impl_->mutex)
        SDL_DestroyMutex(impl_->mutex);
}

bool Audio::init(const std::string& data_dir) {
    Impl& m = *impl_;
    m.dir = data_dir + "/";
    m.mutex = SDL_CreateMutex();
    m.chip.reset();
    m.rate = int(m.chip.sample_rate(kChipClock));
    m.music = std::make_unique<::Music>(m.chip, load(m.dir + "music/patches.bin"));
    m.look_for_roms();
    // SC-55 where there are its ROMs, else MT-32 and CM-32L, else FM and the
    // samples.
    m.look_for_sc55();
    if (m.sc55_ok) {
        m.music_from = Music::SC55;
        m.effects_from = Effects::SC55;
    } else if (m.mt32_ok) {
        m.music_from = Music::MT32;
        m.effects_from = Effects::CM32L;
    }
    SDL_AudioSpec spec{SDL_AUDIO_F32, 2, m.rate};
    m.stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, Impl::callback, &m);
    if (!m.stream) {
        SDL_Log("audio: %s", SDL_GetError());
        return false;
    }
    SDL_ResumeAudioStreamDevice(m.stream);
    return true;
}

void Audio::music_tempo(int bpm) {
    SDL_LockMutex(impl_->mutex);
    impl_->music->tempo(bpm);
    SDL_UnlockMutex(impl_->mutex);
}

void Audio::play_music(int seq) {
    Impl& m = *impl_;
    char name[32];
    std::snprintf(name, sizeof name, "music/seq%02d.bin", seq);
    std::vector<uint8_t> data = load(m.dir + name);
    if (data.empty())
        return;
    SDL_LockMutex(m.mutex);
    m.music->start(seq, data);
    std::snprintf(name, sizeof name, "music_mt32/seq%02d.mid", seq);
    m.song = seq;
    m.song_path = m.dir + name;
    if (m.mt32_ok) m.mt32.play(m.song_path);
    if (m.sc55_ok && m.music_from == Music::SC55) m.sc55.play(m.song_path);
    SDL_UnlockMutex(m.mutex);
}

void Audio::stop_music(int seq) {
    SDL_LockMutex(impl_->mutex);
    impl_->music->stop(seq);
    if (impl_->song == seq) {
        impl_->mt32.stop();
        impl_->sc55.stop();
        impl_->song_path.clear();
    }
    SDL_UnlockMutex(impl_->mutex);
}

void Audio::stop_music() {
    SDL_LockMutex(impl_->mutex);
    impl_->music->stop_all();
    impl_->mt32.stop();
    impl_->sc55.stop();
    impl_->song_path.clear();
    SDL_UnlockMutex(impl_->mutex);
}

void Audio::play_sfx(const std::string& path, int channel, float gain) {
    Impl& m = *impl_;
    auto it = m.cache.find(path);
    if (it == m.cache.end()) {
        SDL_AudioSpec spec;
        Uint8* wav = nullptr;
        Uint32 len = 0;
        std::shared_ptr<std::vector<float>> pcm;
        if (SDL_LoadWAV(path.c_str(), &spec, &wav, &len)) {
            SDL_AudioSpec dst{SDL_AUDIO_F32, 2, m.rate};
            Uint8* out = nullptr;
            int outlen = 0;
            if (SDL_ConvertAudioSamples(&spec, wav, int(len), &dst, &out, &outlen)) {
                pcm = std::make_shared<std::vector<float>>((float*)out, (float*)out + outlen / sizeof(float));
                SDL_free(out);
            }
            SDL_free(wav);
        } else {
            SDL_Log("cannot load %s: %s", path.c_str(), SDL_GetError());
        }
        it = m.cache.emplace(path, pcm).first;
    }
    if (!it->second)
        return;
    SDL_LockMutex(m.mutex);
    if (channel >= 0) {
        std::erase_if(m.voices, [&](const Impl::Voice& v) { return v.channel == channel; });
        m.mt32.effect_off(channel);
        m.sc55.effect_off(channel);
    }
    m.voices.push_back({it->second, 0, channel, gain});
    SDL_UnlockMutex(m.mutex);
}

void Audio::stop_sfx(int channel) {
    Impl& m = *impl_;
    SDL_LockMutex(m.mutex);
    std::erase_if(m.voices, [&](const Impl::Voice& v) { return v.channel == channel; });
    m.mt32.effect_off(channel);
    m.sc55.effect_off(channel);
    SDL_UnlockMutex(m.mutex);
}

Audio::Music Audio::music() const { return impl_->music_from; }
Audio::Effects Audio::effects() const { return impl_->effects_from; }

const char* Audio::missing(Music m) const {
    if (m == Music::MT32 && !impl_->mt32_ok) return Mt32::built() ? "NO ROMS" : "NOT BUILT";
    if (m == Music::SC55 && !Sc55::built()) return "NOT BUILT";
    // The SC-55 is opened on first use, so until then its ROMs are not known to be missing.
    if (m == Music::SC55 && !impl_->sc55_ok && impl_->music_from == Music::SC55) return "NO ROMS";
    return nullptr;
}

const char* Audio::missing(Effects e) const {
    if (e == Effects::CM32L && !impl_->mt32_ok) return Mt32::built() ? "NO ROMS" : "NOT BUILT";
    if (e == Effects::SC55 && !Sc55::built()) return "NOT BUILT";
    if (e == Effects::SC55 && !impl_->sc55_ok && impl_->effects_from == Effects::SC55) return "NO ROMS";
    return nullptr;
}

void Audio::set_music(Music music) {
    Impl& m = *impl_;
    SDL_LockMutex(m.mutex);
    const Music was = m.music_from;
    m.music_from = music;
    if (music == Music::MT32) m.look_for_roms();
    if (was == Music::SC55 && music != Music::SC55) m.sc55.stop();
    if (music == Music::SC55) {
        m.look_for_sc55();
        if (was != Music::SC55 && !m.song_path.empty()) m.sc55.play(m.song_path);
    }
    SDL_UnlockMutex(m.mutex);
}

void Audio::set_effects(Effects effects) {
    Impl& m = *impl_;
    SDL_LockMutex(m.mutex);
    m.effects_from = effects;
    if (effects == Effects::CM32L) m.look_for_roms();
    if (effects == Effects::SC55) m.look_for_sc55();
    SDL_UnlockMutex(m.mutex);
}

bool Audio::play_synth_effect(int channel, int key, int velocity) {
    Impl& m = *impl_;
    const bool mt = m.effects_from == Effects::CM32L && m.mt32_ok;
    const bool sc = m.effects_from == Effects::SC55 && m.sc55_ok;
    if (!mt && !sc) return false;
    SDL_LockMutex(m.mutex);
    std::erase_if(m.voices, [&](const Impl::Voice& v) { return v.channel == channel; });
    m.mt32.effect_off(channel);
    m.sc55.effect_off(channel);
    if (mt) m.mt32.effect_on(channel, key, velocity);
    else m.sc55.effect_on(channel, key, velocity);
    SDL_UnlockMutex(m.mutex);
    return true;
}
