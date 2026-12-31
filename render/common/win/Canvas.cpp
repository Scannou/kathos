//
//  Canvas.cpp
//  kathos-render
//
//  Canvas on Windows: Direct2D, and DirectWrite for the text.
//

#include "CanvasTarget.h"
#include "System.h"

#include "kathos/render/ColourMix.h"
#include "kathos/render/TextKey.h"

#include <kathos/core/RecentCache.h>

#include <d2d1effects.h>
#include <dwrite_1.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
#include <utility>

namespace kathos::ui {

namespace {

// Beyond any picture, for shapes that only a clip should end.
constexpr double kFar = 1e5;
// Fonts and line styles are kept once made. Some font sizes follow the
// picture's: when there are too many, all are dropped and made again.
constexpr size_t kMaxKept = 128;

// Consolas is drawn this much larger, which makes its letters as wide and as
// tall as those of the Mac's font for code.
constexpr double kMonospacedScale = 1.12;
// A line reaches this far above and below its baseline, in font sizes: the
// Mac's fonts, which the pictures' spacing was made for. Segoe UI alone would
// leave more room above its letters and sit lower.
constexpr double kAscent = 0.967, kDescent = 0.211;

float f(double v) { return static_cast<float>(v); }

// Theme colours are Display P3; Direct2D's are taken for sRGB, where the most
// saturated ones do not fit.
D2D1_COLOR_F d2dColour(const Colour& colour) {
    const Colour c = srgbFromP3(colour);
    return {f(c.r), f(c.g), f(c.b), f(c.a)};
}

IDWriteFactory* writeFactory() {
    static const ComPtr<IDWriteFactory> factory = [] {
        ComPtr<IDWriteFactory> made;
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                            reinterpret_cast<IUnknown**>(made.GetAddressOf()));
        return made;
    }();
    return factory.Get();
}

DWRITE_FONT_WEIGHT dwriteWeight(Weight weight) {
    switch (weight) {
        case Weight::Medium: return DWRITE_FONT_WEIGHT_MEDIUM;
        case Weight::Semibold: return DWRITE_FONT_WEIGHT_SEMI_BOLD;
        case Weight::Bold: return DWRITE_FONT_WEIGHT_BOLD;
        case Weight::Regular: break;
    }
    return DWRITE_FONT_WEIGHT_NORMAL;
}

IDWriteTextFormat* textFormat(const Font& font) {
    static std::map<std::tuple<double, Weight, bool>, ComPtr<IDWriteTextFormat>> formats;
    const auto key = std::make_tuple(font.size, font.weight, font.monospaced);
    const auto found = formats.find(key);
    if (found != formats.end()) return found->second.Get();
    if (formats.size() >= kMaxKept) formats.clear();
    ComPtr<IDWriteTextFormat> made;
    if (FAILED(writeFactory()->CreateTextFormat(font.monospaced ? L"Consolas" : L"Segoe UI", nullptr,
                                                dwriteWeight(font.weight), DWRITE_FONT_STYLE_NORMAL,
                                                DWRITE_FONT_STRETCH_NORMAL,
                                                f(font.monospaced ? font.size * kMonospacedScale : font.size), L"", &made))) {
        return nullptr;
    }
    made->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    return formats.emplace(key, made).first->second.Get();
}

// A piece of text ready to be drawn, and its size round its baseline.
struct TextPiece {
    ComPtr<IDWriteTextLayout> layout;
    double baseline = 0.0;   // from the layout's top
    double width = 0.0, ascent = 0.0, descent = 0.0;
};

TextPiece makePiece(const std::string& text, const Font& font) {
    TextPiece piece;
    // Whole points, as the Mac measures text.
    piece.ascent = std::ceil(kAscent * font.size);
    piece.descent = std::ceil(kDescent * font.size);
    IDWriteTextFormat* format = textFormat(font);
    const std::wstring s = wide(text);
    const UINT32 length = static_cast<UINT32>(s.size());
    if (!format || FAILED(writeFactory()->CreateTextLayout(s.data(), length, format, f(kFar), f(kFar), &piece.layout))) {
        return piece;
    }
    const DWRITE_TEXT_RANGE all{0, length};
    if (font.tracking != 0.0) {
        ComPtr<IDWriteTextLayout1> spaced;
        if (SUCCEEDED(piece.layout.As(&spaced))) spaced->SetCharacterSpacing(0.0f, f(font.tracking), 0.0f, all);
    }
    if (font.tabularDigits) {
        ComPtr<IDWriteTypography> typography;
        if (SUCCEEDED(writeFactory()->CreateTypography(&typography))) {
            typography->AddFontFeature({DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1});
            piece.layout->SetTypography(typography.Get(), all);
        }
    }
    DWRITE_TEXT_METRICS metrics{};
    piece.layout->GetMetrics(&metrics);
    DWRITE_LINE_METRICS line{};
    UINT32 lines = 0;
    piece.layout->GetLineMetrics(&line, 1, &lines);
    piece.width = metrics.widthIncludingTrailingWhitespace;
    piece.baseline = line.baseline;
    return piece;
}

// Laying a text out takes longer than drawing it, and most are the same from one
// frame to the next.
const TextPiece& pieceOf(const std::string& text, const Font& font) {
    static RecentCache<TextKey, TextPiece, TextKeyHash> pieces(kRecentTexts);
    return pieces.get({text, font}, [&] { return makePiece(text, font); });
}

// The pieces of a line on one baseline, and the line's size round it.
struct TextLine {
    std::vector<TextPiece> pieces;
    double width = 0.0, ascent = 0.0, descent = 0.0;
};

TextLine lineOf(const std::vector<TextRun>& runs) {
    TextLine line;
    for (const TextRun& run : runs) {
        const TextPiece& piece = pieceOf(run.text, run.font);
        line.width += piece.width;
        line.ascent = std::max(line.ascent, piece.ascent + run.raise);
        line.descent = std::max(line.descent, piece.descent - run.raise);
        line.pieces.push_back(piece);
    }
    return line;
}

ID2D1StrokeStyle* strokeStyle(const Stroke& s) {
    // Direct2D counts dashes in line widths.
    const double unit = s.width > 0.0 ? s.width : 1.0;
    const double dash = s.dash > 0.0 ? s.dash / unit : 0.0, gap = s.dash > 0.0 ? s.gap / unit : 0.0;
    static std::map<std::tuple<Cap, Join, double, double>, ComPtr<ID2D1StrokeStyle>> styles;
    const auto key = std::make_tuple(s.cap, s.join, dash, gap);
    const auto found = styles.find(key);
    if (found != styles.end()) return found->second.Get();
    if (styles.size() >= kMaxKept) styles.clear();
    const D2D1_CAP_STYLE cap = s.cap == Cap::Round ? D2D1_CAP_STYLE_ROUND : D2D1_CAP_STYLE_FLAT;
    D2D1_STROKE_STYLE_PROPERTIES properties{};
    properties.startCap = properties.endCap = properties.dashCap = cap;
    properties.lineJoin = s.join == Join::Round ? D2D1_LINE_JOIN_ROUND : D2D1_LINE_JOIN_MITER_OR_BEVEL;
    properties.miterLimit = 10.0f;
    properties.dashStyle = dash > 0.0 ? D2D1_DASH_STYLE_CUSTOM : D2D1_DASH_STYLE_SOLID;
    const float dashes[] = {f(dash), f(gap)};
    ComPtr<ID2D1StrokeStyle> made;
    d2dFactory()->CreateStrokeStyle(properties, dash > 0.0 ? dashes : nullptr, dash > 0.0 ? 2 : 0, &made);
    return styles.emplace(key, made).first->second.Get();
}

CanvasTarget& target(void* context) { return *static_cast<CanvasTarget*>(context); }

} // namespace

