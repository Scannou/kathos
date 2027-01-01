# Changelog

What changed in each release of Kathos (called P31 before 0.2.3). The
format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/);
versions follow [Semantic Versioning](https://semver.org/). Each release's
page on GitHub carries its section from here plus the list of its commits.

## [Unreleased]

### Changed

- Kathos Suite: the preset Vertical, All Panels is now called Vertical, Tuner and
  Compass. It is from before Kathos Waveform, which it does not show.

## [0.4.1] - 2027-01-01

### Added

- Kathos Tuner, also in Kathos Suite: the history's bass line names every note beside
  its row, the black keys in a column of their own. Name every note, under History in
  the settings, turns that off.

### Fixed

- Kathos Waveform, also in Kathos Suite: with the lines of bars and beats on, a bar's
  number no longer runs into the name of the channel. The name is below the numbers.

## [0.4.0] - 2027-01-01

- On Windows, the screen no longer goes black after an app opens with G-SYNC on.
- The bass line of a whole mix in Kathos Tuner, the lines of your song's bars and
  beats, a Kathos Meter you can point at, a new look for Kathos Waveform, and whole
  lines of dividers that move at once in Kathos Suite.

### Added

- Kathos Waveform and Kathos Spectrogram, also in Kathos Suite: lines at the bars and
  beats of the song while the host plays, each bar with its number. They follow
  loops, jumps, tempo changes and time signatures, and thin out where there is no
  room. Off to begin with: Show bars and beats, under Labels in the settings. Not
  in the apps, which know no song.
- Kathos Tuner, also in Kathos Suite: the history can show the bass line of a whole
  mix, with the notes up its side: slides, short notes and kicks, which the tuner
  itself cannot read while several things sound at once. It follows the loudest line
  between 25 and 200 Hz, fainter where it is quieter, and its range fits the notes on
  screen. Shows: Bass line, under History in the settings. The needle measures as
  before, and the history shows the tuning to begin with.
- Kathos Meter, also in Kathos Suite: point at the trace of the last 60 seconds for
  the loudness there and how far back it is.
- Kathos Meter, under Show in the settings: Loudness figures, large or small with a
  larger trace, and Loudness graph to leave the trace out.
- Kathos Waveform, also in Kathos Suite: Brightness, for a wave that is too bright
  beside the other analyzers. The lightest shades lose their white first. 72 % to
  begin with, also in the preset Vertical, Meter on Top.
- Kathos Suite: rest the mouse on a divider for three seconds and the whole line
  lights up, through every row (or column) whose dividers are in line; drag it then
  and all of them move as one. Kathos Meter's own divider, before its figures, goes
  along.
- Kathos Suite: a divider dragged close to the line of another one snaps to it.
  Lines that all but meet in a saved layout are joined as it is loaded: between the
  Waveform and the Spectrogram in the preset Vertical, Meter on Top there was a step
  of two points.
- The apps can listen to one channel of an input device alone, such as a microphone
  or an instrument: Settings > General > Input channels, now with 1 (mono), 2 (mono)
  and so on after the pairs.

### Changed

- Kathos Meter: the trace of the last 60 seconds is beside the large integrated
  loudness, so it no longer needs a tall panel, and has its name above it. In a
  vertical meter it moves under the figures once the divider is far enough up. A
  click on it no longer starts the measurement anew.
- Kathos Meter: the button that starts the measurement anew is there only with
  Measurement time, under Show in the settings. A click on the loudness figures does
  it too, as before, and so does Reset Loudness in the right-click menu.
- Kathos Waveform: to begin with it is drawn as layers in one color, the lows, mids
  and highs one inside the other. The look from before is the preset Solid, by
  frequency. The lows end at 140 Hz instead of 200, also in Kathos Suite's presets
  with the waveform. Projects and presets saved before keep what they have.
- Kathos Tuner: the history glides between ±50 and ±75 cents instead of jumping.
- The apps treat an input device with a single channel as mono, as a host does a mono
  track. Kathos Meter's loudness reads 3 LU lower there than before, when the channel
  was counted twice.
- Kathos Waveform, also in Kathos Suite: in the settings of the apps too, Labels is
  under Display in the first column, and Levels has the second one.

### Fixed

- Windows, the apps: with G-SYNC on for windows, the screen went black for a few
  seconds after an app had opened.

## [0.3.6] - 2026-12-31

New colors for Kathos Waveform, a Kathos Meter that takes less CPU and has room for
more, another start for Kathos Suite, and fixes for a rare hang and for Windows.

### Added

- Kathos Meter, vertical: drag the divider between the bars and the figures up to
  make room for PSR and for the trace of the last 60 seconds, which had no place in
  a vertical meter before. The further up, the taller the trace. It is saved with
  the settings, separately from the horizontal one; Reset Divider in the
  right-click menu puts it back.

### Changed

- Kathos Waveform: new colors in every theme but P3 amber. The bass was amber in
  most of them, so most waves looked the same. Now the lows have the theme's main
  color, the mids a muted neighbor of it and the highs an accent. One color uses
  the main color too. Projects and presets saved before keep their colors and show
  the theme as Custom: choose it again for the new ones.
- Kathos Suite, preset Vertical, Meter on Top: the waveform is drawn as layers in
  one color, with larger text and a faint grid, and the meter's divider continues
  the line between the panels below it. It opens at 1800 x 1129 instead of
  2560 x 1409.
- Kathos Suite: a new suite starts with that preset, in a window of 1400 x 700 as
  before, instead of Horizontal (Monokai). Reset Layout goes to its arrangement.
  Projects, and defaults you saved yourself, stay as they are.
- Kathos Meter takes about 30 % less CPU, and hardly any in silence; Kathos Suite
  about 15 % less with the meter across the top. Every plugin keeps the texts it
  shows ready instead of laying them out again for each picture.

### Fixed

- Kathos Meter and Kathos Suite could hang in rare cases when the display delay
  grew, for example as Bluetooth headphones connected.
- Windows, Kathos Suite: hiding the Spectrogram above or below the Tuner could
  crash the host.
- Windows, the apps: started without an output device, they switched to the
  microphone, and stayed with it from then on. Now they wait for an output device.
  An app that has switched already: choose System audio as the Source again.
- Windows, the apps: after the PC had slept for hours, they took in all that time as
  silence at once.
- Analyzer, Vectorscope, Tuner and Compass: at 96 kHz the longest display delays were
  cut to 0.7 seconds. At 192 kHz every plugin has at most that, and the settings now
  show it.

## [0.3.5] - 2026-12-30

Two new looks and sharper hits for Kathos Waveform, more to read in Kathos Meter,
and installers that let you choose each plugin in each format.

### Added

- Kathos Meter: PSR, the recent peak over the short-term loudness, and the
  short-term loudness of the last 60 seconds as a small trace around the target.
  Both show under the balance where the panel has room to spare.
- Kathos Meter, horizontal: drag the divider between the bars and the figures to
  the left or right, for example in line with the Vectorscope below it in Kathos
  Suite. It is saved with the settings; Reset Divider in the right-click menu puts
  it back. In the Suite presets Vertical, Meter on Top and Meter at the Bottom it
  stands in line with the middle of the Vectorscope's diamond.
- Kathos Waveform: two more ways to fill the wave, each by frequency or in one
  color. Glow is brightest in the middle and fades towards the peaks; Layers draws
  the lows, mids and highs as waves of their own, one inside the other. In the
  settings under Appearance, in the right-click menu and as presets.

### Changed

- Windows installer: plugins can be chosen individually within the VST3, CLAP
  and standalone app groups. When updating, unticked plugins that are already
  installed stay on the PC.
- macOS installer: plugins are grouped inside four format choices, and component
  packages use the latest `pkgbuild` compression with macOS 12 as the minimum.
- Kathos Waveform: hits are drawn sharper. Only the bass is still held long enough
  for a low note to be a solid shape; mids and highs over it are as short as they are.
- Kathos Waveform: redrawing the whole wave, as auto gain does when its level
  moves, takes about a third of the time.

### Fixed

- Kathos Meter, horizontal: at some heights the momentary and short-term numbers
  were missing under their NOW header.

## [0.3.4] - 2026-12-29

Kathos for Windows, as a beta; a new plugin, Kathos Waveform; and a picture that
keeps time with the sound on Bluetooth headphones.

### Added

- Windows 10 (1809 or later) and 11, 64-bit, as a beta: every plugin as VST3 and
  CLAP, and the standalone apps, which show what the PC is playing. The installer
  is not signed yet, so Windows warns before it runs. Not there on Windows: Audio
  Units, hiding the apps' title bar, and finding the delay of Bluetooth headphones
  by itself (Settings → Sync → Display delay sets it). Known issue: on one PC with
  an NVIDIA card and a 240 Hz screen, the screen goes black for a few seconds when
  an app opens.
- Kathos Waveform, a new plugin and app: the scrolling wave, left over right, mid
  over side or one signal, colored by what dominates it (lows, mids or highs) or
  in one color. Brighter inside its RMS level, marked where it clips, in a
  linear or decibel scale, with auto gain if you like. Click and hold to read the time and the peaks.
- Kathos Suite: the waveform as a panel, hidden to begin with (Settings → General
  → Panels, or right-click → Panels → Waveform). Right above or below a
  Spectrogram that scrolls sideways it lines up with it: a hit is in the same
  place in both.
- Kathos Suite: two factory presets for a whole screen, Vertical, Meter on Top and
  Vertical, Meter at the Bottom (P3 amber): the waveform against the
  spectrogram, the analyzer, the vectorscope and the meter as a long strip.
- All plugins and apps on the Mac: the picture waits for the output device, so that it
  matches what you hear on Bluetooth headphones too, which play up to a third of
  a second late. Settings → Sync switches it off or adjusts it for each output
  device (Kathos Suite: on the General tab).

### Changed

- Kathos Meter and Kathos Suite: a meter with LED bars takes less CPU, down to
  about half where it is as long as a screen. At some text sizes the bars are
  sharper.

### Fixed

- Kathos Tuner: with only the history shown, a click in the top-left corner no
  longer switches the hidden needle between LINEAR and FINE.
- Kathos Spectrogram on the Mac: faint, evenly spaced lines across the picture
  while it scrolled.
- Kathos Suite: loading a preset or a project that hides a panel, while a number
  was being edited in that panel's settings, put the panel's old settings back
  over the loaded ones.

## [0.3.3] - 2026-12-27

The Tuner and the Compass are easier to find in Kathos Suite, and the apps no
longer open another input when the one you chose is missing.

### Added

- Kathos Suite: Settings → General has a Panels card that shows and hides each
  panel, the Tuner and the Compass too, which are hidden to begin with. Until
  now only the right-click menu could.

### Changed

- Kathos Tuner: the threshold is -48 dBFS to begin with (was -55), and in
  Kathos Compass -42 dBFS (was -70), also in the Suite and its presets: hiss and
  quiet leftovers no longer light notes. Saved projects and presets keep
  theirs.
- Standalone apps: input devices are listed by their own names, without the
  manufacturer, and a chosen one is recognised also when another has the same
  name. Reset to System Default follows the input chosen in System Settings
  from then on.
- Standalone apps: the settings show the input device the app listens to, and say
  so when the chosen one is not connected or not in use.
- Standalone apps: when the chosen input device is not connected at launch, the
  app says so and opens nothing. It used to open the system's default input
  instead, which could be a Bluetooth headset's microphone. Up to 0.3.2
  the apps saved the default input as if it had been chosen: if one you never
  chose is reported missing, use Reset to System Default in the settings.
- The wrapper that makes the VST3, Audio Unit and standalone versions
  (clap-wrapper) is updated from 0.16 to 0.18. The apps use Core Audio directly
  now, without RtAudio and RtMidi.

### Fixed

- Audio Unit: an open plugin window went blank when the host changed its audio
  device or sample rate, until it was closed and opened again. It now stays as
  it is.

## [0.3.2] - 2026-12-25

Fixes only, from an audit of every plugin (AUDIT.md in the repository): wrong
readings with large buffers and broken input, settings lost in Audio Unit
hosts, and standalone apps that lost their audio device.

### Changed

- Standalone apps: an input device keeps the sample rate it is set to, and
  the app follows when another program changes it. A rate is set on the
  device only when you choose one in the settings; one chosen before has to be
  chosen once more.
- Standalone apps: when the input device is unplugged, a message says so and
  leads to the audio settings.

### Fixed

- Kathos Tuner: one extremely loud sample from a broken plugin froze the host
  for good while the Tuner was open. A broken sample also made notes under
  100 Hz read wrong until the editor was reopened.
- Kathos Analyzer: with a buffer of 1024 or more at 48 kHz levels read too low
  and jumped, the more the longer the buffer. Auto gain waited longer than its
  5 seconds then, and moved the scale in one step after the window had been
  covered.
- Kathos Vectorscope: one broken sample blanked the trace and the band meters.
  With buffers over 50 ms only the end of each was drawn.
- Kathos Meter: a bounce is measured whole, also when it runs much faster than
  playback; most of it used to be missing from the integrated loudness. An
  absurdly loud sample no longer stays in the loudness and TP MAX, and the
  measurement time survives a change of the sample rate.
- Kathos Compass: at 176.4 kHz and up the resolutions no longer give the same
  result.
- The Studio theme no longer turns into Custom in Kathos Analyzer and Suite
  Theme.
- Audio Units: settings are saved and restored also before the host has
  started the plugin, Gain and Freeze changed while nothing plays are kept, and
  the host hears of every change made in the editor.
- VST3: the editor keeps its size when the host refuses another.
- Removing a plugin while its menu, a dialog or a settings popup is open can no
  longer crash the host.
- Presets: a preset is reported as saved only when it is, a failed save keeps
  the old one, and long names with accents or in other scripts can be saved.
- Standalone apps: unplugging the input device no longer makes the app hang and
  crash when it quits. The device, its channels and its rate are remembered
  while it is not connected.
- Standalone apps: system audio comes back by itself when the output device
  changes, and frequencies stay right when its sample rate does.

## [0.3.1] - 2026-12-25

The same picture for less processor work and memory, most of all in Kathos
Analyzer and Kathos Vectorscope.

### Changed

- Kathos Analyzer draws its curves and bars on the GPU, as Kathos
  Vectorscope draws its trace, and redraws the grid and labels only when they
  change. The picture is the same; the Analyzer takes about half the
  processor work it did.
- Kathos Meter takes about a tenth less processor work: it no longer looks up
  its font for every frame.
- Kathos Analyzer rests while its picture stands still, as in silence, and
  takes about a fifth of the processor work it did there.
- Kathos Vectorscope redraws only the bars and readouts of its correlation
  meter for every frame, not the whole scope view: about a third less
  processor work, and less memory.

## [0.3.0] - 2026-12-14

The first signed release: Kathos is now signed with a Developer ID and
notarized by Apple.

### Changed

- The installer is signed with a Developer ID and notarized by Apple, and so
  are the plugins and apps in it: macOS opens it with a double-click, with no
  Open Anyway in System Settings.

## [0.2.8] - 2026-12-14

### Added

- Kathos Tuner: History detail, Clean (default, as before), More or
  Everything. More also draws notes from 40 ms (Clean: 80 ms); Everything
  draws every clear reading, stray glides included. On a dense mix the
  looser levels show more of what is found, and more of it is wrong: the
  tuner follows one note at a time, so music with several notes at once or
  a fast sequence (11 notes a second) leaves gaps at any level. An
  instrument on its own looks the same at every level.
- Kathos Meter: a new look. The bars come in two labelled groups, PEAK and
  LOUDNESS (MOM and ST, no longer M and S, which read as mid and side).
  Loudness has its own scale from −40 to 0 LUFS with the target in bold,
  and the level scale runs to +3 dBFS with the overs tinted red. The
  figures show integrated loudness large, LRA, TP MAX and PLR below it,
  and numbers beside the correlation and balance bars.
- Kathos Meter: a clip light per channel that stays lit until clicked, and
  a reset button that clears the loudness measurement and both clip lights.
- Kathos Meter: Measurement time, how long the integrated loudness has been
  measuring (off by default).
- A Studio theme in every plugin: neutral graphite, green levels, amber
  near full scale or over the loudness target, red only for clipping.

### Changed

- Kathos Meter: the number by each level bar is the held peak, where the
  white marker sits, instead of the highest peak since the last reset; that
  highest peak is TP MAX in the figures. True peak is on by default.
- Kathos Meter: correlation turns amber below +0.2 (was +0.3).
- Kathos Meter, horizontal: the figures line up with the bars, a line
  separates them, the scale numbers no longer run into the ticks, and the
  loudness bars sit further from the level bars.
- Kathos Tuner: the history's settings (position, length, range, detail)
  have a card of their own, hidden in Needle view, and the help texts are
  shorter, so the settings page is about a third less tall.

### Fixed

- Kathos Tuner: the Scale setting's help read "+-10 cents" instead of
  "±10 cents".

## [0.2.7] - 2026-12-14

### Added

- Kathos Suite: a Tuner right above or below a Spectrogram that scrolls
  sideways draws its history along the Spectrogram's time axis: the plot
  takes the Spectrogram plot's left and right edges, the cents labels sit
  right of it (under the frequency labels), and it moves at the
  Spectrogram's scroll speed, so a note sits under its own trace. The
  History length setting applies again once the panels are apart, or when
  the needle beside it would be narrower than 200 points.
- Kathos Tuner: History range: Auto (as before), ±50 or ±75 cents. The fixed
  ones never rescale the history; at ±50 a note settled further off sits on
  the edge.

### Fixed

- Kathos Tuner: the history widened to ±75 for notes it did not draw. On
  dense material the engine labels short notes whose pitch never holds a
  line; one of them settling past ±50 rescaled the history for nothing
  visible. Only notes with a drawn line count now.
- Kathos Tuner: on the Fine scale the settled mark near 0 was drawn as a
  wide wedge: its width was set in cents, which that scale spreads out
  near 0. It is now the same small mark on either scale.

## [0.2.6] - 2026-12-14

### Added

- Kathos Tuner and Kathos Compass: Text size (Small, Medium, Large, Extra
  large), as in Kathos Vectorscope: the Tuner's readouts, scale and history
  labels; the Compass's note names and the text in its middle.
- Kathos Tuner: Scale, Fine or Linear. Fine, the new default, stretches the
  middle of the arc, ±10 cents taking about 40 % of each half, ticked every
  cent, so a few cents off reads clearly. Linear is the even scale from
  before. The FINE / LINEAR tag on the needle switches it with a click.
- Kathos Tuner: past ±50 cents, where a held note keeps its name up to ±70,
  the arc extends there, dotted, on the side in use, and the neighbouring
  note the pitch is nearer to lights up with its own cents (G1 −56¢ shows
  F♯ +44¢). Both neighbours sit beside the note, dimmed otherwise.
- Kathos Tuner: the history widens to ±75 cents while a note settles beyond
  ±50 (it used to be drawn flat at the edge), and narrows again 2 s after.
  A marker on its right edge shows the current pitch.

### Changed

- Kathos Meter and Kathos Suite: the clip light waits for 3 samples in a
  row at full scale, the usual test for a real clip, instead of any single
  one. Mastered music touches full scale often for a sample at a time (a
  dense track: about 200 times in 16 s, never 3 in a row), which lit the
  light on ordinary playback. Every Suite preset uses 3; saved projects
  keep their setting.
- Kathos Tuner: a quieter history on dense material. A stretch of pitch
  shorter than 5 readings is not drawn, a glide is drawn only where it leads
  into or out of a held note and never across more than 60 cents, and a
  note gets its label, tick and settled line only when its pitch is drawn
  (on a busy mix the history may stay nearly empty: there is no steady pitch
  to follow).
- Kathos Tuner: the readouts take two lines: the main value with the other
  one beside it ("−56¢ live   settled −56¢"), then the frequency with A4's.
  The settled mark on the arc is in the off-pitch colour, or the in-tune
  one when in tune, like the needle.
- Kathos Tuner: Lowest note now starts at A0 and below (25 Hz), so an 808
  or a sub bass under E1 reads. Notes from E1 to A2 take about 30 ms longer
  to show (90–100 ms instead of 60–70); higher ones are as quick as before.
  Saved projects keep their setting.
- Kathos Compass: the chord shape is on to begin with. The preset
  "Chromatic, chord shapes" is now "Spokes only", without it.
- Kathos Suite: the Vertical, All Panels (P3 amber) preset's Tuner and
  Compass use the defaults, apart from the history left of the needle; the
  Classic (P31 green) preset's Tuner reads down to A0 and its Compass draws
  the chord shape.
- Kathos Compass: the hub's note is smaller and in the same muted colour as
  its "avg" cents, so it does not read as a second tuner.

### Fixed

- Kathos Tuner: the frequency under the cents now matches them. It showed
  the latest raw reading while the cents are smoothed, so the two disagreed
  while the pitch moved (+11 cents beside the frequency of +1); with
  Settled as the main number it shows the settled frequency.

## [0.2.5] - 2026-12-13

### Added

- Kathos Suite: a Vertical, All Panels (P3 amber) factory preset, every
  panel at once, the tuner and the compass included.

### Changed

- Kathos Suite: the Classic (P31 green) factory preset is a new layout: the
  vectorscope over the tuner on the left, the analyzer over the spectrogram
  in the middle, the meter on the right.
- Kathos Tuner: a cleaner pitch history. The line breaks where the pitch
  jumps or leaves its note's window, glides and attacks are drawn faint,
  unclear readings and stray blips (a hi-hat ringing) are left out, every
  label reads "NOTE ±N¢" with a tick where the note starts, and the most
  recent note is the one highlighted. The settled lines are easier to see,
  and the "10 s" and "+50" labels no longer overlap.
- Kathos Tuner: the needle covers the outer half of the arc, with the note
  below it. In tune, the needle, the note and the 0 zone light up, with a
  little hysteresis against flicker; in P3 amber and Sunset, whose in-tune
  colour was hard to tell from off pitch, in tune is now the theme's cool
  accent (saved projects follow). The cents are captioned "live" or
  "settled", Main number picks which is large, live shows a decimal only
  while the pitch holds still, and A4 sits under the frequency. A doubtful
  reading (a hi-hat ringing, an attack) no longer moves the needle: it holds
  the last clear note.
- Kathos Compass: the middle's loudest note and its cents are smaller,
  muted and labelled "avg" (an average over every octave, not one note's
  tuning). Range offers 18, 24, 36 or 60 dB, 36 by default (was 30; saved
  ranges move to the nearest, 30 to 36).
- Kathos Analyzer: the hover readout shows the true level. The slope tilts
  the drawing around 1 kHz as a viewing aid; the readout used to include it,
  so at the default 1 dB/oct it read 3.3 dB low at 100 Hz and 3.3 dB high at
  10 kHz (15 dB at 4.5 dB/oct).

## [0.2.4] - 2026-12-13

### Added

- Kathos Tuner, a chromatic tuner: a needle on a ±50 cent arc, a pitch
  history below, above or beside it (or either alone), and where each note
  settles once its attack is over, the value to tune to. Reference A4 from
  400 to 480 Hz, sharps or flats, lowest note from A0 to C3. Reads a bass
  right inside a whole mix too: notes below 100 Hz are measured again
  without what sounds above them. As CLAP, VST3, Audio Unit and a standalone
  app.
- Kathos Compass: the twelve notes on a wheel, each a spoke as long as the
  note is loud and leaning by how many cents it is off. Harmonics fold into
  the note that made them; down to A0, so sub basses count; chromatic or
  circle-of-fifths order; an optional chord shape; the chord's name in the
  middle (fifteen kinds, with the bass for inversions: C/E); Focus, which
  keeps whole tracks readable by counting only peaks that look like held
  notes (drums, noise and 808 sweeps light none); a note tuned near a
  quarter-tone keeps one name instead of flickering between two. As CLAP,
  VST3, Audio Unit and a standalone app.
- Kathos Suite: the tuner and the compass as panels, hidden to begin with
  (right-click → Panels → Tuner or Compass). They share one reference (A4),
  so they cannot read the same note differently. Suite Theme and suite
  presets include them; in projects and presets saved before, they take the
  meter's colours.

### Changed

- Kathos Analyzer: the hover readout's box holds still. It sits by the
  mouse instead of following the curve, its level holds for half a second
  and then glides down at 12 dB/s (it starts again when you move to another
  frequency), and it no longer changes width with the digits. The dot and
  crosshair stay on the live curve.
- Kathos Analyzer: Curve and Bars each keep their own smoothing mode, RMS
  average for the curve and Peak for bars to begin with; switching Draw mode
  brings back that mode's choice. Projects and presets saved before keep the
  smoothing they had.
- Kathos Suite: the Horizontal (Monokai) factory preset, which a new suite
  starts with, now shows the analyzer as 48 LED bars with Peak smoothing and
  a short afterglow.
- The About dialog of every plugin and app says when it was built: "Version
  0.2.4, built 2026-12-13 18:49".

## [0.2.3] - 2026-12-06

### Changed

- P31 is now called Kathos, because another company sells audio plugins as
  "P31 Suite". Two plugins also have new names, as "Spectrum" and "Scope"
  were easy to mix up: P31 Spectrum is now Kathos Analyzer and P31 Scope is
  now Kathos Vectorscope. Kathos Suite, Kathos Spectrogram and Kathos Meter
  keep their names; in the suite the panels are Analyzer, Vectorscope,
  Spectrogram and Meter. The project is now at
  [github.com/Scannou/kathos](https://github.com/Scannou/kathos); the old
  links still lead there.
- Hosts see the Kathos plugins as new plugins. A project saved with a P31
  plugin shows it as missing: insert its Kathos plugin in its place. The
  installer removes the P31 plugins and apps it replaces.
- Your presets, saved defaults and the standalone apps' settings (audio
  device, input channels, sample rate) are copied from P31 the first time
  each Kathos plugin or app opens. The P31 files are left in place.
- New logo: the Lissajous mark stays, with a light, widely spaced KATHOS
  wordmark; the About box shows the mark with thinner lines.
- Settings window: as tall as the selected tab needs (up to the screen),
  starting 1000 pt wide with up to three columns of cards, arranged so the
  columns come out even; Appearance is always in the rightmost column. Long
  cards are split (Analyzer: Display, Levels, Show; Spectrogram: Display,
  Levels, Labels; General: Audio, Input device).
- Text size settings now sit under Appearance in every plugin.
- Kathos Analyzer: Stereo is now Channels.

### Added

- Kathos Analyzer: 1/3-octave bars on the 31 standard bands, labelled 20,
  25, 31.5 ... 16k, 20k (Bars > 1/3 octave).
- Kathos Analyzer: LED segments for bars, with an Afterglow (off, 0.25, 0.5
  or 1 s) in which segments the level has left fade out.
- Kathos Analyzer: Peak smoothing: bars rise at once and fall at a steady
  Release rate in dB/s.
- Kathos Analyzer: Hold peaks until clicked; a click on the plot or Reset
  Peaks in the right-click menu starts the peaks again.
- Kathos Analyzer: Channels Left, Right and Louder of L / R (a sound panned
  hard to one side reads its full level instead of 6 dB low).
- Kathos Analyzer: 50 dB range; Text size; "dB unit on the scale" switch;
  a Hardware RTA preset (1/3-octave LED bars, Peak smoothing at 20 dB/s,
  peaks held 2 s falling 15 dB/s).
- Kathos Vectorscope: Text size for the labels, readouts and scale.
- Kathos Meter: Clip light after 1, 2, 3, 4, 5, 8 or 10 samples in a row at
  full scale (3 is the usual test for a real clip).
- Kathos Spectrogram: frequency labels inside the plot, so they take no room;
  "dB unit on the scale" switch.
- Kathos Suite: an Analyzer and a Spectrogram stacked in one column end their
  plots at the same x, whatever labels each shows.

### Fixed

- The AUTO tag moves left of the hover toolbar instead of hiding under it.
- Switching settings tabs no longer holds up the analyzers (the page's
  controls are kept, and the window resizes alongside the animation); closing
  a Suite editor with its settings open no longer builds every tab first.

## [0.2.2] - 2026-12-05

### Fixed

- With Source set to System audio, the standalone apps read 17 dB low when
  the output is an audio interface with many channels (an RME Babyface Pro
  has 14): macOS mixed all of its channels down to stereo. The apps now read
  the channels macOS plays stereo on (1/2 unless changed in Audio MIDI
  Setup > Configure Speakers).

## [0.2.1] - 2026-12-05

### Added

- The standalone apps can read any pair of an audio interface's inputs
  (Settings > General > Input channels: 1/2, 3/4, ...). With the
  interface's output sent back to one of its inputs (on RME interfaces:
  Loopback in TotalMix FX), the analyzers show what the interface plays.
