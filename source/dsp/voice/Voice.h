// =============================================================================
//  Aura X — dsp/voice/Voice.h
//
//  One polyphonic voice. Signal flow (Phase 3):
//
//    OscB(unison) ──┬────────────────────────────┐
//        │ FM (B→A, 1-sample feedback)           │
//    OscA(unison) ──┼──> mix <── ring (A×B) <────┘
//    Sub ───────────┤
//    Noise ─────────┘
//                    └─> FilterSection (dual stereo, serial/parallel)
//                        └─> ENV1 × velocity × mod ─> pan ─> stereo out
//
//  Modulation (Phase 3): every sample, the voice evaluates all sources
//  (6 envelopes, 8 LFOs, velocity, key follow, per-note random, wheel,
//  aftertouch, MPE pressure/slide, chaos, macros), accumulates the active
//  routes from the CompactRoutes snapshot, and applies the sums to pitch,
//  morph, levels, FM/ring, cutoffs, res/drive, blend, amp, and pan.
//  MPE per-note pitch bend is smoothed (5 ms) and added in semitone space.
// =============================================================================
#pragma once

#include "UnisonOsc.h"
#include "../modulation/ADSREnvelope.h"
#include "../modulation/LFO.h"
#include "../modulation/ModDefs.h"
#include "../filters/FilterSection.h"
#include "../core/SmoothedParam.h"

namespace aura::dsp {

class Voice
{
public:
    void prepare (double sampleRate, uint32_t seed)
    {
        sampleRate_ = static_cast<float> (sampleRate);
        rng_ = Random (seed ^ 0x1234ABCDu);
        oscA_.prepare (sampleRate, seed);
        oscB_.prepare (sampleRate, seed ^ 0x5F3759DFu);
        sub_.prepare (sampleRate);
        noise_.prepare (sampleRate, seed ^ 0xBADC0FFEu);
        filters_.prepare (sampleRate);
        for (auto& e : env_) e.prepare (sampleRate);
        uint32_t lseed = seed ^ 0x00C0FFEEu;
        for (auto& l : lfo_) l.prepare (sampleRate, lseed += 0x9E3779B9u);
        cutoff1Sm_.prepare (sampleRate, 5.0f);
        cutoff2Sm_.prepare (sampleRate, 5.0f);
        levelASm_.prepare (sampleRate, 15.0f);
        levelBSm_.prepare (sampleRate, 15.0f);
        bendSm_.prepare (sampleRate, 5.0f);
        active_ = false;
    }

    void setWavetables (const Wavetable* a, const Wavetable* b) noexcept
    {
        oscA_.setWavetable (a);
        oscB_.setWavetable (b);
    }

    void setNoiseSample (const std::vector<float>* s, float rateRatio) noexcept
    {
        noise_.setSample (s, rateRatio);
    }

    void noteOn (const PatchState& p, int midiNote, float velocity,
                 float glideFromNote = -1.0f, int channel = 1) noexcept
    {
        note_     = midiNote;
        channel_  = std::clamp (channel, 1, 16);
        velocity_ = velocity;
        age_      = 0;
        active_   = true;
        released_ = false;
        prevB_    = 0.0f;
        noteRandom_ = rng_.nextBipolar();

        const bool gliding = glideFromNote >= 0.0f && p.glideSeconds > 1.0e-4f;
        glideNote_  = gliding ? glideFromNote : static_cast<float> (midiNote);
        glideCoeff_ = gliding
            ? 1.0f - std::exp (-9.21f / (p.glideSeconds * sampleRate_))
            : 1.0f;
        baseFreq_ = midiToFreq (glideNote_);

        oscA_.noteOn (p.oscA, baseFreq_);
        oscB_.noteOn (p.oscB, baseFreq_);
        sub_.setShape (p.subShape);
        sub_.setOctave (p.subOctave);
        sub_.setNoteFrequency (baseFreq_);
        sub_.resetPhase();
        noise_.setMode (p.noiseMode);
        noise_.resetSamplePosition();
        filters_.reset();

        applyEnvParams (p);
        update (p);
        cutoff1Sm_.snap (cutoff1Sm_.target());
        cutoff2Sm_.snap (cutoff2Sm_.target());
        levelASm_.snap (p.oscA.level);
        levelBSm_.snap (p.oscB.level);
        bendSm_.snap (0.0f);
        for (auto& e : env_) e.noteOn();
        for (int i = 0; i < PatchState::kNumLfos; ++i)
            lfo_[i].noteOn (p.lfo[i]);
    }

