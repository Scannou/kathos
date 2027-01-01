//
//  WaveformTests.cpp
//  kathos-core-tests
//
//  Kathos Waveform: what a column holds, full scale, the bands and their colour
//  shares, heights, and the settings.
//

#include <kathos/core/StateCodec.h>
#include <kathos/waveform/WaveformEngine.h>
#include <kathos/waveform/WaveformSettings.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

using namespace kathos::waveform;

namespace {

constexpr double kRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

WaveformEngine engine(int channels = ChannelsLeftRight) {
    WaveformEngine e;
    e.configure({channels, 200.0, 2000.0}, kRate);
    return e;
}

// Interleaved, the right side `right` times the left.
std::vector<float> sine(double hz, double amplitude, size_t frames, double right = 1.0) {
    std::vector<float> lr(frames * 2);
    for (size_t i = 0; i < frames; ++i) {
        const double x = amplitude * std::sin(2.0 * kPi * hz * static_cast<double>(i) / kRate);
        lr[2 * i] = static_cast<float>(x);
        lr[2 * i + 1] = static_cast<float>(x * right);
    }
    return lr;
}

// The columns of `hop` frames each.
std::vector<Column> columns(WaveformEngine& e, const std::vector<float>& lr, size_t hop) {
    std::vector<Column> out;
    for (size_t at = 0; at + hop <= lr.size() / 2; at += hop) out.push_back(e.process(lr.data() + 2 * at, hop));
    return out;
}

} // namespace

TEST_CASE("Waveform: a column holds the wave's extremes and its RMS level") {
    WaveformEngine e = engine();
    const Column c = columns(e, sine(1000.0, 0.5, 48000, 0.5), 200).back();
    CHECK(c.lanes[0].max == doctest::Approx(0.5).epsilon(0.01));
    CHECK(c.lanes[0].min == doctest::Approx(-0.5).epsilon(0.01));
    CHECK(c.lanes[0].rms == doctest::Approx(0.5 / std::sqrt(2.0)).epsilon(0.02));
    CHECK(c.lanes[1].max == doctest::Approx(0.25).epsilon(0.01));
    CHECK_FALSE(c.lanes[0].overHigh);
    CHECK_FALSE(c.lanes[0].overLow);
}

TEST_CASE("Waveform: the columns of a slow wave join") {
    WaveformEngine e = engine();
    const std::vector<Column> all = columns(e, sine(30.0, 0.8, 9600), 100);
    for (size_t i = 1; i < all.size(); ++i) {
        const Lane &a = all[i - 1].lanes[0], &b = all[i].lanes[0];
        CHECK(std::max(a.min, b.min) <= std::min(a.max, b.max));
    }
    // The RMS level does not follow the wave up and down.
    float least = 1.0f, most = 0.0f;
    for (size_t i = all.size() / 2; i < all.size(); ++i) {
        least = std::min(least, all[i].lanes[0].rms);
        most = std::max(most, all[i].lanes[0].rms);
    }
    CHECK(least > 0.7f * most);
}

TEST_CASE("Waveform: a bass note is a solid shape, not a comb") {
    // Column widths of 60 to 480 per second, notes from 40 Hz up.
    for (size_t hop : {800u, 400u, 300u, 200u, 100u}) {
        for (double hz : {40.0, 50.0, 65.0, 90.0}) {
            CAPTURE(hop);
            CAPTURE(hz);
            WaveformEngine e = engine();
            const std::vector<Column> all = columns(e, sine(hz, 0.8, 48000), hop);
            float leastBand = 1.0f, mostBand = 0.0f;
            for (size_t i = all.size() / 2; i < all.size(); ++i) {
                const Lane& lane = all[i].lanes[0];
                CHECK(lane.max > 0.76f);
                CHECK(lane.min < -0.76f);
                leastBand = std::min(leastBand, lane.bands[BandLow]);
                mostBand = std::max(mostBand, lane.bands[BandLow]);
            }
            CHECK(leastBand > 0.5f * mostBand);
        }
    }
}

