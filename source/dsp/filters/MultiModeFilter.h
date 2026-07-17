// =============================================================================
//  Aura X — dsp/filters/MultiModeFilter.h
//
//  One filter slot = every Aura X filter model behind a single interface.
//    LP / HP / BP / Notch — TPT SVF (StateVariableFilter)
//    Ladder  — 4-pole transistor ladder, Huovilainen-style tanh stages,
//              2x internal oversampling for stability at high cutoff+res.
//    Diode   — diode-ladder-flavored cascade: stage coupling + softer
//              feedback saturation. Documented approximation, tuned for the
//              acid/303 character rather than circuit exactness.
//    Comb    — tuned feedback comb; cutoff sets the resonant pitch, resonance
//              sets feedback, with a damping LP in the loop.
//    Formant — three parallel BP resonators morphing through A-E-I-O-U;
//              cutoff position (log-mapped) selects the vowel blend.
//
//  Real-time contract: prepare() allocates (comb buffer); process() never does.
//  setCutoff/setResonance are safe to call per sample (modulation).
// =============================================================================
#pragma once

#include <vector>
#include <array>
#include "StateVariableFilter.h"

namespace aura::dsp {

class MultiModeFilter
{
public:
    void prepare (double sampleRate)
    {
        sampleRate_ = static_cast<float> (sampleRate);
        svf_.prepare (sampleRate);
        for (auto& b : formant_) b.prepare (sampleRate);
        combBuffer_.assign (static_cast<size_t> (sampleRate / 20.0) + 4, 0.0f); // down to 20 Hz
        reset();
        setCutoff (1000.0f);
        setResonance (0.2f);
    }

    void reset() noexcept
    {
        svf_.reset();
        s1_ = s2_ = s3_ = s4_ = 0.0f;
        combDamp_ = 0.0f;
        combWrite_ = 0;
        std::fill (combBuffer_.begin(), combBuffer_.end(), 0.0f);
        for (auto& b : formant_) b.reset();
    }

    void setMode (FilterMode m) noexcept
    {
        if (m == mode_)
            return;
        mode_ = m;
        if (m == FilterMode::LowPass || m == FilterMode::HighPass
         || m == FilterMode::BandPass || m == FilterMode::Notch)
            svf_.setMode (m);

        // Recompute mode-specific coefficients from the current settings.
        const float hz = cutoff_;
        cutoff_ = -1.0f;
        if (hz > 0.0f)
            setCutoff (hz);
        setResonance (res_);
    }

    void setCutoff (float hz) noexcept
    {
        hz = std::clamp (hz, 20.0f, sampleRate_ * 0.45f);
        if (hz == cutoff_) return;
        cutoff_ = hz;
        switch (mode_)
        {
            case FilterMode::Ladder:
            case FilterMode::Diode:
                // One-pole g for the oversampled (2x) cascade.
                g_ = 1.0f - std::exp (-kTwoPi * hz / (2.0f * sampleRate_));
                break;
            case FilterMode::Comb:
                combDelay_ = std::clamp (sampleRate_ / hz, 2.0f,
                                         static_cast<float> (combBuffer_.size() - 2));
                break;
            case FilterMode::Formant:
                updateFormants();
                break;
            default:
                svf_.setCutoff (hz);
                break;
        }
    }

    void setResonance (float res01) noexcept
    {
        res_ = std::clamp (res01, 0.0f, 1.0f);
        switch (mode_)
        {
            case FilterMode::Ladder:  k_ = res_ * 4.2f;  break;   // self-osc ≈ 4
            case FilterMode::Diode:   k_ = res_ * 17.0f; break;   // diode needs more loop gain
            case FilterMode::Comb:    combFb_ = res_ * 0.98f; break;
            case FilterMode::Formant:
                for (auto& b : formant_) b.setResonance (0.6f + res_ * 0.38f);
                break;
            default:                  svf_.setResonance (res_); break;
        }
    }

    void setDrive (float drive01) noexcept
    {
        drive_      = std::clamp (drive01, 0.0f, 1.0f);
        driveGain_  = 1.0f + drive_ * 11.0f;
        makeupGain_ = 1.0f / std::sqrt (driveGain_);
        svf_.setDrive (drive_);
    }

    float process (float x) noexcept
    {
        switch (mode_)
        {
            case FilterMode::Ladder:  return processLadder (x);
            case FilterMode::Diode:   return processDiode (x);
            case FilterMode::Comb:    return processComb (x);
            case FilterMode::Formant: return processFormant (x);
            default:                  return svf_.process (x);   // SVF handles drive itself
        }
    }

private:
    // --- Ladder ---------------------------------------------------------------
    float processLadder (float x) noexcept
    {
        if (driveGain_ > 1.0f)
            x = fastTanh (x * driveGain_) * makeupGain_;
        float out = 0.0f;
        for (int os = 0; os < 2; ++os)                    // 2x oversampled
        {
            const float in = x - k_ * s4_;
            s1_ += g_ * (fastTanh (in)  - fastTanh (s1_));
            s2_ += g_ * (fastTanh (s1_) - fastTanh (s2_));
            s3_ += g_ * (fastTanh (s2_) - fastTanh (s3_));
            s4_ += g_ * (fastTanh (s3_) - fastTanh (s4_));
            out = s4_;
        }
        // Passband compensation: the feedback loop attenuates lows by 1/(1+k).
        return out * (1.0f + k_ * 0.5f);
    }

