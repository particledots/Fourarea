// Self-test for the Fourarea engine. Run automatically by the build; the build fails if any check fails.
// (The measuring helpers, and the pitch-rule, voice, level and preset checks, follow TZULATOR's self-test.)

#include "fourarea/Engine.h"
#include "fourarea/Presets.h"
#include "fourarea/Pitch.h"
#include "fourarea/Scales.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <functional>
#include <random>
#include <string>
#include <vector>

using namespace fourarea;

static int failures = 0;
static int checks = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond);          \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static const double kSr = 48000.0;
static const int kBlock = 256;
// ------------------------------------------------------------------------------------------------ helpers

// An engine with a song position like Logic's, playing one note (or none: note < 0).
struct Player
{
    Engine e;
    double sr;
    bool playing = false;
    double bpm = 120.0, ppq = 0.0, bar = 4.0;

    Player (const Params& p, int note, float vel = 1.0f, double rate = kSr, bool scope = false) : sr (rate)
    {
        e.setParams (p);
        e.prepare (sr, kBlock);
        e.setScopeActive (scope);
        if (note >= 0) e.noteOn (note, vel);
    }
    std::vector<float> run (const Params& p, double seconds)
    {
        std::vector<float> out ((size_t) std::llround (seconds * sr));
        for (size_t pos = 0; pos < out.size(); pos += kBlock)
        {
            const int n = (int) std::min<size_t> (kBlock, out.size() - pos);
            float* ch[1] = { out.data() + pos };
            e.setParams (p);
            e.setTransport (bpm, playing, ppq, bar * std::floor (ppq / bar + 1.0e-9), bar);
            e.process (ch, 1, n);
            if (playing) ppq += (double) n / sr * bpm / 60.0;
        }
        return out;
    }
};

// Still, open and plain: no drift, the filter open, Drone (always sounding), gain 1 after Volume, channel 1 only.
static Params plain()
{
    Params p;
    for (bool& d : p.drifts) d = false;
    p.ch[0].level = 1.0f; p.ch[1].level = 0.0f;
    p.cutoff = 1.0f; p.resonance = 0.0f; p.filterEnv = 0.0f; p.filterKeys = 0.0f;
    p.ampMode = AmpDrone;
    p.volume = std::sqrt (0.5f);
    return p;
}
static Params only (int knob, float value = 0.5f)
{
    Params p = plain();
    for (float& h : p.harmonic) h = 0.0f;
    p.harmonic[knob] = value;
    return p;
}
// Knobs that make 16 different steps, so the step a channel is on can be read from its wave.
static Params allDifferent()
{
    Params p = plain();
    const float k[kNumHarmonics] = { -0.07f, 0.43f, 0.20f, 0.39f, 0.37f, 0.29f, -0.33f, 0.20f, -0.20f, 0.07f, 0.44f, 0.12f, 0.33f, 0.43f, -0.42f };
    for (int h = 0; h < kNumHarmonics; ++h) p.harmonic[h] = k[h];
    return p;
}
static std::vector<float> renderNote (const Params& p, int note, double seconds, double skip = 0.25, float vel = 1.0f, double rate = kSr)
{
    Player pl (p, note, vel, rate);
    auto v = pl.run (p, seconds + skip);
    return std::vector<float> (v.begin() + (long) (skip * rate), v.end());
}
static std::vector<float> scope (const Engine& e, int which, int n)
{
    std::vector<float> v ((size_t) n);
    e.scopeCopy (which, v.data(), n);
    return v;
}
// Reads a wave back into the steps it plays: each step's number, and how many samples it lasted.
struct Run { int step; int samples; };
static std::vector<Run> stepsPlayed (const Engine& e, int which, int n)
{
    const auto v = scope (e, which, n);
    std::vector<Run> runs;
    for (float x : v)
    {
        int best = 0;
        for (int k = 1; k < kNumSteps; ++k) if (std::fabs (x - e.stepValue (k)) < std::fabs (x - e.stepValue (best))) best = k;
        if (std::fabs (x - e.stepValue (best)) > 1.0e-3f) continue;             // (on an edge)
        if (! runs.empty() && runs.back().step == best) ++runs.back().samples;
        else runs.push_back ({ best, 1 });
    }
    // (one or two samples: an edge that happened to pass by another step's height)
    std::vector<Run> real;
    for (const auto& r : runs)
        if (r.samples > 2) { if (! real.empty() && real.back().step == r.step) real.back().samples += r.samples; else real.push_back (r); }
    runs = real;
    if (! runs.empty()) runs.erase (runs.begin());
    if (! runs.empty()) runs.pop_back();                                       // the first and last may be cut off
    return runs;
}
static std::string list (const std::vector<Run>& r, size_t n = 40)
{
    std::string s;
    for (size_t i = 0; i < std::min (n, r.size()); ++i) s += std::to_string (r[i].step) + " ";
    return s;
}

static void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * 3.14159265358979323846 / (double) len;
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                auto u = a[i + k], t = a[i + k + len / 2] * w;
                a[i + k] = u + t;
                a[i + k + len / 2] = u - t;
                w *= wl;
            }
        }
    }
}

// Everything between the harmonics of f0 (aliasing and noise) against the harmonics, in dB (20 Hz..18 kHz).
static double aliasDb (const std::vector<float>& v, double f0)
{
    const size_t n = 32768;
    std::vector<std::complex<double>> a (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double x = 2.0 * 3.14159265358979323846 * (double) i / (double) n;
        const double w = 0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2.0 * x) - 0.01168 * std::cos (3.0 * x);
        a[i] = v[i] * w;
    }
    fft (a);
    double harm = 0.0, rest = 0.0;
    const double binHz = kSr / (double) n;
    for (size_t k = 1; k < n / 2; ++k)
    {
        const double f = (double) k * binHz;
        if (f < 20.0 || f > 18000.0) continue;
        const double pw = std::norm (a[k]);
        const double h = f / f0;
        const double dist = std::fabs (h - std::round (h)) * f0 / binHz;
        if (std::round (h) >= 1.0 && dist <= 6.0) harm += pw; else rest += pw;
    }
    return 10.0 * std::log10 ((rest + 1.0e-30) / (harm + 1.0e-30));
}

static double peak (const std::vector<float>& v)
{
    double m = 0.0;
    for (float s : v) m = std::max (m, (double) std::fabs (s));
    return m;
}
static double rms (const std::vector<float>& v, size_t from = 0, size_t to = ~(size_t) 0)
{
    to = std::min (to, v.size());
    double s = 0.0;
    for (size_t i = from; i < to; ++i) s += (double) v[i] * v[i];
    return std::sqrt (s / (double) std::max<size_t> (1, to - from));
}
static double maxStep (const std::vector<float>& v, size_t from = 1, size_t to = ~(size_t) 0)
{
    to = std::min (to, v.size());
    double m = 0.0;
    for (size_t i = std::max<size_t> (from, 1); i < to; ++i) m = std::max (m, (double) std::fabs (v[i] - v[i - 1]));
    return m;
}
static bool finite (const std::vector<float>& v)
{
    for (float x : v) if (! std::isfinite (x)) return false;
    return true;
}
// The repetition rate, from the autocorrelation peak with parabolic interpolation (accurate to a fraction of a sample).
static double fundamentalHz (const std::vector<float>& v, double lo, double hi)
{
    const size_t n = std::min<size_t> (v.size(), 24000);
    const int minLag = (int) (kSr / hi), maxLag = (int) (kSr / lo) + 1;
    std::vector<double> ac ((size_t) maxLag + 2, 0.0);
    double best = -1.0e30;
    for (int lag = minLag - 1; lag <= maxLag + 1; ++lag)
    {
        double sum = 0.0;
        for (size_t i = 0; i + (size_t) lag < n; ++i) sum += (double) v[i] * v[i + (size_t) lag];
        ac[(size_t) lag] = sum / (double) (n - (size_t) lag);
    }
    int bestLag = minLag;
    for (int lag = minLag; lag <= maxLag; ++lag) if (ac[(size_t) lag] > best) { best = ac[(size_t) lag]; bestLag = lag; }
    const double a = ac[(size_t) bestLag - 1], b = ac[(size_t) bestLag], c = ac[(size_t) bestLag + 1];
    const double denom = a - 2.0 * b + c;
    const double off = std::fabs (denom) > 1.0e-30 ? 0.5 * (a - c) / denom : 0.0;
    return kSr / ((double) bestLag + off);
}

