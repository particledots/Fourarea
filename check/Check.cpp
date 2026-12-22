// FourareaCheck: runs the plugin layer without a host.
//
//   1. The list of controls is exactly the stored one (golden/layout-0.1.0.txt: ids, order, version, ranges, defaults,
//      menu lists). From 0.1.0 on nothing may be renamed, reordered, re-ranged or removed; new controls only at the end.
//   2. Saved projects: this version's state comes back exactly (with the zoom), and a project saved by every earlier
//      version (golden/state-<version>.xml, written once by that version) loads with every control as it was saved.
//      (The comparison with a frozen copy of an earlier engine begins with the first version that changes the engine.)
//   3. The programs (Preset menu): Init sets every control to its default, each factory preset sets exactly what the
//      engine's Presets.h says; none touches Pitch Snap, Scale, Key or Quality; the chosen preset is saved with the
//      project.
//   4. Quality 2x / 4x / 8x: every setting is audible at the same loudness; changing it while playing does not click;
//      the first load makes a clear sound on the first note.
//   5. MIDI and Logic's tempo through the plugin: notes start where they are in the block; pitch bend arrives; the slow
//      pattern is on the step that Logic's place says, while playing and after a jump; it runs on while stopped.
//   6. The panel: opens at every zoom with the right window size; "FOURAREA" fits between its ornaments at every zoom
//      (measured in the drawn pixels); every text fits, none touches another or a control; no controls overlap; every
//      menu entry and switch label fits; the right things are dimmed; the drift lamps, the step lamps, the flow lines,
//      the scopes and the menus work; the panel stops recording when it closes.
//   7. Drawing: the fixed artwork is a stored picture; the live update costs much less than drawing the whole panel.
//   8. Heavy random automation through the plugin stays finite and bounded.
//   9. CPU of the whole plugin layer.
//
// The build workflow runs it on every push and fails if any check fails. "--snapshot <folder>" writes panel pictures.

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include <fourarea/Presets.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <vector>

using namespace fourarea;

static int checks = 0, failures = 0;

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

static constexpr int kShippedControls = 66;                   // 0.1.0
static const char* const kVersions[] = { "0.1.0" };           // every version whose saved state is stored in golden/
static constexpr int kGoldenPreset = 5;                       // the preset chosen in state-0.1.0.xml (then every control moved)

static std::vector<juce::RangedAudioParameter*> allParams (FourareaAudioProcessor& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base))
            v.push_back (p);
    return v;
}

static float realValue (juce::RangedAudioParameter* p) { return p->convertFrom0to1 (p->getValue()); }
static void setReal (juce::RangedAudioParameter* p, float v) { p->setValueNotifyingHost (p->convertTo0to1 (v)); }
static juce::RangedAudioParameter* param (FourareaAudioProcessor& proc, const char* id)
{
    return dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
}
static void set (FourareaAudioProcessor& proc, const char* id, float v) { setReal (param (proc, id), v); }

// ------------------------------------------------------------------------------------------------ 1. the control list

static juce::StringArray dumpLayout (FourareaAudioProcessor& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 4) << ".." << juce::String (r.end, 4) << " step " << juce::String (r.interval, 4)
             << " skew " << juce::String (r.skew, 4)
             << " | default " << juce::String (p->convertFrom0to1 (p->getDefaultValue()), 4);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) line << " | switch";
        lines.add (line);
    }
    return lines;
}

