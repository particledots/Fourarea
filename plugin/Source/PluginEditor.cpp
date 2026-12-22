#include "PluginEditor.h"

using namespace FaStyle;
using Kind = FaSegments::Kind;
using J = juce::Justification;

namespace
{
    // Section geometry (panel units), shared by the controls and the artwork. The numbers are the approved draft's.
    constexpr float kAY = 102.0f, kAH = 204.0f, kAW = 590.0f;     // row A: the harmonics; right of them drift and the steps
    constexpr float kRX = 622.5f, kRW = 283.0f;
    constexpr float kBY = 324.0f, kBH = 186.0f;                   // row B: pitch, clock, the two channels
    constexpr float kCY = 528.0f, kCH = 118.0f;                   // row C: voices, envelope, filter, output
    struct Box { float x, w; float right() const { return x + w; } float centre() const { return x + w * 0.5f; } };
    constexpr Box kPitch { 14.5f, 196.0f }, kClock { 226.5f, 216.0f }, kCh[2] { { 458.5f, 210.0f }, { 684.5f, 221.0f } };
    constexpr Box kVoices { 14.5f, 142.0f }, kEnv { 170.5f, 291.5f }, kFilter { 478.0f, 213.0f }, kOutput { 707.0f, 198.5f };
    constexpr float kHarmX = 104.0f, kHarmStep = 66.0f, kHarmY[2] = { kAY + 54.0f, kAY + 142.0f };
    constexpr float kBus = 315.0f, kBus2 = 519.0f;                // the lines between the rows
    constexpr float kCh1X = 600.0f, kCh2X = 795.0f;               // where the channels' lines run
    constexpr float kFlowY = kBY + 30.0f;                         // pitch > clock > channel 1 > channel 2

    constexpr float kStepX = 650.0f, kStepStep = 16.0f, kStepMid = 247.0f, kStepHeight = 21.0f;
    constexpr float kStepLampY[2] = { 280.0f, 293.0f };

    enum ScopeView { vCh1, vCh2, vMix, vCount };
    const juce::Rectangle<float> kScopes[vCount] = { { 468.5f, 340.0f, 190.0f, 48.0f }, { 694.5f, 340.0f, 201.0f, 48.0f }, { 719.0f, 546.0f, 112.0f, 52.0f } };
    constexpr float kEnvX = 200.0f, kEnvStep = 45.0f, kSmallY = kCY + 44.0f, kFilterX = 507.0f, kFilterStep = 52.0f;
    constexpr float kOutLampX = 741.0f, kOutLampStep = 17.0f, kOutLampY = kCY + 90.0f;
    constexpr float kOutThresholds[5] = { -36.0f, -24.0f, -12.0f, -6.0f, 0.0f };     // dB

    // The frame of a section with its title set into the top line.
    void frame (juce::Graphics& g, float x, float y, float w, float h, const juce::String& title, float offset = 18.0f)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (x, y, w, h, 10.0f, 0.9f);
        const float tw = widthOf (title, capsFont());
        const float tx = x + offset;
        g.setColour (panel());
        g.fillRect (tx - 6.0f, y - 5.0f, tw + 12.0f, 10.0f);
        textIn (g, title, capsFont(), tx, y + 4.0f, goldText(), juce::Justification::centredLeft);
    }

    void node (juce::Graphics& g, float x, float y)
    {
        g.setColour (panel());
        g.fillEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f);
        g.setColour (gold());
        g.drawEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f, 0.9f);
    }

    void stroke (juce::Graphics& g, float x1, float y1, float x2, float y2)
    {
        g.setColour (gold());
        if (x1 == x2) g.fillRect (x1 - 0.45f, juce::jmin (y1, y2), 0.9f, std::fabs (y2 - y1));
        else          g.fillRect (juce::jmin (x1, x2), y1 - 0.45f, std::fabs (x2 - x1), 0.9f);
    }

    void arrow (juce::Graphics& g, float x, float y, char towards = 'd')
    {
        juce::Path p;
        if (towards == 'd')      { p.startNewSubPath (x - 3.0f, y - 5.0f); p.lineTo (x, y); p.lineTo (x + 3.0f, y - 5.0f); }
        else if (towards == 'l') { p.startNewSubPath (x + 5.0f, y - 3.0f); p.lineTo (x, y); p.lineTo (x + 5.0f, y + 3.0f); }
        else if (towards == 'u') { p.startNewSubPath (x - 3.0f, y + 5.0f); p.lineTo (x, y); p.lineTo (x + 3.0f, y + 5.0f); }
        else                     { p.startNewSubPath (x - 5.0f, y - 3.0f); p.lineTo (x, y); p.lineTo (x - 5.0f, y + 3.0f); }
        g.setColour (gold());
        g.strokePath (p, juce::PathStrokeType (0.9f));
    }

    // A dashed flow line: one that only the slow clock makes.
    void dashed (juce::Graphics& g, std::initializer_list<juce::Point<float>> points)
    {
        const float dashes[2] = { 3.0f, 3.0f };
        g.setColour (gold());
        const auto* p = points.begin();
        for (size_t i = 0; i + 1 < points.size(); ++i)
            g.drawDashedLine ({ p[i], p[i + 1] }, dashes, 2, 0.9f);
    }

    void label (juce::Graphics& g, const char* s, float x, float y, juce::Justification j = juce::Justification::centred,
                juce::Colour c = text())
    {
        textIn (g, juce::String::fromUTF8 (s), labelFont(), x, y, c, j);
    }

    void rowTitle (juce::Graphics& g, const char* s, float x, float y, juce::Justification j = juce::Justification::centredLeft)
    {
        textIn (g, s, rowFont(), x, y, goldText(), j);
    }

    void smallText (juce::Graphics& g, const juce::String& s, float x, float y, float size, float spacing,
                    juce::Justification j = juce::Justification::centred, juce::Colour c = muted())
    {
        textIn (g, s, font (size, false, spacing), x, y, c, j);
    }

    void scopeBox (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (0xFF0F0F11));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (gold().withAlpha (0.45f));
        g.drawRoundedRectangle (r.reduced (0.4f), 4.0f, 0.8f);
        g.setColour (text().withAlpha (0.10f));
        g.fillRect (r.getX() + 4.0f, r.getCentreY() - 0.3f, r.getWidth() - 8.0f, 0.6f);
    }

    // The Coarse value on the panel (one decimal at most, so it fits between the two knobs).
    juce::String coarseText (float v)
    {
        const float r = std::round (v * 10.0f) / 10.0f;
        const bool whole = std::fabs (r - std::round (r)) < 0.005f;
        return (r > 0.049f ? "+" : "") + (whole ? juce::String (juce::roundToInt (r)) : juce::String (r, 1)) + " st";
    }

}

