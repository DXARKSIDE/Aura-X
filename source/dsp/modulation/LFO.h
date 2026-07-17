// =============================================================================
//  Aura X — dsp/modulation/LFO.h
//
//  Per-voice LFO. Shapes: Sine, Triangle, Saw, Square, Sample&Hold, and Drawn
//  (a 256-point user table edited in the UI, linearly interpolated). Rate is
//  free-running Hz or tempo-synced to a musical division. Phase offset,
//  unipolar mode, and note-retrigger are per-LFO settings.
//
//  Drawn-shape threading: the UI writes the table in PatchState directly;
//  aligned float reads/writes tear at most one point mid-draw, which is
//  inaudible and resolves the next sample — an accepted trade for a
//  lock-free path (documented in ARCHITECTURE.md).
// =============================================================================
#pragma once

#include <array>
#include <cmath>
#include "../core/AuraMath.h"
#include "../core/Random.h"

namespace aura::dsp {

enum class LfoShape : uint8_t { Sine, Triangle, Saw, Square, SampleHold, Drawn };

inline constexpr int kLfoDrawnPoints = 256;
using LfoDrawnTable = std::array<float, kLfoDrawnPoints>;

/// Musical divisions for tempo sync (beats per LFO cycle).
inline constexpr float kLfoSyncBeats[] = { 32.0f, 16.0f, 8.0f, 4.0f, 2.0f,
                                           1.0f, 0.5f, 0.25f, 0.125f };
inline constexpr int kNumLfoSyncDivs = 9;
inline constexpr const char* kLfoSyncNames[kNumLfoSyncDivs] = {
    "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/32"
};

struct LfoParams
{
    LfoShape shape    = LfoShape::Sine;
    float    rateHz   = 1.0f;    // 0.01 .. 40
    bool     sync     = false;
    int      syncDiv  = 5;       // index into kLfoSyncBeats ("1/4")
    float    phase01  = 0.0f;    // start-phase offset
    bool     unipolar = false;   // false: -1..+1, true: 0..+1
    bool     retrig   = true;    // reset phase at note-on
};

class LFO
{
public:
    void prepare (double sampleRate, uint32_t seed) noexcept
    {
        invRate_ = 1.0f / static_cast<float> (sampleRate);
        rng_ = Random (seed);
        phase_ = 0.0f;
        held_ = rng_.nextBipolar();
    }

    void noteOn (const LfoParams& p) noexcept
    {
        if (p.retrig)
        {
            phase_ = p.phase01 - std::floor (p.phase01);
            held_  = rng_.nextBipolar();
        }
    }

    /// One sample. `drawn` may be nullptr when shape != Drawn.
    /// `bpm` used only when p.sync is true.
    float process (const LfoParams& p, const LfoDrawnTable* drawn, double bpm) noexcept
    {
        const float hz = p.sync
            ? static_cast<float> (bpm / 60.0) / kLfoSyncBeats[std::clamp (p.syncDiv, 0, kNumLfoSyncDivs - 1)]
            : p.rateHz;

        float v = valueAt (p, drawn, phase_);

        phase_ += hz * invRate_;
        if (phase_ >= 1.0f)
        {
            phase_ -= std::floor (phase_);
            held_ = rng_.nextBipolar();     // S&H updates on wrap
        }

        return p.unipolar ? 0.5f * (v + 1.0f) : v;
    }

    [[nodiscard]] float currentPhase() const noexcept { return phase_; }

private:
    [[nodiscard]] float valueAt (const LfoParams& p, const LfoDrawnTable* drawn,
                                 float ph) const noexcept
    {
        switch (p.shape)
        {
            case LfoShape::Sine:       return std::sin (kTwoPi * ph);
            case LfoShape::Triangle:   return ph < 0.5f ? 4.0f * ph - 1.0f
                                                        : 3.0f - 4.0f * ph;
            case LfoShape::Saw:        return 2.0f * ph - 1.0f;
            case LfoShape::Square:     return ph < 0.5f ? 1.0f : -1.0f;
            case LfoShape::SampleHold: return held_;
            case LfoShape::Drawn:
            {
                if (drawn == nullptr)
                    return 0.0f;
                const float pos = ph * (kLfoDrawnPoints - 1);
                const auto  i0  = static_cast<size_t> (pos);
                const auto  i1  = std::min (i0 + 1, static_cast<size_t> (kLfoDrawnPoints - 1));
                const float t   = pos - static_cast<float> (i0);
                return lerp ((*drawn)[i0], (*drawn)[i1], t);
            }
        }
        return 0.0f;
    }

    float invRate_ = 1.0f / 44100.0f;
    float phase_ = 0.0f, held_ = 0.0f;
    Random rng_;
};

} // namespace aura::dsp