ID2D1Factory1* d2dFactory() {
    static const ComPtr<ID2D1Factory1> factory = [] {
        ComPtr<ID2D1Factory1> made;
        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), nullptr,
                          reinterpret_cast<void**>(made.GetAddressOf()));
        return made;
    }();
    return factory.Get();
}

// --- CanvasTarget ---

void CanvasTarget::begin(double height, double scale, bool up) {
    _height = height;
    _up = up;
    _pushed.clear();
    _shadows.assign(1, Shadow{0.0, 0.0, 0.0, withAlpha(Colour(), 0.0)});
    _path.Reset();
    _sink.Reset();
    _inFigure = false;
    _context->BeginDraw();
    _context->SetDpi(f(96.0 * scale), f(96.0 * scale));
    _context->SetTransform(D2D1::Matrix3x2F::Identity());
    _context->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    // ClearType needs an opaque background, which a layer over another has not.
    _context->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
}

HRESULT CanvasTarget::end() {
    pop(true);
    return _context->EndDraw();
}

D2D1_POINT_2F CanvasTarget::at(Point p) const { return {f(p.x), f(_up ? _height - p.y : p.y)}; }

D2D1_RECT_F CanvasTarget::at(const Rect& r) const {
    const double top = _up ? _height - r.maxY() : r.y;
    return {f(r.x), f(top), f(r.maxX()), f(top + r.h)};
}

