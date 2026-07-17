// =============================================================================
//  Aura X — plugin/PluginProcessor.h
//  JUCE adapter around aura::dsp::SynthEngine. Owns the APVTS; per block it
//  snapshots parameter values into PatchState (lock-free atomic reads) and
//  converts JUCE MIDI to engine events.
// =============================================================================
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "../dsp/SynthEngine.h"
#include "Parameters.h"
#include "AsyncLoader.h"

class AuraXProcessor final : public juce::AudioProcessor
{
public:
    AuraXProcessor();
    ~AuraXProcessor() override = default;

    // AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override               { return true; }
    const juce::String getName() const override   { return "Aura X"; }
    bool acceptsMidi() const override             { return true; }
    bool producesMidi() const override            { return false; }
    bool isMidiEffect() const override            { return false; }
    double getTailLengthSeconds() const override  { return 0.0; }

    int getNumPrograms() override                 { return 1; }
    int getCurrentProgram() override              { return 0; }
    void setCurrentProgram (int) override         {}
    const juce::String getProgramName (int) override { return "Init"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    aura::dsp::SynthEngine& engine() noexcept { return engine_; }
    AsyncLoader& loader() noexcept            { return loader_; }

    // --- Mod routes (message thread API; RT-safe handoff) ---------------------
    // The UI edits routes here; the audio thread copies the staging array into
    // PatchState under a try-lock (skips a block at worst, never priority-inverts).
    std::array<aura::dsp::ModRoute, aura::dsp::kMaxModRoutes> getModRoutes() const;
    void setModRoute (int slot, aura::dsp::ModSource, aura::dsp::ModDest, float depth);
    void clearModRoute (int slot);
    int  addModRoute (aura::dsp::ModSource, aura::dsp::ModDest, float depth); // -1 if full
    int  routesVersion() const noexcept { return routesVersion_.load(); }

private:
    void updatePatchFromParameters();

    aura::dsp::SynthEngine engine_;
    AsyncLoader loader_ { engine_ };
    std::vector<aura::dsp::MidiNoteEvent> eventScratch_;

    mutable juce::SpinLock routeLock_;
    std::array<aura::dsp::ModRoute, aura::dsp::kMaxModRoutes> routeStaging_ {};
    std::atomic<bool> routesDirty_ { false };
    std::atomic<int>  routesVersion_ { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AuraXProcessor)
};
