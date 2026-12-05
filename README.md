# Prism EQ — Dead Gold Plugins

One plugin covering vocals, the mix bus and mastering:

**24-band EQ → Resonance suppressor → Compressor**, plus a real-time Auto EQ and a Smart Assist.

## What's inside

- **EQ**
  - 24 bands and 11 shapes: bell, shelves, cuts at 6–96 dB/oct plus brickwall, notch, band-pass, tilt, flat tilt, all-pass and resonance.
  - Per-band Stereo / L / R / Mid / Side.
  - Dynamic EQ with auto-threshold and an external sidechain.
  - Two phase modes: Zero Latency and Linear Phase.
- **Resonance (Hush)**
  - Dynamic resonance suppression: soft/hard modes and transient-aware.
  - Standard, Linear Phase and Zero-Latency modes.
  - Tilts, delta and mix controls.
- **Auto EQ**
  - Continuously steers the tone toward a target: Balanced, Warm, Bright, Vocal, Drums, Bass, Guitar or Keys.
  - Match Sidechain mode steers toward a reference track instead.
- **Compressor**
  - Stereo-linked with a peak/RMS blend.
  - Auto mode sets threshold, release and make-up for you.
- **Smart Assist** (the **Assist** button)
  - Pick a source: vocal, rap vocal, guitars, bass, 808, drums, keys, horns, strings, **Mix Bus** or **Master**.
  - Play a few seconds of audio, then choose **Analyze & suggest EQ**, or **Fix a problem** (muddy, boomy, boxy, nasal, harsh, sibilant, fizzy, dull, thin, buried).
  - It measures the actual spectrum before it suggests anything. It places cuts where the buildup really is and sizes their width to match, and uses dynamic bands for problems that come and go.
  - On the Mix Bus and Master its moves are smaller and broader ("less is more"). Every move is explained on screen and can be undone in one step.
- **Guide**: labelled frequency zones for each instrument and for the whole mix (sub, punch, mud, clarity, presence, air).
- **One-Stop presets**
  - **Vocal Chain**, **Mix Bus** and **Mastering**: EQ, Resonance and Compressor configured together.
  - Plus about 40 instrument and genre presets.

## Ableton Live: automatic setup

When Prism EQ is placed on a track, it reads the track name if Live passes it to the plugin. A fresh, untouched instance then sets itself up:

| Track name contains | Loads |
|---|---|
| Master, Main, 2-Bus | One-Stop \| Mastering (linear phase, gentle EQ, Resonance and Compressor) |
| Vocal, Vox, Voice, Rap, Adlib | One-Stop \| Vocal Chain |
| Bus, Group, Mix, Sum | One-Stop \| Mix Bus |

It never changes an instance you have edited, or one saved in a project.

A plugin can't insert itself into Ableton, so drop it on the Master track once. To get it on every new project automatically:

1. Put Prism EQ on the Master track of an empty set.
2. Go to **Settings → File & Folder → Save Current Set as Default**.

If Live doesn't pass the track name, load the One-Stop preset from the preset menu instead.

## Install on macOS (Apple Silicon M1/M2/M3, macOS 10.13 or later, including 14.4)

**Option A: on your Mac.** Install the Xcode command-line tools (`xcode-select --install`) and CMake (`brew install cmake`). Then double-click **`Install Prism EQ.command`**.

It builds a Universal (arm64 + x86_64) AU, VST3 and Standalone, runs the tests, and opens `dist/Prism EQ <version> (macOS).pkg`. Click through the installer.

**Option B: GitHub.** Push the repo to GitHub. The workflow in `.github/workflows/build.yml` builds the `.pkg` on macOS 14, runs `auval` and `pluginval`, and uploads the installer as a download.

- An unsigned pkg needs **System Settings → Privacy & Security → Open Anyway**.
- A Developer ID certificate removes that step: set `DEV_ID_APP`, `DEV_ID_INSTALLER` and `NOTARY_PROFILE` for `scripts/build-mac.sh`.

**In Ableton:**

1. Go to **Settings → Plug-Ins**, turn on *Use Audio Units v2/v3* and/or *Use VST3 System Folder*, then click **Rescan**.
2. Prism EQ appears under **Dead Gold Plugins**.

## Build (any platform)

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

JUCE 8 is fetched automatically, or set `-DPRISM_JUCE_PATH=...` to use a local copy. AAX needs the Avid SDK (`-DPRISM_AAX_SDK_PATH`) and PACE signing.

## Licensing

JUCE is AGPLv3 or commercial. Selling Prism EQ closed-source requires a JUCE commercial or Starter licence.

## Roadmap (not yet built)

- Natural phase.
- EQ Match from a reference file, and sketch-to-EQ.
- Instance list and collision detection.
- Surround/Atmos and CLAP.
- Character/saturation modes.
- MIDI learn.
- OpenGL rendering.
