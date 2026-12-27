//
//  Spectrogram.mm
//  kathos-pictures
//

#include "Pictures.h"

#import <kathos/render/AnimatedView.h>
#include <kathos/render/SpectrogramView.h>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace kathos::spectrogram;

namespace pictures {

namespace {

struct Look {
    const char* name;
    NSSize size;
    bool dark;
    std::function<void(SpectrogramSettings&)> change;
    // The mouse button held there, as a fraction of the size; none when negative.
    double holdX = -1, holdY = -1;
    NSRect toolbar = NSZeroRect;
    double topDb = 1;   // where auto gain put the top; as set when positive
};

const std::vector<Look>& looks() {
    const auto horizontal = [](SpectrogramSettings& s) { s.orientation = OrientationHorizontal; };
    const auto map = [](int index) { return [=](SpectrogramSettings& s) { applyColormap(s, index); }; };
    static const std::vector<Look> all = {
        {"default", {600, 360}, true, [](SpectrogramSettings&) {}},
        {"light", {600, 360}, false, [](SpectrogramSettings&) {}},
        {"reversed", {600, 360}, true, [](SpectrogramSettings& s) { s.reverseScroll = true; }},
        {"horizontal", {500, 420}, true, horizontal},
        {"horizontal-reversed", {503, 417}, false, [=](SpectrogramSettings& s) { horizontal(s); s.reverseScroll = true; }},
        {"theme-map", {600, 360}, true, map(kFirstThemeMap)},
        {"theme-map-light", {600, 360}, false, map(kFirstThemeMap + 4)},
        {"viridis", {600, 360}, true, map(3)},
        {"custom-map", {600, 360}, true, [](SpectrogramSettings& s) {
             s.colormap = kCustomMap;
             s.customColors[1] = 0xFF204080;
             s.customColors[2] = 0xFFFF2080;
         }},
        {"inside", {600, 360}, true, [](SpectrogramSettings& s) { s.freqLabelsInside = true; }},
        {"inside-horizontal", {500, 420}, false, [=](SpectrogramSettings& s) { horizontal(s); s.freqLabelsInside = true; }},
        {"linear", {600, 360}, true, [](SpectrogramSettings& s) { s.freqScale = SpectrogramEngine::ScaleLinear; s.gridOpacity = 100; }},
        {"bare", {600, 360}, true, [](SpectrogramSettings& s) { s.showFreqAxis = s.showLegend = false; s.gridOpacity = 0; }},
        {"large-text", {600, 360}, true, [](SpectrogramSettings& s) { s.freqFontSize = 16; s.dbFontSize = 14; s.rangeDb = 140; }},
        {"small-text", {700, 500}, false, [](SpectrogramSettings& s) { s.freqFontSize = 8; s.dbFontSize = 8; s.showDbUnit = false; }},
        {"auto-gain", {600, 360}, true, [](SpectrogramSettings& s) { s.autoGain = true; }, -1, -1, NSZeroRect, -17.3},
        {"auto-gain-toolbar", {600, 360}, true, [](SpectrogramSettings& s) { s.autoGain = true; }, -1, -1, {{380, 330}, {110, 26}}, -3},
        {"narrow", {190, 300}, true, [](SpectrogramSettings&) {}},
        {"small", {290, 70}, true, [](SpectrogramSettings&) {}},
        {"tiny", {30, 24}, true, [](SpectrogramSettings&) {}},
        {"see-through", {600, 360}, true, [](SpectrogramSettings& s) { s.dark = {0x80402010, 0x9000FF80}; }},
        {"hold", {600, 360}, true, [](SpectrogramSettings&) {}, 0.4, 0.5},
        {"hold-corner", {600, 360}, false, map(kFirstThemeMap), 0.95, 0.97},
        {"hold-horizontal", {500, 420}, true, horizontal, 0.7, 0.3},
    };
    return all;
}

} // namespace

void spectrogram(const Take& take) {
    // Columns drawn: none, a few, more than the plot holds.
    const std::pair<const char*, int> lengths[] = {{"empty", 0}, {"start", 77}, {"full", 1500}};
    for (const auto& [length, columns] : lengths) {
        for (const Look& look : looks()) {
            const NSRect frame = NSMakeRect(0, 0, look.size.width, look.size.height);
            SpectrogramView spectrogram({look.size.width, look.size.height});
            KathosAnimatedView* view = (__bridge KathosAnimatedView*)spectrogram.native();
            setDark(view, look.dark);
            SpectrogramSettings settings;
            look.change(settings);
            spectrogram.applySettings(settings);
            view.toolbarRect = look.toolbar;
            if (look.topDb <= 0) spectrogram.setTopDb(look.topDb);
            NSWindow* window = nil;
            if (look.holdX >= 0) {
                window = [[NSWindow alloc] initWithContentRect:frame
                                                     styleMask:NSWindowStyleMaskBorderless
                                                       backing:NSBackingStoreBuffered
                                                         defer:YES];
                window.releasedWhenClosed = NO;
                [window.contentView addSubview:view];
            }
            const int rows = spectrogram.plotRows();
            std::vector<float> levels(static_cast<size_t>(std::max(rows, 1)));
            for (int c = 0; c < columns; ++c) {
                for (size_t r = 0; r < levels.size(); ++r) {
                    const double y = static_cast<double>(r) / static_cast<double>(levels.size());
                    const double tone = std::exp(-std::pow((y - 0.5 - 0.2 * std::sin(c * 0.013)) * 40, 2));
                    levels[r] = static_cast<float>(std::clamp(tone + 0.4 * y * (0.5 + 0.5 * std::sin(c * 0.4)), 0.0, 1.0));
                }
                spectrogram.appendColumn(levels.data(), rows);
                if (c % 3 == 0) spectrogram.flush(0.2);
            }
            spectrogram.flush(columns ? 0.4 : 0.0);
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
            take(std::string("spectrogram-") + length + "-" + look.name, view);
        }
    }
}

} // namespace pictures
