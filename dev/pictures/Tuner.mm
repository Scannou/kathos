//
//  Tuner.mm
//  kathos-pictures
//

#include "Pictures.h"

#import <kathos/render/TunerView.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

using namespace kathos::tuner;

// Stands in for the Spectrogram whose time axis the history lines up with.
@interface PicturesTimeAxis : NSObject <KathosTimeAxisSource>
@property (nonatomic) NSRect plot;
@end

@implementation PicturesTimeAxis
- (NSRect)timeAxisPlotInWindow { return self.plot; }
- (double)timeAxisPointsPerSecond { return 40.0; }
@end

namespace pictures {

namespace {

constexpr double kSampleRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

// A note, 0 for silence, going from one offset to another in cents.
struct Tone {
    int note;
    double seconds;
    double from, to;
    double vibrato = 0.0;   // cents either way, 5 a second
};

using Sound = std::vector<Tone>;

std::unique_ptr<TunerEngine> play(const Sound& sound) {
    auto engine = std::make_unique<TunerEngine>();
    engine->configure(engineSettings(TunerSettings()), kSampleRate);
    double phase = 0.0;
    for (const Tone& tone : sound) {
        const size_t frames = static_cast<size_t>(tone.seconds * kSampleRate);
        std::vector<float> mono(frames);
        for (size_t i = 0; i < frames; ++i) {
            const double t = static_cast<double>(i) / kSampleRate;
            const double cents = tone.from + (tone.to - tone.from) * t / tone.seconds + tone.vibrato * std::sin(2 * kPi * 5 * t);
            phase += 2 * kPi * 440.0 * std::pow(2.0, (tone.note - 69 + cents / 100.0) / 12.0) / kSampleRate;
            if (tone.note > 0) mono[i] = static_cast<float>(0.2 * (std::sin(phase) + 0.4 * std::sin(2 * phase)));
        }
        engine->process(mono.data(), frames, 1);
    }
    return engine;
}

struct Look {
    const char* name;
    NSSize size;
    bool dark;
    std::function<void(TunerSettings&)> change;
    // The Spectrogram's plot, from the view's left edge to this far from its
    // right one; no Spectrogram when negative.
    CGFloat linkLeft = -1, linkRight = 0;
    NSRect toolbar = NSZeroRect;
};

const std::vector<Look>& looks() {
    const auto with = [](View view, HistorySide side = HistorySide::Below) {
        return [=](TunerSettings& s) {
            s.view = static_cast<int>(view);
            s.historySide = static_cast<int>(side);
        };
    };
    static const std::vector<Look> all = {
        {"default", {420, 460}, true, [](TunerSettings&) {}},
        {"light", {420, 460}, false, [](TunerSettings&) {}},
        {"above", {421, 463}, true, with(View::NeedleAndHistory, HistorySide::Above)},
        {"left", {820, 300}, true, with(View::NeedleAndHistory, HistorySide::Left)},
        {"right", {820, 300}, true, [=](TunerSettings& s) {
             with(View::NeedleAndHistory, HistorySide::Right)(s);
             s.historySeconds = 30;
             s.historyDetail = static_cast<int>(HistoryDetail::Everything);
         }},
        {"needle", {420, 300}, true, [=](TunerSettings& s) { with(View::Needle)(s); s.needleScale = 0; }},
        {"needle-large", {1000, 700}, true, with(View::Needle)},
        {"needle-settled", {420, 300}, true, [=](TunerSettings& s) {
             with(View::Needle)(s);
             s.mainReadout = 1;
             s.accidentals = 1;
             s.toleranceCents = 10;
         }},
        {"needle-plain", {300, 200}, false, [=](TunerSettings& s) {
             with(View::Needle)(s);
             s.showSettled = s.showHz = false;
             s.referenceTenths = 4425;
         }},
        {"history", {600, 260}, true, [=](TunerSettings& s) { with(View::History)(s); s.historyDetail = 1; }},
        {"history-75", {600, 260}, false, [=](TunerSettings& s) { with(View::History)(s); s.historyScale = 2; }},
        {"history-short", {500, 110}, true, [=](TunerSettings& s) { with(View::History)(s); s.historyScale = 2; }},
        {"history-50", {600, 260}, true, [=](TunerSettings& s) {
             with(View::History)(s);
             s.historyScale = 1;
             s.showSettled = s.showHz = false;
             s.historySeconds = 5;
         }},
        {"large-text", {480, 560}, true, [](TunerSettings& s) { s.textSize = 14; }},
        {"small-text", {380, 400}, true, [](TunerSettings& s) { s.textSize = 9; s.needleScale = 0; }},
        {"small", {200, 180}, true, [](TunerSettings&) {}},
        {"tiny", {50, 40}, true, [](TunerSettings&) {}},
        {"see-through", {420, 460}, true, [](TunerSettings& s) { s.dark[ColorBackground] = 0x80402010; s.dark[ColorText] = 0xA0FF8000; }},
        {"toolbar", {420, 460}, true, [](TunerSettings&) {}, -1, 0, {{300, 4}, {110, 26}}},
        {"linked", {600, 460}, true, [](TunerSettings&) {}, 0, 60},
        {"linked-left", {900, 260}, true, with(View::NeedleAndHistory, HistorySide::Left), 0, 420},
        {"linked-right", {900, 260}, true, with(View::NeedleAndHistory, HistorySide::Right), 400, 50},
        {"linked-history", {700, 260}, true, with(View::History), 0, 80},
        {"linked-too-narrow", {420, 460}, true, [](TunerSettings&) {}, 0, 380},
    };
    return all;
}

// The view as it is after a few frames, and what must live as long.
struct Shown {
    KathosTunerView* view;
    PicturesTimeAxis* axis;
    NSWindow* window;
};

Shown show(const Look& look, const TunerEngine& engine) {
    const NSRect frame = NSMakeRect(0, 0, look.size.width, look.size.height);
    Shown s{[[KathosTunerView alloc] initWithFrame:frame], nil, nil};
    setDark(s.view, look.dark);
    TunerSettings settings;
    look.change(settings);
    [s.view applySettings:settings];
    s.view.toolbarRect = look.toolbar;
    s.view.engine = &engine;
    if (look.linkLeft >= 0) {
        s.window = [[NSWindow alloc] initWithContentRect:frame
                                               styleMask:NSWindowStyleMaskBorderless
                                                 backing:NSBackingStoreBuffered
                                                   defer:YES];
        s.window.releasedWhenClosed = NO;
        [s.window.contentView addSubview:s.view];
        s.axis = [[PicturesTimeAxis alloc] init];
        s.axis.plot = NSMakeRect(look.linkLeft, 10, look.size.width - look.linkLeft - look.linkRight, 50);
        s.view.timeAxisSource = s.axis;
    }
    // The history's range follows what the frame before showed.
    for (int i = 0; i < 2; ++i) {
        [s.view refresh];
        draw(s.view);
    }
    return s;
}

const Sound kTune = {
    {45, 1.2, 2, 2},       {47, 0.8, -14, -11},    {48, 0.6, 60, 0},          {48, 1.0, 0, 1, 18},
    {0, 0.5, 0, 0},        {52, 0.9, 5, 5},        {52, 0.4, 5, -45},         {64, 0.12, 0, 0},
    {66, 0.7, -2, -2},     {57, 0.06, 0, 0},       {58, 0.05, 0, 0},          {59, 0.06, 0, 0},
    {61, 1.4, 12, -20, 6}, {54, 1.1, 0.4, 0.4},
};

} // namespace

void tuner(const Take& take) {
    const std::pair<const char*, Sound> sounds[] = {
        {"nothing", {{0, 0.5, 0, 0}}},
        {"tune", kTune},
        {"sharp", {{81, 1.0, 0, 0}, {86, 1.5, 21.3, 21.3}}},
        {"past-sharp", {{57, 0.8, 0, 0}, {57, 0.6, 0, 62}, {57, 1.5, 62, 62}}},
        {"past-flat", {{61, 0.8, 0, 0}, {61, 0.6, 0, -58}, {61, 1.5, -58, -58}}},
        {"stopped", {{40, 1.5, -7, -7}, {0, 0.8, 0, 0}}},
        {"moving", {{50, 1.0, 0, 0}, {50, 0.4, 0, 40}}},
    };
    for (const auto& [sound, tones] : sounds) {
        const std::unique_ptr<TunerEngine> engine = play(tones);
        for (const Look& look : looks()) {
            const Shown shown = show(look, *engine);
            take(std::string("tuner-") + sound + "-" + look.name, shown.view);
            shown.view.engine = nullptr;
        }
    }
}

std::string tunerClicks() {
    const std::unique_ptr<TunerEngine> engine = play({{45, 0.6, 2, 2}});
    std::string out;
    for (const Look& look : looks()) {
        const Shown shown = show(look, *engine);
        __block bool toggled = false;
        shown.view.onToggleScale = ^{ toggled = true; };
        out += std::string(look.name) + "\n" + clickMap(shown.view, ^{
                   const char c = toggled ? 'S' : '.';
                   toggled = false;
                   return c;
               });
        // What the editor asks the view for.
        out += "history: " + std::to_string([shown.view historySpanSeconds]) + " s\n";
        shown.view.engine = nullptr;
    }
    return out;
}

} // namespace pictures
