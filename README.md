<p>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/brand/kathos-logo/readme/kathos-lockup-dark.svg">
  <img alt="Kathos" src="assets/brand/kathos-logo/readme/kathos-lockup-light.svg" height="48">
</picture>
</p>

Seven audio analyzers for macOS and Windows: a spectrum analyzer, a
vectorscope, a spectrogram, a level meter, a tuner with a pitch history, the
twelve notes on a wheel (Compass) and a scrolling waveform colored by frequency.
Together in one window as Kathos Suite, or each on its own; as CLAP, VST3 and
Audio Unit plugins (Audio Unit on the Mac only) and standalone apps.
Audio passes through untouched, with zero latency.

The first four were ported from the foobar2000 components in
[fb2k-components-mac-suite](https://github.com/JendaT/fb2k-components-mac-suite).

Kathos was called P31 Plugins (p31-plugins) before 0.2.3, after P31, 
the green phosphor of oscilloscope tubes. Another audio plugin project already 
had that name, so it became Kathos, from the cathode-ray tube itself. 
The phosphor names live on in the colour themes.

Status: the latest release is 0.3.6, for macOS and, as a beta, for Windows.
macOS 12 or later (Apple silicon and Intel), Windows 10 (1809
or later) and 11 (64-bit).
Installers are on the [Releases](https://github.com/Scannou/kathos/releases) page.

Kathos is free. If it is useful to you, you can
[support it on Ko-fi](https://ko-fi.com/scannou).

## Kathos Suite

Vertical, Meter on Top (P3 amber) preset, which a new suite starts with: the
meter as a long strip, the waveform lined up with the spectrogram under it, the
vectorscope and the analyzer beside them:

![Kathos Suite, Vertical, Meter on Top (P3 amber) preset: the level meter across the top, the waveform over the spectrogram with every hit in the same place, the vectorscope over the analyzer](assets/screenshots/kathos-suite-meter-on-top.png)

Horizontal (Monokai) preset: the spectrogram over the analyzer's LED bars, the
vectorscope over the meter; the two plots on the left end at the same x:

![Kathos Suite: the spectrogram over the analyzer's LED bars, the vectorscope over the meter](assets/screenshots/kathos-suite.png)

Vertical, All Panels (P3 amber) preset: the spectrogram beside the analyzer
as a curve, the vectorscope over the meter, and under them the tuner (its
history left of the needle, lined up with the spectrogram above: the same
width and speed) and the compass with its chord shape:

![Kathos Suite, Vertical, All Panels (P3 amber) preset: the spectrogram and the analyzer side by side above, the vectorscope and meter on the right, the tuner and the compass below, the tuner's history under the spectrogram](assets/screenshots/kathos-suite-vertical-full.png)

A thin strip along the top of the screen, e.g. above your DAW (Thin Strip
presets):

![Kathos Suite, Thin Strip (Solarized) preset](assets/screenshots/kathos-suite-thin.png)

Or with analog VU meters:

![Kathos Suite, Thin Strip, Analog VU (Solarized) preset](assets/screenshots/kathos-suite-thin-vu.png)

- The analyzer, the vectorscope, the spectrogram and the meter as panels of
  one window, on the same audio; each panel is the plugin of that name, with
  its own settings and presets. The tuner, the compass and the waveform are
  panels too, hidden to begin with: tick them in Settings → General → Panels, or
  right-click → Panels. The tuner and the compass share
  one reference (A4): change it in either and both follow
- Drag the line between two panels to resize them; close to another line it snaps
  to it. Rest the mouse on it for three seconds and the whole line lights up,
  through every row whose line is there too, Kathos Meter's own included: drag it
  then and all of it moves
- Hover over a panel and drag its move handle (the arrows, top right) to put
  the panel somewhere else: on a side of another panel, in the middle of one
  to trade places, or along an edge of the window. The place lights up before
  you drop
- The × beside the handle hides a panel; right-click → Panels or the settings'
  General tab brings it back.
  A hidden panel does no work (the meter's loudness measurement pauses with
  it)
- An Analyzer and a Spectrogram stacked in one column end their plots at the
  same x, whatever labels each shows
- A Tuner right above or below a Spectrogram lines its history up with it:
  the same plot edges and the same scroll speed, so a note sits under its
  own trace. A Waveform there does the same, so every hit sits under its own
  spectrum
- Freeze, Gain and the standalone app's Source are shared by all panels
- Suite presets keep a whole setup, window size included: eight factory ones
  (above, plus Vertical, one with the meter at the bottom, and Classic) and your
  own. Suite Theme puts every panel on one theme

## Kathos Analyzer

![Kathos Analyzer, curve with the hover readout at 162 Hz](assets/screenshots/kathos-analyzer.png)

![Kathos Analyzer, 1/3-octave LED bars with afterglow and held peaks](assets/screenshots/kathos-analyzer-rta.png)

- Live curve and peak hold, or bars; color bars that brighten where the
  spectrum is loud
- Bars: a count of your choice, one per 2 points, or the 31 standard
  1/3-octave bands (20, 25, 31.5 ... 16k, 20k); optional LED segments whose
  unlit part glows briefly after the level falls
- Peaks held for a set time, or until you click the plot
- Hover readout: frequency, nearest note with cents, and level. The box
  sits by the mouse and its level holds for half a second, then glides down,
  so it can be read while the music moves; the dot stays on the curve. The
  level is the true one: the slope tilts the drawing only
- Overlapping windowed FFT (1024 to 32768 points, Hann or Blackman-Harris),
  vDSP with a pffft fallback
- Log, compact-bass log or linear frequency axis; adjustable slope (1 dB/oct
  by default), range (50 to 120 dB) and smoothing: RMS average, attack /
  decay, or peak (rises at once, falls at a set rate in dB/s, like a hardware
  analyzer; the Hardware RTA preset sets it all up). Curve and bars each keep
  their own smoothing: RMS and peak to begin with
- Auto gain: the top of the display follows the loudest level in 5 dB steps,
  so quiet material fills it too, and stays put through beats and quiet bars.
  Levels stay exact: the dB scale moves with it, and a small AUTO tag (which
  can be hidden) says auto gain is on
- Channels: mono, mid + side, left, right, or the louder of left and right;
  vertical layout

## Kathos Vectorscope

![Kathos Vectorscope, three-band trace and correlation meters](assets/screenshots/kathos-scope.png)

- Goniometer (mid / side) or Lissajous (left / right) with phosphor afterglow
- Trace in one colour or split into low / mid / high bands
- Correlation meter, single or per band, with a held range of recent swings
- Auto gain, adjustable afterglow, brightness and crossovers; label size

## Kathos Spectrogram

![Kathos Spectrogram, music in the Inferno colormap](assets/screenshots/kathos-spectrogram.png)

- Frequency over time, level as colour; the picture holds while the host is
  stopped or the display is frozen
- Reassigned analysis (default) keeps tonal lines thin, bass included, while
  kicks stay narrow in time; multi-resolution and standard modes
- Levels in dBFS with adjustable top level, range and slope; mid, left, right
  or side channel
- Auto gain: the top level follows the loudest level in 5 dB steps, so
  quiet material uses the whole colour range; the dB scale moves with it, with
  an AUTO tag
- Logarithmic, mel or linear frequency axis; vertical or horizontal, the
  horizontal one lining up with Kathos Analyzer. Frequency labels beside the
  plot or inside it, where they take no room
- In a host, lines at the bars and beats of the song if you like, as in Kathos
  Waveform
- Nine colormaps, a ramp per Kathos Analyzer theme, or four colours of your own

## Kathos Meter

| Digital (Studio theme) | Analog VU: Vintage and Dark faces |
|---|---|
| ![Kathos Meter, vertical: PEAK and LOUDNESS bar groups with their scales, below the divider integrated loudness with the trace of the last 60 seconds beside it, LRA, TP MAX, PLR, correlation and balance](assets/screenshots/kathos-meter.png) | ![Kathos Meter as two analog VU faces, Vintage](assets/screenshots/kathos-meter-analog.png)<br>![Kathos Meter as two analog VU faces, Dark](assets/screenshots/kathos-meter-analog-dark.png) |

![Kathos Meter, horizontal: the PEAK and LOUDNESS bars on the left, the figures in a column on the right](assets/screenshots/kathos-meter-horizontal.png)

- PEAK: L / R bars with RMS as the thick bar, the peak as a thin bar behind
  it and a white hold line, whose value is the number by each bar. A clip
  light per channel stays lit until clicked; it waits for 3 samples in a
  row at full scale, the usual test for a real clip, so a mastered track's
  single full-scale peaks leave it off (1 to 10 to choose)
- True peak (4x oversampled, as BS.1770 describes; on by default) or sample
  peak; dBFS up to +3 with the overs tinted red, or K-20 / K-14 / K-12
  scales, extended-top or linear spacing, LED segments
- LOUDNESS after BS.1770 / EBU R128: momentary (MOM) and short-term (ST)
  bars on their own −40 to 0 LUFS scale, blue up to the target (−14 LUFS by
  default) and amber above it. Gated integrated loudness, loudness range,
  the highest true peak (TP MAX) and PLR, and optionally how long it has
  been measuring. It keeps measuring while the plugin window is closed, and
  takes in a whole bounce however fast it runs (when the host says that it
  renders offline)
- Phase correlation and balance bars with their values
- A trace of the short-term loudness over the last 60 seconds beside the large
  integrated loudness, blue below the target and amber above it: point at it for
  the value there. Or small figures with a larger trace under them, or none (Show,
  in the settings). Where there is room below, PSR: the recent peak over the
  short-term loudness
- One meaning per colour: green level, amber near full scale or over the
  loudness target, red only for clipping
- Vertical or horizontal (or whichever fits the panel); on small panels the
  headers, the LUFS scale and the large figures give way to the bars.
  The divider before the figures can be dragged: to either side in a horizontal
  panel; up in a vertical one, where PSR and a higher trace come into the room
- Analog VU style: Vintage, Dark or theme-coloured needle faces, VU ballistics
  or DIN / BBC / Nordic style PPM, adjustable reference level, peak LED
- Clicking the bars or readouts resets the peaks and the clip lights, the
  loudness bars or figures start a new measurement; both are in the right-click
  menu too, with the switch between Digital and Analog VU. With Measurement time
  on, a button beside it does both

## Kathos Tuner

| Needle and history | History alone, 20 s, flats |
|---|---|
| ![Kathos Tuner: E4 on the needle, six plucked strings in the history, each labelled with where it settled](assets/screenshots/kathos-tuner.png) | ![Kathos Tuner, history alone: the note strip on top, six strings over 20 seconds](assets/screenshots/kathos-tuner-history.png) |

![Kathos Tuner with the bass line of a song: held notes, kicks, and a long slide from C3 down to C2](assets/screenshots/kathos-tuner-bass.png)

- A needle on a ±50 cent arc with the note under it, its neighbours either
  side, its cents ("live", or "settled" as the main number if you prefer)
  beside the other value, and its frequency with A4's; the needle, the
  note, the 0 zone, the settled mark and the history turn the in-tune
  colour within a tolerance you set (±3 cents to begin with). Live cents
  show a decimal only while the pitch holds still, and a doubtful reading
  (a hi-hat ringing, an attack) leaves the needle on the last clear note
- Past ±50 cents a held note keeps its name up to ±70: the arc extends
  there, dotted, on that side, and the neighbour the pitch is nearer to
  lights up with its own cents (G1 −56¢ is F♯ +44¢)
- Scale: Fine, where ±10 cents take about 40 % of each half of the arc so a
  few cents off reads clearly, or Linear, even over ±50. The FINE / LINEAR
  tag on the needle switches it
- Settled pitch: a plucked string starts sharp and falls back, so the tuner
  leaves out each note's first 150 ms and shows the median of the half second
  after it, the value to tune to. A mark on the arc, a readout beside the
  main one, and in the history a dashed line with the note's label
- History: cents from the nearest note against time (5 to 30 s), coloured in
  tune or off, each note labelled "E2 −3¢" where it starts, the latest
  highlighted, a marker on the right edge at the current pitch. Shows
  vibrato, drift and how a note settles; glides and attacks are drawn
  faint, and unclear readings and stray blips are left out. While a note
  settles beyond ±50 cents the range widens to ±75, and narrows again 2 s
  after; or it stays at ±50 or ±75 (History range). History detail:
  Clean (held notes), or More and Everything found as a last resort for
  dense mixes
- Or the history shows the bass line of a whole mix (Shows: Bass line): the
  loudest line between 25 and 200 Hz with the notes up the side, slides, short
  notes and kicks too, fainter where it is quieter. Its range fits the notes on
  screen, and every note has its name (Name every note; off, there are as many
  names as fit). To see what the bass does, not to tune by: a bass whose overtone is
  louder than its note shows an octave high
- Needle and history together, the history below, above, left or right of
  the needle; or either alone (right-click to switch)
- Reference A4 from 400 to 480 Hz (442 for orchestras, 415 for baroque),
  sharps or flats, lowest note from A0 (to begin with, for 808s and sub
  bass) up to C3 (a higher one answers faster),
  threshold, needle response, scale, history length and range, text size
- McLeod's pitch method: within a cent from A0 to C7, and a strong
  second or third harmonic does not make it read an octave or a fifth off.
  A bass note is measured again without what sounds above it, so it reads
  right inside a whole mix too

## Kathos Compass

| Chromatic | Circle of fifths |
|---|---|
| ![Kathos Compass: a C major chord over an E bass, named C/E in the middle, the spokes for C, E and G long, the chord shape through their tips](assets/screenshots/kathos-compass.png) | ![Kathos Compass in circle-of-fifths order with the chord shape: G7, its four notes side by side](assets/screenshots/kathos-compass-fifths.png) |

- The twelve notes round a wheel, whatever their octave, each a spoke as
  long as the note is loud (within a range of 18 to 60 dB of the loudest).
  Shows the notes of a chord, a riff or a whole mix at a glance
- Each spoke leans inside its slot by how far its note is off the tempered
  pitch, clockwise when sharp: a magnified scale (20 cents tilt half a slot)
  or the true one (50)
- Harmonics folded into their note: a C's overtones sound G and E, and
  folded they count towards the C, while a G played over a C bass keeps its
  level. Or every partial where it is heard
- The chord in the middle: Am7, Cmaj7, Bm7♭5 and so on, with the bass for
  inversions (C/E), its notes' names lit round the rim. Without a clear
  chord, the loudest note, small and muted, with its cents marked "avg"
  (an average over every octave; Kathos Tuner measures one note's tuning)
- Chromatic or circle-of-fifths order (a chord or a key makes one compact
  shape), and a chord shape through the spoke tips (on to begin with)
- Focus for whole tracks: only peaks that look like held notes count, so
  drum hits, noise and an 808's pitch sweep light no notes, while quiet
  passages still show
- Down to A0 (27.5 Hz), so an 808 or a sub bass counts; resolution for bass
  notes or for speed, release, reference A4, sharps or flats, text size

## Kathos Waveform

![Kathos Waveform: a drum loop in blue, left over right, the lows darkest and the highs brightest in the middle, red marks where it clips](assets/screenshots/kathos-waveform.png)

![The waveform over the spectrogram in Kathos Suite, with lines at the bars and beats of the host's song and the bars numbered](assets/screenshots/kathos-bars.png)

- The wave itself, scrolling: left over right, mid over side, or one signal
  (mid, left, right, side)
- In one color, or by frequency: each moment in the color of what dominates it,
  lows, mids or highs, with crossovers you can move
- In layers: lows, mids and highs as waves of their own, one inside the other. Or
  solid, brighter inside its RMS level and dimmer in the peaks beyond it, so punch
  and density show at a glance. Or a glow that fades towards the peaks. All with
  adjustable brightness
- A red mark where the signal clips (three samples in a row at 0 dBFS, as in
  Kathos Meter). With the top level above 0 dBFS, what goes over is red too
- Linear or decibel scale; top level from +12 to −30 dBFS, to see headroom or to
  magnify quiet material. Or auto gain, which sets it by the loudest peaks
- In a host, lines at the bars and beats of the song if you like, each bar with
  its number; they follow loops, tempo changes and time signatures
- Click and hold to read how long ago, and how loud each channel peaked there
- Scroll speed from an overview (15 points per second) to single transients
  (240); levels, times and channel names each on or off

## Settings

Every setting with a short explanation under it, in cards by topic. In Kathos
Suite one window has a tab per shown panel; here the Analyzer's:

![Kathos Suite settings, Analyzer tab](assets/screenshots/kathos-settings-analyzer.png)

<details>
<summary>The other tabs: General, Vectorscope, Spectrogram, Waveform, Meter, Tuner, Compass</summary>

![Kathos Suite settings, General tab](assets/screenshots/kathos-settings-general.png)

![Kathos Suite settings, Vectorscope tab](assets/screenshots/kathos-settings-vectorscope.png)

![Kathos Suite settings, Spectrogram tab](assets/screenshots/kathos-settings-spectrogram.png)

![Kathos Suite settings, Waveform tab](assets/screenshots/kathos-settings-waveform.png)

![Kathos Suite settings, Meter tab](assets/screenshots/kathos-settings-meter.png)

![Kathos Suite settings, Tuner tab](assets/screenshots/kathos-settings-tuner.png)

![Kathos Suite settings, Compass tab](assets/screenshots/kathos-settings-compass.png)

</details>

## Using the plugins

- **Settings**: hover over the editor and click the sliders icon (top right), or
  right-click anywhere. They open in a window of their own beside the editor,
  in cards by topic, with a short explanation under each setting; in Kathos
  Suite one window has a tab per shown panel, and the window takes the height
  each tab needs. Label sizes are under Appearance in every plugin. Everything is saved with the project.
  Right-click → About (or the app menu's About in the standalone apps) shows
  the version and licenses.
- **Presets**: the Presets button on the settings page (or the right-click
  menu) has factory presets, your own presets (saved in
  `~/Library/Audio/Presets/Kathos/<plugin>/`, on Windows in
  `%APPDATA%\Kathos\<plugin>\Presets`) and "Use Current Settings for New
  Instances". Loading a preset keeps the instance's light / dark appearance.
- **Parameters** (automatable): *Freeze* holds the picture still, *Gain*
  (±24 dB) changes the level the analyzer sees (in Kathos Meter it shifts every
  reading). Audio always passes through untouched. In Kathos Suite both apply
  to every panel at once.
- **Sync**: the picture waits for the output device, so that you see the audio
  when you hear it, also on Bluetooth headphones, which play it up to a third of
  a second late. On the Mac the delay is found by itself (in a DAW: that of the
  device the DAW plays on, macOS 14.2 or later); Settings → Sync → Adjust corrects
  it by hand, for headphones that report it wrong, and is remembered for each
  output device in all Kathos plugins and apps. In Kathos Suite it is on the
  General tab. The audio is never delayed, and a bounce is measured without it.
  On Windows, which does not tell the delay, set it by hand: Settings → Sync →
  Display delay.
- **Readout**: in Kathos Analyzer, hover over the spectrum for the frequency, the
  nearest note with its offset in cents, and the level; click to reset held
  peaks. In Kathos Spectrogram, click and hold for the frequency and nearest
  note; in Kathos Waveform for the time and the peaks; drag to scrub.
- **Themes**: P7 blue (Analyzer's default), P31 green, P3 amber and P4 white,
  named after CRT phosphors, Studio (neutral graphite), plus more colour presets. Theme and custom
  colours are drawn in Display P3, at full saturation on wide-gamut screens.
- **Appearance**: follow the system, or fixed light or dark per instance.
- **Size**: drag the grip in the bottom-right corner. The size is saved with
  the project.
- **Kathos Suite**: the arrangement of the panels is saved with the project, with
  every panel's settings. Right-click → Suite Presets saves and loads whole
  setups (the arrangement and every panel's settings), say one for the studio
  and one for playing live, and has "Use Current Settings for New Instances".
  Factory presets: Vertical, Meter on Top (P3 amber), which a new suite starts
  with, and Vertical, Meter at the Bottom, both for a whole screen, with the
  waveform, Horizontal (Monokai), Vertical (P3 amber), Vertical, All Panels (P3
  amber) with the tuner and the compass, Classic (P31 green) with the tuner, and two thin strips
  (Solarized, with an LED or an analog VU meter) to put along the top of the
  screen above the DAW.
  Right-click → Suite Theme puts every panel on one theme. Right-click →
  Panels has "Reset Layout". A panel's own presets (right-click → Analyzer
  Presets and so on) are those of its plugin: a preset saved in Kathos Analyzer
  shows up in the suite's Analyzer panel and the other way round.
- **Standalone apps**: they show everything the computer is playing (on the Mac
  from macOS 14.2; macOS asks once for permission to record system audio). The settings
  window's General tab (also the app menu's Settings…, ⌘,) has the Source:
  switch it to Input device to analyse an input instead, chosen there with its
  input channels, a pair or one alone (kept between launches, also while the device is not
  connected). The app follows the sample rate the device is set to; a rate
  chosen there is set on the device, for every app that uses it. When the
  device is unplugged the app says so and waits for you to choose what to
  listen to next. To analyse what an audio interface plays, send its output
  back to one of its inputs (on RME interfaces: Loopback in TotalMix FX) and
  pick that input's channels. On older macOS the apps show the input device.<br>
  ![How a standalone app gets the system audio: macOS sends the original, untouched, to the output driver, the audio interface's own mixer and the speakers, and a copy through a process tap to the Kathos app; the interface's loopback, chosen as Input device, is the other way in](assets/diagrams/system-audio.svg)
- **Hidden title bar** (standalone apps, macOS): untick General → Show title bar and
  the analyzers fill the whole window. Drag the window's top edge to move it,
  or hold ⌘ and drag anywhere; the close, minimize and zoom buttons appear
  while the pointer is over the top edge.
- **Keep on top** (standalone apps): tick General → Keep on top and the
  window stays above other apps' windows, for example as a strip over the
  DAW.

## Install

### macOS

Download `Kathos-Plugins-<version>.pkg` from the latest
[release](https://github.com/Scannou/kathos/releases/latest) and run it.
The installer is signed with a Developer ID and notarized by Apple, so it
opens with a double-click. (Releases before 0.3.0 were unsigned; their release
notes say how to open them.)

The installer's Installation Type step has four format groups, with a box per
plugin inside each group, all ticked to begin with. Untick what you do not want:
the ticked plugins are installed in the ticked formats, so you can install, say,
only Kathos Analyzer and Kathos Meter as VST3 and Audio Unit:

| Format | Installs to |
|---|---|
| CLAP | `/Library/Audio/Plug-Ins/CLAP` |
| VST3 | `/Library/Audio/Plug-Ins/VST3` |
| Audio Unit | `/Library/Audio/Plug-Ins/Components` |
| Standalone apps | `/Applications` |

To uninstall, delete `Kathos Analyzer.*`, `Kathos Vectorscope.*`, `Kathos Spectrogram.*`,
`Kathos Meter.*`, `Kathos Suite.*`, `Kathos Tuner.*`, `Kathos Compass.*` and `Kathos Waveform.*` from those folders, then
`pkgutil --pkgs | grep com.scannou.kathos | xargs -n1 sudo pkgutil --forget`.

### Windows (beta)

Download `Kathos-Plugins-<version>-Windows.exe` from the same
[release](https://github.com/Scannou/kathos/releases/latest) and run it. It is not
signed yet, so Windows may say "Windows protected your PC": click *More info*,
then *Run anyway*. The Installation Type step groups plugins by format and has
a box per plugin, all ticked to begin with. Untick what you do not want. When
updating, unticked plugins that are already installed stay on the PC:

| Format | Installs to |
|---|---|
| VST3 | `C:\Program Files\Common Files\VST3` |
| CLAP | `C:\Program Files\Common Files\CLAP` |
| Standalone apps | `C:\Program Files\Kathos` |

Uninstall it in Windows Settings → Apps. Different from the Mac: no Audio Units,
the title bar of the apps cannot be hidden, and the display delay for Bluetooth
headphones is set by hand.

## Feedback

Bugs and ideas: [GitHub Issues](https://github.com/Scannou/kathos/issues).
What is planned, the ports to Android, iOS and Linux too: [ROADMAP.md](ROADMAP.md).
Tested in Ableton Live and Bitwig on the Mac, and in Ableton Live on Windows 11. Every build passes
clap-validator and pluginval, on the Mac also the VST3 validator and `auval`, so other hosts should work too. Please report one that
does not, with the host's name and version.

## Requirements

To build it on the Mac (for Windows see [On Windows](#on-windows)):

- macOS 12+ (builds universal arm64 + x86_64)
- Xcode command line tools, CMake 3.25+, Ninja: `brew install cmake ninja`
- For validation: pluginval (`brew install --cask pluginval`)

## Build

```sh
scripts/bootstrap.sh          # submodules + clap-validator into tools/
cmake --preset dev            # Debug, native arch, build/dev
cmake --build --preset dev
```

`cmake --preset release` builds Release universal binaries into `build/release`.

Bundles land in `<build>/plugins/`. With `KATHOS_COPY_AFTER_BUILD=ON` (default for
`dev`) they are also copied to `~/Library/Audio/Plug-Ins/{CLAP,VST3,Components}`.
A host may load those instead of the installed ones in `/Library`: delete them
when you are done, or a later release can stay hidden behind an old build.

In CLion: open the folder, enable the `dev` CMake preset, build `kathos-spectrum_all`,
`kathos-scope_all`, `kathos-spectrogram_all`, `kathos-meter_all`, `kathos-tuner_all`,
`kathos-compass_all`, `kathos-waveform_all` or `kathos-suite_all`.

## Test

```sh
ctest --preset dev                                   # core unit tests (doctest)
cmake --preset tsan && cmake --build --preset tsan && ctest --preset tsan
cmake --preset asan && cmake --build --preset asan && ctest --preset asan
```

The core with its tests, the pictures and the analyzers' editors are plain C++ and
build on Linux and Windows too, without the plugins; only the `clap`, `doctest` and
`pffft` submodules are needed:

```sh
cmake -B build/core -DCMAKE_BUILD_TYPE=Release -DKATHOS_BUILD_PLUGINS=OFF
cmake --build build/core --config Release
ctest --test-dir build/core -C Release
```

### On Windows

Every plugin builds as VST3, CLAP and app. With Visual Studio 2022 and CMake,
from Git Bash:

```sh
git config --global core.autocrlf false     # before cloning: the patches need it
scripts/bootstrap.sh
cmake -B build/windows -DKATHOS_BUILD_PLUGINS=ON -DKATHOS_COPY_AFTER_BUILD=OFF
cmake --build build/windows --config Release
build/windows/dev/Release/kathos-snapshot.exe "<the .clap>" pictures
```

`kathos-snapshot` opens the editor in a window, plays a chord into it, resizes and
scales it, uses its menu, settings and presets and saves a picture of each. CI does
all this and keeps the plugins and apps (`Kathos-Windows-test`), an installer
(`Kathos-Windows-installer`, from `scripts/windows-installer.iss` with Inno Setup)
and for two weeks the pictures (`Windows-pictures`), each with the date and time of
the build after its name. A run started by hand (Actions, CI, Run workflow) also keeps
`Kathos-Windows-check`, the same check to run on a PC, and, as a release does,
`Kathos-Windows-symbols` to read crash reports with.

## Look at an editor without a DAW

```sh
build/dev/dev/kathos-snapshot "build/dev/plugins/Kathos Vectorscope.clap" scope.png mix 2
```

Loads the plugin, opens its editor, plays a test signal for the given seconds
and saves the editor as PNG. Signals: `mix`, `mono`, `left`, `wide`, `antiphase`,
`silence` (for the scope), `sine`, `tones`, `white` (for the spectrum), `sweep`
(for the spectrogram), or
`file:<path>` with raw stereo float32 audio at 48 kHz
(`ffmpeg -i song.wav -f f32le -ac 2 -ar 48000 song.f32`). Optional width and
height follow the seconds; a trailing `settings [scroll]` opens the settings
window and saves that instead of the editor.

| Variable | Effect |
|---|---|
| `KATHOS_STATE=<file>` | load settings text (`key=value` lines) as the plugin state first |
| `KATHOS_TAB=<title>` | with `settings`: pick that tab of the settings window (Kathos Suite) |
| `KATHOS_SELECT=<item>` | pick that item in a settings pop-up |
| `KATHOS_HOVER=x,y` | put the mouse at that fraction of the editor (hover readout; held down on the spectrogram and the waveform) |
| `KATHOS_DRAG=dx,dy` | drag the resize grip, with the host resizing like a DAW |
| `KATHOS_ABOUT=1` | save the About dialog instead of the editor |
| `KATHOS_HOLD=1` | stop the audio a second before the capture, as a stopped DAW does |
| `KATHOS_CLICK=x,y[,dx[,dy]]` | click the editor at that fraction (0,0 is top left) just before the capture: resets Kathos Meter's bars or figures. With `dx,dy`, drag from there by that many points, right and down: Kathos Meter's divider |
| `KATHOS_DUMP_STATE=1` | print the saved state at the end |
| `KATHOS_FRAME=1` | with `settings`: save the window with its title bar |
| `KATHOS_SONG=tempo[,num,denom[,from]]` | play a song at that tempo, in that time signature (4,4), from that beat on, for bar and beat lines (`beat_lines=1` in the settings) |
| `KATHOS_ORIGIN=x,y` | put the window at that place on the screen |
| `KATHOS_LIVE=1` | draw as in a host, Metal included, for measuring; what Metal draws is missing from the PNG |

The plugins themselves read three more, in any host: `KATHOS_ANALYZER_CPU=1` and
`KATHOS_SCOPE_CPU=1` draw the Analyzer and the Vectorscope without Metal, and
`KATHOS_IGNORE_OCCLUSION=1` keeps them drawing while their window is covered.

For Kathos Suite, where a panel is `Spectrum`, `Scope`, `Spectrogram`, `Meter`, `Tuner`, `Compass` or `Waveform`:

| Variable | Effect |
|---|---|
| `KATHOS_TOOLBAR=1` | show every panel's toolbar, as with the mouse over it |
| `KATHOS_DIVIDER=n,dx,dy[,rest]` | drag the n-th line between panels by that many points, the mouse resting on it for so many seconds first (3: the whole line moves) |
| `KATHOS_MOVE=<panel>,x,y` | drag the panel by its handle to that fraction of the editor (0,0 is top left) and drop it |
| `KATHOS_MOVE_HOLD=1` | with `KATHOS_MOVE`: capture before the drop, with the place lit up |
| `KATHOS_HIDE=<panel>` | click the panel's hide button |
| `KATHOS_PANELS=<item>` | pick that item in right-click → Panels |

## Compare pictures before and after a change

```sh
build/dev/dev/kathos-pictures before   # then change the drawing code and build
build/dev/dev/kathos-pictures after
diff -rq before after                  # no output: every pixel is the same
```

Draws the analyzers' views off screen from fixed input, so two runs of
one build give the same files. `kathos-pictures bench [name]` prints the CPU instructions
each picture takes per frame instead.

`kathos-pictures samples <folder>` draws a few pictures of each analyzer without
the views; on Windows `kathos-samples <folder>` draws the same with the Windows
canvas (CI keeps them in `Windows-pictures`), to compare the two.

## Validate

```sh
scripts/validate.sh [build-dir]
```

Runs clap-validator, the Steinberg VST3 validator, `auval -strict` and pluginval
(strictness 10, including GUI tests) against every plugin. The Audio Unit steps
test the components that are installed, not those in `build-dir`: build with
`KATHOS_COPY_AFTER_BUILD=ON`, or copy them to
`~/Library/Audio/Plug-Ins/Components` first.

## Releases

```sh
scripts/package.sh            # Release build -> dist/Kathos-Plugins-<version>_<date>_<time>.pkg
```

The date and time (`_2026-12-29_20-33`) tell a build from a release;
`KATHOS_STAMP= scripts/package.sh` leaves them out.

Without signing variables the bundles are ad-hoc signed and the package is
unsigned: fine on this Mac, not for anyone else. For a distributable package:

1. In the Apple Developer account, create a **Developer ID Application** and a
   **Developer ID Installer** certificate and install both in the login keychain.
2. Store notarization credentials once:
   `xcrun notarytool store-credentials kathos-notary --apple-id <id> --team-id <TEAMID>`
   (with an app-specific password).
3. Build:
   ```sh
   KATHOS_SIGN_ID="Developer ID Application: <Name> (<TEAMID>)" \
   KATHOS_INSTALLER_ID="Developer ID Installer: <Name> (<TEAMID>)" \
   KATHOS_NOTARY_PROFILE=kathos-notary scripts/package.sh
   ```

The package is signed, notarized and stapled. An identity can also be given
as its certificate's SHA-1 (`security find-identity -v`); use that when the
name has letters outside ASCII, which `codesign` fails to match.

CI (`.github/workflows/ci.yml`) builds, tests, validates and packages every push
and pull request, except pushes that only change documentation, screenshots or
the website: the plugins and apps on macOS and on Windows, and the core on Linux
and Windows. The unsigned installers are attached to each run
(`Kathos-macOS-installer` and `Kathos-Windows-installer`), with the date and time
(Prague) in their names. Pushing a tag
`v<version>` (matching `project(... VERSION ...)` in CMakeLists.txt) also
publishes a GitHub release with both installers. Before tagging, rename `## [Unreleased]` in
[CHANGELOG.md](CHANGELOG.md) to `## [<version>] - <date>`, open a new empty
`## [Unreleased]` above it and update the compare links at the bottom; CI
refuses a tag without that section. Then:

```sh
git tag v0.4.2 && git push origin v0.4.2
```

The release notes are that section, the install notes and every commit since
the previous tag; `scripts/release-notes.sh v<version>` prints them.

Without signing secrets the release carries the unsigned package, and its notes
explain how to open it past Gatekeeper. With these repository settings (they
need a paid Apple Developer account) it is signed and notarized instead:

| Kind | Name | Value |
|---|---|---|
| Variable | `KATHOS_SIGN_ID` | `Developer ID Application: <Name> (<TEAMID>)`, or its SHA-1 |
| Variable | `KATHOS_INSTALLER_ID` | `Developer ID Installer: <Name> (<TEAMID>)`, or its SHA-1 |
| Secret | `DEVELOPER_ID_APP_P12_BASE64` | `base64 -i app.p12` of the exported certificate + key |
| Secret | `DEVELOPER_ID_INSTALLER_P12_BASE64` | the same for the installer certificate |
| Secret | `P12_PASSWORD` | password of both .p12 files |
| Secret | `NOTARY_KEY_P8_BASE64` | `base64 -i AuthKey_XXXX.p8` (App Store Connect API key, Developer role) |
| Secret | `NOTARY_KEY_ID` | the key's ID |
| Secret | `NOTARY_ISSUER` | the issuer ID |

## Layout

```
core/            C++20 DSP; only platform code is the vDSP FFT backend and where presets go
                 (tests in core/tests)
render/          the editors' views, compiled into each plugin (unique ObjC class names):
                 pictures in plain C++ drawn through Canvas.h, and per system (mac/, win/)
                 what shows them
plugins/common/  shared CLAP shell (ports, state, pass-through, editor hosting)
plugins/spectrum/  Kathos Analyzer
plugins/scope/     Kathos Vectorscope
plugins/spectrogram/
plugins/meter/
plugins/tuner/
plugins/compass/
plugins/waveform/
plugins/suite/   the other plugins' editors as panels of one window
dev/             developer tools (kathos-snapshot, kathos-pictures)
cmake/ scripts/  build helpers; bootstrap, validate, package, notices, icons
patches/         fixes to submodules, applied by scripts/bootstrap.sh (see patches/README.md)
.github/         CI
libs/            submodules (CLAP, clap-wrapper, VST3 SDK, AudioUnitSDK, pffft, doctest)
```

## License

MIT, see [LICENSE](LICENSE). Bundled SDKs: CLAP, clap-wrapper and the VST3 SDK (3.8+)
are MIT; Apple's AudioUnitSDK is Apache 2.0;
pffft uses the BSD-style FFTPACK license; doctest (tests only) is MIT.
[THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt) (regenerate with
`scripts/notices.sh` after updating a submodule) ships inside every bundle and
in the installer.