TEST_CASE("Waveform: a hit begins in its own column and is soon over") {
    WaveformEngine e = engine();
    std::vector<float> lr(48000 * 2, 0.0f);
    lr[2 * 24000] = 0.9f;
    const std::vector<Column> all = columns(e, lr, 400);
    CHECK(all[59].lanes[0].max == 0.0f);
    CHECK(all[60].lanes[0].max == 0.9f);
    CHECK(all[61].lanes[0].max < 0.2f);   // not held as long as a bass note
    CHECK(std::fabs(all[63].lanes[0].max) < 0.02f);
}

TEST_CASE("Waveform: a hit over a bass note is as short as without it") {
    WaveformEngine e = engine();
    std::vector<float> lr = sine(50.0, 0.4, 48000 * 2);
    for (size_t i = 0; i < 96; ++i) {   // 2 ms of 8 kHz
        const float x = 0.4f * static_cast<float>(std::sin(2.0 * kPi * 8000.0 * static_cast<double>(i) / kRate));
        lr[2 * (48000 + i)] += x;
        lr[2 * (48000 + i) + 1] += x;
    }
    const std::vector<Column> all = columns(e, lr, 200);
    const auto height = [&](size_t i) { return all[i].lanes[0].max - all[i].lanes[0].min; };
    CHECK(height(239) < 0.82f);
    CHECK(height(240) > 0.95f);
    for (size_t i = 242; i < 260; ++i) {
        CAPTURE(i);
        CHECK(height(i) < 0.85f);
        CHECK(height(i) > 0.75f);
    }
}

TEST_CASE("Waveform: a chord is a solid shape as well") {
    // Bands whose peaks the crossovers have shifted against each other. All are
    // multiples of 40 Hz: the sum repeats within the time the bass is held.
    constexpr double kNotes[][2] = {{80.0, 6.0}, {280.0, 6.0}, {600.0, 5.0}, {880.0, 3.0}, {1160.0, 6.0}};   // Hz, phase
    std::vector<float> lr(48000 * 2);
    for (size_t i = 0; i < lr.size() / 2; ++i) {
        double x = 0.0;
        for (const auto& [hz, phase] : kNotes) x += 0.12 * std::sin(2.0 * kPi * hz * static_cast<double>(i) / kRate + phase);
        lr[2 * i] = lr[2 * i + 1] = static_cast<float>(x);
    }
    for (size_t hop : {400u, 200u, 100u}) {
        CAPTURE(hop);
        WaveformEngine e = engine();
        const std::vector<Column> all = columns(e, lr, hop);
        float least = 9.0f, most = 0.0f;
        for (size_t i = all.size() / 2; i < all.size(); ++i) {
            least = std::min(least, all[i].lanes[0].max);
            most = std::max(most, all[i].lanes[0].max);
        }
        CHECK(least > 0.85f * most);
    }
}

TEST_CASE("Waveform: the first column starts at its own first sample") {
    WaveformEngine e = engine();
    const std::vector<float> high(200, 0.5f);
    CHECK(e.process(high.data(), 100).lanes[0].min == 0.5f);
    // What follows joins on, also a column without audio.
    const std::vector<float> low(200, -0.25f);
    CHECK(e.process(low.data(), 100).lanes[0].max == 0.5f);
    // The 0.5 is not long ago enough to be forgotten.
    CHECK(e.process(nullptr, 0).lanes[0].max == 0.5f);
    for (int i = 0; i < 12; ++i) e.process(low.data(), 100);
    CHECK(e.process(nullptr, 0).lanes[0].max == -0.25f);
    // After a gap it does not.
    e.reset();
    CHECK(e.process(high.data(), 100).lanes[0].min == 0.5f);
}