static void testControlList (FourareaAudioProcessor& proc, const juce::File& goldenDir)
{
    const auto now = dumpLayout (proc);
    juce::StringArray old;
    old.addLines (goldenDir.getChildFile ("layout-0.1.0.txt").loadFileAsString());
    old.removeEmptyStrings();
    CHECK (old.size() == kShippedControls, "reference list has %d controls", old.size());
    CHECK (now.size() >= old.size(), "control count %d is smaller than the shipped %d", now.size(), old.size());
    int same = 0;
    for (int i = 0; i < old.size() && i < now.size(); ++i)
    {
        if (old[i] == now[i]) ++same;
        else std::printf ("control %d differs:\n   shipped: %s\n   now:     %s\n", i, old[i].toRawUTF8(), now[i].toRawUTF8());
    }
    CHECK (same == old.size(), "%d of %d controls identical to 0.1.0 (ids, order, version, range, default, menus)", same, old.size());
    for (int i = old.size(); i < now.size(); ++i)
        CHECK (now[i].contains (" v2 "), "control added after 0.1.0 must be version 2: %s", now[i].toRawUTF8());
    // ids: no hyphens, spaces or accents
    for (auto* p : allParams (proc))
        CHECK (p->paramID.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"), "id %s", p->paramID.toRawUTF8());
    std::printf ("control list: %d controls, first %d identical to 0.1.0\n", now.size(), same);
}

// Written once per version (an existing file is never replaced): the control list of 0.1.0, and a saved state in the
// shape this version writes, a preset chosen and then every control at a random value.
static void writeGolden (const juce::File& goldenDir)
{
    goldenDir.createDirectory();
    const auto list = goldenDir.getChildFile ("layout-0.1.0.txt");
    if (! list.existsAsFile() && juce::String (JucePlugin_VersionString) == "0.1.0")
    {
        FourareaAudioProcessor proc;
        list.replaceWithText (dumpLayout (proc).joinIntoString ("\n") + "\n", false, false, "\n");
        std::printf ("wrote %s\n", list.getFullPathName().toRawUTF8());
    }
    const auto f = goldenDir.getChildFile (juce::String ("state-") + JucePlugin_VersionString + ".xml");
    if (f.existsAsFile()) { std::printf ("%s exists: not replaced\n", f.getFullPathName().toRawUTF8()); return; }
    FourareaAudioProcessor proc;
    proc.setCurrentProgram (kGoldenPreset);
    std::mt19937 g (2026u);
    for (auto* p : allParams (proc))
        p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
    proc.setZoom (3);
    juce::MemoryBlock block;
    proc.getStateInformation (block);
    if (auto xml = juce::AudioProcessor::getXmlFromBinary (block.getData(), (int) block.getSize()))
    {
        xml->writeTo (f);
        std::printf ("wrote %s\n", f.getFullPathName().toRawUTF8());
    }
}

// ------------------------------------------------------------------------------------------------ 2. saved projects

static void compareAll (FourareaAudioProcessor& a, FourareaAudioProcessor& b, const char* what)
{
    auto pa = allParams (a), pb = allParams (b);
    CHECK (pa.size() == pb.size(), "%s: control count", what);
    int different = 0;
    for (size_t i = 0; i < pa.size() && i < pb.size(); ++i)
        if (std::fabs (realValue (pa[i]) - realValue (pb[i])) > 1.0e-4f)
        {
            ++different;
            std::printf ("  %s: %s is %g, expected %g\n", what, pa[i]->paramID.toRawUTF8(), realValue (pb[i]), realValue (pa[i]));
        }
    CHECK (different == 0, "%s: %d controls changed", what, different);
}

static void testSavedProjects (const juce::File& goldenDir)
{
    // This version: every control random, a zoom chosen
    {
        FourareaAudioProcessor a;
        std::mt19937 g (31u);
        for (auto* p : allParams (a)) p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        a.setZoom (4);
        juce::MemoryBlock block;
        a.getStateInformation (block);
        FourareaAudioProcessor b;
        b.setStateInformation (block.getData(), (int) block.getSize());
        compareAll (a, b, "project saved by this version");
        CHECK (b.getZoom() == 4, "zoom saved with the project (%d)", b.getZoom());
    }
    // Every earlier version: its stored state file, loaded control by control
    for (const char* version : kVersions)
    {
        const auto f = goldenDir.getChildFile (juce::String ("state-") + version + ".xml");
        auto xml = juce::XmlDocument::parse (f);
        CHECK (xml != nullptr, "stored state of %s exists (%s)", version, f.getFullPathName().toRawUTF8());
        if (xml == nullptr) continue;
        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (*xml, block);
        FourareaAudioProcessor loaded;
        loaded.setStateInformation (block.getData(), (int) block.getSize());
        int checked = 0, wrong = 0;
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
        {
            auto* p = param (loaded, e->getStringAttribute ("id").toRawUTF8());
            if (p == nullptr) { ++wrong; std::printf ("  %s: control %s is gone\n", version, e->getStringAttribute ("id").toRawUTF8()); continue; }
            ++checked;
            const float want = (float) e->getDoubleAttribute ("value");
            if (std::fabs (realValue (p) - want) > 1.0e-4f) { ++wrong; std::printf ("  %s: %s is %g, saved %g\n", version, p->paramID.toRawUTF8(), realValue (p), want); }
        }
        CHECK (checked >= kShippedControls && wrong == 0, "project saved by %s: %d controls restored, %d wrong", version, checked, wrong);
        CHECK (loaded.getZoom() == (xml->hasAttribute ("zoom") ? xml->getIntAttribute ("zoom") : FourareaAudioProcessor::kDefaultZoom), "%s: zoom", version);
        // the Preset menu shows the preset that was chosen
        CHECK (loaded.shownPreset() == kGoldenPreset, "%s: the Preset menu shows %d (%d)", version, kGoldenPreset, loaded.shownPreset());
        std::printf ("saved project of %s: %d controls restored exactly\n", version, checked);
    }
    // A fresh instance plays at 4x and opens at 100 %
    FourareaAudioProcessor fresh;
    CHECK (fresh.readParams().quality == 1 && Engine::factorFor (fresh.readParams().quality) == 4, "default Quality is 4x");
    CHECK (fresh.getZoom() == FourareaAudioProcessor::kDefaultZoom && FourareaAudioProcessor::kZooms[fresh.getZoom()] == 1.0f, "default zoom 100%%");
}

// ------------------------------------------------------------------------------------------------ 3. Init

static bool sameSettings (const Params& a, const Params& b)
{
    auto near = [] (float x, float y) { return std::fabs (x - y) < 1.0e-4f; };    // (stored as 0..1, so a rounding apart)
    bool same = near (a.driftAmount, b.driftAmount) && std::fabs (a.driftRate - b.driftRate) < 1.0e-3f && near (a.driftSpread, b.driftSpread)
        && a.driftShape == b.driftShape && a.clock2 == b.clock2 && std::fabs (a.coarse - b.coarse) < 1.0e-3f && near (a.fine, b.fine)
        && a.snap == b.snap && a.scale == b.scale && a.key == b.key && a.clockMode == b.clockMode && a.stepLength == b.stepLength
        && std::fabs (a.toPitch - b.toPitch) < 1.0e-3f && near (a.toFilter, b.toFilter) && near (a.cutoff, b.cutoff)
        && near (a.resonance, b.resonance) && near (a.filterEnv, b.filterEnv) && near (a.filterKeys, b.filterKeys)
        && near (a.envAttack, b.envAttack) && near (a.envDecay, b.envDecay) && near (a.envSustain, b.envSustain)
        && near (a.envRelease, b.envRelease) && near (a.velocity, b.velocity) && a.ampMode == b.ampMode && a.voices == b.voices
        && near (a.glide, b.glide) && near (a.volume, b.volume) && a.quality == b.quality;
    for (int h = 0; h < kNumHarmonics; ++h) same = same && near (a.harmonic[h], b.harmonic[h]) && a.drifts[h] == b.drifts[h];
    for (int c = 0; c < 2; ++c)
        same = same && near (a.ch[c].level, b.ch[c].level) && a.ch[c].reset == b.ch[c].reset && a.ch[c].direction == b.ch[c].direction
            && std::fabs (a.ch[c].ratio - b.ch[c].ratio) < 1.0e-3f;
    return same;
}

static void testInit()
{
    FourareaAudioProcessor proc;
    CHECK (sameSettings (Params(), proc.readParams()), "the control defaults are the engine's first-load settings");
    CHECK (proc.getProgramName (0) == "Init", "the first program is Init");
    std::mt19937 g (100u);
    for (auto* p : allParams (proc)) p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
    for (auto* p : allParams (proc)) p->setValueNotifyingHost (p->getDefaultValue());
    CHECK (sameSettings (Params(), proc.readParams()), "every control returns to its default (double-click)");
}

// Each factory preset sets exactly the engine's preset values (as stored by the controls) and leaves the player's
// Pitch Snap, Scale, Key and Quality alone, whatever they were.
static void testPresets()
{
    FourareaAudioProcessor fresh;
    CHECK (fresh.getNumPrograms() == presets::kNumPresets && fresh.getCurrentProgram() == 0 && fresh.shownPreset() == 0,
           "%d programs, Init chosen at first", fresh.getNumPrograms());
    int wrongNames = 0, wrong = 0;
    for (int i = 0; i < presets::kNumPresets; ++i)
    {
        if (fresh.getProgramName (i) != presets::name (i)) ++wrongNames;
        FourareaAudioProcessor proc;
        std::mt19937 g (200u + (unsigned) i);
        for (auto* p : allParams (proc)) p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        const Params before = proc.readParams();
        proc.setCurrentProgram (i);
        const Params got = proc.readParams();
        Params want = presets::get (i);
        const bool kept = got.snap == before.snap && got.scale == before.scale && got.key == before.key && got.quality == before.quality;
        want.snap = got.snap; want.scale = got.scale; want.key = got.key; want.quality = got.quality;
        const bool same = sameSettings (want, got);
        if (! same || ! kept || proc.getCurrentProgram() != i || proc.shownPreset() != i)
            if (++wrong < 5) std::printf ("  preset %d (%s): values %s, Snap/Scale/Key/Quality %s\n", i, presets::name (i),
                                          same ? "right" : "WRONG", kept ? "kept" : "CHANGED");
    }
    CHECK (wrongNames == 0, "%d program names differ from the presets", wrongNames);
    CHECK (wrong == 0, "%d presets set the wrong values or touch Snap / Scale / Key / Quality", wrong);

    // the chosen preset, and an edit made afterwards, are saved with the project
    FourareaAudioProcessor a;
    a.setCurrentProgram (4);
    set (a, "coarse", 5.0f);
    juce::MemoryBlock block;
    a.getStateInformation (block);
    FourareaAudioProcessor b;
    b.setStateInformation (block.getData(), (int) block.getSize());
    CHECK (b.shownPreset() == 4 && b.getCurrentProgram() == 4, "the chosen preset is saved with the project (%d)", b.shownPreset());
    CHECK (std::fabs (realValue (param (b, "coarse")) - 5.0f) < 1.0e-3f, "an edit after choosing a preset is kept");
    std::printf ("presets: %d programs (Init + %d), each sets its values, none touches Snap / Scale / Key / Quality, saved with the project\n",
                 presets::kNumPresets, presets::kNumPresets - 1);
}

// ------------------------------------------------------------------------------------------------ audio helpers

// A play head like Logic's: a tempo, playing or not, and the place in beats (moved on by the runner).
struct FakePlayHead : public juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0, bar = 4.0;
    bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setIsPlaying (playing);
        p.setPpqPosition (ppq);
        p.setPpqPositionOfLastBarStart (bar * std::floor (ppq / bar + 1.0e-9));
        p.setTimeSignature (TimeSignature { (int) bar, 4 });
        return p;
    }
};

