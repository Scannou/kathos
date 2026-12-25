//
//  SpectrumView.h
//  kathos-render (ported from foo_jl_spectrum_mac SpectrumView.h)
//
//  Draws the spectrum as bars or a curve, with the shadow layer, peak caps
//  or line, dB guides and frequency labels. Hover to read the frequency,
//  note and level under the cursor. The curves and bars go to the GPU
//  (SpectrumGpu), the rest is Core Graphics and only drawn when it changes;
//  without Metal everything is Core Graphics. Objective-C++ only.
//

#pragma once

#import "kathos/render/AnimatedView.h"

#include <kathos/spectrum/SpectrumSettings.h>

NS_ASSUME_NONNULL_BEGIN

@interface KathosSpectrumView : KathosAnimatedView

// Apply display settings (colors, style, layout, axis range).
- (void)applySettings:(const kathos::spectrum::SpectrumSettings &)settings;

// Width right of the plot: the dB scale (horizontal) or the frequency
// labels (vertical), when shown.
- (CGFloat)plotInsetRight;

// Bar count that follows the view size: in Curve mode one curve point per
// kCurvePointPitch points along the frequency axis, otherwise ("Auto" bars)
// one bar per kAutoBarPitch points.
- (NSInteger)autoBarCount;

// Level at the top of the plot while auto gain moves it (the settings' Top
// otherwise). Redraws.
- (void)setTopDb:(double)topDb;

// Sample rate of the audio shown. The analyzer stops at half of it, and so do
// the frequency grid, labels and readout.
- (void)setSampleRate:(double)rate;

// LED segments still glowing after the level left them: the view needs
// frames (new bars or not) until this turns false.
- (BOOL)isGlowing;

// A plain click on the view (the peak line starts again from there).
@property (nonatomic, copy, nullable) void (^onClick)(void);

// Latest bar levels, shadow fill, peak positions and, in Mid + side mode,
// the side channel (NULL otherwise); each 0..1 with `count` entries.
// Redraws.
- (void)setBars:(const float *)bars
         shadow:(const float *)shadow
          peaks:(const float *)peaks
           side:(const float * _Nullable)side
          count:(NSInteger)count;

@end

NS_ASSUME_NONNULL_END
