// =============================================================================
//  Aura X — dsp/oscillators/Wavetable.h
//
//  Mip-mapped wavetable storage. A wavetable is a set of frames (morph axis),
//  each frame stored at multiple bandlimit levels (one per octave). Level 0
//  keeps all harmonics; each subsequent level halves the harmonic count.
//  The oscillator picks the level from its playback frequency so no partial
//  ever crosses Nyquist -> alias-free playback across the keyboard.
//
//  Import path: the plugin layer decodes audio files (Serum-style 2048-sample
//  frames) into raw float frames and calls build(). build() runs offline
//  (message thread / loader thread) — never on the audio thread. The audio
//  thread only ever reads through an immutable const Wavetable*, swapped
//  atomically by the engine.
// =============================================================================
#pragma once

#include <vector>
#include <cmath>
#include <cstddef>
#include "../core/AuraMath.h"

namespace aura::dsp {

class Wavetable
{
public:
    static constexpr size_t kFrameSize = 2048;   // samples per single-cycle frame
    static constexpr int    kNumLevels = 10;     // bandlimit levels (octaves)

    /// Build from raw frames, each exactly kFrameSize samples.
    /// Offline only — allocates and runs O(frames * levels * N log N) work.
    void build (const std::vector<std::vector<float>>& frames)
    {
        numFrames_ = frames.size();
        data_.assign (numFrames_ * kNumLevels * (kFrameSize + 1), 0.0f);

        std::vector<float> re (kFrameSize), im (kFrameSize);
        for (size_t f = 0; f < numFrames_; ++f)
        {
            // Forward DFT of the frame (naive is fine offline for 2048 pts
            // per frame; swap for FFT when frame counts grow).
            harmonicsFromFrame (frames[f], re, im);

            for (int level = 0; level < kNumLevels; ++level)
            {
                const size_t maxHarmonic = (kFrameSize / 2) >> level;
                renderLevel (f, level, re, im, maxHarmonic);
            }
        }
    }

    /// Convenience: classic saw table (used for factory init + tests).
    void buildSaw()
    {
        std::vector<std::vector<float>> frames (1, std::vector<float> (kFrameSize));
        for (size_t i = 0; i < kFrameSize; ++i)
            frames[0][i] = 2.0f * static_cast<float> (i) / kFrameSize - 1.0f;
        build (frames);
    }

    [[nodiscard]] bool   isLoaded()  const noexcept { return numFrames_ > 0; }
    [[nodiscard]] size_t numFrames() const noexcept { return numFrames_; }

    /// Audio-thread read: linear-interpolated sample.
    /// @param frame  morph position [0, numFrames-1] (fractional -> crossfade)
    /// @param phase  [0, 1)
    /// @param level  bandlimit level (from oscillator's frequency)
    [[nodiscard]] float sample (float frame, float phase, int level) const noexcept
    {
        level = std::clamp (level, 0, kNumLevels - 1);
        const float fpos   = std::clamp (frame, 0.0f, static_cast<float> (numFrames_ - 1));
        const auto  f0     = static_cast<size_t> (fpos);
        const size_t f1    = std::min (f0 + 1, numFrames_ - 1);
        const float ffrac  = fpos - static_cast<float> (f0);

        const float s0 = sampleFrame (f0, level, phase);
        if (f0 == f1)
            return s0;
        return lerp (s0, sampleFrame (f1, level, phase), ffrac);
    }

private:
    [[nodiscard]] float sampleFrame (size_t frame, int level, float phase) const noexcept
    {
        const float pos   = phase * kFrameSize;
        const auto  i0    = static_cast<size_t> (pos);
        const float frac  = pos - static_cast<float> (i0);
        const float* tbl  = data_.data()
                          + (frame * kNumLevels + static_cast<size_t> (level)) * (kFrameSize + 1);
        return lerp (tbl[i0], tbl[i0 + 1], frac);   // +1 guard sample = wraparound
    }

    static void harmonicsFromFrame (const std::vector<float>& frame,
                                    std::vector<float>& re, std::vector<float>& im)
    {
        const size_t n = kFrameSize;
        const size_t numH = n / 2;
        for (size_t h = 1; h <= numH; ++h)
        {
            double sr = 0.0, si = 0.0;
            const double w = 2.0 * 3.14159265358979323846 * h / n;
            for (size_t i = 0; i < n; ++i)
            {
                sr += frame[i] * std::cos (w * i);
                si += frame[i] * std::sin (w * i);
            }
            re[h - 1] = static_cast<float> (2.0 * sr / n);
            im[h - 1] = static_cast<float> (2.0 * si / n);
        }
    }

    void renderLevel (size_t frame, int level,
                      const std::vector<float>& re, const std::vector<float>& im,
                      size_t maxHarmonic)
    {
        float* out = data_.data()
                   + (frame * kNumLevels + static_cast<size_t> (level)) * (kFrameSize + 1);
        for (size_t i = 0; i < kFrameSize; ++i)
        {
            double acc = 0.0;
            const double p = 2.0 * 3.14159265358979323846 * i / kFrameSize;
            for (size_t h = 1; h <= maxHarmonic; ++h)
                acc += re[h - 1] * std::cos (p * h) + im[h - 1] * std::sin (p * h);
            out[i] = static_cast<float> (acc);
        }
        out[kFrameSize] = out[0];
    }

    std::vector<float> data_;
    size_t numFrames_ = 0;
};

// -----------------------------------------------------------------------------
//  WavetableOscillator — audio-thread playback head over an immutable table.
// -----------------------------------------------------------------------------
class WavetableOscillator
{
public:
    void prepare (double sampleRate) noexcept { sampleRate_ = static_cast<float> (sampleRate); }

    void setTable (const Wavetable* t) noexcept { table_ = t; }
    void setFrequency (float hz) noexcept
    {
        inc_ = hz / sampleRate_;
        // Pick bandlimit level: level n valid while freq < nyquist / harmonics(n).
        // Level 0 holds 1024 harmonics of the 2048-pt frame; each level halves.
        // A table-rate fundamental of inc_ has top partial at inc_ * maxH.
        int level = 0;
        float maxH = static_cast<float> (Wavetable::kFrameSize / 2);
        while (level < Wavetable::kNumLevels - 1 && inc_ * maxH > 0.5f)
        {
            maxH *= 0.5f;
            ++level;
        }
        level_ = level;
    }

    void setMorph (float frames01) noexcept { morph01_ = std::clamp (frames01, 0.0f, 1.0f); }
    void resetPhase (float phase01 = 0.0f) noexcept { phase_ = phase01 - std::floor (phase01); }
    [[nodiscard]] float currentPhase() const noexcept { return phase_; }

    float process (float pmInput = 0.0f, float syncTrigger = -1.0f) noexcept
    {
        if (table_ == nullptr || ! table_->isLoaded())
            return 0.0f;

        if (syncTrigger >= 0.0f)
            phase_ = inc_ * syncTrigger;

        float p = phase_ + pmInput;
        p -= std::floor (p);

        const float framePos = morph01_ * static_cast<float> (table_->numFrames() - 1);
        const float out = table_->sample (framePos, p, level_);

        phase_ += inc_;
        if (phase_ >= 1.0f)
            phase_ -= 1.0f;
        return out;
    }

private:
    const Wavetable* table_ = nullptr;
    float sampleRate_ = 44100.0f, inc_ = 0.01f, phase_ = 0.0f, morph01_ = 0.0f;
    int level_ = 0;
};

} // namespace aura::dsp
