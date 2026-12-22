// Fourarea engine: 15 slow, independent movements, one for each harmonic knob (in place of cables from slow modulators
// into the module's 15 inputs).
//
// Spread sets how much each goes its own way: at 0 all move together; at 1 each has its own speed (up to an octave
// faster or slower) and its own place. Sine is a sine; Wander glides from one random value to the next.
//
// Header only.

#pragma once
#include "Params.h"
#include <cstdint>

namespace fourarea
{
    class Drift
    {
    public:
        void reset()
        {
            seed = 0x2545F491u;
            shared = Mover();
            start (shared, 0.0);
            for (int h = 0; h < kNumHarmonics; ++h)
            {
                start (own[h], (double) ((h * 7) % kNumHarmonics) / (double) kNumHarmonics);
                speed[h] = std::exp2 ((double) (2 * ((h * 4 + 3) % kNumHarmonics)) / (double) (kNumHarmonics - 1) - 1.0);
            }
        }
        // Moves on by 'cycles' (at the set rate) and writes the 15 values, -1..+1.
        void next (double cycles, float spread, int shape, float* out)
        {
            const float s0 = move (shared, cycles, shape);
            for (int h = 0; h < kNumHarmonics; ++h)
                out[h] = s0 + spread * (move (own[h], cycles * speed[h], shape) - s0);
        }

    private:
        struct Mover { double phase = 0.0; float from = 0.0f, to = 0.0f; };
        float random()
        {
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            return (float) ((double) seed / 4294967295.0 * 2.0 - 1.0);
        }
        void start (Mover& m, double at) { m.phase = at; m.from = random(); m.to = random(); }
        float move (Mover& m, double cycles, int shape)
        {
            m.phase += cycles;
            if (m.phase >= 1.0)
            {
                m.phase -= std::floor (m.phase);
                m.from = m.to;
                m.to = random();
            }
            const double x = 6.283185307179586 * m.phase;
            if (shape == DriftWander) return m.from + (m.to - m.from) * (float) (0.5 - 0.5 * std::cos (0.5 * x));
            return (float) std::sin (x);
        }
        uint32_t seed = 0x2545F491u;
        Mover shared, own[kNumHarmonics];
        double speed[kNumHarmonics] = {};
    };
} // namespace fourarea
