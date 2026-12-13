//
//  Chords.cpp
//  kathos-core
//

#include "kathos/compass/Chords.h"

#include <cmath>

namespace kathos::compass {

Chord recogniseChord(const std::array<double, 12>& levels, int bass) {
    double norm = 0.0;
    for (double v : levels) norm += v * v;
    Chord none;
    if (!(norm > 0.0)) return none;
    norm = std::sqrt(norm);

    // Every type at every root, scored by cosine similarity.
    Chord best;
    double scores[kChordTypeCount][12];
    for (int t = 0; t < kChordTypeCount; ++t) {
        const ChordType& type = kChordTypes[t];
        for (int root = 0; root < 12; ++root) {
            double dot = 0.0;
            for (int i = 0; i < type.count; ++i) dot += levels[(root + type.intervals[i]) % 12];
            const double score = dot / (norm * std::sqrt(static_cast<double>(type.count)));
            scores[t][root] = score;
            if (score > best.score) {
                best.root = root;
                best.type = t;
                best.score = score;
            }
        }
    }
    if (best.score < kMinChordScore) return none;

    // Near-equal matches: the one on the bass, then the simplest (earliest
    // type), then the best.
    if (bass >= 0) {
        for (int t = 0; t < kChordTypeCount; ++t) {
            if (scores[t][bass] >= best.score - kChordTie) {
                best = Chord{bass, t, -1, scores[t][bass]};
                break;
            }
        }
    }
    if (best.root != bass) {
        for (int t = 0; t < best.type; ++t) {
            for (int root = 0; root < 12; ++root) {
                if (scores[t][root] >= best.score - kChordTie) {
                    best = Chord{root, t, -1, scores[t][root]};
                    t = kChordTypeCount;   // done
                    break;
                }
            }
        }
    }

    // An inversion: the bass is a chord note other than the root.
    if (bass >= 0 && bass != best.root) {
        int notes[5];
        const int n = chordNotes(best, notes);
        for (int i = 1; i < n; ++i) {
            if (notes[i] == bass) best.bass = bass;
        }
    }
    return best;
}

int chordNotes(const Chord& chord, int out[5]) {
    if (!chord.valid()) return 0;
    const ChordType& type = kChordTypes[chord.type];
    for (int i = 0; i < type.count; ++i) out[i] = (chord.root + type.intervals[i]) % 12;
    return type.count;
}

void ChordTracker::reset() {
    _shown = Chord{};
    _pending = Chord{};
    _pendingFrames = 0;
}

bool ChordTracker::update(const Chord& candidate) {
    if (candidate == _shown) {
        _pendingFrames = 0;
        return false;
    }
    if (candidate == _pending) {
        ++_pendingFrames;
    } else {
        _pending = candidate;
        _pendingFrames = 1;
    }
    const int needed = candidate.valid() ? kConfirmFrames : kClearFrames;
    if (_pendingFrames < needed) return false;
    _shown = candidate;
    _pendingFrames = 0;
    return true;
}

} // namespace kathos::compass