// ================================================================================================ panel

FourareaPanel::FourareaPanel (FourareaAudioProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    using namespace FaParams;
    auto& state = proc.getValueTreeState();

    // The fixed artwork, drawn once into a stored picture
    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    // Header: Zoom
    for (int i = 0; i < FourareaAudioProcessor::kNumZooms; ++i)
        zoomMenu.addItem ("ZOOM " + juce::String (juce::roundToInt (FourareaAudioProcessor::kZooms[i] * 100.0f)) + "%", i + 1);
    zoomMenu.setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
    zoomMenu.setBounds (802, 14, 96, 22);
    zoomMenu.setName ("Zoom");
    zoomMenu.onChange = [this]
    {
        const int z = zoomMenu.getSelectedId() - 1;
        if (z >= 0 && onZoomChosen) onZoomChosen (z);
    };
    addAndMakeVisible (zoomMenu);

    // Preset row: the Preset menu (Init + the factory presets) and the Quality menu
    presetMenu.setName ("Preset");
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetMenu.addItem (proc.getProgramName (i), i + 1);
    presetMenu.setBounds (30, 59, 560, 22);
    addAndMakeVisible (presetMenu);
    presetMenu.onChange = [this]
    {
        const int id = presetMenu.getSelectedId();
        if (id > 0) { proc.setCurrentProgram (id - 1); shownPresetId = id - 1; }
    };
    updatePresetMenu();
    qualityMenu = &menu (quality, "Quality", { 790, 59, 100, 22 });
    qualityMenu->changeItemText (3, "8x heavy");                      // the list's third entry (8x) is the CPU-hungry one

    // Row A: the 15 harmonics with their drift lamps, and Drift
    auto P = [this] { return proc.readParams(); };
    const auto centre = J (J::centred), left = J (J::centredLeft);
    for (int h = 0; h < fourarea::kNumHarmonics; ++h)
    {
        const bool sine = h < fourarea::kNumSines;
        const float x = kHarmX + kHarmStep * (float) (sine ? h : h - fourarea::kNumSines), y = kHarmY[sine ? 0 : 1];
        knob (harmonic[h], x, y, 18);
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (state.getParameter (drifts[h]));
        jassert (param != nullptr);
        keep (drifts[h], std::make_unique<FaLamp> (*param), { x - 26.0f, y + 20.0f, 16.0f, 14.0f });
        value (harmonic[h], x + 5.0f, y + 30.5f, 29, centre, [P, h] { return signedPercentText (P().harmonic[h]); });
    }
    knob (driftAmount, 660, 136, 16);
    knob (driftRate, 724, 136, 16);
    knob (driftSpread, 788, 136, 16);
    segs (driftShape, { "SINE", "WANDER" }, { 826, 116, 72, 40 }, Kind::List, 20.0f);

    // Row B: pitch, clock and pattern, the two channels
    knob (coarse, 66, kBY + 44, 21);
    knob (fine, 154, kBY + 44, 21);
    segs (pitchSnap, { "OFF", "SEMI", "STEPS" }, { 26, kBY + 108, 173, 20 }, Kind::Pill);
    scaleMenu = &menu (pitchScale, "Scale", { 26, kBY + 146, 122, 20 });
    scaleMenu->changeItemText (1, "Scale Off");                       // so the closed menu says what is off
    for (int i = 1; i <= scaleMenu->getNumItems(); ++i)               // four long names, shortened to fit (Logic's list has them in full)
        for (const auto& [full, brief] : { std::pair<const char*, const char*> { "Aeolian (Natural Minor)", "Natural Minor" },
                                           { "Double Harmonic (Byzantine)", "Double Harmonic" },
                                           { "Octatonic (Whole-Half)", "Octatonic (W-H)" }, { "Octatonic (Half-Whole)", "Octatonic (H-W)" } })
            if (scaleMenu->getItemText (i - 1) == full) scaleMenu->changeItemText (i, brief);
    menu (pitchKey, "Key", { 152, kBY + 146, 47, 20 });
    segs (clockMode, { "NOTE", "SLOW" }, { 240, kBY + 20, 189, 20 }, Kind::Pill);
    menu (stepLength, "Each step", { 340, kBY + 51, 89, 20 });
    knob (toPitch, 288, kBY + 124, 18);
    knob (toFilter, 381, kBY + 124, 18);
    const char* levels[2] = { level1, level2 };
    const char* ratios[2] = { ratio1, ratio2 };
    const char* resets[2] = { reset1, reset2 };
    const char* directions[2] = { direction1, direction2 };
    for (int c = 0; c < 2; ++c)
    {
        const auto& b = kCh[c];
        knob (levels[c], b.x + 32, kBY + 108, 17);
        knob (ratios[c], b.right() - 32, kBY + 108, 17);
        menu (resets[c], "Reset", { b.x + 59, kBY + 122, b.w - 118, 18 });
        menu (directions[c], "Direction", { b.x + 59, kBY + 159, b.w - 118, 18 });
    }
    menu (clock2, "Clock 2", { kCh[1].x + 59, kBY + 85, kCh[1].w - 118, 18 });

    // Row C: voices, envelope, filter, output
    menu (voices, "Voices", { 26, kCY + 38, 62, 20 });
    knob (glide, 122, kSmallY, 16);
    const char* env[5] = { envAttack, envDecay, envSustain, envRelease, velocity };
    for (int k = 0; k < 5; ++k) knob (env[k], k < 4 ? kEnvX + kEnvStep * (float) k : 384.0f, kSmallY, 16);
    segs (ampMode, { "ENV", "DRONE" }, { 405, kCY + 24, 54, 40 }, Kind::List, 20.0f);
    const char* filt[4] = { cutoff, resonance, filterEnv, filterKeys };
    for (int k = 0; k < 4; ++k) knob (filt[k], kFilterX + kFilterStep * (float) k, kSmallY, 17);
    knob (volume, 868, kSmallY, 18);

    // ---------------------------------------------------------------- names and values (dimmed with their controls)
    auto name = [this, centre] (const char* id, const char* words, float x, float y) { caption (id, words, x, y, centre, 10.0f, 1.2f, text()); };
    name (driftAmount, "AMOUNT", 660, 163);
    name (driftRate, "RATE", 724, 163);
    name (driftSpread, "SPREAD", 788, 163);
    value (driftAmount, 660, 175, 40, centre, [P] { return percentText (P().driftAmount); });
    value (driftRate, 724, 175, 52, centre, [P] { return rateText (P().driftRate); });
    value (driftSpread, 788, 175, 40, centre, [P] { return percentText (P().driftSpread); });

    // the Coarse offset really played (after Pitch Snap / Scale)
    value (coarse, 66, kBY + 88, 60, centre, [this] { return coarseText (proc.getEngine().playedCoarse()); });
    value (fine, 154, kBY + 88, 50, centre, [P] { return centText (P().fine); });
    caption (stepLength, "EACH STEP", 254, kBY + 65, left, 10.0f, 1.2f, text());
    caption (stepLength, "TEMPO: LOGIC", 334.5f, kBY + 91, centre, 9.5f, 1.0f, muted());
    name (toPitch, "TO PITCH", 288, kBY + 153);
    name (toFilter, "TO FILTER", 381, kBY + 153);
    value (toPitch, 288, kBY + 165, 60, centre, [P] { return semitoneText (std::round (P().toPitch * 10.0f) * 0.1f); });
    value (toFilter, 381, kBY + 165, 60, centre, [P] { return octaveText (P().toFilter); });
    for (int c = 0; c < 2; ++c)
    {
        const auto& b = kCh[c];
        value (levels[c], b.x + 32, kBY + 148, 40, centre, [P, c] { return percentText (P().ch[c].level); });
        name (ratios[c], "RATIO", b.right() - 32, kBY + 136);
        value (ratios[c], b.right() - 32, kBY + 148, 40, centre, [P, c] { return ratioText (P().ch[c].ratio); });
        caption (resets[c], "RESET", b.centre(), kBY + 117, centre, 9.5f, 1.2f, text());
        caption (directions[c], "DIRECTION", b.centre(), kBY + 154, centre, 9.5f, 1.2f, text());
    }
    caption (clock2, "CLOCK", kCh[1].centre(), kBY + 80, centre, 9.5f, 1.2f, text());

    name (voices, "VOICES", 57, kCY + 74);
    value (glide, 122, kSmallY + 39, 48, centre, [P] { return glideText (P().glide); });
    const char* envNames[5] = { "A", "D", "S", "R", "VEL" };
    for (int k = 0; k < 5; ++k)
    {
        const float x = k < 4 ? kEnvX + kEnvStep * (float) k : 384.0f;
        name (env[k], envNames[k], x, kSmallY + 27);
        value (env[k], x, kSmallY + 39, 43, centre, [P, k]
               {
                   const auto q = P();
                   return k == 0 ? timeText (q.envAttack) : (k == 1 ? timeText (q.envDecay) : (k == 2 ? percentText (q.envSustain)
                        : (k == 3 ? timeText (q.envRelease) : percentText (q.velocity))));
               });
    }
    value (cutoff, kFilterX, kSmallY + 40, 50, centre, [P] { return cutoffText (P().cutoff); });
    value (resonance, kFilterX + kFilterStep, kSmallY + 40, 40, centre, [P] { return percentText (P().resonance); });
    value (filterEnv, kFilterX + 2 * kFilterStep, kSmallY + 40, 50, centre, [P] { return octaveText (P().filterEnv); });
    value (filterKeys, kFilterX + 3 * kFilterStep, kSmallY + 40, 40, centre, [P] { return percentText (P().filterKeys); });
    value (volume, 868, kSmallY + 41, 56, centre, [P] { return volumeText (P().volume); });

    // ---------------------------------------------------------------- the live parts
    // The 16 steps (redrawn every tick), and the steps the slow pattern is on
    lives.push_back ({ "scopeSteps", { kStepX - 9.0f, kStepMid - kStepHeight - 1.5f, 15.0f * kStepStep + 18.0f, 2.0f * kStepHeight + 3.0f },
                       [] { return juce::String(); },
                       [this] (juce::Graphics& g, const juce::String&)
                       {
                           g.setColour (text().withAlpha (0.18f));
                           g.fillRect (640.0f, kStepMid - 0.3f, 258.0f, 0.6f);
                           g.setColour (text().withAlpha (0.62f));
                           for (int k = 0; k < fourarea::kNumSteps; ++k)
                           {
                               const float v = juce::jlimit (-1.0f, 1.0f, proc.getEngine().stepValue (k) * stepGain) * kStepHeight;
                               g.fillRect (kStepX + kStepStep * (float) k - 5.0f, kStepMid - juce::jmax (v, 0.0f), 10.0f, juce::jmax (0.8f, std::fabs (v)));
                           }
                       }, {} });
    lives.push_back ({ "stepLamps", { 628.0f, kStepLampY[0] - 7.0f, 270.0f, 27.0f },
                       [this, P]
                       {
                           if (! fourarea::isSlow (P())) return juce::String();
                           return juce::String (proc.getEngine().patternStepNow (0)) + " " + juce::String (proc.getEngine().patternStepNow (1));
                       },
                       [] (juce::Graphics& g, const juce::String& s)
                       {
                           const bool slow = s.isNotEmpty();
                           for (int c = 0; c < 2; ++c)
                           {
                               const int at = slow ? (c == 0 ? s.upToFirstOccurrenceOf (" ", false, false) : s.fromFirstOccurrenceOf (" ", false, false)).getIntValue() : -1;
                               smallText (g, c == 0 ? "1" : "2", 634.0f, kStepLampY[c] + 3.4f, 9.5f, 0.0f, J::centred,
                                          (slow ? goldText() : muted()).withMultipliedAlpha (slow ? 1.0f : dimAlpha));
                               for (int k = 0; k < fourarea::kNumSteps; ++k)
                                   drawLamp (g, kStepX + kStepStep * (float) k, kStepLampY[c], k == at, 2.6f, slow ? 1.0f : dimAlpha);
                           }
                       }, {} });

    // Scopes (redrawn every tick; the picture's data comes from updateScope)
    for (int v = 0; v < vCount; ++v)
    {
        traces[(size_t) v].assign (2 * (size_t) (juce::roundToInt (kScopes[v].getWidth()) - 8) + 1, 0.0f);     // two points per unit
        lives.push_back ({ "scope" + juce::String (v), kScopes[v].expanded (1.0f), [] { return juce::String(); },
                           [this, v] (juce::Graphics& g, const juce::String&)
                           {
                               const auto r = kScopes[v];
                               const auto& line = traces[(size_t) v];
                               juce::Path path;
                               for (size_t i = 0; i < line.size(); ++i)
                               {
                                   const float x = r.getX() + 4.0f + 0.5f * (float) i;
                                   const float y = r.getCentreY() - juce::jlimit (-1.1f, 1.1f, line[i]) * 0.42f * r.getHeight();
                                   if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
                               }
                               g.setColour (text());
                               g.strokePath (path, juce::PathStrokeType (1.1f, juce::PathStrokeType::curved));
                           }, {} });
    }

    // The flow lines that a switch makes true
    flow ("lineClock2", { kCh[0].right() - 1.0f, kFlowY - 5.0f, 18.0f, 10.0f }, [P] { return P().clock2 == 0; },     // channel 1's counter steps channel 2
          [] (juce::Graphics& g) { stroke (g, kCh[0].right(), kFlowY, kCh[1].x, kFlowY); arrow (g, kCh[1].x - 1.5f, kFlowY, 'r'); });
    flow ("lineSlowSteps", { 405.0f, kBus - 5.0f, kCh1X - 405.0f + 5.0f, 14.0f }, [P] { return fourarea::isSlow (P()); },
          [] (juce::Graphics& g) { dashed (g, { { kCh1X - 2.6f, kBus }, { 412.0f, kBus }, { 412.0f, kBY } }); arrow (g, 412.0f, kBY - 1.5f); node (g, kCh1X, kBus); });
    flow ("lineToPitch", { kPitch.right() - 1.0f, kBY + 127.0f, 18.0f, 10.0f }, [P] { return fourarea::isSlow (P()) && P().toPitch != 0.0f; },
          [] (juce::Graphics& g) { dashed (g, { { kClock.x, kBY + 132.0f }, { kPitch.right(), kBY + 132.0f } }); arrow (g, kPitch.right() + 1.5f, kBY + 132.0f, 'l'); });
    flow ("lineToFilter", { 415.0f, kBY + kBH - 1.0f, 88.0f, 20.0f }, [P] { return fourarea::isSlow (P()) && P().toFilter != 0.0f; },
          [] (juce::Graphics& g) { dashed (g, { { 420.0f, kBY + kBH }, { 420.0f, kBus2 }, { 497.0f, kBus2 }, { 497.0f, kCY } }); arrow (g, 497.0f, kCY - 1.5f); });
    flow ("lineEnvFilter", { kEnv.right() - 1.0f, kCY + 29.0f, 18.0f, 10.0f }, [P] { return P().ampMode == fourarea::AmpEnv && P().filterEnv != 0.0f; },
          [] (juce::Graphics& g) { stroke (g, kEnv.right(), kCY + 34.0f, kFilter.x, kCY + 34.0f); arrow (g, kFilter.x - 1.5f, kCY + 34.0f, 'r'); });
    flow ("lineEnvOut", { 314.0f, kCY + kCH - 1.0f, 497.0f, 12.0f }, [P] { return P().ampMode == fourarea::AmpEnv; },
          [] (juce::Graphics& g)
          {
              const float y = kCY + kCH;
              stroke (g, 316.0f, y, 316.0f, y + 9.0f);
              stroke (g, 316.0f, y + 9.0f, 806.0f, y + 9.0f);
              stroke (g, 806.0f, y, 806.0f, y + 9.0f);
              arrow (g, 806.0f, y + 1.5f, 'u');
          });

    // The output level lamps
    lives.push_back ({ "output", { kOutLampX - 7.0f, kOutLampY - 7.0f, 4.0f * kOutLampStep + 14.0f, 14.0f },
                       [this]
                       {
                           const float db = juce::Decibels::gainToDecibels (outLevel, -100.0f);
                           int n = 0;
                           while (n < 5 && db > kOutThresholds[n]) ++n;
                           return juce::String (n);
                       },
                       [] (juce::Graphics& g, const juce::String& s)
                       {
                           for (int i = 0; i < 5; ++i)
                               drawLamp (g, kOutLampX + kOutLampStep * (float) i, kOutLampY, i < s.getIntValue(), 3.0f);
                       }, {} });

    updateDimming();
    proc.setScopeActive (true);          // the engine records the scopes while the panel is open
    timerCallback();
    startTimerHz (30);
}

