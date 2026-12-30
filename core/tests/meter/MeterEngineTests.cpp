//
//  MeterEngineTests.cpp
//  kathos-core-tests (ported from foo_jl_levelmeter_mac)
//
//  Display ballistics, maxima, clip latching and the combined snapshot.
//

#include "../TestHarness.h"
#include <kathos/core/AudioRing.h>
#include <kathos/meter/DisplaySettings.h>
#include <kathos/meter/MeterEngine.h>

#include <cmath>
#include <limits>
#include <vector>

using namespace kathos::meter;

namespace {

const double kPi = 3.14159265358979323846;
const double kSR = 48000.0;
const double kFrame = 1.0 / 60.0;

// Run `seconds` of a stereo sine (peak `lAmp` / `rAmp`) in 60 Hz frames.
void run(MeterEngine &e, double seconds, double lAmp, double rAmp, double hz = 1000.0,
         double rPhase = 0.0, int channels = 2) {
    static double phase = 0.0;
    const size_t perFrame = (size_t)(kSR * kFrame);
    std::vector<float> buf(perFrame * 2);
    for (int f = 0; f < (int)std::lround(seconds / kFrame); ++f) {
        for (size_t i = 0; i < perFrame; ++i) {
            buf[2 * i] = (float)(lAmp * std::sin(phase));
            buf[2 * i + 1] = (float)(rAmp * std::sin(phase + rPhase));
            phase += 2.0 * kPi * hz / kSR;
        }
        e.process(buf.data(), perFrame, kSR, channels);
        e.advance(kFrame);
    }
}

void idleFor(MeterEngine &e, double seconds) {
    for (int f = 0; f < (int)std::lround(seconds / kFrame); ++f) {
        e.idle(kFrame);
        e.advance(kFrame);
    }
}

void testLevels() {
    g_context = "levels";
    MeterEngine e;
    EngineSettings s;
    s.truePeak = false;
    e.configure(s);
    run(e, 1.0, 0.5, 0.25);
    const Snapshot &snap = e.snapshot();
    EXPECT(std::fabs(snap.ch[0].peakDb + 6.02) < 0.1, "left peak -6 dB");
    EXPECT(std::fabs(snap.ch[1].peakDb + 12.04) < 0.1, "right peak -12 dB");
    EXPECT(std::fabs(snap.ch[0].rmsDb + 9.03) < 0.1, "left RMS -9 dB");
    EXPECT(std::fabs(snap.ch[0].maxDb + 6.02) < 0.1, "max follows peak");
    EXPECT(!snap.ch[0].clip, "no clip");
    EXPECT(snap.active, "active while audio arrives");
    EXPECT(snap.balanceDb < -5.9 && snap.balanceDb > -6.1, "balance leans left by 6 dB");
    EXPECT(snap.correlation > 0.99f, "in-phase pair correlates");

    g_context = "rms sine reads peak";
    s.rmsSineReadsPeak = true;
    e.configure(s);
    run(e, 0.5, 0.5, 0.5);
    EXPECT(std::fabs(e.snapshot().ch[0].rmsDb + 6.02) < 0.1, "+3 dB RMS matches the peak");
}

void testFallAndHold() {
    g_context = "fall and hold";
    MeterEngine e;
    EngineSettings s;
    s.truePeak = false;
    s.peakFallDbPerSecond = 12.0;
    s.peakHoldSeconds = 1.0;
    e.configure(s);
    run(e, 0.5, 1.0, 1.0);
    idleFor(e, 0.5);
    const Snapshot &snap = e.snapshot();
    EXPECT(std::fabs(snap.ch[0].peakDb + 6.0) < 0.3, "bar falls 12 dB/s");
    EXPECT(std::fabs(snap.ch[0].holdDb) < 0.05, "hold stays during the hold time");
    EXPECT(!snap.active, "inactive when idle");
    idleFor(e, 1.0);
    EXPECT(snap.ch[0].holdDb < -5.0, "hold falls after the hold time");
    EXPECT(snap.ch[0].holdDb >= snap.ch[0].peakDb, "hold never under the bar");
    EXPECT(std::fabs(snap.ch[0].maxDb) < 0.05, "max keeps the session peak");

    g_context = "hold forever";
    s.peakHoldForever = true;
    e.configure(s);
    e.resetPeaks();
    run(e, 0.2, 0.5, 0.5);
    idleFor(e, 5.0);
    EXPECT(std::fabs(e.snapshot().ch[0].holdDb + 6.02) < 0.1, "hold kept until reset");
    e.resetPeaks();
    EXPECT(e.snapshot().ch[0].holdDb <= kFloorDb, "reset clears hold");
}

void testClipAndTruePeak() {
    g_context = "clip";
    MeterEngine e;
    EngineSettings s;
    s.truePeak = false;
    e.configure(s);
    run(e, 0.2, 1.2, 0.5);
    EXPECT(e.snapshot().ch[0].clip, "left over 0 dBFS clips");
    EXPECT(!e.snapshot().ch[1].clip, "right does not");
    idleFor(e, 2.0);
    EXPECT(e.snapshot().ch[0].clip, "clip latches");
    e.resetPeaks();
    EXPECT(!e.snapshot().ch[0].clip, "reset clears clip");

    g_context = "clip at full scale";
    // Clipped PCM sits exactly at full scale; it never goes over.
    MeterEngine f;
    f.configure(s);
    std::vector<float> full(800 * 2, -1.0f);
    f.process(full.data(), 800, kSR, 2);
    f.advance(kFrame);
    EXPECT(f.snapshot().ch[0].clip, "full-scale samples light the clip");

    g_context = "true peak over";
    // fs/4 at 45 degrees, samples at 0.99 of a waveform peaking near 1.4:
    // sample peak stays under 0 dBFS, true peak goes over.
    MeterEngine t;
    EngineSettings ts;
    ts.truePeak = true;
    t.configure(ts);
    const size_t n = 800;
    std::vector<float> buf(n * 2);
    for (size_t i = 0; i < n; ++i) {
        const float v = (float)(1.4 * std::sin(2.0 * kPi * (double)i / 4.0 + kPi / 4.0));
        buf[2 * i] = buf[2 * i + 1] = v;
    }
    t.process(buf.data(), n, kSR, 2);
    t.advance(kFrame);
    EXPECT(t.snapshot().ch[0].maxDb > 2.0f, "true peak sees the inter-sample over");
    EXPECT(t.snapshot().ch[0].clip, "inter-sample over lights the clip");
    EXPECT(t.snapshot().truePeakMaxDb > 2.0f, "true peak max");
}

void testNeedle() {
    g_context = "needle reference";
    MeterEngine e;
    EngineSettings s;
    s.referenceDbfs = -18.0;
    e.configure(s);
    // Sine at -18 dBFS RMS reads 0 VU.
    const double amp = std::sqrt(2.0) * std::pow(10.0, -18.0 / 20.0);
    run(e, 1.5, amp, amp);
    EXPECT(std::fabs(e.snapshot().ch[0].needleDb) < 0.2, "0 VU at the reference");

    g_context = "needle stop";
    run(e, 1.0, 1.0, 1.0);
    EXPECT(e.snapshot().ch[0].needleDb < 3.7f, "pinned near +3.6 VU");

    g_context = "needle ppm";
    s.needle = NeedleBallistics::PpmDin;
    e.configure(s);
    run(e, 1.0, amp, amp);
    EXPECT(std::fabs(e.snapshot().ch[0].needleDb) < 0.4, "PPM reads 0 at the reference sine");
    idleFor(e, 1.0);
    EXPECT(e.snapshot().ch[0].needleDb < -12.0f, "PPM falls when idle");
}

void testLoudnessAndStereo() {
    g_context = "loudness";
    MeterEngine e;
    e.configure(EngineSettings());
    const double amp = std::pow(10.0, -23.0 / 20.0);
    run(e, 5.0, amp, amp);
    const Snapshot &snap = e.snapshot();
    EXPECT(std::fabs(snap.momentary + 23.0) < 0.15, "momentary");
    EXPECT(std::fabs(snap.integrated + 23.0) < 0.15, "integrated");
    // Stereo sine: peak -23 dBFS, loudness -23 LUFS, so peak - short-term is 0.
    EXPECT(std::fabs(snap.psrDb) < 0.3, "PSR = peak - short-term");
    idleFor(e, 1.0);
    EXPECT(std::isinf(e.snapshot().momentary), "momentary falls when paused");
    EXPECT(std::fabs(e.snapshot().integrated + 23.0) < 0.15, "integrated kept when paused");
    EXPECT(std::fabs(e.snapshot().truePeakMaxDb + 23.0f) < 0.2f, "measurement true peak");
    e.resetPeaks();
    EXPECT(std::fabs(e.snapshot().truePeakMaxDb + 23.0f) < 0.2f, "peak reset leaves the measurement's peak");
    e.resetLoudness();
    EXPECT(std::isinf(e.snapshot().integrated), "reset loudness");
    EXPECT(e.snapshot().truePeakMaxDb <= kFloorDb, "loudness reset clears its true peak");

    g_context = "out of phase";
    run(e, 1.0, 0.5, 0.5, 1000.0, kPi);
    EXPECT(e.snapshot().correlation < -0.99f, "inverted pair reads -1");

    g_context = "mono source";
    MeterEngine m;
    m.configure(EngineSettings());
    run(m, 1.0, 0.3, 0.3, 1000.0, 0.0, 1);
    EXPECT_EQ(m.snapshot().channels, 1, "mono flagged");
    EXPECT_FLOAT_EQ(m.snapshot().ch[1].rmsDb, m.snapshot().ch[0].rmsDb, "mono channels match");
    EXPECT(m.snapshot().stereoSilent, "no stereo readings for mono");
}

void testSampleRateChange() {
    g_context = "sample rate change";
    MeterEngine e;
    e.configure(EngineSettings());
    run(e, 0.5, 0.5, 0.5);
    std::vector<float> buf(882 * 2, 0.25f);
    for (int f = 0; f < 60; ++f) {
        e.process(buf.data(), 735, 44100.0, 2);
        e.advance(kFrame);
    }
    EXPECT(std::fabs(e.snapshot().ch[0].rmsDb + 12.04) < 0.1, "RMS valid after the switch");
}

void testNonFinite() {
    g_context = "non-finite samples";
    MeterEngine e;
    e.configure(EngineSettings());
    run(e, 0.5, 0.5, 0.5);
    std::vector<float> bad(800 * 2, 0.25f);
    bad[100] = std::numeric_limits<float>::quiet_NaN();
    bad[301] = std::numeric_limits<float>::infinity();
    bad[502] = -std::numeric_limits<float>::infinity();
    e.process(bad.data(), 800, kSR, 2);
    e.advance(kFrame);
    // An inverted pair afterwards: every reading follows the audio again.
    run(e, 3.5, 0.5, 0.5, 1000.0, kPi);
    const Snapshot &snap = e.snapshot();
    EXPECT(std::fabs(snap.ch[0].peakDb + 6.02) < 0.1, "peak");
    EXPECT(std::fabs(snap.ch[1].maxDb + 6.02) < 0.1, "max");
    EXPECT(!snap.ch[0].clip && !snap.ch[1].clip, "no clip");
    EXPECT(std::fabs(snap.ch[0].rmsDb + 9.03) < 0.1, "RMS");
    EXPECT(std::isfinite(snap.ch[0].needleDb) && snap.ch[0].needleDb > 0, "needle");
    EXPECT(snap.correlation < -0.99f, "correlation");
    EXPECT(std::fabs(snap.balanceDb) < 0.1, "balance");
    EXPECT(std::isfinite(snap.momentary) && std::isfinite(snap.integrated), "loudness");
    EXPECT(std::fabs(snap.truePeakMaxDb + 6.02f) < 0.5f, "measurement true peak");
}

// Seconds of idle frames until the engine is settled; -1 if not within `limit`.
double secondsToSettle(MeterEngine &e, double restDb, double limit) {
    for (int f = 1; f <= (int)std::lround(limit / kFrame); ++f) {
        e.idle(kFrame);
        e.advance(kFrame);
        if (e.settled(restDb)) return f * kFrame;
    }
    return -1.0;
}

void testSettled() {
    g_context = "settled";
    const double rest = DisplaySettings().restDb();
    EXPECT_FLOAT_EQ(rest, -60.0, "digital rests at the bottom of the bars");
    MeterEngine e;
    e.configure(EngineSettings());
    EXPECT(e.settled(rest), "settled before any audio");
    run(e, 2.0, 1.0, 0.8, 1000.0, 0.5);
    EXPECT(!e.settled(rest), "not settled with audio");
    // At 4 s the hold is still on its way down the default -60 dB scale.
    idleFor(e, 4.0);
    EXPECT(!e.settled(rest), "not settled 4 s after a stop");
    EXPECT(e.snapshot().ch[0].holdDb > -60.0f, "hold still on the scale at 4 s");
    const double t = secondsToSettle(e, rest, 30.0);
    // 1.5 s hold, then 60 dB at 11.8 dB/s.
    EXPECT(t > 2.0 && t < 3.0, "settles once the hold leaves the scale, 6.6 s after the stop");
    const Snapshot &snap = e.snapshot();
    for (int c = 0; c < 2; ++c) {
        EXPECT(snap.ch[c].peakDb <= -60.0f && snap.ch[c].holdDb <= -60.0f, "bars at rest");
        EXPECT(snap.ch[c].rmsDb <= -120.0f && snap.ch[c].needleDb <= -60.0f, "RMS and needle at rest");
    }
    EXPECT(std::isinf(snap.momentary) && std::isinf(snap.shortTerm), "loudness at rest");
    EXPECT(snap.stereoSilent, "stereo at rest");
    EXPECT(std::isfinite(snap.integrated), "integrated kept");
    EXPECT(!e.settled(-120.0), "a deeper scale still has bars falling");
    run(e, 0.1, 0.5, 0.5);
    EXPECT(!e.settled(rest), "audio wakes it");

    g_context = "settled, analog";
    DisplaySettings analog;
    analog.style = MeterStyle::Analog;
    EXPECT_FLOAT_EQ(analog.restDb(), -1.0, "analog rests at the peak LED");
    analog.peakLed = false;
    EXPECT(std::isinf(analog.restDb()), "no bars and no LED: only the needle");
    MeterEngine a;
    a.configure(EngineSettings());
    run(a, 1.0, 1.0, 1.0);
    const double ta = secondsToSettle(a, analog.restDb(), 30.0);
    EXPECT(ta > 2.5 && ta < 4.5, "settles with the loudness, about 3 s after the stop");

    g_context = "settled, hold forever";
    MeterEngine h;
    EngineSettings hs;
    hs.peakHoldForever = true;
    h.configure(hs);
    run(h, 1.0, 0.5, 0.5);
    EXPECT(secondsToSettle(h, rest, 30.0) > 0, "settles");
    EXPECT(std::fabs(h.snapshot().ch[0].holdDb + 6.02f) < 0.1f, "hold kept");

    g_context = "settled, slowest settings";
    MeterEngine s;
    EngineSettings ss;
    ss.peakFallDbPerSecond = 3.0;
    ss.peakHoldSeconds = 5.0;
    ss.needle = NeedleBallistics::PpmBbc;
    s.configure(ss);
    run(s, 1.0, 1.0, 1.0);
    // 5 s hold, then 120 dB at 3 dB/s.
    const double ts = secondsToSettle(s, -120.0, 120.0);
    EXPECT(ts > 40.0 && ts < 50.0, "settles once the slowest fall reaches the bottom");
}

void testPsrCalculation() {
    g_context = "PSR calculation";
    // A peak of -1.6 dBFS and ST of -13.2 LUFS cannot produce 6.4 LU.
    EXPECT_FLOAT_EQ(psrDifferenceDb(-1.6f, -13.2), 11.6, "peak minus short-term");
    EXPECT(psrDifferenceDb(-1.6f, -13.2) >= 11.6, "the mockup's impossible value is excluded");
    EXPECT_FLOAT_EQ(psrDifferenceDb(-20.0f, -std::numeric_limits<double>::infinity()), kFloorDb,
                    "invalid short-term has no PSR");
}

void testHistory() {
    const double amp = std::pow(10.0, -23.0 / 20.0);
    MeterEngine e;
    e.configure(EngineSettings());
    run(e, 5.0, amp, amp);
    const Snapshot initial = e.snapshot();
    EXPECT(initial.history.size() > 0, "audio fills the history");
    EXPECT(initial.history.hasCurrent() && !initial.history.frozen(), "recording is live");
    EXPECT_FLOAT_EQ(initial.history.current(), initial.shortTerm, "right end is current ST");

    const size_t beforeStall = initial.history.size();
    const float oldest = initial.history.at(0);
    const float frozenCurrent = initial.history.current();
    idleFor(e, 2.0);
    const Snapshot stalled = e.snapshot();
    EXPECT_EQ(stalled.history.size(), beforeStall, "a stall adds no samples");
    EXPECT_FLOAT_EQ(stalled.history.current(), frozenCurrent, "a stall freezes the right end");
    EXPECT(stalled.history.frozen(), "stall freezes recording");

    run(e, 1.0, amp, amp);
    const Snapshot resumed = e.snapshot();
    EXPECT(resumed.history.size() > beforeStall, "audio resumes the history");
    EXPECT(resumed.history.size() - beforeStall <= 11, "resume adds no wall-clock gap");
    EXPECT_FLOAT_EQ(resumed.history.at(0), oldest, "resume does not clear old history");
    EXPECT(!resumed.history.frozen(), "resume unfreezes");
    EXPECT_FLOAT_EQ(resumed.history.current(), resumed.shortTerm, "resumed right end is current ST");

    const size_t beforePeakReset = resumed.history.size();
    const float beforePeakCurrent = resumed.history.current();
    e.resetPeaks();
    EXPECT_EQ(e.snapshot().history.size(), beforePeakReset, "peak reset keeps the trace");
    EXPECT_FLOAT_EQ(e.snapshot().history.current(), beforePeakCurrent, "peak reset keeps its endpoint");
    e.gap();
    EXPECT_EQ(e.snapshot().history.size(), beforePeakReset, "a gap keeps the trace");
    EXPECT(e.snapshot().history.frozen(), "a gap freezes the endpoint");

    e.resetLoudness();
    EXPECT_EQ(e.snapshot().history.size(), 0, "I/LRA reset clears the trace");
    EXPECT(!e.snapshot().history.hasCurrent(), "I/LRA reset clears the endpoint");
    EXPECT(e.snapshot().history.frozen(), "a cleared trace starts frozen");
    EXPECT(!e.snapshot().psrValid, "I/LRA reset clears PSR validity");

    g_context = "history below the absolute gate";
    MeterEngine q;
    q.configure(EngineSettings());
    run(q, 5.0, amp, amp);
    run(q, 5.0, 0.000001, 0.000001);
    const Snapshot quiet = q.snapshot();
    EXPECT(quiet.shortTerm < -70.0 || !std::isfinite(quiet.shortTerm), "quiet audio is below the gate");
    EXPECT(quiet.history.frozen(), "below-gate audio freezes the trace");
    const size_t frozenSize = quiet.history.size();
    const float quietCurrent = quiet.history.current();
    run(q, 2.0, 0.000001, 0.000001);
    EXPECT_EQ(q.snapshot().history.size(), frozenSize, "below-gate audio adds no samples");
    EXPECT_FLOAT_EQ(q.snapshot().history.current(), quietCurrent, "below-gate audio keeps the frozen end");
    run(q, 4.0, amp, amp);
    EXPECT(q.snapshot().history.size() > frozenSize, "loud audio resumes after the gate");
    EXPECT(!q.snapshot().history.frozen(), "resume above the gate unfreezes");
    EXPECT_FLOAT_EQ(q.snapshot().history.current(), q.snapshot().shortTerm, "resumed gate endpoint is ST");
}

} // namespace