ID2D1SolidColorBrush* CanvasTarget::brush(const Colour& colour) {
    const D2D1_COLOR_F c = d2dColour(colour);
    if (_brush) _brush->SetColor(c);
    else _context->CreateSolidColorBrush(c, &_brush);
    return _brush.Get();
}

ID2D1GeometrySink* CanvasTarget::path() {
    if (!_sink) {
        d2dFactory()->CreatePathGeometry(&_path);
        _path->Open(&_sink);
        _sink->SetFillMode(D2D1_FILL_MODE_WINDING);
    }
    return _sink.Get();
}

void CanvasTarget::endFigure(D2D1_FIGURE_END end) {
    if (_inFigure) _sink->EndFigure(end);
    _inFigure = false;
}

ComPtr<ID2D1PathGeometry> CanvasTarget::takePath() {
    if (!_sink) return nullptr;
    endFigure(D2D1_FIGURE_END_OPEN);
    _sink->Close();
    _sink.Reset();
    return std::move(_path);
}

void CanvasTarget::pushLayer(ID2D1Geometry* mask) {
    D2D1_LAYER_PARAMETERS1 layer{};
    layer.contentBounds = D2D1::InfiniteRect();
    layer.geometricMask = mask;
    layer.maskAntialiasMode = D2D1_ANTIALIAS_MODE_PER_PRIMITIVE;
    layer.maskTransform = D2D1::Matrix3x2F::Identity();
    layer.opacity = 1.0f;
    _context->PushLayer(layer, nullptr);
    _pushed.push_back(Pushed::Layer);
}

void CanvasTarget::pop(bool all) {
    while (!_pushed.empty()) {
        const Pushed last = _pushed.back();
        _pushed.pop_back();
        if (last == Pushed::Clip) _context->PopAxisAlignedClip();
        if (last == Pushed::Layer) _context->PopLayer();
        if (last == Pushed::Scope) {
            _shadows.pop_back();
            if (!all) return;
        }
    }
}

template <class Draw>
void CanvasTarget::paint(Draw&& draw) {
    const Shadow& shadow = _shadows.back();
    if (shadow.colour.a > 0.0) {
        // Recorded by a context of its own: this one may be inside a clip, and
        // cannot change its target there.
        if (!_shadowContext) {
            ComPtr<ID2D1Device> device;
            _context->GetDevice(&device);
            device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &_shadowContext);
        }
        ComPtr<ID2D1CommandList> shape;
        ComPtr<ID2D1Effect> effect;
        if (_shadowContext && SUCCEEDED(_shadowContext->CreateCommandList(&shape)) &&
            SUCCEEDED(_context->CreateEffect(CLSID_D2D1Shadow, &effect))) {
            _shadowContext->SetTarget(shape.Get());
            _shadowContext->BeginDraw();
            draw(_shadowContext.Get());
            _shadowContext->EndDraw();
            _shadowContext->SetTarget(nullptr);
            shape->Close();
            effect->SetInput(0, shape.Get());
            // Core Graphics' blur, which the pictures give, is twice this.
            effect->SetValue(D2D1_SHADOW_PROP_BLUR_STANDARD_DEVIATION, f(shadow.blur / 2.0));
            const D2D1_COLOR_F c = d2dColour(shadow.colour);
            effect->SetValue(D2D1_SHADOW_PROP_COLOR, D2D1_VECTOR_4F{c.r, c.g, c.b, c.a});
            const D2D1_POINT_2F offset{f(shadow.right), f(-shadow.up)};
            _context->DrawImage(effect.Get(), &offset);
        }
    }
    draw(_context.Get());
}

