//
//  CompassTests.cpp
//  kathos-core-tests
//
//  Kathos Compass: notes and cents from audio, harmonics folded into their
//  fundamental, chords, the release, the wheel's geometry and the settings.
//

#include <kathos/compass/CompassEngine.h>
#include <kathos/compass/CompassSettings.h>
#include <kathos/core/StateCodec.h>
#include <kathos/pitch/Notes.h>

#include <doctest/doctest.h>

#include <cmath>
#include <set>
#include <string>
#include <vector>

using namespace kathos;
using namespace kathos::compass;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRate = 48000.0;

struct Partial {
    double hz;
    double amplitude;
};

// `seconds` of the partials, as stereo, through the engine in host blocks.
// Every call starts at phase 0, so no test depends on the ones before it
// (partials a few cents apart beat, and the phase decides how they fold).
void play(CompassEngine& e, const std::vector<Partial>& partials, double seconds) {
    constexpr size_t kBlock = 512;
    double t = 0.0;
    std::vector<float> lr(kBlock * 2);
    size_t left = static_cast<size_t>(seconds * kRate);
    while (left > 0) {
        const size_t n = std::min(left, kBlock);
        for (size_t i = 0; i < n; ++i) {
            double v = 0.0;
            for (const Partial& p : partials) v += p.amplitude * std::sin(2.0 * kPi * p.hz * t);
            lr[2 * i] = lr[2 * i + 1] = static_cast<float>(v);
            t += 1.0 / kRate;
        }
        e.process(lr.data(), n);
        left -= n;
    }
}

// A note with harmonics 1..count at 1/k.
std::vector<Partial> note(int midi, int count = 6, double amplitude = 0.2) {
    std::vector<Partial> out;
    for (int k = 1; k <= count; ++k) out.push_back({pitch::hzFromNote(midi) * k, amplitude / k});
    return out;
}

std::vector<Partial> operator+(std::vector<Partial> a, const std::vector<Partial>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

double db(float power, float top) { return 10.0 * std::log10(std::max(power, 1e-30f) / top); }

CompassEngine engine(bool fold = true) {
    EngineSettings s;
    s.foldHarmonics = fold;
    CompassEngine e;
    e.configure(s, kRate);
    return e;
}

int loudest(const Chroma& c) {
    int best = 0;
    for (int n = 1; n < kNotes; ++n) {
        if (c.power[n] > c.power[best]) best = n;
    }
    return best;
}

} // namespace

TEST_CASE("Compass: a sine is its note, with its cents") {
    CompassEngine e = engine();
    REQUIRE(e.fftSize() == 16384);
    play(e, {{220.0, 0.25}}, 0.6);
    Chroma c = e.chroma();
    CHECK(loudest(c) == 9);   // A
    CHECK(std::fabs(c.cents[9]) < 3.0);
    for (int n = 0; n < kNotes; ++n) {
        if (n != 9) CHECK(db(c.power[n], c.top) < -40.0);
    }

    CompassEngine sharp = engine();
    play(sharp, {{pitch::hzFromNote(64.23), 0.25}}, 0.6);   // E4, 23 cents sharp
    c = sharp.chroma();
    CHECK(loudest(c) == 4);
    CHECK(c.cents[4] == doctest::Approx(23.0).epsilon(0.15));
}

TEST_CASE("Compass: a sub bass below 50 Hz is its note") {
    // An 808 at F1 (43.65 Hz), nearly a pure sine, 5 cents sharp.
    CompassEngine e = engine();
    play(e, {{pitch::hzFromNote(29.05), 0.3}, {pitch::hzFromNote(29.05) * 2, 0.02}}, 0.8);
    const Chroma c = e.chroma();
    CHECK(loudest(c) == 5);   // F
    CHECK(std::fabs(c.cents[5] - 5.0) < 6.0);
    for (int n = 0; n < kNotes; ++n) {
        if (n != 5) CHECK(db(c.power[n], c.top) < -20.0);
    }

    // The lowest note looked for: A0.
    CompassEngine a0 = engine();
    play(a0, {{27.5, 0.3}}, 1.0);
    CHECK(loudest(a0.chroma()) == 9);
}

