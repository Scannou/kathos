//
//  SpectrumAnalyzerTests.cpp
//  kathos-core-tests
//

#include <kathos/spectrum/SpectrumAnalyzer.h>
#include <kathos/spectrum/SpectrumSettings.h>
#include <kathos/core/AutoTop.h>
#include <kathos/core/StateCodec.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <cmath>
#include <vector>

using namespace kathos::spectrum;

namespace {

constexpr double kTwoPi = 6.283185307179586476925286766559;
constexpr double kRate = 48000.0;

// Streams a stereo sine into the analyzer in real time steps.
struct Driver {
    explicit Driver(SpectrumAnalyzer& a) : analyzer(a) {}

    SpectrumAnalyzer& analyzer;
    double hz = 1000.0;
    float amplitude = 1.0f;
    double phase = 0.0;
    std::vector<float> buffer;

    // Feed `seconds` of signal in display frames of `dt`, ticking after each.
    void run(double seconds, double dt = 1.0 / 60.0, bool audio = true) {
        const int ticks = static_cast<int>(std::lround(seconds / dt));
        for (int t = 0; t < ticks; ++t) {
            if (audio) {
                const size_t frames = static_cast<size_t>(std::lround(dt * kRate));
                buffer.resize(frames * 2);
                for (size_t i = 0; i < frames; ++i) {
                    const float s = amplitude * static_cast<float>(std::sin(phase));
                    phase += kTwoPi * hz / kRate;
                    buffer[2 * i] = buffer[2 * i + 1] = s;
                }
                analyzer.process(buffer.data(), frames);
            }
            analyzer.tick(dt);
        }
    }
};

SpectrumAnalyzer::Settings baseSettings(int mode) {
    SpectrumAnalyzer::Settings s;
    s.barCount = 64;
    s.fftSize = 4096;
    s.freqScale = FreqScaleLog;
    s.minHz = 20;
    s.maxHz = 20000;
    s.smoothingMode = mode;
    s.topDb = 0.0f;
    s.rangeDb = 90.0f;
    return s;
}

float maxOf(const std::vector<float>& v) { return *std::max_element(v.begin(), v.end()); }

} // namespace

TEST_CASE("A steady sine settles at its level in both smoothing modes") {
    for (int mode : {SmoothingAttackDecay, SmoothingRms}) {
        CAPTURE(mode);
        SpectrumAnalyzer a;
        a.configure(baseSettings(mode));
        a.setSampleRate(kRate);
        Driver d{a};
        d.amplitude = 0.5f;   // -6 dBFS
        d.run(2.0);
        // Within the window's scalloping loss (Hann: up to 1.4 dB).
        const float expected = static_cast<float>((90.0 - 6.02) / 90.0);
        CHECK(maxOf(a.bars()) <= expected + 0.002f);
        CHECK(maxOf(a.bars()) >= expected - 1.5f / 90.0f);
        CHECK(a.isActive());
    }
}

TEST_CASE("loudestDb reads the level the bars show, also past the top") {
    for (int mode : {SmoothingAttackDecay, SmoothingRms}) {
        CAPTURE(mode);
        SpectrumAnalyzer::Settings s = baseSettings(mode);
        s.topDb = -30.0f;   // the -6 dBFS sine is far above the display
        SpectrumAnalyzer a;
        a.configure(s);
        a.setSampleRate(kRate);
        Driver d{a};
        d.amplitude = 0.5f;
        d.run(2.0);
        // One more frame, read before its tick as the editor does.
        std::vector<float> frame(800 * 2);
        for (size_t i = 0; i < 800; ++i) {
            frame[2 * i] = frame[2 * i + 1] = 0.5f * static_cast<float>(std::sin(d.phase));
            d.phase += kTwoPi * d.hz / kRate;
        }
        a.process(frame.data(), 800);
        const float loudest = a.loudestDb();
        CHECK(loudest <= -6.02f + 0.2f);
        CHECK(loudest >= -6.02f - 1.5f);
        CHECK(maxOf(a.bars()) == doctest::Approx(1.0f));
        a.tick(1.0 / 60.0);
        // Between two buffers the picture still shows it; after a stop not.
        CHECK(a.loudestDb() == loudest);
        d.run(0.5, 1.0 / 60.0, false);
        CHECK(std::isinf(a.loudestDb()));
    }

    SpectrumAnalyzer silent;
    silent.configure(baseSettings(SmoothingRms));
    silent.setSampleRate(kRate);
    Driver quiet{silent};
    quiet.amplitude = 0.0f;
    quiet.run(0.5);
    CHECK(std::isinf(silent.loudestDb()));
}