static double hz (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }
static double dB (double ratio) { return 20.0 * std::log10 (std::max (ratio, 1.0e-12)); }

// How strong the component at 'f' is (amplitude), by correlating with a sine and a cosine under a Hann window.
static double component (const std::vector<float>& v, double f)
{
    double a = 0.0, b = 0.0, w = 0.0;
    const size_t n = v.size();
    for (size_t i = 0; i < n; ++i)
    {
        const double h = 0.5 - 0.5 * std::cos (6.283185307179586 * (double) i / (double) n);
        const double x = 6.283185307179586 * f * (double) i / kSr;
        a += h * v[i] * std::cos (x);
        b += h * v[i] * std::sin (x);
        w += h;
    }
    return 2.0 * std::sqrt (a * a + b * b) / w;
}

static double difference (const std::vector<float>& a, const std::vector<float>& b)
{
    double s = 0.0, t = 0.0;
    for (size_t i = 0; i < std::min (a.size(), b.size()); ++i)
    {
        s += ((double) a[i] - b[i]) * ((double) a[i] - b[i]);
        t += (double) b[i] * b[i];
    }
    return std::sqrt (s / std::max (t, 1.0e-20));
}

static void testPitchRules()
{
    using namespace pitch;
    CHECK (quantize (5.3f, SnapOff, 0, 0, 60) == 5.3f, "snap off keeps the value");
    CHECK (quantize (5.3f, SnapSemitones, 0, 0, 60) == 5.0f, "semitones");
    CHECK (quantize (-5.6f, SnapSemitones, 0, 0, 60) == -6.0f, "semitones negative");
    CHECK (quantize (9.0f, SnapSteps, 0, 0, 60) == 7.0f, "steps: 9 -> 7");
    CHECK (quantize (10.0f, SnapSteps, 0, 0, 60) == 12.0f, "steps: 10 -> 12");
    CHECK (quantize (47.0f, SnapSteps, 0, 0, 60) == 48.0f, "steps: 47 -> 48");
    CHECK (quantize (99.0f, SnapOff, 0, 0, 60) == 48.0f, "clamped to +48");
    CHECK (quantize (1.0f, SnapOff, 1, 0, 60) == 0.0f, "major C, +1 -> 0 (got %g)", quantize (1.0f, SnapOff, 1, 0, 60));
    CHECK (quantize (1.2f, SnapOff, 1, 0, 60) == 2.0f, "major C, +1.2 -> 2");
    CHECK (quantize (6.0f, SnapSemitones, 1, 0, 60) == 5.0f, "major C, F# -> F (tie toward 0)");
    CHECK (quantize (0.2f, SnapSemitones, 1, 0, 61) == 0.0f, "played note itself always allowed");
    CHECK (quantize (12.0f, SnapSemitones, 1, 0, 61) == 12.0f, "octave of the played note allowed");
    CHECK (quantize (3.4f, SnapSemitones, 1, 2, 62) == 4.0f, "D major: +3.4 -> +4 (F#)");
    CHECK (scales::kNumScales == 28, "28 scales");
}

// ------------------------------------------------------------------------------------------------ 1. the 16 steps

// The module's resistor matrix, copied by eye from the schematic in its build guide (not worked out): for every step the
// resistors (in k) from sine 1..7 and cosine 1..8 to that step, minus = the inverting row, 0 = none.
static const int kSchematic[16][15] = {
    {   0,   0,   0,   0,   0,   0,   0,  10,  10,  10,  10,  10,  10,  10,  10 },
    {  27,  15,  10,  10,  10,  15,  27,  10,  15,  27,   0, -27, -15, -10, -10 },
    {  15,  10,  15,   0, -15, -10, -15,  15,   0, -15, -10, -15,   0,  15,  10 },
    {  10,  15, -27, -10, -27,  15,  10,  27, -15, -10,   0,  10,  15, -27, -10 },
    {  10,   0, -10,   0,  10,   0, -10,   0, -10,   0,  10,   0, -10,   0,  10 },
    {  10, -15, -27,  10, -27, -15,  10, -27, -15,  10,   0, -10,  15,  27, -10 },
    {  15, -10,  15,   0, -15,  10, -15, -15,   0,  15, -10,  15,   0, -15,  10 },
    {  27, -15,  10, -10,  10, -15,  27, -10,  15, -27,   0,  27, -15,  10, -10 },
    {   0,   0,   0,   0,   0,   0,   0, -10,  10, -10,  10, -10,  10, -10,  10 },
    { -27,  15, -10,  10, -10,  15, -27, -10,  15, -27,   0,  27, -15,  10, -10 },
    { -15,  10, -15,   0,  15, -10,  15, -15,   0,  15, -10,  15,   0, -15,  10 },
    { -10,  15,  27, -10,  27,  15, -10, -27, -15,  10,   0, -10,  15,  27, -10 },
    { -10,   0,  10,   0, -10,   0,  10,   0, -10,   0,  10,   0, -10,   0,  10 },
    { -10, -15,  27,  10,  27, -15, -10,  27, -15, -10,   0,  10,  15, -27, -10 },
    { -15, -10, -15,   0,  15,  10,  15,  15,   0, -15, -10, -15,   0,  15,  10 },
    { -27, -15, -10, -10, -10, -15, -27,  10,  15,  27,   0, -27, -15, -10, -10 } };

static void testSteps()
{
    int wrong = 0;
    for (int h = 0; h < kNumHarmonics; ++h)
    {
        const float knob = h % 2 ? -0.5f : 0.5f;
        Player pl (only (h, knob), 48, 1.0f, kSr, true);
        pl.run (only (h, knob), 0.2);
        for (int k = 0; k < kNumSteps; ++k)
        {
            const int r = kSchematic[k][h];
            const double volts = r == 0 ? 0.0 : knob * 12.0 * 3.3 / (double) r;
            if (std::fabs ((double) pl.e.stepValue (k) - volts / 5.0) > 1.0e-4) ++wrong;
        }
    }
    CHECK (wrong == 0, "%d of 240 step weights differ from the schematic", wrong);

    // The steps are really what is heard: all 16, in order, each a sixteenth of the cycle
    const Params p = allDifferent();
    Player pl (p, 36, 1.0f, kSr, true);
    pl.run (p, 0.5);
    const auto r = stepsPlayed (pl.e, Engine::ScopeCh1, 4096);
    bool order = r.size() > 30;
    int shortest = 1 << 30, longest = 0;
    for (size_t i = 0; i < r.size(); ++i)
    {
        if (i > 0 && r[i].step != (r[i - 1].step + 1) % 16) order = false;
        shortest = std::min (shortest, r[i].samples); longest = std::max (longest, r[i].samples);
    }
    CHECK (order, "forwards: the steps in order: %s", list (r).c_str());
    CHECK (longest - shortest <= 2, "every step lasts as long (%d..%d samples)", shortest, longest);

    // Many knobs up: the steps flatten at the module's supply limit
    Params full = plain();
    for (float& h : full.harmonic) h = 1.0f;
    Player pf (full, 48);
    pf.run (full, 0.1);
    float top = 0.0f;
    for (int k = 0; k < 16; ++k) top = std::max (top, std::fabs (pf.e.stepValue (k)));
    CHECK (top > 2.0f && top <= 2.1001f, "all knobs full: the highest step is %.2f (10.5 V = 2.1)", top);
    std::printf ("steps: all 240 weights as in the schematic; the 16 steps play in order; all knobs full reach %.1f V\n", 5.0f * top);
}

// ------------------------------------------------------------------------------------------------ 2. tuning

static double cents (double a, double b) { return 1200.0 * std::log2 (a / b); }
// The pitch of channel 'c', from the places where its cycles begin.
static double cycleHz (const Engine& e, int c, int n = 8000)
{
    const auto s = scope (e, Engine::ScopeStart1 + c, n);
    double first = 0.0, last = 0.0;
    int count = 0;
    for (size_t i = 0; i < s.size(); ++i)
        if (s[i] > 0.0f) { last = (double) i - (s[i] - 1.0); if (++count == 1) first = last; }
    return count < 2 ? 0.0 : (count - 1) * e.scopeRate() / (last - first);
}