TEST_CASE("Meter engine: levels") { testLevels(); }
TEST_CASE("Meter engine: fall and hold") { testFallAndHold(); }
TEST_CASE("Meter engine: clip and true peak") { testClipAndTruePeak(); }
TEST_CASE("Meter engine: needle") { testNeedle(); }
TEST_CASE("Meter engine: loudness and stereo") { testLoudnessAndStereo(); }
TEST_CASE("Meter engine: PSR calculation") { testPsrCalculation(); }
TEST_CASE("Meter engine: loudness history") { testHistory(); }
TEST_CASE("Meter engine: sample rate change") { testSampleRateChange(); }
TEST_CASE("Meter engine: non-finite samples") { testNonFinite(); }
TEST_CASE("Meter engine: settled") { testSettled(); }

TEST_CASE("Meter engine: clip light after samples in a row at full scale") {
    g_context = "over samples";
    const auto withRun = [](int overSamples, int run) {
        MeterEngine e;
        EngineSettings s;
        s.overSamples = overSamples;
        e.configure(s);
        // Quiet audio with `run` samples in a row at full scale on the left only.
        std::vector<float> lr(480 * 2, 0.25f);
        for (int i = 0; i < run; ++i) lr[2 * (100 + i)] = 1.0f;
        e.process(lr.data(), 480, 48000.0, 2);
        e.advance(0.01);
        return std::make_pair(e.snapshot().ch[0].clip, e.snapshot().ch[1].clip);
    };
    EXPECT(withRun(1, 1).first, "1: a single full-scale sample lights it");
    EXPECT(!withRun(3, 2).first, "3: two in a row do not");
    EXPECT(withRun(3, 3).first, "3: three in a row do");
    EXPECT(!withRun(3, 3).second, "only on that channel");
    EXPECT(!withRun(10, 9).first, "10: nine in a row do not");
}

