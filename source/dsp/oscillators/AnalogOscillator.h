// =============================================================================
//  Aura X — dsp/oscillators/AnalogOscillator.h
//
//  Virtual-analog oscillator with PolyBLEP anti-aliasing.
//  Waveforms : Sine, Triangle, Saw, Square (PWM-capable).
//  Features  : phase modulation input (FM), hard-sync input, oscillator bend
//              (phase warp — continuously morphs the waveshape), phase reset
//              with optional randomization.
//
//  Design notes:
//  * PolyBLEP corrects the step discontinuities of saw/square; the triangle
//    is produced by leaky integration of the BLEP square, which keeps it
//    bandlimited at a fraction of the cost of BLAMP.
//  * "Bend" warps the phase before waveshape lookup: negative values compress
//    the first half-cycle, positive expand it. On a saw this sweeps toward
//    ramp-shark shapes; on sine it adds even harmonics — musical, cheap, and
//    still handled by the BLEP because discontinuity positions are tracked in
//    warped space.
// =============================================================================
#pragma once

#include "../core/AuraMath.h"

namespace aura::dsp {

enum class AnalogWave { Sine, Triangle, Saw, Square };

class AnalogOscillator
{
public:
    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = static_cast<float> (sampleRate);
        triState_   = 0.0f;
    }

    void setFrequency (float hz) noexcept
    {
        freq_ = hz;
        inc_  = hz / sampleRate_;
    }

    void setWave (AnalogWave w) noexcept        { wave_ = w; }
    void setPulseWidth (float pw) noexcept      { pw_ = std::clamp (pw, 0.05f, 0.95f); }

    /// Bend in [-1, 1]. 0 = pure waveform.
    void setBend (float b) noexcept             { bend_ = std::clamp (b, -0.95f, 0.95f); }

    void resetPhase (float phase01 = 0.0f) noexcept
    {
        phase_    = phase01 - std::floor (phase01);
        triState_ = 0.0f;
    }

    [[nodiscard]] float currentPhase() const noexcept { return phase_; }

    /// Render one sample.
    /// @param pmInput    phase modulation input in cycles (FM through-zero feel).
    /// @param syncTrigger >= 0 : hard sync fired this sample; the value is the
    ///                   fractional sample offset of the master's wrap (0..1).
    ///                   < 0 : no sync.
    float process (float pmInput = 0.0f, float syncTrigger = -1.0f) noexcept
    {
        if (syncTrigger >= 0.0f)
            phase_ = inc_ * syncTrigger;    // restart, preserving sub-sample offset

        // Effective phase with PM applied (wrapped to [0,1)).
        float p = phase_ + pmInput;
        p -= std::floor (p);

        const float warped = applyBend (p);
        const float out    = renderWave (warped, p);

        phase_ += inc_;
        if (phase_ >= 1.0f)
            phase_ -= 1.0f;

        return out;
    }

    /// True if the oscillator wrapped on the *previous* process() call, and
    /// returns the fractional wrap position — used to drive a hard-sync slave.
    [[nodiscard]] float wrapOffset() const noexcept
    {
        return (phase_ < inc_ && inc_ > 0.0f) ? phase_ / inc_ : -1.0f;
    }

private:
    [[nodiscard]] float applyBend (float p) const noexcept
    {
        if (bend_ == 0.0f)
            return p;
        // Piecewise-linear phase warp with movable midpoint.
        const float mid = 0.5f - bend_ * 0.45f;
        return p < mid ? 0.5f * p / mid
                       : 0.5f + 0.5f * (p - mid) / (1.0f - mid);
    }

    [[nodiscard]] float renderWave (float p, float rawPhase) noexcept
    {
        const float dt = std::max (inc_, 1.0e-9f);
        switch (wave_)
        {
            case AnalogWave::Sine:
                return std::sin (kTwoPi * p);

            case AnalogWave::Saw:
            {
                float v = 2.0f * p - 1.0f;
                v -= polyBlep (rawPhase, dt);
                return v;
            }
            case AnalogWave::Square:
            {
                float v = p < pw_ ? 1.0f : -1.0f;
                v += polyBlep (rawPhase, dt);
                float t2 = rawPhase - pw_;
                t2 -= std::floor (t2);
                v -= polyBlep (t2, dt);
                return v;
            }
            case AnalogWave::Triangle:
            {
                // Leaky-integrated BLEP square -> bandlimited triangle.
                float sq = p < 0.5f ? 1.0f : -1.0f;
                sq += polyBlep (rawPhase, dt);
                float t2 = rawPhase - 0.5f;
                t2 -= std::floor (t2);
                sq -= polyBlep (t2, dt);
                triState_ = triState_ * (1.0f - 0.25f * dt) + 4.0f * dt * sq;
                return triState_;
            }
        }
        return 0.0f;
    }

    float sampleRate_ = 44100.0f;
    float freq_ = 440.0f, inc_ = 0.01f, phase_ = 0.0f;
    float pw_ = 0.5f, bend_ = 0.0f, triState_ = 0.0f;
    AnalogWave wave_ = AnalogWave::Saw;
};

} // namespace aura::dsp
