#!/usr/bin/env bash
# Render the standalone apps' icons: assets/brand/app-icons/<name>.svg ->
# <name>.icns and, for Windows, <name>.ico next to it. Both are committed, so
# this only runs after an icon's SVG changed. Needs Inkscape and ImageMagick
# (brew install --cask inkscape; brew install imagemagick).
set -euo pipefail
cd "$(dirname "$0")/../assets/brand/app-icons"

INKSCAPE=${INKSCAPE:-inkscape}
command -v "$INKSCAPE" >/dev/null || { echo "inkscape not found" >&2; exit 1; }
command -v magick >/dev/null || { echo "imagemagick not found" >&2; exit 1; }

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

for svg in *.svg; do
    name=${svg%.svg}
    set_dir="$tmp/$name.iconset"
    mkdir -p "$set_dir"
    # Every size is rendered from the SVG, not scaled down from the largest.
    for size in 16 32 128 256 512; do
        "$INKSCAPE" "$svg" --export-type=png -w "$size" -h "$size" \
            --export-filename="$set_dir/icon_${size}x${size}.png" 2>/dev/null
        "$INKSCAPE" "$svg" --export-type=png -w $((size * 2)) -h $((size * 2)) \
            --export-filename="$set_dir/icon_${size}x${size}@2x.png" 2>/dev/null
    done
    iconutil --convert icns --output "$name.icns" "$set_dir"
    magick "$set_dir/icon_16x16.png" "$set_dir/icon_32x32.png" \( "$set_dir/icon_128x128.png" -resize 48x48 \) \
        "$set_dir/icon_32x32@2x.png" "$set_dir/icon_128x128.png" "$set_dir/icon_256x256.png" "$name.ico"
    echo "$name.icns, $name.ico"
done
