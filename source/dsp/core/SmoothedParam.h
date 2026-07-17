// =============================================================================
//  Aura X — dsp/core/SmoothedParam.h
//  One-pole parameter smoother. Removes zipper noise on knob moves without
//  the cost of full linear ramps. ~20 ms default time constant.
// =============================================================================
#pragma once

#include <cmath>

namespace aura::dsp {

class SmoothedParam
{
public:
    void prepare (double sampleRate, float smoothingMs = 20.0f) noexcept
    {
        coeff_ = std::exp (-1.0f / (0.001f * smoothingMs * static_cast<float> (sampleRate)));
    }

    void setTarget (float v) noexcept  { target_ = v; }

    /// Jump immediately (e.g. on prepare / preset load).
    void snap (float v) noexcept       { target_ = current_ = v; }

    float next() noexcept
    {
        current_ = target_ + coeff_ * (current_ - target_);
        return current_;
    }

    [[nodiscard]] float value()  const noexcept { return current_; }
    [[nodiscard]] float target() const noexcept { return target_;  }

private:
    float current_ = 0.0f, target_ = 0.0f, coeff_ = 0.0f;
};

} // namespace aura::dsp
