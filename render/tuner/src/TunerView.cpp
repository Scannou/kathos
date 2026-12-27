//
//  TunerView.cpp
//  kathos-render
//

#include "kathos/render/TunerView.h"

namespace kathos::tuner {

void TunerView::applySettings(const TunerSettings& settings) {
    _settings = settings.sanitized();
    _view.redraw();
}

void TunerView::refresh() {
    // A Spectrogram lined up with moved, resized or changed speed: the scale
    // and grid follow.
    const std::optional<ui::TimeAxis> axis = _view.timeAxis();
    if (axis != _lastAxis) {
        _lastAxis = axis;
        _view.redrawStill();
    }
    if (_engine && _picture.update(_settings, *_engine)) _view.redrawStill();
    _view.redrawLive();
}

double TunerView::historySeconds() const {
    return _picture.historySeconds(frame(_view.size(), true));   // the same in every colour
}

TunerPicture::Frame TunerView::frame(ui::Size size, bool dark) const {
    return {size, _settings, dark ? _settings.dark : _settings.light, _view.timeAxis()};
}

void TunerView::drawStill(ui::Canvas& canvas, ui::Size size, bool dark) {
    _picture.drawStill(canvas, frame(size, dark));
}

void TunerView::drawLive(ui::Canvas& canvas, ui::Size size, bool dark) {
    if (_engine) _picture.drawLive(canvas, frame(size, dark), *_engine, _view.toolbar());
}

bool TunerView::press(ui::Point at) {
    if (!onToggleScale || !_picture.onScaleTag(at)) return false;
    onToggleScale();
    return true;
}

} // namespace kathos::tuner
