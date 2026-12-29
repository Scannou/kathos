//
//  WaveformStrip.h
//  kathos-render
//
//  The columns of Kathos Waveform's scrolling picture, and their division into
//  narrow tiles for the system to move: only the newest tile changes, so each
//  frame uploads one small image and shifts the rest. The columns are kept, so
//  that a new height, scale or colour redraws all of them. Plain C++.
//

#pragma once

#include <kathos/waveform/WaveformEngine.h>

#include <cstddef>
#include <cstdint>
#include <deque>

namespace kathos::waveform {

class WaveformStrip {
public:
    // Narrow, because the whole newest tile is uploaded again on every frame.
    static constexpr int kTileColumns = 32;

    struct Tile {
        int64_t start = 0;     // index of the first column
        int count = 0;         // columns written
        int taken = 0;         // of them in its image, as last drawn; 0: draw it all
    };

    // Returns whether it began a new tile, the last of tiles().
    bool append(const Column& column);
    // Drop the tiles that have left a plot of `columns`. Returns how many, from
    // the front.
    size_t dropPassed(int64_t columns);
    void clear();
    // Every tile's image is out of date.
    void redraw();
    // The tile's image has been taken.
    void taken(size_t index) { _tiles[index].taken = _tiles[index].count; }

    // Oldest first; the last one is being filled.
    const std::deque<Tile>& tiles() const { return _tiles; }
    // The column by its index, or null when it is not kept.
    const Column* column(int64_t index) const;
    // The one after the newest.
    int64_t end() const { return _first + static_cast<int64_t>(_columns.size()); }

    // Where the tile starts in a plot of `columns` whose right edge the newest
    // column has left by `phase` (0..1): columns from the left edge.
    double from(const Tile& tile, int64_t columns, double phase) const {
        return static_cast<double>(columns - (end() - tile.start)) - phase;
    }

private:
    std::deque<Tile> _tiles;
    std::deque<Column> _columns;
    int64_t _first = 0;   // index of the oldest one kept
};

} // namespace kathos::waveform
