//
//  CompassEngine.cpp
//  kathos-core
//

#include "kathos/compass/CompassEngine.h"

#include "kathos/pitch/Notes.h"

#include <algorithm>
#include <cmath>

namespace kathos::compass {

namespace {
    // A peak must be the highest bin this far either side: Hann's first
    // sidelobes, 2.5 bins out at -31 dB, are not peaks of their own.
    constexpr size_t kPeakReach = 3;
    // The spectrum round a peak, for its prominence: the median of the bins
    // this many either side, leaving out its own main lobe.
    constexpr size_t kFloorNear = 4;
    constexpr size_t kFloorFar = 24;
    // A peak in the next frame this close is the same one: within 40 cents
    // (vibrato moves less than that in a frame; an 808's glide more), but
    // never closer than the bins can tell nor farther than 1.5 bins.
    constexpr double kTrackCents = 40.0;
    constexpr double kTrackMinBins = 0.3;
    constexpr double kTrackMaxBins = 1.5;
    // Cents move towards each frame's value by this share (levels have the
    // release instead).
    constexpr float kCentsFollow = 0.35f;

    // The analysis runs at the lowest halving of the sample rate that is not
    // under this: with nothing to hear above maxHz, a higher rate would only
    // need longer FFTs for the same window, past the largest there is.
    constexpr double kMinAnalysisRate = 44100.0;

    double dbToPower(double db) { return std::pow(10.0, db / 10.0); }

