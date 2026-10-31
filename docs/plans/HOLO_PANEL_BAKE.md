# Holo / screen panels: one generic bake rule (PLAN, for sign-off, nothing coded)

Written for: her (via dc-halo-lead) to sign off; dc-halo-graphics (draw side, budgets); dc-halo-parity (data / tool side).
Status: PLAN 2026-10-30. Tracker: docs/plans/FEATURE_GAPS.md F60 (parity) and F2 (holo displays). Her order: every holo / screen panel in the game gets the baked treatment (the lit pieces carry the band, readout inside the lit pieces), not per-model hacks. a10 stays frozen (its x10 panels stay as b10 unless she says).
OpenCE authority: shader_transparent_generic stage combiners, `rasterizer_xbox_transparent_geometry.c:1975-1995` (every map bound), shader tags of the ten maps (read with tools/assets/halotags.py). Departure: the PVR draws one texture per polygon and cannot multiply two, so the combiner is baked into frames (DREAMCAST ADAPTATION, already the rule for the b30 flipbooks).

## 1. Census (ten maps, from assets_build models.json + placements.json + the tag shaders)

Placed count = placements of the model in the map. "Now" = what the port draws today.

| family | combiner (OpenCE tags) | models (placed) per map | now |
| --- | --- | --- | --- |
| A: b30 holo control | face map1 alpha x readout map2 (3.5 tiles, 0.25 s, v slide; b40 `holo halo control`: u slide) + face x band map0 (3.5 tiles, u slide 10 s), add | a30: control 1. b30: control 2, equipment 4, display square 18 / wide 26 / tall 24, panel 50. b40: control 22, halo control 1. c10: control 13, square 24, wide 16, tall 6. c20: square 24, wide 20, tall 149, panel 73 (control, equipment in tag set, 0 placed). c40: control 22, halo control 1. d40: none | flipbook (readout cycle, band frozen) for control / square / tall / wide in gameplay only; panel, equipment, halo control: plain face at 0.58; in every baked scene: plain face |
| B: a50 holo control | (holo control x0.2 rot 90, slide 'a out' 8 s / 20 s) x face alpha + face x static covenant (slide 'a out'); 'blink' variants add a spark colour function; add | a50: dual 13, command control 5, sphere 34, map 1, control 0. d20: control 43, sphere 27, command control 5, map 1. (c10 / d20 / d40 `burning_flame`, `plasma_flame`: a 3-vertex emitter with this shader: not a panel) | face only; 'a out' slides are device driven: at rest (a out 0) the picture is static |
| C: c20 holo control | face x band (x20 tiles, v slide 1 s) + face x0.2 (v slide 5 s), add (stage graph not read yet) | c20: control 32, radial control 20, tri control 20 | face only |
| D: rings / solar | b40, c40 `holo halo ring` (inner ring 2048 x 128 x band 2 s x mask 1024 x 64; outer ring 1024 x 512 x60 tiles x band 2 s; markers), `holo halo solar system` (512 x 512 x band v 6 s x band u 4 s); b30 `holo control ring` (4 shaders: markers, ring innards = info contrail x readout, edge), `holo control room display` (2 shaders) | b40 1+1, c40 1+1, b30 1+1 | map 0 only (band, mask and 2nd map lost: no texanim section) |
| E: a10 command display | 7 indicator / trajectory shaders (static blue-v x0.1, slides 1..12 s), add / component max | a10: command display 4 | a10 frozen: untouched |
| not panels | cortana vol, beams, platform beam, cortana powerup, lifepod entry vol, fb_monitor (cube + one map): additive effects or single-map screens | | out of scope |
| single-map screens | d40 sd background / numbers / text, monitors, terminals: ONE map, no band, no readout | | nothing to bake (F58 already draws them at 1.0) |

Not covered by a census that read only maps with a band or readout map: screens with one animated map (tv static, scrolling text): they animate through texanim already.

## 2. The generic rule (tools/assets/holo_bake.py, called by convert_models / convert_bitmaps; no per-model code)

