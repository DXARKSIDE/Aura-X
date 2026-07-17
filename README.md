# Aura X

**Shape Emotion Into Sound.** Hybrid synthesizer plugin — VST3 · AU · Standalone.

Phase 1 delivery: production architecture + core synthesis engine, fully unit-tested.

## Build

Requires CMake ≥ 3.22 and a C++20 compiler (Xcode 15+, VS 2022, GCC 11+).

```bash
# Full plugin (downloads JUCE 8 automatically)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
# Artifacts land in build/AuraX_artefacts/ and are copied to your plugin folders.

# DSP tests only — no JUCE, runs anywhere
cmake -B build-tests -DAURAX_BUILD_PLUGIN=OFF
cmake --build build-tests && ./build-tests/aurax_tests
```

macOS note: AU requires building on macOS; run `auval -a` after the first build.

### Build in the cloud (no local toolchain)

Push this folder to a GitHub repository — `.github/workflows/build.yml` runs
the DSP test suite, then builds macOS (VST3 + AU + Standalone) and Windows
(VST3 + Standalone) on every push. Download from the run's **Artifacts**:

- **Windows**: unzip, copy `Aura X.vst3` to `C:\Program Files\Common Files\VST3\`.
- **macOS**: unzip, copy `Aura X.vst3` to `~/Library/Audio/Plug-Ins/VST3/` and
  `Aura X.component` to `~/Library/Audio/Plug-Ins/Components/`. CI builds are
  unsigned, so clear quarantine once:
  `xattr -cr ~/Library/Audio/Plug-Ins/VST3/"Aura X.vst3"` (same for the
  .component and .app). For Logic/GarageBand, restart or run `auval -a` so the
  AU registers.

Then rescan plugins in your DAW.

## Layout

```
source/dsp/      Pure C++20 DSP core (no JUCE) — engine, voices, oscillators,
                 filters, envelopes. Unit-testable standalone.
source/plugin/   JUCE shell: processor, APVTS parameters, editor.
source/ui/       Design system (AuraLookAndFeel).
tests/           DSP test suite (16 tests, dependency-free harness).
docs/            ARCHITECTURE.md · ROADMAP.md
presets/         Factory presets (populated Phase 6).
```

## Status

Phase 1 ✅ core synthesis · Phase 2 ✅ filters & import · Phase 3 ✅ modulation —
see `docs/ROADMAP.md` for Phases 4–6 (granular/FX/visuals → creative layer →
release).

Phase 3 adds: 256-route mod matrix with per-sample evaluation, drag-and-drop
source badges onto ringed knobs, 8 per-voice LFOs (6 shapes incl. S&H and
drawn tables, tempo sync), 4 macros, velocity / key / note-random / wheel /
aftertouch / chaos sources, full MPE (per-note bend, pressure, slide), and a
scrollable mod-matrix editor with route persistence.

Verified this build: 32/32 DSP tests green; worst-case Phase 3 patch
≈ 5.7 % of one core at 48 kHz.
