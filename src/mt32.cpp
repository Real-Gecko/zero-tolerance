#include "mt32.hpp"

#ifndef ZT_MT32

struct Mt32::Impl {};
Mt32::Mt32() = default;
Mt32::~Mt32() = default;
bool Mt32::open(const std::string&, int) { return false; }
void Mt32::play(const std::string&) {}
void Mt32::stop() {}
void Mt32::effect_on(int, int) {}
void Mt32::effect_off(int) {}
void Mt32::render(float*, float*, int) {}

#else

#include <SDL3/SDL.h>
#include <mt32emu/mt32emu.h>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <map>
#include <vector>

namespace {

using namespace MT32Emu;

// Output levels, against the FM music and the WAV effects.
constexpr float kMusicGain = 4.0f;
constexpr float kEffectGain = 1.5f;

// The MIDI files use General MIDI program numbers; the nearest CM-32L patch.
int cm32l_patch(int gm) {
    static const std::map<int, int> table = {
        {4, 3},   {8, 22},  {11, 97}, {12, 104}, {29, 62}, {30, 62}, {33, 66}, {34, 67},
        {38, 28}, {49, 49}, {50, 48}, {80, 47},  {81, 47}, {99, 37},
    };
    auto it = table.find(gm);
    return it != table.end() ? it->second : gm;
}

struct Event {
    double time; // seconds
    uint32_t msg; // status | data1 << 8 | data2 << 16
};

struct Song {
    std::vector<Event> events;
    double length = 0;
    double loop_from = 0; // where it goes back to from the end
};

// A format 0 or 1 MIDI file as timed messages for the CM-32L, whose parts
// listen on channels 2-9 and whose rhythm is on channel 10.
Song load_midi(const std::string& path) {
    Song song;
    std::ifstream f(path, std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), {});
    if (d.size() < 14 || d[0] != 'M' || d[1] != 'T') return song;
    const int division = d[12] << 8 | d[13];
    struct Raw {
        long tick;
        int status, a, b, tempo;
    };
    std::vector<Raw> raw;
    long loop_start = 0, loop_end = -1; // "loopStart" / "loopEnd" marker ticks
    for (size_t p = 14; p + 8 <= d.size();) {
        const size_t len = uint32_t(d[p + 4] << 24 | d[p + 5] << 16 | d[p + 6] << 8 | d[p + 7]);
        size_t q = p + 8;
        const size_t end = std::min(d.size(), q + len);
        const bool track = d[p] == 'M' && d[p + 1] == 'T' && d[p + 2] == 'r' && d[p + 3] == 'k';
        p = end;
        if (!track) continue;
        auto byte = [&] { return q < end ? int(d[q++]) : 0; };
        auto var = [&] {
            long v = 0;
            for (;;) {
                const int b = byte();
                v = v << 7 | (b & 127);
                if (!(b & 128) || q >= end) return v;
            }
        };
        long tick = 0;
        int status = 0;
        while (q < end) {
            tick += var();
            if (q < end && (d[q] & 0x80)) status = byte();
            if (status == 0xFF) {
                const int type = byte();
                const long n = var();
                if (type == 0x51 && n == 3 && q + 3 <= end)
                    raw.push_back({tick, 0, 0, 0, d[q] << 16 | d[q + 1] << 8 | d[q + 2]});
                if (type == 6) {
                    const std::string text(d.begin() + long(q), d.begin() + long(std::min(end, q + size_t(n))));
                    if (text == "loopStart") loop_start = tick;
                    if (text == "loopEnd") loop_end = tick;
                }
                if (type == 0x2F) song.length = std::max(song.length, double(tick)); // in ticks for now
                q = std::min(end, q + size_t(n));
            } else if (status == 0xF0 || status == 0xF7) {
                q = std::min(end, q + size_t(var()));
            } else {
                const int a = byte();
                const int b = (status >> 4) == 0xC || (status >> 4) == 0xD ? 0 : byte();
                raw.push_back({tick, status, a, b, 0});
            }
        }
    }
    // Tempo changes first, so that they apply from their own tick on.
    std::stable_sort(raw.begin(), raw.end(), [](const Raw& x, const Raw& y) {
        return x.tick != y.tick ? x.tick < y.tick : x.tempo > y.tempo;
    });
    int channel[16] = {}, next = 1;
    channel[9] = 9;
    for (const Raw& r : raw)
        if (r.status >> 4 == 9 && (r.status & 15) != 9 && !channel[r.status & 15] && next <= 8)
            channel[r.status & 15] = next++;
    const long end_tick = loop_end > 0 ? loop_end : long(song.length);
    double now = 0, tempo = 500000;
    long last = 0;
    auto advance = [&](long tick) {
        now += double(tick - last) / division * tempo / 1e6;
        last = tick;
    };
    bool marked = false;
    for (const Raw& r : raw) {
        if (r.tick > end_tick) break;
        if (!marked && r.tick >= loop_start) {
            advance(loop_start);
            song.loop_from = now;
            marked = true;
        }
        advance(r.tick);
        if (r.tempo) {
            tempo = r.tempo;
            continue;
        }
        const int ch = r.status & 15, kind = r.status >> 4;
        if (!channel[ch]) continue;
        int a = r.a, b = r.b;
        if (kind == 0xC) {
            if (ch == 9) continue;
            a = cm32l_patch(a);
        }
        if (kind == 0xB && a == 10) b = 127 - b; // pan runs the other way here
        song.events.push_back({now, uint32_t(kind << 4 | channel[ch] | a << 8 | b << 16)});
    }
    if (end_tick > last) advance(end_tick);
    song.length = now;
    return song;
}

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
    const Song* song = nullptr;
    size_t next = 0;
    double pos = 0; // frames since the song (or its last loop) began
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