    // --- Diode ----------------------------------------------------------------
    float processDiode (float x) noexcept
    {
        if (driveGain_ > 1.0f)
            x = fastTanh (x * driveGain_) * makeupGain_;
        float out = 0.0f;
        for (int os = 0; os < 2; ++os)
        {
            // Diode-style coupling: each stage is pulled toward the average of
            // its neighbors, feedback tapped after stage 4 with soft clip.
            const float in = x - fastTanh (k_ * s4_);
            s1_ += g_ * (in - s1_ + 0.5f * (s2_ - s1_));
            s2_ += g_ * (s1_ - s2_ + 0.5f * (s3_ - s2_));
            s3_ += g_ * (s2_ - s3_ + 0.5f * (s4_ - s3_));
            s4_ += g_ * (s3_ - s4_);
            out = s4_;
        }
        return out * (1.0f + k_ * 0.3f);
    }

    // --- Comb -------------------------------------------------------------------
    float processComb (float x) noexcept
    {
        if (driveGain_ > 1.0f)
            x = fastTanh (x * driveGain_) * makeupGain_;

        const float readPos = static_cast<float> (combWrite_) - combDelay_;
        const auto  size    = static_cast<float> (combBuffer_.size());
        float rp = readPos < 0.0f ? readPos + size : readPos;
        const auto  i0   = static_cast<size_t> (rp);
        const size_t i1  = (i0 + 1) % combBuffer_.size();
        const float frac = rp - static_cast<float> (i0);
        const float delayed = lerp (combBuffer_[i0], combBuffer_[i1], frac);

        // Damping LP in the feedback path keeps highs from ringing harshly.
        combDamp_ += 0.4f * (delayed - combDamp_);
        const float fbSample = lerp (delayed, combDamp_, 0.5f);

        const float y = x + combFb_ * fbSample;
        combBuffer_[combWrite_] = y;
        combWrite_ = (combWrite_ + 1) % combBuffer_.size();
        return y * 0.5f;
    }

    // --- Formant ------------------------------------------------------------------
    void updateFormants() noexcept
    {
        // Vowel formant table (Hz): F1, F2, F3 for A E I O U (soprano-ish mix).
        static constexpr float table[5][3] = {
            { 800.0f, 1150.0f, 2900.0f },   // A
            { 400.0f, 2000.0f, 2800.0f },   // E
            { 350.0f, 2300.0f, 3000.0f },   // I
            { 450.0f,  800.0f, 2830.0f },   // O
            { 325.0f,  700.0f, 2700.0f },   // U
        };
        // Map cutoff (log 200..8000) onto vowel position 0..4.
        const float t = std::clamp ((std::log2 (cutoff_) - std::log2 (200.0f))
                                     / (std::log2 (8000.0f) - std::log2 (200.0f)),
                                    0.0f, 1.0f) * 4.0f;
        const int   v0 = std::min (3, static_cast<int> (t));
        const float f  = t - static_cast<float> (v0);
        for (int b = 0; b < 3; ++b)
        {
            formant_[static_cast<size_t> (b)].setMode (FilterMode::BandPass);
            formant_[static_cast<size_t> (b)].setCutoff (lerp (table[v0][b], table[v0 + 1][b], f));
        }
    }

    float processFormant (float x) noexcept
    {
        if (driveGain_ > 1.0f)
            x = fastTanh (x * driveGain_) * makeupGain_;
        // Gains weight lower formants louder, as in voice spectra.
        return 1.2f * formant_[0].process (x)
             + 0.8f * formant_[1].process (x)
             + 0.5f * formant_[2].process (x);
    }

    FilterMode mode_ = FilterMode::LowPass;
    float sampleRate_ = 44100.0f;
    float cutoff_ = -1.0f, res_ = 0.2f, drive_ = 0.0f;
    float driveGain_ = 1.0f, makeupGain_ = 1.0f;

    StateVariableFilter svf_;
    float g_ = 0.1f, k_ = 0.0f, s1_ = 0, s2_ = 0, s3_ = 0, s4_ = 0;   // ladder/diode
    std::vector<float> combBuffer_;
    size_t combWrite_ = 0;
    float combDelay_ = 100.0f, combFb_ = 0.0f, combDamp_ = 0.0f;
    std::array<StateVariableFilter, 3> formant_;
};

} // namespace aura::dsp
