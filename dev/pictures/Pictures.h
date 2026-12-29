//
//  Pictures.h
//  kathos-pictures
//
//  The cases, one function per analyzer (Compass.mm, Meter.mm, ...). Each makes its
//  view, sets it up and hands it over, ready to be drawn.
//

#pragma once

#import <Cocoa/Cocoa.h>

#include <functional>
#include <string>

namespace pictures {

using Take = std::function<void(const std::string& name, NSView* view)>;

void compass(const Take& take);
void meter(const Take& take);
void tuner(const Take& take);
void scope(const Take& take);
void spectrum(const Take& take);
void spectrogram(const Take& take);
void waveform(const Take& take);

// What a click does at each place of an analyzer's views, as text.
std::string meterClicks();
std::string tunerClicks();

// Draw the view once and drop the picture: some views remember what they drew.
void draw(NSView* view);
// The view as rows of characters, one per 6 points, from `hit`, called after a
// click there. The view must be drawn before.
std::string clickMap(NSView* view, char (^hit)(void));

// The system's view of an analyzer's.
template <class View>
NSView* shown(const View& view) {
    return (__bridge NSView*)view.native();
}

inline void setDark(NSView* view, bool dark) {
    view.appearance = [NSAppearance appearanceNamed:dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
}

} // namespace pictures
