//
//  TunerTests.cpp
//  kathos-core-tests
//
//  Kathos Tuner's engine (note tracking, smoothing, the settled value,
//  release, history) and its settings.
//

#include <kathos/core/StateCodec.h>
#include <kathos/pitch/Notes.h>
#include <kathos/tuner/TunerEngine.h>
#include <kathos/tuner/TunerSettings.h>

#include <doctest/doctest.h>

#include <cmath>
#include <functional>
#include <set>
#include <vector>

using namespace kathos;
using namespace kathos::tuner;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRate = 48000.0;

// Feeds the engine a tone whose pitch (in cents from `note`) follows
// `cents(t)`, as stereo, in host-sized blocks.
struct Feeder {
    TunerEngine& engine;
    double phase = 0.0;
    double t = 0.0;

    void play(int note, double seconds, const std::function<double(double)>& cents, double amplitude = 0.3,
              double referenceHz = 440.0) {
        constexpr size_t kBlock = 512;
        std::vector<float> lr(kBlock * 2);
        size_t left = static_cast<size_t>(seconds * kRate);
        while (left > 0) {
            const size_t n = std::min(left, kBlock);
            for (size_t i = 0; i < n; ++i) {
                const double hz = pitch::hzFromNote(note + cents(t) / 100.0, referenceHz);
                phase += 2.0 * kPi * hz / kRate;
                if (phase > 2.0 * kPi) phase -= 2.0 * kPi;
                // A few harmonics, like an instrument.
                const float v = static_cast<float>(amplitude * (std::sin(phase) + 0.5 * std::sin(2 * phase) +
                                                                0.25 * std::sin(3 * phase)));
                lr[2 * i] = v;
                lr[2 * i + 1] = v;
                t += 1.0 / kRate;
            }
            engine.process(lr.data(), n, 2);
            left -= n;
        }
    }

    void silence(double seconds) {
        play(0, seconds, [](double) { return 0.0; }, 0.0);
    }
};

TunerEngine makeEngine(EngineSettings s = {}) {
    TunerEngine e;
    e.configure(s, kRate);
    return e;
}

} // namespace

TEST_CASE("Tuner engine: a steady note") {
    TunerEngine e = makeEngine();
    Feeder f{e};
    f.play(45, 1.0, [](double) { return 5.0; });   // A2, 5 cents sharp
    const Snapshot s = e.snapshot();
    REQUIRE(s.hasNote);
    CHECK(s.active);
    CHECK(s.note == 45);
    CHECK(s.cents == doctest::Approx(5.0).epsilon(0.1));
    REQUIRE(s.hasSettled);
    CHECK(s.settledCents == doctest::Approx(5.0).epsilon(0.1));
    CHECK(s.hz == doctest::Approx(pitch::hzFromNote(45.05)).epsilon(0.001));
    CHECK(e.segments().size() == 1);
    CHECK(s.time == doctest::Approx(1.0).epsilon(0.001));
}

TEST_CASE("Tuner engine: the settled value leaves out the attack") {
    TunerEngine e = makeEngine();
    Feeder f{e};
    // A plucked string: 25 cents sharp at first, settling at -4 within 120 ms.
    f.play(40, 1.2, [](double t) { return -4.0 + 29.0 * std::exp(-t / 0.03); });
    const Snapshot s = e.snapshot();
    REQUIRE(s.hasSettled);
    CHECK(s.note == 40);
    CHECK(std::fabs(s.settledCents + 4.0) < 0.5);
}

TEST_CASE("Tuner engine: the settled value follows a peg being turned") {
    TunerEngine e = makeEngine();
    Feeder f{e};
    f.play(52, 1.0, [](double) { return -20.0; });
    f.play(52, 1.0, [](double) { return 0.0; });
    const Snapshot s = e.snapshot();
    REQUIRE(s.hasSettled);
    CHECK(std::fabs(s.settledCents) < 0.5);
    CHECK(e.segments().size() == 1);
}

