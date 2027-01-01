//
//  WaveformView.cpp
//  kathos-render
//
//  WaveformView on Windows: each tile of the strip is an image on the graphics
//  card. Every frame only the newest is sent again, and all of them are drawn a
//  little further on.
//

#include "kathos/render/WaveformView.h"

#include "kathos/render/BarMarks.h"
#include "kathos/render/ColourMix.h"
#include "kathos/render/WaveformPicture.h"
#include "kathos/render/WaveformStrip.h"

#include <CachedLayer.h>

#include <cmath>
#include <deque>
#include <vector>

namespace kathos::waveform {

namespace {

D2D1_COLOR_F opaque(uint32_t rgb) {
    const ui::Colour c(rgb);
    return {static_cast<float>(c.r), static_cast<float>(c.g), static_cast<float>(c.b), 1.0f};
}

} // namespace

struct WaveformView::Native final : ui::WindowContent {
    WaveformPicture picture;
    WaveformStrip strip;
    ui::BarNumbers numbers;                        // of the bars
    std::deque<ui::ComPtr<ID2D1Bitmap1>> images;   // of the strip's tiles, in the same order
    std::vector<uint32_t> pixels;                  // of the tile on its way there
    WaveformPicture::Ink ink{};                    // in sRGB, as the window is taken for
    Frame frame;
    ui::Rect toolbar;
    std::optional<ui::TimeAxis> axis;              // as last laid out for
    ui::CachedLayer overlay{false};
    bool changed = true;
    int generation = 0;   // of the surface the images were made with
    double phase = 0.0;   // sub-column shift of the picture, 0..1

    explicit Native(ui::Size size) {
        frame.size = size;
        picture.rightInset = [this](double natural) { return rightInset(natural); };
        apply(WaveformSettings{});
    }

    void apply(const WaveformSettings& wanted) {
        const int channels = picture.settings().channels;
        const double speed = picture.pointsPerSecond();
        picture.applySettings(wanted);
        rebuildInk();
        layOut();
        // What is there shows other signals, or another time per column.
        if (picture.settings().channels != channels || picture.pointsPerSecond() != speed) clear();
    }

    void rebuildInk() {
        ink = picture.ink();
        for (uint32_t& entry : ink) {
            const ui::Colour c = ui::srgbFromP3(ui::Colour(entry));
            const auto byte = [](double v) { return static_cast<uint32_t>(std::lround(v * 255.0)); };
            entry = 0xFF000000u | byte(c.r) << 16 | byte(c.g) << 8 | byte(c.b);
        }
        strip.redraw();
        changed = true;
        overlay.change();
    }

    void clear() {
        strip.clear();
        numbers.clear();
        images.clear();
        phase = 0.0;
        changed = true;
    }

    void layOut() {
        const int rows = picture.rows();
        picture.setSize(frame.size, frame.scale);
        picture.setTimeAxis(axis);
        picture.layout();
        if (picture.rows() != rows) strip.redraw();
        changed = true;
        overlay.change();
    }

    void lineUp() {
        const auto now = timeAxis ? timeAxis() : std::nullopt;
        if (now == axis) return;
        const double speed = picture.pointsPerSecond();
        axis = now;
        layOut();
        if (picture.pointsPerSecond() != speed) clear();
    }

    // The tile's columns as an image of its own.
    void upload(size_t index, ID2D1DeviceContext* context) {
        const WaveformStrip::Tile& tile = strip.tiles()[index];
        const D2D1_SIZE_U size{WaveformStrip::kTileColumns, static_cast<UINT32>(picture.rows())};
        // Kept from frame to frame for the newest tile, the only one that grows.
        if (tile.taken == 0) pixels.resize(size_t{size.width} * size.height);
        picture.drawTile(strip, tile, ink, pixels.data());
        D2D1_BITMAP_PROPERTIES1 properties{};
        properties.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE};
        properties.dpiX = properties.dpiY = 96.0f;
        context->CreateBitmap(size, pixels.data(), size.width * 4, properties, images[index].ReleaseAndGetAddressOf());
        strip.taken(index);
    }

    // --- WindowContent ---

    void place(const Frame& wanted) override {
        if (wanted == frame) return;
        // A column is a pixel wide; another scale means another density.
        if (wanted.scale != frame.scale) clear();
        frame = wanted;
        picture.setAppearance(frame.dark);
        rebuildInk();
        layOut();
    }

    void setToolbar(const ui::Rect& box) override {
        if (box == toolbar) return;
        toolbar = box;
        overlay.change();
    }

    bool needsDrawing() const override { return changed || overlay.changed(); }