TEST_CASE("setTopDb keeps the levels shown at their dB values") {
    SpectrumAnalyzer::Settings s = baseSettings(SmoothingAttackDecay);
    s.peakHoldSec = 1.0f;
    SpectrumAnalyzer a;
    a.configure(s);
    a.setSampleRate(kRate);
    Driver d{a};
    d.amplitude = 0.5f;
    d.run(1.0);
    const std::vector<float> bars = a.bars(), peaks = a.peaks();

    // 9 dB lower: everything shown rises by 9 dB of the 90 dB range.
    a.setTopDb(-9.0f);
    CHECK(a.settings().topDb == -9.0f);
    for (size_t i = 0; i < bars.size(); ++i) {
        CAPTURE(i);
        const float expected = bars[i] > 0.0f ? std::min(1.0f, bars[i] + 0.1f) : 0.0f;
        CHECK(a.bars()[i] == doctest::Approx(expected));
        CHECK(a.peaks()[i] == doctest::Approx(peaks[i] > 0.0f ? std::min(1.0f, peaks[i] + 0.1f) : 0.0f));
    }
    // And back: what was not cut off at the top returns to where it was.
    a.setTopDb(0.0f);
    for (size_t i = 0; i < bars.size(); ++i) {
        if (bars[i] > 0.0f && bars[i] + 0.1f < 1.0f) CHECK(a.bars()[i] == doctest::Approx(bars[i]));
    }
}

TEST_CASE("Bars fall to silence after the audio stops") {
    for (bool hostKeepsCalling : {false, true}) {
        for (int mode : {SmoothingAttackDecay, SmoothingRms}) {
            CAPTURE(mode);
            CAPTURE(hostKeepsCalling);
            SpectrumAnalyzer::Settings s = baseSettings(mode);
            s.peakHoldSec = 0.5f;
            s.peakFall = static_cast<float>(30.0 / 60.0 / 90.0);   // 30 dB/s
            SpectrumAnalyzer a;
            a.configure(s);
            a.setSampleRate(kRate);
            Driver d{a};
            d.run(1.0);
            REQUIRE(maxOf(a.bars()) > 0.8f);
            // A stopped DAW either keeps sending silence or stops calling.
            d.amplitude = 0.0f;
            d.run(5.0, 1.0 / 60.0, hostKeepsCalling);
            CHECK(maxOf(a.bars()) == 0.0f);
            CHECK(maxOf(a.peaks()) == 0.0f);
            CHECK(maxOf(a.shadow()) == 0.0f);
            CHECK_FALSE(a.isActive());
        }
    }
}

TEST_CASE("RMS averaging decays at its time constant") {
    SpectrumAnalyzer::Settings s = baseSettings(SmoothingRms);
    s.rmsMs = 200;
    SpectrumAnalyzer a;
    a.configure(s);
    a.setSampleRate(kRate);
    Driver d{a};
    d.run(2.0);
    const float before = maxOf(a.bars());
    d.amplitude = 0.0f;
    d.run(0.5);
    // Power falls by e^(-t/tau): 10*log10(e) * 0.5 / 0.2 = 10.9 dB, plus up
    // to one FFT frame (85 ms) of the tone still in the window.
    const float fallDb = (before - maxOf(a.bars())) * 90.0f;
    CHECK(fallDb > 6.0f);
    CHECK(fallDb < 11.5f);
}

