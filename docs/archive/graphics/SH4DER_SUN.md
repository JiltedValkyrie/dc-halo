# SH4DER-CORE sun module: look spec

Status 2026-11-02: spec only, host mocks only, nothing coded for rays. Tracker: F-SUN-OCCLUSION / F-LENSFLARE, stage 4. Her ruling: one look, no slider; parity with Xbox for now: each map's tag tint, scale function, radius; departures only for hardware; look options after she boots it. Senior codes, Parity reviews, Cortana gates.

## OpenCE rays

`rasterizer/xbox/rasterizer_xbox_lights.c:157 rasterizer_sun_glow_draw`:
1. Clear a 64 x 64 window centred on the sun.
2. Draw the occlusion billboard (flare with occlusion radius 50, about 22 px at 1024 wu) depth tested into alpha. Disc shape from its texture: HYPOTHESIS, mock assumes disc.
3. Blur, 4 passes.
4. Additive, no depth, 16 quads: half size `32 + pass/16*80 - 4`, alpha `brightness/(pass+1)`, tint 0xB0B080.
5. `brightness` = 0 at 45 degrees off the view axis, 1 on axis.

Result: a soft bloom out to about 107 px, cut by whatever covers the sun. No long shafts. Mock agrees; no Xbox shot.

## Storyboard

| Moment | Screen |
|---|---|
| Open sky | White core, bloom about 100 px, chain across screen centre |
| Limb crosses sun | Bloom shape cut by limb, chain dims with occlusion |
| Sun fully behind trunk | Nothing: no rays, no chain |
| Sun leaves cover | Chain up 1/4, down 1/2 per tick (stage 1 smoothing) |
| Sun off screen | Chain off at once |

## Modules

| Part | Spec | Cost |
|---|---|---|
| Corona + chain | Stage 3, tag rows (a30 14, title 13), no depth test | flares_generic 15,374 B VRAM a30; 14 sprites, 28 tris |
| T^6 centre (title; a10 space lens on feature/sun) | Second additive quad of bitmap 0, colour 1 - tint, half 0.3 of reflection 0, reflection 0 only | 0 VRAM beyond flares_generic; title bitmaps RGB565 level 0, 23,552 B VRAM (no VQ, no mips); title free about 1,653 KB calculated before it, build 7 measures |
| Occlusion | Stage 1 + 2 sight rays + frame probe, drives all brightness | coded, not booted |
| Ray mask | Previous frame, 16 x 16 cells over the 64 px window, inside the 22 px disc only, sky = 1 | about 98 reads a frame; 512 B VRAM ARGB4444 |
| Ray stack | Additive quads scaling the mask, no depth, tint 0xB0B080, alpha = sum of OpenCE's `1/(pass+1)` in each bin | below |

## Universal look

One setting: 16 x 16 mask, 6 quads. Fill 0.32 screen, 12 tris, CPU not measured.

If frame time fails at boot: 12 sample mask (still 16 x 16 texture, about 55 reads), 4 quads, fill 0.21 screen, 8 tris. Reads nearly the same in the mock. Below this, drop rays, keep chain. Fill ms: Junior boot measure; Senior gives text, bss.

## Why not spokes

12 Gouraud spokes smear the cut wide and leave a soft blob. 24 flat wedges show hard pie sectors (mock limb_edge). Each sees only angle, not limb shape. Mask + stack uses OpenCE's own method. Departure is only: mask from frame read, not depth; fewer quads and cells.

## Look gate for stage 4

MUST pass, 640x480 + zoom, 3 shots (open, limb, behind) beside the mock:
- Behind trunk: 0 ray pixels change.
- Limb cut follows the limb, no sector edge, no square quad edge.
- Open sky: bloom edge round; no band; no dither.
- Mask lag at a camera turn: no ghost limb in motion (boot).
- Chain ghosts do not read back as sky in the mask (frame read sees last frame's flare): test with limb across ghost.
- On a pan with no proven frame: uniform disc x stage 1 fraction.

Numbers line required: fill, tris, reads, VRAM, RAM. Gate log carries MUST CHANGE / CAN WAIT.

## Known limits

- Mock backdrop is stand-in, not a30 render.
- Mock bloom clips white over about 45 px radius: brightness sum 3.38 at centre; OpenCE blend and bitmap may land softer. Retune on real shot.
- HUD and weapon over the window read as cover; OpenCE masks before them (render.c:349).
