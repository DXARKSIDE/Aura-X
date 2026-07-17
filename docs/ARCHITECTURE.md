# Aura X — Architecture

*"Shape Emotion Into Sound."*

## Principles

1. **DSP core is pure C++20, zero JUCE.** Everything under `source/dsp/` compiles standalone. This enables headless testing, CI without an audio stack, offline preset rendering, and a future engine port (CLAP, embedded).
2. **The audio thread never allocates, locks, or throws.** All real-time paths are `noexcept`; heavy work (wavetable building, sample decoding, preset parsing) happens on loader/message threads and is published via atomic pointer swaps.
3. **One subsystem at a time, tested before the next.** Each module ships with unit tests in `tests/`.

## Layer map

```
┌──────────────────────────────────────────────────────────┐
│  UI  (source/ui, source/plugin/PluginEditor)             │
│  LookAndFeel · panels · visualizers · browser            │
├──────────────────────────────────────────────────────────┤
│  Plugin shell  (source/plugin)                            │
│  AuraXProcessor · APVTS parameters · state save/load      │
│  MIDI → MidiNoteEvent · parameter snapshot → PatchState   │
├──────────────────────────────────────────────────────────┤
│  DSP core  (source/dsp — no JUCE)                         │
│  SynthEngine ─ Voice[32] ─ UnisonOsc / Sub / Noise        │
│              ─ SVF filter · 6× ADSR · PatchState          │
│  core/: AuraMath · Random · SmoothedParam                 │
└──────────────────────────────────────────────────────────┘
```

## Threading model

| Thread | Does | Never does |
|---|---|---|
| Audio | `SynthEngine::process`, parameter snapshot reads (atomic), table pointer consumption | allocate, lock, file I/O |
| Message (UI) | editor painting, APVTS writes, preset browser | touch voice state directly |
| Loader (Phase 2+) | decode samples/wavetables, build mip levels, then `setWavetableA/B` (atomic publish) | free memory the audio thread may still read (reclamation stays on loader) |

Parameter flow: host/UI → APVTS atomics → `updatePatchFromParameters()` (once per block) → `PatchState` (plain struct) → voices read by const ref. Per-sample smoothing uses `SmoothedParam` where zipper noise matters (Phase 2 wires this to cutoff/levels).

## Voice signal flow (Phase 2)

```
OscB(≤16 unison) ──┬────────────────────────────┐
     │ FM (B→A, 1-sample feedback)              │
OscA(≤16 unison) ──┼──> mix <── ring (A×B) <────┘
Sub ───────────────┤
Noise ─────────────┘
                    └─> FilterSection: dual stereo MultiModeFilter
                        (LP/HP/BP/Notch/Ladder/Diode/Comb/Formant,
                         serial or parallel + blend, drive, keytrack,
                         ENV2→F1 · ENV3→F2, 5 ms cutoff smoothing)
                        └─> ENV1 × velocity ─> stereo out
```

Glide is a constant-time exponential in semitone space: the voice tracks
`glideNote_` per sample and passes a `pitchMul` ratio into the unison banks,
so all partials (and drift) glide coherently. Import pipeline: the WAV reader
and wavetable framer live in `dsp/io/` (pure C++, testable); `AsyncLoader`
(plugin layer) decodes on a worker thread and publishes through the engine's
atomic-swap API, retaining old buffers so the audio thread never touches
freed memory.

Notable choices, with rationale:

- **PolyBLEP** for analog waves — near-BLIT quality at a fraction of the cost; triangle via leaky-integrated BLEP square.
- **Mip-mapped wavetables** (2048-pt frames × 10 octave levels) — level chosen per note so no partial crosses Nyquist. Import path (Phase 2) decodes Serum-format WAVs offline.
- **TPT/ZDF state-variable filter** (Cytomic) — stable under per-sample cutoff modulation; one structure yields LP/HP/BP/Notch. `MultiModeFilter` adds Ladder (tanh-stage cascade, 2x oversampled), a diode-flavored cascade (documented approximation tuned for the 303 character), a damped feedback comb, and a 3-resonator vowel formant — all behind one interface safe for per-sample modulation.
- **Unison** normalizes by √N, spreads partials symmetrically (center partial on-pitch), constant-power pans them, and applies per-partial drift (slow random walk, ±~2.6 cents max) for analog life.
- **Voice stealing**: same-note retrigger → free voice → oldest released → oldest. Envelope retrigger always continues from current level (click-free).
- **Sample-accurate MIDI**: blocks are split at event offsets in `SynthEngine::process`.

## Modulation system (Phase 3, implemented)

Vocabulary lives in `dsp/modulation/ModDefs.h`: 26 sources × 20 destinations,
`ModRoute {source, dest, depth}` in a fixed 256-slot pool inside `PatchState`.
Per process() call the engine compacts active routes into `CompactRoutes`
(flat entries + a dest bitmask); per sample each voice fills a source-value
array (6 envelopes, 8 LFOs, velocity, key, note-random, wheel, aftertouch,
MPE pressure/slide, chaos, macros), accumulates route sums, and applies them
— pitch in semitones (±24), cutoffs in octaves (±5), levels multiplicative,
the rest additive-clamped. Expensive dests (res/drive/blend) are only touched
when their mask bit is set. MPE: 16 `ChannelState` slots (bend/pressure/slide),
per-note bend smoothed 5 ms in the voice; member channels use the wide bend
range. UI routes flow through a spin-locked staging array in the processor —
the audio thread try-locks and skips a block on contention rather than waiting.
LFO drawn shapes are written directly into `PatchState` by the UI; an aligned
float can tear at most one table point mid-draw, which is inaudible — the
accepted lock-free trade.

## Planned subsystem interfaces (Phases 4–6)
- **Granular engine** (Phase 4): separate `GranularVoice` bank over an immutable `SampleBuffer`; grain scheduler quantizes density/spray; freeze = scheduler stops advancing the read head.
- **FX rack** (Phase 4): `IEffect { prepare, process (stereo block), reset }`, reorderable chain compiled to a flat array on the message thread, swapped atomically at block boundaries.
- **Motion Engine / Emotion Macros / Humanize** (Phase 5): meta-modulators writing to the same matrix sources — no special-casing in the engine.
- **Visualization** (Phase 4): audio thread pushes into lock-free FIFOs; UI drains at VBlank. Scope/spectrum render on a JUCE OpenGL context.

## UI design system

Palette and component language live in `source/ui/AuraLookAndFeel.h`: `#121216` background, `#1C1C22` panels (12 px radius), aurora-teal `#4FD8C4` accent, thin 270° rotary arcs with glow, geometric sans. Interaction rules: every draggable value also click-edits; modulation is drag-from-source-onto-knob; nothing requires a menu dive. Animations target 120 FPS via VBlank-synced repaints; GPU (OpenGL) reserved for the visualizers where it pays.

## Performance budget

Measured (Linux container, -O2, single core): Phase 1 worst case ≈ **2.8 % CPU**; Phase 2 (dual filters ladder+comb parallel, glide, smoothing) ≈ **4.2 %**; Phase 3 (plus 8 active mod routes with per-sample LFO→cutoff/morph/pan/res) ≈ **5.7 %**. Budget targets: full patch with FX ≤ 15 % of one core at 48 kHz/128; UI ≤ 4 ms/frame worst case.

## Stability rules (enforced in review)

- All audio-thread code `noexcept`; `sanitize()` at block edges; `ScopedNoDenormals` in the processor.
- Parameter IDs are frozen after release (preset/automation contract).
- Every module: header docs, unit tests, no cross-module reach-ins (voices talk to the engine only through `PatchState` and return buffers).