TEST_CASE("Motion is the same at 60 and 120 Hz refresh") {
    for (int mode : {SmoothingAttackDecay, SmoothingRms}) {
        CAPTURE(mode);
        std::vector<float> levels[2];
        for (int r = 0; r < 2; ++r) {
            SpectrumAnalyzer a;
            a.configure(baseSettings(mode));
            a.setSampleRate(kRate);
            Driver d{a};
            const double dt = r == 0 ? 1.0 / 60.0 : 1.0 / 120.0;
            d.run(1.0, dt);
            d.amplitude = 0.0f;
            d.run(0.25, dt);
            levels[r] = a.bars();
        }
        for (size_t i = 0; i < levels[0].size(); ++i) CHECK(levels[0][i] == doctest::Approx(levels[1][i]).epsilon(0.03));
    }
}

// A buffer longer than a display frame leaves frames without new audio while
// the music plays on. They used to count as a stop: every level sagged.
TEST_CASE("A steady tone reads the same at any host buffer size") {
    for (int mode : {SmoothingAttackDecay, SmoothingRms, SmoothingPeak}) {
        for (double refresh : {60.0, 120.0}) {
            for (size_t block : {64u, 512u, 1024u, 2048u, 4096u, 8192u}) {
                CAPTURE(mode);
                CAPTURE(refresh);
                CAPTURE(block);
                SpectrumAnalyzer a;
                a.configure(baseSettings(mode));
                a.setSampleRate(kRate);
                Driver d{a};
                d.amplitude = 0.5f;
                d.run(2.0);
                const float expected = maxOf(a.bars());
                float lowest = 1.0f, highest = 0.0f;
                size_t sent = 0;
                std::vector<float> buffer(block * 2);
                for (int t = 1; t <= static_cast<int>(2.0 * refresh); ++t) {
                    // The whole buffers the host has handed over by now.
                    while (static_cast<double>(sent + block) <= t / refresh * kRate) {
                        for (size_t i = 0; i < block; ++i) {
                            buffer[2 * i] = buffer[2 * i + 1] = d.amplitude * static_cast<float>(std::sin(d.phase));
                            d.phase += kTwoPi * d.hz / kRate;
                        }
                        a.process(buffer.data(), block);
                        sent += block;
                    }
                    a.tick(1.0 / refresh);
                    lowest = std::min(lowest, maxOf(a.bars()));
                    highest = std::max(highest, maxOf(a.bars()));
                }
                // Within 0.1 dB of the 90 dB range.
                CHECK(lowest > expected - 0.1f / 90.0f);
                CHECK(highest < expected + 0.1f / 90.0f);
            }
        }
    }
}

// Auto gain counts how long the music has been quiet. It used to count only
// the frames with new audio: 13 s for 5 s at a buffer of 2048.
TEST_CASE("Auto gain comes down after its hold at any host buffer size") {
    for (int mode : {SmoothingAttackDecay, SmoothingRms, SmoothingPeak}) {
        for (size_t block : {64u, 512u, 2048u, 4096u, 8192u}) {
            CAPTURE(mode);
            CAPTURE(block);
            SpectrumAnalyzer a;
            a.configure(baseSettings(mode));
            a.setSampleRate(kRate);
            kathos::AutoTop top;
            top.configure(kathos::AutoTop::Settings::forDisplay(90.0f));
            top.reset(0.0f);
            Driver d{a};
            std::vector<float> buffer(block * 2);
            size_t sent = 0;
            double t = 0.0;
            while (t < 30.0 && top.targetDb() == 0.0f) {
                t += 1.0 / 60.0;
                while (static_cast<double>(sent + block) <= t * kRate) {
                    for (size_t i = 0; i < block; ++i) {
                        buffer[2 * i] = buffer[2 * i + 1] = 0.003f * static_cast<float>(std::sin(d.phase));
                        d.phase += kTwoPi * d.hz / kRate;
                    }
                    a.process(buffer.data(), block);
                    sent += block;
                }
                top.process(a.loudestDb(), 1.0 / 60.0);
                a.tick(1.0 / 60.0);
            }
            CHECK(t >= 5.0);
            CHECK(t <= 5.3);
        }
    }
}

