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
#include <kathos/tuner/TunerScale.h>
#include <kathos/tuner/TunerSettings.h>

#include <doctest/doctest.h>

#include <cmath>
#include <functional>
#include <limits>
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
    CHECK(TunerSettings().sanitized().gateDb == -48);
    CHECK(engineSettings(TunerSettings()).gateDb == EngineSettings().gateDb);
    TunerSettings bad;
    bad.view = 9;
    bad.referenceTenths = 100;
    bad.lowestHz = 33;
    bad.toleranceCents = 50;
    bad.response = -1;
    bad.gateDb = 10;
    bad.historySeconds = 7;
    bad.historySide = 4;
    bad.textSize = 11;
    bad.theme = 99;
    const TunerSettings s = bad.sanitized();
    CHECK(s.view == 0);
    CHECK(s.referenceTenths == kMinReferenceTenths);
    CHECK(s.lowestHz == 25);
    CHECK(s.toleranceCents == kMaxToleranceCents);
    CHECK(s.response == static_cast<int>(Response::Normal));
    CHECK(s.gateDb == kMaxGateDb);
    CHECK(s.historySeconds == 10);
    CHECK(s.historySide == static_cast<int>(HistorySide::Below));
    CHECK(s.textSize == 10);
    CHECK(s.theme == 0);

    TunerSettings custom;
    custom.view = static_cast<int>(View::History);
    custom.referenceTenths = 4420;
    custom.accidentals = static_cast<int>(pitch::Accidentals::Flats);
    custom.showSettled = false;
    custom.historySide = static_cast<int>(HistorySide::Left);
    custom.textSize = 14;
    CHECK(custom.needleScale == static_cast<int>(NeedleScale::Fine));   // the default
    custom.needleScale = static_cast<int>(NeedleScale::Linear);
    CHECK(custom.historyScale == static_cast<int>(HistoryScale::Auto));   // the default
    custom.historyScale = static_cast<int>(HistoryScale::Fixed50);
    CHECK(custom.historyDetail == static_cast<int>(HistoryDetail::Clean));   // the default
    custom.historyDetail = static_cast<int>(HistoryDetail::More);
    applyTheme(custom, 9);
    const std::string text = encodeSettings(custom);
    TunerSettings back;
    decodeSettings(text, back);
    CHECK(back.view == custom.view);
    CHECK(back.referenceTenths == 4420);
    CHECK(back.accidentals == custom.accidentals);
    CHECK_FALSE(back.showSettled);
    CHECK(back.historySide == static_cast<int>(HistorySide::Left));
    CHECK(back.textSize == 14);
    CHECK(back.needleScale == static_cast<int>(NeedleScale::Linear));
    CHECK(back.historyScale == static_cast<int>(HistoryScale::Fixed50));
    CHECK(back.historyDetail == static_cast<int>(HistoryDetail::More));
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
        // In tune: the level colour, or the cool accent where the level is
        // too close in hue to the warning colour.
        const uint32_t inTune = tunerThemes()[i].dark[ColorInTune];
        CHECK((inTune == meter::kMeterThemes[i].dark[2] || inTune == meter::kMeterThemes[i].dark[5]));
        CHECK(distinctHues(inTune, tunerThemes()[i].dark[ColorOff]));
        CHECK(distinctHues(tunerThemes()[i].light[ColorInTune], tunerThemes()[i].light[ColorOff]));
    }
    const EngineSettings e = engineSettings(s);
    CHECK(e.referenceHz == doctest::Approx(440.0));
    CHECK(e.minHz == doctest::Approx(25.0));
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

// A broken plugin upstream: one such sample must not hang the engine, nor
// stay in the low-pass filter that the bass notes are measured through.
TEST_CASE("Tuner engine: a broken sample leaves nothing behind") {
    // E2 with a stretched second partial, which only the low-passed
    // measurement keeps apart from the fundamental.
    std::vector<float> note(static_cast<size_t>(2.0 * kRate) * 2);
    for (size_t i = 0; i < note.size() / 2; ++i) {
        const double w = 2.0 * kPi * 82.4 * static_cast<double>(i) / kRate;
        note[2 * i] = note[2 * i + 1] =
            static_cast<float>(0.2 * std::sin(w) + 0.12 * std::sin(2.03 * w) + 0.12 * std::sin(5.07 * w));
    }
    const auto readAfter = [&note](float bad, int channels) {
        TunerEngine e = makeEngine();
        std::vector<float> lead(9600 * static_cast<size_t>(channels), 0.0f);
        lead[0] = bad;
        e.process(lead.data(), 9600, channels);
        e.process(note.data(), note.size() / 2, 2);
        return e.snapshot();
    };
    const Snapshot clean = readAfter(0.0f, 2);
    REQUIRE(clean.active);
    for (float bad : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                      -std::numeric_limits<float>::infinity(), 1e20f, 3e38f}) {
        for (int channels : {1, 2}) {
            CAPTURE(bad);
            CAPTURE(channels);
            const Snapshot s = readAfter(bad, channels);
            CHECK(s.active);
            CHECK(s.note == clean.note);
            CHECK(s.hz == doctest::Approx(clean.hz).epsilon(1e-9));
        }
    }
}

