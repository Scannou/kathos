//
//  CompassModule.h
//  kathos-compass
//
//  The note wheel as a module: what Kathos Compass runs (and a Kathos Suite
//  panel could).
//

#pragma once

#include <kathos/plugin/Module.h>
#include <kathos/compass/CompassSettings.h>

using CompassModule = kathos::Module<kathos::compass::CompassSettings>;

// Audio history the editor needs: what arrives between two display frames,
// with headroom for a stalled UI (0.7 s at 96 kHz). The FFT keeps its own
// window.
// Half of it is for the display delay: up to 1.4 s at 96 kHz.
inline constexpr size_t kCompassRingFrames = 262144;

inline CompassModule makeCompassModule(kathos::PluginBase& plugin, const kathos::AudioRing& ring) {
    return CompassModule(plugin, ring, "Kathos Compass", [](const kathos::compass::CompassSettings& settings) {
        kathos::compass::CompassSettings s = settings.sanitized();
        // The colors decide which theme is shown, not the stored index.
        s.theme = kathos::compass::themeMatching(s);
        return s;
    });
}