static void testTuning()
{
    double worst = 0.0, worst2 = 0.0;
    int runs = 0;
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int q = 0; q < 3; ++q)
            for (int note : { 24, 45, 60, 81, 96, 108 })
            {
                Params p = plain();
                p.quality = q;
                Player pl (p, note, 1.0f, rate, true);
                pl.run (p, 0.6);
                worst = std::max (worst, std::fabs (cents (cycleHz (pl.e, 0), hz (note))));
                worst2 = std::max (worst2, std::fabs (cents (cycleHz (pl.e, 1), 0.5 * hz (note))));
                ++runs;
            }
    CHECK (worst < 1.0 && worst2 < 1.0, "tuning: channel 1 within %.2f cents, channel 2 an octave below within %.2f", worst, worst2);
    std::printf ("tuning: %d runs, 44.1 to 192 kHz, every Quality: channel 1 within %.2f cents, channel 2 (an octave down) within %.2f\n", runs, worst, worst2);

    // heard, not only counted
    {
        const auto v = renderNote (only (0), 57, 1.0);
        CHECK (std::fabs (cents (fundamentalHz (v, 150, 400), hz (57))) < 1.0, "A3 sounds at %.2f Hz", fundamentalHz (v, 150, 400));
        Params p = only (0); p.ch[0].level = 0.0f; p.ch[1].level = 1.0f;
        const auto w = renderNote (p, 57, 1.0);
        CHECK (std::fabs (cents (fundamentalHz (w, 70, 200), 0.5 * hz (57))) < 1.0, "channel 2 sounds at %.2f Hz", fundamentalHz (w, 70, 200));
    }
    // channel 2's clock ratios
    for (int c = 0; c < kNumClocks2; ++c)
    {
        Params p = plain();
        p.clock2 = c;
        Player pl (p, 57, 1.0f, kSr, true);
        pl.run (p, 0.6);
        CHECK (std::fabs (cents (cycleHz (pl.e, 1), kClock2[c] * hz (57))) < 1.0, "clock 2 entry %d: %.2f Hz", c, cycleHz (pl.e, 1));
    }
    // Coarse, Fine, pitch bend, Snap and Scale
    {
        Params p = plain();
        p.coarse = 7.0f; p.fine = 0.25f;
        Player pl (p, 57, 1.0f, kSr, true);
        pl.e.pitchBend (-2.0f);
        pl.run (p, 0.6);
        CHECK (std::fabs (cents (cycleHz (pl.e, 0), hz (62.25))) < 1.0, "Coarse +7, Fine +25 ct, bend -2: %.2f Hz", cycleHz (pl.e, 0));
        p.fine = 0.0f; p.coarse = 5.4f; p.snap = pitch::SnapSemitones;
        Player s (p, 57, 1.0f, kSr, true);
        s.run (p, 0.6);
        CHECK (std::fabs (cents (cycleHz (s.e, 0), hz (62))) < 1.0 && s.e.playedCoarse() == 5.0f, "Snap Semitones: +5.4 plays +5");
        p.snap = 0; p.scale = 1; p.coarse = 6.4f;
        Player t (p, 60, 1.0f, kSr, true);
        t.run (p, 0.6);
        CHECK (std::fabs (cents (cycleHz (t.e, 0), hz (67))) < 1.0, "C major: +6.4 plays G (%.2f Hz)", cycleHz (t.e, 0));
    }
}

// ------------------------------------------------------------------------------------------------ 3. reset and direction

static void testResetAndDirection()
{
    Params p = allDifferent();
    auto played = [] (const Params& q, int which, int note = 36, int n = 8000)
    {
        Player pl (q, note, 1.0f, kSr, true);
        pl.run (q, 0.6);
        return stepsPlayed (pl.e, which, n);
    };
    // Backward
    for (int c = 0; c < 2; ++c)
    {
        Params q = p;
        q.ch[c].direction = DirBackward;
        const auto r = played (q, c);
        bool ok = r.size() > 20;
        for (size_t i = 1; i < r.size(); ++i) if (r[i].step != (r[i - 1].step + 15) % 16) ok = false;
        CHECK (ok, "channel %d backwards: %s", c + 1, list (r).c_str());
    }
    // Ping-pong: there and back, the end steps twice as long, and exactly an octave lower (also what channel 2 does then)
    {
        Params q = p;
        q.ch[0].direction = DirPingPong;
        const auto r = played (q, 0);
        bool ok = r.size() > 30;
        double ends = 0.0, others = 0.0;
        int nEnds = 0, nOthers = 0;
        for (size_t i = 1; i < r.size(); ++i)
        {
            if (std::abs (r[i].step - r[i - 1].step) != 1) ok = false;
            if (r[i].step == 0 || r[i].step == 15) { ends += r[i].samples; ++nEnds; } else { others += r[i].samples; ++nOthers; }
        }
        CHECK (ok && nEnds > 1, "ping-pong: %s", list (r).c_str());
        CHECK (std::fabs (ends / nEnds / (others / nOthers) - 2.0) < 0.1, "the end steps last twice as long (%.2f)", ends / nEnds / (others / nOthers));
        Player pl (q, 60, 1.0f, kSr, true);
        pl.run (q, 0.6);
        CHECK (std::fabs (cents (cycleHz (pl.e, 0), 0.5 * hz (60))) < 1.0, "ping-pong sounds an octave lower (%.2f Hz)", cycleHz (pl.e, 0));
        CHECK (std::fabs (cents (cycleHz (pl.e, 1), 0.5 * hz (60))) < 1.0, "and channel 2 keeps its pitch (%.2f Hz)", cycleHz (pl.e, 1));
    }
    // Direction Osc at ratio 1: turns twice per cycle, so it keeps to about half of the steps
    {
        Params q = p;
        q.ch[0].direction = DirOsc; q.ch[0].ratio = 1.0f;
        const auto r = played (q, 0);
        int turns = 0;
        bool ok = r.size() > 30;
        for (size_t i = 2; i < r.size(); ++i)
        {
            const int a = (r[i].step - r[i - 1].step + 16) % 16, b = (r[i - 1].step - r[i - 2].step + 16) % 16;
            if ((a != 1 && a != 15) || (b != 1 && b != 15)) ok = false;
            if (a != b) ++turns;
        }
        CHECK (ok && turns >= 10, "direction from the oscillator: %d turns: %s", turns, list (r).c_str());
    }
    // Reset Osc at ratio 2: only the first half of the steps, twice per cycle; at 2.5, cut short
    {
        Params q = p;
        q.ch[0].reset = ResetOsc; q.ch[0].ratio = 2.0f;
        const auto r = played (q, 0);
        int highest = 0;
        for (const auto& x : r) highest = std::max (highest, x.step);
        CHECK (r.size() > 20 && highest <= 8, "reset twice per cycle: never past step 9 (%d): %s", highest + 1, list (r).c_str());
        const double f = fundamentalHz (renderNote (q, 48, 1.0), 200, 330);
        CHECK (std::fabs (cents (f, 2.0 * hz (48))) < 3.0, "... so the tone is an octave up (%.2f Hz)", f);
        // As on the module, channel 1's reset also reaches channel 2 (its clock is channel 1's lowest bit)
        Params z = p;
        z.ch[0].reset = ResetOsc; z.ch[0].ratio = 2.5f;
        CHECK (difference (renderNote ([&] { Params t = z; t.ch[0].level = 0.0f; t.ch[1].level = 1.0f; return t; }(), 48, 0.5),
                           renderNote ([&] { Params t = p; t.ch[0].level = 0.0f; t.ch[1].level = 1.0f; return t; }(), 48, 0.5)) > 0.1,
               "resetting channel 1 disturbs channel 2");
        z.clock2 = 1; Params u = p; u.clock2 = 1;
        CHECK (difference (renderNote ([&] { Params t = z; t.ch[0].level = 0.0f; t.ch[1].level = 1.0f; return t; }(), 48, 0.5),
                           renderNote ([&] { Params t = u; t.ch[0].level = 0.0f; t.ch[1].level = 1.0f; return t; }(), 48, 0.5)) < 1.0e-6,
               "with its own clock it does not");
    }
    // Reset Note: every note starts the same way; Off: the counters run on
    {
        auto twice = [] (int reset)
        {
            Params q = plain();
            q.ampMode = AmpEnv; q.voices = 0; q.envAttack = 0.0f; q.envRelease = 0.0f;
            q.ch[0].reset = q.ch[1].reset = reset; q.ch[1].level = 1.0f;
            Player pl (q, 45);
            const auto a = pl.run (q, 0.2);
            pl.e.noteOff (45);
            pl.run (q, 0.2371);
            pl.e.noteOn (45, 1.0f);
            const auto b = pl.run (q, 0.2);
            return difference (std::vector<float> (b.begin() + 2400, b.end()), std::vector<float> (a.begin() + 2400, a.end()));
        };
        CHECK (twice (ResetNote) < 0.02, "Reset Note: both notes the same (%.4f)", twice (ResetNote));
        CHECK (twice (ResetOff) > 0.05, "Reset Off: the wave runs on between notes (%.4f)", twice (ResetOff));
    }
    // Reset Beat and Bar in the tone: a new cycle exactly on the beat (or bar) of the song
    for (int reset : { (int) ResetBeat, (int) ResetBar })
    {
        Params q = p;
        q.ch[0].reset = reset;
        Player pl (q, 24, 1.0f, kSr, true);
        pl.playing = true; pl.bpm = 137.0; pl.bar = 3.0; pl.ppq = 5.2;
        const double every = reset == ResetBeat ? 1.0 : 3.0;
        const double due = (every * std::ceil (pl.ppq / every) - pl.ppq) * 60.0 / pl.bpm;       // seconds
        pl.run (q, due + 0.01);
        const auto s = scope (pl.e, Engine::ScopeStart1, 1000);
        const long at = 1000 - (long) std::llround (0.01 * kSr);
        bool found = false;
        for (long i = at - 2; i <= at + 2; ++i) if (s[(size_t) i] > 0.0f) found = true;
        CHECK (found, "Reset %s in the tone lands on it", reset == ResetBeat ? "Beat" : "Bar");
    }
    std::printf ("reset and direction: forwards, backwards, ping-pong, oscillator; reset by note, beat, bar and oscillator\n");
}

