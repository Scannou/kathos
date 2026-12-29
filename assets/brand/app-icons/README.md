# App icons

One icon per standalone app. Each is the Kathos mark's ring as a round CRT screen
on a dark tile, showing what the app shows, in one phosphor colour:

| File | App | Colour | On the screen |
|---|---|---|---|
| `kathos-spectrum` | Kathos Analyzer | P7 blue `#6FB7FF` | a spectrum curve over its filled area |
| `kathos-scope` | Kathos Vectorscope | P31 green `#4CFF7C` | the mark's own 3:1 Lissajous figure |
| `kathos-spectrogram` | Kathos Spectrogram | P3 amber `#FFB000` | three notes, each a fundamental with its harmonics |
| `kathos-meter` | Kathos Meter | P4 white `#E6EDF2` | the scale of a VU face, heavier above 0 VU, and its needle |
| `kathos-tuner` | Kathos Tuner | P31 green `#4CFF7C` | a ±50 cent arc with its in-tune zone and the needle at 0, and a pitch history that starts sharp and settles |
| `kathos-compass` | Kathos Compass | P3 amber `#FFB000` | a note wheel: twelve spokes from an inner ring, a C major chord long (C, E, G) with E leaning a little sharp, slot marks round the rim |
| `kathos-waveform` | Kathos Waveform | P7 blue `#6FB7FF` | a wave as mirrored bars: two hits with their tails, brighter inside, as its RMS level |
| `kathos-suite` | Kathos Suite | P4 white `#E6EDF2` ring and dividers | the four panels as the app first shows them, each a small figure in its own app's colour (the meter as two level bars) |

The `.svg` is the source (1024 × 1024; the tile is 824 × 824 at 100,100, as
macOS lays app icons out). The `.icns` is what the app bundle carries: CMake
copies `<target name>.icns` into each standalone app. The `.ico` is the same for
Windows. After editing an SVG, run `scripts/icons.sh` (needs Inkscape and
ImageMagick) and commit all three files.

The ring and the figure come from `../kathos-logo/stroke/kathos-mark.svg`: its
100 × 100 box is scaled by 6.4 into the middle of the tile. The icons keep
the mark's earlier, heavier lines (ring 2.5, figure 5 in that box; the mark
itself is now 1.5 and 3), so they hold up at Dock and Finder sizes.