For every sotr / schi shader with blend add or component max, at least two maps, one time-driven slide (source none) and one still map:
1. Solve the stage graph into additive terms `T_i = mapA x mapB (x constant)`: generalise holo_merge.render (it hard-codes the b30 shader) to read maps, scales, rotation, slide function / period / source and stage inputs from the shader tag (the `texanim.py` record fields already carry these: UV animation, map scale, rotation).
2. A term whose slide source is a device function ('a out' / 'b out'): bake the rest state (source 0), one frame; the existing runtime keeps any live part.
3. Per model, per shader: the atlas box = bounding box of the uv of the parts that use the shader (`holo_merge.display_uv_boxes` generalised; the b30 boxes are the ones in level.c `holo_flip_box`, the c40 panel is 512 x 256).
4. ONE combined frame set per type, played on a timeline (see 3): frame k = the full combiner at t_k = k x hold, each term at its own phase `t_k mod period`. One pass, one texture, 0 extra vertices.
5. Terms whose joint tiling does not fit the box (outer ring: 1024 x 512 tiled 60 times against a 2 tile band) are left as the plain map (written in the bake record as skipped, with the reason).
6. Outputs per map: the frames as bitmap entries under the face atlas tag (graphics' data index scheme) and a small sidecar table (CSV below) the draw code loads; input hashes go in the bake record so a changed shader or tier re-bakes (an image never ships stale frames).

## 3. What the frame count must be (a correction to the datasheet's M6 "6 frames")

Measured on the real bitmap: `static blue band vert` varies only with u (v variation 0.011 against 0.15 along u), its stripes repeat every ~11 px of 64 (autocorrelation peak at 11), gain 0.58 .. 1.0. One slide (10 s) moves one 64 px tile, so six frames (10.7 px steps) would step a whole stripe period per frame: strobing, not a slide. The step must be at most about a third of a stripe: ~20 frames per 10 s (0.5 s hold, 3.2 px steps). The readout (0.25 s period) cannot be sampled at a 0.5 s hold, so in the combined set the readout phase advances by a fixed fraction per frame (it reads as moving noise inside the traces, 2 fps instead of 4 Hz: a stated departure; the readout alpha is 2.7 .. 9 % of a panel). The datasheet's M6 / M1 rows stay as the renders they are, but the recommendation becomes this combined set (called M6x), not six frames. Also corrected: the b40 `holo halo control` readout slides in u (period -0.25), not v as in b30 (the datasheet's M1 strip used the b30 direction; frame 0 is unaffected).

## 4. Budget (VQ + mips, KB per type; vq_kb: 32 px 2.3, 64 px 3.3, 128 px 7.3, 256 px 23.3)

