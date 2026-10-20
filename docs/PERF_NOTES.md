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
- Follow-up rulings (2026-10-19): far scenery reach per draw distance: 60% 24 wu, 80% 40 wu, 100% 55 wu (cards beyond on every setting)
  (`scenery_far_by_option`, capped by the far clip). Past that reach the model's impostor card stands in out to the far clip (gameplay
  loads far scenery atlases, `model_t.far_card`, VRAM permitting), and the card fades in over the last 15% of the far clip instead of
  popping in. Over the last 15% of the reach the mesh fades in on the translucent list with the card still drawn under it (a
  cross-fade: the mesh is opaque by the time the card goes); a model whose card did not fit in VRAM just fades its mesh there.
- Far scenery LOD line per draw distance (user ruling 2026-10-19, `scenery_low_by_option`): 60% (Performance) always the low version,
  80% low past 16 wu, 100% low past 24 wu (was MODEL_FAR, 15 wu x draw distance). Card/fade reach unchanged: 24 / 40 / 55 wu.

## Shooters and snipers always visible (user ruling 2026-10-19)

"Enemy that shoot at you must be visible at lowest LOD no matter how far away ... all snipers visible crazy far away." level.c
`placement_shooter` now also covers any living enemy carrying a sniper rifle, besides an actor attacking the player. Such a placement
skips the range cull (already), the pixel cutoff, the wall cull, and the far plane (part_vertices keeps its triangles past FAR_Z, as
for the Halo ring), and impostor.c keeps it as its lowest version when the vertex list is full instead of dropping it. Past the character
LOD line it is its lowest version. A shooter in a cluster the PVS/portals cannot see stays culled (it cannot see the player either).

## Next batch (user go-ahead 2026-10-19: items 1-6)

1. HUD meter pip cache (hud_game.c `pip_cache`): a band's finished screen corners and colours are kept under a key of every input (meter,
   band, value range, colours, flash state, screen quad, aspect, scale); an unchanged band is resent with fresh z only. Invalidated when the
   HUD tables are released. Expected: HUDSPLIT pips 2.8 ms -> well under 1 ms while the bars hold still.