TEST_CASE("Tuner engine: clear notes are shown, a stray blip is not") {
    TunerEngine e = makeEngine();
    Feeder f{e};
    f.play(57, 0.6, [](double) { return 4.0; });
    f.silence(0.4);
    // 40 ms of a high note, as a hi-hat's ring might give.
    f.play(80, 0.04, [](double) { return 0.0; });
    f.silence(0.4);
    const auto& segs = e.segments();
    REQUIRE_FALSE(segs.empty());
    CHECK(segs.front().note == 57);
    CHECK(segs.front().shown());
    CHECK(segs.front().meanCents == doctest::Approx(4.0).epsilon(0.25));
    for (const Segment& s : segs) {
        if (s.note == 80) CHECK_FALSE(s.shown());
    }
    // Every reading of the steady note is clear.
    int clear = 0, voiced = 0;
    for (const Reading& r : e.history()) {
        if (r.segment != segs.front().id || !r.voiced()) continue;
        ++voiced;
        if (r.confident()) ++clear;
    }
    CHECK(clear >= voiced * 9 / 10);
}

TEST_CASE("Tuner settings: in tune stands apart from off pitch, saved colours carry over") {
    // P3 amber: deep amber against pale amber, so in tune takes the cool accent.
    CHECK(tunerThemes()[12].dark[ColorInTune] == meter::kMeterThemes[12].dark[5]);
    // Classic (Green) keeps green.
    CHECK(tunerThemes()[2].dark[ColorInTune] == meter::kMeterThemes[2].dark[2]);

    // Colours saved before: P3 amber with in tune amber.
    TunerSettings old;
    const meter::MeterTheme& m = meter::kMeterThemes[12];
    for (int i = 0; i < kColorCount; ++i) {
        old.light[i] = m.light[i];
        old.dark[i] = m.dark[i];
    }
    old.theme = 12;
    REQUIRE(themeMatching(old) == 0);
    migrateThemeColours(old);
    CHECK(themeMatching(old) == 12);
    CHECK(old.dark[ColorInTune] == m.dark[5]);

    // Custom colours are left alone.
    TunerSettings custom;
    custom.dark[ColorInTune] = 0xFF123456;
    const TunerSettings before = custom;
    migrateThemeColours(custom);
    CHECK(custom.dark[ColorInTune] == before.dark[ColorInTune]);
}

TEST_CASE("Tuner engine: steady only while the pitch holds still") {
    TunerEngine e = makeEngine();
    Feeder f{e};
    f.play(57, 0.6, [](double) { return 3.0; });
    CHECK(e.snapshot().steady);
    // A slow slide: 40 cents a second.
    f.play(57, 0.3, [](double t) { return 3.0 + 40.0 * t; });
    CHECK_FALSE(e.snapshot().steady);
    f.play(57, 0.4, [](double) { return 15.0; });
    CHECK(e.snapshot().steady);
    f.silence(0.3);
    CHECK_FALSE(e.snapshot().steady);
}

TEST_CASE("Tuner engine: an unclear reading leaves the needle where it was") {
    TunerEngine e = makeEngine();
    const auto reading = [](double hz, double clarity) {
        pitch::PitchEstimate p;
        p.hz = hz;
        p.clarity = clarity;
        p.rms = 0.1;
        return p;
    };
    double t = 0.0;
    // A4, 6 cents sharp, clear.
    for (int i = 0; i < 30; ++i) e.take(reading(pitch::hzFromNote(69.06), 0.97), t += 0.01);
    Snapshot s = e.snapshot();
    REQUIRE(s.note == 69);
    const double cents = s.cents;

    // C5, but doubtful (0.85): nothing moves, at once, however many there are.
    e.take(reading(pitch::hzFromNote(72.0), 0.85), t += 0.01);
    s = e.snapshot();
    CHECK(s.note == 69);
    CHECK(s.cents == doctest::Approx(cents));
    for (int i = 0; i < 10; ++i) e.take(reading(pitch::hzFromNote(72.0), 0.85), t += 0.01);
    CHECK(e.snapshot().note == 69);
    CHECK(e.snapshot().hz == doctest::Approx(pitch::hzFromNote(69.06)));
    // Not even a doubtful A4 30 cents flat moves the cents.
    e.take(reading(pitch::hzFromNote(68.7), 0.8), t += 0.01);
    CHECK(e.snapshot().cents == doctest::Approx(cents));

    // C5, clear: it takes over as before.
    for (int i = 0; i < TunerEngine::kConfirmReadings + 1; ++i) e.take(reading(pitch::hzFromNote(72.0), 0.95), t += 0.01);
    CHECK(e.snapshot().note == 72);
}

