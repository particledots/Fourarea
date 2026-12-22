#include "fourarea/Engine.h"
#include "fourarea/Pitch.h"

#include <algorithm>
#include <cmath>

// Voices, notes, envelope, smoothing, Quality switching and scopes are copied from TZULATOR's engine; the filter is
// Hashigo LPF's. The steps, the two channels, the drift and the slow pattern are new.

namespace fourarea
{
namespace
{
    // The two channels into the filter (kept well below where it saturates), and the filter into the sum.
    constexpr float kChannelGain = 0.4f;
    constexpr float kVoiceGain = 1.5f;
    constexpr double kPi = 3.14159265358979323846;

    inline float noteToHz (float note) { return 440.0f * std::exp2 ((note - 69.0f) * (1.0f / 12.0f)); }
    inline float envTime (float knob) { return 0.001f * std::pow (10000.0f, std::clamp (knob, 0.0f, 1.0f)); }   // 1 ms .. 10 s
    inline float smoothCoef (double seconds, double rate) { return (float) (1.0 - std::exp (-1.0 / (seconds * rate))); }
    // Glide knob to time: 0 = off, then 2 ms .. 2 s (exponential, so the short times get most of the knob).
    inline float glideSeconds (float knob) { return 0.002f * std::pow (1000.0f, std::clamp (knob, 0.0f, 1.0f)); }
    inline int clampInt (int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
}

float Engine::Envelope::next (float attackStep, float decayCoef, float sustain, float releaseCoef)
{
    switch (stage)
    {
        case Attack:
            level += attackStep;
            if (level >= 1.0f) { level = 1.0f; stage = Decay; }
            break;
        case Decay:
        case Sustain:
            level = sustain + (level - sustain) * decayCoef;
            if (stage == Decay && std::fabs (level - sustain) < 1.0e-4f) stage = Sustain;
            break;
        case Release:
            level *= releaseCoef;
            if (level < 1.0e-5f) { level = 0.0f; stage = Idle; }
            break;
        case Idle:
        default:
            level = 0.0f;
            break;
    }
    return level;
}

Engine::Engine()
{
    for (auto& buf : scopeBuf)
        for (auto& v : buf)
            v.store (0.0f, std::memory_order_relaxed);
    for (auto& v : shownStep) v.store (0.0f, std::memory_order_relaxed);
    for (auto& v : shownPattern) v.store (0, std::memory_order_relaxed);
}

int Engine::voiceLimit() const
{
    if (params.ampMode == AmpDrone) return 1;
    return clampInt (params.voices + 1, 1, kMaxVoices);
}

double Engine::stepBeats() const { return kStepBeats[clampInt (params.stepLength, 0, kNumStepLengths - 1)]; }

void Engine::prepare (double sampleRate, int /*maxBlockSize*/)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    for (int k = 0; k < 3; ++k) decim[k].prepare (sr, 1 << (k + 1));    // 2x, 4x, 8x
    factor = factorFor (params.quality);
    decimIdx = factor == 2 ? 0 : (factor == 4 ? 1 : 2);
    osRate = sr * factor;
    qGain = 1.0f;
    qStep = (float) (1.0 / (0.004 * sr));            // 4 ms fade when the quality changes
    stealStep = (float) (1.0 / (0.003 * sr));        // 3 ms fade of a stolen voice

    const float knob = smoothCoef (0.015, sr);
    auto start = [knob] (Smooth& s, float v) { s.coef = knob; s.v = v; };
    start (sCoarse, params.coarse);
    start (sFine, params.fine);
    start (sLevel1, params.ch[0].level);
    start (sLevel2, params.ch[1].level);
    start (sCutoff, params.cutoff);
    start (sRes, params.resonance);
    start (sFiltEnv, params.filterEnv);
    start (sKeys, params.filterKeys);
    start (sToFilter, params.toFilter);
    start (sSlow, isSlow (params) ? 1.0f : 0.0f);
    start (sVolume, params.volume);
    sPatFilter.coef = smoothCoef (0.0015, sr); sPatFilter.v = 0.0f;      // rounds the pattern's jumps of the cutoff
    sBend.coef = smoothCoef (0.005, sr); sBend.v = bendTarget;
    velCoef = smoothCoef (0.002, sr);
    ampCoef = smoothCoef (0.001, sr);
    dcCoef = (float) (1.0 - 2.0 * kPi * 5.0 / sr);   // removes DC (below about 5 Hz)
    scopeEvery = std::max (1, (int) std::lround (sr / 48000.0));
    shownScopeRate.store (sr / (double) scopeEvery, std::memory_order_relaxed);

