#include "PluginProcessor.h"
#include "PluginEditor.h"

FourareaAudioProcessor::FourareaAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", FaParams::createLayout())
{
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    namespace id = FaParams;
    for (int h = 0; h < fourarea::kNumHarmonics; ++h) { harmonic[h] = p (id::harmonic[h]); drifts[h] = p (id::drifts[h]); }
    driftAmount = p (id::driftAmount); driftRate = p (id::driftRate); driftSpread = p (id::driftSpread); driftShape = p (id::driftShape);
    level[0] = p (id::level1); reset[0] = p (id::reset1); direction[0] = p (id::direction1); ratio[0] = p (id::ratio1);
    level[1] = p (id::level2); reset[1] = p (id::reset2); direction[1] = p (id::direction2); ratio[1] = p (id::ratio2);
    clock2 = p (id::clock2);
    coarse = p (id::coarse); fine = p (id::fine); snap = p (id::pitchSnap); scale = p (id::pitchScale); key = p (id::pitchKey);
    clockMode = p (id::clockMode); stepLength = p (id::stepLength); toPitch = p (id::toPitch); toFilter = p (id::toFilter);
    cutoff = p (id::cutoff); resonance = p (id::resonance); filterEnv = p (id::filterEnv); filterKeys = p (id::filterKeys);
    envA = p (id::envAttack); envD = p (id::envDecay); envS = p (id::envSustain); envR = p (id::envRelease);
    velocity = p (id::velocity); ampMode = p (id::ampMode);
    voices = p (id::voices); glide = p (id::glide); volume = p (id::volume); quality = p (id::quality);
}

fourarea::Params FourareaAudioProcessor::readParams() const
{
    auto f = [] (const std::atomic<float>* a) { return a->load (std::memory_order_relaxed); };
    auto i = [] (const std::atomic<float>* a) { return juce::roundToInt (a->load (std::memory_order_relaxed)); };

    fourarea::Params P;
    for (int h = 0; h < fourarea::kNumHarmonics; ++h) { P.harmonic[h] = f (harmonic[h]); P.drifts[h] = f (drifts[h]) > 0.5f; }
    P.driftAmount = f (driftAmount); P.driftRate = f (driftRate); P.driftSpread = f (driftSpread); P.driftShape = i (driftShape);
    for (int c = 0; c < 2; ++c)
    {
        P.ch[c].level = f (level[c]); P.ch[c].reset = i (reset[c]);
        P.ch[c].direction = i (direction[c]); P.ch[c].ratio = f (ratio[c]);
    }
    P.clock2 = i (clock2);
    P.coarse = f (coarse); P.fine = f (fine); P.snap = i (snap); P.scale = i (scale); P.key = i (key);
    P.clockMode = i (clockMode); P.stepLength = i (stepLength); P.toPitch = f (toPitch); P.toFilter = f (toFilter);
    P.cutoff = f (cutoff); P.resonance = f (resonance); P.filterEnv = f (filterEnv); P.filterKeys = f (filterKeys);
    P.envAttack = f (envA); P.envDecay = f (envD); P.envSustain = f (envS); P.envRelease = f (envR);
    P.velocity = f (velocity); P.ampMode = i (ampMode);
    P.voices = i (voices); P.glide = f (glide); P.volume = f (volume); P.quality = i (quality);
    return P;
}

namespace
{
    // The four controls a preset leaves alone: the player's own pitch and quality set-up.
    bool isPlayersSetting (const juce::String& id)
    {
        return id == FaParams::pitchSnap || id == FaParams::pitchScale || id == FaParams::pitchKey || id == FaParams::quality;
    }
}

