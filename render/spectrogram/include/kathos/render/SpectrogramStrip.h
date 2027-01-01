//
//  SpectrogramStrip.h
//  kathos-render
//
//  The scrolling picture of Kathos Spectrogram as a strip of narrow tiles, for
//  the system to move: only the newest tile changes, so each frame uploads
//  one small image and shifts the rest. Plain C++.
//
//  "Columns" are lines across the frequency axis, one per time step; "rows"
//  are pixels along the frequency axis (the first = highest frequency).
//

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

namespace kathos::spectrogram {

class SpectrogramStrip {
public:
    // Narrow, because the whole newest tile is uploaded again on every frame.
    static constexpr int kTileColumns = 32;

    struct Tile {
        int64_t start = 0;   // index of the first column
        int count = 0;       // columns written
        int rows = 0;
        bool changed = false;   // since its image was last taken
        // kTileColumns x rows, a column after the other; freed once it is full
        // and its image taken.
        std::vector<uint32_t> pixels;
    };

    // How a tile lies along the time axis, in columns from the axis's start
    // (left or bottom).
    struct Place {
        double from = 0, length = 0;
    };

    // Add a column of `rows` levels (0..1), coloured from `lut` (kLutSize
    // entries), `share` (0..1) of it covered by `ink`. Returns whether it began a
    // new tile, the last of tiles().
    bool append(const float* levels, int rows, const uint32_t* lut, uint32_t ink = 0, double share = 0.0);
    // Drop the tiles that have left a plot of `columns` along the time axis.
    // Returns how many, from the front.
    size_t dropPassed(int64_t columns);
    void clear();

    // Oldest first; the last one is being filled.
    const std::deque<Tile>& tiles() const { return _tiles; }

    // Columns appended since the last clear.
    int64_t columns() const { return _columns; }

    // The newest column sits at the edge where new audio enters, less `phase`
    // (0..1 columns): the far end of the time axis, or the near one when
    // `reverse`. Everything else follows from its distance.
    Place place(const Tile& tile, int64_t columns, double phase, bool reverse) const;

    // The tile's columns as an image from the top left: a row per column when
    // `horizontal` (frequency to the right), else a column each, high
    // frequencies at the top. `out` holds count * rows pixels.
    void takeImage(size_t index, bool horizontal, bool reverse, uint32_t* out);

private:
    std::deque<Tile> _tiles;
    int64_t _columns = 0;   // appended since the last clear
};

} // namespace kathos::spectrogram
