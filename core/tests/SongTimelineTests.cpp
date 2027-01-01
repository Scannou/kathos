//
//  SongTimelineTests.cpp
//  kathos-core-tests
//

#include <doctest/doctest.h>
#include <kathos/core/SongTimeline.h>

#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <random>
#include <thread>
#include <vector>

using kathos::BeatLines;
using kathos::SongPoint;
using kathos::SongTimeline;
using Kind = BeatLines::Line::Kind;

namespace {

constexpr double kRate = 48000.0;

// A host: a song that plays on, noted a block at a time.
struct Host {
    std::unique_ptr<SongTimeline> song = std::make_unique<SongTimeline>();
    uint64_t frame = 0;
    double beat = 0.0, tempo = 120.0;
    int numerator = 4, denominator = 4;
    double signatureFrom = 0.0;   // the beat this time signature begins at, and the number of that bar
    int64_t barsBefore = 0;
    bool plays = true;
    double rounding = 0.0;        // the host's, in beats
    std::mt19937 random{5};

    void play(uint64_t frames, uint64_t block = 512) {
        std::uniform_real_distribution<double> off(-1.0, 1.0);
        for (uint64_t left = frames; left > 0;) {
            const uint64_t n = std::min(left, block);
            SongPoint p;
            p.frame = frame;
            p.plays = plays;
            p.beat = beat + rounding * off(random);
            p.beatsPerFrame = tempo / 60.0 / kRate;
            p.beatsPerBar = 4.0 * numerator / denominator;
            p.beatsPerLine = 4.0 / denominator;
            const double bars = std::floor((beat - signatureFrom) / p.beatsPerBar + 1e-9);
            p.barStart = signatureFrom + bars * p.beatsPerBar;
            p.barNumber = barsBefore + static_cast<int64_t>(bars) + 1;
            song->note(p);
            frame += n;
            left -= n;
            if (plays) beat += static_cast<double>(n) * p.beatsPerFrame;
        }
    }
    size_t entries() const {
        uint64_t next = 0;
        size_t count = 0;
        song->read(next, [&](const SongPoint&) { ++count; });
        return count;
    }
};

struct Found {
    int64_t frame;
    Kind kind;
    int64_t bar;
};

std::vector<Found> linesIn(BeatLines& lines, int64_t from, int64_t to, int64_t hop = 200) {
    std::vector<Found> out;
    for (int64_t at = from; at < to; at += hop) {
        const auto line = lines.in(at, std::min(at + hop, to));
        if (line.kind != Kind::None) out.push_back({at, line.kind, line.bar});
    }
    return out;
}

} // namespace

TEST_CASE("Song timeline: a song that plays on is one entry, and has a line per beat") {
    Host host;
    host.play(48000 * 8);   // four bars at 120
    CHECK(host.entries() == 1);
    BeatLines lines(*host.song);
    const auto found = linesIn(lines, 0, 48000 * 8);
    REQUIRE(found.size() == 16);
    for (size_t i = 0; i < found.size(); ++i) {
        CAPTURE(i);
        CHECK(std::llabs(found[i].frame - static_cast<int64_t>(i) * 24000) < 200);
        CHECK(found[i].kind == (i % 4 == 0 ? Kind::Bar : Kind::Beat));
        if (i % 4 == 0) CHECK(found[i].bar == static_cast<int64_t>(i / 4) + 1);
    }
    CHECK(lines.plays());
    CHECK(lines.beatsPerFrame() * kRate * 60.0 == doctest::Approx(120.0));
}

TEST_CASE("Song timeline: whatever the columns and blocks, every line comes once") {
    std::mt19937 random(9);
    for (int round = 0; round < 60; ++round) {
        CAPTURE(round);
        Host host;
        host.tempo = std::uniform_real_distribution<double>(40.0, 240.0)(random);
        host.beat = std::uniform_real_distribution<double>(0.0, 50.0)(random);
        host.rounding = round % 2 ? 0.001 : 0.0;
        const double first = host.beat;
        host.play(48000 * 10, std::uniform_int_distribution<uint64_t>(16, 4096)(random));
        BeatLines lines(*host.song);
        int64_t beats = 0;
        for (int64_t at = 0; at < 48000 * 10;) {
            const int64_t to = std::min<int64_t>(48000 * 10, at + std::uniform_int_distribution<int64_t>(50, 900)(random));
            if (lines.in(at, to).kind != Kind::None) ++beats;
            at = to;
        }
        const double last = host.beat;
        // The ends may fall on either side of a line where the host rounds.
        CHECK(std::llabs(beats - static_cast<int64_t>(std::ceil(last) - std::ceil(first))) <= (round % 2 ? 1 : 0));
    }
}