- The standalone apps remember the input device, input channels and sample
  rate between launches. A device that is not connected at launch is kept
  for the next one.

### Changed

- With Source set to Input device, the standalone apps open only the input
  device. The Output device setting is gone: nothing was ever played
  through it.

### Fixed

- "Unable to configure audio: RtApi::getDeviceInfo: deviceId argument not
  found" after an audio interface was unplugged and plugged back in: the
  apps now find the device again by name.
- "RtApiCore::probeDeviceOpen: system error setting disconnect listener"
  when choosing an input device a second time.
- With the title bar hidden, the app window no longer moves down and gets
  shorter by a title bar's height at every launch. It now reopens where it
  was, on the display it was on.

## [0.2.0] - 2026-12-05

### Changed

- P31 Suite shows Input gain and Freeze display once, on the General
  settings tab, instead of on every panel's tab: one value serves all
  panels. In a plugin host the Suite now has a General tab for them too.
  The single plugins and apps keep both on their own tab.
- P31 Suite's Vertical (P3 amber) preset opens shorter (579 pt instead
  of 794) with the divider and spectrum colour bar retuned.

### Fixed

- The settings window no longer logs Auto Layout conflicts (hundreds when
  clicking through P31 Suite's tabs): a tab laid out before it had a size,
  and color rows did not fit a card at its narrowest.
- A vertical P31 Spectrum with the dB guides off runs to the bottom edge,
  so its frequency scale lines up with a P31 Spectrogram beside it.
- P31 Scope's auto gain keeps the trace inside the diamond with a raised
  Analysis gain: it now turns loud material down by up to 30 dB (was 6 dB).

## [0.1.9] - 2026-12-05

### Added

- P31 Spectrum and P31 Spectrogram show a small AUTO tag in the corner of
  the plot while auto gain moves the dB scale. Settings > Show AUTO tag
  hides it.
- The standalone apps can keep their window above other apps' windows
  (Settings > General > Keep on top, off by default), for example a thin
  P31 Suite strip over the DAW.
- A "Support on Ko-fi" button in the About dialog of every plugin and app.
  It only opens the page in the browser.
- The About dialog's Third-Party Notices open in the plugin, formatted for
  reading: a heading per component with what it is used in, the license text
  fitted to the window and a Jump to menu. "Open as Text File" still opens
  the plain file.

### Changed

- Auto gain in P31 Spectrum and P31 Spectrogram keeps the scale still. The
  top moves in 5 dB steps: up at once when a peak comes near it, down only
  after 5 seconds of quieter material, with a short glide. It used to rise on
  every loud hit and slide down after it, so the dB labels moved all the time.
- P31 Scope draws its trace on the GPU (Metal). The fading, the new trace
  and the colours used to be computed by the CPU on the main thread and
  handed over as a new image every frame; on macOS 27, which runs that
  thread on the efficiency cores, frames came late and the analyzers
  stuttered. The trace looks the same.
- P31 Spectrum's plot and grid run to the top of the view (the right edge in
  the vertical layout), as P31 Spectrogram's do. The top dB label sits just
  inside instead of a gap being left for it.