FourareaPanel::~FourareaPanel()
{
    proc.setScopeActive (false);
    stopTimer();
    setLookAndFeel (nullptr);
}

juce::Component* FourareaPanel::findControl (const juce::String& id) const
{
    for (const auto& [name, c] : byId)
        if (name == id) return c;
    return nullptr;
}

juce::String FourareaPanel::shownText (const juce::String& id) const
{
    for (const auto& l : lives)
        if (l.id == id) return l.shown;
    return {};
}

void FourareaPanel::keep (const juce::String& name, std::unique_ptr<juce::Component> c, juce::Rectangle<float> r)
{
    c->setBounds (r.toNearestInt());
    c->setName (name);
    addAndMakeVisible (*c);
    byId.push_back ({ name, c.get() });
    owned.push_back (std::move (c));
}

void FourareaPanel::knob (const char* id, float cx, float cy, float ring)
{
    // the bounds hold the gold range arc too (it is drawn by the knob, so it dims with it)
    keep (id, std::make_unique<FaKnob> (proc.getValueTreeState(), id),
          { cx - ring - 2.0f, cy - ring - 2.0f, 2.0f * ring + 4.0f, 2.0f * ring + 4.0f });
}

void FourareaPanel::segs (const char* id, juce::StringArray labels, juce::Rectangle<float> r, Kind kind, float rowH)
{
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
    jassert (p != nullptr);
    keep (id, std::make_unique<FaSegments> (*p, std::move (labels), kind, rowH), r);
}