TEST_CASE("Compass: harmonics fold into their note") {
    // C3 with six harmonics: C C G C E G.
    CompassEngine folded = engine(true);
    play(folded, note(48), 0.6);
    const Chroma f = folded.chroma();
    CHECK(loudest(f) == 0);
    CHECK(db(f.power[7], f.top) < -30.0);   // G
    CHECK(db(f.power[4], f.top) < -30.0);   // E

    CompassEngine heard = engine(false);
    play(heard, note(48), 0.6);
    const Chroma h = heard.chroma();
    CHECK(loudest(h) == 0);
    CHECK(db(h.power[7], h.top) > -15.0);
    CHECK(db(h.power[4], h.top) > -20.0);
}

TEST_CASE("Compass: a C major triad shows C, E and G") {
    CompassEngine e = engine();
    play(e, note(60) + note(64) + note(67), 0.8);
    const Chroma c = e.chroma();
    for (int n : {0, 4, 7}) CHECK(db(c.power[n], c.top) > -6.0);
    for (int n : {1, 2, 3, 5, 6, 8, 9, 10, 11}) CHECK(db(c.power[n], c.top) < -25.0);
}

TEST_CASE("Compass: a chord over its bass keeps the fifth that sits on the bass's third harmonic") {
    CompassEngine e = engine();
    // C3 bass under C4, E4 and G4; G4 is C3's third harmonic.
    play(e, note(48, 6, 0.1) + note(60, 6, 0.12) + note(64, 6, 0.1) + note(67, 6, 0.1), 0.8);
    const Chroma c = e.chroma();
    CHECK(loudest(c) == 0);
    CHECK(db(c.power[7], c.top) > -8.0);   // G
    CHECK(db(c.power[4], c.top) > -8.0);   // E
    for (int n : {1, 2, 3, 5, 6, 8, 9, 10, 11}) {
        CAPTURE(n);
        CHECK(db(c.power[n], c.top) < -20.0);
    }
}

TEST_CASE("Compass: a loud fifth over a quiet bass keeps its own note") {
    CompassEngine e = engine();
    // C2 at -26 dB under G3, which sits at C2's third harmonic.
    play(e, {{pitch::hzFromNote(36), 0.01}, {pitch::hzFromNote(55), 0.2}}, 0.8);
    const Chroma c = e.chroma();
    CHECK(loudest(c) == 7);
    CHECK(c.power[0] > 0.0f);
}

TEST_CASE("Compass: levels fall with the release") {
    EngineSettings s;
    s.releaseSeconds = 0.2;
    CompassEngine e;
    e.configure(s, kRate);
    play(e, {{440.0, 0.25}}, 0.5);
    const float before = e.chroma().power[9];
    REQUIRE(before > 0.0f);
    CHECK_FALSE(e.settled());
    e.idle(0.2);
    CHECK(e.chroma().power[9] == doctest::Approx(before * std::exp(-1.0)).epsilon(0.01));
    e.idle(5.0);
    CHECK(e.settled());
}

TEST_CASE("Compass: silence and noise floors find no notes") {
    CompassEngine e = engine();
    play(e, {}, 0.6);
    CHECK(e.chroma().top == 0.0f);
    play(e, {{440.0, 0.00005}}, 0.6);   // -92 dBFS, under the gate
    CHECK(e.chroma().top == 0.0f);
}

TEST_CASE("Compass: peaks are refined between bins") {
    const double binHz = 3.0;
    std::vector<float> power(4096, 0.0f);
    // A Hann main lobe centred at bin 100.3.
    for (int k = 95; k <= 106; ++k) {
        const double x = k - 100.3;
        const double lobe = std::fabs(x) < 2.0 ? std::pow(std::cos(kPi * x / 4.0), 2.0) : 0.0;
        power[static_cast<size_t>(k)] = static_cast<float>(0.1 * lobe);
    }
    std::vector<Peak> peaks;
    CompassEngine::findPeaks(power.data(), power.size(), binHz, EngineSettings{}, peaks);
    REQUIRE(peaks.size() == 1);
    CHECK(peaks[0].hz == doctest::Approx(100.3 * binHz).epsilon(0.001));
}

