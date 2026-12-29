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
Name: "vst3"; Description: "VST3 plugins"; Types: full
Name: "clap"; Description: "CLAP plugins"; Types: full
Name: "apps"; Description: "Standalone apps"; Types: full

[Files]
Source: "{#Source}\*.vst3"; DestDir: "{commoncf64}\VST3"; Components: vst3; Flags: ignoreversion
Source: "{#Source}\*.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap; Flags: ignoreversion
Source: "{#Source}\apps\*.exe"; DestDir: "{app}"; Components: apps; Flags: ignoreversion
Source: "{#Source}\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Source}\THIRD_PARTY_NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\Kathos Analyzer"; Filename: "{app}\Kathos Analyzer.exe"; Components: apps
Name: "{group}\Kathos Vectorscope"; Filename: "{app}\Kathos Vectorscope.exe"; Components: apps
Name: "{group}\Kathos Spectrogram"; Filename: "{app}\Kathos Spectrogram.exe"; Components: apps
Name: "{group}\Kathos Meter"; Filename: "{app}\Kathos Meter.exe"; Components: apps
Name: "{group}\Kathos Tuner"; Filename: "{app}\Kathos Tuner.exe"; Components: apps
Name: "{group}\Kathos Compass"; Filename: "{app}\Kathos Compass.exe"; Components: apps
Name: "{group}\Kathos Waveform"; Filename: "{app}\Kathos Waveform.exe"; Components: apps
Name: "{group}\Kathos Suite"; Filename: "{app}\Kathos Suite.exe"; Components: apps