ComPtr<ID2D1GradientStopCollection> CanvasTarget::stops(const std::vector<GradientStop>& stops) {
    std::vector<D2D1_GRADIENT_STOP> all(stops.size());
    std::transform(stops.begin(), stops.end(), all.begin(),
                   [](const GradientStop& s) { return D2D1_GRADIENT_STOP{f(s.at), d2dColour(s.colour)}; });
    ComPtr<ID2D1GradientStopCollection1> made;
    _context->CreateGradientStopCollection(all.data(), static_cast<UINT32>(all.size()), D2D1_COLOR_SPACE_SRGB,
                                           D2D1_COLOR_SPACE_SRGB, D2D1_BUFFER_PRECISION_8BPC_UNORM,
                                           D2D1_EXTEND_MODE_CLAMP, D2D1_COLOR_INTERPOLATION_MODE_STRAIGHT, &made);
    return made;
}

void CanvasTarget::fillBand(Point from, Point to, ID2D1Brush* brush) {
    const double dx = to.x - from.x, dy = to.y - from.y, length = std::hypot(dx, dy);
    if (length <= 0.0) return;
    // Across the band, far past both sides.
    const double ax = -dy / length * kFar, ay = dx / length * kFar;
    ComPtr<ID2D1PathGeometry> band;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(d2dFactory()->CreatePathGeometry(&band)) || FAILED(band->Open(&sink))) return;
    sink->BeginFigure(at(Point{from.x + ax, from.y + ay}), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine(at(Point{to.x + ax, to.y + ay}));
    sink->AddLine(at(Point{to.x - ax, to.y - ay}));
    sink->AddLine(at(Point{from.x - ax, from.y - ay}));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();
    _context->FillGeometry(band.Get(), brush);
}

// --- Canvas ---

void Canvas::save() {
    CanvasTarget& t = target(_context);
    t._pushed.push_back(CanvasTarget::Pushed::Scope);
    t._shadows.push_back(t._shadows.back());
}

void Canvas::restore() { target(_context).pop(false); }

void Canvas::setShadow(const Shadow& shadow) { target(_context)._shadows.back() = shadow; }

void Canvas::clear(const Rect& rect, Colour colour) {
    CanvasTarget& t = target(_context);
    t._context->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
    t._context->FillRectangle(t.at(rect), t.brush(colour));
    t._context->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
}

void Canvas::fillRects(const Rect* rects, size_t count, Colour colour) {
    CanvasTarget& t = target(_context);
    ID2D1SolidColorBrush* brush = t.brush(colour);
    t.paint([&](ID2D1DeviceContext* context) {
        for (size_t i = 0; i < count; ++i) {
            if (!rects[i].empty()) context->FillRectangle(t.at(rects[i]), brush);
        }
    });
}

void Canvas::fillEllipse(const Rect& bounds, Colour colour) {
    CanvasTarget& t = target(_context);
    const D2D1_ELLIPSE ellipse{t.at(Point{bounds.midX(), bounds.midY()}), f(bounds.w / 2), f(bounds.h / 2)};
    ID2D1SolidColorBrush* brush = t.brush(colour);
    t.paint([&](ID2D1DeviceContext* context) { context->FillEllipse(ellipse, brush); });
}

void Canvas::moveTo(Point p) {
    CanvasTarget& t = target(_context);
    ID2D1GeometrySink* path = t.path();
    t.endFigure(D2D1_FIGURE_END_OPEN);
    path->BeginFigure(t.at(p), D2D1_FIGURE_BEGIN_FILLED);
    t._inFigure = true;
}

