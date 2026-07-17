// =============================================================================
//  Aura X — dsp/filters/FilterSection.h
//
//  Dual stereo multimode filter block for one voice.
//
//    Serial:    in ─> F1 ─> F2 ─> out           (blend = F2 dry/wet)
//    Parallel:  in ─┬> F1 ─┐
//                   └> F2 ─┴> equal-power blend (blend = F1 <-> F2 balance)
//
//  Each filter is a stereo pair of MultiModeFilter (true stereo — unison
//  width passes through the filters instead of collapsing to mid).
//  Cutoffs are set per sample by the voice (envelope modulation + smoothing).
// =============================================================================
#pragma once

#include "MultiModeFilter.h"

namespace aura::dsp {

enum class FilterRouting { Serial, Parallel };

class FilterSection
{
public:
    void prepare (double sampleRate)
    {
        for (auto* f : { &f1L_, &f1R_, &f2L_, &f2R_ })
            f->prepare (sampleRate);
    }

    void reset() noexcept
    {
        for (auto* f : { &f1L_, &f1R_, &f2L_, &f2R_ })
            f->reset();
    }

    void setModes (FilterMode m1, FilterMode m2) noexcept
    {
        f1L_.setMode (m1); f1R_.setMode (m1);
        f2L_.setMode (m2); f2R_.setMode (m2);
    }

    void setResonances (float r1, float r2) noexcept
    {
        f1L_.setResonance (r1); f1R_.setResonance (r1);
        f2L_.setResonance (r2); f2R_.setResonance (r2);
    }

    void setDrives (float d1, float d2) noexcept
    {
        f1L_.setDrive (d1); f1R_.setDrive (d1);
        f2L_.setDrive (d2); f2R_.setDrive (d2);
    }

    void setRouting (FilterRouting r) noexcept { routing_ = r; }

    /// blend semantics depend on routing — see header comment. 0..1.
    void setBlend (float b) noexcept { blend_ = std::clamp (b, 0.0f, 1.0f); }

    /// Per-sample cutoffs (already key-tracked / env-modulated / smoothed).
    void setCutoffs (float hz1, float hz2) noexcept
    {
        f1L_.setCutoff (hz1); f1R_.setCutoff (hz1);
        f2L_.setCutoff (hz2); f2R_.setCutoff (hz2);
    }

    void process (float& l, float& r, bool f1On, bool f2On) noexcept
    {
        if (! f1On && ! f2On)
            return;

        if (routing_ == FilterRouting::Serial)
        {
            if (f1On) { l = f1L_.process (l); r = f1R_.process (r); }
            if (f2On)
            {
                const float wetL = f2L_.process (l), wetR = f2R_.process (r);
                l = lerp (l, wetL, blend_);
                r = lerp (r, wetR, blend_);
            }
        }
        else // Parallel
        {
            const float inL = l, inR = r;
            float aL = inL, aR = inR, bL = inL, bR = inR;
            if (f1On) { aL = f1L_.process (inL); aR = f1R_.process (inR); }
            if (f2On) { bL = f2L_.process (inL); bR = f2R_.process (inR); }
            const auto g = equalPower (blend_);
            l = aL * g.a + bL * g.b;
            r = aR * g.a + bR * g.b;
        }
    }

private:
    MultiModeFilter f1L_, f1R_, f2L_, f2R_;
    FilterRouting routing_ = FilterRouting::Serial;
    float blend_ = 1.0f;
};

} // namespace aura::dsp
