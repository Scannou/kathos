//
//  PitchTests.cpp
//  kathos-core-tests
//
//  Note math and the pitch detector: sines, harmonic-rich tones, octave
//  traps, noise and silence.
//

#include <kathos/pitch/Notes.h>
#include <kathos/pitch/PitchDetector.h>

#include <doctest/doctest.h>

#include <cmath>
#include <random>
#include <vector>

using namespace kathos::pitch;

namespace {

constexpr double kPi = 3.14159265358979323846;

double centsBetween(double hz, double expected) { return 1200.0 * std::log2(hz / expected); }

// `harmonics` amplitudes for harmonics 1, 2, 3 ... of `hz`.
std::vector<float> tone(double hz, double sampleRate, size_t n, const std::vector<double>& harmonics,
                        double phase = 0.3) {
    std::vector<float> out(n);
    for (size_t i = 0; i < n; ++i) {
        double v = 0.0;
        for (size_t h = 0; h < harmonics.size(); ++h) {
            v += harmonics[h] * std::sin(2.0 * kPi * hz * static_cast<double>(h + 1) * static_cast<double>(i) / sampleRate +
                                         phase * static_cast<double>(h + 1));
        }
        out[i] = static_cast<float>(0.25 * v);
    }
    return out;
}

std::vector<float> sine(double hz, double sampleRate, size_t n) { return tone(hz, sampleRate, n, {1.0}); }

// Band-limited sawtooth: every harmonic at 1/k, up to 0.45 of the rate.
std::vector<float> saw(double hz, double sampleRate, size_t n) {
    std::vector<double> h;
    for (int k = 1; hz * k < sampleRate * 0.45 && k <= 60; ++k) h.push_back(1.0 / k);
    return tone(hz, sampleRate, n, h);
}

} // namespace

TEST_CASE("Notes: frequency to note and back") {
    CHECK(noteFromHz(440.0) == doctest::Approx(69.0));
    CHECK(noteFromHz(261.6255653) == doctest::Approx(60.0).epsilon(1e-6));
    CHECK(hzFromNote(57.0) == doctest::Approx(220.0));
    CHECK(hzFromNote(69.0, 442.0) == doctest::Approx(442.0));

    const NearestNote n = nearestNote(445.0);
    CHECK(n.note == 69);
    CHECK(n.cents == doctest::Approx(19.56).epsilon(0.001));
    const NearestNote flat = nearestNote(hzFromNote(40.0 - 0.3));
    CHECK(flat.note == 40);
    CHECK(flat.cents == doctest::Approx(-30.0));
    // A different reference moves every note.
    CHECK(nearestNote(442.0, 442.0).cents == doctest::Approx(0.0));
    CHECK(nearestNote(440.0, 442.0).cents == doctest::Approx(-7.85).epsilon(0.001));
}

TEST_CASE("Notes: names and octaves") {
    CHECK(octaveOf(60) == 4);
    CHECK(octaveOf(59) == 3);
    CHECK(octaveOf(21) == 0);    // A0
    CHECK(octaveOf(-1) == -2);
    CHECK(pitchClass(-1) == 11);
    CHECK(noteNameText(69) == "A4");
    CHECK(noteNameText(61) == "C#4");
    CHECK(noteNameText(61, Accidentals::Flats) == "Db4");
    CHECK(noteNameText(70, Accidentals::Flats) == "Bb4");
    CHECK(noteNameText(40) == "E2");
    CHECK(noteNameText(66, Accidentals::Sharps, false) == "F#");
    const NoteName gb = noteName(66, Accidentals::Flats);
    CHECK(gb.letter == 'G');
    CHECK(gb.accidental == -1);
    CHECK(gb.octave == 4);
}

TEST_CASE("Pitch detector: sines across the range read within a cent") {
    for (const double rate : {44100.0, 48000.0, 96000.0}) {
        PitchDetector d;
        d.configure(rate, 25.0, 4400.0);
        REQUIRE(d.windowSize() > 0);
        for (const double hz : {27.5, 41.2034, 82.4069, 110.0, 196.0, 329.628, 440.0, 1000.0, 2093.0}) {
            CAPTURE(rate);
            CAPTURE(hz);
            const auto s = sine(hz, rate, d.windowSize());
            const PitchEstimate e = d.analyze(s.data());
            REQUIRE(e.voiced());
            CHECK(std::fabs(centsBetween(e.hz, hz)) < 1.0);
            CHECK(e.clarity > 0.95);
        }
    }
}

