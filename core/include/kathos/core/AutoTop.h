//
//  AutoTop.h
//  kathos-core
//
//  The top of a dB display that follows the material, so quiet and loud
//  material both fill it: Kathos Vectorscope's auto gain (StereoAnalysis.h) for a
//  display with a dB scale, where the scale moves instead of the signal.
//
//  The top moves in steps (5 dB) and stands still between them, so the
//  scale can be read:
//  - up at once when a level comes within half the headroom of the top, to
//    the step that puts it at least the headroom below;
//  - down only after every level for `holdSeconds` would have fitted a step
//    lower, to the step the loudest of them needs. Beats, short gaps and
//    quiet bars do not move it.
//  The shown top glides to each new step, never below a level being shown.
//  Silence changes nothing, so the top does not creep down between tracks
//  and blow out the first notes of the next one.
//

#pragma once

namespace kathos {

class AutoTop {
public:
    struct Settings {
        float  headroomDb = 6.0f;      // the loudest level at least this far below the top
        float  stepDb = 5.0f;          // the top is a multiple of this (0: any value)
        float  minTopDb = -60.0f;
        float  maxTopDb = 0.0f;
        float  silenceDb = -100.0f;    // levels at or below this change nothing
        double holdSeconds = 5.0;      // quiet this long before the top comes down
        double glideSeconds = 0.1;     // time constant of the shown top's move to a step

        // For a display `rangeDb` tall, as Kathos Analyzer and Kathos Spectrogram
        // have: the loudest level 90% of the way up or lower, like the
        // scope's trace, and the top between -60 and 0 dBFS.
        static Settings forDisplay(float rangeDb) {
            Settings s;
            s.headroomDb = 0.1f * rangeDb;
            return s;
        }
    };

    void configure(const Settings& settings);
    // Start over from `topDb` (the display's own top), with no history.
    void reset(float topDb);

    // `loudestDb` is the loudest level shown since the last call (-inf or
    // anything at or below the silence level for none), `seconds` the time
    // it covers. Returns the new top.
    float process(float loudestDb, double seconds);
    float topDb() const { return _top; }
    // The step the top is on or gliding to.
    float targetDb() const { return _target; }

private:
    float stepFor(float levelDb) const;
    void startQuiet();

    Settings _settings;
    float _top = 0.0f;
    float _target = 0.0f;
    double _quietFor = 0.0;      // seconds every level would have fitted a step lower
    float _quietMax = -1e9f;     // the loudest of them
};

} // namespace kathos
