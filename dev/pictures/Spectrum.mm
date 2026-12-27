//
//  Spectrum.mm
//  kathos-pictures
//

#include "Pictures.h"

#import <kathos/render/SpectrumView.h>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace kathos::spectrum;

namespace pictures {

namespace {

struct Look {
    const char* name;
    NSSize size;
    bool dark;
    std::function<void(SpectrumSettings&)> change;
    // The mouse over the view, as a fraction of its size; none when negative.
    double hoverX = -1, hoverY = -1;
    NSRect toolbar = NSZeroRect;
    double topDb = 1;   // where auto gain put the top; as set when positive
    double sampleRate = 48000;
};

const std::vector<Look>& looks() {
    const auto curve = [](int style) { return [=](SpectrumSettings& s) { s.curveStyle = style; }; };
    const auto bars = [](int style, int count = kBarCountAuto) {
        return [=](SpectrumSettings& s) {
            s.drawMode = DrawModeBars;
            s.barStyle = style;
            s.barCount = count;
        };
    };
    const auto vertical = [](auto change) {
        return [=](SpectrumSettings& s) {
            change(s);
            s.orientation = OrientationVertical;
        };
    };
    const auto led = [=](int count, int glowMs) {
        return [=](SpectrumSettings& s) {
            bars(BarStyleSolid, count)(s);
            s.ledSegments = true;
            s.ledGlowMs = glowMs;
        };
    };
    static const std::vector<Look> all = {
        {"default", {600, 360}, true, [](SpectrumSettings&) {}},
        {"light", {600, 360}, false, [](SpectrumSettings&) {}},
        {"filled", {601, 357}, true, curve(CurveStyleFilled)},
        {"line", {600, 360}, false, curve(CurveStyleLine)},
        {"colour-bars", {600, 360}, true, curve(CurveStyleColorBars)},
        {"vertical", {360, 600}, true, vertical(curve(CurveStyleFilled))},
        {"vertical-colour-bars", {360, 600}, false, vertical(curve(CurveStyleLineColorBars))},
        {"side", {600, 360}, true, [](SpectrumSettings& s) { s.stereoMode = StereoMidSide; }},
        {"linear", {600, 360}, true, [](SpectrumSettings& s) { s.freqScale = FreqScaleLinear; s.minHz = 100; }},
        {"soft-log", {900, 360}, true, [](SpectrumSettings& s) { s.freqScale = FreqScaleSoftLog; s.textSize = 14; s.rangeDb = 120; }},
        {"plain", {600, 360}, true, [](SpectrumSettings& s) {
             s.showDbGuides = s.showFreqAxis = s.showLegend = s.peakHold = s.shadowFill = false;
         }},
        {"grid-off", {600, 360}, true, [](SpectrumSettings& s) { s.gridOpacity = 0; }},
        {"grid-full", {600, 360}, false, [](SpectrumSettings& s) { s.gridOpacity = 100; s.showDbUnit = false; s.textSize = 10; }},
        {"auto-gain", {600, 360}, true, [](SpectrumSettings& s) { s.autoGain = true; }, -1, -1, NSZeroRect, -23.4},
        {"auto-gain-toolbar", {600, 360}, true, [](SpectrumSettings& s) { s.autoGain = true; }, -1, -1, {{440, 330}, {110, 26}}, -3},
        {"low-rate", {600, 360}, true, [](SpectrumSettings&) {}, -1, -1, NSZeroRect, 1, 22050},
        {"bars", {600, 360}, true, bars(BarStyleGradient)},
        {"bars-solid-32", {600, 360}, false, bars(BarStyleSolid, 32)},
        {"bars-spectrum-24", {613, 360}, true, [=](SpectrumSettings& s) { bars(BarStyleSpectrum, 24)(s); s.stereoMode = StereoMidSide; }},
        {"bars-spectrum-light", {600, 360}, false, bars(BarStyleSpectrum, 48)},
        {"bars-third-octave", {700, 360}, true, [=](SpectrumSettings& s) { bars(BarStyleGradient, kBarCountThirdOctave)(s); s.gapPercent = 40; }},
        {"bars-vertical", {360, 600}, true, vertical(bars(BarStyleGradient, 31))},
        {"bars-no-gap", {400, 200}, true, [=](SpectrumSettings& s) { bars(BarStyleSolid, 64)(s); s.gapPercent = 0; s.textSize = 14; }},
        {"led", {700, 360}, true, led(48, 1000)},
        {"led-vertical", {360, 600}, true, vertical(led(kBarCountThirdOctave, 0))},
        {"led-light-gradient", {600, 360}, false, [=](SpectrumSettings& s) { led(24, 1000)(s); s.barStyle = BarStyleGradient; }},
        {"small", {150, 110}, true, [](SpectrumSettings&) {}},
        {"small-bars", {150, 60}, true, bars(BarStyleSolid, 16)},
        {"tiny", {30, 24}, true, [](SpectrumSettings&) {}},
        {"see-through", {600, 360}, true, [=](SpectrumSettings& s) {
             s.dark = {0xA0FF8000, 0x80402010, 0x9000FF80};
             s.curveStyle = CurveStyleFilled;
         }},
        {"see-through-bars", {600, 360}, true, [=](SpectrumSettings& s) { bars(BarStyleGradient, 32)(s); s.dark = {0xA0FF8000, 0x80402010, 0x9000FF80}; }},
        {"hover", {600, 360}, true, [](SpectrumSettings&) {}, 0.42, 0.5},
        {"hover-corner", {600, 360}, false, [](SpectrumSettings&) {}, 0.86, 0.92},
        {"hover-vertical", {360, 600}, true, vertical(curve(CurveStyleLine)), 0.3, 0.7},
        {"hover-bars", {600, 360}, true, bars(BarStyleGradient, 32), 0.2, 0.3},
        {"hover-labels", {600, 360}, true, [](SpectrumSettings&) {}, 0.97, 0.5},
    };
    return all;
}

// A mix-like slope with a few peaks; `at` moves it.
std::vector<float> levels(size_t count, double at) {
    std::vector<float> out(count);
    for (size_t i = 0; i < count; ++i) {
        const double x = (static_cast<double>(i) + 0.5) / static_cast<double>(count);
        double v = 0.75 - 0.6 * x + 0.12 * std::sin(x * 31 + at) + 0.08 * std::sin(x * 97 + 2 * at);
        v += 0.4 * std::exp(-std::pow((x - 0.35) * 60, 2));
        if (x > 0.9) v = 0;   // nothing up there: the line leaves the floor out
        out[i] = static_cast<float>(std::clamp(v, 0.0, 1.05));
    }
    return out;
}

} // namespace

void spectrum(const Take& take) {
    const std::pair<const char*, double> sounds[] = {{"none", -1}, {"music", 1.0}, {"silence", 0}};
    for (const auto& [sound, amount] : sounds) {
        for (const Look& look : looks()) {
            const NSRect frame = NSMakeRect(0, 0, look.size.width, look.size.height);
            KathosSpectrumView* view = [[KathosSpectrumView alloc] initWithFrame:frame];
            setDark(view, look.dark);
            SpectrumSettings settings;
            look.change(settings);
            [view applySettings:settings];
            view.toolbarRect = look.toolbar;
            [view setSampleRate:look.sampleRate];
            if (look.topDb <= 0) [view setTopDb:look.topDb];
            NSWindow* window = nil;
            if (look.hoverX >= 0) {
                window = [[NSWindow alloc] initWithContentRect:frame
                                                     styleMask:NSWindowStyleMaskBorderless
                                                       backing:NSBackingStoreBuffered
                                                         defer:YES];
                window.releasedWhenClosed = NO;
                [window.contentView addSubview:view];
            }
            if (amount >= 0) {
                const SpectrumSettings s = settings.sanitized();
                const size_t n = s.thirdOctaveBars()  ? static_cast<size_t>(thirdOctaveRange(s.minHz, s.maxHz).count)
                                 : s.viewSizedBars() ? static_cast<size_t>([view autoBarCount])
                                                     : static_cast<size_t>(s.barCount);
                // Twice: LED segments glow where the level was before.
                for (double at : {0.0, 0.9}) {
                    std::vector<float> now = levels(n, at), shadow = levels(n, 0.0), peaks = levels(n, 0.4), side = levels(n, 2.0);
                    for (size_t i = 0; i < n; ++i) {
                        now[i] *= static_cast<float>(amount);
                        shadow[i] = std::max(now[i], shadow[i] * static_cast<float>(amount));
                        peaks[i] = std::max(now[i], peaks[i] * static_cast<float>(amount));
                        side[i] *= static_cast<float>(0.6 * amount);
                    }
                    [view setBars:now.data()
                           shadow:shadow.data()
                            peaks:peaks.data()
                             side:s.stereoMode == StereoMidSide ? side.data() : nullptr
                            count:static_cast<NSInteger>(n)];
                    draw(view);
                }
            }
            if (look.hoverX >= 0) {
                NSEvent* event = [NSEvent mouseEventWithType:NSEventTypeMouseMoved
                                                    location:NSMakePoint(look.hoverX * look.size.width, look.hoverY * look.size.height)
                                               modifierFlags:0
                                                   timestamp:0
                                                windowNumber:window.windowNumber
                                                     context:nil
                                                 eventNumber:0
                                                  clickCount:0
                                                    pressure:0];
                [view mouseMoved:event];
            }
            take(std::string("spectrum-") + sound + "-" + look.name, view);
        }
    }
}

} // namespace pictures