TEST_CASE("Tuner engine: the frequency always matches the cents shown") {
    TunerEngine e = makeEngine();
    Feeder f{e};
    const auto agree = [&] {
        const Snapshot s = e.snapshot();
        REQUIRE(s.hasNote);
        CHECK(1200.0 * std::log2(s.hz / pitch::hzFromNote(s.note)) == doctest::Approx(s.cents).epsilon(1e-6));
        if (s.hasSettled) {
            CHECK(1200.0 * std::log2(s.settledHz / pitch::hzFromNote(s.note)) ==
                  doctest::Approx(s.settledCents).epsilon(1e-6));
        }
    };
    f.play(43, 0.5, [](double) { return 4.0; });
    agree();
    // Mid-slide: the smoothed cents lag the latest reading; Hz follows them.
    f.play(43, 0.12, [](double t) { return 4.0 + 200.0 * (t - 0.5); });
    agree();
    f.play(43, 0.5, [](double) { return 28.0; });
    agree();
}

TEST_CASE("Tuner scale: the needle's angle, linear and fine, and the sticky zone") {
    using S = NeedleScale;
    // Linear: even over +-50 cents, +-55 degrees.
    CHECK(needleDegrees(0, S::Linear) == doctest::Approx(0.0));
    CHECK(needleDegrees(25, S::Linear) == doctest::Approx(27.5));
    CHECK(needleDegrees(-50, S::Linear) == doctest::Approx(-55.0));
    // Fine: +-10 cents take about 40 % of each half; the ends stay put.
    CHECK(needleDegrees(10, S::Fine) / kArcDegrees == doctest::Approx(0.4126).epsilon(0.001));
    CHECK(needleDegrees(-10, S::Fine) == doctest::Approx(-needleDegrees(10, S::Fine)));
    CHECK(needleDegrees(50, S::Fine) == doctest::Approx(55.0));
    CHECK(needleDegrees(6, S::Fine) > needleDegrees(6, S::Linear) * 2.0);
    // The sticky zone: half the main rate in both scales, 55 to 66 degrees.
    for (S s : {S::Linear, S::Fine}) {
        CHECK(needleDegrees(60, s) == doctest::Approx(60.5));
        CHECK(needleDegrees(70, s) == doctest::Approx(66.0));
        CHECK(needleDegrees(-70, s) == doctest::Approx(-66.0));
        CHECK(needleDegrees(95, s) == doctest::Approx(66.0));   // clamped
    }
    CHECK(maxNeedleDegrees() == doctest::Approx(66.0));
    // Monotonic everywhere.
    for (S s : {S::Linear, S::Fine}) {
        for (double c = -69.5; c < 70; c += 0.5) CHECK(needleDegrees(c, s) > needleDegrees(c - 0.5, s));
    }
}

TEST_CASE("Tuner scale: the nearer neighbour lights only past +-50") {
    const Neighbour below = nearerNeighbour(43, -56.0);   // G1 -56: nearer F#1
    CHECK(below.lit);
    CHECK(below.note == 42);
    CHECK(below.cents == doctest::Approx(44.0));
    const Neighbour above = nearerNeighbour(43, 55.0);    // nearer G#1
    CHECK(above.lit);
    CHECK(above.note == 44);
    CHECK(above.cents == doctest::Approx(-45.0));
    CHECK_FALSE(nearerNeighbour(43, -30.0).lit);
    CHECK_FALSE(nearerNeighbour(43, 50.0).lit);
}

