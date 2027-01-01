//
//  SpectrogramView.cpp
//  kathos-render
//
//  SpectrogramView on Windows: each tile of the strip is an image on the
//  graphics card. Every frame only the newest is sent again, and all of them
//  are drawn a little further on.
//

#include "kathos/render/SpectrogramView.h"

#include "kathos/render/BarMarks.h"
#include "kathos/render/ColourMix.h"
#include "kathos/render/SpectrogramPicture.h"
#include "kathos/render/SpectrogramStrip.h"

#include <CachedLayer.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <vector>

namespace kathos::spectrogram {

namespace {

using Clock = std::chrono::steady_clock;

// A new plot size along the frequency axis is adopted once it has held this
// long. Until then the tiles there are stretch, instead of a new tile per
// resize step.
constexpr std::chrono::milliseconds kResizeSettle{250};

D2D1_COLOR_F srgb(const ui::Colour& c) {
    return {static_cast<float>(c.r), static_cast<float>(c.g), static_cast<float>(c.b), 1.0f};
}

} // namespace

struct SpectrogramView::Native final : ui::WindowContent {
    SpectrogramPicture picture;
    SpectrogramStrip strip;
    ui::BarNumbers numbers;                        // of the bars
    int linePixels = 0;                            // columns the last line still covers
    double lineShare = 0.0;
    std::deque<ui::ComPtr<ID2D1Bitmap1>> images;   // of the strip's tiles, in the same order
    std::vector<uint32_t> pixels;                  // of the tile on its way there
    uint32_t lut[kLutSize] = {};                   // in sRGB, as the window is taken for
    Frame frame;
    ui::Rect toolbar;
    ui::CachedLayer overlay{true};
    bool changed = true;
    int generation = 0;   // of the surface the images were made with
    double phase = 0.0;   // sub-column shift of the picture, 0..1
    double delay = 0.0;   // see SpectrogramView::setDelay()

    int rows = 0;         // rows columns are rendered at
    int wantedRows = 0;   // rows the current plot height asks for
    Clock::time_point wantedSince{};

    explicit Native(ui::Size size) {
        frame.size = size;
        picture.rightInset = [this](double natural) { return rightInset(natural); };
        apply(SpectrogramSettings{});
    }

    void apply(const SpectrogramSettings& wanted) {
        const SpectrogramSettings old = picture.settings();
        picture.applySettings(wanted);
        const SpectrogramSettings& s = picture.settings();
        // History drawn under another frequency mapping or layout would sit at
        // the wrong place against the new axis.
        if (s.freqScale != old.freqScale || s.minHz != old.minHz || s.maxHz != old.maxHz ||
            s.orientation != old.orientation || s.reverseScroll != old.reverseScroll) {
            clear();
        }
        std::copy(picture.lut(), picture.lut() + kLutSize, lut);
        if (isDisplayP3Map(s.colormap)) {
            for (uint32_t& entry : lut) {
                const ui::Colour c = ui::srgbFromP3(ui::Colour(entry));
                const auto byte = [](double v) { return static_cast<uint32_t>(std::lround(v * 255.0)); };
                entry = 0xFF000000u | byte(c.r) << 16 | byte(c.g) << 8 | byte(c.b);
            }
        }
        layOut();
    }

    void clear() {
        strip.clear();
        numbers.clear();
        linePixels = 0;
        images.clear();
        phase = 0.0;
        changed = true;
    }

    void layOut() {
        picture.setSize(frame.size);
        picture.layout();
        const int wanted = static_cast<int>(std::lround(picture.frequencyLength() * frame.scale));
        if (wanted != wantedRows) {
            wantedRows = wanted;
            wantedSince = Clock::now();
        }
        changed = true;
        overlay.change();
    }

    int plotRows() {
        if (rows != wantedRows && (rows == 0 || Clock::now() - wantedSince >= kResizeSettle)) rows = wantedRows;
        return rows;
    }

    int64_t columnsShown() const { return std::llround(picture.timeLength() * frame.scale); }

    // The tile's columns as an image of its own.
    void upload(size_t index, ID2D1DeviceContext* context) {
        const SpectrogramStrip::Tile& tile = strip.tiles()[index];
        const bool horizontal = picture.horizontal();
        const auto count = static_cast<UINT32>(tile.count), length = static_cast<UINT32>(tile.rows);
        const D2D1_SIZE_U size = horizontal ? D2D1_SIZE_U{length, count} : D2D1_SIZE_U{count, length};
        pixels.resize(size_t{size.width} * size.height);
        strip.takeImage(index, horizontal, picture.settings().reverseScroll, pixels.data());
        D2D1_BITMAP_PROPERTIES1 properties{};
        properties.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE};
        properties.dpiX = properties.dpiY = 96.0f;
        context->CreateBitmap(size, pixels.data(), size.width * 4, properties, images[index].ReleaseAndGetAddressOf());
    }

    // --- WindowContent ---

    void place(const Frame& wanted) override {
        if (wanted == frame) return;
        // Tiles hold device pixels; another scale means another density.
        if (wanted.scale != frame.scale) clear();
        frame = wanted;
        picture.setAppearance(frame.dark);
        layOut();
    }

    void setToolbar(const ui::Rect& box) override {
        // The picture's y grows upwards.
        const ui::Rect up = box.empty() ? ui::Rect{} : ui::Rect{box.x, frame.size.h - box.maxY(), box.w, box.h};
        if (up == toolbar) return;
        toolbar = up;
        overlay.change();
    }

    bool needsDrawing() const override { return changed || overlay.changed(); }

