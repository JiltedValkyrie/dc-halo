# M8 perf decision log

Running log for [plans/PERF_PLAN.md](plans/PERF_PLAN.md). One entry per boot or decision: what landed, what the user reported, what moved,
what did not. Numbers are the user's Demul/hardware reports; the agent never boots the emulator.

## Boot ladder

A (W+M4 + P0 baseline) -> B (P1-P5) -> C (P6) -> D (P7+P8) -> E (P9) -> P10 only if gated in. Re-rank rule: if AI+Physics+Script+Actors
are much larger than BSP+Models+Anim+Vis in Boot A, land P6-P8 before P1-P5.

## Phase 0 (2026-10-18): measurement hardening, landed, boot A pending

Landed, behavior-neutral:

- `src/perf_counters.h`: `trace_sight/fire/steer/pick/move/proj/player`, `script_preds`; `PERF_ADD`. Instance is a weak definition in the
  header (the plan said gameplay.c) because the host tests link different source subsets (campaign_test.c links campaign.c alone).
- collision.c: `coll_stats_t` {point_traces, sheet_boxtests, sheet_facetests}, `coll_stats_read_reset()`.
- level.c: `prof_portal_overruns`, `prof_rect_rejected`, `prof_rect_bypassed`, `prof_clip_emit`, `prof_ai_ticks`, gp tick delta; four new
  VERBOSE rows (TRACE, COLL+PRED, CULL, SIM). `prof_rect_bypassed` counts only chunks that reach the rectangle test and skip it (more than
  64 clusters, or the box reaches the eye); an overrun frame (rectangles off for everything) shows as `ovf`, not `byp`.
- `sample_resource_peaks()` per-frame call gated on `show_stats`; BSP-load samples kept.
- Host tests: `tests/test_perf_counters.py` (+ `perf_counters_test.c`), stats asserts in `collision_test.c`; the visibility fixtures
  (`test_level_regressions.py`, `test_visibility.py`) gained the new level.c statics.
- Suite status at landing: 1030 tests, 2 pre-existing errors unrelated to this change (`test_mapeditor_core ... pak_decode`,
  `test_scripted_impostors ... clip_policy`; impostor.c and its test are untouched).

Boot A checklist (plus the pending W/M4 items): a10a spawn -> long corridor -> biggest room -> one real firefight. VERBOSE screenshot each.
Report FRAME ms, DRAW row, the four new rows, worst ms, hitch lines. Also flip DEBUG INFO OFF vs SIMPLE at one spot: the fps delta is the
mallinfo gating.

### Boot A results

User screenshots, a10a, DEBUG INFO VERBOSE, 640x480 direct, dev image with P0 counters (2026-10-18). ms = 0.5 s window average.

| Shot | fps | FRAME | BSP | models | vis | AI+phys+script+actors | FX | HUD | wait | transformed / submitted | chunks | clip | byp / rej |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| spawn | 14 | 70.1 | 33.5 | 21.6 | 1.9 | 1.2 | 0.2 | 3.8 | 7.4 | 19495 / 13433 | 111 | 1692 | 16 / 6 |
| room, npc in view | 14 | 70.2 | 26.7 | 22.3 | 2.2 | 1.1 | 4.0 | 3.9 | 8.3 | 18059 / 10891 | 89 | 1676 | 19 / 63 |
| corridor, door ahead | 12 | 81.0 | 44.8 | 15.8 | 2.5 | 9.2 | 4.0 | 3.9 | 0.0 | 21287 / 16172 | 139 | 1202 | 28 / 45 |
| corridor, armed | 18 | 56.8 | 24.9 | 13.8 | 3.9 | 1.2 | 5.0 | 3.9 | 3.6 | 12991 / 9832 | 81 | 947 | 8 / 199 |
| hangar, 3 actors | 9 | 110.3 | 51.9 | 35.2 | 2.2 | 1.8 | 5.5 | 3.9 | 8.6 | 32781 / 19571 | 174 | 2228 | 20 / 0 |
| firefight, 11 live | 11 | 87.9 | 28.7 | 42.7 | 2.3 | 4.6 | 3.9 | 3.9 | 0.0 | 23368 / 15665 | 108 | 3200 | 17 / 36 |