2. Model strips at runtime (level.c `mstrip_*` in draw_part): a triangle sharing the last sent edge adds one vertex to the running PVR
   strip instead of three. No format change (parts keep Halo's strip order; model headers do no PVR culling, so strip winding is free).
   Expected: model submitted vertices -40-60%, the PARTS triangle loop down accordingly.
3. BSP colour fast path (xform_chunk): at brightness 1, a baked colour the ambient floor leaves alone and the beam does not light is
   submitted as its own bytes (no float clamp/pack; also no more round-down by one). Expected: a little (1-2 ms in big rooms).
4. P6-P8 sim fidelity: coded, see "Phases 6-8" below.
5. a10 interiors lightmap split depth 1 (`BSP_SPLIT_DEPTH`): a10a 50671 -> 48834 triangles, a10b 68724 -> 66090, a10c 51441 -> 49307,
   a10d 45273 -> 43628, a10e 67019 -> 63056, a10f 68257 -> 65982, a10g 71311 -> 67954. User judges the lighting.
6. Cutscene crowd cards (crewmen at the side consoles, marines except Johnson and the front four): in progress in a new editor version.

## AI movement (WP7, 2026-10-19)

User report: "Janky enemy AI is jerky when running and they constantly run into walls. Pathfinding is bad." Scope chosen by the user: targeted fixes,
no sbsp pathfinding-surface export. Nothing here was booted; the user judges it on hardware.

### Harness first (`tests/ai_walk_test.c`, wrapper `tests/test_ai_walk.py`)

The real `gameplay.c` + `ai.c` + `ai_nav.c` + `collision.c` over the real a10a collision BSP, portals and `ai.bin`. `world->move` is level.c `actor_move`
(`pos[2] += COLL_RADIUS; coll_slide_height(.., COLL_HEAD); coll_ground(.4); pos[2] -= COLL_RADIUS`). Not modelled: door panels, placed scenery
(`objcoll`), rendering. 119 of a10's 2381 firing positions lie in a10a (the rest are in the other BSPs). 77 legs between positions of one encounter that the
portal graph joins (17 cross a portal, "m"; 60 stay in one cluster, "s"), each run from A to B as a patrol (`walk`); the 61 that have a witness position in sight
of both ends again with a marine and a grunt that see the player and shoot while they walk (`fight`, `fightgrunt`; a magic sight every 30 ticks, as
`ai_magically_see_players`). Plus the real squads of 5 encounters, 4 starting variants each, a player walking between positions of other encounters
(`enc_*`: 20 runs, 44 actors, 900 ticks). The cost numbers are host collision counters (`coll_stats`), not milliseconds.

Terms: `moved_ratio` = ticks the position changed / ticks the unit was told to go. `thwarted` = a `world->move` that made under half its step (the body rubbing a wall or
crawling a slope; one baseline call stands for 4 ticks, so x4 for tick-equivalents). `idle legs` = travelling ticks where the walk clip would show idle, over the legs
that arrived: old rule `state != GP_MOVE`, WP7 rule `moving == 0`. `yaw>30` = ticks where the body turned over 30 degrees at once.

### Confirmed OpenCE behaviour followed (source `D:/Workspace-Claude/game-decomps/xbox/OpenCE/source`)

| Change | OpenCE | What it establishes |
|---|---|---|
| every actor, every tick | `ai/actors.c:4200-4243` `actor_update`, `:4245-4263` `actors_update` | each actor runs `actor_move_update` and `actor_unit_control` every 30 Hz tick; only path replanning is timesliced (`actor_get_timeslice`, :1381-1419) |
| walk clip from the throttle | `units/bipeds.c:3607-3634` | `state_desired = move_front..` from `unit.throttle`, never from a combat state |
| `control.moving` per tick | `ai/actor_combat.c:1952`, `ai/action_fight.c:176` and 13 more readers | a bool set the tick the throttle is non zero (the port's `a->moving`) |
| turn rate | `units/bipeds.c:3428-3460` | a moving biped turns `moving_turning_speed / TICKS_PER_SECOND` per tick toward the desired facing |
| facing gate | `ai/actor_moving.c:2416` (`minimum_facing_dot = 0.8660254`), `:2482` (`begin_movement_angle` cosine beyond 0.8 wu), `:2613-2636` (0.95 when a wall lies 0.4 wu ahead), `:2682` (`facing_allows_movement`, throttle only then) | the throttle opens only when the body is within ~30 degrees of the movement |
| waypoint reach 0.15 | `ai/actor_moving.c:2162` `step_reached` | a path step is passed within 0.15 wu (was 0.35) |
| movement thwarted | `ai/actor_moving.c:2169` | a blocked unit passes a step it cannot reach |
| path smoothing with a pill | `ai/path_smoothing.c:587` (0.3 wu `structure_test_pill2d`) | corners are cut only where a body with clearance fits, not a ray |
| discarded firing positions | `ai/actor_firing_position.c:1078` `actor_discard_firing_position`, `:2625`, `ai/actors.h:23` (4 per actor) | a position the actor leaves or cannot reach is remembered, four deep |

### What changed (files)

1. `tests/ai_walk_test.c`, `tests/test_ai_walk.py` (new): the harness and its guards. `tests/ai_test.c`: WP7 cases (30 Hz steps, turn rate and gate, `sense()` leaves the yaw
   alone, no sidestep, the stuck detour, hysteresis and discards, the steered chase). `tests/test_actor_death.py`: the walk clip tests set `a->moving`.
2. **Walk clip from the throttle** (`src/level.c` `actor_unit_state`, `actor_animate`, `actor_footsteps`): `a->moving > 0` instead of `a->state == GP_MOVE`.
   `actor_shoot` sets `GP_ATTACK` and `move_actor` only restored `GP_MOVE` every fourth tick, so the legs blended to idle (6 tick blend) while the body slid.
3. **30 Hz movement** (`src/gameplay.c` `GP_MOVE_GROUPS` 4 -> 1, `GP_MOVING_TICKS`): every actor moves 1/30 s per tick. `#define GP_MOVE_GROUPS 4` brings the hops back
   (the formulas are written for any group count). No render interpolation was needed, so none was added.
4. **Corner skip with the body** (`src/ai.c` `steer`, `src/ai.h` `ai_world_t.body_trace`; `src/level.c` `ai_body_trace`): a waypoint is dropped only when the body can walk
   straight to the one after it (the last: to the destination). The test is the REAL body move (`actor_move`: both spheres, the step up, the slide), not a ray and not a sphere
   sweep (a sweep at body height passed over 0.12-0.15 wu sills the body cannot climb, found with the harness). Waypoint reach 0.35 -> 0.15. Another session's PERF_PLAN phase 6
   item 4 changed the test from every 8 ticks to once per new waypoint (OpenCE smooths a path once, `path.c:949`); with a real move per probe that matters (harness: 110
   collision descents per tick with the 8 tick test against 37 with once per waypoint).
5. **Facing has one owner** (`src/gameplay.c`): `sense()` no longer writes the yaw; `move_actor` turns the body toward its goal at 10 degrees a tick and opens the throttle
   only inside 30 degrees (18 after a thwarted tick); a unit that does not move turns toward the target it perceives at the same rate (`face_target`).
6. **No sidestep shove** (`src/gameplay.c`): removed. `a->blocked` (was `pad_fire`) counts consecutive thwarted moves, by progress alone (`coll_slide_height` answers "not blocked"
   for a slope it cannot climb and the body then crawls). `src/ai.c` `steer`: a progress-based stuck detector (8 thwarted moves, or under 0.12 wu in 30 ticks) plans again from
   where the unit stands and probes six headings (+-45, 90, 135 degrees off the goal) with the body move for a detour of 0.9 wu x strike count (a heading the body walks at least
   half of counts; the end it reaches is the goal); the third strike in a row makes `steer` return "out of reach" and `squad_tick` takes another firing position at once
   (it waited 120 ticks); a plan that found no route is retried after 15 ticks (it was cached empty for good); a path cut short at `MAX_PATH` points is replanned when it runs
   out; a jump of 2 wu between two steers (teleport, checkpoint) restarts the plan and the strikes. `chase()`: the chase of a squad with no firing position (`gameplay.c`
   walked a straight line to `last_target` through the walls) goes through `steer`; a unit that cannot get there fights from where it stands (`GP_AI_HOLD`). A unit that
   waits for its timeslice to choose its first firing position (PERF_PLAN phase 8) now stands and shoots instead of walking at the target and turning round again.
7. **Firing position choice** (`src/ai.c` `pick_position`): the position held gets 3 wu of hysteresis; a position left or given up joins a four deep discard list
   (`ai_unit_t.discarded`, `avoid`) instead of one slot (two unreachable positions took turns for ever); with nothing else left the discards are ignored; a candidate in
   the unit's own cluster that the body cannot walk to in a straight line (a wall inside the cluster) costs 60 wu more.

### Before and after (`AI_WALK_PRINT=1 python -m unittest tests.test_ai_walk` prints every number)

Columns: baseline | +30 Hz and walk clip (steps 2-3) | +body corner skip (4) | +turn limit and facing gate (5) | +sidestep removed alone (6a, shown to see what it did) |
WP7 final (6, 7, on the tree as it stood before the other sessions' phase 6-8 work) | the same in today's tree (with phases 6-8: sight, line of fire, dormancy, timeslice).

| metric | base | 2-3 | 4 | 5 | 6a | final WP7 | final, today's tree |
|---|---|---|---|---|---|---|---|
| walk: moved_ratio (patrol, 77 legs) | 0.233 | 0.957 | 0.957 | 0.957 | 0.937 | 0.986 | 0.985 |
| fight: moved_ratio (shooting marine, 61 legs) | 0.296 | 0.947 | 0.947 | 0.947 | 0.898 | 0.954 | 0.961 |
| fight: yaw>30 ticks / yaw>90 ticks | 1197 / 620 | 9 / 2 | 9 / 2 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| fight: largest yaw change in one tick (deg) | 179.8 | 130.8 | 130.8 | 10.0 | 10.0 | 10.0 | 10.0 |
| walkm (17 portal legs): largest yaw change (deg) | 134.7 | 132.1 | 42.8 | 10.0 | 10.0 | 10.0 | 10.0 |
| fight, arrived legs: idle-legs ticks, old rule / new rule | 674 / 150 | 251 / 0 | 251 / 0 | 251 / 0 | 232 / 0 | 483 / 162 | 414 / 82 |
| fight, arrived legs: travelling ticks | 4766 | 4580 | 4580 | 4580 | 4231 | 5969 | 5487 |
| fightgrunt, arrived legs: idle-legs old rule / new rule | 833 / 153 | 191 / 0 | 191 / 0 | 191 / 0 | 187 / 0 | 278 / 53 | 310 / 59 |
| walk: legs arrived of 77 | 67 | 66 | 66 | 66 | 64 | 68 | 68 |
| walks (60 single-cluster legs): arrived | 50 | 49 | 49 | 49 | 47 | 51 | 51 |
| walkm (17 portal legs): arrived / thwarted moves | 17 / 2 | 17 / 5 | 17 / 4 | 17 / 4 | 17 / 38 | 17 / 8 | 17 / 8 |
| fight: legs arrived of 61 | 50 | 49 | 49 | 49 | 46 | 54 | 53 |
| fightgrunt: legs arrived of 61 | 51 | 49 | 49 | 49 | 48 | 53 | 53 |
| walk: thwarted moves (baseline x4 = tick-equivalents) | 495 (1980) | 1745 | 1744 | 1744 | 1779 | 459 | 459 |
| fight: thwarted moves | 1310 (5240) | 3417 | 3417 | 3403 | 5337 | 2322 | 754 |
| fightgrunt: thwarted moves | 1223 (4892) | 4732 | 4732 | 4696 | 4497 | 1978 | 422 |
| enc: firing position switches (20 runs) | 6 | 6 | 4 | 4 | 11 | 3 | 3 |
| enc: thwarted moves | 30 (120) | 171 | 186 | 194 | 1058 | 117 | 10 |
| enc: ticks held on a firing position (engaged) | 34423 | 34407 | 34449 | 34186 | 33554 | 34178 | 34583 |
| walk: `world->move` calls | 2859 | 11383 | 11301 | 11301 | 10238 | 9585 | 9655 |
| walk: collision point descents per tick | 13.2 | 45.9 | 46.5 | 46.5 | 37.0 | 110.1 | 36.8 |
| fight: `world->move` calls / descents per tick | 2976 / 23.5 | 10161 / 62.1 | 10161 / 62.1 | 10147 / 62.0 | 10701 / 81.8 | 9019 / 159.6 | 7049 / 44.2 |

Reading it (CONFIRMED by the harness unless marked):

- **The hops are gone**: a travelling unit changes position on 95-99% of ticks instead of 22-30% (the other ticks are turns in place at the facing gate).
- **The yaw jerk is gone**: no tick turns more than 10 degrees; the baseline turned a shooting marine more than 30 degrees in one tick 1197 times in 4766 travelling ticks
  (`sense()` snapped to the target, `move_actor` snapped back).
- **Legs while shooting**: by the old rule the arrived shooting legs showed idle for 674 of 4766 travelling ticks (14%); by the throttle rule WP7 shows idle for 82 of 5487 (1.5%),
  all of them turns in place. HYPOTHESIS, not measured on the console: this is the "sliding feet" part of the jerk.
- **Wall rubbing**: removing the sidestep alone made it worse (6a, 5337 thwarted moves: the shove had been unsticking legs). With the stuck detour, the discard list, the
  reachability penalty and the steered chase it is far below the baseline in tick-equivalents: single-cluster patrols 451 vs 1972, shooting marine 754 vs 5240, shooting grunt
  422 vs 4892, encounters 10 vs 120. Portal legs (the cluster graph) were clean from the start and stay clean.
- **What is not fixed**: 9 of the 60 single-cluster legs join two firing positions with a wall between them inside one cluster (probed: a wall with a +x normal at x -53.6
  between (-52.77, -4.41) and (-54.48, -4.52)); without the pathfinding surface a unit cannot walk round that, so it tries three detours and then takes another position
  (before: 120 ticks of rubbing, then another, with one discard slot). That is the "pathfinding is bad" remainder and needs the sbsp surface export (not done, by the user's choice).
- **Today's tree is slower to arrive** (shooting marine legs 128 ticks against 96): the timeslice of phase 8 delays the first firing position choice by up to 16 ticks; the
  unit stands and shoots meanwhile (see item 6). The patrol legs show the same delay (143 ticks against 127) for the same reason.
- **Cost (host proxy, HYPOTHESIS for the console)**: `world->move` calls per travelling unit x2.4-3.4 and collision point descents per tick x1.7-2.8 in today's tree (every tick
  instead of every fourth). Boot A measured move 0-2 sweeps a frame at 14 frames a second; expect 0-6 now plus the stuck probes (a real body move each, a few per stuck event).
  Nothing here was timed on the SH4. If FP_PHYSICS grows past the budget in a crowd, set `GP_MOVE_GROUPS` back to 4 and add render interpolation (not written), a Dreamcast
  departure from `actors.c:4200`.

### Remaining departures from OpenCE (Dreamcast constraint, or not traced)

- Begin-movement angle 30 degrees: OpenCE's fallback at `actor_moving.c:2416`. The actr tag's `begin_movement_angle` (`actor_definitions.h:117`) becomes `runtime_begin_movement_angle_cosine`
  (`:118`, used at `actor_moving.c:2482` beyond 0.8 wu) in a tag postprocess that is NOT in the OpenCE source, so the a10 effective value (the earlier investigation said cosine 0.0, i.e.
  a 90 degree gate; cos(0) would be 1.0) is unverified: HYPOTHESIS, left at 30 degrees (WP7b item 5: not implemented for that reason). The wall test of the gate is the previous tick's
  thwarted move, not OpenCE's 0.4 wu line test (a world trace per moving unit per tick).
- Turn speed: since WP7b per kind (see "WP7b" below); jackal and hunter keep 300 deg/s (not read).
- (Closed by WP7b) A moving unit faced its movement, not its target, and had only move front. It now keeps OpenCE's candidate facing and plays move back / left / right.
- No pathfinding surface (`ai/path.c`, up to 131072 surfaces): inside a cluster a unit walks straight. The stuck detour is a Dreamcast substitute for OpenCE's avoidance rays
  (`actor_moving.c:1380-1470`) and path surface, not a port of them (HYPOTHESIS that it behaves similarly on open ground).
- A stationary unit turns at the same 300 deg/s toward its target; OpenCE turns the upper body first and starts a turn clip past a 90 degree threshold (`biped_update_turning`).
- `go to and face` still snaps the facing when the unit has arrived (`ai.c` `cl_perform`).
- Actors collide with the player's body (0.2 wu radius, 0.30 head, `level.c actor_move`) while their hit radii are 0.18 / 0.16 grunt / 0.28 hunter: unchanged.
- A sill between 0.12 and 0.15 wu above the floor stops the body (COLL_STEP 0.12) but lets a unit that sank 0.02 wu on a slope get wedged in a pocket (seen in the harness at
  (-61.55, -3.78)); the detour with its half-walk headings gets it out. The step height itself is unchanged.

### What to look for when booting (the user boots)

1. Run an a10 firefight in a corridor and a room: enemies should walk every frame (no 7.5 Hz stepping), turn visibly rather than snap, and keep their legs going while they shoot.
2. A unit that cannot reach its firing position should stop pushing at the wall after a few seconds (three strikes) and take another; it should not slide sideways along walls.
3. Frame time: the `TRACE move` and `steer` counters and FP_PHYSICS in a crowd (the sim moves every unit every tick now).
4. Enemies turning in place before they set off is intended (gate at 30 degrees); if it looks sluggish the turn speed is the tag value to dig out. A unit just alerted stands for up
   to half a second before it picks a position (phase 8 timeslice); if that looks wrong it is the timeslice, not the steering.

## AI facing while fighting (WP7b, 2026-10-19): coded, host tests green, boot pending

User report after booting WP7: the AI is good, but enemies often face AWAY from the player to shoot him. Two causes, both found in the WP7 code:

- A. A unit at its firing position (`GP_AI_HOLD`, `src/ai.c` squad_tick) never turned to its target: WP7 removed the yaw write from `sense()` and `move_actor`'s HOLD/OBEY branch
  returned before `face_target`. The held body kept its last walking heading and shot from it.
- B. A moving unit always faced its movement heading and always played move-front, so a unit that retreats or strafes while shooting looked like it shot backward / sideways.

### OpenCE trace (source `D:/Workspace-Claude/game-decomps/xbox/OpenCE/source`, lines re-read for this change)

| Source | What it establishes (CONFIRMED) |
|---|---|
| `ai/action_fight.c:100-122` `action_fight_control` | `look.primary_priority = 5`, `primary_direction.type = 2` (target); 7 once `combat_status >= 5`. Priority 5 is `_primary_priority_aiming` (`ai/actors.h:63-71`), above `_primary_priority_facing` (3) |
| `ai/actor_looking.c:1961-1988` `actor_look_affect_movement` | priority >= facing and a non-movement direction => `control.moving_forced_by_aiming = TRUE`, `moving_forced_aim_direction` = the decoded target direction |
| `ai/actor_moving.c:3350-3361` | cleared only when `movement_type != combat` or the actr flag `standing_must_move_forward` (crouching: `crouching_must_move_forward`, chosen by `crouch`; `action_fight.c:104` sets `moving_crouch = FALSE` so a fighting unit reads the standing bit) |
| `ai/actor_moving.c:2529-2538`, `:2854-2929` `actor_move_calculate_controlled_by_aiming` | four candidate facings of the movement vector m: `[0]` m, `[1]` -m, `[2]` (-m.j, m.i), `[3]` (m.j, -m.i) (`:2872-2882`, enum `_actor_facing_*` `:248-254`); picked by best aim dot with hysteresis on the current facing: `aim_dot > best ? (face_dot > best_face \|\| best_face < 0.5) : (face_dot > best_face && aim_dot > 0.5)` (`:2913-2916`) |
| `ai/actor_moving.c:2680-2699` | body-frame throttle by candidate: front i=1, back i=-1, `[2]` ("left") j=-1, `[3]` ("right") j=+1 |
| `units/bipeds.c:3607-3635` | clip from the throttle: `\|i\| >= \|j\|`: move_front (i >= 0) or +1 back; else j >= 0 => +2 left, j < 0 => +3 right. So candidate `[2]` plays move-RIGHT (the unit moves to its right while its body faces m rotated +90 degrees), candidate `[3]` move-LEFT. Halo's local j axis points left |
| `units/bipeds.c:3428-3460` | a moving biped turns `moving_turning_speed / TICKS_PER_SECOND` per tick toward the desired facing |
| `ai/actor_moving.c:2411-2416`, `:2682` | the throttle opens only when the facing is within the begin-movement angle of the desired facing (the gate is measured against the DESIRED facing, i.e. the candidate) |
| `ai/action_obey.c:1137-1186` | a command list unit aims at its target only with the targeting bit (`:1170-1176`, priority 7); `destination_facing` at the destination is `exact_facing` (priority 4) toward the facing point (`:1146-1160`) |

### What changed

1. `src/gameplay.c move_actor`: a HOLD unit calls `face_target` every tick (turning rate limited); an OBEY unit does the same while it is armed and perceives a target, and not while a
   go-to-and-face order owns the facing (new `GP_AI_KEEP_YAW` ai flag, set by `src/ai.c` while `AI_CL_FACE` is up, because `cl_perform` writes the yaw there).
2. `src/gameplay.c pick_move_facing`: the OpenCE candidate selection above, exactly, in 2D with SH4ZAM (`shz_vec2_dot`, `shz_vec2_normalize`, `shz_sincosf`, `shz_atan2f`). Used when the unit is
   engaged (armed, `last_seen > 0`, `target != -2`) and not OBEY; otherwise the movement heading as before. The throttle gate and the turn run against the chosen candidate. The world
   movement `delta` stays along m, so collision, `ai.c` steering and the stuck detector are untouched. `gameplay_actor_t.move_dir` (new, derived each throttle tick, not saved):
   `GP_MOVE_FRONT/BACK/FACE_LEFT/FACE_RIGHT`.
3. `src/level.c`: `model_t.move_dir_clip[3]` / `stance_dir[][3]` hold the move-back / left / right clips found with `anim_find_related` on the model idle and on every weapon class idle (the
   clips are in `anims.pak`; checked: stand rifle, pistol, unarmed, missile and sword all carry back/left/right in the a10 paks); `actor_move_clip` picks the clip of `a->move_dir`
   (falls back to the move-front of the class when a class lacks it), used by `actor_locomotion` (the animator), `actor_footsteps` (so the steps do not go silent while strafing), and
   `actor_unit_state` returns the matching `ANIM_UNIT_MOVE_*` (the fire overlay loops only in move_front, `units.c:7951`, as OpenCE).
4. Per kind turning speed (`turn_step_of`): elite 5.894 rad/s (338 deg/s), grunt 3.1416 (180 deg/s), the rest 300 deg/s. These values are the investigation's reading of the a10 bipd tags (cyborg
   and elite 5.894, marine / crewman / captain 5.236, grunt 3.1416); I did not re-read the tags. Jackal and hunter: not read, kept at 300 (HYPOTHESIS).

### Departures and differences (labelled)

- CONFIRMED difference: the port has no captain kind (a captain is a `GP_MARINE`). Only the a10 captain has the standing must-move-forward bit (elite, grunt and the armored marine have neither;
  the crewman only the crouching bit, and the port has no crouching move). So in the port no kind is forward-only and a captain strafes where OpenCE keeps it facing forward. Per-kind switch not
  added (it would be dead code); add `forward_only(kind)` in `move_actor` if a captain kind appears.
- The aim stays the body facing. OpenCE aims the weapon independently of the body within `maximum_aiming_deviation` (`ai/actor_looking.c:1501-1544`, `:616-633`) and only fires when the weapon
  vector is aligned (`actor_combat.c:2010`, not evaluated in the port, see the fire model comment). So a unit that already walks AWAY from the player when it first sees him keeps running with its
  back turned (the hysteresis keeps the candidate it faces; this is the OpenCE rule, not a port bug), and the port still shoots from that pose where OpenCE would aim over the shoulder or hold
  fire. This is the remaining off-angle in the table below.
- No upper-body turn clip, no 0.4 wu wall line test, begin-movement angle 30 degrees (see "Remaining departures").

### Before and after (`AI_WALK_PRINT=1 python -m unittest tests.test_ai_walk`, `tests/ai_walk_test.c`)

Per shot: the angle between the shooter's body yaw and the direction to `game.player_pos`; "held" = `GP_AI_HOLD`, "moving" = under throttle. Counts are shots over 45 / 90 / 135 degrees of n.
`fight`/`fightgrunt`: the 61 shooting legs (marine / grunt); `fighthold`: the same legs, the unit keeps shooting 5 s after it arrives; `enc`: the real squads of 5 encounters (the player jumps
to another spot every 150 ticks, so a few shots fall inside a turn).

| shots | baseline (WP7) | WP7b |
|---|---|---|
| fight held | 56 / 13 / 0 of 225 | 0 / 0 / 0 of 233 |
| fightgrunt held | 41 / 14 / 0 of 200 | 0 / 0 / 0 of 209 |
| fighthold held (after arriving) | 507 / 311 / 128 of 752 | 7 / 3 / 1 of 774 |
| enc held | 1258 / 956 / 496 of 1639 | 13 / 8 / 5 of 1642 |
| fight moving | 280 / 194 / 92 of 421 | 99 / 44 / 27 of 423 |
| fightgrunt moving | 187 / 130 / 62 of 287 | 71 / 32 / 23 of 303 |
| fighthold moving | 263 / 193 / 89 of 401 | 89 / 42 / 27 of 407 |
| enc moving | 102 / 91 / 83 of 182 | 15 / 7 / 0 of 189 |
| moving shots by move_dir (fight; front / back / face-left / face-right) | n/a (all front) | 235 / 68 / 61 / 59 |

Every remaining moving shot over 90 degrees is `move_dir` 0 (front): a unit already walking away when it sighted the player (the hysteresis case above).

Movement (WP7 metrics, same harness): legs arrived (walk 68 / walkm 17 / walks 51 / fight 53 / fightgrunt 53) unchanged; fight moved_ratio 0.961 -> 0.985, fightgrunt 0.980 -> 0.985; thwarted
moves (wall rubbing) fight 754 -> 789 (10.7 -> 10.9 per 100 moves), fightgrunt 422 -> 473 (5.1 -> 5.5), enc 10 -> 10, walk/walkm/walks identical (no target, nothing
changes); enc held ticks 34583 -> 34749, firing position switches 3 -> 3, reversals 0; fight idle-legs ticks 82 -> 29 of 5481, fightgrunt 59 -> 78 of 7220 (slower grunt turn); largest yaw change per
tick 10.0 (marine), 6.0 deg (grunt). `face_off_ticks` (body more than 60 degrees off its motion) rises 693 -> 3512 in the marine fight legs: that is the strafe, intended. The slightly higher
thwarted counts come from the strafing/backing units spending more ticks at walls; still far below the pre-WP7 baseline (5240 tick-equivalents).

### What to look for when booting

1. Hold a position in front of a group: after they arrive at their firing positions they should turn to face you within about a third of a second and stay facing you (also when you move round them).
2. Run backwards / sideways while they shoot: units that retreat or strafe to a firing position should keep facing you, and the back-step / strafe clips should play (move-back, move-left,
   move-right), with footsteps continuing.
3. Expected leftovers: a unit that was already running away when it saw you can still shoot with its back turned for a moment (OpenCE's hysteresis; the aim-over-the-shoulder / fire gate is not in the port). Grunts turn visibly
   slower, elites a little faster.
4. No new wall rubbing: units should still stop pushing at walls after the three strikes and take another position.
5. A scripted go-to-and-face unit (cutscene, ambush marker) must still end looking where the script says.

## Phases 6-8 (2026-10-19): OpenCE sim fidelity, coded, host tests green, boot pending

User go-ahead 2026-10-19 for PERF_PLAN phases 6, 7 and 8 together. Goal: fewer traces and smaller spikes in firefights (sim was 1-5 ms of 50-80 ms frames, physics up
to 3 ms with actors moving), not a big average win. Not committed, no image built. `tools/assets/convert_campaign.py` changed: the campaign packages need the profile
bake (the WAIT period lives in the package; an old package keeps the every-frame poll, `c` = 0).

### OpenCE traces (re-verified in `D:/Workspace-Claude/game-decomps/xbox/OpenCE/source` before coding)

| Item | OpenCE file:function:lines | What it establishes |
|---|---|---|
| 6.1 PVS gate | `ai/ai.c` `ai_test_line_of_sight` :2314 | `if (p0_cluster != NONE && p1_cluster != NONE && !scenario_test_pvs(p0, p1)) goto obstructed;` before any ray; an unknown cluster skips the gate |
| 6.2 sheet-free sight | `ai/ai.c` :2317-2335; `physics/collisions.h` :60, :75; callers `ai/actor_perception.c` :3997, :4043, `ai/actor_firing_position.c` :1523, :1595 | sight (test_line_of_fire FALSE, every perception and firing-position caller) sets `_collision_test_ignore_two_sided_surfaces_bit`; structure + objects with the sight-blocking types vehicles, scenery, machines block |
| 6.3 line of fire | `ai/ai.c` `ai_test_line_of_fire` :2209-2284, `ai_find_line_of_fire_friend_pills` :2138-2207, `ai_generate_line_of_fire_pill` :2118-2136, :330; `units/bipeds.c` `biped_get_physics_pill` :664-693; caller `ai/actor_combat.c` :2316-2361 | friend pills only, no world collision: the actor's encounter mates (not in a vehicle) and acknowledged living non-enemy biped props; width + 0.15; an AI biped's pill is a sphere at origin + radius (height 0), a player's a pill of standing (crouch-blended) height - 2 radius; a blocked line adds a tick to the burst timer |
| 6.4 steering | `ai/actor_moving.c` `actor_destination_update` :2103-2176; `ai/path.c` :949 `path_smooth` | per-tick step advance is 2D math (0.15 wu, or 0.25 wu across the next step while thwarted); smoothing happens once when the path is built, on the pathfinding surface |
| 6.5 phasing | `ai/encounters.c` `encounters_update` :2292-2326, :335 | `ENCOUNTER_UPDATE_INTERVAL` = 15; an encounter's status, timers, squads, platoons, FOLLOW and control run when `index % 15 == time % 15` |
| 6.6 sleep_until | `hs/hs_runtime.c` `hs_evaluate_sleep_until` :2492-2568, `hs_thread_main` :2696-2742 | args (condition [period [timeout]]); period default 30 (:2518); the condition is pushed, the thread sleeps `MAX(1, period)` (:2559, capped at the timeout :2560-2563) and reads the result when it wakes (:2548): one evaluation per period, the first one period after entry; the timeout ends the wait whatever the condition (:2549) |
| 7 dormancy | `ai/encounters.c` :2300-2304, `encounters_test_activation` :4006-4120 (:4112), `encounter_compute_activation_cluster_bit_vector` :635-778 (:704-716, :776-778); `ai/actors.c` `actor_general_update` :3972-4034, `actor_set_dormant` :2978-3043, `actor_update` :4200-4241 (:4217); `ai/actor_perception.c` :6178; `objects/objects.c` :4505-4523; `ai/ai_script.c` `ai_scripting_force_active` :1588-1607 | desire (cluster outside the players' combined PVS) refreshed once a second; no desire or force_active wakes; otherwise an awake actor that may sleep counts `become_dormant_timer` to 60; not while its target is the player, an enemy, alive and acknowledged; the timer resets only on a wake; dormant: no action control, movement, combat, unit control, perception refresh; the unit object is deactivated (no object_update: no damage decay, no shield recharge) |
| 7 wakes | `ai/actors.c` :3501-3507 (heard player shooting), :3540-3543 (magic sight of a player), :3456 (braindead); `ai/actor_moving.c` :2262-2270 and :2301, :2330, :2361 (`actor_move_to_*`) | the wake sources the port maps (damage stands in for the heard shot) |
| 8 timeslice | `ai/actors.c` `actor_get_timeslice` :1381-1419, `actors_update` :4249-4251; `ai/action_fight.c` :133 | one actor per tick gets the timeslice: the most starved one, over 15 ticks and over last tick's highest; the actions choose positions only on it |
| 8 best first | `ai/actor_firing_position.c` :2362-2424 | pre-evaluate without rays, sort, cast the line of sight best first, leave at the post-evaluation bound |

### Where OpenCE disagrees with the plan (OpenCE followed)

- **6.5 follow cadence**: the plan kept follow at 45 ticks; OpenCE runs `encounter_update_follow` with the platoons every 15 ticks on the encounter's phase. Now 15, phased.
- **7 desire refresh**: the plan said "PVS re-entry (cheap cluster test per tick)"; OpenCE refreshes the desire once a second (`encounters_update` :2300), so a unit that
  comes back into the PVS wakes up to 30 ticks later. Followed.
- **7 squad wake**: the plan's "any member fighting wakes the squad (encounters.c:4066-4076 scope)": that block is the encounterless-actor branch, and nothing in OpenCE wakes a
  squad from a fighting member; dormancy is per actor cluster. Not implemented.
- **7 what keeps ticking**: shields do NOT recharge and damage does not decay while dormant (deactivated object). The port keeps only bookkeeping (cooldown, flash timers, the
  `moving` countdown).
- **8 cursor**: the plan's per-encounter round robin; OpenCE's timeslice is one actor per tick over all actors. Followed (`ai_state_t.service[]`).
- **6.4**: the plan's per-tick corner-cut world trace was already gone (WP7 made it a body move every 8 ticks); OpenCE smooths once per path, so the body move now runs once per
  new waypoint (the WP7 session measured 110 -> 37 collision descents per tick in its harness). The per-tick 2D step logic was already OpenCE's (`PATH_ARRIVE` 0.15).

### What changed (files)

- `src/gameplay.h`: `gameplay_world_t.trace_sight`, `.coarse_vis` (appended; NULL = old behaviour); `GP_MAX_STEPS` 2 moved here; `gameplay_actor_t.dormant`,
  `dormant_desire`, `dormant_ticks`; `GP_AI_FORCE_ACTIVE`; `gameplay_actor_wake()`.
- `src/gameplay.c`: `sight_clear()` (PVS gate, then the sight ray) in `sense()` and `attack()`'s 4-tick sample; `fire_line_clear()` = friend spheres / player pill
  (`segment_distance2`, written out over SH4ZAM vector ops: SH4ZAM has no segment or pill primitive), no world trace; `tick_dormancy()` and the dormant skips in the tick
  loop; damage wakes (`cause_damage`).
- `src/ai.c`, `src/ai.h`: encounter phasing (platoon, follow) and per-pair magic-sight phase; the timeslice (`service`, `service_last`, `service_now`) gates
  `pick_position`; `pick_position` rates without rays and casts best first with `PICK_TRACE_BUDGET` 4; reselect `(engaged ? 90 : 240) + (id & 7)`; dormant units skip
  `squad_tick`; a command list go-to and the player's magic sight wake; `AI_OP_FORCE_ACTIVE` sets `ai_encounter_state_t.force_active`, mirrored as `GP_AI_FORCE_ACTIVE`;
  steer's body corner skip once per waypoint.
- `src/level.c` (small, local): `world_trace_sight` (`coll_trace_vision` + `objcoll_trace` + `devices_trace`), `world_coarse_vis` (cluster per body cached by position,
  0.25 wu, invalidated when the PVS changes), both in `combat_world`; `ai_trace` (firing position LOS) = the sight ray; `ai_frame` runs at most `GP_MAX_STEPS` ticks with
  gameplay's clip and epsilon; VERBOSE `SIM ... dorm N`.
- `src/campaign.c`, `src/campaign.h`: a WAIT with `c` > 0 evaluates once per `c` ticks (`delay_target` = next evaluation time), timeout first, validated `c <= 32767`.
- `tools/assets/convert_campaign.py`: `sleep_period()` emits the period (default 30, at least 1) into the sleep_until WAIT's `c`; strict mode refuses a nonconstant period.
- `docs/CAMPAIGN_RUNTIME.md`: the AI paragraph.

### Departures (Dreamcast reasons)

- **6.7 catch-up cap [D]**: `GP_MAX_STEPS` 4 -> 2, the AI loop (uncapped) shares it. OpenCE runs every tick it owes; on the Dreamcast, below ~15 fps every extra tick lengthens
  the frame that pays for it (sim cost 2-3x per frame, the spiral the sim audit found). Smallest change: cap the ticks per frame, drop the rest (brief slow motion, counted
  in `SIM drop`); the 30 Hz tick is unchanged. Behaviour difference: at under 15 fps the game runs slower than real time instead of catching up.
- **8 ray budget [D]**: at most 4 rays per firing position choice (OpenCE has none, only its post-evaluation bound). A world trace is the port's dearest call; when every
  rated position is blocked the unit takes the best of the four it rated (OpenCE would keep walking the list). Without the cap the bound already makes the result equal
  to rating every candidate.
- Port mappings: no props, so a friend for the line of fire is every living non-hostile body and "acknowledged" is not modelled; damage stands in for the heard-shot wake;
  a cluster the port cannot find counts as visible (never rejects, never sleeps); vehicles do not block sight (not in the port's collision tables); placed scenery does
  (`objcoll`), as OpenCE's scenery; squad `disable_dormant` and the transitory-action / path-destination sleep exceptions are not modelled.

### Host tests (added)

- `tests/gameplay_test.c` `perf_fidelity`: denying PVS gate = no sight ray and no fire; sight through `trace_sight` with a world that blocks every ray, and the line of fire
  not tracing the world; an ally on the line blocks, off it does not; 0.2 s frame = 2 ticks + 1 drop; dormant after 30 + 60 ticks, no movement, damage wakes the same tick,
  PVS re-entry wakes within the refresh; fighting the player or force_active never sleeps; NULL `coarse_vis` never dormant. Existing: catch-up 4 -> `GP_MAX_STEPS`; the ally
  rate test moved the player off the marine's line (an allied marine no longer fires through the player).
- `tests/ai_test.c` "PERF_PLAN phases 6-8": no choice before tick 16, then one unit per tick in slot order, reselect staggered by id; best first: 1 ray when the nearest is
  clear, 4 rays to reach the first clear (x 13), the budget of 4 when all are blocked, none when not engaged; encounter phasing (encounter 1 on tick 1, encounter 0 on
  tick 15); dormant unit gets no position; force_active mirrored; a command list go-to wakes. The WP7 position tests take the timeslice first (`starve()`).
- `tests/campaign_test.c` `test_wait_period`: one evaluation per 30 ticks, the first after a period; the timeout on time with no evaluation; `c` 0 every frame. The real a10
  route check counts 39 dialogue lines by the stage switch (one stage-1 line now lands a frame after it).
- `tests/test_perf_fidelity.py`: the converter's period (default 30, explicit, floor 1, port waits 0) and the level wiring (combat world, ai_trace, ai_frame cap, `dorm`).

### Expected at Boot D (with Phase 7+8; this image also carries Phase 6)

TRACE `fire` counts line of fire evaluations now (pill tests, no world trace); `sight` drops with the PVS gate (out-of-PVS targets cost nothing) and dormancy; `pick`
at most 4 per tick (one unit's choice), usually 1-2; PRED about -95% once the packages are rebaked; `SIM dorm N` > 0 when other encounters are resident out of view.
FP_AI + FP_PHYSICS down, hitch lines should stop naming AI.
Checklist: approach encounters cold (sensible positions when first seen, no statues longer than about a second, no catch-up teleport); a full firefight (cover, bursts,
reactions; AI seeing through glass is OpenCE); allies do not fire through you; clear a room, leave, return (state sane); report TRACE / PRED / SIM rows against Boot B.

## 2026-10-19: depth cues (object lighting, fog, object shadows), dev image, boot pending

Baseline the user reported before this change: a10a firefight in the cryo / hangar area at 34 fps, ranging 30-40 fps.

What the change costs (design, not measured yet):

| Item | Where it runs | Expected cost |
|---|---|---|
| Atmospheric fog | PVR fog table, per pixel | none on the SH4; registers rewritten only when the fog changes |
| Object lighting LIGHTMAP | model vertex loop | one more FIPR and six multiply-adds per model vertex, about +0.3 to +0.6 ms at 10-13k model vertices; one 5-point grid query per object that moved 0.05 wu |
| Object shadows (8) | translucent list | one BSP ray per moved caster, 4 vertices each, 2 KB VRAM |

Boot checklist (`out/halo-dce-dev.cdi`):

1. a10a cryo bay (the screenshot spot): the technician and the Chief take the room's light (darker, coloured), soft shadows under feet, the
   far room fades to black.
2. The same firefight spot with VERBOSE: frame ms and FP_MODELS against the 30-40 fps baseline. Then VIDEO MORE OBJECT LIGHTING SIMPLE and
   OBJECT SHADOWS OFF to see what each costs.
3. a30 outdoors: blue-grey distance fog; inside a structure, purple fog. Sky and space backdrop must not turn into fog colour.
4. Glow, muzzle flashes, Cortana: additive, never fogged; they should not show a fog-coloured halo.
5. Report: shadows on stairs or ledges floating, a shadow on a wall, a character too dark in a dim room (OBJ_LIGHT_GAIN 1.6).

## Per-instance detail for every model (user decision C, 2026-10-19): coded, host tests green, next game build, boot pending

The user asked for the editor's LOD choice on every model, not only characters (dce-map-editor *Detail: Automatic / Always high /
Always low*). Labelled Dreamcast departure (AGENTS.md):

- **OpenCE** (re-read in `D:/Workspace-Claude/game-decomps/xbox/OpenCE/source`): `models/models.c:1046-1050` picks the geometry detail
  level from the projected size alone (`level_of_detail_pixels` against `detail_cutoff_pixels`); `render/render_objects.c
  object_get_level_of_detail_pixels` returns `REAL_MAX` for a movie star while a cinematic plays (always the highest LOD). There is no
  per-object choice.
- **Constraint**: the SH4 is bound on model vertices (Boot E: the draw_part vertex loop is 75% of model time) and the PVR vertex list
  has a fixed budget; a per-object pin is the user's tool to spend that budget where it shows.
- **Smallest adaptation**: one rule after every lowering rule of `src/level.c draw_models` (impostor_choose, vehicle_lod, the far
  scenery LOD line, the character LOD rule), factored into `src/placement_lod.h placement_lod_mode` (host test
  `tests/placement_lod_test.c`, wiring `tests/test_placement_lod.py`):
  - Automatic: unchanged (the character rule for characters, the port's size / budget rules for everything).
  - Always low: a near mesh becomes the far mesh, any model.
  - Always high: a far mesh chosen by the size, pressure, VIDEO MORE always_far, far-scenery or character rules becomes the near mesh
    again, **unless the object share of the opaque list is spent** (`choice.list_full`, the cap keep_far and shooters use), so a pinned
    high object can never draw past the object vertex budget; drops (`NONE`) and cards are never changed.
  - Exempt: hero models (`HERO_MODELS`) and movie stars in a cinematic, as before and as OpenCE.
  - The camera-inside fix (a hollow model keeps its near mesh) still runs after it.
- **Remaining difference**: a pinned object's LOD no longer follows OpenCE's size rule; Always high costs the near mesh's vertices
  wherever it is drawn (bounded by the object share), Always low shows the far mesh up close. Old files hold zeros (Automatic), so an
  image without pins draws exactly as before. Characters pinned High were previously only spared the character rule; now the size and
  pressure rules spare them too (the user's request).

Boot checklist (after the next game build, `out/halo-dce-dev.cdi`): pin a prop or door to Always low in the editor, Save, Build game:
it shows its simple version up close. Pin a far crate row to Always high: it keeps its detailed version far away; the VERBOSE object
budget line must not overflow (the cap). Heroes and the cutscene stars look unchanged.

### Same day: reflections rework (user: banding, too far, 9 fps on Fidelity)

- The world reflection pass had no distance limit: it walked chunks nearest first until its 6000 vertex budget ran out. It now stops at
  REFLECTION DISTANCE (default 12 wu) and fades over the last 30% (`detail_fade.h`), like the detail maps.
- WALL REFLECTIONS BASIC / MEDIUM are a fake that needs no second pass: the real pass's per vertex colour times the reflection map's mean
  (BASIC) or a bilinear sample of a 32 px RAM copy (MEDIUM, `env_probe.h`), added through the base pass's PVR offset colour. Cost: the
  env maths per reflective vertex in range (one or two fsrra and a 4 KB table lookup), no second transform, clip or TA submission, no VRAM
  for the map. FULL keeps the real pass. Balanced now uses MEDIUM; Fidelity FULL to 16 wu.
- VERBOSE shows `refl` ms on the `ms AI ...` line: the sheen loop or the real pass.
- Per target sliders replace REFLECTIONS / TARGET: wall, vehicle, armour (OFF / BASIC / MEDIUM / FULL), and REFLECTION DISTANCE.
- Fidelity's other costs are unchanged and probably larger than the reflections: detail and bump maps to 24 wu (two more passes over
  the world), object detail Fidelity (near meshes for everyone), 16 shadows. Compare the `detail`, `refl` and model rows on the boot.
- Enemy sheen (user request): Elite / Grunt / Jackal soso cube reflections as a base pass offset colour on the near mesh only (ARMOUR
  REFLECTIONS MEDIUM / FULL; none on Performance). Cost: one FIPR and a few multiply-adds per near enemy vertex, no pass. a30 models.pak
  rebuilt (only those three models changed; cards re-baked, identical); a10 models.pak still needs the models step (the map editor had it open).

### 2026-10-19: BASIC reflections were not cheap (user: BASIC as expensive as FULL)

Read from `level.c` (no boot numbers yet; the VERBOSE `refl` figure is the check).
- **Vehicle BASIC cost the same as FULL per vehicle.** `vehicle_refl` only chose WHICH vehicles reflect (BASIC the ridden one); each got the
  real pass at `ENV_LEVEL_FULL` (transform, `env_vertex` with two rsqrt per vertex, clip, TA submit, additive fill). Now BASIC draws the
  ridden vehicle through `sheen_part` (the enemy sheen: record tints, Fresnel, per vertex mask, times the map's mean, base-pass offset
  colour, no second pass). MEDIUM and FULL keep the real pass. Departure (CPU): one eye direction per object, no reflected image.
  OpenCE: `rasterizer_xbox_models.c` 1748-1800 / `set_environment_shader_pixel_shader` (tints, fraction, mask) are the same inputs.
- **Wall BASIC / MEDIUM recomputed every reflective vertex every frame** (`world_oct_normal` normalize, rsqrt, fade, pack). The colour
  depends on camera position only, so `sheen_chunk` now caches each chunk's packed offsets (pool 16384 vertices, 64 KB): reused while the
  camera moved < 0.05 wu; while moving recomputed on every 3rd frame (`(sheen_frame + chunk) % 3`) or past 1 wu, so a colour is at most 2
  frames old. A full pool computes uncached. `video_apply_options` bumps `sheen_epoch` (mode or distance changed). SH4ZAM: `shz_memcpy4`,
  `shz_vec3_*`; no new hand math.
- VERBOSE `refl` line now ends `(sheen N new M cached)` vertices.
- Boot checklist (dev image): wall BASIC/MEDIUM `refl` ms standing still (new ~0) and running; vehicle BASIC in a30 Warthog vs FULL
  (triangle count lower, no pass); no visible pop on the wall sheen while moving or on turning the view.

## Hero detail tiers: Chief and first-person arms (user ruling 2026-10-20), dev image, boot pending

User: "For Balanced and Fidelity, me want better looking Chief. Don't care if cost more polygon ... For Fidelity, full Xbox triangle. Break rule. Same for
1st-person arms." The 1200 hero budget and the 0.5 hands decimation now hold for Performance only.

- OpenCE: `models/models.c:1046-1051 render_model` picks the highest geometry whose `detail_cutoff_pixels` the object reaches, no triangle budget;
  `render/render_objects.c:454 object_get_level_of_detail_pixels` gives a cinematic movie star `REAL_MAX` (super high); `interface/first_person_weapons.c:583-596`
  draws the hands with 0 pixels over all-zero cutoffs and one geometry, so always super high. Fidelity is OpenCE; Performance and Balanced are the
  Dreamcast departure (SH4 vertex cost: `draw_part` is ~75% of model time, see Character LOD above).
- Converter (`convert_models.py HERO_TIERS`): two extra near geometries in the same DCMD blob, tier table at header @88/@92. The tier visor repeats the
  base visor record (same vertices, same 4x / 16x tessellations). Every other model is byte-identical.

  | OBJECT DETAIL | Chief near (tris / verts) | FP arms (tris / verts) |
  |---|---|---|
  | Performance (lod0, unchanged) | 1270 / 1677 | 990 / 1042 |
  | Balanced | 1643 / 1977 | 1300 / 1248 |
  | Fidelity (whole Xbox) | 2023 / 2256 | 1618 / 1440 |

- Runtime (`src/model_tier.h`, `level.c draw_regions`): near draws (`lod == 0`) of a model with a tier table take the tier of `hero_tier`
  (= OBJECT DETAIL index, set in `video_apply_options`, so a pause-menu change applies on resume). Cutscenes, the seated Chief, the player body
  and the hands all follow it. The far mesh, cards and LOD rules are unchanged; the object budget counts the drawn vertices live.
- Cost: RAM all tiers resident: Chief blob 97,536 -> 216,900 B, hands 33,032 -> 115,236 B (+~200 KB per map with both). VRAM 0. Per frame:
  FP rig was 4.2-4.4 ms for 1956 vertices (Boot D), so Fidelity arms (+398 verts) estimate +~0.9 ms every frame, Balanced +~0.45 ms. The a30
  seated-Chief triangle gate (test_vehicle_draw) holds for Performance only, by this ruling. FP_LIMIT: c40/d20 1,083,988 -> ~1,166,192 of 1,310,720.
  Player body (player_body.py): 980 of 1024 KB. Campaign asset floor (campaign_floor.py): a50_hangar 9.82 -> 10.01 MiB, tripwire raised to 10.5 MiB
  (test_anims_alpha_maps); HYPOTHESIS it fits, read VERBOSE PEAK on a50_hangar at boot. If it does not: load only the chosen tier (a pause change then
  waits for the next level, like resolution).

## Video preset revision and Performance cutscene Chief (2026-10-20), dev image pending

- OpenCE trace: `models/models.c render_model` (:991, :1046-1051) selects model geometry from projected pixels and its
  `detail_cutoff_pixels`; `interface/first_person_weapons.c:583-596` submits the hands at 0 pixels. OpenCE supplies no Dreamcast
  quality presets or resolution confirmation. The four QUALITY tiers and their 320x240 Xtreme recommendation are therefore a
  Dreamcast UI/performance adaptation.
- The port preserves the hero exception: `src/level.c draw_models` keeps the Performance Chief on the second-lowest near mesh in
  cutscenes until 12 wu, then forces his far mesh only. It never substitutes a card or drops him. This is the smallest SH4/PVR
  vertex-list adaptation; other tiers keep their existing hero behavior.
- `src/menu.c video_presets`: Performance and Balanced are 640x480; Fidelity is the new middle tier; Xtreme inherits the old
  maximum tier and recommends 320x240, with an explicit keep-current-resolution choice. Resolution takes effect after exit to
  the menu and reload. Bump relief is off through Fidelity and 24 wu on Xtreme; reflection ranges are 6/6/16/24 wu and detail ranges 6/12/16/24 wu.
- Boot: compare the Chief in the a10 cryo cutscene and the arms at each OBJECT DETAIL; read FP_MODELS ms on the perf HUD. Result: pending.

## ANTI-ALIASING 2X: PVR horizontal FSAA (2026-10-20), dev image, boot pending

User: spend the idle PVR on anti-aliasing. OpenCE port precedent: `port/linux/src/d3d8_gl.c:90-131` `display.anti_aliasing`
("off" default, "the Xbox drew without any"; fxaa / smaa / ssaa2x / msaa2x-8x), applied to the 3D view at `source/render/render.c:415`.
The PVR's one supersample is KOS `pvr_init_params_t.fsaa_enabled` (pvr.h:687): tiles 2x wide (pvr_buffers.c:180), frame buffer
640 wide (:302), `PVR_SCALER_CFG_FSAA` averages pixel pairs on write-back (pvr_init_shutdown.c:117). New EFFECTS row OFF / 2X
(default OFF, not in QUALITY, settings byte 15: zero padding in every older save = OFF), applied at `level_pvr_start`.

- Dreamcast departure: horizontal only (no vertical supersample, MSAA or FXAA on the PVR); the HUD shares the render, so it is
  supersampled too (OpenCE antialiases before the HUD).
- X scale: `fsaa_x` / `rscale_x` (level.c) and `hud_scale_x` (hud.h); focal stays in output pixels, so LOD pixel thresholds do not
  move. Sites: `screen_consts` (emit, strip_put, models), card quads, flashlight aim, `draw_streak` (width in output px, x scaled
  last), fx, decals, shadows, `space_quad`, `space_emit`, `rect`, `hud.c text_draw`, `hud_game.c quad_verts` / `draw_pips` (+ cache
  key), `loading.c quad`.
- VRAM: OPB area = bin bytes x tiles x (1 + overflow). 32 / 32 bins at 600 tiles would be 1,075,200 B a bank (+1.05 MiB off the
  texture pool); `level_pvr_fsaa` uses 16 / 16 bins: 537,600 B a bank, as the 1x set-up. Tile matrix +7.2 KB a bank.
- Cost guess: PVR ISP/TSP ~2x (GPU row 6-14% -> ~12-28%), CPU none (scale baked into per-frame constants).

Boot checklist (2X vs OFF, same spots as Boot C): `PVR: 640x480 AA 2X ... texture RAM free` line (should match OFF within ~15 KB),
VERBOSE `GPU screen` ms and frame ms; missing / flickering triangles in busy views (16-primitive bins overflowing: fallback 32 / 32
with overflow 2, 460,800 B a bank); HUD and pips aligned; tracer width; space backdrop and sky full width; loading screen, pause
menu, cutscene letterbox and fades; 320x240 + 2X. Emulator GPU timing may not model the PVR's fill rate: real-hardware numbers win.


## Native PVR bump mapping + OFF residency fix (2026-10-20)

User rejected static relief, requested native hardware bump mapping, and explicitly permitted invented graphics for Dreamcast.
Static scalar conversion removed. Native fmt=3 S/R texels now carry OpenCE's P8 palette normals; PVR computes dynamic per-pixel
brightness, multiplied over the existing base with DECAL + DESTCOLOR/ZERO. Source trace and adaptation in
[DETAIL_MAPS.md](DETAIL_MAPS.md#native-pvr-bump-lighting-2026-10-20).

OpenCE: `rasterizer/rasterizer.c rasterizer_environment_reflection_draw` forwards to Xbox
`rasterizer_xbox_environment.c _rasterizer_environment_reflection_draw` (2760 onward); shader P8 bump map and cube bindings,
normalization texture, and scale are source evidence. `bitmaps/bitmaps.c global_vector_palette` defines input normals.
`rasterizer_xbox_hardware_bitmaps.c rasterizer_bitmap_delete` -> `texture_cache_bitmap_delete` / hardware Release establishes
resource deletion; Dreamcast waits for both TA banks before releasing VRAM (existing render_drain discipline).

Deliberate difference: camera-side light, one tangent frame per chunk, no normal-perturbed cubemap lookup; shader bump scale and
UVs retained. First non-degenerate triangle supplies mirrored-UV-aware frame. Curved/mixed-UV chunks approximate; check seams.
Native maps max 64x64, raw 8 KiB, nearest sampling without mipmaps to avoid polar-angle wrap blending; old 128px VQ relief was
7510 bytes. Flat texels neutral, slopes shade with movement. One extra surface pass still costs CPU submission; NOT a free pass.
SH4ZAM vector/root/inverse/atan2 used. Offline normal-array conversion uses NumPy (no Python SH4ZAM equivalent).

OFF waste fixed: world detail/bump preload respects each setting; central texture loader refuses native bump allocation when OFF;
BSP trim only retains enabled layer references, preserving other users; pause OFF drains GPU and frees all native bump VRAM,
resets upload-attempt flags (including failures), releases CPU frame cache. ON may upload again. No static-relief rendering fallback:
old RGB bump packs skipped. All existing campaign bitmap packs regenerated via --only-bumps, staged into assets_build/disc.

Checks: initial SH-4 compile/link passed; converter synthetic normal orientation, transparent-normal fallback, Cartesian reduction,
and native payload tests passed. Full host suite and final dev image validation recorded below when complete. No emulator boot
performed. User boot pending: PoA steel/panels at OFF/3/6 wu while strafing, mirrored UVs and near-plane clipping; look for seams,
shimmer, extra darkening, fog/reflection interference. OFF -> ON -> OFF -> ON while watching VRAM; repeat BSP transition and menu
reload. Record FRAME/GPU/DETAIL/VTX + VRAM before/after. Defaults/preset distances remain OFF/OFF/OFF/24; README/CONTROLS/hint updated.


Validation result: final SH-4 compile/link passed; dev CDI built at `out/halo-dce-dev.cdi` (741141353 bytes).
Main CDI not promoted; no emulator launched. Verified 175 native fmt=3 payloads in 10 staged map archives (twiddled raw,
one level, <=64px, exact 2 bytes/texel). Converter suite: 26 passed. Native runtime UV/light harness: 1 passed (mirrored UV,
head-on/degenerate cases, moving light, strip/list). Resource lifecycle suites: 4 passed after correcting the stale pause-test
navigation (EFFECTS opens on PARTICLES; old test moved down to the next option first). Detail fade wiring checks passed;
full-suite run also exercised its host math test.

Full suite: 1974 tests in 525.040s, 25 failures, 18 errors, 9 skipped (`out/native-bump-tests.log`). One error is the stale
pause test loaded before its correction; corrected targeted rerun passed. Other failures concern ongoing campaign/faction/
package work, including CAMPAIGN_VERSION 6 runtime versus v5 package expectations/assets, allegiance, route and B40 census
checks. Those files were already being changed independently in this shared workspace; this change does not fix or revert them.
Dev image contains that current workspace and is NOT campaign-validated. No claim that boot or visual/performance checks passed.

## Forerunner metal BSP decimation, a30 / b30 / b40 (2026-10-20), dev image, boot pending

User: outdoor towers too high poly, reduce in Blender keeping edges. Render geometry only (collision BSP untouched; no OpenCE
behavior change). `tools/assets/blender_decimate_bsp.py` (runs in Blender via MCP) reads `export/3d/<map>/level/<bsp>/<bsp>.obj`,
writes metal chunks only to gitignored `import/3d/`; `convert_bsp` picks them up (lightmap colour/UV from nearest original vertex).
Terrain, cliffs, lights, glass and every vertex touching them stay exact; chunk outlines between metal chunks only collapse along
their own straight line, so no cracks. Kept vertices never move.

Why not 50%: Halo textures each strip/panel on its own UV chart and splits chunks by material and cluster, so most metal vertices
sit on a seam or border. Texture-exact collapse gave -6% on b30a; ignoring texture -23% with ~4% of faces visibly off. User chose
the middle mode: texture exact except removed slivers under 0.02 wu^2, shape error cap 0.25 wu.

| BSP | metal tris before -> after | BSP tris before -> after |
|---|---|---|
| a30_a | 18466 -> 17604 | 29572 -> 28710 |
| a30_b | 16678 -> 14450 | 31748 -> 29520 |
| b30a | 22817 -> 20763 | 35105 -> 33051 |
| b30b | 22720 -> 21130 | 25208 -> 23618 |
| b40 (13 BSPs) | 187382 -> 171168 | 235145 -> 218931 |

Boot check: b30 tower base/dish/trim bands, a30_b structures, b40 bridges: look for texture slips on narrow strips, lightmap
smear on merged faces, cracks at metal/terrain joins. Undo: delete `import/3d/<map>/level/<bsp>/` and rebuild that map's bsp step.

## HUD VRAM reserve starved the world: prompts as text, traced crosshairs, HUD VQ, upload retry (2026-10-20), dev image, boot pending

User boot (screenshot a10a, every map and preset, AA on or off): floors, doors, characters and the first person pistol undrawn,
overlay VRAM 100%, CPU~ 100%, Tris 2779. T&R at 240p XTREME mostly fine. Started with the HUD-first reserve (20f073f).

Audit (code + bitmaps.json):
- Texture pool at 640x480 is ~1.8 MB: KOS `pvr_buffers.c` puts both TA banks (2 MiB vertex buffer, OPBs x7, tile matrix, 600 KB
  frame buffer each) below it. 320x240: ~3.5 MB, hence 240p ran clean.
- `hud_keep_upload` uploaded ~1.1 MB of raw ARGB4444 HUD sheets before any world texture (every sheet of every weapon HUD).
- A failed upload was final (`tried` set before upload), and BSP chunks / model parts without a texture are skipped (`level.c`
  draw_list `if (!t && kind != 4) continue;`, model part draw): the vanishing. `prof_upload_fails` was counted, never shown.
- Overlay VRAM % divided by 8 MiB: ~78% before any texture.
- Ruled out: AA 2X (~14 KB), cutscene exit (unload_assets frees all), map editor reflection opt-out, rebuilt bitmaps.pak format mix.

Changes (docs/HUD.md adaptations 8 and 13, "VRAM"):
- Prompts print `[A]`, `[L]+[X]`, ... (`button_label`, `draw_runs`); `hud_msg_icons` / `_sm` (192 KB) never uploaded.
- Crosshairs: `export_hud_sprites.py SHAPE_TAGS` traces `hud_reticles` / `hud_reticle_warnings` into flat bands (1501 on a10, max 181
  per sprite); `sink_draw` draws them with the meter blend; 152 KB never uploaded. OpenCE state logic untouched.
- `convert_bitmaps.py VQ_INTERFACE`: scope masks, damage arrows, unit / weapon backgrounds, waypoints VQ at 64 px and up: a10
  bitmaps.pak -480 KB, lossless on backgrounds / arrows, max a few 4-bit steps on scope masks and waypoints.
- `texture_for_scope` retries a failed upload once `pvr_mem_available()` has grown past the failure and fits the texture; first 16
  failures per load print `Texture upload failed: <tag> ...`; SIMPLE overlay `UPFAIL n`; VRAM % of the pool after `pvr_init`;
  `HUD textures: ... KB taken`.

Expected: HUD reserve ~1.1 MB -> ~0.3 MB; world room at 640x480 ~0.7 -> ~1.5 MB. Whole-tag estimates: the serial lines decide.

Not in this change: CPU~ 100% (fixed per-frame costs: FP rig ~4.4 ms, HUD pips ~3 ms, VERBOSE overlay ~3.9 ms, vis 1.4-4.3 ms, sim).
Next boot: one VERBOSE screenshot per spot for that.

Boot checklist, 640x480, Performance and Xtreme, a10 / a30 / b30 / b40: serial `PVR ... texture RAM free`, `HUD textures ... KB taken`,
no `Texture upload failed` lines; overlay `UPFAIL 0`; floors, doors, actors and FP weapon draw; prompts read `[X]`; every weapon's
crosshair incl. red-on-target and flashing warnings ("Reload", "No Ammo"); pistol zoom mask edge, damage arrows, unit backgrounds.
