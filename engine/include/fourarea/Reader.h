// Fourarea engine: one channel of one voice: a counter that is stepped by a clock and reads the 16 steps.
//
// As on the module, the clock runs at 16 times the pitch, and a reset puts the counter back to the first step without
// touching the clock (so the step it lands on is cut short). Every jump from one step to the next is smoothed at its
// exact time, between the samples (Blep.h).
//
// The counter's lowest bit is the module's half-speed clock for channel 2: it changes on every clock tick and is cleared
// by a reset; channel 2 steps each time it rises.
//
// Header only.

#pragma once
#include "Blep.h"
#include "Params.h"

namespace fourarea
{
    // The clock ticks inside one sample, in order: when each came (0..1, as a fraction of the sample).
    struct Ticks
    {
        static constexpr int kMax = 16;
        int count = 0;
        float at[kMax] = {};
        void add (float t) { if (count < kMax) at[count++] = t; }
    };

    class Reader
    {
    public:
        void clear() { clock = osc = 0.0; index = 0; up = true; bit = false; blep.reset(); cycle = -1.0f; }

        // How this sample is to be read.
        struct Job
        {
            double inc = 0.0;                   // clock ticks per sample (when it has its own clock)
            const Ticks* from = nullptr;        // or: stepped by these ticks
            Ticks* half = nullptr;              // where to write the half-speed clock's ticks
            double oscInc = 0.0;                // the reset / direction oscillator, cycles per sample
            bool resetByOsc = false;
            int direction = DirForward;
            bool resetNow = false;              // back to the first step at the start of this sample
            bool restartClock = false;          // ... and the clock too (a new note)
        };

        // One (oversampled) sample. v: the 16 steps now.
        float next (const Job& job, const float* v)
        {
            cycle = -1.0f;
            if (job.resetNow)
            {
                jump (0, 0.0f, v, true);
                bit = false;
                up = true;
                if (job.restartClock) { clock = 0.0; osc = 0.0; }
            }
            // How many clock ticks and oscillator cycles end in this sample is counted from the running sums themselves,
            // so rounding can never lose one or play one twice; then each is placed in the sample.
            const double clockEnd = clock + job.inc, oscEnd = osc + job.oscInc;
            const int ticks = job.from != nullptr ? job.from->count : (int) clockEnd;
            const bool oscOn = job.resetByOsc || job.direction == DirOsc;
            const int wraps = job.resetByOsc ? (int) oscEnd : 0;
            auto tickAt = [&] (int i)
            {
                if (i >= ticks) return 2.0;
                return job.from != nullptr ? (double) job.from->at[i] : std::clamp (((double) (i + 1) - clock) / job.inc, 0.0, 0.99999);
            };
            auto wrapAt = [&] (int i) { return i < wraps ? std::clamp (((double) (i + 1) - osc) / job.oscInc, 0.0, 0.99999) : 2.0; };
            int used = 0, wrapped = 0;
            double tick = tickAt (0), wrap = wrapAt (0);

            for (int guard = 0; guard < 64 && (tick < 1.0 || wrap < 1.0); ++guard)
            {
                if (wrap <= tick)
                {
                    jump (0, (float) wrap, v, true);
                    bit = false;
                    wrap = wrapAt (++wrapped);
                    continue;
                }
                const float t = (float) tick;
                bool forward = true;
                int to = index;
                switch (job.direction)
                {
                    case DirBackward: forward = false; break;
                    case DirPingPong: forward = up; break;
                    case DirOsc:
                    {
                        const double ph = osc + job.oscInc * tick;
                        forward = ph - std::floor (ph) < 0.5;
                        break;
                    }
                    case DirForward:
                    default: break;
                }
                if (job.direction == DirPingPong)
                {
                    // the end steps are read twice, so there and back takes 32 ticks: exactly an octave lower
                    if (up) { if (index < kNumSteps - 1) ++to; else up = false; }
                    else    { if (index > 0) --to; else up = true; }
                }
                else
                    to = (index + (forward ? 1 : kNumSteps - 1)) & (kNumSteps - 1);
                if (to != index) jump (to, t, v, to == 0);
                bit = ! bit;
                if (bit && job.half != nullptr) job.half->add (t);

                tick = tickAt (++used);
            }

            if (job.from == nullptr) clock = clockEnd - std::floor (clockEnd);
            if (oscOn) osc = oscEnd - std::floor (oscEnd);
            return blep.push (v[index]);
        }

        int step() const { return index; }
        // < 0, or how long ago in the last sample (0..1) a new cycle began (the first step was reached).
        float cycleStarted() const { return cycle; }

    private:
        void jump (int to, float t, const float* v, bool newCycle)
        {
            const float ago = t < 0.00001f ? 0.99999f : 1.0f - t;
            if (to != index) blep.step (v[to] - v[index], ago);
            index = to;
            if (newCycle) cycle = ago;
        }

        double clock = 0.0;     // 0..1: how far to the next tick
        double osc = 0.0;       // the reset / direction oscillator's phase
        int index = 0;
        bool up = true, bit = false;
        BlepOut blep;
        float cycle = -1.0f;
    };

    // The slow clock's pattern: which step is playing 'x' steps after its start. (Worked out from the place in the song
    // rather than counted, so the same bar always plays the same steps.)
    inline int patternStep (double x, int direction, bool resetByOsc, double ratio)
    {
        const double period = 16.0 / std::max (0.01, ratio);        // the reset / direction oscillator, in steps
        if (resetByOsc) x -= period * std::floor (x / period);
        const double n = std::floor (x + 1.0e-6);
        auto wrap = [] (double v, double size) { return v - size * std::floor (v / size); };
        switch (direction)
        {
            case DirBackward: return (int) wrap (-n, 16.0) & 15;
            case DirPingPong: { const int m = (int) wrap (n, 32.0); return m < 16 ? m : 31 - m; }
            case DirOsc:      { const double u = wrap (n, period); return (int) std::floor (u < 0.5 * period ? u : period - u) & 15; }
            case DirForward:
            default:          return (int) wrap (n, 16.0) & 15;
        }
    }
} // namespace fourarea
