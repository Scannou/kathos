//
//  CompassPicture.h
//  kathos-render
//
//  Kathos Compass's picture: the twelve notes round a wheel, each a spoke
//  from the middle as long as the note is loud, tilted inside its slot by
//  how many cents it is off the tempered note. In two parts, for a view to
//  keep the first while the second moves. Plain C++, the same on every system.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <kathos/compass/CompassEngine.h>
#include <kathos/compass/CompassSettings.h>

#include <cstdint>

namespace kathos::compass {

// `colours`: the settings' light or dark ones (kColorCount).
struct CompassPicture {
    ui::Size size;
    const CompassSettings& settings;
    const uint32_t* colours;
};

// The background, the rings and the guides, which only change with the
// settings or the size.
void drawStill(ui::Canvas& canvas, const CompassPicture& picture);
// Over it, what the engine holds: the spokes, the names and the middle.
void drawLive(ui::Canvas& canvas, const CompassPicture& picture, const CompassEngine& engine);

} // namespace kathos::compass
