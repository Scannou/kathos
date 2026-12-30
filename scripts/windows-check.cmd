@echo off
rem Uses the editors of Kathos Vectorscope and Kathos Suite on this PC for a few
rem minutes and writes what it saw to report.txt: the frames each window shows,
rem and where a plugin hung or crashed. The user's presets are left alone.
rem CI packs it with all it needs as Kathos-Windows-check.
cd /d "%~dp0"
set _NT_SYMBOL_PATH=%~dp0
echo Leave the mouse and the keyboard alone until this says it is done: a few minutes.
echo Kathos check > report.txt
echo Kathos Suite's presets...
echo == presets>> report.txt
kathos-snapshot.exe presets "Kathos Suite.clap" >> report.txt 2>&1
for %%n in (Vectorscope Suite) do (
    echo Kathos %%n...
    echo == %%n>> report.txt
    kathos-snapshot.exe "Kathos %%n.clap" "pictures\%%n" >> report.txt 2>&1
    echo ended>> report.txt
)
echo Done: report.txt
pause
