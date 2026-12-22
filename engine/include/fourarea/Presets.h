// Fourarea engine: the factory presets (the Preset menu). Plain C++, no plugin code. Header only.
//
// Entry 0 is Init (every control at its default). The rest are my own designs. Entries are only ever added at the END of
// the list: the Preset menu's choice is saved with a project, so the order of existing entries must never change.
//
// A preset sets every control that makes the sound (each one it does not mention goes back to its default, except the
// harmonics and their drift lamps, which start at zero and off). It never changes Pitch Snap, Scale, Key or Quality:
// those are the player's own set-up and stay as they are.
//
// Level matched: each preset's Volume is chosen so one note (C4, velocity 100) plays about as loud as Init (the engine
// test checks it at several notes, sample rates and qualities).

#pragma once
#include "Params.h"

namespace fourarea
{
namespace presets
{
    constexpr int kNumPresets = 13;      // Init + 12

    inline const char* name (int i)
    {
        static const char* const names[kNumPresets] = {
            "Init",
            "Slow Steps", "Breathing Drone", "Hollow Organ", "Glass Shift", "Torn Edge", "There and Back",
            "Square Eight", "Struck Steps", "Slow Weather", "Filter Walker", "Two Clocks", "Flutter Choir" };
        return (i >= 0 && i < kNumPresets) ? names[i] : "";
    }

    // Init: exactly the defaults (Params() is the first-load sound, the same values as the plugin's control defaults).
    inline Params init() { return Params(); }

