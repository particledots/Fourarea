// Fourarea engine: up to eight voices, each reading the same 16 steps with two counters. Plain C++17, no plugin code.
//
// The plugin wrapper hands it the settings (Params), the notes, pitch bend and Logic's tempo and place, and asks for
// audio. Everything a voice does runs at 2x, 4x (default) or 8x the project's sample rate (Params::quality). All voices
// are added together at that rate and brought back down once, with one steep filter.
//
// Shared by all voices, worked out 16 samples at a time and glided in between:
//   the 15 knobs, each moved by its own slow drift (Drift.h) if its lamp is on -> the 16 steps (Steps.h).
//
// One voice, per oversampled sample:
//   1. Channel 1 (Reader.h): a counter clocked at 16 times the note reads the steps.
//   2. Channel 2: the same steps, clocked by the lowest bit of channel 1's counter (half speed, an octave down) or by its
//      own clock at another ratio.
//   3. Both at their levels, through the voice's ladder filter (Ladder.h), times its envelope and velocity.
//
// Slow clock: the tone goes on, and the steps are also read slowly, in Logic's tempo. Channel 1's slow reading moves the
// pitch, channel 2's (half speed) the filter. Reset and Direction then act on that slow pattern.
//
// A voice whose envelope has finished costs nothing (it is not run).