TEST_CASE("Levels start to fall soon after the host stops calling") {
    for (int mode : {SmoothingAttackDecay, SmoothingRms, SmoothingPeak}) {
        CAPTURE(mode);
        SpectrumAnalyzer a;
        a.configure(baseSettings(mode));
        a.setSampleRate(kRate);
        Driver d{a};
        d.run(1.0);
        const float playing = maxOf(a.bars());
        d.run(0.2, 1.0 / 60.0, false);   // still within a long buffer
        CHECK(maxOf(a.bars()) == doctest::Approx(playing).epsilon(1e-3));
        d.run(0.3, 1.0 / 60.0, false);
        CHECK(maxOf(a.bars()) < playing - 1.0f / 90.0f);
    }
}

TEST_CASE("Peaks hold, then fall at the set rate") {
    SpectrumAnalyzer::Settings s = baseSettings(SmoothingAttackDecay);
    s.smoothing = 0;
    s.peakHoldSec = 0.5f;
    s.peakFall = static_cast<float>(12.0 / 60.0 / 90.0);   // 12 dB/s
    SpectrumAnalyzer a;
    a.configure(s);
    a.setSampleRate(kRate);
    Driver d{a};
    d.run(1.0);
    const float top = maxOf(a.peaks());
    d.amplitude = 0.0f;
    d.run(0.4);
    CHECK(maxOf(a.peaks()) == doctest::Approx(top).epsilon(1e-4));   // still held
    d.run(1.1);
    // Held 0.5 s after the last loud frame, then 1 s at 12 dB/s.
    CHECK((top - maxOf(a.peaks())) * 90.0f == doctest::Approx(12.0).epsilon(0.1));
}

TEST_CASE("Side layer tracks the side signal only") {
    SpectrumAnalyzer::Settings s = baseSettings(SmoothingRms);
    s.side = true;
    SpectrumAnalyzer a;
    a.configure(s);
    a.setSampleRate(kRate);
    std::vector<float> lr(800 * 2);
    double phase = 0.0;
    for (int t = 0; t < 120; ++t) {
        for (size_t i = 0; i < 800; ++i) {
            const float v = 0.5f * static_cast<float>(std::sin(phase));
            phase += kTwoPi * 1000.0 / kRate;
            lr[2 * i] = v;
            lr[2 * i + 1] = -v;   // all side, no mid
        }
        a.process(lr.data(), 800);
        a.tick(1.0 / 60.0);
    }
    REQUIRE(a.side().size() == a.bars().size());
    CHECK(maxOf(a.side()) > 0.85f);
    CHECK(maxOf(a.bars()) == 0.0f);
}

TEST_CASE("Reconfiguring keeps levels, resampled to the new count") {
    SpectrumAnalyzer a;
    a.configure(baseSettings(SmoothingRms));
    a.setSampleRate(kRate);
    Driver d{a};
    d.run(1.0);
    SpectrumAnalyzer::Settings s = baseSettings(SmoothingRms);
    s.barCount = 200;
    a.configure(s);
    CHECK(a.bars().size() == 200);
    CHECK(a.peaks().size() == 200);
    CHECK(maxOf(a.peaks()) > 0.8f);
    d.run(0.1);
    CHECK(maxOf(a.bars()) > 0.8f);
}

TEST_CASE("Sample-rate change moves the tone to the right band") {
    SpectrumAnalyzer a;
    a.configure(baseSettings(SmoothingRms));
    a.setSampleRate(44100.0);
    a.setSampleRate(kRate);
    Driver d{a};
    d.hz = 5000.0;
    d.run(1.0);
    const auto& bars = a.bars();
    const auto loudest = std::max_element(bars.begin(), bars.end()) - bars.begin();
    // Band centre on a 20 Hz - 20 kHz log axis with 64 bands.
    const double centre = 20.0 * std::pow(1000.0, (loudest + 0.5) / 64.0);
    CHECK(std::fabs(std::log2(centre / 5000.0)) < 10.0 / 64.0);
}

TEST_CASE("Ticks before any sample rate is known show silence") {
    // An editor can open before the host activates the plugin.
    SpectrumAnalyzer a;
    a.configure(baseSettings(SmoothingRms));
    for (int i = 0; i < 10; ++i) CHECK_FALSE(a.tick(1.0 / 60.0));
    CHECK(a.bars().size() == 64);
    CHECK(maxOf(a.bars()) == 0.0f);
    SpectrumAnalyzer b;
    b.tick(1.0 / 60.0);
    CHECK(maxOf(b.bars()) == 0.0f);
}