TEST_CASE("Meter engine: nothing is measured across a gap") {
    g_context = "gap";
    const auto constant = [](MeterEngine &e, float value, size_t frames) {
        const std::vector<float> lr(frames * 2, value);
        e.process(lr.data(), frames, kSR, 2);
        e.advance(kFrame);
    };
    MeterEngine e;
    EngineSettings s;
    s.overSamples = 3;
    e.configure(s);
    const double amp = std::pow(10.0, -23.0 / 20.0);
    run(e, 5.0, amp, amp);
    const double integrated = e.snapshot().integrated;
    e.gap();
    run(e, 0.3, 0.7, 0.7);
    EXPECT_FLOAT_EQ(e.snapshot().integrated, integrated, "no gating block across it");
    run(e, 1.0, 0.7, 0.7);
    EXPECT(e.snapshot().integrated > integrated + 1.0, "the measurement goes on");

    // A jump from 0.9 to -0.9 that never was in the audio has no peak.
    constant(e, 0.9f, 4800);
    e.resetLoudness();
    e.gap();
    constant(e, -0.9f, 4800);
    EXPECT(std::fabs(e.snapshot().truePeakMaxDb - 20.0 * std::log10(0.9)) < 0.001, "no true peak across it");

    // Two full-scale samples on either side are not four in a row.
    e.resetPeaks();
    constant(e, 1.0f, 2);
    e.gap();
    constant(e, 1.0f, 2);
    EXPECT(!e.snapshot().ch[0].clip, "no run at full scale across it");
}

