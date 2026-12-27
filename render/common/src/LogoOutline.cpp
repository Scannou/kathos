//
//  LogoOutline.cpp
//  kathos-render
//

#include "kathos/render/LogoOutline.h"

#include "kathos/render/LogoData.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

namespace kathos::ui {

namespace {

using Segment = LogoOutline::Segment;
using Kind = Segment::Kind;

// Numbers and commands of an SVG path's d attribute.
class PathReader {
public:
    explicit PathReader(std::string_view d) : _d(d) {}

    // The next command letter, or 0 at the end. A number where a command is
    // expected repeats the one before (after a move: a line).
    char command(char previous) {
        skip();
        if (_pos >= _d.size()) return 0;
        const char c = _d[_pos];
        if (!std::isalpha(static_cast<unsigned char>(c))) return previous == 'M' ? 'L' : previous;
        ++_pos;
        return c;
    }

    bool point(Point& p) { return number(p.x) && number(p.y); }

private:
    bool number(double& out) {
        skip();
        if (_pos >= _d.size()) return false;
        const char* start = _d.data() + _pos;
        char* end = nullptr;
        out = std::strtod(start, &end);
        _pos += static_cast<size_t>(end - start);
        return end != start;
    }

    void skip() {
        while (_pos < _d.size() && (std::isspace(static_cast<unsigned char>(_d[_pos])) || _d[_pos] == ',')) ++_pos;
    }

    std::string_view _d;
    size_t _pos = 0;
};

// Add one d attribute. The outlined logo files have M, L, C and Z only, all
// absolute; at anything else the path ends.
void addPath(std::vector<Segment>& out, std::string_view d) {
    PathReader r(d);
    char command = 0;
    while ((command = r.command(command)) != 0) {
        Segment s;
        switch (command) {
            case 'M':
            case 'L':
                s.kind = command == 'M' ? Kind::Move : Kind::Line;
                if (!r.point(s.p)) return;
                break;
            case 'C':
                s.kind = Kind::Curve;
                if (!r.point(s.control1) || !r.point(s.control2) || !r.point(s.p)) return;
                break;
            case 'Z': break;
            default: return;
        }
        out.push_back(s);
    }
}

// Value of attribute `name` in the tag starting at `tag`, or empty.
std::string_view attribute(std::string_view svg, size_t tag, std::string_view name) {
    const size_t end = svg.find('>', tag);
    const std::string key = " " + std::string(name) + "=\"";
    const size_t at = svg.find(key, tag);
    if (at == std::string_view::npos || at > end) return {};
    const size_t from = at + key.size();
    const size_t to = svg.find('"', from);
    return to == std::string_view::npos ? std::string_view{} : svg.substr(from, to - from);
}

LogoOutline parse(std::string_view svg) {
    LogoOutline out;
    const size_t root = svg.find("<svg");
    if (root != std::string_view::npos) {
        // viewBox="0 0 w h"
        const std::string box(attribute(svg, root, "viewBox"));
        double x = 0, y = 0;
        if (std::sscanf(box.c_str(), "%lf %lf %lf %lf", &x, &y, &out.size.w, &out.size.h) != 4) out.size = {};
    }
    for (size_t at = svg.find("<path"); at != std::string_view::npos; at = svg.find("<path", at + 5)) {
        addPath(out.segments, attribute(svg, at, "d"));
    }
    return out;
}

} // namespace

const LogoOutline& logoOutline(LogoKind kind) {
    static const LogoOutline lockup = parse(logo_data::kLockupSvg);
    static const LogoOutline mark = parse(logo_data::kMarkSvg);
    return kind == LogoKind::Lockup ? lockup : mark;
}

double logoWidth(LogoKind kind, double height) {
    const Size size = logoOutline(kind).size;
    return size.h > 0 ? std::ceil(height * size.w / size.h) : height;
}

void drawLogo(Canvas& canvas, LogoKind kind, const Rect& box, Colour colour) {
    const LogoOutline& logo = logoOutline(kind);
    if (logo.size.w <= 0 || logo.size.h <= 0) return;
    const double scale = std::min(box.w / logo.size.w, box.h / logo.size.h);
    const double top = box.y + (box.h - logo.size.h * scale) / 2.0;
    const auto at = [&](Point p) { return Point{box.x + p.x * scale, top + p.y * scale}; };
    for (const Segment& s : logo.segments) {
        switch (s.kind) {
            case Kind::Move: canvas.moveTo(at(s.p)); break;
            case Kind::Line: canvas.lineTo(at(s.p)); break;
            case Kind::Curve: canvas.curveTo(at(s.control1), at(s.control2), at(s.p)); break;
            case Kind::Close: canvas.closePath(); break;
        }
    }
    canvas.fill(colour);
}

} // namespace kathos::ui
