//
//  Scope.mm
//  kathos-pictures
//

#include "Pictures.h"

#import <kathos/render/ScopeView.h>

#include <kathos/scope/StereoAnalysis.h>

#include <cmath>
#include <vector>

using namespace kathos::scope;
namespace scope_layout = kathos::scope_layout;

namespace pictures {

namespace {

// Correlation of low, mid and high, and of all, one after the other for some
// frames each.
struct Step {
    float bands[3];
    float wide;
    bool silent[3];
    int frames;
};

struct Look {
    const char* name;
    NSSize size;
    bool dark;
    std::function<void(ScopeSettings&)> change;
};

const std::vector<Look>& looks() {
    const auto meter = [](int position, int mode = CorrelationBands) {
        return [=](ScopeSettings& s) {
            s.meterPosition = position;
            s.correlationMode = mode;
        };
    };
    static const std::vector<Look> all = {
        {"default", {420, 460}, true, [](ScopeSettings&) {}},
        {"light", {420, 460}, false, [](ScopeSettings&) {}},
        {"odd-size", {417, 463}, true, [](ScopeSettings&) {}},
        {"top", {420, 460}, true, meter(scope_layout::MeterTop)},
        {"left", {620, 400}, true, meter(scope_layout::MeterLeft)},
        {"right", {620, 400}, true, meter(scope_layout::MeterRight)},
        {"auto-wide", {900, 300}, true, meter(scope_layout::MeterAuto)},
        {"one-bar", {420, 460}, true, meter(scope_layout::MeterBottom, CorrelationSingle)},
        {"one-bar-right", {520, 360}, false, meter(scope_layout::MeterRight, CorrelationSingle)},
        {"lissajous", {420, 460}, true, [](ScopeSettings& s) { s.style = ScopeStyleLissajous; s.drawMode = DrawModeDots; }},
        {"one-colour", {420, 460}, true, [](ScopeSettings& s) { s.traceColorMode = TraceColorSingle; s.rangeHoldMs = 0; }},
        {"one-colour-light", {420, 460}, false, [](ScopeSettings& s) { s.traceColorMode = TraceColorSingle; }},
        {"no-labels", {420, 460}, true, [](ScopeSettings& s) { s.showLabels = false; s.gridOpacity = 100; }},
        {"no-labels-left", {620, 400}, true, [](ScopeSettings& s) { s.showLabels = false; s.meterPosition = scope_layout::MeterLeft; }},
        {"no-grid", {420, 460}, true, [](ScopeSettings& s) { s.showGrid = false; s.barThickness = 24; }},
        {"no-meter", {420, 460}, true, [](ScopeSettings& s) { s.showCorrelation = false; s.gridOpacity = 0; }},
        {"large-text", {480, 560}, true, [](ScopeSettings& s) { s.textSize = 14; s.gridOpacity = 80; }},
        {"large-text-right", {700, 420}, true, [](ScopeSettings& s) { s.textSize = 14; s.meterPosition = scope_layout::MeterRight; }},
        {"thin-bars", {420, 460}, true, [](ScopeSettings& s) { s.barThickness = 4; s.textSize = 9; }},
        {"small", {150, 170}, true, [](ScopeSettings&) {}},
        {"tiny", {60, 60}, true, [](ScopeSettings&) {}},
        {"see-through", {420, 460}, true, [](ScopeSettings& s) {
             s.dark.background = 0x80402010;
             s.dark.grid = 0xA0FF8000;
             s.dark.bands[1] = 0x9000FF80;
         }},
    };
    return all;
}

// An ellipse leaning towards mid, in each band its own.
std::vector<float> points(int band, int frame) {
    constexpr int kPoints = 800;
    std::vector<float> xy;
    for (int i = 0; i < kPoints; ++i) {
        const double a = (i + frame * kPoints) * 0.0131 * (band + 1);
        xy.push_back(static_cast<float>(0.25 * (band + 1) * std::sin(a)));
        xy.push_back(static_cast<float>((0.9 - 0.2 * band) * std::sin(a * 1.01 + 0.4)));
    }
    return xy;
}

KathosScopeView* viewFor(const Look& look, const std::vector<Step>& steps) {
    KathosScopeView* view = [[KathosScopeView alloc] initWithFrame:NSMakeRect(0, 0, look.size.width, look.size.height)];
    setDark(view, look.dark);
    ScopeSettings settings;
    look.change(settings);
    [view applySettings:settings];
    int frame = 0;
    for (const Step& step : steps) {
        const BOOL silent[3] = {step.silent[0], step.silent[1], step.silent[2]};
        const bool sounds = !step.silent[0] || !step.silent[1] || !step.silent[2];
        for (int i = 0; i < step.frames; ++i, ++frame) {
            const std::vector<float> low = points(0, frame), mid = points(1, frame), high = points(2, frame);
            const float* bands[3] = {low.data(), mid.data(), high.data()};
            [view setCorrelation:step.wide silent:!sounds bands:step.bands bandsSilent:silent];
            [view advanceTrace:sounds ? mid.data() : nullptr
                         bands:sounds ? bands : nullptr
                         count:sounds ? static_cast<NSInteger>(mid.size() / 2) : 0
                    sampleRate:48000.0
                     deltaTime:1.0 / 60.0];
        }
    }
    return view;
}

} // namespace

void scope(const Take& take) {
    const std::pair<const char*, std::vector<Step>> sounds[] = {
        {"silence", {}},
        {"wide", {{{0.9f, 0.3f, -0.1f}, 0.55f, {}, 30}, {{0.95f, -0.45f, 0.35f}, 0.2f, {}, 5}}},
        {"out-of-phase", {{{-0.6f, -1.0f, 0.0f}, -0.75f, {}, 60}}},
        {"fading", {{{1.0f, 1.0f, 1.0f}, 1.0f, {}, 40}, {{0, 0, 0}, 0, {true, false, true}, 6}, {{0, 0, 0}, 0, {true, true, true}, 5}}},
    };
    for (const auto& [sound, steps] : sounds) {
        for (const Look& look : looks()) {
            take(std::string("scope-") + sound + "-" + look.name, viewFor(look, steps));
        }
    }
}

} // namespace pictures