FaMenu& FourareaPanel::menu (const char* id, const juce::String& name, juce::Rectangle<float> r)
{
    auto m = std::make_unique<FaMenu> (proc.getValueTreeState(), id, name);
    auto& ref = *m;
    keep (id, std::move (m), r);
    ref.setName (name);
    return ref;
}

void FourareaPanel::flow (const char* id, juce::Rectangle<float> area, std::function<bool()> isTrue, std::function<void (juce::Graphics&)> drawIt)
{
    lives.push_back ({ id, area, [isTrue] { return juce::String (isTrue() ? "on" : ""); },
                       [drawIt] (juce::Graphics& g, const juce::String& s) { if (s.isNotEmpty()) drawIt (g); }, {} });
}

// A control's name with its baseline at y, dimmed with its control.
void FourareaPanel::caption (const char* id, const char* words, float x, float y, J just, float size, float spacing,
                             juce::Colour colour)
{
    const juce::String owner (id), s_ (words);
    const float w = std::ceil (textWidth (s_, size, false, spacing)) + 4.0f;
    const float left = just == J (J::centred) ? x - w * 0.5f : x - 2.0f;
    lives.push_back ({ owner + "/name", { left, y - size, w, size + 3.0f },
                       [this, owner] { return juce::String (isDimmed (owner) ? "d" : "l"); },
                       [x, y, s_, just, size, spacing, colour] (juce::Graphics& g, const juce::String& s)
                       {
                           textIn (g, s_, font (size, false, spacing), x, y, colour.withMultipliedAlpha (s == "d" ? dimAlpha : 1.0f), just);
                       }, {} });
}

