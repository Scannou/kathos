//
//  main.mm
//  kathos-pictures
//
//  Draws the analyzers' views off screen from fixed audio and saves a PNG per
//  case, for showing that a change of the drawing code leaves the pictures as
//  they were. Unlike kathos-snapshot, which plays in real time, two runs of
//  one build give the same files, whatever the audio:
//
//  kathos-pictures <folder>    before the change, and again after it into
//                              another folder; then: diff -rq <before> <after>
//  kathos-pictures bench       CPU instructions per frame of what a view draws
//                              again every frame (its views over the still one)
//

#import <Cocoa/Cocoa.h>

#import <kathos/render/CompassView.h>

#include <kathos/pitch/Notes.h>

#include <libproc.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr double kSampleRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

// What is done with a view that is ready to be drawn.
using Take = std::function<void(const std::string& name, NSView* view)>;

// `view` with the views over it, at `scale` pixels per point; nil if it
// cannot be drawn.
NSBitmapImageRep* bitmapFor(NSView* view, int scale) {
    const NSSize size = view.bounds.size;
    NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr
                                                                    pixelsWide:static_cast<NSInteger>(size.width) * scale
                                                                    pixelsHigh:static_cast<NSInteger>(size.height) * scale
                                                                 bitsPerSample:8
                                                               samplesPerPixel:4
                                                                      hasAlpha:YES
                                                                      isPlanar:NO
                                                                colorSpaceName:NSCalibratedRGBColorSpace
                                                                   bytesPerRow:0
                                                                  bitsPerPixel:0];
    rep = [rep bitmapImageRepByRetaggingWithColorSpace:[NSColorSpace displayP3ColorSpace]];
    rep.size = size;
    return rep;
}

bool save(NSView* view, int scale, const std::string& path) {
    NSBitmapImageRep* rep = bitmapFor(view, scale);
    if (!rep) return false;
    [view cacheDisplayInRect:view.bounds toBitmapImageRep:rep];
    NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    return [png writeToFile:@(path.c_str()) atomically:NO];
}

uint64_t instructions() {
    rusage_info_v4 info{};
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t*>(&info)) != 0) return 0;
    return info.ri_instructions;
}

// The least of a few rounds: what else the process does only adds to it.
double instructionsPerFrame(NSView* view) {
    constexpr int kRounds = 7, kFrames = 300;
    NSBitmapImageRep* rep = bitmapFor(view, 2);
    uint64_t least = UINT64_MAX;
    for (int round = 0; round < kRounds; ++round) {
        const uint64_t before = instructions();
        for (int i = 0; i < kFrames; ++i) {
            @autoreleasepool {
                for (NSView* live in view.subviews) [live cacheDisplayInRect:live.bounds toBitmapImageRep:rep];
            }
        }
        least = std::min(least, instructions() - before);
    }
    return static_cast<double>(least) / kFrames;
}

void setDark(NSView* view, bool dark) {
    view.appearance = [NSAppearance appearanceNamed:dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
}

#pragma mark - Kathos Compass

struct Note {
    double midi;        // 60.2: 20 cents over C
    double amplitude;
};

// `seconds` of the notes, each with harmonics, through the engine.
void play(kathos::compass::CompassEngine& engine, const std::vector<Note>& notes, double seconds) {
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

void compassPictures(const Take& take) {
    using namespace kathos::compass;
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

} // namespace

int main(int argc, const char* argv[]) {
    @autoreleasepool {
        if (argc != 2) {
            std::fprintf(stderr, "usage: kathos-pictures <folder> | bench\n");
            return 2;
        }
        [NSApplication sharedApplication];
        const std::string out = argv[1];
        int failed = 0, count = 0;
        if (out == "bench") {
            compassPictures([](const std::string& name, NSView* view) {
                std::printf("%-32s %8.0f k\n", name.c_str(), instructionsPerFrame(view) / 1000.0);
            });
            return 0;
        }
        [NSFileManager.defaultManager createDirectoryAtPath:@(out.c_str())
                                withIntermediateDirectories:YES
                                                 attributes:nil
                                                      error:nil];
        compassPictures([&](const std::string& name, NSView* view) {
            for (int scale : {1, 2}) {
                const std::string path = out + "/" + name + "@" + std::to_string(scale) + "x.png";
                ++count;
                if (!save(view, scale, path)) {
                    std::fprintf(stderr, "cannot write %s\n", path.c_str());
                    ++failed;
                }
            }
        });
        std::printf("%d pictures in %s\n", count - failed, out.c_str());
        return failed ? 1 : 0;
    }
}
