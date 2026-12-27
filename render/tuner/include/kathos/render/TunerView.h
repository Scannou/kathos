//
//  TunerView.h
//  kathos-render
//
//  Kathos Tuner's picture (TunerPicture.h) in a view: draws what a TunerEngine
//  holds; the editor runs the engine. Plain C++.
//

#pragma once

#include "kathos/render/PictureView.h"
#include "kathos/render/TunerPicture.h"

#include <kathos/tuner/TunerEngine.h>
#include <kathos/tuner/TunerSettings.h>

#include <functional>
#include <optional>

namespace kathos::tuner {

class TunerView final : private ui::LayeredPicture {
public:
    explicit TunerView(ui::Size size) : _view(*this, size, {.mouse = ui::PictureView::Mouse::Clicks}) {}

    // Apply display settings (the colors follow the appearance).
    void applySettings(const TunerSettings& settings);
    // The engine whose readings are drawn. Owned by the caller, which clears
    // it before the engine goes.
    void setEngine(const TunerEngine* engine) { _engine = engine; }
    // The engine has new readings: redraw them.
    void refresh();
    // Seconds the history shows across its width: the History length setting,
    // or what a Spectrogram it lines up with shows.
    double historySeconds() const;

    // The LINEAR / FINE tag on the needle was clicked.
    std::function<void()> onToggleScale;

    void* native() const { return _view.native(); }

private:
    // The scales, grid and labels; the needle, the note and the line.
    void drawStill(ui::Canvas& canvas, ui::Size size, bool dark) override;
    void drawLive(ui::Canvas& canvas, ui::Size size, bool dark) override;
    bool press(ui::Point at) override;
    TunerPicture::Frame frame(ui::Size size, bool dark) const;

    TunerSettings _settings;
    TunerPicture _picture;
    const TunerEngine* _engine = nullptr;
    std::optional<ui::TimeAxis> _lastAxis;   // the lined-up Spectrogram's, as last drawn
    ui::PictureView _view;
};

} // namespace kathos::tuner