TEST_CASE("Tuner scale: the history widens to +-75 and holds before it narrows") {
    HistoryRange r;
    CHECK(r.cents() == doctest::Approx(50.0));
    CHECK(r.update(true, 1.0));          // a settled value beyond +-50
    CHECK(r.extended());
    CHECK(r.cents() == doctest::Approx(75.0));
    CHECK_FALSE(r.update(false, 2.0));   // within the hold
    CHECK(r.extended());
    CHECK_FALSE(r.update(true, 2.5));    // needed again: the hold restarts
    CHECK_FALSE(r.update(false, 4.0));
    CHECK(r.extended());
    CHECK(r.update(false, 2.5 + kExtensionHoldSeconds + 0.01));
    CHECK_FALSE(r.extended());
    // It glides there, and then stands still.
    CHECK(r.cents() < 75.0);
    double now = 4.6, last = r.cents();
    for (int i = 0; i < 100; ++i) {
        r.update(false, now += 0.01);
        CHECK(r.cents() <= last);
        CHECK(last - r.cents() < 3.0);
        last = r.cents();
    }
    CHECK(r.cents() == 50.0);
    CHECK_FALSE(r.update(false, now + 0.01));
}

TEST_CASE("Tuner scale: the bass line's notes") {
    NoteRange r;
    CHECK(r.rows() == kBassHighestNote - kBassLowestNote + 1);
    CHECK_FALSE(r.update(0, -1, 0.0));   // nothing drawn yet
    // The first line: what it needs, at least an octave.
    r.update(31.0, 31.2, 1.0);
    CHECK(r.rows() == kBassFewestNotes);
    double now = 1.0;
    const auto pass = [&](double lowest, double highest, double seconds) {
        bool moved = false;
        for (double until = now + seconds; now < until;) moved = r.update(lowest, highest, now += 0.01);
        return moved;
    };
    CHECK_FALSE(pass(31.0, 31.2, 1.5));
    CHECK(r.low() <= 30.0);
    CHECK(r.high() >= 33.0);
    // A higher line: at once, and gliding.
    const double before = r.high();
    r.update(31.0, 48.5, now += 0.01);
    CHECK(r.high() > before);
    CHECK(r.high() < 48.0);
    CHECK_FALSE(pass(31.0, 48.5, 1.5));
    CHECK(r.high() == 50.0);
    // It is gone: after a while back.
    pass(31.0, 32.0, 1.5);
    CHECK(r.high() == 50.0);
    pass(31.0, 32.0, 2.0);
    CHECK(r.rows() == kBassFewestNotes);
    // Nothing drawn: it stays.
    const double low = r.low();
    CHECK_FALSE(pass(0, -1, 5.0));
    CHECK(r.low() == low);
    // Never past its ends.
    pass(10.0, 70.0, 2.0);
    CHECK(r.low() == kBassLowestNote);
    CHECK(r.high() == kBassHighestNote);
    pass(20.0, 20.5, 4.0);
    CHECK(r.low() == kBassLowestNote);
    CHECK(r.rows() == kBassFewestNotes);
}

TEST_CASE("Tuner scale: the history's range as set") {
    HistoryRange r;
    CHECK(historyRangeCents(HistoryScale::Auto, r) == doctest::Approx(50.0));
    CHECK(historyRangeCents(HistoryScale::Fixed75, r) == doctest::Approx(75.0));
    r.update(true, 1.0);   // a drawn note settled beyond +-50
    CHECK(historyRangeCents(HistoryScale::Auto, r) == doctest::Approx(75.0));
    CHECK(historyRangeCents(HistoryScale::Fixed50, r) == doctest::Approx(50.0));
    CHECK(historyRangeCents(HistoryScale::Fixed75, r) == doctest::Approx(75.0));
    TunerSettings s;
    s.historyScale = 7;
    CHECK(s.sanitized().historyScale == static_cast<int>(HistoryScale::Auto));
    s.historyDetail = 9;
    CHECK(s.sanitized().historyDetail == static_cast<int>(HistoryDetail::Clean));
}

TEST_CASE("Tuner history detail: each level draws at least what the one before does") {
    const HistoryRules clean = historyRules(HistoryDetail::Clean);
    // Clean is the history as it always was.
    CHECK(clean.minRun == 5);
    CHECK(clean.minConfident == TunerEngine::kConfidentReadings);
    CHECK_FALSE(clean.freeGlides);
    CHECK(clean.maxGlideCents == doctest::Approx(60.0));
    HistoryRules before = clean;
    for (HistoryDetail d : {HistoryDetail::More, HistoryDetail::Everything}) {
        const HistoryRules r = historyRules(d);
        CHECK(r.minRun <= before.minRun);
        CHECK(r.minConfident <= before.minConfident);
        CHECK(r.maxGlideCents >= before.maxGlideCents);
        CHECK((r.freeGlides || !before.freeGlides));
        before = r;
    }
    const HistoryRules all = historyRules(HistoryDetail::Everything);
    CHECK(all.minRun == 1);
    CHECK(all.minConfident == 1);
    CHECK(all.freeGlides);
}
