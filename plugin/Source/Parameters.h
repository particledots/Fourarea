// Every control of Fourarea, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists are fixed from the first build (0.1.0) and must never
// change. Saved projects and automation refer to them. FourareaCheck keeps a copy of the list and fails if it differs.
// If something must be added one day, add it at the END with ParameterID version 2.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <fourarea/Params.h>

namespace FaParams
{
    // The 15 harmonics (sine 1..7, cosine 1..8) and their drift lamps
    inline constexpr const char* harmonic[fourarea::kNumHarmonics] = { "s1", "s2", "s3", "s4", "s5", "s6", "s7",
                                                                       "c1", "c2", "c3", "c4", "c5", "c6", "c7", "c8" };
    inline constexpr const char* drifts[fourarea::kNumHarmonics] = {
        "driftS1", "driftS2", "driftS3", "driftS4", "driftS5", "driftS6", "driftS7",
        "driftC1", "driftC2", "driftC3", "driftC4", "driftC5", "driftC6", "driftC7", "driftC8" };
    // Drift
    inline constexpr const char* driftAmount = "driftAmount";
    inline constexpr const char* driftRate   = "driftRate";
    inline constexpr const char* driftSpread = "driftSpread";
    inline constexpr const char* driftShape  = "driftShape";
    // The two channels
    inline constexpr const char* level1      = "level1";
    inline constexpr const char* reset1      = "reset1";
    inline constexpr const char* direction1  = "direction1";
    inline constexpr const char* ratio1      = "ratio1";
    inline constexpr const char* level2      = "level2";
    inline constexpr const char* clock2      = "clock2";
    inline constexpr const char* reset2      = "reset2";
    inline constexpr const char* direction2  = "direction2";
    inline constexpr const char* ratio2      = "ratio2";
    // Pitch
    inline constexpr const char* coarse      = "coarse";
    inline constexpr const char* fine        = "fine";
    inline constexpr const char* pitchSnap   = "pitchSnap";
    inline constexpr const char* pitchScale  = "pitchScale";
    inline constexpr const char* pitchKey    = "pitchKey";
    // Clock and pattern
    inline constexpr const char* clockMode   = "clockMode";
    inline constexpr const char* stepLength  = "stepLength";
    inline constexpr const char* toPitch     = "toPitch";
    inline constexpr const char* toFilter    = "toFilter";
    // Filter
    inline constexpr const char* cutoff      = "cutoff";
    inline constexpr const char* resonance   = "resonance";
    inline constexpr const char* filterEnv   = "filterEnv";
    inline constexpr const char* filterKeys  = "filterKeys";
    // Envelope
    inline constexpr const char* envAttack   = "envAttack";
    inline constexpr const char* envDecay    = "envDecay";
    inline constexpr const char* envSustain  = "envSustain";
    inline constexpr const char* envRelease  = "envRelease";
    inline constexpr const char* velocity    = "velocity";
    inline constexpr const char* ampMode     = "ampMode";
    // Playing
    inline constexpr const char* voices      = "voices";
    inline constexpr const char* glide       = "glide";
    inline constexpr const char* volume      = "volume";
    inline constexpr const char* quality     = "quality";

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // How values are written, in Logic and on the panel.
    juce::String percentText (float v);
    juce::String signedPercentText (float v);
    juce::String semitoneText (float v);
    juce::String centText (float semitones);
    juce::String octaveText (float v);
    juce::String ratioText (float v);
    juce::String rateText (float hz);          // drift
    juce::String cutoffText (float knob);
    juce::String timeText (float knob);        // envelope times
    juce::String glideText (float knob);
    juce::String volumeText (float v);
}