    void prepare(ui::WindowSurface& surface) override {
        if (generation != surface.generation()) {
            strip.redraw();
            generation = surface.generation();
        }
        for (size_t passed = strip.dropPassed(picture.columns()); passed > 0; --passed) images.pop_front();
        // A number goes once its bar has left by more than its width.
        numbers.dropBefore(strip.end() - picture.columns() - static_cast<int64_t>(40.0 * frame.scale));
        for (size_t i = 0; picture.rows() > 0 && i < strip.tiles().size(); ++i) {
            if (strip.tiles()[i].taken != strip.tiles()[i].count) upload(i, surface.context());
        }
        overlay.update(surface, frame, [this](ui::Canvas& canvas) { picture.drawOverlay(canvas, strip, phase, toolbar); });
    }

    void draw(ui::WindowSurface& surface) override {
        ID2D1DeviceContext* context = surface.context();
        context->Clear(opaque(ink[ColorBackground]));
        const ui::Rect& plot = picture.plot();
        if (!plot.empty()) {
            const auto f = [](double v) { return static_cast<float>(v); };
            const D2D1_RECT_F all{f(plot.x), f(plot.y), f(plot.maxX()), f(plot.maxY())};
            context->PushAxisAlignedClip(all, D2D1_ANTIALIAS_MODE_ALIASED);
            // Hard edges: two soft ones between two pixels would let the
            // background through as a line where tiles meet.
            context->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
            for (size_t i = 0; i < images.size(); ++i) {
                if (!images[i]) continue;
                const WaveformStrip::Tile& tile = strip.tiles()[i];
                const double from = plot.x + strip.from(tile, picture.columns(), phase) / frame.scale;
                const D2D1_RECT_F box{f(from), f(plot.y), f(from + WaveformStrip::kTileColumns / frame.scale), f(plot.maxY())};
                context->DrawBitmap(images[i].Get(), &box, 1.0f, D2D1_INTERPOLATION_MODE_LINEAR);
            }
            context->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            if (picture.showsSong()) {
                ui::Canvas canvas(&surface.canvas());
                for (const auto& number : numbers.all()) {
                    const double back = static_cast<double>(strip.end() - number.column) + phase;
                    const double x = plot.x + (static_cast<double>(picture.columns()) - back) / frame.scale;
                    ui::drawBarNumber(canvas, number.text, {x + ui::kBarNumberGap, plot.y + ui::kBarNumberGap},
                                      picture.numberFont(), picture.numberColour(), picture.background());
                }
            }
            context->PopAxisAlignedClip();
        }
        overlay.show(surface);
        changed = false;
    }

    void alignmentChanged() override { layOut(); }

    // Hold the left button to read the wave under the cursor; drag to scrub.
    bool press(ui::Point at) override {
        drag(at);
        return true;
    }

    void drag(ui::Point at) override {
        picture.setProbe(at);
        overlay.change();
    }

    void release() override {
        picture.setProbe(std::nullopt);
        overlay.change();
    }
};

WaveformView::WaveformView(ui::Size size) : _native(std::make_unique<Native>(size)) {}
WaveformView::~WaveformView() = default;

void WaveformView::applySettings(const WaveformSettings& settings) { _native->apply(settings); }

void WaveformView::setTopDb(double topDb) {
    if (!_native->picture.setTopDb(topDb)) return;
    _native->strip.redraw();
    _native->changed = true;
    _native->overlay.change();
}

void WaveformView::setSong(bool plays) {
    if (_native->picture.setSong(plays)) _native->overlay.change();
}

void WaveformView::lineUp() { _native->lineUp(); }
double WaveformView::pointsPerSecond() const { return _native->picture.pointsPerSecond(); }
double WaveformView::columnsPerSecond() const { return _native->picture.pointsPerSecond() * _native->frame.scale; }
double WaveformView::secondsShown() const { return _native->picture.secondsShown(); }
double WaveformView::delay() const { return _native->picture.delay(); }
double WaveformView::plotInsetRight() const { return _native->picture.insetRight(); }

void WaveformView::append(const Column& column) {
    if (_native->strip.append(column)) _native->images.emplace_back();
    if (column.line.numbered) _native->numbers.add(_native->strip.end() - 1, column.line.bar);
}

void WaveformView::flush(double phase) {
    _native->phase = phase;
    _native->changed = true;
    // The wave moves on under the mouse.
    if (_native->picture.probing()) _native->overlay.change();
}

void WaveformView::flush() { _native->changed = true; }

void* WaveformView::native() const { return static_cast<ui::WindowContent*>(_native.get()); }

} // namespace kathos::waveform
