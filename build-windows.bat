@echo off
setlocal
title woopah vox - Windows build
cd /d "%~dp0"

echo ============================================
echo  woopah vox - building Windows x64 VST3
echo ============================================
echo.

where cmake >nul 2>nul
if errorlevel 1 (
    echo [ERROR] CMake not found on PATH.
    echo Install it from https://cmake.org/download/
    echo and tick "Add CMake to the system PATH", then run this again.
    pause
    exit /b 1
)

where git >nul 2>nul
if errorlevel 1 (
    echo [ERROR] Git not found on PATH. It is needed to download JUCE.
    echo Install it from https://git-scm.com/download/win then run this again.
    pause
    exit /b 1
)

echo Configuring (first run downloads JUCE, needs internet)...
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 (
    echo.
    echo [ERROR] Configure failed.
    echo Make sure Visual Studio 2022 is installed with the
    echo "Desktop development with C++" workload:
    echo https://visualstudio.microsoft.com/downloads/
    pause
    exit /b 1
)

echo.
echo Building Release...
cmake --build build --config Release
if errorlevel 1 (
    echo [ERROR] Build failed. Scroll up for the compiler error.
    pause
    exit /b 1
)

set "SRC=build\woopah_vox_artefacts\Release\VST3\woopah vox.vst3"
set "DEST=C:\Program Files\Common Files\VST3\woopah vox.vst3"

if not exist "%SRC%" (
    echo [ERROR] Build finished but "%SRC%" was not found.
    pause
    exit /b 1
)

echo.
echo Built: %CD%\%SRC%
echo Copying to %DEST%  (Windows will ask for admin permission)...

powershell -NoProfile -Command "Start-Process powershell -Verb RunAs -Wait -ArgumentList '-NoProfile','-Command','Copy-Item -LiteralPath ''%CD%\%SRC%'' -Destination ''C:\Program Files\Common Files\VST3\'' -Recurse -Force'"

if exist "%DEST%" (
    echo.
    echo SUCCESS. "woopah vox" is installed in the VST3 folder.
    echo In Ableton: Options - Preferences - Plug-ins, enable
    echo "Use VST3 Plug-In System Folders", then Rescan.
) else (
    echo.
    echo Copy did not happen ^(admin permission declined?^).
    echo Copy this folder yourself:
    echo   %CD%\%SRC%
    echo to:
    echo   C:\Program Files\Common Files\VST3\
    echo Then rescan plug-ins in Ableton.
)

echo.
pause
endlocal
