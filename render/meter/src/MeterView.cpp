//
//  MeterView.cpp
//  kathos-render (ported from foo_jl_levelmeter_mac LevelMeterView.mm)
//

#include "kathos/render/MeterView.h"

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
    _snapshot = snapshot;
    if (mono() != wasMono) _view.redrawStill();
    _view.redrawLive();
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
    const HitArea area = _picture.hitTest(at);
    if (area == HitArea::None) return false;
    if (area != HitArea::Peaks && onResetLoudness) onResetLoudness();
    if (area != HitArea::Loudness && onResetPeaks) onResetPeaks();
    return true;
}

} // namespace kathos::meter
