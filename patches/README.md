# Submodule patches

Fixes to third-party submodules that are not upstream yet. `scripts/bootstrap.sh`
applies every `patches/<submodule>/*.patch` to `libs/<submodule>` once, in
order (the newest patch that already reverses cleanly, and every one before
it, is skipped: a later patch may change lines an earlier one added).
`.gitmodules` sets `ignore = dirty` for patched submodules so the applied patch
does not show as a change.

To update a patch: edit the files in `libs/<submodule>`, then
`git -C libs/<submodule> diff > patches/<submodule>/<name>.patch`.
When updating the submodule itself, re-run bootstrap and drop patches that
upstream has taken.

## clap-wrapper

### 0001-auv2-stage-parameter-changes-from-other-threads

Crash (EXC_BAD_ACCESS / bus error) in AUv2 builds of any plugin with parameters.
Hosts call `AudioUnitSetParameter` from any thread; `WrapAsAUV2::SetParameter`
appended straight to `ProcessAdapter::_events`, a `std::vector` the audio
thread sorts, hands to the plugin and clears in `process()` without a lock.
When the vector grew, `process()` read freed memory. pluginval's "Parameter
thread safety" test (strictness 10) hits it in roughly one run out of four.

The patch stages parameter changes from `addParameterEvent` in a preallocated,
per-parameter-coalesced list under a spin lock that writers hold only for a
short copy; `process()` moves them into `_events` with a try-lock, so the audio
thread never waits (busy lock: they move next cycle) and never reallocates.

Upstream: free-audio/clap-wrapper, affects v0.16.0 (latest at the time).

### 0002-auv2-guard-the-process-adapter-against-setparameter

Crash (EXC_BAD_ACCESS, `this == nullptr` in `addParameterEvent`) in AUv2 builds:
`WrapAsAUV2::SetParameter` checks `_processAdapter` and then calls into it, while
`deactivateCLAP()` (AudioUnitUninitialize, often on another thread) deletes it
in between. pluginval's "Parameter thread safety" test hits it in roughly one
run out of twenty, when queued `SetParameter` calls land after the plugin is
uninitialized.

The patch guards `_processAdapter`'s creation, deletion and use in
`SetParameter` with a spin lock held only around the pointer check and a short
copy. Rendering never takes it, and Uninitialize never overlaps a render.

### 0003-standalone-open-only-the-audio-devices-the-plugin-needs

Not a fix: a small plugin extension for the standalone app. The app always
opened the default input and output devices (and asked for microphone access at
launch), also for a plugin that takes its audio elsewhere. Our apps analyse
system audio by default and play nothing, so the microphone was open, and its
indicator lit, for nothing. Leaving out the input alone is not enough: an
output-only stream on a device that also has inputs (an audio interface) counts
as recording for macOS and lights the microphone indicator too.

The app now asks the plugin for the extension
`clap-wrapper.standalone-audio-io/1` (`wants_input`, `wants_output`). Without
`wants_input` no input device is opened and no microphone access is requested.
When the plugin wants neither, no audio stream is opened at all: the plugin is
activated and runs without `process()` calls. The devices chosen in Audio/MIDI
Settings are kept. When an answer changes the plugin calls
`host->request_restart()`, and the app reopens the stream with the devices
needed then. A plugin without the extension behaves as before. `PluginBase`
implements the plugin side.

### 0004-standalone-app-settings-in-the-plugin-and-hidden-title-bar

Not a fix: lets the plugin show the standalone app's settings in its own
settings window.

- The host extension `clap-wrapper.standalone-app/1` lists the audio devices,
  gets and sets the ones in use, and shows or hides the window's title bar.
  `IHost::host_get_extension` passes extensions of the wrapper itself on to the
  plugin.
- The plugin extension `clap-wrapper.standalone-settings/1` (`show`) opens the
  plugin's settings from the app menu's Settings… instead of the wrapper's
  Audio/MIDI window.
