//
//  ScopeModule.h
//  kathos-scope
//
//  The scope as a module: what Kathos Vectorscope and Kathos Suite's scope
//  panel both run.
//

#pragma once

#include <kathos/plugin/Module.h>
#include <kathos/scope/ScopeSettings.h>

using ScopeModule = kathos::Module<kathos::scope::ScopeSettings>;

// Audio history the editor needs. It reads at most ~50 ms per display
// frame; the rest is headroom for a stalled UI.
// Half of it is for the display delay: up to 1.4 s at 96 kHz.
inline constexpr size_t kScopeRingFrames = 262144;

inline ScopeModule makeScopeModule(kathos::PluginBase& plugin, const kathos::AudioRing& ring) {
    return ScopeModule(plugin, ring, "Kathos Vectorscope", [](const kathos::scope::ScopeSettings& settings) {
        kathos::scope::ScopeSettings s = settings.sanitized();
        // A stored index may come from the older theme list; the colors decide.
        s.theme = kathos::scope::themeMatching(s);
        return s;
    });
}
