# Aura X — Development Roadmap

Each phase ends with green tests, a tagged build, and updated docs. No phase starts until the previous one is stable.

## Phase 1 — Foundation & Core Synthesis ✅ (this delivery)

- CMake/JUCE 8 project: VST3, AU, Standalone, C++20, HiDPI-ready editor
- Pure-C++ DSP core with unit tests (16 tests, aliasing/pitch/stability verified)
- Dual hybrid oscillators (PolyBLEP analog + mip-mapped wavetable), FM (B→A), ring mod, hard sync, oscillator bend, PWM
- 16-voice unison: detune, stereo spread, phase randomization, analog drift
- Sub oscillator (sine/tri/square, −1/−2 oct), noise (white/pink + sample hook)
- TPT SVF filter (LP/HP/BP/Notch), drive, key tracking, envelope sweep
- Six analog-curve ADSRs (amp + filter wired), 32-voice polyphony, stealing
- APVTS parameters, state save/load, dark minimal Phase 1 editor

## Phase 2 — Filters & Sound Sources Complete ✅

- Ladder (Huovilainen-style, 2x oversampled), Diode, Comb, Formant models behind `FilterMode` (`MultiModeFilter`)
- Filter 2 + serial/parallel routing with blend (`FilterSection`, true stereo; ENV2→F1, ENV3→F2)
- Wavetable import (Serum-convention 2048-sample frames, WAV; dependency-free RIFF parser) on a background loader thread with atomic publish + epoch reclamation
- Noise sample import (drag a WAV anywhere outside the osc panels)
- Glide/portamento (constant-time exponential in semitone space), 5 ms cutoff smoothing, smoothed osc levels
- Feature-based regression test recorded; 25 tests green. Outstanding: pluginval strictness-10 run on a host machine (not possible in the CI container)

## Phase 3 — Modulation System ✅

- Mod matrix (256-route pool, per-sample evaluation via CompactRoutes snapshot), drag-and-drop assignment, mod rings on knobs
- 8 per-voice LFOs: 6 shapes incl. S&H and 256-pt drawn tables, tempo sync (8 bars → 1/32), phase, unipolar, retrigger
- All 6 envelopes as free sources; velocity, key follow, per-note random, mod wheel, aftertouch, MPE per-note bend (smoothed) / pressure / slide (CC74)
- 4 macros; global chaos random-walk source
- Route persistence in plugin state; RT-safe UI→audio route handoff (spin-lock staging, try-lock on audio side)
- Outstanding for later phases: LFO shape *drawing* widget (engine + params ready; UI editor lands with the visualization pass in Phase 4), animated mod arcs (static rings shipped)

## Phase 4 — Granular, FX & Visualization (≈8–10 wks)

- Granular engine: sample import, grain size/density/spray, freeze, reverse, stretch, randomization
- FX rack (reorderable): delay, reverb, convolution, chorus, phaser, flanger, saturation, distortion, tape, compressor, OTT, EQ, imager, limiter, granular delay, spectral blur
- Oscilloscope, spectrum, stereo image, phase correlation, CPU meter, voice counter (lock-free FIFOs → OpenGL)

## Phase 5 — Creative Layer (≈6 wks)

- Motion Engine (multi-target evolving modulation scenes)
- Emotion Macros (curated macro→many-destination mappings shipped per preset)
- Intelligent randomizer (constraint-based, key/scale aware), Humanize engine
- XY Morph Pad (snapshot morphing), arpeggiator + step sequencer

## Phase 6 — Preset Ecosystem & Release (≈6 wks)

- Browser: search, categories, tags, favorites, user folders, audition
- Factory library (target 300+ presets across melodic house / garage / ambient / cinematic)
- Performance pass (SIMD hot paths, denormal audit), soak tests in Live/Logic/Cubase/FL/Reaper
- Installers, code-signing/notarization, manual, beta program → 1.0

## Definition of done (every module)

Unit tests green · pluginval clean · no audio-thread allocations (verified with sanitizer build) · documented header · CPU budget respected.