// A value text with its baseline at y, dimmed with its control. x is its centre, start or end, as 'just' says.
void FourareaPanel::value (const char* id, float x, float y, float width, J just, std::function<juce::String()> textNow)
{
    const juce::String name (id);
    const float left = just == J (J::centred) ? x - width * 0.5f : (just == J (J::centredRight) ? x - width : x);
    lives.push_back ({ name, { left - 1.0f, y - 9.0f, width + 2.0f, 12.0f },
                       [this, name, textNow] { return textNow() + (isDimmed (name) ? "\n" : ""); },
                       [x, y, just] (juce::Graphics& g, const juce::String& s)
                       {
                           const bool dim = s.endsWithChar ('\n');
                           smallText (g, dim ? s.dropLastCharacters (1) : s, x, y, 9.5f, 0.3f, just,
                                      muted().withMultipliedAlpha (dim ? dimAlpha : 1.0f));
                       }, {} });
}

void FourareaPanel::attachPopups (juce::Component* parent)
{
    for (auto& c : owned)
        if (auto* k = dynamic_cast<juce::Slider*> (c.get()))
            k->setPopupDisplayEnabled (true, true, parent);
}

bool FourareaPanel::isDimmed (const juce::String& id) const
{
    auto* c = findControl (id);
    return c != nullptr && dimOf (*c) < 1.0f;
}