- The help under Auto gain in P31 Spectrum and P31 Spectrogram starts with
  what it guarantees: it moves the visible window, not the signal, so the
  levels shown stay exact. In P31 Spectrogram it adds that columns already
  drawn keep their colours.
- In P31 Suite, the help under Input gain and Freeze display says they apply
  to every panel at once.

### Fixed

- The standalone apps' app menu (About P31 Suite and so on) shows the
  plugin's own About dialog, with the description, the project link and the
  third-party notices, instead of the plain macOS panel. P31 Suite has an
  About of its own there.

## [0.1.8] - 2026-11-29

### Added

- P31 Suite presets: right-click > Suite Presets saves and loads the whole
  setup, the arrangement of the panels and every panel's settings, so you can
  keep several (one for the studio, one for playing live). A suite preset
  keeps the window size it was saved at, and loading it resizes the window (no
  larger than the screen), so switching from a thin strip to a full layout
  works in one step. Five factory presets: Horizontal (Monokai), the
  spectrogram over spectrum bars with the scope over the meter, on black;
  Vertical (P3 amber), the spectrogram and spectrum side by side; Classic (P31
  green), the earlier arrangement; and two thin strips to sit along the top of
  the screen above the DAW, Thin Strip (Solarized) with an LED meter and Thin
  Strip, Analog VU (Solarized). Its "Use Current Settings for New Instances"
  replaces Panels > "Use Current Layout for New Instances"; a layout saved
  that way is still used.