Sim rows were tiny: TRACE sight 0-3, fire 0, steer 0, pick 0, move 0-2, proj 0-1; PRED 9-45 per frame; SIM ai/gp 2-3 ticks per render
frame, drop 0. COLL boxT 1264-23384 per frame with faceT 0-16 (the sheet scan is almost all wasted). CULL ovf 0 everywhere. GPU 6-10%.

Reading, by the re-rank rule:

- **Render is 85-95% of the frame.** BSP + models + vis = 55-95 ms; AI+physics+script+actors = 1-5 ms (one 9.2 ms physics spike in the
  corridor: COLL pt 602, boxT 23384, move 2 -> two actor sweeps scanned the sheets 23k times; that is the phase 3 case, worth doing, not
  the frame budget). Rule says keep P1-P5 before P6-P8. Order unchanged.
- BSP is ~1.4-1.7 us per transformed vertex (about 300 cycles). Matches the audit: per-vertex call overhead, pvr_prim, no prefetch. P1.
- `clip` is 950-3200 triangles per frame through clip_emit, mostly model triangles (P2 item 2 fast path should cut it hard).
- `byp` is 8-28 on a10 although a10 has <=58 clusters: that is the near-plane/eye bail in `chunk_in_view`, so P5 item 4 pays on a10 now.
- `ovf` 0: the portal budget is not overrunning; P5 item 3 needs no PORTAL_WALK_MAX change.
- **FX 4.0-5.5 ms is a bigger HUD cost than the plan assumed (HYPOTHESIS, not yet confirmed).** FX is 0.2 ms at spawn, where the
  tutorial hides the HUD (`armed 0`), and 4-5.5 ms in every shot with the HUD up. `draw_weapon_effects()` (level.c, booked as FP_FX)
  builds the tag HUD frame: motion sensor, nav-point traces, `hud_game` draw. So the P2 HUD items (hud_sensor `powf` per blip slot,
  hud_layout, aim.c powf) are worth more than their "S" rating: do them early in P2 and re-measure FX. Confirm by splitting FX
  into fx_update / draw_fx / draw_projectiles / draw_weapon_effects at the next boot, or compare with the HUD hidden.
- HUD 3.8-3.9 ms constant with VERBOSE on; the 15 snprintf rows are part of it. Compare SIMPLE to see how much the overlay itself costs.
- OFF vs SIMPLE fps delta (mallinfo gating) was not reported; not needed to proceed.

## Phases 1-5 (2026-10-18): coded after Boot A, Boot B pending

Host tests green for everything with a host path; level.c is DC-only and compiled with kos-cc (no warnings). Not committed: the repo owner
commits (no commit was asked for).

**P1 render/submit** (level.c, flashlight.h): `frame_far_z` per frame instead of the FAR_Z macro; `outcode_k` forced inline with hoisted
frustum constants; BSP base pass split into six specialised loops (`xform_chunk`: glass, engine, additive, lit, lit+beam, flat) with
`SHZ_PREFETCH` of the vertex two ahead, `shz_dcache_alloc_line` on each 32 B xf record, and the packed ARGB written into `xf_argb` where the
colour is computed (strips no longer call `pack_color` per vertex); `xf` and `xf_argb` are `memalign(32)`. Submit: `ta_vertex` / `emit` write
`pvr_dr_target()` + `pvr_dr_commit()` instead of `pvr_prim` per vertex; screen constants (`scr_cx..scr_sy`) set once per frame
(`screen_consts`, from focal, xsq and rscale); one fewer rounding shape per coordinate (sub-ulp). Flashlight functions are `static inline` in
flashlight.h (`tests/test_flashlight.py` passes unchanged). Sky: `gsky_draw` transforms once per frame (`gsky_xf_frame`), and
`space_planet_triangle` takes outcode trivial accept / reject before the clip chain, then `space_emit` through the store queues. KOS rebuilt
with `-DNDEBUG -DDBGLOG_DISABLED` (environ.sh line 132; backups `environ.sh.pre-ndebug.bak`, `lib/dreamcast/libkallisti.a.pre-ndebug.bak` in the
KOS tree), game objects rebuilt. Item 9 (double literals at the old :4931): the code there is `frame_profile.worst_ms+.5` on a `double`
field once per frame, so no change was needed.
Risk to watch in Boot B: garbage or missing triangles (TA stream through the store queues), wrong colours (xf_argb), lit-ness changes
(flashlight loops).

