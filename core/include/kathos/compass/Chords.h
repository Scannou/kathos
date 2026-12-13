//
//  Chords.h
//  kathos-core
//
//  The chord the twelve note levels spell. Each chord type is a set of
//  intervals above its root; every type at every root is compared with the
//  levels (cosine similarity between the levels and the chord's notes), and
//  the closest wins when it is close enough. Notes outside a chord count
//  against it: a faint seventh leaves a triad a triad, a strong one makes
//  it a seventh chord, and a single note is no chord at all.
//
//  The bass (the lowest strong note) names the inversion: C/E. Among
//  near-equal matches the one rooted on the bass wins, then the simpler
//  chord (types are listed simplest first).
//
//  ChordTracker holds the shown chord until another has won several frames
//  in a row, so the name does not flicker between frames.
//
//  Pure C++, no SDK.
//

#pragma once

#include <array>
#include <cstddef>
#include <string>

namespace kathos::compass {

struct ChordType {
    const char* suffix;    // after the root's name, UTF-8: "m7♭5"
    int intervals[5];      // semitones above the root, `count` of them
    int count;
};

// Simplest first: a tie goes to the earlier one.
inline constexpr ChordType kChordTypes[] = {
    {"", {0, 4, 7}, 3},
    {"m", {0, 3, 7}, 3},
    {"5", {0, 7}, 2},
    {"sus4", {0, 5, 7}, 3},
    {"sus2", {0, 2, 7}, 3},
    {"dim", {0, 3, 6}, 3},
    {"+", {0, 4, 8}, 3},
    {"7", {0, 4, 7, 10}, 4},
    {"maj7", {0, 4, 7, 11}, 4},
    {"m7", {0, 3, 7, 10}, 4},
    {"6", {0, 4, 7, 9}, 4},
    {"m6", {0, 3, 7, 9}, 4},
    {"m7♭5", {0, 3, 6, 10}, 4},
    {"dim7", {0, 3, 6, 9}, 4},
    {"add9", {0, 2, 4, 7}, 4},
};
inline constexpr int kChordTypeCount = static_cast<int>(std::size(kChordTypes));

struct Chord {
    int root = -1;   // pitch class; -1: no chord
    int type = 0;    // index into kChordTypes
    int bass = -1;   // pitch class of a bass that is a chord note other than the root; else -1
    double score = 0.0;

    bool valid() const { return root >= 0; }
    bool operator==(const Chord& o) const { return root == o.root && type == o.type && bass == o.bass; }
    bool operator!=(const Chord& o) const { return !(*this == o); }
};

// A match below this is no chord.
inline constexpr double kMinChordScore = 0.86;
// Matches within this of the best count as equal (bass first, then the simpler).
inline constexpr double kChordTie = 0.015;

// The chord of `levels` (each note's weight, 0 .. 1, as the spokes show
// them) with `bass` the lowest strong note's pitch class (-1: unknown).
Chord recogniseChord(const std::array<double, 12>& levels, int bass);

// The pitch classes of a chord, root first.
int chordNotes(const Chord& chord, int out[5]);

// "Am7", "C/E": the root's and the bass's names given by `name` (pitch
// class to UTF-8 text, which picks sharps or flats).
template <class Name>
std::string chordName(const Chord& chord, Name&& name) {
    if (!chord.valid()) return {};
    std::string s = name(chord.root);
    s += kChordTypes[chord.type].suffix;
    if (chord.bass >= 0) s += "/" + std::string(name(chord.bass));
    return s;
}

class ChordTracker {
public:
    // Frames in a row a new chord needs to be shown, and a gap (no chord)
    // to clear it.
    static constexpr int kConfirmFrames = 4;
    static constexpr int kClearFrames = 10;

    void reset();
    // One frame's chord. Returns true when the shown chord changed.
    bool update(const Chord& candidate);
    const Chord& shown() const { return _shown; }

private:
    Chord _shown;
    Chord _pending;
    int _pendingFrames = 0;
};

} // namespace kathos::compass
