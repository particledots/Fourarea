// Fourarea engine: the low-pass filter, one per voice. Copied from Hashigo LPF's ladder (tickLadder), unchanged.
//
// Four one-pole stages (trapezoidal, "zero-delay feedback": y = G in + (1 - G) s), with the fourth stage's output fed
// back negatively (k) through the saturator at the input: u = T tanh ((x - k y4) / T). The loop is solved for u by
// Newton's method (it has one solution and the steps never overshoot far: f' >= 1).
//
// Header only.

#pragma once
#include <algorithm>

namespace fourarea
{
    // tanh as a [7/6] Pade approximation, exact enough here (error under 2e-7 up to |x| = 3, then held at +-1).
    inline double fastTanh (double x)
    {
        if (x > 4.9) return 1.0;
        if (x < -4.9) return -1.0;
        const double x2 = x * x;
        const double a = x * (135135.0 + x2 * (17325.0 + x2 * (378.0 + x2)));
        const double b = 135135.0 + x2 * (62370.0 + x2 * (3150.0 + 28.0 * x2));
        const double r = a / b;
        return r > 1.0 ? 1.0 : (r < -1.0 ? -1.0 : r);
    }

    struct Ladder
    {
        static constexpr double kSat = 2.9;             // the saturation level
        double s[4] = {};

        void clear() { for (double& x : s) x = 0.0; }

        double next (double x, double G, double k)
        {
            const double om = 1.0 - G;
            const double G2 = G * G, G3 = G2 * G, G4 = G3 * G;
            const double B = G3 * om * s[0] + G2 * om * s[1] + G * om * s[2] + om * s[3];   // y4 = G4 u + B
            const double T = kSat;
            double u = std::clamp ((x - k * B) / (1.0 + k * G4), -T, T);
            for (int it = 0; it < 3; ++it)
            {
                const double th = fastTanh ((x - k * (G4 * u + B)) / T);
                const double f = u - T * th;
                const double fp = 1.0 + k * G4 * (1.0 - th * th);
                u -= f / fp;
            }
            double in = u;
            for (int i = 0; i < 4; ++i)
            {
                const double v = G * (in - s[i]);
                const double y = v + s[i];
                s[i] = y + v;
                in = y;
            }
            return in;
        }
    };
} // namespace fourarea
