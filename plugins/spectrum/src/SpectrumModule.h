//
//  SpectrumModule.h
//  kathos-spectrum
//
//  The spectrum analyzer as a module: what Kathos Analyzer and Kathos Suite's spectrum
//  panel both run.
//

#pragma once

#include <kathos/plugin/Module.h>
#include <kathos/spectrum/SpectrumSettings.h>

using SpectrumModule = kathos::Module<kathos::spectrum::SpectrumSettings>;

// Audio history the editor needs. It reads at most ~100 ms per display
// frame; the rest is headroom for a stalled UI.
// Half of it is for the display delay: up to 1.4 s at 96 kHz.
inline constexpr size_t kSpectrumRingFrames = 262144;

inline SpectrumModule makeSpectrumModule(kathos::PluginBase& plugin, const kathos::AudioRing& ring) {
    return SpectrumModule(plugin, ring, "Kathos Analyzer", [](const kathos::spectrum::SpectrumSettings& settings) {
        return settings.sanitized();
    });
}
