# Kathos audit, 2026-12-25

Audited: the 0.3.1 release (`main` at `cd4890b`, which differs from the `v0.3.1` tag only in the version number, already raised to 0.3.2), all seven plugins, plus the patched clap-wrapper and RtAudio they ship with. macOS 27.3, Apple silicon. The audit itself fixed nothing. **All 29 findings have been fixed since, in 0.3.2**; the tables say how each was confirmed, and the sections below describe the code as it was before.

## Result

- **Audio thread: clean.** `analyze()` in every plugin is one `AudioRing::write`. No allocation, lock or I/O was found by reading or by the test host.
- **Data races: none found** on the audio path.
- **Validators: all pass.** See [Validators](#validators).
- **4 High, 10 Medium, 15 Low findings.** They sit on the UI thread, in the AU wrapper and in the standalone apps, where the validators do not look.

How sure each finding is:

- **Reproduced**: a program ran it and showed the failure.
- **Traced**: followed through the code, not run.
- **Plausible**: the code path is real, but whether the trigger happens in practice is not proven. The finding says what is missing.

| # | Severity | Finding | Affects | Status |
|---|---|---|---|---|
| H1 | High | One huge sample hangs the host's UI for good | Tuner, Suite with the Tuner panel | **Fixed** 2026-12-25 (was reproduced) |
| H2 | High | State is refused before the AU is initialized | All, AU | **Fixed** 2026-12-25 (was reproduced; hosts unproven), patch 0007 |
| H3 | High | Levels read low and pump with buffers of 1024 and up | Analyzer, Suite | **Fixed** 2026-12-25 (was reproduced) |
| H4 | High | Unplugging the input device opens an alert off the main thread | Standalone apps | **Fixed** 2026-12-25 (was reproduced), patch 0009; a real USB unplug ends in a clean quit |
| M1 | Medium | A NaN or Inf sample blanks the trace until a reset | Vectorscope, Suite | **Fixed** 2026-12-25 (was reproduced) |
| M2 | Medium | A NaN or Inf sample makes low notes read wrong until a reset | Tuner, Suite | **Fixed** 2026-12-25 with H1 |
| M3 | Medium | AU parameter changes made while not rendering are lost or win over a loaded state | All, AU | **Fixed** 2026-12-25 (was reproduced), patch 0008 |
| M4 | Medium | Sample-rate change on the same device is not noticed | Standalone apps | **Fixed** 2026-12-25 (both halves were real: measured), patches 0010 and rtaudio 0002 |
| M5 | Medium | System audio stays dead if a restart fails | Standalone apps | **Fixed** 2026-12-25 (was reproduced) |
| M6 | Medium | The app sets an old sample rate on the audio interface | Standalone apps | **Fixed** 2026-12-25 (was reproduced) |
| M7 | Medium | The app forgets the input device or its channels | Standalone apps | **Fixed** 2026-12-25 (was reproduced) |
| M8 | Medium | A failed preset write empties the old preset and reports success | All | **Fixed** 2026-12-25 (was reproduced) |
| M9 | Medium | Integrated loudness skips audio in fast bounces and long stalls | Meter, Suite | **Fixed** 2026-12-25 (was reproduced), patch 0011 for AU; a host that does not say it renders offline can still outrun it |
| M10 | Medium | An open Save Preset sheet can outlive the plugin | All | **Fixed** 2026-12-25 (was reproduced, also for open menus and settings popups) |
| L1–L15 | Low | See [Low](#low) | | |

The repro programs named here were in `build/audit/`, a local folder that is not in the repository; most findings also give steps that need none. `SA/` below means `libs/clap-wrapper/src/detail/standalone/`.

## High

### H1. One huge sample hangs the host's UI for good (Tuner)

- **Where:** `core/src/pitch/PitchDetector.cpp:101-116`. The unfiltered input enters at `core/src/tuner/TunerEngine.cpp:80`.
- **What happens:** a finite sample of about 1e19 or more overflows the float power spectrum to Inf, and the second FFT turns that into NaN. In the lobe search neither `> 0.0` nor `<= 0.0` is true for NaN, so `tau` stops moving. `best` stays below `_minLag`, and the `continue` on line 115 repeats forever on the main thread.
- **When:** the Tuner's editor is open and not frozen, and something upstream blows up. An unstable filter passes through this range on its way to Inf. Real NaN or Inf input does not trigger it.
- **Effect:** the DAW freezes and unsaved work is lost.
- **Repro, real plugin:** put a plugin that outputs one sample of `1e20` before Kathos Tuner and open the Tuner's editor. The test host did this with `Kathos Tuner.clap`, and with `Kathos Suite.clap` showing all six panels: the main thread was still in `PitchDetector::analyze` after 5 s. The Suite's default layout has no Tuner and does not hang. The host called the view's frame method itself, because a hidden window gets no display-link ticks.
  ```
  cd build/audit/harness
  ./run.sh rel hang Tuner 1e20
  AUDIT_LAYOUT=$PWD/allpanels.txt ./run.sh rel hang Suite 1e20
  ```
- **Repro, engine:** `build/audit/state/tuner_hang 1e20` prints `HANG`; `1e18` returns.

### H2. State is refused before the AU is initialized

- **Where:** `libs/clap-wrapper/src/wrapasauv2.cpp:1403` (save) and `:1471` (load). Unmodified upstream code.
- **What happens:** both return `kAudioUnitErr_Uninitialized` (-10867) until `AudioUnitInitialize` has run. The state is not kept for later.
- **Effect:** in a host that restores before initializing, the plugin opens with default settings: theme, layout, everything. In a host that saves while the AU is uninitialized, no state is saved.
- **Not proven:** which hosts do this. `auval` and `pluginval` do not catch it. Try Logic and Live with the AU version.
- **Repro:** `build/audit/state/au_state KthM Scnu` against the installed AU. Lines A and E:
  ```
  A  save before Initialize: err -10867 (no state)
  E  load the 12 dB state before Initialize: err -10867; after Initialize+render: param.gain_cdb=0
  ```

### H3. The Analyzer reads low and pumps with buffers of 1024 and up

- **Where:** `core/src/spectrum/SpectrumAnalyzer.cpp:173-181` (RMS), `:192-194` (target set to 0) and `:306` (`_live`); fed by `plugins/spectrum/src/SpectrumEditor.mm:272-277`.
- **What happens:** `tick()` takes "no new audio since the last frame" to mean "the audio stopped". When a buffer lasts longer than a display frame (16.7 ms at 60 Hz), some frames fall between two buffers during normal playback, and the levels decay each time.
- **Effect:** measured with a steady sine that should read -20.6 dB, 48 kHz, 60 Hz display:

  | Buffer | RMS (Curve default) | Attack / decay | Peak (Bars default) |
  |---|---|---|---|
  | 512 and below | -20.6 | -20.6 | -20.6 |
  | 1024 | -21.5 | -24.3 (swings -31.0 to -20.9) | -20.7 |
  | 2048 | -22.7 | -35.6 (swings -45.1 to -27.6) | -20.9 |
  | 4096 | -23.2 | -48.7 (swings -62.2 to -35.8) | -21.3 |

- **Repro:** set the host's buffer to 2048 at 48 kHz, play a steady 1 kHz sine and compare the curve with buffer 256. Engine only: `build/audit/state/analyzer_block`.

### H4. Unplugging the input device opens an alert off the main thread (standalone)

- **Where:** `libs/rtaudio/RtAudio.cpp:991-995`, `:1080-1092`, `:2021-2030`; `SA/standalone_host_audio.cpp:36-46`; `SA/macos/AppDelegate.mm:310-321`. Upstream code.
- **What happens:** RtAudio's disconnect listener closes the stream and reports an error, and the handler runs `NSAlert` directly. RtAudio gives Core Audio no run loop, so this should be a Core Audio thread, and AppKit allows windows on the main thread only. RtAudio's handle is already deleted at that point while the stream still counts as running. Changing the source then can wait up to 10 s and use the null handle.
- **Effect:** probable crash on unplug. At best the display stops until the source is picked again.
- **Not proven:** the crash. No device was unplugged in this audit.
- **Repro:** open any Kathos app, set Source to Input device, choose a USB interface, unplug it. If an alert appears, leave it open and change Source.
- **Found while fixing it:** reproduced with a virtual input device that was removed while the Meter app used it. No alert appeared and the app looked alive, but quitting took 11 s and ended in a crash (exit 139), and the settings were not saved.

## Medium

### M1. A NaN or Inf sample blanks the Vectorscope until a reset

- **Where:** `core/src/scope/StereoAnalysis.cpp:86-89` (`flush()` misses NaN) and `:199-200` (auto gain's envelope); unfiltered input at `plugins/scope/src/ScopeEditor.mm:219`.
- **What happens:** the band filters keep NaN forever, so every Low / Mid / High point is dropped, and that is the default view. After Inf the auto gain also stays at its minimum, -30 dB, even after the filters recover. A finite `1e20` sticks the gain too.
- **Repro:** `build/audit/state/scope_nan`. Five seconds after one NaN, 14400 of 14400 band points are still not finite and all three band meters read silent. After one Inf or `1e20`, gain is 0.0316 instead of 1.5073. In a host: one NaN sample before Kathos Vectorscope with its editor open.
- **Clears it:** a settings change or rate change for the filters; reopening the editor for the gain.

### M2. A NaN or Inf sample makes the Tuner misread low notes until a reset

- **Where:** `core/src/tuner/TunerEngine.cpp:80-82`; `Biquad::run` in `core/include/kathos/tuner/TunerEngine.h`.
- **What happens:** the 150 Hz low-pass keeps NaN, so the second, more exact measurement for notes under 100 Hz never works again. The rest recovers, so the display looks healthy.
- **Repro:** `build/audit/state/tuner_nan`. The same E2 with overtones reads 82.77 Hz normally and 83.47 Hz after one NaN, about 15 cents higher.
- **Clears it:** Clear History, a rate change, or reopening the editor.

### M3. AU parameter changes made while not rendering are lost or win over a loaded state

- **Where:** `libs/clap-wrapper/src/wrapasauv2.cpp:596-604`, `:1123-1172`; `libs/clap-wrapper/src/detail/auv2/process.cpp:195-206`, `:807-843` (patches 0001 and 0002).
- **What happens:** a change is staged until the next render, and nothing applies the staged ones on save or load. With the AU uninitialized, only the AU's own copy changes.
- **Repro:** `build/audit/state/au_state KthM Scnu`:
  - C: Gain 12, render, Gain 6, save without rendering. The state holds 12.
  - D: then load the 12 dB state and render. The plugin ends at 6 while the host shows 12.
  - F, G: set Gain before `AudioUnitInitialize`. The host shows 12 (or -6), the plugin uses 0.
- **Not proven:** which hosts do this in normal use.

### M4. A sample-rate change on the same device is not noticed (standalone)

- **Where:** `libs/rtaudio/RtAudio.cpp:1389`, `:1624` (the rate is only read or set when opening); `plugins/common/src/SystemAudio.mm:268` (read once) and `:362` (the only listener is for a different default device).
- **Effect:** every frequency is off by the ratio of the rates. From 48 to 44.1 kHz, 440 Hz would read about 479 Hz.
- **Not proven:** that the stream carries on at the new rate. For system audio, the private aggregate device may resample to the old rate, which would make that half harmless.
- **Repro:** Tuner app, play a 440 Hz tone, change the device's rate in Audio MIDI Setup. Do it once per Source.

### M5. System audio stays dead if the restart after a device change fails (standalone)

- **Where:** `plugins/common/src/SystemAudio.mm:356-361`; `plugins/common/src/PluginBase.cpp:313`, `:325-328`.
- **What happens:** the listener calls `stop()`, which removes the listener, then `start()`, and ignores the result. After a failure there is no stream, no listener and no fallback to the input. Picking "System audio" again returns early because it is already selected.
- **Clears it:** switch Source to Input and back, or relaunch.
- **Not proven:** how often `start()` fails while devices switch.
- **Repro:** switch the default output quickly between an interface, AirPods and speakers; look for `cannot create` in the log (subsystem `com.scannou.kathos`). Reliable version: make `open()` return false once in the listener.

### M6. The app sets an old sample rate on the audio interface (standalone)

- **Where:** `plugins/common/src/PluginBase.cpp:397`, `:420`; `SA/standalone_host_audio.cpp:264`, `:386-390`; `libs/rtaudio/RtAudio.cpp:1624-1636`.
- **What happens:** the rate in use is saved as if the user had chosen it, and is forced on the device the next time the input opens. That changes it for every app on the Mac, a running DAW included.
- **Repro:** launch an app with the interface at 48 kHz and quit. Set the interface to 96 kHz in a DAW. Relaunch and pick Input device: the interface drops to 48 kHz.

### M7. The app forgets the input device or its channels (standalone)

- **Where:** `plugins/common/src/PluginBase.cpp:388-397` and `:412-415`.
- **What happens, two cases:**
  - Interface unplugged when the app quits: its name is no longer in the device list, so line 394 returns and nothing is saved. The next launch uses the default input.
  - Interface missing at launch: only its name is remembered. The next save stores it with the fallback device's channel and rate.
- **Repro 1:** choose an interface on inputs 3/4, unplug it, quit, plug it in, launch. The default input is used.
- **Repro 2:** choose it on 3/4, quit, unplug, launch and quit, plug it in, launch. It opens on 1/2.

### M8. A failed preset write empties the old preset and reports success

- **Where:** `core/src/PresetStore.cpp:42-48`.
- **What happens:** the stream is checked before its buffer is written out. Small files only reach the disk when the stream closes, and that error is ignored. The empty temporary file is then renamed over the good preset. Default settings of the panels measured are 444 to 733 bytes, so ordinary presets are affected.
- **Repro:** `build/audit/state/w` blocks writes and saves over an existing preset. With 1500 bytes, `save` returns true and the file is 0 bytes. With 6000 bytes it fails correctly. By hand: Save Preset > Replace on a full disk.
- **Found while fixing it:** on real full disks (APFS and HFS+ images) the old preset was never emptied, because creating or renaming the file fails first. That takes a disk that accepts the new file but not its contents. On a full APFS disk the save still reported success although nothing was saved: line 49 dropped the rename's error.

### M9. Integrated loudness skips audio in fast bounces and long stalls (Meter)

- **Where:** `plugins/meter/src/MeterMeasurement.cpp:24` and `:58`.
- **What happens:** one update takes at most 131072 frames and drops the rest without telling the loudness engine. With the 50 ms timer, audio is lost above about 54 times real time at 48 kHz, or 14 times at 192 kHz, and sooner if the main thread is busy. The comment accepts this for long stalls, but `MeterMeasurement.h` promises that the measurement "misses nothing".
- **Not proven:** which hosts bounce that fast.
- **Repro:** reset loudness, bounce a long, light project offline, then compare integrated loudness and measurement time with real-time playback.

### M10. An open Save Preset sheet can outlive the plugin

- **Where:** `render/common/src/Menus.mm:89-93`; the raw pointer is at `plugins/common/include/kathos/plugin/EditorSupport.h:136-137`.
- **What happens:** pressing Save calls `currentText()`, which reads the plugin's module. Nothing closes the sheet when the editor or the plugin goes away. The sheet sits on the host's window, so it can stay if the host keeps that window and only removes the plugin.
- **Effect:** use after free, possible crash.
- **Not proven:** a host that lets you remove the plugin while the sheet is open.
- **Repro to try:** in a host with one window for the whole chain (Reaper's FX window), open Save Preset, remove the plugin by undo or a control surface, then press Save. Use an address-sanitizer build.

## Low

| # | Finding | Where | Repro | Status |
|---|---|---|---|---|
| L1 | The Studio theme becomes "Custom" in the Analyzer and in Suite Theme. The range check still ends at 14, but there are 16 themes. Colours stay right. | `core/include/kathos/spectrum/SpectrumSettings.h:223`; same line in `scope/ScopeSettings.h:132`, hidden there by `themeMatching` | Analyzer > Theme > Studio, reopen the settings. `build/audit/state/t`: `theme 15 (Studio) -> 0` | **Fixed** 2026-12-25 (was reproduced) |
| L2 | VST3: the result of a resize request is inverted (`!resizeView`, where success is 0). If the host refuses, the editor resizes anyway and the wrong size is saved. | `libs/clap-wrapper/src/detail/vst3/plugview.cpp:266` (upstream) | Drag the resize grip in a host that refuses `resizeView` | **Fixed** 2026-12-25 (was reproduced; patch 0012) |
| L3 | AU: the host is not told that settings changed, so a theme or layout edit may not mark the project as modified. | `libs/clap-wrapper/src/detail/auv2/auv2_base_classes.h:582`, `:609` (upstream) | Logic, saved project, change only the theme, close: does it ask to save? | **Fixed** 2026-12-25 (was reproduced; patch 0013) |
| L4 | Gain accepts NaN from the host or typed as "nan". It reaches all analyzers, stays until Gain is set again, and saves as 0 dB. | `plugins/common/src/PluginBase.cpp:546-549`, `:562` | Type `nan` in the host's Gain field, or `./run.sh rel extra Meter` in `build/audit/harness` | **Fixed** 2026-12-25 (was reproduced) |
| L5 | A finite garbage sample sticks in the Meter until Reset Loudness. | `core/src/meter/MeterEngine.cpp:107-119` | `build/audit/state/meter_big`: after one `1e20`, integrated reads -inf and TP max 400 dB | **Fixed** 2026-12-25 (was reproduced) |
| L6 | The Meter's measurement time rescales when the sample rate changes. | `core/src/meter/Loudness.cpp:179`, `:250-252` | `meter_big`: 10.00 s becomes 5.00 s on going from 48 to 96 kHz | **Fixed** 2026-12-25 (was reproduced) |
| L7 | The Vectorscope only analyses the last 50 ms of each buffer. At 4096 / 44.1 kHz, 46 % is never drawn. | `plugins/scope/src/ScopeEditor.mm:33`, `:210-212` | Buffer 4096, short clicks: some never show | **Fixed** 2026-12-25 (was reproduced) |
| L8 | Analyzer auto gain jumps in one step after the window was covered; the time step has no limit. | `plugins/spectrum/src/SpectrumEditor.mm:263`, `:282` | Auto gain on, cover the window for over 5 s, uncover it in a quiet part | **Fixed** 2026-12-25 (was reproduced) |
| L9 | Compass resolution settings collapse at high rates (FFT capped at 65536). At 192 kHz "Finest" equals "Fine"; at 384 kHz all three are equal. | `core/src/compass/CompassEngine.cpp:35-39` | 192 kHz, switch between Fine and Finest | **Fixed** 2026-12-25 (was reproduced) |
| L10 | AU: two staged changes to one parameter with different offsets can end on the older value. | `libs/clap-wrapper/src/detail/auv2/process.cpp:186-206`, `:832-841` (patch 0001) | Stage (offset 100, v1), then (offset 0, v2), drain: v1 wins | **Fixed** 2026-12-25 (was reproduced; patch 0013) |
| L11 | Standalone: after a failed start, the next attempt to open audio always fails too. | `SA/standalone_host_audio.cpp:180`, `:288-294`, `:325-329` (upstream) | Make `AudioDeviceStart` fail once, pick the device twice | **Fixed** 2026-12-25 (was reproduced; patch 0014) |
| L12 | The apps' settings file is overwritten in place and write errors are ignored. A crash or full disk at that moment loses it. | `SA/standalone_host.cpp:327-343` (upstream) | Quit an app with a full disk | **Fixed** 2026-12-25 (patch 0014; on full disk images the old app kept its settings too, so it takes a crash in the middle) |
| L13 | A preset name over 100 bytes cut inside a non-ASCII character cannot be saved, and no reason is given. | `core/src/PresetStore.cpp`, `cleanName()` | `build/audit/state/s`: 33 kana save, 34 fail | **Fixed** 2026-12-25 (was reproduced) |
| L14 | Intel only: filters and averages on the UI thread run without a denormal guard. | `core/src/spectrum/SpectrumAnalyzer.cpp:157`, `core/src/meter/`, `core/src/tuner/` | Intel Mac, long digital silence, watch CPU | **Fixed** 2026-12-25 (not measured on Intel) |
| L15 | Analyzer auto gain waits too long before it lowers the scale: only frames with new audio counted towards the 5 s. Found while fixing H3. | `plugins/spectrum/src/SpectrumEditor.mm:281` at `d653df9` | Buffer 2048 at 48 kHz, quiet steady tone: the scale moved after about 14 s | **Fixed** 2026-12-25 (was reproduced) |

## Validators

Run on a RelWithDebInfo arm64 build of HEAD. The release build is universal; the x86_64 half was not run.

| Plugin | clap-validator 0.4.1 | vst3 validator | auval -strict | pluginval 10, VST3 | pluginval 10, AU |
|---|---|---|---|---|---|
| Analyzer | pass | pass | pass | pass | pass |
| Vectorscope | pass | pass | pass | pass | pass |
| Spectrogram | pass (1 warning) | pass | pass | pass | pass |
| Meter | pass | pass | pass | pass | pass |
| Tuner | pass (1 warning) | pass | pass | pass | pass |
| Compass | pass | pass | pass | pass | pass |
| Suite | pass | pass | pass | pass | pass |

- **clap-validator:** 44 tests each, 0 failed, 10 skipped (64-bit audio, preset discovery and similar, which the plugins do not offer). The two warnings were about timing, while other validators ran in parallel: Spectrogram took 2.13x longer on denormals, and Tuner took 106 ms to scan (the limit is 100). Three re-runs of each gave no warning; the Tuner once measured 1.97x on denormals.
- **auval:** the same 3 warnings for every plugin: it offers MIDI but its type is `aufx`, the preset name is not kept in the class data, and a recommended property is missing.
- **How AU was tested:** temporary copies with manufacturer code `KAud`, removed afterwards. A first AU run failed only because macOS had not registered the new copies yet; the full re-run passed.
- **Trap in `scripts/validate.sh`:** its AU steps test whatever is installed, not the build you pass. Installed now: 0.2.8 in `~/Library` and 0.3.0 in `/Library`.

## Real-time and race tests

A small CLAP host (`build/audit/harness/host.mm`) ran all seven plugins. Results were the same for each:

| Test | What ran | Result |
|---|---|---|
| Real-time calls | 41,940 `process()` calls per plugin; 44.1 to 192 kHz; blocks of 0 to 4096 frames and one of 16384, over the announced maximum; mono, stereo, mono to stereo; NaN, Inf and denormal audio | 0 allocations, locks or file calls; output always bit-exact |
| Races (thread sanitizer) | 24,000 to 57,000 blocks per plugin, while the main thread saved and loaded states, opened and closed the editor, drew frames and re-activated at four rates | 0 reports |
| State | Round trips, truncated and oversized blobs, 600 corrupted blobs per plugin | Round trips identical, no crash |
| Core tests (thread sanitizer) | 246 test cases | All pass, 0 reports |

Both detectors were checked against deliberate violations and caught them. Limits: the call counter does not see raw system calls or Objective-C messages as such, Apple's frameworks are not instrumented, and the VST3/AU wrappers and the system-audio thread were only read, not run this way.

Repro: `cd build/audit/harness`, then `./run.sh rel rt Meter`, `./run.sh rel state Meter` or `./run.sh tsan race Meter 60`.

## Checked and found clean

- **AudioRing:** the memory ordering is right. Blocks of 0 or 1 frame, blocks larger than the ring, and mono to stereo are handled.
- **Activation:** no plugin overrides `onActivate`. The ring is allocated once in the constructor, so a rate or buffer change cannot replace it under the system-audio thread.
- **Input / system audio hand-over:** the two callers of `analyze()` can never both be inside. The worst case is one dropped block.
- **Rate change with an editor open:** the Analyzer, Vectorscope, Spectrogram, Tuner, Compass and Meter all rebuild for the new rate.
- **State:** default settings survive save, load, save unchanged. Truncated blobs are refused before anything is applied. Missing keys return to defaults. Version 1 and 2 states load.
- **NaN / Inf:** the Analyzer, Spectrogram, Compass and Meter recover.
- **Metal:** no buffer is reused while the GPU has it.

## Not covered

- No finding was tried in a real DAW, and neither were the fixes.
- x86_64 was not run, nor macOS versions before 27.
- The standalone apps were read, not run, in the audit. For the fixes they were run, with a virtual input device and once with a real USB interface being unplugged.
- Label, grid and hover drawing were not reviewed.

# Second audit, 2026-12-26

Audited: what changed after 0.3.2, `main` at `937399a` (0.3.3, not released): clap-wrapper 0.18.0 with seven patches instead of 0.16.0 with fourteen, no RtAudio, and one base for the six editors. The tests of the first audit were run again on all of it, and for the first time on the x86_64 half, under Rosetta. The audit itself fixed nothing; the Status column says what has been fixed since, and the sections below describe the code as it was. macOS 27.3, Apple silicon.

## Findings

| # | Severity | Finding | Affects | New since 0.3.2 | Status |
|---|---|---|---|---|---|
| N1 | High | A block of silence when a host sets a parameter or loads a state while it renders | All, AU | Yes | **Fixed** 2026-12-27 (was reproduced), patch 0008 |
| N2 | Medium | The settings show the chosen input device while the app listens to another, or to none | Standalone apps | Yes | **Fixed** 2026-12-27 (both repros run again) |
| N3 | Medium | Without the chosen device the app opens the default input, a Bluetooth headset's microphone included | Standalone apps | No | **Fixed** 2026-12-27 (was reproduced) |
| N4 | Low | Data race on the bypass parameter's ID while a state loads | All, AU | Yes | Reproduced; harmless here |
| N5 | High | Deadlock when a host loads a state on another thread | All, AU | Yes | **Fixed** 2026-12-27 (was reproduced), patch 0007. Missed by this audit, found by CI |

### N1. A block of silence while a host acts on the AU

- **Where:** `libs/clap-wrapper/src/wrapasauv2.cpp:1903` (upstream). `Render()` only tries the process lock and writes silence when it is taken (`:1992-2013`). `SetParameter` takes that lock (`:845`), and so does our patch 0001 when a state is loaded (`dropWaitingParameters`, `:2430`).
- **What happens:** the comment there has a long `flush()` in mind, but a parameter change that holds the lock for microseconds has the same effect. The whole block is lost, not delayed. In 0.3.2 the render waited for the lock.
- **Effect:** the plugins promise to pass audio through untouched. Here a block of 512 frames is a 10.7 ms hole in it.
- **Measured** (512 frames at 48 kHz, noise in, output compared bit for bit, the host acting from a second thread):

  | Host action | 0.3.2 | `937399a` |
  |---|---|---|
  | none | 0 of 938 blocks | 0 of 33,762 |
  | Gain set 60 times a second, 4 x 90 s | 0 of 16,877 (3 x 60 s) | 26 of 33,757 |
  | Gain set 1000 times a second, 3 x 60 s | 0 of 16,880 | 15 of 16,879 |
  | state loaded 50 times a second, 2 x 60 s | not run this long | 6 of 11,252 |
  | state saved 50 times a second, 2 x 60 s | not run this long | 0 of 11,253 |

- **Limits:** not tried in a DAW. A host that sets parameters on the render thread, as many do for automation, is not affected; one that does it from its interface while you turn a control is. VST3 waits for its lock (`wrapasvst3.cpp:302`) and is not affected.
- `auval` and `pluginval` do not notice it.
- **After the fix:** the render waits for the lock, for half a block at most and in an offline bounce for a second. 0 blocks altered in 4 x 90 s each of 60 and 1000 parameter changes and 50 state loads a second with the Meter, and in 60 s each of 1000 parameter changes and 50 state loads a second with the Suite. Rendering as fast as it goes, with 1000 changes a second for 20 s: 1,457 silent blocks before, 0 after. A `flush()` made to take 200 ms still costs a silent block, after 5.3 ms; offline the render waits for it.

### N2. The settings show a device the app does not listen to

- **Where:** `plugins/common/src/PluginBase.cpp:384`. `audioSetup()` returns the device chosen as soon as it is connected, whether it is the one in use or not. Up to 0.3.2 it asked the app what was open.
- **Repro 1:** start an app without the chosen device, then connect it and open Settings. The device is shown as chosen, the rate beside it is that of the default input, and that is what the app listens to.
- **Repro 2:** unplug the device in use, press OK, connect it again and open Settings. The device is shown as chosen; nothing is open and the picture stays still.
- **Way out:** choosing the same device again opens it, but nothing says that this is needed.
- **After the fix:** the settings show the device that is open, or None, and a line under it says that the chosen one is not connected, or connected but not in use.

### N3. The default input is opened in place of the chosen device

- **Where:** `plugins/common/src/PluginBase.cpp:327` asks for the default when the device is missing; clap-wrapper's `resolveInputDevice()` returns whatever that is.
- **What happens:** with a Bluetooth headset connected its microphone is usually the default input. The app opened it, at 16 kHz. Opening a headset's microphone can switch its playback to the lower call quality for as long as it is open (known behaviour of such headsets, not measured here).
- **Repro:** choose an audio interface, quit, unplug it, connect a headset, start the app.
- clap-wrapper's own defaults avoid microphones (`defaultInputToOpen()`), but not for a request that names no device.
- **After the fix:** nothing is opened in place of a chosen device, as after an unplug. At launch a message says that it is not connected, with a button to the audio settings; the choice is kept, and once the device is back the user picks it there. Only an app set to the system's default input still opens whatever that is.

### N4. Race on the bypass parameter's ID

- **Where:** `libs/clap-wrapper/src/wrapasauv2.cpp:568` writes `_bypassParamID` while a state loads; `:887` reads it in `SetParameter` on another thread (upstream). The plugins have no bypass parameter, so it is the same value before and after.
- **Repro:** thread sanitizer, parameters set while states load.

### N5. Deadlock when a host loads a state on another thread

- **Where:** `libs/clap-wrapper/src/wrapasauv2.cpp`, `onIdle()` (upstream): it tells the host of changes with the AU's entry mutex held. Our patch 0007 had moved one such call there, which was only half of it.
- **What happens:** the main thread holds the entry mutex and waits for AudioToolbox's lock on its listeners; the host's thread holds that one while it delivers a change, and waits for the entry mutex to read the value. The host freezes. 0.3.2 has no such mutex.
- **Repro:** two of 51 `pluginval` runs of the Meter's AU stopped in "Plugin state" or "Plugin state restoration". A program that loads states and announces values on a second thread hangs after 125 to 28,000 loads.
- **After the fix:** 57,000 loads in 20 s without a hang. The host hears of the changes at the next idle tick, several loads in a row as one.
- The audit's own 35 validator runs had passed by luck.

## What passed

| Test | Result |
|---|---|
| Core tests, also with the thread sanitizer and on x86_64 | 273 of 273 each |
| CLAP test host, all seven: real-time calls, state, races | 0 allocations, locks or file calls; 41,940 blocks each bit-exact; no races |
| The same on x86_64 under Rosetta (without the call counter) | Bit-exact, all pass; clap-validator 0 failures |
| `auval`, `pluginval`, clap-validator, VST3 validator | 35 of 35 |
| Repros of the first audit: H1, H2, M3, L2, L3, L4, L10, and the AU offline switch of M9 | All still fixed |
| Input device unplugged, back, source switched | Right apart from N2 |

The shared editor base and the six editors on it were read in full: no finding.

**Not covered:** a real DAW, a real Intel Mac, the first request for microphone access. A real USB interface was unplugged from the Suite app on 2026-12-27, after the fixes: the message appears and the app quits cleanly.
