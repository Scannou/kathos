//
//  TilesView.h
//  kathos-render
//
//  The plot of a scrolling picture on the Mac (Kathos Spectrogram, Kathos
//  Waveform): a row of images that Core Animation moves, so that a frame uploads
//  only the newest of them.
//

#pragma once

#import <Cocoa/Cocoa.h>

#include "kathos/render/BarMarks.h"
#include "kathos/render/ObjCNames.h"

#include <cstddef>
#include <cstdint>
#include <string>

NS_ASSUME_NONNULL_BEGIN

// Hosts the tiles' layers, counted from the oldest. Leaves the mouse to the
// views below.
@interface KathosTilesView : NSView
@property (nonatomic, readonly) size_t tileCount;
// Behind the tiles, where there are none yet.
- (void)setFill:(CGColorRef)colour;

// A tile after the others, without an image.
- (void)addTile;
- (void)dropTiles:(size_t)count;
- (void)clearTiles;
// `pixels`: width * height of 0xFFRRGGBB in `space` from the top left, from
// malloc; the view frees them.
- (void)setTile:(size_t)index pixels:(uint32_t *)pixels width:(size_t)width height:(size_t)height space:(CGColorSpaceRef)space;
- (void)placeTile:(size_t)index at:(CGRect)frame;
// Numbers over the tiles that move along with them, counted from the oldest.
- (void)addNumber:(const std::string &)text font:(const kathos::ui::Font &)font ink:(kathos::ui::Colour)ink
       background:(kathos::ui::Colour)background scale:(CGFloat)scale;
- (void)dropNumbers:(size_t)count;
@property (nonatomic, readonly) size_t numberCount;
// Its lower left corner, as tiles are placed.
- (void)placeNumber:(size_t)index at:(CGPoint)corner;
- (CGSize)numberSize:(size_t)index;
// Moves every tile by that much from where it was placed, at the cost of one:
// a frame that scrolls places only the tile that is new.
@property (nonatomic) CGPoint shift;
@end

// A transparent view over the tiles that draws what lies over the picture.
@interface KathosTilesOverlayView : NSView
- (instancetype)initWithFrame:(NSRect)frame flipped:(BOOL)flipped;
@property (nonatomic, copy, nullable) void (^drawHandler)(void);
@end

namespace kathos::ui {

// The colours `entries` (0xFFRRGGBB in `space`) as the window's colour space has
// them. A tile in any other space is converted by Core Animation, on the main
// thread, every time it is uploaded. Returns the space they are in now, `space`
// itself without a window; the caller releases it.
CGColorSpaceRef createMatchedColours(uint32_t* entries, size_t count, CGColorSpaceRef space, NSWindow* _Nullable window)
    CF_RETURNS_RETAINED;

} // namespace kathos::ui

NS_ASSUME_NONNULL_END
