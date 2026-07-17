// =============================================================================
//  Aura X — dsp/SynthEngine.h
//
//  Top-level engine: voice pool, allocation & stealing, MIDI event handling,
//  master output. Pure C++ — the JUCE processor is a thin adapter that maps
//  APVTS parameters into PatchState and forwards MIDI.
//
//  Threading contract:
//   * All methods are called from the audio thread except setWavetable*,
//     which the engine consumes via an atomic pointer swap (the loader thread
//     builds the table, then publishes it; old tables are reclaimed by the
//     loader, never freed on the audio thread).
//
//  Voice stealing: prefer released voices (quietest first approximation:
//  oldest released), else the oldest active voice. Same-note retrigger reuses
//  the existing voice to avoid phase pileup.
// =============================================================================
#pragma once

#include <array>
#include <atomic>
#include "voice/Voice.h"

namespace aura::dsp {

inline constexpr int kMaxPolyphony = 32;

struct MidiNoteEvent
{
    int   sampleOffset = 0;
    bool  isNoteOn     = false;
    int   note         = 60;
    float velocity     = 1.0f;
    int   channel      = 1;
};

class SynthEngine
{
public:
    void prepare (double sampleRate, int /*maxBlockSize*/)
    {
        sampleRate_ = sampleRate;
        uint32_t seed = 0xC0FFEE01u;
        for (auto& v : voices_)
            v.prepare (sampleRate, seed += 0x9E3779B9u);
        defaultTable_.buildSaw();
        applyTables();
        lastGlideNote_ = -1.0f;
    }

    PatchState& patch() noexcept { return patch_; }

    /// Publish a new wavetable for an oscillator slot (loader thread).
    /// Table object must outlive its use; engine picks it up next block.
    void setWavetableA (const Wavetable* t) noexcept { pendingA_.store (t, std::memory_order_release); }
    void setWavetableB (const Wavetable* t) noexcept { pendingB_.store (t, std::memory_order_release); }

    /// Publish an imported noise sample (loader thread). rateRatio =
    /// sampleFileRate / engineRate so playback pitch is preserved.
    void setNoiseSample (const std::vector<float>* s, float rateRatio) noexcept
    {
        noiseRateRatio_.store (rateRatio, std::memory_order_relaxed);
        pendingNoise_.store (s, std::memory_order_release);
    }

    void noteOn (int note, float velocity, int channel = 1) noexcept
    {
        Voice* v = findVoiceFor (note);
        v->setWavetables (currentA_, currentB_);
        v->setNoiseSample (currentNoise_, noiseRateRatio_.load (std::memory_order_relaxed));
        v->noteOn (patch_, note, velocity, lastGlideNote_, channel);
        lastGlideNote_ = static_cast<float> (note);
    }

    // --- Controllers (audio thread, once per block before process) ------------
    /// value14 is the raw 14-bit pitch wheel (0..16383, center 8192).
    /// MPE member channels (2-16 by convention) use the wide MPE bend range.
    void pitchBend (int channel, int value14) noexcept
    {
        const float norm  = (static_cast<float> (value14) - 8192.0f) / 8192.0f;
        const float range = channel >= 2 ? patch_.mpeBendRange : patch_.pitchBendRange;
        modCtx_.channels[static_cast<size_t> (std::clamp (channel, 1, 16))].bendSemis
            = norm * range;
    }

    void channelPressure (int channel, float v01) noexcept
    {
        modCtx_.channels[static_cast<size_t> (std::clamp (channel, 1, 16))].pressure = v01;
        modCtx_.aftertouch = std::max (modCtx_.aftertouch, v01);
    }

    void slide (int channel, float v01) noexcept   // CC74
    {
        modCtx_.channels[static_cast<size_t> (std::clamp (channel, 1, 16))].slide = v01;
    }

    void modWheel (float v01) noexcept  { modCtx_.modWheel = v01; }
    void setTempo (double bpm) noexcept { modCtx_.bpm = bpm > 1.0 ? bpm : 120.0; }

    void noteOff (int note) noexcept
    {
        for (auto& v : voices_)
            if (v.isActive() && ! v.isReleased() && v.note() == note)
                v.noteOff();
    }

    void allNotesOff() noexcept
    {
        for (auto& v : voices_) v.noteOff();
    }

    void reset() noexcept
    {
        for (auto& v : voices_) v.kill();
    }

    /// Render a block.
    void process (float* outL, float* outR, int numSamples,
                  const MidiNoteEvent* events = nullptr, int numEvents = 0) noexcept
    {
        consumePendingTables();
        rebuildModContext (numSamples);
        std::fill_n (outL, numSamples, 0.0f);
        std::fill_n (outR, numSamples, 0.0f);

        int pos = 0;
        int evt = 0;
        while (pos < numSamples)
        {
            // Split the block at each MIDI event for sample-accurate timing.
            int segmentEnd = numSamples;
            while (evt < numEvents && events[evt].sampleOffset <= pos)
            {
                dispatch (events[evt]);
                ++evt;
            }
            if (evt < numEvents)
                segmentEnd = std::min (segmentEnd, events[evt].sampleOffset);

            const int len = segmentEnd - pos;
            if (len > 0)
            {
                for (auto& v : voices_)
                    if (v.isActive())
                    {
                        v.update (patch_);
                        v.render (patch_, modCtx_, outL + pos, outR + pos, len);
                    }
                pos = segmentEnd;
            }
        }

        const float g = patch_.masterGain;
        for (int n = 0; n < numSamples; ++n)
        {
            outL[n] = sanitize (outL[n] * g);
            outR[n] = sanitize (outR[n] * g);
        }
    }

