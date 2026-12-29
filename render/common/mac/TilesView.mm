//
//  TilesView.mm
//  kathos-render
//

#import "kathos/render/TilesView.h"

#import <QuartzCore/QuartzCore.h>

#include <cstdlib>
#include <deque>
#include <vector>

namespace {

void releasePixels(void *, const void *data, size_t) {
    std::free(const_cast<void *>(data));
}

// Opaque 0xFFRRGGBB, as the tiles are filled.
constexpr CGBitmapInfo kPixels = static_cast<CGBitmapInfo>(kCGImageAlphaNoneSkipFirst) | kCGBitmapByteOrder32Little;

} // namespace

@implementation KathosTilesView {
    CALayer *_strip;   // holds the tiles, and moves
    std::deque<CALayer *> _tiles;
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        CALayer *root = [CALayer layer];
        root.masksToBounds = YES;
        _strip = [CALayer layer];
        _strip.anchorPoint = CGPointZero;
        // Adding or removing a sublayer would otherwise cross-fade the whole
        // picture for a quarter second each time a tile starts.
        _strip.actions = @{ @"sublayers": [NSNull null], @"position": [NSNull null] };
        [root addSublayer:_strip];
        self.layer = root;
        self.wantsLayer = YES;
        // Views stopped clipping by default with the macOS 14 SDK, and the
        // view's setting overrides the layer's: older tiles would draw over
        // the labels beside or below the plot.
        if (@available(macOS 14.0, *)) self.clipsToBounds = YES;
    }
    return self;
}

- (NSView *)hitTest:(NSPoint)point { return nil; }

- (size_t)tileCount { return _tiles.size(); }

- (void)setFill:(CGColorRef)colour { self.layer.backgroundColor = colour; }

- (void)addTile {
    CALayer *layer = [CALayer layer];
    layer.anchorPoint = CGPointZero;
    layer.opaque = YES;
    layer.contentsGravity = kCAGravityResize;
    // Hard edges: two soft ones between two pixels would let the background
    // through as a line where tiles meet.
    layer.edgeAntialiasingMask = 0;
    layer.actions = @{ @"position": [NSNull null], @"bounds": [NSNull null], @"contents": [NSNull null],
                       @"onOrderIn": [NSNull null], @"onOrderOut": [NSNull null] };
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    [_strip addSublayer:layer];
    [CATransaction commit];
    _tiles.push_back(layer);
}

- (void)dropTiles:(size_t)count {
    for (; count > 0 && !_tiles.empty(); --count) {
        [_tiles.front() removeFromSuperlayer];
        _tiles.pop_front();
    }
}

- (void)clearTiles {
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    [self dropTiles:_tiles.size()];
    [CATransaction commit];
}

- (void)setTile:(size_t)index pixels:(uint32_t *)pixels width:(size_t)width height:(size_t)height space:(CGColorSpaceRef)space {
    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, pixels, width * height * sizeof(uint32_t), releasePixels);
    CGImageRef image = CGImageCreate(width, height, 8, 32, width * sizeof(uint32_t), space, kPixels, provider, NULL, false,
                                     kCGRenderingIntentDefault);
    CGDataProviderRelease(provider);
    _tiles[index].contents = (__bridge id)image;
    CGImageRelease(image);
}

- (CGPoint)shift { return _strip.position; }
- (void)setShift:(CGPoint)shift { _strip.position = shift; }

- (void)placeTile:(size_t)index at:(CGRect)frame { _tiles[index].frame = frame; }

@end

@implementation KathosTilesOverlayView {
    BOOL _flipped;
}

- (instancetype)initWithFrame:(NSRect)frame flipped:(BOOL)flipped {
    self = [super initWithFrame:frame];
    if (self) _flipped = flipped;
    return self;
}

- (BOOL)isFlipped { return _flipped; }
- (BOOL)isOpaque { return NO; }
- (NSView *)hitTest:(NSPoint)point { return nil; }
- (void)drawRect:(NSRect)dirtyRect {
    if (self.drawHandler) self.drawHandler();
}

@end

CGColorSpaceRef kathos::ui::createMatchedColours(uint32_t* entries, size_t count, CGColorSpaceRef space, NSWindow* window) {
    CGColorSpaceRef target = window.colorSpace.CGColorSpace;
    if (!target || CFEqual(target, space)) return CGColorSpaceRetain(space);

    // Draw them as a one-row image into a bitmap in the window's space: the same
    // conversion Core Animation would apply to every tile.
    std::vector<uint32_t> matched(count);
    CGContextRef ctx = CGBitmapContextCreate(matched.data(), count, 1, 8, count * sizeof(uint32_t), target, kPixels);
    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, entries, count * sizeof(uint32_t), NULL);
    CGImageRef image = provider ? CGImageCreate(count, 1, 8, 32, count * sizeof(uint32_t), space, kPixels, provider, NULL,
                                                false, kCGRenderingIntentDefault) : NULL;
    const bool ok = ctx && image;
    if (ok) {
        CGContextSetBlendMode(ctx, kCGBlendModeCopy);
        CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
        CGContextDrawImage(ctx, CGRectMake(0, 0, static_cast<CGFloat>(count), 1), image);
        for (size_t i = 0; i < count; ++i) entries[i] = matched[i] | 0xFF000000u;
    }
    if (image) CGImageRelease(image);
    if (provider) CGDataProviderRelease(provider);
    if (ctx) CGContextRelease(ctx);
    return CGColorSpaceRetain(ok ? target : space);
}
