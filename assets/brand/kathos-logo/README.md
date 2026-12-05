# Kathos logo — Lissajous 3:1 mark, light tracked KATHOS wordmark

Single colour. Every file paints with `currentColor`, so the theme decides the colour.
The default phosphor green is `#4CFF7C`.

## Which file where

| File | Use at | Notes |
|---|---|---|
| `kathos-lockup.svg` | Settings panel header, 24 px tall (148×24) | small mark + "KATHOS" at header weight (letters a little heavier than the wordmark, so they hold at 24 px); put "Spectrum" / "Scope" and the version in UI text next to it |
| `kathos-mark.svg` | 48 px and up (About dialog, app icon) | ring + figure |
| `kathos-mark-small.svg` | 20–40 px | figure only, heavier line |
| `kathos-mark-16.svg` | 16 px | figure only, heaviest line |
| `kathos-wordmark.svg` | lettering on its own | 688×112, light (stroke 6) and widely spaced: for large use (README hero, About, website) |

## Two variants of each file

- `outline/` — strokes converted to filled paths (`fill="currentColor"`). **Use these in the plugin**: no stroke rendering, so they scale identically in every renderer.
- `stroke/` — the editable source (stroked paths, `stroke="currentColor"`). Keep these for future edits.

After editing a stroke file, run `scripts/logo-outline.sh <name>` to remake
its outline file (and, for the lockup, the `readme/` files). The app reads
only `<path d>` with M L H V Q C Z, which the script makes sure of.

To recolour in code, replace `currentColor` with the theme colour (or set the
fill on the parsed drawable).

The glow from the design canvas is not baked in. If it's wanted, draw it at
render time (a blurred copy of the same path underneath, in the same colour at
lower alpha).

Keep at least the mark's ring radius × 0.25 of clear space around the lockup;
don't stretch, rotate, or add a second colour.

## readme/

`kathos-lockup-dark.svg` and `kathos-lockup-light.svg`: the outline lockup with the
colour filled in (`#4CFF7C` and `#1B8A3A`), for the project README. GitHub
shows SVGs as images, where `currentColor` would come out black.
