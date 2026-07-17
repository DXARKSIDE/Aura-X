// =============================================================================
//  Aura X — dsp/filters/StateVariableFilter.h
//
//  Zero-delay-feedback (TPT) state-variable filter after Vadim Zavalishin /
//  Andrew Simper (Cytomic SVF). One structure yields LP / HP / BP / Notch
//  simultaneously; stable under fast modulation (coefficients can change per
//  sample without zipper or blowup).
//
//  Drive: soft-saturates the input (fastTanh) with automatic makeup, giving
//  analog-style thickening. Key tracking is applied by the Voice, which
//  offsets cutoff in semitone space before calling setCutoff().
//
//  Phase 2 adds Ladder / Comb / Formant / Diode behind the same IFilter
//  interface — see docs/ARCHITECTURE.md §Filters.
// =============================================================================
#pragma once

#include <cmath>
#include <algorithm>
#include "../core/AuraMath.h"

namespace aura::dsp {

/// All filter models available in Aura X. The first four are served by
/// StateVariableFilter; the rest by the dedicated cores in MultiModeFilter.
enum class FilterMode
{
    LowPass, HighPass, BandPass, Notch,     // SVF (TPT)
    Ladder,                                  // 4-pole transistor ladder (24 dB/oct)
    Diode,                                   // diode-ladder-style cascade (303 flavor)
    Comb,                                    // tuned feedback comb
    Formant                                  // vowel morph (A-E-I-O-U)
};

class StateVariableFilter
{
public:
    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = static_cast<float> (sampleRate);
        reset();
        setCutoff (1000.0f);
        setResonance (0.2f);
    }

    void reset() noexcept { ic1eq_ = ic2eq_ = 0.0f; }

    void setMode (FilterMode m) noexcept { mode_ = m; }

    void setCutoff (float hz) noexcept
    {
        hz = std::clamp (hz, 10.0f, sampleRate_ * 0.49f);
        g_ = std::tan (kPi * hz / sampleRate_);
        updateCoeffs();
    }

    /// Resonance 0..1 mapped to Q 0.5..~25.
    void setResonance (float res01) noexcept
    {
        res01 = std::clamp (res01, 0.0f, 1.0f);
        const float q = 0.5f + res01 * res01 * 24.5f;
        k_ = 1.0f / q;
        updateCoeffs();
    }

    /// Drive 0..1. 0 = clean.
    void setDrive (float drive01) noexcept
    {
        driveGain_  = 1.0f + std::clamp (drive01, 0.0f, 1.0f) * 11.0f;
        makeupGain_ = 1.0f / std::sqrt (driveGain_);
    }

    float process (float x) noexcept
    {
        if (driveGain_ > 1.0f)
            x = fastTanh (x * driveGain_) * makeupGain_;

        const float v3 = x - ic2eq_;
        const float v1 = a1_ * ic1eq_ + a2_ * v3;
        const float v2 = ic2eq_ + a2_ * ic1eq_ + a3_ * v3;
        ic1eq_ = 2.0f * v1 - ic1eq_;
        ic2eq_ = 2.0f * v2 - ic2eq_;

        switch (mode_)
        {
            case FilterMode::LowPass:  return v2;
            case FilterMode::BandPass: return v1;
            case FilterMode::HighPass: return x - k_ * v1 - v2;
            case FilterMode::Notch:    return x - k_ * v1;
            default:                   return v2;   // non-SVF modes live in MultiModeFilter
        }
    }

private:
    void updateCoeffs() noexcept
    {
        a1_ = 1.0f / (1.0f + g_ * (g_ + k_));
        a2_ = g_ * a1_;
        a3_ = g_ * a2_;
    }

    float sampleRate_ = 44100.0f;
    float g_ = 0.1f, k_ = 1.0f;
    float a1_ = 0, a2_ = 0, a3_ = 0;
    float ic1eq_ = 0, ic2eq_ = 0;
    float driveGain_ = 1.0f, makeupGain_ = 1.0f;
    FilterMode mode_ = FilterMode::LowPass;
};

} // namespace aura::dsp