struct Runner
{
    FourareaAudioProcessor proc;
    FakePlayHead head;
    double rate;
    int block;
    int channels = 2;
    juce::AudioBuffer<float> buffer { 2, 1 };
    juce::MidiBuffer midi;
    std::vector<float> out;

    explicit Runner (double sr = 48000.0, int blockSize = 256) : rate (sr), block (blockSize)
    {
        proc.setPlayHead (&head);
        proc.setRateAndBufferSizeDetails (sr, blockSize);
        proc.prepareToPlay (sr, blockSize);
        channels = std::max (proc.getTotalNumInputChannels(), proc.getTotalNumOutputChannels());
        buffer.setSize (channels, blockSize);
    }
    ~Runner() { proc.setPlayHead (nullptr); }
    void noteOn (int note, int sample = 0, int vel = 100) { midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) vel), sample); }
    void noteOff (int note, int sample = 0) { midi.addEvent (juce::MidiMessage::noteOff (1, note), sample); }
    void run (int blocks)
    {
        for (int b = 0; b < blocks; ++b)
        {
            buffer.clear();
            proc.processBlock (buffer, midi);
            midi.clear();
            if (head.playing) head.ppq += (double) block / rate * head.bpm / 60.0;
            const float* l = buffer.getReadPointer (0);
            out.insert (out.end(), l, l + block);
        }
    }
};

static double rmsOf (const std::vector<float>& v, size_t from, size_t to)
{
    double a = 0.0;
    for (size_t i = from; i < to && i < v.size(); ++i) a += (double) v[i] * v[i];
    return std::sqrt (a / (double) std::max<size_t> (1, to - from));
}
static double maxStepOf (const std::vector<float>& v, size_t from, size_t to)
{
    double m = 0.0;
    for (size_t i = from + 1; i < to && i < v.size(); ++i) m = std::max (m, (double) std::fabs (v[i] - v[i - 1]));
    return m;
}
static bool finiteAndBounded (const std::vector<float>& v, double limit, double& maxAbs)
{
    maxAbs = 0.0;
    for (float x : v) { if (! std::isfinite (x)) return false; maxAbs = std::max (maxAbs, (double) std::fabs (x)); }
    return maxAbs < limit;
}

// ------------------------------------------------------------------------------------------------ 4. quality

static void setBusy (FourareaAudioProcessor& proc)
{
    set (proc, "s6", 0.4f);
    set (proc, "c5", -0.3f);
    set (proc, "reset1", 4.0f);
    set (proc, "ratio1", 2.5f);
    set (proc, "resonance", 0.4f);
    set (proc, "driftAmount", 0.0f);
    set (proc, "ampMode", 1.0f);          // Drone: steady
}

