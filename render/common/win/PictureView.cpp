//
//  PictureView.cpp
//  kathos-render
//
//  PictureView on Windows. The still layers are kept as images on the graphics
//  card; the live one is drawn straight into the window between them.
//

#include "kathos/render/PictureView.h"

#include "WindowContent.h"

#include <cmath>

namespace kathos::ui {

struct PictureView::Native final : WindowContent {
    using Draw = void (LayeredPicture::*)(Canvas&, Size, bool);

    struct Layer {
        Draw draw = nullptr;
        ComPtr<ID2D1Bitmap1> image = nullptr;
        bool stale = true;
    };

    LayeredPicture& picture;
    const Options options;
    Frame frame;
    Rect toolbar;
    Layer still{&LayeredPicture::drawStill}, overlay{&LayeredPicture::drawOverlay};
    bool liveStale = true;
    int generation = 0;   // of the surface the images were made with

    Native(LayeredPicture& p, Size size, Options o) : picture(p), options(o) { frame.size = size; }

    void redrawStill() { still.stale = overlay.stale = true; }

    void place(const Frame& wanted) override {
        if (wanted == frame) return;
        if (wanted.scale != frame.scale || wanted.size.w != frame.size.w || wanted.size.h != frame.size.h) {
            still.image.Reset();
            overlay.image.Reset();
        }
        frame = wanted;
        redrawStill();
        liveStale = true;
    }

    void setToolbar(const Rect& box) override {
        if (box.x == toolbar.x && box.y == toolbar.y && box.w == toolbar.w && box.h == toolbar.h) return;
        toolbar = box;
        redrawStill();
        liveStale = true;
    }

    bool needsDrawing() const override { return liveStale || still.stale || (options.overlay && overlay.stale); }

    void prepare(WindowSurface& surface) override {
        if (generation != surface.generation()) {
            generation = surface.generation();
            still.image.Reset();
            overlay.image.Reset();
        }
        update(still, surface);
        if (options.overlay) update(overlay, surface);
    }

    void update(Layer& layer, WindowSurface& surface) {
        if (layer.image && !layer.stale) return;
        ID2D1DeviceContext* context = surface.context();
        if (!layer.image) {
            const D2D1_SIZE_U pixels{static_cast<UINT32>(std::lround(frame.size.w * frame.scale)),
                                     static_cast<UINT32>(std::lround(frame.size.h * frame.scale))};
            D2D1_BITMAP_PROPERTIES1 properties{};
            properties.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
            properties.dpiX = properties.dpiY = static_cast<float>(96.0 * frame.scale);
            properties.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET;
            if (FAILED(context->CreateBitmap(pixels, nullptr, 0, properties, &layer.image))) return;
        }
        context->SetTarget(layer.image.Get());
        surface.canvas().begin(frame.size.h, frame.scale, false);
        context->Clear(D2D1_COLOR_F{0, 0, 0, 0});
        {
            Canvas canvas(&surface.canvas());
            (picture.*layer.draw)(canvas, frame.size, frame.dark);
        }
        surface.check(surface.canvas().end());
        context->SetTarget(nullptr);
        layer.stale = false;
    }

    void draw(WindowSurface& surface) override {
        show(still, surface);
        {
            Canvas canvas(&surface.canvas());
            picture.drawLive(canvas, frame.size, frame.dark);
        }
        if (options.overlay) show(overlay, surface);
        liveStale = false;
    }

    static void show(const Layer& layer, WindowSurface& surface) {
        if (!layer.image) return;
        const D2D1_SIZE_F size = layer.image->GetSize();
        const D2D1_RECT_F all{0.0f, 0.0f, size.width, size.height};
        surface.context()->DrawBitmap(layer.image.Get(), &all, 1.0f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    }

    bool press(Point at) override { return options.mouse != Mouse::Unused && picture.press(at); }
};

PictureView::PictureView(LayeredPicture& picture, Size size, Options options)
    : _native(std::make_unique<Native>(picture, size, options)) {}

PictureView::~PictureView() = default;

void PictureView::redraw() {
    _native->redrawStill();
    _native->liveStale = true;
}

void PictureView::redrawStill() { _native->redrawStill(); }
void PictureView::redrawLive() { _native->liveStale = true; }

Size PictureView::size() const { return _native->frame.size; }
Rect PictureView::toolbar() const { return _native->toolbar; }
// Kathos Suite, whose panels line up, is not there yet.
std::optional<TimeAxis> PictureView::timeAxis() const { return std::nullopt; }

void* PictureView::native() const { return static_cast<WindowContent*>(_native.get()); }

} // namespace kathos::ui
