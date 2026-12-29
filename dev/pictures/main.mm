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
//  kathos-pictures bench [name]    CPU instructions per frame of what a view
//                              draws again every frame, for the cases whose
//                              names start with `name`
//  kathos-pictures samples <folder>    the pictures kathos-samples draws on
//                              Windows, to compare the two canvases
//

#include "Pictures.h"
#include "Samples.h"

#include <libproc.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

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
    constexpr int kRounds = 5, kFrames = 100;
    // The first view over the still one is the one that moves; without any the
    // view draws it all.
    NSView* live = view.subviews.count ? view.subviews.firstObject : view;
    NSBitmapImageRep* rep = bitmapFor(view, 2);
    uint64_t least = UINT64_MAX;
    for (int round = 0; round < kRounds; ++round) {
        const uint64_t before = instructions();
        for (int i = 0; i < kFrames; ++i) {
            @autoreleasepool {
                [live cacheDisplayInRect:live.bounds toBitmapImageRep:rep];
            }
        }
        least = std::min(least, instructions() - before);
    }
    return static_cast<double>(least) / kFrames;
}

bool saveSample(const pictures::Sample& sample, int scale, const std::string& path) {
    NSView* sized = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, sample.size.w, sample.size.h)];
    NSBitmapImageRep* rep = bitmapFor(sized, scale);
    if (!rep) return false;
    CGContextRef bitmap = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep].CGContext;
    if (!sample.up) {
        CGContextTranslateCTM(bitmap, 0, sample.size.h);
        CGContextScaleCTM(bitmap, 1, -1);
    }
    NSGraphicsContext* context = [NSGraphicsContext graphicsContextWithCGContext:bitmap flipped:!sample.up];
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext = context;
    {
        kathos::ui::Canvas canvas(bitmap);
        sample.draw(canvas);
    }
    [context flushGraphics];
    [NSGraphicsContext restoreGraphicsState];
    NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    return [png writeToFile:@(path.c_str()) atomically:NO];
}

void everyPicture(const pictures::Take& take) {
    pictures::compass(take);
    pictures::meter(take);
    pictures::tuner(take);
    pictures::scope(take);
    pictures::spectrum(take);
    pictures::spectrogram(take);
    pictures::waveform(take);
}

} // namespace

void pictures::draw(NSView* view) {
    [view cacheDisplayInRect:view.bounds toBitmapImageRep:bitmapFor(view, 1)];
}

std::string pictures::clickMap(NSView* view, char (^hit)(void)) {
    if (!view.window) {
        NSWindow* window = [[NSWindow alloc] initWithContentRect:view.frame
                                                       styleMask:NSWindowStyleMaskBorderless
                                                         backing:NSBackingStoreBuffered
                                                           defer:YES];
        window.releasedWhenClosed = NO;
        [window.contentView addSubview:view];
    }
    std::string map;
    for (CGFloat y = 1; y < view.bounds.size.height; y += 6) {
        for (CGFloat x = 1; x < view.bounds.size.width; x += 6) {
            [view mouseDown:[NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                               location:[view convertPoint:NSMakePoint(x, y) toView:nil]
                                          modifierFlags:0
                                              timestamp:0
                                           windowNumber:view.window.windowNumber
                                                context:nil
                                            eventNumber:0
                                             clickCount:1
                                               pressure:1]];
            map += hit();
        }
        map += "\n";
    }
    return map;
}

int main(int argc, const char* argv[]) {
    @autoreleasepool {
        std::string out = argc > 1 ? argv[1] : "";
        const bool bench = out == "bench", samples = out == "samples";
        if (samples) out = argc > 2 ? argv[2] : "";
        if (out.empty() || argc > (bench || samples ? 3 : 2)) {
            std::fprintf(stderr, "usage: kathos-pictures <folder> | bench [name] | samples <folder>\n");
            return 2;
        }
        [NSApplication sharedApplication];
        // A Metal layer cannot be captured.
        setenv("KATHOS_SCOPE_CPU", "1", 1);
        setenv("KATHOS_ANALYZER_CPU", "1", 1);
        if (bench) {
            const std::string only = argc > 2 ? argv[2] : "";
            everyPicture([&](const std::string& name, NSView* view) {
                if (name.rfind(only, 0) != 0) return;
                std::printf("%-36s %8.0f k\n", name.c_str(), instructionsPerFrame(view) / 1000.0);
            });
            return 0;
        }

        [NSFileManager.defaultManager createDirectoryAtPath:@(out.c_str())
                                withIntermediateDirectories:YES
                                                 attributes:nil
                                                      error:nil];
        int failed = 0, count = 0;
        const auto wrote = [&](bool ok, const std::string& path) {
            ++count;
            if (ok) return;
            ++failed;
            std::fprintf(stderr, "cannot write %s\n", path.c_str());
        };
        if (samples) {
            pictures::samples([&](const pictures::Sample& sample) {
                for (int scale : {1, 2}) {
                    const std::string path = out + "/" + sample.name + "@" + std::to_string(scale) + "x.png";
                    wrote(saveSample(sample, scale, path), path);
                }
            });
            std::printf("%d files in %s\n", count - failed, out.c_str());
            return failed ? 1 : 0;
        }
        everyPicture([&](const std::string& name, NSView* view) {
            for (int scale : {1, 2}) {
                const std::string path = out + "/" + name + "@" + std::to_string(scale) + "x.png";
                wrote(save(view, scale, path), path);
            }
        });
        const auto saveClicks = [&](const char* name, const std::string& map) {
            const std::string path = out + "/" + name + "-clicks.txt";
            wrote([@(map.c_str()) writeToFile:@(path.c_str()) atomically:NO encoding:NSUTF8StringEncoding error:nil], path);
        };
        saveClicks("meter", pictures::meterClicks());
        saveClicks("tuner", pictures::tunerClicks());
        std::printf("%d files in %s\n", count - failed, out.c_str());
        return failed ? 1 : 0;
    }
}
