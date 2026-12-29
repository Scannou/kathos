//
//  WaveformStrip.cpp
//  kathos-render
//

#include "kathos/render/WaveformStrip.h"

namespace kathos::waveform {

bool WaveformStrip::append(const Column& column) {
    const bool begins = _tiles.empty() || _tiles.back().count == kTileColumns;
    if (begins) _tiles.push_back({end(), 0, false});
    _columns.push_back(column);
    ++_tiles.back().count;
    _tiles.back().changed = true;
    return begins;
}

size_t WaveformStrip::dropPassed(int64_t columns) {
    size_t dropped = 0;
    while (!_tiles.empty() && _tiles.front().start + _tiles.front().count <= end() - columns) {
        const auto count = static_cast<std::ptrdiff_t>(_tiles.front().count);
        _columns.erase(_columns.begin(), _columns.begin() + count);
        _first += count;
        _tiles.pop_front();
        ++dropped;
    }
    return dropped;
}

void WaveformStrip::clear() {
    _tiles.clear();
    _columns.clear();
    _first = 0;
}

void WaveformStrip::redraw() {
    for (Tile& tile : _tiles) tile.changed = true;
}

const Column* WaveformStrip::column(int64_t index) const {
    return index >= _first && index < end() ? &_columns[static_cast<size_t>(index - _first)] : nullptr;
}

} // namespace kathos::waveform
