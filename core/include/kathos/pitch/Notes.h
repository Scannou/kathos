//
//  Notes.h
//  kathos-core
//
//  Equal-tempered notes: frequency to note number and cents and back, and
//  note names. MIDI numbering (A4 = 69, middle C = C4 = 60); the reference
//  is the frequency of A4. Pure C++, no SDK.
//

#pragma once

#include <cmath>
#include <string>

namespace kathos::pitch {

constexpr double kDefaultReferenceHz = 440.0;

// Fractional note number of `hz`: 69.0 at the reference, +1 per semitone.
inline double noteFromHz(double hz, double referenceHz = kDefaultReferenceHz) {
    return 69.0 + 12.0 * std::log2(hz / referenceHz);
}

inline double hzFromNote(double note, double referenceHz = kDefaultReferenceHz) {
    return referenceHz * std::exp2((note - 69.0) / 12.0);
}

// The nearest note and how far `hz` is from it.
struct NearestNote {
    int note = 0;        // MIDI number
    double cents = 0.0;  // -50 .. +50
};

inline NearestNote nearestNote(double hz, double referenceHz = kDefaultReferenceHz) {
    const double n = noteFromHz(hz, referenceHz);
    const double rounded = std::round(n);
    return {static_cast<int>(rounded), (n - rounded) * 100.0};
}

// 0 = C .. 11 = B, for negative note numbers too.
inline int pitchClass(int note) { return ((note % 12) + 12) % 12; }
// Scientific pitch notation: C4 is note 60, and the octave begins at C.
inline int octaveOf(int note) { return (note - pitchClass(note)) / 12 - 1; }

// How the black keys are named.
enum class Accidentals : int {
    Sharps = 0,   // C#
    Flats = 1,    // Db
};

// A note's name in parts, for drawing the accidental apart from the letter.
struct NoteName {
    char letter = 'C';
    int accidental = 0;   // -1 flat, 0 natural, +1 sharp
    int octave = 4;
};

inline NoteName noteName(int note, Accidentals accidentals = Accidentals::Sharps) {
    static constexpr char kSharpLetters[12] = {'C', 'C', 'D', 'D', 'E', 'F', 'F', 'G', 'G', 'A', 'A', 'B'};
    static constexpr char kFlatLetters[12] = {'C', 'D', 'D', 'E', 'E', 'F', 'G', 'G', 'A', 'A', 'B', 'B'};
    static constexpr bool kBlack[12] = {false, true, false, true, false, false, true, false, true, false, true, false};
    const int pc = pitchClass(note);
    NoteName n;
    n.octave = octaveOf(note);
    if (!kBlack[pc]) {
        n.letter = kSharpLetters[pc];
    } else if (accidentals == Accidentals::Flats) {
        n.letter = kFlatLetters[pc];
        n.accidental = -1;
    } else {
        n.letter = kSharpLetters[pc];
        n.accidental = 1;
    }
    return n;
}

// "C♯4" / "D♭4", UTF-8; without the octave, "C♯".
inline std::string noteSymbolText(int note, Accidentals accidentals = Accidentals::Sharps, bool octave = true) {
    const NoteName n = noteName(note, accidentals);
    std::string s(1, n.letter);
    if (n.accidental > 0) s += "♯";
    if (n.accidental < 0) s += "♭";
    if (octave) s += std::to_string(n.octave);
    return s;
}

// "C#4" / "Db4" in plain ASCII; without the octave, "C#".
inline std::string noteNameText(int note, Accidentals accidentals = Accidentals::Sharps, bool octave = true) {
    const NoteName n = noteName(note, accidentals);
    std::string s(1, n.letter);
    if (n.accidental > 0) s += '#';
    if (n.accidental < 0) s += 'b';
    if (octave) s += std::to_string(n.octave);
    return s;
}

} // namespace kathos::pitch