TEST_CASE("reset clears everything") {
    SpectrumAnalyzer a;
    a.configure(baseSettings(SmoothingAttackDecay));
    a.setSampleRate(kRate);
    Driver d{a};
    d.run(0.5);
    a.reset();
    CHECK(maxOf(a.bars()) == 0.0f);
    CHECK(maxOf(a.peaks()) == 0.0f);
    CHECK_FALSE(a.isActive());
}

TEST_CASE("Settings map to analyzer rates as in fb2k") {
    SpectrumSettings u;
    CHECK(u.viewSizedBars());   // curve mode by default
    SpectrumAnalyzer::Settings s = analyzerSettings(u, 321);
    CHECK(s.barCount == 321);
    CHECK(s.smoothingMode == SmoothingRms);
    CHECK(s.freqScale == FreqScaleLog);
    CHECK(s.peakFall == doctest::Approx(12.0 / 60.0 / 60.0));   // 60 dB range by default
    CHECK(s.peakHoldSec == doctest::Approx(1.08));
    CHECK(s.slopeDbPerOct == doctest::Approx(1.0));   // our default; fb2k's was flat
    // RMS: the shadow falls slower than the RMS curve can.
    const double curveFall = 10.0 * std::log10(std::exp(1.0)) / 0.255 / 60.0 / 60.0;
    CHECK(s.shadowFall < curveFall);

    u.drawMode = DrawModeBars;
    u.barCount = 48;
    CHECK_FALSE(u.viewSizedBars());
    CHECK(analyzerSettings(u, 321).barCount == 48);
}

TEST_CASE("sanitized pulls stored values back into range") {
    SpectrumSettings u;
    u.fftSize = 3000;
    u.rangeDb = 75;
    u.freqScale = 9;
    u.curveOctaveFraction = 5;
    u.barCount = 100000;
    u.peakFallDbPerSec = 0;
    const SpectrumSettings s = u.sanitized();
    CHECK(s.fftSize == 4096);
    CHECK(s.rangeDb == 60);   // the default
    u.rangeDb = 50;
    CHECK(u.sanitized().rangeDb == 50);   // a choice since 0.2.3
    CHECK(s.freqScale == FreqScaleLog);
    CHECK(s.curveOctaveFraction == 24);   // the default
    CHECK(s.barCount == kMaxBarCount);
    CHECK(s.peakFallDbPerSec == kMinPeakFallDbPerSec);

    SpectrumSettings t;
    applyTheme(t, 3);
    CHECK(t.theme == 3);
    CHECK(t.dark.bar == kThemes[3].dark.bar);
    applyTheme(t, 0);
    CHECK(t.theme == 3);
}

TEST_CASE("Default colors are the P7 phosphor theme, phosphors listed first") {
    const SpectrumSettings s;
    REQUIRE(s.theme > 0);
    CHECK(std::string(kThemes[s.theme].name) == "P7 blue");
    CHECK(s.dark.bar == kThemes[s.theme].dark.bar);
    CHECK(s.light.background == kThemes[s.theme].light.background);
    // After "Custom" come the four phosphors, the default among them.
    for (int i = 1; i <= 4; ++i) CHECK(std::string(kThemes[kThemeMenuOrder[i]].name).rfind("P", 0) == 0);
    CHECK(std::find(kThemeMenuOrder + 1, kThemeMenuOrder + 5, s.theme) != kThemeMenuOrder + 5);
    std::vector<int> order(std::begin(kThemeMenuOrder), std::end(kThemeMenuOrder));
    std::sort(order.begin(), order.end());
    for (int i = 0; i < kThemeCount; ++i) CHECK(order[static_cast<size_t>(i)] == i);   // every theme once
}

TEST_CASE("A NaN in the input does not blank the display") {
    SpectrumAnalyzer a;
    a.configure(baseSettings(SmoothingRms));
    a.setSampleRate(kRate);
    std::vector<float> bad(2 * 512, 0.0f);
    bad[10] = std::nanf("");
    a.process(bad.data(), 512);
    a.tick(1.0 / 60.0);
    Driver d{a};
    d.amplitude = 0.5f;
    d.run(1.0);
    for (float v : a.bars()) REQUIRE(std::isfinite(v));
    CHECK(maxOf(a.bars()) > 0.8f);
}

