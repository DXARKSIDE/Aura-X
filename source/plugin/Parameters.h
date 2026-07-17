// =============================================================================
//  Aura X — plugin/Parameters.h
//  Parameter IDs and APVTS layout. IDs are stable strings — never change them
//  after release (they are the preset/DAW-automation contract).
// =============================================================================
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "../dsp/modulation/LFO.h"

namespace aura::params {

// --- IDs ---------------------------------------------------------------------
namespace id {
    // Osc A/B (suffix 'A' / 'B')
    inline constexpr auto oscEnabled  = "oscEnabled";
    inline constexpr auto oscSource   = "oscSource";     // Analog | Wavetable
    inline constexpr auto oscWave     = "oscWave";
    inline constexpr auto oscMorph    = "oscMorph";
    inline constexpr auto oscLevel    = "oscLevel";
    inline constexpr auto oscPan      = "oscPan";
    inline constexpr auto oscOctave   = "oscOctave";
    inline constexpr auto oscSemi     = "oscSemi";
    inline constexpr auto oscFine     = "oscFine";
    inline constexpr auto oscBend     = "oscBend";
    inline constexpr auto oscPW       = "oscPW";
    inline constexpr auto oscUnison   = "oscUnison";
    inline constexpr auto oscDetune   = "oscDetune";
    inline constexpr auto oscSpread   = "oscSpread";
    inline constexpr auto oscPhaseRnd = "oscPhaseRnd";
    inline constexpr auto oscDrift    = "oscDrift";

    inline constexpr auto fmAmount    = "fmAmount";
    inline constexpr auto ringAmount  = "ringAmount";
    inline constexpr auto hardSync    = "hardSync";

    inline constexpr auto subEnabled  = "subEnabled";
    inline constexpr auto subShape    = "subShape";
    inline constexpr auto subOctave   = "subOctave";
    inline constexpr auto subLevel    = "subLevel";

    inline constexpr auto noiseEnabled = "noiseEnabled";
    inline constexpr auto noiseMode    = "noiseMode";
    inline constexpr auto noiseLevel   = "noiseLevel";

    // Filter 1 keeps the original Phase 1 IDs (frozen contract).
    inline constexpr auto filterEnabled = "filterEnabled";
    inline constexpr auto filterMode    = "filterMode";
    inline constexpr auto filterCutoff  = "filterCutoff";
    inline constexpr auto filterRes     = "filterRes";
    inline constexpr auto filterDrive   = "filterDrive";
    inline constexpr auto filterKeyTrk  = "filterKeyTrk";
    inline constexpr auto filterEnvAmt  = "filterEnvAmt";

    inline constexpr auto filter2Enabled = "filter2Enabled";
    inline constexpr auto filter2Mode    = "filter2Mode";
    inline constexpr auto filter2Cutoff  = "filter2Cutoff";
    inline constexpr auto filter2Res     = "filter2Res";
    inline constexpr auto filter2Drive   = "filter2Drive";
    inline constexpr auto filter2KeyTrk  = "filter2KeyTrk";
    inline constexpr auto filter2EnvAmt  = "filter2EnvAmt";

    inline constexpr auto filterRouting = "filterRouting";  // Serial | Parallel
    inline constexpr auto filterBlend   = "filterBlend";
    inline constexpr auto glideTime     = "glideTime";

    // Envelopes env1..env6 + Attack/Decay/Sustain/Release
    inline juce::String env (int index, const char* stage)
    {
        return "env" + juce::String (index + 1) + stage;
    }

    // LFOs lfo1..lfo8 + Shape/Rate/Sync/Div/Phase/Uni/Retrig
    inline juce::String lfo (int index, const char* field)
    {
        return "lfo" + juce::String (index + 1) + field;
    }

    inline juce::String macro (int index)   // macro1..macro4
    {
        return "macro" + juce::String (index + 1);
    }

    inline constexpr auto masterGain = "masterGain";
    inline constexpr auto polyphony  = "polyphony";
}

/// Order must match aura::dsp::FilterMode.
inline juce::StringArray filterModes()
{
    return { "Low Pass", "High Pass", "Band Pass", "Notch",
             "Ladder", "Diode", "Comb", "Formant" };
}

// --- Layout -------------------------------------------------------------------
inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto pct  = NormalisableRange<float> (0.0f, 1.0f, 0.0f);
    auto bi   = NormalisableRange<float> (-1.0f, 1.0f, 0.0f);
    auto freq = NormalisableRange<float> (20.0f, 20000.0f, 0.0f, 0.25f); // log-ish skew

