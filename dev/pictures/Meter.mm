//
//  Meter.mm
//  kathos-pictures
//

#include "Pictures.h"

#import <kathos/render/MeterView.h>

#include <limits>
#include <utility>
#include <vector>

using namespace kathos::meter;

namespace pictures {

namespace {

ChannelReading reading(float peak, float hold, float rms, float needle, bool clip = false) {
    ChannelReading r;
    r.peakDb = peak;
    r.holdDb = hold;
    r.rmsDb = rms;
    r.maxDb = hold;
    r.needleDb = needle;
    r.clip = clip;
    return r;
}

Snapshot music() {
    Snapshot s;
    s.ch[0] = reading(-5.3f, -3.1f, -14.8f, -1.7f);
    s.ch[1] = reading(-8.9f, -4.6f, -17.2f, -4.4f);
    s.momentary = -12.6;
    s.shortTerm = -15.3;
    s.integrated = -14.9;
    s.range = 6.4;
    s.measuredSeconds = 754.2;
    s.truePeakMaxDb = -0.8f;
    s.correlation = 0.63f;
    s.balanceDb = -1.8f;
    s.stereoSilent = false;
    s.active = true;
    return s;
}

// Over full scale, wide out of phase, for more than an hour.
Snapshot over() {
    Snapshot s = music();
    s.ch[0] = reading(1.4f, 2.2f, -4.1f, 2.9f, true);
    s.ch[1] = reading(0.02f, 0.03f, -5.0f, 1.2f, true);
    s.momentary = -5.2;
    s.shortTerm = -6.0;
    s.integrated = -7.7;
    s.measuredSeconds = 4000.0;
    s.truePeakMaxDb = 2.2f;
    s.correlation = -0.42f;
    s.balanceDb = 9.5f;
    return s;
}

// Quiet, near mono, readings that round to nothing.
Snapshot quiet() {
    Snapshot s = music();
    s.ch[0] = reading(-47.0f, -41.5f, -58.7f, -38.0f);
    s.ch[1] = reading(-51.0f, -44.0f, -61.0f, -60.0f);
    s.momentary = -45.0;
    s.shortTerm = -38.2;
    s.integrated = -0.03;
    s.truePeakMaxDb = 0.04f;
    s.correlation = 0.003f;
    s.balanceDb = 0.02f;
    return s;
}

Snapshot mono() {
    Snapshot s = music();
    s.channels = 1;
    s.ch[1] = s.ch[0];
    s.correlation = 1.0f;
    s.balanceDb = 0.0f;
    return s;
}

struct Look {
    const char* name;
    NSSize size;
    bool dark;
    std::function<void(MeterSettings&)> change;
};

const std::vector<Look>& looks() {
    const auto analog = [](FaceStyle face, NeedleLayout layout) {
        return [=](MeterSettings& s) {
            s.style = static_cast<int>(MeterStyle::Analog);
            s.face = static_cast<int>(face);
            s.needleLayout = static_cast<int>(layout);
        };
    };
    static const std::vector<Look> all = {
        {"default", {300, 480}, true, [](MeterSettings&) {}},
        {"light", {300, 480}, false, [](MeterSettings&) {}},
        {"narrow", {130, 420}, true, [](MeterSettings&) {}},
        {"small", {90, 110}, true, [](MeterSettings&) {}},
        {"tiny", {24, 20}, true, [](MeterSettings&) {}},
        {"horizontal", {720, 230}, true, [](MeterSettings& s) { s.showElapsed = true; }},
        {"horizontal-light", {1100, 330}, false, [](MeterSettings& s) { s.showElapsed = true; s.segments = false; }},
        {"strip", {600, 60}, true, [](MeterSettings&) {}},
        {"tall-full", {420, 900}, true, [](MeterSettings& s) { s.showElapsed = true; s.truePeak = false; }},
        {"large-text", {380, 560}, true, [](MeterSettings& s) { s.textSize = 14; s.targetLufs = -23; }},
        {"large-text-wide", {900, 300}, true, [](MeterSettings& s) { s.textSize = 14; s.showElapsed = true; }},
        {"small-text", {260, 300}, false, [](MeterSettings& s) { s.textSize = 9; s.floorDb = -24; }},
        {"peak-only", {300, 480}, true, [](MeterSettings& s) { s.barMode = static_cast<int>(BarMode::Peak); s.floorDb = -120; }},
        {"rms-linear", {301, 477}, true, [](MeterSettings& s) { s.barMode = static_cast<int>(BarMode::Rms); s.spacing = 0; }},
        {"k14", {300, 480}, true, [](MeterSettings& s) { s.scale = static_cast<int>(ScaleType::K14); }},
        {"k20-horizontal", {640, 240}, false, [](MeterSettings& s) { s.scale = static_cast<int>(ScaleType::K20); s.orientation = 2; }},
        {"plain", {300, 480}, true, [](MeterSettings& s) { s.segments = s.showReadouts = s.showLoudness = s.showCorrelation = s.showBalance = false; }},
        {"see-through", {300, 480}, true, [](MeterSettings& s) { s.dark[ColorBackground] = 0x80402010; s.dark[ColorLevel] = 0xA0FF8000; }},
        {"no-background", {300, 480}, true, [](MeterSettings& s) { s.dark[ColorBackground] = 0x00FFFFFF; }},
        {"analog-vintage", {700, 260}, true, analog(FaceStyle::Vintage, NeedleLayout::Auto)},
        {"analog-dark-stacked", {330, 520}, true, analog(FaceStyle::Dark, NeedleLayout::Pair)},
        {"analog-single", {500, 340}, true, analog(FaceStyle::Vintage, NeedleLayout::Single)},
        {"analog-theme", {640, 300}, true, analog(FaceStyle::Theme, NeedleLayout::Auto)},
        {"analog-theme-light", {500, 340}, false, analog(FaceStyle::Theme, NeedleLayout::Single)},
        {"analog-ppm-no-led", {501, 333}, false, [=](MeterSettings& s) {
             analog(FaceStyle::Dark, NeedleLayout::Single)(s);
             s.needle = kNeedleBallisticsCount - 1;
             s.peakLed = false;
             s.referenceDb = -20;
         }},
        {"analog-small", {110, 80}, true, analog(FaceStyle::Vintage, NeedleLayout::Single)},
        {"analog-tiny", {40, 30}, true, analog(FaceStyle::Vintage, NeedleLayout::Pair)},
    };
    return all;
}

KathosMeterView* viewFor(const Look& look, const Snapshot& snapshot) {
    KathosMeterView* view = [[KathosMeterView alloc] initWithFrame:NSMakeRect(0, 0, look.size.width, look.size.height)];
    setDark(view, look.dark);
    MeterSettings settings;
    look.change(settings);
    [view applySettings:settings];
    [view showSnapshot:snapshot];
    return view;
}

} // namespace

void meter(const Take& take) {
    const std::pair<const char*, Snapshot> readings[] = {
        {"rest", Snapshot()}, {"music", music()}, {"over", over()}, {"quiet", quiet()}, {"mono", mono()},
    };
    for (const auto& [sound, snapshot] : readings) {
        for (const Look& look : looks()) take(std::string("meter-") + sound + "-" + look.name, viewFor(look, snapshot));
    }
}

std::string meterClicks() {
    std::string out;
    for (const Look& look : looks()) {
        KathosMeterView* view = viewFor(look, music());
        // The view finds out where things are when it draws.
        [view cacheDisplayInRect:view.bounds toBitmapImageRep:[view bitmapImageRepForCachingDisplayInRect:view.bounds]];
        NSWindow* window = [[NSWindow alloc] initWithContentRect:view.frame
                                                       styleMask:NSWindowStyleMaskBorderless
                                                         backing:NSBackingStoreBuffered
                                                           defer:YES];
        window.releasedWhenClosed = NO;
        [window.contentView addSubview:view];
        __block int hit = 0;   // 1: the peaks, 2: the loudness, 3: both
        view.onResetPeaks = ^{ hit |= 1; };
        view.onResetLoudness = ^{ hit |= 2; };
        out += std::string(look.name) + "\n";
        for (CGFloat y = 1; y < look.size.height; y += 6) {
            for (CGFloat x = 1; x < look.size.width; x += 6) {
                hit = 0;
                [view mouseDown:[NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                                   location:[view convertPoint:NSMakePoint(x, y) toView:nil]
                                              modifierFlags:0
                                                  timestamp:0
                                               windowNumber:window.windowNumber
                                                    context:nil
                                                eventNumber:0
                                                 clickCount:1
                                                   pressure:1]];
                out += ".PLB"[hit];
            }
            out += "\n";
        }
    }
    return out;
}

} // namespace pictures
