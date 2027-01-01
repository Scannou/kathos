//
//  MeterView.cpp
//  kathos-render (ported from foo_jl_levelmeter_mac LevelMeterView.mm)
//

#include "kathos/render/MeterView.h"

#include <algorithm>
#include <cmath>

namespace kathos::meter {

void MeterView::applySettings(const MeterSettings& settings) {
    const MeterSettings s = settings.sanitized();
    _light = displaySettings(s, false);
    _dark = displaySettings(s, true);
    _view.redraw();
}

void MeterView::showSnapshot(const Snapshot& snapshot) {
    // Mono and stereo sources lay the analog faces out differently, so the
    // still layers follow a change.
    const bool wasMono = mono();
    const bool looksDifferent = !looksLike(snapshot, _snapshot);
    _snapshot = snapshot;
    if (mono() != wasMono) _view.redrawStill();
    // In silence nothing moves.
    if (looksDifferent) _view.redrawLive();
}

// Whether both give the same picture: the time measured shows in whole seconds,
// if at all, and that audio came not at all.
bool MeterView::looksLike(const Snapshot& a, const Snapshot& b) const {
    if (_light.showElapsed && std::floor(a.measuredSeconds) != std::floor(b.measuredSeconds)) return false;
    Snapshot same = a;
    same.measuredSeconds = b.measuredSeconds;
    same.active = b.active;
    return same == b;
}

void MeterView::drawStill(ui::Canvas& canvas, ui::Size size, bool dark) {
    _picture.draw(canvas, size, displayFor(dark), _snapshot, Pass::Static);
}

void MeterView::drawLive(ui::Canvas& canvas, ui::Size size, bool dark) {
    _picture.draw(canvas, size, displayFor(dark), _snapshot, Pass::Live);
}

void MeterView::drawOverlay(ui::Canvas& canvas, ui::Size size, bool dark) {
    _picture.draw(canvas, size, displayFor(dark), _snapshot, Pass::Overlay);
}

bool MeterView::press(ui::Point at) {
    if (dragArea().contains(at)) {
        _takenAt = vertical() ? at.y : at.x;
        _takenSize = _picture.figuresSize();
        return true;
    }
    const HitArea area = _picture.hitTest(at);
    if (area == HitArea::None) return false;
    if (area != HitArea::Peaks && onResetLoudness) onResetLoudness();
    if (area != HitArea::Loudness && onResetPeaks) onResetPeaks();
    return true;
}

std::pair<double, double> MeterView::dragRange() const {
    const ui::Rect area = dragArea();
    const double middle = vertical() ? area.midY() : area.midX();
    // The figures are after it: larger ones put it further left, or up.
    return {middle - (_picture.maxFiguresSize() - _picture.figuresSize()), middle + (_picture.figuresSize() - _picture.minFiguresSize())};
}

void MeterView::drag(ui::Point at) {
    const double moved = _takenAt - (vertical() ? at.y : at.x);
    const double size = std::clamp(_takenSize + moved, _picture.minFiguresSize(), _picture.maxFiguresSize());
    if (std::lround(size) != std::lround(_picture.figuresSize()) && onFiguresSize) onFiguresSize(static_cast<int>(std::lround(size)));
}

void MeterView::hover(std::optional<ui::Point> at) {
    const bool over = at && _picture.historyArea().contains(*at);
    if (!over && !_overTrace) return;
    _overTrace = over;
    _picture.setMouse(over ? std::optional(at->x) : std::nullopt);
    _view.redrawLive();
}

} // namespace kathos::meter