void Canvas::lineTo(Point p) {
    CanvasTarget& t = target(_context);
    if (t._inFigure) t.path()->AddLine(t.at(p));
}

void Canvas::curveTo(Point control1, Point control2, Point p) {
    CanvasTarget& t = target(_context);
    if (t._inFigure) t.path()->AddBezier({t.at(control1), t.at(control2), t.at(p)});
}

void Canvas::closePath() {
    CanvasTarget& t = target(_context);
    if (t._inFigure) t.endFigure(D2D1_FIGURE_END_CLOSED);
}

void Canvas::addRoundedRect(const Rect& rect, double radius) {
    CanvasTarget& t = target(_context);
    const D2D1_RECT_F r = t.at(rect);
    const float c = f(std::min({radius, rect.w / 2, rect.h / 2}));
    ID2D1GeometrySink* path = t.path();
    t.endFigure(D2D1_FIGURE_END_OPEN);
    const auto corner = [&](float x, float y) {
        path->AddArc({{x, y}, {c, c}, 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL});
    };
    path->BeginFigure({r.left + c, r.top}, D2D1_FIGURE_BEGIN_FILLED);
    path->AddLine({r.right - c, r.top});
    corner(r.right, r.top + c);
    path->AddLine({r.right, r.bottom - c});
    corner(r.right - c, r.bottom);
    path->AddLine({r.left + c, r.bottom});
    corner(r.left, r.bottom - c);
    path->AddLine({r.left, r.top + c});
    corner(r.left + c, r.top);
    path->EndFigure(D2D1_FIGURE_END_CLOSED);
}

void Canvas::addArc(Point centre, double radius, double from, double to) {
    CanvasTarget& t = target(_context);
    const auto point = [&](double angle) {
        return t.at(Point{centre.x + radius * std::cos(angle), centre.y + radius * std::sin(angle)});
    };
    constexpr double kPi = 3.14159265358979323846;
    ID2D1GeometrySink* path = t.path();
    if (t._inFigure) path->AddLine(point(from));
    else path->BeginFigure(point(from), D2D1_FIGURE_BEGIN_FILLED);
    t._inFigure = true;
    path->AddArc({point(to), {f(radius), f(radius)}, 0.0f,
                  t._up ? D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE : D2D1_SWEEP_DIRECTION_CLOCKWISE,
                  to - from > kPi ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL});
}

void Canvas::fill(Colour colour) {
    CanvasTarget& t = target(_context);
    const ComPtr<ID2D1PathGeometry> path = t.takePath();
    if (!path) return;
    ID2D1SolidColorBrush* brush = t.brush(colour);
    t.paint([&](ID2D1DeviceContext* context) { context->FillGeometry(path.Get(), brush); });
}

void Canvas::stroke(const Stroke& stroke) {
    CanvasTarget& t = target(_context);
    const ComPtr<ID2D1PathGeometry> path = t.takePath();
    if (!path) return;
    ID2D1SolidColorBrush* brush = t.brush(stroke.colour);
    t.paint([&](ID2D1DeviceContext* context) {
        context->DrawGeometry(path.Get(), brush, f(stroke.width), strokeStyle(stroke));
    });
}

void Canvas::fillAndStroke(Colour fill, const Stroke& stroke) {
    CanvasTarget& t = target(_context);
    const ComPtr<ID2D1PathGeometry> path = t.takePath();
    if (!path) return;
    ID2D1SolidColorBrush* brush = t.brush(fill);
    t.paint([&](ID2D1DeviceContext* context) { context->FillGeometry(path.Get(), brush); });
    brush = t.brush(stroke.colour);
    t.paint([&](ID2D1DeviceContext* context) {
        context->DrawGeometry(path.Get(), brush, f(stroke.width), strokeStyle(stroke));
    });
}

void Canvas::clip() {
    CanvasTarget& t = target(_context);
    if (const ComPtr<ID2D1PathGeometry> path = t.takePath()) t.pushLayer(path.Get());
}

