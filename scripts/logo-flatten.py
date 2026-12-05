"""Inkscape outline SVG -> the logo format the app parses (render/common/src/Logo.mm).
Called by scripts/logo-outline.sh; needs svgelements (pip install svgelements).

Usage: logo-flatten.py <inkscape-outline.svg> <width> <height> <fill> <out.svg>

Output: one <svg> with the given viewBox and fill, one <path> per filled
shape, absolute M L C Q Z only (arcs become cubics, transforms are applied).
"""
import sys

from svgelements import SVG, Arc, Close, CubicBezier, Line, Move, Path, QuadraticBezier, Shape

src, width, height, fill, out = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5]


def num(v):
    s = f"{v:.3f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def pt(p):
    return f"{num(p.x)},{num(p.y)}"


svg = SVG.parse(src, reify=True)
paths = []
for el in svg.elements():
    if not isinstance(el, Shape):
        continue
    if el.fill is None or el.fill.value is None:
        continue  # only filled shapes: the outlines
    path = Path(el)
    path.reify()
    path.approximate_arcs_with_cubics()
    parts = []
    for seg in path:
        if isinstance(seg, Move):
            parts.append(f"M{pt(seg.end)}")
        elif isinstance(seg, Close):
            parts.append("Z")
        elif isinstance(seg, Line):
            parts.append(f"L{pt(seg.end)}")
        elif isinstance(seg, CubicBezier):
            parts.append(f"C{pt(seg.control1)} {pt(seg.control2)} {pt(seg.end)}")
        elif isinstance(seg, QuadraticBezier):
            parts.append(f"Q{pt(seg.control)} {pt(seg.end)}")
        elif isinstance(seg, Arc):
            raise SystemExit("arc left after approximation")
        else:
            raise SystemExit(f"unexpected segment {type(seg).__name__}")
    if parts:
        paths.append(" ".join(parts))

with open(out, "w") as f:
    f.write(f'<svg fill="{fill}" xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" '
            f'width="{width}" height="{height}">\n')
    for d in paths:
        f.write(f'  <path d="{d}"/>\n')
    f.write("</svg>\n")
print(f"{out}: {len(paths)} paths")
