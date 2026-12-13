//
//  CompassView.h
//  kathos-render
//
//  Kathos Compass's picture: the twelve notes round a wheel, each a spoke
//  from the middle as long as the note is loud, tilted inside its slot by
//  how many cents it is off the tempered note. Draws what a CompassEngine
//  holds; the editor runs the engine. Objective-C++ only.
//

#pragma once

#import "kathos/render/AnimatedView.h"

#include <kathos/compass/CompassEngine.h>
#include <kathos/compass/CompassSettings.h>

NS_ASSUME_NONNULL_BEGIN

@interface KathosCompassView : KathosAnimatedView

// Apply display settings (the colors follow the appearance).
- (void)applySettings:(const kathos::compass::CompassSettings &)settings;

// The engine whose notes are drawn. Owned by the caller, which clears it
// before the engine goes.
@property (nonatomic, nullable) const kathos::compass::CompassEngine *engine;

// The engine has new levels: redraw them.
- (void)refresh;

@end

NS_ASSUME_NONNULL_END
