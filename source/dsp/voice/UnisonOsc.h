// =============================================================================
//  Aura X — dsp/voice/UnisonOsc.h
//
//  One oscillator slot of a voice: up to kMaxUnison partials of either the
//  analog or wavetable engine, with detune spread, stereo panning, per-partial
//  phase randomization, and analog drift (slow per-partial pitch random walk).
//
//  Detune layout: partials are spread symmetrically in [-1, 1] with the
//  center partial (odd counts) exactly on pitch — keeps unison chords in tune.
//  Stereo: partials alternate across the field, scaled by stereoSpread, with
//  constant-power pan laws.
// =============================================================================
#pragma once

#include <array>
#include "../PatchState.h"
#include "../oscillators/Wavetable.h"
#include "../core/Random.h"

namespace aura::dsp {

struct StereoSample { float l = 0.0f, r = 0.0f; };

class UnisonOsc
{
public:
    void prepare (double sampleRate, uint32_t seed) noexcept
    {
        sampleRate_ = sampleRate;
        rng_ = Random (seed);
        for (auto& o : analog_) o.prepare (sampleRate);
        for (auto& o : table_)  o.prepare (sampleRate);
        for (auto& d : drift_)  d = DriftState{};
    }

    void setWavetable (const Wavetable* wt) noexcept
    {
        for (auto& o : table_) o.setTable (wt);
    }

    /// Called at note-on. Applies phase randomization and computes static
    /// per-partial detune/pan layout.
    void noteOn (const OscParams& p, float baseFreq) noexcept
    {
        count_ = std::clamp (p.unisonVoices, 1, kMaxUnison);
        for (int i = 0; i < count_; ++i)
        {
            layoutPartial (p, i);
            const float ph = p.phaseRandom * rng_.next();
            analog_[i].resetPhase (ph);
            table_[i].resetPhase (ph);
        }
        updateFrequency (p, baseFreq);
        applyShape (p);
    }

    /// Per-block parameter refresh (shape/bend/morph can move under modulation).
    void update (const OscParams& p, float baseFreq) noexcept
    {
        count_ = std::clamp (p.unisonVoices, 1, kMaxUnison);
        for (int i = 0; i < count_; ++i)
            layoutPartial (p, i);
        updateFrequency (p, baseFreq);
        applyShape (p);
    }

    /// Render one stereo sample. pmInput in cycles; syncTrigger as in
    /// AnalogOscillator::process. pitchMul scales all partial frequencies
    /// (glide / per-sample pitch modulation). morph01 < 0 uses p.wtMorph,
    /// otherwise overrides it (mod matrix). Returns stereo output and writes
    /// the mono sum (pre-pan) to monoOut for FM/ring consumers.
    StereoSample process (const OscParams& p, float pmInput, float syncTrigger,
                          float& monoOut, float pitchMul = 1.0f,
                          float morph01 = -1.0f) noexcept
    {
        const float morph = morph01 >= 0.0f ? morph01 : p.wtMorph;
        StereoSample out;
        monoOut = 0.0f;
        const float norm = 1.0f / std::sqrt (static_cast<float> (count_));

        for (int i = 0; i < count_; ++i)
        {
            // Analog drift: slow random-walk detune, retargeted periodically.
            auto& d = drift_[i];
            if (--d.counter <= 0)
            {
                d.counter = kDriftInterval;
                d.target  = rng_.nextBipolar();
            }
            d.value += 0.0008f * (d.target - d.value);
            const float driftRatio = 1.0f + d.value * p.drift * 0.0015f; // ±~2.6 cents max

            const float f = partialFreq_[i] * driftRatio * pitchMul;
            float s;
            if (p.source == OscSource::Analog)
            {
                analog_[i].setFrequency (f);
                s = analog_[i].process (pmInput, syncTrigger);
            }
            else
            {
                table_[i].setFrequency (f);
                table_[i].setMorph (morph);
                s = table_[i].process (pmInput, syncTrigger);
            }
            monoOut += s * norm;
            out.l   += s * gainL_[i] * norm;
            out.r   += s * gainR_[i] * norm;
        }
        return out;
    }

    /// Wrap offset of the center partial (hard-sync master signal).
    [[nodiscard]] float masterWrapOffset (const OscParams& p) const noexcept
    {
        return p.source == OscSource::Analog ? analog_[0].wrapOffset() : -1.0f;
    }

private:
    struct DriftState { float value = 0.0f, target = 0.0f; int counter = 0; };
    static constexpr int kDriftInterval = 4800; // retarget ~10x/sec at 48k

    void layoutPartial (const OscParams& p, int i) noexcept
    {
        // Symmetric detune position in [-1, 1]; single partial sits at 0.
        const float pos = count_ == 1
            ? 0.0f
            : -1.0f + 2.0f * static_cast<float> (i) / static_cast<float> (count_ - 1);
        detunePos_[i] = pos;

        // Constant-power pan from spread.
        const float pan = std::clamp (p.pan + pos * p.stereoSpread, -1.0f, 1.0f);
        const auto g = equalPower (0.5f * (pan + 1.0f));
        gainL_[i] = g.a;
        gainR_[i] = g.b;
    }

    void updateFrequency (const OscParams& p, float baseFreq) noexcept
    {
        const float noteOffset = static_cast<float> (p.octave * 12 + p.semitones)
                               + p.fineCents * 0.01f;
        const float tuned = baseFreq * std::exp2 (noteOffset / 12.0f);
        const float detuneCents = p.unisonDetune * 50.0f;
        for (int i = 0; i < count_; ++i)
            partialFreq_[i] = tuned * std::exp2 (detunePos_[i] * detuneCents / 1200.0f);
    }

    void applyShape (const OscParams& p) noexcept
    {
        for (int i = 0; i < count_; ++i)
        {
            analog_[i].setWave (p.wave);
            analog_[i].setBend (p.bend);
            analog_[i].setPulseWidth (p.pulseWidth);
        }
    }

    double sampleRate_ = 44100.0;
    Random rng_;
    int count_ = 1;
    std::array<AnalogOscillator,    kMaxUnison> analog_;
    std::array<WavetableOscillator, kMaxUnison> table_;
    std::array<DriftState, kMaxUnison> drift_;
    std::array<float, kMaxUnison> detunePos_ {}, partialFreq_ {}, gainL_ {}, gainR_ {};
};

} // namespace aura::dsp