    [[nodiscard]] int activeVoiceCount() const noexcept
    {
        int c = 0;
        for (const auto& v : voices_) c += v.isActive() ? 1 : 0;
        return c;
    }

private:
    void dispatch (const MidiNoteEvent& e) noexcept
    {
        if (e.isNoteOn) noteOn (e.note, e.velocity, e.channel);
        else            noteOff (e.note);
    }

    /// Snapshot macros, compact the route table, advance the chaos walk.
    void rebuildModContext (int numSamples) noexcept
    {
        auto& rt = modCtx_.routes;
        rt.count = 0;
        rt.destMask = 0;
        for (const auto& route : patch_.routes)
        {
            if (! route.isActive())
                continue;
            rt.entries[static_cast<size_t> (rt.count++)] = {
                static_cast<uint8_t> (route.source),
                static_cast<uint8_t> (route.dest),
                std::clamp (route.depth, -1.0f, 1.0f) };
            rt.destMask |= 1u << static_cast<int> (route.dest);
        }
        for (int m = 0; m < 4; ++m)
            modCtx_.macros[m] = patch_.macro[m];

        // Chaos: bounded random walk, ~0.5 Hz character at any block size.
        chaosPhase_ -= static_cast<float> (numSamples) / static_cast<float> (sampleRate_);
        if (chaosPhase_ <= 0.0f)
        {
            chaosPhase_ += 0.05f;                        // retarget every 50 ms
            chaosTarget_ = chaosRng_.nextBipolar();
        }
        modCtx_.chaos += 0.15f * (chaosTarget_ - modCtx_.chaos);
    }

    Voice* findVoiceFor (int note) noexcept
    {
        const int limit = std::clamp (patch_.maxVoices, 1, kMaxPolyphony);

        // 1. Retrigger same note (non-released).
        for (int i = 0; i < limit; ++i)
            if (voices_[i].isActive() && ! voices_[i].isReleased()
                && voices_[i].note() == note)
                return &voices_[i];

        // 2. Free voice.
        for (int i = 0; i < limit; ++i)
            if (! voices_[i].isActive())
                return &voices_[i];

        // 3. Steal: oldest released, else oldest.
        Voice* steal = nullptr;
        for (int i = 0; i < limit; ++i)
        {
            auto& v = voices_[i];
            if (steal == nullptr
                || (v.isReleased() && ! steal->isReleased())
                || (v.isReleased() == steal->isReleased() && v.age() > steal->age()))
                steal = &voices_[i];
        }
        steal->kill();
        return steal;
    }

    void consumePendingTables() noexcept
    {
        if (auto* t = pendingA_.exchange (nullptr, std::memory_order_acquire))
        {
            currentA_ = t;
            applyTables();
        }
        if (auto* t = pendingB_.exchange (nullptr, std::memory_order_acquire))
        {
            currentB_ = t;
            applyTables();
        }
        if (auto* s = pendingNoise_.exchange (nullptr, std::memory_order_acquire))
        {
            currentNoise_ = s;
            const float ratio = noiseRateRatio_.load (std::memory_order_relaxed);
            for (auto& v : voices_)
                v.setNoiseSample (s, ratio);
        }
    }

    void applyTables() noexcept
    {
        const Wavetable* a = currentA_ != nullptr ? currentA_ : &defaultTable_;
        const Wavetable* b = currentB_ != nullptr ? currentB_ : &defaultTable_;
        currentA_ = a;
        currentB_ = b;
        for (auto& v : voices_)
            v.setWavetables (a, b);
    }

    double sampleRate_ = 44100.0;
    PatchState patch_;
    std::array<Voice, kMaxPolyphony> voices_;

    Wavetable defaultTable_;
    const Wavetable* currentA_ = nullptr;
    const Wavetable* currentB_ = nullptr;
    std::atomic<const Wavetable*> pendingA_ { nullptr };
    std::atomic<const Wavetable*> pendingB_ { nullptr };

    const std::vector<float>* currentNoise_ = nullptr;
    std::atomic<const std::vector<float>*> pendingNoise_ { nullptr };
    std::atomic<float> noiseRateRatio_ { 1.0f };
    float lastGlideNote_ = -1.0f;

    ModContext modCtx_;
    Random chaosRng_ { 0xC4A05u };
    float chaosPhase_ = 0.0f, chaosTarget_ = 0.0f;
};

} // namespace aura::dsp
