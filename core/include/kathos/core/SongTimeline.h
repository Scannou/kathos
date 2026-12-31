//
//  SongTimeline.h
//  kathos-core
//
//  Where the host's song was at which frame of the audio history (AudioRing.h),
//  for bar and beat lines in the pictures that scroll. The audio thread notes
//  the position with every block; what merely goes on as before takes no room,
//  so that a loop, a jump, another tempo or time signature is an entry each.
//  Lock-free, one writer and any number of readers. Plain C++.
//

#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>

namespace kathos {

// The song from a frame on. Beats are quarter notes, as hosts count them.
struct SongPoint {
    uint64_t frame = 0;
    bool plays = false;         // else there is no song here: stopped, or the host tells nothing
    double beat = 0.0;
    double beatsPerFrame = 0.0;
    double barStart = 0.0;      // of the bar `beat` is in, or of any other
    double beatsPerBar = 4.0;
    double beatsPerLine = 1.0;  // between two beat lines: an eighth note in 6/8
    int64_t barNumber = 1;      // of the bar that begins at barStart, the first is 1

    double beatAt(uint64_t at) const {
        return beat + (static_cast<double>(at) - static_cast<double>(frame)) * beatsPerFrame;
    }
};

class SongTimeline {
public:
    static constexpr size_t kPoints = 1024;

    // --- Writer: the audio thread ---
    // The song at the frame about to be written; frames only grow.
    void note(const SongPoint& point);

    // --- Readers ---
    // Reads the entries from number `next` on, moves `next` past them, and calls
    // take(point) for each, oldest first. Those overwritten already are left out.
    template <class Take>
    void read(uint64_t& next, Take&& take) const {
        const uint64_t end = _written.load(std::memory_order_acquire);
        if (end - next > kPoints) next = end > kPoints ? end - kPoints : 0;
        while (next < end) {
            SongPoint point;
            if (copy(next++, point)) take(point);
        }
    }

private:
    struct Slot {
        std::atomic<uint64_t> frame{0};
        std::atomic<int64_t> barNumber{0};
        std::atomic<bool> plays{false};
        std::array<std::atomic<double>, 5> values{};
    };

    bool copy(uint64_t number, SongPoint& out) const;

    std::array<Slot, kPoints> _slots;
    std::atomic<uint64_t> _claimed{0}, _written{0};   // as AudioRing's
    SongPoint _last;                                  // the writer's own
    bool _any = false;
};

// Finds the lines, a stretch of frames after the other.
class BeatLines {
public:
    struct Line {
        enum Kind { None, Beat, Bar } kind = None;
        int64_t bar = 0;       // its number, of a Bar
        bool numbered = false; // there is room for the number: see shown()
    };

    explicit BeatLines(const SongTimeline& song) : _song(&song) {}

    // The line in [from, to), the most important one if there are several. Call
    // with stretches that follow each other; a gap or a step back is fine.
    Line in(int64_t from, int64_t to);

    // `line`, found last, as a picture with so many points per frame has it: no
    // line where they would be too close, then only every second, fourth ... bar.
    Line shown(Line line, double pointsPerFrame) const;

    // At the end of the last stretch.
    bool plays() const { return _now.plays; }
    double beatsPerFrame() const { return _now.plays ? _now.beatsPerFrame : 0.0; }

private:
    const SongTimeline* _song;
    uint64_t _next = 0;
    std::deque<SongPoint> _points;   // the one in force and those to come
    SongPoint _now;
    int64_t _end = -1;               // where the last stretch ended, and the beat there
    double _beat = 0.0;
};

} // namespace kathos