TEST_CASE("Waveform: the lanes are the channels asked for") {
    const std::vector<float> lr{0.8f, 0.2f, 0.8f, 0.2f};
    const auto lane = [&](int channels, int index) { return engine(channels).process(lr.data(), 2).lanes[index].max; };
    CHECK(lane(ChannelsLeftRight, 0) == doctest::Approx(0.8));
    CHECK(lane(ChannelsLeftRight, 1) == doctest::Approx(0.2));
    CHECK(lane(ChannelsMidSide, 0) == doctest::Approx(0.5));
    CHECK(lane(ChannelsMidSide, 1) == doctest::Approx(0.3));
    CHECK(lane(ChannelsMid, 0) == doctest::Approx(0.5));
    CHECK(lane(ChannelsLeft, 0) == doctest::Approx(0.8));
    CHECK(lane(ChannelsRight, 0) == doctest::Approx(0.2));
    CHECK(lane(ChannelsSide, 0) == doctest::Approx(0.3));
    CHECK(laneCount(ChannelsMidSide) == 2);
    CHECK(laneCount(ChannelsSide) == 1);
}

TEST_CASE("Waveform: full scale takes three samples in a row, on its own side") {
    const auto of = [](std::vector<float> left) {
        std::vector<float> lr;
        for (float x : left) lr.insert(lr.end(), {x, 0.0f});
        WaveformEngine e = engine();
        return e.process(lr.data(), left.size()).lanes[0];
    };
    CHECK_FALSE(of({0.0f, 1.0f, 1.0f, 0.0f, 1.0f}).overHigh);
    CHECK(of({0.0f, 1.0f, 1.0f, 1.0f, 0.0f}).overHigh);
    CHECK_FALSE(of({0.0f, 1.0f, 1.0f, 1.0f, 0.0f}).overLow);
    CHECK(of({-1.2f, -1.1f, -1.3f}).overLow);

    // Across two columns too.
    WaveformEngine e = engine();
    const std::vector<float> loud(4, 1.0f);
    CHECK_FALSE(e.process(loud.data(), 2).lanes[0].overHigh);
    CHECK(e.process(loud.data(), 2).lanes[0].overHigh);
}

TEST_CASE("Waveform: the loudest band gives the colour") {
    const auto shares = [](double hz) {
        WaveformEngine e = engine();
        return bandShares(columns(e, sine(hz, 0.3, 24000), 200).back().lanes[0].bands);
    };
    CHECK(shares(50.0)[BandLow] > 0.95);
    CHECK(shares(700.0)[BandMid] > 0.95);
    CHECK(shares(9000.0)[BandHigh] > 0.95);
    const auto sum = shares(200.0);
    CHECK(sum[0] + sum[1] + sum[2] == doctest::Approx(1.0));
    // Silence has a colour as well.
    const float silent[kBandCount] = {};
    CHECK(bandShares(silent)[BandMid] == 1.0);
}

TEST_CASE("Waveform: each band reaches as far as its own part of the wave") {
    std::vector<float> lr = sine(50.0, 0.5, 48000);
    const std::vector<float> mid = sine(700.0, 0.2, 48000), high = sine(9000.0, 0.1, 48000);
    for (size_t i = 0; i < lr.size(); ++i) lr[i] += mid[i] + high[i];
    WaveformEngine e = engine();
    const Lane lane = columns(e, lr, 200).back().lanes[0];
    const double expected[kBandCount] = {0.5, 0.2, 0.1};
    for (int b = 0; b < kBandCount; ++b) {
        CAPTURE(b);
        CHECK(lane.bandMax[b] == doctest::Approx(expected[b]).epsilon(0.05));
        CHECK(lane.bandMin[b] == doctest::Approx(-expected[b]).epsilon(0.05));
    }
}

TEST_CASE("Waveform: broken samples leave nothing behind") {
    WaveformEngine e = engine();
    std::vector<float> lr = sine(440.0, 0.5, 4800);
    lr[100] = std::numeric_limits<float>::quiet_NaN();
    lr[202] = std::numeric_limits<float>::infinity();
    columns(e, lr, 200);
    const Column c = columns(e, sine(440.0, 0.5, 48000), 200).back();
    CHECK(c.lanes[0].max == doctest::Approx(0.5).epsilon(0.01));
    CHECK(std::isfinite(c.lanes[0].rms));
    for (float power : c.lanes[0].bands) CHECK(std::isfinite(power));
}

