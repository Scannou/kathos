#!/usr/bin/env bash
# Make the logo's filled files from the stroked sources:
#   assets/brand/kathos-logo/stroke/<name>.svg -> outline/<name>.svg
#   and, for the lockup, readme/kathos-lockup-{dark,light}.svg
# Only after a stroke file changed; the results are committed.
#
#   scripts/logo-outline.sh kathos-lockup kathos-wordmark
#
# Inkscape turns the strokes into one filled shape (strokes outlined, then
# united, so overlaps cannot cancel under the nonzero fill rule).
# logo-flatten.py then applies transforms and turns arcs into curves: the
# app's parser reads only M L H V Q C Z.
# Needs Inkscape and Python with svgelements:
#   python3 -m venv /tmp/logo-venv && /tmp/logo-venv/bin/pip install svgelements
#   PYTHON=/tmp/logo-venv/bin/python scripts/logo-outline.sh kathos-lockup
set -euo pipefail
cd "$(dirname "$0")/.."

INKSCAPE=${INKSCAPE:-inkscape}
PYTHON=${PYTHON:-python3}
LOGO=assets/brand/kathos-logo
command -v "$INKSCAPE" >/dev/null || { echo "inkscape not found" >&2; exit 1; }
"$PYTHON" -c 'import svgelements' 2>/dev/null || { echo "$PYTHON has no svgelements" >&2; exit 1; }

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

ungroup="select-all:all;selection-ungroup"
for name in "$@"; do
    src=$LOGO/stroke/$name.svg
    read -r w h < <(sed -n 's/.*viewBox="0 0 \([0-9.]*\) \([0-9.]*\)".*/\1 \2/p' "$src" | head -1)
    "$INKSCAPE" "$src" --export-plain-svg --export-filename="$tmp/$name.svg" \
        --actions="$ungroup;$ungroup;$ungroup;select-all:all;object-to-path;select-all:all;object-stroke-to-path;select-all:all;path-union" \
        2>/dev/null
    "$PYTHON" -I scripts/logo-flatten.py "$tmp/$name.svg" "$w" "$h" currentColor "$LOGO/outline/$name.svg"
    if [[ $name == kathos-lockup ]]; then
        "$PYTHON" -I scripts/logo-flatten.py "$tmp/$name.svg" "$w" "$h" '#4CFF7C' "$LOGO/readme/$name-dark.svg"
        "$PYTHON" -I scripts/logo-flatten.py "$tmp/$name.svg" "$w" "$h" '#1B8A3A' "$LOGO/readme/$name-light.svg"
    fi
done