// ------------------------------------------------------------------------------------------------ 4. aliasing

static void testAliasing()
{
    struct Case { const char* name; Params p; int note; double per; double limit[3]; };
    Params first = plain();
    Params bright = plain();
    { const float k[15] = { 0.4f, -0.3f, 0.4f, 0.3f, -0.4f, 0.5f, 0.5f, 0.2f, 0.3f, -0.3f, 0.3f, 0.4f, 0.3f, -0.5f, 0.5f };
      for (int h = 0; h < 15; ++h) bright.harmonic[h] = k[h]; }
    Params both = bright; both.ch[1].level = 1.0f;
    Params torn = first; torn.ch[0].reset = ResetOsc; torn.ch[0].ratio = 2.5f;
    Params turned = first; turned.ch[0].direction = DirPingPong;
    Params sung = bright; sung.resonance = 0.7f; sung.cutoff = 0.7f;
    const std::vector<Case> cases = {
        { "first-load steps C4", first, 60, 1.0, { -58, -75, -85 } },
        { "first-load steps C6", first, 84, 1.0, { -50, -68, -80 } },
        { "bright steps C5", bright, 72, 1.0, { -50, -68, -80 } },
        { "bright steps C7", bright, 96, 1.0, { -36, -52, -68 } },
        { "both channels C6", both, 84, 0.5, { -45, -62, -76 } },
        { "reset 2.5 per cycle C5", torn, 72, 0.5, { -45, -62, -74 } },
        { "ping-pong C6", turned, 84, 0.5, { -50, -68, -80 } },
        { "bright, resonant filter C5", sung, 72, 1.0, { -50, -62, -70 } } };
    std::printf ("aliasing: everything that is not a harmonic, against the harmonics (dB):\n");
    std::printf ("                                    2x      4x      8x\n");
    for (const auto& c : cases)
    {
        double d[3];
        for (int q = 0; q < 3; ++q)
        {
            Params p = c.p;
            p.quality = q;
            d[q] = aliasDb (renderNote (p, c.note, 0.75), hz (c.note) * c.per);
            CHECK (d[q] < c.limit[q], "aliasing, %s at %dx: %.1f dB (limit %.0f)", c.name, Engine::factorFor (q), d[q], c.limit[q]);
        }
        std::printf ("  %-30s %7.1f %7.1f %7.1f\n", c.name, d[0], d[1], d[2]);
    }
}

// ------------------------------------------------------------------------------------------------ 5. drift

static void testDrift()
{
    auto track = [] (const Params& p, double seconds)       // the 16 steps over time, 20 times a second
    {
        Player pl (p, 48);
        std::vector<std::vector<float>> t;
        for (int i = 0; i < (int) (seconds * 20); ++i)
        {
            pl.run (p, 0.05);
            std::vector<float> s;
            for (int k = 0; k < 16; ++k) s.push_back (pl.e.stepValue (k));
            t.push_back (s);
        }
        return t;
    };
    auto movement = [] (const std::vector<std::vector<float>>& t)
    {
        double m = 0.0;
        for (const auto& s : t) for (int k = 0; k < 16; ++k) m = std::max (m, (double) std::fabs (s[(size_t) k] - t[0][(size_t) k]));
        return m;
    };
    Params p = only (0, 0.0f);
    p.driftRate = 1.0f; p.driftAmount = 1.0f; p.driftSpread = 0.0f;
    CHECK (movement (track (p, 2.0)) < 1.0e-6, "no lamp lit: nothing moves");
    p.drifts[0] = true;
    {
        // one knob drifting: from -100 % to +100 % of its travel, once per second
        const auto t = track (p, 4.0);
        float lo = 0.0f, hi = 0.0f;
        for (const auto& s : t) { lo = std::min (lo, s[4]); hi = std::max (hi, s[4]); }
        const float full = 12.0f * 0.33f / 5.0f;
        CHECK (hi > 0.93f * full && hi <= 1.001f * full && lo < -0.93f * full, "Amount 100%%: %.2f to %.2f (full %.2f)", lo, hi, full);
        int up = 0;
        for (size_t i = 1; i < t.size(); ++i) if (t[i - 1][4] < 0.0f && t[i][4] >= 0.0f) ++up;
        CHECK (up >= 3 && up <= 4, "Rate 1 Hz: %d cycles in 4 s", up);
    }
    p.driftAmount = 0.0f;
    CHECK (movement (track (p, 2.0)) < 1.0e-6, "Amount 0: nothing moves");
    // Spread 0: all move together (sine 1 and sine 3 keep their ratio); Spread 1: they do not
    for (float spread : { 0.0f, 1.0f })
    {
        Params q = only (0, 0.0f);
        q.driftRate = 0.7f; q.driftAmount = 0.5f; q.driftSpread = spread;
        q.drifts[0] = q.drifts[2] = true;
        double apart = 0.0;
        for (const auto& s : track (q, 6.0))
        {
            // step 4: +s1 - s3 (both weight 0.33): 0 when they move together
            apart = std::max (apart, (double) std::fabs (s[4]));
        }
        CHECK (spread == 0.0f ? apart < 1.0e-4 : apart > 0.1, "Spread %.0f%%: sine 1 and 3 are at most %.3f apart", spread * 100.0f, apart);
    }
    // Wander stays inside, moves, and has no jumps
    {
        Params q = only (0, 0.0f);
        q.driftRate = 1.0f; q.driftAmount = 1.0f; q.driftSpread = 1.0f; q.driftShape = DriftWander; q.drifts[0] = true;
        const auto t = track (q, 8.0);
        double jump = 0.0;
        for (size_t i = 1; i < t.size(); ++i) jump = std::max (jump, (double) std::fabs (t[i][4] - t[i - 1][4]));
        CHECK (movement (t) > 0.3 && jump < 0.35, "Wander moves (%.2f) without jumps (%.3f in 50 ms)", movement (t), jump);
    }
    std::printf ("drift: only lit knobs move, over their whole travel at 100%%; Spread 0 together, 1 apart\n");
}

// ------------------------------------------------------------------------------------------------ 6. the slow clock

