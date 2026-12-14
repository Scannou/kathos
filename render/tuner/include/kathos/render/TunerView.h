//
//  TunerView.h
//  kathos-render
//
//  Kathos Tuner's picture: a needle on a +-50 cent arc with the note's name
//  inside it, a pitch history below (cents against time, with each note's
//  settled value), or either one alone. Draws what a TunerEngine holds; the
//  editor runs the engine. Objective-C++ only.
//

#pragma once

#import "kathos/render/AnimatedView.h"

#include <kathos/tuner/TunerEngine.h>
#include <kathos/tuner/TunerSettings.h>

NS_ASSUME_NONNULL_BEGIN

@interface KathosTunerView : KathosAnimatedView

// Apply display settings (the colors follow the appearance).
- (void)applySettings:(const kathos::tuner::TunerSettings &)settings;

// The engine whose readings are drawn. Owned by the caller, which clears it
// before the engine goes.
@property (nonatomic, nullable) const kathos::tuner::TunerEngine *engine;

// The engine has new readings: redraw them.
- (void)refresh;

// Seconds the history shows across its width: the History length setting,
// or what a Spectrogram it lines up with shows (timeAxisSource).
- (double)historySpanSeconds;

// The LINEAR / FINE tag on the needle was clicked.
@property (nonatomic, copy, nullable) void (^onToggleScale)(void);

@end

NS_ASSUME_NONNULL_END