    lastLimit = voiceLimit();
    reset();
}

void Engine::setFactor (int f)
{
    factor = f;
    decimIdx = f == 2 ? 0 : (f == 4 ? 1 : 2);
    osRate = sr * factor;
    decim[decimIdx].reset();
    silentFor = 0;
    qHold = decim[decimIdx].numTaps() / factor + 8;
}

void Engine::reset()
{
    for (auto& v : voices)
    {
        v.ch1.clear();
        v.ch2.clear();
        v.filter.clear();
        v.q = v.qPattern = QCache();
        v.env = Envelope();
        v.amp = 0.0f;
        v.gate = false; v.stealing = false; v.fade = 1.0f; v.pendingNote = -1;
        v.noteReset1 = v.noteReset2 = false;
        v.played = false; v.jumpPitch = true; v.pitch = (double) v.note;
        v.patternOffset = 0.0f;
    }
    for (auto& d : decim) d.reset();
    dcX = dcY = 0.0f;
    silentFor = 0;
    qHold = 0;
    stackSize = 0;
    drift.reset();
    for (int h = 0; h < kNumHarmonics; ++h)
    {
        knobNow[h] = params.harmonic[h];
        driftOn[h] = params.drifts[h] ? 1.0f : 0.0f;
    }
    driftAmt = params.driftAmount;
    driftSpr = params.driftSpread;
    drift.next (0.0, driftSpr, params.driftShape, driftNow);
    {
        float k[kNumHarmonics];
        for (int h = 0; h < kNumHarmonics; ++h) k[h] = std::clamp (knobNow[h] + driftOn[h] * driftAmt * driftNow[h], -1.0f, 1.0f);
        steps::compute (weights, k, step);
        for (float& s : stepInc) s = 0.0f;
        for (int i = 0; i < kNumSteps; ++i) shownStep[(size_t) i].store (step[i], std::memory_order_relaxed);
    }
    controlIn = 0;
    beat = 0.0;
    lastBeat = lastBar = -1.0e9;
    noteGrid[0] = noteGrid[1] = 0.0;
    patternAt[0] = patternAt[1] = 0;
    patternHeld = step[0];
    patternOn = false;
    toPitchNow = params.toPitch;
    startSeen[0] = startSeen[1] = 0.0f;
}

float Engine::quantized (QCache& q, float offset, int snap, int baseNote) const
{
    if (snap == pitch::SnapOff && params.scale == 0)
        return std::clamp (offset, -pitch::kCoarseRange, pitch::kCoarseRange);
    if (std::fabs (q.coarse - offset) > 1.0e-4f || q.base != baseNote || q.snap != snap || q.scale != params.scale || q.key != params.key)
    {
        q.coarse = offset; q.base = baseNote; q.snap = snap; q.scale = params.scale; q.key = params.key;
        q.result = pitch::quantize (offset, snap, params.scale, params.key, baseNote);
    }
    return q.result;
}

void Engine::setTransport (double tempo, bool playing, double ppq, double barStart, double beatsPerBar)
{
    bpm = (tempo > 1.0 && tempo < 2000.0) ? tempo : 120.0;
    if (playing)
    {
        // Follow Logic's place; but a difference far smaller than any step is only rounding, and stepping back over the
        // edge of a step because of it would play that step twice.
        if (! hostPlaying || std::fabs (ppq - beat) > 0.002) beat = ppq;
        else beat = std::max (beat, ppq);
        barAt = barStart;
        barLength = beatsPerBar > 0.1 ? beatsPerBar : 4.0;
    }
    hostPlaying = playing;
}

// The knobs (smoothed), the drift and the 16 steps. The steps then glide to their new values over the next 16 samples.
void Engine::control()
{
    const Params& P = params;
    knobCoef = smoothCoef (0.015, sr / kControlEvery);
    driftAmt += knobCoef * (std::clamp (P.driftAmount, 0.0f, 1.0f) - driftAmt);
    driftSpr += knobCoef * (std::clamp (P.driftSpread, 0.0f, 1.0f) - driftSpr);
    toPitchNow += knobCoef * (P.toPitch - toPitchNow);
    if (std::fabs (toPitchNow - P.toPitch) < 1.0e-3f) toPitchNow = P.toPitch;
    float d[kNumHarmonics], k[kNumHarmonics];
    drift.next (std::clamp ((double) P.driftRate, 0.0, 20.0) * kControlEvery / sr, driftSpr, P.driftShape, d);
    for (int h = 0; h < kNumHarmonics; ++h)
    {
        driftNow[h] += knobCoef * (d[h] - driftNow[h]);
        driftOn[h] += knobCoef * ((P.drifts[h] ? 1.0f : 0.0f) - driftOn[h]);
        knobNow[h] += knobCoef * (P.harmonic[h] - knobNow[h]);
        if (std::fabs (knobNow[h] - P.harmonic[h]) < 1.0e-6f) knobNow[h] = P.harmonic[h];
        if (std::fabs (driftOn[h]) < 1.0e-6f) driftOn[h] = 0.0f;
        k[h] = std::clamp (knobNow[h] + driftOn[h] * driftAmt * driftNow[h], -1.0f, 1.0f);
    }
    float target[kNumSteps];
    steps::compute (weights, k, target);
    for (int i = 0; i < kNumSteps; ++i)
    {
        stepInc[i] = (target[i] - step[i]) * (1.0f / (float) kControlEvery);
        shownStep[(size_t) i].store (target[i], std::memory_order_relaxed);
    }
    if (patternOn) patternPitch();
}

// Pattern pitches always land on whole semitones; Pitch Snap Steps, Scale and Key narrow them further.
void Engine::patternPitch()
{
    const float move = patternOn ? toPitchNow * patternHeld : 0.0f;
    for (auto& V : voices)
    {
        if (params.snap == pitch::SnapOff && params.scale == 0)
            V.patternOffset = std::round (move);
        else
        {
            const int snap = params.snap == pitch::SnapOff ? (int) pitch::SnapSemitones : params.snap;
            V.patternOffset = quantized (V.qPattern, params.coarse + move, snap, V.note) - quantized (V.q, params.coarse, params.snap, V.note);
        }
    }
}

// ------------------------------------------------------------------------------------------------ notes

void Engine::assignNote (Voice& V, int note)
{
    V.note = note;
    if (! V.played) V.jumpPitch = true;          // nothing to glide from yet
    V.played = true;
    V.noteReset1 = V.noteReset2 = true;
    // The slow pattern's Reset "Note": this step of the grid becomes the first. (A note played a little early, in the
    // last quarter of a step, belongs to the next one.)
    if (! hostPlaying && (params.ch[0].reset == ResetNote || params.ch[1].reset == ResetNote)) beat = 0.0;
    for (int c = 0; c < 2; ++c)
    {
        const double length = stepBeats() / (c == 0 ? 1.0 : kClock2[clampInt (params.clock2, 0, kNumClocks2 - 1)]);
        noteGrid[c] = std::floor (beat / length + 0.25);
    }
    if (patternOn) patternPitch();
}

void Engine::startVoice (int v, int note, float vel)
{
    Voice& V = voices[v];
    V.age = ++ageCounter;
    scopeVoice = v;
    // A voice that is still sounding with another note fades out first (no click), then starts the new note.
    if (V.env.level > 1.0e-3f && V.note != note)
    {
        V.stealing = true;
        V.pendingNote = note;
        V.pendingVel = vel;
        V.gate = true;
        return;
    }
    V.stealing = false;
    V.pendingNote = -1;
    V.fade = 1.0f;
    assignNote (V, note);
    V.vel = vel;
    if (V.env.stage == Envelope::Idle) V.velNow = vel;
    V.gate = true;
    V.env.gateOn();
}

void Engine::noteOn (int note, float vel)
{
    note = clampInt (note, 0, 127);
    vel = std::clamp (vel, 0.0f, 1.0f);
    const int limit = voiceLimit();

    if (limit == 1)
    {
        // Mono (and Drone): one voice, last note wins; a new note restarts the envelope from where it is (no click).
        int w = 0;
        for (int i = 0; i < stackSize; ++i)
            if (noteStack[i] != note) noteStack[w++] = noteStack[i];
        stackSize = w;
        if (stackSize < 128) noteStack[stackSize++] = note;
        Voice& V = voices[0];
        assignNote (V, note);
        V.vel = vel;
        if (V.env.stage == Envelope::Idle) V.velNow = vel;
        V.gate = true;
        V.stealing = false;
        V.fade = 1.0f;
        V.env.gateOn();
        V.age = ++ageCounter;
        scopeVoice = 0;
        return;
    }

    // Poly. 1. The same note still sounding (held or releasing): play it again on that voice.
    for (int v = 0; v < limit; ++v)
    {
        Voice& V = voices[v];
        const int n = V.stealing ? V.pendingNote : V.note;
        if (n == note && (V.gate || V.env.stage != Envelope::Idle))
        {
            if (V.stealing) { V.pendingVel = vel; V.gate = true; V.age = ++ageCounter; scopeVoice = v; }
            else startVoice (v, note, vel);
            return;
        }
    }
    // 2. A silent voice (the one silent longest); 3. the oldest released voice; 4. the oldest held voice.
    int best = -1;
    for (int pass = 0; pass < 3 && best < 0; ++pass)
    {
        unsigned bestAge = ~0u;
        for (int v = 0; v < limit; ++v)
        {
            const Voice& V = voices[v];
            const bool ok = pass == 0 ? (V.env.stage == Envelope::Idle && ! V.stealing)
                          : pass == 1 ? ! V.gate
                          : true;
            if (ok && V.age < bestAge) { bestAge = V.age; best = v; }
        }
    }
    startVoice (std::max (0, best), note, vel);
}

void Engine::noteOff (int note)
{
    if (voiceLimit() == 1)
    {
        int w = 0;
        bool found = false;
        for (int i = 0; i < stackSize; ++i)
        {
            if (noteStack[i] == note) { found = true; continue; }
            noteStack[w++] = noteStack[i];
        }
        stackSize = w;
        if (! found) return;
        Voice& V = voices[0];
        if (stackSize > 0) assignNote (V, noteStack[stackSize - 1]);   // back to the previous held note (no new attack)
        else { V.gate = false; V.env.gateOff(); }
        return;
    }
    for (auto& V : voices)
    {
        if (V.stealing && V.pendingNote == note && V.gate)
        {
            // released before it started: let the old note finish fading and do not start this one
            V.pendingNote = -1;
            V.gate = false;
        }
        else if (! V.stealing && V.gate && V.note == note)
        {
            V.gate = false;
            V.env.gateOff();
        }
    }
}

void Engine::allNotesOff()
{
    stackSize = 0;
    for (auto& V : voices)
    {
        V.gate = false;
        V.pendingNote = -1;
        V.env.gateOff();
    }
}

// ------------------------------------------------------------------------------------------------ audio

void Engine::scopeCopy (int which, float* dst, int n, int end) const
{
    n = clampInt (n, 0, kScopeSize);
    const int w = end >= 0 ? end : scopeWrite.load (std::memory_order_acquire);
    const auto& buf = scopeBuf[clampInt (which, 0, kNumScopes - 1)];
    for (int i = 0; i < n; ++i)
        dst[i] = buf[(size_t) ((w - n + i) & (kScopeSize - 1))].load (std::memory_order_relaxed);
}

void Engine::process (float* const* out, int numChannels, int numSamples)
{
    const Params& P = params;
    const float attackStep = 1.0f / (envTime (P.envAttack) * (float) sr);
    const float decayCoef = std::exp (-4.0f / (envTime (P.envDecay) * (float) sr));
    const float releaseCoef = std::exp (-4.0f / (envTime (P.envRelease) * (float) sr));
    const float sustain = std::clamp (P.envSustain, 0.0f, 1.0f);
    const bool drone = P.ampMode == AmpDrone;
    const float velAmt = std::clamp (P.velocity, 0.0f, 1.0f);
    const int wantedFactor = factorFor (P.quality);
    const bool scope = scopeActive.load (std::memory_order_relaxed);

    // A change of voice count (or Mono / Drone): voices beyond the new limit are released and fade out.
    const int limit = voiceLimit();
    if (limit != lastLimit)
    {
        for (int v = limit; v < kMaxVoices; ++v) { voices[v].gate = false; voices[v].pendingNote = -1; voices[v].env.gateOff(); }
        if (limit == 1)
        {
            stackSize = 0;
            if (voices[0].gate && ! voices[0].stealing) noteStack[stackSize++] = voices[0].note;
            if (voices[0].stealing) { voices[0].stealing = false; voices[0].fade = 1.0f; voices[0].pendingNote = -1; }
        }
        if (scopeVoice >= limit) scopeVoice = 0;
        lastLimit = limit;
    }

    const bool slow = isSlow (P);
    if (slow != patternOn)
    {
        patternOn = slow;
        patternHeld = step[patternAt[0]];
        patternPitch();
    }
    const int clock2 = clampInt (P.clock2, 0, kNumClocks2 - 1);
    const int reset1 = clampInt (P.ch[0].reset, ResetOff, ResetOsc), reset2 = clampInt (P.ch[1].reset, ResetOff, ResetOsc);
    const int dir1 = clampInt (P.ch[0].direction, DirForward, DirOsc), dir2 = clampInt (P.ch[1].direction, DirForward, DirOsc);
    const double ratio1 = std::clamp ((double) P.ch[0].ratio, 0.01, 64.0), ratio2 = std::clamp ((double) P.ch[1].ratio, 0.01, 64.0);
    const double beatInc = bpm / 60.0 / sr;
    const double length1 = stepBeats(), length2 = length1 / kClock2[clock2];

    const bool glideOn = P.glide > 0.0f;
    const double glideCoef = glideOn ? 1.0 - std::exp (-3.0 / (glideSeconds (P.glide) * sr)) : 1.0;   // about there after the glide time

    float os[kMaxFactor];
    float peakOut = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        // ---- a changed Quality: fade out, switch the oversampling while silent, fade in again
        if (wantedFactor != factor)
        {
            qGain -= qStep;
            if (qGain <= 0.0f) { qGain = 0.0f; setFactor (wantedFactor); }
        }
        else if (qHold > 0)
            --qHold;
        else if (qGain < 1.0f)
            qGain = std::min (1.0f, qGain + qStep);

        // ---- the 16 steps, shared by all voices
        if (--controlIn <= 0) { controlIn = kControlEvery; control(); }
        for (int k = 0; k < kNumSteps; ++k) step[k] += stepInc[k];

        // ---- the bar, the beat and the slow pattern
        beat += beatInc;
        const double beatNumber = std::floor (beat + 1.0e-6);
        const double barNumber = std::floor ((beat - barAt) / barLength + 1.0e-6);
        const double barStart = barAt + barNumber * barLength;     // (told by its place: Logic moves barAt on every bar)
        const bool newBeat = beatNumber != lastBeat, newBar = std::fabs (barStart - lastBar) > 0.01;
        lastBeat = beatNumber;
        lastBar = barStart;
        if (slow)
        {
            auto place = [&] (int c, int reset, double length)
            {
                switch (reset)
                {
                    case ResetNote: return beat / length - noteGrid[c];
                    case ResetBeat: return (beat - beatNumber) / length;
                    case ResetBar:  return (beat - barStart) / length;
                    default:        return beat / length;
                }
            };
            const int at1 = patternStep (std::max (0.0, place (0, reset1, length1)), dir1, reset1 == ResetOsc, ratio1);
            const int at2 = patternStep (std::max (0.0, place (1, reset2, length2)), dir2, reset2 == ResetOsc, ratio2);
            if (at1 != patternAt[0]) { patternAt[0] = at1; patternHeld = step[at1]; patternPitch(); }
            patternAt[1] = at2;
        }

        // ---- controls, once per sample (every continuous control is smoothed; shared by all voices)
        const float bend = sBend.next (bendTarget);
        const float coarse = sCoarse.next (P.coarse);
        const float fine = sFine.next (P.fine);
        const float l1 = sLevel1.next (P.ch[0].level), l2 = sLevel2.next (P.ch[1].level);
        const float level1 = l1 * l1 * kChannelGain, level2 = l2 * l2 * kChannelGain;
        const float cutBase = std::log2 (cutoffHz (sCutoff.next (P.cutoff)));
        const float k = resonanceK (sRes.next (P.resonance));
        const double kD = (double) k, comp = std::sqrt (1.0 + kD);        // makes up half (in dB) of what resonance takes away
        const float filtEnv = sFiltEnv.next (P.filterEnv);
        const float keys = sKeys.next (P.filterKeys);
        const float slowMix = sSlow.next (slow ? 1.0f : 0.0f);
        const float patternCut = slowMix * sToFilter.next (P.toFilter) * sPatFilter.next (slow ? step[patternAt[1]] : sPatFilter.v);

        for (int j = 0; j < factor; ++j) os[j] = 0.0f;
        int nRunning = 0;
        float seen1 = 0.0f, seen2 = 0.0f;

        for (int v = 0; v < kMaxVoices; ++v)
        {
            Voice& V = voices[v];
            const bool isScope = scope && v == scopeVoice;
            const bool droneVoice = drone && v == 0;
            if (V.env.stage == Envelope::Idle && ! V.stealing && ! droneVoice && ! isScope && V.amp < 1.0e-5f)
            {
                V.amp = 0.0f;
                continue;
            }
            ++nRunning;

            // envelope, steal fade and velocity
            float e = V.env.next (attackStep, decayCoef, sustain, releaseCoef);
            if (V.stealing)
            {
                V.fade -= stealStep;
                if (V.fade <= 0.0f)
                {
                    V.fade = 1.0f;
                    V.stealing = false;
                    V.env = Envelope();
                    e = 0.0f;
                    V.amp = 0.0f;
                    if (V.pendingNote >= 0)
                    {
                        assignNote (V, V.pendingNote);
                        V.vel = V.pendingVel;
                        V.velNow = V.vel;
                        V.pendingNote = -1;
                        V.env.gateOn();
                    }
                }
            }
            V.velNow += velCoef * (V.vel - V.velNow);
            const float velGain = 1.0f - velAmt * (1.0f - V.velNow);
            const float ampTarget = droneVoice ? 1.0f : e * velGain;
            V.amp += ampCoef * (ampTarget - V.amp);
            const float amp = V.amp * (V.stealing ? V.fade : 1.0f) * kVoiceGain;

            // Glide: the voice's pitch slides towards its note (and the pattern's)
            const double goal = (double) V.note + (double) V.patternOffset;
            if (glideOn && ! V.jumpPitch)
            {
                V.pitch += glideCoef * (goal - V.pitch);
                if (std::fabs (goal - V.pitch) < 1.0e-4) V.pitch = goal;
            }
            else
                V.pitch = goal;
            V.jumpPitch = false;

            const float q = quantized (V.q, coarse, P.snap, V.note);
            const float at = (float) V.pitch + q + fine + bend;
            const float f = noteToHz (at);
            if (v == scopeVoice) { shownCoarse.store (q, std::memory_order_relaxed); shownHz.store (f, std::memory_order_relaxed); }

            // the filter: Cutoff, the envelope, the note and the pattern
            const float cut = cutBase + filtEnv * (droneVoice ? 1.0f : e) + keys * (at - 60.0f) * (1.0f / 12.0f) + patternCut;
            const double cutHz = std::clamp ((double) std::exp2 (std::clamp (cut, 0.0f, 16.0f)), 10.0, std::min (32000.0, 0.45 * osRate));
            const double g = std::tan (kPi * cutHz / osRate);
            const double G = g / (1.0 + g);

            // the two channels
            const double inc = std::min (8.0, 16.0 * (double) f / osRate);
            Reader::Job j1, j2;
            j1.inc = inc;
            j2.inc = inc * kClock2[clock2];
            if (! slow)
            {
                j1.direction = dir1;
                j2.direction = dir2;
                j1.resetByOsc = reset1 == ResetOsc;
                j2.resetByOsc = reset2 == ResetOsc;
                j1.oscInc = std::min (0.9, j1.inc * (1.0 / 16.0) * ratio1);
                j2.oscInc = std::min (0.9, j2.inc * (1.0 / 16.0) * ratio2);
                j1.resetNow = (reset1 == ResetNote && V.noteReset1) || (reset1 == ResetBeat && newBeat) || (reset1 == ResetBar && newBar);
                j2.resetNow = (reset2 == ResetNote && V.noteReset2) || (reset2 == ResetBeat && newBeat) || (reset2 == ResetBar && newBar);
                j1.restartClock = reset1 == ResetNote;
                j2.restartClock = reset2 == ResetNote;
            }
            V.noteReset1 = V.noteReset2 = false;

            for (int j = 0; j < factor; ++j)
            {
                Ticks half;
                if (clock2 == 0) { j1.half = &half; j2.from = &half; }
                const float a = V.ch1.next (j1, step);
                const float b = V.ch2.next (j2, step);
                j1.resetNow = j2.resetNow = false;
                const double y = V.filter.next ((double) (level1 * a + level2 * b) * comp, G, kD);
                os[j] += amp * (float) y;
                if (isScope)
                {
                    const float place = (float) (factor - 1 - j);
                    if (V.ch1.cycleStarted() >= 0.0f) seen1 = 1.0f + (place + V.ch1.cycleStarted()) / (float) factor;
                    if (V.ch2.cycleStarted() >= 0.0f) seen2 = 1.0f + (place + V.ch2.cycleStarted()) / (float) factor;
                    if (j == factor - 1 && scopeCount == 0)
                    {
                        const int w = scopeWrite.load (std::memory_order_relaxed);
                        scopeBuf[ScopeCh1][(size_t) w].store (a, std::memory_order_relaxed);
                        scopeBuf[ScopeCh2][(size_t) w].store (b, std::memory_order_relaxed);
                    }
                }
            }
        }
        running = nRunning;

        // Nothing running for longer than the filter is long: its memory is all zeros, so its output is 0 (CPU).
        silentFor = nRunning > 0 ? 0 : silentFor + 1;
        float y = silentFor > decim[decimIdx].numTaps() / factor + 4 ? 0.0f : decim[decimIdx].process (os);
        if (! std::isfinite (y))                     // should never happen; if it does, start clean rather than howl
        {
            reset();
            y = 0.0f;
        }
        if (qHold > 0) { dcX = y; dcY = y; }         // (just after a change of quality: no thump from the DC filter)
        const float hp = y - dcX + dcCoef * dcY;     // DC filter (a wave cut short by a reset carries DC)
        dcX = y; dcY = hp;

        const float vol = sVolume.next (P.volume);
        const float sample = hp * (vol * vol * 2.0f) * qGain;   // Volume: 0 = silent, 0.71 = 0 dB, 1 = +6 dB
        for (int c = 0; c < numChannels; ++c)
            out[c][i] = sample;
        peakOut = std::max (peakOut, std::fabs (sample));

        if (scope)
        {
            // (above 48 kHz one sample in two or four is kept; a cycle start in a skipped sample is not lost)
            if (seen1 > 0.0f) startSeen[0] = seen1;
            else if (startSeen[0] > 0.0f) startSeen[0] += 1.0f;
            if (seen2 > 0.0f) startSeen[1] = seen2;
            else if (startSeen[1] > 0.0f) startSeen[1] += 1.0f;
            if (scopeCount == 0)
            {
                const int w = scopeWrite.load (std::memory_order_relaxed);
                scopeBuf[ScopeMix][(size_t) w].store (hp, std::memory_order_relaxed);
                for (int c = 0; c < 2; ++c)
                {
                    const float s = startSeen[c] > 0.0f ? 1.0f + (startSeen[c] - 1.0f) / (float) scopeEvery : 0.0f;
                    scopeBuf[ScopeStart1 + c][(size_t) w].store (s, std::memory_order_relaxed);
                    startSeen[c] = 0.0f;
                }
                scopeWrite.store ((w + 1) & (kScopeSize - 1), std::memory_order_release);
            }
            if (++scopeCount >= scopeEvery) scopeCount = 0;
        }
    }

    for (int c = 0; c < 2; ++c) shownPattern[c].store (patternAt[c], std::memory_order_relaxed);
    if (peakOut > outPeak.load (std::memory_order_relaxed)) outPeak.store (peakOut, std::memory_order_relaxed);
}

} // namespace fourarea
