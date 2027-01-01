# Roadmap

What is planned for Kathos, what might come, and where your advice would help.
There are no dates, and ideas can change or be dropped. What is done is in the
[changelog](CHANGELOG.md).

Want something from this list, or something that is missing? Please open an
[issue](https://github.com/Scannou/kathos/issues): what people ask for moves up.

## Next: 0.3.7

Done, in the next release:

- Bar and beat lines of the host's song in the Waveform and the Spectrogram
- The bass line of a whole mix in the Tuner's history, slides and kicks included
- Meter: the loudness of the last 60 seconds beside the integrated loudness, with the
  value under the mouse, and a choice of what shows
- Waveform: drawn as layers in one color, with adjustable brightness
- Kathos Suite: dividers that snap into line, and whole lines that move at once
- The apps can listen to a single input channel, such as a microphone

Being looked into:

- Windows: on a PC with an NVIDIA card and G-SYNC, the screen goes black for a few
  seconds when a Kathos app opens. If you see it too, please
  [say so](https://github.com/Scannou/kathos/issues), with your card and screen.

## Windows out of beta

- Sign the plugins, the apps and the installer, so that Windows no longer warns
  about an unknown publisher
- Reports from more PCs, screens and hosts

## Other platforms

None of these is started. They would come one at a time, each released before the
next one begins, and the order is open. Much is ready for them: the analysis, the
pictures, the settings and the menus are plain C++, and the analysis is already
tested on Linux with every build.

### Android

Most of this one I can decide myself. Advice from people who have made audio apps
for Android is welcome all the same:

- Low and steady latency over many different phones, and USB audio interfaces
- Showing what other apps play: Android allows it only with the user's consent, and
  apps can opt out. How well does that work in practice?
- Which analyzers make sense on a phone, and which only on a tablet?

### iOS and iPadOS

I have never made an app for iOS. I would either build it with a lot of help from AI
tools, or with people who know the platform, which I would prefer. iOS does not let
an app listen to other apps, so Kathos there would be an app for the microphone or an
audio interface, and an Audio Unit (AUv3) inside other music apps.

- Which hosts would you use it in, on an iPhone or an iPad?
- What goes wrong with AUv3 plugins that draw all the time?
- Would you test early builds?

### Linux

New to me as a platform for audio plugins too, so here as well I would rely on AI
tools or, better, on your experience. The plan: CLAP and VST3 plugins, and apps that
show what the computer plays, through PipeWire. What is missing is the drawing and the
windows.

- Which distribution and which host do you use, on X11 or Wayland?
- How would you like to install it: a plain archive, a package, or something else?

## Ideas

Roughly the most useful first. None is decided.

**Time**

- Waveform and Spectrogram: show a number of bars, such as always 4, at any tempo
- Zoom and scroll in a frozen picture
- Lay the same bars of a loop over each other, to compare kicks or takes

**Analyzers**

- Meter: level bars for mid and side
- Tuner: the tuning of a whole song, for samples and remixes
- Analyzer: a reference curve to compare with, from a track of your own
- Analyzer: mark frequencies that ring on
- Spectrogram: a 3D view, the spectra one behind the other
- Tuner: note names for transposing instruments

**Everywhere**

- The same font and text sizes for the labels of every analyzer, perhaps with a style
  to choose
- Color themes of your own, saved and shared like presets
- Kathos Suite: one cursor in every panel, at the same time and frequency

**Only if enough people ask**

- AAX, for Pro Tools. It needs a signing step of its own with every release.

Not planned: anything that changes the sound. Kathos only listens, and the audio
passes through untouched.

## How to help

- Tell me about a host, a system or an audio interface where something is wrong.
- Answer one of the questions above, in an
  [issue](https://github.com/Scannou/kathos/issues). A few lines are enough.
- Before you write code for something larger, please open an issue first, so that we
  agree on the way.
