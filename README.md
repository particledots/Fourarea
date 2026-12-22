# Fourarea

An original AU instrument (also built as VST3) for Logic Pro: two stepped waves made from 15 harmonic controls, a slow
drift for every harmonic, a slow clock that turns the same steps into a pattern, and a low-pass filter. Made for drones
and shifting soundscapes. Inspired by the Nonlinearcircuits FOURIER. It is not a copy, contains no Nonlinearcircuits
artwork, and is not affiliated with Nonlinearcircuits. The module's published build guide was used to understand how it
behaves.

Status: **finished (version 0.1.0).** Tested in Logic on both Macs: works.

## How it makes its sound

A counter steps through **16 steps**, 16 times as fast as the note you hear. How high each step is, is the sum of the 15
harmonic knobs: seven sines and eight cosines. So the waves are stairs, not smooth curves, and that is the character of
the thing. **Channel 1** plays the note; **channel 2** reads the same steps at half speed, an octave below. Both go into
the filter.

## The panel

The panel is in the "gold sections" look of Anamnesis 0.3.1: black, gold hairline frames grouping the controls, gold
lines showing how the signal moves, cream knob caps inside gold range arcs, and blue lamps as the only colour (they
mean "on" or "chosen"). Laid out as the approved draft (2026-12-22).

- **Preset / Quality**. The factory presets (below) and the Quality menu.
- **Harmonics**: the harmonic's number above, the sine row and the cosine row. The lamp under a knob lets it drift.
- **Drift**: Amount, Rate, Spread, and Sine or Wander.
- **The 16 steps**, live, as they are now. With the slow clock, two rows of lamps show the step each channel's pattern is on.
- **Pitch**: Coarse, Fine, Pitch Snap, Scale and Key.
- **Clock · Pattern**: Note or Slow, the length of a step, and how far the pattern moves the pitch and the filter.
- **Channel 1, Channel 2**: a live picture of each wave, Level, Clock (channel 2), Reset, Direction and Ratio.
- **Voices** (and Glide), **Envelope** (with Velocity and Env / Drone), **Filter** and **Output** (a scope of the mix,
  level lamps, Volume).

The panel is 920 x 668 units and opens at 100%. The **Zoom** menu (top right) offers 75% to 200% and is saved with the
project. The fixed artwork is drawn once into a stored picture; 30 times a second only the steps, the scopes, the lamps
and anything that has changed are redrawn, and nothing is drawn while the window is closed.

A control that does nothing at the moment is dimmed but still works (so it can be set up in advance). Flow lines are
drawn only while they are true: the dashed ones belong to the slow clock, the line from channel 1 to channel 2 goes
when channel 2 has its own clock, and the envelope's lines go in Drone.

## What it does

**Harmonics** (-100 to +100%). Turned left, a harmonic is upside down. There is no eighth sine: it is zero at all 16
steps. With many knobs far up the steps flatten, as the module's do at its supply voltage.

