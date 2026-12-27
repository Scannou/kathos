//
//  CompassView.h
//  kathos-render
//
//  Kathos Compass's picture (CompassPicture.h) in a view: draws what a
//  CompassEngine holds; the editor runs the engine. Plain C++.
//

#pragma once

#include "kathos/render/PictureView.h"

#include <kathos/compass/CompassEngine.h>
#include <kathos/compass/CompassSettings.h>

#include <cstdint>

namespace kathos::compass {

class CompassView final : private ui::LayeredPicture {
public:
    explicit CompassView(ui::Size size) : _view(*this, size, {}) {}

    // Apply display settings (the colors follow the appearance).
    void applySettings(const CompassSettings& settings);
    // The engine whose notes are drawn. Owned by the caller, which clears it
    // before the engine goes.
    void setEngine(const CompassEngine* engine) { _engine = engine; }
    // The engine has new levels: redraw them.
    void refresh() { _view.redrawLive(); }

    void* native() const { return _view.native(); }

private:
    void drawStill(ui::Canvas& canvas, ui::Size size, bool dark) override;
    void drawLive(ui::Canvas& canvas, ui::Size size, bool dark) override;
    const uint32_t* coloursFor(bool dark) const { return dark ? _settings.dark : _settings.light; }

    CompassSettings _settings;
    const CompassEngine* _engine = nullptr;
    ui::PictureView _view;
};

} // namespace kathos::compass
