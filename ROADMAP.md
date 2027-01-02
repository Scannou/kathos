# Roadmap

What is planned for Kathos, what might come, and where your advice would help.
There are no dates, and ideas can change or be dropped. What is done is in the
[changelog](CHANGELOG.md).

Want something from this list, or something that is missing? Please open an
[issue](https://github.com/Scannou/kathos/issues): what people ask for moves up.

## Windows out of beta

- Sign the plugins, the apps and the installer, so that Windows no longer warns
  about an unknown publisher
- Reports from more PCs, screens and hosts

## Android

A first version is ready, and publishing it on Google Play is next. It is one app
with all seven analyzers, alone or up to three on a page, for the microphone, a
headset or USB audio interface, and the sound of other apps. It needs Android 11 or
newer.

What may follow, none of it decided:

- Pages of your own: which analyzers are on them, and which are in the bar
- Layouts for tablets
- Holding the picture back for Bluetooth headphones, which play other apps' sound late
- One channel of a stereo input alone, as in the apps for the Mac and Windows

Once it is out, these would help most:

- Phones on which it is not smooth, or the microphone sounds wrong
- USB audio interfaces that work, and those that do not
- Players that stay silent when Kathos listens to other apps. Android lets an app
  refuse that.

## Other platforms

Neither of these is started. They would come one at a time, and the order is open.
Much is ready for them: the analysis, the pictures, the settings and the menus are
plain C++, and the analysis is already tested on Linux with every build.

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

- Waveform and Spectrogram: as much time as a number of bars takes, such as always 4,
  at any tempo. The lines at the bars and beats are there since 0.4.0; how fast the
  picture scrolls is still a fixed speed.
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