static void testQuality()
{
    double level[3] = {};
    for (int q = 0; q < 3; ++q)
    {
        Runner r;
        setBusy (r.proc);
        set (r.proc, "quality", (float) q);
        r.noteOn (48);
        r.run (200);
        level[q] = rmsOf (r.out, 4000, r.out.size());
        double mx;
        CHECK (finiteAndBounded (r.out, 4.0, mx), "quality %d: finite and bounded (max %g)", q, mx);
        CHECK (level[q] > 0.01, "quality %d: sound (%g)", q, level[q]);
    }
    for (int q : { 0, 2 })
    {
        const double dB = 20.0 * std::log10 (level[q] / level[1]);
        CHECK (std::fabs (dB) < 1.5, "quality %d is %+.2f dB from 4x", q, dB);
        std::printf ("quality %s level vs 4x: %+.2f dB\n", q == 0 ? "2x" : "8x", dB);
    }
    // Changing the quality while a note sounds: no click, the sound comes back at the same level
    Runner ref;
    setBusy (ref.proc);
    ref.noteOn (45);
    ref.run (300);
    Runner r;
    setBusy (r.proc);
    r.noteOn (45);
    r.run (20);
    for (int q : { 1, 0, 2, 1, 2, 0, 1, 0, 2, 2, 0, 1 })
    {
        set (r.proc, "quality", (float) q);
        r.run (24);
    }
    double mx;
    CHECK (finiteAndBounded (r.out, 4.0, mx), "quality changes: finite and bounded (%g)", mx);
    const double stepRef = maxStepOf (ref.out, 2000, ref.out.size()), stepSw = maxStepOf (r.out, 2000, r.out.size());
    CHECK (stepSw < 1.5 * stepRef + 0.01, "quality changes: biggest step %.4f vs %.4f steady", stepSw, stepRef);
    std::printf ("quality changes while playing: biggest step %.4f (steady %.4f)\n", stepSw, stepRef);

    // The first load makes a clear sound with one note
    Runner first;
    first.noteOn (60);
    first.run (100);
    const double lv = rmsOf (first.out, 4000, first.out.size());
    std::printf ("first load, one note C4 at velocity 100: %.1f dB RMS\n", 20.0 * std::log10 (lv));
    CHECK (lv > 0.03, "first load makes a clear sound (rms %.4f)", lv);
}

// ------------------------------------------------------------------------------------------------ 5. MIDI and Logic's tempo

static void testMidiAndTempo()
{
    // A note starts exactly where it is in the block
    {
        Runner r (48000.0, 512);
        set (r.proc, "envAttack", 0.0f);
        r.noteOn (60, 300);
        r.run (3);
        const double before = rmsOf (r.out, 0, 300), after = rmsOf (r.out, 300, 1200);
        CHECK (before < 1.0e-6 && after > 0.005, "a note at sample 300: silent before (%g), sounding after (%g)", before, after);
    }
    // Pitch bend: +-2 semitones
    for (int v : { 0, 16383 })
    {
        Runner r;
        r.midi.addEvent (juce::MidiMessage::pitchWheel (1, v), 0);
        r.noteOn (57, 1);
        r.run (60);
        const double want = 220.0 * std::pow (2.0, (v == 0 ? -2.0 : 2.0) / 12.0);
        CHECK (std::fabs (r.proc.getEngine().playedHz() - want) < 0.1, "bend %d plays %.2f Hz (%.2f)", v, (double) r.proc.getEngine().playedHz(), want);
    }
    // Output mono or stereo, no input
    {
        FourareaAudioProcessor p;
        CHECK (p.getTotalNumInputChannels() == 0, "no audio input");
        auto layout = p.getBusesLayout();
        layout.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
        CHECK (p.checkBusesLayoutSupported (layout), "mono output");
        layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
        CHECK (p.checkBusesLayoutSupported (layout), "stereo output");
    }
    // The slow clock follows Logic's place, at two tempos and in 3/4, and after a jump back
    int looked = 0, wrong = 0;
    for (double bpm : { 90.0, 133.0 })
        for (double bar : { 4.0, 3.0 })
        {
            Runner r;
            set (r.proc, "clockMode", 1.0f);
            set (r.proc, "reset1", 3.0f);          // Bar
            r.head.bpm = bpm; r.head.bar = bar; r.head.playing = true; r.head.ppq = 6.0;
            r.noteOn (48);
            for (int i = 0; i < 300; ++i)
            {
                if (i == 200) r.head.ppq = 1.0;
                r.run (3);
                const double inBar = r.head.ppq - bar * std::floor (r.head.ppq / bar), x = inBar * 4.0;
                if (x - std::floor (x) < 0.03 || x - std::floor (x) > 0.97) continue;
                ++looked;
                if (r.proc.getEngine().patternStepNow (0) != (int) std::floor (x) % 16) ++wrong;
            }
        }
    CHECK (looked > 1000 && wrong == 0, "the slow pattern: %d of %d looks at the wrong step", wrong, looked);
    // Stopped, the pattern runs on at the tempo
    {
        Runner r;
        set (r.proc, "clockMode", 1.0f);
        r.noteOn (48);
        int changes = 0, last = 0;
        for (int i = 0; i < 188; ++i) { r.run (1); const int s = r.proc.getEngine().patternStepNow (0); if (s != last) ++changes; last = s; }
        CHECK (changes >= 7 && changes <= 9, "stopped at 120 bpm: %d steps in a second (8)", changes);
    }
    std::printf ("midi and tempo: notes sample accurate, bend, the slow pattern on Logic's bar (%d looks, 2 tempos, 4/4 and 3/4)\n", looked);
}

// ------------------------------------------------------------------------------------------------ 6. panel

static void collect (juce::Component& c, std::vector<juce::Component*>& out)
{
    out.push_back (&c);
    for (auto* child : c.getChildren()) collect (*child, out);
}

static std::vector<juce::Component*> controlsOf (FourareaPanel& panel)
{
    std::vector<juce::Component*> controls;
    for (auto* c : panel.getChildren())
        if (c != &panel.getBackdrop())
            controls.push_back (c);
    return controls;
}

// Texts: on the panel, none touching another, none on a control. Returns how many texts there are.
static int checkTexts (FourareaPanel& panel, const char* what)
{
    using namespace FaStyle;
    const auto boxes = panel.textBoxes();
    int outside = 0, touching = 0, onControl = 0;
    auto show = [] (const juce::Rectangle<float>& r) { return r.toString(); };
    for (size_t i = 0; i < boxes.size(); ++i)
    {
        const auto& b = boxes[i];
        if (b.getX() < 4.0f || b.getRight() > (float) panelW - 4.0f || b.getY() < 0.0f || b.getBottom() > (float) panelH) ++outside;
        for (size_t j = i + 1; j < boxes.size(); ++j)
            if (b.reduced (0.3f).intersects (boxes[j].reduced (0.3f)))
                if (++touching < 8) std::printf ("  %s: texts touch: %s and %s\n", what, show (b).toRawUTF8(), show (boxes[j]).toRawUTF8());
        for (auto* c : controlsOf (panel))
        {
            const auto r = c->getBounds().toFloat();
            bool hit;
            if (dynamic_cast<FaKnob*> (c) != nullptr)
            {
                const auto m = r.getCentre();
                const float ring = r.getWidth() * 0.5f - 2.0f;
                const auto near = b.getConstrainedPoint (m);
                hit = near.getDistanceFrom (m) < ring - 0.5f;
            }
            else
                hit = b.reduced (0.3f).intersects (r.reduced (1.0f));
            if (hit && ++onControl < 8)
                std::printf ("  %s: text %s lies on control %s %s\n", what, show (b).toRawUTF8(), c->getName().toRawUTF8(), c->getBounds().toString().toRawUTF8());
        }
    }
    CHECK (outside == 0 && touching == 0 && onControl == 0, "%s: %d texts: %d off the panel, %d pairs touching, %d on a control",
           what, (int) boxes.size(), outside, touching, onControl);
    return (int) boxes.size();
}

