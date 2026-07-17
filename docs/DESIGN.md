# Aura X — UI Design Specification

Direction: performance-first, one hero element per page, module pills instead
of panel grids. Inspired by modern instruments in the Current / Arturia school,
adapted to Aura X's own identity. This spec drives the Phase 4–5 editor
rebuild; the Phase 3 workbench editor remains the functional fallback until
every page below is implemented.

## Identity

| Token | Value | Use |
|---|---|---|
| `bg`        | `#0D0D13` | window background (near-black indigo) |
| `panel`     | `#17171F` | cards, pills, keyboard bed |
| `panelHi`   | `#212129` | hover / raised |
| `stroke`    | `#2E2E3A` | hairlines |
| `text`      | `#ECECF2` | primary text |
| `textDim`   | `#8B8B98` | labels, captions |
| `accent`    | `#4FD8C4` | aurora teal — interaction, value arcs, focus |
| `accent2`   | `#7C6FE8` | aurora violet — secondary data, artwork, mod depth |
| `warn`      | `#FF7A6B` | clipping, errors |

Type: geometric sans (Inter/SF-adjacent). Logo wordmark letter-spaced caps.
Preset names display large (28–32 px, bold). Everything else 11–13 px.
Radii: pills fully rounded; cards 12 px; artwork circle is the only circle.

## Window anatomy (all pages share the frame)

```
┌──────────────────────────────────────────────────────────────┐
│ TOP BAR   logo · help/account · ‹ PRESET NAME › · save ·      │
│           settings · master meter/slider                      │
├───┬──────────────────────────────────────────────────────┬───┤
│ N │                                                      │   │
│ A │                 PAGE CONTENT                         │   │
│ V │                                                      │   │
├───┴──────────────────────────────────────────────────────┴───┤
│ PERF BAR  pitch wheel · mod wheel · keyboard · scale lock     │
└──────────────────────────────────────────────────────────────┘
```

Nav rail (52 px, icons + 10 px labels): **Play · Engine · Mod · FX · Browse**.

## Pages

### Play (default — the screenshot's spirit)
- Center: **Aura Orb** — large circular XY morph pad (~460 px) rendered on the
  GPU: generative aurora terrain reacting to audio (spectrum drives height,
  stereo width drives hue between teal and violet). Two draggable nodes with
  concentric-ring handles = XY Morph Pad A/B (each node maps X/Y to two
  assignable macro pairs).
- Corner readouts with thin connector lines into the orb: 4 macros
  (name + % value, micro-knob). Click-drag vertically to edit.
- Right column: preset category (11 px, dim) → preset name (large) →
  favorite heart, shuffle (intelligent randomizer), prev/next. Below: module
  pills — **Osc A · Osc B · Grains · Sub · Noise** — each with enable dot,
  icon, name, solo (headphone) and mute. Click a pill body → jumps to that
  module on the Engine page.
- Bottom perf bar: PB/MOD wheels (drawn, draggable), clickable keyboard with
  octave markers, scale lock badge (key + scale, lock icon).

### Engine
Two-column detail of the Phase 1–3 panels (oscillators, filters, envelopes)
restyled to this language: pill headers, arcs not boxes, mod rings intact.

### Mod
Full-width matrix + LFO editor with the drawing canvas; badges dock at top.

### FX
Rack of effect pill-cards in chain order, drag to reorder (Phase 4).

### Browse
Full-page preset browser: search, tags, categories, favorites (Phase 6).

## Interaction rules
- Every control edits with vertical drag AND double-click numeric entry.
- Drag-and-drop everywhere: sources onto anything ringed, WAV onto Osc pills.
- Animations 120 fps target; orb on OpenGL; everything else vector.
- No menu dives for sound-critical actions; max 1 click from Play page to
  any module.

## Mapping to existing code
- Palette constants live in `source/ui/AuraLookAndFeel.h` (updated to this
  spec). The orb, nav rail, perf bar, and page container are new components
  scheduled with Phase 4 (visualization pass gives the orb its audio data)
  and Phase 5 (XY morph macros land with the Motion Engine).
- XY Morph Pad node positions = 4 macro params (already in APVTS).
- Module pill enable/solo/mute map to existing osc/sub/noise enables plus a
  per-module solo bus (Phase 4 mixer work).