TEST_CASE("Waveform: any sample rate has stable bands") {
    for (double rate : {8000.0, 16000.0, 44100.0, 192000.0}) {
        CAPTURE(rate);
        WaveformEngine e;
        e.configure({ChannelsLeftRight, 1000.0, 12000.0}, rate);
        Column c;
        const std::vector<float> lr = sine(3000.0, 0.5, 20000);
        for (const Column& column : columns(e, lr, 100)) c = column;
        for (float power : c.lanes[0].bands) {
            CHECK(std::isfinite(power));
            CHECK(power <= 1.0f);
        }
    }
}

TEST_CASE("Waveform: heights rise with the sample in either scale") {
    WaveformSettings s;
    LevelMap linear(s);
    CHECK(linear(0.0) == 0.0);
    CHECK(linear(0.5) == doctest::Approx(0.5));
    CHECK(linear(-0.5) == doctest::Approx(-0.5));
    CHECK(linear(2.0) == 1.0);
    CHECK(linear.ofDb(-6.0) == doctest::Approx(0.501).epsilon(0.01));

    s.topDb = 6;
    CHECK(LevelMap(s)(1.0) == doctest::Approx(0.501).epsilon(0.01));

    s = {};
    s.levelScale = ScaleDecibels;
    s.rangeDb = 60;
    const LevelMap decibels(s);
    CHECK(decibels(0.0) == 0.0);
    CHECK(decibels(1.0) == doctest::Approx(1.0));
    CHECK(decibels(-std::pow(10.0, -30.0 / 20.0)) == doctest::Approx(-0.5));
    CHECK(decibels(1e-6) == 0.0);
    double last = -1.0;
    for (int i = -100; i <= 100; ++i) {
        CHECK(decibels(i / 100.0) >= last);
        last = decibels(i / 100.0);
    }
}

TEST_CASE("Waveform: auto gain fits the loudest peak, and never goes over 0 dBFS") {
    WaveformSettings s;
    const auto settle = [&](double amplitude) {
        kathos::AutoTop top;
        top.configure(autoTopSettings(s, 0.0));
        top.reset(0.0f);
        WaveformEngine e = engine();
        for (const Column& c : columns(e, sine(200.0, amplitude, 48000 * 8), 400)) top.process(peakDb(c, 2), 400 / kRate);
        return static_cast<double>(top.topDb());
    };
    CHECK(settle(1.0) == 0.0);
    CHECK(settle(1.8) == 0.0);
    CHECK(settle(0.1) == doctest::Approx(-12.0));   // -20 dBFS
    CHECK(settle(0.12) == doctest::Approx(-12.0));
    CHECK(settle(0.001) == doctest::Approx(-36.0));
    CHECK(settle(0.0) == 0.0);                      // silence moves nothing
    s.levelScale = ScaleDecibels;
    CHECK(settle(0.1) == doctest::Approx(-10.0));
}

TEST_CASE("Waveform: auto gain stands still while peaks vary, and while louder ones are in view") {
    const WaveformSettings s;
    kathos::AutoTop top;
    top.configure(autoTopSettings(s, 15.0));
    top.reset(0.0f);
    // Beats between -20 and -14 dBFS: down once, then no more.
    const auto beats = [&](double seconds, float loudest) {
        int moves = 0;
        for (int i = 0; i < seconds * 2; ++i) {
            const float before = top.targetDb();
            top.process(loudest - static_cast<float>(i % 4) * 2.0f, 0.5);
            moves += top.targetDb() != before;
        }
        return moves;
    };
    CHECK(beats(14.0, -14.0f) == 0);   // 15 seconds are in view
    CHECK(beats(60.0, -14.0f) == 1);
    CHECK(top.targetDb() == -6.0f);
    CHECK(beats(60.0, -11.0f) == 0);
    // A loud one: up at once.
    top.process(-1.0f, 0.01);
    CHECK(top.targetDb() == 0.0f);
}