    void prepare(ui::WindowSurface& surface) override {
        if (generation != surface.generation()) {
            // The tiles' own pixels are gone once they are sent: start again.
            if (generation != 0) clear();
            generation = surface.generation();
        }
        for (size_t passed = strip.dropPassed(columnsShown()); passed > 0; --passed) images.pop_front();
        numbers.dropBefore(strip.columns() - columnsShown() - static_cast<int64_t>(40.0 * frame.scale));
        for (size_t i = 0; i < strip.tiles().size(); ++i) {
            if (strip.tiles()[i].changed) upload(i, surface.context());
        }
        overlay.update(surface, frame, [this](ui::Canvas& canvas) { picture.drawOverlay(canvas, toolbar); });
    }

    void draw(ui::WindowSurface& surface) override {
        ID2D1DeviceContext* context = surface.context();
        context->Clear(srgb(ui::srgbFromP3(picture.background())));
        const ui::Rect& plot = picture.plot();
        if (!plot.empty()) {
            const auto f = [](double v) { return static_cast<float>(v); };
            const double top = frame.size.h - plot.maxY();   // y grows downwards here
            const D2D1_RECT_F all{f(plot.x), f(top), f(plot.maxX()), f(top + plot.h)};
            context->PushAxisAlignedClip(all, D2D1_ANTIALIAS_MODE_ALIASED);
            // The not-yet-filled part of the plot reads as silence.
            context->Clear(srgb(ui::Colour(lut[0])));
            const bool horizontal = picture.horizontal();
            // Hard edges: two soft ones between two pixels would let the
            // background through as a line where tiles meet.
            context->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
            for (size_t i = 0; i < images.size(); ++i) {
                if (!images[i]) continue;
                const SpectrogramStrip::Place at =
                    strip.place(strip.tiles()[i], columnsShown(), phase, picture.settings().reverseScroll);
                const double from = at.from / frame.scale, length = at.length / frame.scale;
                const double bottom = top + plot.h - from;   // horizontal: time runs up
                const D2D1_RECT_F box = horizontal ? D2D1_RECT_F{f(plot.x), f(bottom - length), f(plot.maxX()), f(bottom)}
                                                   : D2D1_RECT_F{f(plot.x + from), f(top), f(plot.x + from + length), f(top + plot.h)};
                context->DrawBitmap(images[i].Get(), &box, 1.0f, D2D1_INTERPOLATION_MODE_LINEAR);
            }
            context->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            drawNumbers(surface, top);
            context->PopAxisAlignedClip();
        }
        overlay.show(surface);
        changed = false;
    }

    // Right of its line at the top, or above it at the left where time runs up.
    void drawNumbers(ui::WindowSurface& surface, double top) const {
        const ui::Rect& plot = picture.plot();
        ui::Canvas canvas(&surface.canvas());
        for (const auto& number : numbers.all()) {
            SpectrogramStrip::Tile line;
            line.start = number.column;
            line.count = 1;
            const double along = strip.place(line, columnsShown(), phase, picture.settings().reverseScroll).from / frame.scale;
            const double height = ui::barNumberSize(number.text, picture.numberFont()).h;
            const ui::Point at = picture.horizontal()
                ? ui::Point{plot.x + ui::kBarNumberGap, top + plot.h - along - ui::kBarNumberGap - height}
                : ui::Point{plot.x + along + ui::kBarNumberGap, top + ui::kBarNumberGap};
            ui::drawBarNumber(canvas, number.text, at, picture.numberFont(), picture.numberColour(), picture.numberBackground());
        }
    }

    void alignmentChanged() override { layOut(); }

    std::optional<TimePlot> timePlot() const override {
        const ui::Rect& plot = picture.plot();
        if (picture.horizontal() || picture.settings().reverseScroll || plot.empty()) return std::nullopt;
        return TimePlot{plot, static_cast<double>(picture.settings().scrollSpeed), delay};
    }

    // Hold the left button to read the frequency under the cursor; drag to scrub.
    bool press(ui::Point at) override {
        drag(at);
        return true;
    }

    void drag(ui::Point at) override {
        picture.setProbe(ui::Point{at.x, frame.size.h - at.y});
        overlay.change();
    }

    void release() override {
        picture.setProbe(std::nullopt);
        overlay.change();
    }
};

SpectrogramView::SpectrogramView(ui::Size size) : _native(std::make_unique<Native>(size)) {}
SpectrogramView::~SpectrogramView() = default;

void SpectrogramView::applySettings(const SpectrogramSettings& settings) { _native->apply(settings); }

void SpectrogramView::setTopDb(double topDb) {
    if (_native->picture.setTopDb(topDb)) _native->overlay.change();
}

void SpectrogramView::setDelay(double seconds) { _native->delay = seconds; }

int SpectrogramView::plotRows() { return _native->plotRows(); }
double SpectrogramView::columnsPerPoint() const { return _native->frame.scale; }
double SpectrogramView::plotInsetRight() const { return _native->picture.insetRight(); }

void SpectrogramView::appendColumn(const float* levels, int rows, const BeatLines::Line& line) {
    Native& n = *_native;
    if (line.kind != BeatLines::Line::None) {
        // A point wide.
        n.linePixels = std::max(1, static_cast<int>(std::lround(n.frame.scale)));
        n.lineShare = ui::lineShare(line.kind);
    }
    const double share = n.linePixels > 0 ? n.lineShare : 0.0;
    if (n.linePixels > 0) --n.linePixels;
    if (n.strip.append(levels, rows, n.lut, n.picture.songInk(), share)) n.images.emplace_back();
    if (line.numbered) n.numbers.add(n.strip.columns() - 1, line.bar);
}

void SpectrogramView::flush(double phase) {
    _native->phase = phase;
    _native->changed = true;
}

void* SpectrogramView::native() const { return static_cast<ui::WindowContent*>(_native.get()); }

} // namespace kathos::spectrogram