    void noteOff() noexcept
    {
        released_ = true;
        for (auto& e : env_) e.noteOff();
    }

    void kill() noexcept
    {
        active_ = false;
        for (auto& e : env_) e.kill();
    }

    /// Per-block parameter refresh (cheap; called before render).
    void update (const PatchState& p) noexcept
    {
        baseFreq_ = midiToFreq (glideNote_);
        oscA_.update (p.oscA, baseFreq_);
        oscB_.update (p.oscB, baseFreq_);
        sub_.setShape (p.subShape);
        sub_.setOctave (p.subOctave);
        sub_.setNoteFrequency (baseFreq_);
        noise_.setMode (p.noiseMode);

        filters_.setModes (p.filter1.mode, p.filter2.mode);
        filters_.setResonances (p.filter1.resonance, p.filter2.resonance);
        filters_.setDrives (p.filter1.drive, p.filter2.drive);
        filters_.setRouting (p.filterRouting);
        filters_.setBlend (p.filterBlend);
        applyEnvParams (p);

        const float key = static_cast<float> (note_ - 60);
        cutoff1Sm_.setTarget (p.filter1.cutoffHz * std::exp2 (p.filter1.keyTrack * key / 12.0f));
        cutoff2Sm_.setTarget (p.filter2.cutoffHz * std::exp2 (p.filter2.keyTrack * key / 12.0f));
        levelASm_.setTarget (p.oscA.level);
        levelBSm_.setTarget (p.oscB.level);
    }

