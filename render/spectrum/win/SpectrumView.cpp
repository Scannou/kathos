//
//  SpectrumView.cpp
//  kathos-render
//
//  SpectrumView on Windows: the grid and what lies over the levels are kept as
//  images, the levels are drawn between them through the canvas, which
//  Direct2D already gives to the graphics card.
//

#include "kathos/render/SpectrumView.h"

#include "kathos/render/ColourMix.h"
#include "kathos/render/SpectrumPicture.h"

#include <CachedLayer.h>

#include <chrono>
#include <optional>
#include <utility>

namespace kathos::spectrum {

namespace {

double seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

struct SpectrumView::Native final : ui::WindowContent {
    SpectrumPicture picture;
    Frame frame;
    ui::Rect toolbar;
    ui::CachedLayer still{true}, overlay{true};
    bool levelsChanged = true;
    std::function<void()> onClick;

    explicit Native(ui::Size size) {
        frame.size = size;
        picture.rightInset = [this](double natural) { return rightInset(natural); };
        picture.setSize(size);
        updateAppearance();
        picture.applySettings(SpectrumSettings{});
    }

    // The faintest of the system's label colours, as on the Mac.
    void updateAppearance() {
        picture.setAppearance(frame.dark, frame.dark ? ui::withAlpha(ui::kWhite, 0.25) : ui::withAlpha(ui::kBlack, 0.26));
    }

    // The settings, the size, the colours or the scale changed.
    void everything() {
        picture.layoutAgain();
        still.change();
        overlay.change();
        levelsChanged = true;
    }

    void setLevels(const float* bars, const float* shadow, const float* peaks, const float* side, size_t count) {
        switch (picture.setLevels(bars, shadow, peaks, side, count)) {
            case SpectrumPicture::Change::Everything: everything(); return;
            case SpectrumPicture::Change::Levels: levelsChanged = true; break;
            case SpectrumPicture::Change::Nothing: break;
        }
        // The readout follows the levels, and falls on without new ones.
        if (picture.hasMouse()) overlay.change();
    }

    // --- WindowContent ---

    void place(const Frame& wanted) override {
        if (wanted == frame) return;
        frame = wanted;
        picture.setSize(frame.size);
        updateAppearance();
        everything();
    }

    void setToolbar(const ui::Rect& box) override {
        // The picture's y grows upwards.
        const ui::Rect up = box.empty() ? ui::Rect{} : ui::Rect{box.x, frame.size.h - box.maxY(), box.w, box.h};
        if (up == toolbar) return;
        toolbar = up;
        overlay.change();
    }

    bool needsDrawing() const override { return levelsChanged || still.changed() || overlay.changed(); }

    void prepare(ui::WindowSurface& surface) override {
        still.update(surface, frame, [this](ui::Canvas& canvas) { picture.drawStill(canvas); });
        overlay.update(surface, frame, [this](ui::Canvas& canvas) { picture.drawOverlay(canvas, toolbar, seconds()); });
    }

    void draw(ui::WindowSurface& surface) override {
        still.show(surface);
        surface.canvas().setUp(true);
        {
            ui::Canvas canvas(&surface.canvas());
            picture.drawLevels(canvas, frame.scale, seconds());
        }
        surface.canvas().setUp(false);
        overlay.show(surface);
        levelsChanged = false;
    }

    void alignmentChanged() override { everything(); }

    bool press(ui::Point) override {
        if (onClick) onClick();
        return false;
    }

    void hover(std::optional<ui::Point> at) override {
        if (!at && !picture.hasMouse()) return;
        // It came or went: the readout starts afresh.
        if (!at || !picture.hasMouse()) picture.resetReadout();
        if (at) at->y = frame.size.h - at->y;
        picture.setMouse(at);
        overlay.change();
    }
};

SpectrumView::SpectrumView(ui::Size size) : _native(std::make_unique<Native>(size)) {}
SpectrumView::~SpectrumView() = default;

void SpectrumView::applySettings(const SpectrumSettings& settings) {
    _native->picture.applySettings(settings);
    _native->everything();
}

void SpectrumView::setTopDb(double topDb) {
    if (_native->picture.setTopDb(topDb)) _native->everything();
}

void SpectrumView::setSampleRate(double rate) {
    if (_native->picture.setSampleRate(rate)) _native->everything();
}

void SpectrumView::setBars(const float* bars, const float* shadow, const float* peaks, const float* side, size_t count) {
    _native->setLevels(bars, shadow, peaks, side, count);
}

double SpectrumView::plotInsetRight() const { return _native->picture.insetRight(); }
int SpectrumView::autoBarCount() const { return _native->picture.autoBarCount(); }
bool SpectrumView::glowing() const { return _native->picture.glowing(); }
void SpectrumView::setOnClick(std::function<void()> run) { _native->onClick = std::move(run); }
void* SpectrumView::native() const { return static_cast<ui::WindowContent*>(_native.get()); }

} // namespace kathos::spectrum
