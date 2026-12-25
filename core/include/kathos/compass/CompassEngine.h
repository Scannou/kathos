//
//  CompassEngine.h
//  kathos-core
//
//  Kathos Compass's analysis: how loud each of the twelve notes is,
//  whatever its octave, and how far from the tempered note it sits. Every
//  20 ms a long windowed FFT (Stft) is searched for peaks; each peak's
//  frequency is refined between bins and counted towards its note (its
//  pitch class). From 88.2 kHz up the audio is first brought down to 44.1
//  to 88.2 kHz (Decimator), so the window is as long at any rate.
//
//  With harmonics folded, a peak at a whole multiple k (2 to 8) of a lower
//  one counts towards that lower one's note (of several such, the one whose
//  k-th harmonic would be strongest): a C's third harmonic is a G,
//  and without this every C would light up G as well (and its fifth
//  harmonic E). Only as much folds as a harmonic would have, the
//  fundamental's power over k squared with 3 dB to spare; the rest stays a
//  note of its own. So a single note's overtones vanish into it, while a G
//  played over a C bass, landing on the bass's third harmonic, keeps nearly
//  all of its level (and can take its own harmonics). The cents of a note
//  are the power-weighted mean of what its peaks keep as fundamentals
//  (strings' upper partials run sharp).
//
//  Levels rise at once and fall with the release time, as a meter does.
//  The chord is recognised from the levels as the wheel shows them (within
//  kChordRangeDb of the loudest), with the bass being the lowest peak that
//  keeps some power as a fundamental.
//
//  Pure C++; one thread at a time. configure() allocates.
//

#pragma once

#include "kathos/compass/Chords.h"
#include "kathos/spectrum/Decimator.h"
#include "kathos/spectrum/Stft.h"

#include <array>
#include <cstddef>
#include <vector>

namespace kathos::compass {

constexpr int kNotes = 12;   // pitch classes, 0 = C

struct EngineSettings {
    double referenceHz = 440.0;      // A4
    double windowSeconds = 0.25;     // FFT length: the next power of two above this much audio
    // Peaks looked for. Down to A0, for sub basses: an 808 at F1 (44 Hz) is
    // nearly a pure sine, so without its fundamental the note is not seen.
    // Below about 60 Hz semitones are under two bins apart at the default
    // resolution: a lone bass note reads right, two close ones blur.
    double minHz = 25.0;
    double maxHz = 5000.0;           // 10 kHz at most, where the Decimator's flat range ends
    double gateDb = -42.0;           // quieter peaks are ignored (dBFS, sine peak)
    double floorDb = -50.0;          // and peaks this far below the frame's loudest
    // Focus, for busy mixes. A peak counts only when it stands this far
    // above the spectrum round it (noise and drum hits make low, ragged
    // peaks) ...
    double prominenceDb = 0.0;
    // ... and has held its frequency this many frames in a row (a kick's or
    // an 808's pitch sweep, or a slide, crosses notes without settling on
    // any). 1: every peak counts.
    int stableFrames = 1;
    // ... and is as sharp as a held tone makes it: its top bin this many dB
    // above the average of its neighbours (a steady sine: 6 to 7; a sweep
    // smeared over several bins: much less). 0: any shape.
    double sharpnessDb = 0.0;
    bool foldHarmonics = true;
    double releaseSeconds = 0.3;     // time constant of the fall
};

// One spectral peak and the note it counts towards.
struct Peak {
    double hz = 0.0;
    double power = 0.0;    // amplitude squared
    int root = -1;         // the peak it is a harmonic of, which gets `folded`; itself if none
    double folded = 0.0;   // power given to the root; the rest is this peak's own note
    int age = 1;           // frames in a row a peak has been at this frequency
    // The note it counts as (MIDI), kNoNote until assigned. A held peak
    // keeps its note until it is well past the half-way point to the next
    // (Tuner's rule), so a note tuned near a quarter-tone does not flicker
    // between two names.
    static constexpr int kNoNote = -1000;
    int note = kNoNote;
    int previousNote = kNoNote;   // the note of the same peak last frame