**P2 models/HUD** (level.c, anim.c, hud_sensor.c, hud_layout.c, aim.c, objcoll.c, weapon.c): 2-bone skinning keeps node 0 in XMTRX and
takes node 1's image with three `shz_vec4_dot` (rows per node in `draw_ctx_t`); `w16` is a direct load (it was a `_memcpy` call per skinned
vertex); `emit` straight from `draw_part` when no corner is at the near plane or past the guard band (the `CULL clip` counter now counts only
real clips); `SHZ_PREFETCH(vb+48)`; `anim_mat_mul` is `shz_xmtrx_load_apply_store_3x4`; hud_sensor distance compression cached per blip at
refresh and the radius table computed once; aim.c memoises the exact `powf` zoom factor (never `shz_powf`) and uses one `shz_sincosf`;
`fmodf_pos` is `shz_wrapf`; floorf/ceilf to the SH4ZAM ones; the `tick*0.5f` sine is wrapped with `shz_fmodf` (the -mfsca overflow); objcoll
keeps float copies of the grid size. **Skipped, on Boot A numbers:** anim pose-eval typed loads and the `adata` stride cache (anim bucket
0.1-0.9 ms), fx.c `inv_life` and header inlining (no particles in view cost), streak/tracer `shz_inv_sqrtf`, gameplay.c homing sincos. Add them
if FP_ANIMATION or FP_FX stays high after Boot B.
**FX is split on the overlay** (`FXSPLIT update/fx/proj/hud` ms): Boot B tells whether the 4-5.5 ms is the tag HUD (my hypothesis) or
something else.

**P3 collision** (collision.c): `dist` forced inline; swept box hoisted out of the sheet loop; 16x16 XY sheet grid built at `coll_load`
(ascending sheet order through a bitmap, so hits and ties match the scan; `tests/collision_test.c` compares 4000 random traces on a
300-sheet level bit for bit and requires the grid to test at least 4x fewer sheets), linear scan for coll models and below 32 sheets;
`shz_divf_fsrra`, `shz_sqrtf`, `shz_inv_sqrtf` where the argument is positive. Populate cadence: once per 8-tick block, a restart or
backwards tick runs at once (the old `(tick&7)==0` per frame skipped or double-ran off 30 fps).

**P4 vertex diet: measured, not applied.** a10a triangles: depth 2 (the converter default) 50671 (95885 strip vertices), depth 1 48834
(-3.6%), depth 0 (no split) 44710 (-11.8%). The plan expected -25-40%; the split only adds 15% over Halo's own 40934 triangles. The
per-BSP table (`BSP_SPLIT_DEPTH`) is in `convert_bsp.py` and empty, so a10 is bit-identical (backup compared). If you want the -3.6% or -11.8%
for a10 and accept the lightmap change, add the entries and I rebuild.

**P5 culling:** DCO2, portal adjacency; near-plane rectangles declined with a geometric argument (docs/CULLING.md). `byp` stays 8-28 on a10 by
design.

### Boot B results (user screenshots, a10a, 2026-10-18; P1-P5 image)

| Shot | fps | FRAME | BSP | models | vis | wait | FX (= hud) | HUD | transformed / submitted | chunks | clip | byp / rej | boxT |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| hangar, npc | 12 | 80.2 | 33.0 | 27.5 | 1.9 | 8.0 | 3.9 | 3.9 | 28996 / 20237 | 136 | 6 | 14 / 14 | 24 |
| red corridor | 13 | 79.8 | 28.7 | 30.6 | 1.5 | 7.5 | 4.8 | 3.9 | 28164 / 20589 | 118 | 29 | 9 / 16 | 16 |
| facing wall | 17 | 58.1 | 17.8 | 19.9 | 1.4 | 7.7 | 4.7 | 3.9 | 11821 / 5734 | 30 | 48 | 9 / 13 | 0 |
| dark pillar | 33 | 30.1 | 3.9 | 4.5 | 0.5 | 10.2 | 6.1 | 3.8 | 3765 / 2006 | 13 | 14 | 3 / 2 | 0 |
| firefight, 9 live | 17 | 60.2 | 13.1 | 23.5 | 1.2 | 9.2 | 4.5 | 3.9 | 15278 / 13520 | 61 | 71 | 19 / 15 | 136 |

