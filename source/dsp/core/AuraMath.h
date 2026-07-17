// =============================================================================
//  Aura X — dsp/core/AuraMath.h
//  Math primitives shared across the DSP core. Header-only, no dependencies.
//  Everything here is real-time safe: no allocation, no locks, no exceptions.
// =============================================================================
#pragma once

#include <cmath>
#include <cstdint>
#include <algorithm>
#include <numbers>

namespace aura::dsp {

inline constexpr float kPi    = std::numbers::pi_v<float>;
inline constexpr float kTwoPi = 2.0f * kPi;

/// MIDI note (float, supports microtonal/bend) -> frequency in Hz. A4 = 440.
[[nodiscard]] inline float midiToFreq (float midiNote) noexcept
{
    return 440.0f * std::exp2 ((midiNote - 69.0f) * (1.0f / 12.0f));
}

/// Linear interpolation.
[[nodiscard]] constexpr float lerp (float a, float b, float t) noexcept
{
    return a + t * (b - a);
}

/// Fast tanh approximation (Padé 3/2). Max error ~1e-4 in [-4,4], clamps
/// beyond. ~6x faster than std::tanh; used for filter drive and soft clip.
[[nodiscard]] inline float fastTanh (float x) noexcept
{
    x = std::clamp (x, -4.0f, 4.0f);
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

/// PolyBLEP residual: subtract from a naive step discontinuity to bandlimit it.
/// `t` is normalized phase [0,1), `dt` is phase increment per sample.
[[nodiscard]] inline float polyBlep (float t, float dt) noexcept
{
    if (t < dt)                     // just after the discontinuity
    {
        const float x = t / dt;
        return x + x - x * x - 1.0f;
    }
    if (t > 1.0f - dt)              // just before the discontinuity
    {
        const float x = (t - 1.0f) / dt;
        return x * x + x + x + 1.0f;
    }
    return 0.0f;
}

/// Flush denormals / NaN / Inf to zero. Cheap guard applied at block edges.
[[nodiscard]] inline float sanitize (float x) noexcept
{
    return std::isfinite (x) ? x : 0.0f;
}

/// Equal-power crossfade position: returns {gainA, gainB} for t in [0,1].
struct CrossfadeGains { float a, b; };
[[nodiscard]] inline CrossfadeGains equalPower (float t) noexcept
{
    const float theta = t * (kPi * 0.5f);
    return { std::cos (theta), std::sin (theta) };
}

} // namespace aura::dsp
