// =============================================================================
//  Aura X — dsp/io/WavFile.h
//
//  Minimal dependency-free RIFF/WAV reader + writer for the import pipeline
//  (wavetables, noise samples) and for golden-file tests. Supports PCM 16/24/
//  32-bit and IEEE float32, any channel count (mixed down to mono on read).
//
//  OFFLINE ONLY — file I/O and allocation. Never call from the audio thread.
//  (The plugin layer may also route through juce::AudioFormatManager for
//  mp3/flac/ogg; this reader keeps the DSP core self-sufficient and testable.)
// =============================================================================
#pragma once

#include <vector>
#include <string>
#include <fstream>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace aura::dsp::io {

struct WavData
{
    std::vector<float> samples;   // mono, [-1, 1]
    double sampleRate = 0.0;
    bool valid() const { return sampleRate > 0.0 && ! samples.empty(); }
};

inline WavData readWav (const std::string& path)
{
    WavData out;
    std::ifstream f (path, std::ios::binary);
    if (! f) return out;

    auto read32 = [&] { uint32_t v = 0; f.read (reinterpret_cast<char*> (&v), 4); return v; };
    auto read16 = [&] { uint16_t v = 0; f.read (reinterpret_cast<char*> (&v), 2); return v; };

    char tag[5] = {};
    f.read (tag, 4);
    if (std::strncmp (tag, "RIFF", 4) != 0) return out;
    read32();                       // riff size
    f.read (tag, 4);
    if (std::strncmp (tag, "WAVE", 4) != 0) return out;

    uint16_t format = 0, channels = 0, bits = 0;
    uint32_t rate = 0;
    std::vector<char> raw;

    while (f.read (tag, 4))
    {
        const uint32_t chunkSize = read32();
        if (std::strncmp (tag, "fmt ", 4) == 0)
        {
            format   = read16();
            channels = read16();
            rate     = read32();
            read32();               // byte rate
            read16();               // block align
            bits     = read16();
            f.seekg (chunkSize - 16, std::ios::cur);
        }
        else if (std::strncmp (tag, "data", 4) == 0)
        {
            raw.resize (chunkSize);
            f.read (raw.data(), chunkSize);
            break;
        }
        else
            f.seekg (chunkSize + (chunkSize & 1), std::ios::cur);
    }

    if (channels == 0 || raw.empty()) return out;
    const bool isFloat = format == 3, isPcm = format == 1;
    if (! isFloat && ! isPcm) return out;

    const size_t bytesPer = bits / 8u;
    const size_t frames = raw.size() / (bytesPer * channels);
    out.samples.resize (frames);
    const float chNorm = 1.0f / static_cast<float> (channels);

    for (size_t i = 0; i < frames; ++i)
    {
        float acc = 0.0f;
        for (size_t c = 0; c < channels; ++c)
        {
            const char* p = raw.data() + (i * channels + c) * bytesPer;
            float v = 0.0f;
            if (isFloat && bits == 32)
            {
                std::memcpy (&v, p, 4);
            }
            else if (bits == 16)
            {
                int16_t s; std::memcpy (&s, p, 2);
                v = static_cast<float> (s) / 32768.0f;
            }
            else if (bits == 24)
            {
                int32_t s = (static_cast<uint8_t> (p[0]))
                          | (static_cast<uint8_t> (p[1]) << 8)
                          | (static_cast<int8_t>  (p[2]) << 16);
                v = static_cast<float> (s) / 8388608.0f;
            }
            else if (bits == 32 && isPcm)
            {
                int32_t s; std::memcpy (&s, p, 4);
                v = static_cast<float> (s) / 2147483648.0f;
            }
            acc += v;
        }
        out.samples[i] = acc * chNorm;
    }
    out.sampleRate = rate;
    return out;
}

/// 16-bit PCM mono writer (tests / development tooling).
inline bool writeWav16 (const std::string& path, const std::vector<float>& samples,
                        uint32_t sampleRate)
{
    std::ofstream f (path, std::ios::binary);
    if (! f) return false;

    auto w32 = [&] (uint32_t v) { f.write (reinterpret_cast<const char*> (&v), 4); };
    auto w16 = [&] (uint16_t v) { f.write (reinterpret_cast<const char*> (&v), 2); };

    const uint32_t dataSize = static_cast<uint32_t> (samples.size() * 2);
    f.write ("RIFF", 4); w32 (36 + dataSize); f.write ("WAVE", 4);
    f.write ("fmt ", 4); w32 (16); w16 (1); w16 (1);
    w32 (sampleRate); w32 (sampleRate * 2); w16 (2); w16 (16);
    f.write ("data", 4); w32 (dataSize);
    for (float s : samples)
    {
        const auto v = static_cast<int16_t> (std::clamp (s, -1.0f, 1.0f) * 32767.0f);
        w16 (static_cast<uint16_t> (v));
    }
    return true;
}

} // namespace aura::dsp::io