No garbage triangles, wrong colours or missing geometry are visible in the screenshots; the user did not report any. No hitches above 1-3.

What moved (shots are not the same positions as Boot A, so per-unit numbers are the fair comparison):
- **BSP ms per transformed vertex: Boot A 1.2-2.1 us, Boot B 0.86-1.5 us** (about -35%). The P1 target was -30-50% on FP_BSP.
- **CULL clip: 950-3200 -> 6-71 per frame** (-95-99%): the P2 fast path (the model triangles no longer go through clip_emit).
- **COLL boxT: 1264-23384 -> 0-136** (grid); physics 0.3-1.6 ms; no 9 ms spike seen (that spot was not revisited).
- Firefight (9-11 actors): 87.9 -> 60.2 ms, models 42.7 -> 23.5, BSP 28.7 -> 13.1, with fewer transformed vertices (23368 -> 15278).
- DRAW submitted/transformed ratio unchanged in kind, `ovf` 0, `byp` unchanged as predicted.
- **FX = the tag HUD, confirmed:** FXSPLIT `fx 0.0-0.1, proj 0.0, update 0.0, hud 3.9-6.1 ms`. Everything else in FP_FX is nothing. It is 4-6 ms of a 30-80 ms frame (20% of the 30 ms frame).
- **wait 7.5-10.2 ms** in every shot (10-15% of the frame, 33% of the 30 ms one) while the GPU renders 5.5-7 ms: with the single vertex buffer the CPU cannot start the next frame's lists until the previous render has finished, and `update` is only 0.2-0.5 ms so there is nothing to overlap. ~~Removing it needs the vertex buffer double buffered, which needs VRAM (91-95% used), so it is parked.~~ **Corrected 2026-10-19:** KOS `pvr_buffers.c` `pvr_allocate_buffers` (:249-307) lays out both TA banks (vertex, OPBs, tile matrix, frame buffer at 0x0 and 0x400000) regardless of `vbuf_doublebuf_disabled`, and `texture_base` (:310) is twice the per-bank size. The flag only gates the bank toggle (`pvr_irq.c:92`) and the `pvr_wait_render_done` at the first list begin (`pvr_scene.c:102`). Double buffering at the same 2 MiB costs no VRAM; `level_pvr` now enables it and `render_drain` adds `pvr_wait_render_done` before VRAM frees. Boot pending.
- The 30 ms frame (33 fps, 13 chunks) is the first 30 fps frame of this project.

Re-rank (render still the whole frame; sim 1-4 ms; TRACE rows 0-6): P6-P8 would trim at most a few ms in firefights (physics 1.6, AI 0.3, actors 0.3). Remaining render cost is models (4.5-30 ms) and BSP (4-33 ms), plus the HUD at 4-6 ms. Order change: HUD first (cheapest, 20% of the light frame), then P9 (pose/skin once) and P10 (model strips) ahead of P6-P8, since the fidelity phases cost separate boots for a few ms. P6's PVS gate and sheet-free sight traces can still ride along later for firefight spikes.

### After Boot B (2026-10-18): HUD fix and MODSPLIT, Boot C image

- **HUD (FP_FX) 3.9-6.1 ms: cause found, fixed (untested).** `find_entry` (level.c) scans every texture record of bitmaps.pak linearly, and
  `level_hud_texture` / `level_hud_size` call it twice per HUD sprite every frame (about 100 sprites and meter pieces), trashing the data cache each
  time. It now has a 256 slot direct mapped cache (misses cached too) stamped by `entry_epoch`, which changes when the entries array is loaded
  or freed. Expected: FXSPLIT `hud` from 3.9-6.1 ms to well under 1 ms, so FP_FX 4-6 -> about 0.2. The HUD bucket (3.8-3.9 ms, constant) is the VERBOSE
  overlay's own text drawing, not the game HUD: measuring with VERBOSE on costs about 4 ms; compare SIMPLE to see it.
