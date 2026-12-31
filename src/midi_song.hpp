// The MIDI versions of the music, read and stepped through for the two
// synthesisers that can play them (mt32.cpp, sc55.cpp).
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct Song {
    struct Event {
        double time;  // seconds
        uint32_t msg; // status | data1 << 8 | data2 << 16
    };
    std::vector<Event> events;
    double length = 0;
    double loop_from = 0; // where it goes back to from the end
};

// A format 0 or 1 MIDI file as timed messages. For the CM-32L, channels,
// General MIDI programs and pan are translated; otherwise they stay as written.
Song load_midi(const std::string& path, bool cm32l);

class SongPlayer {
public:
    void set(const Song* song) { // from the start; nullptr stops
        song_ = song && !song->events.empty() ? song : nullptr;
        next_ = 0;
        pos_ = 0;
    }
    // Sends the messages due now and returns how many frames (at most
    // max_frames) to render before calling again.
    int advance(int max_frames, int rate, const std::function<void(uint32_t)>& send);

private:
    const Song* song_ = nullptr;
    size_t next_ = 0;
    double pos_ = 0; // frames since the song (or its last loop) began
};