#pragma once
#include "Decimator.h"
#include "Drift.h"
#include "Ladder.h"
#include "Params.h"
#include "Reader.h"
#include "Steps.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace fourarea
{
    class Engine
    {
    public:
        static constexpr int kMaxFactor = 8;
        static constexpr int kScopeSize = 8192;     // samples kept for each scope
        // The scopes: channel 1, channel 2, the mix, and for each channel the places where its cycles begin
        // (0 = not in this sample, otherwise 1 + how long ago in the sample it was).
        enum Scope { ScopeCh1 = 0, ScopeCh2 = 1, ScopeMix = 2, ScopeStart1 = 3, ScopeStart2 = 4, kNumScopes = 5 };
        static constexpr int kControlEvery = 16;    // the steps are worked out once in this many samples

        Engine();

        void prepare (double sampleRate, int maxBlockSize);
        void reset();

        // Audio thread only (the wrapper calls these from its processBlock, in time order).
        void setParams (const Params& p) { params = p; }
        void noteOn (int note, float velocity);
        void noteOff (int note);
        void allNotesOff();
        void pitchBend (float semitones) { bendTarget = semitones; }   // already scaled: -2..+2
        // Logic's tempo and place, once per block before process(). ppq: beats (quarter notes) since the song's start;
        // barStart: where the current bar began; both ignored unless playing.
        void setTransport (double bpm, bool playing, double ppq, double barStart, double beatsPerBar);

        // The same signal goes to every output channel.
        void process (float* const* out, int numChannels, int numSamples);

        // For the panel: the Coarse offset really played (after Pitch Snap / Scale) in semitones, the shown voice's
        // pitch in Hz, the 16 steps now (1.0 = 5 V), and the steps the slow pattern is on (channel 0 or 1).
        float playedCoarse() const { return shownCoarse.load (std::memory_order_relaxed); }
        float playedHz() const { return shownHz.load (std::memory_order_relaxed); }
        float stepValue (int k) const { return shownStep[k & 15].load (std::memory_order_relaxed); }
        int patternStepNow (int channel) const { return shownPattern[channel & 1].load (std::memory_order_relaxed); }
        // The largest sample of the output since the last call, for the lamps.
        float takeOutputPeak() { return outPeak.exchange (0.0f, std::memory_order_relaxed); }

        int oversamplingFactor() const { return factor; }
        double latencySamples() const { return decim[decimIdx].latency(); }
        static int factorFor (int quality) { return quality == 0 ? 2 : (quality == 2 ? 8 : 4); }
        // How many voices the current settings allow (Mono and Drone: 1).
        int voiceLimit() const;
        // How many voices are running now (sounding, releasing, or kept running for the scopes).
        int runningVoices() const { return running; }

        // Scopes. While the panel is open (setScopeActive (true)) the engine records the newest voice's two channels
        // (that voice keeps running, silently, when no note is held, so the panel always shows the waves) and the mix.
        // scopeCopy runs on the panel's thread: it copies 'n' samples, oldest first, ending at 'end' (scopePosition();
        // -1 = the newest). Copies with the same 'end' are sample-aligned. scopeRate(): their sample rate.
        void setScopeActive (bool on) { scopeActive.store (on, std::memory_order_relaxed); }
        int scopePosition() const { return scopeWrite.load (std::memory_order_acquire); }
        void scopeCopy (int which, float* dst, int n, int end = -1) const;
        double scopeRate() const { return shownScopeRate.load (std::memory_order_relaxed); }

    private:
        struct Smooth
        {
            float v = 0.0f, coef = 0.0f;
            // (lands exactly on the target once it is close, so a knob at an end really is at that end)
            float next (float target) { v += coef * (target - v); if (std::fabs (target - v) < 1.0e-6f) v = target; return v; }
        };

        // ADSR, copied from TZULATOR (one per voice).
        struct Envelope
        {
            enum Stage { Idle, Attack, Decay, Sustain, Release };
            Stage stage = Idle;
            float level = 0.0f;
            void gateOn()  { stage = Attack; }
            void gateOff() { if (stage != Idle) stage = Release; }
            float next (float attackStep, float decayCoef, float sustain, float releaseCoef);
        };

        // Cache for the Snap / Scale search (it only reruns when its inputs change).
        struct QCache { float coarse = 1.0e9f; int base = -1, snap = -1, scale = -1, key = -1; float result = 0.0f; };

        struct Voice
        {
            Reader ch1, ch2;
            Ladder filter;
            QCache q, qPattern;
            Envelope env;
            int note = 48;
            float vel = 1.0f, velNow = 1.0f;
            float amp = 0.0f;                // the voice's loudness, gently following the envelope (no clicks)
            bool gate = false;
            bool noteReset1 = false, noteReset2 = false;   // Reset "Note": back to the first step at the next sample
            unsigned age = 0;                // when it was last started (higher = newer)
            // Stealing: the voice fades out over a few milliseconds, then starts the waiting note.
            bool stealing = false;
            float fade = 1.0f;
            int pendingNote = -1;
            float pendingVel = 1.0f;
            // Glide: the pitch the voice is at (in notes; slides towards the note plus the pattern's offset)
            double pitch = 48.0;             // (double: a slow glide's last tiny steps must not get lost in rounding)
            bool played = false, jumpPitch = true;
            float patternOffset = 0.0f;      // semitones, always whole
        };

        float quantized (QCache& q, float offset, int snap, int baseNote) const;
        void startVoice (int v, int note, float vel);
        void assignNote (Voice& V, int note);        // sets the note; a voice's first note starts without glide
        void setFactor (int f);
        void control();                              // once every kControlEvery samples: knobs, drift, steps
        void patternPitch();                         // the slow pattern's pitch offset, for every voice
        double stepBeats() const;

        Params params;
        double sr = 48000.0, osRate = 192000.0;
        int factor = 4, decimIdx = 1;
        float qGain = 1.0f, qStep = 0.01f;           // fade out / in around a change of quality
        int qHold = 0;                               // stay silent while the new filter fills (no click)
        float stealStep = 0.01f;                     // fade out of a stolen voice (about 3 ms)

        steps::Weights weights;
        Drift drift;
        float knobNow[kNumHarmonics] = {}, driftOn[kNumHarmonics] = {}, driftNow[kNumHarmonics] = {};
        float driftAmt = 0.0f, driftSpr = 0.0f;
        float step[kNumSteps] = {}, stepInc[kNumSteps] = {};
        float knobCoef = 0.02f;                      // smoothing, once per control step
        int controlIn = 0;                           // samples to the next control step

        // The slow clock and the bar
        double bpm = 120.0, beat = 0.0;              // where we are, in beats
        double barAt = 0.0, barLength = 4.0;
        bool hostPlaying = false;
        double noteGrid[2] = { 0.0, 0.0 };           // Reset "Note": the step (counted from beat 0) that was playing then
        double lastBeat = -1.0e9, lastBar = -1.0e9;   // the beat, and where the bar began, a sample ago
        int patternAt[2] = { 0, 0 };
        float patternHeld = 0.0f;                    // channel 1's step, as it was when the step began
        bool patternOn = false;
        float toPitchNow = 0.0f;

        Voice voices[kMaxVoices];
        unsigned ageCounter = 0;
        int scopeVoice = 0;                          // the newest voice: shown on the scopes
        int running = 0;
        int lastLimit = 4;
        int noteStack[128] = {};                     // Mono / Drone: held notes, newest last
        int stackSize = 0;
        float bendTarget = 0.0f;

        Decimator decim[3];                          // for 2x, 4x and 8x (all ready, so a change allocates nothing)
        float dcX = 0.0f, dcY = 0.0f, dcCoef = 0.9995f;
        int silentFor = 0;                           // samples with no voice running (the filter is then skipped)

        Smooth sCoarse, sFine, sBend, sVolume, sLevel1, sLevel2, sCutoff, sRes, sFiltEnv, sKeys, sToFilter, sSlow, sPatFilter;
        float velCoef = 0.01f, ampCoef = 0.02f;

        std::atomic<float> shownCoarse { 0.0f }, shownHz { 130.8f };
        std::array<std::atomic<float>, kNumSteps> shownStep;
        std::atomic<int> shownPattern[2];
        std::atomic<float> outPeak { 0.0f };
        std::atomic<double> shownScopeRate { 48000.0 };
        std::atomic<bool> scopeActive { false };
        std::array<std::atomic<float>, kScopeSize> scopeBuf[kNumScopes];
        std::atomic<int> scopeWrite { 0 };
        int scopeEvery = 1, scopeCount = 0;
        float startSeen[2] = { 0.0f, 0.0f };
    };
} // namespace fourarea
