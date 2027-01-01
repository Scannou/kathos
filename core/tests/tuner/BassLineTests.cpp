//
//  BassLineTests.cpp
//  kathos-core-tests
//
//  The bass line Kathos Tuner's history can show: slides, a kick over them,
//  what is left out, and that the tuner's own readings do not change with it.
//

#include <kathos/core/StateCodec.h>
#include <kathos/pitch/Notes.h>
#include <kathos/tuner/BassLine.h>
#include <kathos/tuner/TunerEngine.h>
#include <kathos/tuner/TunerSettings.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <vector>

using namespace kathos;
using namespace kathos::tuner;

namespace {

constexpr double kPi = 3.14159265358979323846;

// Mono audio of `seconds` at `rate`.
std::vector<float> sound(double seconds, double rate, const std::function<double(double)>& sample) {
    std::vector<float> out(static_cast<size_t>(seconds * rate));
    for (size_t i = 0; i < out.size(); ++i) out[i] = static_cast<float>(sample(static_cast<double>(i) / rate));
    return out;
}

// The phase, in turns, of a tone that slides from `from` to `to` Hz over
// `seconds`, evenly in notes, at `t` after its start.
double slideTurns(double from, double to, double seconds, double t) {
    const double k = std::log(to / from) / seconds;
    return from * (std::exp(k * t) - 1.0) / k;
}

double slideHz(double from, double to, double seconds, double t) { return from * std::pow(to / from, t / seconds); }

TunerEngine heard(const std::vector<float>& audio, double rate, bool bassLine = true, double gateDb = -48.0) {
    EngineSettings s;
    s.minHz = 25.0;
    s.gateDb = gateDb;
    s.bassLine = bassLine;
    TunerEngine e;
    e.configure(s, rate);
    for (size_t at = 0; at < audio.size(); at += 480) e.process(audio.data() + at, std::min<size_t>(480, audio.size() - at), 1);
    return e;
}

// The share of the readings between two times within `cents` of `hz(t)`.
double rightShare(const BassLine& bass, double from, double to, double cents, const std::function<double(double)>& hz) {
    int all = 0, right = 0;
    for (const BassReading& r : bass.history()) {
        if (r.time < from || r.time > to) continue;
        ++all;
        if (r.voiced() && std::fabs(1200.0 * std::log2(r.hz / hz(r.time))) <= cents) ++right;
    }
    return all > 0 ? static_cast<double>(right) / all : 0.0;
}

} // namespace

TEST_CASE("Bass line: a held note, at every sample rate") {
    for (const double rate : {8000.0, 44100.0, 48000.0, 96000.0, 192000.0}) {
        CAPTURE(rate);
        const double hz = pitch::hzFromNote(33);   // A1
        const TunerEngine e = heard(sound(1.5, rate, [&](double t) { return 0.3 * std::sin(2 * kPi * hz * t); }), rate);
        const auto& history = e.bassLine().history();
        REQUIRE(history.size() > 120);
        CHECK(rightShare(e.bassLine(), 0.1, 1.4, 5.0, [&](double) { return hz; }) == doctest::Approx(1.0));
        // One line, at the level it has: 0.3 is -13.5 dBFS RMS.
        CHECK(history.front().line == history.back().line);
        CHECK(history.back().levelDb == doctest::Approx(-13.5).epsilon(0.02));
        CHECK(history.back().strength > 0.95f);
        // Every 10 ms.
        CHECK(history.back().time - history.front().time == doctest::Approx(0.01 * static_cast<double>(history.size() - 1)).epsilon(0.01));
    }
}

TEST_CASE("Bass line: slides are followed, where and when they are") {
    for (const double seconds : {2.0, 0.8, 0.5}) {
        CAPTURE(seconds);
        const TunerEngine e = heard(sound(seconds, 48000.0, [&](double t) {
            const double x = 2 * kPi * slideTurns(80, 40, seconds, t);
            return 0.25 * (std::sin(x) + 0.5 * std::sin(2 * x) + 0.25 * std::sin(3 * x));
        }), 48000.0);
        CHECK(rightShare(e.bassLine(), 0.0, seconds, 50.0, [&](double t) { return slideHz(80, 40, seconds, t); }) > 0.95);
        // In one piece.
        CHECK(e.bassLine().history().front().line == e.bassLine().history().back().line);
    }
}

TEST_CASE("Bass line: a slide shows while kicks sound with it") {
    // What the tuner's one period cannot read: a kick at 48 Hz every half
    // second over a bass sliding from 75 to 48 Hz.
    const TunerEngine e = heard(sound(4.0, 48000.0, [](double t) {
        const double slide = std::fmod(t, 0.8), kick = std::fmod(t, 0.5);
        return 0.25 * std::sin(2 * kPi * slideTurns(75, 48, 0.8, slide)) + 0.25 * std::exp(-kick / 0.08) * std::sin(2 * kPi * 48 * kick);
    }), 48000.0);
    const auto hz = [](double t) { return slideHz(75, 48, 0.8, std::fmod(t, 0.8)); };
    const double share = rightShare(e.bassLine(), 0.1, 3.9, 60.0, hz);
    CHECK(share > 0.7);
}

