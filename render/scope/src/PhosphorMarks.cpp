//
//  PhosphorMarks.cpp
//  kathos-render
//

#include "kathos/render/PhosphorMarks.h"

#include <algorithm>
#include <cmath>

namespace kathos::ui {

namespace {

// The capped brightest pixel needs this many afterglow times to fade below
// the first step of the tone curve (ln(30000 / 0.002) is about 16.5).
constexpr double kFadeTimes = 17.0;

} // namespace

// The disc and its weights as PhosphorBuffer::setDotSize() makes them.
void PhosphorMarks::setDotSize(float pixels) {
    if (!(pixels > 1.0f)) pixels = 1.0f;
    pixels = std::min(pixels, 64.0f);
    if (pixels <= 1.0f) {
        _discRadius = 0.0f;
        _discScale = 1.0f;
        return;
    }
    const float radius = pixels / 2.0f;
    const int reach = static_cast<int>(std::ceil(radius));
    float sum = 0.0f;
    for (int y = -reach; y <= reach; ++y) {
        for (int x = -reach; x <= reach; ++x) {
            const float d = std::sqrt(static_cast<float>(x * x + y * y));
            sum += std::min(1.0f, std::max(0.0f, radius + 0.5f - d));
        }
    }
    _discRadius = radius;
    _discScale = sum > 0.0f ? pixels / sum : 1.0f;
}

void PhosphorMarks::clear() {
    _lit = false;
    _quietFor = 0.0;
    for (bool& prev : _havePrev) prev = false;
}

bool PhosphorMarks::lay(const float* const* points, int layers, size_t count, float energy, bool connect, int side,
                        double dt, double persistence) {
    const bool adding = count > 0 && energy > 0.0f;
    if (!adding) {
        for (bool& prev : _havePrev) prev = false;
        if (!_lit) return false;
        _quietFor += std::max(dt, 0.0);
        if (_quietFor >= kFadeTimes * persistence) {
            clear();
            return false;
        }
    } else {
        _quietFor = 0.0;
        _lit = true;
    }

    // The new trace, as PhosphorBuffer::addTrace() would lay it down.
    const float half = 0.5f * static_cast<float>(side - 1);
    const uint32_t dotKind = _discRadius > 0.0f ? kDisc : kPoint;
    for (int l = 0; l < kPhosphorBands; ++l) {
        std::vector<Mark>& marks = _marks[l];
        marks.clear();
        if (l >= layers || !adding || points[l] == nullptr) continue;
        const float* xy = points[l];
        for (size_t i = 0; i < count; ++i) {
            const float x = xy[2 * i], y = xy[2 * i + 1];
            if (!std::isfinite(x) || !std::isfinite(y)) {
                _havePrev[l] = false;
                continue;
            }
            const float px = (x + 1.0f) * half;
            const float py = (1.0f - y) * half;
            if (!connect) marks.push_back({px, py, px, py, energy, dotKind});
            else if (!_havePrev[l]) marks.push_back({px, py, px, py, energy, kPoint});
            else marks.push_back({_prevX[l], _prevY[l], px, py, energy, kSegment});
            _prevX[l] = px;
            _prevY[l] = py;
            _havePrev[l] = true;
        }
    }
    return true;
}

} // namespace kathos::ui