- With the title bar hidden the content fills the window. The window buttons
  show while the mouse is over the top edge, and the window moves by dragging
  that edge, or anywhere with Command held.

### 0005-standalone-input-only-stream-device-names-and-input-channels

Four changes to the standalone app's audio, on top of 0003 and 0004:

- **Input-only stream.** The app opened an output device beside the input,
  only because `clapProcess()` always wrote to an output buffer. It now skips
  that buffer when there is none, and opens the output only when the plugin
  wants it (`wants_output`).
- **Reconnected devices.** RtAudio's device IDs last only while a device stays
  connected; one that reconnects gets a new ID. Reopening the stream with the
  old ID failed with "RtApi::getDeviceInfo: deviceId argument not found". The
  app now remembers the device names and finds a device again by name, or
  falls back to the default device (keeping the name for the next restart).
- **Input channels.** `StandaloneAudioSetup::input_first_channel` chooses the
  first of the two input channels read, so an interface's loopback channels
  (RME TotalMix FX Loopback) can be analysed. `StandaloneAudioDevice` gains
  `input_channels` and `output_channels`.
- **Saved setup.** The wrapper saves no devices. A setup the plugin sets
  before the app starts its audio (from its saved state, while it loads) is
  now what the audio starts with, instead of opening a stream that the
  default devices then replace.

### 0006-standalone-keep-the-window-in-place-at-launch

With the title bar hidden (0004), the app window lost a title bar's height
at every launch: it moved down and the plugin's saved size shrank. Three
causes, all at launch, while the window still has the nib's title bar:

- macOS's window restoration brought the frame back a title bar's height
  shorter. The window now has `restorable` off and saves its frame itself
  (user default `ClapWrapperMainWindowFrame`, on move, resize and quit). It
  comes back as saved when its top edge is on a connected display. A frame
  autosave name was tried first: it moved a window saved on a secondary
  display onto the main one.
- `windowDidResize` passed that shorter content size to the plugin, which
  saved it. It now does nothing until the window is set up.
- Hiding the title bar kept the content in place, so the frame shrank. At
  launch it now keeps the frame; later switches still keep the content.

### 0007-auv2-save-and-restore-state-while-uninitialized

`WrapAsAUV2::SaveState` and `RestoreState` returned
`kAudioUnitErr_Uninitialized` before `AudioUnitInitialize` and after
`AudioUnitUninitialize`. A host that restores a project before it initializes
the AU got the plugin's defaults, and one that saves while the AU is
uninitialized saved no state. Audio Units allow both, and so does CLAP for a
plugin that is not activated. The two now need only the plugin itself, which
exists from the AU's constructor on. auval and pluginval do not test this.

Upstream: free-audio/clap-wrapper, affects 1cca996.

### 0008-auv2-deliver-parameter-changes-made-while-not-rendering

On top of 0001 and 0002. Parameter changes reached the plugin only with a
render, and not at all while the AU was not initialized: the host showed the new
value and the plugin kept the old one. A state saved before the next render held
the old value, and a change still waiting when a state was loaded overwrote the
loaded value afterwards. Now:

- a change made while the AU is not initialized is kept, and handed over with
  `clap_plugin_params.flush()` before the plugin is activated; changes no
  render has taken when the AU is uninitialized are kept too;
- saving a state hands over what is waiting first;
- loading a state drops what is waiting: the state is newer.

`flush()` must not overlap `process()`, so a spin lock keeps them apart, as in
the wrapper's VST3 side. Rendering finds it taken only while a save hands over
waiting changes; a save gives up after 0.2 s and leaves them to the next render.
The plugin's own edits that come out of `flush()` are announced to the host
after the lock is released.

Upstream: free-audio/clap-wrapper, affects 1cca996.

### 0009-standalone-survive-an-unplugged-audio-device

When the open device is unplugged, RtAudio closes the stream on a Core Audio
thread and reports an error before it has finished. The app showed an `NSAlert`
right there; off the main thread that throws, so the stream stayed half closed:
"running", without its handle. Nothing showed, and the next stop (quitting, or
choosing another device or source) waited 10 s for a callback that could not
come and then crashed, before the settings were saved.

