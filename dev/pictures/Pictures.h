//
//  Pictures.h
//  kathos-pictures
//
//  The cases, one function per analyzer (Compass.mm, Meter.mm). Each makes its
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
// What a click does at each place of the Meter, as text.
std::string meterClicks();

inline void setDark(NSView* view, bool dark) {
    view.appearance = [NSAppearance appearanceNamed:dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
}

} // namespace pictures