- **MODSPLIT row** on the overlay: milliseconds and transformed model vertices of the first person rig, `draw_models` opaque and `draw_models`
  translucent. It decides P9 (pose/skin once, worth it only if `tr` is a real share) against P10 (strips, worth it if `verts` per ms is high).
- **The dev image now also contains the vehicle session's work.** `src/vehicle.c` compiles again and `level.c` calls it (that session edits the same
  tree), so the Boot C numbers include vehicle code (vehicle sim, vehicle placements). Compare against Boot B with that in mind.

### Boot C results (user screenshots, a10a gameplay and the opening cutscene; image with the HUD cache + MODSPLIT, 2026-10-18)

MODSPLIT, per frame (ms = time in the call, verts = model vertices transformed):

| Shot | FRAME | models | op ms / verts (us per vertex) | tr ms / verts | rig ms / verts | BSP | wait |
|---|---|---|---|---|---|---|---|
| cutscene: Pillar of Autumn exterior | 70.0 | 18.9 | 17.4 / 5456 (3.2) | 2.0 / 602 | 0 | 31.0 | 11.4 |
| cutscene: bridge, 24 actors | 81.2 | 45.9 | 41.7 / 18274 (2.3) | 3.8 / 2116 | 0 | 17.6 | 8.5 |
| cutscene: bridge, close to console | 84.4 | 49.1 | 39.1 / 16649 (2.3) | 5.1 / 2504 | 0 | 17.3 | 8.7 |
| hangar, 3 actors | 79.0 | 24.0 | 23.6 / 11437 (2.1) | 0.7 / 207 | 0 | 32.8 | 10.3 |
| corridor, door ahead | 62.4 | 10.6 | 9.9 / 4543 (2.2) | 0.5 / 95 | 0 | 34.5 | 0.9 |
| dark pillar | 20.5 | 0.2 | 0.1 | 0.1 | 0 | 5.4 | 5.2 |
| hangar, armed, rifle | 80.2 | 27.9 | 22.8 / 11314 (2.0) | 1.0 / 298 | 4.4 / 1956 (2.2) | 35.2 | 4.6 |
| firefight, 9 live | 46.2 | 14.7 | 10.1 / 3900 (2.6) | 0.6 / 100 | 4.2 / 1956 (2.1) | 16.2 | 2.8 |

- **Models cost 2.0-3.2 us per transformed vertex, twice the BSP (about 1.0).** The opaque pass is the whole of it; translucent is 0.1-5 ms. So P9 (reusing the pose for the translucent pass) is worth little here, and the model path itself is the target. The first person rig alone is 4.2-4.4 ms for 1956 vertices.
- Why: `draw_part` sent every triangle through `emit`, which recomputes 1/z, the screen position and the packed colour for each of the triangle's three corners. A model vertex is a corner of about six triangles. Fixed (untested, below).
- **The HUD guess was wrong.** The `find_entry` cache did not move FX: `hud` is still 3.8 ms (armed 0, only the shield bar up), 4.4 ms (rifle HUD), and 1.7 ms in the shot with the shield nearly empty. That pattern follows how many meter pips are lit (docs/HUD.md: a full frame is about 1260 pips, each four vertices), not the sprite count. Each pip vertex went through `pvr_prim`. Changed `quad_verts` to the store queues. The cache stays (it removes a real scan) but was not the cause.
- Physics 3.1-3.2 ms when actors move (COLL pt 532-592, `move 2-3`), the next sim item; `boxT` stays 64-624.
- Cutscene frames are 70-84 ms: the opening scene is a model cost problem (24 actors, 16-18k model vertices), not a BSP one.
- wait 0.9-11.4 ms (varies with how long the CPU frame is relative to the render).

### After Boot C (2026-10-18): model triangles from precomputed vertices, HUD pips on the store queues, Boot D image

- `draw_part` projects and packs each vertex once while transforming it (`xf_scr` x, y, 1/z; `xf_argb`; skipped for vertices at the near plane or past the guard band) and `emit_pre` sends a triangle from those. The values are what `emit` computed, so pixels are unchanged; clipped triangles and the object-detail pass keep the old path. Expected: FP_MODELS op cost per vertex from 2.0-3.2 us towards 1.2-1.5 us.
- `hud_game.c` `quad_verts` writes through `pvr_dr_target()`/`pvr_dr_commit()`. Expected: `FXSPLIT hud` 3.8-4.4 ms -> about 1 ms with a full shield and health.
- Boot D checklist: same spots plus the opening cutscene (bridge with 24 actors), report MODSPLIT and FXSPLIT. Watch for: model triangles with wrong colours, flicker or holes (the new vertex path), HUD bars drawing wrong (missing or shifted pips).