    inline Params get (int i)
    {
        Params p = init();
        if (i <= 0 || i >= kNumPresets) return p;

        // The harmonics as { sine 1..7 }, { cosine 1..8 }, in percent; and which of them drift (bit 0 = harmonic 1).
        auto harmonics = [&p] (const int (&s)[7], const int (&c)[8], int sineDrift, int cosineDrift)
        {
            for (int n = 0; n < 7; ++n) { p.harmonic[n] = 0.01f * (float) s[n]; p.drifts[n] = (sineDrift >> n) & 1; }
            for (int n = 0; n < 8; ++n) { p.harmonic[7 + n] = 0.01f * (float) c[n]; p.drifts[7 + n] = (cosineDrift >> n) & 1; }
        };
        auto envelope = [&p] (float a, float d, float s, float r) { p.envAttack = a; p.envDecay = d; p.envSustain = s; p.envRelease = r; };
        auto filter = [&p] (float cutoff, float res, float env, float keys)
        { p.cutoff = cutoff; p.resonance = res; p.filterEnv = env; p.filterKeys = keys; };
        auto drift = [&p] (float amount, float rate, float spread, int shape)
        { p.driftAmount = amount; p.driftRate = rate; p.driftSpread = spread; p.driftShape = shape; };

        switch (i)
        {
            case 1:   // Slow Steps: the slow clock. Hold a note: the 16 steps play as a pattern, again on every bar.
                harmonics ({ 60, 0, 45, 0, -30, 0, 0 }, { 0, -35, 0, 0, 40, 0, 0, 20 }, 0b0010110, 0b00101010);
                p.clockMode = ClockSlow; p.stepLength = kStepSixteenth; p.toPitch = 12.0f; p.toFilter = 1.2f;
                p.ch[0].reset = ResetBar; p.ch[0].direction = DirPingPong;
                drift (0.15f, 0.05f, 0.6f, DriftSine);
                break;

            case 2:   // Breathing Drone: sounds at once and keeps sounding; every harmonic wanders on its own.
                harmonics ({ 80, 30, 40, 0, 30, 0, 10 }, { 0, 30, 0, 20, 0, 0, 10, 0 }, 0b1111110, 0b11111111);
                drift (0.45f, 0.06f, 1.0f, DriftWander);
                filter (0.50f, 0.35f, 0.0f, 0.5f);
                p.coarse = -12.0f; p.ampMode = AmpDrone; p.ch[1].level = 0.65f;
                break;

            case 3:   // Hollow Organ: only the odd harmonics, still.
                harmonics ({ 80, 0, 50, 0, 35, 0, 25 }, { 0, 0, 0, 0, 0, 0, 0, 0 }, 0, 0);
                drift (0.0f, 0.1f, 0.6f, DriftSine);
                filter (0.72f, 0.05f, 0.0f, 0.5f);
                envelope (0.10f, 0.50f, 0.95f, 0.38f);
                p.velocity = 0.2f; p.ch[1].level = 0.6f;
                break;

            case 4:   // Glass Shift: mostly high harmonics, wandering; slow to start.
                harmonics ({ 45, 0, 0, 20, 40, 30, 40 }, { 0, 0, 25, 0, 0, 35, 35, 20 }, 0b1111000, 0b11110100);
                drift (0.40f, 0.18f, 0.9f, DriftWander);
                filter (0.78f, 0.15f, 0.5f, 0.6f);
                envelope (0.62f, 0.65f, 0.80f, 0.72f);
                p.ch[1].level = 0.45f;
                break;

            case 5:   // Torn Edge: channel 1 is reset two and a half times per cycle, like hard sync. Mono with glide.
                harmonics ({ 85, 35, -30, 0, 25, 0, 0 }, { 0, 20, 0, -25, 0, 0, 0, 0 }, 0b0000110, 0b00001010);
                drift (0.35f, 0.12f, 0.6f, DriftSine);
                filter (0.70f, 0.30f, 1.5f, 0.6f);
                envelope (0.08f, 0.55f, 0.75f, 0.45f);
                p.ch[0].reset = ResetOsc; p.ch[0].ratio = 2.5f; p.voices = 0; p.glide = 0.42f;
                break;

            case 6:   // There and Back: both channels read the steps forwards and then backwards, an octave lower. Bass.
                harmonics ({ 90, 40, 0, 20, 0, 0, 0 }, { 40, 0, 20, 0, 0, 0, 0, 0 }, 0b0001010, 0b00000100);
                drift (0.20f, 0.10f, 0.6f, DriftSine);
                filter (0.42f, 0.45f, 2.8f, 0.5f);
                envelope (0.03f, 0.56f, 0.40f, 0.42f);
                p.ch[0].direction = p.ch[1].direction = DirPingPong; p.ch[1].level = 0.4f; p.voices = 0; p.velocity = 0.6f;
                break;

            case 7:   // Square Eight: the harmonics whose steps are plain squares (4 and 8), over a little of the first.
                harmonics ({ 50, 0, 0, 55, 0, 0, 0 }, { 0, 0, 0, 45, 0, 0, 0, 45 }, 0b0001000, 0b10001000);
                drift (0.30f, 0.25f, 0.8f, DriftSine);
                filter (0.74f, 0.20f, 1.0f, 0.4f);
                envelope (0.12f, 0.55f, 0.70f, 0.50f);
                p.ch[1].level = 0.6f;
                break;

            case 8:   // Struck Steps: short notes; the filter opens and falls with each one.
                harmonics ({ 75, 20, 25, 0, 20, 0, 0 }, { 0, 0, -25, 0, 20, 0, 0, 0 }, 0b0010100, 0b00010100);
                drift (0.30f, 0.30f, 0.8f, DriftSine);
                filter (0.44f, 0.30f, 2.6f, 0.6f);
                envelope (0.0f, 0.72f, 0.0f, 0.66f);
                p.velocity = 0.7f; p.ch[1].level = 0.5f;
                break;

            case 9:   // Slow Weather: a drone; channel 2 at two thirds (a fifth below), very slow, wide movement.
                harmonics ({ 70, 20, 30, 10, 0, 20, 0 }, { 20, 30, 0, 0, 20, 0, 0, 10 }, 0b1111110, 0b11111110);
                drift (0.65f, 0.02f, 1.0f, DriftWander);
                filter (0.54f, 0.55f, 0.0f, 0.5f);
                p.coarse = -12.0f; p.clock2 = 3; p.ch[1].level = 0.75f; p.ampMode = AmpDrone;
                break;

            case 10:  // Filter Walker: the slow clock moves only the filter, in eighths; the pitch stays on the note.
                harmonics ({ 80, 0, 50, 0, 30, 30, 0 }, { 0, 40, 0, 0, -30, 0, 0, 0 }, 0b0000100, 0b00000010);
                drift (0.20f, 0.05f, 0.6f, DriftSine);
                filter (0.48f, 0.68f, 0.0f, 0.5f);
                p.clockMode = ClockSlow; p.stepLength = kStepSixteenth; p.toPitch = 0.0f; p.toFilter = 2.4f;
                p.clock2 = 0; p.ch[1].reset = ResetBar;
                envelope (0.15f, 0.55f, 0.85f, 0.55f);
                break;

            case 11:  // Two Clocks: channel 2 at three quarters of channel 1 (a fourth below). A pad.
                harmonics ({ 70, 35, 0, 25, 0, 0, 0 }, { 0, 0, 25, 0, 20, 0, 0, 0 }, 0b0001010, 0b00010100);
                drift (0.40f, 0.09f, 1.0f, DriftSine);
                filter (0.58f, 0.25f, 0.8f, 0.5f);
                envelope (0.58f, 0.60f, 0.85f, 0.70f);
                p.clock2 = 2; p.ch[1].level = 0.7f;
                break;

            case 12:  // Flutter Choir: each channel turns round again and again, at its own speed against the note.
                harmonics ({ 75, 30, 25, 0, 0, 20, 0 }, { 25, 0, 20, 0, 15, 0, 0, 0 }, 0b0100110, 0b00010100);
                drift (0.30f, 0.15f, 0.9f, DriftWander);
                filter (0.64f, 0.20f, 0.6f, 0.5f);
                envelope (0.45f, 0.60f, 0.85f, 0.62f);
                p.ch[0].direction = DirOsc; p.ch[0].ratio = 1.0f; p.ch[1].direction = DirOsc; p.ch[1].ratio = 2.0f; p.ch[1].level = 0.6f;
                break;

            default:
                break;
        }

        // Volume, matched to Init (see the top of this file).
        static const float volume[kNumPresets] = { 0.6f, 0.583f, 0.382f, 0.439f, 0.505f, 0.802f, 0.760f, 0.555f, 0.771f,
                                                   0.328f, 0.435f, 0.495f, 0.561f };
        p.volume = volume[i];
        return p;
    }
} // namespace presets
} // namespace fourarea