static void testSlowClock()
{
    Params p = allDifferent();
    p.clockMode = ClockSlow; p.toPitch = 0.0f; p.toFilter = 0.0f;
    // Playing: the pattern is at the step the song's place says, at several tempos and from anywhere
    int wrong = 0, looked = 0;
    for (double bpm : { 60.0, 97.3, 120.0, 180.0 })
        for (double from : { 0.0, 7.0, 33.25 })
            for (int length : { 5, 8, kStepSixteenth, 13 })
            {
                Params q = p;
                q.stepLength = length;
                Player pl (q, 48);
                pl.playing = true; pl.bpm = bpm; pl.ppq = from;
                for (int i = 0; i < 40; ++i)
                {
                    pl.run (q, 0.0503);
                    const double x = pl.ppq / kStepBeats[length];
                    if (x - std::floor (x) < 0.02 || x - std::floor (x) > 0.98) continue;       // (too near an edge to tell)
                    ++looked;
                    if (pl.e.patternStepNow (0) != (int) std::floor (x) % 16) ++wrong;
                    if (pl.e.patternStepNow (1) != (int) std::floor (0.5 * x) % 16) ++wrong;     // half speed
                }
            }
    CHECK (looked > 1500 && wrong == 0, "slow clock: %d of %d looks at the wrong step", wrong, looked);

    // Stopped: it runs on at the tempo
    {
        Player pl (p, 48);
        pl.bpm = 120.0;
        std::vector<int> seen;
        for (int i = 0; i < 200; ++i) { pl.run (p, 0.01); if (seen.empty() || seen.back() != pl.e.patternStepNow (0)) seen.push_back (pl.e.patternStepNow (0)); }
        bool order = seen.size() >= 16 && seen.size() <= 18;
        for (size_t i = 1; i < seen.size(); ++i) if (seen[i] != (seen[i - 1] + 1) % 16) order = false;
        CHECK (order, "stopped: 16 sixteenths in 2 s at 120 bpm, in order (%d changes)", (int) seen.size());
    }
    // Directions and resets of the pattern
    {
        auto at = [&] (int dir, int reset, double ratio, double ppq, double bar = 4.0, int length = kStepSixteenth)
        {
            Params q = p;
            q.ch[0].direction = dir; q.ch[0].reset = reset; q.ch[0].ratio = (float) ratio; q.stepLength = length;
            Player pl (q, -1);
            pl.playing = true; pl.ppq = ppq; pl.bar = bar;
            pl.run (q, 0.005);
            return pl.e.patternStepNow (0);
        };
        CHECK (at (DirBackward, ResetOff, 1, 0.80) == 13, "backwards: step 14 after three sixteenths (%d)", at (DirBackward, ResetOff, 1, 0.80) + 1);
        CHECK (at (DirPingPong, ResetOff, 1, 4.05) == 15 && at (DirPingPong, ResetOff, 1, 5.05) == 11, "ping-pong turns after 16");
        CHECK (at (DirForward, ResetBeat, 1, 9.55) == 2, "Reset Beat: the third sixteenth of a beat (%d)", at (DirForward, ResetBeat, 1, 9.55));
        CHECK (at (DirForward, ResetBar, 1, 3.05, 3.0) == 0 && at (DirForward, ResetOff, 1, 3.05, 3.0) == 12, "Reset Bar in 3/4");
        CHECK (at (DirForward, ResetOsc, 4, 1.05) == 0 && at (DirForward, ResetOsc, 4, 0.80) == 3, "Reset Osc at 4 per cycle: every 4 steps");
        CHECK (at (DirOsc, ResetOff, 2, 1.55) == 2, "Direction Osc at 2: up four, down four (%d)", at (DirOsc, ResetOff, 2, 1.55));
    }
    // Reset Note: the pattern starts with the note, also while the song plays, and also for a note a little early
    for (double early : { 0.0, 0.03 })
    {
        Params q = p;
        q.ch[0].reset = ResetNote;
        Player pl (q, -1);
        pl.playing = true; pl.ppq = 1.25 - early;             // a sixteenth begins at 1.25
        pl.run (q, 0.0001);
        pl.e.noteOn (60, 1.0f);
        pl.run (q, (0.12 + early) * 0.5);
        const int a = pl.e.patternStepNow (0);
        pl.run (q, 0.125);
        CHECK (a == 0 && pl.e.patternStepNow (0) == 1, "Reset Note, %.0f ms early: step 1 (%d), then 2 (%d)", early * 500.0, a + 1, pl.e.patternStepNow (0) + 1);
    }
    // Looping back in the song: no step is skipped or doubled at block edges
    {
        Player pl (p, 48);
        pl.playing = true; pl.ppq = 0.0;
        int changes = 0, last = 0;
        for (int i = 0; i < 4000; ++i)
        {
            pl.run (p, 64.0 / kSr);
            if (pl.e.patternStepNow (0) != last) { ++changes; last = pl.e.patternStepNow (0); }
        }
        const int due = (int) std::floor (pl.ppq * 4.0);
        CHECK (changes == due, "%d steps in %d sixteenths", changes, due);
        pl.ppq = 0.26;
        pl.run (p, 0.005);
        CHECK (pl.e.patternStepNow (0) == 1, "after jumping back in the song it follows (%d)", pl.e.patternStepNow (0));
    }
    // To pitch: whole semitones, as the step says; Snap Steps and Scale narrow them
    {
        for (int mode = 0; mode < 3; ++mode)
        {
            Params q = p;
            q.toPitch = 12.0f;
            if (mode == 1) { q.scale = 1; q.key = 0; }
            if (mode == 2) q.snap = pitch::SnapSteps;
            int off = 0, outside = 0;
            for (int s = 0; s < 16; ++s)
            {
                Player pl (q, 60, 1.0f, kSr, true);
                pl.playing = true; pl.bpm = 30.0; pl.ppq = 0.25 * s + 0.01;
                pl.run (q, 0.4);
                const double semis = 12.0 * std::log2 (pl.e.playedHz() / hz (60));
                if (std::fabs (semis - std::round (semis)) > 0.01) ++off;
                const int n = (int) std::lround (semis);
                if (mode == 0 && n != (int) std::lround (12.0 * pl.e.stepValue (s))) ++outside;
                if (mode == 1 && ! ((1 << (((n % 12) + 12) % 12)) & 0b101010110101)) ++outside;
                if (mode == 2 && ! (n % 12 == 0 || std::abs (n) % 12 == 7)) ++outside;
            }
            CHECK (off == 0 && outside == 0, "pattern pitch, %s: %d not on a semitone, %d outside",
                   mode == 0 ? "free" : (mode == 1 ? "C major" : "Steps"), off, outside);
        }
        // the tone itself goes on reading the steps plainly
        Params q = p;
        q.ch[0].direction = DirPingPong; q.ch[0].reset = ResetBeat;
        Player pl (q, 57, 1.0f, kSr, true);
        pl.run (q, 0.6);
        CHECK (std::fabs (cents (cycleHz (pl.e, 0), hz (57))) < 1.0, "slow clock: the tone keeps its pitch, forwards (%.2f Hz)", cycleHz (pl.e, 0));
    }
    // To filter: channel 2's step moves the cutoff
    {
        Params q = p;
        q.cutoff = 0.5f; q.toFilter = 2.0f;
        double bright[16];
        for (int s = 0; s < 16; ++s)
        {
            Player pl (q, 48);
            pl.playing = true; pl.bpm = 30.0; pl.ppq = 0.5 * s + 0.01;         // channel 2 reads at half speed
            pl.run (q, 0.2);
            const auto v = pl.run (q, 0.3);
            bright[s] = maxStep (v) / rms (v);
        }
        Player pl (q, 48);
        pl.run (q, 0.05);
        int hi = 0, lo = 0;
        for (int s = 0; s < 16; ++s) { if (pl.e.stepValue (s) > pl.e.stepValue (hi)) hi = s; if (pl.e.stepValue (s) < pl.e.stepValue (lo)) lo = s; }
        CHECK (bright[hi] > 1.5 * bright[lo], "the highest step is brighter (%.3f) than the lowest (%.3f)", bright[hi], bright[lo]);
    }
    std::printf ("slow clock: %d looks at 4 tempos, 3 places and 4 step lengths, all on the right step; resets, directions, pitch and filter as set\n", looked);
}

// ------------------------------------------------------------------------------------------------ 7. the filter