    double own() const { return power - folded; }
};

// The twelve notes as measured. Power is amplitude squared, summed over
// the note's peaks (and, folded, their harmonics).
struct Chroma {
    std::array<float, kNotes> power{};
    std::array<float, kNotes> cents{};   // about -50 .. +50; up to +-70 for a held note past the half-way point
    float top = 0.0f;                    // the loudest note's power
};

class CompassEngine {
public:
    // Harmonics 2 .. kMaxHarmonic of a fundamental are folded into it.
    static constexpr int kMaxHarmonic = 8;
    // How far a partial may be from a whole multiple, cents.
    static constexpr double kHarmonicTolerance = 30.0;
    // A k-th harmonic is expected at the fundamental's power over k^2 times
    // this (3 dB): up to that much of a partial folds.
    static constexpr double kHarmonicMargin = 2.0;
    static constexpr double kHopSeconds = 0.02;
    static constexpr size_t kMaxPeaks = 96;
    // Notes this far below the loudest are left out of the chord.
    static constexpr double kChordRangeDb = 30.0;
    // The bass: the lowest fundamental within this of the loudest one.
    static constexpr double kBassRangeDb = 15.0;

    // Allocates; forgets everything. Unconfigured (or sampleRate 0) nothing
    // is measured.
    void configure(const EngineSettings& settings, double sampleRate);
    // Settings that keep the FFT are applied without forgetting anything.
    void update(const EngineSettings& settings);
    const EngineSettings& settings() const { return _settings; }
    double sampleRate() const { return _sampleRate; }
    size_t fftSize() const { return _stft.config().fftSize; }

    void reset();

    // Interleaved stereo frames; the analysis is of (L+R)/2.
    void process(const float* lr, size_t frames);
    // Time passes without audio: the levels fall.
    void idle(double seconds);

    const Chroma& chroma() const { return _chroma; }
    // The chord shown: held until another wins a few frames in a row.
    const Chord& chord() const { return _chords.shown(); }
    // Pitch class of the bass in the last frame, -1 if none.
    int bass() const { return _bass; }
    // Every note has fallen below the gate.
    bool settled() const;

    // --- The steps, exposed for tests ---

    // Peaks of a power spectrum (`bins` values, bin k at k * binHz), lowest
    // first, frequencies refined between bins.
    static void findPeaks(const float* power, size_t bins, double binHz, const EngineSettings& settings,
                          std::vector<Peak>& out);
    // Ages: each peak that has one in `previous` at the same pitch (within
    // 40 cents, 0.3 to 1.5 bins) takes its age plus one, and its note as
    // previousNote.
    static void trackPeaks(std::vector<Peak>& peaks, const std::vector<Peak>& previous, double binHz);
    // How far past the half-way point a held peak may go before it counts as
    // the next note (semitones), as in Kathos Tuner.
    static constexpr double kNoteHysteresis = 0.2;
    // Each peak's note: its previous one while within the hysteresis, else
    // the nearest.
    static void assignNotes(std::vector<Peak>& peaks, double referenceHz);
    // Fold harmonics into their fundamentals (when asked): sets root and
    // folded.
    static void assignRoots(std::vector<Peak>& peaks, bool foldHarmonics);
    // The notes of one frame's peaks.
    static Chroma notesOf(const std::vector<Peak>& peaks, double referenceHz);

private:
    void frame(const float* power);
    void fall(double seconds);
    void recognise();
    // The levels as the chord sees them, 0 .. 1.
    std::array<double, kNotes> chordLevels() const;
    // The pitch class of the lowest strong fundamental among `peaks`.
    int bassOf(const std::vector<Peak>& peaks) const;

    EngineSettings _settings;
    double _sampleRate = 0.0;
    double _analysisRate = 0.0;   // what _stft is fed at
    bool _decimated = false;      // _decimator in use
    spectrum::Decimator _decimator;
    spectrum::Stft _stft;
    std::vector<Peak> _peaks;
    std::vector<Peak> _previous;   // the last frame's peaks, all of them, for their ages
    Chroma _chroma;
    ChordTracker _chords;
    int _bass = -1;
};

} // namespace kathos::compass