TEST_CASE("Tuner engine: a new note starts a new segment") {
    TunerEngine e = makeEngine();
    Feeder f{e};
    f.play(57, 0.5, [](double) { return 0.0; });
    f.play(59, 0.5, [](double) { return 0.0; });
    const Snapshot s = e.snapshot();
    CHECK(s.note == 59);
    REQUIRE(e.segments().size() == 2);
    CHECK(e.segments()[0].note == 57);
    CHECK(e.segments()[1].note == 59);
}

TEST_CASE("Tuner engine: vibrato across the half-way point keeps the note") {
    TunerEngine e = makeEngine();
    Feeder f{e};
    // 10 to 60 cents sharp at 5 Hz, from the low end: crosses +50 every cycle.
    f.play(62, 2.0, [](double t) { return 35.0 - 25.0 * std::cos(2.0 * kPi * 5.0 * t); });
    CHECK(e.segments().size() == 1);
    CHECK(e.snapshot().note == 62);
}

TEST_CASE("Tuner engine: silence ends the note and holds it") {
    TunerEngine e = makeEngine();
    Feeder f{e};
    f.play(45, 0.5, [](double) { return 0.0; });
    f.silence(0.5);
    Snapshot s = e.snapshot();
    CHECK(s.hasNote);
    CHECK_FALSE(s.active);
    CHECK(s.note == 45);

    // A pause shorter than the release keeps the note going.
    f.play(45, 0.5, [](double) { return 0.0; });
    REQUIRE(e.segments().size() == 2);   // the silence above was long enough
    f.silence(0.05);
    f.play(45, 0.3, [](double) { return 0.0; });
    CHECK(e.segments().size() == 2);
}

TEST_CASE("Tuner engine: the gate ignores quiet input") {
    EngineSettings s;
    s.gateDb = -30.0;
    TunerEngine e = makeEngine(s);
    Feeder f{e};
    f.play(45, 0.5, [](double) { return 0.0; }, 0.005);   // about -50 dBFS
    CHECK_FALSE(e.snapshot().hasNote);
    f.play(45, 0.5, [](double) { return 0.0; }, 0.3);
    CHECK(e.snapshot().hasNote);
}

TEST_CASE("Tuner engine: the reference moves the notes") {
    EngineSettings s;
    s.referenceHz = 442.0;
    TunerEngine e = makeEngine(s);
    Feeder f{e};
    f.play(69, 0.6, [](double) { return 0.0; }, 0.3, 440.0);   // 440 Hz against A4 = 442
    const Snapshot snap = e.snapshot();
    CHECK(snap.note == 69);
    CHECK(snap.cents == doctest::Approx(-7.85).epsilon(0.05));
}

TEST_CASE("Tuner engine: history keeps its span and idles on") {
    EngineSettings s;
    s.historySeconds = 1.0;
    TunerEngine e = makeEngine(s);
    Feeder f{e};
    f.play(45, 2.0, [](double) { return 0.0; });
    REQUIRE_FALSE(e.history().empty());
    CHECK(e.history().front().time >= e.time() - 1.0);
    CHECK(e.history().size() <= 101);

    e.idle(0.5);
    CHECK(e.time() == doctest::Approx(2.5).epsilon(0.001));
    CHECK_FALSE(e.snapshot().active);
    e.idle(2.0);
    CHECK(e.history().empty());
    CHECK(e.segments().empty());
}

TEST_CASE("Tuner engine: unconfigured it only keeps time") {
    TunerEngine e;
    std::vector<float> lr(960, 0.2f);
    e.process(lr.data(), 480, 2);
    CHECK_FALSE(e.snapshot().hasNote);
}