### Boot D results (2026-10-18): both guesses wrong, instrumentation instead

| Shot | FRAME | models | op ms / verts (us/vert) | rig | FXSPLIT hud | wait |
|---|---|---|---|---|---|---|
| hangar, npc | 90.2 | 37.8 | 36.7 / 15583 (2.4) | - | 3.2 | 8.5 |
| cutscene exterior | 63.9 | 19.3 | 17.7 / 5456 (3.2) | - | - | 7.8 |
| cutscene bridge, 24 actors | 83.6 | 50.3 | 50.9 / 20212 (2.5) | - | - | 6.5 |
| red corridor, pistol | 90.2 | 35.6 | 28.3 / 11617 (2.4) | 5.7 / 2242 | 3.8 | 14.0 |
| firefight, shield 0 | 51.8 | 24.8 | 19.7 / 6718 (2.9) | 4.4 / 1956 | 0.8 | 2.4 |

- `emit_pre` (triangle corners from precomputed vertices) did **not** move the model cost (2.0-3.2 -> 2.4-3.2 us per vertex). Emission is
  not where model time goes. The change stays (same output, no cost), the hypothesis is dropped.
- The store-queue pips did **not** move the HUD (3.2-3.8 ms full shield, 0.8 ms empty). The cost scales with lit pips but is not the vertex
  submission. Checked: unsigned/float conversions in `unpack`/`pack` compile to plain `lds/float` and `ftrc` with kos-cc (no double mode),
  so not those either.
- Stopped guessing. New VERBOSE rows: `PARTS` (draw_part vertex loop ms, triangle loop ms, parts, triangles looked at) and `HUDSPLIT`
  (hud_game_frame sections: update, weapon, unit, sensor, nav, messages, screen effects, and the time and count of meter pips). Timed
  only with VERBOSE on.

## Character LOD and the Pillar of Autumn (user ruling 2026-10-18)

The user's rules: every actor further than 9 wu draws its low LOD; once the frame goes over 5000 triangles, the other actors go low too;
hero characters are the exception; the editor gets a per-actor LOD choice; the actors' LODs are too high; the PoA exterior should be
decimated with halo-64's algorithm. Answers to the follow-up questions: the 5000 is the whole frame's triangles (the overlay's Tris), the
near LOD follows halo-64 (600 from the "low" source slot), the PoA drops the lightmap split and is decimated.

**OpenCE departure, stated (AGENTS.md):** OpenCE picks a model's detail level from its projected size only (detail_cutoff_pixels;
models.c render_model). Platform constraint: the Dreamcast is CPU bound on model vertices (Boot C/D: 2.4-3.2 us per model vertex, the
opening cutscene's bridge spends 50 ms on 24 crewmen at their near versions, cutscene actors were locked to the near version). Adaptation:
- Runtime (level.c `draw_models`, after `impostor_choose`): a character model (`characters\...`) that is not a hero (HERO_MODELS:
  Cortana, the captain, the Chief) and would draw near draws far when it is more than 9 wu (`ACTOR_LOW_DISTANCE`) from the camera, or while
  the last frame drew more than 5000 triangles (`ACTOR_TRIS_ON`; off again after 30 frames under 4000, so it does not flip every frame).
  The editor's per-instance LOD (placement_t.lod: auto / high / low) overrides it. Gameplay and cutscenes alike. Behaviour difference:
  crowds and distant characters show their low version where OpenCE would show a higher one.
- Conversion (convert_models.py `BIPED_MODELS`, `BIPED_BUDGET`): non-hero models of the map's biped tags take the halo-64 path,
  near = the first geometry in halo-64's slot preference (low, super low, medium, high, super high) at 600 triangles (was the best
  geometry at 1200), far = the lowest slot at a quarter as before. Heroes keep the best geometry at 1200.