TEST_CASE("Pitch detector: high notes stay within a few cents") {
    PitchDetector d;
    d.configure(48000.0, 40.0, 4400.0);
    for (const double hz : {3135.96, 4186.01}) {
        CAPTURE(hz);
        const auto s = sine(hz, 48000.0, d.windowSize());
        const PitchEstimate e = d.analyze(s.data());
        REQUIRE(e.voiced());
        CHECK(std::fabs(centsBetween(e.hz, hz)) < 3.0);
    }
}

TEST_CASE("Pitch detector: harmonic-rich tones read their fundamental") {
    PitchDetector d;
    d.configure(48000.0, 40.0, 4400.0);
    for (const double hz : {41.2034, 82.4069, 146.832, 440.0}) {
        CAPTURE(hz);
        const auto s = saw(hz, 48000.0, d.windowSize());
        const PitchEstimate e = d.analyze(s.data());
        REQUIRE(e.voiced());
        CHECK(std::fabs(centsBetween(e.hz, hz)) < 1.0);
    }
}

TEST_CASE("Pitch detector: octave traps") {
    PitchDetector d;
    d.configure(48000.0, 40.0, 4400.0);
    SUBCASE("a second harmonic twice as loud as the fundamental") {
        const auto s = tone(110.0, 48000.0, d.windowSize(), {0.5, 1.0, 0.3});
        const PitchEstimate e = d.analyze(s.data());
        REQUIRE(e.voiced());
        CHECK(std::fabs(centsBetween(e.hz, 110.0)) < 1.0);
    }
    SUBCASE("a missing fundamental reads as the note heard") {
        const auto s = tone(100.0, 48000.0, d.windowSize(), {0.0, 1.0, 0.8, 0.6, 0.5});
        const PitchEstimate e = d.analyze(s.data());
        REQUIRE(e.voiced());
        CHECK(std::fabs(centsBetween(e.hz, 100.0)) < 1.0);
    }
    SUBCASE("a strong fifth above (third harmonic) does not pull it up") {
        const auto s = tone(98.0, 48000.0, d.windowSize(), {0.4, 0.3, 1.0});
        const PitchEstimate e = d.analyze(s.data());
        REQUIRE(e.voiced());
        CHECK(std::fabs(centsBetween(e.hz, 98.0)) < 1.0);
    }
}

TEST_CASE("Pitch detector: noise and silence have no pitch") {
    PitchDetector d;
    d.configure(48000.0, 40.0, 4400.0);
    std::vector<float> silence(d.windowSize(), 0.0f);
    CHECK_FALSE(d.analyze(silence.data()).voiced());

    std::mt19937 rng(7);
    std::uniform_real_distribution<float> u(-0.5f, 0.5f);
    std::vector<float> noise(d.windowSize());
    int voiced = 0;
    for (int trial = 0; trial < 20; ++trial) {
        for (float& v : noise) v = u(rng);
        if (d.analyze(noise.data()).voiced()) ++voiced;
    }
    CHECK(voiced <= 1);
}

// The power spectrum of such a sample overflows a float. The search for the
// pitch used to never return.
TEST_CASE("Pitch detector: a huge sample has no pitch and the search ends") {
    PitchDetector d;
    d.configure(48000.0, 40.0, 4400.0);
    for (float bad : {1e18f, 1e19f, 1e20f, -1e20f, 1e30f, 3e38f}) {
        CAPTURE(bad);
        std::vector<float> x(d.windowSize(), 0.0f);
        x[x.size() / 3] = bad;
        CHECK_FALSE(d.analyze(x.data()).voiced());
    }
}

TEST_CASE("Pitch detector: unconfigured or impossible ranges do nothing") {
    PitchDetector d;
    std::vector<float> s(4096, 0.1f);
    CHECK_FALSE(d.analyze(s.data()).voiced());
    d.configure(48000.0, 1000.0, 900.0);
    CHECK(d.windowSize() == 0);
    d.configure(0.0, 40.0, 4400.0);
    CHECK(d.windowSize() == 0);
}

TEST_CASE("Pitch detector: the window covers the lowest note's periods") {
    PitchDetector d;
    d.configure(48000.0, 40.0, 4400.0);
    CHECK(d.windowSize() >= 2 * 48000 / 40);
    d.configure(192000.0, 25.0, 4400.0);
    CHECK(d.windowSize() > 0);
    CHECK(d.windowSize() <= kathos::spectrum::kMaxFftSize / 2);
}