// A control that does nothing at the moment is dimmed (it still works, so it can be set up in advance).
void FourareaPanel::updateDimming()
{
    using namespace fourarea;
    const auto P = proc.readParams();
    auto dim = [this] (const juce::String& id, bool off)
    {
        if (auto* c = findControl (id)) setDim (*c, off);
    };
    // Drift: nothing without a lit lamp; the rest nothing without an Amount
    bool any = false;
    for (bool d : P.drifts) any = any || d;
    dim (FaParams::driftAmount, ! any);
    for (const char* id : { FaParams::driftRate, FaParams::driftSpread, FaParams::driftShape }) dim (id, ! any || P.driftAmount <= 0.0f);
    for (const char* id : FaParams::drifts) dim (id, P.driftAmount <= 0.0f);

    const bool slow = isSlow (P);
    for (const char* id : { FaParams::stepLength, FaParams::toPitch, FaParams::toFilter }) dim (id, ! slow);
    dim (FaParams::pitchKey, P.scale == 0);

    // Reset and Direction act on the tone, or with the slow clock on the pattern. (Channel 1's reset also reaches
    // channel 2 while that is clocked by channel 1.)
    const bool heard1 = P.ch[0].level > 0.0f, heard2 = P.ch[1].level > 0.0f;
    const bool direction1 = slow ? P.toPitch != 0.0f : heard1;
    const bool reset1 = direction1 || (! slow && heard2 && P.clock2 == 0);
    const bool works2 = slow ? P.toFilter != 0.0f : heard2;
    dim (FaParams::reset1, ! reset1);
    dim (FaParams::direction1, ! direction1);
    dim (FaParams::ratio1, ! ((reset1 && P.ch[0].reset == ResetOsc) || (direction1 && P.ch[0].direction == DirOsc)));
    dim (FaParams::reset2, ! works2);
    dim (FaParams::direction2, ! works2);
    dim (FaParams::ratio2, ! (works2 && (P.ch[1].reset == ResetOsc || P.ch[1].direction == DirOsc)));
    dim (FaParams::clock2, ! (heard2 || works2));

    const bool drone = P.ampMode == AmpDrone;                         // Drone: no envelope, no velocity, one voice
    for (const char* id : { FaParams::envAttack, FaParams::envDecay, FaParams::envSustain, FaParams::envRelease, FaParams::velocity, FaParams::voices })
        dim (id, drone);
}

// Reads the newest part of a wave's recording and turns it into points: two cycles of channel 1 (one of channel 2, at half
// speed), held still. The engine marks where cycles begin; of the newest of those places the one whose picture looks most
// like the last one is taken, so that waves cut short by a reset or turned round stand still too.
void FourareaPanel::updateScope (int view, int end)
{
    auto& line = traces[(size_t) view];
    const int w = (int) line.size() - 1;
    const auto P = proc.readParams();
    constexpr int N = 8000;
    static_assert (N < fourarea::Engine::kScopeSize, "the recording is long enough");
    std::vector<float> raw ((size_t) N), marks ((size_t) N);
    auto& engine = proc.getEngine();
    const bool from1 = view == vCh1 || (view == vMix && P.ch[1].level <= 0.0f);
    engine.scopeCopy (view == vMix ? fourarea::Engine::ScopeMix : (view == vCh1 ? fourarea::Engine::ScopeCh1 : fourarea::Engine::ScopeCh2), raw.data(), N, end);
    engine.scopeCopy (from1 ? fourarea::Engine::ScopeStart1 : fourarea::Engine::ScopeStart2, marks.data(), N, end);
    const double window = juce::jlimit (32.0, (double) (N - 8), 2.0 * engine.scopeRate() / juce::jmax (1.0, (double) engine.playedHz()));

    auto sample = [&raw] (double pos)
    {
        const int k = juce::jlimit (0, N - 2, (int) pos);
        const float fr = (float) juce::jlimit (0.0, 1.0, pos - (double) k);
        return raw[(size_t) k] + (raw[(size_t) k + 1] - raw[(size_t) k]) * fr;
    };
    float gain = stepGain;
    if (view == vMix)
    {
        // the mix is scaled to fit (it can be quiet or loud); the scale follows slowly
        float peak = 0.0f;
        for (int i = N - (int) window; i < N; ++i) peak = juce::jmax (peak, std::fabs (raw[(size_t) i]));
        const float want = peak > 1.0e-4f ? 0.95f / peak : mixGain;
        mixGain += 0.3f * (juce::jlimit (0.5f, 200.0f, want) - mixGain);
        gain = mixGain;
    }

    double start = (double) (N - 2) - window, best = 1.0e30;
    int tried = 0;
    for (int m = N - 1; m > 0 && tried < 24; --m)
    {
        if (marks[(size_t) m] <= 0.0f) continue;
        const double s = (double) m - (double) (marks[(size_t) m] - 1.0f);
        if (s < 0.0 || s + window > (double) (N - 2)) continue;
        ++tried;
        double error = 0.0;
        for (int i = 0; i <= w; i += 4)
        {
            const double d = (double) (sample (s + window * (double) i / (double) w) * gain - line[(size_t) i]);
            error += d * d;
        }
        if (error < best * 0.98) { best = error; start = s; }
    }
    for (int i = 0; i <= w; ++i)
        line[(size_t) i] = sample (start + window * (double) i / (double) w) * gain;
}