static void testFilter()
{
    // Full resonance: it sings at the Cutoff, in tune with Keys at 100 %
    for (int note : { 48, 60, 72, 84 })
    {
        Params p = only (0, 0.02f);
        p.resonance = 1.0f; p.filterKeys = 1.0f;
        p.cutoff = std::log (261.6256f / kCutMinHz) / std::log (1000.0f);
        const auto v = renderNote (p, note, 1.0, 1.0);
        const double f = fundamentalHz (v, 0.8 * hz (note), 1.25 * hz (note));
        CHECK (rms (v) > 0.02 && std::fabs (cents (f, hz (note))) < 8.0, "full resonance sings at the note: %.1f Hz for %.1f", f, hz (note));
    }
    // The slope: harmonics far above the cutoff fall 24 dB per octave against the open filter
    {
        Params open = only (0), shut = only (0);
        shut.cutoff = std::log (400.0f / kCutMinHz) / std::log (1000.0f);
        const auto a = renderNote (open, 72, 1.0), b = renderNote (shut, 72, 1.0);
        const double f = hz (72);
        const double at15 = dB (component (b, 15 * f) / component (a, 15 * f)), at1 = dB (component (b, f) / component (a, f));
        const double expected = -80.0 * std::log10 (std::sqrt (1.0 + std::pow (15 * f / 400.0, 2))) + 80.0 * std::log10 (std::sqrt (1.0 + std::pow (f / 400.0, 2)));
        CHECK (std::fabs ((at15 - at1) - expected) < 5.0, "24 dB per octave: harmonic 15 is %.1f dB below harmonic 1 (%.1f expected)", at15 - at1, expected);
    }
    // Open: nearly no filter. The step edges' harmonic 15 is within 2 dB of what the steps hold.
    {
        const auto v = renderNote (only (0), 48, 1.0);
        const double want = dB (1.0 / 15.0), got = dB (component (v, 15 * hz (48)) / component (v, hz (48)));
        CHECK (std::fabs (got - want) < 3.0, "open filter: the stepped edge is all there (harmonic 15 at %.1f dB, %.1f expected)", got, want);
    }
    // The envelope opens it
    {
        Params p = plain();
        p.ampMode = AmpEnv; p.cutoff = 0.3f; p.filterEnv = 5.0f; p.envAttack = 0.0f; p.envDecay = 0.5f; p.envSustain = 0.0f; p.velocity = 0.0f;
        Player pl (p, 48);
        const auto v = pl.run (p, 0.25);
        const std::vector<float> early (v.begin() + 240, v.begin() + 1680), late (v.begin() + 7200, v.begin() + 9600);
        CHECK (maxStep (early) / rms (early) > 2.0 * maxStep (late) / rms (late), "the envelope opens the filter and closes it again");
    }
    std::printf ("filter: sings in tune at full resonance, 24 dB per octave, open at the top, follows the envelope\n");
}

// ------------------------------------------------------------------------------------------------ 8. clicks

// How much there is above 6 kHz. With the filter low nothing of the wave is left there, so what is there is a click.
static double highs (const std::vector<float>& v)
{
    double worst = 0.0;
    const size_t n = 2048;
    for (size_t at = 0; at + n <= v.size(); at += n / 2)
    {
        std::vector<std::complex<double>> a (n);
        for (size_t i = 0; i < n; ++i) a[i] = v[at + i] * (0.5 - 0.5 * std::cos (6.283185307179586 * (double) i / (double) n));
        fft (a);
        double s = 0.0;
        for (size_t k = (size_t) (6000.0 / kSr * n); k < n / 2; ++k) s += std::norm (a[k]);
        worst = std::max (worst, std::sqrt (s) * 2.0 / (double) n);
    }
    return worst;
}

static void testNoClicks()
{
    struct Knob { const char* name; std::function<void (Params&, float)> set; float a, b; };
    const std::vector<Knob> knobs = {
        { "a harmonic",     [] (Params& p, float v) { p.harmonic[0] = v; }, -1.0f, 1.0f },
        { "drift lamps",    [] (Params& p, float v) { for (bool& d : p.drifts) d = v > 0.5f; }, 0.0f, 1.0f },
        { "drift amount",   [] (Params& p, float v) { p.driftAmount = v; for (bool& d : p.drifts) d = true; }, 0.0f, 1.0f },
        { "drift spread",   [] (Params& p, float v) { p.driftSpread = v; for (bool& d : p.drifts) d = true; }, 0.0f, 1.0f },
        { "drift shape",    [] (Params& p, float v) { p.driftShape = v > 0.5f; for (bool& d : p.drifts) d = true; }, 0.0f, 1.0f },
        { "channel 1 level", [] (Params& p, float v) { p.ch[0].level = v; }, 0.0f, 1.0f },
        { "channel 2 level", [] (Params& p, float v) { p.ch[1].level = v; }, 0.0f, 1.0f },
        { "Coarse",         [] (Params& p, float v) { p.coarse = v; }, -12.0f, 12.0f },
        { "Cutoff",         [] (Params& p, float v) { p.cutoff = v; }, 0.1f, 0.3f },
        { "Resonance",      [] (Params& p, float v) { p.resonance = v; }, 0.0f, 0.8f },
        { "filter Env",     [] (Params& p, float v) { p.filterEnv = v; }, -2.0f, 0.0f },
        { "filter Keys",    [] (Params& p, float v) { p.filterKeys = v; }, 0.0f, 1.0f },
        { "Volume",         [] (Params& p, float v) { p.volume = v; }, 0.0f, 0.7f },
        { "clock Note/Slow", [] (Params& p, float v) { p.clockMode = v > 0.5f; p.toFilter = 0.8f; }, 0.0f, 1.0f },
        { "Reset menu",     [] (Params& p, float v) { p.ch[0].reset = v > 0.5f ? ResetOsc : ResetOff; }, 0.0f, 1.0f },
        { "Direction menu", [] (Params& p, float v) { p.ch[0].direction = v > 0.5f ? DirPingPong : DirForward; }, 0.0f, 1.0f },
        { "clock 2",        [] (Params& p, float v) { p.clock2 = v > 0.5f ? 3 : 0; }, 0.0f, 1.0f },
        { "quality",        [] (Params& p, float v) { p.quality = v > 0.5f ? 2 : 0; }, 0.0f, 1.0f } };
    double loudest = -200.0;
    for (const auto& k : knobs)
    {
        Params p = plain();
        p.cutoff = 0.28f; p.ch[1].level = 0.6f; p.driftRate = 0.5f;
        Player pl (p, 45);
        k.set (p, k.a);
        pl.run (p, 0.4);
        std::vector<float> v;
        for (int i = 0; i < 24; ++i)
        {
            k.set (p, i % 2 ? k.a : k.b);                     // the worst automation: from end to end at once
            const auto x = pl.run (p, 0.061);
            v.insert (v.end(), x.begin(), x.end());
        }
        const double h = dB (highs (v) / std::max (0.03, rms (v)));
        loudest = std::max (loudest, h);
        CHECK (finite (v) && h < -55.0, "%s thrown from end to end: %.1f dB of click", k.name, h);
    }
    std::printf ("clicks: every knob and switch thrown from end to end: at most %.1f dB above 6 kHz\n", loudest);

    // The pattern moving the filter up and down does not click either
    Params p = plain();
    p.cutoff = 0.22f; p.clockMode = ClockSlow; p.toPitch = 0.0f; p.toFilter = 1.0f; p.resonance = 0.5f;
    CHECK (dB (highs (renderNote (p, 45, 2.0)) / 0.05) < -50.0, "pattern to filter: %.1f dB", dB (highs (renderNote (p, 45, 2.0)) / 0.05));
}

// ------------------------------------------------------------------------------------------------ 9. voices

