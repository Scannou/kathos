//
//  AnimatedView.h
//  kathos-render
//
//  NSView base class that calls `onFrame` once per display refresh while it
//  is on screen: a CADisplayLink on macOS 14+, a 60 Hz timer before that.
//  Frames stop while the view has no window, is hidden, or its window is
//  fully covered, so an editor nobody looks at costs nothing.
//

#pragma once

#import <Cocoa/Cocoa.h>

#include "kathos/render/ObjCNames.h"
#include "kathos/render/TimeAxis.h"

#include <optional>
#include <utility>

NS_ASSUME_NONNULL_BEGIN

// Plots stacked in one column of Kathos Suite end at the same x: each member
// says how much room its labels need right of its plot, and every member
// leaves the most any of them needs (the rest of its room stays empty, right
// of its labels).
@interface KathosRightEdgeGroup : NSObject
// `member` needs `natural` points right of its plot; returns what the group
// needs. When that changes, the other members are told to lay out again.
- (CGFloat)member:(NSView *)member needs:(CGFloat)natural;
- (void)removeMember:(NSView *)member;
@end

// A plot whose time runs sideways at a steady speed, newest at the right
// (Kathos Spectrogram scrolling sideways), for another panel to line its
// own time axis up with.
@protocol KathosTimeAxisSource <NSObject>
// The plot, in window coordinates; NSZeroRect while time does not run
// sideways towards the right.
- (NSRect)timeAxisPlotInWindow;
// Points the picture moves per second.
- (double)timeAxisPointsPerSecond;
// See TimeAxis::delay.
- (double)timeAxisDelay;
@end

@interface KathosAnimatedView : NSView

// Called on the main thread with the frame's timestamp in seconds
// (CACurrentMediaTime clock).
@property (nonatomic, copy, nullable) void (^onFrame)(double timestamp);

// Stop the frame callbacks for good (call before releasing the view).
- (void)stopAnimating;

// The view's effective appearance is a dark one.
- (BOOL)isDarkAppearance;

// Where the editor's hover toolbar covers this view, in this view's
// coordinates; NSZeroRect while the toolbar is hidden. Set by the editor
// root view. What the view draws in its top-right corner (the AUTO tag)
// moves left of it. Setting a new rect redraws the view and its subviews.
@property (nonatomic) NSRect toolbarRect;

// A divider inside the view (Kathos Meter's, before its figures), for Kathos
// Suite to move along with those between its panels: where it can be taken, in
// this view's coordinates, NSZeroRect without one; whether it moves up and down;
// and how far its middle can go. Then take it, and move its middle there.
- (NSRect)innerDivider;
- (BOOL)innerDividerMovesUpDown;
- (std::pair<double, double>)innerDividerRange;
- (void)takeInnerDivider;
- (void)moveInnerDividerTo:(CGFloat)position;
// One of these has changed.
@property (nonatomic, copy, nullable) void (^onInnerDividerChange)(void);

// The column this view's plot lines up with (set by Kathos Suite); nil on
// its own.
@property (nonatomic, strong, nullable) KathosRightEdgeGroup *rightEdgeGroup;
// Room to leave right of the plot when the view itself needs `natural`.
- (CGFloat)rightInsetForNatural:(CGFloat)natural;
// The group's room changed: lay out again. Default: redraw.
- (void)rightEdgeGroupChanged;

// A plot above or below whose time axis this view's own lines up with (set
// by Kathos Suite); nil on its own.
@property (nonatomic, weak, nullable) id<KathosTimeAxisSource> timeAxisSource;
// That axis in this view's coordinates, while there is one to line up with.
- (std::optional<kathos::ui::TimeAxis>)timeAxis;

@end

NS_ASSUME_NONNULL_END
