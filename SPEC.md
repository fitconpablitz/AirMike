# AirMike v1.0.0 — Spec

Separate HBN plugin. UI title **AirMike** (no brand prefix), UI text in
English, manufacturer HBN Audio (metadata only). Plugin code `AIRM`,
bundle `com.hbnaudio.airmike`, VST3 + Standalone, JUCE 8.0.14 / C++17,
macOS deployment target 15.0. Latency 32 samples (2x oversampled saturation,
dry path delay-aligned for Mix/Bypass).

## Concept

Mic/preamp color + simulated mic/preamp impedance interaction (Mic Load) +
home/cheap-mic rescue, for lead vocals. A plugin cannot change the load the
mic actually saw while recording; Mic Load applies the calculated response
difference between the recorded load and the target load, gain-compensated.
For phone/USB/headset sources the interaction is internal, so the effect is
a gentler virtual-load tone shift plus source correction.

## Chain

Source correction (Rescue) -> Mic Load correction -> Target tone ->
gentle pre de-ess -> Bass/Treble circuit tone (pre part) -> preamp drive
saturation -> Bass/Treble (post part) -> Air shelf -> main de-ess ->
Mix/Output.

## Parameters (all automatable, state saved)

| Parameter | Range | Default |
|---|---|---|
| Source | Cheap USB Condenser, Phone Memo, No-Name Dynamic, Gaming Headset, Laptop / Webcam, Cheap Lavalier, Stage Dynamic, Ribbon Mic, Clean Condenser | Cheap USB Condenser |
| Preamp | Brit Transformer, Yank Punch, Tube Glow, Clean Console | Brit Transformer |
| Target | Keep Mine, Broadcast, Warm Condenser, Bright Pop, Smooth Ribbon | Keep Mine |
| Drive | 0-100 % | 35 |
| Bass | -12..+12 dB | -2 |
| Treble | -12..+12 dB | -3 |
| Air | 0-100 % (0..~+12 dB shelf) | 45 |
| Air Freq | 5 / 10 / 15 / 20 / 40 kHz | 15 kHz |
| De-Ess | 0-100 % | 55 |
| De-Ess Freq | 4-10 kHz | 7.4 kHz |
| Mic Load | 300-10000 ohm (log) | 1200 |
| Recorded Load | 300-10000 ohm (log) | 2200 |
| Rescue | 0-100 % | 62 |
| Mix | 0-100 % | 100 |
| Output | -24..+12 dB | -1.5 |
| Bypass | on/off | off |

## DSP notes

- Per-source correction: HPF + peaking + shelf biquads, gains scaled by Rescue.
- Mic Load: presence-peak damping + HF/LF tilt from log2(target/recorded),
  scaled by per-source load strength (Ribbon 1.0, Stage Dynamic 0.9,
  No-Name Dynamic 0.85, Clean Condenser 0.15, phone/USB/headset 0.15-0.3),
  correction clamped to sane dB, divider level change compensated.
- Bass (~100 Hz) / Treble (~7 kHz) shelves split pre/post saturation so
  boosts saturate more without turning to mud/fizz.
- Saturation: asymmetric waveshaper with bias (even harmonics), per-preamp
  drive scale/knee/EQ emphasis, LF-into-saturation for Brit/Tube,
  2x windowed-sinc oversampling, auto gain compensation.
- Air: broad high shelf (Q 0.5) after drive; frequency clamped below
  Nyquist so the 40 kHz setting works as a broad tail at 44.1/48 kHz.
- De-esser: stereo-linked bandpass detector, envelope follower, dynamic
  band subtraction capped at ~12 dB in band, gentle pre-drive stage (35%)
  + main post-Air stage, both from the one Amount knob.
- Block-rate parameter smoothing, denormal protection, finite output at
  extremes, mono/stereo, 44.1-192 kHz.

## UI (v1.0.0 placeholder)

~900x560, title AirMike, tagline "ANY MIC. EXPENSIVE AIR.", Source/Preamp/
Target selectors, knobs Drive/Bass/Treble/Air/De-Ess (name above, value
below, double-click resets), Mic Load + Recorded Load sliders, advanced row
Rescue / De-Ess Freq / Mix / Output / Air Freq, Bypass toggle. Character
art and final UI polish are a later pass.

## Known limitations

- Emulations are inspired-by character models, not measured clones of
  specific hardware; no third-party brand names in the UI.
- Mic Load simulates the audible result of a different load; it cannot
  undo the physical loading, room, polar pattern or proximity already
  recorded.
- Name caution: phonetically close to existing AirMic microphone apps;
  check trademark/confusion before commercial release.