static void testVoices()
{
    for (int menu : { 0, 3, 7 })
    {
        Params p;
        p.voices = menu;
        Player pl (p, -1);
        for (int k = 0; k < 9; ++k) pl.e.noteOn (48 + 3 * k, 0.8f);
        auto v = pl.run (p, 0.3);
        const int want = std::min (9, menu + 1);
        CHECK (pl.e.runningVoices() == want, "voices menu %d: %d running, expected %d", menu, pl.e.runningVoices(), want);
        CHECK (finite (v) && peak (v) < 4.0, "voices menu %d: bounded (peak %.2f)", menu, peak (v));
        pl.e.allNotesOff();
        pl.run (p, 6.0);
        CHECK (pl.e.runningVoices() == 0, "voices menu %d: after release %d voices still run", menu, pl.e.runningVoices());
    }
    // stealing: a fifth note on 4 voices fades the oldest out: no click
    {
        Params p = plain();
        p.ampMode = AmpEnv; p.envAttack = 0.1f; p.cutoff = 0.25f;
        Player pl (p, -1);
        for (int k = 0; k < 4; ++k) pl.e.noteOn (40 + 5 * k, 1.0f);
        pl.run (p, 0.5);
        pl.e.noteOn (62, 1.0f);
        const auto after = pl.run (p, 0.3);
        CHECK (dB (highs (after) / rms (after)) < -50.0, "stealing a voice: %.1f dB of click", dB (highs (after) / rms (after)));
        CHECK (pl.e.runningVoices() == 4, "stealing keeps 4 voices (%d)", pl.e.runningVoices());
    }
    // Mono: last note wins; releasing it goes back to the one still held
    {
        Params p = only (0);
        p.ampMode = AmpEnv; p.voices = 0;
        Player pl (p, 57, 1.0f, kSr, true);
        pl.e.noteOn (64, 1.0f);
        pl.run (p, 0.5);
        const double a = cycleHz (pl.e, 0);
        pl.e.noteOff (64);
        pl.run (p, 0.5);
        const double b = cycleHz (pl.e, 0);
        CHECK (std::fabs (cents (a, hz (64))) < 1.0 && std::fabs (cents (b, hz (57))) < 1.0, "mono: %.1f Hz then %.1f Hz", a, b);
        CHECK (pl.e.runningVoices() == 1, "mono: one voice (%d)", pl.e.runningVoices());
    }
    // Glide reaches the note, on the way in between
    {
        Params p = only (0);
        p.voices = 0; p.ampMode = AmpEnv; p.glide = 0.8f;
        Player pl (p, 48);
        pl.run (p, 0.3);
        const double start = pl.e.playedHz();
        pl.e.noteOn (60, 1.0f);
        pl.run (p, 0.1);
        const double mid = pl.e.playedHz();
        pl.run (p, 3.0);
        CHECK (std::fabs (cents (start, hz (48))) < 1.0 && mid > hz (49) && mid < hz (59.5) && std::fabs (cents (pl.e.playedHz(), hz (60))) < 1.0,
               "glide: %.1f, %.1f, %.1f Hz", start, mid, (double) pl.e.playedHz());
    }
    // Drone: sounds with no note, at note 48
    {
        Params p = only (0);
        Player pl (p, -1);
        pl.run (p, 0.3);
        const auto v = pl.run (p, 0.5);
        CHECK (rms (v) > 0.05 && std::fabs (cents (fundamentalHz (v, 90, 200), hz (48))) < 2.0, "drone with no note: rms %.3f", rms (v));
    }
    // Env: silent with no note; velocity changes the loudness by the Velocity amount
    {
        Params p;
        Player pl (p, -1);
        CHECK (peak (pl.run (p, 0.3)) == 0.0, "env with no note: silent");
        for (bool& d : p.drifts) d = false;
        p.velocity = 1.0f;
        const double loud = rms (renderNote (p, 60, 0.5, 0.4, 1.0f)), soft = rms (renderNote (p, 60, 0.5, 0.4, 0.5f));
        CHECK (std::fabs (dB (soft / loud) - dB (0.5)) < 0.3, "velocity 100%%: half velocity is %.1f dB", dB (soft / loud));
        p.velocity = 0.0f;
        const double l2 = rms (renderNote (p, 60, 0.5, 0.4, 1.0f)), s2 = rms (renderNote (p, 60, 0.5, 0.4, 0.2f));
        CHECK (std::fabs (dB (s2 / l2)) < 0.05, "velocity 0%%: same loudness (%.2f dB)", dB (s2 / l2));
    }
    std::printf ("voices: Mono to 8, stealing, glide, Drone, velocity\n");
}

static void testDefaults()
{
    const Params p;
    const auto v = renderNote (p, 60, 1.0, 0.0, 100.0f / 127.0f);
    std::printf ("first load, one note C4: rms %.3f, peak %.2f\n", rms (v), peak (v));
    CHECK (rms (v) > 0.05 && peak (v) < 0.9, "the first-load sound is clear (rms %.3f, peak %.2f)", rms (v), peak (v));
    CHECK (rms (v, 0, (size_t) (0.1 * kSr)) > 0.04, "and starts at once");
    {
        Player pl (p, -1);
        for (int n : { 48, 55, 60, 64 }) pl.e.noteOn (n, 1.0f);
        const auto w = pl.run (p, 1.0);
        CHECK (peak (w) < 1.0, "a four-note chord stays below full scale (%.2f)", peak (w));
        const float lamp = pl.e.takeOutputPeak();
        CHECK (std::fabs (lamp - peak (w)) < 0.001, "the output lamps see the peak (%.3f)", lamp);
        CHECK (pl.e.takeOutputPeak() == 0.0f, "and start again from zero");
    }
    // the slow clock, switched on at first load, is heard at once
    {
        Params q = p;
        q.clockMode = ClockSlow;
        Player pl (q, 48);
        std::vector<int> pitches;
        for (int i = 0; i < 100; ++i) { pl.run (q, 0.02); const int n = (int) std::lround (12.0 * std::log2 (pl.e.playedHz() / 440.0)); if (pitches.empty() || pitches.back() != n) pitches.push_back (n); }
        CHECK (pitches.size() > 8, "Slow at first load plays a pattern (%d changes of pitch in 2 s)", (int) pitches.size());
    }
    Params q = p;
    for (float& h : q.harmonic) h = 0.0f;
    for (bool& d : q.drifts) d = false;
    CHECK (peak (renderNote (q, 60, 0.3)) < 1.0e-6, "all harmonics at 0: silent");
    for (float& h : q.harmonic) h = 1.0f;
    q.ch[0].level = q.ch[1].level = 1.0f; q.resonance = 1.0f; q.voices = 7; q.volume = 1.0f;
    Player pl (q, -1);
    for (int n = 0; n < 8; ++n) pl.e.noteOn (36 + 5 * n, 1.0f);
    const auto w = pl.run (q, 1.0);
    std::printf ("8 notes, everything full: peak %.2f\n", peak (w));
    CHECK (finite (w) && peak (w) < 30.0, "8 notes with everything full: peak %.2f", peak (w));
}

static void testQuality()
{
    Params p;
    double r[3];
    for (int q = 0; q < 3; ++q) { p.quality = q; r[q] = rms (renderNote (p, 57, 0.5)); }
    CHECK (std::fabs (dB (r[0] / r[1])) < 0.5 && std::fabs (dB (r[2] / r[1])) < 0.3,
           "2x, 4x, 8x levels: %.2f, 0, %.2f dB", dB (r[0] / r[1]), dB (r[2] / r[1]));
}

// Every setting at random, 100 times a second, with notes, tempo changes and jumps in the song.
static void testAutomation()
{
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        std::mt19937 g (99u);
        auto u = [&g] (double a, double b) { return (float) std::uniform_real_distribution<double> (a, b) (g); };
        auto pick = [&g] (int n) { return std::uniform_int_distribution<int> (0, n - 1) (g); };
        Params p;
        Player pl (p, 48, 1.0f, rate, true);
        double top = 0.0;
        bool ok = true;
        for (int i = 0; i < 1500; ++i)
        {
            for (float& h : p.harmonic) if (pick (4) == 0) h = u (-1, 1);
            for (bool& d : p.drifts) if (pick (8) == 0) d = pick (2);
            p.driftAmount = u (0, 1); p.driftRate = u (0.005, 5); p.driftSpread = u (0, 1); p.driftShape = pick (2);
            for (auto& c : p.ch) { c.level = u (0, 1); c.ratio = u (0.25, 8); if (pick (10) == 0) { c.reset = pick (5); c.direction = pick (4); } }
            p.clock2 = pick (kNumClocks2); p.coarse = u (-48, 48); p.fine = u (-1, 1); p.snap = pick (3); p.scale = pick (29); p.key = pick (12);
            if (pick (20) == 0) p.clockMode = pick (2);
            p.stepLength = pick (kNumStepLengths); p.toPitch = u (-24, 24); p.toFilter = u (-4, 4);
            p.cutoff = u (0, 1); p.resonance = u (0, 1); p.filterEnv = u (-6, 6); p.filterKeys = u (0, 1);
            p.envAttack = u (0, 0.5); p.envDecay = u (0, 0.6); p.envSustain = u (0, 1); p.envRelease = u (0, 0.6);
            if (pick (30) == 0) p.ampMode = pick (2);
            if (pick (30) == 0) p.voices = pick (8);
            if (pick (60) == 0) p.quality = pick (3);
            p.glide = u (0, 1); p.volume = u (0, 1);
            if (pick (3) == 0) pl.e.noteOn (pick (128), u (0, 1));
            if (pick (3) == 0) pl.e.noteOff (pick (128));
            if (pick (40) == 0) { pl.playing = pick (2); pl.ppq = u (0, 900); pl.bpm = u (20, 400); }
            const auto v = pl.run (p, 0.01);
            ok = ok && finite (v);
            top = std::max (top, peak (v));
        }
        CHECK (ok && top < 40.0, "random automation at %.0f Hz: finite, peak %.1f", rate, top);
        std::printf ("random automation of everything at %.0f Hz: peak %.1f\n", rate, top);
    }
}