bool Mt32::open(const std::string& rom_dir, int out_rate) {
    impl_->rate = out_rate;
    return impl_->load_roms(rom_dir) && impl_->open_unit(impl_->music) && impl_->open_unit(impl_->effects);
}

void Mt32::play(const std::string& path) {
    Impl& m = *impl_;
    auto it = m.songs.find(path);
    if (it == m.songs.end()) it = m.songs.emplace(path, load_midi(path)).first;
    m.silence();
    m.song = it->second.events.empty() ? nullptr : &it->second;
    m.next = 0;
    m.pos = 0;
    if (!m.song) SDL_Log("cannot load %s", path.c_str());
}

void Mt32::stop() {
    impl_->silence();
    impl_->song = nullptr;
}

void Mt32::effect_on(int channel, int key) {
    effect_off(channel);
    impl_->keys[channel & 15] = key;
    impl_->effects.synth.playMsgNow(uint32_t(0x99 | key << 8 | 127 << 16));
}

void Mt32::effect_off(int channel) {
    int& key = impl_->keys[channel & 15];
    if (key) impl_->effects.synth.playMsgNow(uint32_t(0x89 | key << 8));
    key = 0;
}

void Mt32::render(float* music, float* effects, int frames) {
    Impl& m = *impl_;
    for (int done = 0; done < frames;) {
        int n = frames - done;
        if (m.song) {
            while (m.next < m.song->events.size() && m.song->events[m.next].time * m.rate <= m.pos)
                m.music.synth.playMsgNow(m.song->events[m.next++].msg);
            const double end = m.song->length * m.rate;
            const double until = m.next < m.song->events.size() ? m.song->events[m.next].time * m.rate : end;
            n = std::clamp(int(until - m.pos) + 1, 1, n);
            m.pos += n;
            if (m.pos >= end) {
                // Events at the very end (note offs) still go out.
                while (m.next < m.song->events.size()) m.music.synth.playMsgNow(m.song->events[m.next++].msg);
                m.pos = m.song->loop_from * m.rate;
                m.next = 0;
                while (m.next < m.song->events.size() && m.song->events[m.next].time < m.song->loop_from) m.next++;
            }
        }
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
