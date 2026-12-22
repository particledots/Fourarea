// Fourarea engine: the 16 steps, made from the 15 harmonic knobs.
//
// Confirmed from the schematic in the module's published build guide: every step adds up the knobs, each times the sine
// (or cosine) of its harmonic at that step. The module does this with three resistor values, so the true values 0.38,
// 0.71 and 0.92 .. 1 become 3.3k / 27k, 3.3k / 15k and 3.3k / 10k, plus or minus; a value of 0 is not connected. There is
// no eighth sine because it is 0 at all 16 steps. The knobs reach from -12 V to +12 V.
//
// Header only, no dependencies.

#pragma once
#include "Params.h"

namespace fourarea
{
namespace steps
{
    constexpr float kKnobVolts = 12.0f;
    constexpr float kUnitVolts = 5.0f;      // 1.0 in the engine: a step of 5 V (the build guide's usual 10 V peak to peak)

    // The size the module gives to a sine or cosine value (0..1), with three resistor values.
    inline double rounded (double value)
    {
        const double a = std::fabs (value);
        const double size = a < 1.0e-6 ? 0.0 : (a < 0.5 ? 3.3 / 27.0 : (a < 0.8 ? 3.3 / 15.0 : 3.3 / 10.0));
        return value < 0.0 ? -size : size;
    }

    // weight[h][k]: how much knob h (0..6 = sine 1..7, 7..14 = cosine 1..8) adds to step k.
    struct Weights
    {
        float w[kNumHarmonics][kNumSteps];
        Weights()
        {
            for (int h = 0; h < kNumHarmonics; ++h)
                for (int k = 0; k < kNumSteps; ++k)
                {
                    const bool sine = h < kNumSines;
                    const int n = sine ? h + 1 : h - kNumSines + 1;
                    const double x = 2.0 * 3.14159265358979323846 * (double) ((n * k) % kNumSteps) / (double) kNumSteps;
                    w[h][k] = (float) rounded (sine ? std::sin (x) : std::cos (x));
                }
        }
    };

    // The step amplifiers run on +-12 V and cannot go past about 10.5 V: with many knobs up, the steps flatten. (Where
    // that starts, and how round it is, is this version's choice.) In volts.
    inline float limit (float volts)
    {
        const float a = std::fabs (volts);
        if (a <= 8.0f) return volts;
        const float y = 8.0f + 2.5f * std::tanh ((a - 8.0f) / 2.5f);
        return volts < 0.0f ? -y : y;
    }

    // All 16 steps (1.0 = 5 V) for 15 knob positions (-1..+1).
    inline void compute (const Weights& W, const float* knobs, float* out)
    {
        for (int k = 0; k < kNumSteps; ++k)
        {
            float v = 0.0f;
            for (int h = 0; h < kNumHarmonics; ++h) v += knobs[h] * W.w[h][k];
            out[k] = limit (v * kKnobVolts) * (1.0f / kUnitVolts);
        }
    }
} // namespace steps
} // namespace fourarea
