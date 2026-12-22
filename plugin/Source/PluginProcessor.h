// The plugin wrapper. It talks to Logic, reads the control values, the MIDI and Logic's tempo and place and passes them
// to the engine. It contains no sound-making code.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <fourarea/Engine.h>
#include <fourarea/Presets.h>
#include "Parameters.h"

class FourareaAudioProcessor : public juce::AudioProcessor
{
public:
    FourareaAudioProcessor();
    ~FourareaAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }   // the longest Release

    // Programs = the Preset menu: 0 is "Init" (every control at its default), then the factory presets (engine Presets.h).
    // A preset never changes Pitch Snap, Scale, Key or Quality.
    int getNumPrograms() override { return fourarea::presets::kNumPresets; }
    int getCurrentProgram() override { return programIndex.load(); }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int i) override { return fourarea::presets::name (juce::jlimit (0, getNumPrograms() - 1, i)); }
    void changeProgramName (int, const juce::String&) override {}
    // The Preset menu entry chosen last (saved with the project), or -1 for a project saved before presets ("Custom").
    int shownPreset() const { return presetShown.load(); }

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }
    fourarea::Params readParams() const;                              // what the engine is given
    fourarea::Engine& getEngine() { return engine; }
    void setScopeActive (bool on) { engine.setScopeActive (on); }     // the panel is open: record the scopes

    // The panel's zoom (saved with the project). Index into kZooms.
    static constexpr int kNumZooms = 5;
    static constexpr float kZooms[kNumZooms] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
    static constexpr int kDefaultZoom = 1;
    int getZoom() const { return zoom.load(); }
    void setZoom (int z) { zoom = juce::jlimit (0, kNumZooms - 1, z); }

private:
    void handleMidi (const juce::MidiMessage&);
    void applyParams (const fourarea::Params&);        // sets every control a preset sets

    juce::AudioProcessorValueTreeState apvts;
    fourarea::Engine engine;
    std::atomic<int> zoom { kDefaultZoom };
    std::atomic<int> programIndex { 0 }, presetShown { 0 };

    // Fast access to the current control values (audio thread), in the order of the control list.
    using Value = std::atomic<float>*;
    Value harmonic[fourarea::kNumHarmonics] {}, drifts[fourarea::kNumHarmonics] {};
    Value driftAmount {}, driftRate {}, driftSpread {}, driftShape {};
    Value level[2] {}, reset[2] {}, direction[2] {}, ratio[2] {}, clock2 {};
    Value coarse {}, fine {}, snap {}, scale {}, key {};
    Value clockMode {}, stepLength {}, toPitch {}, toFilter {};
    Value cutoff {}, resonance {}, filterEnv {}, filterKeys {};
    Value envA {}, envD {}, envS {}, envR {}, velocity {}, ampMode {};
    Value voices {}, glide {}, volume {}, quality {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FourareaAudioProcessor)
};
