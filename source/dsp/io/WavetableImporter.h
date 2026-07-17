// =============================================================================
//  Aura X — dsp/io/WavetableImporter.h
//
//  Turns an audio file into a mip-mapped Wavetable. Convention (matches
//  Serum & most wavetable synths): the file is a sequence of single-cycle
//  frames of 2048 samples. Files whose length is not a multiple of 2048 are
//  handled by linear-resampling the whole file into the nearest whole frame
//  count (min 1), so any single-cycle or arbitrary sample still imports.
//
//  OFFLINE ONLY — runs on the loader thread.
// =============================================================================
#pragma once

#include "WavFile.h"
#include "../oscillators/Wavetable.h"

namespace aura::dsp::io {

inline constexpr size_t kMaxImportFrames = 256;

/// Build a Wavetable from raw mono samples.
inline bool importWavetableFromSamples (const std::vector<float>& mono, Wavetable& dest)
{
    if (mono.empty())
        return false;

    constexpr size_t N = Wavetable::kFrameSize;
    size_t numFrames = std::max<size_t> (1, (mono.size() + N / 2) / N);
    numFrames = std::min (numFrames, kMaxImportFrames);

    std::vector<std::vector<float>> frames (numFrames, std::vector<float> (N));
    const double stretch = static_cast<double> (mono.size()) / static_cast<double> (numFrames * N);

    for (size_t fr = 0; fr < numFrames; ++fr)
        for (size_t i = 0; i < N; ++i)
        {
            const double srcPos = (static_cast<double> (fr * N + i) + 0.5) * stretch;
            const auto  i0 = std::min (static_cast<size_t> (srcPos), mono.size() - 1);
            const auto  i1 = std::min (i0 + 1, mono.size() - 1);
            const float t  = static_cast<float> (srcPos - static_cast<double> (i0));
            frames[fr][i] = mono[i0] + t * (mono[i1] - mono[i0]);
        }

    dest.build (frames);
    return true;
}

/// Convenience: file path -> Wavetable.
inline bool importWavetable (const std::string& path, Wavetable& dest)
{
    const WavData wav = readWav (path);
    return wav.valid() && importWavetableFromSamples (wav.samples, dest);
}

} // namespace aura::dsp::io
