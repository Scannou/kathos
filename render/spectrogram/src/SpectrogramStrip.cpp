//
//  SpectrogramStrip.cpp
//  kathos-render (ported from foo_jl_spectrogram_mac SpectrogramView.mm)
//

#include "kathos/render/SpectrogramStrip.h"

#include <kathos/spectrogram/SpectrogramColormaps.h>

#include <algorithm>
#include <cmath>

namespace kathos::spectrogram {

bool SpectrogramStrip::append(const float* levels, int rows, const uint32_t* lut, uint32_t ink, double share) {
    if (rows <= 0) return false;
    const bool begins = _tiles.empty() || _tiles.back().rows != rows || _tiles.back().count == kTileColumns;
    if (begins) {
        Tile& tile = _tiles.emplace_back();
        tile.start = _columns;
        tile.rows = rows;
        tile.pixels.assign(static_cast<size_t>(kTileColumns) * static_cast<size_t>(rows), 0);
    }
    Tile& tile = _tiles.back();
    constexpr int kLast = kLutSize - 1;
    uint32_t* out = tile.pixels.data() + static_cast<size_t>(tile.count) * static_cast<size_t>(rows);
    for (int r = 0; r < rows; ++r) {
        out[r] = lut[std::clamp(static_cast<int>(levels[r] * kLast + 0.5f), 0, kLast)];
    }
    if (share > 0.0) {
        const auto t = static_cast<uint32_t>(std::lround(std::min(share, 1.0) * 256.0));
        for (int r = 0; r < rows; ++r) {
            uint32_t mixed = 0xFF000000u;
            for (int shift = 0; shift <= 16; shift += 8) {
                mixed |= ((((out[r] >> shift) & 0xFF) * (256 - t) + ((ink >> shift) & 0xFF) * t + 128) >> 8) << shift;
            }
            out[r] = mixed;
        }
    }
    ++tile.count;
    tile.changed = true;
    ++_columns;
    return begins;
}

size_t SpectrogramStrip::dropPassed(int64_t columns) {
    size_t dropped = 0;
    while (!_tiles.empty() && _tiles.front().start + _tiles.front().count <= _columns - columns) {
        _tiles.pop_front();
        ++dropped;
    }
    return dropped;
}

void SpectrogramStrip::clear() {
    _tiles.clear();
    _columns = 0;
}

SpectrogramStrip::Place SpectrogramStrip::place(const Tile& tile, int64_t columns, double phase, bool reverse) const {
    // Distances from the entry edge to the tile's newer and older side.
    const double newer = static_cast<double>(_columns - tile.start - tile.count) + phase;
    const double older = static_cast<double>(_columns - tile.start) + phase;
    return {reverse ? newer : static_cast<double>(columns) - older, static_cast<double>(tile.count)};
}

void SpectrogramStrip::takeImage(size_t index, bool horizontal, bool reverse, uint32_t* out) {
    Tile& tile = _tiles[index];
    const size_t n = static_cast<size_t>(tile.count), rows = static_cast<size_t>(tile.rows);
    if (horizontal) {
        // Image row i is one column, low frequencies on the left. New audio
        // enters at the top (image row 0) unless reversed.
        for (size_t i = 0; i < n; ++i) {
            const uint32_t* column = tile.pixels.data() + (reverse ? i : n - 1 - i) * rows;
            std::reverse_copy(column, column + rows, out + i * rows);
        }
    } else {
        // Image column j is one column. New audio enters at the right unless
        // reversed.
        for (size_t j = 0; j < n; ++j) {
            const uint32_t* column = tile.pixels.data() + (reverse ? n - 1 - j : j) * rows;
            for (size_t r = 0; r < rows; ++r) out[r * n + j] = column[r];
        }
    }
    tile.changed = false;
    // Only the newest tile is written to again.
    if (index + 1 < _tiles.size()) std::vector<uint32_t>().swap(tile.pixels);
}

} // namespace kathos::spectrogram