- P31 Suite has a Suite Theme menu (right-click > Suite Theme) that puts all
  four panels on one theme at once. In the suite, a panel's own presets are
  listed under its name (Spectrum Presets and so on), apart from Suite
  Presets.

### Changed

- Darker backgrounds in dark mode for the themes taken from code editors
  (Default (Blue), Nord, Dracula, Gruvbox, Solarized, Tokyo Night, Catppuccin,
  Monokai, Sunset), in all four analyzers: near-black with a hint of the
  theme's tint, as the phosphor themes have, so the signal stands out more.
  Light mode is unchanged. Projects saved with the old colours keep them; P31
  Scope and P31 Meter then show their theme as Custom.
- A new P31 Suite starts from the Horizontal (Monokai) preset instead of each
  panel in its own plugin's colours and settings. The single plugins keep
  theirs. In the suite presets the meter leaves out its correlation bar, since
  the scope shows it.
- P31 Meter's level bars turn the warning colour from -6 dBFS (was -12) and
  the over colour only at 0 dBFS (was -3), so loud music no longer runs into
  red; the peak figures and clip lights still show a real clip. The suite's
  factory presets use the same zones. Saved projects and presets keep their
  own.
- P31 Meter starts with sample peak instead of true peak. Loud masters read up
  to a few dB lower at the top of the scale, and the clip lights come on only
  when the samples themselves reach full scale. True peak is one checkbox away
  (Settings > Levels). Saved projects and presets keep their own setting.

