// =============================================================================
//  Aura X — dsp/PatchState.h
//
//  The complete sound-defining state of the engine, in plain floats/enums.
//  Owned by SynthEngine; written once per block from the plugin's parameter
//  tree; read by all voices via const reference. No JUCE types — presets and
//  headless rendering work without a plugin host.
// =============================================================================
#pragma once

#include "oscillators/AnalogOscillator.h"
#include "oscillators/SubOscillator.h"
#include "oscillators/NoiseOscillator.h"
#include "filters/FilterSection.h"
#include "modulation/ModDefs.h"
#include "modulation/LFO.h"

namespace aura::dsp {

inline constexpr int kMaxUnison = 16;

enum class OscSource { Analog, Wavetable };

struct OscParams
{
    bool       enabled      = true;
    OscSource  source       = OscSource::Analog;
    AnalogWave wave         = AnalogWave::Saw;
    float      wtMorph      = 0.0f;   // wavetable frame position 0..1
    float      level        = 0.7f;
    float      pan          = 0.0f;   // -1..1
    int        octave       = 0;      // -3..+3
    int        semitones    = 0;      // -12..+12
    float      fineCents    = 0.0f;   // -100..100
    float      bend         = 0.0f;   // -1..1 phase warp
    float      pulseWidth   = 0.5f;
    // Unison
    int        unisonVoices = 1;      // 1..kMaxUnison
    float      unisonDetune = 0.15f;  // 0..1 -> 0..50 cents spread
    float      stereoSpread = 0.7f;   // 0..1
    float      phaseRandom  = 1.0f;   // 0 = all partials phase-locked at note-on
    float      drift        = 0.1f;   // 0..1 analog pitch drift depth
};

struct EnvParams
{
    float attack = 0.005f, decay = 0.2f, sustain = 0.8f, release = 0.15f;
};

struct FilterParams
{
    bool       enabled  = true;
    FilterMode mode     = FilterMode::LowPass;
    float      cutoffHz = 18000.0f;
    float      resonance = 0.15f;
    float      drive    = 0.0f;
    float      keyTrack = 0.0f;      // 0..1 (1 = 100% tracking around C4)
    float      envAmount = 0.0f;     // -1..1, scaled to +/- 5 octaves
};

struct PatchState
{
    OscParams oscA;
    OscParams oscB { .enabled = false };   // matches the plugin's default

    // Dual filter block. ENV2 sweeps filter 1, ENV3 sweeps filter 2.
    FilterParams  filter1;
    FilterParams  filter2 { .enabled = false };
    FilterRouting filterRouting = FilterRouting::Serial;
    float         filterBlend   = 1.0f;  // serial: F2 dry/wet · parallel: F1<->F2

    // Cross-oscillator interactions
    float fmAmount   = 0.0f;   // B phase-modulates A, 0..1
    float ringAmount = 0.0f;   // A*B mixed in, 0..1
    bool  hardSync   = false;  // B slaved to A

    // Sub / Noise
    bool  subEnabled  = false;
    SubOscillator::Shape subShape = SubOscillator::Shape::Sine;
    int   subOctave   = 1;
    float subLevel    = 0.5f;

    bool  noiseEnabled = false;
    NoiseOscillator::Mode noiseMode = NoiseOscillator::Mode::White;
    float noiseLevel   = 0.3f;

    static constexpr int kNumEnvelopes = 6;
    EnvParams env[kNumEnvelopes];      // env[0] = amp; env[1]/env[2] have
                                       // built-in F1/F2 sweeps; all six are
                                       // free sources in the mod matrix.

    // --- Modulation (Phase 3) -----------------------------------------------
    static constexpr int kNumLfos = 8;
    LfoParams lfo[kNumLfos];
    LfoDrawnTable lfoDrawn[kNumLfos] {};             // 256-pt user shapes
    float macro[4] { 0.0f, 0.0f, 0.0f, 0.0f };
    std::array<ModRoute, kMaxModRoutes> routes {};
    float pitchBendRange = 2.0f;                     // semitones, non-MPE
    float mpeBendRange   = 48.0f;                    // semitones, MPE channels

    float masterGain  = 0.7f;
    int   maxVoices   = 16;            // polyphony
    float glideSeconds = 0.0f;
};

} // namespace aura::dsp
