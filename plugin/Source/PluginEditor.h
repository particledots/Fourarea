// The Fourarea panel in the "gold sections" look. Laid out at 920 x 668 units like the approved draft (2026-12-22) and
// scaled to the window by the Zoom menu (75% to 200%, saved with the project).
//
// Drawing is split in two so the panel stays light to draw (as in TZULATOR):
//   - the fixed artwork (frames, titles, labels, the flow lines that are always true) is a child component drawn once
//     into a stored picture (again only when the window opens or the zoom changes);
//   - 30 times a second only the live parts are redrawn: the 16 steps, the scopes, the lamps, the flow lines that
//     switches make true, and any value text that has changed. Nothing is drawn while the window is closed.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"
#include <array>

class FourareaPanel : public juce::Component, private juce::Timer
{
public:
    explicit FourareaPanel (FourareaAudioProcessor&);
    ~FourareaPanel() override;

    void paintOverChildren (juce::Graphics&) override;
    void attachPopups (juce::Component* parent);
    void tickNow() { timerCallback(); }     // for the check program: what the timer does 30 times a second

    std::function<void (int)> onZoomChosen;
    juce::ComboBox& getZoomMenu() { return zoomMenu; }

    // For the check program: the fixed artwork layer, and the areas that can be redrawn 30 times a second (panel units).
    juce::Component& getBackdrop() { return backdrop; }
    juce::Array<juce::Rectangle<int>> liveAreas() const;
    // For the check program: what the last tick asked to have redrawn (panel units).
    const juce::Array<juce::Rectangle<int>>& lastTickAreas() const { return tickAreas; }
    // For the check program: the box of every text the artwork and the live parts draw now (panel units).
    std::vector<juce::Rectangle<float>> textBoxes();
    // For the check program: a control by its parameter id, and the Preset menu.
    juce::Component* findControl (const juce::String& id) const;
    juce::ComboBox& getPresetMenu() { return presetMenu; }
    // For the check program: what a live part shows now ("" if there is none for that id).
    juce::String shownText (const juce::String& id) const;
    // For the check program: a scope's line (-1..+1): channel 1, channel 2, the mix.
    const std::vector<float>& scopeLine (int view) const { return traces[(size_t) view]; }

    static constexpr int kNumScopeViews = 3;

private:
    struct Backdrop : public juce::Component
    {
        void paint (juce::Graphics& g) override { FourareaPanel::paintArt (g); }
    };
    // One live part: where it is, how to draw it, and what it depends on (redrawn when that changes).
    struct Live
    {
        juce::String id;                                    // the control it belongs to
        juce::Rectangle<float> area;
        std::function<juce::String()> state;                // what is shown now
        std::function<void (juce::Graphics&, const juce::String&)> draw;
        juce::String shown;
    };

    static void paintArt (juce::Graphics&);
    void timerCallback() override;
    void keep (const juce::String& name, std::unique_ptr<juce::Component>, juce::Rectangle<float>);
    void knob (const char* id, float cx, float cy, float ring);
    void segs (const char* id, juce::StringArray labels, juce::Rectangle<float> r, FaSegments::Kind kind, float rowH = 15.0f);
    FaMenu& menu (const char* id, const juce::String& name, juce::Rectangle<float> r);
    void caption (const char* id, const char* words, float x, float y, juce::Justification, float size, float spacing,
                  juce::Colour);
    void value (const char* id, float x, float y, float width, juce::Justification, std::function<juce::String()> text);
    // A flow line that is only there while it is true.
    void flow (const char* id, juce::Rectangle<float> area, std::function<bool()> isTrue, std::function<void (juce::Graphics&)> draw);
    void updateScope (int view, int end);
    void updateDimming();
    void updatePresetMenu();
    bool isDimmed (const juce::String& id) const;

    FourareaAudioProcessor& proc;
    FaLookAndFeel lnf;
    Backdrop backdrop;
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<std::pair<juce::String, juce::Component*>> byId;
    std::vector<Live> lives;
    juce::Array<juce::Rectangle<int>> tickAreas;
    juce::ComboBox presetMenu, zoomMenu;
    FaMenu* qualityMenu = nullptr;
    FaMenu* scaleMenu = nullptr;
    int shownPresetId = -2;                                    // what the Preset menu shows (see updatePresetMenu)
    std::array<std::vector<float>, kNumScopeViews> traces;     // each scope's line, -1..+1
    float mixGain = 1.0f, stepGain = 1.0f;                     // the scopes' and the steps' scale (follows slowly)
    float outLevel = 0.0f;                                     // the lamps' level (rises at once, falls gently)
};

class FourareaAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit FourareaAudioProcessorEditor (FourareaAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    FourareaPanel& getPanel() { return panel; }

private:
    void applyZoom (int zoomIndex);
    FourareaAudioProcessor& proc;
    FourareaPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FourareaAudioProcessorEditor)
};
