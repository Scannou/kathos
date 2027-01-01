//
//  TilesView.mm
//  kathos-render
//

#import "kathos/render/TilesView.h"

#import "kathos/render/ThemeColor.h"

#import <QuartzCore/QuartzCore.h>

#include <cmath>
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
    CALayer *_over;    // the numbers over them, and moves along
    std::deque<CALayer *> _tiles, _numbers;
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
        _over = [CALayer layer];
        _over.anchorPoint = CGPointZero;
        _over.actions = _strip.actions;
        [root addSublayer:_over];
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

- (void)addNumber:(const std::string &)text font:(const kathos::ui::Font &)font ink:(kathos::ui::Colour)ink
       background:(kathos::ui::Colour)background scale:(CGFloat)scale {
    const kathos::ui::Size size = kathos::ui::barNumberSize(text, font);
    const auto w = static_cast<size_t>(std::ceil(size.w * scale)), h = static_cast<size_t>(std::ceil(size.h * scale));
    CGColorSpaceRef space = kathos::ui::createThemeColorSpace();
    CGContextRef ctx = CGBitmapContextCreate(NULL, w, h, 8, 0, space,
                                             static_cast<CGBitmapInfo>(kCGImageAlphaPremultipliedFirst) | kCGBitmapByteOrder32Little);
    CGColorSpaceRelease(space);
    CALayer *layer = [CALayer layer];
    layer.anchorPoint = CGPointZero;
    layer.contentsScale = scale;
    layer.actions = @{ @"position": [NSNull null], @"bounds": [NSNull null], @"contents": [NSNull null],
                       @"onOrderIn": [NSNull null], @"onOrderOut": [NSNull null] };
    if (ctx) {
        // y grows downwards, as for the text.
        CGContextTranslateCTM(ctx, 0.0, static_cast<CGFloat>(h));
        CGContextScaleCTM(ctx, scale, -scale);
        [NSGraphicsContext saveGraphicsState];
        NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:ctx flipped:YES];
        {
            kathos::ui::Canvas canvas(ctx);
            kathos::ui::drawBarNumber(canvas, text, {}, font, ink, background);
        }
        [NSGraphicsContext restoreGraphicsState];
        layer.contents = CFBridgingRelease(CGBitmapContextCreateImage(ctx));
        CGContextRelease(ctx);
    }
    layer.bounds = CGRectMake(0.0, 0.0, static_cast<CGFloat>(w) / scale, static_cast<CGFloat>(h) / scale);
    [_over addSublayer:layer];
    _numbers.push_back(layer);
}

- (size_t)numberCount { return _numbers.size(); }

- (void)dropNumbers:(size_t)count {
    for (; count > 0 && !_numbers.empty(); --count) {
        [_numbers.front() removeFromSuperlayer];
        _numbers.pop_front();
    }
}

- (void)placeNumber:(size_t)index at:(CGPoint)corner { _numbers[index].position = corner; }
- (CGSize)numberSize:(size_t)index { return _numbers[index].bounds.size; }

- (CGPoint)shift { return _strip.position; }
- (void)setShift:(CGPoint)shift { _strip.position = _over.position = shift; }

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
