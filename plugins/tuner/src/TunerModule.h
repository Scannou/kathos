//
//  TunerModule.h
//  kathos-tuner
//
//  The tuner as a module: what Kathos Tuner runs (and a Kathos Suite panel
//  could).
//

#pragma once

#include <kathos/plugin/Module.h>
#include <kathos/tuner/TunerSettings.h>

using TunerModule = kathos::Module<kathos::tuner::TunerSettings>;

// Audio history the editor needs: what arrives between two display frames,
// with headroom for a stalled UI (0.7 s at 96 kHz).
inline constexpr size_t kTunerRingFrames = 131072;

inline TunerModule makeTunerModule(kathos::PluginBase& plugin, const kathos::AudioRing& ring) {
    return TunerModule(plugin, ring, "Kathos Tuner", [](const kathos::tuner::TunerSettings& settings) {
        kathos::tuner::TunerSettings s = settings.sanitized();
        kathos::tuner::migrateThemeColours(s);
        // The colors decide which theme is shown, not the stored index.
        s.theme = kathos::tuner::themeMatching(s);
        return s;
    });
}