juce::Array<juce::Rectangle<int>> FourareaPanel::liveAreas() const
{
    juce::Array<juce::Rectangle<int>> a;
    for (const auto& l : lives) a.add (l.area.getSmallestIntegerContainer());
    return a;
}

// The Preset menu shows the entry chosen last ("Custom" for a project saved before presets existed).
void FourareaPanel::updatePresetMenu()
{
    const int shown = proc.shownPreset();
    if (shown >= 0)
        presetMenu.setSelectedId (shown + 1, juce::dontSendNotification);
    else
    {
        presetMenu.setSelectedId (0, juce::dontSendNotification);
        presetMenu.setText ("Custom", juce::dontSendNotification);
    }
    shownPresetId = shown;
}

void FourareaPanel::timerCallback()
{
    if (proc.shownPreset() != shownPresetId) updatePresetMenu();
    {
        // "8x heavy" and "Scale Off" also on the closed menus (the control's own link puts in the plain name)
        const auto P = proc.readParams();
        const std::pair<FaMenu*, int> named[] = { { qualityMenu, P.quality }, { scaleMenu, P.scale } };
        for (const auto& [m, index] : named)
        {
            const auto t = m->getItemText (index);
            if (m->getText() != t) m->setText (t, juce::dontSendNotification);
        }
    }
    updateDimming();
    auto& engine = proc.getEngine();
    outLevel = std::max (engine.takeOutputPeak(), outLevel * 0.82f);
    {
        // the steps and the channels' scopes share one scale: the highest step fills the height (it follows slowly)
        float top = 0.2f;
        for (int k = 0; k < fourarea::kNumSteps; ++k) top = juce::jmax (top, std::fabs (engine.stepValue (k)));
        stepGain += 0.3f * (1.0f / top - stepGain);
    }
    const int end = engine.scopePosition();
    for (int v = 0; v < vCount; ++v)
        updateScope (v, end);
    tickAreas.clearQuick();
    for (auto& l : lives)
    {
        const auto now = l.state();
        const bool scope = l.id.startsWith ("scope");
        if (scope || now != l.shown)
        {
            l.shown = now;
            tickAreas.add (l.area.getSmallestIntegerContainer());
            repaint (tickAreas.getLast());
        }
    }
}

void FourareaPanel::paintOverChildren (juce::Graphics& g)
{
    for (const auto& l : lives)
        if (g.clipRegionIntersects (l.area.getSmallestIntegerContainer()))
            l.draw (g, l.shown);
}

// ------------------------------------------------------------------------------------------------ fixed artwork

std::vector<juce::Rectangle<float>> FourareaPanel::textBoxes()
{
    std::vector<juce::Rectangle<float>> boxes;
    textLog() = &boxes;
    juce::Image img (juce::Image::ARGB, panelW, panelH, true);
    juce::Graphics g (img);
    paintArt (g);
    for (const auto& l : lives)
        l.draw (g, l.shown);
    textLog() = nullptr;
    return boxes;
}

