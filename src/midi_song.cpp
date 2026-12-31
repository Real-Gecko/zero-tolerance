#include "midi_song.hpp"

#include <algorithm>
#include <fstream>
#include <map>

namespace {

// The MIDI files use General MIDI program numbers; the nearest CM-32L patch.
int cm32l_patch(int gm) {
    static const std::map<int, int> table = {
        {4, 3},   {8, 22},  {11, 97}, {12, 104}, {29, 62}, {30, 62}, {33, 66}, {34, 67},
        {38, 28}, {49, 49}, {50, 48}, {80, 47},  {81, 47}, {99, 37},
    };
    auto it = table.find(gm);
    return it != table.end() ? it->second : gm;
}

} // namespace

Song load_midi(const std::string& path, bool cm32l) {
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
    // Where each channel of the file goes; -1 drops it. The CM-32L's parts
    // listen on channels 2-9, its rhythm on channel 10.
    int channel[16], next = 1;
    for (int i = 0; i < 16; i++) channel[i] = cm32l ? -1 : i;
    channel[9] = 9;
    if (cm32l)
        for (const Raw& r : raw)
            if (r.status >> 4 == 9 && (r.status & 15) != 9 && channel[r.status & 15] < 0 && next <= 8)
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
        if (channel[ch] < 0) continue;
        int a = r.a, b = r.b;
        if (cm32l && kind == 0xC) {
            if (ch == 9) continue;
            a = cm32l_patch(a);
        }
        if (cm32l && kind == 0xB && a == 10) b = 127 - b; // pan runs the other way there
        song.events.push_back({now, uint32_t(kind << 4 | channel[ch] | a << 8 | b << 16)});
    }
    if (end_tick > last) advance(end_tick);
    song.length = now;
    return song;
}

int SongPlayer::advance(int max_frames, int rate, const std::function<void(uint32_t)>& send) {
    if (!song_) return max_frames;
    const auto& ev = song_->events;
    while (next_ < ev.size() && ev[next_].time * rate <= pos_) send(ev[next_++].msg);
    const double end = song_->length * rate;
    const double until = next_ < ev.size() ? ev[next_].time * rate : end;
    const int n = std::clamp(int(until - pos_) + 1, 1, max_frames);
    pos_ += n;
    if (pos_ >= end) {
        // Events at the very end (note offs) still go out.
        while (next_ < ev.size()) send(ev[next_++].msg);
        pos_ = song_->loop_from * rate;
        next_ = 0;
        while (next_ < ev.size() && ev[next_].time < song_->loop_from) next_++;
    }
    return n;
}
