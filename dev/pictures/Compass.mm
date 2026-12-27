//
//  Compass.mm
//  kathos-pictures
//

#include "Pictures.h"

#import <kathos/render/CompassView.h>

#include <cmath>
#include <utility>
#include <vector>

using namespace kathos::compass;

namespace pictures {

namespace {

constexpr double kSampleRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

struct Note {
    double midi;        // 60.2: 20 cents over C
    double amplitude;
};

// `seconds` of the notes, each with harmonics, through the engine.
void play(CompassEngine& engine, const std::vector<Note>& notes, double seconds) {
    const size_t frames = static_cast<size_t>(seconds * kSampleRate);
    std::vector<float> lr(frames * 2);
    for (size_t i = 0; i < frames; ++i) {
        const double t = static_cast<double>(i) / kSampleRate;
        double v = 0.0;
        for (const Note& n : notes) {
            const double hz = 440.0 * std::pow(2.0, (n.midi - 69.0) / 12.0);
            for (int k = 1; k <= 5; ++k) v += n.amplitude / k * std::sin(2.0 * kPi * hz * k * t);
        }
        lr[2 * i] = lr[2 * i + 1] = static_cast<float>(v);
    }
    engine.process(lr.data(), frames);
}

} // namespace

void compass(const Take& take) {
    const std::pair<const char*, std::vector<Note>> sounds[] = {
        {"silence", {}},
        {"am7", {{57.03, 0.12}, {60.12, 0.1}, {63.95, 0.08}, {67.0, 0.05}}},
        {"bm7b5", {{47.0, 0.1}, {62.0, 0.1}, {65.0, 0.1}, {69.0, 0.1}}},
        {"c-over-e", {{52.0, 0.15}, {60.0, 0.1}, {67.0, 0.1}}},
        {"one-note", {{66.18, 0.2}}},
        {"cluster", {{60.0, 0.1}, {61.3, 0.05}, {62.0, 0.03}, {63.2, 0.02}, {66.0, 0.012}}},
    };
    struct Look {
        const char* name;
        NSSize size;
        bool dark;
        std::function<void(CompassSettings&)> change;
    };
    const Look looks[] = {
        {"default", {420, 460}, true, [](CompassSettings&) {}},
        {"light", {420, 460}, false, [](CompassSettings&) {}},
        {"fifths-flats", {420, 460}, true, [](CompassSettings& s) { s.order = 1; s.accidentals = 1; }},
        {"loudest", {421, 333}, true, [](CompassSettings& s) { s.centre = 1; s.leanCents = 50; }},
        {"plain", {300, 300}, false, [](CompassSettings& s) { s.centre = 2; s.outline = false; s.leanCents = 0; }},
        {"large-text", {240, 260}, true, [](CompassSettings& s) { s.centre = 1; s.textSize = 14; }},
        {"shrunk-text", {330, 330}, true, [](CompassSettings& s) { s.centre = 1; s.textSize = 14; }},
        {"small", {120, 120}, true, [](CompassSettings&) {}},
        {"tiny", {60, 60}, true, [](CompassSettings&) {}},
        {"wide", {1400, 900}, true, [](CompassSettings& s) { s.rangeDb = 60; s.gateDb = -90; }},
        {"see-through", {420, 460}, true, [](CompassSettings& s) { s.dark[ColorBackground] = 0x80402010; s.dark[ColorNotes] = 0xA0FF8000; }},
    };
    for (const auto& [sound, notes] : sounds) {
        for (const Look& look : looks) {
            CompassSettings settings;
            settings.focus = static_cast<int>(Focus::Off);
            look.change(settings);
            CompassEngine engine;
            engine.configure(engineSettings(settings), kSampleRate);
            if (!notes.empty()) play(engine, notes, 1.5);

            KathosCompassView* view =
                [[KathosCompassView alloc] initWithFrame:NSMakeRect(0, 0, look.size.width, look.size.height)];
            setDark(view, look.dark);
            [view applySettings:settings];
            view.engine = &engine;
            [view refresh];
            take(std::string("compass-") + sound + "-" + look.name, view);
            view.engine = nullptr;
        }
    }
}

} // namespace pictures
