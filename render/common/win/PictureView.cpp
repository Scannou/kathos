//
//  PictureView.cpp
//  kathos-render
//
//  PictureView on Windows. The still layers are kept as images on the graphics
//  card; the live one is drawn straight into the window between them.
//

#include "kathos/render/PictureView.h"

#include "CachedLayer.h"

namespace kathos::ui {

struct PictureView::Native final : WindowContent {
    LayeredPicture& picture;
    const Options options;
    Frame frame;
    Rect toolbar;
    CachedLayer still{false}, overlay{false};
    bool liveChanged = true;

    Native(LayeredPicture& p, Size size, Options o) : picture(p), options(o) { frame.size = size; }

    void redrawStill() {
        still.change();
        overlay.change();
    }

    void redraw() {
        redrawStill();
        liveChanged = true;
    }

    void place(const Frame& wanted) override {
        if (wanted == frame) return;
        frame = wanted;
        redraw();
    }

    void setToolbar(const Rect& box) override {
        if (box == toolbar) return;
        toolbar = box;
        redraw();
    }

    bool needsDrawing() const override { return liveChanged || still.changed() || (options.overlay && overlay.changed()); }

    void prepare(WindowSurface& surface) override {
        still.update(surface, frame, [this](Canvas& canvas) { picture.drawStill(canvas, frame.size, frame.dark); });
        if (!options.overlay) return;
        overlay.update(surface, frame, [this](Canvas& canvas) { picture.drawOverlay(canvas, frame.size, frame.dark); });
    }

    void draw(WindowSurface& surface) override {
        still.show(surface);
        {
            Canvas canvas(&surface.canvas());
            picture.drawLive(canvas, frame.size, frame.dark);
        }
        if (options.overlay) overlay.show(surface);
        liveChanged = false;
    }

    bool press(Point at) override {
        if (options.mouse == Mouse::Unused) return false;
        const bool drags = draggedAt(at);
        picture.press(at);
        return drags;
    }

    void drag(Point at) override { picture.drag(at); }
    void hover(std::optional<Point> at) override {
        if (options.hover) picture.hover(at);
    }
    bool draggedAt(Point at) const override { return picture.dragArea().contains(at); }
    bool dragsUpDown() const override { return picture.dragsUpDown(); }
    Rect innerDivider() const override { return picture.dragArea(); }
    std::pair<double, double> innerDividerRange() const override { return picture.dragRange(); }
};

PictureView::PictureView(LayeredPicture& picture, Size size, Options options)
    : _native(std::make_unique<Native>(picture, size, options)) {}

PictureView::~PictureView() = default;

void PictureView::redraw() { _native->redraw(); }

void PictureView::redrawStill() { _native->redrawStill(); }
void PictureView::redrawLive() { _native->liveChanged = true; }

Size PictureView::size() const { return _native->frame.size; }
Rect PictureView::toolbar() const { return _native->toolbar; }
std::optional<TimeAxis> PictureView::timeAxis() const {
    return _native->timeAxis ? _native->timeAxis() : std::nullopt;
}

void* PictureView::native() const { return static_cast<WindowContent*>(_native.get()); }

} // namespace kathos::ui
