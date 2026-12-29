# woopah vox

A prototype vocal VST3 plugin for Ableton, built for metalcore and trap.
A full vocal chain in three tabs — **Correction** (Tune, Gate, Sculpt,
De-Esser, EQ, Compressor, Saturation), **Harmonies** (4 voice pairs) and
**Post FX** (Delay, Reverb, Modulation, Doubler) — with **Trap / Clean**
vs **Scream** as the master character mode. Feature-inspired by modern
all-in-one vocal plugins; original code, UI and branding. Every control
is automatable in Ableton.

> **Honest note:** this is a prototype. The autotune is a home-grown
> pitch detector + granular pitch shifter — it will snap vocals to key and
> give you that tuned trap feel, but it is **not** Antares/Auto-Tune grade.
> Expect some artifacts on fast runs, breaths and harsh screams. Use your
> ears and blend with the Amount knob.

---

## Windows (Ableton) — the easy way

There is no prebuilt Windows binary in this package: JUCE does not
support the MinGW cross-compiler ("MinGW is not supported. Please use an
alternative compiler" — verified by attempting the cross-build), so a
Windows .vst3 has to be built with MSVC, either locally (Option A) or
by GitHub's Windows runners (Option B, no compiler install needed).

### Option A: build it with one double-click

You need (both free):

1. **Visual Studio 2022** (Community edition is fine) with the
   **"Desktop development with C++"** workload —
   https://visualstudio.microsoft.com/downloads/
2. **CMake** — https://cmake.org/download/ (tick "Add CMake to the system PATH")
3. **Git** — https://git-scm.com/download/win (needed to download JUCE)

Then:

1. Unzip the source somewhere, e.g. `C:\woopah-vox`
2. Double-click **`build-windows.bat`**
3. It configures, builds Release, and copies `woopah vox.vst3` to
   `C:\Program Files\Common Files\VST3\` (it will ask for admin rights for
   the copy; if you decline, it tells you where the built file is so you can
   copy it yourself)
4. In Ableton: **Options → Preferences → Plug-ins** → make sure
   **"Use VST3 Plug-In System Folders"** is ON, then **Rescan**.
   `woopah vox` shows up under Plug-ins → VST3.

Manual equivalent, from a terminal in the project folder:

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

The plugin lands in
`build\woopah_vox_artefacts\Release\VST3\woopah vox.vst3` — copy that whole
`.vst3` folder to `C:\Program Files\Common Files\VST3\`.

### Option B: let GitHub build it for you (no compiler install)

This repo includes `.github/workflows/build-windows.yml`. If you push this
project to a GitHub repository, every push (or a manual "Run workflow" from
the Actions tab) builds the Windows x64 VST3 on a `windows-latest` runner
and uploads it as the **`woopah-vox-windows-vst3`** artifact. Download the
artifact zip from the Actions run, unzip, and copy `woopah vox.vst3` to
`C:\Program Files\Common Files\VST3\`.

---

## macOS

You need Xcode and CMake (`brew install cmake`).

```sh
cmake -S . -B build -G Xcode
cmake --build build --config Release
```

Copy `build/woopah_vox_artefacts/Release/VST3/woopah vox.vst3` to
`~/Library/Audio/Plug-Ins/VST3/`, then rescan plug-ins in Ableton.
(Note: the build is unsigned, so macOS may quarantine it —
`xattr -dr com.apple.quarantine "~/Library/Audio/Plug-Ins/VST3/woopah vox.vst3"`.)

## Linux

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Copy the `.vst3` from `build/woopah_vox_artefacts/Release/VST3/` to
`~/.vst3/`. A Standalone app is built too, in
`build/woopah_vox_artefacts/Release/Standalone/`.

> The binary produced on the machine where this prototype was first built
> is **Linux-only** and won't load in Ableton on Windows. Windows/macOS
> users build from source using the steps above (or Option B).

---

## Controls

The window is 1280x720 (16:9) and resizable, keeping the 16:9 ratio.
Neon light blue (`#38e1ff`) accent in Trap / Clean mode, red-orange
(`#ff4a2d`) in Scream mode. Every control below is an automatable
parameter in Ableton.

**Global:** Input gain + meter, Input Mode (Mono/Stereo),
Monitoring (Tracking/Mixing — Tracking bypasses harmonies/modulation/
doubler and pulls delay/reverb back for low-latency monitoring),
Mode (**Trap / Clean** vs **Scream** — a master character layer that
re-voices the whole chain without moving your knobs), Root + Scale
(Chromatic/Major/Minor, A4 = 440 Hz), Presets (Trap Lead / Scream Wall /
Default), Limiter threshold, Output gain + meter.

### Correction tab (7 modules in series, each with on/off)

1. **Tune** — Attack/Amount, Retune Speed, Tolerance (deadband),
   Humanize (slow pitch drift), Pitch Shift (±12 st), Formant Shift
   (approximate spectral tilt), Retune on/off, live correction readout
   in cents on the spectrum display.
2. **Gate** — Opening threshold, Closing threshold (hysteresis),
   Hold Time.
3. **Sculpt** — Target curve (Balanced/Bright/Warm/Scooped/Aggressive
   preset EQ curves), EQ Amount, Tilt, Dyn (loud passages pull the top
   band back — a simple dynamic-EQ approximation), Output.
4. **De-Esser** — Amount, Intensity (Soft/Medium/Hard), Low/High Cut
   detection band; band-triggered high-frequency gain reduction.
5. **EQ** — Low shelf, 4 peaking bands, High shelf (select a band, then
   Frequency/Gain/Q), High Cut, Gain Scale, Presence, Output. The
   spectrum display draws the resulting curve.
6. **Compressor** — Type (Tube = soft knee + colour, Stress = fast and
   aggressive, Multi = real 3-band split compression), Compression,
   Ratio, Time (attack/release scaling), Output.
7. **Saturation** — Type (Tape = soft/asymmetric/dark, Tube = harder
   drive, Digital = bitcrush + sample-rate reduction), Gain, Low Cut
   (lows stay clean), Mix, Output.

### Harmonies tab

4 voice pairs, each with Interval (±12 st), Level, Width, Formant
(approximate tilt), on/off — plus Global Level/Width, Randomize Pitch,
Randomize Time, Low/High Cut on the harmony bus. Voices are off by
default; the Scream Wall preset enables Voice 1 an octave down.

### Post FX tab

- **Delay** — Type (Analog = dark, Circular = ping-pong, Tape = wow +
  drive, Digital = clean), Time, Feedback, Mod, Drive, Width,
  Low/High Cut, Mix, Duck (echoes duck under your voice).
- **Reverb** — Type (Hall/Plate/Ambience), Pre-Delay, Decay, Size,
  Low/High Cut, Mix, Duck.
- **Modulation** — Type (Chorus/Flanger/Phaser), Rate, Depth, Width, Mix.
- **Doubler** — Spread, Level.

All knobs are 0-100 %. Input/Output/Presence/Tilt/Formant are centred:
50 % = neutral (Input/Output span ±24 dB, Presence ±12 dB).

### Tips

- **Trap/clean vocal:** Trap Lead preset, set Root/Scale to the song,
  Tune Amount 85-100 + Retune Speed 70-100 for the robotic sound.
- **Scream:** Scream Wall preset as a starting point; the mode layer
  already adds drive/compression/presence and backs the autotune off.
- Automate **Mode** in Ableton to flip between clean verse and scream
  chorus on one track.

### Honest approximations

Formant shifting is a spectral-tilt approximation, not true formant
preservation. Sculpt targets are preset EQ curves, not analysed
spectral matching. The autotune is a home-grown YIN-style detector +
granular shifter — not Antares-grade. Monitoring latency is
fixed by the pitch shifter grain (~45 ms) in both monitoring modes.

## Tech

JUCE 8 + CMake (JUCE is fetched automatically at configure time, so the
first configure needs internet). Formats: VST3 + Standalone. C++17.
Pitch detection is YIN-style autocorrelation; pitch shifting is a
crossfading granular delay line. No allocations in the audio callback.
