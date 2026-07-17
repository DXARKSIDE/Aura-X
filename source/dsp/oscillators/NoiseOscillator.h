// =============================================================================
//  Aura X — dsp/oscillators/NoiseOscillator.h
//  Noise source: white / pink (Paul Kellet 3-pole approximation) / sample
//  playback. Sample import is decoded by the plugin layer into an immutable
//  buffer swapped in atomically; pitch tracking optional.
// =============================================================================
#pragma once

#include <vector>
#include <cmath>
#include "../core/Random.h"

namespace aura::dsp {

class NoiseOscillator
{
public:
    enum class Mode { White, Pink, Sample };

    void prepare (double sampleRate, uint32_t seed = 0xA0A0A0A0u) noexcept
    {
        sampleRate_ = static_cast<float> (sampleRate);
        rng_ = Random (seed);
        b0_ = b1_ = b2_ = 0.0f;
        samplePos_ = 0.0;
    }

    void setMode (Mode m) noexcept { mode_ = m; }

    /// Immutable sample data owned by the engine; may be nullptr.
    void setSample (const std::vector<float>* data, float rootRateRatio = 1.0f) noexcept
    {
        sample_ = data;
        rateRatio_ = rootRateRatio;
    }

    void setLooping (bool shouldLoop) noexcept { loop_ = shouldLoop; }
    void resetSamplePosition() noexcept { samplePos_ = 0.0; }

    float process() noexcept
    {
        switch (mode_)
        {
            case Mode::White:
                return rng_.nextBipolar();

            case Mode::Pink:
            {
                const float w = rng_.nextBipolar();
                b0_ = 0.99765f * b0_ + w * 0.0990460f;
                b1_ = 0.96300f * b1_ + w * 0.2965164f;
                b2_ = 0.57000f * b2_ + w * 1.0526913f;
                return (b0_ + b1_ + b2_ + w * 0.1848f) * 0.25f;
            }
            case Mode::Sample:
            {
                if (sample_ == nullptr || sample_->empty())
                    return 0.0f;
                const auto n = sample_->size();
                if (samplePos_ >= static_cast<double> (n))
                {
                    if (! loop_) return 0.0f;
                    samplePos_ = std::fmod (samplePos_, static_cast<double> (n));
                }
                const auto i0  = static_cast<size_t> (samplePos_);
                const auto i1  = (i0 + 1) % n;
                const float fr = static_cast<float> (samplePos_ - static_cast<double> (i0));
                const float v  = (*sample_)[i0] + fr * ((*sample_)[i1] - (*sample_)[i0]);
                samplePos_ += rateRatio_;
                return v;
            }
        }
        return 0.0f;
    }

private:
    Random rng_;
    Mode mode_ = Mode::White;
    float sampleRate_ = 44100.0f;
    float b0_ = 0, b1_ = 0, b2_ = 0;                 // pink filter state
    const std::vector<float>* sample_ = nullptr;
    double samplePos_ = 0.0;
    float rateRatio_ = 1.0f;
    bool loop_ = true;
};

} // namespace aura::dsp