TEST_CASE("Bass line: what is not the bass is left out") {
    SUBCASE("quieter than the threshold") {
        const auto tone = sound(1.0, 48000.0, [](double t) { return 0.003 * std::sin(2 * kPi * 55 * t); });   // -53.5 dBFS RMS
        const TunerEngine e = heard(tone, 48000.0);
        for (const BassReading& r : e.bassLine().history()) CHECK_FALSE(r.voiced());
        CHECK(heard(tone, 48000.0, true, -60.0).bassLine().history().back().voiced());
    }
    SUBCASE("far quieter than the bass just before, until that is forgotten") {
        const TunerEngine e = heard(sound(6.0, 48000.0, [](double t) {
            return (t < 1.0 ? 0.5 * std::sin(2 * kPi * 50 * t) : 0.0) + 0.02 * std::sin(2 * kPi * 90 * t);   // 28 dB below it
        }), 48000.0);
        double first = 0.0;
        for (const BassReading& r : e.bassLine().history()) {
            if (r.voiced() && r.hz > 80.0f) {
                first = r.time;
                break;
            }
        }
        // 14 dB more at 6 dB a second.
        CHECK(first > 2.5);
        CHECK(first < 4.5);
    }
    SUBCASE("above the bass") {
        const TunerEngine e = heard(sound(1.0, 48000.0, [](double t) { return 0.5 * std::sin(2 * kPi * 440 * t); }), 48000.0);
        for (const BassReading& r : e.bassLine().history()) CHECK_FALSE((r.voiced() && r.time > 0.2));
    }
    SUBCASE("nothing that would fold onto it from above") {
        // 48 kHz is analysed at 3 kHz: 2950 Hz would read as 50 Hz.
        const TunerEngine e = heard(sound(1.0, 48000.0, [](double t) { return 0.9 * std::sin(2 * kPi * 2950 * t); }), 48000.0);
        for (const BassReading& r : e.bassLine().history()) CHECK_FALSE((r.voiced() && r.time > 0.2));
    }
}

TEST_CASE("Bass line: another note is another line") {
    const TunerEngine e = heard(sound(1.0, 48000.0, [](double t) { return 0.3 * std::sin(2 * kPi * (t < 0.5 ? 41.2 : 82.4) * t); }), 48000.0);
    std::map<uint32_t, std::pair<float, int>> lines;
    for (const BassReading& r : e.bassLine().history()) {
        if (!r.voiced()) continue;
        CHECK(r.line != 0);
        lines[r.line] = {r.hz, lines[r.line].second + 1};
    }
    int held = 0;
    for (const auto& [id, line] : lines) held += line.second >= 20;
    CHECK(held == 2);
}

TEST_CASE("Bass line: leaves the tuner's readings alone, and costs nothing when off") {
    const auto audio = sound(3.0, 48000.0, [](double t) {
        return 0.2 * std::sin(2 * kPi * 110 * t) + 0.1 * std::sin(2 * kPi * 220.5 * t) + 0.05 * std::sin(2 * kPi * 47 * t);
    });
    const TunerEngine off = heard(audio, 48000.0, false), on = heard(audio, 48000.0, true);
    CHECK(off.bassLine().history().empty());
    REQUIRE(off.history().size() == on.history().size());
    for (size_t i = 0; i < off.history().size(); ++i) {
        CHECK(off.history()[i].hz == on.history()[i].hz);
        CHECK(off.history()[i].cents == on.history()[i].cents);
    }
    CHECK(off.snapshot().hz == on.snapshot().hz);
}

TEST_CASE("Bass line: switched on and off, cleared, and with broken samples") {
    TunerEngine e;
    EngineSettings s;
    s.historySeconds = 1.0;
    e.configure(s, 48000.0);
    const auto tone = sound(2.0, 48000.0, [](double t) { return 0.3 * std::sin(2 * kPi * 55 * t); });
    e.process(tone.data(), tone.size(), 1);
    CHECK(e.bassLine().history().empty());
    s.bassLine = true;
    e.update(s);
    e.process(tone.data(), tone.size(), 1);
    REQUIRE_FALSE(e.bassLine().history().empty());
    CHECK(e.bassLine().history().back().voiced());
    // No more than the history is long, and it goes on leaving in silence.
    CHECK(e.bassLine().history().size() <= 101);
    e.idle(5.0);
    CHECK(e.bassLine().history().empty());

    std::vector<float> broken = tone;
    broken[1000] = std::numeric_limits<float>::quiet_NaN();
    broken[2000] = std::numeric_limits<float>::infinity();
    broken[3000] = 1e30f;
    e.process(broken.data(), broken.size(), 1);
    CHECK(e.bassLine().history().back().hz == doctest::Approx(55.0).epsilon(0.01));

    e.reset();
    CHECK(e.bassLine().history().empty());
    e.process(tone.data(), tone.size(), 1);
    CHECK_FALSE(e.bassLine().history().empty());
    s.bassLine = false;
    e.update(s);
    CHECK(e.bassLine().history().empty());
    // Before the sample rate is known.
    TunerEngine none;
    s.bassLine = true;
    none.configure(s, 0.0);
    none.process(tone.data(), 100, 1);
    CHECK(none.bassLine().history().empty());
}

TEST_CASE("Tuner settings: what the history shows") {
    TunerSettings s;
    CHECK(s.everyNote);
    CHECK(s.historyShows == static_cast<int>(HistoryShows::Tuning));
    CHECK_FALSE(engineSettings(s).bassLine);
    s.historyShows = static_cast<int>(HistoryShows::BassLine);
    CHECK(engineSettings(s).bassLine);
    s.view = static_cast<int>(View::Needle);   // no history, nothing to find it for
    CHECK_FALSE(engineSettings(s).bassLine);
    s.historyShows = 7;
    CHECK(s.sanitized().historyShows == static_cast<int>(HistoryShows::Tuning));
}