static void testPanel()
{
    using namespace FaStyle;
    const float w = titleWidth();
    CHECK (w > 60.0f && w <= titleRight - titleLeft, "title width %.1f fits the title area (%.0f)", w, titleRight - titleLeft);
    std::printf ("title \"FOURAREA\": %.1f of %.0f panel units\n", w, titleRight - titleLeft);

    // Every zoom: window size, and the title in the drawn pixels
    for (int z = 0; z < FourareaAudioProcessor::kNumZooms; ++z)
    {
        FourareaAudioProcessor proc;
        proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        const float s = FourareaAudioProcessor::kZooms[z];
        CHECK (ed->getWidth() == juce::roundToInt (panelW * s) && ed->getHeight() == juce::roundToInt (panelH * s),
               "zoom %.0f%%: window %d x %d", s * 100.0f, ed->getWidth(), ed->getHeight());
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        CHECK (img.isValid() && img.getWidth() == ed->getWidth(), "zoom %.0f%%: the panel draws", s * 100.0f);
        int spill = 0, inside = 0;
        for (int y = (int) (10 * s); y < (int) (40 * s); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * s); x < (int) (titleRight * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++inside;
            for (int x = (int) std::ceil ((ornamentLeftEnd + 4.5f) * s); x < (int) ((titleLeft - 0.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * s); x < (int) ((ornamentRightStart - 4.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
        }
        CHECK (inside > 60 && spill == 0, "zoom %.0f%%: title drawn inside its ornaments (%d lit pixels inside, %d outside)", s * 100.0f, inside, spill);
    }

    FourareaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
    auto* ed = dynamic_cast<FourareaAudioProcessorEditor*> (edBase.get());
    if (ed == nullptr) { CHECK (false, "the panel opens"); return; }
    auto& panel = ed->getPanel();
    CHECK (panel.getBackdrop().getCachedComponentImage() != nullptr, "the panel's fixed artwork is stored as a picture");
    const int texts = checkTexts (panel, "first load");

    // Controls: inside the panel, not overlapping, labels and menu entries fit
    std::vector<juce::Component*> all;
    collect (panel, all);
    int menus = 0, tooWide = 0, switches = 0, notFit = 0, outside = 0, overlapping = 0;
    const auto controls = controlsOf (panel);
    for (auto* c : controls)
    {
        if (c->getX() < 0 || c->getY() < 0 || c->getRight() > panelW || c->getBottom() > panelH) ++outside;
        if (auto* cb = dynamic_cast<juce::ComboBox*> (c))
        {
            ++menus;
            const float room = FaLookAndFeel::menuTextRoom (*cb);
            for (int i = 0; i < cb->getNumItems(); ++i)
            {
                const float t = widthOf (cb->getItemText (i), menuFont());
                if (t > room && ++tooWide < 4) std::printf ("  menu text too wide: %s (%.1f of %.1f)\n", cb->getItemText (i).toRawUTF8(), t, room);
            }
        }
        if (auto* sg = dynamic_cast<FaSegments*> (c))
        {
            ++switches;
            if (! sg->labelsFit() && ++notFit < 4) std::printf ("  switch labels do not fit: %s\n", sg->getLabels().joinIntoString (",").toRawUTF8());
        }
    }
    for (size_t i = 0; i < controls.size(); ++i)
        for (size_t j = i + 1; j < controls.size(); ++j)
            if (controls[i]->getBounds().intersects (controls[j]->getBounds()))
                if (++overlapping < 6) std::printf ("  controls overlap: %s (%s) and %s (%s)\n",
                    controls[i]->getName().toRawUTF8(), controls[i]->getBounds().toString().toRawUTF8(),
                    controls[j]->getName().toRawUTF8(), controls[j]->getBounds().toString().toRawUTF8());
    CHECK (outside == 0, "%d controls outside the panel", outside);
    CHECK (overlapping == 0, "%d pairs of controls overlap", overlapping);
    CHECK (tooWide == 0, "%d menu entries too wide (of %d menus)", tooWide, menus);
    CHECK (notFit == 0, "%d switches whose labels do not fit (of %d)", notFit, switches);
    std::printf ("panel: %d texts and %d controls, none touching or overlapping; %d menus and %d switches whose texts all fit\n",
                 texts, (int) controls.size(), menus, switches);

    // Every control of the list is on the panel
    int missing = 0;
    for (auto* p : allParams (proc))
    {
        const juce::String id = p->paramID;
        bool found = panel.findControl (id) != nullptr;
        if (! found && ++missing < 5) std::printf ("  not on the panel: %s\n", id.toRawUTF8());
    }
    CHECK (missing == 0, "%d controls not on the panel", missing);
    // At first load these are dimmed
    auto dimmedNow = [&]
    {
        juce::StringArray d;
        for (auto* c : controlsOf (panel)) if (FaStyle::dimOf (*c) < 0.99f) d.add (c->getName());
        d.sort (false);
        return d.joinIntoString (" ");
    };
    CHECK (dimmedNow() == "Each step Key ratio1 ratio2 toFilter toPitch", "dimmed at first load: %s", dimmedNow().toRawUTF8());
    {
        auto& pm = panel.getPresetMenu();
        CHECK (pm.isEnabled() && pm.getNumItems() == presets::kNumPresets && pm.getText() == "Init",
               "Preset menu: %d entries, shows %s", pm.getNumItems(), pm.getText().toRawUTF8());
    }
    auto lit = [&] (const char* id) { return FaStyle::dimOf (*panel.findControl (id)) > 0.99f; };

    auto value = [&] (const char* id) { return juce::roundToInt (realValue (param (proc, id))); };

    // The drift lamps: a click switches; with none lit, or no Amount, Drift is dimmed
    if (auto* l = dynamic_cast<FaLamp*> (panel.findControl ("driftS1")))
    {
        l->click();
        CHECK (value ("driftS1") == 1 && l->isLit() && proc.readParams().drifts[0], "a click lights a drift lamp");
        l->click();
        CHECK (value ("driftS1") == 0 && ! l->isLit(), "a second click puts it out");
    }
    else CHECK (false, "the drift lamps exist");
    for (const char* id : FaParams::drifts) set (proc, id, 0.0f);
    panel.tickNow();
    CHECK (! lit ("driftAmount") && ! lit ("driftRate") && lit ("driftS1"), "no lamp lit: Drift is dimmed, the lamps are not");
    set (proc, "driftC3", 1.0f);
    panel.tickNow();
    CHECK (lit ("driftAmount") && lit ("driftRate") && lit ("driftSpread"), "one lamp lit: Drift works");
    set (proc, "driftAmount", 0.0f);
    panel.tickNow();
    CHECK (lit ("driftAmount") && ! lit ("driftRate") && ! lit ("driftC3"), "Amount 0: the rest of Drift and the lamps dim");
    set (proc, "driftAmount", 0.25f);

    // Slow clock: its controls wake, its flow lines and step lamps appear
    CHECK (panel.shownText ("lineSlowSteps").isEmpty() && panel.shownText ("lineToPitch").isEmpty() && panel.shownText ("lineToFilter").isEmpty()
           && panel.shownText ("stepLamps").isEmpty() && panel.shownText ("lineClock2") == "on" && panel.shownText ("lineEnvOut") == "on",
           "Note clock: no pattern lines, no step lamps; channel 1 clocks channel 2");
    set (proc, "clockMode", 1.0f);
    panel.tickNow();
    CHECK (lit ("stepLength"), "Slow wakes Each step");
    CHECK (lit ("toPitch") && lit ("toFilter") && panel.shownText ("lineSlowSteps") == "on" && panel.shownText ("lineToPitch") == "on"
           && panel.shownText ("lineToFilter") == "on" && panel.shownText ("stepLamps").isNotEmpty(), "Slow: the pattern's knobs, lines and lamps");
    set (proc, "toPitch", 0.0f);
    panel.tickNow();
    CHECK (panel.shownText ("lineToPitch").isEmpty() && ! lit ("reset1") && ! lit ("direction1") && lit ("reset2"),
           "To pitch 0: its line goes, channel 1's Reset and Direction dim");
    set (proc, "toPitch", 12.0f);
    set (proc, "clockMode", 0.0f);

    // Osc wakes a channel's Ratio; a silent channel 2 dims its menus; another clock takes the line away
    set (proc, "reset1", 4.0f);
    set (proc, "direction2", 3.0f);
    panel.tickNow();
    CHECK (lit ("ratio1") && lit ("ratio2"), "Osc wakes Ratio");
    set (proc, "reset1", 0.0f);
    set (proc, "direction2", 0.0f);
    set (proc, "level2", 0.0f);
    panel.tickNow();
    CHECK (! lit ("ratio1") && ! lit ("reset2") && ! lit ("direction2") && ! lit ("clock2"), "channel 2 at level 0: its menus dim");
    set (proc, "level2", 0.55f);
    set (proc, "clock2", 2.0f);
    panel.tickNow();
    CHECK (panel.shownText ("lineClock2").isEmpty() && lit ("clock2"), "channel 2 on its own clock: no line from channel 1");
    set (proc, "clock2", 0.0f);
    set (proc, "pitchScale", 3.0f);
    panel.tickNow();
    CHECK (lit ("pitchKey"), "a scale wakes Key");
    set (proc, "pitchScale", 0.0f);

    set (proc, "ampMode", 1.0f);
    panel.tickNow();
    CHECK (! lit ("envAttack") && ! lit ("velocity") && ! lit ("voices") && panel.shownText ("lineEnvOut").isEmpty(),
           "Drone dims the envelope, Velocity and Voices, and takes their line away");
    set (proc, "ampMode", 0.0f);
    panel.tickNow();
    CHECK (lit ("envAttack") && lit ("voices") && panel.shownText ("lineEnvOut") == "on", "Env lights them again");

    // Values on the panel follow the controls
    set (proc, "coarse", 7.0f);
    set (proc, "pitchSnap", 0.0f);
    {
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer m;
        proc.prepareToPlay (48000.0, 512);
        for (int i = 0; i < 20; ++i) { b.clear(); proc.processBlock (b, m); }
    }
    panel.tickNow();
    CHECK (panel.shownText ("coarse") == "+7 st", "Coarse shows +7 st (%s)", panel.shownText ("coarse").toRawUTF8());
    // The longest values still fit: every knob at each end
    for (const float end : { 0.0f, 1.0f })
    {
        for (auto* p : allParams (proc))
            if (dynamic_cast<juce::AudioParameterFloat*> (p) != nullptr) p->setValueNotifyingHost (end);
        panel.tickNow();
        checkTexts (panel, end > 0.5f ? "every knob at maximum" : "every knob at minimum");
    }
    for (const float v : { -47.3f, 23.7f })
    {
        set (proc, "coarse", v);
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer m;
        for (int i = 0; i < 40; ++i) { b.clear(); proc.processBlock (b, m); }
        panel.tickNow();
        checkTexts (panel, "Coarse with decimals");
    }

    // Choosing a preset from the menu applies it; the menu follows a preset chosen in Logic; and with every preset the
    // texts still fit
    {
        auto& pm = panel.getPresetMenu();
        pm.setSelectedId (2, juce::sendNotificationSync);          // Slow Steps
        CHECK (proc.getCurrentProgram() == 1 && value ("clockMode") == 1 && value ("direction1") == DirPingPong,
               "choosing Slow Steps in the Preset menu applies it (%d)", proc.getCurrentProgram());
        proc.setCurrentProgram (12);
        panel.tickNow();
        CHECK (pm.getText() == presets::name (12), "the Preset menu follows a preset chosen in Logic (%s)", pm.getText().toRawUTF8());
        proc.setCurrentProgram (9);
        panel.tickNow();
        CHECK (! lit ("envAttack") && ! lit ("voices"), "Slow Weather (Drone) dims the envelope and Voices");
        for (int i = 0; i < presets::kNumPresets; ++i)
        {
            proc.setCurrentProgram (i);
            panel.tickNow();
            checkTexts (panel, presets::name (i));
        }
        proc.setCurrentProgram (0);
        panel.tickNow();
    }

    // The scopes while playing: they show the channels' waves and hold still
    for (int preset : { 0, 5, 6, 11 })
    {
        Runner r (48000.0, 512);
        r.proc.setCurrentProgram (preset);
        set (r.proc, "driftAmount", 0.0f);
        std::unique_ptr<juce::AudioProcessorEditor> open (r.proc.createEditor());
        auto& pn = dynamic_cast<FourareaAudioProcessorEditor*> (open.get())->getPanel();
        auto play = [&] (int ticks) { for (int i = 0; i < ticks; ++i) { r.run (3); pn.tickNow(); } };
        r.noteOn (57);
        play (30);
        for (int v = 0; v < 3; ++v)
        {
            const auto before = pn.scopeLine (v);
            play (1);
            const auto& now = pn.scopeLine (v);
            double d = 0.0, size = 0.0;
            for (size_t i = 0; i < now.size(); ++i) { d += std::fabs (now[i] - before[i]); size = std::max (size, (double) std::fabs (now[i])); }
            CHECK (size > 0.5 && size < 1.2, "%s, scope %d shows a wave (%.2f)", presets::name (preset), v, size);
            if (preset != 11 || v != 2)       // (Two Clocks' mix repeats only every fourth cycle)
                CHECK (d / (double) now.size() < 0.08, "%s, scope %d holds still (%.3f)", presets::name (preset), v, d / (double) now.size());
        }
        if (preset == 0)
        {
            // the picture of channel 1 is the 16 steps, twice
            const auto& line = pn.scopeLine (0);
            auto& e = r.proc.getEngine();
            float top = 0.2f;
            for (int k = 0; k < 16; ++k) top = std::max (top, std::fabs (e.stepValue (k)));
            int off = 0;
            for (int k = 0; k < 32; ++k)
                if (std::fabs (line[(size_t) (((float) k + 0.6f) / 32.0f * (float) (line.size() - 1))] - e.stepValue (k % 16) / top) > 0.05f) ++off;
            CHECK (off == 0, "channel 1's scope shows the 16 steps in order, twice (%d of 32 off)", off);
        }
    }

    // Quality menu
    juce::ComboBox* quality = nullptr;
    for (auto* c : controls) if (auto* cb = dynamic_cast<juce::ComboBox*> (c)) if (cb->getName() == "Quality") quality = cb;
    set (proc, "quality", 1.0f);
    CHECK (quality != nullptr && quality->getNumItems() == 3 && quality->getItemText (2) == "8x heavy", "Quality menu: 2x, 4x, 8x heavy");

    // The closed menus say what is chosen in words
    set (proc, "quality", 2.0f);
    panel.tickNow();
    CHECK (quality != nullptr && quality->getText() == "8x heavy", "closed Quality menu reads %s", quality->getText().toRawUTF8());
    set (proc, "quality", 1.0f);
    panel.tickNow();
    for (auto* c : controls)
        if (auto* cb = dynamic_cast<juce::ComboBox*> (c))
            if (cb->getName() == "Scale")
            {
                CHECK (cb->getText() == "Scale Off", "closed Scale menu reads %s", cb->getText().toRawUTF8());
                set (proc, "pitchScale", 1.0f);
                panel.tickNow();
                CHECK (cb->getText() != "Scale Off" && cb->getText().isNotEmpty(), "and follows the scale (%s)", cb->getText().toRawUTF8());
                set (proc, "pitchScale", 0.0f);
                panel.tickNow();
                CHECK (cb->getText() == "Scale Off", "and back (%s)", cb->getText().toRawUTF8());
            }

    // Zoom menu
    auto& zoom = panel.getZoomMenu();
    CHECK (zoom.getNumItems() == 5 && zoom.getItemText (1) == "ZOOM 100%", "Zoom menu: %d entries", zoom.getNumItems());
    zoom.setSelectedId (4, juce::sendNotificationSync);
    CHECK (proc.getZoom() == 3 && ed->getWidth() == juce::roundToInt (panelW * 1.5f), "choosing Zoom 150%% resizes the window (%d)", ed->getWidth());

    // The panel records the scopes only while it is open: with no note, one voice runs for the scopes; closed, none
    {
        Runner r;
        std::unique_ptr<juce::AudioProcessorEditor> open (r.proc.createEditor());
        r.run (10);
        CHECK (r.proc.getEngine().runningVoices() == 1, "panel open, no note: one voice runs for the scopes (%d)", r.proc.getEngine().runningVoices());
        CHECK (rmsOf (r.out, 0, r.out.size()) < 1.0e-6, "... silently");
        open.reset();
        r.run (10);
        CHECK (r.proc.getEngine().runningVoices() == 0, "panel closed, no note: nothing runs (%d)", r.proc.getEngine().runningVoices());
    }
}

// ------------------------------------------------------------------------------------------------ 7. drawing cost

// What is timed as "the live update" is exactly what the timer asks to have redrawn while notes are playing: the
// steps and the scopes, plus any lamp or value that changed since the tick before.
static void testDrawingCost()
{
    for (const int z : { 1, 4 })
    {
        Runner r (48000.0, 512);
        auto& proc = r.proc;
        proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
        auto* ed = dynamic_cast<FourareaAudioProcessorEditor*> (edBase.get());
        if (ed == nullptr) { CHECK (false, "the panel opens"); return; }
        const float s = FourareaAudioProcessor::kZooms[z];
        auto& panel = ed->getPanel();
        for (int note : { 48, 55, 60, 64 })
            r.noteOn (note);
        r.run (40);
        panel.tickNow();
        r.run (3);                      // about a thirtieth of a second later
        panel.tickNow();
        const auto areas = panel.lastTickAreas();
        const int all = panel.liveAreas().size();
        CHECK (areas.size() >= 4 && areas.size() <= 12 && areas.size() < all,
               "zoom %.0f%%: a tick while playing redraws the scopes and little else (%d of %d live parts)", s * 100.0f, areas.size(), all);

        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::RectangleList<int> live;
        for (const auto& a : areas)
            live.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i)
            {
                juce::Graphics g (img);
                if (liveOnly) g.reduceClipRegion (live);
                ed->paintEntireComponent (g, true);
            }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        auto& backdrop = panel.getBackdrop();
        backdrop.setBufferedToImage (false);
        timeIt (false, 3);
        const double whole = timeIt (false, 20);
        backdrop.setBufferedToImage (true);
        timeIt (true, 3);
        const double tick = timeIt (true, 60);
        std::printf ("drawing at zoom %.0f%%: live update %.2f ms (%d parts), whole panel every time %.2f ms\n",
                     s * 100.0f, tick, areas.size(), whole);
        CHECK (tick < 0.6 * whole, "zoom %.0f%%: the live update (%.2f ms) is much lighter than drawing the whole panel (%.2f ms)", s * 100.0f, tick, whole);
        CHECK (tick < 6.0, "zoom %.0f%%: the live update takes %.2f ms (limit 6 ms; 30 updates a second)", s * 100.0f, tick);
    }
}

// ------------------------------------------------------------------------------------------------ 8. automation

static void testAutomation()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        Runner r (rate, 512);
        std::mt19937 g (77u + (unsigned) rate);
        r.head.playing = true;
        auto ps = allParams (r.proc);
        for (int b = 0; b < 400; ++b)
        {
            for (auto* p : ps)
                if (std::uniform_int_distribution<int> (0, 5) (g) == 0)
                    p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
            if (b % 7 == 0) r.noteOn (36 + std::uniform_int_distribution<int> (0, 48) (g), 100);
            if (b % 11 == 0) r.noteOff (36 + std::uniform_int_distribution<int> (0, 48) (g), 200);
            if (b % 50 == 0) r.head.ppq = std::uniform_real_distribution<double> (-4.0, 400.0) (g);
            if (b % 37 == 0) r.proc.setCurrentProgram ((b / 37) % presets::kNumPresets);
            r.run (1);
        }
        double mx;
        CHECK (finiteAndBounded (r.out, 20.0, mx), "automation at %.0f Hz: finite, max %g", rate, mx);
        std::printf ("heavy automation through the plugin, every control, %.0f Hz: max output %.2f\n", rate, mx);
    }
    // A block larger than the one announced, and an empty block
    {
        Runner r (48000.0, 64);
        juce::AudioBuffer<float> big (2, 4000);
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 10);
        big.clear();
        r.proc.processBlock (big, m);
        juce::AudioBuffer<float> none (2, 0);
        r.proc.processBlock (none, m);
        CHECK (big.getMagnitude (0, 0, 4000) > 0.01f && std::isfinite (big.getSample (0, 3999)), "an over-long block plays");
    }
}