### Fixed

- P31 Suite's standalone app with the title bar hidden: moving the window by
  its top edge right after resizing panels no longer drags the line between
  them to the top of the window.
- The Save Preset dialog shows a long name in full, over two lines, instead of
  scrolling it out of sight.
- P31 Meter could crash the host or app when Digital or Analog VU was picked
  in its right-click menu.
- P31 Scope repaints its background, grid and labels once a second. After a
  graphics error the plot area could stay plain grey until the window was
  resized.

## [0.1.7] - 2026-11-28

### Added

- The standalone apps can hide their title bar (Settings > General > Show
  title bar, on by default). The analyzers then fill the window; drag its
  top edge, or anywhere with Command held, to move it. The close, minimize
  and zoom buttons appear while the pointer is over the top edge.

### Changed

- P31 Meter starts with LED segments on. Saved projects and presets keep
  their own setting.
- Settings pages are laid out in cards, one per section, in two columns when
  the window is wide enough. Each setting has its name above the control and
  its explanation below it (they used to be tooltips), and settings that had
  none got one where it helps. The settings window opens wider.
- The standalone apps' audio settings (input and output device, sample
  rate) and the Source choice moved to a General tab in the plugin's own
  settings window. The app menu's Settings… (Command-comma) opens it there,
  replacing the separate Audio/MIDI Settings window.