TEST_CASE("With peaks off there is no peak line") {
    SpectrumAnalyzer::Settings s = baseSettings(SmoothingAttackDecay);
    s.peakHold = false;
    SpectrumAnalyzer a;
    a.configure(s);
    a.setSampleRate(kRate);
    Driver d{a};
    d.run(0.5);
    CHECK(maxOf(a.bars()) > 0.5f);
    CHECK(maxOf(a.peaks()) == 0.0f);
}

TEST_CASE("Peak hold is capped at 2 s, and color bars alone keep no peaks") {
    SpectrumAnalyzer::Settings s = baseSettings(SmoothingRms);
    s.peakHoldSec = 10.0f;
    SpectrumAnalyzer a;
    a.configure(s);
    CHECK(a.settings().peakHoldSec == SpectrumAnalyzer::kMaxPeakHoldSec);

    SpectrumSettings u;
    u.peakHoldMs = 5000;
    CHECK(u.sanitized().peakHoldMs == kMaxPeakHoldMs);
    u.drawMode = DrawModeCurve;
    u.curveStyle = CurveStyleColorBars;
    CHECK_FALSE(analyzerSettings(u, 100).peakHold);
    u.curveStyle = CurveStyleLineColorBars;
    CHECK(analyzerSettings(u, 100).peakHold);
}

TEST_CASE("Once silent and settled, ticks do nothing until audio returns") {
    SpectrumAnalyzer a;
    a.configure(baseSettings(SmoothingRms));
    a.setSampleRate(kRate);
    Driver d{a};
    d.run(0.5);
    d.run(8.0, 1.0 / 60.0, false);
    CHECK_FALSE(a.isActive());
    CHECK_FALSE(a.tick(1.0 / 60.0));
    CHECK(maxOf(a.bars()) == 0.0f);
    d.run(0.5);
    CHECK(a.isActive());
    CHECK(maxOf(a.bars()) > 0.8f);
}

TEST_CASE("1/3-octave bars are the ISO bands") {
    const ThirdOctaveRange all = thirdOctaveRange(20, 20000);
    CHECK(all.first == 0);
    CHECK(all.count == kThirdOctaveCount);
    CHECK(std::string(kThirdOctaveNames[all.first]) == "20");
    CHECK(std::string(kThirdOctaveNames[all.first + all.count - 1]) == "20k");
    CHECK(all.loHz == doctest::Approx(17.54).epsilon(0.01));
    CHECK(all.hiHz == doctest::Approx(22627).epsilon(0.01));

    const ThirdOctaveRange mid = thirdOctaveRange(100, 5000);
    CHECK(std::string(kThirdOctaveNames[mid.first]) == "100");
    CHECK(std::string(kThirdOctaveNames[mid.first + mid.count - 1]) == "5k");
    CHECK(thirdOctaveRange(1000, 1100).count == 4);   // never fewer than four

    SpectrumSettings u;
    u.drawMode = DrawModeBars;
    u.barCount = kBarCountThirdOctave;
    u.freqScale = FreqScaleLinear;   // ignored: the bands are logarithmic
    CHECK(u.sanitized().barCount == kBarCountThirdOctave);
    const SpectrumAnalyzer::Settings s = analyzerSettings(u.sanitized(), 321);
    CHECK(s.barCount == kThirdOctaveCount);
    CHECK(s.freqScale == FreqScaleLog);

    // The analyzer's band centres are the exact ISO centres.
    BandMap map;
    BandMap::Config c;
    c.bands = s.barCount;
    c.fftSize = 8192;
    c.sampleRate = 48000;
    c.minHz = s.minHz;
    c.maxHz = s.maxHz;
    c.scale = s.freqScale;
    map.build(c);
    for (int i = 0; i < kThirdOctaveCount; ++i) {
        CAPTURE(i);
        CHECK(map.centreHz(i) == doctest::Approx(thirdOctaveCentreHz(i)).epsilon(1e-6));
    }
}