A disconnect now goes to `StandaloneHost::onAudioDeviceDisconnected`, which only
queues a message for the main thread, so RtAudio finishes closing. The message is
a sheet on the app window: which device went, OK, and a button to the audio
settings. Nothing is reopened by itself; the user chooses. The app can be quit
with the message open. Other errors RtAudio reports off the main thread are shown
on it as well, and stopping no longer waits once the stream is closed.

### 0010-standalone-follow-the-device-sample-rate

The app always asked for a rate, by default the output's, and RtAudio sets that
on the device: opening an interface at another rate changed it for every program
on the machine. And when another program changed the rate, the stream went on at
the new one while the plugin was still activated for the old.

A rate of 0 now means the device's own, which is the default; only a rate asked
for is set on the device (`StandaloneAudioSetup::sample_rate`). The app looks at
the open stream's rate now and then and reopens it, at the device's rate, when
that has changed. Needs rtaudio patch 0002.

### 0011-auv2-offline-render-property

Passes `kAudioUnitProperty_OfflineRender`, which hosts set around a bounce, on to
the plugin's `clap.render` extension, as the VST3 side does with
`kOffline`. Offered only by a plugin that has the extension and no hard
realtime requirement. Kathos Meter then measures every block of a bounce, however
fast the host renders.

Upstream: free-audio/clap-wrapper, affects 1cca996.

### 0012-vst3-editor-size-the-host-refused

`WrappedView::request_resize` took `resizeView()`'s result the wrong way round
(`kResultOk` is 0). The request also reaches the host later, from `onIdle()`:
the main thread's ID it is compared with is never set, so the plugin is always
told yes. When the host then refuses, the plugin now gets back the size the host
has for the view.

Upstream: free-audio/clap-wrapper, affects 1cca996.

### 0013-auv2-tell-the-host-of-changes

- `mark_dirty()` did nothing: a host could not know that a theme or a layout had
  changed, and that there is something to save. It now announces a changed
  `kAudioUnitProperty_ClassInfo`, once for any number of changes.
- `param_request_flush()` did nothing: a parameter edited in the plugin's editor
  reached the host with the next render only. Without one, `onIdle()` now takes
  it with `flush()`.
- Two changes of a parameter staged for different renders (0001) were sorted by
  their offsets, and the older could win. One for an earlier offset now replaces
  those left for later ones.

Upstream: free-audio/clap-wrapper, affects 1cca996.

### 0014-standalone-failed-start-and-safe-settings

- After `startStream()` failed the stream stayed open, and the next
  `openStream()` failed for that alone.
- The settings file was overwritten in place and write errors were ignored. It
  is now written beside the old one and takes its place when it is complete.

Upstream: free-audio/clap-wrapper, affects 1cca996.

## rtaudio

### 0001-core-remove-the-input-disconnect-listener-on-close

`RtApiCore::closeStream()` removes the input device's disconnect listener only
when `disconnectListenerAdded[0]` (the output's flag) is set. After an
input-only stream the listener stays registered, and the next `openStream()` on
the same device fails with "RtApiCore::probeDeviceOpen: system error setting
disconnect listener for device (N)". The patch checks `[1]`. Duplex streams
hid it; clap-wrapper patch 0005 opens input-only streams.

Upstream: thestk/rtaudio, affects 6.0.1 (latest release at the time).

### 0002-core-current-rate-of-the-device

`RtApiCore::getStreamSampleRate()` returned the rate the stream was opened with.
Another program can change the device's nominal rate, and the stream then runs at
that, so it now returns the device's current one. `probeDevices()` updates
`currentSampleRate` of devices it already knows, too. The open stream's device ID
is kept apart from the `CoreHandle`, which a disconnect deletes on another
thread.

Upstream: thestk/rtaudio, affects 6.0.1.
