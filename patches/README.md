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

The submodule is at v0.18.0. Up to 0.3.2 it was at `1cca996` (v0.16.0) with 14
patches, and RtAudio with two. Most of what they did is in v0.18.0, and its own
Core Audio backend took RtAudio's place. Numbers in `AUDIT.md` and older commits
are of those patches.

### 0001-auv2-parameter-changes-and-the-state

What upstream's own handling of parameter changes leaves out:

- saving a state hands over the changes no render has taken yet, so that the
  state holds what the host has set. While the host renders it waits for the next
  render (at most three blocks) rather than flush: a render that has to wait too
  long for the process lock renders a silent block;
- loading a state drops them: the state is newer;
- of two changes of a parameter for different renders the later one wins. They
  were sorted by their offsets, and the older could come last.

Upstream: free-audio/clap-wrapper, affects v0.18.0.

### 0002-vst3-editor-size-the-host-refused

A plugin's `request_resize()` reaches the host later, from `onIdle()`: the main
thread's ID it is compared with is never set, so the plugin is always told yes.
When the host then refuses, the plugin now gets back the size the host has for
the view.

Upstream: free-audio/clap-wrapper, affects v0.18.0.

### 0003-standalone-save-the-state-safely

The file with the plugin's state was overwritten in place and write errors were
ignored. It is now written beside the old one and takes its place when it is
complete.

Upstream: free-audio/clap-wrapper, affects v0.18.0.

### 0004-standalone-run-without-audio-devices

Our apps analyse system audio by default and play nothing. They need no audio
device then, and an open one would light macOS's microphone indicator (an
output-only stream on an interface with inputs does, too).

- A `request_audio_config` (`clapwrapper/standalone_features.h`) that names no
  device on either side now runs the plugin without a stream: active, without
  `process()` calls. Upstream reports an error and leaves the plugin inactive.
- What the plugin asks for before the app starts its audio, from `init()` or with
  its saved state, is what opens first. The header says so, but the defaults were
  opened, and the request followed a moment later.
- Microphone access is asked for only when an input is wanted.

Upstream: free-audio/clap-wrapper, affects v0.18.0.

### 0005-standalone-settings-in-the-plugin-and-the-window

Not a fix: lets the plugin show the app's settings in its own settings window,
and hide the title bar. `standalone_app_extension.h` has both extensions.

- The plugin extension `clap-wrapper.standalone-settings/1` (`show`) opens the
  plugin's settings from the app menu's Settings… instead of the wrapper's
  Audio/MIDI window.
- The host extension `clap-wrapper.standalone-window/1` shows or hides the
  window's title bar. With it hidden the content fills the window. The window
  buttons show while the mouse is over the top edge, and the window moves by
  dragging that edge, or anywhere with Command held.
- The window keeps its frame itself (user default `ClapWrapperMainWindowFrame`)
  instead of upstream's frame autosave, which moves a window saved on a secondary
  display onto the main one. It comes back as saved, hidden title bar included,
  when its top edge is on a connected display. At launch the frame is kept while
  the title bar is hidden, and resizes are not passed on to the plugin until the
  window is set up; either would shrink it by a title bar's height every time.

### 0006-standalone-message-for-a-lost-device

Not a fix: when the device of the running stream goes away, upstream shows an
error and opens the stream again once the device is back. Here a sheet on the
app window says which device went, with a button to the audio settings, and
nothing is opened by itself: the user chooses.

### 0007-auv2-tell-the-host-without-the-lock

Deadlock. Telling the host of a changed value or property takes AudioToolbox's
lock on its listeners, and the wrapper did it with the AU's entry mutex held: from
`onIdle()`, from a state being loaded and from a flush. Another thread takes the
two in the other order when it delivers a change and reads the value from the AU,
as hosts do that load states on a thread of their own. Then both wait for good, and
the main thread is one of them. v0.16.0 had no such mutex.

What the host is to hear is now collected (`tellHost()`), and `onIdle()` tells it
after it has let go of the mutex. pluginval's "Plugin state" tests hung in 2 of
51 runs of the Meter's AU; a test made for it (states loaded and values
announced on a second thread) hung within seconds.

Still told at once, on the audio thread and without the mutex: the plugin's own
edits that a render carries.

Upstream: free-audio/clap-wrapper, affects v0.18.0.

### 0008-auv2-wait-for-the-lock-in-a-render

A render that found the process lock taken rendered a silent block, so that a long
`flush()` cannot hold it up. But `SetParameter`, the MIDI entry points and a state
load (0001) take the same lock for microseconds, and a host that does any of that
from its own threads while it renders got a hole in the audio now and then. The
render now waits, for half a block at most, or a second in an offline bounce.

Upstream: free-audio/clap-wrapper, affects v0.18.0.

### 0009-auv2-keep-the-editor-when-uninitialized

Uninitializing the AU on the main thread destroyed an open editor. A host does that
to change the audio device or the sample rate, and initializes the AU again with the
window still up: it stayed empty until it was closed and opened again (seen in Live).
The editor now stays until its view or the instance goes.

Upstream: free-audio/clap-wrapper, affects v0.18.0.

### 0010-windows-standalone-as-the-plugin-asks

What 0004 and 0005 do on the Mac, for the Windows app:

- the audio setup the plugin asks for from `init()` or with its state is what opens
  first, not the defaults, which would open a microphone for a moment;
- Audio/MIDI Settings in the window's menu opens the plugin's own settings.

Upstream: free-audio/clap-wrapper; the first part affects v0.18.0.