    /// Render `numSamples` and ADD into stereo buffers.
    bool render (const PatchState& p, const ModContext& ctx,
                 float* outL, float* outR, int numSamples) noexcept
    {
        if (! active_)
            return false;

        const bool f1On = p.filter1.enabled, f2On = p.filter2.enabled;
        const float envOct1 = p.filter1.envAmount * 5.0f;
        const float envOct2 = p.filter2.envAmount * 5.0f;
        const float targetNote = static_cast<float> (note_);
        const float blockNote  = glideNote_;
        const auto& ch = ctx.channels[static_cast<size_t> (channel_)];
        const auto& routes = ctx.routes;
        const bool anyMod = routes.count > 0;

        // Static (per-block) source values.
        float src[kNumModSources];
        src[static_cast<int> (ModSource::None)]        = 0.0f;
        src[static_cast<int> (ModSource::Velocity)]    = velocity_;
        src[static_cast<int> (ModSource::KeyFollow)]   = static_cast<float> (note_ - 60) / 60.0f;
        src[static_cast<int> (ModSource::NoteRandom)]  = noteRandom_;
        src[static_cast<int> (ModSource::ModWheel)]    = ctx.modWheel;
        src[static_cast<int> (ModSource::Aftertouch)]  = ctx.aftertouch;
        src[static_cast<int> (ModSource::MpePressure)] = ch.pressure;
        src[static_cast<int> (ModSource::MpeSlide)]    = ch.slide;
        src[static_cast<int> (ModSource::Chaos)]       = ctx.chaos;
        for (int m = 0; m < 4; ++m)
            src[static_cast<int> (ModSource::Macro1) + m] = ctx.macros[m];

        for (int n = 0; n < numSamples; ++n)
        {
            // --- Sources: envelopes and LFOs ---------------------------------
            float envVals[PatchState::kNumEnvelopes];
            for (int i = 0; i < PatchState::kNumEnvelopes; ++i)
            {
                envVals[i] = env_[i].process();
                src[static_cast<int> (ModSource::Env1) + i] = envVals[i];
            }
            for (int i = 0; i < PatchState::kNumLfos; ++i)
                src[static_cast<int> (ModSource::Lfo1) + i] =
                    lfo_[i].process (p.lfo[i], &p.lfoDrawn[i], ctx.bpm);

            // --- Accumulate routes -------------------------------------------
            float acc[kNumModDests] = {};
            for (int r = 0; r < routes.count; ++r)
            {
                const auto& e = routes.entries[static_cast<size_t> (r)];
                acc[e.dest] += src[e.src] * e.depth;
            }
            auto a = [&acc] (ModDest d) { return acc[static_cast<int> (d)]; };

            // --- Pitch: glide + MPE bend + matrix ----------------------------
            if (glideCoeff_ < 1.0f && std::fabs (targetNote - glideNote_) > 1.0e-3f)
                glideNote_ += glideCoeff_ * (targetNote - glideNote_);
            else
                glideNote_ = targetNote;

            bendSm_.setTarget (ch.bendSemis);
            const float bendSemis   = bendSm_.next();
            const float globalSemis = (glideNote_ - blockNote) + bendSemis
                                    + a (ModDest::GlobalPitch) * 24.0f;
            const float pitchMulA = std::exp2 ((globalSemis + a (ModDest::OscAPitch) * 24.0f) * (1.0f / 12.0f));
            const float pitchMulB = std::exp2 ((globalSemis + a (ModDest::OscBPitch) * 24.0f) * (1.0f / 12.0f));

            // --- Oscillators ---------------------------------------------------
            const float fmAmt = std::clamp (p.fmAmount + a (ModDest::FmAmount), 0.0f, 1.0f);
            const float pmA = fmAmt * prevB_ * 0.5f;
            const float morphA = anyMod && routes.hits (ModDest::OscAMorph)
                ? std::clamp (p.oscA.wtMorph + a (ModDest::OscAMorph), 0.0f, 1.0f) : -1.0f;
            const float morphB = anyMod && routes.hits (ModDest::OscBMorph)
                ? std::clamp (p.oscB.wtMorph + a (ModDest::OscBMorph), 0.0f, 1.0f) : -1.0f;

            float aMono = 0.0f;
            const StereoSample sa = oscA_.process (p.oscA, pmA, -1.0f, aMono, pitchMulA, morphA);
            const float syncB = p.hardSync ? oscA_.masterWrapOffset (p.oscA) : -1.0f;
            float bMono = 0.0f;
            const StereoSample sb = oscB_.process (p.oscB, 0.0f, syncB, bMono, pitchMulB, morphB);
            prevB_ = bMono;

            // --- Mix ------------------------------------------------------------
            const float lvlA = levelASm_.next() * std::max (0.0f, 1.0f + a (ModDest::OscALevel));
            const float lvlB = levelBSm_.next() * std::max (0.0f, 1.0f + a (ModDest::OscBLevel));
            float l = 0.0f, r = 0.0f;
            if (p.oscA.enabled) { l += sa.l * lvlA; r += sa.r * lvlA; }
            if (p.oscB.enabled) { l += sb.l * lvlB; r += sb.r * lvlB; }
            const float ringAmt = std::clamp (p.ringAmount + a (ModDest::RingAmount), 0.0f, 1.0f);
            if (ringAmt > 0.0f)
            {
                const float ring = aMono * bMono * ringAmt;
                l += ring; r += ring;
            }
            if (p.subEnabled)
            {
                const float s = sub_.process() * p.subLevel
                              * std::max (0.0f, 1.0f + a (ModDest::SubLevel));
                l += s; r += s;
            }
            if (p.noiseEnabled)
            {
                const float nz = noise_.process() * p.noiseLevel
                               * std::max (0.0f, 1.0f + a (ModDest::NoiseLevel));
                l += nz; r += nz;
            }

            // --- Dual filter -----------------------------------------------------
            filters_.setCutoffs (
                cutoff1Sm_.next() * std::exp2 (envOct1 * envVals[1] + a (ModDest::Filter1Cutoff) * 5.0f),
                cutoff2Sm_.next() * std::exp2 (envOct2 * envVals[2] + a (ModDest::Filter2Cutoff) * 5.0f));
            if (anyMod && (routes.hits (ModDest::Filter1Res) || routes.hits (ModDest::Filter2Res)))
                filters_.setResonances (
                    std::clamp (p.filter1.resonance + a (ModDest::Filter1Res), 0.0f, 1.0f),
                    std::clamp (p.filter2.resonance + a (ModDest::Filter2Res), 0.0f, 1.0f));
            if (anyMod && (routes.hits (ModDest::Filter1Drive) || routes.hits (ModDest::Filter2Drive)))
                filters_.setDrives (
                    std::clamp (p.filter1.drive + a (ModDest::Filter1Drive), 0.0f, 1.0f),
                    std::clamp (p.filter2.drive + a (ModDest::Filter2Drive), 0.0f, 1.0f));
            if (anyMod && routes.hits (ModDest::FilterBlend))
                filters_.setBlend (std::clamp (p.filterBlend + a (ModDest::FilterBlend), 0.0f, 1.0f));
            filters_.process (l, r, f1On, f2On);

            // --- Amp + pan ---------------------------------------------------------
            const float amp = envVals[0] * velocity_
                            * std::max (0.0f, 1.0f + a (ModDest::AmpGain));
            const float panMod = std::clamp (a (ModDest::Pan), -1.0f, 1.0f);
            const float gl = panMod > 0.0f ? 1.0f - panMod : 1.0f;
            const float gr = panMod < 0.0f ? 1.0f + panMod : 1.0f;
            outL[n] += sanitize (l * amp * gl);
            outR[n] += sanitize (r * amp * gr);

            if (! env_[0].isActive())
            {
                active_ = false;
                return false;
            }
        }
        age_ += static_cast<uint64_t> (numSamples);
        return true;
    }