- PoA exterior (convert_bsp.py, a10_space only): no lightmap split, halo-64's quadric collapse (decimate.py) at 60% with open edges
  unlocked: 12390 -> 5543 triangles (locked, it only reached 8147). Unlocked edges can open hairline gaps where two materials meet; the
  user judges the shot, `HALO64_UNLOCK` relocks it.
- Rebuilt a10 models (models, door-collision, object-collision, anims, impostors): total triangles 70380 -> 65181. crewman 2286 -> 814,
  elite 2778 -> 1688, grunt 2158 -> 1273, marine_armored 3709 -> 2555 (many head and armour permutations), pilot 1581 -> 983 (near + far
  of every permutation together). Heroes unchanged. Other maps get it when their models step runs.
- Visible consequence of the halo-64 biped policy: the armored marine's "low" source geometry has no additive visor part, so marines lose
  the visor glow at every distance (halo-64 shows the same). If that matters, add the marine to HERO_MODELS in convert_models.py (and
  level.c) or give it its own slot preference.
- Editor per-instance LOD (helper agent; formats in docs/DCE_MAP_EDITOR.md): profile key `lod` ("high" / "low"), cinematics.bin op 21
  (aux 1/2), .pl byte 29 bits 2-3, campaign spawn flags bits 1-2; runtime sets `placement_t.lod` for cutscene actors, AI spawns and
  static placements. Heroes ignore it.

### Boot E (2026-10-18): the LOD try, user verdict and what changed back

- User verdict: the decimated PoA (a10_space, halo-64 collapse with unlocked edges) was "a triangle disaster"; the 600 triangle near version
  was "very scary" close up; the old far version (a quarter of the near budget) lost heads; cutscene gain small.
- Numbers: exterior FRAME 63.9 -> 48.9 ms (BSP 27.7 -> 15.2, models 19.3 -> 13.3); bridge with Keyes 83.6 -> 79.5 ms (models 50.3 -> 42.4).
  New PARTS row: **the draw_part vertex loop is 75% of model time** (bridge: vertex loop 30.5 ms, triangle loop 10.2 ms; exterior 8.6 / 4.0),
  about 1.8 us per vertex. The disassembly shows one long body per vertex (skin, two-bone blend, lighting, outcode, projection, colour pack)
  with frustum constants spilled to the stack: no single hotspot, so model cost scales with vertex count.
- Changed back / adjusted: a10_space keeps its own triangles, no split (8871, from 12390; no decimation). Character near = best geometry at
  1200 again (visor back); character FAR = the halo-64 biped (low slot, 600 for the model as drawn) instead of a quarter of the near budget;
  ACTOR_LOW_DISTANCE 9 -> 12 wu. Model totals now: crewman 2638, elite 3230, grunt 2789, marine_armored 4786, pilot 1848 (near + far).

### PoA and the far biped, halo-64 method (user ruling 2026-10-18)

- "600 was too steep. 8871 still too high. Decimate it using the halo-64 method, not the hard 600 cap."
- PoA (a10_space): halo-64 collapse (decimate.py) once per cluster over all its materials (`decimate_cluster_halo64`): material borders
  weld by position and move together, only the cluster outline is locked, so no cracks. 8871 -> 7394. That is the floor of the method on
  this mesh (open edges, texture seams and fold checks refuse the rest; ratio 0.25-0.6 all give 7394). MeshLab's collapse with
  boundaries preserved would reach 5963 at 0.4 but is the path whose texture slivers this port dropped; not used.
- Far biped: decimated toward 600 with halo-64's deviation bound (BIPED_DEVIATION 0.015 of the part's size, FIRST_PERSON_DEVIATION in
  halo-64): a collapse that changes the shape more is refused, so 600 is a most. Models now (near + far): crewman 2744, elite 3230,
  grunt 2885, marine_armored 4786, pilot 1851.

## Model vertex loop and BSP facing chunks (2026-10-19)

- draw_part base pass: `part_vertices`, one forced-inline loop per (skinned, colour mode: flat / sun / sun + flashlight), constants in
  registers, `shz_dcache_alloc_line` on xf records; the object detail pass keeps the general loop. convert_models.py stores each part's
  vertices sorted by (node 0, node 1), so XMTRX reloads once per node instead of per vertex. Same pixels up to float rounding.
