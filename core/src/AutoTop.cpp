//
//  AutoTop.cpp
//  kathos-core
//

#include "kathos/core/AutoTop.h"

#include <algorithm>
#include <cmath>

namespace kathos {

namespace {
    // Close enough to the step to be on it: the top then stops changing
    // exactly, and the views stop redrawing their scale.
    constexpr float kSnapDb = 0.05f;
}

void AutoTop::configure(const Settings& settings) {
    _settings = settings;
    _settings.maxTopDb = std::max(_settings.maxTopDb, _settings.minTopDb);
    _settings.headroomDb = std::max(_settings.headroomDb, 0.0f);
    _settings.stepDb = std::max(_settings.stepDb, 0.0f);
    _settings.holdSeconds = std::max(_settings.holdSeconds, 0.0);
    _settings.glideSeconds = std::max(_settings.glideSeconds, 0.0);
    _top = std::clamp(_top, _settings.minTopDb, _settings.maxTopDb);
    _target = std::clamp(_target, _settings.minTopDb, _settings.maxTopDb);
}

void AutoTop::reset(float topDb) {
    _top = _target = std::clamp(topDb, _settings.minTopDb, _settings.maxTopDb);
    startQuiet();
}

// The lowest step that puts `levelDb` at least the headroom below the top.
float AutoTop::stepFor(float levelDb) const {
    float top = levelDb + _settings.headroomDb;
    if (_settings.stepDb > 0.0f) top = std::ceil(top / _settings.stepDb) * _settings.stepDb;
    return std::clamp(top, _settings.minTopDb, _settings.maxTopDb);
}

void AutoTop::startQuiet() {
    _quietFor = 0.0;
    _quietMax = -1e9f;
}

float AutoTop::process(float loudestDb, double seconds) {
    if (!(seconds > 0.0)) return _top;
    const bool heard = std::isfinite(loudestDb) && loudestDb > _settings.silenceDb;
    if (heard) {
        const float needed = stepFor(loudestDb);
        if (loudestDb > _target - 0.5f * _settings.headroomDb) {
            // Near the top or past it: up now.
            _target = std::max(_target, needed);
            startQuiet();
        } else if (needed < _target) {
            // Would fit a step lower; after the hold, go down to where the
            // loudest of these levels fits.
            _quietFor += seconds;
            _quietMax = std::max(_quietMax, loudestDb);
            if (_quietFor >= _settings.holdSeconds) {
                _target = stepFor(_quietMax);
                startQuiet();
            }
        } else {
            startQuiet();
        }
    }

    // The shown top glides to the step.
    if (_settings.glideSeconds > 0.0) {
        _top += (_target - _top) * static_cast<float>(1.0 - std::exp(-seconds / _settings.glideSeconds));
    } else {
        _top = _target;
    }
    if (std::fabs(_target - _top) < kSnapDb) _top = _target;
    // On the way up, what is being shown already fits.
    if (heard && _top < _target) _top = std::min(std::max(_top, loudestDb), _target);
    return _top;
}

} // namespace kathos
