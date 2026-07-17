// =============================================================================
//  Aura X — dsp/modulation/ModDefs.h
//
//  Modulation vocabulary: every source, every destination, and the route
//  struct that connects them. "Unlimited" routing = kMaxModRoutes (256),
//  a fixed-capacity pool so the audio thread never allocates.
//
//  Depth semantics (depth is -1..+1, scaling per destination):
//    *Pitch      ±24 semitones at full depth
//    *Cutoff     ±5 octaves
//    Levels/Amp  multiplicative: gain × max(0, 1 + Σ)
//    Morph/FM/Ring/Blend/Res/Drive  additive onto the knob value, clamped
//    Pan         additive balance shift
// =============================================================================
#pragma once

#include <cstdint>
#include <array>

namespace aura::dsp {

enum class ModSource : uint8_t
{
    None = 0,
    Env1, Env2, Env3, Env4, Env5, Env6,
    Lfo1, Lfo2, Lfo3, Lfo4, Lfo5, Lfo6, Lfo7, Lfo8,
    Velocity,        // note-on velocity, 0..1
    KeyFollow,       // (note-60)/60, ≈ -1..+1 across the keyboard
    NoteRandom,      // per-note S&H random, -1..+1, fixed for the note's life
    ModWheel,        // CC1, 0..1
    Aftertouch,      // channel aftertouch, 0..1
    MpePressure,     // per-note (MPE channel) pressure, 0..1
    MpeSlide,        // per-note CC74, 0..1
    Chaos,           // global slow random walk, -1..+1
    Macro1, Macro2, Macro3, Macro4,
    Count
};

enum class ModDest : uint8_t
{
    None = 0,
    GlobalPitch, OscAPitch, OscBPitch,
    OscALevel, OscBLevel,
    OscAMorph, OscBMorph,
    FmAmount, RingAmount,
    SubLevel, NoiseLevel,
    Filter1Cutoff, Filter1Res, Filter1Drive,
    Filter2Cutoff, Filter2Res, Filter2Drive,
    FilterBlend,
    AmpGain, Pan,
    Count
};

inline constexpr int kNumModSources = static_cast<int> (ModSource::Count);
inline constexpr int kNumModDests   = static_cast<int> (ModDest::Count);
inline constexpr int kMaxModRoutes  = 256;

static_assert (kNumModDests <= 32, "dest active-mask is a uint32_t");

struct ModRoute
{
    ModSource source = ModSource::None;
    ModDest   dest   = ModDest::None;
    float     depth  = 0.0f;             // -1..+1

    [[nodiscard]] bool isActive() const noexcept
    {
        return source != ModSource::None && dest != ModDest::None && depth != 0.0f;
    }
};

/// Cache-friendly snapshot of the active routes, rebuilt once per block.
struct CompactRoutes
{
    struct Entry { uint8_t src; uint8_t dest; float depth; };
    std::array<Entry, kMaxModRoutes> entries {};
    int count = 0;
    uint32_t destMask = 0;    // bit n set = ModDest(n) has at least one route

    [[nodiscard]] bool hits (ModDest d) const noexcept
    {
        return (destMask & (1u << static_cast<int> (d))) != 0;
    }
};

/// Per-MIDI-channel expression state (MPE). Channel 0 = global/master.
struct ChannelState
{
    float bendSemis = 0.0f;   // already scaled by the applicable bend range
    float pressure  = 0.0f;   // 0..1
    float slide     = 0.0f;   // CC74, 0..1
};

/// Everything the voices need from the engine to evaluate modulation.
/// Built by SynthEngine once per process() call; read-only for voices.
struct ModContext
{
    CompactRoutes routes;
    std::array<ChannelState, 17> channels {};   // [0] unused, [1..16] MIDI
    float macros[4] { 0, 0, 0, 0 };
    float modWheel   = 0.0f;
    float aftertouch = 0.0f;
    float chaos      = 0.0f;                    // global random walk, -1..+1
    double bpm       = 120.0;
};

/// Display names (UI + preset files). Order must match the enums.
inline constexpr const char* kModSourceNames[kNumModSources] = {
    "-", "Env 1", "Env 2", "Env 3", "Env 4", "Env 5", "Env 6",
    "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "LFO 6", "LFO 7", "LFO 8",
    "Velocity", "Key", "Note Rand", "Mod Wheel", "Aftertouch",
    "Pressure", "Slide", "Chaos", "Macro 1", "Macro 2", "Macro 3", "Macro 4"
};

inline constexpr const char* kModDestNames[kNumModDests] = {
    "-", "Pitch", "Osc A Pitch", "Osc B Pitch",
    "Osc A Level", "Osc B Level", "Osc A Morph", "Osc B Morph",
    "FM", "Ring", "Sub Level", "Noise Level",
    "F1 Cutoff", "F1 Res", "F1 Drive",
    "F2 Cutoff", "F2 Res", "F2 Drive", "Filter Blend",
    "Amp", "Pan"
};

} // namespace aura::dsp