// What the Meter does after its main thread was held up: the engine gets the
// whole backlog, in pieces smaller than it, as if it had read all along.
TEST_CASE("Meter engine: a backlog read in pieces is measured whole") {
    g_context = "backlog";
    kathos::AudioRing ring(2, 262144);
    kathos::AudioRingReader reader(ring);
    std::vector<float> piece(2 * 65536);
    MeterEngine late, direct;
    std::vector<float> l(480), r(480), lr(960);
    double phase = 0.0;
    // Louder every 100 ms, so that a missing stretch shows.
    for (int block = 0; block < 500; ++block) {
        const double amp = 0.02 * (1 + block / 10);
        for (size_t i = 0; i < l.size(); ++i) {
            l[i] = r[i] = lr[2 * i] = lr[2 * i + 1] = (float)(amp * std::sin(phase));
            phase += 2.0 * kPi * 997.0 / kSR;
        }
        const float *planar[] = {l.data(), r.data()};
        ring.write(planar, 2, 480);
        direct.process(lr.data(), 480, kSR, 2);
    }
    direct.advance(5.0);
    uint64_t lost = 0;
    reader.readAll(piece.data(), 65536, [&](size_t frames, uint64_t skipped) {
        lost += skipped;
        late.process(piece.data(), frames, kSR, 2);
    });
    late.advance(0.25);
    EXPECT_EQ(lost, 0, "nothing lost");
    EXPECT_FLOAT_EQ(late.snapshot().measuredSeconds, 5.0, "measured time");
    EXPECT_FLOAT_EQ(late.snapshot().integrated, direct.snapshot().integrated, "integrated");
    EXPECT_FLOAT_EQ(late.snapshot().range, direct.snapshot().range, "range");
    EXPECT_FLOAT_EQ(late.snapshot().truePeakMaxDb, direct.snapshot().truePeakMaxDb, "true peak max");
}