- P31 Meter draws its analog faces once and only the needles and the peak
  LED every frame: about a tenth of the drawing time per frame (4.7 ms to
  0.4 ms for a pair of faces at 560 x 200). The faces look the same.

### Fixed

- P31 Meter no longer freezes with the bars part-way down the scale a few
  seconds after the audio stops. The bars fall all the way, then the meter
  stops measuring and drawing until audio comes back.

## [0.1.6] - 2026-11-20

### Fixed

- The standalone apps get system audio about 9 ms sooner: the capture asks for
  a 128-frame buffer instead of the default 512. The other ~23 ms is a buffer
  macOS keeps for its own capture, which apps cannot change.
- P31 Meter lights the clip indicator at exactly full scale. Clipped audio sits
  at 0 dBFS and never goes over, so in sample-peak mode the light never came on.
- P31 Meter reads NaN and infinite samples as silence. A single one used to
  stop correlation, balance, loudness and true peak until the plugin restarted.

## [0.1.5] - 2026-11-17

### Added

- Auto gain in P31 Spectrum and P31 Spectrogram: the top of the display follows
  the material and the dB labels stay true. Off by default.

### Changed

- Settings open in a window of their own beside the editor instead of covering
  it. P31 Suite has one settings window, with a tab per visible panel.
- The installer lists plugins and formats as one flat list of checkboxes.

