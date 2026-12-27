//
//  Meter.mm
//  kathos-pictures
//

#include "Data.h"
#include "Pictures.h"

#include <kathos/render/MeterView.h>

#include <memory>
#include <utility>
#include <vector>

using namespace kathos::meter;

namespace pictures {

namespace {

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

std::unique_ptr<MeterView> viewFor(const Look& look, const Snapshot& snapshot) {
    auto view = std::make_unique<MeterView>(kathos::ui::Size{look.size.width, look.size.height});
    setDark(shown(*view), look.dark);
    MeterSettings settings;
    look.change(settings);
    view->applySettings(settings);
    view->showSnapshot(snapshot);
    return view;
}

} // namespace

void meter(const Take& take) {
    const std::pair<const char*, Snapshot> readings[] = {
        {"rest", Snapshot()}, {"music", musicReadings()}, {"over", overReadings()}, {"quiet", quietReadings()}, {"mono", monoReadings()},
    };
    for (const auto& [sound, snapshot] : readings) {
        for (const Look& look : looks()) {
            const std::unique_ptr<MeterView> view = viewFor(look, snapshot);
            take(std::string("meter-") + sound + "-" + look.name, shown(*view));
        }
    }
}

std::string meterClicks() {
    std::string out;
    for (const Look& look : looks()) {
        const std::unique_ptr<MeterView> view = viewFor(look, musicReadings());
        draw(shown(*view));   // the view finds out where things are when it draws
        __block int hit = 0;   // 1: the peaks, 2: the loudness, 3: both
        int* hits = &hit;
        view->onResetPeaks = [hits] { *hits |= 1; };
        view->onResetLoudness = [hits] { *hits |= 2; };
        out += std::string(look.name) + "\n" + clickMap(shown(*view), ^{
                   const char c = ".PLB"[hit];
                   hit = 0;
                   return c;
               });
    }
    return out;
}

} // namespace pictures
