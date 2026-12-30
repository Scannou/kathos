; The installer for Windows, made with Inno Setup 6:
;
;   iscc /DVersion=0.3.4 /DSource=<folder with the files> /DOutput=<folder> scripts\windows-installer.iss
;
; /DStamp=_2026-12-29_20-33 goes after the version in the file name, for a build
; that is not a release.
; <Source> holds the plugins, the apps in "apps", LICENSE.txt and
; THIRD_PARTY_NOTICES.txt. Not signed yet: Windows warns before it runs.

#ifndef Version
  #error Version is not given
#endif
#ifndef Stamp
  #define Stamp ""
#endif

[Setup]
; Never to change: Windows finds the installed version by it.
AppId={{6B0E7C1E-4E0B-4B5F-9D51-5C0C3E6B7A41}
AppName=Kathos
AppVersion={#Version}
AppPublisher=Scannou
AppPublisherURL=https://github.com/Scannou/kathos
AppSupportURL=https://github.com/Scannou/kathos/issues
DefaultDirName={autopf}\Kathos
DefaultGroupName=Kathos
DisableProgramGroupPage=yes
LicenseFile={#Source}\LICENSE.txt
OutputDir={#Output}
OutputBaseFilename=Kathos-Plugins-{#Version}-Windows{#Stamp}
; VST3 and CLAP plugins have their folders in Program Files.
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\Kathos Suite.exe
CloseApplications=no

[Types]
Name: "full"; Description: "Everything"
Name: "custom"; Description: "Choose"; Flags: iscustom

[Components]
; Format parents and per-plugin children. Checking a format checks its plugins.
Name: "vst3"; Description: "VST3 plugins"; Types: full
Name: "vst3/analyzer"; Description: "Kathos Analyzer"; Types: full
Name: "vst3/vectorscope"; Description: "Kathos Vectorscope"; Types: full
Name: "vst3/spectrogram"; Description: "Kathos Spectrogram"; Types: full
Name: "vst3/meter"; Description: "Kathos Meter"; Types: full
Name: "vst3/tuner"; Description: "Kathos Tuner"; Types: full
Name: "vst3/compass"; Description: "Kathos Compass"; Types: full
Name: "vst3/waveform"; Description: "Kathos Waveform"; Types: full
Name: "vst3/suite"; Description: "Kathos Suite"; Types: full
Name: "clap"; Description: "CLAP plugins"; Types: full
Name: "clap/analyzer"; Description: "Kathos Analyzer"; Types: full
Name: "clap/vectorscope"; Description: "Kathos Vectorscope"; Types: full
Name: "clap/spectrogram"; Description: "Kathos Spectrogram"; Types: full
Name: "clap/meter"; Description: "Kathos Meter"; Types: full
Name: "clap/tuner"; Description: "Kathos Tuner"; Types: full
Name: "clap/compass"; Description: "Kathos Compass"; Types: full
Name: "clap/waveform"; Description: "Kathos Waveform"; Types: full
Name: "clap/suite"; Description: "Kathos Suite"; Types: full
Name: "apps"; Description: "Standalone apps"; Types: full
Name: "apps/analyzer"; Description: "Kathos Analyzer"; Types: full
Name: "apps/vectorscope"; Description: "Kathos Vectorscope"; Types: full
Name: "apps/spectrogram"; Description: "Kathos Spectrogram"; Types: full
Name: "apps/meter"; Description: "Kathos Meter"; Types: full
Name: "apps/tuner"; Description: "Kathos Tuner"; Types: full
Name: "apps/compass"; Description: "Kathos Compass"; Types: full
Name: "apps/waveform"; Description: "Kathos Waveform"; Types: full
Name: "apps/suite"; Description: "Kathos Suite"; Types: full

; No [InstallDelete] entries: on update, deselected plugins already on the PC stay installed.
[Files]
Source: "{#Source}\Kathos Analyzer.vst3"; DestDir: "{commoncf64}\VST3"; Components: vst3/analyzer; Flags: ignoreversion
Source: "{#Source}\Kathos Vectorscope.vst3"; DestDir: "{commoncf64}\VST3"; Components: vst3/vectorscope; Flags: ignoreversion
Source: "{#Source}\Kathos Spectrogram.vst3"; DestDir: "{commoncf64}\VST3"; Components: vst3/spectrogram; Flags: ignoreversion
Source: "{#Source}\Kathos Meter.vst3"; DestDir: "{commoncf64}\VST3"; Components: vst3/meter; Flags: ignoreversion
Source: "{#Source}\Kathos Tuner.vst3"; DestDir: "{commoncf64}\VST3"; Components: vst3/tuner; Flags: ignoreversion
Source: "{#Source}\Kathos Compass.vst3"; DestDir: "{commoncf64}\VST3"; Components: vst3/compass; Flags: ignoreversion
Source: "{#Source}\Kathos Waveform.vst3"; DestDir: "{commoncf64}\VST3"; Components: vst3/waveform; Flags: ignoreversion
Source: "{#Source}\Kathos Suite.vst3"; DestDir: "{commoncf64}\VST3"; Components: vst3/suite; Flags: ignoreversion
Source: "{#Source}\Kathos Analyzer.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap/analyzer; Flags: ignoreversion
Source: "{#Source}\Kathos Vectorscope.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap/vectorscope; Flags: ignoreversion
Source: "{#Source}\Kathos Spectrogram.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap/spectrogram; Flags: ignoreversion
Source: "{#Source}\Kathos Meter.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap/meter; Flags: ignoreversion
Source: "{#Source}\Kathos Tuner.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap/tuner; Flags: ignoreversion
Source: "{#Source}\Kathos Compass.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap/compass; Flags: ignoreversion
Source: "{#Source}\Kathos Waveform.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap/waveform; Flags: ignoreversion
Source: "{#Source}\Kathos Suite.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap/suite; Flags: ignoreversion
Source: "{#Source}\apps\Kathos Analyzer.exe"; DestDir: "{app}"; Components: apps/analyzer; Flags: ignoreversion
Source: "{#Source}\apps\Kathos Vectorscope.exe"; DestDir: "{app}"; Components: apps/vectorscope; Flags: ignoreversion
Source: "{#Source}\apps\Kathos Spectrogram.exe"; DestDir: "{app}"; Components: apps/spectrogram; Flags: ignoreversion
Source: "{#Source}\apps\Kathos Meter.exe"; DestDir: "{app}"; Components: apps/meter; Flags: ignoreversion
Source: "{#Source}\apps\Kathos Tuner.exe"; DestDir: "{app}"; Components: apps/tuner; Flags: ignoreversion
Source: "{#Source}\apps\Kathos Compass.exe"; DestDir: "{app}"; Components: apps/compass; Flags: ignoreversion
Source: "{#Source}\apps\Kathos Waveform.exe"; DestDir: "{app}"; Components: apps/waveform; Flags: ignoreversion
Source: "{#Source}\apps\Kathos Suite.exe"; DestDir: "{app}"; Components: apps/suite; Flags: ignoreversion
Source: "{#Source}\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Source}\THIRD_PARTY_NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\Kathos Analyzer"; Filename: "{app}\Kathos Analyzer.exe"; Components: apps/analyzer
Name: "{group}\Kathos Vectorscope"; Filename: "{app}\Kathos Vectorscope.exe"; Components: apps/vectorscope
Name: "{group}\Kathos Spectrogram"; Filename: "{app}\Kathos Spectrogram.exe"; Components: apps/spectrogram
Name: "{group}\Kathos Meter"; Filename: "{app}\Kathos Meter.exe"; Components: apps/meter
Name: "{group}\Kathos Tuner"; Filename: "{app}\Kathos Tuner.exe"; Components: apps/tuner
Name: "{group}\Kathos Compass"; Filename: "{app}\Kathos Compass.exe"; Components: apps/compass
Name: "{group}\Kathos Waveform"; Filename: "{app}\Kathos Waveform.exe"; Components: apps/waveform
Name: "{group}\Kathos Suite"; Filename: "{app}\Kathos Suite.exe"; Components: apps/suite
