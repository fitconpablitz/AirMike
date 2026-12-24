# AirMike v1.0.2

Mic/preamp color plugin (VST3 + Standalone, JUCE 8.0.14) with Mic Load
impedance-interaction simulation and home/cheap-mic rescue sets, built for
lead vocals. UI is a clean functional placeholder in v1.0.0; character art
comes later.

Chain: Source correction (Rescue) -> Mic Load correction -> Target tone ->
gentle pre de-ess -> Bass/Treble circuit tone -> preamp drive saturation
(2x oversampled) -> Air shelf -> main de-ess -> Mix/Output.

## Build on Mac

Requirements: Command Line Tools, CMake, Git. JUCE is fetched automatically
(no separate JUCE install, no full Xcode needed).

```bash
unzip airmike-v1.0.0.zip
cd airmike
rm -rf build
cmake -S . -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j
```

## Install the VST3

```bash
cp -R "build/AirMike_artefacts/Release/VST3/AirMike.vst3" ~/Library/Audio/Plug-Ins/VST3/
```

Then rescan plugins in Ableton Live (Settings -> Plug-ins -> Rescan).
AirMike appears as **AirMike** by HBN Audio. Reported latency: 32 samples
(oversampling), compensated by the host.

If macOS quarantines the plugin, clear it once:

```bash
xattr -cr ~/Library/Audio/Plug-Ins/VST3/AirMike.vst3
codesign --force --deep --sign - ~/Library/Audio/Plug-Ins/VST3/AirMike.vst3
```

## Tests

```bash
./build/AirMikeTests_artefacts/Release/AirMikeTests
```

Offline harness against the real processor: finite output at extremes
(44.1-192 kHz), state round-trip, Air/Bass/Treble direction, de-esser
selectivity, Mic Load strength per source, drive harmonics with level
compensation, Mix=0/Bypass dry alignment.

## Quick start

1. Pick your **Source** (what you actually recorded with).
2. Set **Recorded Load** to your interface's mic input impedance if you know
   it (many are 1.5-3 kohm); leave 2.2 kohm if not.
3. Turn **Mic Load** to taste: lower = more damping/smoother presence,
   higher = brighter/more open. It matters most on dynamic and ribbon mics.
4. **Rescue** scales the source correction. **Drive/Bass/Treble** are the
   preamp circuit tone; **Air** adds top-end sheen; **De-Ess** keeps the
   sibilance in check while you add it.
5. With autotune: one instance before it with Rescue + Mic Load (Drive low)
   helps tracking; a second after it for drive and air.