TEST_CASE("Compass: roots") {
    std::vector<Peak> peaks = {{100.0, 1.0, -1}, {200.5, 0.5, -1}, {300.0, 0.2, -1}, {450.0, 0.3, -1},
                               {700.0, 50.0, -1}};
    CompassEngine::assignRoots(peaks, true);
    CHECK(peaks[0].root == 0);
    CHECK(peaks[0].own() == doctest::Approx(1.0));
    // Within what a 2nd and 3rd harmonic would have: folded whole.
    CHECK(peaks[1].root == 0);
    CHECK(peaks[1].own() == doctest::Approx(0.0));
    CHECK(peaks[2].root == 0);
    CHECK(peaks[2].own() == doctest::Approx(0.0));
    CHECK(peaks[3].root == 3);   // 4.5x: not a harmonic
    // 7x, but far louder than a 7th harmonic: 2/49 of 100 Hz's power folds.
    CHECK(peaks[4].root == 0);
    CHECK(peaks[4].folded == doctest::Approx(2.0 / 49.0));
    CHECK(peaks[4].own() == doctest::Approx(50.0 - 2.0 / 49.0));
    CompassEngine::assignRoots(peaks, false);
    for (size_t i = 0; i < peaks.size(); ++i) {
        CHECK(peaks[i].root == static_cast<int>(i));
        CHECK(peaks[i].folded == 0.0);
    }
}

TEST_CASE("Compass: the wheel") {
    CHECK(slotOf(0, Order::Chromatic) == 0);
    CHECK(slotOf(7, Order::Chromatic) == 7);
    CHECK(slotOf(7, Order::CircleOfFifths) == 1);    // G next to C
    CHECK(slotOf(2, Order::CircleOfFifths) == 2);    // D
    CHECK(slotOf(5, Order::CircleOfFifths) == 11);   // F on C's other side
    std::set<int> slots;
    for (int pc = 0; pc < 12; ++pc) slots.insert(slotOf(pc, Order::CircleOfFifths));
    CHECK(slots.size() == 12);

    CHECK(spokeAngle(3, 0.0, Order::Chromatic, 20) == doctest::Approx(90.0));
    CHECK(spokeAngle(3, 10.0, Order::Chromatic, 20) == doctest::Approx(97.5));
    CHECK(spokeAngle(3, -40.0, Order::Chromatic, 20) == doctest::Approx(75.0));   // clamped at half a slot
    CHECK(spokeAngle(3, 25.0, Order::Chromatic, 50) == doctest::Approx(97.5));
    CHECK(spokeAngle(3, 25.0, Order::Chromatic, 0) == doctest::Approx(90.0));

    CHECK(spokeLength(1.0, 1.0, 30, -70) == doctest::Approx(1.0));
    CHECK(spokeLength(std::pow(10.0, -1.5), 1.0, 30, -70) == doctest::Approx(0.5));
    CHECK(spokeLength(1e-4, 1.0, 30, -70) == doctest::Approx(0.0));
    CHECK(spokeLength(0.0, 1.0, 30, -70) == 0.0);
    // Near the gate the range shrinks to what is above it.
    CHECK(spokeLength(std::pow(10.0, -6.5), 1e-6, 30, -70) == doctest::Approx(0.5));
    CHECK(spokeLength(1e-8, 1e-8, 30, -70) == 0.0);
}

TEST_CASE("Compass settings: sanitizing, state text, themes") {
    CompassSettings bad;
    bad.order = 4;
    bad.referenceTenths = 9000;
    bad.resolution = 7;
    bad.rangeDb = 25;
    bad.releaseMs = 1;
    bad.gateDb = 0;
    bad.leanCents = 33;
    bad.theme = -2;
    const CompassSettings s = bad.sanitized();
    CHECK(s.order == 0);
    CHECK(s.referenceTenths == kMaxReferenceTenths);
    CHECK(s.resolution == static_cast<int>(Resolution::Fine));
    CHECK(s.rangeDb == 30);
    CHECK(s.releaseMs == kMinReleaseMs);
    CHECK(s.gateDb == kMaxGateDb);
    CHECK(s.leanCents == 20);
    CHECK(s.theme == 0);

    CompassSettings custom;
    custom.order = static_cast<int>(Order::CircleOfFifths);
    custom.foldHarmonics = false;
    custom.outline = true;
    applyTheme(custom, 3);
    CompassSettings back;
    decodeSettings(encodeSettings(custom), back);
    CHECK(back.order == custom.order);
    CHECK_FALSE(back.foldHarmonics);
    CHECK(back.outline);
    CHECK(themeMatching(back) == 3);

    CHECK(themeMatching(CompassSettings{}) == kDefaultTheme);
    CHECK(std::string(compassThemes()[kDefaultTheme].name) == "P3 amber");
    const EngineSettings e = engineSettings(CompassSettings{});
    CHECK(e.windowSeconds == doctest::Approx(0.25));
    CHECK(e.releaseSeconds == doctest::Approx(0.3));
    CHECK(e.foldHarmonics);
}