TEST_CASE("Song timeline: a loop, a stop and another tempo") {
    Host host;
    host.play(48000 * 4);          // bars 1 and 2
    host.beat = 0.0;               // the loop's start
    host.play(48000 * 4);
    CHECK(host.entries() == 2);
    host.plays = false;
    host.play(48000);
    CHECK(host.entries() == 3);
    host.plays = true;
    host.beat = 16.0;              // bar 5
    host.tempo = 60.0;
    host.play(48000 * 4);
    BeatLines lines(*host.song);
    std::vector<int64_t> bars;
    int beats = 0;
    for (const Found& f : linesIn(lines, 0, 48000 * 13)) {
        if (f.kind == Kind::Bar) bars.push_back(f.bar);
        else ++beats;
        CHECK((f.frame < 48000 * 8 || f.frame >= 48000 * 9 - 200));   // none while it stops
    }
    CHECK(bars == std::vector<int64_t>{1, 2, 1, 2, 5});
    CHECK(beats == 4 * 3 + 3);
}

TEST_CASE("Song timeline: 6/8 has six lines a bar, and signatures can change") {
    Host host;
    host.numerator = 6;
    host.denominator = 8;
    host.play(48000 * 3);          // two bars of three quarter notes at 120
    host.signatureFrom = host.beat;
    host.barsBefore = 2;
    host.numerator = 4;
    host.denominator = 4;
    host.play(48000 * 4);
    BeatLines lines(*host.song);
    std::vector<int64_t> bars;
    int beats = 0;
    for (const Found& f : linesIn(lines, 0, 48000 * 7)) {
        if (f.kind == Kind::Bar) bars.push_back(f.bar);
        else ++beats;
    }
    CHECK(bars == std::vector<int64_t>{1, 2, 3, 4});
    CHECK(beats == 2 * 5 + 2 * 3);
}

TEST_CASE("Song timeline: lines and numbers leave out what has no room") {
    Host host;
    host.play(48000 * 40);   // 20 bars of two seconds
    const auto count = [&](double pointsPerSecond) {
        BeatLines lines(*host.song);
        std::array<int, 3> n{};   // beats, bars, numbers
        for (int64_t at = 0; at < 48000 * 40; at += 200) {
            const auto line = lines.shown(lines.in(at, at + 200), pointsPerSecond / kRate);
            n[0] += line.kind == Kind::Beat;
            n[1] += line.kind == Kind::Bar;
            n[2] += line.numbered;
            if (line.numbered) CHECK(line.kind == Kind::Bar);
        }
        return n;
    };
    CHECK(count(120) == std::array<int, 3>{60, 20, 20});
    CHECK(count(15) == std::array<int, 3>{0, 20, 10});   // 7.5 points a beat, 30 a bar
    CHECK(count(5) == std::array<int, 3>{0, 5, 3});      // every fourth, every eighth
}

TEST_CASE("Song timeline: before the song's start and nonsense from the host") {
    Host host;
    host.beat = -4.0;              // a bar of count-in
    host.play(48000 * 4);
    BeatLines lines(*host.song);
    std::vector<int64_t> bars;
    for (const Found& f : linesIn(lines, 0, 48000 * 4)) {
        if (f.kind == Kind::Bar) bars.push_back(f.bar);
    }
    CHECK(bars == std::vector<int64_t>{0, 1});

    // No song at all, and stretches from before the history began.
    auto none = std::make_unique<SongTimeline>();
    BeatLines nothing(*none);
    CHECK(nothing.in(-500, 5000).kind == Kind::None);
    CHECK_FALSE(nothing.plays());
}

TEST_CASE("Song timeline: a reader that comes late, and one beside the writer") {
    Host host;
    for (int i = 0; i < 3000; ++i) {
        host.tempo = 100.0 + i % 50;
        host.play(512);
    }
    CHECK(host.entries() == SongTimeline::kPoints);

    auto song = std::make_unique<SongTimeline>();
    std::atomic<bool> done{false};
    std::thread writer([&] {
        for (uint64_t i = 1; i <= 200000; ++i) {
            SongPoint p;
            p.frame = i;
            p.plays = true;
            p.beat = p.barStart = p.beatsPerBar = p.beatsPerLine = static_cast<double>(i);
            p.beatsPerFrame = static_cast<double>(i);
            p.barNumber = static_cast<int64_t>(i);
            song->note(p);
        }
        done = true;
    });
    uint64_t next = 0, last = 0;
    bool whole = true, inOrder = true;
    while (!done) {
        song->read(next, [&](const SongPoint& p) {
            const auto i = static_cast<double>(p.frame);
            whole = whole && p.beat == i && p.beatsPerFrame == i && p.barStart == i && p.beatsPerBar == i &&
                    p.beatsPerLine == i && p.barNumber == static_cast<int64_t>(p.frame);
            inOrder = inOrder && p.frame > last;
            last = p.frame;
        });
    }
    writer.join();
    CHECK(whole);
    CHECK(inOrder);
}