| tier | frames x side | KB per type | use |
| --- | --- | ---: | --- |
| cutscene | 20 x 256 | 467 | pool empty; only the types the scene shows |
| cutscene small | 20 x 128 | 147 | small boxes (panel 93 x 149, display square 104 x 103: 64 px = 67) |
| gameplay | 10 x 128 / 10 x 64 | 73 / 33 | only with headroom (graphics' lazy-reserve + 64 KB slack rule), else 5 frames, else the face |
| fallback | face | 0 | never fails a load |

Types (b30 atlas boxes): control 315 x 316, equipment 168 x 414, display square 104 x 103, tall 352 x 206, wide 355 x 283, panel 93 x 149 (no readout alpha: 0 %), halo control 512 x 256 (own atlas). Seven type rows for family A; a b30 load with six types at the gameplay tier is 6 x 33 = ~200 KB (10 x 64 px), at 10 x 128 px ~ 440 KB: only the headroom rule can say which.
Per-map type counts (placed): a30 1, b30 6 (+ ring, room display), b40 2 (+ ring, solar), c10 4, c20 4 + C family 3, c40 2 (+ ring, solar), a50 4 (family B), d20 4 (family B), d40 0.

## 5. Sequence and what needs her pick

1. Family A, all maps (496 of the ~700 panel placements, 71 %: b30 124, c20 266, c10 59, b40 23, c40 23, a30 1; family B 129, family C 72): the rule, frames, sidecar. Draw: graphics' flipbook table generalised.
2. Family B rest still (one frame per type): a50, d20.
3. Rings / solar: a still bake (map x band x tint at t = 0). The ring strips (2048 x 128, 1024 x 64) are not square: motion needs a strip-to-square repack (uv remap) or stays still; her call.
4. Family C after its stage graph is read.
Her picks: (a) frame count / size per tier (above), (b) a50 family at rest only, (c) ring motion yes / no, (d) the gate: baked scenes outside a10's x10 run the flipbook (graphics: `cinema_mode && MAP_A10`), (e) wording of the readout departure (2 fps phase steps).

## 6. Split with graphics (their message 2026-10-30)

- Me: holo_bake.py, frames, the sidecar rows (CSV: model tag path, face atlas shader path, box x0 y0 x1 y1, frame side, frames per tier, hold s, readout step, data index), bake-record hashes, tests (round trip, box mapping, frame counts, a10 untouched).
- Graphics (level.c): replace the four hard-coded `holo_flip_box` types with the loaded table, per-type frame count and period, non-square boxes (they confirm uv du / dv are separate, the frame is square so the u axis is squeezed 2:1 for a 512 x 256 box), data-index range move (sky composites to 0xC0+), the a10-only gate once she picks, the headroom serial row.
- Budget numbers above are for graphics to say yes / no.
- No bake window without lead's word; no build.

## 7. Unverified

Nothing booted. The frame counts are from the bitmap's stripe period, not from a view of the result; a boot of one cutscene panel at 10 / 20 frames would settle the step size. Whether the c40 machines draw at all is for graphics' CINE WATCH rows.

## 8. Graphics' answer (2026-10-30): agreed points

- Combined set per type, N up to 20, hold per type, one texture per frame, 0 extra passes / vertices: YES. Runtime: frame = floor(t / hold x N) % N, per type table (frames, hold, side, box) replaces HOLO_FLIP_PERIOD / 8 / 4.
- Data index: NO to index slots (the u8 index has only 0x60..0x9F free, 64 slots). Use SYNTHETIC TAG NUMBERS: pak entries are keyed (tag u32, data index u8) and find_entry compares the tag, so frame k of type j is tag `HOLO_FLIP_TAG_BASE` 0x00F00000 + j x 32 + k, data index 0. The sidecar lists per type: model tag PATH(s) (many machines share one atlas), shader index, face atlas tag path, box x0 y0 x1 y1, frame side, frames, hold ms, readout flag.
- Tiers chosen once per load from the headroom, never failing, one serial row per type: T1 20 x 128 (150 KB), T2 10 x 128 (75 KB), T3 10 x 64 (33 KB), T4 5 x 64 (17 KB), T5 still face. budget = pvr_mem_available() - lazy_reserve - 64 KB slack; types walked most-placements first, small boxes first. 20 x 256 only in baked scenes with 2x headroom after the scene's own preload; no 256 in gameplay.
- b40 halo control: frames at 256 x 256 (u squeezed 2:1, undone by the uv map). Family B and ring / solar single frames are the T5 case.
- a10 untouched. Graphics touches level.c only after her sign-off.

## 9. DECISION (parity, delegated by her via the lead, 2026-10-30)

**Frame set (family A panels): frame COUNT before frame SIZE.** Evidence (frame_budget renders, c40 panel, stripe period 25 px on a 512 px panel): 20 frames step 7.3 px = 0.29 of a stripe (a smooth slide); 10 frames step 14.6 px = 0.58 (visible stepping); 6 frames 24 px = 0.97 (strobe, near frozen); 5 frames 29 px (aliasing); 64 px frames blur the trace lines but keep the motion. So the ladder keeps 20 frames as long as possible and gives up resolution first:

| tier | where | frames x side | KB per type (VQ + mips) |
|---|---|---|---:|
| cutscene | baked scenes outside a10's x10, only with 2x headroom after the scene's preload (graphics' rule) | 20 x 256 | 467 |
| T1 | gameplay ceiling | 20 x 128 | 147 |
| T2 | | 20 x 64 | 67 |
| T3 | | 10 x 64 | 33 |
| T4 | | still frame 0 (the face with the band at t = 0, readout phase 0) | one frame |

Small boxes take their own side and never upscale: holo display square (104 px box) 64, holo panel (93 x 149) 128 max. Hold = 0.5 s per frame (10 s band period / 20), readout phase stepped per frame (her accepted 2 fps departure). This replaces graphics' T2 10 x 128 with 20 x 64 (smaller, smoother); graphics' VRAM rule and serial row stay.

**Ring and solar system (family D): OpenCE-exact, NO new visible effect.** The menu's extra tricks (rim glow, grid, scan bar, glitch, ghost, heat haze) are not in OpenCE and are NOT adopted (nothing for her to ok). Instead the band terms are reproduced exactly in form at vertex rate: the band bitmap varies along one axis only (v variation 0.011 vs 0.15 along u), and the meshes are dense along that axis: the inner / outer ring have 145 distinct u columns for 14 stripes (about 10 vertices per stripe), the solar system 167 u / 140 v columns for 7 stripes per tile (about 20 per stripe). So each frame the CPU writes the band gain (and the inner ring's cosine flicker constant) into the vertex colours (290 + 870 + 614 vertices, one table lookup each), and the texture keeps the static terms (ring map, mask, solar map x 0.26): no frames, no VRAM, no extra pass. Departure stated: the band is sampled per vertex, not per pixel (the stripes are soft, 0.58 .. 1.0 gain, so the loss is small); the exact stage algebra of the inner ring (mask and glow stages) is checked term by term at implementation.
a50 / d20 (family B): the at-rest still (her pick). a10's x10 panels: untouched.