    [[nodiscard]] bool     isActive()   const noexcept { return active_; }
    [[nodiscard]] bool     isReleased() const noexcept { return released_; }
    [[nodiscard]] int      note()       const noexcept { return note_; }
    [[nodiscard]] int      channel()    const noexcept { return channel_; }
    [[nodiscard]] float    glideNote()  const noexcept { return glideNote_; }
    [[nodiscard]] uint64_t age()        const noexcept { return age_; }

private:
    void applyEnvParams (const PatchState& p) noexcept
    {
        for (int i = 0; i < PatchState::kNumEnvelopes; ++i)
        {
            env_[i].setAttack  (p.env[i].attack);
            env_[i].setDecay   (p.env[i].decay);
            env_[i].setSustain (p.env[i].sustain);
            env_[i].setRelease (p.env[i].release);
        }
    }

    float sampleRate_ = 44100.0f;
    Random rng_;
    UnisonOsc oscA_, oscB_;
    SubOscillator sub_;
    NoiseOscillator noise_;
    FilterSection filters_;
    ADSREnvelope env_[PatchState::kNumEnvelopes];
    LFO lfo_[PatchState::kNumLfos];
    SmoothedParam cutoff1Sm_, cutoff2Sm_, levelASm_, levelBSm_, bendSm_;

    int note_ = -1, channel_ = 1;
    float velocity_ = 0.0f, baseFreq_ = 440.0f;
    float glideNote_ = 60.0f, glideCoeff_ = 1.0f;
    float noteRandom_ = 0.0f;
    float prevB_ = 0.0f;
    uint64_t age_ = 0;
    bool active_ = false, released_ = false;
};

} // namespace aura::dsp