void FourareaPanel::paintArt (juce::Graphics& g)
{
    g.setColour (panel());
    g.fillRoundedRectangle (0.0f, 0.0f, (float) panelW, (float) panelH, 14.0f);

    // Header: the title between two gold ornament lines
    textIn (g, "FOURAREA", titleFont(), 460.0f, titleBaseline, goldText(), J::centred);
    g.setColour (gold());
    g.fillRect (150.0f, 25.6f, ornamentLeftEnd - 150.0f, 0.8f);
    g.fillRect (ornamentRightStart, 25.6f, 772.0f - ornamentRightStart, 0.8f);
    for (float x : { ornamentLeftEnd, ornamentRightStart })
    {
        juce::Path diamond;
        diamond.addQuadrilateral (x, 22.5f, x + 3.5f, 26.0f, x, 29.5f, x - 3.5f, 26.0f);
        g.fillPath (diamond);
    }
    smallText (g, "PARTICLEDOTS", 22.0f, 30.0f, 9.5f, 2.0f, J::centredLeft);

    // Preset row
    const auto dotted = [] (const char* s) { return juce::String::fromUTF8 (s); };
    frame (g, 14.5f, 52.0f, 891.0f, 36.0f, dotted ("PRESET \xc2\xb7 QUALITY"));
    textIn (g, "QUALITY", font (10.0f, false, 1.2f), 776.0f, 74.0f, goldText(), J::centredRight);

    // Row A: harmonic numbers over two rows of knobs; drift into the harmonics, the harmonics into the 16 steps
    frame (g, 14.5f, kAY, kAW, kAH, "HARMONICS");
    for (int n = 0; n < 8; ++n)
        textIn (g, juce::String (n + 1), rowFont(), kHarmX + kHarmStep * (float) n, kAY + 25.0f, goldText(), J::centred);
    const char* rows[2] = { "SINE", "COSINE" };
    for (int r = 0; r < 2; ++r)
    {
        rowTitle (g, rows[r], 27.0f, kHarmY[r] + 4.0f);
        smallText (g, "LAMP:", 27.0f, kHarmY[r] + 18.0f, 9.0f, 0.4f, J::centredLeft);
        smallText (g, "DRIFTS", 27.0f, kHarmY[r] + 29.0f, 9.0f, 0.4f, J::centredLeft);
    }
    frame (g, kRX, kAY, kRW, 92.0f, "DRIFT");
    frame (g, kRX, 210.0f, kRW, 96.0f, "THE 16 STEPS");
    stroke (g, 14.5f + kAW, 140.0f, kRX, 140.0f);
    arrow (g, 14.5f + kAW + 1.5f, 140.0f, 'l');
    stroke (g, 14.5f + kAW, 258.0f, kRX, 258.0f);
    arrow (g, kRX - 1.5f, 258.0f, 'r');

    // The steps run down into both channels
    stroke (g, 764.0f, 306.0f, 764.0f, kBus);
    stroke (g, kCh1X, kBus, kCh2X, kBus);
    for (float x : { kCh1X, kCh2X })
    {
        stroke (g, x, kBus, x, kBY);
        arrow (g, x, kBY - 1.5f);
    }
    node (g, 764.0f, kBus);

    // Row B: pitch > clock > channel 1
    frame (g, kPitch.x, kBY, kPitch.w, kBH, "PITCH");
    frame (g, kClock.x, kBY, kClock.w, kBH, dotted ("CLOCK \xc2\xb7 PATTERN"));
    frame (g, kCh[0].x, kBY, kCh[0].w, kBH, "CHANNEL 1");
    frame (g, kCh[1].x, kBY, kCh[1].w, kBH, "CHANNEL 2");
    for (const auto& [from, to] : { std::pair<float, float> { kPitch.right(), kClock.x }, { kClock.right(), kCh[0].x } })
    {
        stroke (g, from, kFlowY, to, kFlowY);
        arrow (g, to - 1.5f, kFlowY, 'r');
    }
    label (g, "COARSE", 66, kBY + 76);
    label (g, "FINE", 154, kBY + 76);
    for (int c = 0; c < 2; ++c)
    {
        scopeBox (g, kScopes[c]);
        label (g, "LEVEL", kCh[c].x + 32, kBY + 136);
    }
    smallText (g, "CLOCK", kCh[0].centre(), kBY + 80, 9.5f, 1.2f, J::centred, text());
    smallText (g, dotted ("NOTE \xc3\x97 16"), kCh[0].centre(), kBY + 98, 9.5f, 0.4f);

    // Row C: both channels run down into the filter, and on to the output
    stroke (g, kCh1X, kBY + kBH, kCh1X, kCY);
    arrow (g, kCh1X, kCY - 1.5f);
    stroke (g, kCh2X, kBY + kBH, kCh2X, kBus2);
    stroke (g, kCh1X, kBus2, kCh2X, kBus2);
    node (g, kCh1X, kBus2);
    frame (g, kVoices.x, kCY, kVoices.w, kCH, "VOICES");
    frame (g, kEnv.x, kCY, kEnv.w, kCH, "ENVELOPE");
    frame (g, kFilter.x, kCY, kFilter.w, kCH, "FILTER", 36.0f);
    frame (g, kOutput.x, kCY, kOutput.w, kCH, "OUTPUT");
    stroke (g, kFilter.right(), kCY + 34.0f, kOutput.x, kCY + 34.0f);
    arrow (g, kOutput.x - 1.5f, kCY + 34.0f, 'r');
    label (g, "GLIDE", 122, kSmallY + 27);
    const char* filt[4] = { "CUTOFF", "RES", "ENV", "KEYS" };
    for (int k = 0; k < 4; ++k) label (g, filt[k], kFilterX + kFilterStep * (float) k, kSmallY + 28);
    scopeBox (g, kScopes[vMix]);
    smallText (g, "LEVEL", 775.0f, kCY + 107, 9.0f, 1.0f);
    label (g, "VOLUME", 868, kSmallY + 29);
}

// ================================================================================================ editor

FourareaAudioProcessorEditor::FourareaAudioProcessorEditor (FourareaAudioProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    panel.attachPopups (this);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void FourareaAudioProcessorEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = FourareaAudioProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) panelH * s));
}

void FourareaAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (window());
}

void FourareaAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / (float) panelW;
    panel.setTransform (juce::AffineTransform::scale (s));
}
