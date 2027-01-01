//
//  SongTimeline.cpp
//  kathos-core
//

#include "kathos/core/SongTimeline.h"

#include <algorithm>
#include <cmath>

namespace kathos {

namespace {

// Hosts round the position. Closer than this it goes on as before: a few
// milliseconds, less than a column of the pictures at their slowest.
constexpr double kSameBeat = 0.004;
constexpr double kTiny = 1e-6;

bool isWhole(double x) { return std::fabs(x - std::round(x)) < 1e-4; }

// `b` is what comes of `a` by itself.
bool goesOn(const SongPoint& a, const SongPoint& b) {
    if (a.plays != b.plays) return false;
    if (!a.plays) return true;
    if (std::fabs(a.beatsPerFrame - b.beatsPerFrame) > a.beatsPerFrame * kTiny) return false;
    if (a.beatsPerBar != b.beatsPerBar || a.beatsPerLine != b.beatsPerLine) return false;
    if (std::fabs(a.beatAt(b.frame) - b.beat) > kSameBeat) return false;
    const double bars = (b.barStart - a.barStart) / a.beatsPerBar;
    return isWhole(bars) && a.barNumber + std::llround(bars) == b.barNumber;
}

} // namespace

void SongTimeline::note(const SongPoint& point) {
    if (_any && goesOn(_last, point)) return;
    _any = true;
    _last = point;
    const uint64_t number = _written.load(std::memory_order_relaxed);
    _claimed.store(number + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    Slot& slot = _slots[number % kPoints];
    slot.frame.store(point.frame, std::memory_order_relaxed);
    slot.barNumber.store(point.barNumber, std::memory_order_relaxed);
    slot.plays.store(point.plays, std::memory_order_relaxed);
    const double values[] = {point.beat, point.beatsPerFrame, point.barStart, point.beatsPerBar, point.beatsPerLine};
    for (size_t i = 0; i < slot.values.size(); ++i) slot.values[i].store(values[i], std::memory_order_relaxed);
    _written.store(number + 1, std::memory_order_release);
}

bool SongTimeline::copy(uint64_t number, SongPoint& out) const {
    const Slot& slot = _slots[number % kPoints];
    out.frame = slot.frame.load(std::memory_order_relaxed);
    out.barNumber = slot.barNumber.load(std::memory_order_relaxed);
    out.plays = slot.plays.load(std::memory_order_relaxed);
    double* const values[] = {&out.beat, &out.beatsPerFrame, &out.barStart, &out.beatsPerBar, &out.beatsPerLine};
    for (size_t i = 0; i < slot.values.size(); ++i) *values[i] = slot.values[i].load(std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_acquire);
    return _claimed.load(std::memory_order_relaxed) <= number + kPoints;
}

BeatLines::Line BeatLines::in(int64_t from, int64_t to) {
    _song->read(_next, [this](const SongPoint& point) { _points.push_back(point); });
    Line found;
    const auto better = [&found](const Line& line) {
        if (line.kind > found.kind) found = line;
    };
    for (int64_t at = std::max<int64_t>(from, 0); at < to;) {
        while (!_points.empty() && static_cast<int64_t>(_points.front().frame) <= at) {
            _now = _points.front();
            _points.pop_front();
        }
        const int64_t end = _points.empty() ? to : std::min(to, static_cast<int64_t>(_points.front().frame));
        if (_now.plays && _now.beatsPerFrame > 0.0 && static_cast<int64_t>(_now.frame) <= at) {
            const double there = _now.beatAt(static_cast<uint64_t>(end));
            double here = _now.beatAt(static_cast<uint64_t>(at));
            // Where the host only rounded differently it goes on from the beat
            // it had: no line twice, and none left out.
            if (_end == at && std::fabs(_beat - here) < 2.0 * kSameBeat) here = _beat;
            // The lines at or after `here` and before `there`, counted in lines
            // from the start of the bar.
            const double first = std::ceil((here - _now.barStart) / _now.beatsPerLine - kTiny);
            for (double line = first; _now.barStart + line * _now.beatsPerLine < there - kTiny; line += 1.0) {
                const double bars = line * _now.beatsPerLine / _now.beatsPerBar;
                if (isWhole(bars)) better({Line::Bar, _now.barNumber + std::llround(bars)});
                else better({Line::Beat, 0});
                if (line - first > 64.0) break;   // no column is that long
            }
            _beat = there;
            _end = end;
        } else {
            _end = -1;
        }
        at = end;
    }
    return found;
}

BeatLines::Line BeatLines::shown(Line line, double pointsPerFrame) const {
    // Points between two lines, and between two numbers.
    constexpr double kBeatRoom = 12.0, kBarRoom = 24.0, kNumberRoom = 48.0;
    if (line.kind == Line::None || !(_now.beatsPerFrame > 0.0)) return {};
    const double pointsPerBeat = pointsPerFrame / _now.beatsPerFrame;
    if (line.kind == Line::Beat) return pointsPerBeat * _now.beatsPerLine >= kBeatRoom ? line : Line{};
    // The first bar of every so many: 1, 5, 9 ... of four.
    const auto first = [&](double room) {
        int64_t every = 1;
        while (static_cast<double>(every) * pointsPerBeat * _now.beatsPerBar < room && every < 4096) every *= 2;
        return (line.bar - 1) % every == 0;
    };
    if (!first(kBarRoom)) return {};
    line.numbered = first(kNumberRoom);
    return line;
}

} // namespace kathos
