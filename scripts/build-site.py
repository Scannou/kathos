#!/usr/bin/env python3
"""Build the web page: copy site/ and put the releases from CHANGELOG.md into it: what is new in
the latest ones, and the downloads of those before the latest.

usage: scripts/build-site.py <output dir>      e.g. build/site
Preview: python3 -m http.server -d build/site
"""
import datetime
import html
import pathlib
import re
import shutil
import sys

RELEASES = 3
MARKER = "<!-- changelog: filled in by scripts/build-site.py -->"
EARLIER_MARKER = "<!-- earlier versions: filled in by scripts/build-site.py -->"
DOWNLOAD = "https://github.com/Scannou/kathos/releases/download"
FIRST_LISTED = (0, 3, 0)    # the first signed one
FIRST_WINDOWS = (0, 3, 4)


def inline(text):
    text = html.escape(text, quote=False)
    text = re.sub(r"`([^`]+)`", r"<code>\1</code>", text)
    text = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", text)
    return re.sub(r"\[([^\]]+)\]\((https?://[^)\s\"]+)\)", r'<a href="\2">\1</a>', text)


def blocks(body):
    """Headings, bullets and paragraphs, with their wrapped lines joined."""
    kind, lines = None, []
    for line in body.splitlines() + [""]:
        starts = "h" if line.startswith("### ") else "li" if line.startswith("- ") else None
        if starts or not line.strip():
            if lines:
                yield kind, " ".join(lines)
            kind, lines = starts, [line.split(" ", 1)[1].strip()] if starts else []
        else:
            kind = kind or "p"
            lines.append(line.strip())


def time_html(date):
    day = datetime.date.fromisoformat(date)
    return f'<time datetime="{date}">{day.day} {day:%B %Y}</time>'


def earlier_html(releases):
    rows = []
    for version, date, _ in releases:
        number = tuple(int(n) for n in version.split("."))
        if number < FIRST_LISTED:
            continue
        name = f"{DOWNLOAD}/v{version}/Kathos-Plugins-{version}"
        links = [f'<a href="{name}.pkg">macOS</a>']
        if number >= FIRST_WINDOWS:
            links.append(f'<a href="{name}-Windows.exe">Windows (beta)</a>')
        rows.append(f'<tr><th scope="row">{version}</th><td>{time_html(date)}</td><td>{", ".join(links)}</td></tr>')
    return "\n".join(["<table>", *rows, "</table>"]) if rows else ""


def release_html(version, date, body):
    out = [f'<article class="release"><h3>{version}</h3>{time_html(date)}<div>']
    in_list = False
    for kind, text in blocks(body):
        if in_list != (kind == "li"):
            out.append("</ul>" if in_list else "<ul>")
            in_list = not in_list
        tag = "h4" if kind == "h" else kind
        out.append(f"<{tag}>{inline(text)}</{tag}>")
    if in_list:
        out.append("</ul>")
    return "\n".join(out + ["</div></article>"])


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    root = pathlib.Path(__file__).resolve().parent.parent
    out = pathlib.Path(sys.argv[1])
    changelog = (root / "CHANGELOG.md").read_text(encoding="utf-8")
    changelog = re.sub(r"^\[[^\]]+\]: .*$", "", changelog, flags=re.M)
    found = re.findall(r"^## \[(\d[^\]]*)\] - (\d{4}-\d\d-\d\d)\n(.*?)(?=^## |\Z)", changelog, re.M | re.S)
    if not found:
        sys.exit("no releases found in CHANGELOG.md")
    shutil.copytree(root / "site", out, dirs_exist_ok=True)
    page = (out / "index.html").read_text(encoding="utf-8")
    for marker, text in ((MARKER, "\n".join(release_html(*r) for r in found[:RELEASES])),
                         (EARLIER_MARKER, earlier_html(found[1:]))):
        if page.count(marker) != 1:
            sys.exit(f"site/index.html must contain once: {marker}")
        page = page.replace(marker, text)
    (out / "index.html").write_text(page, encoding="utf-8")


main()