    size_t fftSizeFor(double sampleRate, double seconds) {
        size_t n = spectrum::kMinFftSize;
        while (n < sampleRate * seconds && n < spectrum::kMaxFftSize) n *= 2;
        return n;
    }
}

void CompassEngine::configure(const EngineSettings& settings, double sampleRate) {
    _settings = settings;
    _sampleRate = sampleRate;
    if (sampleRate > 0.0) {
        size_t factor = 1;
        while (sampleRate / static_cast<double>(2 * factor) >= kMinAnalysisRate) factor *= 2;
        _analysisRate = sampleRate / static_cast<double>(factor);
        _decimated = factor > 1;
        if (_decimated) _decimator.configure(factor);
        spectrum::Stft::Config c;
        c.fftSize = fftSizeFor(_analysisRate, settings.windowSeconds);
        c.window = spectrum::WindowHann;
        c.hop = std::max<size_t>(1, static_cast<size_t>(std::lround(_analysisRate * kHopSeconds)));
        c.input = spectrum::InputMid;
        _stft.configure(c);
    }
    _peaks.reserve(kMaxPeaks * 2);
    reset();
}

void CompassEngine::update(const EngineSettings& settings) {
    if (settings.windowSeconds != _settings.windowSeconds) {
        configure(settings, _sampleRate);
        return;
    }
    _settings = settings;
}

void CompassEngine::reset() {
    _decimator.reset();
    _stft.reset();
    _previous.clear();
    _chroma = Chroma{};
    _chords.reset();
    _bass = -1;
}

void CompassEngine::process(const float* lr, size_t frames) {
    if (_sampleRate <= 0.0 || _stft.binCount() == 0) return;
    const auto analyse = [this](const float* in, size_t n) {
        _stft.feed(in, n, [this](const float* mid, const float*) { frame(mid); });
    };
    if (_decimated) {
        _decimator.feed(lr, frames, analyse);
    } else {
        analyse(lr, frames);
    }
}

void CompassEngine::idle(double seconds) {
    if (!(seconds > 0.0)) return;
    fall(seconds);
    recognise();
}

bool CompassEngine::settled() const {
    return _chroma.top < dbToPower(_settings.gateDb);
}

void CompassEngine::fall(double seconds) {
    const float k = static_cast<float>(std::exp(-seconds / std::max(1e-3, _settings.releaseSeconds)));
    _chroma.top = 0.0f;
    for (float& p : _chroma.power) {
        p *= k;
        _chroma.top = std::max(_chroma.top, p);
    }
}

void CompassEngine::frame(const float* power) {
    const size_t bins = _stft.binCount();
    const double binHz = _analysisRate / static_cast<double>(_stft.config().fftSize);
    findPeaks(power, bins, binHz, _settings, _peaks);
    trackPeaks(_peaks, _previous, binHz);
    assignNotes(_peaks, _settings.referenceHz);
    _previous = _peaks;
    if (_settings.stableFrames > 1) {
        const int need = _settings.stableFrames;
        std::erase_if(_peaks, [need](const Peak& p) { return p.age < need; });
    }
    assignRoots(_peaks, _settings.foldHarmonics);
    const Chroma now = notesOf(_peaks, _settings.referenceHz);
    _bass = bassOf(_peaks);

    fall(kHopSeconds);
    _chroma.top = 0.0f;
    for (int n = 0; n < kNotes; ++n) {
        const float was = _chroma.power[n];
        if (now.power[n] > 0.0f) {
            // A note coming up from nothing takes its cents at once.
            _chroma.cents[n] = was <= now.power[n] * 0.01f
                                   ? now.cents[n]
                                   : _chroma.cents[n] + (now.cents[n] - _chroma.cents[n]) * kCentsFollow;
        }
        _chroma.power[n] = std::max(was, now.power[n]);
        _chroma.top = std::max(_chroma.top, _chroma.power[n]);
    }
    recognise();
}

std::array<double, kNotes> CompassEngine::chordLevels() const {
    std::array<double, kNotes> levels{};
    if (settled()) return levels;
    const double topDb = 10.0 * std::log10(_chroma.top);
    const double floor = std::max(topDb - kChordRangeDb, _settings.gateDb);
    if (!(topDb > floor)) return levels;
    for (int n = 0; n < kNotes; ++n) {
        if (!(_chroma.power[n] > 0.0f)) continue;
        const double db = 10.0 * std::log10(_chroma.power[n]);
        levels[n] = std::clamp((db - floor) / (topDb - floor), 0.0, 1.0);
    }
    return levels;
}

int CompassEngine::bassOf(const std::vector<Peak>& peaks) const {
    double loudest = 0.0;
    for (const Peak& p : peaks) loudest = std::max(loudest, p.own());
    if (!(loudest > 0.0)) return -1;
    const double floor = loudest * dbToPower(-kBassRangeDb);
    for (const Peak& p : peaks) {   // lowest first
        if (p.own() >= floor) {
            return pitch::pitchClass(p.note != Peak::kNoNote ? p.note
                                                             : pitch::nearestNote(p.hz, _settings.referenceHz).note);
        }
    }
    return -1;
}

void CompassEngine::recognise() {
    _chords.update(recogniseChord(chordLevels(), _bass));
}

void CompassEngine::findPeaks(const float* power, size_t bins, double binHz, const EngineSettings& settings,
                              std::vector<Peak>& out) {
    out.clear();
    if (bins < 2 * kPeakReach + 2 || !(binHz > 0.0)) return;
    const size_t first = std::max(kPeakReach, static_cast<size_t>(std::ceil(settings.minHz / binHz)));
    const size_t last = std::min(bins - kPeakReach - 1, static_cast<size_t>(std::floor(settings.maxHz / binHz)));
    if (first >= last) return;

    float loudest = 0.0f;
    for (size_t k = first; k <= last; ++k) loudest = std::max(loudest, power[k]);
    const double floor = std::max(dbToPower(settings.gateDb), loudest * dbToPower(settings.floorDb));
    if (loudest < floor) return;

    for (size_t k = first; k <= last; ++k) {
        const float p = power[k];
        if (p < floor) continue;
        bool top = true;
        for (size_t d = 1; d <= kPeakReach && top; ++d) {
            // Ties go to the lower bin.
            if (power[k - d] >= p || power[k + d] > p) top = false;
        }
        if (!top) continue;
        if (settings.prominenceDb > 0.0) {
            float around[2 * (kFloorFar - kFloorNear + 1)];
            size_t n = 0;
            for (size_t d = kFloorNear; d <= kFloorFar; ++d) {
                if (k >= d) around[n++] = power[k - d];
                if (k + d < bins) around[n++] = power[k + d];
            }
            std::nth_element(around, around + n / 2, around + n);
            if (p < around[n / 2] * dbToPower(settings.prominenceDb)) continue;
        }
        // Between bins: the top of the parabola through the peak and its
        // neighbours in dB, which for a Hann window lands within a few
        // hundredths of a bin.
        const double a = 10.0 * std::log10(std::max(power[k - 1], 1e-30f));
        const double b = 10.0 * std::log10(std::max(p, 1e-30f));
        const double c = 10.0 * std::log10(std::max(power[k + 1], 1e-30f));
        const double denom = a - 2.0 * b + c;
        if (settings.sharpnessDb > 0.0 && -0.5 * denom < settings.sharpnessDb) continue;
        const double shift = denom < 0.0 ? std::clamp(0.5 * (a - c) / denom, -0.5, 0.5) : 0.0;
        Peak peak;
        peak.hz = (static_cast<double>(k) + shift) * binHz;
        peak.power = std::pow(10.0, (b - 0.25 * (a - c) * shift) / 10.0);
        out.push_back(peak);
    }

    // Too many: keep the loudest, still lowest first.
    if (out.size() > kMaxPeaks) {
        std::nth_element(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(kMaxPeaks), out.end(),
                         [](const Peak& x, const Peak& y) { return x.power > y.power; });
        out.resize(kMaxPeaks);
        std::sort(out.begin(), out.end(), [](const Peak& x, const Peak& y) { return x.hz < y.hz; });
    }
}

void CompassEngine::trackPeaks(std::vector<Peak>& peaks, const std::vector<Peak>& previous, double binHz) {
    // Both lowest first: one pass.
    const double cents = std::exp2(kTrackCents / 1200.0) - 1.0;
    size_t i = 0;
    for (Peak& p : peaks) {
        p.age = 1;
        p.previousNote = Peak::kNoNote;
        const double reach = std::clamp(p.hz * cents, kTrackMinBins * binHz, kTrackMaxBins * binHz);
        while (i < previous.size() && previous[i].hz < p.hz - kTrackMaxBins * binHz) ++i;
        for (size_t j = i; j < previous.size() && previous[j].hz <= p.hz + reach; ++j) {
            if (std::fabs(previous[j].hz - p.hz) <= reach) {
                p.age = previous[j].age + 1;
                p.previousNote = previous[j].note;
                break;
            }
        }
    }
}

void CompassEngine::assignNotes(std::vector<Peak>& peaks, double referenceHz) {
    for (Peak& p : peaks) {
        const double n = pitch::noteFromHz(p.hz, referenceHz);
        const bool keep = p.previousNote != Peak::kNoNote && std::fabs(n - p.previousNote) <= 0.5 + kNoteHysteresis;
        p.note = keep ? p.previousNote : static_cast<int>(std::lround(n));
    }
}

void CompassEngine::assignRoots(std::vector<Peak>& peaks, bool foldHarmonics) {
    for (size_t j = 0; j < peaks.size(); ++j) {
        Peak& p = peaks[j];
        p.root = static_cast<int>(j);
        p.folded = 0.0;
        if (!foldHarmonics) continue;
        // Of the lower peaks it is a harmonic of, the one whose harmonic
        // would be strongest: a stray low peak that could take next to
        // nothing must not keep the partial from its real fundamental.
        double best = 0.0;
        for (size_t i = 0; i < j; ++i) {
            const double fundamental = peaks[i].own();
            if (!(fundamental > 0.0)) continue;
            const double ratio = p.hz / peaks[i].hz;
            const double k = std::round(ratio);
            if (k < 2.0 || k > kMaxHarmonic) continue;
            if (std::fabs(1200.0 * std::log2(ratio / k)) > kHarmonicTolerance) continue;
            const double expected = fundamental * kHarmonicMargin / (k * k);
            if (expected <= best) continue;
            best = expected;
            p.root = static_cast<int>(i);
            p.folded = std::min(p.power, expected);
        }
    }
}

Chroma CompassEngine::notesOf(const std::vector<Peak>& peaks, double referenceHz) {
    // A peak's note and cents from it: its assigned note when it has one.
    const auto noteOf = [referenceHz](const Peak& p) {
        const double n = pitch::noteFromHz(p.hz, referenceHz);
        const int note = p.note != Peak::kNoNote ? p.note : static_cast<int>(std::lround(n));
        return std::pair<int, double>(note, (n - note) * 100.0);
    };
    Chroma c;
    std::array<double, kNotes> power{}, centsSum{}, weight{};
    for (const Peak& p : peaks) {
        // What it keeps: its own note.
        const double own = p.root >= 0 ? p.own() : p.power;
        if (own > 0.0) {
            const auto [note, cents] = noteOf(p);
            const int pc = pitch::pitchClass(note);
            power[pc] += own;
            centsSum[pc] += cents * own;
            weight[pc] += own;
        }
        // What it gives its fundamental.
        if (p.folded > 0.0 && p.root >= 0 && static_cast<size_t>(p.root) < peaks.size()) {
            power[pitch::pitchClass(noteOf(peaks[static_cast<size_t>(p.root)]).first)] += p.folded;
        }
    }
    for (int n = 0; n < kNotes; ++n) {
        c.power[n] = static_cast<float>(power[n]);
        c.cents[n] = weight[n] > 0.0 ? static_cast<float>(centsSum[n] / weight[n]) : 0.0f;
        c.top = std::max(c.top, c.power[n]);
    }
    return c;
}

} // namespace kathos::compass