// ------------------------------------------------------------------------------------------------ 9. CPU

static void testCpu()
{
    for (int q = 0; q < 3; ++q)
    {
        Runner r (48000.0, 512);
        set (r.proc, "quality", (float) q);
        for (int k = 0; k < 4; ++k) r.noteOn (48 + 4 * k);
        r.run (4);
        const auto t0 = std::chrono::steady_clock::now();
        const int blocks = (int) (6.0 * 48000.0 / 512.0);
        for (int b = 0; b < blocks; ++b) { r.buffer.clear(); r.proc.processBlock (r.buffer, r.midi); }
        const double c = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 6.0 * 100.0;
        std::printf ("plugin cpu (%% of one core, 48 kHz, 512 block), first-load sound, 4 notes, %dx: %.2f\n", Engine::factorFor (q), c);
        if (q == 1) CHECK (c < 14.0, "4 notes at 4x cost %.2f%% (limit 14%%)", c);
    }
}

// ------------------------------------------------------------------------------------------------ pictures

static void writeSnapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto shoot = [&] (Runner& r, const juce::String& name, int zoom, std::vector<int> notes, int blocks = 60)
    {
        r.proc.setZoom (zoom);
        std::unique_ptr<juce::AudioProcessorEditor> editor (r.proc.createEditor());
        for (int n : notes) r.noteOn (n);
        for (int b = 0; b < blocks; b += 6)
        {
            r.run (6);
            if (auto* e = dynamic_cast<FourareaAudioProcessorEditor*> (editor.get())) e->getPanel().tickNow();
        }
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream out (dir.getChildFile (name));
        out.setPosition (0);
        out.truncate();
        png.writeImageToStream (image, out);
    };
    { Runner r; shoot (r, "panel-first-load-100.png", 1, { 48 }); }
    { Runner r; shoot (r, "panel-first-load-200.png", 4, { 48, 55, 64 }); }
    { Runner r; r.head.playing = true; r.proc.setCurrentProgram (1); shoot (r, "panel-slow-steps-100.png", 1, { 48 }, 330); }
    { Runner r; r.head.playing = true; r.proc.setCurrentProgram (10); shoot (r, "panel-filter-walker-150.png", 3, { 45 }, 330); }
    { Runner r; r.proc.setCurrentProgram (5); shoot (r, "panel-torn-edge-100.png", 1, { 50 }, 120); }
    { Runner r; r.proc.setCurrentProgram (9); set (r.proc, "quality", 2.0f); shoot (r, "panel-slow-weather-8x-75.png", 0, {}, 400); }
    { Runner r; set (r.proc, "coarse", 7.3f); set (r.proc, "pitchSnap", 1.0f); set (r.proc, "pitchScale", 28.0f); set (r.proc, "level2", 0.0f);
      set (r.proc, "direction1", 3.0f); set (r.proc, "driftAmount", 0.0f); shoot (r, "panel-dimmed-125.png", 2, { 45 }); }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    juce::File goldenDir (FOURAREA_GOLDEN_DIR);
    for (int i = 1; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        if (a == "--snapshot" && i + 1 < argc) { writeSnapshots (juce::File (argv[i + 1])); return 0; }
        if (a == "--write-golden") { writeGolden (goldenDir); return 0; }
    }

    {
        FourareaAudioProcessor proc;
        testControlList (proc, goldenDir);
    }
    testSavedProjects (goldenDir);
    testInit();
    testPresets();
    testQuality();
    testMidiAndTempo();
    testPanel();
    testDrawingCost();
    testAutomation();
    testCpu();

    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
