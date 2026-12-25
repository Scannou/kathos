//
//  MeterModule.h
//  kathos-meter
//
//  The level meter as a module: what Kathos Meter and Kathos Suite's meter panel
//  both run.
//

#pragma once

#include <kathos/meter/MeterSettings.h>
#include <kathos/plugin/Module.h>

using MeterModule = kathos::Module<kathos::meter::MeterSettings>;

// Audio history the measurement needs. It reads every frame once, from a
// timer; the length covers a main thread that is busy for a few seconds
// (5.5 at 48 kHz), so the loudness measurement has no gaps.
inline constexpr size_t kMeterRingFrames = 262144;

inline MeterModule makeMeterModule(kathos::PluginBase& plugin, const kathos::AudioRing& ring) {
    return MeterModule(plugin, ring, "Kathos Meter", [](const kathos::meter::MeterSettings& settings) {
        kathos::meter::MeterSettings s = settings.sanitized();
        // The colors decide which theme is shown, not the stored index.
        s.theme = kathos::meter::themeMatching(s);
        return s;
    });
}
