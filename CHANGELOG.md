# Changelog

## 0.1.0 — milestone 1 (tested in Logic on both Macs 2026-12-22: works)

- 16 steps made from 15 harmonic knobs (sine 1 to 7, cosine 1 to 8), weighted as in the schematic of the module's build
  guide, read by two channels: channel 1 at the note, channel 2 at half speed (or at five other ratios).
- Drift: every harmonic with a lit lamp moves slowly; Amount, Rate, Spread, Sine or Wander.
- Reset (Off, Note, Beat, Bar, Osc) and Direction (Forward, Backward, Ping-pong, Osc) for each channel.
- Slow clock: the same steps as a pattern in Logic's tempo, moving the pitch and the filter.
- A 24 dB ladder low-pass filter per voice, with envelope and key tracking.
- Coarse, Fine, Pitch Snap, Scale (28) and Key; ADSR envelope, Velocity, Env / Drone, Voices (Mono or 2 to 8), Glide;
  Quality 2x / 4x / 8x heavy (4x on first load).
- 12 factory presets and Init, level matched.
- The panel in the gold sections look, 920 x 668 units, Zoom 75 to 200% (saved with the project), with the 16 steps, both
  waves and the mix live.
- The complete control list (66 controls) is fixed from this version: `check/golden/layout-0.1.0.txt`. A project saved
  by 0.1.0 is stored in `check/golden/state-0.1.0.xml` and restored by every later version's check.
- Engine self-test, plugin-layer check (`FourareaCheck`), auval and pluginval (both can fail the build).
- Tested in Logic on the M4 Mac mini and the Intel Mac: everything in the test list works. Details in the README's Test results.
