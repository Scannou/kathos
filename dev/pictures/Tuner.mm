//
//  Tuner.mm
//  kathos-pictures
//

#include "Data.h"
#include "Pictures.h"

#import <kathos/render/AnimatedView.h>
#include <kathos/render/TunerView.h>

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
- (double)timeAxisDelay { return 0.0; }
@end

namespace pictures {

namespace {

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
    std::unique_ptr<TunerView> view;
    PicturesTimeAxis* axis;
    NSWindow* window;
};

Shown show(const Look& look, const TunerEngine& engine) {
    const NSRect frame = NSMakeRect(0, 0, look.size.width, look.size.height);
    Shown s{std::make_unique<TunerView>(kathos::ui::Size{look.size.width, look.size.height}), nil, nil};
    KathosAnimatedView* view = (__bridge KathosAnimatedView*)s.view->native();
    setDark(view, look.dark);
    TunerSettings settings;
    look.change(settings);
    s.view->applySettings(settings);
    view.toolbarRect = look.toolbar;
    s.view->setEngine(&engine);
    if (look.linkLeft >= 0) {
        s.window = [[NSWindow alloc] initWithContentRect:frame
                                               styleMask:NSWindowStyleMaskBorderless
                                                 backing:NSBackingStoreBuffered
                                                   defer:YES];
        s.window.releasedWhenClosed = NO;
        [s.window.contentView addSubview:view];
        s.axis = [[PicturesTimeAxis alloc] init];
        s.axis.plot = NSMakeRect(look.linkLeft, 10, look.size.width - look.linkLeft - look.linkRight, 50);
        view.timeAxisSource = s.axis;
    }
    // The history's range follows what the frame before showed.
    for (int i = 0; i < 2; ++i) {
        s.view->refresh();
        draw(view);
    }
    return s;
}

} // namespace

void tuner(const Take& take) {
    const std::pair<const char*, TunerSound> sounds[] = {
        {"nothing", {{0, 0.5, 0, 0}}},
        {"tune", tunerTune()},
        {"sharp", {{81, 1.0, 0, 0}, {86, 1.5, 21.3, 21.3}}},
        {"past-sharp", {{57, 0.8, 0, 0}, {57, 0.6, 0, 62}, {57, 1.5, 62, 62}}},
        {"past-flat", {{61, 0.8, 0, 0}, {61, 0.6, 0, -58}, {61, 1.5, -58, -58}}},
        {"stopped", {{40, 1.5, -7, -7}, {0, 0.8, 0, 0}}},
        {"moving", {{50, 1.0, 0, 0}, {50, 0.4, 0, 40}}},
    };
    for (const auto& [sound, tones] : sounds) {
        const std::unique_ptr<TunerEngine> engine = play(tones);
        for (const Look& look : looks()) {
            const Shown s = show(look, *engine);
            take(std::string("tuner-") + sound + "-" + look.name, shown(*s.view));
        }
    }

    // The bass line: slides, held notes and a wide leap.
    const auto bass = [](View view, int historySide = 0) {
        return [=](TunerSettings& s) {
            s.historyShows = static_cast<int>(HistoryShows::BassLine);
            s.view = static_cast<int>(view);
            s.historySide = historySide;
        };
    };
    const Look looks[] = {
        {"default", {420, 460}, true, bass(View::NeedleAndHistory)},
        {"history", {600, 260}, false, bass(View::History)},
        {"short", {500, 110}, true, bass(View::History)},
        {"flats", {820, 300}, true, [=](TunerSettings& s) { bass(View::NeedleAndHistory, 2)(s); s.accidentals = 1; s.textSize = 14; }},
        {"linked", {700, 460}, true, bass(View::NeedleAndHistory), 0, 80},
    };
    const std::pair<const char*, TunerSound> lines[] = {
        {"nothing", {{0, 0.5, 0, 0}}},
        {"slides", {{38, 0.8, 0, -700}, {31, 1.2, 0, 0}, {38, 0.4, 0, -700}, {31, 0.8, 0, 0}, {52, 0.5, 0, 0}, {28, 1.0, 0, 0}}},
    };
    for (const auto& [sound, tones] : lines) {
        const std::unique_ptr<TunerEngine> engine = play(tones, true);
        for (const Look& look : looks) {
            const Shown s = show(look, *engine);
            take(std::string("tuner-bass-") + sound + "-" + look.name, shown(*s.view));
        }
    }
}

std::string tunerClicks() {
    const std::unique_ptr<TunerEngine> engine = play({{45, 0.6, 2, 2}});
    std::string out;
    for (const Look& look : looks()) {
        const Shown s = show(look, *engine);
        __block bool toggled = false;
        bool* hit = &toggled;
        s.view->onToggleScale = [hit] { *hit = true; };
        out += std::string(look.name) + "\n" + clickMap(shown(*s.view), ^{
                   const char c = toggled ? 'S' : '.';
                   toggled = false;
                   return c;
               });
        // What the editor asks the view for.
        out += "history: " + std::to_string(s.view->historySeconds()) + " s\n";
    }
    return out;
}

} // namespace pictures
