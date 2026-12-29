//
//  ColumnPacerTests.cpp
//  kathos-core-tests
//
//  The columns of a scrolling picture: each once, in order, evenly spaced, and
//  the picture at rest without audio.
//

#include <kathos/spectrogram/ColumnPacer.h>

#include <doctest/doctest.h>

#include <cstdint>
#include <vector>

using kathos::spectrogram::ColumnPacer;

namespace {

constexpr double kRate = 48000.0, kHop = 1.0 / 240.0, kFrame = 1.0 / 60.0;

// A host that hands over `block` frames at a time, seen once per display frame.
struct Host {
    ColumnPacer pacer{0};
    uint64_t block = 512;
    double now = 1.0, played = 0.0;
    uint64_t base = 0;
    std::vector<int64_t> ends;

    ColumnPacer::State frame(bool plays = true, bool held = false) {
        now += kFrame;
        if (plays) played += kFrame;
        const auto written = base + static_cast<uint64_t>(played * kRate) / block * block;
        const auto state = pacer.frame(now, written, kRate, held);
        if (state == ColumnPacer::State::Runs) {
            pacer.columns(kHop, [&](int64_t end) {
                CHECK(end <= static_cast<int64_t>(written));
                ends.push_back(end);
            });
        }
        return state;
    }
    void run(double seconds) {
        for (double t = 0.0; t < seconds; t += kFrame) frame();
    }
};

} // namespace

TEST_CASE("ColumnPacer: columns come once each, a hop apart") {
    for (uint64_t block : {64u, 512u, 4096u}) {
        CAPTURE(block);
        Host host;
        host.block = block;
        host.run(5.0);
        CHECK(host.ends.size() > 1000);
        for (size_t i = host.ends.size() / 2; i < host.ends.size(); ++i) {
            CHECK(host.ends[i] - host.ends[i - 1] >= 199);
            CHECK(host.ends[i] - host.ends[i - 1] <= 201);
        }
    }
}

TEST_CASE("ColumnPacer: without audio, or held, the picture stops once and rests") {
    using State = ColumnPacer::State;
    Host host;
    host.run(1.0);
    int stops = 0;
    State last = State::Runs;
    for (int i = 0; i < 120; ++i) {
        last = host.frame(false);
        stops += last == State::Stops;
    }
    CHECK(stops == 1);
    CHECK(last == State::Rests);
    // It goes on by itself, and nothing drawn comes again.
    const size_t before = host.ends.size();
    host.run(1.0);
    REQUIRE(host.ends.size() > before);
    CHECK(host.ends[before] > host.ends[before - 1]);

    CHECK(host.frame(true, true) == State::Stops);
    CHECK(host.frame(true, true) == State::Rests);
    CHECK(host.frame() == State::Runs);
}

TEST_CASE("ColumnPacer: a longer read delay repeats no column") {
    Host host;
    host.base = 48000;
    host.run(1.0);
    host.base = 48000 - 14000;   // the reader is held back by that much more
    host.run(2.0);
    for (size_t i = 1; i < host.ends.size(); ++i) CHECK(host.ends[i] > host.ends[i - 1]);
}