TEST_CASE("Peaks held until reset do not fall") {
    SpectrumAnalyzer a;
    SpectrumAnalyzer::Settings s;
    s.barCount = 16;
    s.peakHoldForever = true;
    a.configure(s);
    a.setSampleRate(48000);
    std::vector<float> tone(2 * 4096);
    for (size_t i = 0; i < 4096; ++i) tone[2 * i] = tone[2 * i + 1] = 0.5f * std::sin(2.0 * M_PI * 1000.0 * i / 48000.0);
    for (int k = 0; k < 20; ++k) {   // long enough for the bars to settle
        a.process(tone.data(), 4096);
        for (int i = 0; i < 6; ++i) a.tick(1.0 / 60.0);
    }
    const float peak = *std::max_element(a.peaks().begin(), a.peaks().end());
    CHECK(peak > 0.5f);
    std::vector<float> silence(2 * 4096, 0.0f);
    for (int k = 0; k < 20; ++k) {
        a.process(silence.data(), 4096);
        for (int i = 0; i < 30; ++i) a.tick(1.0 / 60.0);
    }
    CHECK(*std::max_element(a.peaks().begin(), a.peaks().end()) == doctest::Approx(peak));
    a.resetPeaks();
    CHECK(*std::max_element(a.peaks().begin(), a.peaks().end()) == 0.0f);
}

TEST_CASE("Peak smoothing rises at once and falls at the release rate") {
    SpectrumAnalyzer a;
    SpectrumAnalyzer::Settings s;
    s.barCount = 16;
    s.smoothingMode = SmoothingPeak;
    s.releaseDbPerSec = 20.0f;
    s.rangeDb = 60.0f;
    s.topDb = 0.0f;
    a.configure(s);
    a.setSampleRate(48000);
    std::vector<float> tone(2 * 2048);
    for (size_t i = 0; i < 2048; ++i) tone[2 * i] = tone[2 * i + 1] = 0.5f * std::sin(2.0 * M_PI * 1000.0 * i / 48000.0);
    for (int k = 0; k < 4; ++k) a.process(tone.data(), 2048);
    a.tick(1.0 / 60.0);
    const auto loudest = [&] { return *std::max_element(a.bars().begin(), a.bars().end()); };
    const float top = loudest();
    CHECK(top > 0.8f);   // -6 dBFS on a 60 dB scale, in one frame
    std::vector<float> silence(2 * 800, 0.0f);
    for (int f = 0; f < 30; ++f) {   // half a second of silence
        a.process(silence.data(), 800);
        a.tick(1.0 / 60.0);
    }
    // 20 dB/s for 0.5 s is 10 dB, a sixth of the 60 dB range.
    CHECK(loudest() == doctest::Approx(top - 10.0f / 60.0f).epsilon(0.02));
}

TEST_CASE("Curve and Bars keep their own smoothing") {
    SpectrumSettings u;
    CHECK(u.activeSmoothingMode() == SmoothingRms);   // curve by default
    u.drawMode = DrawModeBars;
    CHECK(u.activeSmoothingMode() == SmoothingPeak);
    u.setActiveSmoothingMode(SmoothingAttackDecay);
    u.drawMode = DrawModeCurve;
    CHECK(u.activeSmoothingMode() == SmoothingRms);   // untouched
    u.drawMode = DrawModeBars;
    CHECK(u.activeSmoothingMode() == SmoothingAttackDecay);
    CHECK(analyzerSettings(u, 64).smoothingMode == SmoothingAttackDecay);

    // Saved before Bars had their own: both keep the one smoothing.
    SpectrumSettings old;
    kathos::decodeSettings("draw_mode=0\nsmoothing_mode=1\n", old);
    CHECK(old.barsSmoothingMode == SmoothingRms);
    // Saved with it: as saved.
    SpectrumSettings saved;
    kathos::decodeSettings("draw_mode=0\nsmoothing_mode=1\nbars_smoothing_mode=0\n", saved);
    CHECK(saved.barsSmoothingMode == SmoothingAttackDecay);
    // Nothing saved (a new instance): the defaults.
    SpectrumSettings fresh;
    kathos::decodeSettings("", fresh);
    CHECK(fresh.barsSmoothingMode == SmoothingPeak);
}