**Drift.** Every lit knob is moved slowly around its position. **Amount** (100% = the knob's whole travel each way),
**Rate** (0.005 to 5 Hz), **Spread** (0%: all move together; 100%: each at its own speed, up to an octave faster or
slower), **Sine** or **Wander** (gliding from one random value to the next).

**Reset** puts a channel back to its first step: **Off**, on every **Note**, on every **Beat** or **Bar**, or by an
**Osc**illator at **Ratio** times the channel's pitch (like hard sync). As on the module, a reset does not touch the
clock, and resetting channel 1 also disturbs channel 2 while that is clocked by channel 1.

**Direction**: **Forward**, **Backward** (on a steady tone this sounds the same; it is heard with resets and with the
slow clock), **Ping-pong** (there and back: an octave lower) or **Osc** (turned round by an oscillator at Ratio).

**Clock 2**: **1/2 of 1** is the module's own connection. The others give channel 2 its own clock: the same pitch as
channel 1, 3/4 (a fourth below), 2/3 (a fifth below), 1/3 or 1/4.

**Slow clock.** The tone goes on, and the same 16 steps are also read slowly, in Logic's tempo. **Channel 1's** slow
reading moves the pitch (**To pitch**, up to ±24 semitones for a 5 V step); **channel 2's**, at its own clock ratio
(normally half speed), moves the filter (**To filter**, up to ±4 octaves). Reset and Direction then act on this pattern
instead of the tone. Pattern pitches always land on whole semitones; Pitch Snap "Steps", Scale and Key narrow them
further. While Logic plays, the pattern follows its place in the song, so the same bar always plays the same steps;
while it is stopped the pattern runs on at the tempo.

**Filter**: a 24 dB per octave ladder for every voice. **Cutoff** 30 Hz to 30 kHz (at the top it is as good as open),
**Res** (it sings by itself from 90%), **Env** (±6 octaves), **Keys** (at 100% it follows the notes).

**Playing.** **Voices** (Mono or 2 to 8; 4 on first load), **Glide** (also for the pattern), an ADSR **envelope**,
**Velocity**, **Env / Drone** (Drone: always sounding at the last note, one voice), pitch bend ±2, **Volume**.
**Pitch Snap** (Off / Semitones / Steps), **Scale** (Off + 28) and **Key** act on Coarse and on the pattern; all Off on
first load.

## Presets

| Preset | What it is |
|---|---|
| Init | Every control at its default |
| Slow Steps | The slow clock: hold a note, the steps play as a pattern that starts again on every bar (in 4/4 a bar is exactly the 16 steps, so its Ping-pong only turns round in longer bars or with Reset Off) |
| Breathing Drone | **Drone**: sounds at once and keeps sounding; every harmonic wanders |
| Hollow Organ | Only the odd harmonics, still |
| Glass Shift | High harmonics, wandering; slow to start |
| Torn Edge | Channel 1 reset two and a half times per cycle; Mono with glide |
| There and Back | Both channels ping-pong, an octave lower; Mono bass |
| Square Eight | The harmonics whose steps are plain squares |
| Struck Steps | Short notes; the filter falls with each one |
| Slow Weather | **Drone**: channel 2 a fifth below, very slow, wide movement |
| Filter Walker | The slow clock moves only the filter |
| Two Clocks | Channel 2 a fourth below; a pad |
| Flutter Choir | Both channels turned round by their oscillators |

A preset sets every control that makes the sound. It **never changes Pitch Snap, Scale, Key or Quality**. They are
level matched: one note (C4, velocity 100) is within 1.5 dB of Init. The chosen preset is saved with the project.

## How the module maps to the plugin

| FOURIER | Fourarea |
|---|---|
| Clock 1 input (16 times the pitch, from a VCO) | the notes played |
| 7 sine and 8 cosine knobs | the same |
| CV into the 15 harmonic inputs | the drift lamps and Drift |
| Clock 2 input (normally half of clock 1) | Channel 2's Clock menu |
| Reset 1, Reset 2 inputs | the two Reset menus |
| Direction 1, Direction 2 inputs | the two Direction menus |
| Out 1, Out 2, the mix and its knob | the two Levels |
| A slow clock | Clock: Slow |
| The low-pass filter it is normally patched into | Filter |
| The 16 LEDs | The 16 steps |

**Confirmed** from the schematic in the build guide: how the 15 knobs are weighted into the 16 steps (three resistor
values, 27k, 15k and 10k, stand for the sine values 0.38, 0.71 and 0.92 to 1; all 240 weights are tested against a copy
of the schematic), the knobs' ±12 V, the supply limit, channel 2's clock from channel 1's counter, resets that leave the
clock alone, and the mix.

**This version's choices, not the module's**: Drift; what the slow clock moves and that pattern pitches are whole
semitones; the entries of the Reset and Direction menus; channel 1's Level; the clock ratios besides 1/2; how round the
steps' limit is; the filter, envelope and voices.

The idea comes from an article in Elektor, January 1983 ("Fourier synthesis", from an idea of E. Muller). Only its
opening paragraph was read; everything above comes from the build guide.

## CPU and the Quality menu

**Quality** (2x / **4x** on first load / 8x heavy): everything runs at that multiple of the project's sample rate, with
band-limited steps, and is brought back down with one steep filter for all voices together. Changing it while playing
fades out and in.

The engine test measures the heaviest set-up on the GitHub machine (48 kHz, % of one core) and **fails the build** if
4 voices at 4x go over 14%, 8 voices at 4x over 25%, or 8 voices at 8x over 48%. A voice whose release has finished
costs nothing. The measured numbers are written on each Actions run (ENGINE-CPU).

## How it is built and checked

Every push runs the **Build Fourarea** workflow (GitHub Actions). Nothing is compiled on a Mac at home.

1. **Engine self-test** (Linux): all 240 step weights against the schematic, and the steps really played; tuning of both
   channels (44.1 to 192 kHz, every Quality); every Reset and Direction; aliasing per Quality; drift; the slow clock at
   four tempos, playing, stopped and after jumps in the song, its pitches and its filter; the filter's tuning and slope;
   every knob and switch thrown from end to end without clicks; voices, Mono, Drone, Glide, velocity; the first-load
   sound; heavy random automation; CPU limits; the presets (levels, peaks, never touching Pitch Snap, Scale, Key or
   Quality).
2. **Plugin-layer check** (`FourareaCheck`, Linux, no host): the control list against `check/golden/layout-0.1.0.txt`;
   saved projects; the presets and the Preset menu; Quality; MIDI timing and bend; the pattern against Logic's bar; the
   panel at every zoom (the title between its ornaments, measured in the drawn pixels), every text fits and touches
   nothing, no controls overlap, the dimming, the lamps, the flow lines and menus, the scopes show the real steps and
   hold still; the stored artwork is used and the live update costs much less than drawing the whole panel; heavy
   automation. The run uploads **panel-pictures**.
3. **macOS build**: AU and VST3, universal (Apple Silicon and Intel), ad-hoc signed, Apple's **auval** and
   **pluginval** (strictness 5, AU and VST3). Either one failing makes the build red. Then the package with the shared
   installer (checked byte-identical) and INSTALL.txt.

## Reused code (all from particledots repos)

- From **TZULATOR**: the repo layout, the workflow, the check program, the panel's drawing method and controls, voices,
  glide, envelope, smoothing, Quality switching, preset system and installer; and, through it, COMPLICATOR's Pitch
  Snap / Scale / Key, edge smoothing (`Blep.h`) and down-filter (`Decimator`).
- From **Hashigo LPF**: the ladder filter and its Resonance curve.
- From **Anamnesis 0.3.1** (through TZULATOR): `Style.h` (colours, fonts, lamp), unchanged except names, panel size
  and title.
- **New**: the 16 steps from the harmonics, the two channels' counters, Drift, the slow pattern, the presets and the
  panel layout.

## Folders

| Folder | What it is |
|---|---|
| `engine/` | The audio engine and the presets. Plain C++, no plugin code. Reusable for later plugins. |
| `plugin/` | The plugin wrapper: what Logic sees, the list of controls (`Parameters`), and the panel. |
| `check/` | `FourareaCheck`: tests the plugin layer without a host, and its stored references (`golden/`). |
| `tools/install/` | The same installer as the other particledots plugins (unchanged). |
| `.github/workflows/` | The automatic build. |

## Getting the plugin

1. Open the **Actions** tab of this repo and click the latest **Build Fourarea** run.
2. At the bottom, under **Artifacts**, download **Fourarea-macOS** and unzip it (twice: the download is a zip
   containing `Fourarea-macOS.zip`).
3. In Terminal, once, clear the download block: `xattr -dr com.apple.quarantine ~/Downloads/Fourarea-macOS/*`
4. Double-click `Install-Unofficial-Plugin.command`. It asks for your Mac password once and installs the AU.
5. Restart Logic. It is an instrument: **AU Instruments > particledots > Fourarea**.

## Notes

- Universal binary (Apple Silicon and Intel), macOS 11 or newer, signed ad-hoc. Test machines: M4 Mac mini (macOS
  Tahoe, Logic Pro 11.2.2) and an Intel Mac (macOS 12.7.8, Logic Pro 10.7.8).
- Fixed identifiers (never to be changed): name Fourarea, bundle id `com.particledots.fourarea`, manufacturer code
  `Pdot`, plugin code `Fora`, AU type instrument (`aumu`). Internal name `Fourarea`.
- The 66 controls are fixed from 0.1.0; new ones can only be added at the end.
- Double-click a knob to return it to its default; hold Shift while dragging for finer moves.
- Four long scale names are shortened on the panel (Natural Minor, Double Harmonic, Octatonic W-H and H-W); Logic's own
  list has them in full.

## Plan

1. **Milestone 1 (0.1.0)**: everything above, with the complete control list and the factory presets. Tested on both
   Macs: works. No further milestone is planned.

## Later (ideas, not built unless asked)

- Stereo spread of the two channels.
- Detune for channel 2.
- Audio or the side chain into the harmonics.
- Noise as a clock.
- A button that sets random harmonics.
- Separate outputs for the two channels.
- The mod wheel on Drift or Cutoff.

## Test results

**0.1.0, 2026-12-22: works.** Tested in Logic on both Macs (M4 Mac mini, macOS Tahoe, Logic Pro 11.2.2; Intel Mac, macOS
12.7.8, Logic Pro 10.7.8), build of commit de767fe (Actions run 51150331959). Reported: "everything works, both Macs,
sounds fantastic". The test list was:

1. Install, loading, the first note and a four-note chord.
2. Turning harmonic knobs quickly on a held note.
3. The slow clock with Logic playing (Slow Steps).
4. Breathing Drone, and back to Init.
5. Every other preset.
6. Zoom 150%, save, close and reopen.
