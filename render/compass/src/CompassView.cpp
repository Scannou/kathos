//
//  CompassView.cpp
//  kathos-render
//

#include "kathos/render/CompassView.h"

#include "kathos/render/CompassPicture.h"

namespace kathos::compass {

void CompassView::applySettings(const CompassSettings& settings) {
    _settings = settings.sanitized();
    _view.redraw();
}

// The rings and guides, which only change with the settings or the size.
void CompassView::drawStill(ui::Canvas& canvas, ui::Size size, bool dark) {
    compass::drawStill(canvas, {size, _settings, coloursFor(dark)});
}

// The spokes and the names.
void CompassView::drawLive(ui::Canvas& canvas, ui::Size size, bool dark) {
    if (_engine) compass::drawLive(canvas, {size, _settings, coloursFor(dark)}, *_engine);
}

} // namespace kathos::compass