void Canvas::clip(const Rect* rects, size_t count) {
    CanvasTarget& t = target(_context);
    if (count == 1) {
        t._context->PushAxisAlignedClip(t.at(rects[0]), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        t._pushed.push_back(CanvasTarget::Pushed::Clip);
        return;
    }
    ComPtr<ID2D1PathGeometry> all;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(d2dFactory()->CreatePathGeometry(&all)) || FAILED(all->Open(&sink))) return;
    for (size_t i = 0; i < count; ++i) {
        const D2D1_RECT_F r = t.at(rects[i]);
        sink->BeginFigure({r.left, r.top}, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine({r.right, r.top});
        sink->AddLine({r.right, r.bottom});
        sink->AddLine({r.left, r.bottom});
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    }
    sink->Close();
    t.pushLayer(all.Get());
}

void Canvas::strokeCircle(Point centre, double radius, const Stroke& stroke) {
    CanvasTarget& t = target(_context);
    ID2D1SolidColorBrush* brush = t.brush(stroke.colour);
    t.paint([&](ID2D1DeviceContext* context) {
        context->DrawEllipse({t.at(centre), f(radius), f(radius)}, brush, f(stroke.width), strokeStyle(stroke));
    });
}

void Canvas::linearGradient(Point from, Point to, Colour first, Colour second) {
    linearGradient(from, to, {{0.0, first}, {1.0, second}});
}

void Canvas::linearGradient(Point from, Point to, const std::vector<GradientStop>& stops) {
    CanvasTarget& t = target(_context);
    const ComPtr<ID2D1GradientStopCollection> collection = t.stops(stops);
    ComPtr<ID2D1LinearGradientBrush> brush;
    if (!collection ||
        FAILED(t._context->CreateLinearGradientBrush(D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES{t.at(from), t.at(to)},
                                                     collection.Get(), &brush))) {
        return;
    }
    t.fillBand(from, to, brush.Get());
}

void Canvas::radialGradient(Point centre, double radius, Colour inner, Colour outer) {
    CanvasTarget& t = target(_context);
    const ComPtr<ID2D1GradientStopCollection> collection = t.stops({{0.0, inner}, {1.0, outer}});
    ComPtr<ID2D1RadialGradientBrush> brush;
    if (!collection ||
        FAILED(t._context->CreateRadialGradientBrush(
            D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES{t.at(centre), {0.0f, 0.0f}, f(radius), f(radius)}, collection.Get(), &brush))) {
        return;
    }
    t._context->FillRectangle(D2D1::RectF(f(-kFar), f(-kFar), f(kFar), f(kFar)), brush.Get());
}

FontHeight Canvas::fontHeight(const Font& font) {
    return {kAscent * font.size, kDescent * font.size};
}

Size Canvas::textSize(const std::string& text, const Font& font) {
    const TextPiece& piece = pieceOf(text, font);
    return {piece.width, piece.ascent + piece.descent};
}

Size Canvas::textSize(const std::vector<TextRun>& runs) {
    const TextLine line = lineOf(runs);
    return {line.width, line.ascent + line.descent};
}

void Canvas::drawText(const std::string& text, Point corner, const Font& font, Colour colour) {
    drawText({TextRun{text, font, colour}}, corner);
}

void Canvas::drawText(const std::vector<TextRun>& runs, Point corner) {
    CanvasTarget& t = target(_context);
    const TextLine line = lineOf(runs);
    const D2D1_POINT_2F origin = t.at(t._up ? Point{corner.x, corner.y + line.ascent + line.descent} : corner);
    double x = 0.0;
    for (size_t i = 0; i < runs.size(); ++i) {
        const TextPiece& piece = line.pieces[i];
        if (!piece.layout) continue;
        const double top = line.ascent - runs[i].raise - piece.baseline;
        ID2D1SolidColorBrush* brush = t.brush(runs[i].colour);
        t.paint([&](ID2D1DeviceContext* context) {
            context->DrawTextLayout({f(origin.x + x), f(origin.y + top)}, piece.layout.Get(), brush);
        });
        x += piece.width;
    }
}

} // namespace kathos::ui