    auto addOsc = [&] (const String& suffix, bool defaultOn)
    {
        auto pid = [&] (const char* base) { return String (base) + suffix; };
        layout.add (
            std::make_unique<AudioParameterBool>  (ParameterID { pid (id::oscEnabled), 1 }, "Osc " + suffix + " On", defaultOn),
            std::make_unique<AudioParameterChoice>(ParameterID { pid (id::oscSource), 1 },  "Osc " + suffix + " Source", StringArray { "Analog", "Wavetable" }, 0),
            std::make_unique<AudioParameterChoice>(ParameterID { pid (id::oscWave), 1 },    "Osc " + suffix + " Wave",   StringArray { "Sine", "Triangle", "Saw", "Square" }, 2),
            std::make_unique<AudioParameterFloat> (ParameterID { pid (id::oscMorph), 1 },   "Osc " + suffix + " Morph",  pct, 0.0f),
            std::make_unique<AudioParameterFloat> (ParameterID { pid (id::oscLevel), 1 },   "Osc " + suffix + " Level",  pct, 0.7f),
            std::make_unique<AudioParameterFloat> (ParameterID { pid (id::oscPan), 1 },     "Osc " + suffix + " Pan",    bi, 0.0f),
            std::make_unique<AudioParameterInt>   (ParameterID { pid (id::oscOctave), 1 },  "Osc " + suffix + " Octave", -3, 3, 0),
            std::make_unique<AudioParameterInt>   (ParameterID { pid (id::oscSemi), 1 },    "Osc " + suffix + " Semi",  -12, 12, 0),
            std::make_unique<AudioParameterFloat> (ParameterID { pid (id::oscFine), 1 },    "Osc " + suffix + " Fine",   NormalisableRange<float> (-100.0f, 100.0f), 0.0f),
            std::make_unique<AudioParameterFloat> (ParameterID { pid (id::oscBend), 1 },    "Osc " + suffix + " Bend",   bi, 0.0f),
            std::make_unique<AudioParameterFloat> (ParameterID { pid (id::oscPW), 1 },      "Osc " + suffix + " PW",     NormalisableRange<float> (0.05f, 0.95f), 0.5f),
            std::make_unique<AudioParameterInt>   (ParameterID { pid (id::oscUnison), 1 },  "Osc " + suffix + " Unison", 1, 16, 1),
            std::make_unique<AudioParameterFloat> (ParameterID { pid (id::oscDetune), 1 },  "Osc " + suffix + " Detune", pct, 0.15f),
            std::make_unique<AudioParameterFloat> (ParameterID { pid (id::oscSpread), 1 },  "Osc " + suffix + " Spread", pct, 0.7f),
            std::make_unique<AudioParameterFloat> (ParameterID { pid (id::oscPhaseRnd), 1 },"Osc " + suffix + " Phase Rand", pct, 1.0f),
            std::make_unique<AudioParameterFloat> (ParameterID { pid (id::oscDrift), 1 },   "Osc " + suffix + " Drift",  pct, 0.1f));
    };

    addOsc ("A", true);
    addOsc ("B", false);