// ------------------------------------------------------------------------------------------------ 10. presets

static void testPresets()
{
    using namespace presets;
    for (int i = 0; i < kNumPresets; ++i)
        for (int j = i + 1; j < kNumPresets; ++j)
            CHECK (std::string (name (i)) != name (j), "preset names %d and %d are the same", i, j);
    CHECK (renderNote (get (0), 60, 0.3, 0.0) == renderNote (Params(), 60, 0.3, 0.0), "Init is the first-load sound");

    const Params def;
    const float vel = 100.0f / 127.0f;
    std::printf ("presets (C4, velocity 100; dB against Init, 48 kHz; peak of a four-note chord):\n");
    for (int i = 0; i < kNumPresets; ++i)
    {
        const Params p = get (i);
        CHECK (p.snap == def.snap && p.scale == def.scale && p.key == def.key && p.quality == def.quality,
               "preset %d (%s) touches Pitch Snap, Scale, Key or Quality", i, name (i));
        auto unit = [] (float v) { return v >= 0.0f && v <= 1.0f; };
        bool ok = std::fabs (p.coarse) <= 48 && std::fabs (p.fine) <= 1 && unit (p.driftAmount) && unit (p.driftSpread)
               && p.driftRate >= 0.005f && p.driftRate <= 5.0f && std::fabs (p.toPitch) <= 24 && std::fabs (p.toFilter) <= 4
               && p.stepLength >= 0 && p.stepLength < kNumStepLengths && p.clock2 >= 0 && p.clock2 < kNumClocks2
               && unit (p.cutoff) && unit (p.resonance) && std::fabs (p.filterEnv) <= 6 && unit (p.filterKeys)
               && unit (p.volume) && unit (p.envAttack) && unit (p.envDecay) && unit (p.envSustain) && unit (p.envRelease)
               && unit (p.velocity) && p.voices >= 0 && p.voices <= 7 && unit (p.glide);
        for (float h : p.harmonic) ok = ok && std::fabs (h) <= 1.0f;
        for (const auto& c : p.ch) ok = ok && unit (c.level) && c.reset >= 0 && c.reset <= 4 && c.direction >= 0 && c.direction <= 3 && c.ratio >= 0.25f && c.ratio <= 8.0f;
        CHECK (ok, "preset %d (%s): a setting is out of range", i, name (i));

        const bool drone = p.ampMode == AmpDrone;
        const bool struck = ! drone && p.envSustain < 0.25f;
        const double skip = struck ? 0.0 : 0.6;
        const double len = struck ? 0.3 : (drone ? 12.5 : 2.0);
        double d60 = 0.0;
        for (double rate : { 44100.0, 48000.0, 96000.0 })
            for (int note : { 36, 60, 84 })
            {
                if (rate != 48000.0 && note != 60) continue;
                const auto v = renderNote (p, note, len, skip, vel, rate);
                const auto r = renderNote (init(), note, len, skip, vel, rate);
                const double d = dB (rms (v) / rms (r));
                CHECK (finite (v) && peak (v) < 0.8, "preset %d (%s) at %.0f Hz, note %d: peak %.2f", i, name (i), rate, note, peak (v));
                CHECK (std::fabs (d) < (note == 60 ? 1.5 : 3.0), "preset %d (%s) at %.0f Hz, note %d: %+.1f dB against Init", i, name (i), rate, note, d);
                if (rate == 48000.0 && note == 60) d60 = d;
            }
        Player pl (p, 48, vel);
        for (int n : { 55, 60, 64 }) pl.e.noteOn (n, vel);
        const double chord = peak (pl.run (p, 3.0));
        CHECK (chord < 1.0, "preset %d (%s): a four-note chord peaks at %.2f", i, name (i), chord);
        std::printf ("  %-20s %+5.1f dB, chord peak %.2f\n", name (i), d60, chord);
        CHECK (rms (renderNote (p, 60, 1.0, 0.0, vel)) > 0.03, "preset %d (%s): quiet in the first second", i, name (i));
        CHECK (renderNote (p, 60, 0.3, 0.2) == renderNote (p, 60, 0.3, 0.2), "preset %d is not repeatable", i);
    }
}

// ------------------------------------------------------------------------------------------------ 11. CPU

static double cpuPercent (const Params& p, int notes, bool scopeOn, double seconds = 6.0)
{
    Engine e;
    e.setParams (p);
    e.prepare (48000.0, 512);
    e.setScopeActive (scopeOn);
    for (int k = 0; k < notes; ++k) e.noteOn (40 + 7 * k, 0.9f);
    std::vector<float> buf (512);
    float* ch[1] = { buf.data() };
    for (int b = 0; b < 20; ++b) e.process (ch, 1, 512);
    const int blocks = (int) (seconds * 48000.0 / 512.0);
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b) { e.setParams (p); e.process (ch, 1, 512); }
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    return secs / seconds * 100.0;
}

static void testCpu()
{
    // The heaviest set-up: high notes, everything drifting, both channels reset and turned by their oscillators, the
    // filter resonant and moving, a scale to search.
    Params busy;
    for (bool& d : busy.drifts) d = true;
    busy.driftRate = 5.0f; busy.driftAmount = 1.0f; busy.driftShape = DriftWander;
    for (auto& c : busy.ch) { c.reset = ResetOsc; c.direction = DirOsc; c.ratio = 8.0f; c.level = 1.0f; }
    busy.resonance = 0.95f; busy.filterEnv = 3.0f; busy.scale = 9; busy.glide = 0.5f; busy.voices = 7; busy.coarse = 12.0f;
    std::printf ("cpu (%% of one core, 48 kHz, 512-sample blocks, heaviest set-up):\n");
    std::printf ("  quality   1 voice   4 voices   8 voices   per voice\n");
    double c4at4 = 0.0, c8at4 = 0.0, c8at8 = 0.0;
    for (int q = 0; q < 3; ++q)
    {
        busy.quality = q;
        const double c1 = cpuPercent (busy, 1, false), c4 = cpuPercent (busy, 4, false), c8 = cpuPercent (busy, 8, false);
        std::printf ("  %dx        %5.2f     %5.2f      %5.2f      %5.2f\n", Engine::factorFor (q), c1, c4, c8, c8 / 8.0);
        if (q == 1) { c4at4 = c4; c8at4 = c8; }
        if (q == 2) c8at8 = c8;
    }
    Params first;
    std::printf ("  first-load sound, 4x, 4 voices: %.2f\n", cpuPercent (first, 4, false));
    CHECK (c4at4 < 14.0, "4 voices at 4x cost %.2f%% (limit 14%%)", c4at4);
    CHECK (c8at4 < 25.0, "8 voices at 4x cost %.2f%% (limit 25%%)", c8at4);
    CHECK (c8at8 < 48.0, "8 voices at 8x cost %.2f%% (limit 48%%)", c8at8);
    const double ci = cpuPercent (first, 0, false);
    std::printf ("  no note playing (Env, panel closed): %.2f\n", ci);
    CHECK (ci < 1.0, "no note playing costs %.2f%% (only the smoothing runs)", ci);
    std::printf ("  no note playing, panel open (one voice runs for the scopes): %.2f\n", cpuPercent (first, 0, true));
}

int main()
{
    testPitchRules();
    testSteps();
    testTuning();
    testResetAndDirection();
    testAliasing();
    testDrift();
    testSlowClock();
    testFilter();
    testNoClicks();
    testVoices();
    testDefaults();
    testQuality();
    testAutomation();
    testPresets();
    testCpu();
    std::printf ("engine tests: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