## [0.1.4] - 2026-11-16

### Added

- P31 Meter: peak, RMS, loudness, true peak, correlation and balance, ported
  from the foobar2000 Level Meter.
- P31 Suite: P31 Spectrum, Scope, Spectrogram and Meter as panels of one
  window, which can be resized, rearranged and hidden.

## [0.1.3] - 2026-11-16

### Added

- P31 Spectrogram: a scrolling spectrogram with colormaps, a frequency axis, a
  dB scale and a probe.
- The standalone apps can analyse the audio the Mac is playing (macOS 14.2 or
  later). They open no audio device while doing so.
- An icon for each standalone app.

### Changed

- Theme colours are drawn in Display P3, with retuned P3 amber colours in
  P31 Scope.
- New default settings for P31 Spectrum and P31 Scope.
- The analyzer views draw on whole device pixels, for sharper lines.

### Fixed

- P31 Scope's horizontal meter is centred on the scope.

## [0.1.2] - 2026-10-24

### Added

- P31 Spectrum: more frequency labels and a Show legend setting.
- P31 Scope: themes matching P31 Spectrum, phosphors first.

### Fixed

- P31 Spectrum analyzer and drawing fixes from the review of the foobar2000
  component.

## [0.1.1] - 2026-10-18

### Changed

- The installer lets you choose plugins and formats separately.

