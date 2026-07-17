// =============================================================================
//  Aura X — dsp/core/Random.h
//  Deterministic, allocation-free RNG for the audio thread (xorshift32).
//  std::mt19937 is too heavy per-voice; rand() is not thread-safe.
// =============================================================================
#pragma once

#include <cstdint>

namespace aura::dsp {

class Random
{
public:
    explicit constexpr Random (uint32_t seed = 0x9E3779B9u) noexcept
        : state_ (seed == 0 ? 1u : seed) {}

    /// Uniform in [0, 1).
    float next() noexcept
    {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return static_cast<float> (state_ >> 8) * (1.0f / 16777216.0f);
    }

    /// Uniform in [-1, 1).
    float nextBipolar() noexcept { return next() * 2.0f - 1.0f; }

private:
    uint32_t state_;
};

} // namespace aura::dsp