TEST_CASE("Tuner settings: sanitizing and the state text") {
    TunerSettings bad;
    bad.view = 9;
    bad.referenceTenths = 100;
    bad.lowestHz = 33;
    bad.toleranceCents = 50;
    bad.response = -1;
    bad.gateDb = 10;
    bad.historySeconds = 7;
    bad.historySide = 4;
    bad.theme = 99;
    const TunerSettings s = bad.sanitized();
    CHECK(s.view == 0);
    CHECK(s.referenceTenths == kMinReferenceTenths);
    CHECK(s.lowestHz == 40);
    CHECK(s.toleranceCents == kMaxToleranceCents);
    CHECK(s.response == static_cast<int>(Response::Normal));
    CHECK(s.gateDb == kMaxGateDb);
    CHECK(s.historySeconds == 10);
    CHECK(s.historySide == static_cast<int>(HistorySide::Below));
    CHECK(s.theme == 0);

    TunerSettings custom;
    custom.view = static_cast<int>(View::History);
    custom.referenceTenths = 4420;
    custom.accidentals = static_cast<int>(pitch::Accidentals::Flats);
    custom.showSettled = false;
    custom.historySide = static_cast<int>(HistorySide::Left);
    applyTheme(custom, 9);
    const std::string text = encodeSettings(custom);
    TunerSettings back;
    decodeSettings(text, back);
    CHECK(back.view == custom.view);
    CHECK(back.referenceTenths == 4420);
    CHECK(back.accidentals == custom.accidentals);
    CHECK_FALSE(back.showSettled);
    CHECK(back.historySide == static_cast<int>(HistorySide::Left));
    CHECK(themeMatching(back) == 9);

    std::set<std::string> keys;
    visitFields(custom, [&keys](std::string_view key, auto&) { CHECK(keys.insert(std::string(key)).second); });
}

TEST_CASE("Tuner settings: themes follow the other plugins' list") {
    CHECK(kThemeCount == meter::kMeterThemeCount);
    const TunerSettings s;
    CHECK(themeMatching(s) == kDefaultTheme);
    for (int i = 0; i < kThemeCount; ++i) {
        CHECK(std::string(tunerThemes()[i].name) == meter::kMeterThemes[i].name);
        CHECK(tunerThemes()[i].dark[ColorInTune] == meter::kMeterThemes[i].dark[2]);
    }
    const EngineSettings e = engineSettings(s);
    CHECK(e.referenceHz == doctest::Approx(440.0));
    CHECK(e.minHz == doctest::Approx(40.0));
    CHECK(e.historySeconds == doctest::Approx(30.0));
}

TEST_CASE("Tuner engine: a bass under a mix reads its own pitch") {
    // A bass at 47.5 Hz (F#1 +47 cents, sustained), with a louder partial at
    // 829 Hz whose period nearly divides the bass's, and a few mid notes.
    const auto run = [](bool mids) {
        TunerEngine e = makeEngine();
        constexpr size_t kBlock = 480;
        std::vector<float> lr(kBlock * 2);
        for (size_t frame = 0; frame < static_cast<size_t>(1.5 * kRate);) {
            for (size_t i = 0; i < kBlock; ++i, ++frame) {
                const double t = frame / kRate;
                double v = 0.3 * std::sin(2 * kPi * 47.5 * t) + 0.04 * std::sin(2 * kPi * 95.0 * t);
                if (mids) {
                    v += 0.25 * std::sin(2 * kPi * 829.3 * t) + 0.08 * std::sin(2 * kPi * 262.5 * t) +
                         0.07 * std::sin(2 * kPi * 371.4 * t) + 0.1 * std::sin(2 * kPi * 546.1 * t);
                }
                lr[2 * i] = lr[2 * i + 1] = static_cast<float>(v);
            }
            e.process(lr.data(), kBlock, 2);
        }
        return e.snapshot();
    };
    const double expected = 1200.0 * std::log2(47.5 / pitch::hzFromNote(30)) - 100.0 * 0;   // from F#1
    for (bool mids : {false, true}) {
        CAPTURE(mids);
        const Snapshot s = run(mids);
        REQUIRE(s.hasNote);
        CHECK(s.hz == doctest::Approx(47.5).epsilon(0.004));   // within ~7 cents
        const double cents = 1200.0 * std::log2(s.hz / pitch::hzFromNote(30));
        CHECK(std::fabs(cents - expected) < 7.0);
    }
}