## [0.1.0] - 2026-10-18

### Added

- P31 Spectrum and P31 Scope as CLAP, VST3 and Audio Unit plugins and
  standalone apps, ported from
  [fb2k-components-mac-suite](https://github.com/JendaT/fb2k-components-mac-suite).
  Audio passes through untouched.
- P31 Spectrum: live and peak curves with a hover readout, phosphor themes,
  adjustable slope and resolution.
- P31 Scope: a vectorscope with a band-coloured trace and meters.
- Presets, Freeze and Gain, and an About dialog in both.
- An installer package.

[Unreleased]: https://github.com/Scannou/kathos/compare/v0.4.1...HEAD
[0.4.1]: https://github.com/Scannou/kathos/compare/v0.4.0...v0.4.1
[0.4.0]: https://github.com/Scannou/kathos/compare/v0.3.6...v0.4.0
[0.3.6]: https://github.com/Scannou/kathos/compare/v0.3.5...v0.3.6
[0.3.5]: https://github.com/Scannou/kathos/compare/v0.3.4...v0.3.5
[0.3.4]: https://github.com/Scannou/kathos/compare/v0.3.3...v0.3.4
[0.3.3]: https://github.com/Scannou/kathos/compare/v0.3.2...v0.3.3
[0.3.2]: https://github.com/Scannou/kathos/compare/v0.3.1...v0.3.2
[0.3.1]: https://github.com/Scannou/kathos/compare/v0.3.0...v0.3.1
[0.3.0]: https://github.com/Scannou/kathos/compare/v0.2.8...v0.3.0
[0.2.8]: https://github.com/Scannou/kathos/compare/v0.2.7...v0.2.8
[0.2.7]: https://github.com/Scannou/kathos/compare/v0.2.6...v0.2.7
[0.2.6]: https://github.com/Scannou/kathos/compare/v0.2.5...v0.2.6
[0.2.5]: https://github.com/Scannou/kathos/compare/v0.2.4...v0.2.5
[0.2.4]: https://github.com/Scannou/kathos/compare/v0.2.3...v0.2.4
[0.2.3]: https://github.com/Scannou/kathos/compare/v0.2.2...v0.2.3
[0.2.2]: https://github.com/Scannou/kathos/compare/v0.2.1...v0.2.2
[0.2.1]: https://github.com/Scannou/kathos/compare/v0.2.0...v0.2.1
[0.2.0]: https://github.com/Scannou/kathos/compare/v0.1.9...v0.2.0
[0.1.9]: https://github.com/Scannou/kathos/compare/v0.1.8...v0.1.9
[0.1.8]: https://github.com/Scannou/kathos/compare/v0.1.7...v0.1.8
[0.1.7]: https://github.com/Scannou/kathos/compare/v0.1.6...v0.1.7
[0.1.6]: https://github.com/Scannou/kathos/compare/v0.1.5...v0.1.6
[0.1.5]: https://github.com/Scannou/kathos/compare/v0.1.4...v0.1.5
[0.1.4]: https://github.com/Scannou/kathos/compare/v0.1.3...v0.1.4
[0.1.3]: https://github.com/Scannou/kathos/compare/v0.1.2...v0.1.3
[0.1.2]: https://github.com/Scannou/kathos/compare/v0.1.1...v0.1.2
[0.1.1]: https://github.com/Scannou/kathos/compare/v0.1.0...v0.1.1
[0.1.0]: https://github.com/Scannou/kathos/releases/tag/v0.1.0
