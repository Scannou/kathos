//
//  ScopeView.cpp
//  kathos-render
//
//  ScopeView on Windows: the grid is kept as an image, the afterglow comes from
//  PhosphorGpu, and the correlation bars are drawn over them.
//

#include "kathos/render/ScopeView.h"

#include "PhosphorGpu.h"

#include "kathos/render/ColourMix.h"
#include "kathos/render/ScopePicture.h"
#include "kathos/render/ScopeTrace.h"

#include <CachedLayer.h>

#include <algorithm>
#include <cmath>

namespace kathos::scope {

namespace {

// A theme colour as the window has it: Windows is taken for sRGB.
uint32_t srgbArgb(uint32_t p3) {
    const ui::Colour c = ui::srgbFromP3(ui::Colour(p3));
    const auto byte = [](double v) { return static_cast<uint32_t>(std::lround(v * 255.0)); };
    return (p3 & 0xFF000000u) | byte(c.r) << 16 | byte(c.g) << 8 | byte(c.b);
}

} // namespace

struct ScopeView::Native final : ui::WindowContent {
    ScopeSettings settings;
    Frame frame;
    scope_layout::Result layout;
    CorrelationBars bars;
    ui::CachedLayer still{true};
    bool changed = true;
    std::unique_ptr<ui::PhosphorGpu> gpu;
    int generation = 0;        // of the surface it was made with
    bool coloursChanged = true;

    explicit Native(ui::Size size) {
        frame.size = size;
        apply(ScopeSettings{});
    }

    const ScopeColors& colours() const { return frame.dark ? settings.dark : settings.light; }
    ScopePicture picture() const { return {settings, colours(), layout}; }
    bool bandTrace() const { return settings.traceColorMode == TraceColorBands; }

    void apply(const ScopeSettings& wanted) {
        const bool wasBands = bandTrace();
        settings = wanted.sanitized();
        // The image's channels mean something else now.
        if (gpu && bandTrace() != wasBands) gpu->clear();
        bars.configure(settings);
        layOut();
    }

    void layOut() {
        layout = layoutFor(frame.size, settings);
        coloursChanged = changed = true;
        still.change();
        sizeTrace();
    }

    void sizeTrace() {
        if (!gpu || layout.plot.empty()) return;
        gpu->resize(traceSide(layout.plot.w, frame.scale));
        gpu->setDotSize(traceDotSize(settings, layout.plot.w, gpu->side()));
    }

    void updateColours() {
        if (!coloursChanged) return;
        // The white-hot core only reads as "brighter" on a dark background.
        const bool hotCore = frame.dark;
        uint32_t lut[256], bands[kPhosphorBands];
        buildPhosphorLUT(srgbArgb(colours().trace), hotCore, lut);
        std::transform(std::begin(colours().bands), std::end(colours().bands), bands, srgbArgb);
        gpu->setColours(lut, bands, bandTrace(), hotCore);
        coloursChanged = false;
    }

    void advance(const float* xy, const float* const* bandXY, size_t count, double sampleRate, double dt) {
        if (bars.advance(dt) && !layout.meter.empty()) changed = true;
        if (!gpu || layout.plot.empty()) return;
        const float* points[kPhosphorBands] = {xy, nullptr, nullptr};
        const int layers = bandTrace() ? kPhosphorBands : 1;
        if (bandTrace()) {
            for (int b = 0; b < layers; ++b) points[b] = bandXY ? bandXY[b] : nullptr;
        }
        if (sampleRate <= 0.0 || std::any_of(points, points + layers, [](const float* p) { return p == nullptr; })) count = 0;
        const float energy = count > 0 ? traceEnergy(settings, gpu->side(), sampleRate) : 0.0f;
        const bool wasLit = gpu->lit();
        const bool drawn = gpu->frame(points, layers, count, energy, traceKeep(settings, dt), settings.drawMode != DrawModeDots,
                                      dt, settings.persistenceMs / 1000.0);
        if (drawn || wasLit) changed = true;
    }

    // --- WindowContent ---

    void place(const Frame& wanted) override {
        if (wanted == frame) return;
        frame = wanted;
        layOut();
    }

    void setToolbar(const ui::Rect&) override {}
    bool needsDrawing() const override { return changed || still.changed(); }
    bool press(ui::Point) override { return false; }

    void prepare(ui::WindowSurface& surface) override {
        if (generation != surface.generation()) {
            generation = surface.generation();
            gpu = ui::PhosphorGpu::create(surface.device());
            coloursChanged = true;
            sizeTrace();
        }
        if (gpu) updateColours();
        still.update(surface, frame, [this](ui::Canvas& canvas) { drawStill(canvas, frame.size, picture()); });
    }

    void draw(ui::WindowSurface& surface) override {
        still.show(surface);
        ID2D1DeviceContext* context = surface.context();
        if (ID2D1Bitmap1* trace = gpu && !layout.plot.empty() ? gpu->picture(context) : nullptr) {
            const scope_layout::Rect& p = layout.plot;
            const double top = frame.size.h - p.y - p.h;   // y grows downwards here
            const D2D1_RECT_F box{static_cast<float>(p.x), static_cast<float>(top), static_cast<float>(p.x + p.w),
                                  static_cast<float>(top + p.h)};
            context->DrawBitmap(trace, &box, 1.0f, D2D1_INTERPOLATION_MODE_LINEAR);
        }
        if (!layout.meter.empty()) {
            surface.canvas().setUp(true);
            {
                ui::Canvas canvas(&surface.canvas());
                // The system's red, as readings below zero have it on the Mac.
                bars.draw(canvas, picture(), ui::p3FromSrgb(ui::Colour(frame.dark ? 0xFFFF453Au : 0xFFFF3B30u)));
            }
            surface.canvas().setUp(false);
        }
        changed = false;
    }
};

ScopeView::ScopeView(ui::Size size) : _native(std::make_unique<Native>(size)) {}
ScopeView::~ScopeView() = default;

void ScopeView::applySettings(const ScopeSettings& settings) { _native->apply(settings); }

void ScopeView::advanceTrace(const float* xy, const float* const* bands, size_t count, double sampleRate, double dt) {
    _native->advance(xy, bands, count, sampleRate, dt);
}

void ScopeView::setCorrelation(float wide, bool wideSilent, const float* bands, const bool* bandsSilent) {
    const bool inBands = _native->settings.correlationMode == CorrelationBands;
    for (int i = 0; i < CorrelationBars::kRows; ++i) {
        if (inBands) _native->bars.setTarget(i, bands[i], bandsSilent[i]);
        else _native->bars.setTarget(i, wide, i > 0 || wideSilent);
    }
}

void* ScopeView::native() const { return static_cast<ui::WindowContent*>(_native.get()); }

} // namespace kathos::scope
