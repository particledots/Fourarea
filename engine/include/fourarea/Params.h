// Fourarea engine: every setting the engine reads, and the curves that turn knob positions into sound settings.
// Plain C++17, no plugin code.
//
// The list matches the plugin's full control list, which is fixed from the first build (0.1.0) so that saved projects
// never change. The order of every menu below is part of that list: new entries could only ever be added at the end.

#pragma once
#include <algorithm>
#include <cmath>

namespace fourarea
{
    constexpr int kMaxVoices = 8;
    constexpr int kNumSteps = 16;
    constexpr int kNumSines = 7, kNumCosines = 8, kNumHarmonics = kNumSines + kNumCosines;   // sines first, then cosines

    // What puts a channel back to its first step.
    enum Reset { ResetOff = 0, ResetNote = 1, ResetBeat = 2, ResetBar = 3, ResetOsc = 4 };
    // Which way a channel reads the steps.
    enum Direction { DirForward = 0, DirBackward = 1, DirPingPong = 2, DirOsc = 3 };
    enum DriftShape { DriftSine = 0, DriftWander = 1 };
    enum ClockMode { ClockNote = 0, ClockSlow = 1 };
    enum AmpMode { AmpEnv = 0, AmpDrone = 1 };

    // Channel 2's clock as a multiple of channel 1's. Entry 0 is the module's own connection: channel 2 is stepped by
    // the lowest bit of channel 1's counter (so a reset of channel 1 disturbs channel 2 too).
    constexpr int kNumClocks2 = 6;
    constexpr double kClock2[kNumClocks2] = { 0.5, 1.0, 0.75, 2.0 / 3.0, 1.0 / 3.0, 0.25 };

    // Slow clock: how long one step lasts, in beats (quarter notes), longest first.
    constexpr int kNumStepLengths = 14;
    constexpr double kStepBeats[kNumStepLengths] = { 16.0, 8.0, 4.0, 2.0, 1.5, 1.0, 0.75, 2.0 / 3.0, 0.5, 0.375, 1.0 / 3.0, 0.25,
                                                     1.0 / 6.0, 0.125 };
    constexpr int kStepSixteenth = 11;

    struct Channel
    {
        float level = 0.0f;             // 0..1
        int reset = ResetOff;
        int direction = DirForward;
        float ratio = 1.5f;             // Osc: how many times per cycle of the channel (0.25..8)
    };

    struct Params
    {
        // The module's 15 harmonic knobs, -1..+1 (its -12 V..+12 V): sine 1..7, then cosine 1..8.
        float harmonic[kNumHarmonics] = { 0.75f, 0.40f, -0.25f, 0.0f, 0.20f, 0.0f, 0.10f,
                                          0.0f, 0.30f, 0.0f, -0.20f, 0.0f, 0.15f, 0.0f, 0.0f };
        bool drifts[kNumHarmonics] = { false, true, true, false, true, false, false,
                                       false, true, false, true, false, true, false, false };
        float driftAmount = 0.25f;      // 0..1 (1 = the knob's whole travel each way)
        float driftRate = 0.1f;         // Hz
        float driftSpread = 0.6f;       // 0 = all together, 1 = each on its own
        int driftShape = DriftSine;
        Channel ch[2] = { { 0.8f, ResetOff, DirForward, 1.5f }, { 0.55f, ResetOff, DirForward, 1.5f } };
        int clock2 = 0;
        // Pitch
        float coarse = 0.0f;            // semitones, -48..+48 (Pitch Snap / Scale applied by the engine)
        float fine = 0.0f;              // semitones, -1..+1
        int snap = 0;                   // 0 Off, 1 Semitones, 2 Steps
        int scale = 0;                  // 0 Off, 1..28
        int key = 0;                    // 0 = C .. 11 = B
        // Clock and pattern
        int clockMode = ClockNote;
        int stepLength = kStepSixteenth;
        float toPitch = 12.0f;          // semitones for a step of 5 V, -24..+24
        float toFilter = 1.2f;          // octaves for a step of 5 V, -4..+4
        // Filter
        float cutoff = 0.6f;            // 0..1 (see cutoffHz)
        float resonance = 0.2f;         // 0..1
        float filterEnv = 1.2f;         // octaves, -6..+6
        float filterKeys = 0.5f;        // 0..1
        // Envelope
        float envAttack = 0.23f, envDecay = 0.55f, envSustain = 0.7f, envRelease = 0.62f;   // 0..1 each
        float velocity = 0.5f;          // 0..1: how much the velocity changes the loudness
        int ampMode = AmpEnv;
        // Playing
        int voices = 3;                 // menu index: 0 = Mono, 1..7 = 2..8 voices
        float glide = 0.0f;             // 0 = off, up to about 2 s
        float volume = 0.6f;            // 0..1
        int quality = 1;                // 0 = 2x, 1 = 4x, 2 = 8x oversampling
    };

    // ------------------------------------------------------------------------------------------------ curves

    // Cutoff (0..1): 30 Hz .. 30 kHz, where the filter's resonance peaks. (With no resonance the sound is 3 dB down at
    // 0.435 of it, so the top of the knob is as good as no filter.)
    constexpr float kCutMinHz = 30.0f;
    inline float cutoffHz (float v) { return kCutMinHz * std::pow (1000.0f, std::clamp (v, 0.0f, 1.0f)); }

    // Resonance (0..1) as the ladder's feedback (Hashigo LPF's curve): it starts to sing by itself at 90 % of the knob.
    inline float resonanceK (float v)
    {
        v = std::clamp (v, 0.0f, 1.0f);
        if (v <= 0.9f) return 4.0f * std::pow (v / 0.9f, 0.6f);
        return 4.0f + 0.6f * (v - 0.9f) / 0.1f;
    }

    // In the slow clock mode the tone reads the steps plainly, and Reset and Direction act on the slow pattern.
    inline bool isSlow (const Params& p) { return p.clockMode == ClockSlow; }
} // namespace fourarea
