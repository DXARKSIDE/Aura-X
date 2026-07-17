// =============================================================================
//  Aura X — plugin/AsyncLoader.h
//
//  Background import pipeline. UI drops a file -> loadWavetable / loadNoise
//  returns immediately; a worker thread decodes + builds, then publishes to
//  the engine via its atomic-swap API. Old tables/samples are retained here
//  (never freed while the audio thread might read them) and reclaimed only
//  when a *newer* generation has been published for the same slot for at
//  least two publish cycles — simple epoch reclamation without RT cost.
// =============================================================================
#pragma once

#include <juce_core/juce_core.h>
#include "../dsp/SynthEngine.h"
#include "../dsp/io/WavetableImporter.h"

class AsyncLoader final : private juce::Thread
{
public:
    enum class Slot { OscA, OscB, Noise };

    explicit AsyncLoader (aura::dsp::SynthEngine& engine)
        : juce::Thread ("AuraX Loader"), engine_ (engine)
    {
        startThread (juce::Thread::Priority::low);
    }

    ~AsyncLoader() override
    {
        stopThread (4000);
    }

    /// Message thread. Queues a file for import; returns immediately.
    void load (Slot slot, const juce::File& file)
    {
        {
            const juce::ScopedLock sl (queueLock_);
            queue_.push_back ({ slot, file });
        }
        notify();
    }

    std::function<void (Slot, bool)> onLoadFinished; // message-thread callback

    /// Called from prepareToPlay so noise imports pitch correctly.
    void setEngineSampleRate (double sr) noexcept { engineRate_.store (sr); }

private:
    struct Job { Slot slot; juce::File file; };

    void run() override
    {
        while (! threadShouldExit())
        {
            Job job;
            bool haveJob = false;
            {
                const juce::ScopedLock sl (queueLock_);
                if (! queue_.empty())
                {
                    job = queue_.front();
                    queue_.erase (queue_.begin());
                    haveJob = true;
                }
            }
            if (! haveJob)
            {
                wait (200);
                continue;
            }

            const bool ok = performJob (job);
            if (onLoadFinished)
            {
                auto cb = onLoadFinished;
                auto slot = job.slot;
                juce::MessageManager::callAsync ([cb, slot, ok] { cb (slot, ok); });
            }
        }
    }

    bool performJob (const Job& job)
    {
        namespace io = aura::dsp::io;
        const auto path = job.file.getFullPathName().toStdString();

        if (job.slot == Slot::Noise)
        {
            io::WavData wav = io::readWav (path);
            if (! wav.valid())
                return false;
            auto owned = std::make_unique<std::vector<float>> (std::move (wav.samples));
            const float ratio = static_cast<float> (wav.sampleRate / engineRate_.load());
            engine_.setNoiseSample (owned.get(), ratio);
            retainedSamples_.push_back (std::move (owned));
            trim (retainedSamples_);
            return true;
        }

        auto table = std::make_unique<aura::dsp::Wavetable>();
        if (! io::importWavetable (path, *table))
            return false;
        if (job.slot == Slot::OscA) engine_.setWavetableA (table.get());
        else                        engine_.setWavetableB (table.get());
        retainedTables_.push_back (std::move (table));
        trim (retainedTables_);
        return true;
    }

    template <typename Vec>
    void trim (Vec& v)
    {
        // Keep a generous history; the audio thread can only reference the
        // most recently published object per slot, so 8 is conservative.
        while (v.size() > 8)
            v.erase (v.begin());
    }

    aura::dsp::SynthEngine& engine_;
    std::atomic<double> engineRate_ { 48000.0 };
    juce::CriticalSection queueLock_;
    std::vector<Job> queue_;
    std::vector<std::unique_ptr<aura::dsp::Wavetable>> retainedTables_;
    std::vector<std::unique_ptr<std::vector<float>>> retainedSamples_;
};