void FourareaAudioProcessor::applyParams (const fourarea::Params& P)
{
    namespace id = FaParams;
    auto set = [this] (const char* name, float value)
    {
        jassert (! isPlayersSetting (name));
        if (auto* p = apvts.getParameter (name))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
    };
    auto choice = [&set] (const char* name, int value) { set (name, (float) value); };
    auto flag = [&set] (const char* name, bool value) { set (name, value ? 1.0f : 0.0f); };

    for (int h = 0; h < fourarea::kNumHarmonics; ++h) { set (id::harmonic[h], P.harmonic[h]); flag (id::drifts[h], P.drifts[h]); }
    set (id::driftAmount, P.driftAmount);  set (id::driftRate, P.driftRate);
    set (id::driftSpread, P.driftSpread);  choice (id::driftShape, P.driftShape);
    set (id::level1, P.ch[0].level);       choice (id::reset1, P.ch[0].reset);
    choice (id::direction1, P.ch[0].direction); set (id::ratio1, P.ch[0].ratio);
    set (id::level2, P.ch[1].level);       choice (id::clock2, P.clock2);
    choice (id::reset2, P.ch[1].reset);    choice (id::direction2, P.ch[1].direction);
    set (id::ratio2, P.ch[1].ratio);
    set (id::coarse, P.coarse);            set (id::fine, P.fine);
    choice (id::clockMode, P.clockMode);   choice (id::stepLength, P.stepLength);
    set (id::toPitch, P.toPitch);          set (id::toFilter, P.toFilter);
    set (id::cutoff, P.cutoff);            set (id::resonance, P.resonance);
    set (id::filterEnv, P.filterEnv);      set (id::filterKeys, P.filterKeys);
    set (id::envAttack, P.envAttack);      set (id::envDecay, P.envDecay);
    set (id::envSustain, P.envSustain);    set (id::envRelease, P.envRelease);
    set (id::velocity, P.velocity);        choice (id::ampMode, P.ampMode);
    choice (id::voices, P.voices);         set (id::glide, P.glide);
    set (id::volume, P.volume);
}

void FourareaAudioProcessor::setCurrentProgram (int index)
{
    index = juce::jlimit (0, getNumPrograms() - 1, index);
    if (index == 0)
    {
        // "Init": every control back to its default, except the player's own pitch and quality set-up.
        for (auto* base : getParameters())
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base))
                if (! isPlayersSetting (p->paramID))
                    p->setValueNotifyingHost (p->getDefaultValue());
    }
    else
        applyParams (fourarea::presets::get (index));
    programIndex = index;
    presetShown = index;
}

void FourareaAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParams (readParams());
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (juce::roundToInt (engine.latencySamples()));
}

bool FourareaAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void FourareaAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())                          engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())                    engine.noteOff (m.getNoteNumber());
    else if (m.isPitchWheel())                 engine.pitchBend ((float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f);
    else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
}

void FourareaAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    engine.setParams (readParams());

    auto out = getBusBuffer (buffer, false, 0);
    const int numCh = out.getNumChannels();
    const int n = buffer.getNumSamples();
    if (numCh == 0 || n == 0) { midi.clear(); return; }

    {
        // Logic's tempo and place, for the slow clock and for Reset on beats and bars
        double bpm = 120.0, ppq = 0.0, barStart = 0.0, beatsPerBar = 4.0;
        bool playing = false;
        if (auto* ph = getPlayHead())
            if (const auto place = ph->getPosition())
            {
                bpm = place->getBpm().orFallback (120.0);
                if (const auto sig = place->getTimeSignature())
                    if (sig->numerator > 0 && sig->denominator > 0) beatsPerBar = 4.0 * sig->numerator / sig->denominator;
                if (const auto q = place->getPpqPosition())
                {
                    ppq = *q;
                    playing = place->getIsPlaying();
                    barStart = place->getPpqPositionOfLastBarStart().orFallback (beatsPerBar * std::floor (ppq / beatsPerBar));
                }
            }
        engine.setTransport (bpm, playing, ppq, barStart, beatsPerBar);
    }

    float* chans[2] = { out.getWritePointer (0), out.getWritePointer (numCh > 1 ? 1 : 0) };
    const int useCh = numCh > 1 ? 2 : 1;

    // Render up to each MIDI event, then apply it, so notes start exactly where they are in the bar.
    auto render = [&] (int from, int to)
    {
        float* seg[2] = { chans[0] + from, chans[1] + from };
        engine.process (seg, useCh, to - from);
    };
    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, n, meta.samplePosition);
        if (at > pos) { render (pos, at); pos = at; }
        handleMidi (meta.getMessage());
    }
    if (pos < n) render (pos, n);
    for (int c = 2; c < numCh; ++c)
        out.clear (c, 0, n);
    midi.clear();
}

juce::AudioProcessorEditor* FourareaAudioProcessor::createEditor()
{
    return new FourareaAudioProcessorEditor (*this);
}

void FourareaAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    if (presetShown.load() >= 0)
        state.setProperty ("preset", presetShown.load(), nullptr);       // which Preset menu entry was chosen last
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void FourareaAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto tree = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (tree);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            // A saved state with no "preset" entry: the menu then shows "Custom".
            const int shown = tree.hasProperty ("preset") ? juce::jlimit (0, getNumPrograms() - 1, (int) tree["preset"]) : -1;
            presetShown = shown;
            programIndex = juce::jmax (0, shown);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new FourareaAudioProcessor();
}
