//
//  Waveform.mm
//  kathos-pictures
//

#include "Pictures.h"

#include "Data.h"

#import <kathos/render/AnimatedView.h>
#include <kathos/render/WaveformView.h>

#include <vector>

using namespace kathos::waveform;

// Stands in for the Spectrogram whose time axis the wave lines up with.
@interface PicturesWaveAxis : NSObject <KathosTimeAxisSource>
@end

@implementation PicturesWaveAxis
- (NSRect)timeAxisPlotInWindow { return NSMakeRect(0, 300, 430, 200); }
- (double)timeAxisPointsPerSecond { return 60.0; }
- (double)timeAxisDelay { return 0.04; }
@end

namespace pictures {

namespace {

struct Look {
    const char* name;
    NSSize size;
    bool dark;
    std::function<void(WaveformSettings&)> change;
    // The mouse button held there, as a fraction of the size; none when negative.
    double holdX = -1, holdY = -1;
    bool linked = false;
    double topDb = 1;   // where auto gain put the top; as set when positive
    NSRect toolbar = NSZeroRect;
};

const std::vector<Look>& looks() {
    const auto channels = [](int which) { return [=](WaveformSettings& s) { s.channels = which; }; };
    static const std::vector<Look> all = {
        {"default", {600, 260}, true, [](WaveformSettings&) {}},
        {"light", {600, 260}, false, [](WaveformSettings&) {}},
        {"dimmed", {600, 260}, true, [](WaveformSettings& s) { s.brightness = 60; }},
        {"dimmed-light", {600, 260}, false, [](WaveformSettings& s) { s.brightness = 60; }},
        {"dimmed-glow", {600, 260}, true, [](WaveformSettings& s) { s.brightness = 60; s.fill = FillGlow; }},
        {"dimmed-solid", {600, 260}, true, [](WaveformSettings& s) { s.brightness = 60; s.fill = FillSolid; s.colorMode = ColorBands; }},
        {"solid", {600, 260}, true, [](WaveformSettings& s) { s.fill = FillSolid; }},
        {"solid-by-frequency", {600, 260}, true, [](WaveformSettings& s) { s.fill = FillSolid; s.colorMode = ColorBands; }},
        {"glow", {600, 260}, true, [](WaveformSettings& s) { s.fill = FillGlow; s.colorMode = ColorBands; }},
        {"glow-one-color", {600, 260}, false, [](WaveformSettings& s) { s.fill = FillGlow; s.colorMode = ColorSingle; }},
        {"layers", {600, 260}, true, [](WaveformSettings& s) { s.fill = FillLayers; s.colorMode = ColorBands; }},
        {"layers-one-color", {600, 260}, true, [](WaveformSettings& s) { s.fill = FillLayers; s.colorMode = ColorSingle; }},
        {"layers-decibels", {600, 260}, false, [](WaveformSettings& s) { s.fill = FillLayers; s.levelScale = ScaleDecibels; }},
        {"mid-side", {600, 260}, true, channels(ChannelsMidSide)},
        {"side", {600, 200}, false, channels(ChannelsSide)},
        {"decibels", {600, 260}, true, [](WaveformSettings& s) { s.levelScale = ScaleDecibels; }},
        {"decibels-wide", {601, 263}, false, [](WaveformSettings& s) { s.levelScale = ScaleDecibels; s.rangeDb = 96; s.topDb = 6; }},
        {"headroom", {600, 260}, true, [](WaveformSettings& s) { s.topDb = 12; }},
        {"magnified", {600, 260}, true, [](WaveformSettings& s) { s.topDb = -12; }},
        {"plain", {600, 260}, true, [](WaveformSettings& s) { s.showRms = s.markOver = false; s.fill = FillSolid; }},
        {"bare", {600, 260}, true, [](WaveformSettings& s) { s.showLevels = s.showTimes = s.showNames = false; s.gridOpacity = 0; }},
        {"large-text", {600, 260}, true, [](WaveformSettings& s) { s.textSize = 14; s.gridOpacity = 100; }},
        {"theme", {600, 260}, true, [](WaveformSettings& s) { applyTheme(s, 12); }},
        {"see-through", {600, 260}, true, [](WaveformSettings& s) { s.dark[ColorBackground] = 0x80402010; s.dark[ColorWave] = 0x80FF8000; }},
        {"auto-gain", {600, 260}, true, [](WaveformSettings& s) { s.autoGain = true; }, -1, -1, false, -9},
        {"auto-gain-moving", {600, 260}, false, [](WaveformSettings& s) { s.autoGain = true; }, -1, -1, false, -4.4, {{380, 8}, {180, 26}}},
        {"auto-gain-decibels", {600, 260}, true, [](WaveformSettings& s) { s.autoGain = true; s.levelScale = ScaleDecibels; }, -1, -1, false, -7.3},
        {"narrow", {190, 300}, true, [](WaveformSettings&) {}},
        {"flat", {600, 48}, true, [](WaveformSettings&) {}},
        {"tiny", {30, 24}, true, [](WaveformSettings&) {}},
        {"hold", {600, 260}, true, [](WaveformSettings&) {}, 0.4, 0.5},
        {"hold-corner", {600, 260}, false, channels(ChannelsMid), 0.97, 0.98},
        {"lined-up", {600, 260}, true, [](WaveformSettings&) {}, -1, -1, true},
    };
    return all;
}

} // namespace

void waveform(const Take& take) {
    // Columns drawn: none, a few, more than the plot holds.
    const std::pair<const char*, int> lengths[] = {{"empty", 0}, {"start", 77}, {"full", 1500}};
    PicturesWaveAxis* axis = [[PicturesWaveAxis alloc] init];
    for (const auto& [length, count] : lengths) {
        for (const Look& look : looks()) {
            WaveformView waveform({look.size.width, look.size.height});
            KathosAnimatedView* view = (__bridge KathosAnimatedView*)waveform.native();
            setDark(view, look.dark);
            NSWindow* window = nil;
            if (look.holdX >= 0 || look.linked) {
                window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, look.size.width, look.size.height)
                                                     styleMask:NSWindowStyleMaskBorderless
                                                       backing:NSBackingStoreBuffered
                                                         defer:YES];
                window.releasedWhenClosed = NO;
                [window.contentView addSubview:view];
            }
            if (look.linked) view.timeAxisSource = axis;
            waveform.lineUp();
            // Some of the settings come only once the wave is there.
            WaveformSettings settings;
            look.change(settings);
            WaveformSettings before;
            before.channels = settings.channels;
            waveform.applySettings(before);
            WaveformEngine engine;
            engine.configure(engineSettings(settings), kSampleRate);
            int c = 0;
            for (const Column& column : waveColumns(engine, count, 300)) {
                waveform.append(column);
                if (++c % 3 == 0) waveform.flush(0.2);
            }
            waveform.applySettings(settings);
            view.toolbarRect = look.toolbar;
            if (look.topDb <= 0) waveform.setTopDb(look.topDb);
            waveform.flush(count ? 0.4 : 0.0);
            if (look.holdX >= 0) {
                [view mouseDown:[NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                                   location:NSMakePoint(look.holdX * look.size.width, look.holdY * look.size.height)
                                              modifierFlags:0
                                                  timestamp:0
                                               windowNumber:window.windowNumber
                                                    context:nil
                                                eventNumber:0
                                                 clickCount:1
                                                   pressure:1]];
            }
            take(std::string("waveform-") + length + "-" + look.name, view);
        }
    }
}

} // namespace pictures