TEST_CASE("Waveform settings: sanitizing, state text, themes") {
    WaveformSettings bad;
    bad.channels = 17;
    bad.scrollSpeed = 7;
    bad.topDb = 5;
    bad.rangeDb = 1000;
    bad.levelScale = -1;
    bad.colorMode = 9;
    bad.fill = 3;
    bad.brightness = 0;
    bad.lowHz = -4;
    bad.highHz = 1000000;
    bad.textSize = 99;
    bad.theme = 400;
    const WaveformSettings s = bad.sanitized();
    CHECK(s.channels == ChannelsLeftRight);
    CHECK(s.scrollSpeed == 120);
    CHECK(s.topDb == 0);
    CHECK(s.rangeDb == kMaxRangeDb);
    CHECK(s.levelScale == ScaleLinear);
    CHECK(s.colorMode == ColorSingle);
    CHECK(s.fill == FillLayers);
    CHECK(s.brightness == kMinBrightness);
    CHECK(s.lowHz == kMinLowHz);
    CHECK(s.highHz == kMaxHighHz);
    CHECK(s.textSize == 10);
    CHECK(s.theme == 0);

    WaveformSettings custom;
    custom.channels = ChannelsMidSide;
    custom.showRms = false;
    custom.fill = FillGlow;
    custom.topDb = -12;
    custom.dark[ColorHigh] = 0xFF123456;
    WaveformSettings back;
    kathos::decodeSettings(kathos::encodeSettings(custom), back);
    CHECK(kathos::encodeSettings(back) == kathos::encodeSettings(custom));
    CHECK(back.dark[ColorHigh] == 0xFF123456);
    CHECK(themeMatching(custom) == 0);

    // Saved before there was a fill to choose: as it looked then. Nothing saved:
    // the defaults.
    WaveformSettings old;
    kathos::decodeSettings("channels=1\ncolor_mode=1\nlow_hz=200\n", old);
    CHECK(old.fill == FillSolid);
    CHECK(old.colorMode == ColorBands);
    CHECK(old.lowHz == 200);
    CHECK(old.brightness == 100);
    WaveformSettings fresh;
    kathos::decodeSettings("", fresh);
    CHECK(fresh.fill == FillLayers);
    CHECK(fresh.brightness == 72);
    CHECK(fresh.colorMode == ColorSingle);

    // The defaults are the default theme's colours.
    CHECK(themeMatching(WaveformSettings{}) == kDefaultTheme);
    CHECK(std::string(waveformThemes()[kDefaultTheme].name) == "P7 blue");
}

TEST_CASE("Waveform themes: the lows in the theme's main colour, the bands apart") {
    const auto apart = [](uint32_t a, uint32_t b) {
        int sum = 0;
        for (int shift = 0; shift <= 16; shift += 8) {
            sum += std::abs(static_cast<int>((a >> shift) & 0xFF) - static_cast<int>((b >> shift) & 0xFF));
        }
        return sum;
    };
    for (int i = 1; i < kThemeCount; ++i) {
        CAPTURE(i);
        const WaveformTheme& t = waveformThemes()[i];
        CHECK(t.light[ColorLow] == kathos::scope::kThemes[i].light.trace);
        CHECK(t.dark[ColorLow] == kathos::scope::kThemes[i].dark.trace);
        for (const uint32_t* c : {t.light, t.dark}) {
            CHECK(c[ColorWave] == c[ColorLow]);
            CHECK(apart(c[ColorLow], c[ColorMid]) >= 60);
            CHECK(apart(c[ColorLow], c[ColorHigh]) >= 100);
            for (int band : {ColorLow, ColorMid, ColorHigh}) CHECK(apart(c[band], c[ColorBackground]) >= 150);
        }
        for (int other = 1; other < i; ++other) CHECK(std::string(t.name) != waveformThemes()[other].name);
    }
    // P3 amber had such bands before the others, and presets hold them.
    CHECK(waveformThemes()[12].dark[ColorLow] == 0xFFFFB000);
    CHECK(waveformThemes()[12].dark[ColorMid] == 0xFFCA9F35);
    CHECK(waveformThemes()[12].dark[ColorHigh] == 0xFF59CEDF);
}