// A broken plugin upstream. It used to fill the loudness histogram's top bin
// and the true peak maximum until the measurement was reset.
TEST_CASE("Meter engine: a huge sample is silence, not a level") {
    g_context = "huge sample";
    for (float bad : {1e20f, -1e20f, 5000.0f}) {
        MeterEngine e, clean;
        std::vector<float> lr(9600);
        for (int block = 0; block < 100; ++block) {
            for (size_t i = 0; i < 4800; ++i) {
                lr[2 * i] = lr[2 * i + 1] = (float)(0.1 * std::sin(2.0 * kPi * 997.0 * (double)(block * 4800 + i) / kSR));
            }
            if (block == 5) lr[100] = 0.0f;
            clean.process(lr.data(), 4800, kSR, 2);
            clean.advance(0.1);
            if (block == 5) lr[100] = bad;
            e.process(lr.data(), 4800, kSR, 2);
            e.advance(0.1);
        }
        EXPECT_FLOAT_EQ(e.snapshot().integrated, clean.snapshot().integrated, "integrated");
        EXPECT_FLOAT_EQ(e.snapshot().truePeakMaxDb, clean.snapshot().truePeakMaxDb, "true peak max");
        EXPECT_FLOAT_EQ(e.snapshot().ch[0].rmsDb, clean.snapshot().ch[0].rmsDb, "RMS");
        EXPECT_FLOAT_EQ(e.snapshot().ch[0].maxDb, clean.snapshot().ch[0].maxDb, "peak max");
    }
}
