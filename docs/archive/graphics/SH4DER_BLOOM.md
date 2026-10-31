# SH4DER-CORE bloom and the blade's colour

**Status:** 2026-10-26. She approved the storyboard ("okay try that"). The library is committed (8389048). The engine hook (level.c: the ramp, MAX WHITE's structured white, the bloom draw) is applied in the shared tree with the gallery work, and goes into her next test images (gallery.cdi, b3). Not booted yet.

## Her asks

1. The energy sword glow is brighter, with way more at the top, like a bloom, from the tubes and the feather.
2. On gallery.cdi the sword is just plain white.

Storyboard: [docs/images/sh4der_bloom_storyboard.png](../../images/sh4der_bloom_storyboard.png), from [tools/sh4der_bloom_storyboard.py](../../../tools/sh4der_bloom_storyboard.py). That tool's `bloom_ref`, `ramp_colours`, `ramp` and `blade_k` are the reference maths the host tests pin.

## What CE does, and what we match

- **The halo.** CE's halo round the blade is additive glow sprites: the two glw! widgets, 64 `rasterizer\glow sprite` particles each, 0.05–0.11 wu (`objects/widgets/glow.c`). The port has no widget renderer. The bloom is the stand-in for that halo, as the tubes are the stand-in for the widgets' motion.
- **The colour.** CE's blade texels, sampled at the blade's own vertex UVs (bitmap `energy sword`, a50), run from saturated blue at the tips, rgb (0.35, 0.60, 0.78) with saturation 0.55, to white-hot, (0.91, 1.00, 1.00) with saturation 0.09. CE draws them additively, so the blade reads as a blue-white gradient.
- **Our match.**
  - The ramp's EDGE is the texture average's hue at saturation ×1.6: (0.44, 0.82, 1.00), saturation 0.55.
  - Its CORE is the same hue at saturation ×0.25: (0.91, 0.97, 1.00), saturation 0.09.
  - A vertex takes mix(EDGE, CORE, k²) × k, where k is the blade intensity. Dim parts read saturated blue, tube peaks read white-hot, and the tube and blocker structure stays.
- **Departures.**
  - "Brighter, way more at the top" is a tuning departure on her ask.
  - The exact per-texel pattern is not reproduced (no texture, her ruling); the two-stop ramp stands for it.

## Why the sword was plain white on gallery.cdi

The viewer's GLOW MAX WHITE test (`level.c sh4der_white`, gallery_ui.h) set every blade vertex to 1.0. That ignored the tubes, the blocker and the colour, so the blade became a flat silhouette.

**MAX WHITE after.** The same masks, run white-hot:
- glow 0.80..1.00, floor 0.75;
- the blocker inverted (depth −0.6), so its knot is the brightest part;
- white EDGE and CORE;
- a huge tip disc (radius 0.24, peak 1.8).

It is never flat.

**NORMAL.** Before, it was one flat average colour, which additive blending pushes toward white. After, it is the ramp above, plus the bloom.

## The bloom

All of it is untextured, added through the sword's own header (SRCALPHA / ONE): depth test on, depth write off, TR list, unfogged, VRAM 0.

- **Ribbon.** One strip along the blade, facing the camera about the blade's axis (its width direction is x̂ × (eye − axis)).
  - 3 rows: the root, the blade tip, and a tail past the tip at 0, so the ribbon ends inside the tip disc and not on an edge.
  - 5 columns: edge, mid, centre, mid, edge.
  - Across, the strip uses SH4DOW-DC's feather (`sh4dow_feather_in_`): 0, 0.62, 1, 0.62, 0 for the shipped width.
  - It is 16 triangles.
- **Tip bloom.** The general feathered disc: centre + 6 rim vertices facing the camera, 6 triangles. One rim vertex points down the blade, so no flat side crosses the ribbon.
  - The disc is general (centre, radius, colour, peak) so the hologram's chest can use it later. It is not built now.
- **Level of a ribbon vertex.** feather(column) × fade × (glow × along(row) × (tube_floor + (1 − tube_floor) × tube(point)) + boost × knot(row)).
  - along = root at the root, tip at the blade tip, 0 on the tail.
  - tube(point) = the blade's own tubes at that ribbon point, so the swirl brightens that side.
  - knot = the blocker's feather along the axis, so the blocker brightens the bloom where it passes: the energy knot, the opposite of its mask on the blade.
- **Level of the tip disc.** fade × (glow × peak + boost × knot(tip)) at the centre, 0 at the rim.
- **Colour.** The same ramp: mix(EDGE, CORE, min(level, 1)²) × level, each channel clamped. The centre is white-hot and the edges are cyan.

| Preset | Width | Root → tip | Tip disc | Boost | Colour |
| --- | --- | --- | --- | --- | --- |
| GAME | 0.0875 | 0.25 → 0.90 | r 0.14, peak 0.90 | 0.4 | texture ramp |
| MAX WHITE | 0.11 | 0.25 → 0.80 | r 0.24, peak 1.8 | 0.8 | white |

## Cost

- **Per sword:** 24 vertices, 24 triangles (the target; the tip disc went from 6 to 8 rim vertices after her gallery-3 screenshot showed a hexagonal flat).
- **Four swords:** 88 vertices and 88 triangles a frame.
- **CPU:** one blade-intensity evaluation per ribbon vertex, about 15 a sword; the disc basis is one normalise; no texture, no VRAM.
- **Fill:** the PVR adds a few small translucent quads per sword. The disc at radius 0.14 wu is about 1/7 of the blade's screen width.

## Lane A, later (a30 holds level.c; hunks to the lead first)

- **After the blade parts are drawn** (`draw_regions` for a mask part / `draw_weapon_mesh`):
  1. `sh4der_bloom_blade(&mesh, &bloom_params, &blade_params, &frame, eye_in_model_space, edge, core)`.
  2. Transform the 24 vertices with the part's matrix.
  3. Submit 24 triangles under `sh4der_header`.
- **MAX WHITE:** the viewer selects the white blade params, the white ramp and the MAX bloom preset. NORMAL never sees `sh4der_white`: a host pin checks that it is set only inside the gallery functions and reset after them.
