#include "Parameters.h"
#include <fourarea/Scales.h>

namespace FaParams
{

juce::String percentText (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }

juce::String signedPercentText (float v)
{
    const int p = juce::roundToInt (v * 100.0f);
    return (p > 0 ? "+" : "") + juce::String (p) + "%";
}

juce::String semitoneText (float v)
{
    const bool whole = std::fabs (v - std::round (v)) < 0.005f;
    const juce::String num = whole ? juce::String (juce::roundToInt (v)) : juce::String (v, 2);
    return (v > 0.0049f ? "+" : "") + num + " st";
}

juce::String centText (float semitones)
{
    const int c = juce::roundToInt (semitones * 100.0f);
    return (c > 0 ? "+" : "") + juce::String (c) + " ct";
}

juce::String octaveText (float v)
{
    const float r = std::round (v * 10.0f) / 10.0f;
    if (std::fabs (r) < 0.05f) return "0 oct";
    return (r > 0.0f ? "+" : "") + juce::String (r, 1) + " oct";
}

juce::String ratioText (float v) { return juce::String::fromUTF8 ("\xc3\x97 ") + juce::String (v, 2); }

juce::String rateText (float hz) { return juce::String (hz, hz < 0.0995f ? 3 : 2) + " Hz"; }

juce::String cutoffText (float knob)
{
    const float hz = fourarea::cutoffHz (knob);                   // the engine's own mapping: 30 Hz .. 30 kHz
    return hz < 999.5f ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String (hz * 0.001f, 1) + " kHz";
}

juce::String timeText (float knob)
{
    const float s = 0.001f * std::pow (10000.0f, knob);           // same mapping as the engine: 1 ms .. 10 s
    return s < 1.0f ? juce::String (juce::roundToInt (s * 1000.0f)) + " ms" : juce::String (s, 2) + " s";
}

juce::String glideText (float knob)
{
    if (knob <= 0.0f) return "off";
    const float s = 0.002f * std::pow (1000.0f, knob);            // same mapping as the engine: 2 ms .. 2 s
    return s < 1.0f ? juce::String (juce::roundToInt (s * 1000.0f)) + " ms" : juce::String (s, 2) + " s";
}

juce::String volumeText (float v)
{
    const float g = v * v * 2.0f;                                 // same mapping as the engine
    return g <= 0.00001f ? juce::String ("-inf dB") : juce::String (juce::Decibels::gainToDecibels (g), 1) + " dB";
}

namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    void addRange (Layout& l, const char* id, const juce::String& name, juce::NormalisableRange<float> range, float def,
                   juce::String (*text) (float))
    {
        l.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, std::move (range), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([text] (float v, int) { return text (v); })));
    }
    void addFloat (Layout& l, const char* id, const juce::String& name, float lo, float hi, float def, juce::String (*text) (float))
    {
        addRange (l, id, name, juce::NormalisableRange<float> (lo, hi, 0.0f), def, text);
    }
    void addChoice (Layout& l, const char* id, const juce::String& name, const juce::StringArray& items, int def)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    }
    void addBool (Layout& l, const char* id, const juce::String& name, bool def)
    {
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    }
    juce::NormalisableRange<float> skewed (float lo, float hi, float centre)
    {
        juce::NormalisableRange<float> r (lo, hi, 0.0f);
        r.setSkewForCentre (centre);
        return r;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace fourarea;
    Layout l;
    const Params d;                           // the engine's defaults are the first-load sound

    auto harmonicName = [] (int h) { return h < kNumSines ? "Sine " + juce::String (h + 1) : "Cosine " + juce::String (h - kNumSines + 1); };
    for (int h = 0; h < kNumHarmonics; ++h)
        addFloat (l, harmonic[h], harmonicName (h), -1.0f, 1.0f, d.harmonic[h], signedPercentText);
    for (int h = 0; h < kNumHarmonics; ++h)
        addBool (l, drifts[h], harmonicName (h) + " drifts", d.drifts[h]);
    addFloat  (l, driftAmount, "Drift amount", 0.0f, 1.0f, d.driftAmount, percentText);
    addRange  (l, driftRate, "Drift rate", skewed (0.005f, 5.0f, 0.2f), d.driftRate, rateText);
    addFloat  (l, driftSpread, "Drift spread", 0.0f, 1.0f, d.driftSpread, percentText);
    addChoice (l, driftShape, "Drift shape", { "Sine", "Wander" }, d.driftShape);

    const juce::StringArray resets { "Off", "Note", "Beat", "Bar", "Osc" };
    const juce::StringArray directions { "Forward", "Backward", "Ping-pong", "Osc" };
    addFloat  (l, level1, "Channel 1 level", 0.0f, 1.0f, d.ch[0].level, percentText);
    addChoice (l, reset1, "Channel 1 reset", resets, d.ch[0].reset);
    addChoice (l, direction1, "Channel 1 direction", directions, d.ch[0].direction);
    addRange  (l, ratio1, "Channel 1 ratio", skewed (0.25f, 8.0f, 1.5f), d.ch[0].ratio, ratioText);
    addFloat  (l, level2, "Channel 2 level", 0.0f, 1.0f, d.ch[1].level, percentText);
    addChoice (l, clock2, "Channel 2 clock", { "1/2 of 1", "Same as 1", "3/4 of 1", "2/3 of 1", "1/3 of 1", "1/4 of 1" }, d.clock2);
    addChoice (l, reset2, "Channel 2 reset", resets, d.ch[1].reset);
    addChoice (l, direction2, "Channel 2 direction", directions, d.ch[1].direction);
    addRange  (l, ratio2, "Channel 2 ratio", skewed (0.25f, 8.0f, 1.5f), d.ch[1].ratio, ratioText);

    addFloat  (l, coarse, "Coarse", -48.0f, 48.0f, d.coarse, semitoneText);
    addFloat  (l, fine, "Fine", -1.0f, 1.0f, d.fine, centText);
    addChoice (l, pitchSnap, "Pitch Snap", { "Off", "Semitones", "Steps" }, d.snap);
    juce::StringArray scaleNames { "Off" };
    for (int i = 0; i < scales::kNumScales; ++i)
        scaleNames.add (scales::kScales[i].name);
    addChoice (l, pitchScale, "Pitch Scale", scaleNames, d.scale);
    addChoice (l, pitchKey, "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, d.key);

    addChoice (l, clockMode, "Clock", { "Note", "Slow" }, d.clockMode);
    addChoice (l, stepLength, "Each step", { "4 bars", "2 bars", "1 bar", "1/2", "1/4 dot", "1/4", "1/8 dot", "1/4 trip", "1/8",
                                             "1/16 dot", "1/8 trip", "1/16", "1/16 trip", "1/32" }, d.stepLength);
    addFloat  (l, toPitch, "Pattern to pitch", -24.0f, 24.0f, d.toPitch, semitoneText);
    addFloat  (l, toFilter, "Pattern to filter", -4.0f, 4.0f, d.toFilter, octaveText);

    addFloat  (l, cutoff, "Cutoff", 0.0f, 1.0f, d.cutoff, cutoffText);
    addFloat  (l, resonance, "Resonance", 0.0f, 1.0f, d.resonance, percentText);
    addFloat  (l, filterEnv, "Filter envelope", -6.0f, 6.0f, d.filterEnv, octaveText);
    addFloat  (l, filterKeys, "Filter keys", 0.0f, 1.0f, d.filterKeys, percentText);

    addFloat  (l, envAttack,  "Attack",  0.0f, 1.0f, d.envAttack, timeText);
    addFloat  (l, envDecay,   "Decay",   0.0f, 1.0f, d.envDecay, timeText);
    addFloat  (l, envSustain, "Sustain", 0.0f, 1.0f, d.envSustain, percentText);
    addFloat  (l, envRelease, "Release", 0.0f, 1.0f, d.envRelease, timeText);
    addFloat  (l, velocity, "Velocity", 0.0f, 1.0f, d.velocity, percentText);
    addChoice (l, ampMode, "Amp", { "Env", "Drone" }, d.ampMode);

    addChoice (l, voices, "Voices", { "Mono", "2", "3", "4", "5", "6", "7", "8" }, d.voices);
    addFloat  (l, glide, "Glide", 0.0f, 1.0f, d.glide, glideText);
    addFloat  (l, volume, "Volume", 0.0f, 1.0f, d.volume, volumeText);
    addChoice (l, quality, "Quality", { "2x", "4x", "8x" }, d.quality);

    return l;
}

} // namespace FaParams