    layout.add (
        std::make_unique<AudioParameterFloat> (ParameterID { id::fmAmount, 1 },  "FM B→A",   pct, 0.0f),
        std::make_unique<AudioParameterFloat> (ParameterID { id::ringAmount, 1 },"Ring Mod", pct, 0.0f),
        std::make_unique<AudioParameterBool>  (ParameterID { id::hardSync, 1 },  "Hard Sync", false),

        std::make_unique<AudioParameterBool>  (ParameterID { id::subEnabled, 1 }, "Sub On", false),
        std::make_unique<AudioParameterChoice>(ParameterID { id::subShape, 1 },   "Sub Shape", juce::StringArray { "Sine", "Triangle", "Square" }, 0),
        std::make_unique<AudioParameterInt>   (ParameterID { id::subOctave, 1 },  "Sub Octave", 1, 2, 1),
        std::make_unique<AudioParameterFloat> (ParameterID { id::subLevel, 1 },   "Sub Level", pct, 0.5f),

        std::make_unique<AudioParameterBool>  (ParameterID { id::noiseEnabled, 1 }, "Noise On", false),
        std::make_unique<AudioParameterChoice>(ParameterID { id::noiseMode, 1 },    "Noise Type", juce::StringArray { "White", "Pink", "Sample" }, 0),
        std::make_unique<AudioParameterFloat> (ParameterID { id::noiseLevel, 1 },   "Noise Level", pct, 0.3f),

        std::make_unique<AudioParameterBool>  (ParameterID { id::filterEnabled, 1 }, "Filter 1 On", true),
        std::make_unique<AudioParameterChoice>(ParameterID { id::filterMode, 1 },    "Filter 1 Mode", filterModes(), 0),
        std::make_unique<AudioParameterFloat> (ParameterID { id::filterCutoff, 1 },  "F1 Cutoff", freq, 18000.0f),
        std::make_unique<AudioParameterFloat> (ParameterID { id::filterRes, 1 },     "F1 Resonance", pct, 0.15f),
        std::make_unique<AudioParameterFloat> (ParameterID { id::filterDrive, 1 },   "F1 Drive", pct, 0.0f),
        std::make_unique<AudioParameterFloat> (ParameterID { id::filterKeyTrk, 1 },  "F1 Key Track", pct, 0.0f),
        std::make_unique<AudioParameterFloat> (ParameterID { id::filterEnvAmt, 1 },  "F1 Env (ENV2)", bi, 0.0f),

        std::make_unique<AudioParameterBool>  (ParameterID { id::filter2Enabled, 1 }, "Filter 2 On", false),
        std::make_unique<AudioParameterChoice>(ParameterID { id::filter2Mode, 1 },    "Filter 2 Mode", filterModes(), 1),
        std::make_unique<AudioParameterFloat> (ParameterID { id::filter2Cutoff, 1 },  "F2 Cutoff", freq, 200.0f),
        std::make_unique<AudioParameterFloat> (ParameterID { id::filter2Res, 1 },     "F2 Resonance", pct, 0.15f),
        std::make_unique<AudioParameterFloat> (ParameterID { id::filter2Drive, 1 },   "F2 Drive", pct, 0.0f),
        std::make_unique<AudioParameterFloat> (ParameterID { id::filter2KeyTrk, 1 },  "F2 Key Track", pct, 0.0f),
        std::make_unique<AudioParameterFloat> (ParameterID { id::filter2EnvAmt, 1 },  "F2 Env (ENV3)", bi, 0.0f),

        std::make_unique<AudioParameterChoice>(ParameterID { id::filterRouting, 1 },  "Filter Routing", juce::StringArray { "Serial", "Parallel" }, 0),
        std::make_unique<AudioParameterFloat> (ParameterID { id::filterBlend, 1 },    "Filter Blend", pct, 1.0f),
        std::make_unique<AudioParameterFloat> (ParameterID { id::glideTime, 1 },      "Glide", NormalisableRange<float> (0.0f, 2.0f, 0.0f, 0.4f), 0.0f),

        std::make_unique<AudioParameterFloat> (ParameterID { id::masterGain, 1 }, "Master", pct, 0.7f),
        std::make_unique<AudioParameterInt>   (ParameterID { id::polyphony, 1 },  "Voices", 1, 32, 16));

    // Six envelopes.
    for (int e = 0; e < 6; ++e)
    {
        auto t = NormalisableRange<float> (0.001f, 10.0f, 0.0f, 0.3f);
        layout.add (
            std::make_unique<AudioParameterFloat> (ParameterID { id::env (e, "A"), 1 }, "Env " + String (e + 1) + " Attack",  t, 0.005f),
            std::make_unique<AudioParameterFloat> (ParameterID { id::env (e, "D"), 1 }, "Env " + String (e + 1) + " Decay",   t, 0.2f),
            std::make_unique<AudioParameterFloat> (ParameterID { id::env (e, "S"), 1 }, "Env " + String (e + 1) + " Sustain", NormalisableRange<float> (0.0f, 1.0f), 0.8f),
            std::make_unique<AudioParameterFloat> (ParameterID { id::env (e, "R"), 1 }, "Env " + String (e + 1) + " Release", t, 0.15f));
    }

    // Eight LFOs.
    for (int l = 0; l < 8; ++l)
    {
        const auto n = "LFO " + String (l + 1) + " ";
        layout.add (
            std::make_unique<AudioParameterChoice>(ParameterID { id::lfo (l, "Shape"), 1 }, n + "Shape",
                StringArray { "Sine", "Triangle", "Saw", "Square", "S&H", "Draw" }, 0),
            std::make_unique<AudioParameterFloat> (ParameterID { id::lfo (l, "Rate"), 1 },  n + "Rate",
                NormalisableRange<float> (0.01f, 40.0f, 0.0f, 0.3f), 1.0f),
            std::make_unique<AudioParameterBool>  (ParameterID { id::lfo (l, "Sync"), 1 },  n + "Sync", false),
            std::make_unique<AudioParameterChoice>(ParameterID { id::lfo (l, "Div"), 1 },   n + "Division",
                StringArray (aura::dsp::kLfoSyncNames, aura::dsp::kNumLfoSyncDivs), 5),
            std::make_unique<AudioParameterFloat> (ParameterID { id::lfo (l, "Phase"), 1 }, n + "Phase", pct, 0.0f),
            std::make_unique<AudioParameterBool>  (ParameterID { id::lfo (l, "Uni"), 1 },   n + "Unipolar", false),
            std::make_unique<AudioParameterBool>  (ParameterID { id::lfo (l, "Retrig"), 1 },n + "Retrigger", true));
    }

    // Four macros.
    for (int m = 0; m < 4; ++m)
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id::macro (m), 1 }, "Macro " + String (m + 1), pct, 0.0f));

    return layout;
}

} // namespace aura::params