- BSP chunks split by facing (convert_bsp.py `normal_buckets`, 6 axis buckets, under 24 triangles merged) with a normal cone per chunk in
  bsp/<name>.dcn; build_chunk_order skips a chunk whose every triangle faces away (conservative cone test) before chunk_in_view and the
  vertex transform. Offline estimate on a10a: 18% of the vertices skipped from a random eye (1% with the old chunks). Cost: a10a chunks 642
  -> 1320, vertices 74103 -> 78367 (+6%, border duplicates), strip vertices +2%. VERBOSE CULL row gains `face N` (chunks skipped).
  No visual change: those triangles were culled one by one after the transform before.

## Dead bodies fade (user ruling 2026-10-19)

"Fade enemy out after dying animation stops after 1 second", then "same for marines etc. Don't leave dead things on-screen unless it is a
hero asset." OpenCE departure: OpenCE keeps a dead unit as a persistent object and garbage-collects only under pressure and never while a
player sees it (objects.c objects_garbage_collection 4104-4252, see corpse.h). Platform reason: a body costs what a live actor costs to
draw (skinned vertices), the port is CPU bound on them. level.c `corpse_fade_alpha`: every actor body except HERO_MODELS and the player's
own holds its last frame 30 ticks (1 s) after its death clip ends, fades over 15 ticks (0.5 s) on the translucent list (all parts, vertex
alpha), then leaves the corpse pool. Dropped weapons and grenades are separate objects and stay. Script counts (living count, body
vitality) do not read the corpse pool, so nothing in the campaign changes.

### Boot F (2026-10-19): double buffering (another session) + facing chunks + model loop + fading bodies

- `wait` 0.0 everywhere now (vertex buffer double buffered, VTX row). Hangar (same spot as Boot C) 79.0 -> 66.6 ms; corridor 62.4 -> 53.2;
  a light view 16.9 ms (59 fps).
- HUDSPLIT named the HUD: all of it is the meter pips (unit 3.1 ms = pips 3.1 ms for 765 pips, about 4 us each). Each pip unpacked the
  meter's three colours again (12 divisions). `hud_meter_pip_prepare` unpacks them once per meter; `hud_meter_pip_argb` is now prepare +
  prepared, so the host HUD tests cover both.
- Facing chunks: corridor BSP 34.5 -> 30.2 ms (transformed -11%, `face 40`), hangar BSP unchanged; but `vis` 2.1 -> 4.3 ms, because
  every split piece got its own box test. Now the pieces of one cell share one group (.dcn float 9) and build_chunk_order tests the
  group's box once (the box the cell had before the split): box tests back to the pre-split count, the facing skip kept.

## Characters behind walls (user ruling 2026-10-19)

OpenCE departure: OpenCE draws every object whose cluster the portals reach; walls inside a visible room hide nothing from that test.
Platform reason: each hidden character still cost about 1 ms of skinned vertices. level.c `character_hidden`: a gameplay actor or body is
skipped only when seven sight rays (feet, chest, head, both sides of chest and head at its radius + 0.1 wu, across the view) all hit the
solid BSP hull (collision.c `coll_trace_vision`: no two-sided sheets, no scenery; glass and force-field planes, material types 9/10, pass).
User rule: a partly visible enemy is never culled. Never culled: an actor shooting at the player, anything within 4 wu. Re-tested every 4
frames (staggered), kept drawn 15 frames after a ray last reached it. Cutscenes untested. VERBOSE CULL row: `wall N` = characters skipped.
Doors and scenery do not hide (not in the ray), so this stays conservative.

## Far scenery (user ruling 2026-10-19)

"Rocks/trees need their low LODs drawn much, much farther out ... impossible to drive the Warthog without hitting things ... make them
apply to the draw distance filter." level.c `far_scenery`: gameplay .pl scenery (kind 0, no .pl draw distance of its own) now reaches the
far clip (`far_gameplay` = map far x VIDEO draw distance) instead of MODEL_FAR (15 wu x draw distance), drawn in its far version past
MODEL_FAR. The object vertex budget still applies nearest first (the farthest are the first dropped when it runs out), and a resident card
is still used where the card rules pick it. Lower draw distance = shorter reach, as asked.
