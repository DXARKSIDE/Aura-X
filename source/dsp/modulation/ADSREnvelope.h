// =============================================================================
//  Aura X — dsp/modulation/ADSREnvelope.h
//
//  Analog-style ADSR. Attack is convex, decay/release exponential — matching
//  the RC-curve feel of hardware envelopes rather than linear segments.
//  Retrigger-safe: attack always starts from the current level, so fast
//  re-strikes never click. The engine instantiates six of these per voice
//  (ENV1 hard-wired to amp; ENV2–6 free modulation sources).
// =============================================================================
#pragma once

#include <cmath>
#include <algorithm>

namespace aura::dsp {

class ADSREnvelope
{
public:
    enum class Stage { Idle, Attack, Decay, Sustain, Release };

    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = static_cast<float> (sampleRate);
        recalc();
    }

    void setAttack  (float seconds) noexcept { attackTime_  = std::max (0.001f, seconds); recalc(); }
    void setDecay   (float seconds) noexcept { decayTime_   = std::max (0.001f, seconds); recalc(); }
    void setSustain (float level01) noexcept { sustain_     = std::clamp (level01, 0.0f, 1.0f); }
    void setRelease (float seconds) noexcept { releaseTime_ = std::max (0.001f, seconds); recalc(); }

    void noteOn() noexcept  { stage_ = Stage::Attack; }
    void noteOff() noexcept { if (stage_ != Stage::Idle) stage_ = Stage::Release; }
    void kill() noexcept    { stage_ = Stage::Idle; level_ = 0.0f; }

    [[nodiscard]] bool  isActive() const noexcept { return stage_ != Stage::Idle; }
    [[nodiscard]] Stage stage()    const noexcept { return stage_; }
    [[nodiscard]] float level()    const noexcept { return level_; }

    float process() noexcept
    {
        switch (stage_)
        {
            case Stage::Idle:
                return 0.0f;

            case Stage::Attack:
                // Exponential approach to an overshoot target (1.26) crossed
                // at 1.0 -> convex analog attack shape.
                level_ += attackCoeff_ * (1.26f - level_);
                if (level_ >= 1.0f) { level_ = 1.0f; stage_ = Stage::Decay; }
                return level_;

            case Stage::Decay:
                level_ += decayCoeff_ * (sustain_ - level_);
                if (level_ - sustain_ < 1.0e-4f) { level_ = sustain_; stage_ = Stage::Sustain; }
                return level_;

            case Stage::Sustain:
                level_ = sustain_;
                return level_;

            case Stage::Release:
                level_ += releaseCoeff_ * (0.0f - level_);
                if (level_ < 1.0e-4f) { level_ = 0.0f; stage_ = Stage::Idle; }
                return level_;
        }
        return 0.0f;
    }

private:
    static float coeffFor (float timeSeconds, float sampleRate) noexcept
    {
        // Reach ~99.99% of target in `timeSeconds`.
        return 1.0f - std::exp (-9.21f / (timeSeconds * sampleRate)); // ln(1e4)≈9.21
    }

    void recalc() noexcept
    {
        // Attack approaches an overshoot target of 1.26 and switches at 1.0.
        // Solve (1-c)^(T*sr) = 1 - 1/1.26 so 1.0 is crossed at exactly T:
        // c = 1 - exp(ln(0.2063)/ (T*sr)) = 1 - exp(-1.5805 / (T*sr)).
        attackCoeff_  = std::min (1.0f,
            1.0f - std::exp (-1.5805f / (attackTime_ * sampleRate_)));
        decayCoeff_   = coeffFor (decayTime_,   sampleRate_);
        releaseCoeff_ = coeffFor (releaseTime_, sampleRate_);
    }

    float sampleRate_ = 44100.0f;
    float attackTime_ = 0.005f, decayTime_ = 0.2f, sustain_ = 0.8f, releaseTime_ = 0.15f;
    float attackCoeff_ = 0.01f, decayCoeff_ = 0.001f, releaseCoeff_ = 0.001f;
    float level_ = 0.0f;
    Stage stage_ = Stage::Idle;
};

} // namespace aura::dsp
