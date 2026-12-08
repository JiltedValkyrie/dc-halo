# M8 perf decision log

Running log for [plans/PERF_PLAN.md](plans/PERF_PLAN.md). One entry per boot or decision: what landed, what the user reported, what moved,
what did not. Numbers are the user's Demul/hardware reports; the agent never boots the emulator.

## VERBOSE back, KOS its own value, the BSP view (2026-10-26)

Her order after the KOS panel build: the old VERBOSE comes back whole (Frame table and graph, Pie, Memory, Report rows), the KOS panel stays as its own DEBUG INFO value KOS (after FOGGY:
value 5, no HALOCFG version step), and VERBOSE gains a BSP view that says what a slow frame spent ([docs/archive/build/PROFILING.md](archive/build/PROFILING.md) "VERBOSE: the BSP view"). The BSP view's timers run only on its
tab; the KOS counters only on the KOS value's KOS view.

**Boot checks.** (1) DEBUG INFO VERBOSE: Frame opens first; X cycles Frame, BSP, Pie, Memory, Report; Report shows the old rows (DETAIL store failed on the last). (2) DEBUG INFO KOS: Pie, Memory, KOS
as before. (3) a30_a and d20 on the BSP tab: walk into the slow spot; the LAST SLOW block names the cause (a BSP part or a phase) with the detail store, heap, uploads and packs of that frame;
a `CAMDIAG SLOW` serial line marks the same frame (CAMDIAG on its first line). (4) Frame tab FPS with the BSP tab never opened is the same as before (its timers are off).

## VERBOSE becomes the KOS panel (2026-10-25)

Her order: deprecate our VERBOSE and use the KallistiOS debug system. KOS facilities checked in `third_party/KallistiOS` (what applies on a real Dreamcast): `dbglog` (`include/kos/dbglog.h`; dead in
our build, `opts.h:50` `DBGLOG_DISABLED` sets the support level to -1), `dbgio` and dcload console (`include/kos/dbgio.h`, `dc/dcload.h`, `dc/fs_dcload.h`; needs a cable or an adapter and a host), the
GDB stub (`arch/gdb.h` `gdb_init`, `gdb_breakpoint`; serial or dcload link), `arch_stk_trace` (`arch/stack.h`), the SH4 counters `perf_cntr_*` (`dc/perfctr.h`) and `perf_monitor`
(`dc/perf_monitor.h`), gprof (`addons/libgprof`, `-pg`, a gmon.out file through dcload: not used), `timer_ns_gettime64`, `pvr_get_stats`, `mallinfo`. The old VERBOSE used `pvr_get_stats`,
`mallinfo` and `timer_ns_gettime64` already; it used none of the others. Chosen (her answers): keep the Pie / Memory panel, add a KOS view of the SH4 counters (on only while it is shown), remove the
Report rows and the Frame table. Not done, offered: `gdb_init` plus `arch_stk_trace` in a debug build flag, a dcload console stream. Details: [docs/archive/build/PROFILING.md](archive/build/PROFILING.md) "VERBOSE: the KOS panel".

**Boot checks.** (1) DEBUG INFO VERBOSE: Pie opens first; X cycles Pie, Memory, KOS; Y freezes. (2) KOS tab for about 5 seconds: all five pairs fill in; on hardware the numbers are non-zero
(an emulator may read zeros: the panel says so). (3) Leave the KOS tab, FPS the same as SIMPLE within the overlay note. (4) Nothing else reads PRFC0 as a clock: `timer_ns_gettime64` (TMU) is
unchanged, check the frame pacing and the hitch log are as before after a visit to the KOS tab.
Open: START closing the overlay (the photo's footer shows it) is not implemented: START opens PAUSED, where DEBUG INFO is set.

## VERBOSE perf overlay (2026-10-25)

DEBUG INFO VERBOSE is now a profiler panel (Frame / Pie / Memory / Report), see [docs/archive/build/PROFILING.md](archive/build/PROFILING.md) "VERBOSE perf overlay". Diagnostic only: the OpenCE rule does not apply (no gameplay,
OpenCE has no equivalent; `render_debug.c` only prints the camera). New frame_profile jobs: Input, Shadow (was FX), Vblank (was Other), Overlay (excluded). The existing rows (FRAME busy, FIREFIGHT
frame line, hitch log) keep their meaning: busy is still frame minus PVR wait, the Vblank bucket is a split of what was Other. Nothing booted; the cost with the overlay off is an estimate (about
a dozen timer reads a frame for the jobs that change added; the whole profiler is 173 timer_us_gettime64 call lines (147 in level.c), ESTIMATE 60 to 120 timed jobs a frame, nothing measured on hardware: F-PERF-MARKS), the cost with it on is what the panel's "overlay N ms" note will say on the first boot: read it, and compare FPS with DEBUG INFO SIMPLE.

## Cutscene crew fidelity (2026-10-23)

- Confirmed OpenCE behavior: `OpenCE/source/render/render_objects.c:object_get_level_of_detail_pixels` gives a cinematic `object_movie_star` `REAL_MAX`; `OpenCE/source/models/models.c:render_model` then selects geometry by its `detail_cutoff_pixels` ladder.
- Dreamcast adaptation: normal non-hero character detail is one load-latched blob (`models.pak`, `models_b.pak`, or `models_f.pak`) for 16 MB RAM, rather than all OpenCE LODs every frame. `convert_models.py` now stores the hand-cut Halo MEDIUM geometry (her cap 2026-10-23: "cap him at medium"; high was too heavy for a30's heap; drawn from Balanced up, Performance keeps its low) as two extra near rows only in `characters\\marine_armored\\marine_armored`; `level.c` selects it only for campaign Johnson (variant 100) or his fixed d40 model during a cutscene. Gameplay remains the selected character tier.
- `convert_bitmaps.py` keeps Keyes' head/body and Johnson's body base maps up to 256 px. Their authored 128 px face/eye maps remain 128 px: resampling would add blur, not source detail.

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

**P5 culling:** DCO2, portal adjacency; near-plane rectangles declined with a geometric argument (docs/archive/graphics/CULLING.md). `byp` stays 8-28 on a10 by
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
- **The HUD guess was wrong.** The `find_entry` cache did not move FX: `hud` is still 3.8 ms (armed 0, only the shield bar up), 4.4 ms (rifle HUD), and 1.7 ms in the shot with the shield nearly empty. That pattern follows how many meter pips are lit (docs/archive/feature/HUD.md: a full frame is about 1260 pips, each four vertices), not the sprite count. Each pip vertex went through `pvr_prim`. Changed `quad_verts` to the store queues. The cache stays (it removes a real scan) but was not the cause.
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
- Editor per-instance LOD (helper agent; formats in docs/archive/build/DCE_MAP_EDITOR.md): profile key `lod` ("high" / "low"), cinematics.bin op 21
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

### PoA lightmap split back (user ruling 4, 2026-10-21, CE fidelity plan Phase E)

- The "no split" part of the 2026-10-18 ruling is reversed. a10_space is split at depth 2 at every tier, after the halo-64 collapse
  (split first was undone by the collapse). The result is 10395 triangles, 20745 strip vertices and 279 chunks (was 7394 / 15464 / 200).
- Fidelity / Xtreme add a per-pixel lightmap pass over the hull, up to 18,000 TR vertices a frame and 167 KB VRAM in that BSP only.
- Details: [docs/archive/graphics/SPACE_RENDERING.md](archive/graphics/SPACE_RENDERING.md) "Autumn hull lighting". Boot: FRAME, BSP ms and VTX in the x10 space shots at
  Balanced against Fidelity.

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
Doors do not hide (not in the ray), so this stays conservative.
- **Scenery hides too (b13, her c10 jackal, 2026-11-10):** the rays also test placed scenery with a collision model (`objcoll_trace`:
  trees, rocks), the same world as the AI's own sight test (OpenCE ai/ai.c:2286 `ai_test_line_of_sight`: structure + objects). A jackal
  wholly behind a trunk was drawn (near mesh, 1,997 v). Same rays, stagger, hold and exemptions; render only, 0 RAM. Test:
  tests/test_char_occlusion.py.

## Far scenery (user ruling 2026-10-19)

"Rocks/trees need their low LODs drawn much, much farther out ... impossible to drive the Warthog without hitting things ... make them
apply to the draw distance filter." level.c `far_scenery`: gameplay .pl scenery (kind 0, no .pl draw distance of its own) now reaches the
far clip (`far_gameplay` = map far x VIDEO draw distance) instead of MODEL_FAR (15 wu x draw distance), drawn in its far version past
MODEL_FAR. The object vertex budget still applies nearest first (the farthest are the first dropped when it runs out), and a resident card
is still used where the card rules pick it. Lower draw distance = shorter reach, as asked.
- **Never live (corrected 2026-10-20):** the 24 / 40 / 55 wu table and the card stand-in below were dead code from commit 57cdeca on (`far_scenery` is never a card, `placement_may_card` is 0 for it); the reach actually shipped was the far clip, then half of it. Replaced by OBJECT DISTANCE (last entry of this file).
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

### Confirmed OpenCE behaviour followed (source `<OpenCE checkout>/source`)

| Change | OpenCE | What it establishes |
|---|---|---|
| every actor, every tick | `ai/actors.c:4200-4243` `actor_update`, `:4245-4263` `actors_update` | each actor runs `actor_move_update` and `actor_unit_control` every 30 Hz tick; only path replanning is timesliced (`actor_get_timeslice`, :1381-1419) |
| walk clip from the throttle | `units/bipeds.c:3597-3624` | `state_desired = move_front..` from `unit.throttle`, never from a combat state |
| `control.moving` per tick | `ai/actor_combat.c:1952`, `ai/action_fight.c:176` and 13 more readers | a bool set the tick the throttle is non zero (the port's `a->moving`) |
| turn rate | `units/bipeds.c:3417-3450` | a moving biped turns `moving_turning_speed / TICKS_PER_SECOND` per tick toward the desired facing |
| facing gate | `ai/actor_moving.c:2404` (`minimum_facing_dot = 0.8660254`), `:2482` (`begin_movement_angle` cosine beyond 0.8 wu), `:2613-2636` (0.95 when a wall lies 0.4 wu ahead), `:2682` (`facing_allows_movement`, throttle only then) | the throttle opens only when the body is within ~30 degrees of the movement |
| waypoint reach 0.15 | `ai/actor_moving.c:2150` `step_reached` | a path step is passed within 0.15 wu (was 0.35) |
| movement thwarted | `ai/actor_moving.c:2157` | a blocked unit passes a step it cannot reach |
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

- Begin-movement angle 30 degrees: OpenCE's fallback at `actor_moving.c:2404`. The actr tag's `begin_movement_angle` (`actor_definitions.h:117`) becomes `runtime_begin_movement_angle_cosine`
  (`:118`, used at `actor_moving.c:2470` beyond 0.8 wu) in a tag postprocess that is NOT in the OpenCE source, so the a10 effective value (the earlier investigation said cosine 0.0, i.e.
  a 90 degree gate; cos(0) would be 1.0) is unverified: HYPOTHESIS, left at 30 degrees (WP7b item 5: not implemented for that reason). The wall test of the gate is the previous tick's
  thwarted move, not OpenCE's 0.4 wu line test (a world trace per moving unit per tick).
- Turn speed: since WP7b per kind (see "WP7b" below); jackal and hunter keep 300 deg/s (not read).
- (Closed by WP7b) A moving unit faced its movement, not its target, and had only move front. It now keeps OpenCE's candidate facing and plays move back / left / right.
- No pathfinding surface (`ai/path.c`, up to 131072 surfaces): inside a cluster a unit walks straight. The stuck detour is a Dreamcast substitute for OpenCE's avoidance rays
  (`actor_moving.c:1368-1458`) and path surface, not a port of them (HYPOTHESIS that it behaves similarly on open ground).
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

### OpenCE trace (source `<OpenCE checkout>/source`, lines re-read for this change)

| Source | What it establishes (CONFIRMED) |
|---|---|
| `ai/action_fight.c:100-122` `action_fight_control` | `look.primary_priority = 5`, `primary_direction.type = 2` (target); 7 once `combat_status >= 5`. Priority 5 is `_primary_priority_aiming` (`ai/actors.h:63-71`), above `_primary_priority_facing` (3) |
| `ai/actor_looking.c:1961-1988` `actor_look_affect_movement` | priority >= facing and a non-movement direction => `control.moving_forced_by_aiming = TRUE`, `moving_forced_aim_direction` = the decoded target direction |
| `ai/actor_moving.c:3338-3349` | cleared only when `movement_type != combat` or the actr flag `standing_must_move_forward` (crouching: `crouching_must_move_forward`, chosen by `crouch`; `action_fight.c:104` sets `moving_crouch = FALSE` so a fighting unit reads the standing bit) |
| `ai/actor_moving.c:2517-2526`, `:2854-2929` `actor_move_calculate_controlled_by_aiming` | four candidate facings of the movement vector m: `[0]` m, `[1]` -m, `[2]` (-m.j, m.i), `[3]` (m.j, -m.i) (`:2872-2882`, enum `_actor_facing_*` `:248-254`); picked by best aim dot with hysteresis on the current facing: `aim_dot > best ? (face_dot > best_face \|\| best_face < 0.5) : (face_dot > best_face && aim_dot > 0.5)` (`:2913-2916`) |
| `ai/actor_moving.c:2668-2687` | body-frame throttle by candidate: front i=1, back i=-1, `[2]` ("left") j=-1, `[3]` ("right") j=+1 |
| `units/bipeds.c:3597-3625` | clip from the throttle: `\|i\| >= \|j\|`: move_front (i >= 0) or +1 back; else j >= 0 => +2 left, j < 0 => +3 right. So candidate `[2]` plays move-RIGHT (the unit moves to its right while its body faces m rotated +90 degrees), candidate `[3]` move-LEFT. Halo's local j axis points left |
| `units/bipeds.c:3417-3450` | a moving biped turns `moving_turning_speed / TICKS_PER_SECOND` per tick toward the desired facing |
| `ai/actor_moving.c:2399-2404`, `:2682` | the throttle opens only when the facing is within the begin-movement angle of the desired facing (the gate is measured against the DESIRED facing, i.e. the candidate) |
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
   `actor_unit_state` returns the matching `ANIM_UNIT_MOVE_*` (the fire overlay loops only in move_front, `units.c:7992`, as OpenCE).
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

### OpenCE traces (re-verified in `<OpenCE checkout>/source` before coding)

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
- **7 squad wake**: the plan's "any member fighting wakes the squad (encounters.c:4079-4089 scope)": that block is the encounterless-actor branch, and nothing in OpenCE wakes a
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
- `docs/archive/campaign/CAMPAIGN_RUNTIME.md`: the AI paragraph.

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

Boot checklist (numbered image `out/halo-dce-v<M.m.p>-b<N>.cdi`):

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

- **OpenCE** (re-read in `<OpenCE checkout>/source`): `models/models.c:1059-1063` picks the geometry detail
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

Boot checklist (after the next game build, numbered image `out/halo-dce-v<M.m.p>-b<N>.cdi`): pin a prop or door to Always low in the editor, Save, Build game:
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

- OpenCE: `models/models.c:1059-1064 render_model` picks the highest geometry whose `detail_cutoff_pixels` the object reaches, no triangle budget;
  `render/render_objects.c:456 object_get_level_of_detail_pixels` gives a cinematic movie star `REAL_MAX` (super high); `interface/first_person_weapons.c:601-614`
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

## Chief = Halo's own LODs (user ruling 2026-10-21), dev image, boot pending

User (after a Blender side-by-side of every Halo CE cyborg geometry against the port's): "Use all of Halo CE's LODs. Set Medium to Balanced, High
to Fidelity, Super High to Xtreme, low to Performance and Super Low for Far when the model is beyond whatever wu that OpenCE like do." and "get
rid of our nightmare-fuel machine-decimated trash". The decimated far Chief (153 triangles from super low) had lost his shins and floated his arms;
the decimated 1270 / 1643 near versions cost more than Halo's hand-made medium / high and looked worse.

- OpenCE: `models/models.c:1059-1064 render_model` walks `detail_cutoff_pixels` down from super high; the cyborg tag's cutoffs are 5 / 50 / 120 /
  250 / 400 px (OpenCE index order; halotags names them reversed). `render/render_cameras.c:340-354 render_frustum_sphere_diameter_in_pixels` =
  `projection_world_to_screen.j / max(|view depth|, 0.1) * 2 * radius`, `j` = (viewport height / 2) / tan(vfov / 2) (:1166-1169, :1416); the
  radius is the object's bounding sphere (cyborg bipd 0.45). `render/render_objects.c:456-471`: a movie star (`object_beautify`) in a cinematic
  gets `REAL_MAX` pixels.
- Converter (`convert_models.py HALO_LODS`): the Chief is never decimated (no budget). lod0 = Halo low, lod1 = super low; tier table rows
  Balanced medium, Fidelity high, Xtreme super high (header @92 high bits 3, then far_pixels 50 and radius 0.45 for the far switch). Each near
  geometry keeps its own visor (OpenCE draws the parts of the chosen geometry) with its own 4x / 16x tessellations. The hands keep HERO_TIERS,
  byte-identical (115,236 B); Xtreme takes their Fidelity row.

  | OBJECT DETAIL | Halo slot | Chief near (tris / verts) | visor (tris, 4x, 16x) |
  |---|---|---|---|
  | Performance (lod0) | low | 653 / 636 | 8, 32, 128 |
  | Balanced | medium | 1134 / 940 | 32, 128, 512 |
  | Fidelity | high | 1605 / 1686 | 40, 160, 640 |
  | Xtreme | super high | 2023 / 2256 | 104, 416, 1664 |
  | far (lod1, every setting) | super low | 313 / 507 | none |

  Triangles include the weakly wound ones `orient()` doubles (644 -> 653 etc.). Before: Performance 1270 / 1677, Balanced 1643 / 1977, Fidelity
  2023 / 2256, far 153.
- Runtime (`src/model_tier.h model_tier_far`, `level.c draw_models`): the Chief's near / far choice is OpenCE's switch alone: far when
  `focal * 2 * 0.45 * scale < 50 * |view depth|`, about 8.2 wu at the default 70 degree FOV, farther when zoomed; never for a cinematic movie star;
  the list-full rule still wins. The old Dreamcast departure (Performance cutscene Chief far past 12 wu, `performance_chief_far`) is removed:
  the Performance near is now 636 vertices instead of 1677, cheaper than that departure protected. Remaining departure: OBJECT DETAIL fixes the
  near slot instead of OpenCE's pixel walk over all five (SH4 vertex cost; Xtreme = OpenCE's cinematic movie star).
- OBJECT DETAIL gains XTREME (index 3; impostor rules = Fidelity's); the Xtreme preset sets it. Settings v15: an older Xtreme save (it stored
  FIDELITY) loads as XTREME; a hand-picked FIDELITY stays.
- Cost: Chief blob 216,900 -> 254,350 B per map (+37 KB RAM, every map). Player body (player_body.py) mesh + graph + rows stays under the 1 MiB
  limit (see test_chief_body). Per frame: Performance and Balanced Chief draw fewer vertices than before (636 / 940 vs 1677 / 1977); Fidelity
  1686 (was 2256); Xtreme 2256 as the old Fidelity.
- Boot: a10 cryo cutscene and bridge at each OBJECT DETAIL; the a30 Warthog seated Chief; walk away from a third-person Chief (vehicle camera)
  past ~8 wu: super low, no torn limbs. Result: pending.

## Vehicles = Halo's own LODs (user ruling 2026-10-21), dev image, boot pending

User: "replace all vehicle decimation LODs with Halo CE's LOD versions. The worst offender is probably the Warthog and Covenant Dropship".
Blender compare (scratchpad lods.py dumps every slot and the DC blob): the a30 dropship (decimated 2956 -> 655, seams free) had holes through
the hull; the b40 far Warthog (382 from super high) turned its wheels into flat shards; the a30 Warthog (558 / 508) was close to Halo's low (588).

- Converter: `convert_models.py halo_lods_of` gives every `vehicles\` model the Chief's HALO_LODS slots: lod0 low, lod1 super low, tiers
  medium / high / super high; no budget, no decimation, on every map (the --vehicle-lod maps and the generic budget maps alike).
  `vehicle_report` adds `halo_lods`, `budget` None; `vehicle_census`'s 900 triangle gate and the seam-unlock retry skip such models.
  `--only-model` takes a comma list (one map load for all its vehicles).
- Runtime: a gameplay vehicle keeps `vehicle.c vehicle_lod` (already OpenCE's slot-1 cutoff, occupied / pressure departures); a cutscene or
  scripted vehicle placement gets `model_tier_far` with the tag's cutoff of the low slot and the vehi bounding radius. OBJECT DETAIL picks the
  near geometry as for the Chief.
- Halo slot tables (as drawn, first non-blur permutation per region; tris / verts):

  | model | super high | high | medium | low = near | super low = far | cutoffs (OpenCE 0..4, px) |
  |---|---|---|---|---|---|---|
  | warthog | 2798 / 3690 | 1769 / 2584 | 924 / 1507 | 588 / 949 | = low | 0 50 80 120 250 |
  | scorpion | 1626 / 2151 | 1296 / 1815 | 575 / 1023 | 575 / 1023 | = low | 0 20 50 100 200 |
  | banshee | 1326 / 1049 | 598 / 552 | 352 / 414 | 173 / 265 | = low | 0 20 50 100 200 |
  | ghost | 1034 / 1219 | 730 / 817 | 466 / 601 | 236 / 334 | = low | 0 20 50 100 200 |
  | pelican | 4469 / 5668 | 1983 / 2695 | 972 / 1409 | 972 / 1409 | = low | 0 0 0 175 300 |
  | lifepod_entry | 2690 / 3389 | 1483 / 2086 | = high | = high | = high | 0 0 0 0 45 |
  | c_dropship | 2956 / 3056 in every slot | | | | | all 0 |
  | cd_gun 280 / 260, c gun turret 924 / 1208, wraith 1086 / 1200, fighterbomber 2514 / 4217 | one geometry | | | | | all 0 |

- Dreamcast exception: `vehicles\lifepod\lifepod` (HALO_LODS_EXCLUDED) has one 7486 triangle / 10613 vertex geometry (~30 ms of SH4
  vertex work at 2.4-3.2 us each); it keeps FAR_ONLY (4378 decimated). Nothing in a30 places it.
- Cost (per frame, Performance near): the a30 dropship 655 -> 2956 triangles (3056 vertices, roughly +6 ms per dropship on screen); the
  a30 Pelican 708 -> 972; the Warthog 558 -> 588, its far 508 -> 588; the Banshee 181 = 181. RAM: see the build's models.pak sizes and the
  campaign floor (test_anims_alpha_maps tripwire). Tests: GATE_PARKED_TRIANGLES 1600 -> 1800 (588 x 3), test_models A30 now asserts Halo LODs.
- Boot: a30 dropship flyby and Pelican, a30/b30 Warthog near and far, b30 Banshee / Ghost, a50 dropships + turret: frame time (VERBOSE FP_MODELS),
  holes gone. Result: pending.

## Video preset revision and Performance cutscene Chief (2026-10-20), dev image pending

- OpenCE trace: `models/models.c render_model` (:991, :1046-1051) selects model geometry from projected pixels and its
  `detail_cutoff_pixels`; `interface/first_person_weapons.c:601-614` submits the hands at 0 pixels. OpenCE supplies no Dreamcast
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
("off" default, "the Xbox drew without any"; fxaa / smaa / ssaa2x / msaa2x-8x), applied to the 3D view at `source/render/render.c:419-421`.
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
[docs/archive/graphics/DETAIL_MAPS.md](archive/graphics/DETAIL_MAPS.md#native-pvr-bump-lighting-2026-10-20).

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

Changes (docs/archive/feature/HUD.md adaptations 8 and 13, "VRAM"):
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

## Far clip fog + long-cell chunk split (2026-10-20), dev image, boot pending

Ask: outdoor maps spend vertices on far BSP. Option #1 of three (far LOD mesh and per-vertex distance cull deferred).

Audit: the BSP already stops at `far_gameplay` = map.bin far clip (sky outdoor fog opaque distance, 90..400) x VIDEO draw distance
(a30 160, b30 90, b40 200 wu at 100%). `chunk_in_view` drops a chunk only when its whole box is past it; outdoor cells (OpenCE
subclusters) run 100+ wu (a30_a: 56% of verts in chunks over 30 wu), so a chunk crossing the clip sent every vertex. OpenCE fog
tops out at 0.5 density on a30 / b30 outdoors, so 60% / 80% showed the cut as a hard edge.

Changes:
- `atmofog_table_clipped` (Dreamcast departure, src/atmofog.h): under 100% a second layer of the same fog colour ramps 0 -> 1 over
  the last 25% of the far clip; f + (1 - f) x ramp. 100% and cutscenes keep OpenCE's table exactly (host test pins it).
  Follow-up 2026-10-29: the ramp is now on at 100% too (DYNAMIC reaches 100%, the cut showed there), except where OpenCE's own fog is
  already solid inside the far clip (`level.c update_fog own_solid`: OpenCE's table exactly); cutscenes still keep it exactly. A cluster with no
  OpenCE fog takes the ramp alone only when its fog colour is not black (`fog_tinted`: a10 sky 0 / 1, c20 sky 0, d40 sky 4 are (0,0,0), no fog
  there as before). Planar fog inputs stay on `fog_atmo` (OpenCE's fog only). Tests: atmofog_test.c, test_depth_cues.py.
- `convert_bsp.split_large_cells`: cells longer than 32 wu cut at the median centroid until they fit (or < 96 tris). Imported
  (import/3d) chunks now get the cell split and the facing split too (they stayed one chunk per cluster x material before, which
  also cost the decimated metal its back-face cone culling).

| BSP | chunks before -> after | verts before -> after |
|---|---|---|
| a30_a / a30_b | 577 / 521 -> 947 / 847 | 43159 / 40216 -> 46401 / 44149 |
| b30a / b30b | 503 / 385 -> 956 / 810 | 47008 / 39313 -> 51710 / 42373 |
| b40 (13 BSPs) | 3303 -> 6744 | 344648 -> 379307 |
| a10 interiors, a50 | unchanged (+9 a10_space, +31 x10hangar, +12 a50) | ~unchanged |

Vertex totals rise 6-14% (vertices duplicated on new chunk borders): a frame that sees all of a BSP costs that much more; any view
that culls a piece (far clip, frustum sides, portal rects, back-face cones) saves the piece. Boot decides.

Boot checklist (dev image): a30 / b30 / b40 outdoors at 60%, 80%, 100%: far edge fades into fog (no hard line) at 60/80, 100%
looks as before; fog colour vs sky at the horizon (solid fog silhouettes against a different sky colour?); VERBOSE overlay
DRAW chunks / tris / CPU at the same spots vs the previous dev image; no holes or cracks on chunk borders; a10 unchanged.
Undo: revert convert_bsp split (CELL_MAX_EXTENT = 1e9) and rebuild bsp; fog: `clip = 0` in update_fog.

## 2026-10-20 Slice G1 (A + B.1 + B.4 + C.1), dev image NOT built yet, boot pending

Plan: the quiche plan (kept outside the repo). All pixel-identical [N]. No OpenCE behaviour touched; OpenCE draws
objects with Xbox vertex shaders, the PVR has none, so these are SH4 arithmetic skips only.

- A.1 VERBOSE text rebuilt every 15 frames (`vb_row` cache, `draw_verbose` wrapper). Did not switch to integer tenths: the cache already cuts the
  ~3.9 ms of newlib `%f` by 15x.
- A.2 `sys_usage` (mallinfo + `pvr_mem_available` bin walk) cached for 500 ms; the BSP-load sample (`sample_resource_peaks`) still forces a fresh one.
- A.3 `texture_for_scope`: free VRAM read through `vram_free_now()`, a per-frame copy (reset in `render` and after a failed upload) instead of two
  `pvr_mem_available()` per failed lookup. A free mid-frame delays a retry by one frame.
- B.1 Flashlight reach gating. `flashlight_term` is exactly 0 past 6 wu and `flashlight_sample` counts only within 3 wu (flashlight.h), so BSP
  chunks use `chunk_order[k].d` (+ camera-shake eye offset, `shake_eye`) to drop the beam term / sample call (`xform_chunk` `sample` arg), and
  models use `draw_ctx.flash_near` (distance to the placement origin vs 6 + 2 x radius + shake + 0.5; the bind-pose radius can understate an
  animated pose) to pick PV_SHADE/PV_LIT over PV_FLASH/PV_LIT_FLASH. Adding f = 0 changes no bit.
- B.4 Shadow quads use `ta_vertex` instead of `pvr_prim`.
- C.1 First-person gun and arms skins posed once per frame (`fp_skin_ready`, cleared in `render_world`), shared by the opaque and translucent lists.

Not done in G1 (deferred, reasons): B.2 (4 flag tests per vertex, tiny), B.3 `back_facing` (SH4ZAM's SH4 triple has the opposite sign, fold into Phase G
with an explicit sign), B.5 `clip_emit` memcpy (6-71 clips a frame), C.2 TR-pass skin arena (largest and riskiest; wants its own slice with the
refuter conditions from the plan).

Host: related suites green (pods, flashlight, depth_cues, cinematic_residency, pause_residency, env_reflect). Other full-suite failures are in the
parallel session's mapeditor / cutscene-profile / cinematic work, not touched here.

Boot G1 checklist: hangar 3 actors, corridor door ahead, dark pillar, firefight, VERBOSE then SIMPLE. FRAME, BSP, models, DRAW transformed/submitted
identical to Boot F; flashlight on in a dark room (beam, auto switch and HUD meter identical); gun/arms right in both lists; VERBOSE rows update twice a second.

## 2026-10-20 Slice G2a (VRAM + detail transform reuse), dev image built 2026-10-20, boot pending

Trigger: G1 boot screenshots. a10 bridge 78 ms (BSP 27, models 25, detail 15, 145 detail chunks); VRAM 96-100%, UPFAIL 2 -> 28 over a session;
the Chief's arms did not draw once = their textures failed to upload (VRAM full). The HUD bucket reads 4.6 ms even in a cutscene with no HUD: that is
the VERBOSE text itself, so SIMPLE shows the true cost.

- `load_cards`: far scenery (`far_card`, never drawn as a card, `placement_may_card` is 0 for it) parses its impostors.pak header only. `m->card` keeps
  `cutoff0` for the pixel cull, `card_mem` stays NULL, no `pvr_mem_malloc`, `card_only` not set. Condition: not `model_card_requested`, not a held weapon.
  Frees up to CARD_VRAM_MAX (2 MiB) and stops far cards pushing requested cards out.
- `env_resident_level`: FULL sphere maps only for `vehicle_refl >= MEDIUM`. At BASIC the ridden vehicle takes the sheen (RAM probe) and no vehicle
  gets a pass (`draw_env_on`); armour OFF with vehicles BASIC/OFF preloads none. Custom mixes still upload lazily (`texture_for`).
- Detail pass (PERF_PLAN style [N]): the base pass keeps view-space x y z and the outcode of every kind-0 chunk that has a detail/bump layer and lies
  within the detail reach (`detail_store`, pool 8192 vertices x 16 B = 128 KB, stamped with `light_frame`); layer 0 of `draw_detail` reads them back
  instead of repeating the ftrv and outcode. Same inputs (view_mat, near, far) so the same values; pool full = the old recompute. UV and fade colour are
  still per layer. Honest size: this skips the transform only. If `detail` stays near 15 ms on the bridge the cost is the fade (fsqrt per vertex), the
  bump setup (atan2 per chunk) and the second submission of ~145 chunks; next lever is the VERBOSE `detail` row split.

Not touched: bump 6 wu on Balanced (user), 2X AA, lighting.

Boot G2a: bridge (the bad angle) with VERBOSE: `detail` ms, FRAME ms, UPFAIL (should stay near 0), VRAM % lower than 96-99%. Arms and gun draw after a
long session. Trees/rocks unchanged (they were never cards). Chief visor/armour reflection and a Warthog reflection still right on Balanced.
Also in this image from the parallel session (dc-halo-62): far-clip fog fade below 100% draw distance, and the 32 wu BSP chunk split.

## 2026-10-20 VRAM: 634 KB of menu bitmaps were uploaded as "HUD" (found by the VERBOSE TEX rows), dev image 21:54, boot pending

Boot (Performance, a10 bridge hall, UPFAIL 6, VRAM 100%): `TEX 144 resident 1683 KB: HUD 992 bump 0 other 690 ... free 1 KB`, the three largest
residents `ui\shell\bitmaps\postgame_carnage_report`, `alert_bkd`, `xdemos_wait` (128 KB each), failed: effects\particles. Bump OFF only moved UPFAIL
22 -> 9; Performance (no bump, 128 px cap) still failed, so the pool was full of something else.

Cause: `tools/assets/export_hud_sprites.py wanted()` keeps every bitmap whose name starts with `ui\`, so hud_sprites.pak lists the whole `ui\shell\bitmaps`
set (loading, carnage report, alert, xdemos, menu_bkds, pause and help boxes: 634 KB on a10) as plain bitmap sequences, and `hud_keep_build` /
`hud_keep_upload` uploaded all of them before any world texture. No in-game HUD element draws them.

Fix: `hud_keep_mark` skips tags named `ui\shell\...`; a bitmap that did get drawn would still upload on first use (`texture_for`). The exporter's
`wanted()` is unchanged (the pak still lists them; regenerate only if the file size matters). Also new: VERBOSE rows `TEX n resident KB: HUD / bump /
other, cards, free`, the three largest residents and the last three failed uploads (`vram_rows`), plus the `VRAM report:` serial lines at the first
failure of a load.

Expected: HUD ~358 KB, ~630 KB more free at 640x480, UPFAIL near 0 on Performance and Balanced. Boot: same hall on Performance, then Balanced with bump 6 wu.

### Map audit of the HUD sprite list (all ten bitmaps.json, 2026-10-20)

`export_hud_sprites.py wanted()` (every `ui\` bitmap, `\hud`, "scope") lists, per map, in KB of the pak: shell 634 on **every** map (a10 a30 a50 b30 b40 c10 c20 c40 d20 d40);
`ui\hud` 894 on a10 b30 c10 c20 d40, 1272 on a30 a50 b40 c40 d20 (the sniper's `sniper_scope_mask2` 128, `sniper_scope_mask_sm` 128, `sniper_scope_crosshairs2` 70,
`caption` 32, `sniper_scope_crosshairs_sm` 20). Without the runtime skips every map uploaded the shell set; sniper maps 378 KB more.
Skips now in `hud_keep_mark`: `ui\shell\*` (634 KB, never drawn in game) and names with `scope_mask` or `sweeper` (not drawn: no scope effect, no sweep pass;
52 KB on a10, ~308 KB on sniper maps). Left alone, to decide with a trace of the HUD draw: `sniper_scope_crosshairs*` and `caption` (122 KB, sniper maps).
Whole HUD list is further cut at runtime by the flat-pip meters, the message icons and the traced crosshairs (already skipped).
Boot: TEX row HUD KB on a10 (expect ~300) and on a30 / b40 (expect about the same, not +378).

## 2026-10-20 Fit by shrinking + VIS/HOT rows, dev image 22:33, boot pending

Boot (a30 outdoors, sniper map): `TEX 182 resident 1683 KB: HUD 428 other 1254 free 0`, UPFAIL 11, failed `weapons\assault rifle\fp`. a30 wants ~4.3 MB of non-UI VQ
maps against ~1.4 MB free (pak audit, assets_build/a30/bitmaps.json: 128 px 2.6 MB, 256 px 2.1 MB, 512 px 0.34 MB in the pak; vehicles, weapons, scenery and
effects were never capped). User ruling: keep every asset (no dropping the sniper), reduce sizes to make them fit.

- `fit_shrink_one` / `fit_room` (level.c, before `texture_for_scope`): during a load, when an upload fails, the largest landscape or model base map
  (`gpu_texture.shrink_ok`: set for `material_texture` and model base textures only) is freed and uploaded one mip level smaller (texcap.h `texcap_drop`,
  same offset in the pak), repeated until the failed texture fits; a bump, HUD, sky, rectangle or unmipped map is never touched and nothing goes below 64 px.
  At the end of a gameplay load `fit_room(192 KB)` leaves slack for weapons picked up later (they upload lazily, and nothing may free VRAM mid-frame).
  Dreamcast resource adaptation (pool ~1.8 MB at 640x480), no OpenCE behaviour change; maps that already fit are untouched (shrunk 0).
- VERBOSE rows (gameplay): `TEX n resident KB ... free KB shrunk L lvl -S KB`, `failed:`, `VIS home cluster / PVS / after portals / chunks / portal walks`, and
  two `HOT` rows (costliest opaque placements: tris, distance, cluster, name) to see what is drawn behind a wall.

Boot: a30 / b40 outdoors on Balanced: `shrunk` > 0, UPFAIL 0, `free` near 192 KB, assault rifle textured, no visible blur on near props (the biggest maps
shrink first, 256 -> 128). a10 should show shrunk 0 or a few.

### No 512 px upload (user ruling 2026-10-20), dev image 22:37
`TEXCAP_MAX_SIDE 256` for every upload at every preset (`texcap_limit`, `texcap_prepare_limit`): 12 square 512 maps (10 maps audited) drop to 256, 87 KB -> ~22 KB each.
Exceptions (no mip chain, not square, cannot be halved by dropping the top mip): a10 panel strip 1024x128, a30 threshold dusk and horizon land 512x256, galaxy 512x128
(a10 d40), clouds dusk 512x64: 97 KB. `tests/texcap_test.c` extended. README preset table and docs/archive/reference/ASSETS.md updated.

## 2026-10-20 OBJECT DISTANCE slider and reach rules (user rulings 2026-10-20), dev image, boot pending

Dreamcast departure, stated for AGENTS.md. **OpenCE has no object draw distance**: `models/models.c:999` (`render_model`) culls a model only below
`detail_cutoff_pixels[0]` (usually 0); `structures/structure_visibility.c:725` `structure_visibility_find_objects` (called from `render/render_objects.c:425,432`)
keeps the objects of rendered clusters inside each cluster's portal frustum; nothing fades (the only fade in `render_objects.c` is the shadow's, :1139-1145).
Skinning and lighting are Xbox vertex-shader work (`rasterizer/xbox/rasterizer_xbox.c:1179` `rasterizer_set_model_lighting`, :1261 `rasterizer_set_model_skinning`).
**Platform constraint:** the PVR has no vertex shader, so every object vertex is SH4 work, about 2-3 us (Boot F), with no way to hand it to the GPU. The slider caps
that work for the object classes that are many and rarely matter; the cost lever is the only one that keeps Balanced's look (the user ruled out lowering BUMP / draw distance).
Smallest adaptation: a per-class distance, capped by the existing far clip, with an alpha fade so nothing pops. Remaining difference from OpenCE: props, vehicles and
allied / neutral bipeds beyond the chosen distance are not drawn although OpenCE draws them (Xtreme = FAR draws them to the far clip, as before).

- Table `video_object_distance[6] = {12, 16, 24, 36, 55, 0}` wu (0 = far clip, `< FAR >`). QUALITY: Performance 24, Balanced 36, Fidelity 55, Xtreme FAR.
  Reach = `object_reach()` = slider, capped by `far_gameplay`; fade = alpha over the last 15% (`reach_fade`, translucent list, `draw_fade`).
- `object_reach_rule` (level.c): vehicle (slider; exempt = far clip, no fade, when the player is aboard or the driver / gunner / any seated actor passes
  `actor_shooter`, so an attacking Banshee or Ghost is not culled); the seated Chief (far clip: he was wrongly "far scenery" with the fade and low LOD past 16 wu); AI riders
  (`actor_vehicle[]`, built in `vehicle_riders_frame` from the seats) follow their vehicle's reach and exemption; allies / neutral bipeds (not `faction_hostile_to_player`, not a
  shooter, no `.pl` cull, not a card placement); props (`far_scenery`, now also `!pl->seated`). Enemies keep MODEL_FAR; shooters and snipers stay exempt from every cull; bodies,
  `.pl` cull rows, `m->distant`, cutscenes unchanged. `placement_reach` order: rule, `.pl` cull, card / MODEL_FAR.
- Allies / riders inside their reach are posed at any distance (`draw_models` `posed`): MODEL_ANIM_FAR (22 wu) would otherwise leave a marine at 36 wu in the bind pose (a T-pose).
  Their LOD stays ACTOR_LOW_DISTANCE (12 wu) and `OBJECT_VERTEX_BUDGET` / `actor_tris_low` still cap the vertices. `beyond_mesh` is off for anything under a rule.
- Removed: dead `scenery_far_by_option`, `SCENERY_REACH_SHARE` (0.5 x far clip; the slider replaces it: Balanced 36 wu equals it on a10), the unreachable card fade in `draw_cards`.
- Settings version 14, byte 318. A pre-14 save that was a preset takes that preset's distance; a hand-picked mix gets FAR (what it drew to before).
- Tests: `tests/test_object_distance.py` (reach rules compiled on the host), `settings_test.c`, `menu_test.c`, fixture updates in `test_scripted_impostors.py` / `test_vehicle_draw.py`.
- Not measured. Boot: VERBOSE tris and `HOT` rows on a10 Balanced (props / Warthog / marines at 36 wu), a30 driving a Warthog past trees, a marine crew in a Warthog at 20-36 wu.
  Open: whether allies at 36 wu (about 600 triangles each in the low version) cost more than they are worth on Balanced; `ACTOR_LOW_DISTANCE` is 12 wu.

## 2026-10-20 Collision: swept-box prefix descent (exact, no OpenCE behaviour change), dev image, boot pending

`src/collision.c` `trace_tree` ran 12 ring + 2 pole point traces per sphere (plus flank retries), each descending the solid hull from the root, and the first
levels of every one of those descents take the same branch. Now `trace_prefix` tests the sphere's sweep AABB (a to b, widened by the radius) against the node planes
once (centre distance +- the box's projected half extent, margin 0.001 wu plus 2e-6 x the largest coordinate for `dist()` rounding) and every point trace
starts at the first node whose plane splits the box (`point_trace_from`; the flank retry points lie inside the same box). Where the box clears a plane, `hull()` would
have taken the same child with the same `f1 f2 p1 p2`, so fraction, normal, material and push are bit-identical. A split at the root, a leaf or solid start
(`hull` handles NONE / LEAF on entry) start exactly where hull did. Radius <= 0 is treated as a point box. Swapped collision-model trees (`coll_model_trace`) use whatever
`nodes` / `planes` are current. `coll_trace_vision`, devices, objcoll and the sheet pass are untouched.

- Not an OpenCE behaviour: an internal speed-up, no departure to document (AGENTS.md OpenCE rule: results identical to the previous code, which stays the Dreamcast
  adaptation of `collision_test_vector` it was).
- Scope: step 1 of the proposal only (simple prefix). The grouped box descent (node ops -42% in the prototype instead of -31%) was not done: it needs a per-node point
  classification with a mask or a second recursion on the SH4 stack plus more I-cache, for a gain that only a boot can show. Take it only if FP_PHYSICS still shows hull
  dominating after this boot.
- No new counter: `coll_stats_t` is read and drawn in level.c (VERBOSE), which this change does not touch, so a hull-visit counter would not reach the screen.
  The host test counts visits through a `COLL_VISIT()` macro that compiles to nothing on the target.
- Test: `tests/collision_prefix_test.c` + `tests/test_collision_prefix.py` keep the old `trace_tree` as `ref_trace_tree` and compare it with the new one field by
  field (memcmp of fraction, normal, push, material; the struct's padding is not compared) on random sphere sweeps: radii 0 / 0.05 / 0.2 / 0.35 / 0.5 / 1 / 3 / -0.3,
  lengths 0 to 40 wu (zero length included), axis aligned and snapped to 1/16 wu, starts in solid, both directions, head spheres at 0.1 / 0.3 / 0.7, and 6 grazing
  variants (+-0.004 wu off the wall, tilted in or out) around every hit. Result, 0 mismatches in every set: a10a 263.6k compared (72k hits, 9.7k flank pushes),
  b30a 182.7k, a30_a 190.9k, the 25 doorcoll.pak parts swapped in 29.2k, the linear sheet scan (grid off) 34k more. A mutation (margin -0.05) gives mismatches at once.
  The margin itself is not exercised by this data (margin 0 also gives 0 mismatches): it is a safety for rounding, not a measured need.
- Measured node visits (host, counts `hull`, far-side walk, `point_solid` and the prefix walk itself, random traces, not AI traces): a10a -21.8%, b30a -63.5%,
  a30_a -56.6%, door models -21.0%. The AI-scenario prototype on a10a (26 actors, real firefight traces) measured -31% (29038 -> 19300 + 810 box tests per frame).
  Random traces in a10a's small box start in rooms that are cheap to prefix, hence the lower figure. Expected gain ESTIMATED, not measured on SH4: 2.5-3.5 ms of the
  11.8 ms physics bucket on a10a (hull recursion about 85% of it); more on the large maps.
- Boot: compare FP_PHYSICS on the same a10 firefight against the previous dev image; the point-trace count (`coll_stats.point_traces`) stays equal
  by construction, only the time per trace drops.

## 2026-10-20 Closed doors stop the portal flood (wall culling P1) + leak rule 2026-10-21, dev image, boot pending

Dreamcast departure, stated for AGENTS.md; full text in [docs/archive/graphics/CULLING.md](archive/graphics/CULLING.md) "Closed doors stop the portal flood". **OpenCE floods through closed doors**:
`structures/structure_visibility.c:1747-1822` `structure_visibility_traverse_cluster` (PVS gate :1774, `portal_hull_from_portal` :1777, z_far test :1790-1793, `clip_bounds`
union :771) has no door, machine or occluder input; a closed door is just an opaque object the depth buffer resolves. **Platform reason:** the SH4 transforms every BSP
vertex (no vertex shader), and the cryo bay start spends about half of its BSP vertices on the rooms behind four closed doors. **Smallest adaptation:** `portal_walk` skips a
portal while a covering opaque door machine is shut and was drawn whole last frame (`src/portal_door.h`, level.c `portal_doors_build` / `door_gates_portal`), and a leak rule keeps
what the camera sees directly next to the door (chunks and static objects that reach the camera's side of the portal's plane within 1 wu of it: the frame, the sill, the wall the doorway
is cut in, which belong to the rooms behind). **Remaining difference:** pixels the door's edge lets through (cover test: 99.5% of the doorway, 0.02 wu margin) and views the leak radius
does not reach; a door the object budget drops or that lacks a texture is not trusted from the next frame (that frame shows the sky colour in its opening); dynamic objects and
corpses behind it are not drawn / "seen" (OpenCE `object_visible_to_any_player` objects.c:1832 uses `players_get_combined_pvs` and an aim cone, :1730-1750, not the flood).

- **Review fix, 2026-10-21.** The first review ray traced the start view and found 4.8% of the pixels changing. Its tracer read the chunk index buffers as triangle lists; DCBS v4+
  chunks are strips (a length, then indices; `bsp_strips`), so it traced the wrong triangles. `tests/bsp_replay.py` now decodes them as `draw_chunk` does and ray traces the image (BSP
  triangles with back face culling, the doors' triangles at their placements). Result: the plain gate changes **0 pixels at the two start poses**, but 254 of 537 cameras near the a10a
  doors (up to 38% of the screen, 9-13% standing 1 wu from a door): the doorway's frame belongs to the rooms behind. The leak rule (portal_door.h `portal_door_leak_*`) fixes that.
- Measured (host replay + tracer, a10a, widescreen xsq 0.75; not a boot): start POS -55.43 0.80 0.62 yaw -0.25 pit 0.16, four cryo doors closed: 244 chunks / 15154 BSP vertices ->
  **165 / 10463 (-31%)** (plain gate 119 / 7573), **0 differing pixels** at 128x96 and 96x72, both door geometries; yaw -0.90 pit -0.03: 167 / 10826 -> 150 / 9994 (plain 122 / 8243), 0
  differing pixels. 124 bay cameras: -19.7%, 5 poses differ by at most 44 of 6912 pixels. 537 cameras 0.6-7 wu from the doors, all gated doors closed: -42.1%, 5 poses differ (a camera
  in cluster 9, the corridor beside door 18, looking along the wall at the bay: up to 38%; a radius of 8 wu does not cure it, 2 wu leaves -14% at the start view). No door closed: 244 /
  15154 (OpenCE's). **Not measured:** milliseconds (1.7 ms per 1000 vertices pro rata: about -8 ms at the start view, an estimate), the SH4 load cost of the leak tables (5.6k triangles
  per a10a load, 0.2 ms on the host, estimated 15-20 ms on the SH4), any boot.
- **Review fix 2, 2026-10-21 (the shipped gated set).** `sphere_meets_portal` (the object cluster reach test, also the reach guard of `portal_doors_build`) took the portal plane from the
  first three corners; where those are collinear (a10a portals 17 and 18; about a third of the 2532 portals of 41 converted maps) it answered "degenerate, no" for every sphere, so the
  engine gated 12 of 34 a10a portals (start pose 244 -> 152 chunks / 15154 -> 9513 vertices) while this section claimed 17 and 165 / 10463, and objects beside such portals never reached
  the next cluster (OpenCE `structures.c:344-436` reads the plane from the collision bsp, which the disc lacks). Now Newell's normal (`portal_door.h` `portal_sphere_meets`, shared and host
  tested): identical answers for well conditioned portals, the other 1610 fixed. The true gated set is the 17 of this section; `tests/test_portal_door.py` models the guard and pins it.
  Re-measured with the real functions: start 244 -> **165 / 10463** (0 differing pixels at 128x96 and 96x72, 1 at 256x192: a BSP crack at door 17), second pose 167 / 10826 -> 150 / 9994,
  1050 random cameras: 4 poses / 7 pixels differ. 17 and 18 stay gated (not gating them: start 152 / 9513 but 2.8% less saving over random cameras; their specks are 1 to 3 pixels, see
  docs/archive/graphics/CULLING.md). A camera nearer to a surface than 0.092 wu can differ; the Chief's eye cannot get nearer than 0.08 wu (two 0.2 wu spheres, `collision.h`), docs/archive/graphics/CULLING.md "Cameras closer than the
  near plane". The plane fix reaches every map: objects beside such a portal are now drawn from the cluster behind it, so a boot should show a few more objects drawn in next rooms and none lost.
- Other review fixes: `PORTAL_DOOR_PLANE` 0.5 -> 0.2 wu (a10 doors sit 0.05-0.15 off the plane); a door counts as drawn only when `draw_models` drew it whole last pass (`door_drawn`
  stamp; `draw_part_missing` when `draw_regions` skipped an untextured opaque part; list room); `door_gates_portal` uses `shz_vec3_magnitude_sqr`; VERBOSE labels.
- The first design tested the door's world box against the portal box (31 of 34 a10a portals). The mesh test replaced it because the box admitted `door blast closed` (low geometry
  covers 63% of its doorway), `door blast half` (gap under the gate) and the jeff tube doors (49%); on a10a-g the gated doors are only cryo chamber, small no glass and small burnt
  (17 of 34 portals on a10a, 17 of 37 a10b, 5 a10c, 6 a10d, 3 a10e, 10 a10f, 4 a10g, 0 x10hangar).
- Run time rule (all must hold, any doubt floods): door placement not hidden or absent, device valid and present, model posable, device not reversed, position 0 and velocity 0 and (with a
  power overlay) power 1 (= `!device_posed`), door origin within 0.9 of its draw reach, drawn whole by the previous opaque pass, eye farther than 0.5 wu from the portal box, not a cutscene.
- VERBOSE: `VIS home H  PVS p  clu a of b  chunks c  walks w  doors k of m  leak l` (clu = clusters left by the portal rectangles, formerly mislabelled "portals"; doors = portals skipped
  this frame by a shut door, m = portals of this BSP with a covering door; leak = chunks in the list only through the leak rule).
- Boot: a10a start (cryo bay): `doors 4 of m` (m up to 17: only machines the campaign table binds to a device count; the first frame after a load shows 0 until the doors have been drawn
  once) with `chunks` near 165 (not 244) and `leak` about 45; stand 1 wu in front of a cryo door and look along the wall (the door frame must not vanish); walk to a cryo exit and watch the room
  come in when the door starts to open; `a10b` and later: the blast doors keep flooding (k stays 0 at them).
- Tests: `tests/portal_door_test.c`, `tests/test_portal_door.py` (also the real a10 data and the pixel checks), `tests/test_level_regressions.py` (a gated portal in the real `portal_walk`). Fixture
  stubs for the new level.c symbols in `test_visibility.py`, `test_cinematic_residency.py`, `test_level_regressions.py`; `test_model_bounds.py` needle follows `draw_part_missing`.

## 2026-10-21 Posed node-sphere cull: off-screen cutscene crew no longer pay the vertex loop, dev image, boot pending

**OpenCE:** an object is culled by one sphere that follows the animated root: `objects/objects.c:3085-3086` (inside `object_compute_node_matrices`, which starts at 2457: bounding sphere centre = node 0's animated matrix applied to
`bounding_offset`, radius the tag's times the object scale), `objects.h:532` `object_get_render_bounding_sphere`, `structures/structure_visibility.c:725` `structure_visibility_find_objects` (per
rendered cluster). `render_model` (`models/models.c:965`) then draws every part of the chosen LOD and the Xbox GPU clips what is outside; there is no part or node test.
**Dreamcast reason:** the SH4 transforms every vertex (no vertex shader), and `draw_models` never frustum culled a cutscene clip actor (`!pl->cinema_anim &&` on the bind
pose sphere, which does not describe an animated root) while `cinema_mode` also skips the cluster, portal and wall culls, so each off-screen bridge crewman paid the whole
vertex loop (about 2.3 us a vertex, PERF_NOTES Boot C) and lost its triangles afterwards to the outcode test. **Adaptation:** this change is exact, not a departure from what
is drawn. Per node a model space sphere over the vertices the node moves (node 0 of a vertex, and node 1 of a vertex blended with weight < 0.999) is built at model load
(`src/model_bounds.h`, `load_model`); after the pose and `build_ctx`, `pose_cull_setup` carries each sphere to view space with this frame's node matrix (`draw_ctx.row`, which
folds view * place * skin; a rotation or a contraction, see Contraction below) and records the frustum planes it is wholly beyond. A part whose nodes
share such a plane has every vertex beyond it, so `draw_part`'s triangle loop (`xf_out[a] & xf_out[b] & xf_out[cc] & OUT_PLANES`) would have rejected every triangle:
`pose_part_culled` skips it before `sheen_part`, `prim_world` and `draw_part`. A placement whose nodes all share a plane skips only its env light / distance update (`pose_skip`);
`draw_regions` still runs and every part is then culled one by one (after its texture lookup), so "skipped whole" in the S counter means "every part would be culled", not that the draw call is
bypassed.
The planes mirror `part_vertices`: the same `frustum_x/y`, `near_z`, `frame_far_z`, and `keep_mask` (a `distant` model or a shooter, `draw_no_far`, has no far plane). Pose, `build_ctx`,
`capture_held`, shadow queue, corpse and hot-model bookkeeping all still run. **Remaining difference:** none in pixels. The texture lookup of a skipped part still happens (same
upload side effects). The old `cinema_anim` bind sphere exemption stays (the sphere test replaces nothing in the placement loop). It also applies to posed gameplay actors, vehicles
and doors (every `draw_ctx.skinned` placement), by the same exact test. Not done: the pose-free OpenCE-style early-out (pose + `build_ctx` of an off-screen actor, about 50-100 us,
is still paid; DCMD carries no `bounding_offset` / `render_bounding_radius`); PERF_PLAN Phase 9 item 4's approximate node 0 cull with a 2x margin is superseded by this exact one.

- Tightness (bind pose, the earlier analysis `noderad.py`): node radius median 0.08 wu, max 0.15 (crewman), 0.13 (marine), 0.18 (elite), 0.26 (grunt) against model radius 0.64-0.79,
  so the union test is far tighter than `m->radius`.
- Contraction, not rotation (review fix). `anim_mat_from` (`anim.c:224`) scales by `2/|q|` (`fsrra` of n2), not `2/|q|^2`, so from a quaternion that is not unit the matrix is `I + |q|(R - I)`,
  not a rotation, and `anim_orient_base` lerps quaternions without normalising (`anim.c:287`), so `|q| < 1` happens. For `|q| <= 1` the matrix is a contraction (every singular value <= 1): the
  image of a model space sphere is a smaller ellipsoid inside the view space ball (`node * c`, `|scale| * r`), so the ball over-covers and the cull stays safe. A path with `|q| > 1` would false
  cull; none exists today (`mouth_aperture` is clamped to 1, `cinematic.c:533`; the other overlays use scale 1.0). The property test covers contractions (each row scaled 0.7..1.0).
- Radius guard (review fixes). The view radius is `r * |scale| * 1.001 + eps`, `eps = 0.005 + 4e-6 * (|z| (1 + k) + |x| + |y|)` wu. `|scale|`: a negative placement scale (hs `object_set_scale` ->
  cinematic actor scale, unvalidated; no shipped value is negative) mirrors the model and used to give a negative radius and false culls (the test now has a negative scale mode and finds
  5087 violations with the old `scale`). The 0.1% relative term covers a view matrix that is not exactly orthonormal: `set_camera` builds the shake axes by first order rotation of fractions of a degree
  and renormalises, singular values off by about `yaw * pitch / 2` (under 1e-4 for fractions of a degree; 1e-3 is reached at about 2.6 degrees in both angles, beyond that a sliver of a few
  pixels at a screen edge could be lost). The magnitude term covers float rounding where the numbers are big: the cinematic far plane is 2048 (8192 in space exteriors), the side plane
  terms `k z` reach 16000 where one float ulp is 2e-3, and SH4 `fipr` / `xmtrx` rounding is not IEEE; 4e-6 of the magnitude is about 65 ulps. The host run never needed either term (0
  violations without them too; the extreme vertex has to be the sphere's own farthest point and the sphere just beyond the plane), so they are margins, not fixes for an observed miss.
- Measured (host, `tests/model_bounds_test.c`, real `outcode_k` copied out of level.c): 400 random models (1-24 nodes, 1-12 parts, out of range node indices, empty parts, 15.6k blended
  vertices, weights beside the 0.999 line) x 60 random poses in six modes (rigid scale 0.4..2.5, negative scale, contraction rows 0.7..1.0, scale 5..60 with positions to 6000 wu and far 8000-8200
  or 1000-4000, stretched view rows to x1.0008, scale 0.001..0.2) and random cameras = 3.6M vertex outcodes: 160,440 parts tested, 74,047 culled, 86,393 kept, 12,134 placements skipped whole,
  **0 false culls** in every mode (11k-13k culled parts each), 0 vertices with an outcode bit inside a sphere called wholly inside, 0 vertices outside their node sphere, `mb_set_out` equal to a plain
  loop over the set bits on 4000 random sets. All six planes exercised (20k/4.8k/27k/26k/31k/30k parts). Power check: radii x 0.95 give 2 false culls, x 0.8 give 70, x 0.5 give 789 (the test
  fails on a mutation at 0.5 and 0.8). Real data (`tests/model_bounds_pak_test.c` on all 10 `assets_build/*/models.pak`): 828 models, 11.9M vertex outcodes, 33,921 parts culled, 28,827 kept,
  0 false culls, 0 inside failures, every model bounded, node 0 < node count, weights <= 32767, part tables inside the vertex array, at most 64 nodes. **Not measured:** milliseconds on the SH4 (no boot).
  Estimate from the earlier formula (off-screen vertices x 2.3 us): bridge 0-25 ms depending on how many of the 24 crew are off screen (6-12 ms typical), hangar 0.5-2.5, corridor 0.3-1.5,
  firefight 1-3. The cost is one classify per posed placement and per pass (opaque and translucent each classify): an `sh-elf-gcc -O2 -m4-single-only -ffast-math` count by the reviewer is
  about 145 instructions a node (3 `fipr`, 6 + 6 compares) before this change, so roughly 3.5k instructions for a 25 node biped per pass, an estimate of 20-35 us a pass and 40-70 us an actor
  a frame (not measured, 1-2% of a visible actor's vertex work). Trimmed since: the `inside` verdict (about 20% of the loop) is computed only at `show_stats >= 2` (VERBOSE), and `mb_set_out`
  indexes the set bits with a de Bruijn table (`mb_ctz32`) instead of the libgcc `__ctzdi2` call per node. In gameplay a visible actor still pays the classify (the bind sphere test already drops
  off-screen ones); classifying only edge straddling actors is a possible follow-up, decide from a boot of FP_MODELS / FP_ANIMATION.
- Not implemented: the "fully inside" fast path (part_vertices without `outcode_k` and the guard test, an estimated 12-18% of the vertex loop for fully visible actors). It is bit identical
  (a sphere inside all six planes has outcode 0, guard band included; the test proves it) but needs a second compile time variant of `part_vertices` for each of the 10 (skinned, colour mode)
  loops, 20 big inlined loops against the SH4's 8 KB instruction cache, which I cannot judge without a boot. The counter `inside` says how often it would apply: decide from that.
- VERBOSE (the render before; cutscene row y+56, gameplay row y+140; the gameplay branch is now full: y reaches 464 and a row at 478 would be cut at 480, so the next counter needs a merged row or the
  cinema only branch): `POSE cull S/T  parts P verts V  inside I  cine C`. T = posed placements tested
  (both passes add), S = skipped whole, P parts and V vertices not transformed (they are missing from `DRAW transformed`, which is the proof), I = tested placements wholly inside the view (counted at VERBOSE only; 0 otherwise), C =
  cutscene clip placements that reached the draw. Reading: in a cutscene, S / C is the share of crew off screen; V / (V + `transformed`) the vertex saving.
- Boot: bridge fly-through (24 crew, camera pans): C about 20+, S rising when the camera looks away, `transformed` falling by V, the FRAME ms and MODSPLIT op ms falling with it; no limb or
  head popping at the screen edges (the failure mode of a false cull; the host test says none); hangar and a gameplay firefight: S small, `inside` large.
- Tests: `tests/model_bounds_test.c` + `tests/model_bounds_pak_test.c` + `tests/test_model_bounds.py` (property run plain and `-ffast-math`, mutation, real pak smoke test, header guards, level.c wiring: cull
  after the pose and before `capture_held`, `draw_part` untouched). The relative and magnitude guard terms have no mutation power on the host (see Radius guard). The existing harness tests (`test_scripted_impostors`, `test_vehicle_draw`, `test_cinematic_residency`, `test_pause_residency`, `test_env_reflect`, `test_pods`, ...) needed no new stubs.

## 2026-10-21 bipmove (stage 3): OpenCE's biped mover as portable C, host only, NO gameplay change, boot not applicable

Replacement for the port's body mover (`coll_slide_height` step-up redo, ring spheres, `coll_ground` snap; user ruling: invention). This stage writes the mover and proves it on the host; nothing calls it
(`level.c`, `collision.c`, `gameplay.c` untouched). `src/bipmove.c` + `src/bipmove.h` (the Makefile builds every `src/*.c`, so the next kos build compiles and links it, unreferenced; it allocates nothing until a BSP is
loaded into it), `tests/bipmove_test.c`, `tests/test_bipmove.py`, `tests/bipmove_fixtures.py`, `tests/bipmove_oracle.c/.h`, `tests/data/stepup_places_a10a.txt`, `tests/oracle/` (the golden generator).

**OpenCE trace (read again in the source, not taken from the prototype)** `units/bipeds.c`: `biped_update_moving` :3534 builds the physics and calls `biped_update_physics` :3998; there :2371, ground branch :2457
(move direction redirected along the stored ground plane :2490, uphill / downhill speed scale :2536, `velocity_change -= ground_normal / 128` :2583), airborne :2432 (`velocity.k -= global_gravity`), absolute :2422, flying :2390;
`collision_move_pill(.., 16, ..)` :2633; stick to a climbable neighbour when no collision :2659-2827; the support rule :2841-2962 (walkable = climbable flag, else highest `normal.k`, supported iff `>= minimum_normal_k`,
else `ground_plane = depths_of_hell` physics.c:291); cannot-stand test :3044; `new_position.z -= width` :4029. `physics/collisions.c`: `collision_get_features_in_sphere` :875 (`radius += 0.0625` :903), `collision_fix_pill` :986,
`collision_move_point` :1273 (clip plane / crease line / corner point, the extra plane after 2-3 clips :1458), `collision_move_pill` :1553. `physics/collision_features.c`: `from_point` :33, `from_line` :88, `from_polygon` :196,
`from_vertex` :263, `from_edge` :321, `from_surface` :426, `test_point` :513, `test_vector` :596. `physics/collision_bsp.c`: `collision_bsp_test_sphere` :1184 / `bsp3d_test_sphere_recursive` :1990 /
`collision_surface_test_sphere` :1378 / `add_feature` :1356. `math/real_math.h:1325` `normalize3d`. Findings that CORRECT the stage 0 prototype / plan: (1) `normalize3d` returns 0 and leaves the vector UNCHANGED below `_real_epsilon`
(the prototype zeroed it; this decides whether the extra plane after a crease exists); (2) `biped_find_nearby_support_surface` :2307 is called only from `biped_new` :4183 for `climbs_anything` bipeds: a normal biped starts with
`ground_plane = depths_of_hell`, not airborne, and finds its floor on its first tick, so the "spawn settle" of a walker is `bipmove_actor_init` + the first tick (the function itself is ported for climbers, plus `collision_fix_pill`
as `bipmove_fix_pill` for spawn repair); (3) the 256 entry edge array of `add_feature` counts every ring edge a sphere touches, not only feature edges (now reproduced, see below); (4) for animation driven AI the write
`translational_velocity = movement_desired` (:3768) is dead: `physics.velocity` was copied before it (:3562) and `acceleration_maximum = REAL_MAX` makes the new velocity `desired - n/128`.

**What it is** `bipmove_move_pill` (stateless probe: `collision_move_pill`), `bipmove_update_physics` (`biped_update_physics`, all branches incl. flying, stick surface, support rule, cannot-stand), per actor state
`bipmove_actor_t` {velocity (vertical speed = velocity[2]), ground plane, support surface, airborne, slipping} with `bipmove_actor_step` (mutates) and `bipmove_actor_probe` (copies, never mutates: for AI steering probes),
`bipmove_actor_find_support`, `bipmove_fix_pill`, `bipmove_test_point` (`collision_features_test_point`), the `.dcm` loader (`bipmove_init` over the `.dcc` blob collision.c loads, or `bipmove_init_tables` over pointers, `bipmove_free`).
Surface ids returned are `.dcm` ids (-1 none).

**Dreamcast departures (each also in the file comments)** (a) memory: the raw sbsp tables (2-4 MB) are replaced by the `.dcm` read in place and decoded in 8 entry blocks into direct mapped caches (64 surface blocks 324 B, 32 leaf blocks
472 B, 36,096 B in `bipmove_bsp_t`); the sets a query returns are the raw walk's (only the discovery order of a surface in several bsp2d cells can differ, ties of one plane); (b) float: SH4ZAM `shz_sqrtf` / `shz_invf` / `shz_divf` are
FSRRA based (~2^-21), FIPR sums in another order than OpenCE's x87 code, 32 bit floats instead of 80 bit intermediates: results agree to ~1e-6, but grazing contacts (a slide past the cylinder of a nearly coplanar edge, t = 0
ties when a start is inside a feature, a `-1e-9` that decides whether a clip plane is "steepest") are decided by noise; (c) the feature lists / last query are one 76,820 B scratch block on the heap shared by all loaded BSPs (OpenCE: 43 KB
on the stack per call; a second 24.6 KB prism array only serves pills); (d) `climbs_anything` bipeds: no departure any more, see "bipmove S3 review fixes" below (the `.dcm` v2 `neigh` table + a run time neighbour rule reproduce bipeds.c:2709); (e) not modelled: other bipeds, scenery, machines,
vehicles (the object pass of `collision_get_features_in_sphere`), elevator / bumped-object bookkeeping, the volatile-collision flag for objects, `pass_through_players`. Math: SH4ZAM everywhere it has the function (`shz_vec3_dot` /
`cross` / `magnitude_sqr`, `shz_vec2_cross`, `shz_vec4_dot` for plane distance, `shz_sqrtf`, `shz_invf`, `shz_divf`); hand written because SH4ZAM has no equivalent: `line_from_planes3d` / `point_from_planes3d` (crosses and scalings
of `collision_move_point`), the axis projection tables (index shuffles), the bit stream reader, `fast_vector_intersects_sphere` (a quadratic with early outs, written with shz dots), the Exp-Golomb block decoders.

**Memory per loaded BSP (MEASURED, 68 BSPs, `tests/test_bipmove.py MemoryTests`)** = `.dcm` + 36,096 B caches (the `.dcc` nodes and planes are collision.c's, passed by pointer): mean 296.2 KB, median 304.2 KB, largest c20_3 513.3 KB;
per map largest a10 457 / a30 482 / a50 398 / b30 440 / b40 381 / c10 364 / c20 513 / c40 405 / d20 474 / d40 453 KB. 17 of 68 are over the 400 KB target (c20_3 513, c20_2 493, a30_b 482, d20_hangar 474, d20_muster 463,
a10g/a10f 457, a10b 456, d40b 453, b30a 440, d40h 431, a10e 427, d40c 425, c20_1 411, c40_b 405, c20_4 402, d40e 401), none over the 600 KB hard limit; the caches are the knob (`BIPMOVE_SURF_SLOTS` / `BIPMOVE_LEAF_SLOTS`; half of them
= -18 KB, speed effect not measured). Largest leaf list 155 surfaces, largest block of 8 leaves 204 items (`BIPMOVE_LEAF_ITEMS` 224). The stage 0 estimate of 1.4-1.9 MB is replaced by these numbers. Code 39 KB x86-64 -O2 (SH4 not built).

**Tests (all MEASURED on this host, `python -m unittest tests.test_bipmove`: 16 tests, 33-39 s; `BIPMOVE_FULL=1` x10; `BIPMOVE_CFLAGS="-ffast-math -ffp-contract=fast -fno-math-errno"` builds them with the game's MATHFLAGS: also all pass (32 s)
with a few more float noise mismatches, 4 of 5,902 against the compiled OpenCE moves, 8 of 5,000 physics ticks, 0.13-0.17% in the hand port `diff`)**
- Query: 1,736 queries (a10a a30_b b30a c20_3 d40b a50_hangar) equal `collision_features.query_baked` field for field including discovery order (49 more have the 256 edge array full and keep a prefix of the reference, 64 with
  a full surface / vertex array skipped); 271 queries equal the raw bsp2d walk (`query_faithful`); every decoded surface and leaf of a10a (20,960 / 6,216) equals `collision_features.Dcm`.
- **Golden vectors from OpenCE's own compiled code (T2): a 64 bit MinGW-w64 gcc 16.2 is enough** (`long` stays 4 bytes there; no 32 bit toolchain is needed; WSL Debian has gcc 12 without multilib, not used). `tests/oracle/opence_oracle.py`
  builds, as one translation unit, `physics/collision_features.c` whole plus `collision_bsp_test_sphere` and its walk, `collision_move_point`, `collision_move_pill`, `collision_get_features_in_sphere`, `collision_fix_pill`,
  `biped_update_physics` and `real_math.c` helpers copied BY NAME with brace matching from the OpenCE tree (`OPENCE_SOURCE`), with the OpenCE headers as they are except one pointer size assert in a copy of `tag_groups.h`; the object pass, logging and
  asserts are stubbed (`opence_oracle_main.c`). Results: 9,000 moves on a10a / a30_a / b30a (sphere and pill, radius 0.2 / 0.18): 5,902 start free, of which 2 differ from bipmove (0.03%), worst 3.2e-3 wu; the other 3,098 start inside a feature
  (t = 0 ties decided by discovery order) and are not compared; hit surface ids equal in all but 1 hit; 549 queries (a10a, c20_3): 0 differing sets; 5,000 `biped_update_physics` ticks (ground, airborne, player pill with crouch / cannot-stand,
  climbers, 120 sticking to a climbable neighbour): 9 differ (0.18%, all float noise: out flags differ on 1, ties of nearly equal normals on 2); 3,000 `collision_fix_pill` bases (1,188 needed repair): 0 differences. Not tested on Linux; not a 32 bit build.
- Independent hand port (`tests/bipmove_oracle.c`, the stage 0 prototype with the normalize fix, raw tables): 12,000 moves per BSP, 0.01-0.04% clean mismatches (grazing contacts); feature depth equals the exact polygon distance (brute force over the raw surfaces)
  on 9,400 free space positions of a10a / a30_a / b30a: worst 1.8e-4, 0 over 2e-3 (the stage 0 claim holds); 40,000 random long moves on a10a: 34 use all 16 collisions, `OUT_SPLATTER` is raised, the independent port agrees on
  30 of 34 (chaos at the cap). ASAN + UBSAN (WSL Debian gcc 12, x86-64 Linux): clean on diff, depth, cap, walk, stepup, size, synth.
- Hand built worlds (`tests/bipmove_fixtures.py` makes closed polyhedra into raw sbsp tables and runs them through the real exporter): flat floor holds (90 ticks, drift < 1e-4), a fall from 0.8 wu lands on the 20th tick (free fall estimate 21.2) at 0.0756 wu/tick and rests exactly on the floor,
  wall slide, start inside the wall / floor clearance pushed out to the offset plane (moving away from it is free), corner, three planes, floor-wall crease, pill ceiling / floor, hit cap argument, `fix_pill`, probe leaves the actor alone,
  ramps against the slope limit (45 degrees k 0.7071: 30 and 44 hold with a creep of 0.017 / 0.043 wu in 120 ticks, 46 / 50 / 60 are unsupported and slide the whole 3 wu ramp to its foot; 50 and 60 degrees with k 0.5 hold), convex pillar edge cylinder (contact at R from the edge, normal 45 degrees), two slab BSP. 9 of 10 hand made
  mutations of bipmove.c (thresholds, signs, a swapped min / max, the 1/128 press, gravity, the crease clip, the edge mask, ceiling lowering) are caught by at least one of synth / diff / depth; the 0.0625 query margin is not (it only adds irrelevant features).
- **Lips are climbed by the sphere rolling over the edge cylinder, no step code** (sphere radius 0.2, k 0.7071, floor to block): walking 0.04 wu/tick (1.2 wu/s) climbs 0.02 .. 0.10 wu, not 0.11 / 0.12 / 0.15 / 0.20 / 0.30; running 0.08 wu/tick
  (2.4 wu/s) climbs 0.06 .. 0.12, not 0.15+ (the low lips are jumped at that speed). The stage 0 derivation (lips up to 0.3 R = 0.06) was wrong: the move is clipped to the contact plane whether or not the support rule accepts it.
- Paired straight walks vs the current `coll_slide_height` + `coll_ground` (floor sample starts that both bodies can use, 60 ticks x 0.04 wu, 4 headings, ledge walks excluded because the port body hovers where OpenCE falls; k 0.5): a10a
  3,152 walks, OpenCE within 10% of the port's progress in 81.6%, less 2.5%, more 15.9%, stuck (< 50%) port 927 / OpenCE 679; a30_a 5,777 walks 92.5% / 1.0% / 6.5%, stuck 505 / 321; b30a 6,084 walks 95.7% / 1.4% / 2.9%, stuck 540 / 508. The
  "much less" cases inspected are exact sphere against a 0.38 wu gap (a diameter of 0.40): the port's ring passes, OpenCE does not. Stage 0 measured 95.1% on logged actor positions, not comparable starts.
- The 140 a10a step-up places (stage 0 log, kept in `tests/data/stepup_places_a10a.txt`): 84 have an OpenCE legal rest (56 do not: the port body rests embedded). Walking the logged heading at 0.04 wu/tick the OpenCE mover passes
  60 / 61 / 59 / 38 of the 84 after 4 / 8 / 15 / 30 ticks (pass = 70% of the intended progress), the port with its redo 66 / 55 / 57 / 47. (The stage 0 "48 of 84" came from a protocol I could not reproduce; the logged per move deltas reach 4.9 wu, so the heading is normalised to 0.04 wu/tick here.)
- Cost, HOST ONLY (x86-64 TSC, gcc -O2, 920 walks x 60 ticks on a10a, k 0.7071, one AI sphere, `bench`): one walk after the other the OpenCE step costs 3.2-3.5 us / tick (free 2.8-3.0, blocked 4.1-4.4) against 3.2-3.5 us for the current path (free 1.7-1.8,
  blocked 5.6-5.8), 35-36% / 39-42% of ticks blocked; round robin over all walks (caches thrash across the whole BSP) 7.8-8.2 us (free 6.3-6.7, blocked 10.4-11.0) against 4.6-5.4 (2.4-2.8, 8.0-9.1); three runs. Per tick counters: 37 bsp3d nodes, 6.2 leaves, 77 leaf items of which 37 pass the
  plane stack test (= 37 surface tests), 3.4 surface block decodes, 147 vertex decodes, features 1.5 spheres 2.1 cylinders 6.8 prisms, 26.6 feature tests in 2.1 move iterations. The query (descent, leaf lists, surface tests, prisms) is
  2.9 of the 3.4 us; the player pill alone costs 7.4-8.9 us per move, a stateless probe 3.4-4.5 us. **No SH4 number exists**: the SH4 has no x87 / SSE cache hierarchy, its D-cache is 8 KB (caches here are 36 KB).
- Proposals, NOT implemented, all ESTIMATES: (1) cache decoded ring positions (147 vertex decodes = 3 bit reads + 3 loads each per tick; a surface keeps 8 x 12 B) or decode a block's vertices once; (2) a tested-surface set per query: a
  surface lies in several leaves and is re-tested (77 leaf items against 37 tests, the duplicates are not counted); (3) a per actor feature cache: query once with r + 0.25 wu (about 7 ticks of walking) and rerun `move_point` on the cached list
  until the actor leaves the slack (stage 0 estimated the query at 74% of the cost); (4) per surface AABB reject before the ring decode; (5) sort leaf lists by plane so the stack test becomes a range test; (6) 2-way slots or an LRU for
  the round robin case; (7) a 128 entry feature list (not OpenCE's 256; the cap is reached only by absurd queries).

**Open / not done** SH4: not built (no kos-cc in this shell; the file is plain C99 with SH4ZAM headers and compiles clean with `-Wall -Wextra -Werror` on x86-64 gcc 16.2 and Linux gcc 12) and not timed; the Dreamcast number decides stage 4.
Stage 4 needs from collision.c a getter for its nodes and planes (or a second `.dcc` read, 50-300 KB), the actor tag index in the spawn rows (`bipmove_kind_by_tag`), animation root motion for AI velocity, and the user rulings in the
stage 0 plan (player speed 1.6 vs 2.25 wu/s, acceleration, per kind radius / slope). `tests/oracle/` could also produce stored goldens (`tests/data/*.bin`); the tests build the oracle on every run instead (a few seconds) and skip without the OpenCE tree.

## 2026-10-21 bipmove S3 review fixes: climbs_anything stick across every ring edge, flag mask, oracle tests, mutation suite (host only, boot not applicable)

Reviewer findings applied to `src/bipmove.c` / `.h`, `tools/assets/collision_features.py` (`.dcm` v1 -> v2), `convert_collision.py`, `tests/`. `level.c`, `collision.c`, the Makefile are untouched
(bipmove.c still compiles into the ELF unreferenced). OpenCE trace: `units/bipeds.c:2637-2758` (the stick surface: for the support surface walk its edge ring from `first_edge_index`,
`neighbor = edge->surface_indices[!reverse]` with `reverse = existing support == surface_indices[1]`, accepted when `in_flags` has climb_anything OR the neighbour is climbable, `velocity_dot > 0`,
`plane . clipped_position - d > width * -0.5`, nearest edge point wins, strict `<`); `bipeds.c:3956-3980` (CROUCHED from `biped.crouch != 0`, TRYING_TO_STAND when also `!animation->crouching`, ABSOLUTE_MOVEMENT from the biped flag).
Confirmed behaviour: those lines. Dreamcast adaptation: the neighbour across a ring edge is not stored for every edge (about 1 B a ring entry, ~60 KB a BSP) but found at run time.

**1. climbs_anything stick (reviewer: 44 of 1,018 biped rows, flood forms; a10a 168, a30_a 176, b30a 185 missed stick ticks per 30,000).** `bipmove_surface_neighbour` / `neighbour_across`:
the `.dcm` v2 `neigh` table (ring edges where the rule below is not exact) else the one other surface whose ring runs end -> start over the same two vertex ids, found by a sphere query of radius 0.004 at the edge
middle (candidates: surfaces and feature edge owners), else by the surface lists of the leaves a sphere of radius 0.25 visits. The reviewer's plain "take the surface whose ring holds both vertices" was
measured first and is NOT exact: 2.4% of the ring edges (a10a 2,004 of 83,274) share their vertex pair with four surfaces (two edge records over the same two vertices), and 1-8 edges per BSP have a neighbour the
sphere queries never report (sky box polygons 300 wu long at coordinates of 260 wu; collision_surface_test_sphere also does not report a surface whose marked edge it hits). The writer lists exactly the edges where the rule fails (107,699
entries over 3,993,404 ring edges = 2.7%, 9.6 KB a BSP on average, 30.4 KB at most, +653,676 B on disc for all 68). The stick scan prunes exactly: an edge farther than 2 widths or farther than the best so far is skipped before any
neighbour lookup (1.0001 slack for the end point order, then the exact test). Normal bipeds keep the baked climbable list (unchanged).
MEASURED: every ring edge of all 68 BSPs against the raw edge records: 0 differences in 3,993,404 edges (C mode `neighbours`, `tests/test_bipmove.py NeighbourTests`; 5 BSPs by default, all 68 with `BIPMOVE_FULL=1`).
Fuzz against the compiled OpenCE `biped_update_physics` (`test_walkers_equal_compiled_opence`: 900 walkers, half climbers, chained port state, 3 BSPs): stuck ticks 3,296 (the old code: 715 of which 713 missed), missed 0, invented 0,
different stick surface 0; BIPMOVE_FULL x10: 540,000 ticks, 35,535 stuck, 0 missed, 0 invented, 0 different. With the game's MATHFLAGS: 3,299 stuck, 0 / 0 / 0.
Cost, host x86-64 (`bipmove_test climbbench`, 300 chained climbers x 300 ticks): run time rule vs old baked-climbable-only code: a10a 12.3 vs 11.8 us per tick (+4%), c20_3 4.82 vs 4.56 (+6%), d40h 5.55 vs 5.25 (+6%), with 150-240x more
stick ticks (10,744 vs 45 on a10a). One lookup 0.40-0.72 us (mean 0.55). Alternative not built: baking every edge, ~60 KB a BSP. SH4 not measured.

**2. `bipmove_actor_step` flags.** ABSOLUTE_MOVEMENT passes the mask; CROUCHED is derived from `in->crouch != 0`, TRYING_TO_STAND only counts then (the caller's flag = `!animation->crouching`); a caller CROUCHED is ignored.
Test: C mode `actorflags`, 28 combinations (`ActorTests`).

**3. bipmove.h** documents that a consumer reads `BIPMOVE_OUT_AIRBORNE` and never treats `support_surface == -1` (or `hits[i].surface == -1`, the synthetic crease plane) as airborne.

**4. Oracle tests** (all against OpenCE's own compiled code, `tests/oracle/`; new C-side cases `L` / `K`: `line_from_planes3d` / `point_from_planes3d`): `test_physics_flags_equal_compiled_opence` (7,000 P cases: crouch_velocity != 0, in_flags 16 / 32 / 64 / 128 / 256 and
combinations, tiny movement vectors; airborne ticks compared at 1e-5: 1 of 7,000 over, worst 7.6e-5, tie noise), `test_climbable_approach_equals_compiled_opence` (4,500 ticks on climbable surfaces with n . facing swept 0.3-0.8, DEAD),
`test_stick_boundaries_equal_compiled_opence` (9,000 ticks, 878 stuck, 608 of them climbers, vdot around 1.6/30 +-0.1%..20%, distances around the windows), `test_walkers_equal_compiled_opence`, `test_gentle_creases_equal_compiled_opence` (7,500 moves
over neighbouring surfaces 0.06-0.57 degrees apart: 0 differences in 6,993 clean starts), `test_plane_intersections_equal_compiled_opence` (6,000 plane pairs / triples around the 1e-4 refusal limit: 0 differences),
`test_fix_pill_nudge_equals_compiled_opence` (synthetic: `SheetRoom`, a solid sheet without surfaces above the floor's expanded plane; 400 repairs, 0 differences) and `test_fix_pill_equals_compiled_opence` now with distance 2.0 and a third BSP.
Test infrastructure fix: the test binary is built per source (`BIPMOVE_SRC`), a first mutation experiment had compared a mutant with itself.
**Mutation suite** (`BIPMOVE_MUTATE=1 python -m unittest tests.test_bipmove.MutationTests`, 8 min, opt-in): the 9 survivors of the reviewer's list are all killed now: velocity[2] += crouch_velocity dropped (flags test), walkable facing 0.5 -> 0.6 (climbable approach),
DEAD term dropped (flags, climbable), stick vdot 1.6/30 -> 1/30 (stick boundaries, walkers), stick window -0.5w -> -0.25w (walkers only), gravity x1.01 (flags, 1e-5 airborne tolerance), normalize epsilon 1e-4 -> 1e-3 (flags, tiny speeds),
line_from_planes epsilon 1e-4 -> 1e-6 (plane intersections only: the real maps never clip a pill to two planes that parallel on a clean start, 0 of 6,000 moves differ), fix_pill nudge step 1/32 -> 1/16 (synthetic sheet only; real maps exercise
the loop in 44 of 6,000 a10a repairs but inside the 1% tolerance).

**5. Build / data.** `convert_collision.py`: a failing `build_phys` (or a map without any bipd tag) is now fatal for a map build (`SystemExit`, only `--no-features` skips); `tests/test_collision_features.py BuildTests` checks it and that
all 68 `.dcm` carry the rows (`phys_bytes > 0`, version 2); `BipedRowTests` now checks all 68, not 8 (spherical flood bipeds carry a standing height of 0: the height check skips them). `docs/archive/reference/ASSETS.md`: version 2 layout, the `neigh` table,
sizes, the stale line number replaced by the format string `"%s/bsp/%s.dcc"`. Regenerated all 68 `.dcm` (`convert_collision.py --map <m> --features-only`, `.dcc` untouched): total 18,821,292 B (17.95 MB, v1 18,167,616 B), largest `c20_3`
501,564 B (489.8 KB), mean 270.3 KB, all under 600 KB. RAM per loaded BSP (.dcm + 36,112 B caches): largest 537,676 B (525.1 KB); with the 76,820 B scratch block all loaded BSPs share 600.1 KB, 0.1 KB over the 600 KB line the reviewer
counted with (halving `BIPMOVE_SURF_SLOTS` / `BIPMOVE_LEAF_SLOTS` saves 18 KB, speed effect not measured).


## 2026-10-21 Actors on OpenCE's mover (stage 1 + 4): the gameplay actors walk through `bipmove.c`, the old mover stays as the fallback, dev image, boot pending

`src/actor_mover.c/.h` (new) glue `level.c` / `gameplay.c` / `ai.c` to `src/bipmove.c`. The player is NOT moved by it (stage 5): `coll_slide_height`'s step-up redo, `coll_ground` and `device_step` are untouched and still the player's. **[SUPERSEDED by K2 and K2-C2/C3 below: the player walks on the mover since K2, the redo and `device_step` are deleted, placed scenery is a feature source of the move, and a missing `.dcm` fails the disc build.]**

**OpenCE trace (all CONFIRMED by reading `<OpenCE checkout>/source`).** `units/bipeds.c:665 biped_get_physics_pill`: an AI biped is ONE sphere (`height = 0`, `width = collision_radius`, base = origin + radius); only a player (or a cutscene "movie star") gets the standing/crouching pill height. `:4174 biped_new`: `ground_plane = depths_of_hell`,
`support_surface_index = NONE`, and `biped_find_nearby_support_surface` (`:2307`) ONLY for `climbs_anything` bipeds (a normal biped finds its floor in its first ticks). `:3534-3800 biped_update_moving`: an AI biped that is neither slipping nor airborne takes the animation's dx, dy as its velocity and `acceleration_maximum = REAL_MAX` (`:3772`), otherwise the default 0.0053333333 with
`airborne_acceleration_maximum = 0`; `:2371 biped_update_physics` aligns the motion with the ground plane (`:2490`), presses into the floor by n/128 (`:2583`), applies gravity when airborne (`:2432`), runs `collision_move_pill` (`:2633`) and decides ground plane / support / airborne by the support rule (`:2842`). `ai/actors.c:4200-4243` runs every actor every tick. `actors.c:2400 actor_customize_unit` / `unit_new`: the actor's unit is its variant's `unit` tag.

**What changed.**
1. *Load* (`level.c load_assets`): next to `coll_load`, `amove_load("bsp/<name>.dcm")`. `collision.c` exports its nodes and planes (`coll_tables`, so the `.dcc` is read once; the `.dcm` is read in place). Freed with the BSP (`amove_unload` before `coll_free`). One decision per BSP (`amove_on()`; compile-time default `AMOVE_DEFAULT_ON`, runtime switch `amove_set_enabled`): any failure (no file, stale or short file, no biped rows, out of memory) frees what it took, prints ONE line (`OpenCE mover off (<path>): <why> - old mover`) and the old path runs unchanged. A cutscene BSP and a campaign BSP with no walking spawn row (an actor is resident only in the BSP of its spawn row: a10_space, x10hangar, b40_a3 / b1 / b2 / c2) do not load it.
2. *Biped rows*: rows are per `bipd` tag; an actor's spawn row carries its **variant** (`variant_tag` = actv tag index), whose `unit` is the bipd. So the `.dcm` phys section got a variant table (`actv -> bipd`, 14-36 pairs a map, 8 B each, the head's 4th word counts them; `collision_features.py build_phys`, all 68 `.dcm` regenerated, `docs/archive/reference/ASSETS.md`) instead of a new spawn-row field: no campaign format change, no re-export of any campaign package. Measured: every walking spawn of the five compiled campaigns finds its row by the variant (a10 233, a30 229, a50 711, b30 235, b40 628 spawns; 0 by GP kind, 0 plain sphere; `tests/actor_mover_test.c`, `tests/test_actor_mover.py`); marines, grunts, elites, jackals, hunters, the Flood combat forms and the `climbs_anything` infection form (c10 / c20 / c40 / d20 / d40 rows) all have rows. An actor with no variant falls back to the first row of its GP kind, else a 0.2 wu sphere (VERBOSE `fb`).
3. *Actor step* (`gameplay.c`, `level.c actor_move_slot`): `gameplay_set_move_actor` (a registered callback, not a new `gameplay_world_t` member: that would break every positional initialiser, the convention of `gameplay_set_projectile_defs`) hands the walking step and the melee advance the actor's SLOT; `amove_step` turns the port's per tick world step (kind speed, unchanged) into `movement_desired` in the facing frame and calls `bipmove_actor_step` with the slot's state (ground plane, velocity, support surface, airborne, slipping). Gravity and airborne come out of the mover (`BIPMOVE_OUT_AIRBORNE` only, never `support_surface == -1`). `coll_ground`'s 0.4 snap and `COLL_STEP` are gone from the actor path. The door panels and the placed scenery (not features of the move yet, `bipmove.h`) clip the finished step as before (`devices_trace` / `objcoll_trace`, sphere of the biped's radius), stop at the contact and slide the rest of the step through the mover once. **Door lips are walls for an actor** (`device_step` is not called on this path): see the open items.
4. *State*: a parallel array indexed by actor slot (and `GP_MAX_ACTORS + corpse slot` for the dying bodies' root-motion slide: the row of the actor the body was, found by its id, else a marine's; `BIPMOVE_IN_DEAD`). A body starts again as `biped_new` does (ground plane `depths_of_hell`, not airborne; climbers find their support) when it appears (new id on the slot), when its position is not the one the mover left (teleport, vehicle exit, any other writer), and on `amove_reset_all` (checkpoint restore, saved game, new campaign): the state is NOT in the snapshot. The VERBOSE counter `rst` counts them (one per spawned actor and per teleport, never one per tick: `tests/test_ai_walk.py`).
5. *Steering probes* (`ai_body_trace`): `ai.c` asks `body_reach(w, a, ...)`; with the registered `ai_set_body_trace_actor` (`level.c ai_body_trace_actor`) the answer is `amove_probe` of THAT actor's row on a fresh copy of the state (the floor under the start found like `biped_find_nearby_support_surface`), stepping in 0.2 wu chunks (`AMOVE_PROBE_STEP`, one pill radius) so a slope or a short drop is followed, stopping at the first chunk under half its length. It never touches an actor's state (`tests/actor_mover_test.c`: 60 ticks of interleaved probes change nothing, bit for bit). `pick_position` called `body_trace` directly; it goes through `body_reach` now.
6. *Settle pass*: `amove_settle` after `gameplay_update`: an actor that is airborne and did not walk gets one gravity tick for each tick since its last step (at most 4), so an actor that walked off a ledge and then stopped still falls (OpenCE steps the physics of every biped every tick; the port steps a grounded idle actor never).
7. *VERBOSE*: the SIM row carries `MOVE <bip|old> <steps+settles> mv <probes> pr <us>us rst <resets> fb <fallback rows>` (last frame; merged into the existing row, the gameplay branch has no free row; 85 characters at 5 digit counters, `tests/test_actor_mover.py`).

**Departures from OpenCE (each: the Dreamcast reason, the smallest change, what stays different).**
- *Velocity source*: the port's kind-speed step (`gameplay.c move_actor`, unchanged) instead of the clip's `frame_info` dx, dy (`bipeds.c:3653-3702`): the AI still has no root motion. The mover aligns it with the ground and presses it into the floor exactly as it does the clip's. Lip height an actor climbs depends on this speed (`tests/hardblock_places_test.c` at 1 / 1.2 / 2 / 2.4 wu/s: more speed does NOT help); using the clip's motion is the open item that decides it.
- *Idle actors are not stepped* (CPU): a grounded actor with no goal costs no mover time. Different: no re-support / depenetration while idle (the settle pass covers the airborne ones).
- *Not features*: other bipeds, scenery, machines, vehicles (stage 6); post clips as above. Different: door lips are walls, scenery is a sphere sweep.
- *Probe chunking* and the fresh state: OpenCE has no such probe (obstacle rays, `ai.c:343-345`); the port already had the body probe (WP7).
- *RAM*: no `.dcm` for cutscenes and BSPs with no walking unit (item 1).
- *Float*: SH4ZAM's FSRRA based sqrt / reciprocal (`bipmove.c` header); 32 bit floats.

**MEASURED (HOST x86-64, gcc -O2, host clock; NOT Dreamcast time, SH4 not measured).** `python tests/ai_walk_maps.py`: `tests/ai_walk_test.c` (the real `gameplay.c` + `ai.c` + `ai_nav.c` + `collision.c` over the real BSP, nav and `ai.bin`; walk legs between firing positions, a shooting marine, a shooting grunt, and the real encounters) with `AI_MOVER=old` (coll_slide_height + coll_ground) against `AI_MOVER=bip`, every BSP of every map that has an `ai.bin`: 25 BSPs, 5,516 legs. Arrived (legs that reached their position inside 30 s) / thwarted moves (a step that made under half its length: the "stuck" number) / encounter stuck ticks / us per actor step / us per steering probe (probes):

| map | legs | arrived old -> new | thwarted old -> new | encounter stuck ticks old -> new | step us | probe us (probes) |
|---|---|---|---|---|---|---|
| a10 (8 BSPs) | 1541 | 1434 -> 1480 | 10329 -> 11363 | 4125 -> 6300 | 1.93 -> 1.87 | 11.4 -> 25.8 (15767 -> 10976) |
| a30 (2) | 502 | 470 -> 474 | 3970 -> 2666 | 1290 -> 1845 | 1.94 -> 1.03 | 6.2 -> 12.9 (5333 -> 4378) |
| a50 (4) | 968 | 923 -> 946 | 3901 -> 1758 | 16155 -> 13680 | 2.31 -> 2.13 | 12.1 -> 37.5 (12652 -> 8984) |
| b30 (2) | 492 | 439 -> 440 | 4739 -> 3775 | 15045 -> 14985 | 2.24 -> 1.24 | 9.5 -> 11.8 (8638 -> 8958) |
| b40 (9) | 2013 | 1901 -> 1918 | 11212 -> 9391 | 184125 -> 177045 | 2.73 -> 1.01 | 8.0 -> 12.7 (48832 -> 46561) |
| all | 5516 | 5167 -> 5258 | 34151 -> 28953 | 220740 -> 213855 | 2.43 -> 1.35 | 9.2 -> 17.2 |

(`blocked` is not compared: the old mover counts a wall hit of `coll_slide_height`, the new one any hit below the row's walkable normal.) Per BSP the new mover loses legs on a10c (217 -> 213), a30_b (217 -> 215), b30a (240 -> 233), b40_b (248 -> 245), b40_b5 (205 -> 202) and gains on a10a (174 -> 193), a10e (+9), a10f (+19), a50_control (+17), b40_c (+10); encounter stuck ticks go UP on a10b (1680 -> 3045), a10c (735 -> 2085), a30_b (945 -> 1620), b30a, and down elsewhere: the numbers are chaotic per BSP (a one tick difference changes a whole encounter), read the totals. `tests/test_ai_walk.py` (a10a only) re-baselined in its comments: walk legs 68 -> 75 of 77, single-cluster walks 51 -> 58 of 60, shooting marine 53 -> 61 of 61, shooting grunt 53 -> 57; thwarted per 100 moves walks 9.2 -> 10.4 (limit 12), fight 10.9 -> 7.2 (14), grunt 5.5 -> 6.6 (8); `shot_fight_held_n` 233 -> 76 because the 8 shooting legs that used to end stuck at a wall (holding and shooting) now arrive and end; every other WP7 guard (moved ratio > 0.9, yaw rate, held / moving facing shares, no flip-flop) holds unchanged for BOTH movers. Flood (`tests/ai_flood_walk_test.c`, a10a with the c40 rows, the infection form is the `climbs_anything` biped): weaponless form struck 16 of 16 (old 16), infection form 16 (old 15), armed form 16, defending 16, none holds a firing position, closest approach 0.35 .. 0.38 wu (old identical).

*Cost*: one actor step 2.43 -> 1.35 us on average (the exact sphere replaces the 14 point ring + head sphere + ground trace); a steering probe 9.2 -> 17.2 us (chunked stepping on a fresh state + a support query), but fewer of them (91,222 -> 79,857 over the 25 BSPs: units get stuck less, so the stuck detour probes fire less). The mover is cache sensitive (`bipmove` PERF note: 1.5-1.7x slower when many actors interleave); the harness runs one actor at a time, so the interleaved cost is not in these numbers. **No SH4 number exists: boot the dev image and read the VERBOSE `MOVE` row** (`us` per frame, `mv`, `rst`, `fb`) against the FP_PHYSICS row before this goes anywhere.

*Hard-block places of the removal analysis, for actors* (`tests/hardblock_places_test.c`, `tests/data/hardblock_places.txt`: 1,315 places where a PLAYER walks 3 wu with the redo and stops before half without it; 1,146 satisfy the definition `prog_on >= 2.5 && prog_off < 1.5`; a marine walks 3 wu at 1 wu/s from the logged feet position along the logged heading, BSP only): old mover (redo ON) walks 850, stuck (< 1.5 wu) 228; OpenCE mover walks 831, stuck 162, better by more than 5% at 266 places, much worse (> 20%) at 160. By class (old stuck -> new stuck of N): STAIRS 82 -> 125 of 368, LIP_CURB_SILL 9 -> 14 of 166, RAMP_TOE 84 -> 17 of 448, SEAM_MICRO 51 -> 6 of 144, DOORWAY 3 -> 0 of 20. **Only 306 of the 1,146 are OpenCE-legal rests** (the 0.18 wu sphere of the marine row is inside no feature at the logged position; the rest are the bodies the old port rested EMBEDDED in the geometry, which the exact sphere pushes out or blocks): on those 306 the old mover walks 202, the OpenCE mover 172, stuck 82 -> 89. So the hard blocks that are left for actors are real OpenCE blocks at stairs whose rises are 0.10-0.12 wu: OpenCE climbs them only where the geometry has a chamfer the sphere can slide up, the redo climbed everything up to 0.12. Walking faster does not change it (the OpenCE mover at 2.4 wu/s walks 647 of the 1,146, the old one 938).

*Disc*: all 68 `.dcm` staged (`build_map.py --map a10 --stage-only`, the two whitelists already had `.dcm`): +18,837,084 B (17.96 MiB) on the staging tree (603,975,253 -> 622,812,337 B, +3.1%); a10 2,888,880 / a30 833,032 / a50 1,370,640 / b30 621,496 / b40 2,415,940 / c10 1,788,700 / c20 1,765,064 / c40 2,451,092 / d20 1,717,764 / d40 2,968,684 B before the 112 B variant tables. The dev CDI is 741,150,697 B today: about 760 MB with them (the lead builds it; it was already above the 737.28 MB of an 80 minute CD-R).

*RAM* (`build_a10.mover_bytes`, in the area floors of `build_a10.py` and `campaign_floor.py`: `.dcm` + `bipmove_bsp_t` 36,112 B (decode caches) + the shared feature scratch 76,820 B, both checked against the compiled `sizeof` by `tests/test_actor_mover.py`; 0 for a BSP with no `.dcm` or no walking unit). Worst BSP per map, MiB, floor before -> after: a10 `a10b` 9.60 -> 10.13, a30 `a30_b` 8.54 -> 9.09, a50 `a50_hangar` 10.01 -> **10.47** (the 10.5 MiB tripwire of `tests/test_anims_alpha_maps.py`, 0.03 MiB left), b30 `b30a` 9.39 -> 9.89, b40 `b40_a` 9.85 -> 10.29. The mover adds 0.39-0.57 MiB to the loaded BSP; the game already peaked at 14.7-14.9 of 16 MB with the old floors, so the worst BSPs may reach 15.2-15.5 MB (ESTIMATE, floors add): VERBOSE `PEAK RAM` on the dev image decides. Levers if it is too much, none applied: halve `BIPMOVE_SURF_SLOTS` / `BIPMOVE_LEAF_SLOTS` (-18 KB), skip the mover in BSPs with only a few walkers.

**Open / not done.** (1) SH4 never ran this code: not timed, `kos-cc` of `bipmove.c`/`actor_mover.c` is only checked by the end-of-task ELF compile. (2) Door lips and scenery are not features: a door frame with a low coll lip is a wall for an actor now (the player is unchanged); not measured because the host harness has no devices. (3) The step speed (kind table) decides how much lip an actor climbs; OpenCE uses the clip's frame_info (stage-4 follow-up, needs the movement clips' dx per frame at runtime). (4) The player is stage 5. (5) The `MOVE` VERBOSE row is the first thing to read on the dev image; `rst` far above the spawned-actor count means somebody keeps moving actors behind the mover's back. (6) Flood `climbs_anything` forms are exercised by the a10a harness with c40 rows only; no compiled campaign has a Flood spawn row yet (c10 / c20 / c40 / d20 / d40 have none).

*[The a10_space 4.61, x10hangar 5.48 and b40_a3 / b1 / b2 / c2 "unchanged" numbers of this line did not match `campaign_floor.py` (review: it prints 4.03, 5.45, 3.17 / 3.14 / 3.65 / 3.13); K2-C3 has the table as the tool prints it today.]* *Per BSP asset floors, MiB, before -> after the mover* (`python tools/assets/campaign_floor.py <map>`, `build_a10.campaign_dependencies`): a10 a10a 7.87 -> 8.30, a10b 9.60 -> 10.13, a10c 7.73 -> 8.13, a10d 7.57 -> 7.94, a10e 8.82 -> 9.32, a10f 9.09 -> 9.62, a10g 9.29 -> 9.82, a10_space 4.61 (no walker), x10hangar 5.48 (no walker); a30 a30_a 8.52 -> 8.99, a30_b 8.54 -> 9.08; a50 exterior 7.66 -> 8.04, muster 9.90 -> 10.35, hangar 10.01 -> 10.47, control 9.82 -> 10.27; b30 b30a 9.39 -> 9.89, b30b 7.86 -> 8.17; b40 b40_a 9.85 -> 10.29, b40_b 9.50 -> 9.96, b40_c 8.83 -> 9.17, b40_a1 5.92 -> 6.15, b40_a2 7.89 -> 8.21, b40_b3 7.35 -> 7.66, b40_b4 6.94 -> 7.20, b40_b5 7.42 -> 7.68, b40_c1 7.29 -> 7.61, b40_a3 / b1 / b2 / c2 unchanged (no walker). c10 / c20 / c40 / d20 / d40 have no compiled campaign (no `runtime_audit.json`): their `.dcm` are 0.2-0.5 MB each and would add the same 0.11 MiB of fixed structures when they get walkers.


## 2026-10-21 K1b: review fixes of the actor mover (probe seed, slope, spawn in solid, drops, probe cost, RAM headroom, falls) - host only, dev image boot pending

Three reviewers (behaviour, perf-ram, fidelity) went over "Actors on OpenCE's mover". Every finding below was reproduced first (the numbers are theirs or mine, labelled), then fixed at the cause. Files: `src/actor_mover.c/.h`, `src/level.c` (probe glue, load order, fall kill), `tests/actor_mover_test.c`, `tests/test_actor_mover.py`, `tests/ai_walk_test.c`, `tests/ai_flood_walk_test.c`, `tests/test_ai_walk.py`.

**OpenCE trace (all CONFIRMED in `<OpenCE checkout>/source`).** `units/bipeds.c:4164-4173 biped_new` and `:193 start_state`: only a `climbs_anything` biped calls `biped_find_nearby_support_surface` (`:2307`, the NEAREST surface by plane distance, so often a wall); a normal biped finds its floor in its first ticks. `:2490-2494` the ground branch of `biped_update_physics` aligns the motion with the ground plane (`move_direction.k = movement_desired.k - (dx*n.x + dy*n.y) / n.z`, normalised) and `:2536-2551` scales the speed by the row's downhill / uphill factor at that direction's k, so the mover keeps its speed ALONG the slope and its xy progress is below the step on any slope. `:837-850 biped_falling_damage` (called at `:4147` after every `biped_update_physics`, with `physics.landing_velocity`): in the else branch (landing velocity not above `runtime_minimum_damage_velocity`) a non-flying, non-immune biped whose `translational_velocity.k` is below `-runtime_maximum_falling_velocity` takes the `maximum_distance_damage` (a kill); `:820-835` is the harmful landing damage; `:893 biped_start_landing` the hard landing freeze. `:1271` (`collision_fix_pill(..., pill_width*2, pill_height, pill_width, ...)`) is the repair OpenCE runs to find a free spot for a biped. The matg tag (all 10 maps' `tags.pak`, read with `halotags`): maximum falling distance 16.5 wu, `maximum falling velocity` 0.343003 wu/tick = sqrt(2 * 0.0035651792 * 16.5), harmful falling velocity 0.146 .. 0.207.

**1. Probe seeded the floor for every kind (medium, fidelity).** `amove_probe` called `bipmove_actor_find_support` for every row, so a marine next to a wall started on the wall's plane and its first 0.2 wu chunk stalled. Now only a `climbs_anything` row is seeded (`start_state`, the same function `amove_step` uses). Evidence (reviewer): 212 of 16,312 supported (start, heading) pairs blocked for the probe and walked in full by the same body (1.3 %, a50_exterior 3.5 %), 28 without the seed. Mine (`tests/actor_mover_test.c --world`, b30a (36.669, -18.613, 4.520) heading +y: seeded 0.003 of 2 wu, real 1.0, walker 2.31 wu); mutation check: re-adding the seed fails that test.

**2. Probe judged by xy progress (medium).** On any slope steeper than 2.6 degrees the xy made is below 0.999 of the length although nothing blocks (b30a ramp (15.02, -60.68, 6.00) -> (13.72, -62.64): 2.3464 of 2.3519 = 0.9977, the corner skip was refused and units took the long way). `amove_probe_reach` now compares each chunk with what the SAME body makes on that ground (`free_xy`: the ground plane's alignment `:2490` and the row's uphill / downhill scale `:2536`), blocks a chunk under half of it, and returns the share of the walk covered (an unblocked walk with 97 % covered counts as all of it: the plane changes inside a chunk on curved ground). `level.c ai_body_trace_for` returns that share (times the door / prop clip); the copies in `tests/ai_walk_test.c` and `tests/ai_flood_walk_test.c` changed with it. Tests: the 3.6 degree ramp (reach 1.0, xy ratio 0.9975, so the old test refused it) and a 20 degree ramp ((52.228, -1.452, 2.852) +y 3 wu: xy 2.614, dz 0.996, reach 1.0; with the slope model replaced by the step it reads 0.87 and the test fails).

**3. Spawn with the centre in solid fell out of the world (medium).** 28 of 2,036 compiled spawn rows have the sphere centre inside solid; 9 of them walk (the other 19 are riders in vehicles, seated actors never call the mover): a10f 146, a30_a 206-208, a30_b 145 + 147-149, b40_b3 95, feet 0.15-0.3 wu under the floor. There is no feature to push such a body out, gravity never ends (z 31.0 -> 16.0 in 130 ticks). `start_state` (so `amove_step` resets and probes) now runs `lift_out_of_solid`: OpenCE's `collision_fix_pill` (`bipmove_fix_pill`, 17 offsets at two radii) and, when no offset is free (a floor thicker than two radii above the feet: a30_a 207), a raise in steps of one radius up to 1 wu. The raise is MY adaptation (the OpenCE repair needs a free offset), stated in the `actor_mover.c` header. Measured over all 2,036 spawns (scratch `sp3`, 90 idle ticks and 40 walk ticks each): all 9 walkers end grounded with the centre in a free leaf and walk their 1.2 wu; before, the 9 ended 15 wu below their floor after 90 ticks (a10f 146: 1.8 wu below, 0.23 of 1.2 wu walked). Test: a body 0.25 wu under the floor of a10a ends grounded within 0.15 of it, idle and walking (fails without the lift).

**4. Steering probe over a drop (medium).** The new mover really falls where the old one levitated (coll_ground snapped 0.4): 58 legs ended more than 1.5 wu below both A and B (old 14). `amove_probe_reach` stops at an airborne chunk that does not land within `AMOVE_PROBE_DROP` (0.4 wu, the old snap) of the last ground and leaves the probe where it was (reach covers the chunks before). Landing is decided by ONE downward `collision_move_pill` of the room left: no hit = a drop at once, a walkable first hit (`n.z >= minimum_normal_k`) = landed on it, a steep first hit (a lip, a bevel) = the mover's own gravity ticks (at most 24 a probe). The first version used gravity ticks only: every drop cost 15 ticks (a50_exterior: 18,525 gravity ticks for 22,404 chunks) and a chunk's own upward speed kept climbers in the air; the query is an adaptation (a chunk is several ticks of walking squeezed into one step) and was checked against the ticks: pessimistic pairs (below) 111 with ticks only, 110 with the query. Harness (`legs.sh`, every leg of the 25 BSPs, 7,208 legs incl. the shooting repeats, end positions printed with `-v`): legs ending more than 1.5 wu below both A and B: new 27 (reviewer 58), old 14, new-only 21 (reviewer 44). Probe blocked (reach under 1) while the walker covers 2 wu, 16,768 supported (start, heading) pairs of 5 maps: 110; with the 635 walks that fall (10 or more airborne ticks and 0.4 wu lower) left out, 21 (reviewer 212 with the seed, 28 without it but with drops counted as walkable).

**5. Probe cost unbounded (medium, perf).** A probe was `length / 0.2 + 1` mover steps (b40_a max 463, 299 probes over 100 steps; a50_hangar 24; host 585 us worst). Now at most `AMOVE_PROBE_MAX_STEPS` = 24 chunks (a longer delta widens the chunk, a 92 wu probe is 24 steps of 3.8 wu), each with at most one landing query, plus at most 24 gravity ticks: `AMOVE_PROBE_MAX_WORK` 72. A NaN or infinite delta is blocked at once (reach 0, nothing moved; `(int)(length / step)` was undefined). Measured (host x86-64, the 25 BSPs, `tests/ai_walk_test.c`): most mover calls in one probe 58 (a50_exterior 56, a50_control 53, b40_b 52, b30b 51), probes over 100 calls 0 of 72,291, worst single probe 823 us (a50_exterior, cold decode caches; mean 63 us there), b40_a worst 414 us (was 585), mean over all probes 17.9 us (K1: 17.2). A 50 wu probe from a b30a floor point: 13 calls worst over 8 headings (test). **SH4 not measured; the VERBOSE MOVE row on the dev image decides** (`us`, `pr`), and a per-tick amortisation (at most K probe steps a tick) stays the next lever if it is high.

**6. RAM headroom (medium). [The 1 MiB reserve below is replaced by the derived 576 KiB of K2-C3.]** `amove_load` took its allocation (the .dcm 277 KB mean / 502 KB max + 36 KB `bipmove_bsp_t` + 76.8 KB scratch) right after `coll_load`, before the models, animations and textures, so it always won against the loads that came after it. Now (a) `level.c load_assets` loads it LAST (after the vertex buffers, right before `sample_resource_peaks`), and (b) `amove_load` declines (one printf line `RAM short: N KB free, needs M KB - old mover`) unless the free heap holds file + structures + `AMOVE_RAM_RESERVE` (1 MiB). The free heap is `sys_free_ram()` (mallinfo `fordblks` + the unclaimed sbrk heap, the number `sys_usage_now` reports), registered with `amove_set_heap_probe`. The 1 MiB reserve for allocations after `load_assets` is an ESTIMATE (not measured on the DC). Floors (`campaign_floor.py`) unchanged: a50_hangar 10.47 MiB against the 10.5 MiB tripwire; the DC peak with the mover (PEAK RAM) is still to be read on the dev image. Test: tiny heap -> declined, old mover; big heap -> loads.

**7. Falls: departure stated, max-fall kill wired (medium, fidelity).** `amove_step` records `fell` when the body's vertical velocity passes `-AMOVE_MAX_FALL_VELOCITY` (0.343003 wu/tick, 96 ticks of gravity from rest, the tag value above; a test reads it back from all 10 maps' `tags.pak`) for rows that are not flying, not immune to falling damage (`biped_flags` bit 7) and not corpses. `level.c actor_fall_kills` (from `actor_settle`, after `gameplay_update`, never inside the actor loop) kills the actor with `gameplay_damage_actor(..., 10000, ...)`, the pattern of the other scripted kills, so an actor over a hole does not fall forever and stay in `ai_living_count`. NOT done (a scope choice, not a Dreamcast constraint; the same text is in the `actor_mover.c` header): the harmful landing damage (`:820-835`: `collision_velocity` against the minimum / maximum damage velocities and the falling-damage tag's amounts, the tag is not exported) and the hard landing freeze (`biped_start_landing`, movement penalty 1 and desired 0: needs the biped's landing velocities, present in the .dcm rows, and the landing state of the animation graph, not wired). Tests: fall flag after 95 ticks from 28 wu in open air (b30a), a 5 wu fall lands and is not reported, a corpse is never reported.

**Numbers after K1b** (host, `tests/ai_walk_maps.py`, 25 BSPs, 5,516 legs; K1 in brackets). Arrived old -> new 5,167 -> 5,312 (5,258); thwarted moves 34,151 -> 23,658 (28,953); encounter stuck ticks 220,740 -> 197,760 (213,855); us per actor step 2.44 -> 1.36 (1.35); us per steering probe 9.2 -> 17.9 (17.2), probes 91,222 -> 72,291 (79,857). All 7,208 legs of the `-v` run: arrived old 6,777, new 6,961; old-only arrivals 42 (reviewer: 77, 53 with only the seed fixed), new-only 226 (193 / 187); 19 fall kills (a30_b 6, b40_a 8, b40_b5 4, b30b 1). The full test suite: 2,127 tests, the only failures are `test_reflection_materials` x2 and `test_script_names` (tools/assets, another session's edits) and `test_ai_walk.test_held_units_face_the_target_they_shoot`, re-baselined (below).

**Re-baselined test.** `tests/test_ai_walk.py` (bip): `shot_fight_held_n` 76 -> 0 and `shot_fightgrunt_held_n` 209 -> 20 (K1 notes: 233 -> 76): with the probe following the slope and the body no longer seeded onto a wall, every shooting leg reaches its firing position (61 of 61) and the leg ends there; the held units that used to be counted ended short of it. The facing guard of a held unit is carried by `fighthold` (it holds 100 ticks after arriving, 613 shots) and the encounters; the per phase minimum is a dict now.

**Remaining differences / open.** (1) Seven legs in a30_b, b30a, b30b, b40_b and b40_b5 end more than 1.5 wu below A and B where the old mover hovered or got stuck (e.g. a30_b (-526.73, 55.41, 60.88) -> (-522.10, 55.49), which the reviewer found to have no floor in the collision BSP for 4.6 wu: the actor falls 17 wu to a lower level and is killed; b30b (11.31, -26.76, 4.14) -> (16.54, -21.84) arrives 2 wu lower, the other legs of that table fall 10-17 wu): either the collision BSP has a hole there or the floor is an object (a bridge, a scenery or machine surface); objects are not features of the move (stage 6). The probe now calls them blocked, but the path itself still crosses them (no ledge-aware nav). HYPOTHESIS for the object floor, not checked against the placements. (2) The kill replaces levitation: where a real floor is an object, a unit dies instead of floating (19 kills in 7,208 legs). (3) SH4 never ran this code. (4) The 1 MiB reserve and the probe cost need the dev image's PEAK RAM and MOVE rows.


## 2026-10-21 K2: the player on OpenCE's mover; the BSP and door-panel step-ups deleted, ONE prop lip step stays until stage 6 (host only, dev image boot pending)

The user ruled the port's step-up an INVENTION (OpenCE has no step code). Done in this change: the PLAYER walks through `src/bipmove.c` (OpenCE's `collision_move_pill` over the level's features) like the actors do since K1; `coll_slide_height`'s redo (collision.c) and `device_step` (level.c) are DELETED. Plan and measurements: `result_step.json` (stage 5 + deletion). Boot not done (the user boots); SH4 never ran any of this.

**OpenCE trace (CONFIRMED by source read, <OpenCE checkout>/source).** `units/bipeds.c` `biped_get_physics_pill` :664-693: the player (`player_index != NONE`) gets a PILL, `height = standing + (crouching - standing) * crouch - 2 * radius`, width = radius, base = origin + (0, 0, radius) (a10 cyborg row: radius 0.20, 0.70 / 0.50, so the pill height is 0.30 standing and 0.10 crouched = the port's `COLL_HEAD` / `COLL_CROUCH_HEAD` exactly). `biped_update_moving` :3534, player branch :3775-3864: `movement_desired = throttle * speed / 30` (forward 2.25 / back 2.0 / side 2.0 wu/s run, sneak 0.9 / 0.65 / 0.6, the crouch blends them), `acceleration_maximum = run_acceleration / 30` (0.32), `airborne_acceleration_maximum = 0.035 / 30`, no `translational_velocity` shortcut (the AI sets the velocity from the animation, :3765-3773). Both then run the same `biped_update_physics` :2371 -> `collision_move_pill` :2633 -> the support rule :2842. The row's uphill / downhill velocity scales (a10 cyborg 0.65 from sin 20 degrees, 1.25 downhill) are inside that physics function, so the player gets them like every biped.

**What runs now.** `actor_mover.c amove_player_step` (new): one `bipmove_actor_step` per rendered frame with the player's pill (row of the matg player unit, `phys` head word 2; the cyborg's numbers when the file has none), state slot `AMOVE_PLAYER_BODY` after the corpse slots (a moved body = a spawn, a checkpoint, a vehicle exit restarts biped_new's state, `lift_out_of_solid` as for actors). `level.c player_walk_bip` wraps it: the door panels and the placed scenery clip the finished step with both spheres of the pill (`player_clip`: `devices_trace` / `objcoll_trace`), the rest of the step slides along the level through `amove_player_slide` (`collision_move_pill` alone), a panel or prop top the body lands on is its floor (`amove_player_on_floor`: the extended a30 bridge keeps working). The mover is loaded in EVERY BSP now (before: only campaign BSPs with a walking spawn row); the fallback is unchanged in kind: no `.dcm`, a stale one, a short heap -> `amove_load` prints one line, `amove_on()` is 0 and the player and the actors run the old trace mover (now WITHOUT step-up, see below). VERBOSE SIM row: `MOVE bip 12+1 mv ...` = mode, actor steps (+ gravity settles) + the player's steps, probes, microseconds, resets / fallback rows; `old` when the fallback runs.

**The port's player velocity model is KEPT (no ruling on 1.6 vs 2.25 wu/s or on acceleration), so this is the remaining difference from bipeds.c:3765-3854:** (1) speeds: 1.6 wu/s (x0.55 crouched), OpenCE 2.25 / 2.0 / 2.0 (sneak 0.9 / 0.65 / 0.6); (2) acceleration: instant (`acceleration_maximum` = REAL_MAX, `airborne_acceleration_maximum` = REAL_MAX: the full air control the port always had), OpenCE 0.32 / 30 per tick on the ground and 0.035 / 30 in the air; (3) gravity 3.2 wu/s^2 (`AMOVE_PLAYER_GRAVITY`, level.c's constant), OpenCE's global_gravity is 3.2087 (the mover subtracts BIPMOVE_GRAVITY per call and `amove_player_step` adds the difference); (4) jump: an upward 1.4 wu/s set by level.c (the row's `jump_velocity` 0.07 per tick = 2.1 wu/s and biped_jump are not used); (5) the crouch blend (0.2 s) and its ceiling check (`world_trace` up with the head sphere) stay level.c's; OpenCE blends by `crouch_velocity` and tests the stand-up in `biped_update_physics` :3044 (`BIPMOVE_OUT_CANNOT_STAND`, available, not wired); (6) no body stun, movement penalty or double speed; (7) one mover call per RENDERED frame of length `dt` (displacement = velocity * dt, gravity g * dt^2 by pre-adding the difference to the per-call vertical speed) instead of 30 Hz ticks, so the frame rate does not change the feel (tests: walk 1.575 wu/s at dt 1/60, 1/30, 1/20 and 1/15; a 10 wu fall lands after 2.50 s at every dt; the jump apex is the sum of the model's own integrator, 0.295 .. 0.261 wu); (8) NEW and OpenCE's: the uphill / downhill speed scales above (a slope steeper than 20 degrees is up to 35% slower uphill, up to 25% faster downhill) and the support rule: a floor steeper than 45 degrees (`minimum_normal_k` 0.7071) does not hold the body (airborne branch; with the instant air control that used to let it CLIMB a steep face, about 10x the old slide's rate: fixed, see "K2-C1" at the end of this file); (9) landings: `impact` = `landing_velocity` / dt (the normal component of the speed at touch down) where it was the vertical speed. The harmful fall damage and the hard-landing freeze stay unimplemented for the player too (K1).

**Deleted (the step-up inventions).** `collision.c coll_slide_height` is the plain two-sphere slide now (`slide()` only: the redo that raised the body `COLL_STEP`, redid the flat move and dropped back is gone); `level.c device_step` (the same trick for door-panel lips) is gone from `move_body`. Kept, for the FALLBACK mover only: the gravity trace's `COLL_STEP` snap-down under a resting body (a snap, not a step-up; `collision.h` says so), `body_devices_clip`, `move_body`. Not touched: `slide()`'s ring / flank-retry / push rules, the sheets and the prefix descent (see the caller audit below: the clearance traces and the fallback still use them).

**[SUPERSEDED by K2-C3: this measurement lifted the panels 3 wu instead of posing them, so "0 blocked" was true by construction; the real-pose numbers are in K2-C3.]** Door lips: measured, not assumed. `tests/door_open_walk_test.c` (from `scratchpad/k2/doorlip.c`) walks the player body 0.3 wu in 8 headings from a 0.1 wu lattice over every baked door model (26 models in the ten `doorcoll.pak`, panels posed away; models with several nodes keep node 0): 788,832 sweeps, 0 blocked, while the closed doors block 13,799 of theirs. An open door leaves no geometry at floor level, so there is no lip for the post clip to trip on and `device_step` is not needed. (Partly open poses do have panel edges the sphere's lower pole touches, tens of sweeps per model that a body raised 0.01-0.12 wu would pass; those are the panels' own edges in a gap the door is closing.) If a boot finds a door that stops the player at its open threshold, the fix is stage 6 (the machine coll tags as features of the move), NOT a step in `player_clip`. Nothing of the "door lip" invention is kept.

**ONE STEP-UP IS STILL THERE, for placed scenery only, and it is an INVENTION awaiting stage 6** (`actor_mover.c amove_player_clip`, `AMOVE_PROP_LIP` 0.12, the old redo reduced to the post clip of PROPS; door panels do not get it). Found by the test that guards the a30 start (`tests/test_pod_start.py`, the user's 2026-10-19 report): the player starts INSIDE the hollow hull of the crashed pod and leaves through its open end, whose rim is a 0.04-0.06 wu lip (MEASURED: raising the stopped body 0.06 wu frees 0.5 wu of walk; a 3-plane crease under a slanted overhang holds it otherwise). OpenCE's sphere rides over such a rim on the edge cylinder (collision_features.c `from_edge`, features of the object model); the port sweeps a scenery collision model (`objcoll.c` -> `coll_model_trace`, the solid-leaf tree) with a ring of 12 points plus two poles, and the lower pole meets ANY lip, so the pod's exit stopped the body at 1.9 wu of 8 (the plain slide too: 1.76). With the new mover and no lip step the player could not leave the pod. The lip step: when a prop WALL (not a floor, not a ceiling, not a door panel) stopped a step, the same walk is redone from a raised start (as far as props and level allow, at most `AMOVE_PROP_LIP`), flat, and dropped back onto a floor (a prop top or the level); kept when it got further than the plain walk. Measured on the pod: ahead 7.90 wu of 8, the closed side 0.17-0.41, free field 7.7-8.0. Remaining difference from OpenCE: OpenCE has no step; it rolls over the rim as a sphere. Removal: stage 6 (props, and with them the door panels, as features of `collision_move_pill`: needs the object collision models in the `.dcm` feature format; the DCCB v3 solid-leaf models cannot give surface rings). The player's finished-step clip also became a real slide (`clip_walk`: stop at the contact, clip the rest against up to four planes with `coll_clip_to_planes` = the sliding rule of `slide()`, crease of the first two, each leg through the level via `amove_player_slide`), because a single-plane clip pinned the body in the pod's crease.

A placed player (a restart of the state: spawn, checkpoint, vehicle exit) whose PILL is more than 3 mm inside a feature is repaired with OpenCE's `collision_fix_pill` at pill_width * 2 and the real pill height (`biped_fix_position`, bipeds.c:1256; `pill_repair`): the port's sphere traces left bodies up to 0.16 wu inside walls (28.8% of the sweep's floor samples are such places), which the exact features would hold or push. A free placement is not touched (tests/actor_mover_test.c `player_embed_tests`).

**Player sweep: new mover vs old vs step-up simply deleted** (`scratchpad/k2/pwalk2.c`, the `nostep/pwalk.c` frame model: 8 headings x 3 wu walks from the same verified floor samples, cap 6000 per BSP, 67 BSPs of 10 maps, 375,474 starts, 3,003,792 walks; BSP only: no door panels, no scenery; all three movers on the same walks, the OpenCE one settled onto the floor first). A "hard block" = a walk where another mover makes at least 2.5 wu and this one stops under half of the best of the three. 107,986 starts (28.8%) are not places OpenCE's pill can stand (its sphere is more than 3 mm inside a feature: the old body rested embedded in the geometry); the table is over the 2,139,904 walks from LEGAL starts, the all-starts numbers follow.

| walk speed | old mover (redo on) | step-up deleted | OpenCE mover (player) |
|---|---|---|---|
| 3 wu/s (the analysis' speed), legal starts | 22,311 (1.043%) | 30,193 (1.411%) | **3,101 (0.145%)** |
| 3 wu/s, all starts | 53,247 (1.773%) | 71,459 (2.379%) | 8,064 (0.268%) |
| 1.6 wu/s (the port's walking speed), legal | 29,084 (1.359%) | 36,539 (1.708%) | **2,874 (0.134%)** |
| 1.6 wu/s, all starts | 62,359 (2.076%) | 80,410 (2.677%) | 8,013 (0.267%) |

The removal analysis' own definition (the old mover walks 2.5+ wu after a free approach of 2+ frames with a step-up event, the other stops under half of its progress): step-up deleted 11,490 walks = 0.383% of all walks (the analysis found 11,488 = 0.39%: reproduced), OpenCE mover 3,752 = 0.125% (legal starts: 6,922 = 0.323% vs 2,235 = 0.104%; at 1.6 wu/s legal 7,117 = 0.333% vs 2,133 = 0.100%). The all-starts OpenCE numbers include the pill repair of the embedded starts (they are moved up to 0.4 wu before the walk, the other movers are not), which is why they sit above the legal-start rows and above the pre-repair run (6,741 / 3,093). So the hard blocks are at or below the old mover's (7.2x fewer than its own redo-on count) and 9.7x fewer than "deleted" in the best-of-three count (3.1x in the analysis' own definition). 552,009 walks end more than 0.15 wu above where the old mover ends, 126,108 below (it climbs the stair chamfers and ramps the old mover could not; a drop past a ledge the old snap held at 0.4 wu). The 1,146 hard-block places of the analysis (`tests/hardblock_places_test.c`): the plain slide walks 214 and is stuck at 905, the actor on the OpenCE mover walks 864 / stuck 132, the PLAYER walks 955 / stuck 90 (legal-rest places 306: player 213 walk / 50 stuck).

**Remaining hard blocks of the OpenCE mover, by type** (3 wu/s, legal starts, 3,101 walks at 854 distinct 1-wu places; the stopped pill is raised in 0.0125 wu steps and the next 0.3 wu tried): 2,998 (96.7%) are something TALLER than 0.15 wu or a wall / gap narrower than the pill: the old mover got over it by stacking its 0.12 step-up (2,432 of them; 1,717 walks used 2-3 step events = stair-like risers, 357 used 4 or more = riser stacks, 440 one) or with the ring / flank leniency (566, no step event); 31 are low lips (<= 0.15 wu; 23 of them <= 0.06); 72 are wedges that need no raise at all (seams, the start touching a feature). By map: a10 1,226 (223 places), d40 963 (167), c10 286 (122), c40 209 (129), b40 193 (118), a50 113 (20), b30 69 (39), d20 37 (31), a30 3, c20 2. 440 of the walks were airborne in some frame, 20 stopped on a floor steeper than 45 degrees. Examples (CONFIRMED with `bipmove_query_sphere` at the stop): a10b (-24.0, 1.4): a bar 1.9 wu long, 0.25 wide, 0.16 high floating 0.14 wu above the floor (z 0.19-0.35 on a floor at 0.05) that the old flank retry slid past; a10b (-7.8, -2.4): a pipe 0.30 wu high with vertical risers and 40-degree bevels that the old redo climbed in 4 hops. These are places where OpenCE's own `collision_move_pill` (the port matches the compiled OpenCE code on 5,902 moves with 2 mismatches, tests/test_bipmove.py) stops a pill of this size. HYPOTHESIS, not checked in the game: the real Chief stops there too; the port's old mover passed them only through its inventions (the redo and the ring leniency).

**Cost** (host x86-64, microseconds per frame of one walking player at 1.6 wu/s, the old slide + gravity trace without step-up -> the OpenCE mover with the pill): a10a 2.71 -> 7.70, a10b 2.36 -> 7.31, d40d 1.94 -> 6.84, a50_hangar 2.65 -> 3.77, b40_a 2.20 -> 1.22, b30a 0.70 -> 0.28. SH4 NOT timed; the pill has a height (about 3x the features of one sphere: `result_step.json` 396 vs 102 feature tests). Read the VERBOSE `MOVE ... us` of the first boot.

**RAM.** The mover is loaded in every BSP with a `.dcm`: `.dcm` (mean 261 KB, largest c20_3 478 KB) + `bipmove_bsp_t` 36,112 B + the shared scratch 76,820 B (mean 374 KB, largest 588 KB). Until now only BSPs with a walking spawn row held it. Newly holding it: a10_space (+202 KB), x10hangar (+253 KB), b40_a3 / b40_b1 / b40_c2 (about +185 KB each), b40_b2 (+252 KB); a30 / a50 / b30 had none to add (their worst floors stay a30_b 9.085, a50_hangar 10.473, b30a 9.890, b40_a 10.288 MiB; c10 c20 c40 d20 d40 have no runtime audit yet). `build_a10.mover_bytes` / `campaign_floor` no longer take a walkers switch. The game peaks at 14.7-14.9 of 16 MB: `amove_load` still declines (one printf line, the old mover) when the free heap is under the .dcm + structures + 1 MiB, and it is still the LAST load of `load_assets`.

**Remaining callers of the body traces / `coll_ground` (audit; none needs the step-up; OpenCE counterpart in brackets).** Placement only (a sphere swept down onto the floor): `drop_weapon` (item drop to the ground), the dead player's body snap, `burst_floor` (carrier burst: [`biped_fix_position`, actors.c:2907]), `board_floor` ([`action_vehicle_find_destination`]), `vehicle_exit_fit` / `vehicle_actor_place_at_seat` (vehicle exit), `settle_in_volume` (the developer level-select entry; not in OpenCE). Clearance: the crouch stand-up check (`world_trace` up, level.c; [`biped_update_physics` :3044 cannot-stand test, available as `BIPMOVE_OUT_CANNOT_STAND`]), the fallback `move_body`. Rays and sweeps that are not a body: projectiles and hitscan `world_trace` ([`collision_test_line` point sweeps, projectiles.c:1277-1324, items.c:633]), the chase camera and the sight rays (`coll_trace` radius 0 / `coll_trace_vision`), `vehicle_trace` (vehicles use mass points, physics.c:684, not the pill), the cinematic floor follow, the footstep floor ray (footstep.c). `slide()`'s ring / flank retry / push and `coll_ground` are therefore still needed; they carry no step-up.

**Tests.** `tests/actor_mover_test.c --world` (b30a): the player rests, walks at the same speed at four frame times, falls 10 wu in 2.5 s at every dt, jumps to the model's apex, restarts after a teleport, declines with the mover off. `tests/door_open_walk_test.c` (through `test_door_collision.py`), `tests/hardblock_places_test.c` (player), `tests/collision_test.c` (a 0.08 wu lip is a wall for the fallback slide), `tests/test_pod_start.py` + `tests/pod_start_test.c` (now the player on the mover with `amove_player_clip`: the a30 start leaves through the open end, the hull holds every other heading), `tests/test_ai_walk.py` (the OLD-mover guards re-baselined: the fallback without its redo is at 15.1 / 14.9 / 6.4 thwarted moves per 100 moves, limits 17 / 17 / 9; the OpenCE guards unchanged), `tests/test_device_controls.py`, `tests/test_actor_mover.py` (glue source checks, RAM accounting).

**Open.** (1) SH4 timing and the first boot: walk a30 / b30 / a10 (stairs, the cryo rim, ramps), jump, crouch under the half gate, board and leave a Warthog, walk onto the extended bridge, watch `MOVE`. (2) Speeds and acceleration are the port's: the user has not ruled on OpenCE's 2.25 wu/s and 0.32 / 30 acceleration; the slope scales are OpenCE's and ARE a change of feel on slopes over 20 degrees (a one-line switch if unwanted: set the player row's two scales to 1.0 in `amove_player_step`). (3) Door panels, scenery and other bipeds are still post clips, not features of the move (stage 6); the prop lip step (above) is the invention that goes with that and goes with it. (5) The prop lip step is the only remaining step-up: the lead decides whether the a30 pod start is worth it until stage 6. (4) The crouch ceiling check could use `BIPMOVE_OUT_CANNOT_STAND` (OpenCE :3044) instead of the extra sweep.

### 2026-10-23 player ladder aim

**Confirmed OpenCE behavior.** `units/bipeds.c:biped_update_moving` :3560 obtains `physics.aiming` from `unit_get_aiming_vector`; `biped_update_physics` :2503-2534 projects that full aim vector onto a vertical support surface. A non-`climbs_anything` Chief may therefore climb a **climbable** ladder only while looking up and moving forward. The cyborg tag is `uses_player_physics` (`0x202`), not `climbs_anything`.

**Port fix.** `level.c` now passes the full `fwd_axis` to `amove_player_step_aim`; its horizontal `heading` still exclusively makes ordinary walk / strafe. `actor_mover.c` gives the vector to `bipmove_update_physics`, with a yaw-only wrapper for old host harness callers. No Dreamcast adaptation; this restores the OpenCE input distinction. Test: `tests/test_actor_mover.py` source contract plus its real-BSP mover run.

## K2-C1: the airborne player no longer climbs a steep face (reviewer finding, HIGH)

**Finding.** `amove_player_step` gives the mover `airborne_acceleration_maximum = BIPMOVE_REAL_MAX` (the port's instant air control). In the airborne branch of `biped_update_physics` (bipeds.c:2410, `bipmove_update_physics` "AIRBORNE") the desired velocity then REPLACES the horizontal velocity every frame. Against a face steeper than the walkable limit (`minimum_normal_k` 0.7071, the support rule fails: airborne) `collision_move_pill` clips that velocity along the face and the clipped vertical part is kept, so the body rose by about v * tan(slope) with no cap. Repros (player, 1.6 wu/s, 30 fps, 4 s = 120 frames): b30b feet (-13.8, -16.6, -79.141) heading 0 rose 11.89 wu; a30_b (-453.0, 39.4, 63.639) heading 315 rose 13.27 wu (60 fps: 15.81; 15 fps: 4.34 / 8.71). The old slide gained about 0.4 wu/s on the same walks: item (8) of the K2 list said "as the old slide did"; the real rate was about 10x. OpenCE does not have the problem because its player air acceleration is 0.035 / 30 per tick (the velocity of the take off is kept and clipped, it is not re-imposed).

**Fix (not OpenCE: the guard belongs to the port's air control).** `amove_player_step` (src/actor_mover.c): while the body STARTS the step airborne, a mover step that hits a face with `0 < n.z < minimum_normal_k` while the desired step pushes into its horizontal direction (`want . n_xy < 0`) is redone from the saved state (`bipmove_actor_t`, origin) with `want -= (want . n_xy / |n_xy|^2) n_xy`, i.e. the part that pushes into the face is dropped and the rest runs along the face's contour line, which a clip cannot lift (`want . n = 0` as `want.z = 0`). At most `AMOVE_WALL_REDOS` (2) redos per step (the second for the next face of a crease). A ceiling or an overhang (`n.z <= 0`) cannot lift a clipped velocity and keeps the full air control. Cost: nothing on the ground or in free air; one or two extra `bipmove_actor_step` calls on a frame that is airborne, touches such a face and presses into it (counted in `amove_frame_t.wall_redos`, not on the overlay). SH4ZAM for the facing frame (`shz_vec2_dot2`) and `shz_divf`; no other math.

**Dreamcast reason and difference.** The instant air control is the port's velocity model, kept on purpose (the user has not ruled on OpenCE's speeds and accelerations; changing the jump steering would change how the game feels). The guard is the smallest change that removes the one hole that model opens; it is not a Dreamcast limit, it is the price of keeping the port's air control. The difference left: a body in the air cannot push INTO a steep up-facing face (OpenCE would clip the kept velocity along it, rising a little and falling back); it can still move along and away from it, and walking up a slope under 45 degrees, stairs and ramps on the ground are untouched.

**Measured (rv3/psw4.c, the reviewer's sweep style: 67 BSPs x 500 legal starts x 8 headings x 3 wu = 268,000 walks per run, 1.6 wu/s).**

| run | walks with an airborne episode rising > 2 wu | walks that rise > 0.5 wu while the old fallback slide gains < 0.2 wu |
|---|---|---|
| before, 30 fps | 2,518 (the reviewer counted 2,670; same sweep, my harness settles the start the same way) | 4,203 |
| after, 30 fps | **0** | 427 |
| before, 15 fps | 1,455 | 1,776 |
| after, 15 fps | **0** | 440 |
| after, crouched 0.88 wu/s, 30 fps | 0 | 468 |

The highest airborne episode rise over all 268,000 walks after the fix is 0.212 wu (before: 5.83 wu), below the jump apex of 0.3 wu. The 427 that remain are ground climbs (stairs, curbs, ramps up: the OpenCE mover climbs where the old slide could not; the old step-up is gone), not the air climb. Hard blocks (walks that make less than half of what the best mover makes, best >= 2.5 wu): 86 -> 154 of 268,000 (0.032% -> 0.057%). The 68 added are creases of two steep faces, which the body used to leave by climbing (a10a (-58.6, 0.0, 0.002) heading 45: climbed 0.7 wu and walked on 2.0 wu, now it holds at the crease and bounces, 0.62 wu); turning away or walking along either face works. The reviewer's variant (take the air control out of the wall by using OpenCE's `airborne_acceleration_maximum = 0.035 / 30 * (dt * 30)`) removes the climb equally (0 and 425) but changes the jump steering: holding the facing in the air carries 0.79 / 0.41 / 0.27 / 0.21 / 0.13 wu over the flight at 60 / 30 / 20 / 15 / 10 fps instead of 1.39 / 1.39 / 1.36 / 1.39 / 1.28 (a turn in the air and a release change the same way), and `actor_mover_test --world` fails its walk-speed check (1.42 wu/s: the first airborne frames of a walk lose their speed) and the new air-speed check. It was measured and rejected.

**Unchanged (measured, jump.c style: 40 flat open spots in b30a, fps 60 / 30 / 20 / 15 / 10).** Jump apex 0.2947 / 0.2831 / 0.2720 / 0.2613 / 0.2400 wu, flight 0.867 / 0.867 / 0.850 / 0.867 / 0.800 s, impact 1.373 / 1.373 / 1.320 / 1.373 / 1.160 wu/s: identical to level.c's old integrator at every rate and identical to the build without the guard; forward, strafe and release jumps carry the same distance as before (1.387 / 1.387 / 1.360 / 1.387 / 1.280 wu); `player_jump_air_speed` 1.60 wu/s at 60 / 30 / 20 / 15 fps.

**Tests.** `tests/actor_mover_test.c --wall <dcc> <dcm> x y z heading` (python: `WallClimbTests` in tests/test_actor_mover.py): both repros walk 4 s into the face at 60 / 30 / 15 fps and must rise under 0.05 wu at 30 fps (120 frames; 0.1 at the others), with the guard fired at 30 fps (b30b 0.013 wu, 77 redos; a30_b 0.006 wu, 103 redos; the build without the guard fails with 11.9 / 13.3 wu). `--world` gained the air-speed check (a jump holding the facing covers 1.5 to 1.65 wu/s at 60 / 30 / 20 / 15 fps and logs no wall redo on open ground) next to the unchanged apex, fall and walk checks. `test_actor_mover`, `test_pod_start`, `test_ai_walk`, `test_bipmove`: 77 tests OK (1 skipped: the mutation run needs `BIPMOVE_MUTATE=1`).

## 2026-10-21 Chrome matcap reflections replace the sheen [D] (dev image, boot pending)

**Why.** The user: the BASIC / MEDIUM wall and vehicle reflection (the per vertex offset colour sheen) "looks stupid"; wanted the N64 style metal
that moves with the camera, on the surfaces OpenCE makes reflective, below FULL, accepting a fake for the Dreamcast's VRAM and CPU.

**OpenCE (what decides "metal", unchanged).** rasterizer_xbox_environment.c:2802-2804 `_rasterizer_environment_reflection_draw`: a senv reflects when
its perpendicular or parallel brightness is above 0 and it has a cube map (the port's `world_env` rows). rasterizer_xbox_models.c:2046: a soso reflects
when it has a cube map and `reflection_fraction` (:1748-1761, falloff / cutoff) is above 0; tints x lighting reflection tint (:2082-2127); multipurpose
RED masks it (pixel shader :951-960; the port's vertex pad byte). OpenCE has no other "metal" flag in render code (`material_type` is physics / sound only).

**Departure.** OpenCE looks the world reflection up in the cube per pixel. BASIC / MEDIUM now draw one shared 64x64 grey chrome picture
(`src/matcap.c`, 8 KB VRAM, made at first use, forgotten on PVR re-init) as an additive GEQUAL pass, uv from the VIEW space reflection
(`matcap_vertex`: the OpenGL sphere map, R straight back at the camera is the centre), colour = OpenCE's tints and Fresnel (`env_shade`) x the
reflection map's 32 px RAM copy (mean; wall MEDIUM: the map at the reflected world direction) x `MATCAP_GAIN` 2. The PVR has one texture per
polygon, so the picture needs a second pass; the offset colour sheen had none. Removed: `sheen_setup/compute/chunk`, the 64 KB sheen pool,
`xf_oargb`, `emit_off`, `sheen_part`, `draw_ctx.eye`, the `prim_world` offset bit.

- Walls: `draw_world_reflections` walks the FULL pass's chunks with `world_env_mode 2` (`xform_world_matcap_chunk`: the base pass's exact transform,
  so GEQUAL lands as FULL's does). Budget per frame: BASIC 3000, MEDIUM 6000 transformed vertices; a cut moves `matcap_cap` in to that chunk (the
  30% fade hides it) and lets it back out by 10% a frame while under 80% used. A triangle dark at all three corners (`OUT_DARK`) is not sent.
  Unfogged layer: scaled by 1 - fog density at the chunk's distance.
- Models: `draw_matcap_part` / `matcap_vertices` (env_mode 3) on the enemy's SHEEN records (ARMOUR MEDIUM / FULL) and the ridden vehicle at VEHICLE
  BASIC, near mesh only, at most 4000 vertices a frame, keeping FX_VERTEX_RESERVE. The translucent pass now admits a near enemy inside its shader's
  reflection fraction (`placement_matcap`), and copies the opaque pass's pose (`matcap_skin`, 8 slots, 24.6 KB BSS) instead of posing it again.
- REFLECTION DISTANCE x scope zoom (`reflection_zoom`: focal / 457, the player's own zoomed view only) for walls (FULL too) and vehicle MEDIUM.
- Presets: Balanced walls BASIC -> MEDIUM, so Performance (BASIC, 3000) is the cheaper tier. HALOCFG v16 migrates a saved Balanced.

**Cost to expect.** Old wall sheen: about 0 while standing (cached). Now: about the FULL pass's per vertex cost (one transform, one normal, two
fsrra, MEDIUM a bilinear lookup) for up to 3000 / 6000 vertices, plus the TA submit; enemies one more transform of the near mesh each.

**Boot checklist (user).** Performance and Balanced, a10 / a30 / b30: chrome on metal walls inside 6 wu, sliding as you turn, fading 4.2-6 wu, no
z-fighting or stripes; sniper zoom brings it out further. Elites inside 10-12 wu: chrome on the armour only. Ridden Warthog at VEHICLE BASIC: chrome
on its metal. VERBOSE `refl X.X (mc W wall O obj)`: W <= 3000 (Performance) / 6000 (Balanced); compare frame ms with the last boot. If too slow,
lower `MATCAP_BUDGET_BASIC` / `_MEDIUM` (src/matcap.h). If the chrome swims at a corridor's vanishing point, the orthographic mapping
(u = .5 + .5 R.x / L) is the one-line fallback in `matcap_vertex`.

**Boot 2026-10-21 (user).** "Big improvements. Even Basic reflections look good." Presets changed on the user's ruling: Balanced walls and
vehicles BASIC (3000 wall vertices), Performance walls and vehicles OFF (armour BASIC: the Chief's base visor, no enemy chrome). HALOCFG v17
migrates a saved Performance (BASIC / BASIC -> OFF / OFF) and a v16 Balanced (MEDIUM walls -> BASIC). No frame numbers reported yet.

## K2-C2 (stage 6 for scenery): placed props are FEATURES of `collision_move_pill`; the prop lip step and the actors' prop post clip are DELETED (host only, dev image boot pending)

The last step-up invention (`AMOVE_PROP_LIP`, the old `COLL_STEP` redo kept for props) is gone, and with it the cause that needed it: scenery collision is now part of the SAME `collision_move_pill` pass as the structure, for the player and for the actors. Reviewer findings fixed here (K2 review B): the lip step fired in 61% of prop contacts and trapped the player (a10b (-31.111, -7.110) heading 45, `h oxy tank`: lifted 0.138 wu in one frame, ceiling + on_floor, frozen); actors on props were blocked 1.5-9x more than the old mover (single-plane post clip in `bip_step` / `bip_probe`).

**OpenCE trace (CONFIRMED by source read, <OpenCE checkout>/source).** `physics/collisions.c collision_get_features_in_sphere` :870-960: `radius += 0.0625`, the structure's `collision_bsp_get_features_in_sphere` first, then for every cluster the sphere's leaves reach, every collideable object (`object_get_features_in_sphere` :1778-1900) whose bounding sphere the query sphere meets (`object_index != ignore_object_index`, not `_object_invisible_bit`, not `_object_no_collisions_bit`, not a dead biped), and for scenery / machine / control / vehicle (without vehicle physics) `collision_model_instance_new` + `collision_models.c collision_model_get_features_in_sphere` :295-380: per coll node with a valid region and a bsp, `matrix4x3_inverse(node matrix)`, the centre through it, `scaled_radius = inverted.scale * radius`, `collision_bsp_test_sphere(bsp, 0, 0, ...)` (no breakable flags), then `collision_bsp_get_features_in_sphere(bsp, &result, matrix, height, width, object_index, features)` :473: vertices, edges, surfaces, each built from points ALREADY transformed (`collision_features_from_vertex` :263 / `_edge` :321 / `_surface` :429 with the matrix: `matrix4x3_transform_point` / `_vector` / `_plane`; an object's feature has `surface_index NONE`). The one list (256 per kind, `collision_features_new`) is resolved by `collision_move_pill` :1553 / `collision_move_point` :1273 in one pass; `collision_fix_pill` :986 and the cannot-stand test (`bipeds.c` :3044) use the same gather with `_collision_test_for_bipeds_*_flags` (0x20C3A0: structure, objects, bipeds, vehicles, scenery, machines).

**What runs now.**
- Exporter (`tools/assets/convert_object_collision.py`, `collision_parts.py`, `collision_features.py build_model(bsp, objects=True)`): next to `objcoll.pak` (byte for byte unchanged) every map with scenery collision gets `campaign/objfeat.pak` (`DCOF` v1: one `DCMF` v2 per part, in the pak's part order; no biped / climb / neighbour rows; the part's bsp3d nodes and planes stay in its DCCB v3 blob). Staged by `build_a10.py` / `build_map.py` (whitelists). Sizes (all ten maps, from the tags): a10 18,856 B (14 parts), a30 18,296 (14), a50 42,472 (26), b30 19,520 (23), b40 24,772 (22), c10 25,312 (20), c20 16,912 (5), c40 20,308 (17), d20 44,876 (26), d40 16,660 (10). docs/archive/reference/ASSETS.md "Object collision features".
- Runtime: `bipmove.c get_features` appends the object features after the structure's (`bipmove_set_objects`, provider `objcoll.c objcoll_gather`: the instance grid of `objcoll_trace`, the instance's box vs the sphere, hidden / absent instances and the ignored object skipped, the placement's translation + rotation + uniform scale composed with each part's `to_node` into OpenCE's node matrix and its inverse). `append_part` is `collision_model_get_features_in_sphere` + `collision_bsp_get_features_in_sphere` with a matrix: the part's own sphere query in part space (radius / scale), vertices -> `from_point`, feature edges -> `from_line`, surfaces -> prisms from the transformed polygon and plane (projection axis, ceiling lowering and cylinders in WORLD space). The same list serves `collision_move_pill`, `bipmove_test_point` (placement repair, `pill_repair`), `bipmove_fix_pill` (+ `bipmove_objects_point_solid` for `collision_test_point`'s object part) and the cannot-stand test. `bipmove_set_ignore_object` is OpenCE's `ignore_object_index` (default none: nothing is carried yet). SH4ZAM everywhere (`shz_vec4_dot` rows for the matrices, `shz_vec3_dot`, `shz_invf`); the 3x3 composition has no SH4ZAM equivalent worth a matrix load for one call per instance and is written with `shz_vec3_dot`.
- RAM: `bipmove_bsp_t` no longer holds its decode caches (288 B instead of 36,112): the cache is a separate `bipmove_cache_t` (one allocation, slot counts a power of two; BSP: 64 surface / 32 leaf slots = 37,152 B) with an `owner` per slot, so ALL parts of a map share ONE cache of 32 / 16 slots (18,592 B; 14-26 parts with their own would be 0.5-0.9 MB). Per map the features cost pak + 288 B a part + 18,592 B: a10 41.5 KB, a30 40.9 KB, a50 68.5 KB, b30 44.7 KB (+ per loaded BSP: struct 37,440 B incl. cache instead of 36,112, scratch 77,332 B instead of 76,820 = +1.8 KB): inside the 100 KB allowed. The cache size was chosen on the walks below (see "Cache"). `build_a10.MOVER_*`, `object_mover_bytes`, `campaign_floor` count it (`object_bytes`).
- `level.c`: `player_clip` and `bip_world_clip` sweep the DOOR PANELS only (machines are not features yet; measured fine, below); the objcoll post clips, `*is_prop`, `amove_clip_t.lip_step`, `AMOVE_PROP_LIP` and the prop part of `amove_player_clip` are deleted. `objcoll_load_features` loads `objfeat.pak` after `objcoll.pak`; a map whose `objcoll.pak` has parts but no usable `objfeat.pak` DECLINES the mover (one printf line, the old mover, which still has `objcoll_trace`). `objcoll_trace` itself stays for rays, projectiles, sight, the fallback mover and clearance traces.

**Verified (all host).** `tests/objfeat_test.c` (python `tests/test_object_features.py`): random placements (yaw / pitch / roll, scale 1 and 1.3) of every model of a10, a30, a50, b30, 1,664,000 random pill points (8,000 per model and placement variant) (widths 0.12 / 0.2 / 0.3, heights 0 and 0.2-0.5) against a double precision polygon oracle that never builds a feature list (the matrices the test makes itself from `to_node` and the placement; slab per polygon with the table plane, cylinder per marked edge, the two vertical prisms of an edge, sphere + vertical cylinder per vertex): 0 disagree beyond 2 mm; samples that fill a 256 entry feature list (150 of them) are skipped, the engine drops there what the oracle sees, as OpenCE does. The oracle first disagreed on the vertex's vertical cylinder, the plane through `R A^T n` (A^T, not A) and float noise at 6000 wu: all three were the oracle's or the test's, not the engine's (the instances stand at z 800 now, float ulp 6e-5).

**Walk sweeps** (`scratchpad/c2/objwalk2.c`, the reviewer's `objs/objwalk.c` with the movers re-wired: starts on a 0.2 wu lattice around every scenery instance, floor-dropped, legal for the player and the marine sphere, free of props, 8 headings, 3 wu at 1.6 wu/s, dt 1/30; a "hard block" = a walk where the best of the three movers makes at least 2.5 wu and this one stops under half of it; OLD = HEAD (the redo step-up + ring sampled props + `device_step`), DEL = the fallback now, NEW = `amove_player_step` + `amove_player_clip` (doors only) with the props as features; actors = the marine row, HEAD `actor_move` vs `amove_step` + doors; 12 BSPs a10a-g, x10hangar, a30_a/b, b30a/b, every start the lattice gives, no cap):

| | walks | hard blocks OLD | DEL | NEW | actor walks | actor blocked OLD | NEW |
|---|---|---|---|---|---|---|---|
| all 12 | 258,318 | 14,749 (5.71%) | 16,201 (6.27%) | **2,741 (1.06%)** | 147,300 | 23,347 (15.85%) | **1,748 (1.19%)** |

Per BSP NEW <= OLD everywhere (a10b is the closest: 122 vs 129; a30_a 670 vs 5,469, a30_b 883 vs 5,304, b30a 730 vs 2,442, x10hangar 87 vs 211, a10g 93 vs 395); actors on props are blocked 2.8x (a10d 61 vs 172) to 122x (b30b 1 vs 122) less than the old mover (reviewer: 1.5-9x MORE with the post clip). The reviewer's reference (2.05% of 81,304 legal-start walks for OLD HEAD) is met: 1.06%. Doors, open pose, a10a-g + b30b, cap 2,000 starts: OLD 46-450 hard blocks per BSP, NEW 0-29 (a10g 29, a10f 13): no regression from the doors staying a post clip. a30 start pod (`tests/test_pod_start.py` + `pod_start_test.c`, now the player on the mover with the pod as features, NO clip and NO lip), 8 wu walks from the start: 7.86 wu at 90 degrees (the start's own heading is 94.8), 7.63 at 112.5, 6.51 at 67.5, 6.18 at 135; the twelve other headings 0.13-0.17 (the hull); without scenery 7.66-7.99 everywhere. The a30 extended bridge (`tests/bridge_test.c`, new mover check): crosses the deck at 30 / 15 / 60 fps (end x +35.9), 0 airborne frames, deck z 2.020-2.022.

The a10b repro (-31.111, -7.110) heading 45: the start is INSIDE the tank (the old pill test did not know props); `pill_repair` (OpenCE `collision_fix_pill`, now with the object features) moves it 0.4 wu west, no frame lifts the body (dz <= 0.004), it walks 0.5 wu and stops pinned in the concave pocket between the tank and the wall (a crease of two features, `bipmove_move_pill` hits n(-0.57, -0.81, 0.15) at t 0 and n(-1, 0.04, 0) at t 0.0001, both objects), and turning round frees it (the walk with `TRACE_TURN=40` leaves at frame 52). That is OpenCE's own answer for this geometry, not a freeze above the floor.

**Cost** (host x86-64, `clock()`, b30a prop-dense walks: every start is within 0.05 wu of a prop; a normal frame is far from any): one `walk_bip` frame (mover + the door clip) 1.54 us without the object features, 4.46 us with them (x2.9; the pill queries 1-4 parts of 2-90 surfaces each and builds their features for the query). SH4 NOT timed; the cost exists only inside a prop's bounds + the pill's reach (the grid answers an empty cell with a few loads). Read the VERBOSE `MOVE ... us` at the first boot near rocks / crates.

**Cache** (block decodes of the whole mover per run, a30_a, 600 starts, 188,007 mover calls; object cache slots surface / leaf): 64 / 32 = 229,560 surface + 207,552 leaf block decodes over 188,007 mover calls; 32 / 16 (shipped) 242,221 + 390,008; 16 / 8 340,248 + 718,287; 8 / 4 952,022 + 1,184,517. Walks identical in all four (the cache changes time, not results).

**Departures from OpenCE (Dreamcast reasons; everything else above is OpenCE's).** (1) The gather: OpenCE walks the clusters of the leaves the sphere reaches (`collision_cluster_index_from_leaf`, `cluster_get_first_collideable_object`) and tests each object's bounding SPHERE; the port has no object cluster lists and uses the 4 wu grid of `objcoll.c` and the instance's world box (tight on the collision vertices, so it never misses a part the sphere reaches). Same set, found differently. (2) Permutation 0 only (docs/archive/reference/ASSETS.md). (3) STATIC objects only: the placement matrix at rest, as drawn (`objcoll.pak` has always been baked that way; machines / door panels move and stay post clips). (4) The 'not automatic' scenery rows stay non-solid (no `object_create`). (5) `lift_out_of_solid` (actors spawned inside solid) tested the structure only until K2-C4; it and `pill_repair` (the player) now test the structure AND the props' solid. (6) A map whose `objfeat.pak` is missing / stale runs the OLD mover (the declined-mover path) instead of a mover that walks through props. (7) The 256 per kind caps and the 256 ring edges per query are OpenCE's, applied to the combined list.

**Still NOT OpenCE after K2-C2 (honest list; the review asked for it).** (a) Door panels and every other machine: still `devices_trace` post clips with the ring sampled sweep (2 spheres of the pill), single clip + one slide leg for actors (4 plane `clip_walk` for the player); measured fine on the open doors (above) but they are not features of the move; stage 6b (the machines' coll tags with their animated node matrices as features) is the work left. (b) Other bipeds and vehicles as obstacles (OpenCE adds a biped's pill as a sphere + cylinder feature). (c) `slide()`'s ring / flank retry / push rules and the objcoll ring sweeps of `world_trace` / `coll_trace_body*`: used by projectiles, rays, the fallback mover, the crouch stand-up check, placement drops. (d) The player's velocity model (speeds, instant acceleration, jump 1.4 wu/s, gravity 3.2, one call per rendered frame, the wall redo guard K2-C1). (e) `AMOVE_PROBE_DROP` / `AMOVE_PROBE_STEP` chunks for the steering probe, `AMOVE_LIFT_MAX`. (f) The fallback mover has no step-up at all and no features: with no `.dcm`, a stale one or RAM short, the a30 start pod exit stops at 1.76 of 8 wu (the rim is only a feature of the OpenCE mover) and the extended bridge deck stops it at x +9.35 (K2 review B, low): make the a30 `.dcm` a build requirement or accept it. (g) Hit objects are not reported (`bipmove_hit_t` has no object index: no standing-on-object bookkeeping, nothing rides a platform).

**Superseded by this entry.** The K2 paragraph "ONE STEP-UP IS STILL THERE, for placed scenery only", item (3) and (5) of K2 "Open", and the K2 sentence that the pod "needs" the lip step: the pod exit passes with the prop as features and no step. `docs/archive/campaign/CAMPAIGN_RUNTIME.md` "Placed SCENERY is different" is rewritten. `bipmove.h`'s "Not modelled: scenery" is now "Objects".

**Tests.** `tests/objfeat_test.c` / `test_object_features.py` (11 tests: pak round trip, objcoll.pak unchanged, node_parts, per map sizes, the differential, glue source checks), `tests/pod_start_test.c` (features, no clip), `tests/bridge_test.c` (the player on the mover over the deck), `tests/actor_mover_test.c` (clip cases are door panels only: a 0.05 wu panel wall holds), `tests/test_actor_mover.py` (RAM constants: struct + cache, scratch, part, object cache; `object_mover_bytes`), `tests/test_device_controls.py`, `tests/test_object_collision.py` (links `bipmove.c`), `tests/test_campaign_integration.py` (stub).

**Open.** (1) SH4 timing and the first boot near props: crates, rocks, the a30 pod, the a10 oxy tanks. (2) The asset floors (`campaign_floor`, now counting `object_bytes`): the object features add 41-69 KB a map (a30_b 9.82, a50_hangar 10.55 -> 10.62, b30a 10.78 MiB; b40 has no `objcoll.pak` built yet, b40_a 10.82) **[these floors are superseded by the K2-C3 table (`campaign_floor.py` today: a30_b 9.67, a50_hangar 10.57, b30a 10.28, b40_a 10.72, a10b 10.24 MiB)]**; the tripwire is 11.0 MiB (raised by other work on 2026-10-21), so all are under it (K2-C3: 0.28 MiB left on b40_a). (3) Door panels as features (stage 6b). (4) `bipmove_hit_t.object` if platforms are ever wanted.

## 2026-10-21 Props: Halo's own meshes, four hand cuts, the list in docs/archive/graphics/PROP_REDUCTIONS.md (assets only, dev image boot pending)

User ruling: halo-64's machine decimation of props "looks awful" (a10 oxy tank), the reduced versions of the huge ones are the Dreamcast's maximum.
- **OpenCE trace (confirmed).** `models/models.c:999` draws a model only while `level_of_detail_pixels >= detail_cutoff_pixels[0]`; `:1046-1051` then walks the
  five slots by pixels. A model with one geometry in every slot (the oxy tank: tag 149, geometry 0, 335 triangles / 482 vertices) is therefore drawn whole at every size until
  the cutoff culls it. Dreamcast cull, reach and vertex budget (`level.c`, `impostor.c`) are unchanged.
- **What was wrong.** `convert_models.convert` gave every non-group model `DEFAULT_BUDGET` 800 near and `far_ratio = max(.., ratio * FAR_SHARE)` with ratio 1 for a small model, so the far copy was
  25% of the only geometry: the tank's far part was 90 triangles of shards (Blender comparison, top view). 301 of the 341 props in the ten built maps are single-LOD.
- **Change.** `PROP_MODELS` (scen mach ctrl lifi plac ssce, never also bipd vehi weap eqip garb proj; filled in `main`) get `budget = None`: near = best geometry, far = Halo's lowest
  slot, both whole, one stored copy when they are the same geometry. `PROP_MAX_TRIANGLES` 3000: a prop above it needs a hand cut or `prop_census` stops the build (the
  census is printed per map; `stats["prop_lod"]` lands in `models.json`). `hand_cut`: the a10 / a30 / b30 `vehicles\lifepod` keeps `FAR_ONLY` but its hand cut replaces that machine pass.
- **Dreamcast departure (the only one).** Four models are too heavy for the SH4 (the lifepods and the b30 hologram display were measured fps destroyers):
  `vehicles\lifepod` 7486 -> 2622, `lifepod_crashed` 6954 -> 2089, `holo control room display` 2720 -> 852, `pelican_crashed` 4277 -> 2744. Made with
  `tools/assets/blender_decimate_prop.py` (Blender collapse per part, interiors seen through glass cut hardest, hulls kept; the Pelican hull at 0.28 put a black patch on its roof, 0.65 is clean;
  the lifepod device hull smeared at 0.5 and 0.7 so it stays whole). The reduced mesh is the highest detail there is: no full-size tier. Remaining difference from OpenCE: those four meshes only.
  The list, ratios and the models left whole between 1500 and 3000 triangles: [docs/archive/graphics/PROP_REDUCTIONS.md](archive/graphics/PROP_REDUCTIONS.md). Keep it current.
- **Cost, not measured.** If every prop of a map were drawn in its far version the triangles go up about 4x (a10 42k -> 187k, a30 52k -> 212k; worst case, not a frame): the far path no
  longer saves vertices for single-LOD props. OBJECT DISTANCE (24 / 36 / 55 wu), the pixel cutoff and the object vertex budget still bound it.
- **Boot checklist** (numbered image `out/halo-dce-v<M.m.p>-b<N>.cdi`, user boots): a10 start + hangar (oxy tanks, doors, the lifepod), a30 trees and boulders on Performance and Balanced, b30 control room display room, c10 crashed Pelican;
  VERBOSE tris and HOT rows against the earlier entries; any prop that shows up gets its row in docs/archive/graphics/PROP_REDUCTIONS.md.

## K2-C3: stand-up gate, door pose, deck test, the mover as a disc requirement, a derived heap reserve, AI on props, review lows (host only, dev image boot pending)

The debts of the K2 review B, after K2-C1 (wall climb) and K2-C2 (scenery as features). Nothing here was booted; SH4 never ran any of it. Files: `src/bipmove.c/.h` (`bipmove_cannot_stand`), `src/actor_mover.c/.h`, `src/level.c`, `tools/assets/mover_files.py` (new), `tools/assets/build_map.py`, `tools/assets/build_a10.py` (one `require` call each), `tests/actor_mover_test.c`, `tests/door_open_walk_test.c`, `tests/bridge_test.c`, `tests/ai_walk_test.c`, `tests/test_*.py`.

**1. Stand-up gate = OpenCE's cannot-stand test (review B[0], low).**
*OpenCE (CONFIRMED, `<OpenCE checkout>/source`).* `units/bipeds.c:3956-3960` builds `in_flags`: crouched whenever `biped.crouch != 0`, trying-to-stand when the animation is not crouching. `:3044-3087` (end of `biped_update_physics`): for a player pill (not pill-centred, not spherical) that is crouched and trying to stand, `collision_get_features_in_sphere` of a sphere of half the standing height around the middle of the standing pill (width = the collision radius), then `collision_features_test_vector` of the lower sphere centre along `standing height - 2 radius` upward; a hit sets `_biped_physics_out_cannot_stand_bit`. `:4038` (after the physics): `if (!animation->crouching && cannot_stand) animation->crouching = TRUE`, so the next tick's crouch blend (`:3925-3955`) turns back DOWN; `:4061` `biped_update_jumping` is skipped while it cannot stand.
*Before.* `level.c` held the stand-up with `world_trace(head from -> to, COLL_RADIUS)`, a ring-sampled sphere trace of the HEAD sphere only (the lower part of the path was never tested): the reviewer measured 9,156 floor positions where the crouched pill fits but the standing one does not (67 BSPs) and the old gate let 1,440 (15.7%) stand with the pill more than 3 mm inside a feature (nobody got stuck: 0 of 1,440 in 7 or more of 8 headings).
*Now.* `bipmove_cannot_stand` is lines `:3052-3087` as a function; `bipmove_update_physics` calls it for `BIPMOVE_OUT_CANNOT_STAND` (one implementation, `tests/test_actor_mover.py` StandUpTests checks that) and `amove_player_cannot_stand(feet)` exposes it to the crouch block of `level.c`: while the player is not holding the crouch (`want_crouch == 0`) and `player_head < COLL_HEAD`, a blocked answer sets `want_crouch = 1` for that frame (OpenCE `:4038`: the blend turns down); a free answer lets the unchanged port blend grow. The test sees the structure AND the placed scenery (the same feature list as the move). The fallback mover (`!amove_on()`) keeps the old head trace.
*Differences that stay (no Dreamcast reason, port structure).* The port's crouch is a latch (button) plus its own blend (`COLL_CROUCH_TIME`, 0.2 s) and the test runs once per rendered frame at the position the last frame left (OpenCE: after the move, every 30 Hz tick, on the pill of that tick).
*Verified.* `tests/actor_mover_test.c stand_tests` (default mode, a10a): a 0.25 wu lattice at two floor levels (z 0.011 and 3.0, 40 wu around the room): 4,616 floor spots whose crouched pill is free, 139 cannot stand, 4,477 can; an independent query (the lower sphere moved straight up the standing height with `bipmove_move_pill`, a hit = blocked) differs at 0 of them. The lattice must contain both answers (>50 blocked, >500 free).

**2. `tests/door_open_walk_test.c`: the real pose (review B[1] medium, B[2] low).** The first version lifted every panel node 3 wu (`l = open && (nodes == 1 || node != 0) ? 3 : 0`), so "26 models, 788,832 sweeps, 0 blocked" (this file's K2 "Door lips: measured" paragraph, `docs/archive/campaign/CAMPAIGN_RUNTIME.md`) was true by construction: the 4 single-node models lost all geometry, the others kept only the frame, and 636,008 of the sweeps were the a30 torpedo bridge (a floor machine). Now every node of every baked model is kept and posed with `level.c pose_device` / `devices_refresh_poses`'s path (`tests/bridge_test.c pose()`): models.pak + anims.pak, the baked `device position` clip at frame `position * (frames - 1)` (closed 0, open 1, part-open 0.25 / 0.5 / 0.75), the rig skin, `devices_box_pose`. It walks the body 0.3 wu in 8 headings from a 0.1 wu lattice (`blocked` counts a start that is free and whose walk is stopped: a panel standing beside the opening is a wall and counts) AND walks each door's own axis (+x / -x, 2 wu plus the model length) on 0.05 wu lines across the width the panels cover when closed: `passes` = lines that get through, `lip` = lines that do not but do when the whole body is raised 0.12 wu (what the deleted `device_step` rescued: a threshold edge lower than its raise). A model without a device position clip cannot be posed: it is counted `unposed` and listed, never passed. The a30 bridge is its own line.

| map (posed / unposed models) | closed sweeps blocked | open sweeps blocked of tried | closed axis lines through | open axis lines through | open lip lines |
|---|---|---|---|---|---|
| a10 (9 / 2) | 4,195 | 4,412 of 49,447 | 0 of 470 | 248 of 470 | 12 |
| d40 (8 / 2) | 3,794 | 3,849 of 44,112 | 0 of 418 | 236 of 418 | 14 |
| b30, b40, c10, c40 (1 / 0 each, the same model) | 850 | 1,120 of 5,876 | 0 of 48 | 26 of 48 | 0 |
| a30 (bridge only, not in the headline) | 0 of 636,008 | 0 of 636,008 | - | - | 0 |
| a50, c20, d20 | no door model | | | | |

Part-open poses (quarter / half / three-quarters, panels in motion): a10 2 / 4 / 58 lines through, lip lines 0 / 0 / 8; d40 2 / 4 / 58, 0 / 0 / 12; b30 0 / 0 / 14, 0. **Reading.** The "no lip" claim is replaced by the measurement: open, 53% of the a10 axis lines get through and 12 of the 222 that do not (2.5% of all lines, 5% of the ones that do not get through) are a threshold edge a 0.12 wu raise would clear; the rest are the panels standing beside the opening (walls, as in OpenCE where a machine coll tag is a wall too). Not measured: the 2 + 2 a10 / d40 models without a device position clip (the two a10 ones are `2251` and `2268`), doors closing on a body, panels as features (stage 6b). `tests/test_door_collision.py OpenDoorTests` holds: closed 0 lines through, open > 0 for every shut model, at least a third of the open lines through, lip lines under a tenth of the passable ones, the bridge deck blocks nothing. If a boot finds a door that stops the player at its open threshold the fix is stage 6b, not a step in `player_clip`.

**3. The a30 extended bridge on the PLAYER path (review B[1] low).** `tests/bridge_test.c` already crossed the deck with `amove_player_step` + `amove_player_clip` (K2-C2). Added: the body is dropped onto the baked deck at six spots (x -6, -3, -0.35, +0.35, +3, +6 of the placement: both arms and either side of the seam) with `devices_trace` as the sweep, settles (5 frames at 15 fps, more at the others, the test allows 90: `out.grounded` is 0 on the deck every frame because the BSP holds no floor there and `amove_player_clip`'s `on_floor` / `amove_player_on_floor` regrounds it, exactly as `player_walk_bip`), then 120 frames standing and 120 frames walking over the seam (4 s at 30 / 15 / 60 fps). Required: settled, 0 airborne frames, 0 grounded flips, 0 landing events after the settle, height range under 0.02 wu. Measured: range 0.00001 wu at every spot and rate, z 32.1836. **Finding (not fixed, measure zero):** the first version of the test dropped the body at x == 0.0 exactly and fell into a 0.2 wu notch (`devices_trace` between the two arm boxes: `support(0.00)` is 1.62 where `support(+-0.05)` is 1.82). Standing there, walking toward +x could not climb the 0.2 wu step back out and the clip's regrounding flickered every other frame at 60 fps (a landing footstep each time). A single float line; `bridge_test.c` avoids x == 0.0 and says why. Stage 6b (machines as features) removes it.

**4. A shipped disc cannot lack the mover (review B[0] low, B[1] low).** Measured by the reviewers: the fallback mover (no `.dcm`, a stale one, a short heap) has no step-up and no edge climb, so on a30 it stops the start pod exit at 1.76 of 8 wu (the rim is only a feature of the OpenCE mover) and stops on the extended bridge at x +9.35 (the deck / ledge lip at the east end) at 30, 15 and 60 fps; its sweep hard blocks are 1.66% against 0.032% for the new mover. That is a softlock on the story-critical start, so:
- `tools/assets/mover_files.py` (`problems`, `require`, a CLI): for every `.dcc` of a map the `.dcm` must exist, be a DCMF v2 of the right size, built for that `.dcc`'s node and plane counts, and carry the exact phys layout `actor_mover.c read_rows` demands (biped rows 1-40, variants at most 64, head + player information + rows + variant pairs == the section size); a map whose `objcoll.pak` has parts needs an `objfeat.pak` with the same part count. `build_map.stage_map` calls `require` before it touches the previous staging, `build_a10.py` before it clears the disc folder: a missing or stale file raises `ValueError` (hard build failure), message lists every problem. All ten maps pass today (`python tools/assets/mover_files.py assets_build/<map>`).
- `tests/test_campaign_staging.py MoverFilesTests` (synthetic files, no retail assets): complete files pass; a missing `.dcm`, a stale node count, a stale plane count, a truncated file, an old phys layout, no biped rows, a folder without `.dcc`, a missing / mismatched `objfeat.pak` each fail; the staging functions call `require` first (source check); every built map passes (skips without assets).
- Heap guard (`amove_load` runs LAST in `load_assets`, so the heap seen is what is left after the BSP, models, animations, textures and objcoll; it declines unless the free heap covers `.dcm` + struct + decode cache + scratch + `AMOVE_RAM_RESERVE`; **the scratch only when nothing holds it yet, see the quality review fix below**). The reserve was 1 MiB, an estimate without a derivation; on maps whose game already peaked at 14.7-14.9 of 16 MB it would decline the mover (and so the pod) with room to spare. **New: 576 KiB, derived from what `level.c` allocates AFTER `load_assets`** (x86-64 sizes, the SH4's pointers are smaller): *persistent* 256 KiB allowed for `sfx_init` (index blob + slot_t + tagstate_t), `dialogue_index.bin`, `ambient.bin` + its row tables, footsteps, aivox, vehsfx and the aim / HUD tag reads: worst map a10 195,314 B (85,188 + 40,494 + 4 KB + 64 KB for the unsized tag reads); *transient* 320 KiB: the larger of a sound block's read span (`sfx_preload_block`, freed after the AICA upload; largest 211,592 B, c20 `ambl0`; one clip at most 59,584 B) and `save_build` (`save_t` 52,588 + a `gameplay_t` copy 66,516 + sort keys 6,144 + `save_reference_devices`' `devices_t` 191,256 = 316,504 B). The effects pool, vehicles and cinematic state are static (no heap). `tests/test_actor_mover.py HeapReserveTests` recomputes all of it from the built sfx indexes and the compiled structs, so growth fails there. The decline prints `OpenCE mover off (<path>): RAM short: N KB free, needs M KB incl. a 576 KB reserve - old mover` (one line per BSP load).
- **Quality review fix (2026-10-21): the 77,332 B scratch was counted twice on the story maps.** `objcoll_load_features` (campaign load) runs every objfeat part through `bipmove_part_init` -> `scratch_acquire`, so on every map with scenery collision (a10, a30, a50, b30) the one shared scratch is already on the heap when `amove_load` runs (it runs last in `load_assets`, and `amove_unload` first released the mover's own share), yet `need` added `bipmove_scratch_bytes()` again: the real requirement there was the 576 KiB reserve plus 75.5 KiB nobody would allocate. Now `bipmove_scratch_users()` (0 = not allocated) decides: `need = .dcm + 288 B struct + 37,152 B decode cache + (users ? 0 : 77,332 B) + AMOVE_RAM_RESERVE`; `amove_memory()` counts the scratch only when the mover is its sole holder (`users <= 1`). **`AMOVE_RAM_RESERVE` itself is unchanged, 576 KiB:** it never contained the scratch (persistent 256 KiB + transient 320 KiB are what `level.c` allocates AFTER `load_assets`, derived above and recomputed by `HeapReserveTests`); the double count lived in `need`, not in the reserve. Free heap the guard asks for, worst BSP of each map (KiB, x86-64 sizes, from the built `.dcm`): a10 (`a10f`) 1120.9 -> **1045.4**, a30 (`a30_b`) 1136.1 -> **1060.6**, a50 (`a50_hangar`) 1051.3 -> **975.7**, b30 (`b30a`) 1095.3 -> **1019.8**; maps with no `objfeat.pak` (b40 1047.9, c10 1017.3, c20 `c20_3` 1178.1, c40 1076.3, d20 1128.7, d40 1111.4) still pay for the scratch (the mover is its first holder), unchanged. The `campaign_floor.py` asset floors do not change (they always counted the scratch once per loaded map; no tripwire moves, b40_a stays 10.72 MiB). Tests: `tests/actor_mover_test.c ram_tests` (a heap of exactly `.dcm` + struct + cache + reserve DECLINES with no holder and LOADS once a second BSP holds the scratch; `users` goes 0 -> 1 -> 2 -> 0; `amove_memory()` equals `bipmove_memory` of the shared copy), `tests/test_actor_mover.py HeapReserveTests.test_the_scratch_is_counted_once_not_twice` (source contract). Same round, behaviour neutral: `actor_mover.c` hand written vector math moved to SH4ZAM (`shz_vec2_dot` in `free_xy` and the wall redo, `shz_vec2_magnitude_sqr` / `shz_vec3_magnitude_sqr` in the wall redo and `clip_walk`, `shz_vec2_magnitude_sqr` + `shz_sqrtf` for the probe lengths; NOT `shz_vec2_magnitude`, which is NaN at 0 because it is `fsrra(x) * x`, and a zero length probe must stay 0), header sentence corrected; stale `level.c` comments (`bip_step`, `move_body`) now say the door panel clip is the only post clip and that a short heap can still select the fallback.
- **Residual risk (state it, it is not measured).** (a) Fragmentation: `heap_probe` is total free bytes (mallinfo `fordblks` + the unclaimed sbrk heap), the `.dcm` needs one contiguous block; a NULL from the allocator declines it too. (b) The reserve is a sum of upper bounds of what the sources allocate; the aim / HUD tag reads are allowed 64 KB, not sized. (c) The VERBOSE `PEAK RAM` of the first boot decides (on the four story maps the guard is 75.5 KiB looser than before, see the fix above): if the mover is declined on a campaign BSP (`OpenCE mover off ... RAM short` in the log) that BSP plays on the fallback mover and on a30_a the player cannot leave the pod; the lever is the reserve (back toward 1 MiB would not help, it declines MORE) or the 18 KB of decode slots. If audio blocks fail to load after the mover, the transient part is too small. (d) Non-campaign maps (c10 c20 c40 d20 d40) have no runtime audit, so no floor tripwire (they are on the boot checklist in 8b, since the mover now loads in every one of their BSPs): their `.dcm` + struct + scratch (`build_a10.mover_bytes`) is c10 441 KB (`c10_exteriora`), c20 602 KB (`c20_3`), c40 500 KB (`c40_b`), d20 553 KB (`d20_hangar`), d40 535 KB (`d40b`), plus 41-69 KB of object features when their `objfeat.pak` is baked (c10 / c20 / c40 / d20 / d40 have none built yet).

*Asset floors as `python tools/assets/campaign_floor.py <map>` prints them today* (MiB, with the mover, object features and the player body; this replaces the K1 line whose a10_space 4.61, x10hangar 5.48 and b40_a3 / b1 / b2 / c2 "unchanged" numbers the tool never printed): a10a 7.79, a10b 10.24, a10c 8.09, a10d 7.88, a10e 9.25, a10f 9.47, a10g 9.63, a10_space 4.19, x10hangar 5.96; a30_a 9.58, a30_b 9.67; a50 exterior 8.37, muster 10.41, hangar 10.57, control 10.35; b30a 10.28, b30b 8.10; b40_a 10.72, b40_b 10.03, b40_c 9.26, b40_a1 6.34, b40_a2 8.19, b40_a3 3.38, b1 3.34, b2 3.92, b3 7.64, b4 7.22, b5 7.70, c1 7.60, c2 3.34. Tripwire 11.0 MiB (`test_anims_alpha_maps`): the least room is b40_a, 0.28 MiB.

**5. Actors on props in the AI harness (review B[2], B[1] list item 7).** `tests/ai_walk_test.c` takes `AI_PROPS="objcoll.pak|objfeat.pak|scenery.txt"` and loads the BSP's scenery the way `level.c` does (`objcoll_load`, `objcoll_load_features`, `objcoll_add`, `objcoll_build`, `coll_set_extra(objcoll_trace)`) before the mover loads; `tests/test_ai_walk.py AiWalkOnProps` runs a10a's legs and encounters with its 12 scenery rows. Measured (a10a, 77 legs, bip = OpenCE mover with the props as features, old = the fallback sweeping them):

| | bip bare | bip props | old props | old bare |
|---|---|---|---|---|
| walk legs arrived (of 77) | 77 | 65 | 56 | 67 |
| single-cluster walks arrived (of 60) | 60 | 58 | 49 | 50 |
| shooting marine legs arrived (of 61) | 61 | 51 | 41 | 51 |
| portal legs arrived (of 17) | 17 | 7 | 7 | 17 |
| encounter stuck ticks | 60 | 3,090 | 3,150 | 60 |
| thwarted moves per 100 (walk / fight / grunt) | 6.6 / 5.4 / 4.3 | 8.5 / 7.5 / 6.0 | 16.2 / 19.0 / 9.0 | 15.1 / 14.9 / 6.4 |
| fall kills | 0 | 0 | 0 | 0 |

**Reading.** With props the actors on the mover arrive more often than on the fallback (65 / 58 / 51 against 56 / 49 / 41) and rub less (8.5 / 7.5 against 16.2 / 19.0): the guard the test holds. But BOTH movers lose legs and stall encounters against the props (stuck ticks 60 -> 3,090 / 3,150): the port steers through portal centroids and has no prop-aware path, OpenCE's pathfinding surfaces keep units off obstacles. A NEW fact the BSP-only harness could not show; not a mover defect, and it is on the "still not OpenCE" list. The harness asserts the movers against each other and absolute floors a few legs under the measurement.

**6. Review lows fixed.**
- `pick_kind`'s GP-kind fallback took the first non-player row of the kind in tag order (a30: the pilot, radius 0; b40: Cortana, 0.03): a variant-less actor would have walked as a point. Now the first row at least `AMOVE_WALKER_RADIUS` (0.1 wu) wide, else the first row of the kind. Measured fallbacks were 0 on the shipped campaigns; `actor_mover_test` checks every map's GP-kind rows. (reviewsA[2])
- `amove_settle` stepped an airborne FLYING biped (the b30 engineer) every idle tick, against the "idle actors cost no mover time" note: flyers are skipped (`body_t.flying`). (reviewsA[2])
- `bip_world_clip` lifted the door-panel clip sphere by the radius for every row; a pill-centred row (engineer 0.3, cd_gun 0.25) has its origin AT the sphere centre (`bipeds.c:665`), so the sphere sat one radius too high. `amove_origin_lift` (0 for pill-centred rows) is used by `bip_step` and `bip_probe`. (reviewsA[2])
- A NaN / infinite step is refused: `amove_step` (the actor's delta) and `amove_player_step` (delta, fall speed; heading and dt were guarded already) treat a non-finite or beyond-world value as zero instead of writing it into the position; `amove_probe_reach` already rejected one (K1b). `tests/actor_mover_test.c nan_tests`. (zero-distance guards: `ai_body_trace_for` returns 1 under 1e-4 wu, `amove_probe_reach` returns at once under 1e-6.)
- The stale `lip_step` field, the "step up" comments (`ai_body_trace_for`, `ai.h`) and the `AMOVE_PROP_LIP` mentions were already removed by K2-C2; the remaining comment claims about the open doors in `level.c` (`move_body`, the actor mover header) now point at section 2. K1's "the player is NOT moved by it" and its 1 MiB / floors lines carry a superseded pointer in place.

**7. Documented departures that were missing (review A[2]).** (1) *Corpses never get gravity and never keep momentum*: `corpse_move` starts a fresh `biped_new` state per slide and `settle_slot_of` returns 0 for corpse slots, so a unit killed in the air or on a lip hangs where it died once its clip stops (OpenCE keeps the dead biped's velocity and airborne state and runs `biped_update_physics` every tick). Scope choice and CPU, not a Dreamcast constraint. (2) *Flying biped rows* (b30 engineer, flags 0x1d) go through the generic ground-walker glue: `movement_desired` is the port's kind-speed step with the default acceleration 0.0053 and `airborne_acceleration_maximum` 0, OpenCE uses the row's `flying_velocity`, `flying_sidestep_velocity`, `flying_acceleration` and `flying_deceleration` (`bipeds.c:3856-3887`); a flyer restarting from rest makes about 0.0053 / 0.0107 / 0.016 per tick for three ticks, under half of a 1 wu/s step, so it logs about three thwarted moves at each start. (3) *Inputs of `biped_update_moving` not fed* (`:3568-3740`): the animation's `dyaw` turn (the port turns with `turn_toward`), `movement_scale` (`_biped_random_speed_increase`, infection forms), the leaping `ground_tangential` limits (left at REAL_MAX / 0), and climbs_anything bipeds get a horizontal aiming vector (OpenCE: the unit's aim or forward). (4) *The steering probe compresses up to 0.2 wu into one physics tick* (`AMOVE_PROBE_STEP`) while a real step is about 0.033 wu: gravity and the edge-cylinder lip climb see 6x fewer, larger ticks (a short drop falls about 0.004 wu per chunk where the walker falls about 0.075 wu over the same ground), which is why the landing is decided by one downward `collision_move_pill`.

**8. Still inventions / not OpenCE after K2, K2-C1, K2-C2 and K2-C3 (the one list; order: gameplay-visible first).**
*Player.* (a) Velocity model: 1.6 wu/s (x0.55 crouched) against `bipeds.c:3765-3854` run 2.25 forward / 2.0 back / 2.0 side, sneak 0.9 / 0.65 / 0.6; instant ground AND air acceleration against 0.32 / 30 and 0.035 / 30 per tick; no stun, movement penalty or double speed. NEEDS THE USER (K2-C1 measured that OpenCE's air acceleration with the port's model wrecks jump steering). (b) Jump: an upward 1.4 wu/s set by `level.c` (the row's `jump_velocity` 0.07 per tick = 2.1 wu/s and `biped_jump` unused); gravity 3.2 against 3.2087; one mover call per RENDERED frame of `dt` (displacement `velocity * dt`, gravity `g * dt^2` by pre-adding the difference) instead of 30 Hz ticks. (c) The airborne wall-climb guard (`AMOVE_WALL_REDOS`, K2-C1): not OpenCE, the price of (a)'s instant air control. (d) The crouch: latch + the port's blend and eye offset (the gate is OpenCE's since this entry). (e) No harmful landing damage, no hard-landing freeze, no body stun for the player (`bipeds.c:804-894`). (f) The finished step is still clipped by the door panels with two spheres and `clip_walk` (4 planes, `coll_clip_to_planes`).
*Actors.* (g) The kind-speed step (`gameplay.c move_actor`) instead of the clip's `frame_info` dx, dy (`bipeds.c:3653-3702`): how much lip an actor climbs depends on it (`hardblock_places_test`: more speed does not help). (h) Not stepped while idle and grounded (no re-support, no depenetration); airborne ones get at most `AMOVE_SETTLE_MAX` (4) gravity ticks per call; flyers not at all. (i) Door panels / machines are still a single post clip + one slide leg through the mover. (j) Max-fall kill only (`:837-850`); no landing damage or freeze. (k) Corpses and flying rows: section 7. (l) A spawn inside solid is first repaired with OpenCE's `collision_fix_pill` and then, my addition, raised up to `AMOVE_LIFT_MAX` (1 wu); `lift_out_of_solid` tested the structure only until K2-C4 (now the props' solid too, like the player's `pill_repair`).
*Both.* (m) Other bipeds and vehicles are not obstacles (OpenCE adds a biped's pill as a sphere + cylinder feature, `collisions.c:900-967`); `bipmove_hit_t` carries no object index; `bipmove_set_ignore_object` is set by nothing; nothing rides a platform. (n) Scenery: permutation 0, static at rest (as drawn), found through the 4 wu grid of `objcoll.c` instead of the object cluster lists, 'not automatic' rows non-solid. (o) `slide()`'s ring / flank retry / push leniency and the objcoll ring-sampled sweeps (`world_trace`, `coll_trace_body*`) are still used by projectiles, hitscan, sight rays, the chase camera, placement drops (`drop_weapon`, `burst_floor`, `board_floor`, vehicle exits) and the FALLBACK mover; none carries a step-up. (p) `coll_ground`'s 0.4 snap survives for placement only. (q) The steering probe: `AMOVE_PROBE_STEP` 0.2 wu chunks, `AMOVE_PROBE_DROP` 0.4 wu (the old snap, not an OpenCE value), `AMOVE_PROBE_MAX_STEPS` 24, `AMOVE_LIFT_MAX`, `AMOVE_RAM_RESERVE`: OpenCE has no body probe (it has pathfinding surfaces, which the port lacks; section 5). (r) 32-bit floats with SH4ZAM's FSRRA-based sqrt and reciprocal (`bipmove.c` header).
*What C2 could not do.* Door panels and every other machine as features of the move (stage 6b: the machine coll tags with their animated node matrices); biped and vehicle obstacles; `ignore_object_index` wiring; the hit's object index (standing-on-object bookkeeping).
*Not an invention but unproven.* SH4 time of `amove_step` / `amove_player_step` / the probes (host: a prop-dense player frame 1.54 -> 4.46 us); the `MOVE` row of VERBOSE decides.
*Added by the quality review (departures item 8 first missed; each with its Dreamcast reason and what stays different).*
(s) `BIPMOVE_MAX_OBJECT_PARTS` 16 (`bipmove.h`): `objcoll_gather` takes at most 16 coll-tag parts per query and silently dropped the rest; OpenCE has no such limit (only the 256-entry feature caps). *Reason:* the gather fills a `bipmove_object_t` array on the stack (16 x about 128 B; `add_objects` has a 2,172 B frame, the deepest mover chain is about 5 KB of the SH4's stack). *Measured* (reviewer; max parts gathered at r 0.7 over 0.25 wu lattices around every scenery instance): a10 7, a30 9, a50 **11** (the tight one), b30 9; never over 16. NOT measured: the six maps with no `objfeat.pak` (b40 c10 c20 c40 d20 d40: their props are walk-through anyway). *Counter added:* `objcoll_gather_dropped()` counts the objects whose parts the cap dropped (reset by `objcoll_clear`) and the first drop prints `objcoll: a query met more than 16 parts, the rest are not collision features` on the serial log; it is NOT on the VERBOSE `MOVE` row (that row is already 95 of the 96 characters `test_actor_mover` allows). Remaining difference: a body in a pile of more than 16 parts walks through the 17th and later ones.
(t) `amove_player_step` clamps `dt` to [1e-4, 0.1] s and floors the divisor that turns the displacement back into a speed at 1/60 s (`vdt`). *Reason:* one mover call per RENDERED frame (see (b)); a hitch frame (a long load stall on the DC) would otherwise ask for a step longer than the pill and tunnel, and at a very short dt one call's 1/128 wu ground press would read as a speed. Remaining difference: in a frame longer than 100 ms the player covers only 100 ms of walking (OpenCE's fixed 30 Hz ticks would catch up), and below 1/60 s the read-back speed is the displacement over 1/60 s.
(u) `AMOVE_PROBE_SLACK` 0.97 and `AMOVE_PROBE_FALL_TICKS` 24 (the steering probe, with item (q)). SLACK: an unblocked probe that covered 97% of its walk counts as the whole walk (the slope model of `free_xy` is exact only to a few percent on a curved floor); FALL_TICKS: the gravity ticks one probe may spend sliding off a steep first hit of the landing query. *Reason:* CPU; the probe has no OpenCE counterpart (OpenCE has pathfinding surfaces, which the port lacks) and both bound its cost (`AMOVE_PROBE_MAX_WORK`). Remaining difference: a walk that is 3% short is called free; a slide-off that needs more than 24 ticks is called blocked.
(v) `PILL_REPAIR_DEPTH` 0.003 wu and the player's 0.001 wu teleport detection (`actor_mover.c`). OpenCE repairs a biped's placement once, when it is placed (`biped_fix_position`, `bipeds.c:1256`). The port has no placement event for the player (the caller rebuilds the feet from the CAMERA every frame, and the eye offset follows the crouch blend), so a teleport is any change of the feet over 0.001 wu since the mover wrote them (the float rounding of the camera round trip is far under it; a walking body never moves 1 mm unseen between two calls), and the repair runs only when the pill is more than 0.003 wu inside a feature (rounding level overlaps would otherwise be pushed every frame). Remaining difference: a teleport shorter than 0.001 wu is not seen (none exists in the port), an overlap under 0.003 wu is left to the mover's own depenetration. K2-C4 widened the repair itself to biped_fix_position's whole fudge vector loop (a free spot within 0.8 wu, accepted when its overlap is under `PILL_ACCEPT_DEPTH` 0.1 wu).

**8b. Needs the user (K2-C3 boot checklist, additions of the two final reviews).** On top of the K2 list (a30 start pod exit, extended bridge standing and seam, stairs and ramps, crouch under low ceilings, VERBOSE `MOVE` row and `PEAK RAM`, a Warthog exit next to props):
- a30 pine trees (`tree_pine`, `tree_pine_tall`) and big granite boulders (`boulder_granite_small`), head-on and at an angle: the new mover wedges where the old ring sweep slid through (reviewer: 2,741 hard blocks of 258,318 prop walks, 54% on a30 / b30 trees and boulders; worst a30_a (1.87, -80.01, 58.26), a root flare that blocks five of eight headings). Check that sliding around works; if trunks wedge, look at the tag collision shape (root flare) before touching the mover. Same for the a10b oxy tanks.
- a10b and d40b floor 0.052 pocket (a10b x -26..-20, y -6..7; d40b near (-22, 6.8)): 48 of the 154 BSP-only hard blocks of the player sweep sit in this one piece of geometry (creases the old body climbed out of). Walk into it at several headings; turning away frees the body.
- a30_b near (-421.8, 189.0, 66.8) heading 45 (the reviewer's sweep dropped 6.4 wu here). **Spot-checked on the host (scratch `spot/spot.c`, `spot/grid.c`): a real floor lies under it.** A sphere trace down on a 0.5 wu grid, 7 x 7 wu around the point, finds the BSP floor everywhere, 66.5 to 67.4 (a gentle slope), so it is no ledge. The start is 0.28 wu from the origin of scenery placement 209 (tag 80; first called a boulder, it is a PINE TREE, `scenery\trees	ree_pine`: see "K2-C4" at the end of this file, which explains and closes this item); in the sweep the body is shoved 2.4 wu away in its first walking step and ends 0.2 wu BELOW that floor (sphere centre z 66.79 where it rests at 66.99), after which it falls through the terrain (headings 90 and 135 do the same; starts 1.8 to 2.6 wu away from the boulder walk fine at heading 45). So this is not an OpenCE ledge fall and (when written) it was NOT yet explained, K2-C4 explains it (the start is inside the pine's hull, illegal in OpenCE too): a body that begins inside a prop's hull is pushed down through a one-sided BSP surface. It needs a start inside a prop, so it matters for spawns, checkpoints and vehicle exits beside boulders. Boot: stand beside and against the a30_b boulders near (-421.6, 189.1), also after a checkpoint reload; if the Chief ever drops through the ground this is it (then trace `pill_repair` / `bipmove_fix_pill` against the placement 209 hull).
- Door seams: actors that start on the centre line of a closed door (a10c door at (-34.016, 30.477), a10e) and walk along it stop at once (803 of the 870 blocked pose-0 walks): the 0.18 marine sphere just fits between the jambs (0.38 gap) where the old R = 0.2 sphere sat embedded in them and slid. Probably a harness artifact (a start filter with the actor sphere would decide); watch marines meeting a closed door along its seam.
- c10 / c20 / c40 / d20 / d40: the mover now loads in every BSP of these maps (+440 to +602 KB per BSP, +41-69 KB more when an `objfeat.pak` exists) and they have no floor tool or tripwire, so their RAM headroom is unverified: read `PEAK RAM` and any `OpenCE mover off ... RAM short` line on each (the guard needs 1017 to 1178 KiB free there).

**9. Tests of this entry.** `tests/actor_mover_test.c` (default mode: stand_tests, nan_tests, the GP-kind fallback radius), `tests/test_actor_mover.py` (HeapReserveTests, StandUpTests), `tests/bridge_test.c` (deck settle / stand / walk), `tests/door_open_walk_test.c` + `tests/test_door_collision.py OpenDoorTests` (the real pose), `tests/test_campaign_staging.py MoverFilesTests`, `tests/ai_walk_test.c` + `tests/test_ai_walk.py AiWalkOnProps`. Full suite and the compile check: see the end of this entry.

**10. Full suite and compile check (2026-10-21, host).** `PYTHONPATH=tests python -m unittest discover -s tests -p 'test_*.py'`: 2,173 tests, 842 s, **OK (skipped=9)** on the second run. The FIRST run of the same tree (849 s) had 3 problems: two were this entry's own (the fake-map staging tests `test_cutscene_baking.ExplicitProfileBakeTests.test_stage_only_copies_pl_and_impostors_without_running_any_step` and `test_vehicle_draw.StagingMarkerTests.test_preview_marker_is_written_only_when_asked_and_every_restage_removes_it` staged a map with no `.dcc` and the new `mover_files.require` refused it with `ValueError: OpenCE mover files missing or stale ... no .dcc collision files`; fixed with `tests/mover_fixture.py`, a valid synthetic `.dcc` / `.dcm` pair) and one was not (`test_mapeditor_core.RealModels.test_editor_mesh_renders_exactly_like_the_baked_card`: `AssertionError: np.float64(0.9467532467532468) not greater than 0.97 : vehicles\pelican\pelican`, a silhouette comparison of the editor's Pelican mesh with the baked impostor card while another session was rebuilding `models.pak` / the props: it passed on the second run without any change of mine). The failures the earlier reviewers listed are gone: `test_reflection_materials` x2 (`convert_bsp.py world_env`, `type object 'Fake' has no attribute 'tag'`) pass now that the other session finished that change, and `test_script_names.MirrorTests.test_the_bridge_display_is_there` (`KeyError: 144`) passes too. **`test_script_names` was never a regression of the mover work:** `git log` shows the test unchanged since `c19fa84` and `git status` shows it unmodified; the `KeyError` comes from `new[144]` in a dict of the kept static rows of `assets_build/a10/bsp/a10b.pl`, and the test's own comment says the `.pl` row numbers move when the pinned editor profile adds or drops a placement; the file is regenerated user data (`assets_build/` is git-ignored: `a10b.pl`, `models.json` and `objects.bin` were rewritten at 10:18-10:23 today by the props / profile bake of another session, after which row 144 is kept again). It pins row numbers (144, 146, 151) of generated data, so it breaks whenever a bake renumbers a10b; the fix belongs to that test (find the display rows by model, as `test_the_rows_that_change` already compares per BSP), not to this work. ELF: `tools/build-game.ps1 -SkipProfileBake -MakeArgs all` compiles `src/actor_mover.c` and `src/level.c` (and `bipmove.c` earlier in the session) with `kos-cc -O2 -Wall -Wextra` and links `out/halo-dce.elf` (7,698,436 B) with no warning from any file touched here; the only warnings are the old `verbose_build` / `vram_rows` `-Wformat-truncation` ones in `level.c`. `out/halo-dce.cdi` and the dev image were not touched, nothing was booted.

## 2026-10-21 Cutscene static objects take the cluster and portal cull again (a10b bridge facing rear), dev image, boot pending

User: on the x10/x20 bridge the frame dies whenever the camera faces the rear; the cutscene never shows the rooms behind. Checked on the host (`tests/bsp_replay.py`, xsq 0.75, the
292 `cutscene camera points` and every third tick of `campaign/cinematics.bin` with the runtime's linear camera lerp):

- **BSP: not the cause.** The bridge shots stay in cluster 2 (the bridge) and the portal walk keeps clusters 2 and 33 (the entrance) only: 2-10k BSP vertices a shot, the same as gameplay.
  Draw-all (camera outside every cluster, `compute_visibility` `!inside_any`) happens on 15 of 686 sampled a10b frames of x10 (keyes_peer_2a 19k vertices for 3 frames), none in x20.
- **Command display: not the cause.** Machine 178, `command display` (tag 1704): 287 triangles, 12 flat sotr parts in one plane, one pass each, about 14% of the screen from the deck.
- **Objects: the cause.** `draw_models` skipped the cluster test and the portal rectangle test for every placement under `cinema_mode`. Facing rear from the front deck (3, 0, 0.6) the
  frustum holds 85 of a10b's 89 static rows, 30.4k triangles (seven 1008-triangle `door blast`, `door small no glass`, the racked assault rifles of the rooms behind); the visible clusters
  hold 14 of them, 2.3k triangles. Two other bridge poses: 66 / 26.4k -> 10 / 2.0k, 59 / 20.1k -> 13 / 2.2k.

OpenCE: `render/render_objects.c:425-441` `find_rendered_objects` -> `structures/structure_visibility.c:725-767` `structure_visibility_find_objects` takes objects only from the rendered
clusters' object lists and tests the sphere against each rendered cluster's frustum; there is no cutscene exception. Change (`src/level.c draw_models`): the skip now applies only to
cutscene clip actors (rows past `static_placement_count`, made per frame by `cinematic_models` with `cluster = -1` and no reach, because they move). Static rows keep their load-time
reach (`placement_visibility`, run on every BSP load, cutscenes included) and take the gameplay cluster and portal tests. Unchanged in cutscenes: no range cull, a static row outside
every cluster still draws (gameplay culls it past 7.5 wu), `distant` models, clip actors (frustum and posed node spheres only). Remaining difference from OpenCE: clip actors are not
cluster culled (their reach is not rebuilt per frame).

Estimate, not measured: ~28k fewer object triangles a rear frame; at the Boot C rate (model vertex loop about 2.3 us a vertex, about one vertex per 1.1 triangles for these props) on the
order of 30-50 ms. Boot: x10 and x20 bridge shots facing the rear (MODSPLIT op ms, FRAME ms), plus hangar and cryo shots; watch for a door, rifle or prop that vanishes in a shot that should
show it (a prop whose sphere misses its true cluster), and for the bridge window view (the Halo and the space exterior are clip actors or sky, unaffected).

Boot (user, 2026-10-21, dev image 11:17): the worst bridge spot of the cutscene went from 14 fps to about 20-25 fps at its lowest in the same spot. No vanishing prop reported.

## 2026-10-21 Doors, panels and light fixtures fade at their reach instead of popping, dev image, boot pending

User: doors pop in and out at distance while trees and rocks fade. Cause: `object_reach_rule` gave the fade (REACH_FADE, last 15%) only to scenery (`far_scenery`, kind 0),
vehicles and friendly bipeds; machine, control and light fixture rows (kinds 5-7) fell through to MODEL_FAR (15 wu x draw distance scale: 9 / 12 / 15 wu), a hard cut.
Change: those rows now return MODEL_FAR with `fades = 1` (not cutscenes, not a `.pl` cull, not a card). Same reach and vertex count; inside the last 15% the object draws in the
translucent pass at the ramped alpha, as trees do. Door gate: `door_drawn` is set by the opaque pass only, so a fading door is not trusted and the portal floods behind it (no
sky-coloured opening). Weapons and equipment rows still cut at MODEL_FAR. Not OpenCE (OpenCE has no object reach at all): an extension of the existing OBJECT DISTANCE departure.
Tests: `tests/test_object_distance.py` (kinds 5-7 fade at MODEL_FAR, cutscene / cull / card exempt, a weapon row does not fade). Boot: walk away from a10 doors at each draw
distance, look for a smooth fade, a door that flickers between opaque and see-through, or a see-through door showing the sky colour behind it.

## K2-C4: the a30_b "boulder 209" shove-through is a start INSIDE a pine's hull; placement repair is now biped_fix_position's whole loop, props' solid counted (host only, dev image boot pending)

The open item of K2-C3 (8b, a30_b near (-421.8, 189.0, 66.8)): a body 0.28 wu from scenery placement 209 is shoved 2.4 wu in its first walking step, ends 0.2 wu below the floor and falls through the terrain. **Cause: the start is illegal.** Placement 209 is not a boulder: `models.json` tag 80 is `scenery\trees\tree_pine\tree_pine`. Its hull at the start's xy (1 cm vertical scan): structure solid below 66.79, prop solid from 66.43 to 71.82; cross-section 1.1 wu across at z 67.2 (trunk) and about 3 wu at z 67.5 (the flare above). The sphere centre of the report's start is inside the hull AND 0.19 wu under the floor (the reviewer's z was the centre; rest is floor + 0.2 = 66.99).

**Frame by frame (host trace, `bipmove_move_pill` prints).** (1) Nothing repairs the start: `pill_repair` gated on the FEATURES only (`bipmove_test_point` finds no slab at (-421.8, 189.0, 67.0): the point is behind every face of the hull), `lift_out_of_solid` tested the structure only, and `bipmove_fix_pill` finds nothing anyway (none of the 18 spots of the fudge loop below has a free candidate within 0.4 wu: the candidates are inside the hull or inside a slab; under the flare the trunk's neck has about 0.5 wu of room over the floor). (2) First walking step, `bipmove_move_pill` at (-421.7900, 188.9885, 66.9825): three hits at t = 0: the BSP floor n(0.054, -0.061, 0.997), a prop polygon facing down (a ceiling-facing face of the hull lowered by the pill height: its offset plane is z = 66.7866, BELOW the floor's offset plane z = 66.99) and the synthetic crease plane. The two planes are inconsistent, `collision_move_point`'s `line_from_planes3d` of floor and lowered ceiling is a line 2 wu away, and the body is clipped onto it: (-420.1867, 187.2102, 66.7866). (3) That z is the ceiling plane's, 0.2 wu under the floor's rest height: the sphere centre is at the bottom of the floor's one-sided slab (`prism_test_point`: `d >= 0 && d < h`, a centre with d < 0 hits nothing) and gravity never ends. "A real floor lies under it" and "falls through the terrain" are both true: the floor's features do not exist for a centre below them. Headings 45, 90 and 135 all do it, at the report's height and at rest height; a start higher inside the hull (z 68.0) does it too at heading 135; a body dropped from 73.2 (the hull top is 71.8) lands on the hull's top and leaves it by the sloped side, nothing wrong there.

**OpenCE does the same on such input (compiled oracle).** `collision_move_point` / `collision_move_pill` are the code `tests/oracle/opence_oracle.py` compiles out of the OpenCE tree. New `tests/test_bipmove.py CompiledOpenCETests.test_start_inside_a_feature_equals_compiled_opence` (a10a, a30_a, b30a, 9,000 cases): 3,036 starts begin inside a feature; OpenCE's compiled `collision_move_pill` and `bipmove` give the same position in 3,002 (98.9%, the rest are t = 0 ties by discovery order) and displace the body more than 0.8 wu in the same 28 starts. The oracle is the structure only (`opence_oracle_main.c` stubs the object pass): the prop faces are not covered by it, the plane algebra is. What OpenCE does to MAKE such a placement legal is `biped_fix_position` (`units/bipeds.c:1100`): for each of the first 18 of `fudge_vectors[27]` (`:554`; `fix_below_new_position` FALSE, the way `players.c:2085` and `:2101` call it; `maximum_radius_fudge_factor` 2.0 times the pill width) the position moved by factor * vector goes through `collision_fix_pill` at `pill_width * 2` with the real pill height (`:1271`), and the first spot whose pill is free (`collision_test_pill`, plus the cluster check) wins; FALSE otherwise, and the callers then try another anchor (`players.c:2096-2122`, 8 random offsets of the collision radius) or give up. OpenCE calls it for teleports (`player_teleport_internal`), vehicle exits (`bipeds.c:1346`) and actors spawned from a unit (`actors.c:2918`); a scenario placement is trusted (`player_spawn` does not repair). A start deeper in a hull than the loop's reach (0.4 + 0.4 = 0.8 wu) is illegal in OpenCE too.

**Change (`src/actor_mover.c`).** (a) `pill_repair` (every placement of the player: spawn, checkpoint, vehicle exit) is the whole `biped_fix_position` loop: the 18 fudge vectors (a table checked against the OpenCE source by `tests/test_start_scan.py`), `bipmove_fix_pill` at each, the first spot accepted whose pill is free; before it was one `fix_pill` call at the spot (reach 0.4) whose answer was taken unchecked. The gate is the features' overlap over 3 mm OR the sphere centre in solid (the structure or a prop: `solid_at` adds `bipmove_objects_point_solid`; a centre behind every face of a hull had no feature to trigger the repair). (b) `lift_out_of_solid` (every actor placement) tests the props' solid too (it was the structure only: departure (5) of K2-C2 is closed). (c) Nothing free within reach: `amove_total_repair_failed` counts it (a new extern in `actor_mover.h`, reset by `amove_load`) and the body gets the first `fix_pill` answer, the port's earlier behaviour (there is no other anchor to try). (d) **Departure, with its measure:** a spot is accepted when its overlap is under `PILL_ACCEPT_DEPTH` = 0.1 wu, not zero as `collision_test_pill`. Reason: the authored a30 start inside the lifepod overlaps the hull's slab by 3.1 cm (OpenCE never repairs a scenario start; the port's `pill_repair` runs at every placement), a zero tolerance moves it 0.5 wu and `tests/test_pod_start.py` (6 of 8 closed directions) fails; and the mover's own depenetration handles a shallow overlap. Measured by overlap depth on 6 BSPs (earlier player-only scan, before the loop; starts / starts that shove or bury): 0.003-0.03 wu 1,241 / 1, 0.03-0.06 479 / 5, 0.06-0.1 607 / 3, 0.1-0.15 1,554 / 58, 0.15-0.2 3,302 / 128. No new data, no per frame cost: the repair is a handful of `get_features` calls at a placement.

**Scan (`tests/start_scan_test.c`, `tests/test_start_scan.py`).** Every scenery instance of the four maps that have an `objfeat.pak` (a10: 8 BSPs, a30: 2, a50: 3, b30: 2), a 0.1 wu lattice around its bounds (1.3 wu margin), the centre at rest height, a fixed shuffle, 8 headings, 12 standing frames + 40-60 walking frames at 1.6 wu/s, the player (`amove_player_step`) and a marine row actor (`amove_step`). A SHOVE is a frame that moves the body over 0.8 wu (walking is 0.053 wu a frame); BURIED is an end with the centre inside a prop hull or more than 5 cm under the floor (structure solid 5 cm above and 5 cm below the centre).
- **Legal starts** (the pill free: centre and head sphere outside every hull and the structure, no feature overlap over 3 mm; 0.1-1.0 wu from a hull): 43,174 starts, 345,392 walks each for the player and for the actor over 15 BSPs (up to 40 starts an instance, 60 frames): **0 shoves, 0 buried, for the player and for the actors** (a10a 793 starts, a10b 1,040, a10c 520, a10d 880, a10e 920, a10f 800, a10g 1,320, x10hangar 560, a30_a 7,102, a30_b 7,158, a50_exterior 5,566, a50_hangar 4,320, a50_muster 3,040, b30a 8,955, b30b 200). The same spots with the body 0.2 wu under the floor (the compiled spawn rows' state): 0 only for the unit test's smaller sample (6 starts an instance, 30 frames); the full 43,174 starts sunk 0.2 give 4 player-embedded, 6 actor-shove and 12 actor-embedded walks (found by the independent verifier), independent of props and also present before the fix: a centre 5 mm above the floor with the sphere 0.195 wu into the floor is not repaired (lift_out_of_solid fires only when the sphere centre is solid; a10e (-80.605,24.735,0.207) marine heading 0 is shoved 1.88 wu with no props), plus a10g plate placements 145/166 and a50_exterior placement 59 (a repaired spot at a structure void edge). OpenCE has no repair for scenario actors; widening the actor gate is possible but not done. There is no per model count to report: no legal start is bad.
- **Pill overlaps a feature** (centre free; 0.02-1.0 wu from a hull; 6 BSPs, 14,310 starts, 12 per instance, 40 frames, the player): before 378 starts bad (2.6%; 1,007 shoves and 654 buried of 114,480 walks), after 54 (0.38%; 93 shoves, 125 buried): 20 starts the loop cannot free (39 counted) and 34 repaired ones. Worst before: a30_a 146 of 2,847, a30_b 158 of 3,182, a50_hangar 51 of 1,296.
- **Centre inside a hull** (depth 0.02-1.0 wu, the reviewer's family; 11,558 starts): before 5,461 bad (47%; 9,730 shoves, 28,540 buried of 92,464 walks); after 1,365 bad (11.8%): 1,357 starts the loop cannot free (counted in `amove_total_repair_failed`; 1,271 of them bad, the rest happen to walk out) and 94 repaired ones that still wedge (0.9% of the 10,201 repaired). The bad ones are the a30 pine and boulder hulls (a30_a and a30_b hold 1,298 of the 1,365). **Bad inside-family starts per model** (starts, after): a30_a `tree_pine` 522, `tree_pine_tall` 58, `boulder_granite_small` 36, `boulder_granite_large` 25, `boulder_granite_gigantic` 4; a30_b `tree_pine` 499, `tree_pine_tall` 82, `boulder_granite_large` 36, `boulder_granite_small` 27, `boulder_granite_gigantic` 9; a10b `h computer bank` 16, `h oxy tank` 1, `h gun rack` 1; b30a `boulder_doublewide` 10, `boulder_crouch` 7, `tree_leafy_doublewide` 6, `tree_leafy` 2, `tree_leafy_stump` 1; a50_exterior `boulder_granite_small` 8, `tree_desert_whitebark` 6, `a50_rock_large` 4, `tree_wallbig` 2, `tree_wall1` 1, `rock_sharpwedge` 1; a50_hangar 0. **Overlap family** (bad starts per model, after): a30_a `tree_pine` 15, `boulder_granite_small` 1; a30_b `tree_pine` 17, `tree_pine_tall` 1, `boulder_granite_small` 1, `boulder_granite_large` 1; a50_hangar `c_storage` 11; b30a `boulder_crouch` 1; a50_exterior `boulder_granite_small` 5, `a50_nutblocker` 1; a10b 0..
- Actors have no pill repair for an overlap (only the centre-in-solid lift), OpenCE repairs no scenario actor: their overlap and inside numbers are printed, not asserted: overlap 106 shoves and 824 buried of 114,480 walks (before 939 buried), inside 6,682 buried of 92,464 (before 46,631: the props in `lift_out_of_solid`).
- The reviewer's start itself, `repro` mode at (-421.8, 189.0, 66.99): objects solid 1, structure solid 0, the repair finds nothing and counts it, 7 of 8 headings shove (as OpenCE's code would); the 96 legal starts on rings 1.8-2.6 wu around the tree's origin (all 8 headings): 0 bad.

**Remaining differences / not done.** (1) The unfixable starts stay shoved. OpenCE returns FALSE and its callers try other anchors; the port has no other anchor, and widening the search past `biped_fix_position`'s reach would be my invention, so it needs a ruling. Nothing in the game puts a body there: spawns and checkpoints are authored, vehicle exits already test the props (`vehicle_exit_fit` uses `coll_trace_body` with the scenery hook). (2) The repaired starts that still wedge (0.9% of the inside family, 0.24% of the overlap family): the spot is free by the test, the next steps run into a pocket between two nearly anti-parallel faces of a hull (the two sides of one sheet are both collision surfaces) whose `line_from_planes3d` determinant is just over `_real_epsilon` and whose line is far away (a30_b placement 218 at (-395.86, 154.92): one frame moves the body 13 wu). That is `collision_move_point` as OpenCE has it (oracle-tested for the structure) on object features the oracle cannot see; not changed. (3) a10g has a BSP-only plate at z 2.24-2.64 near (-61.9, -24.6) that a walking body ends up to 8 mm inside (reproduced with placement 149 removed: no prop is involved); not investigated, and the harness counts "buried" under a floor only when the structure is solid above and below the centre. (4) The MOVE row has no room for `amove_total_repair_failed`. (5) Actors still get no pill repair (OpenCE has none for scenario actors).

**Tests (all run, host).** `tests/test_start_scan.py` (new, 53 s): legal starts zero (15 BSPs, 12 starts an instance, 40 frames), legal starts sunk 0.2 wu zero, overlap family at most 2% bad per BSP (the old single call fails it: 5.0-5.1% on a30), inside family (unfixable counted, repaired ones at most 3% bad), the reviewer's start and the rings, the fudge table equal to OpenCE's. `tests/test_bipmove.py test_start_inside_a_feature_equals_compiled_opence` (above). `tests/test_actor_mover.py HardBlockPlaceTests`: the player's stuck places 111 of 1,146 (113 before the change; the old comment said 90, measured at K2). `test_actor_mover test_bipmove test_object_features test_prop_walks test_pod_start test_ai_walk test_start_scan` all pass. The ELF compiles (`build-game.ps1 -SkipProfileBake -MakeArgs all`; the `level.c` format-truncation warnings are old).

**Boot (dev image).** Nothing visible should change: the a30 start pod and every legal spawn are untouched (the pod's 3.1 cm overlap is under the acceptance depth). Checkpoints reloaded beside pine trunks and flares (a30_b near (-421.6, 189.1), a30_a (1.87, -80.01)) put the body on the floor beside the trunk; a checkpoint inside a hull (none known) is the only place a shove can still happen. A Warthog exit beside a pine.

## Draw distance 5% steps, fog opaque at 90% of the clip (2026-10-21), dev image, boot pending

User boot of the far clip fog: fog good, but geometry still visibly drew in at the clip. Changes:
- `atmofog` clip ramp now 60% -> 90% of the far clip, solid from 90% to the clip (was 75% -> 100%), so the draw-in happens inside
  solid fog. 100% / cutscenes unchanged (OpenCE table).
- DRAW DISTANCE 50..100% in 5% steps (11 entries, `menu.c video_draw_scale`); presets unchanged (60 / 80 / 100%, `VIDEO_DRAW_60`,
  `VIDEO_DRAW_DEFAULT` 6). Far scenery low-LOD table interpolated (0 to 60%, 4 wu per step to 16 wu at 80%, 2 wu per step to 24).
- HALOCFG byte 304 stores the percent; old saves' 0 / 1 / 2 still read as 60 / 80 / 100% (no version bump, settings_test pins both).
Boot: a30 / b30 / b40 outdoors at 50%, 60%, 80%: no visible draw-in at the clip; fog band not too close for gameplay.

## Beach surf scroll + cloud drift (2026-10-21), dev image, boot pending

User: the Silent Cartographer beach and clouds do not move. OpenCE trace (`shaders.c:563 shader_texture_animation_evaluate`,
`rasterizer_xbox_transparent_geometry.c` :1672/:2094/:2619): every map's uv gets frac((phase + game time) / period) x scale
(`periodic_functions.c` slide = fmod(x, 1)). b30 `waves` (sotr, 4 maps): mask (static) x (wave A, u 14 s / v -200 s) + (wave B, u 19 s /
v 200 s), then x fine detail (u 4 s). `clouds puffy light`: cover mask (static) x picture (u 30 s). The port drew map 0 (the mask) for the
waves and a baked static composite for the clouds.

- Waves: material picture = wave map; mask baked into the 1205 strip vertices (alpha byte of the argb = mask alpha, rgb = mask luma,
  `convert_bsp.surf_vertices`); world_env row flag 4 (SURF_ROW) holds both layers' speeds; `level.c` XF_SURF + `draw_list` draws the chunk
  once per layer with the slide on the uv, layer B on layer A's xf (no second transform). Layer B costs ~1,100 verts while the beach shows;
  `surf_layers` = 1 on Performance, 2 elsewhere. The fine detail map is not drawn.
- Clouds: the sky shader's base tag bits 24..31 carry the slide period (30 s); `gsky_load` makes slide = 1 / (period x scale); `gsky_draw`
  adds the u offset to that part's vertices. The whole composite drifts (cover mask too), once round in 180 s; its edge alpha is 0, so the wrap
  has no seam. Departure from OpenCE (picture under a fixed mask) because the PVR draws one texture per pass.
- Not done: a30 rivers / waterfalls (`river_*`, `waterfall_*`: map 1 slides along v and multiplies a 2D mask, a different mechanism).

Boot: b30 beach at Performance and Balanced: surf rolls in toward the shore, no popping at the strip ends, Balanced foam denser than
Performance; clouds drift slowly; no seam in the sky when the composite wraps; VERBOSE tris/CPU on the beach vs the previous image.
Undo: set the row flag in `world_env` to 0 (or SURF_ROW off in `surf_scroll`) and rebuild b30 bsp; clouds: period 0 in `sky_composite_period`.

## BSP vertex transform: positions out of line, box classes, lazy colour floats (2026-10-21), dev image, boot pending

Measured on the user's boot (a10 cryo bay hall, Balanced, 640x480): BSP 21.7 ms for 12,863 transformed / 8,346 submitted vertices, ~1.7 us per transformed
vertex. Pixel-identical work reduction (same xf / xf_out / xf_argb, same emitted vertices); nothing here is an OpenCE behaviour. Platform reason: the SH4
does every vertex's work (no vertex shader), so the cycles per transformed vertex are the budget. New code is `src/bsp_xform.h` (host tested), wired in
`level.c xform_positions` / `xform_chunk`.

SH4 asm of the old `xform_chunk` (sh-elf-gcc 15.2 -O2 KOS flags, XF_LIT with floor_on, ~110-150 instructions per vertex): the xf / xf_out / xf_argb globals reloaded
after every store (the byte store of xf_out aliases everything), colour constants spilled to the stack (kx..fz, bk and the flashlight values share 12 FP
registers with fv8), `fmov.s @(r0,r15)` stack reloads of the six outcode constants each vertex, 7 compares with movt/shll2/or chains, three int->float
conversions plus floor/clamp/ftrc for a colour that mostly leaves as the baked bytes, eight stores per 32 B record, and per-pointer induction variables
because SH4 float loads have no displacement form. What was done:
- Positions (x y z u v, xf_out) are one loop of their own, out of line (`xform_positions`), pointers hoisted into locals and `__restrict` (no global reloads),
  floats read with post increments and stored through `@(R0,Rn)`, u v copied through integer registers (`mov.l @(12,Rn)`): 25 instructions per vertex with no
  outcode (31 with a pointer per field, the first version), about 40 with the four side compares, about 57 with all seven (static counts of the loops in the sh-elf asm).
- Box classes (`xf_classify`, exact): the chunk box (lo/hi) against the 10 view/guard planes made once per view (min over the box of a linear plane value =
  centre value - sum |a_k| half_k, 0.05 wu margin so float noise cannot flip a bit). Class 0 (box wholly inside near, far, the four side planes): no outcode compare
  at all (xf_out = 0, true for every vertex). Class 1 (inside near, far and the guard band): only the four side compares. Else all seven as before. A wrong answer can
  only lose the saving: a box that is not clearly inside takes the full loop. tests/bsp_xform_test.c checks every chunk of a10a, a10b, a30_a, b30a, a50_hangar from 90 random
  poses and 4 frustum shapes: positions, uv and outcodes bit for bit, every vertex inside its chunk box, class 0 means outcode 0, class 1 means no near/far/guard bit. On random poses,
  among chunks not wholly outside a plane: 71% of vertices class 0, 18% class 1, 11% full (not the in-game view; read the VERBOSE numbers on the boot).
- Lazy colour floats: o[5..7] (r g b) are read only by `clip_emit` (a triangle with a near or guard vertex; the strip loop sends every other triangle from xf_argb) and
  `dyn_chunk`. When no vertex of the chunk has the near or guard bit (the OR of the outcodes, free in the position loop; 93% of chunks in the test), BSP strips, no dynamic
  light, XF_LIT (no flashlight sample, no beam) or XF_ADD at brightness 1: `xf_argb_exact` stores `alpha | baked bytes` and nothing else (~5 instructions per vertex, ~20 with
  the ambient floor test, which is one add per lane: `xf_dark`, all 2^24 colours checked against the old `max < 26`); a dark vertex takes the old float floor + pack_rgb. XF_FLAT stores
  the constant white. Every other mode, a beam/sample chunk, brightness != 1 and chunks with a clipped vertex run the old colour code unchanged (it now reads p back from xf).
- Not done (asm evidence says small): unrolling by two with fv12 as the second ftrv chain (~2 cycles per vertex, needs hand asm), colour split into hot/cold arrays
  (the 32 B record is one cache line, dcache_alloc already avoids the fetch; the lazy skip removes the r g b stores instead), frame_transforms is already per chunk.
Expected: BSP position part -35% to -60% per vertex for class 0 / 1 chunks and the colour part -80% on lazy chunks; the triangle loop and TA writes are untouched.
Boot: VERBOSE BSP ms and the CULL row vs the previous image (same scene must show the same byp / clip / face counts and identical screenshots).
Undo: `xform_positions` returning the old full loop (cls = 2) and `lazy = 0` in `xform_chunk`.

### 2026-10-21: BSP emission (chunk_strips): same TA stream, fewer SH4 instructions per tested triangle and per sent vertex

Pure SH4 work reduction, no behaviour change (OpenCE has no say here: the vertices, colours, culling decisions and strip splits are exactly the
ones the old loop made; back-face and outside tests unchanged, in the same order). Platform reason: the PVR has no vertex shader, so the
SH4 projects, culls and writes every submitted BSP vertex itself (`level.c` draw_chunk after xform_chunk).

**Asm evidence (sh-elf-gcc 15.2, the Makefile's KOS flags, old vs new `draw_chunk`)**
- The triangle loop was inlined into the huge `draw_chunk`; with 16 SH4 registers it spilled its own constants. Per vertex the old asm
  reloaded `scr_cx/cy/sx/sy`, `xf`, `xf_out`, `xf_argb`, `detail_mode`, `sheen/bump` flags and the `strip_open` / `verts_left` /
  `frame_vertices` / `frame_triangles` counters from memory through pointers kept on the stack (`mov.l @(n,r15)` then `fmov.s @r`), and
  incremented each counter with a load/add/store.
- `strip_put` built the vertex in the static `strip_pending` (8 stores) and the next `strip_put` / `strip_end` copied it field by field
  into the store queue block (`ta_vertex(&strip_pending)`: 8 loads + 8 stores + the `pvr_dr_addr` toggle), so every sent vertex was written
  twice and read back once. The colours were chosen per vertex (`chunk_argb` tests `detail_mode`, `chunk_oargb` tests `bump_parameters`
  and `detail_offset_n`) with the detail path's float clamp/ftrc sequence inlined in the same code.
- New: `chunk_strips` (3 call sites collapsed to 2 noinline specialisations: SM_BASE = `xf_argb` + the chunk's constant oargb, SM_GENERIC =
  the old `chunk_argb` / `chunk_oargb` for the detail passes) keeps everything in locals, holds the pending vertex as an xf index and
  `strip_send` writes it once, straight into the store queue block. Counters are summed in one register (`acc`) and added to the globals
  once per chunk. The strip's parity (odd triangles turned round) is unrolled instead of `k & 1`. `clip_emit` is unchanged; `verts_left` is
  written back around it.
- Instructions per sent vertex (base pass): about 80 old (pending build ~35, copy to SQ ~35, counters, `strip_open`) to about 45 new
  (one 8-field SQ write, `fsrra`, 4 `fmul`/`fmac`). Per tested triangle the loop constants no longer round-trip through the stack except
  `verts_left` bookkeeping (the loop still spills about 8 values; the back-face cross + FIPR is unchanged, same arithmetic).
- Float association: `-ffast-math` regrouped `scr_cx + v*inv*scr_sx` differently per inlining. The old asm computed `cx + (v*sx)*inv`
  (the `fmul` runs while `fsrra` does); `chunk_strips` pins that with an empty `asm` barrier on SH4 (`__sh__`), so the emitted x / y are
  bit-identical to the old SH4 build, and host builds (tests/test_bsp_stream.py, strict IEEE) use the source order `cx + v*inv*sx`.

**Proof**: `tests/test_bsp_stream.py --old <HEAD level.c> --new <this level.c>` IDENTICAL on a10a, a30_a, b30a, seeds 1 and 3, 300 frames
each (about 57 MB / 15 MB / 19 MB of TA words per run, 1.7 M / 0.44 M / 0.57 M submitted vertices; same transformed counts, same
`clip`, `left`, `vtx`, `tri` counters) plus a 20 000 case random byte-compare of the old and new loops (run on the c19fa84 version of the same code) (random strips with truncated
streams, budgets down to 7 vertices, near-plane and guard-band triangles, both colour modes, cull on and off): zero differences.
The harness needed one change: `strip_end` / `strip_open` no longer exist (`NO_STRIP_END` in `bsp_stream_test.c`).

**Not done / rejected (with the asm reason)**
- Projecting once per chunk vertex into an `xf_scr` cache (like `mstrip_send`): the BSP path submits fewer vertices than it transforms
  (a10 hall: 8,346 submitted vs 12,863 transformed), so a per-transformed-vertex projection would cost more `fsrra` than the per-sent one.
  Models reuse each vertex about 3 times; the world's strips do not.
- Screen-area facing instead of the view-space triple: not equal for triangles that reach the near plane or the guard band, and the
  cross + FIPR is already 6 fmul/fmac + 1 fipr; rounding must stay bit equal for the harness.
- `shz_vec3_triple` (SH4 backend has the opposite sign from the SW backend, noted in `back_facing`): not used.

**Expected gain (asm-derived estimate, NOT a boot measurement)**: roughly 30 fewer instructions on each of the ~8.3 k sent vertices and
fewer stack accesses on each of the ~15 k tested triangles of the a10 hall frame: 1.5 to 3 ms of the 21.7 ms BSP row, (0.2 to 0.35 us per
sent vertex at 200 MHz from the LS-group stores removed alone). Check on the next boot: BSP row at the same view (`byp 19 clip 33 face 11`);
the transform pass (12,863 vertices, most of the 21.7 ms) is untouched.

## 2026-10-21 Cull before transform (task C): chunk own-box frustum test, and the measured room for a lazy vertex transform

Platform reason: the SH4 does every vertex's work (ftrv, outcode, colour, pack) with no vertex shader, ~1.7 us per transformed BSP vertex measured
(a10b hall, Performance/Balanced, 640x480: 21.7 ms for 12,863 transformed / 8,346 submitted vertices in 107 chunks). No behaviour changes: only work whose result draw_chunk's own outcode and facing tests discard is skipped, so no OpenCE trace is needed (the picture is
the same pixel for pixel). Measured offline with tests/bsp_replay.py (host replay of the flood and
build_chunk_order on the converted data; xsq 0.75, far 90, near 0.0625), a10b hall pose POS -0.59 -2.25 0.62 yaw -5.39 pit -0.08 (107 chunks,
matches the user's CULL row), a10a start pose (244 chunks), 40 random poses on a10b / b30a / a30_a.

Where the base pass vertices go (hall; the 12,863 are about 1.9 passes of the 6,696 chunk vertices):

| set (base pass, per pose)                          | a10b hall | a10a start | a10b rand | b30a rand | a30_a rand |
|----------------------------------------------------|-----------|------------|-----------|-----------|------------|
| vertices of the chunks build_chunk_order keeps     | 6,696     | 15,154     | 5,358     | 2,598     | 4,921      |
| referenced by a not-back-facing triangle           | 64%       | 69%        | 73%       | 65%       | 68%        |
| referenced by a triangle draw_chunk keeps (ideal)  | 39%       | 43%        | 47%       | 31%       | 40%        |
| chunks with no surviving triangle (hall)           | 26 of 107 (1,677 verts): 4 all back facing, 4 all outside the frustum, 18 mixed |

- Landed (exact, level.c build_chunk_order): after the cell group's box test the chunk's OWN box goes through chunk_in_view's frustum half
  (near, far, four sides; leak = 1 so the portal rectangle is skipped), only when the chunk's box differs from the group's. A chunk is dropped
  only when all eight corners are past one view plane; every triangle lies in the box, so each of its vertices is past that plane and draw_chunk's
  `oa & ob & oc & OUT_PLANES` would have rejected every triangle. Saves 4.4% (hall, 295 verts, 6 chunks) / 4.4% (a10a start) / 7.1% (a10b
  rand) / 6.8% (b30a) / 4.3% (a30_a) of the base pass vertices, about 0.4 to 1.1 ms; costs one 8 corner transform per chunk whose box
  differs (47 of 107 in the hall have the group's box and skip it). CULL row gained `box N` (chunks this skipped).
  Differential test tests/test_cull_before_transform.py: every dropped chunk has 0 surviving triangles by the outcode + facing rule, and the
  ray traced image of the chunk sets at 128x96 has 0 differing pixels (a10a, a10b, b30a, a30_a, 200 random poses each plus the named poses).
- Tried and rejected: the portal rectangle test with the chunk's OWN owners (not only the group's). It dropped 22 more pixels' worth of chunks
  on a10a (pose -52.01 -0.45 1.47 yaw -1.78 pit -0.23, chunks 585 and 606, owner cluster 7): the rectangle is an approximation of what the
  portals show, not a bound, so only the group-level decision the game already makes is kept. The rect half would have saved only 0 to 3 chunks.
- Sub-chunks (split a chunk's strips into runs of G triangles, or a kd split on triangle centroids, each with its own box and cone, transform
  only the vertices of passing sub-chunks): hall base 6,696 -> 4,426 (G 8), 5,156 (16), 5,849 (32), 6,163 (64); kd 4,338 / 4,775 / 5,328 / 5,951.
  Vertices are shared across runs, so even G = 8 reaches 66% of the transforms for 550 tests a frame: rejected as not worth the tests, and a
  split of the asset (CELL_MAX_EXTENT) would move the translucent draw order. Finer cones alone: of the 26 zero-survivor hall chunks only 4
  are wholly back facing; the rest are partly back facing and partly outside the frustum, no cone catches them.
- NOT landed, needs the transform and the triangle loop (agents A and B): lazy vertex transform driven by a world space facing test.
  A triangle (A, B, C) in draw order (the odd strip ones turned round) is back facing in the engine (`back_facing`, view space a . (b x c) <= 0)
  exactly when the world space s = (A - eye) . ((B - A) x (C - A)) >= 0 (the view basis right, up, forward is a mirror of the world, hence the
  sign). A pre-pass over the strip triangles of a chunk that skips a triangle only when s > 1e-3 (clearly back facing; anything closer to 0 is
  left to the exact view space test, so the output cannot change) and marks the vertices of the others needs no new asset data (positions come
  from the vertex array) and costs about 25 flops a triangle (hall: 4,081 triangles ~ 0.8 ms); it saves 36% of the hall's base pass transforms
  (2,425 vertices, ~3 ms at 1.7 us) and 31% on a10a start. Interface for the merge: xform_chunk iterates only the marked vertices and writes
  xf_out = OUT_SKIP (a new bit 7, free outside the matcap pass: OUT_DARK is 128 there, so use the matcap passes eagerly) for the others; the
  strip loop `continue`s (ending its run) when `(oa | ob | oc) & OUT_SKIP`. Chunks that must stay eager: XF with `sample` (flashlight_sample
  counts the vertices it sees), detail_store chunks (it copies every vertex's xf), lm_layer_fill / si_fill / texanim / surf loops read the
  whole record array (harmless on skipped vertices, but detail_pool needs positions). Facing plus the frustum (the 39% line) would need a
  per triangle frustum test before the transform, which has no cheap exact form; it is left out.
- Fog: no chunk is dropped for lying beyond an opaque fog distance. A chunk wholly beyond 90% of the fog far clip still draws the fog colour
  (atmofog), so the far plane test stays the frame's far clip (frame_far_z) only.

### 2026-10-21: BSP merge (transform + emission + own-box cull) and boot checklist

Landed together in `src/level.c` and `src/bsp_xform.h`, in this order: B (box-class transform, lazy colour floats), A (`chunk_strips`, one SQ write per vertex),
C (chunk own-box frustum test in `build_chunk_order`). Entries above give the asm / host evidence for each; all three are pure SH4 work reduction (the PVR has
no vertex shader, the SH4 projects and culls every BSP vertex) except C, which only drops chunks whose 8 box corners lie past one view plane, so every one of their
triangles would have failed `oa&ob&oc&OUT_PLANES` in `draw_chunk` (exact, no pixel changes; `tests/test_cull_before_transform.py`).

**Merge evidence**
- `tests/test_bsp_stream.py --old <pre-merge level.c> --new <B+A level.c> --strict-counters` IDENTICAL (TA bytes, vertices, triangles, verts_left, order, flashlight
  luminance, and frame_transforms / clip counts) on a10a, a30_a, b30a, 300 and 400 frames, seeds 1 and 7. The harness learned `src/bsp_xform.h` (NEW part includes it)
  and the removal of `strip_end` / `strip_open` (`NO_STRIP_END`).
- With C on, the streams differ only by the dropped chunks (the driver still writes their poly headers); C is proven by its own pixel test (4 tests OK) instead.
- Host suite (level_regressions, visibility, portal_door, model_bounds, object_distance, scripted_impostors, vehicle_draw, cinematic_residency, pause_residency,
  env_reflect, pods, depth_cues, detail_fade, pvr_bump, flashlight, lmlayer, object_detail_runtime): all pass. `test_actor_mover` has 2 failures (free_dirs 4 of 8,
  step_down 4 of 8, plus "RAM short" mover messages) in actor-mover code that this work does not touch (another session has uncommitted actor_mover edits).
- ELF compiles and links (`build-game.ps1 -SkipProfileBake -MakeArgs all`). Not booted, no hardware timing.

**Expected (static estimates, not measured)**: BSP row 21.7 ms in the a10 hall: transform part 35% to 60% fewer instructions per vertex on box-class 0/1 chunks and about
80% fewer on lazy-colour chunks (B); about 1.5 to 3 ms from A; 0.4 to 1.1 ms from C. Realistic total: a few ms of the 21.7.

**Boot checklist** (Performance and Balanced, 640x480): VERBOSE BSP ms and DRAW transformed / submitted at (1) the cryo bay start, (2) the a10 hall POS -0.59 -2.25 0.62
(old: BSP 21.7 ms, 12,863 transformed / 8,346 submitted, 107 chunks, CULL `byp 19 clip 33 face 11`; now the CULL row also shows `box N`), (3) a30 outdoors. Screenshots
must look identical to the previous image. If anything differs, undo order: C (`chunk_in_view` own-box block), then B (`xform_positions` cls = 2, `lazy = 0`), then A.

## Probe reach along the heading, door panels as mover features (2026-10-21)

**AI: probe reach along the heading** (`actor_mover.c amove_probe_reach`, `AMOVE_PROBE_SIDE`). User report: the a10 cryo tech (cryo_explosion_1, go to p2 in the hallway) turned
right at once, slid along the open door_3 jamb and hugged the bay wall toward closed door_4. Cause: the probe counted each chunk's xy LENGTH as progress, so a body
sliding along a wall at a glancing angle "reached" its target; `ai.c steer_to`'s corner skip (`body_walk`) then dropped the door portal and steered straight at p2 through
the wall. Repro (scratch harness: real doors posed, props, the tech's real start): from where he stops near p0 (0.29 wu off) the goal is p2 at t30 and he slides down
the bay wall; from p0 itself he went through. Now: a chunk's progress is its displacement ALONG the heading; a walk that ends more than 0.2 wu off its line is short of
its target; an unblocked walk that ends within 0.2 wu of the target reached it (a graze, b30a seed walk / a10a open place). OpenCE smooths paths on the pathfinding
surface (path_smoothing.c), the probe is the port's substitute: this makes it answer the question it stands for. `ai.c pick_detour`: a partial heading costs
`DETOUR_PARTIAL_COST` (2) x its missing share (was 1): with the honest reach a stopped heading's end lies near the destination and the 1x cost sent a grunt into the
cryo pod base it was stuck on (swept 1 / 1.5 / 2 / 3, 2 best on both runs).
a10a harness, bare: all legs arrive (walk 77/77, fightgrunt 61/61, was 61/61 and 61/61 with the base), thwarted moves per 100: walk 3.5 -> 2.0, walks 6.6 -> ~4.5,
fight 5.4 -> ~3.7; shot_fightgrunt_held_n 20 -> 0 (the last short grunt leg arrives; guard moved like K1b). With props: encounter stuck ticks 3090 -> 1605, walk
moved ratio 0.960 -> 0.915, legs 66/59/51 -> 65/58/50 (one leg, A(-41.92 -28.35) -> B(-43.19 -29.71), now circles a prop: the detour heads back and returns).

**Door panels as mover features** (`convert_door_collision.py` -> `campaign/doorfeat.pak`, `level.c door_features_load` / `level_objects_gather`, `devices.c
devices_trace_unfeatured`). User report: the Chief stops at the inside corners of the open a10 blast doors (the floor half's lip) and only crosses at the middle dip.
OpenCE: machines are objects, collision_get_features_in_sphere's object pass puts their coll BSP features into collision_move_pill, the edge cylinders climb the lip.
The port clipped the finished step against the panels (no climb), so any lip over ~0.06 wu was a wall. Now every doorcoll part has its DCMF features (same layout as
objfeat.pak, 16 B - 12.6 KB a map) and the posed panels near the pill are features; the post clip skips featured boxes whose device is at rest (a moving panel keeps it).
Host (open a10 blast door 2239, 31 lanes across 3 wu, 90 frames): standing 7 -> 28 of 31 cross, crouched 7 -> 27 (the rest hit the frame), closed door 0 of 31 both ways.
Boot checks: a10 blast doors standing and crouched at the corners; a door closing on the Chief; the a30 torpedo bridge (a featured machine) standing and walking the seam.

**Follow-up (boot 2026-10-21: the cryo tech still missed).** The real cause: `ai.c` looked the unit's cluster up at its FEET, which the mover leaves exactly on the
floor plane, where `coll_point_leaf` answers solid: cluster -1, `ai_nav_path` "no route", and the unit walked straight at its destination along the wall (the
harness had passed only from p0 itself, whose z is 0.05 over the floor). Now `cluster_of` and `nav_plan` look both points up `AI_PATH_LIFT` (0.4 wu) over the
floor. Second gap: the A* did not know doors, so a walk from the bay to p1 went for the closed, unpowered door_4. `ai_nav_t.portal_blocked` (level.c
`ai_portal_blocked`: the portal's covering door machine from `portal_doors_build` is shut and will not open for a unit, not automatic or power 0) is avoided when
another route exists, else the old route is taken (a script may open it). Dreamcast substitute for OpenCE's pathfinding surfaces and door obstacles.
Harness (doors posed, props, the tech's real stop point 0.29 wu short of p0, every stop 0 .. 1 wu back along his approach): all reach p2 through door_3; the direct
p0 -> p1 walk goes round through door_3 instead of rubbing door_4. a10a with props: walk_moved_ratio 0.915 -> 0.898 (the legs now follow the portal route and turn
in place at its corners), longest still run 18 -> 14 ticks; the guard is 0.88 plus longest still <= 20.


## Covenant feedback / persistent far enemies (2026-10-21)

Source trace, platform deviations and implementation plan: [docs/archive/feature/COVENANT_FEEDBACK_VISIBILITY.md](archive/feature/COVENANT_FEEDBACK_VISIBILITY.md).
HUD now receives actual heat/age/overheated; no-magazine weapons use battery state. Ammo/grenade digits at the authored size and anchors (the 1.5x was dropped 2026-10-21, user: too big; OpenCE hud_weapon.c:653/:1849 pass override_scale 0 so hud_draw.c:2083 uses scale 1) with opaque colour/dark one-pixel shadow; empty shows zero.
Plasma pistol's authored start now leads into its authored held loop (13,768 bytes mono ADPCM, one additional reserved AICA voice). Release/swap/pause/death/seat/teardown stop it.
Charge sprite follows posed flare marker. Overheat vent follows posed vent, source animated additive sheet/lifetime/fade, capped 12 puffs/s.
PARTICLES Fidelity/Xtreme: two nearby plasma floor patches, <=2 BSP rays/tick, 8 vertices / 4 triangles, shared 2 KB sun disc; no BSP resubmission/RTT.
Live hostile actors keep authored lowest geometry, pose and natural map fog beyond preset reach. Source geometry replaces decimated low far meshes. PVS, portal, wall/frustum checks and absolute list capacity remain.
All ten staged maps rebuilt: charge loop + sfx indexes, selected biped models (other models preserved), current v2 attachment banks. FX test initially found old-version attachment banks outside a10 rejected by parser; regeneration fixes that test.

Verification so far: HUD 17 tests; charge lifecycle 1; sound core 12; impostors 9; FX 1 after regenerating banks; source far-mesh vertex/triangle comparison across a10/a30/c10/c40 passed. SH4 compile/link passed (existing diagnostic snprintf truncation warnings). Full host regression and final dev packaging recorded below when complete.
Review before commit (3d, 2026-10-21; four independent checks of this change set in a clean worktree: all 63 src/*.c compile with kos-cc, host suites pass except the items below). Fixed in the commit: test_scripted_impostors fixture lacked `placement_enemy`; README Object distance row, CONTROLS Object distance bullet and HALOCFG version text (25 -> 27) were stale; vehsound comments said SFX_MAX_LOOPS 8; the OpenCE name is `weapon_build_weapon_interface_state`. OPEN, not changed (design, need the user): (1) hud_layout.c draw_numbers now draws a `0` for an empty counter; OpenCE hud_draw.c ~2255 draws nothing there (leading zeros off), and the 1.5x scale and shadow are TV readability, not a platform constraint; this reaches nav distance digits too. (2) The stored far biped is the whole lowest authored slot and can have MORE triangles than the decimated near mesh (a10 6 perms, a30 6, c10 8, c40 9; e.g. a10 tag 1913 near 1223 / far 2043): every far draw of a live enemy past MODEL_FAR then costs more than the near one. test_enemy_far_mesh does not assert far <= near. (3) Live hostile actors skip the range and minimum-size culls (OpenCE models.c:999 draws nothing below detail_cutoff_pixels[0]) and spend verts_left down to 60 with no reserve, so muzzle flashes, bolts and the plasma floor light (need verts_left > 12) can drop under enemy load; they also get one centre-depth PVR vertex fog factor in range (a matcap or detail pass may lose fog). (4) draw_plasma_floor steps at 30 Hz against interpolated bolts and has no cinematic_on guard. (5) WPN_EV_CHARGING start sound now plays for the plasma pistol only. (6) test_texcap `texture_land` count (4 vs 5) fails at clean HEAD already. No SH4 timing exists for any of this.
Boot: PENDING USER. No emulator run, no main-image promotion. Check low/full battery, zero count, hot rifle vent/recovery, hold pistol charge >=10 s then release/swap/pause/death, floor patches over slopes/ledges, distant stationary/firing enemies on each preset. Measure MODEL/FX/CPU buckets: far skinning is real CPU work, source-low geometry is not free.


## Resident retry (2026-10-21)

A death, a pause menu RETRY and a cinematic skip reloaded the whole level: `level_view` returned status 5, `level_campaign` restored the checkpoint, and the next
`level_view` tore down and loaded the BSP, models, textures, sounds, HUD and the PVR again. Now the revert stays inside `level_view` (`level_resident_ok`,
`level_resident_revert`, label `reload_scene`, `src/level.c`) and reloads only what is per run. Kill switch: `#define LEVEL_RESIDENT_RETRY` (default 1; build with
`-DLEVEL_RESIDENT_RETRY=0` or edit the default for a tester image that must reload everything; the old path is untouched when it is 0).

**OpenCE (CONFIRMED, `<OpenCE checkout>/source`).** `main/main.c:975 main_revert_map` only sets `revert_map`; `:1999 main_revert_map_private` calls
`saved games/game_state.c:351 game_state_revert`: before-load procs, `game_state_read_from_file` (the game state memory is put back in place), after-load procs. No tag, bitmap,
model or sound is unloaded and no map loads again (`game_state_dispose_from_old_map`, `:313`, is empty; only a map change unloads tags). `main_skip_cinematic_private`
(`main.c` ~2022) reverts the same way. So the in-place revert is OpenCE behaviour; the old tear-down + reload was a Dreamcast adaptation with no hardware reason.

**Eligible only when** `campaign_mode`, not a cutscene, `checkpoint_valid`, the first load finished (models, textures, bitmaps.pak, model pak, BSP, collision all present), no
`loading_error`, `checkpoint.script.bsp == loading_bsp`, and the PVR mode (resolution, AA, shadow volume) is the one `level_pvr_start` made. Anything else takes the old status 5
path. After the restore, `campaign_step(0, cam)` and the event it leaves are read as the driver loop head would: a movie, or an event that leaves this BSP, also falls back to status 5.

**Kept** (not freed, not read again): the PVR and all VRAM (bitmaps.pak textures with their shrink state, card atlases, shadow / sun / matcap textures, HUD fonts and sprites), the
`bitmaps.pak` index (`entries`, `textures`, `hud_keep` is rebuilt), `models[]` with graphs, the animation pak and the model pak + index, the first person guns and hands, the
player's body, the sound index (`sfx_init`, `sfx_enter_area` do not run again) with every resident clip and its pins, the dialogue streams (the restore stops them as before), HUD
fonts, `controls`, `weapons.bin`, tag index, campaign package, doorcoll / objcoll paks, ai.bin.

**Read again / reset** (the first load's own code, so a retry cannot drift from a load): BSP `.dcb` and every table derived from it (`load_assets` from the BSP file down: pvs, owners,
cones, portal adjacency, cluster boxes), collision (`coll_load`), lights, planar fog, attachment emitters (`att_load` / `att_bind`), dynamic lights, the mover (`amove_load`),
lightmap layer, the placements (`load_models` frees and rebuilds them from the `.pl`; models are found by tag, nothing is loaded twice), device binding and door boxes, scenery
collision, the vehicle table and seat setup, the actors (`populate_actors`, `populate_pickups`, `sync_actor_models`), the sound modules' small tables (`aivox_load/prepare`,
`footstep_load/preload`, `matfx_load`, `weapon_audio_load`, `ambient_init`, `vehsound_load`: they read their small `.bin` and `sfx_preload*` finds the clips resident), rumble,
VMU screens, the fx pool, the view model, the HUD game state (`hud_game_reset`), aim / flashlight state, `controls_state`.

**Guards that make a second load safe:** `load_viewmodel` always loads new copies, so `load_models` skips it when `resident_reload && gun_models[0]`; `player_body_load` already
skips with `player_body >= 0`; `sfx_silence` (new, `sfx.c`) stops loops and channels without evicting a clip; `unload_models_resident` frees only the placement arrays and counters
`unload_models` resets.

**Not done (so the gain is bounded):** the BSP file and its derived tables are read again (one sequential read plus the rebuild); `coll_load`, `amove_load`, the small sound
tables and `populate_actors` still run. Next candidate if the numbers say the BSP read matters: keep the BSP buffer and rebuild only its per-run state (`lamp_bake`, `att`, `dyn`).

**Timing (new `LOADTIME` serial rows, `load_phase` in `level.c`).** Every `level_view` and every revert prints, in order: pvr start, video setup, bsp dcb, pak/pvs/cones,
coll/lights/tables, models, world textures, model tex/cards, fit room, mover, hud/aim tags, actors/pickups, sounds, viewmodel/fx; `cleanup (unload)` for an exit; a revert prints
`revert teardown` first. One boot gives the comparison: die once on a10a and read the rows of the first load against the rows after the revert.
Numbers: BOOT PENDING (user). Expect the pvr / video / models / textures / sounds / hud rows to collapse on the revert and bsp dcb / coll / mover / actors to stay.

Host: `tests/test_resident_retry.py` (source contract: kill switch, the three status 5 sites, kept vs reset lists, the first person model guard, `sfx_silence`), plus
test_level_regressions, test_campaign_integration, test_pause_residency, test_bsp_stream, test_cull_before_transform pass. SH4 compile of `level.c` / `sfx.c` passes.
Boot checks: (1) die on a10a and a30 (vehicles) and a50: the world, HUD, weapon, sounds, music and ambience come back; (2) pause RETRY; (3) the a10 cryo skip (accept while the
cinematic can be skipped); (4) die twice in a row, then play 2 minutes: VERBOSE `TEX` row (resident KB, free KB, UPFAIL) must not drift between the first load and the third;
(5) change RESOLUTION in the pause video page and RETRY: the full path must run (no `RETRY: resident revert` serial line); (6) an actor with a carried weapon the checkpoint
did not have at load (pick up a plasma rifle, checkpoint, die): its held model and first person gun are still there; (7) a door that was open at the checkpoint is open and solid
correctly after the revert.

**UPFAIL guard (user ruling 2026-10-21).** A resident reload counts its failed texture uploads (`prof_upload_fails`, per load). If it exceeds the count of the last full load
(`resident_base_upfail`), the kept VRAM is too full: before any frame shows, `level_view` prints `RETRY: n texture uploads failed (...): full reload`, shows "Reloading
everything / texture memory ran short on the quick retry" on the loading screen, frees everything (`sfx_shutdown`, `unload_assets`, `hud_shutdown`) and jumps to `full_start`
(PVR restart and the whole load, `resident_reload` 0). Boot check: force it by retrying with a low-VRAM setting; the serial line and the loading text must appear.


## Map change carry-over audit (2026-10-21)

Question: after a10 -> a30 what per-map state from the first map survives `level_set_map` (OpenCE `main_new_map` / `game_dispose_from_old_map` tear the old map down)?
Method: every static a `*_load` fills once, every `if (!x_loaded)` guard and every tag index kept in a global, against the reset list of `level_set_map` and `campaign_begin_state`.

**Found and fixed.**
- HUD warning sound tags (`hud_sound_tags`): the campaign start (`level.c` ~16823) reads `map.bin` itself, so `load_assets` found `map_data()->loaded` and never called `hud_sound_set_tags`; a30 played a10's tags (1418...) which a30's sfx index lacks (its own are 1290/1288/1292/1294/1296): the shield recharge / hit / low / depleted sounds were silent. Now the tags are set from `map.bin` on every load and `level_set_map` puts a10's back first (commit 5ad1d36).
- Help banner and pending help screen (`objective_banner_index`, `objective_banner_until`, `scenario_help_pending`): the banner compares the map's tick clock with a tick number from the old map and its index names a string of the OLD map's hud messages tag, so a banner still running at the map change could show the wrong text on the new map. `campaign_begin_state` now clears all three.

**Checked, already reset.** `map_data` (zeroed by `map_select`), `weapon_defs` (`weapon_defs_reset`), the tag index (`asset_tagindex_close`), `controls`, aim tags, HUD game (`hud_game_release`), rumble, ambience, vehicle sounds, `sfx` index and clips, campaign, AI data, vehicle defs, scripted objects, placed bodies, objcoll, models (`unload_models`: the guns, hands and the player body too), and everything `level_view` loads and `cleanup` frees (BSP, collision, lights, fog, attachments, the fx pool). The `static` PVR header caches (`sv_hdr_ready`, the planar fog header) are texture-less state, valid across maps.
**Not checked:** statics inside other modules (`font.c ready`, `aim_tags.c weapons_loaded`) beyond reading their guards; `aim_tags_reset` clears `weapons_loaded`.

## Chief shield flare on the arms (2026-10-21)

Not a new video option. The Chief's shield hit flare (the unit's modifier shader) on the first person hands. Files: `tools/assets/plasma_shield.py` (writes `shield.bin` beside `map.bin` from `export_map_info.py`; staged by `build_map.py`), `src/plasma_shield.h`, `src/level.c` (`draw_shield_arms`, `draw_shield_part`, `shield_vertices`, env_mode 6), `src/gameplay.[ch]` (`gameplay_player_t.shield_damage`), tests `tests/test_plasma_shield.py` + `tests/plasma_shield_test.c`.

**OpenCE (CONFIRMED, `<OpenCE checkout>/source`).**
- The unit tag's `modifier shader` is a shader_transparent_plasma (`characters\cyborg\shaders\shield hit`); `render/render_objects.c:550-569` draws it over the model with the object's outgoing function values; `interface/first_person_weapons.c:568-590` does the same on the hands. That hands block is marked **"port:"**, OpenCE's own addition to the matched Xbox code (`display.viewmodel_shield`), not stock Xbox; `rasterizer_xbox_plasma_energy.c:50-54,187-194` caps its offset to 0.0075 wu on the arms.
- The shader's source is `b out` = function 1 of the cyborg biped: `one` x `a in`, `a in` = recent shield damage, `map to very early` (`math/periodic_functions.c:379-384` value ^ 0.25), bounds 0..1 (`objects/objects.c:5456-5507`, input `objects.c:2489`). `damage.c:994` sets `current_shield_damage` to 1.0 on a shield hit (not on the hit that depletes it) and `damage.c:2165-2183` takes 1/60 a tick. So the flare is **damage only**: there is no OpenCE arm effect for the shield coming back (the recharge is `damage.c:2111` shield_recharging_effect and the HUD sounds / meter). None was invented.
- `rasterizer_xbox_plasma_energy.c:209-334`: intensity = B^1.0, offset = B^2 x 0.03 (capped 0.0075 on the arms), colour = parallel (0.067, 0.067, 1) .. perpendicular (1, 0.545, 0.243) by the vertex shader, two noise maps (the same 32x32x32 volume, `characters\elite\bitmaps\plasma shield noise`) scrolled by game_time_sec / period x direction at scales 10 and 6 (periods 2.2 and 3.0), additive SRCALPHA / ONE. `rasterizer_xbox_models.c:1648-1667`: skipped while the source value is exactly 0.
- The player had no `current_shield_damage` (actors do); `gameplay_player_t.shield_damage` + timer follow damage.c exactly, and `player_death_reset` clears it on a revert.

**Dreamcast adaptations (hardware) and HYPOTHESES (the Xbox vertex / pixel shader programs are not in the source).** No 3D textures: slice z = 0 of the volume as one 32x32 ARGB4444 tile (2 KB, lazily in VRAM outside bitmaps.pak so UPFAIL / the world are untouched; forgotten with the PVR like the matcap tile). u, v = scale x (x + z/2, y + z/2) of the model-space position + scroll (HYPOTHESIS: Xbox builds three coordinates the same way). The second map multiplies at each vertex from the RAM tile, the first is the PVR texture. The offset is the existing z nudge, not a push along the normal. Perpendicular colour face on, parallel at the rim (HYPOTHESIS for which end; the constants are (perp - par) x d + par). Brightness is not tuned: boot check.
**CPU.** One float compare per frame at rest (`shield_damage > 0`). While a hit decays (up to 1 s): 2 sqrt, 2 multiplies, 4 fract per frame (`plasma_pow`: exact sqrt / multiply for the tag's exponents; SH4ZAM `shz_powf` measured up to 6% off) and per hands vertex one normal transform, one dot, two `shz_vec2` scale+adds and one table read, reusing the base pass's transformed positions (the matcap pass's shape). Hands only, inside `verts_left > FX_VERTEX_RESERVE`. SH4ZAM has no fused uv multiply-add, so scale + add are the `shz_vec2_scale` / `shz_vec2_add` pair. Boot check: hit the Chief with a plasma pistol on a10 (cyborg tag flare on the arms, fades in ~1 s), VERBOSE frame time with and without; PVR restart (RESOLUTION change) then another hit; a10 -> a30 then a hit (shield.bin per map).

**Not visible on the dev image (user, 2026-10-21): two causes, both ours.** (1) `tools/assets/build_a10.py` staged `map.bin` but not `shield.bin` (only `build_map.py stage_map` did), so `assets_build/disc/a10/shield.bin` never existed and `shield_ready()` set `shield_fx_state = 2` on a10, the first map played: no flare at all. Fixed: `shield.bin` in the a10 stage list; `tests/test_plasma_shield.py StagingTests` checks both stagers and that every built `shield.bin` is staged. (2) HYPOTHESIS, measured on the data: the tile held luminance x alpha (mean rgb 0.20, max 0.67) and `shield_vertices` multiplies the vertex colour by the second map's factor (mean 0.44) and the intensity, so the ONE / ONE MODULATE pass added about 0.09 x the tint at damage 1.0. The primary map's alpha was counted twice. `plasma_shield.py argb4444` now writes the luminance alone (mean 0.44, max 0.87): about 0.2 x the tint on average, up to 0.5 at the brightest texel, still hypothesis for the Xbox pixel shader (combiner words in `rasterizer_xbox_plasma_energy.c` not decoded). If it is still too faint on the next boot, the next step is a gain decided from the real Xbox look, not a guess. shield.bin rebuilt for a10 a30 a50 b30 b40 and copied into `assets_build/disc/<map>/`.
The flare appears on a shield hit that leaves shield, not on the hit that breaks it and not on recharge: `damage.c:989-994` skips `current_shield_damage = 1.0` when `_object_shield_depleted_bit` is set. Break and recharge in OpenCE are the `shield_depleted_effect` (`damage.c:674`) and `shield_recharging_effect` (`damage.c:2112`) effect tags of the cyborg collision model, not implemented yet (needs `export_weapons.py` to read them).


## Resident retry: default OFF since the 2026-10-21 boot (build 82)

**What happened.** Build 82 (5ad1d36, `LEVEL_RESIDENT_RETRY` 1): the user died and the game dropped to the title with "Campaign assets unavailable". That text is `level_campaign`'s `done:` with no `campaign.error` and no `loading_error`, so `level_view` returned -1: `load_assets` < 0 or `!coll_loaded()` on the quick reload. The default is now **0** (`#define LEVEL_RESIDENT_RETRY 0`, still inside `#ifndef`; the old full teardown + reload runs on every death, retry and skip). Tester images get 0.
**Cause: UNVERIFIED hypothesis.** `memalign` of the big `.dcb` (the BSP file is read whole) finds no contiguous block on the second load: the models, placements, audio tables and fx allocated since the first load sit around the freed BSP hole. Other `load_assets` returns -1 (the pak index, `material_texture` malloc, the weapons.bin refusal) and `coll_load` failing were not excluded.
**What stays in the code with the switch at 0.** (1) Any failure of a quick retry's reload (`load_assets` < 0, collision not loaded, an actor model error) now jumps to `resident_fallback`: the full reload before any frame shows (the UPFAIL guard's path), reason on serial (`RETRY: <why>: full reload`) and on the loading screen, instead of -1. (2) A serial `LOAD FAILED: <file>: <n> bytes, <read or header | no contiguous block for the BSP>, free RAM <n> KB` at the BSP read. (3) `LOADTIME   file ...` rows per file and `LOADTIME files = X ms in N rows, of Y ms since the load started` after the `viewmodel/fx` row (dcb, bitmaps.pak index, dcv, dco, dcn, dlu, dcc, dcl, dyl, dcf, att, tagindex, map.bin, lamp bake cpu, dcm; doorcoll / objcoll / doorfeat load once per campaign start). Tests pin the fallback structure and the OFF default (`tests/test_resident_retry.py`).
**One-boot recipe to chase it (the user runs it later).** Build the dev image with the switch ON: `make EXTRA_CFLAGS=-DLEVEL_RESIDENT_RETRY=1` (or edit the default for that one image; it must not go to a tester), boot a10a, die once, read the serial: a clean quick retry prints `RETRY: resident revert` and the LOADTIME rows of the revert; a failure prints `LOAD FAILED: ...` (free RAM next to the file size answers the heap hypothesis) or `RETRY: <why>: full reload`, and the game continues on the full path instead of the title. Report the serial lines; then fix the cause and flip the default.


## Soft self-shadow rework: every cutscene character, darker, FULL / LIGHT LIMBS, wide centred blob (2026-10-21, f2; dev image by 3d, boot pending)

User: "cannot see the soft shadows barely. Need more of them and the centres should be darker ... add more options to include full limbs and directional to lightsource (top-most option for light source) ... the blob shadow beneath should be wider and centred underneath them in soft shadow modes ... soft shadows rendering in all mode except performance in cutscenes."

**OpenCE (CONFIRMED, `<OpenCE checkout>/source`).**
- `objects/object_lights.c:2392-2406`: the shadow vector is the first distant light's direction scaled by radiosity accuracy^0.25, its horizontal part capped so the vector is at least 45 degrees down (k = -sqrt(1-h^2), or -0.707 with the horizontal part rescaled). The port's `objlight.c shadow_dir` (:176-183) is the same; `objlight.c:312-319, 349-372, 408` blend and step it.
- `render/render_objects.c:793-810`: `shadow_matrix` is built on that vector (up = shadow_vector). `:819-892` (`render_object_shadow_end`): the shadow is a box along the vector, 0.5 r above the centre to 4 r below, handed to `structure_render_shadow` (:887): only the BSP receives it. OpenCE objects never receive object shadows.
- So: the floor blob along the vector is source behaviour (the "16 CAST" family already leans along it). The soft limb self-shadow is NOT OpenCE at all (a Dreamcast feature from the user's rulings, as the head shadow before it); "directional to the light source" (LIGHT LIMBS) reuses OpenCE's shadow vector as the column axis, a port feature the user asked for, not source fidelity.

**Changes.** `level.c`: `shadow_soft_hero` now admits every non-Cortana, non-corpse `m->character` in a cutscene on any OBJECT SHADOWS value but OFF (was the Chief, Keyes, Johnson), `SOFT_CASTERS` 6 a frame (the opaque model pass order = nearest first). `head_ss_prepare` / `head_ss_part_vertices`: columns are now a basis (axis, u, w): per vertex 3 dots, per limb one subtract (t along the axis) rejects most limbs before the across-distance. A hero takes `sv_four_limbs` (head 12, neck 9, torso 6, arms 13, 14); another character its five largest `node_r` spheres (`sv_pick_nodes`). Value 2 (FULL LIMBS) up to `HEAD_SS_MAX` 14 columns (the five plus the next largest), value 3 (LIGHT LIMBS) the same along `L->shadow_dir` (`placement_lighting`, the light the shadow ray uses; no grid: down). Darker and bolder: `HEAD_SS_DARK` 0.6 -> 0.8 (core colour x0.2), `INNER` 0.7 -> 0.9, `OUTER` 1.8 -> 2.0, `LENGTH` 1.4 -> 1.8, full strength over the first `HEAD_SS_HOLD` 0.3 of it (it faded linearly from the limb). Blob: `head_ss_prepare` records the world XY middle of the posed limb spheres per soft caster (`soft_figures`); `shadow_prepare` puts the blob straight down from there (it was the bind pose box centre, leaning with 16 CAST values), `draw_shadows` widens it `SOFT_BLOB_SCALE` 1.9 at `SOFT_BLOB_INTENSITY` 0.85 (a volume hero keeps `HERO_BLOB_*` but takes the same centre; a 16 VOLUME hero's first ray keeps the light vector for its hard limbs). Cutscenes only: gameplay blobs and Balanced gameplay cost are untouched (`shadow_in_cutscene`). `menu.h/.c`: `VIDEO_SHADOW_COUNT` 11, values 9 FULL LIMBS and 10 LIGHT LIMBS appended (no saved index moved, no HALOCFG step, no preset moved: every preset keeps its value; `video_shadow_soft` is 1 on every value but OFF, 2, 3). `main.c` labels / hints. README Video settings, `docs/CONTROLS.md`, `menu_test.c`, `settings_test.c`.

**Cost (host estimate, NOT measured; the VERBOSE ms AI row "soft" is the number to read at the boot).** SH4 at 200 MHz: ~3 FIPR dots (~30 cycles) + ~8 cycles per limb rejected by t + ~45 cycles per limb that passes (sqrt, two smoothsteps, vec2 magnitude). Level 1 (5 columns) ~0.8 us a vertex, levels 2 / 3 (14 columns) ~1.6 us. A hero near 2500 vertices: ~2 ms at level 1, ~4 ms at levels 2 / 3; another character near 600 vertices ~0.5 ms / ~1 ms; six casters bound it at about 5 ms (level 1) to 9 ms (levels 2 / 3) in a busy cutscene. Before: five columns, hero only, a heavier per-limb path (vec3 sub + dot2 + sqrt for every limb in range). Balanced's cutscene cost therefore rises with the extra characters; gameplay does not change. If "soft" ms is too high at the boot, lower `SOFT_CASTERS`; do not claim 30 fps in cutscenes until it is read.

**Boot 1 of 2a33b5d, user 2026-10-21: "The shadows are beautiful" but Keyes had a shadow on his lower jaw all the time, too feathered, then "too dark, somewhere in between".** `HEAD_SS_DARK` 0.8 -> 0.65 (core x0.35), `INNER` / `OUTER` 0.9 / 2.0 -> 1.1 / 1.5 (narrow edge), `HOLD` 0.3 -> 0.5, `TOP` 0.5 -> 0.25. The head's column now starts at the neck's base (`head_ss_limb_t.from` = neck node 9 centre + `HEAD_SS_COLLAR` 0.8 x its radius, below the head's centre along the axis), and no limb's own vertices take its column (the head's ramp / `HEAD_SS_START` removed): the face, jaw and chin stay lit. HYPOTHESIS: node 9's sphere radius sets where the base sits; tune `HEAD_SS_COLLAR` at the boot if it starts too high / low.

**Presets (user 2026-10-21, after the same boot: "it being super performant, put 16 + light on Balanced and up ... the lowest soft on Performance"), HALOCFG v29.** Performance OBJECT SHADOWS OFF -> 16 + SOFT LIMBS, Balanced 16 + SOFT LIMBS -> 16 + LIGHT LIMBS, Fidelity 8 VOLUME -> 16 + LIGHT LIMBS, Xtreme 16 VOLUME -> 16 + LIGHT LIMBS (`VIDEO_SHADOW_DEFAULT` 10). INTERPRETATION of the speech-to-text: "16 + colour" = 16 + LIGHT LIMBS, "balanced+" = Balanced, Fidelity, Xtreme, "the lowest soft" = 16 + SOFT LIMBS (value 8); if the user meant the cheapest value with soft (4 blobs, value 1) for Performance, it is one table entry. Consequences: Fidelity and Xtreme no longer reserve the modifier list's VRAM (70-262 KB) or draw hard hero volumes by default (the HARD values stay selectable by hand); Performance now pays 16 floor rays in gameplay (it had none) plus the cutscene soft shade: cost to read at the boot. `settings.c`: `shadows28` holds each preset's v28 value, every older `old_preset_values` line reads old values as those, the last line (`version < 29`) moves them on, and a `version < 29` step in `settings_unpack` applies it; `settings_test.c` covers a v28 save of each old preset (loads as the preset) and a hand-picked mix (keeps its shadows).

**Boot checks.** Balanced a10 / x10 cutscene: soft shade on the Chief AND the marines / technicians (not only the heroes), core dark enough to read, no flicker; blob wide and under the body (walk cycle too, not off to one side); value 9: leg and forearm shade; value 10: shade leans with the room's light, no pop when the light blends. Performance: no soft shade, no blob change. Read "soft" ms in DEBUG INFO VERBOSE.

## World Series shadows: the hero's own mesh as the shadow volume (2026-10-22, f2; code only, boot pending)

User: add John Brooks' (World Series Baseball 2K2, Dreamcast) character self-shadowing as another OBJECT SHADOWS value, "World Series". His source is a commercial game's and this repository is going public, so only the technique is implemented (lead's licence gate); trace, design, limits, hypotheses and boot checks: docs/archive/campaign/CAMPAIGN_PRESENTATION.md "World Series shadows". Summary: OBJECT SHADOWS value 11 (top, appended, no HALOCFG step, in no preset): in cutscenes each hero's posed FAR mesh (OpenCE render_objects.c:666-679, the shadow pass draws a lower LOD) gives one modifier volume per skeleton node (lit triangles + walls on the lit boundary + the lit triangles dropped to the floor plane), `src/shadow_mesh.c` (host tested), `level.c ws_capture` / `ws_send`. ESTIMATES, not measured: about 230 modifier triangles and 15 KB of TA buffer a Chief against 280 for the limb prisms; 0.3-0.6 ms a hero of CPU. Read at the boot: VERBOSE GPU row `VOL ... n hero m mesh x.xxms` (the capture cost), frame time against 16 + LIGHT LIMBS in the same cutscene shot, and whether Keyes, Johnson and the marines stay under the mesh limits (`mesh` below `hero` = they fall back to limb prisms). Tune: `SM_BIAS` (0.02 wu), `WS_HEROES` (4), the soft 3 of the value.

## World Series shadows: the tinted shadow (Brooks' two-volume mode) costed and rejected (2026-10-22, f2; docs only)

The user gave permission to use John Brooks' World Series 2K2 files and publishing was confirmed (the files are in `third_party/JBrooksBSI/`). His in-shadow tint (0.41 / 0.41 / 0.45 face colour) uses the PVR's two-volume mode, which this engine cannot take: KOS normal-modifier mode is 64 B vertices (`pvr_vertex_tpcm_t`) against our 32 B `pvr_vertex_t`; the BSP floor is the main receiver and the TA vertex buffer is already about 1.92 of 2 MiB, so its vertex budget would roughly halve (plus a second header per texture); heroes-only would tint the body but not the floor. His vertices are intensity mode (one float, colours in the header); ours are per-vertex RGB, which intensity mode cannot hold. CPU: about 30% more bytes through the store queue per receiver vertex (estimate, not measured). His lit test from vertex brightness is free for him (he lights the mesh he shadows) but not for our separate far mesh. Decision (lead, 2026-10-22): no tint, no brightness test, our world-space finite volumes stay. Copied or derived from his files: nothing (`src/shadow_mesh.c/.h` are written from the description). Two ideas of his wait for the boot numbers (VERBOSE VOL row: mesh heroes, mesh ms): streaming the volume triangles through the store queue in SH4 assembly (ours is `pvr_prim` per triangle), and a depth push in screen space instead of `SM_BIAS` along the light.

## World Series shadows, piece 3: Brooks' own method, WORLD SERIES (LOW) (2026-10-22, f2; code only, boot pending)

The user's direct order (2026-10-22) for "the World Series actual shadow method", its colour, limbs and softer grey, with a LOW / HIGH choice; it stands over the earlier no-tint ruling above (lead, 2026-10-22). Derived from `third_party/JBrooksBSI/WorldSeries2K2/Render.c` (Ren_ShadowNonMorph :1066-1170, Ren_ShadowStrips :379-990), used with permission by John Brooks; the files are not edited. Copied ideas and numbers: every triangle casts (no lit test), one apex per volume 1e8 px down the screen (`SM_APEX_REACH`), every 1/w times 499 / 500 (`SM_PUSH`), the apex at the reference depth, the ambient-only in-shadow light (0.40, here the 0.6 floor `WS_SHADE_MIN`) and the 0.41 / 0.41 / 0.45 face colour (`ws_tint`). Not copied: his assembly, the strip format, the Katana calls. The first version's lit volumes, walls, floor plane and `SM_BIAS` / `SM_MARGIN` are gone; trace and adaptations: docs/archive/campaign/CAMPAIGN_PRESENTATION.md "World Series shadows". ESTIMATES: about 250 modifier triangles (~16 KB TA) a Chief, CPU about the first version's (no lit test, no floor extrusion; one projection per vertex). Read at boot: VERBOSE `VOL` row (`mesh` heroes, `mesh` ms), frame time against FOGGY HILL.

## World Series shadows, piece 4: WORLD SERIES (HIGH), the two-volume tint (2026-10-22, f2; code only, boot pending)

The user's order (2026-10-22, "do both but offer (Low/High)") reverses the earlier rejection of the tint above, knowing its cost. Derived from Brooks' Render.c (KMY_OBJ_SHADOW_POLYGON receivers, the in-shadow parameter set), used with permission by John Brooks. Value 12, appended (no HALOCFG step), opt-in only. Receivers (the opaque BSP, the heroes' opaque parts) become PVR two-volume polygons: header `PVR_TA_CMD_MODIFIERMODE` + inside words, 64 B `pvr_vertex_tpcm_t` vertices, inside colour x 0.55 / 0.55 / 0.60 (`ws_inside`). COST (by construction, not measured): a receiver vertex is 64 B, two units of `LIST_VERTEX_BUDGET` 30000, so the floor's share holds about 15,000 vertices; CPU one more 32 B store-queue write per receiver vertex (~30% more bytes through the SQ for the BSP walk). Read at boot: VOL row `m2` (two-volume vertices a frame) and the VTX peak KB against WORLD SERIES (LOW) in the same cutscene shot; any torn polygon = a 64 B vertex after a 32 B header (the `ta_mod2` switch, `level_prim`). The BSP stream with any other value is unchanged (`chunk_strips_base` / `_generic` untouched, the 64 B loops are separate copies).

## World Series shadows, piece 5: the holes (2026-10-22, f2; code, boot pending)

The user's boot of batch 9: hard triangular holes across Captain Keyes' face, neck and chest on WORLD SERIES. Host reproduction (`ws_holes.py`, <scratch>\dc-halo-f2; Python / numpy, the a10 models.pak far (317 triangles) and near (1204) meshes of Keyes in the bind pose, a 60 degree camera, the light (0.30, 0.20, -0.93); the PVR's parity rule: a volume face in front of the receiver toggles). BEFORE (Brooks' screen sweep, the hero's own parts receiving): full figure at 2 wu: 22 volumes / 642 modifier triangles, 565 of 1,674 near-mesh pixels (33.8 %) inside their own columns, floor pixels shadowed 81 of 41,206 (0.2 %, a sliver at the feet); close-up at 0.55 wu: 1,790 of 11,076 (16.2 %), floor 0. Cause: a column sweeps at its triangle's constant depth (the apex is 1e8 px away), so it shades whatever lies at that depth downstream on the screen: the same body's neck, chest and legs (the holes), and a floor only when the camera looks down on it (Brooks' baseball camera). AFTER: the first version's world space extrusion (lit triangles of each node dropped along the light to the floor plane) gives a body-shaped floor shadow (239 px at the full figure, a foreshortened outline) and the hero's parts no longer take the volume, so 0 % of its own pixels are shadowed by it. The numbers are a bind pose at one light: the boot is the check (VERBOSE VOL row, a cutscene close-up of Keyes). Derived-code note: the screen sweep was written from third_party/JBrooksBSI Render.c (Ren_ShadowStrips) and has been removed again; `shadow_mesh.c` is the first version's, written from the description.

## Cutscene-only 512 px base maps of the Chief and Cortana (hero512, 2026-10-22, f2; code only, boot pending)

User rulings 2026-10-22: "512 VQ is allowed for CHIEF and Cortana EXCEPTION for their base textures in cutscenes ONLY", "512x512 when camera within 1 wu, mips for VRAM allowance beyond", "Performance yeah keep it low", "Balanced+ can receive the 512vq". Lead's rulings: a SECOND pak entry (gameplay textures byte for byte unchanged), distance = camera to the character's surface (centre less bounding radius), hysteresis 1.0 / 1.5 wu. OpenCE: `rasterizer_xbox.c rasterizer_set_texture` binds a shader's base map at its authored size, so this moves toward OpenCE; the departure is the cutscene-only, near-only residency (a ~1.8 MB pool at 640x480).

What: `convert_bitmaps.py` bakes the Chief's `cyborg` map (tint and import override applied as for the gameplay entry) at 512 px, full mip chain, VQ with its own 24-pass codebook, as data index 0xB0 of the same tag (`encode_hero512`, `hero512_entry`); `apply_preferred_models.py` does the same for Cortana's H2 `cortana.png` (512 px in her package; her gameplay entry was 128 px, 256 px since her ruling 2026-10-27, `GAMEPLAY_SIDE_PREFERRED`). Both: 2048 B codebook + 87,382 B of indices = 89,430 B (host-checked in `tests/test_hero512.py`), against 23.9 KB for the Chief's 256 px and now also Cortana's 256 px gameplay maps (7.5 KB at her old 128 px: +16 KB VRAM and disc on a10, b40, c40, d40). `level.c hero512_*` reads the entry into RAM while a cutscene loads (`preload_model_textures` for a baked one, the `cinematic_on` event for an in-level one), `hero512_frame` (render_world, once a frame) puts it into VRAM when the nearest surface was within 1.0 wu last frame and the pool keeps 32 KB (baked) / 192 KB (in-level, `FIT_SLACK`) free, frees it after 20 frames beyond 1.5 wu (render_drain first), and drops everything when the cutscene ends or the preset is Performance; `hero512_pick` (draw_regions) hands a part the resident map. Nothing else reaches it: `texture_for_scope`, `texcap.h` and every gameplay path are unchanged.

Costs (ESTIMATES, not measured): VRAM +89 KB per resident map (Chief + Cortana worst case +179 KB of the ~1.8 MB pool, only while near; the VERBOSE TEX row shows it); RAM +89 KB per map during the cutscene, transient (a10 and x10 cutscenes: Chief + Cortana up to +179 KB on the PEAK RAM row; a30's crash cutscene, in-level: Chief only +89 KB; freed when the cutscene ends); disc +89 KB a map (Chief, ten maps) + 89 KB (Cortana, a10 and d40) = ~1.07 MB; CPU: one slot loop a frame, one ~89 KB copy when she/he comes near or goes far (the pool copy, no disc read). The Chief's and Cortana's 256 px gameplay levels stay resident as before (the 512 map is added on top), so the pool at the end of a cutscene is what it was.

To rebuild (the build owner): bitmaps.pak of every map that has the Chief (`convert_bitmaps.py --map <m> --only-tag <cyborg tag>`) and, for a10 and d40, the preferred-models step from a fresh models build (the already-applied branch of `apply_preferred_models.apply` keeps the old bitmaps). A map without the 0xB0 entry changes nothing.

Boot checks: a10 cryo/bridge cutscene, Balanced: the Chief's armour and Cortana sharper in close-ups (VERBOSE TEX row: resident KB rises ~89 KB per map while near, falls back after the camera leaves); no hitch when the camera comes in; Performance: no change; gameplay Chief (Warthog seat) and the other texture rows byte-identical; `UPFAIL` unchanged.

## Disc reads unbuffered + LOADTIME read counts (D0 + D1, 2026-10-22, 47; code only, boot pending)

**Why.** KOS's iso9660 gives stdio a 512 B buffer (`fs_iso9660.c` `st_blksize = 512`), so every loader's `fread` turned each 2 KB sector into its own single-sector GD-ROM command; KOS's multi-sector DMA / CD stream path (a 32 B aligned destination from a sector boundary) was never reached. Plan, OpenCE trace and census: [plans/DISC_LOAD_PLAN.md](archive/campaign/DISC_LOAD_PLAN.md). OpenCE reads a map as one tag-data read plus one read per BSP (`cache_files.c:1266`, `:1378`); this changes only how the port's existing reads reach the drive, not what is read.
**Change.** `src/discio.c` (`disc_fopen` unbuffered, `disc_fread` head-to-sector then direct or 16 KB bounce), `src/discio_route.h` included last by the 20 loader files, `loading_read` chunks end on sector boundaries, LOADTIME rows gain `disc N reads K KB  screen S ms`, a `disc since the last mark` row at each mark and a `disc this load` total. Kill switch `-DDISC_UNBUFFERED=0` (old stdio path). Streams (music, dialogue, sfx clip paks, video) unchanged.
**Numbers: BOOT PENDING.** No gain is claimed. Boot recipe: a10a, walk to a10b (BSP switch), die once; send the serial `LOADTIME` rows. For a before / after, the same with an image built `make EXTRA_CFLAGS=-DDISC_UNBUFFERED=0` (never to a tester): KB per phase must match, phase ms should drop.

## Disc load-order sort file (D2, 2026-10-22, 47; build only, boot pending)

**Why.** mkdcdisc 0.0.4 lays a map's files out alphabetically (`anims.pak, audio/, bitmaps.pak, bsp/, ...`), so one BSP load seeks across the whole map block (plan: [plans/DISC_LOAD_PLAN.md](archive/campaign/DISC_LOAD_PLAN.md) D2).
**Change.** `tools/disc_sort.py` writes `<image>.sort.txt` (one weight per staged file, load order: boot files, then per map the campaign-start files, each BSP's files in scenario order, the paks, sfx, the streams last); `make disc` passes it as `-S`. Kill switch `DISC_SORT=0` (the old alphabetical order). The runtime and the file formats are unchanged.
**Numbers: BOOT PENDING.** No gain is claimed. A/B: two images of the same build, `DISC_SORT=1` (default) and `DISC_SORT=0`, the same walk as above; the `LOADTIME` rows (disc reads, KB, ms per phase) differ only by seek time, the KB must match.

## Character near floor (2026-10-22, 66; the lead's go on the user's rulings; boot pending)

**Why.** The user, on a10's hangar cutscene (two rows of armoured marines close to the camera, blocky heads, "a pointy white hat"): "Far is way too
scary for LOD low... never show that up close"; her ruling of the same day: the far model never up close. Two port rules drew the far mesh (super
low) at any range: the 2026-10-18 character LOD rule (above: `actor_tris_low`, the WHOLE frame over 5000 triangles, world included, turns every
non-hero character far; 20 marines at the low cut are 11,160 triangles alone and 20 at the far cut plus the hangar stay over 4000, so the latch
never let go, at every OBJECT DETAIL value, cutscenes included) and OBJECT DETAIL Performance in gameplay (`all_cards` + `always_far`: every
actor a card or its far mesh at any range, so the signed-off Performance low cut was never drawn in gameplay).

**OpenCE.** `source/models/models.c:1059-1063` render_model walks the geometry slots from the highest down while the projected diameter is below
the slot's `detail_cutoff_pixels`; super low (index 0) only below `detail_cutoff_pixels[1]`; `:991` draws nothing below `[0]`;
`render/render_objects.c:456-467` object_get_level_of_detail_pixels measures the bounding sphere's diameter (a cinematic movie star REAL_MAX).
The tag's cutoffs (Invader names the fields in reverse): marines 30 px, Elites, Grunts, Jackals 50 px; crewman, pilot, hunter, engineer, monitor,
captain_ingame, fatigues 0 (one geometry in every slot); the Flood combat forms reach only their medium (their index 1 cutoff is 0).

**Change (moves the port TOWARD OpenCE).** `convert_models.py CHARACTER_FLOOR`: a non-hero biped model with `detail_cutoff_pixels[1] > 0` gets
a far head in its DCMD tier table (`model_tier.h`: far_pixels = that cutoff, radius = the biped's bounding radius, one -1 word per permutation,
so no tier geometry). `level.c draw_models`: `character_floor` + `model_tier_far` = OpenCE's switch; inside it (`floor_near`) impostor_choose
gives no card from the port's own rules (Performance all_cards, the card distance, size and budget cards) and no far mesh (always_far, the budget
half, LOD pressure), and the character LOD rule (12 wu / 5000 triangles) is off for these characters (`placement_lod_in_t.character` 0). Past it:
super low, or a card where the port's rules pick one. Still deciding inside the floor: a forced card (REPRESENTATION card), the mesh range
(`beyond_mesh`, the DRAW DISTANCE), a full list (`list_full`: keep_far / shooters keep the lowest mesh), the editor's per-instance HIGH / LOW.
The Chief and the vehicles keep their path (`halo_lod_far` forces the far mesh). Models without the head (cutoff 0) keep every old rule.

| Model (bipd bounding radius, cutoff) | Floor (focal 457, 35 degree half field) |
| --- | ---: |
| marine, armoured marine (0.40 wu, 30 px) | 12.2 wu |
| Elite (0.44, 50) | 8.0 wu |
| Grunt (0.48, 50) | 8.8 wu |
| Jackal (0.45, 50) | 8.2 wu |

Screen size of a marine (bounding diameter / about 0.6 wu standing): 2 wu 183 / 137 px, 5 wu 73 / 55, 8 wu 46 / 34, 10 wu 37 / 27, 12.2 wu 30 / 22,
15 wu 24 / 18, 20 wu 18 / 14, 30 wu 12 / 9, 40 wu 9 / 7.

**Cost (estimates; SH4 2.4-3.2 us per model vertex, Boot C/D).** Blobs as built (a10, base permutation of each region, triangles / list vertices):
armoured marine Performance low cut 558 / 708, Balanced medium cut 834 / 1069, Fidelity high cut 1018 / 1196, far cut 258 / 434; marine (QEM
near) 1008 / 785 vs far 314 / 385; Elite 1199 / 1302 vs 368 / 795; Grunt 1204 / 1289 vs 344 / 440; Jackal 1258 / 1662 vs 597 / 832.

| Hangar, 20 armoured marines inside the floor | Triangles | Vertices | vs all far |
| --- | ---: | ---: | ---: |
| all far (before) | 5,160 | 8,680 | |
| Performance (low cut) | 11,160 | 14,160 | +5,480 = +13-18 ms |
| Balanced (medium cut) | 16,680 | 21,380 | +12,700 = +30-41 ms |
| Fidelity / Xtreme (high cut) | 20,360 | 23,920 | +15,240 = +36-49 ms |

Piece B (distance bands: Halo's low between 5 wu and the floor) is the planned buy-back for Balanced and up. Crewmen (the opening bridge) do not
change: their one geometry is near and far. **VERBOSE** gains a CHARS row (both modes): non-hero characters of the last opaque pass drawn near /
far / card, how many near ones the floor kept (the port's rules alone would have drawn them far or as a card), their list vertices, and the
latch: the boot report shows what the floor costs.

**Also (the hat).** The pointy white hat is the armoured marine's far HAND CUT of the two capped heads (geometries 35 head_marcus_cap and 60
sgt_johnson: the 30-triangle cap folded into 16). `convert_models.py CUT_REJECTS` leaves those two cuts out, so Halo's own super low head is
drawn (88 triangles each, +30 / +30 on those two perms); [docs/archive/graphics/PROP_REDUCTIONS.md](archive/graphics/PROP_REDUCTIONS.md). Not the cause: the eyes shader's UV blink
(`eyes_marcus`, v by 'a out' x -0.06): Bungie's capped heads put most of the head on that shader in every slot below super high, and OpenCE moves
every triangle of the shader, so it stays as OpenCE draws it.

**Performance near = Halo's own low (patch 2, 66).** `convert_models.py LOW_TIER_UNCUT`: an uncut non-hero character stores Halo's own
lowest drawn slot whole as its models.pak (Performance) blob (`opence_low_slot`: the highest index whose cutoff is 0 at the bottom of
models.c:1059-1063's walk, so Halo's low; the Flood combat forms' medium), the model as before in models_b / models_f (Balanced, Fidelity,
Xtreme: unchanged bytes, so the per-BSP floors, which count a character's heaviest tier, do not move). Near triangles at Performance:
marine 1008 -> 460, Elite 1199 -> 573, Grunt 1204 -> 734, Jackal 1258 -> 940; crewman, pilot, Hunter and the other one-geometry models
unchanged. The side paks carry the old blob twice per character (Balanced and Fidelity files), disc bytes only.

**Needs** a rebuild of every map's models (the far head is a few dozen bytes per character model; the model crc changes, so the impostor
cards and scripted cards rebake) and a boot: VERBOSE CHARS and FRAME in a10's hangar and bridge at Performance and Balanced.

**The Jackal: two tiers and the card (her ruling 2026-11-10, #254, F-B13-JACKAL-TIERS; DEPARTURE).** REVERSED 2026-11-13 (her ruling, "Flood carrier, combat human, combat elite, and Jackal: these all need to follow grunts, elites. Period."): the world-distance switch below is gone (MODEL_TIER_NEAR_WU, model_tier_near_wu and model_tier_far_wu_hold removed). These four follow the grunts and elites: OBJECT DETAIL BALANCED draws the aimed hostile and the nearest hostile near, at most 2 (balanced_near.h, BALANCED_NEAR_MAX 2, 0.5 s hold), the rest on the far mesh; Performance, Fidelity and Xtreme use OpenCE's pixel switch (far head 50 px, CHARACTER_FAR_HEAD; models.c:1059-1063). "These guys tank the framerate
everywhere"; her budget about 6,000 polygons on screen for 30 fps. Near is Halo's super low, whole, at every OBJECT DETAIL (525 triangles
drawn, base head and shield); far is Cortana's sealed cut of it with both heads Halo's own (349 drawn; import/3d jackal_far.obj on a30, a50,
b30, b40, c10, c40, d20). In gameplay the switch is a world distance per OBJECT DETAIL, not the pixels and not the 12.2 wu floor:
Performance 4, Balanced 5, Fidelity 6, Xtreme 7 wu (model_tier.h `model_tier_near_wu`, hold 0.25 wu). DRAW DISTANCE moves only the card and
the hide. Cutscenes and the viewer keep OpenCE's switch. The Balanced near set does not ask the Jackal. 8 Jackals in view at Balanced, 1 near
and 7 far: about 2,970 triangles (today's near blob alone was a budget cut of Halo's best geometry inside 12.2 wu). RAM, a30 bake: the
Jackal blob 86,618 B (Balanced, Fidelity, Xtreme side paks) or 71,984 B (Performance) becomes 53,072 B in models.pak for every OBJECT
DETAIL: about -33.5 KB a Jackal map (-18.9 KB at Performance); the side paks lose its row. Code: level.o text +376 B campaign, +540 B MP.

## World Series shadows, piece 6: the mesh for every character (2026-10-23, f2; code, boot pending)

**Why.** The lead's brief (her request 2026-10-23: the WORLD SERIES shapes "look like HEDGEHOG", the shadow should look like an approximation of the model and meet the feet, as in SoulCalibur on the Dreamcast). Measured on the host (`<scratch>\dc-halo-f2`: `ws_census2.py` over every a10 .. d40 models.pak and tier pak, `ws_prism.py`, `ws_proxy.py`, `ws_levels.py`; bind pose, the far geometry `ws_capture` walks (every region's first permutation, the opaque parts), worst of 4-5 light directions, a 1 cm floor grid). CORRECTED 2026-10-23: the first version of these numbers read the first permutation of each model only, a piece of the multi-region characters (the crewman's arms, the marine's arms) and of the vehicles; Keyes and the Chief are one region and did not change. With `shadow_mesh.h`'s old caps (192 vertices, 320 triangles, 160 lit, 224 wall edges) only marine_armored (far 206 triangles, 114 lit / 158 edges) and the Flood infection form got their mesh; every other character drew the HEDGEHOG limb prisms (one hexagon of 0.6 x node radius per node, the 14 largest nodes, 280 modifier triangles) under the WORLD SERIES name, LOW and HIGH alike (same capture): Keyes 312 triangles / 203 lit / 278 edges, the Chief 313 / 162 / 150 (a hair over 160), marine 314 / 169 / 225, jackal 382 / 202 / 283, elite 368 / 194 / 290, grunt 344 / 174 / 234, crewman 955 / 545 / 445 (its far geometry is its near), pilot 2023 / 1181 / 756, Cortana, Johnson, engineer, hunter, flood carrier and captain, sentinel, the Flood combat forms; the vehicles too (warthog 372 / 177 / 188, scorpion 331 / 163 / 173, pelican 470 / 241 / 243, turret 860 / 429 / 290). The tier paks change only the near geometry, so the table holds for every OBJECT DETAIL.
**Prisms against the true silhouette (near mesh dropped along the light, intersection over union).** Keyes 0.66 / 0.64 / 0.58 (light straight down / 45 / 30 degrees of elevation), 35 % of the true shadow missed at 30; the Chief 0.72 / 0.68 / 0.65; the elite 0.80 / 0.62 / 0.58. No foot offset exists in the code: a prism starts under its node sphere's centre and runs to the plane; its foot node is among the 14 largest only for some models (Keyes: lowest centre 1.7 cm above the sole, the Chief 3.4 cm, the elite 4.9 cm: 61 to 87 % of the sole covered).
**Change.** The walk is clustered (`shadow_mesh.h` header, `sm_begin_cell`, `sm_cell_size`, `sm_cell_key`, `sm_vertex` mean, `sm_triangle` repeats), `level.c ws_capture` loops the cell level up until `sm_light` accepts the mesh (`model_t.ws_level`), caps now 100 lit / 180 edges (a hero is at most 560 modifier triangles against `SV_FRAME_TRIS` 1536). Corrected prototype result (the same level ladder and caps on the host, `ws_levels.py`; IoU light straight down / 45 / 30): every character settles at level 0 to 6: Keyes level 4 (cell 4.6 cm), 87 lit, 156 edges, 486 modifier triangles, 0.73 / 0.76 / 0.78; the Chief level 5, 408 triangles, 0.80 / 0.73 / 0.72; marine level 4, 474, 0.86 / 0.85 / 0.87; marine_armored level 4, 452, 0.73 / 0.76 / 0.79; pilot level 6, 496, 0.77 / 0.60 / 0.59; grunt level 4, 360, 0.64 / 0.66 / 0.62; jackal level 6, 346, 0.67 / 0.57 / 0.53; the crewman level 5, 390, 0.53 / 0.40 / 0.37.
**Not fixed, measured.** Clustering is not always the better shape: for the elite the clustered far mesh (level 5: 0.73 / 0.46 / 0.45) is WORSE than the old prisms (0.80 / 0.62 / 0.58), and the crewman (0.53 / 0.40 / 0.37, its far geometry is its 955 triangle near mesh squeezed to the caps) and the pilot, Johnson, hunter (far = near, 1000+ triangles) lose most to the cells. Clustering the NEAR mesh instead (`ws_levels_near.py`): Keyes 0.62 / 0.44 / 0.41, the Chief 0.68 / 0.43 / 0.43, elite 0.70 / 0.49 / 0.47, grunt 0.77 / 0.67 / 0.62, marine 0.79 / 0.61 / 0.60, jackal 0.67 / 0.51 / 0.48: no better than the far mesh overall. A per-model source that is built for the shape (the crewman shadow proxy retargeted by node name, `f2_ws_proxy`) is the next step.
**Boot checks.** WORLD SERIES (LOW), a10 cryo / bridge: VERBOSE GPU row `hero n mesh m`: m now equals n for the Chief, Keyes, Johnson (before: 0 for most); the shadow has the body's outline and starts at the feet; `ws` ms (the mesh walk) for the Chief and Keyes against the same shot before; with three or more heroes in view the third falls back to prisms (budget).

## Vehicle shadows always on (2026-10-23, f2; code, boot pending)

Her order via the lead: "Vehicles ALWAYS get a shadow, not counted toward the shadow cap. There are not that many vehicles." Before: a vehicle's feathered box went through the same `shadow_enqueue` as the characters (`level.c`), the nearest `shadow_cap` (16) of ALL casters, so 16 characters nearer than a vehicle pushed its box out. Now `shadow.h shadow_queue_add` keeps two kinds in one nearest-first queue: the nearest `shadow_cap` characters (as before, host tested to give the same 16 as the old insertion) and the nearest `SHADOW_VEHICLES` (8) vehicles, a full kind replacing its own farthest only. The queue grows 16 -> 24 entries (`shadow_queue_t` +1 byte, 24 x 16 B), and `draw_shadows` runs two passes, boxes first, so the list's `verts_left > 12` stop cannot starve them: a box is one quad (4 vertices), 8 boxes are at most 32 vertices a frame, the characters' 16 discs 64. In range = what the opaque pass draws (`mode != IMPOSTOR_DRAW_NONE`, the `placement_reach` culls): a vehicle beyond its draw range has no shadow because it is not drawn. Every mode but OFF (`shadow_cap` 0). Riders still cast none. No VRAM, no pak change. Boot check: a10 / a30 with 16+ characters near a Warthog, FAIRY or ITALIAN: the Warthog's box is there; VERBOSE shadow counts unchanged otherwise.

## CALIBUR: HEDGEHOG becomes the mesh volume, the 1 wu range, FAIRY beyond it (2026-10-23, f2; code, boot pending)

Her orders via the lead (2026-10-23): "Update Hedgehog to do the same as World Series (use the far/near model, projected as a volume) instead of the geometric shapes ... Rename it CALIBUR ... ONE value"; "as for Calibur and World Series shadows ... only show within certain wu for any character or vehicle (1 wu), otherwise prefer fairy settings beyond and regular blobs for vehicles"; the lead's note that the prisms should go from WORLD SERIES too.
- **Values.** CALIBUR = stored index 7 (HEDGEHOG (HIGH)'s; no HALOCFG step, no index moved); 5 and 6 (HEDGEHOG (LOW) / (MED)) stay in the tables as DEPRECATED and `video_shadow_kept` loads them as 7 (tested in settings_test from every older version). The menu: OFF, ITALIAN, FAIRY, FOGGY HILL, CALIBUR, WORLD SERIES (LOW), (HIGH) (`VIDEO_SHADOW_MENU` 7; the viewer's SHADOW row too, default WORLD SERIES (LOW) at position 5).
- **Volume.** `video_shadow_mesh[7] = 3`: CALIBUR rides WORLD SERIES' capture (`ws_capture`, the clustered far mesh, PERF_NOTES piece 6). Every `m->character` in a cutscene within the range is a volume candidate (the old hero rule, Chief / Keyes / Johnson / speaking, applies to no mesh value). `sv_limb` is no longer called for a mesh value and a mesh-less character no longer draws prisms (WORLD SERIES too, the lead's note b): no slot, no budget, a corner behind the near plane = `q->volume` 0 = FAIRY's cones for the six nearest of those, the round blob for the rest. `sv_caster` (the octagon prism of non-hero casters) is not called either. Nothing else calls `sv_limb` / `sv_caster` now; the functions and `shadow_hero_capture`'s limb picks stay (no deletion without asking).
- **Look.** `shadow_calibur_scale` (`shadow.h`): the cheap shadow factor is `1 - 0.70 x min(1, OpenCE intensity x fade)`, so the full shadow keeps 30 % of the lit floor. Measured on her SoulCalibur screenshot: shadowed floor luminance 19 against 64-100 lit (20-30 %; one frame). 30 % is the top of that range and well above `SV_SCALE_MIN` 0.4's replacement need: the old floor of 0.4 was a "near-black reads as a hole" guard for a hard edge at OpenCE's shadow colour; the volumes' PVR edge at 30 % reads as in SoulCalibur's own, but it is untried on the Dreamcast: HYPOTHESIS, boot. No tint, no halo blob under the body (`q->volume` 1), the soft limb shade of HEDGEHOG kept (`video_shadow_soft` 1).
- **Range.** `shadow.h SHADOW_VOLUME_RANGE` 1.0 wu (ONE constant), measured as the queue measures: `dist2`, camera to the placement's origin. The Chief is 0.64-0.70 wu tall: at 1 wu a 56 degree lens fills about two thirds of the screen with him, at 2 wu a third (an estimate from the field of view; the cutscene lens is not read here), so 1 wu keeps the volume for close and medium shots, not for the wide ones. Hysteresis: a caster that was inside last frame leaves at 1.2 x the range (a volume cannot be half transparent; the hand over is a band, no flicker on the line; nothing fades). The viewer has no range: its orbit starts at `radius x 1.15 / half tan` (the viewer lens is 70 degrees wide, 55 high: 2.2 radii, about 1 wu for a character, so on the range line, and 4 wu for a 2 wu vehicle) and runs to six radii, so a range would hide the volume at the framing it opens with. Cost of the range: only the characters inside it are captured (`shadow_hero_of` takes `dist2`): in a typical cutscene one to three bodies, so the 1,536 triangle frame budget and the 4 mesh slots are not the limit any more; a body at 560 triangles (the caps 100 lit / 180 edges) allows two whole, three fit when two are small. The caps could be loosened inside the radius (host prototype, 160 lit / 300 edges: Keyes 0.73-0.77 -> 0.81-0.83 at 776 modifier triangles, the Chief 0.72-0.80 -> 0.87-0.90 at 556, Johnson 0.52-0.68 -> 0.78-0.85 at 744, crewman 0.83-0.89 -> 0.91-0.93 at 488): two such bodies fill SV_FRAME_TRIS 1536, a third would fall back to the cones; not done, her call.
- **FAIRY beyond.** `video_shadow_fairy` 2 for CALIBUR and both WORLD SERIES values (FOGGY HILL's rule: `shadow_fairy_choice`). `fairy_capture` already runs for the nearest characters; its slots are 6 + 4 (`FAIRY_CAPTURES`) so the volume characters, which take the first slots, do not starve the six beyond the range. CPU: two node transforms a captured character (tiny, up to 4 more a frame); VRAM: the 2 KB cone texture is uploaded for every shadow value already (`shadow_tex_ready`). `draw_shadows` skips the cone choice for a volume character on WORLD SERIES (it keeps its halo blob) and for CALIBUR's `q->volume` 1 (no disc). Gameplay: the volume values are cutscene and viewer only (user ruling 2026-10-21), so in gameplay CALIBUR and WORLD SERIES are FAIRY's cones for the six nearest and the leaning blob for the rest, vehicles their box (before: round blobs for 16 casters). Extending the volumes to gameplay is not done: the mesh walk (all the far vertices, skinned, every frame) is not free.
- **Boot checks.** CALIBUR in an a10 cutscene: a character within 1 wu casts a dark, even body outline from the feet, cones beyond; the VERBOSE VOL row `hero n mesh m` counts the bodies on a volume; the line at 1 wu does not flicker; Cortana and the corpses keep blobs; WORLD SERIES the same with its softer grey; the viewer: CALIBUR shows the volume at the opening distance.

## Vehicle volumes: CALIBUR (HIGH), WORLD SERIES (HIGH) / (COLOUR) (2026-10-23, f2; code, boot pending)

Her order via the lead: "as for Calibur and World Series shadows, give vehicles shadows too. Offer it as new Low/High in shadow settings for both."
- **Menu.** OFF, ITALIAN, FAIRY, FOGGY HILL, CALIBUR (LOW), CALIBUR (HIGH), WORLD SERIES (LOW), WORLD SERIES (HIGH), WORLD SERIES (COLOUR) (`VIDEO_SHADOW_MENU` 9). Stored indices: 7 CALIBUR (LOW), 13 CALIBUR (HIGH) (new), 11 WORLD SERIES (LOW), 14 WORLD SERIES (HIGH) (new), 12 WORLD SERIES (COLOUR) = what was "(HIGH)": Brooks' tint. No index moved, no HALOCFG step (11 and 12 were appended without one, 13 and 14 the same); a saved 12 keeps its tint and gains the vehicle volumes. Why not the lead's four WS rows: (HIGH) was already the tint (64 B vertices, the floor's TA budget halves), a different axis from "vehicles"; making (HIGH) mean vehicles for both families and renaming the tint COLOUR keeps the saved value's behaviour, gives the same LOW / HIGH meaning to CALIBUR and WORLD SERIES, and puts the dearest option last. Tint plus no vehicles is not offered (the tint is Brooks' look, vehicles are small next to its TA cost).
- **Which vehicles, what they weigh** (corrected 2026-10-23: the first table read one permutation of each model, the Warthog "24 triangle box" was one region; `ws_census_veh.py`, `ws_levels.py`: the a10..a50 paks, far LOD = what `ws_capture` walks, every region, caps 100 lit / 180 edges, bind pose; IoU = the far body's floor silhouette against the near mesh's, light straight down / 45 / 30): warthog 372 triangles / 253 vertices (level 2, 328 modifier triangles, IoU 0.81 / 0.69 / 0.61), banshee 181 / 93 (level 0, 340, 0.79 / 0.88 / 0.95), ghost 240 / 154 (level 1, 292, 0.78 / 0.64 / 0.68), scorpion 331 / 241 (level 3, 346, 0.57 / 0.60 / 0.62), wraith 415 / 226 (level 3, 268, 0.67 / 0.58 / 0.46), pelican 470 / 297 (level 2, 268, 0.67 / 0.63 / 0.61), dropship 497 / 269 (level 2, 272, 0.64 / 0.69 / 0.64), gun turret 860 / 461 (level 3, 378, 0.72 / 0.70 / 0.67), fighterbomber 2460 / 1344 (level 2, 180, 0.45 / 0.40 / 0.38). None is too heavy to project: the clustering fits every one inside the character caps (180-378 modifier triangles, at most 48 volumes). The shape is the cost: the fighterbomber, wraith and scorpion lose the most to the cells. An offline proxy from the near cut (convert_models.py, ~2-3 KB a model) would fix the worst; not done.
- **Range from the hull.** `shadow_vehicle_of`: `sqrt(dist2) - m->radius x scale`, the characters' hysteresis list and constant (`shadow.h SHADOW_VOLUME_RANGE` 1 wu). From the origin a 3 wu Warthog would only qualify with the camera inside it; from the hull it is a camera within a metre of the paint, so in play it shows when the player walks past a parked vehicle or hugs one, not for the driver's own chase view. That is her number; if it should be longer for vehicles it is one more constant, not done.
- **Gameplay too.** The characters' volumes stay cutscene-only (user ruling 2026-10-21); the vehicles' are not (vehicles live in gameplay, the order is meaningless otherwise). CPU: only inside the range, one far mesh walk (24-1,362 vertices skinned, the Pelican's 529 about the cost of a character's near mesh; the Warthog's 32 nothing) and one `ws_send` of 56-460 modifier triangles out of the frame's 1,536; a frame with a character volume and a vehicle volume side by side fits. VRAM: none beyond the modifier list the volume values already reserve (70-262 KB). The box under the vehicle stays for every vehicle without a volume; a vehicle with one takes the volume's own floor footprint (the dropped hull is dark under the body too) so the two do not double.
- **Not done.** A vehicle's own opaque parts do not receive its volume (no `prim_mod_cmd`, as the characters'); the unposed vehicles' single node is one volume (`sm_triangle` group = node 0: overlapping lit layers along the light cancel in the PVR's parity within one volume: the Warthog box and the Banshee are fine, a many-layer hull under a high light would show holes: boot check).
- **Boot checks.** CALIBUR (HIGH) in a10 near a Pelican / Warthog / Ghost: the dark body shadow replaces the box inside 1 wu of the hull and the box returns outside (no flicker at the line); the VERBOSE `hero n mesh m` counts vehicles; the viewer on the Warthog / Banshee models; the frame time with a vehicle volume against the box only.

## Vehicle shadows: the cutscene vehicles were never casters (2026-10-23, f2; code, boot pending)

Her dev boot (batch 14 / 15): a red Warthog parked in the a10 / x10 hangar cutscene, no box and no volume under it, the marines beside it no floor shadow either.
- **Cause 1 (CONFIRMED from the code).** A gameplay vehicle is a placement with a `vehicles.v[]` slot (`sync_vehicle_placements`: `p->vehicle = slot + 1`), but it returns at once in `cinema_mode`. The hangar's Warthogs (`x10_warthog_*`, `.pl` kind 2) are CINEMATIC ACTORS: `cinematic_models` builds their placement with `p->kind = a->kind` (2) and `p->vehicle` 0, an actor -1, no character flag. `shadow_caster` said "actor, vehicle slot, corpse, rider or character" and so refused them: never queued, no box, no volume, in any mode (the box has never shown under a cutscene vehicle; nothing in my three patches changed that, they inherited the test). Fixed: `shadow.h shadow_is_vehicle_placement` / `shadow_is_caster` (portable, host tested: a cutscene Warthog casts and is a vehicle; scenery, machines and distant models still do not), used by every vehicle test in the shadow code (`shadow_caster`, `shadow_is_vehicle`, the box test in `draw_shadows`, `shadow_prepare`, `draw_shadow_volumes`, `shadow_vehicle_of`).
- **Cause 2 (CODE, not boot-verified): the marines.** `shadow_intensity` is OpenCE's (`render_objects.c:1164-1178`): darkness = 1 - brightness of the shadow colour, nothing at 0.19 or under, and the shadow colour is `1 - 1.3 x light 0's colour` (`objlight.c shadow_from_light0`): a room whose dominant light is dim (light 0 under about 0.15) has NO object shadows in OpenCE either, and a character's `shadow_prepare` returns NULL there. The hangar is a dark room. A vehicle is not hit by it: its shadow colour is multiplied by `VEHICLE_SHADOW_DARKEN` 0.45 (a port rule, dark under a vehicle), so even a colour of 1.0 gives 0.45, darkness 0.55, full intensity. So a character-free vehicle box should show in the hangar; the marines' missing shadows are the dim light, not a bug. That is a hypothesis for the marines: the new serial line below will say (the VERBOSE rows on, once a second: `SHADOW queued N (V vehicles) prepare P: no light, too dim, no size, no floor, ok`; and `SHADOW N queued, none drawn: cap, light grid, placement_light` when the frame's gate stops them).
- **Fallback she asked for.** The first version let a vehicle's volume REPLACE its box (`q->volume` 1): a volume that draws nothing visible (the Warthog's far LOD is a 24 triangle box, one node, one PVR parity volume) left the vehicle bare. The box now ALWAYS draws under a vehicle (`q->volume` 0) and the volume adds on top; the overlap is a little darker under the body (the contact patch), nothing else changes.
- **19618b6 (the lead's FOGGY HILL only commit) checked.** `video_shadow_fairy` 1 for CALIBUR / WORLD SERIES also turns on `shadow_fairy == 1` in `shadow_prepare`'s `down` (every caster's ray straight down: the plane under a volume hero comes from a straight down ray; the volume still extrudes along the light, `ws_hero_t.dir`); `shadow_soft` 0, no halo blob (`q->volume` 1 for a mesh character): none of that touches the range, the vehicles or the queue. The vehicle code needs nothing from it.

## CALIBUR flat: the shadow laid on the ground, no self cast (2026-10-23, f2; code, boot pending)

Her order via the lead: "Calibur should NOT self cast. It is a new shadow. We are deprecating the old Hedgehog stuff. Calibur just takes the shadow and puts it flat over the ground from now on."
- **Choice.** A flat shadow on the PVR with no double darkening where the projected layers overlap (an arm over the torso): (1) translucent projected quads or triangles: one multiply per layer, the overlap darkens twice: no. (2) One connected polygon per node (a convex hull of its footprint): still one multiply per node and the hulls fill concavities (between the legs, under an arm): no. (3) The modifier volume restricted to floor receivers: the cheap-shadow bit is OR-ed across volumes, so an overlap darkens ONCE, one global factor gives one even darkness with hard edges, no VRAM: yes, but the prism from the body (what CALIBUR had, and WORLD SERIES keeps) runs from the body to the plane and shades whatever stands in its way (a wall, the BSP of a table). So the volume is FLATTENED: `sm_flatten` projects each lit triangle along the light onto the floor plane the caster's ray hit and the volume is the slab over that footprint, `SM_FLAT_TOP` 12 cm above the plane and `SM_MARGIN` 15 cm below, a wall per footprint edge. Same triangles as the prism (2 x (lit + wall edges) per body, at most 560), same sort (one volume per node), same `ws_send` budget and near-plane rules; no VRAM; host test: closed, volume = footprint x slab, every corner inside the slab, lean slides the footprint, under-the-plane vertices land in the slab.
- **Who can receive** (confirmed in the code): the cheap-shadow bit is `prim_mod_cmd`, set in exactly two places: the opaque BSP walk (`level.c` 11610: the world) and the hero branch of the opaque model pass, which is 0 on every mesh value (CALIBUR and WORLD SERIES: `prim_mod_cmd = sv_hero && !shadow_mesh_mode ? ... : 0`, the viewer's `shadow_mesh_mode ? 0 : ...`); `draw_models` resets it to 0 after each placement. So no character (the casting one included, nor the one standing beside it), no vehicle, no held weapon card, no corpse, no prop or scenery model carries it: models never receive. Only BSP polygons inside the slab do. The BSP is the floor, but also stairs, ramps, ledges and walls (scenery tables are models: not receivers): a BSP surface within 12 cm above or 15 cm below the foot's floor plane is shaded, a ledge or platform higher than 12 cm is not, so a character on a raised BSP surface next to the caster is bare.
- **Stairs and ramps.** The slab is a plane (the foot ray's hit plane and normal, `P->hit`, `P->normal`), so a ramp the caster stands on is followed: the plane IS the ramp. The shadow ends where the floor leaves the slab: a rise over 12 cm or a fall over 15 cm inside the footprint (stairs: the next tread up when the step is over 12 cm, which Halo's stairs are; the foot of a ramp: the flat ground beyond the ramp's plane once it is 12 cm above or 15 cm below it, e.g. a 10 degree ramp seen from the flat 0.7 wu away). A clamped second slab per hit plane (a second ray at the shadow's far end, a second flatten) would follow it at twice the triangles: not done; a bigger `SM_FLAT_TOP` trades it for shading the bases of walls and ledges.
- **Kept (b).** No soft limb shade, no halo blob; beyond the 3 wu range plain FAIRY (the six nearest cones, nothing past them), a vehicle its box.
- **The dark-room gate, for the lead (numbers, not changed).** Both volumes and the cones come through `shadow_prepare`, which returns NULL when `shadow_intensity` is 0: OpenCE's `render_objects.c:1164-1178` (`shadow.c shadow_intensity`): nothing at darkness 0.19 or under, full at 0.30, times a size factor (full at 45 px); darkness = 1 - brightness(shadow colour) and the shadow colour is `1 - 1.3 x light 0's colour` pinned to [0.03, 1] (`objlight.c shadow_from_light0`, `object_lights.c:2392-2413`): so the gate is "light 0's brightness over 0.146 for any shadow, 0.231 for a full one". The Xbox runs the same code on the same lightmap: in a room whose dominant light is under 0.146 it draws NO object shadow either (it has no minimum). A characters' shadow in the x10 hangar is therefore faithful to OpenCE if its light 0 is that dim (the vehicle box is not affected: `VEHICLE_SHADOW_DARKEN` 0.45 multiplies the colour). I did not measure the hangar's light 0 (the lightmap sample is a runtime value under each object): the VERBOSE serial line now prints the darkness of the last too-dim caster (`SHADOW ... too dim N (darkness 0.xx of 0.19)`) and will say. A floor on the darkness (a minimum visible shadow) is not a Dreamcast necessity (no hardware or resource limit forces it): by the AGENTS.md rule it would be a convenience departure and needs her order; if ordered it is one constant in `shadow_intensity` for CALIBUR / WORLD SERIES only (darkness raised to 0.30), nothing else changes.

## Who gets a volume: heroes, vehicles at 5 wu, the others, no enemies (2026-10-23, f2; code, boot pending)

Her confirmed order via the lead (2026-10-23): priority for the volume shadow (a) HERO characters within 3 wu, (b) vehicles within 5 wu of their hull, (c) any other allowed character in what is left; hero list = Chief, Keyes, Johnson plus the speaking pilot / engineer / crewman actors (not the panic or sitting extras, not the lifepod scene's pilot); Cortana never; enemies none unless flagged hero; the viewer excluded.
- **The data (a10 and the other maps, `cin_heroes2.py` over `cinematics.bin`).** The speaker table is in the baked cutscenes: `build_cinematics.py` attaches dialogue to an object (`self.speakers`) and clears the actor's bit 16 in the CREATE event's flags (`value[7]`), `cinematic.c` reads it as `actor->non_speaking`, `placement_t.non_speaking`. Per scene (speaking / extra): a10 x10: captain (Keyes) 1/1, cortana 1/0, crewman 2/13, cyborg (the Chief) 0/1, marine_armored 9/23; a10 x20 (the bridge): captain 1/0, cortana 1/0, crewman 1/0, cyborg 1/0; a10 x30: cyborg 1/0, marine_armored 2/6, pilot 1/0 with lifepod actors (`vehicles\lifepod\lifepod`, 4 + 1 entry); a10 x20_handover captain 1/0; c10 x50: cyborg, fatigues, marine 0/8, flood_infection (extras); c40 insertion: sentinel 0/4; d40 x70: floodcombat elite 0/22 + 7, floodcombat_human 0/14 + 7, floodcarrier 0/2, elite_special and `cinematics\johnson\johnson` 0/1. So the speaker bit is reliable for the crew (the 2 technicians of x10 and the bridge crewman speak, the 13 panic and sitting crew do not) and says nothing for the Chief or Johnson in d40 (no lines): they are heroes by MODEL (`m->chief`, `shadow_hero` 1 Keyes, 2 marine_armored with variant 100, `shadow_johnson`). The speaking marines of x10 (9 of them, none Johnson unless variant 100) are not on her list: they are OTHER (friendly, lowest priority). The lifepod pilot is excluded explicitly by the scene: any scene with a lifepod actor (`cinematic_models` sets `cine_lifepod_scene`) takes the pilot out (class NONE: a heavy scene, not even OTHER). The "engineer" model is the Covenant Engineer of b30 (the only one in the tags): hostile, but a hero when it speaks (a hero beats the enemy rule); its extras are enemies: none.
- **Code.** `shadow.h` (portable, host tested): `shadow_actor_t`, `shadow_character_class` (NONE / HERO / OTHER; the vehicle class is `SHADOW_CLASS_VEHICLE`), `SHADOW_VEHICLE_RANGE` 5.0 beside `SHADOW_VOLUME_RANGE` 3.0, `shadow_range_of`, `shadow_volume_in_range_class` (the same 1.2 x hysteresis band), `shadow_slot_pick`. `level.c`: `model_t.shadow_crew / shadow_johnson / shadow_hostile / shadow_lifepod` from the tag name (`shadow_model_flags`), `shadow_hero_of` returns the class, `shadow_vehicle_of` the hull range at 5 wu, `shadow_hero_t.prio`, the mesh slots carry owner / prio / distance (`ws_tmp`: a capture is walked aside and only a success evicts the worst held slot), `draw_shadow_volumes` sends in three passes (the heroes, the vehicles, the others; each nearest first), so what the frame's `SV_FRAME_TRIS` and the one global factor ("the nearest drawn") run out on is the lowest class.
- **Beyond the range / for the rest:** unchanged and per your rule 4: plain FAIRY (the 6 nearest with feet get cones, a character without feet a blob, nothing past the sixth), vehicles their box (always). Enemies are non-hero: they keep that base behaviour like any non-hero, in cutscenes and in the game (the volumes are cutscene-only anyway). I found no data that makes another reading better.
- **Not done here** (own patches, in order): the Chief at any range and the first-person blob (`f2_chief_rules`), the shadow proxy source (`f2_ws_proxy`), the editor's Hero checkbox (`f2_editor_hero`: `shadow_actor_t.override` is its input).

## The Chief's shadow rules (2026-10-23, f2; code, boot pending)

Her confirmed order via the lead (rule 6): (a) in cutscenes the Chief ALWAYS gets the volume, at any range; (b) in first-person gameplay he gets a plain round blob (CALIBUR and WORLD SERIES only), cheap, not in a third-person vehicle view, not in the viewer; (c) in a vehicle his volume is dropped and the vehicle's stays; on the HIGH values (vehicle volumes) both may be on, never a double.
- **(a)** `shadow_hero_of` builds the `shadow_actor_t` with `cutscene` (cinema_mode or cinematic_on) and `seated`; `shadow_actor_in_range`: the Chief in a cutscene has no range test. The queue: the cutscene Chief is enqueued with distance 0 (first), so the 16 character cap and the nearest-first order cannot push him out; the hero class gives him the first mesh slot and the first pass.
- **(b)** The player's body is a hidden model: no placement (`shadow_caster`'s note). `player_shadow_enqueue` (render_world, right after the queue reset) makes a stand-in placement each frame: model `player_body` (loaded for the death animation; none, no blob), `hidden`, `blob_only`, `pos` = the camera less `COLL_EYE_STAND` (0.62) or `COLL_EYE_CROUCH` (0.35) at the camera's x, y, `scale` 1, queued with distance 0. `shadow_prepare` gives it the lighting at its feet, the floor ray and the shadow colour like any caster; `draw_shadows` draws the round quad (CALIBUR / WORLD SERIES: `shadow_fairy` 1 makes it straight down) and skips the FAIRY cone choice for a `blob_only` placement so it does not take one of the six cones: ONE quad, no VRAM, no extra ray beyond its own (cached while he stands). Conditions: `shadow_mesh_mode`, `walk_mode`, a campaign, not a cutscene, not dead, `player_vehicle < 0` (on foot), no scripted camera, not the viewer. It is not drawn in a third-person view because the third-person views are the vehicle's (the rider is a separate placement) and the dead camera (dead: no blob). One frame of lag: none (the camera is this frame's).
- **(c)** The rider is the `seated` Chief placement `sync_vehicle_placements` makes. `video_shadow_seated` is 1 on the three values with vehicle volumes: `shadow_hero_of` then accepts him (class HERO, range = the vehicle's 5 wu: a rider is never "always"), the opaque pass queues him (`!pl->seated || (shadow_hero_seated && m->chief)`), `ws_capture` takes his mesh (the seated pose is skinned) and `draw_shadows` skips a rider (his only shadow is the volume; the vehicle has its box). On the LOW values the rider casts nothing (before: the same). Both on, no double: the Chief's volume and the vehicle's are two separate modifier volumes, and the cheap-shadow bit is OR-ed across volumes: where the Chief's footprint lies inside the vehicle's, the floor is darkened once. The parity cancel only applies inside ONE volume (the layers of one node along the light); the Chief's own mesh is his nodes' volumes, the vehicle's hull its own, so they do not meet in a parity. Not verified on the hardware: the volume modifier list holds both (the frame's `SV_FRAME_TRIS` 1536 budget is shared: hero first).
- **Boot checks.** a10 x10 Chief far from the camera: his shadow stays; a first-person walk: a round blob under the feet in CALIBUR / WORLD SERIES, none on FAIRY / FOGGY HILL / ITALIAN (those draw none of their own for him: unchanged), crouching moves it with him; driving the Warthog on CALIBUR (LOW): the box under the vehicle only; on CALIBUR (HIGH): the box, the vehicle's volume and the Chief's, one darkness where they overlap; `player_body` missing (no blob) is silent.

## WORLD SERIES proxy: the crewman shadow proxy on every biped it fits (2026-10-23, f2; code, boot pending)

Her order via the lead: "We will use that for the world series shadows" (dc-halo-4a's `crewman_shadow_proxy`: a super low poly crewman, connected limbs / torso / hips / neck / head / legs / feet, one closed shell, single bone weights on the crewman skeleton, 78 vertices, 152 triangles); the lead's go once the files existed, and its rule: per model, only where the proxy beats the clustered far mesh on the IoU gate; for the heroes prefer whichever fits more bodies at an acceptable overlap.
- **Is a retarget by node names workable? Yes** (checked on every character tag of a10 and a30, `char_nodes.json`): the 15 bones of the proxy exist by NAME in the crewman, marine, marine_armored, pilot, Keyes (captain), Cortana, the Chief (cyborg), the elite and the jackal; the grunt has no hand bones (17 nodes). The INDICES differ (crewman, marine and marine_armored share them; the Chief, Keyes, pilot, elite, jackal do not), so the retarget is by name and the row stores each vertex's node index in the target. The bind pose is the same T. The method: per bone, the proxy's vertices go from the box of the crewman's near mesh vertices weighted to that bone (`crewman_reference_boxes.json`, written by `shadow_proxy.py reference <map>`) to the box of the target's, per axis, the ratio clamped 0.4 to 3; a bone the target's mesh barely weights (under 4 vertices) takes its nearest ancestor's map. It is a proportional fit, not a re-modelling: an elite (digitigrade legs, a jaw) gets the humanoid's shape stretched to its boxes.
- **The gate, measured** (`python tools/assets/shadow_proxy.py report <map>`, host, bind pose; mean over the floor silhouette against the near mesh's at light straight down / 45 / 30 degrees; clustered = the far mesh under the runtime ladder and caps): crewman proxy 0.75 against 0.43 (the crewman's far mesh IS its 955 triangle near mesh squeezed to the caps), Keyes 0.77 against 0.76, Chief 0.75 against 0.75, pilot 0.78 against 0.65, elite 0.61 against 0.54, jackal 0.63 against 0.60: the proxy is taken. marine_armored 0.72 against 0.77: taken only under the heroes' tolerance (Johnson is its variant 100). The marine 0.75 against 0.86: not taken (its far mesh is the better shape). The grunt: no proxy. Cortana: no near mesh to measure (and never a volume). Modifier triangles, worst of the three lights: proxy 288 to 344, clustered 344 to 494: the proxy fits 4 to 5 bodies in a quarter of the frame's SV_FRAME_TRIS where the clustered mesh fits 3. CPU per body per frame: 78 skinned vertices with 13 matrix loads against 160 to 1,000 vertices; a build costs 0.2 to 0.5 s a character (the gate's raster).
- **Pipeline.** `tools/assets/shadow_proxy/` (the proxy json from 4a, the reference boxes, regenerated by the tool), `tools/assets/shadow_proxy.py` (retarget, gate, row and pak writers), `convert_models.py` (per character after its conversion; the pak is written beside models.pak, always, merged for a partial rebuild, `stats["shadow_proxy"]` in models.json says why a model took it or not), `build_a10.py` / `build_map.py` / `disc_sort.py` (staged and sorted with the other paks), `src/shadow_proxy.h` (the row, the pak lookup: portable, host tested), `level.c` (`shadow_proxy_attach` per character model, one row read after the mover with a heap check: see "RAM of the proxy rows" below, `ws_capture` prefers `m->proxy` and falls back to the clustered far mesh when there is none or `sm_light` refuses it). Rows are 2,468 bytes: about 2.4 KB of RAM a proxied model the BSP loads, nothing on the disc beyond that file; VRAM none.
- **Which models take it (a10 / a30 now):** crewman, Keyes, Chief (cyborg), pilot, elite, jackal, marine_armored. Not: marine, grunt (no hands), Cortana (no mesh). The other maps' characters (the Flood forms, hunters, sentinels, engineer, Johnson's d40 model) are decided by the gate when their maps are converted; a model without the 15 bone names keeps the clustered mesh. A skeleton that animates its legs or arms far from the T (a walk, a salute) poses the proxy by the same node matrices as the mesh: the proxy follows the animation, the fit is the bind pose's. Known artefacts: the joints are rigid per vertex (a bent elbow or knee is a skewed loft, a thin band thins out when strongly bent); the head and neck are one tall block; the hexagon cap of the head is fanned.
- **Needs a rebuild:** every map's `models.pak` step (`convert_models.py`) writes `shadow_proxy.pak`; until a map is rebuilt it has no such file and runs on the clustered mesh, as before. `python tools/assets/shadow_proxy.py report a10` prints the table above for a map.
- **Boot checks.** A10 x10 / x20 cutscene on CALIBUR and WORLD SERIES: Keyes, the crewmen, the Chief with the proxy's shadow (VERBOSE VOL row `mesh m` unchanged, the `ws` ms (the walk) lower than before); the shadow of a marine on the clustered mesh next to it; a character with his arms animated: the arms of the shadow follow.

## Hero shadow: the map editor's per-actor override (2026-10-23, f2; code, boot pending)

Her order via the lead (rule 8): the hero list of the volume shadows gets a per-actor override in the map editor. The **Hero shadow** box (cutscene actors only) stores `hero: "on" | "off"` in the profile actor row (absent = the rules); `build_cinematics.py` emits `HERO` (op 36, arg the object, aux 1 on / 2 off) right after the CREATE; `cinematic.c` keeps it in `actor->shadow_hero` (CREATE resets it, the loader refuses an aux outside 1..2); `level.c cinematic_models` copies it to `placement_t.shadow_hero`, `shadow_hero_of` hands it to `shadow_actor_t.override` and `shadow_character_class` (already in the tree, host tested) does the rest: 1 = the hero class, 2 = none, Cortana and a corpse never. Where it applies: the same gates as any volume (WORLD SERIES / CALIBUR mesh values, cutscene), the same 3 wu range and the same 16 character / `SV_FRAME_TRIS` budget: a forced hero is not exempt from the range or the budget, it only enters the hero class (first pass, first mesh slot). Cost at runtime: one byte per actor; the cost of a forced hero is the volume's (a character is 288 to 494 modifier triangles). No effect on the FAIRY / FOGGY HILL / ITALIAN values (they draw no volumes). Boot check: tick Always on a marine of an a10 cutscene and Never on Keyes, rebuild the cinematics step, WORLD SERIES: the marine has a volume in range, Keyes a plain cone.

## Character distance bands, piece B (2026-10-22, 66; the lead's option (a): Performance only, no extra RAM; Balanced and up are a plan)

**What was asked.** Bands for a non-hero character: near under 5 wu, Halo's low from 5 wu to the floor (the OpenCE super-low cutoff, marines about
12.2 wu, "Character near floor" above), far beyond, hysteresis about 0.5 wu, so a crowd costs Halo's low rather than the medium / high blob between
5 wu and the floor (the hangar's +30-41 ms at Balanced against +13-18 ms at Performance).

**At OBJECT DETAIL Performance the bands collapse.** The models.pak blob is already Halo's low (the armoured marine's hand cut, patch 2's low for the
uncut characters): near and mid are one mesh, so "near under 5 wu, low from 5 wu" draws the same triangles, and "far beyond the floor" is the floor rule
of the first patch. Nothing is left to add except the hysteresis. Done here, at every OBJECT DETAIL value (no data change, no RAM): a character with a
near floor holds its near / far state within `CHAR_FLOOR_HOLD` 0.25 wu either side of the floor's edge (`model_tier.h model_tier_far_hold`; level.c
`placement_floor_far`, one byte per placement, only the opaque pass moves it, the translucent pass reads it). Outside the band it is `model_tier_far`
exactly, so the floor distances above stand (far past edge + 0.25 wu, near inside edge - 0.25 wu). The Chief, the vehicles and the models without a far
head keep the plain switch. A camera or an actor jittering 0.2 wu across the edge flipped near / far every frame before; now it holds.

**Plan (not code): Balanced, Fidelity and Xtreme.** The near blob there is the medium / high cut, so the bands need Halo's low (the Performance blob's
low geometry) resident next to it, and a rule that picks the low geometry from 5 wu to the floor: a part of the model's tier table (`model_tier.h`
rows of a character tier), the near / mid / far choice in `draw_regions` as the Chief's tier is chosen, the pressure rule (near to mid only, the 0.5 wu
hold again), and the card, shadow and matcap paths reading which geometry was drawn (`placement_drew`). RAM: the low geometry only, since nodes,
shaders and the far geometry are shared: about 460-940 triangles = 550-1,250 vertices x 24 B + indices, roughly 16-35 KB per character model by kind
(marine about 16 KB, Elite about 20, Jackal about 35). The per-BSP floors count a character's heaviest tier, so each map that loads these characters
rises by their sum; c40_b has 1,326 B of headroom (10.999 MiB of 11.0), so it does not fit without space taken elsewhere (the space phase). The saving
is the crowd's cost between 5 wu and the floor: a hangar of 20 armoured marines at Balanced from about +30-41 ms back toward the Performance +13-18 ms.

## RAM of the proxy rows (2026-10-23, f2; the lead's check after the all-ten-map models rebuild)

The first loader read the WHOLE `shadow_proxy.pak` (15,044 B a10 / a30 / b30 / b40, 20,068 a50, 17,540 c10 / c40 / d20 / d40, 7,524 c20) into one resident buffer when the level opened its models, BEFORE the textures, the animations and the OpenCE mover, with no heap check: on a map at its RAM floor that 15 to 20 KB could have been the allocation that declined the mover (amove_load needs AMOVE_RAM_RESERVE = 576 KB free after itself). Now: `shadow_proxy_attach` reads ONE row (2.4 KB, the index is read through the file, never held) per character model the level loads, and only after the mover (`shadow_proxy_attach_all` at the end of the asset load; a cutscene scene's later model loads attach as they load). A row is taken only if `sys_free_ram()` still leaves the reserve afterwards (AMOVE_RAM_RESERVE in a campaign level, 64 KB in a cutscene scene: no save is built there); a short heap, a missing, short or bad row leaves the model on the clustered far mesh and prints nothing but the end line `Shadow proxies: N taken, M declined (free RAM K KB)` on the serial port; a model, texture or animation load never fails because of it. The row is freed with the model, shared copies included. Only the characters the BSP loads cost anything (the BSP's placements and spawns, as `campaign_floor.py` counts them), and every non-character model costs nothing.
- **The floor accounts for it:** `campaign_floor.py` adds `proxy_bytes` (the pak's rows of the BSP's models) to `floor` and prints `headroom` against the 11 MiB budget (`BUDGET`). Measured on the rebuilt maps (a30 a50 b30 b40 c10 c20 c40 d20 d40, every BSP; a10 is counted by build_a10.py, not this tool): the proxies cost at most 19,744 B a BSP (a50_control); the tightest BSPs, headroom WITHOUT the rows -> WITH them: c40_b 47,996 -> 30,720 B (17,276 B of rows: nearly every character of the pak is placed there, so loading per BSP saves only 264 B against the whole pak), d20_hangar 80,308 -> 65,500, b40_a 273,468 -> 258,660, d40b 520,946 -> 508,606; no BSP goes over 11 MiB. The earlier "c40_b 1,326 B" line was measured before later changes to that map; the tool's number today is 47,996 B before the rows.
- **If a BSP goes under:** nothing breaks at run time (the heap check declines the rows); the floor is only a build time warning. A saving elsewhere (the space phase) is the real fix; dropping the proxy of a model costs one `HERO_PREFIXES` / gate edit in `shadow_proxy.py`.
- **Zero RAM unless WORLD SERIES or CALIBUR (the lead's order 2026-10-23).** `shadow_proxy_attach` returns at once unless `shadow_mesh_mode` is set (1 / 2 WORLD SERIES, 3 CALIBUR: the only values that draw a mesh shadow, `video_shadow_mesh`), so FAIRY, FOGGY HILL, ITALIAN and OFF (Balanced is FAIRY) never open the pak and hold no row. The value is known at load: `level_view` calls `video_setup` ("before load_assets") and `video_apply_options` -> `shadow_options_set` sets `shadow_mesh_mode` from the saved `object_shadows`, which `menu_sanitize` has already mapped through `video_shadow_kept` (a deprecated HEDGEHOG value loads as CALIBUR). A change in the PAUSE MENU needs no reload: the resume path runs `video_apply_options` and then `shadow_proxy_sync`: onto WORLD SERIES / CALIBUR every loaded character model takes its row (the same reserve check; `model_t.proxy_tried` stops a model with no row, a marine or a grunt, being searched again), off it every row is freed. The viewer (DREAMCAST MAGIC) has no `shadow_proxy.pak` and keeps the clustered mesh whatever its SHADOW row says (nothing to attach). `campaign_floor.py`'s `proxy_bytes` therefore counts the WORLD SERIES / CALIBUR worst case; the other values are that much lower. Boot check: OBJECT SHADOWS on FAIRY, serial line `Shadow proxies:` absent and free RAM unchanged against a build without the pak; pause menu to CALIBUR and back: the rows appear and go.

## A10g final-room SH4 BSP regression containment (2026-10-23)

- **Evidence.** Same `halo-dce-dev.cdi`, same final Autumn room and essentially the same position: real Dreamcast reports `FRAME 330.0 ms`, `BSP 285.7 ms`, CPU 100%, GPU screen 7.5 ms, 48 chunks / 13,527 transformed / 12,028 submitted vertices. Demul reports `FRAME 37.4 ms`, `BSP 5.4 ms`, CPU 100%, GPU screen 5.5 ms, 48 chunks / 8,802 transformed / 8,582 submitted. This is CPU time in the BSP bucket, not a big-map/GPU/VRAM setting problem; Performance barely changing it agrees.
- **Containment [D, hardware correctness/performance].** `61cbbe0`'s classified `xfp_loop` BSP position batch was explicitly host-verified but never timed on hardware. `level.c:xform_positions` now uses the earlier direct SH4ZAM XMTRX-per-chunk loop: identical transform, UV and outcode inputs to the existing colour/strip path. The last-two-vertices prefetch is bounds guarded. Box classification and the new batch loop stay available in `bsp_xform.h` and their host equivalence test remains, but they are not selected for the Dreamcast renderer until console timing proves them safe. This is the smallest rollback that removes the unmeasured real-hardware path; no OpenCE gameplay/render decision changes.
- **Required confirmation when a console boot is available.** Stand at `a10g` roughly `(-59.6, -28.8, 2.65)`, Verbose on: compare `FRAME`, `BSP`, transformed/submitted and visual geometry. Target is removal of the 285 ms BSP spike, with no missing walls or changed culling.

- **Console confirmation (2026-10-23).** User confirmed the SH4 BSP issue is fixed with this containment. Keep the direct SH4ZAM path; do not re-enable `xfp_loop` without another real-console timing pass at this location.

## A30 late cyborg load guard (2026-10-23)

- **User evidence.** `a30_a` failed at the end of its loading list, at `characters\\cyborg\\cyborg`. This is not the Chief/Cortana 512 VQ path: that path is cutscene-only, starts only near a hero, and is not uploaded while this gameplay map loads.
- **Containment [D, RAM].** The optional player death body loads its roughly 0.8 MiB model/animation graph just before the mandatory BSP transform buffers. `player_body_load` now declines it when its own rows plus a 1 MiB heap reserve do not fit. The map keeps the OpenCE gameplay Chief; only the port's cosmetic third-person death body falls back to the existing camera-only death behavior. This prevents an optional feature from aborting `a30_a` at the final load stage.


## WORLD SERIES human head receivers (2026-10-24; code, boot pending)

The neck ring/slimmer head of 30be8b6 still leaves the approximate proxy crossing crew/Johnson/Keyes faces. Keep proxy geometry and floor/body casting unchanged; remove the PVR receiver bit from triangles with any nonzero head influence, including descendant bones (hair). Chief and other shadow modes keep their policy. `shadow_model_flags` caches a head-node mask; `draw_regions` supplies the opaque base header to `draw_part`, which closes its strip and reissues the header when the receiver changes. `prim_world` switches LOW/COLOUR 32-byte and HIGH 64-byte formats. Restore modifier state after the part. Gameplay and gallery share this path. No math added.

Confirmed OpenCE trace: `source/render/render_objects.c` `render_object` calls `render_object_shadow_begin` -> `render_object_list` -> `render_object_shadow_end`; the shadow model branch (642-655) draws at 0.3 LOD pixels; `render_object_shadow_end` (819-894) calls `structure_render_shadow`, so only BSP receives. This narrows the already-authorized Dreamcast WORLD SERIES self-casting departure: the coarse proxy cannot reliably fit the rendered face, and PVR receives per polygon header. Body self-casting remains a departure. Heads also stop receiving other objects' volume shadows: the receiver bit cannot select a caster. Ordinary lighting and soft limb shading remain.

Asset check via halotags: a10 crewman/captain/marine_armored, a30 crewman/marine_armored, d40 captain have `bip01 head` at node 12. a10 crewman/marine_armored have a head region; captain has only marine, so region exclusion alone fails. Head descendants follow converted node parent links (44-byte records). Human flags select these rigs; cyborg does not qualify.

Cost: one cached 64-bit mask per model, three skin-weight checks per visible human triangle receiving WORLD SERIES, header/strip breaks at head/body transitions. No extra transforms, textures, modifier triangles, or asset rebuild. Hardware cost unmeasured. Boot pending: crew/Johnson/Keyes close-ups, tilting heads, all detail tiers, WORLD SERIES LOW/HIGH/COLOUR in viewer and campaign; check face/neck boundaries, head shadow on chest/floor, unchanged Chief, VERBOSE frame/GPU counters. Agent did not boot emulator.

Validation: SH-4 `build/level.o` compiles with the existing verbose-overlay snprintf truncation warnings. Host suites: test_shadow_mesh (8, including actual C head/hair/skin-weight classification and Chief exclusion), test_shadow_volume (6), test_object_detail_runtime (4), all pass. `git diff --check` passes. No CDI built, no emulator boot, no commit/push.

## DCM custom shadow proxies (2026-10-24; boot pending)

The viewer loaded local gallery model IDs but searched only the map's shadow_proxy.pak, and unload_models cleared shadow_proxy_ready without the BSP-free viewer restoring it. Thus the viewer never attached the custom shell. build_gallery now writes gallery_shadow_proxy.pak on both discs, keyed by catalog index (entry-local model IDs repeat). CE rows reuse their map's approved shell.

level.c shadow_proxy_attach accepts the BSP-free viewer and chooses its catalog-keyed side pak for packed entries, retaining the same bounds/parser/reserve checks. The SHADOW switch calls shadow_proxy_sync; unload_models resets the catalog selection and frees each model's proxy through free_model. Map-backed viewer entries retain map rows. Missing or malformed rows retain the existing fallback. Staging copies the side pak alongside gallery.pak.

OpenCE trace rechecked: source/render/render_objects.c render_object (1150-1153) calls render_object_shadow_begin -> render_object_list -> render_object_shadow_end. The shadow branch at 642-655 calls render_model at 0.3 times LOD pixels; render_object_shadow_end (819-894) calls structure_render_shadow, so BSP alone receives it. OpenCE has no model viewer. This fixes the user's existing Dreamcast viewer/CALIBUR/WORLD SERIES departure: the small shell bounds SH-4 skinning and PVR modifier-list work. Existing projection, receiver rules, light choice and shadow budgets remain unchanged. No new math: existing proxy retarget/gate and SH4ZAM-backed runtime transform are reused.

Validation and full asset-build results recorded in build/full-assets/ task logs. Emulator boot remains the user's check: CALIBUR and WORLD SERIES modes, switch off/on and between entries/backdrops; check that shell follows posed limbs and memory frees on exit. No emulator boot by agent.

Full a10 rebuild also exposed build_a10.run treating every non-flag argument as a path, turning --map a10 into --map <workspace>/a10. It now resolves only Python script paths and preserves option values verbatim; staging regression test covers the vehicle-audio invocation. Video bake resumed outside the sandbox after Windows named-pipe access was denied; completed earlier converters were retained.

## FOGGY HILL speed: distance cutoff, sorted tubes, two-stage projection, SH4DOW-DC as a library (2026-10-24, 40; code, boot pending)

**Why.** Her boot of the a10 Pillar of Autumn line-up cutscene (DEBUG INFO FOGGY): tubes 84, chars 6, verts 5406, tubes 14.70 ms, floor 0.16 ms, total 14.86 ms (45% of a 30 fps frame), blobs 7, cones 12; the nearest six characters were shaded at any distance. Her goal: the same scene under 8 ms, the same look. OpenCE has no Foggy Hill: every piece here is a Dreamcast CPU budget departure.

- **Cutoff** (0a6ff40): `shadow.h shadow_soft_strength(dist2)`: full to SHADOW_SOFT_FULL = SHADOW_VOLUME_RANGE (3 wu), smoothstep to 0 at SHADOW_SOFT_END = SHADOW_VEHICLE_RANGE (5 wu), none beyond (no tubes, no soft slot); darkness x strength (no pop); past 4 wu (strength < 0.5) the five fixed tubes (SV_HERO_LIMBS) instead of 14. The viewer passes 0 (no range).
- **Sorted tubes** (0a6ff40, 9281bf4 repair): tubes insertion-sorted by start along the light (t0 = lt + from); the vertex loop stops at the first tube that starts at or past the vertex. Identical output. Host census (810-vertex synthetic humanoid, 14 tubes, light down): tube visits per vertex 8.3 -> 3.0. A u/w grid bitmask was tried: 5.2 visits, dropped.
- **Two-stage projection**: the light-axis dot first; a vertex before the first tube's start or past the last one's end skips the side dots (`shz_vec3_dot2`) and the loop. Census: 14% of the vertices (the top of the head). Small.
- **Library** (`third_party/sh4dow-dc/`): the game is now a client. `sh4dow_prepare` builds and sorts the columns from the limbs `head_ss_prepare` picks (`head_ss_params` = the HEAD_SS_* numbers, equal to the library defaults: `tests/test_sh4dow_dc.py` pins them); `sh4dow_strength` (inline in `sh4dow_dc.h`, KOS objdump: no call per vertex, 3 FIPR in `head_ss_part_vertices`) is the per-vertex test; the game keeps the distance fade, the WORLD SERIES tint and `pack_rgb`. The Makefile builds `build/sh4dow_dc.o` from `third_party/sh4dow-dc/src`. The library stands alone: own README (API, build, example, tests), LICENSE, Makefile (`make test` host, `make dc SH4ZAM=...`), example.
- **Predicted** (not measured): the line-up at 3 to 6 ms of tubes (the cutoff's share depends on how many of the six stand past 4 to 5 wu; the sort roughly halves the loop).
- **Boot checks.** (1) DEBUG INFO FOGGY in the same line-up: tubes, chars, ms (goal < 8 ms total). (2) A character walking from 3 to 5 wu: the self-shade fades smoothly, no pop at 4 wu (14 -> 5 tubes). (3) A close shot of Keyes and the Chief: the look is unchanged (the chin stays lit, the same darkness).

## Flood soft groups, F1 (2026-10-24, 40; code, boot pending)

**What.** The lead's spec F1 (replies 001 .. 003 to Codex, her approval as a cosmetic departure; OpenCE has no mesh soft-tissue motion: `render_objects.c`, `antenna.c`): the infection form's sac and the carrier's sacks wobble. Up to 3 scalar springs a placement (`body_motion.h body_soft_step`), one per sac group, driven by the group anchor node's posed acceleration along world up (the clip and the root motion, no other physics), moving the weighted vertices along world up. Size-relative (state in model heights), so the two forms respond alike. Fixed tuning, never AGE: 0.6x the upper pair's vertical frequency (1.56 Hz), damping 0.75x, gain 0.33 calibrated so the chest test's walk input gives 0.605x the chest's peak (pinned 0.57 .. 0.63 in `body_motion_test.c`), soft cap 0.6x the chest's default limit (2.16% of the model height: carrier about 0.014 wu).

**Budget.** The four Stage C slots are shared (`body_budget_select`, nearest first, 0.3 s handovers): the opaque pass keeps its nearest four Flood soft placements within 8 wu (`soft_cand`), the translucent pass merges them with the H2 Cortana placements within 12 wu and schedules once a frame. A soft placement admitted this frame starts next frame. 7 .. 8 wu fades out. Corpses never move. Per placement: 3 scalar springs at most (240 Hz substeps, as the chest), one anchor transform per group, then the weighted vertices only (61 / 177 per model): a few microseconds.

**Passes.** `body_part_vertices` (base, glass / reflection, detail passes) moves PART_BODY_SOFT vertices by `draw_ctx.body_soft[group]` x weight / 63; the pose cull pads node spheres by the cap; `ws_part` (WORLD SERIES / CALIBUR casters) never calls it, so shadows use the unmoved mesh. Pause freezes (same clock), a cut or a 250 ms gap reseeds, the CORTANA_JIGGLE kill switch compiles it out with the rest (checked).

**Boot checks.** c10 / c20: an infection swarm and a carrier walking within 8 wu: the sac and the sacks slosh a little after each step and landing, the tentacles and the body tail do not tear at the joins; past 8 wu still; with H2 Cortana in the same scene (none on these maps) the slots would be shared. DEBUG INFO VERBOSE frame time against the same shot without the patch.

## Flood soft groups, F2: the combat forms, random per actor (2026-10-24, 40; code, boot pending)

The F1 spring, channel and slots unchanged; the combat forms (human, Elite) get the growth-colour x protrusion mask (docs/archive/reference/ASSETS.md). Her rule: each combat form actor rolls the motion ON for about 70% of them and a strength 0.6 .. 1.4 x the F1 tuning (`body_motion.h body_soft_pick`, a lowbias32 hash of the seed, no rand(), no state). Seed (`level.c soft_pick_of`): the actor's campaign spawn row (`gameplay.actors[pl->actor].id`, the same after a save reload; a firefight reuses rows, so a row keeps its roll) x 0x9E3779B1 ^ the model tag; a placement that is no actor (a cutscene row) its placement index + 0x10000. An actor that rolled off takes no slot (the schedule skips it), so the four shared slots go to moving Flood. Caps unchanged: 4 slots, 8 wu, 7 .. 8 wu fade, 3 groups. Host: 20,000 seeds roll 69.5% on, strength 0.600 .. 1.400, neighbours differ. Boot: a combat Flood crowd within 8 wu in c20 / d20: some lumps wobble a little after steps and hits, some not at all, each by its own amount; the head, arms, legs, antennas and spikes never move; the same actors after reloading the checkpoint behave the same.

## FOGGY HILL fast path: per node ball lists, FTRV projection, FIPR disc test (2026-10-24, fable; code, boot pending)

**Why.** The line-up boot (above) measured 14.70 ms of tubes for 84 tubes / 5406 vertices: 2.72 us = 544 SH-4 cycles a vertex. The committed sort + two-stage projection + cutoff were never measured; this review's cycle model puts them at about half. The goal stays "as fast as possible, the same look": every change here gives the same darkness to every vertex (host: 0 mismatches over 381,912 vertices of the a10 / a30 / b30 models, bit-identical on the plain C path; the SH-4 FIPR rounds its own way, so the look is "within 1/255" there, not provably bit-identical). OpenCE has no Foggy Hill: a Dreamcast CPU budget departure, as the rest.

**Where the 544 cycles went (SH7750 timings: FMOV load 1 issue / 2 latency, FADD FSUB FMUL FMAC 1 / 3, FCMP 1 / 2 + 1 for the branch that reads T, FIPR 1 / 4, FTRV 1 / 5 (4 passes of the FPU: issue the next FTRV 4 cycles later), FSRRA 1 / 4, a taken branch 2; two instructions a cycle from different groups, never two FE, two LS, two EX; a 32 B operand cache line).** The old loop (every column, unsorted) spent about 28 cycles a column on a dependent chain load -> FSUB -> FCMP -> branch, then load lu, lw -> FSUB x2 -> FMUL -> FMAC -> FCMP -> branch, plus 7 pointer adds; 14 columns = 390, plus about 150 fixed: the three axes were spilled to the stack and reloaded for the FIPR register pairs (9 loads a vertex), 3 FIPR, first / last compares, and pack_rgb for a darkened vertex (3 clamps, 3 FMUL, 3 FTRC, stores: about 35). The model reproduces the measurement (calibrated: 529-542 on the census models, 544 measured).

**What changed.**
- **Per node ball lists** (`sh4dow_ball_columns`, `head_ss_node_list`). The vertices of node n lie inside its posed node sphere (`model_bounds.h`: node_c / node_r through `draw_ctx.row[n]`, `|scale| x MODEL_BOUNDS_REL + MODEL_BOUNDS_EPS + the magnitude guard`), grown by the pose cull's own spring pad (`draw_ctx.jig_pad x |scale|`: the chest, hip, hair and Flood soft springs run before this pass). Once per node per character per frame (lazily, on the first vertex of the node), the columns whose disc the ball can reach, in the ball's span along the light, less the node's own column, are listed (at most 14 bytes); every other column cannot touch a vertex of the node, so dropping it changes nothing. A column whose full-strength span (past the fade-in, before the hold) contains the whole ball is flagged FULL: no t test, no along, no fade per vertex, the disc alone. FULL entries lead, nearest axis first (a vertex in a solid core ends the search on its first entry), then the rest in start order (the sorted early stop stays valid: a later start is a later start).
- **Blended vertices** (two bones): the vertex lies on the segment between its two single-bone images, each inside its node's ball (`model_bounds.h` puts a blended vertex in both spheres), so inside the hull of the two balls, which the capsule of radius max(r0, r1) about the two centres covers: `sh4dow_capsule_columns`, one list per (node 0, node 1) pair met this frame (`head_ss_pair_list`, 48 slots; past them the generic path). 12% of the census vertices (37-40% on some crew models).
- **One FTRV a vertex.** `sh4dow_prepare` builds a 3x4 (the light axis and the two side axes, relative to the mean joint) that `head_ss_part_vertices` loads into XMTRX once per part (`shz_xmtrx_load_rows_3x4`): the 9 axis reloads and 3 FIPR become 3 loads + 1 FTRV. The node matrix XMTRX held is not needed again in this pass (the passes after it load their own).
- **One FIPR a column.** Each column carries a 32 B row c = (-2 lu', -2 lw', 1, lu'^2 + lw'^2 - outer^2) in origin-relative side coordinates; dotted with the vertex row (vu', vw', vu'^2 + vw'^2, 1) it is perp^2 - outer^2 in one FIPR (the reject test is then one compare; the core test compares the same number with inner^2 - outer^2; the feather recovers perp^2 by one add). Relative coordinates keep the cancellation small (a character 10 units off in view space would lose 3 digits).
- **The generic path** (`sh4dow_strength_rel`) is the old loop on the FTRV projection, for an out of range node id or a pair past the 48 slots.
- `sh4dow_prepare` sorts an index list instead of moving 52 B columns; a PREF of the xf record two vertices ahead.

**Census** (`tests/sh4dow_census.c`, host, every skinned model of the built a10 / a30 / b30 `models.pak`, bind pose, the light straight down and leaning 37 degrees; `tests/test_sh4dow_dc.py` runs it when the paks exist): 84 model-lights, 381,912 vertices, **0 mismatches** against the generic strength (the colour too); columns visited a vertex: old 13.3, sorted 5.0, new 2.9 (2.0 on the Chief's skeleton); vertices whose node touches no column 3.7%; darkened 50%. **Cycle model a vertex (estimate, not a measurement): old 542 (measured 544), sorted + two-stage 267, new 107**; the a10 characters alone 64-110. For the line-up's 5406 vertices that is about **2.9 ms of tubes against 14.70 measured (-80%) and against about 7.2 ms modelled for the committed state (-60%)**, plus the per character prepare and list building (under 0.1 ms for six). Only a boot gives the number.

**Tried and dropped.** A grid over the side axes (the previous review: the tubes stack in one column). Caching a vertex's darkness across frames (every cutscene frame reposes the character; a validity check costs the recompute). Evaluating a coarser vertex subset and interpolating (changes the look: the contract). Packing the darkened colour by integer multiply of the packed word (saves about 10 cycles a darkened vertex, is off by 1 LSB). Lists of row pointers instead of indices (GCC still rebuilds the FIPR vertex vector every iteration: 2 cycles a column, more table, dropped). **Left for a later step, if the boot still wants more:** the list scan as one small inline asm block (the vertex vector resident in fv8, the row loaded with four post-increment FMOV, `fipr fv8, fv4`): about 7-8 cycles a rejected column against the 12-14 GCC emits (the compiler copies the vertex vector into the FIPR register quad and recomputes four field addresses every iteration); that is the remaining bottleneck inside the loop, with pack_rgb (35 cycles on half the vertices) second.

**Boot checks.** (1) DEBUG INFO FOGGY in the a10 line-up: tubes 84, chars 6, verts 5406 as before, `ms tubes` (the goal: a third or less of the last reading of the same shot). (2) A close shot of Keyes and the Chief: the same look (the chin lit, the same darkness at the same places; the arm columns on the chest, the head column below the collar). (3) A walking Flood form within 8 wu (soft groups on) and the Chief's chest motion: no shade pop on the moving vertices (the pad). (4) The viewer: a model under the key light, the shade on the far side of the limbs.

## Video menu text pass (2026-10-24): cost and memory wording moved out of the player text

Her rule (via the lead): the VIDEO notes (src/menu_draw.c video_row_text), the README Video settings tables, docs/CONTROLS.md and the other menu text say only what an option DOES, in numbers a player can match; they no longer mention RAM, VRAM, video memory or texture memory and no longer explain what the CPU or the GPU does or costs. The three pips on the card (CPU, GPU, VRAM; src/video_costs.c, README "Cost pips on the card") are the cost information. Nothing was lost: the engineering facts and the removed wording are kept here.

Engineering facts removed from docs/CONTROLS.md Video settings:

- Texture RAM after init (KOS pvr_allocate_buffers, the level set-up with OPB 32 / 32): 640x480 1832 KB, 768x480 1379 KB (-453 KB); 640x480 with 2X anti-aliasing is 768 KB.
- The VRAM guards read the live pool (pvr_mem_available: the HUD sprite reserve, fit_room, the card and colour-copy margins, the weapon slack), so at 768x480 they run against the smaller one.
- Frame rate, before the row existed: the loop had no cap: KOS flips a finished render at a vblank and cannot start the next render until the flip (pvr_irq.c pvr_render_lists / pvr_vblank_handler), so it ran as fast as the CPU allowed, at most 60, quantised to 60 / 30 / 20 / 15.
- Object detail: one model per character in memory (level.c model_row; every level_view).
- Pillar of Autumn hull lightmap layer (src/lmlayer.h): 167 KB VRAM in that BSP only.
- Cutscene-only 512 px base maps (src/hero512.h, level.c hero512_*): the entry is about 89 KB with mips; resident only with 32 KB (a baked cutscene) or 192 KB (an in-level cutscene) of video memory left over.
- Anti-aliasing 2X: about 2x PVR fill time, no CPU, no texture memory; the OPB bins drop to 16 / 16 to keep their VRAM size.
- Resolution 320x240: cheaper fill and tile work, a softer, chunkier HUD, about 1 MB more VRAM.
- Bump map: OFF skips bump uploads and releases their VRAM on resume.
- Wall reflections BASIC / MEDIUM: a Dreamcast fake for VRAM and CPU (src/matcap.h): the chrome picture is 8 KB VRAM made at first use, the colour comes from a 32 px RAM copy of the map. Vehicle BASIC: no sphere map VRAM.
- Foggy Hill cutscene limb shade: a Dreamcast CPU budget, per vertex CPU, no modifier list, no VRAM; the cone texture is 2 KB VRAM (also under Fairy: no VRAM beyond the modifier list).
- Vehicle boxes: a box is one quad, 4 vertices, so 8 vehicles cost at most 32 of the translucent list's vertices.
- CALIBUR and WORLD SERIES open the modifier list, which costs VRAM (70 / 131 / 262 KB, level.c level_pvr_start) and applies on the next level load.
- Distance fog costs nothing (atmofog.h, the PVR fog table).

Fragments removed from the README Video settings section (verbatim, in document order; the figures behind the pips in src/video_costs.c still stand):

- ("Off at 768x480: the wider picture needs the VRAM 2X takes.")
- 768x480 costs about **a quarter of the texture memory**: the pool for textures is **1379 KB** instead of 1832 KB (453 KB less), so a map is loaded with the Performance texture cap (128 px actors and landscape), and a map that still does not fit goes back to 640x480 for that level with a note on the loading screen.
- From the main menu with no game in memory every resolution change works as before.
- Every row climbs from its cheapest value at Performance to its most expensive at Xtreme (HALOCFG v27), except Balanced, which is the user's own
- (CPU per vertex, extra passes, video memory)
- Each value's in-game hint says what it costs.
- (Halo's own 7 light map pages over the hull: lit panels and sharp shadow edges; up to 18,000 more vertices a frame, 167 KB of video memory in that scene only)
- (16 soft blobs leaning from the light, the 6 nearest characters on Fairy's foot cones instead of a blob; in cutscenes up to 14 limbs of each character within 5 wu shade its own body softly along the room's light, no video memory)
- (Halo's own LOD names; cost: CPU per model vertex, low least)
- (a second see-through layer over her, about 1700 / 2500 more triangles drawn and 7.5 KB of texture memory while she is on screen)
- (a second pass over the hull, up to 18,000 vertices a frame, 167 KB of video memory in that scene only)
- In cutscenes at Balanced and up the Master Chief's armour map and Cortana's body map are drawn from a 512x512 version (the original Xbox size, compressed to about 89 KB each with its mip chain) while the camera is within 1 wu of the character's surface; it is loaded when the cutscene loads, put into video memory as the camera comes in, and let go again after 20 frames beyond 1.5 wu, and only if at least 32 KB (192 KB in a cutscene inside a level) of video memory stays free; if it does not fit, or in Performance, he keeps the usual map.
- (cost: CPU per live sprite and emitter)
- (the graphics chip measured 6-14% busy)
- (HALOCFG v25: the cheapest value)
- Costs about 2x the graphics chip's drawing time, no CPU and no texture memory; the game is CPU limited, so the frame rate should not drop (not yet measured with 2X on).
- Cost: one more pass over that water, within the 8000 vertex detail budget.
- OFF skips bump uploads and releases their VRAM on resume.
- Cost: one more pass over each wall in range and its small maps in video memory.
- (its card, about 87 KB of video memory per ship type, turning to match its heading, pitch and bank)
- (the Dreamcast has no vertex shader, so every vertex is CPU work; about 2-3 us each)
- Fewer objects means fewer model vertices for the CPU.
- (in that order, cheapest first)
- (8 KB of video memory for every surface)
- (some CPU)
- (more CPU)
- (most CPU, plus the maps in video memory)
- (past it a pane keeps only its tint; OpenCE has no such limit, the Dreamcast needs it: shine at every range cost frames)
- GLASS ONLY (the Balanced preset): the chrome picture on every glass, nothing on the walls: glass looks far better for little CPU (at most 3000 glass vertices a frame).
- (CPU)
- Cost: farther reaches more vertices. |
- (little CPU, no video memory; shares a 4000 vertex chrome allowance with enemy armour, ahead of them)
- (more CPU and video memory)
- Cost: CPU per visor and armour vertex, more at each step. |
- (the most CPU: about 2 us per lit wall vertex)
- (a little cheaper per model vertex)
- (cheapest first; the last five reserve video memory)
- CPU: one floor ray each; graphics chip: one small quad each.
- CPU: one floor ray per character (the feet use the same floor); graphics chip: two small quads per character; 2 KB of video memory for the cone picture.
- CPU only (per character vertex only the columns above it are checked, at most 14; "soft" ms in DEBUG INFO VERBOSE, tubes and ms in DEBUG INFO FOGGY), no video memory, no level reload.
- 250 to 560 hardware shadow triangles for a body; its extra CPU shows as "mesh" ms on the DEBUG INFO VERBOSE GPU row.
- The cost is real: the floor and the heroes then send 64-byte vertices to the graphics chip instead of 32, so the 30,000-vertex list budget holds only about 15,000 floor vertices (far floor detail drops out sooner in big rooms) while this value is on.
- DEBUG INFO VERBOSE shows the count as "m2" on the GPU row.
- Calibur and World Series reserve video memory (about 70 KB at 320x240, 131 KB at 640x480, 262 KB at 640x480 with anti-aliasing 2X) and apply on the next level load.
- (about 43 KB of video memory)
- One 128x128 texture, shared by the armour and the hands and loaded with them; costs a second pass over the Chief: up to 4000 more vertices a frame of its own (the scenery and wall detail keep theirs) and the CPU to transform the hands (1300-1618 triangles) or the Chief (653-1767 triangles) again.
- Distance fog is always on and costs nothing (the Dreamcast fog table): each map uses its sky's fog.
- (user 2026-10-23: it cost frame time and looked bad there)

## FAIRY on every character, FOGGY HILL (LOW) / (HIGH), half-dark floor shadows, the cone tip on the heel (2026-10-24, 40; code, boot pending)

Her orders via the lead (2026-10-24, three messages). OpenCE has no FAIRY or FOGGY HILL (one projected silhouette per object, render_objects.c render_object_shadow_*): all of this is the port's OBJECT SHADOWS row. Plan: <patches>/69_fairy_default_plan.md.

- **Presets.** Before: every preset FOGGY HILL (the brief said Performance was ITALIAN; the code and the docs said FOGGY HILL). Now Performance FAIRY, Balanced FOGGY HILL (LOW) (the old FOGGY HILL, stored value 10), Fidelity and Xtreme FOGGY HILL (HIGH) (stored value 9, the retired 16 + FULL LIMBS: an older image reads it as FOGGY HILL). A save that was exactly Performance, Fidelity or Xtreme with the old FOGGY HILL takes the new value once (`settings.c`, `MENU_FLAG_SHADOW_PRESETS`, bit 3 of byte 321; a new profile starts with it set); no HALOCFG version step.
- **Every character.** FAIRY and both FOGGY HILL values: every queued character with posed feet gets its two cones (`SHADOW_FAIRY_CASTERS` 6 -> 32, `video_shadow_cap` 16 -> 32 for these three values, `SHADOW_QUEUE` 16 -> 32, `FAIRY_CAPTURES` 36). The queue only holds what passed the frustum and cluster culls (`draw_models`), so "visible" is the culls' own. Range: `SHADOW_FAIRY_RANGE` 20 wu x the scope's magnification (`reflection_zoom`: focal against the unzoomed 35 degree half field, the player's own view only), faded over the last 2 wu (`shadow_fairy_range_fade`). It replaces OpenCE's 30-45 px size fade for a cone (a character 12 wu away is under 30 px); the darkness gate stays. Past the range FAIRY draws nothing, FOGGY HILL the leaning blob. No cone, the blob: a model without feet (hovering, legless), a body; a vehicle keeps its box. Props never cast.
- **FOGGY HILL (HIGH).** LOW, and in gameplay the soft self-shadow on the nearest `video_shadow_soft_actors` 4 characters, enemies included (`shadow_soft_hero`: any `m->character`, not Cortana, not a body; the opaque pass order is nearest first; the same 3 / 5 wu fade); cutscenes keep their 6 on both values.
- **Half the darkness.** `SHADOW_FLOOR_STRENGTH` 0.5 on every floor shadow's intensity in `draw_shadows` (blob, the volume hero's and soft caster's blobs, the vehicle box, the cones; the viewer and the bench too). The vertex colour is (1 - shadow colour) x intensity and the floor keeps 1 minus that: the darkest colour (0.03) at full intensity kept 3% of the floor (vertex 0xF7), now 51.5% (0x7C); a typical room (colour 0.6, intensity 0.7) 72%, now 86%. The volumes are unchanged.
- **The tip.** `shadow_foot_quad` ran `SHADOW_FOOT_APEX` (a quarter) of the cone back toward the light from `fairy_capture`'s heel: 0.75 .. 2.25 cone radii of shade on the light side of the heel. Now the quad runs from the tip (the heel) away from the light only. The footprint: the floor disc under the foot node sphere (centre dropped on the floor, its radius); the tip: the cone's shaded texels (> 5%) within a quarter cone radius of the start. `tests/fairy_tip_test.c` (the a10 marine's foot sphere 0.061 wu; yaw 0..350 in 10 degree steps; standing, mid-stride, foot raised; overhead, 45 degree and low light from 8 directions, the cone 3.0 .. 9.0 radii): the old quad 240% of the footprint radius and shade behind the heel, the new one 95% and none.
- **Cost (estimates from 69_shadow_bench's model; the bench boot replaces them).** At the safety cap, 32 characters: 32 prepares + 64 cones, 128 triangles, 256 vertices, 8.2 KB of TA list, about 34,000 px at 3 wu and 45 degrees; CPU about 0.5 .. 0.75 ms (the boots' 8 us a primitive, prepare included), PVR about 0.35 ms. A line-up of 6-12 with a crowd behind fills the cap: the same figure. FOGGY HILL (HIGH)'s 4 gameplay casters: the fast path's ~0.9 us a vertex (PERF_NOTES "FOGGY HILL fast path") x 300-900 vertices = 0.3-0.8 ms each, 1.1-3.2 ms for 4. Pips (`video_costs.c`, CPU / GPU / VRAM 0..4 within the row): FAIRY 1 / 1 / 0, FOGGY HILL (LOW) 2 / 1 / 0, (HIGH) 3 / 1 / 0.
- **Boot checks.** (1) A crowd on Performance (FAIRY): c20 / d20 Flood or an a10 corridor of crew: every character in view to 20 wu has its two cones, none missing past the 6th; DEBUG INFO frame time against FOGGY HILL (LOW). Through the sniper scope a far group keeps its cones. (2) A marine turning in place and walking (the a10 hangar, or the viewer on FAIRY with KEY SWEEP): the narrow end stays under the heel at every angle and as the cone grows, never ahead of the toes or behind the heel toward the light. (3) A vehicle (an a30 Warthog): its rectangular box, half as dark; ITALIAN blobs half as dark. (4) Fidelity (FOGGY HILL (HIGH)): the 4 nearest characters in gameplay, a Covenant one too, shade their own bodies within 5 wu.

## 2026-10-25 Mover wedge (03_mover_wedge): the airborne wall redo gets a budget, the mover loads first

Her report: "stuck in a prop, collision wonky and sticky for a while" (cafeteria benches, a10b). Three findings of the read-only hunt (<scratch>/dc-collision-hunt): the benches are level geometry 0.2-0.3 wu high against a 0.2 pill, a wall in OpenCE too (no step-up, by the rule); the airborne wall redo of `amove_player_step_aim` (a Halo: DCE DEPARTURE of the instant air control, OpenCE `units/bipeds.c` biped_update_airborne :2113 limits the air velocity change to `airborne_acceleration_maximum` per tick) trapped the body in prop creases; and `amove_load` refused on a short heap.
- **Redo budget** (`AMOVE_WALL_BUDGET` 0.04 wu): the redo counts only once the body is that far above the lowest point of its airborne stretch. Tried and dropped (sweeps below): redo only when pass 0 lifted the body (the a10d crease still hung), a steepness gate n.z < 0.5 / 0.6 (more climbs: 30 / 15 vs 9 on a10d), a vertical-speed gate with hysteresis (the wall climbed 48 wu at one a10d place), a pinned-frames release and a hop (no effect), no redo at all (the b30b wall climbs 5.2 wu in 1.77 s; 291 more climbs on a10d).
- **Pins** (`tests/amove_wedge_test.c`, real a10d / b30b data): the a10d crease start (-60.13, 29.29, 1.01) heading 13/16 leaves with 0.998 wu of room in 2 s (0.025 before); the b30b wall (-13.8, -16.6, -79.141) heading 0 rises 0.044 wu in 53 frames (0.013 before, 5.2 without the redo).
- **Sweeps** (host, the player on the mover from a lattice of floor starts, 8 headings x 1.5 s, stuck = no way out of 16 headings in 0.5 s; before -> after): a10d 30 -> 22 stuck, a10f 30 -> 24, a10g 14 -> 12, a10e 2 -> 2, a10a b c 0, b30b 1 -> 0; 0 new stuck anywhere. Walks that rise over 0.5 wu: a10d 9 -> 9 (1 new, 1 fixed), a10a +1 (2 new, 1 fixed), b30b +8 (all 0.505-0.51, the largest extra rise 0.57 wu), a10b c e f g unchanged. One outlier, a10d start (-71.75, 35.25) heading 45 degrees: rise 2.3 -> 8.3 wu (the mover's own embedded-pill recovery pops the body 48 wu in one frame on that path); not chased. The 22 a10d stuck that remain are stuck without the redo too (OpenCE's mover alone traps a body in the pile's V).
- **Mover first** (`level.c load_assets`): `amove_load` now runs right after `coll_load` with no heap probe, before the models, cards, the player's other bodies and the shadow proxies; only a failed allocation declines it. campaign_floor.py already counts the mover in every floor; the 576 KiB `AMOVE_RAM_RESERVE` still applies to the shadow proxies. Not measured on hardware: the first boot's VERBOSE MOVE row (`bip`) and the LOADRAM rows show it.

## 2026-10-25 SH4DOW-DC moved to third_party, Calibur / World Series menu cut, FAIRY extra lamp cones (code, host tests green, boot pending)

- **Library**: the repo-root `sh4dow-dc/` is now `third_party/sh4dow-dc/` (a real copy of the standalone SH4DOW-DC checkout at 12b9bc1, "Packed column lists", its `.git` and `build/` left out). The game still links only `sh4dow_dc.c` (the old list path, `sh4dow_strength_list` / `_rel`); the packed column lists the library now offers are not used by the game yet (a separate piece, no speed claim here). The library is additive over the old copy: no game call changed. Host tests: `tests/test_sh4dow_dc.py` (the SH4ZAM path now links `shz_xmtrx_sw.c`; `bench/` is allowed to include KallistiOS). SH-4 compile (`kos-cc -O2`, the game's flags) of `sh4dow_dc.c`, `sh4dow_foot.c`, `level.c`, `shadow.c`, `dynlight.c`, `menu.c`, `menu_draw.c`, `settings.c`: clean (level.c keeps its old format warnings).
- **OBJECT SHADOWS menu** (user 2026-10-25): seven values, OFF, ITALIAN, FAIRY, FOGGY HILL (LOW), FOGGY HILL (HIGH), CALIBUR, WORLD SERIES. CALIBUR is the former CALIBUR (HIGH) (stored 13, vehicles too), WORLD SERIES the former WORLD SERIES (COLOUR) (stored 12). Stored values 5, 6 and 7 (the HEDGEHOG pair and CALIBUR (LOW)) load as 13, and 11 and 14 (WORLD SERIES (LOW) / (HIGH)) load as 12, through `video_shadow_kept` which `menu_sanitize` applies on every load: no stored index moved, no HALOCFG step (still v38, bytes unchanged; an older build reads the byte as the value it always was). The viewer's SHADOW row has the same seven and starts on CALIBUR (WORLD SERIES (LOW) before).
- **FAIRY extra cones** (FAIRY and both FOGGY HILL values): see docs/CONTROLS.md "EXTRA LAYERS". New: `dynlight_reach`, `shadow_foot_layer_*`, `fairy_layers`; library `sh4dow_foot_layer_weight` / `sh4dow_foot_layer_distinct`. Boot check: VERBOSE FOGGY "cones" count rises near lamps; a character under a lamp in a10 / b30 gets two to five cones a foot; none past 8 wu; no frame spike (48 cones a frame at most, 192 vertices).

## 2026-10-25 FOGGY HILL on SH4DOW-DC's packed column lists only (her ruling: the old list path is gone from the game)

- **What changed** (`level.c` head_ss_*): the soft limbs (FOGGY HILL (LOW) and (HIGH), the viewer's FOGGY HILL) now use only the library's packed lists (third_party/sh4dow-dc 12b9bc1, "Packed column lists": `sh4dow_ball_pack`, `sh4dow_capsule_pack`, `sh4dow_strength_packed_n`, `sh4dow_strength_packed`). A run of one node's single-bone vertices (they come grouped by node, at most `HEAD_SS_RUN` 64) is shaded by one `sh4dow_strength_packed_n` call (one FTRV a vertex, the next issued before the current one is shaded; an empty pack writes 0s, a solid one 1s without projecting); a two-bone blended vertex walks its pair's capsule pack. The old per node index lists (`head_ss_node_list`, `sh4dow_ball_columns`, `sh4dow_strength_list`), the 48-slot pair table (`head_ss_pair_list`, `HEAD_SS_PAIRS`) and its "table full" fallback are deleted; no switch keeps them. What stays generic (not a list): `sh4dow_strength_rel` for an out of range node id and for a model whose node spheres are not built (`lists` 0). The PREF of the xf record two vertices ahead went with the old loop (the library measured no gain from prefetching in its run loop).
- **Packs in a cache**: a pack is 1,040 B (32 entries of 32 B), so one per node and pair of a skeleton would be about 116 KB; `HEAD_SS_PACKS` 16 slots (16.6 KB, keyed by node or pair, emptied for each character, round robin) replace the old lists and pair table (about 7.3 KB): **+10.6 KB of BSS**. (Corrected in "Pack cache follow-up" below: a drawn character needs about 33 keys, more than 16 slots hold, so later parts often rebuild a pack.)
- **Library**: cypressru's packed column list PR is merged upstream (SH4DOW-DC main bed4aa3, the same tree as the 12b9bc1 copy in `third_party/sh4dow-dc`); the copy is unchanged.
- **Linked ELF** (kos-cc -O2, `--gc-sections`, HEAD 2f4ad6a vs this piece): `.text` +896 B, `.rodata` +48 B, `.data` 0, `.bss` +10,656 B. The linker now keeps `sh4dow_ball_pack`, `sh4dow_capsule_pack`, `sh4dow_strength_packed_n` instead of `sh4dow_ball_columns` / `sh4dow_capsule_columns`, which are bigger than the old list code they replace; the earlier audit's text -6.1 KB / rodata -2.1 KB does not hold at this HEAD.
- **Parity, host** (`tests/sh4dow_census.c`, every skinned model of the built `assets_build/disc/*/models.pak`, bind pose, two lights; `tests/test_sh4dow_dc.py` runs it when the paks exist): 278 model-lights, 1,063,664 vertices, 162,296 packs (1,232 empty, 4,849 solid). Packed against every column: **0 mismatches, worst 0.000009** (the old lists: worst 0.000063); **old list against packed: 0 mismatches (2e-4 and 1/255 of the colour), worst 0.000054**; every pack holds as many columns as the old list. Same on the plain C and the SH4ZAM paths.
- **Host timing** (`sh4dow_census --bench`, the rigid vertices of the same models, 40 passes, lists and packs built before the clock; a PC, not the SH-4): plain C path, old list 212 ms, packed per vertex 186 ms (1.14x), packed runs 189 ms with their own projection included (the list loop's was outside the clock). On the SH4ZAM host path the run call goes through SH4ZAM's software XMTRX (a function call a vertex) and is meaningless as a timing. The library's own SH-4 figure (bench.elf, Flycast pipeline model): 1.88x for the run call over the list loop. Only the boot measures the game.
- **Boot check (VERBOSE, DEBUG INFO FOGGY)**: the new row `packed: packs N  skipped runs M  us/vert X` under the FOGGY rows; compare `ms tubes` and `us/vert` with the last reading of the same shot (the a10 line-up: tubes 84, chars 6, verts 5406). The look must be unchanged: the chin lit, the arm columns on the chest, the head column below the collar.
- FAIRY, the foot cones and the extra lamp cones never used column lists (shadow.c's own cone geometry, `tests/sh4dow_foot_parity.c` against the library's foot code): unchanged by this step.

## 2026-10-25 Foot cone tiers (her ruling): cones = feet x lights

- **Rule** (her words: "Each character gets one cone per foot bone, so all bipeds get 2 cones on FAIRY. FAIRY high gives them up to 8 because of up to 4 lights"; her answers in f2's session: LOW = one cone a foot, HIGH = 8 a character in all, FAIRY follows the HIGH rule, a cap of 192 extra cones a frame, the extra cones only inside half the radius, "beyond that simple 1 cone per foot as before because too far to tell much in 480p"): FOGGY HILL (LOW) one cone a foot to the full 20 wu (61 m); FAIRY, FOGGY HILL (HIGH), and CALIBUR / WORLD SERIES for the characters past their volume range: within `SHADOW_FOOT_LAYER_RANGE` 10 wu (30 m, half of `SHADOW_FAIRY_RANGE`; 8 wu before) up to `SHADOW_FOOT_LIGHTS` 4 lights a foot with the main one (3 extra), 8 cones for a biped, past it one a foot. `menu.c video_shadow_layers` says which value draws the layers (no stored value changes meaning, no HALOCFG step); `level.c shadow_cone_layers` gates `fairy_capture`'s light gathering and the draw. A non-biped: one cone per foot node `shadow_pick_feet` finds (the lowest node and the lowest on the other side, so at most 2), times the lights within the range; a model without feet keeps its round blob, a vehicle its box (no cones), unchanged. Dreamcast departure on Dreamcast-only values: OpenCE casts one shadow per object (`object_lights.c build_distant_lights :2354-2368`).
- **Budget**: `SHADOW_FOOT_LAYER_FRAME` 192 extra cones a frame (48 before), inside the translucent list's `verts_left`. Worst case with 8 characters inside the half radius: 8 x 2 feet x 4 lights = 64 cones (16 main + 48 extra), 256 vertices, 128 triangles; the 192 cap is met only at 32 characters (the queue's limit) inside 10 wu with 4 distinct lights each: 32 x 8 = 256 cones, 1,024 vertices. (4 vertices a cone before near-plane clipping.)
- **Linked ELF** (kos-cc -O2, `--gc-sections`, vs the packed piece): `.text` +32 B, `.rodata` +240 B (the longer notes and the FOGGY row), `.data` 0, `.bss` 0.
- **Boot check (VERBOSE, DEBUG INFO FOGGY)**: the row `blobs B  cones C (extra X of 192)  HIGH|LOW`: on FOGGY HILL (LOW) extra stays 0 and C is 2 a character in view; on FOGGY HILL (HIGH) near lamps within 30 m extra rises, never past 6 a character. (Since the follow-up below, the page counts the cones and blobs of every OBJECT SHADOWS value, FAIRY's included.)

## 2026-10-25 Pack cache follow-up (lead review): 32 slots of 528 B, no scan, the cache under test

- **What was wrong**: the 16-slot cache was scanned linearly per lookup (9 compares on average) and a skeleton's parts reuse more keys than 16 slots hold. Replaying every part of every skinned model (every LOD and permutation at once, an upper bound) gave 87 builds a character-frame against 35 keys. What `draw_regions` really draws (each region's first permutation, one geometry, opaque parts then the rest, gameplay parts) is smaller: 33 keys a character on average.
- **What changed**:
  - `third_party/sh4dow-dc/include/sh4dow_dc.h`: `SH4DOW_COLUMN_MAX` is guarded by `#ifndef`. The default stays 32; the library's own tests and bench build with it.
  - The Makefile builds the game and `sh4dow_dc.o` with `-DSH4DOW_COLUMN_MAX=$(SH4DOW_COLUMNS)` (16). A stamp rebuilds `level.o` and `sh4dow_dc.o` together whenever the value changes, because their struct sizes must match. A character takes at most `HEAD_SS_MAX` 14 columns, checked by a `_Static_assert` in level.c. A pack is 528 B (was 1,040) and `head_ss.frame` is about 2.1 KB smaller.
  - New `src/head_ss_cache.h`, holding the cache and the vertex runs: 32 slots (`HEAD_SS_PACKS`), a node to slot table, a direct-mapped pair table of 64 entries, round robin. A lookup is a table read, no scan.
  - `level.c` `head_ss_node_pack` and `head_ss_part_vertices` call the header.
- **Library copy vs upstream**: `third_party/sh4dow-dc` now differs from SH4DOW-DC main bed4aa3 by that guard only. To upstream it, in `include/sh4dow_dc.h` replace `#define SH4DOW_COLUMN_MAX 32    /**< \brief Columns a frame holds. */` with `#ifndef SH4DOW_COLUMN_MAX` / the same line / `#endif`.
- **Builds a character-frame** (`tests/head_ss_cache_test.c` over the built paks; 278 model-lights; keys, builds before at 16 x 1,040 B, builds now at 32 x 528 B):

  | What is drawn | Keys | Before | Now |
  |---|---|---|---|
  | OBJECT DETAIL Performance | 32.6 | 38.6 | 35.3 |
  | Balanced | 32.9 | 38.8 | 35.1 |
  | Fidelity | 34.6 | 41.6 | 37.8 |
  | Xtreme | 34.6 | 41.6 | 37.8 |
  | Far mesh | 30.1 | 35.9 | 32.6 |
  | Every part (upper bound) | 35.1 | 88.4 | 64.0 |

  That is about 9% fewer builds where it counts. The scan going away is the other saving: 174 to 214 lookups a character-frame no longer compare up to 16 keys each. The caches are per character, so the 4 nearest FOGGY HILL (HIGH) characters each take these numbers.
- **Keys at Xtreme, the most per model**: Cortana (and halo_enhanced) 114, the first person arms 72, H2 Cortana 62, Engineer 53, Keyes 48, combat Flood (human) 45, Elite spec-ops 44, Jackal 42, Elite 38, Hunter 36, Marine 35, the Chief 27, Grunt 27. What is capped: the columns (`HEAD_SS_MAX` 14 a character), the node ids (`ANIM_MAX_NODES` 64) and one light direction a character. What is not capped: the keys, which are the nodes that have vertices plus the two-bone pairs the skin blends.
- **Option C, rejected**: shading only the K most used keys of a character and leaving the rest unlit. Measured on the same frames:
  - K 16: 15.4 builds, a mean loss of 12 to 14 colour steps (of 255), 7.5 to 8.7% of vertices off by more than one step, worst 166 steps (a whole limb's shade gone).
  - K 24: 21 builds, still a 4.6 to 5.9 step mean loss.
- **Parity** (`tests/test_head_ss_cache.py`: the synthetic skeleton always, the paks when built). 2,852,570 vertex shades against the every-column result: **0 mismatches, worst 0.000009**, at 32 slots and with eviction forced (1 and 3 slots). The test keeps its own record of whose pack each slot holds and counts a hit on any other key's slot as an error; a header with the owner check removed fails at every slot count. `tests/sh4dow_census.c` at `SH4DOW_COLUMN_MAX` 16: the same 0 mismatches as at 32.
- **Linked ELF** (kos-cc -O2, `--gc-sections`, vs HEAD 9c68880): `.text` +576 B, `.rodata` 0 (+16 B in a dirty tree's build stamp), `.data` 0, **`.bss` -1,568 B**.
- **Boot check (VERBOSE, DEBUG INFO FOGGY)**: compare `packed: packs N` (now about 35 a FOGGY character) and `us/vert` with the last reading. The look must not change.


## Cutscene 512 for every character (2026-10-26, her asks via the lead; code and host tests only, nothing booted)

DEPARTURE from the gameplay textures, toward OpenCE for the picture: OpenCE `rasterizer_xbox.c rasterizer_set_texture` binds a shader's base map at its authored size and the model pass samples it with its mip chain (traced for the Chief and Cortana in `src/hero512.h`, 2026-10-22; the same call serves every model). The Dreamcast pool is about 1.8 MB at 640x480, so the better map is a second pak entry loaded only for a cutscene.

Her words: "It's only for cutscenes that the better textures happen", "Give marines, crewman, pilot and enemies their 512x512 too in cutscenes. Everyone gets 512 in cutscenes now because we have the space", "We will lower the scenes with 512x512 selectively as we need to, if we have to and the buffer does not catch it", "like we do with audio".

- **What changed.** Before: the Chief's `cyborg` map and Cortana's Halo 2 map had a 512 twin (89,430 B), resident only while the character was within 1 wu of the camera. Now every character base (diffuse) map of every map gets a twin when the twin is larger than its gameplay map (`convert_bitmaps.hero512_candidate`: every bitmap under characters and cinematics/johnson except control, environment, effect and face maps), and the distance rule is gone.
- **Never upscaled.** The twin's square side is the largest power of two, at most 512, whose square holds no more pixels than the original (`hero512_twin_side`, mirrored in `convert_bitmaps.py`): 512x512 -> 512 (89,430 B), 512x256 and 256x512 -> 256 (23,894 B), 256x256 -> 256, 128 originals have none. The gameplay maps are 128 (Chief 256) and stay byte for byte.
- **One switch.** `hero_base_tex_size(character, texcap_on, ladder_step)` (`src/hero512.h`): 512 for Chief 1, Cortana and everyone else; 0 (the gameplay map) for the Halo 2 Chief, in the Performance preset (texture cap on) and when `ladder_step >= HERO512_LADDER_TIGHT` (1). `level.c hero512_set_ladder_step(step)` is the RAM ladder's hook; nothing calls it yet.
- **The budget loader (the pattern of `outpost_voice.c ov_prepare`).** `hero512_plan` lists the base maps of the scene's characters that have a twin (a baked scene: its own actors, after its textures and cards are in, `preload_scene_models`; an in-level cutscene: every character model of the level, on its first frame), orders them (`hero512_rank_key`: tier 0 the Chief and Cortana, tier 1 Keyes and Johnson, tier 2 everyone else; inside a tier the larger bounding radius first), takes each only if `hero512_fits` (free pool >= its bytes + the reserve, 32 KB baked, 192 KB in-level) and prints `CUTSCENE 512: N of M at 512, X KB free` (N, M count maps). A map that does not fit keeps its gameplay map. No scene is lowered by default; the per-scene override table is empty until a boot measures a scene too big.
- **RAM and VRAM.** A twin is read through one temporary buffer (at most 89,462 B, freed at once) straight into the pool; no RAM copy is kept. VRAM: the twins of the scene while it plays (the gameplay maps stay resident beside them), all given back when the cutscene ends (`hero512_release`, `render_drain` first) or the preset is Performance.
- **Not measured (needs a boot).** The pool left by each scene's own textures, so which scenes get lowered; the table below is the twins' bytes against an empty pool only.

| Cutscene | Characters (from cinematics_report models_by_bsp, x10 also the profile's grunts) | Twin bytes |
| --- | --- | ---: |
| a10 x10 (opening) | Keyes, Cortana (Halo 2), crewman, Chief, marine_armored, grunt | 441,694 |
| a10 x20 (bridge) | Keyes, Cortana, crewman, Chief | 250,542 |
| a10 x30 (escape) | Chief, marine_armored, pilot | 298,330 |
| a10 x20_handover | Keyes | 47,788 |
| a30 bridge | Chief | 89,430 |
| c10 x50 | Chief, flood infection, marine | 185,006 |
| c10 extraction | Chief, Monitor | 178,860 |
| c40 insertion | Cortana (Halo 2), Chief, Monitor, sentinel | 357,720 |
| d20 insertion / captain | Chief, flood captain | 178,860 |
| d20 lift / fall | Chief | 89,430 |
| d40 x70 | Chief, flood carrier, flood combat elite, flood combat human | 536,580 |
| d40 x70_legendary | Chief, elite special, flood combat elite, flood combat human, Johnson | 584,368 |

Disc growth (bitmaps.pak of each map, every character base map present in it; the in-level cutscenes use whatever is in the level): a10 519,522 B, a30 615,098, a50 710,674, b30 704,528, b40 615,098 = 3,164,920 B on disc 1; c10 1,086,142, c20 649,904, c40 1,121,638, d20 1,032,208, d40 978,274 = 4,868,166 B on disc 2 (the Chief's existing twin, 89,430 per map, is not counted). The gallery keeps its own maps (`gallery.pak` is not touched).

Rebake: `python tools/assets/convert_bitmaps.py --map <m>` for all ten maps (each map's `bitmaps.pak` and `bitmaps.json` gain the 0xB0 entries), then restage with `python tools/assets/build_map.py --map a10 --stage-only` and rebuild the image. Cortana's twin is baked by `apply_preferred_models.py` and is unchanged. An old `bitmaps.pak` without the new entries plays as before.

## Boot 2026-10-26: v0.3.8 Build 1 (8b09a38), Flycast, a30_a

Her report: "the BSP issue is gone" on a30_a (the map that ran at 99.9 % heap with slow BSP frames). Booted on Flycast only; real hardware and d20 hangar not yet tried, and no serial lines were sent. What changed between the image that showed it and this one: `PERF=1` and its flags removed (7130ca0, no stale objects: fresh archive, full clean compile), the RAM ladder (a008d35: F1-F4 buffers freed or loaded per mode, the detail store no longer retries a failed 128 KB allocation every chunk every frame), the CAMDIAG lines, the debug panels (old VERBOSE back with a BSP tab, KOS own value). Which of them fixed it is not known: the BSP tab's cause line and DETAIL store failed N on the next slow frame will say. Still to check: real SH-4 (the BSP error was seen on real hardware), d20 hangar (slow frames, black picture), serial lines CAMDIAG / Out of memory / LOADRAM.

## 2026-10-26 FOGGY HILL (LOW) gets the 8 foot cones (her ruling; code and host tests only, nothing booted)

- **Rule** (her words: "the LOW gets the 8 (2 feet x 4) fairy cones, same as MAX for all characters in range up to the maximum allowance; default yes; Balanced (preset LOW) pays the extra cones by default"): `menu.c video_shadow_layers` cells 10 (FOGGY HILL (LOW)) and 8 (16 + SOFT LIMBS, loads as 10) 0 -> 1. No level.c logic change (`shadow_cone_layers` gates the capture and the draw), no stored value changes meaning, no HALOCFG step. LOW now draws exactly HIGH's cones: up to 4 lights a foot within `SHADOW_FOOT_LAYER_RANGE` 10 wu x zoom, one cone a foot to 20 wu, the 192 extra a frame cap, 32 characters, `verts_left > 12`. The only LOW / HIGH difference left: HIGH's gameplay soft shade on the nearest `video_shadow_soft_actors` 4 (cutscenes: 6 on both).
- **Lights**: the layers need lights near the character. Balanced is ROOM LIGHT, so only the baked lamps (`lamp_bake`) count; outdoor or unlit crowds add nothing. FIXED SUN (Performance) adds none on any value.
- **Cost (estimate, not measured)**: per extra cone one quad, 4 vertices / 2 triangles on the translucent list plus `shadow_foot_quad`; per character within 10 wu one `dynlight_reach` over <= 16 lights and a 4-entry sort. LOW per biped 2 -> at most 8 cones (+24 vertices). At ~3-8 us a cone: 10 lamp-lit characters with 4 distinct lights = 60 extra cones ~ 0.2-0.5 ms; the 192 cap ~ 0.6-1.5 ms and 768 vertices. No VRAM (the 2 KB foot texture is already up), no modifier volume.
- **Text**: the VERBOSE FOGGY row now reads `blobs B  cones C (extra X of 192)  LOW|HIGH[  layers]` (LOW / HIGH from `shadow_soft_actors`; before it printed HIGH whenever the layers were on, which would have read HIGH on LOW). Menu notes: the cone sentence moved from HIGH's note to LOW's; GAME_GUIDE and CONTROLS say the same.
- **Boot check (Balanced, VERBOSE / DEBUG INFO FOGGY)**: a lamp-lit crowd on a10 (the cryo / bridge lamps) or d20: `extra X` rises above 0 on LOW, at most 6 a character within 30 m, never past 192; the FOGGY `ms ... floor` timer is the cost; outdoors on ROOM LIGHT X stays near 0.

## 2026-10-26 32 MB RAM mod: two caps lifted automatically (her ruling; code and host tests only, nothing booted)

- No setting, menu row or save byte: KOS probes the mod at power-on (startup.S) and `HW_MEMSIZE` reads 16 MB or 32 MB at run time; `src/ram32.h ram32_active` is true from 24 MB. Stock consoles: every cap exactly as before.
- On a mod: `MOTION_CARD_RAM_MAX` 256 KB -> 1 MB (scripted card pose data; VRAM caps unchanged) and the sound block read run `SFX_BLOCK_READ_MAX` 128 KB -> 512 KB (biggest footsteps block, c10 401 KB, in one read; AICA still 2 MB). Not lifted: CHIEF2_TIER_MAX, VRAM, baked paks.
- Boot check (Flycast `Dreamcast.RamMod32MB = yes`): serial `RAM MODE: 32 MB console detected: motion card cap 1024 KB, sound block 512 KB` at each level load; VERBOSE `MAIN RAM 32768 KB total`. With `no`: no RAM MODE row, `MAIN RAM 16384 KB total`.
## 2026-10-27 FIREFIGHT / OUTPOST AUTO pacing at FRAME RATE 60 (her request: "a slog when it goes between 30-60"; code and host tests only, nothing booted)

- Halo: DCE DEPARTURE on top of the FRAME RATE 60 departure (c3000f5). OpenCE has no 60 mode: it throttles to vblank interval 60 / 30 = 2 (main.c:2550-2556, wait 2735-2770) and ticks at 30 (TICKS_PER_SECOND, main.c:2078). The fallback is exactly that cadence.
- `src/frame_pace.c frame_pace_auto_step`: at interval 1, 3 frames longer than one vblank within a 30-frame window lock to interval 2; at interval 2, `hold` frames in a row (60 = 2 s) with work (max of CPU busy without the PVR wait, and the last render's GPU time) under 12 ms return to 1. A drop within 120 frames of a return doubles `hold` (cap 480 = 16 s); a lasting return resets it. `video_apply_options` restarts it at 60 (resume, row change).
- Wired in `level.c render_world` after `pvr_scene_finish`, only `firefight_mode && ff_fps60` with the row's interval 1; campaign, FIREFIGHT 30 and the viewer are unchanged. No render skip code: gameplay already steps fixed 30 Hz ticks from real dt (GP_STEP, GP_MAX_STEPS 2, dt clamp 0.1 s), so at the 30 lock every frame is one tick and the game speed does not change.
- Serial: `FRAME PACE 60 -> 30 lock: cpu .. ms gpu .. ms, locks N returns M, next return after X s calm` and the `30 -> 60` line; DEBUG INFO FF row shows `60>30` while locked. Boot check: a MAYHEM wave should print a lock and hold it, not flip every second.

## 2026-10-27 Balanced near set (her request for b6: "Balanced was only supposed to show the nearest and/or currently targeted enemy as non-far LOD"; code and host tests only, nothing booted)

- Halo: DCE DEPARTURE (SH4 vertex cost). OpenCE `models.c:1059-1064` render_model picks every object's slot by its projected diameter against the slot's `detail_cutoff_pixels` (`render_cameras.c:340-354` the diameter, `render_objects.c:456-471` object_get_level_of_detail_pixels). At OBJECT DETAIL BALANCED in gameplay (not in a cinematic, `cinematic_on` or the gallery) a living hostile character draws its near geometry only when it is in the near set; every other one its far geometry (Halo's super low), also inside the character near floor and under an editor HIGH.
- The set (`src/balanced_near.h balanced_near_pick`, host test `tests/test_balanced_near.py`): the aim assist target (`aim_cur.actor` while `aim_has`, aim.c aim_find_c) first, then the nearest hostiles in front of the camera that a sight ray reached lately (`character_hidden`'s occl state) or that are within 12.2 wu (`MODEL_TIER_FAR_MIN_WU`), up to 2 in all. A slot that leaves the set keeps near 15 ticks (0.5 s), so for up to 0.5 s more than 2 can be near; the swap is a plain mesh swap, no fade.
- Asked: placements that passed draw_models' culls this frame (`balanced_note` in the first loop of the opaque pass, `balanced_near_frame` after it, both passes read `bal_near`). Never: the player, allies, FIREFIGHT bots, heroes, Cortana, vehicles, props; a model whose far geometry is not lighter (`model_far_lighter`: Hunters) stays near and takes no place. OUTPOST / FIREFIGHT roster enemies were already on their far mesh (`ff_low_far`).
- Cost: one note per drawn hostile placement plus 3 passes over the 32 actor slots a frame. VERBOSE row `BALANCED NEAR n of m hostile characters` once a second.
- Boot checks: a10 / a30 fights at BALANCED, the CHARS row's far count up, no flicker as two enemies trade nearest, the aimed enemy sharp at range.

## 2026-10-27 ENEMY HIDE AND SLEEP + Performance OBJECT DISTANCE 16 wu (her decisions; code and host tests only, nothing booted)

- Halo: DCE DEPARTURE (SH4 vertex and AI cost). OpenCE draws every object in a rendered cluster with no distance cut (`render/render_objects.c:420` find_rendered_objects -> `structures/structure_visibility.c:725`; only `detail_cutoff_pixels`, `models/models.c:999`, and the fog-clamped z_far, `render/render.c:477-498`), fades no unit, keeps a corpse until garbage collection with no fade (`objects/objects.c:4261-4409`), lets aim assist and shots reach dormant actors (`game/aim_assist.c:424-434`, `physics/collisions.c:1693-1700`) and makes an actor dormant only outside the players' PVS (`ai/actors.c:3972-4035`, `ai/encounters.c:635-779`). The port drew every enemy of the map at any range (a card past the mesh range) and thought for every one the PVS held.
- Now, campaign gameplay only (`level.c` ENEMY HIDE AND SLEEP, `actor_veil_frame` after `gameplay_update`): an enemy of the player past OBJECT DISTANCE (`object_reach`) that is not fighting the player (target = the player and still perceived, or attacking) is not drawn (no transform, no skin, no held weapon, no shadow capture) and `gameplay_t.actor_veiled` makes the player's hitscan, projectiles, melee fan and aim assist pass it (area damage is not a ray and still reaches it; damage wakes it). Fighting the player it fades in over 0.5 s and stays until it dies or stops fighting, then fades out; a card cannot fade, so a carded one shows from half way. Its body takes its alpha and fades past the reach; bodies fade over 1 s (`CORPSE_FADE_TICKS` 30, was 15). Hidden is alive: script counts and encounters unchanged.
- Sleep: an idle enemy (no target, no ai.c goal, not seated) farther than 50 wu (152 m) from the player also wants to be dormant (`gameplay_set_awake_range`, `gameplay.c tick_dormancy`: OpenCE's 60 tick timer, its exceptions and the port's damage wake stay); never while a cutscene runs. A squad the script migrates keeps walking (its goal), as OpenCE wakes an actor that starts a move (`ai/actor_moving.c:574`); a far fight between Covenant and marines goes on (a target).
- Review fixes (Opus, 2026-10-27): engaged = any live target or attacking (allies' fights reveal too); shooters and snipers (`actor_shooter`) are never hidden (the earlier PERF_NOTES ruling); seated crews follow their vehicle (enemy ships to the fog, no empty seat); `veil[]` cleared with the bodies on every revert and BSP unload (`actor_death_reset`).
- Off in cutscenes, FIREFIGHT (its own reach rules) and at OBJECT DISTANCE FAR (Xtreme). Performance's OBJECT DISTANCE is 16 wu (49 m; 24 wu before; her note said "59 m": the menu shows 16 wu as 49 m).
- Boot checks: a30 / b30 open fields at Performance: far enemies absent until a fight, no pop when one engages (0.5 s fade), shots and the red reticle pass hidden ones; VERBOSE CHARS drawn count down; AI ms down on a30 with the encounters past 152 m asleep; a hidden enemy killed by a grenade leaves no visible body; mission scripts that count kills still finish.

## 2026-10-27 Far-far props (XFAR): trees as cards, rocks as her low-poly meshes (her decisions; asset side coded in a copy, nothing booted)

**Departure, looks only (Dreamcast: SH4 vertex cost, RAM, VRAM).** OpenCE draws a prop's whole mesh at any size (`models.c:999/1046-1051`, `render_objects.c:456-471`); the port already cuts props at OBJECT DISTANCE (16 wu at Performance and Balanced). Her ruling: out to 50 wu (152 m) a far-away prop stays visible, as one cheap shape. Her explicit OK overrides the 10-19 "trees never cards" and 10-21 "no machine decimation of props" rulings for this far tier only.
- **What (asset side, `convert_models.py` XFAR_*, `tools/assets/xfar.py`).** Trees (prop models named tree*, more than 150 triangles; stumps and fallen trunks keep their own mesh): a cross-quad, 4 triangles, 128 x 128 ARGB1555 VQ atlas (front | side, 64 x 128 each), 1-bit alpha, 7.4 KB per tree type, rendered from the tree's own mesh (`cross_quads.pak`, 'DCXP' / 'DCXC', layout in `xfar.py`). Rocks: her hand low-poly `boulder_granite_small / large / gigantic` (`import/3d/<map>/scenery/<name>/<name>_xfar.obj`, 16-20 triangles, one rock for the model's five permutations) and Halo's mesh cut (quadric) to 40 triangles for the other organic props over 150 triangles (a50 rock_large, d20 rock_shard*); props of 150 triangles or fewer keep their own mesh out to 50 wu (no row). Both in `models_x.pak` (DCMT like `models_a.pak`, rows {tag, offset, size, crc of the models.pak blob}); `models.pak` is byte for byte what it was. Hard-surface props over 150 triangles and doors are not included (door check: none passes).
- **Measured (bake, 2026-10-27).** Hand rocks 2.5 to 2.9 KB each (80 to 100 triangles over the five permutations, bounding box within 16 to 22% of Halo's, her UVs checked against the texture); QEM 40: 2.2 to 2.5 KB each (a50_rock_large UV stretch 1.72, the shards 0.97 to 1.01).
- **Engine (lane A):** far_scenery placements only (kind 0, no actor, not a cutscene, not FIREFIGHT), from OBJECT DISTANCE x 0.85 out to min(50 wu, far clip) while OBJECT DISTANCE is under 50 wu; the real mesh keeps its fade on top, the far-far shape is opaque under it and fades over its last 15%; no shadow, pose, matcap or reflection; counted in `OBJECT_VERTEX_BUDGET`, farthest first to drop; collision unchanged; the side paks load in gameplay only and only when the heap after the BSP load is above a threshold (no pak or no heap = today's look; a failed card upload shows nothing, never a mesh).
- **Boot checks:** an a30 / a50 / b30 hillside at Balanced and Performance: trees past 49 m are crossed cards that do not turn with the view, boulders hold their silhouette; no hole where the mesh fades (cross-fade); VERBOSE vertex count against the same view before; a30 Balanced loads (RAM).

## 2026-10-27 XFAR engine (piece B, level.c; code only, nothing booted)

- Halo: DCE DEPARTURE on looks only (SH4 vertex cost, RAM / VRAM); OpenCE draws a prop's whole mesh at any size (`models/models.c:999`, `:1046-1051`; `render/render_objects.c:456-471`); her OK (2026-10-27) overrides the 2026-10-19 / 2026-10-21 prop rulings for this tier only. The asset side is the section above.
- A far scenery placement (`far_scenery`: kind 0, no actor, not a cutscene, not FIREFIGHT) is drawn past OBJECT DISTANCE out to `XFAR_WU` 50 wu (min the far clip), only while OBJECT DISTANCE is shorter: `models_x.pak` meshes (`model_t.xfar`, drawn whole), `cross_quads.pak` tree cross-quads (`model_t.xquad`: two quads, front XZ / side YZ, TR list like the cards), and light props on their own mesh (a size 0 `models_x.pak` row: `model_t.xfar_self`; `object_reach_rule` gives them XFAR_WU). The far-far starts at 85 % of the reach, opaque under the real mesh's fade, and fades over the last 15 % of 50 wu. No pose, shadow, matcap, env or fairy.
- Load: `xfar_load_meshes` after `load_models` (a mesh only while the heap keeps `XFAR_RAM_MARGIN` 512 KB), `xfar_load_cross_quads` after every HUD, world and model texture (a card only while VRAM keeps 256 KB); campaign gameplay only, else today's look. Serial: `XFAR: <n> far-far meshes (<KB> KB RAM), <n> props on their own mesh, out to 50 wu`, `XFAR: <n> cross-quads (<KB> KB VRAM)`.
- Budget (Opus review): `xfar_draw` stops at draw_models' object floor + 60 vertices, on the translucent list also keeping `FX_VERTEX_RESERVE`; an opaque far-far mesh at full alpha skips the translucent pass.
- Known look differences: the card is lit by the frame brightness only (the near mesh by its placement lighting), so a lamp-lit tree may step in brightness in the 85-100 % band; a placement's yaw turns the cross with it. The boulder blob's parts are whatever the `_xfar` blob holds (asset side).
- Boot checks: a30 / b30 / a50 at Balanced or Performance: trees and boulders to the horizon out to 152 m, no hole in the cross-fade band, the far edge fades; tracers, particles and held cards still drawn with many trees in view; a30 RAM and VRAM rows within a few KB.

## 2026-10-27 a30 / b30 Balanced main RAM: tag names, early render buffers, RAM LADDER L2 (her picks; code only, nothing booted)

- Platform: 16 MB main RAM; a30 at OBJECT DETAIL Balanced ran out (her reports; docs/archive/campaign/RAM_DEGRADE_LADDER.md, `D:`-side numbers in the lead's a30mem notes). These are Dreamcast resource-lifecycle adaptations, not OpenCE behaviour changes; OpenCE keeps its tag table and names resident for the whole game (the Xbox has 64 MB) and its render buffers are the GPU's.
- **Tag names after load** (`assets.c asset_tag_names_drop`, `level.c tag_name_runtime`, `tag_index_needs_open`): at the end of a campaign gameplay load (not FIREFIGHT or a cutscene) the tag index keeps its rows and classes but only the names the game asks for while playing (HERO_MODELS, the a10 cryo tube, the oxy tank); the string table is compacted in place (strictly ascending offsets, else nothing is done) and shrunk with realloc. Every loader reads the whole index again (load_assets, FIREFIGHT, the ONI DATABASE, a scene's preload). Audit of the 44 `asset_tag_name` callers: four runtime users (corpse_fade_alpha, cine_held_card_test, campaign_cryo_model, the VERBOSE oxy watch) are covered by the kept names; the rest run during a load or only print a name. Serial: `TAGNAMES: <KB> KB of tag names freed after load` (expected 150-190 KB).
- **Render buffers early** (`render_buffers_alloc`): the five transform buffers are taken right after the BSP's chunks are known, before the models, the body and the optional steps; the end of the load grows them only when a model part is bigger than the biggest chunk. The body's reserve counts what the buffers still need (`render_buffer_missing`: 0 while big enough, the full new size when they must grow). Serial: `Render buffers: refused right after the BSP (...)` when the early try fails (retried at the end).
- **RAM LADDER L2 on a30** (`RAM_L2_MAPS`, `model_row`): at Balanced, campaign, not cutscenes and never the ONI DATABASE, the enemies' characters (Elite, Grunt, Jackal, Hunter, Flood, Sentinel, Engineer) load their models.pak (Performance) blob; latched per load, cleared in unload_models. Allies, the Chief and Cortana keep OBJECT DETAIL. Serial: `RAM LADDER L2: <bsp> enemies load their base tier (OBJECT DETAIL Balanced)`. b30 outside waits for its numbers.
- FIREFIGHT / OUTPOST open `anims_ff.pak` first (the whole AI graphs; the campaign's anims.pak is trimmed by `convert_anims.py actor_keep`), else anims.pak.
- Review fixes (Opus, 2026-10-27): the L2 latch cleared on unload and never in the viewer or cutscenes; strictly ascending name offsets; the full grow size in the body reserve.
- Boot rows: `TAGNAMES`, `Player body: RAM ...`, the LOADRAM rows and `HEAP after load` on a30_a / a30_b and b30 outside at Balanced, against b6.

## 2026-10-27 No gun cards in the campaign; sphere map cap in gameplay (her decisions; code only, nothing booted)

- **No gun cards** (`level.c campaign_gun_model`, `load_cards`): in the campaign (gameplay and baked cutscenes) a weapon or grenade model (an armed actor's `held_card`, weapons.bin `model_tag`, a grenade's equipment `model`) gets no impostor atlas, so held, carried, dropped and placed guns draw their real mesh (`draw_weapon_mesh`, the low geometry past `WEAPON_MESH_NEAR` 14 wu; placements through draw_models) as OpenCE draws the weapon object (`units/units.c:7675`, `objects/objects.c:4126`). This undoes the 2026-10-21 Dreamcast departure (cards for every weapon but the Chief's). OUTPOST / FIREFIGHT unchanged. A held or dropped gun's mesh stops at `FF_HELD_MESH_REACH` 60 wu in the campaign too (the rocket launcher has no low geometry: its 1518 triangle mesh at any range otherwise); the guns' textures preload with the level (`preload_model_textures` no longer skips held-only guns), and a gun's degraded card request is logged once. Cost to measure on a boot: VERBOSE triangles with 10 armed actors on a30 / d40 against b6, and the card VRAM (`Object card` rows / VERBOSE TEX) no longer used by weapon atlases. Enemy ship cards unchanged (her decision pending).
- **Sphere map cap** (`level.c env_caps_apply`, called by `video_apply_options` and each `load_assets`): in gameplay WALL + GLASS SHINE REAL MAP draws as TINTED CHROME (matcap, no sphere) and real glass as glass chrome; VEHICLE REFLECTIONS REAL NEAR / ALL as CHROME, YOURS: the Balanced preset's most, no real sphere map on walls, glass or vehicles; gameplay includes FIREFIGHT / OUTPOST (her words: gameplay). Baked cutscenes (cinema_mode at the load) and the ONI DATABASE keep the setting; in-level scripted cinematics use the gameplay values (their textures load with the level). The Chief's armour / visor and the enemies' sheen are not capped. Dreamcast departure (VRAM and fill): OpenCE draws every senv / vehicle reflection the shader names.

## 2026-10-27 Sniper HUD pictures dropped (her decision; code only, nothing booted)

- `level.c hud_keep_mark` skips `sniper_scope_crosshairs2`, `sniper_scope_crosshairs_sm` and `ui\hud\bitmaps\sniper\caption`: 125,440 B of HUD VRAM on a30, a50, b40, c40, d20. The zoomed bars and the TARGET labels are drawn without them (`hud_game.c sniper_bars_draw`, `sniper_caption_draw`; docs/archive/feature/HUD.md "Sniper scope bars and TARGET labels without bitmaps", OpenCE `interface/hud_weapon.c crosshairs_draw` :960-1322). The `_sm` set is split screen only (wphi use 2) and was uploaded for nothing. `hud_reticles_scope` (2x / 10x and the circle) stays. Cost: about 50 flat quads a zoomed frame on the translucent HUD list.

## 2026-10-27 a30 crashed lifepod at Balanced; DEBUG tab (her decisions; code only, nothing booted)

- `level.c model_t.low_pinned`: on a30 at OBJECT DETAIL Balanced, `scenery\vehicles\lifepod_crashed\lifepod_crashed` draws its far mesh at every distance in gameplay (near hand cut 3974 triangles, far 527: 3447 fewer while it is in view at the start of play); cutscenes keep the tier. Latched per load.
- DEBUG tab (dev images only): docs/CONTROLS.md "Debug (dev images only)". DISABLE VEHICLE CARDS / DISABLE ALL CARDS are the measuring switches for the card VRAM (178-357 KB of ship cards a map); UPFAILS logs every upload and load failure with its reason. Note: an editor per-placement LOD (placement_lod_mode HIGH) on the a30 lifepod placement runs after the pin and undoes it (by design: the editor wins).

## 2026-10-28 Campaign guns on their lowest geometry (her b7 boot: the x10 hangar marines held the 970 polygon rifle; code only, nothing booted)

- Since NO GUN CARDS a gun drew its near mesh inside `WEAPON_MESH_NEAR` 14 wu. Now in the campaign, gameplay and baked cutscenes, a third person gun (held, dropped, placed, thrown grenade) is its lowest geometry at every distance: `draw_weapon_mesh` (held / dropped / thrown) and draw_models (a placed or cutscene weapon placement, `campaign_gun_model`) -- rifle 36 triangles, pistol 40, plasma pistol 48, plasma rifle 52, needler 54, shotgun 64, sniper 182, frag 54, plasma grenade 42; the rocket launcher and the sword have no low geometry and keep their only mesh. The first person weapon, the ONI DATABASE and OUTPOST / FIREFIGHT are unchanged. Not tied to the DEBUG card rows.
- The map editor wins: a held gun carries its carrier's per-placement LOD (`held_card_t.lod` from `placement_lod`: the campaign spawn flags of an actor, the cutscene weapon object's OP_LOD); HIGH draws the near mesh, LOW / AUTO the low one. A placed gun goes through `placement_lod_mode` after the default, so the editor's HIGH on it brings the near mesh back (unless the object share of the list is spent). No new field: the editor's existing 'lod' key (absent = Auto = this default).


## 2026-10-28: independent cutscene detail and 90% Balanced/Fidelity reach

- QUALITY draw distance: 30 / 90 / 90 / 90%. CUTSCENE DETAIL: Medium / Medium / High / Super high. Balanced keeps its Medium far-mesh/card policy, but gameplay character geometry uses Low; first-person hands keep OBJECT DETAIL.
- OpenCE re-trace via OPENCE_SOURCE: `render/render_objects.c:456-467` `object_get_level_of_detail_pixels` supplies projected size (movie stars use REAL_MAX); `render_object_list` calls `models/models.c` `render_model` at render_objects.c:644. `render_model:1046-1050` walks `detail_cutoff_pixels` to pick geometry. OpenCE has no independent quality setting: these caps are Dreamcast adaptations for SH4 vertex cost and 16 MB RAM.
- Smallest residency adaptation: baked cutscenes open the selected character-tier pak on their own load; in-level cinematics retain the gameplay pak. Chief/Cortana/Johnson tiers switch live. Cutscene rain/glow and the Low shadow fallback use CUTSCENE DETAIL. Gameplay visual rules stay on OBJECT DETAIL.
- Save storage: byte 323 bits 5-7, value + 1; existing low debug bits preserved. Old preset matching recognizes previous draw distances throughout migration; custom settings inherit their object detail and retain draw distance.
- Boot result: pending user boot of the numbered image. No emulator launched by agent.

- Build prerequisite found during the clean rebuild: `import_3d.fit_uv` rejected the b30 holo display's legitimate exported -32768/32767 endpoint. It now validates the rounded signed-int16 values, matching `export_3d.py` and `level.c` UV decoding; no mesh or UV edits. Host NumPy performs offline quantization; SH4ZAM has no applicable Python signed-storage validation API. Endpoint and oversized-span regression tests pass (34 import tests).

## Campaign FOV (2026-10-28)

OpenCE trace (OPENCE_SOURCE): `camera/first_person_camera.c:first_person_camera_update` reads `game/player_control.c:player_control_get_field_of_view` (70-degree fallback, unit camera lens); `items/weapons.c:weapon_get_field_of_view` divides that base by zoom magnification. `camera/director.c:director_choose_camera` selects camera procedures separately; scripted lens remains on the existing `cutscene_focal` path (`render/render_cameras.c:render_camera_get_adjusted_field_of_view_tangent`, 0.85 tangent adjustment). SH4ZAM `shz_trig.h:shz_sincosf` supplies projection trig; no new handwritten trig.

Dreamcast adaptation: campaign-only 40..90-degree horizontal base lens slider, one degree per step. Narrowing reduces visible scene work on this CPU-bound port; no measured speedup claimed. Performance / Balanced 60 degrees (user rounded the requested 59.5 up); Fidelity / Xtreme retain 70. Player zoom uses the chosen base; seated chase view uses it too. Cinematic/scripted lens, baked first-person cutscenes, gallery and firefight stay unchanged. Death camera retains OpenCE's ease but targets the selected gameplay lens (70 outside campaign). Optional HALOCFG byte 324 stores degrees, older preset saves inherit their preset lens, custom saves retain 70.

Slider repeat uses elapsed milliseconds: immediate single step, 400 ms initial delay, 140 ms repeat; AGE no longer accelerates to five-value jumps. Existing shared directional repeat already covers menu sliders, keyboard arrows and controller directions. Boot pending user; no image built or emulator started.

Viewer hold fix: `level.c:level_gallery` now repeats LEFT / RIGHT whenever the tuning panel has focus (previously only when KEY LIGHT was grabbed), at the same 400 / 140 ms timing. Picker navigation still repeats UP / DOWN only.

UI source: `interface/ui_widget.c:widget_instance_process_one_event_recursive` converts a held D-pad event back to a press after `DPAD_EVENT_REPEAT_MILLISECONDS` (250 ms). Dreamcast menus use their existing elapsed-time 400 ms initial delay / 140 ms cadence; the custom viewer now shares that cadence. This custom panel has no OpenCE equivalent; no gameplay input rate changes.

Additional camera trace: `camera/following_camera.c:following_camera_update` fixes the vehicle command lens at 70 degrees; `camera/dead_camera.c:dead_camera_new` sets the death lens to 70 and `dead_camera_update` emits it. Campaign slider replaces those base lenses as part of the same visible-scene budget adaptation; camera trajectories are unchanged.

Validation: changed `level`, `menu`, `menu_draw`, `settings` objects compile with the Dreamcast KOS/SH4 toolchain. Windows host test helpers disable error dialogs and send CRT assertions to stderr; tests run serially. The starting user edits are preserved in the task backup under `build/`.

Host result: 140 checks run serially, 138 pass. Two failures also reproduced against the starting snapshots: `test_gallery.WiringTests.test_cortana_glow_in_the_game` (expects three preset notes containing the old glow sentence; starting notes have two), and `test_gallery.WiringTests.test_gameplay_paths_unchanged_when_off` (starting `draw_models` already contains gallery text). Campaign preset, slider timing/bounds, save migration/round-trip, menu rendering/layout and import checks pass. No numbered image built; hardware/emulator boot pending user.

## a30 UPFAIL flood, Warthog silent (bug report b8, 2026-10-28, lane 2; not booted)

- Cause (source reading, not measured): the effect, lens flare and gun bitmaps upload lazily after the load and got only FIT_SLACK (192 KB); our enemy-ship far cards (load_cards) took the pool first, then the XFAR cross-quads found no VRAM. b7..b8 changed no VRAM policy (the UPFAILS row made it visible); a30 was already at `free 0`, UPFAIL 11 (boot note above).
- Change (`level.c lazy_reserve_decide`): the load keeps the bytes of the map's not yet resident `effects\` and `weapons\` bitmaps free (min 192 KB, max 448 KB); the XFAR cross-quads (`xfar_load_cross_quads`, now BEFORE `load_cards`, keep only XFAR_VRAM_RESERVE: they must load) and the ship / object cards (`load_cards`) require it on top of their reserves, `fit_room(lazy_reserve)` shrinks the world by existing mip levels only for the rest. Serial rows `VRAM LEDGER:` (reserve, free before cards, end of load) show who filled the pool. Dreamcast VRAM adaptation, OpenCE draws every effect it names; no gameplay change; cutscenes unchanged.
- A1: the campaign loaded `vehsound_load` after ambient, weapons, responses and footsteps; a30 area block 1.8 MB filled the AICA budget first (same cause and cure as FIREFIGHT 9c FFVSND). Maps with gameplay vehicles now load the vehicle loops first (`CAMPAIGN vehicle sound first` row). Basis: OpenCE objects.c attachments_new (the lsnd attachment is a looping sound of the object). Risk: a30 gun / footstep blocks lose AICA room instead; read the `SFX block ... NOT loaded` rows on the next boot.
- Boot checks: a30 UPFAILS 0-2 and the VRAM LEDGER rows; shoot down a Banshee; assault rifle fp textured; tree cross-quads present; Warthog engine audible.
- Open: Outpost a30 Contract 3 animation failure not traced here (Outpost loads no XFAR cross-quads; the cause may be RAM, not VRAM).

## 2026-10-28 a10 lifepod bay (tester b8 report, P1): lifepod interior left out beyond 5 wu (code only, nothing booted)

- **Report.** a10 lifepod tunnel areas 20 fps (49 ms): Model draw 28.7 ms (58 %), World 9, Detail 5.3; MODSPLIT op 19.9 ms for 10892 vertices (1.8 us each); PARTS vertex loop 18.2 ms, triangle loop 11.6 ms; 3 actors, about 8k triangles.
- **Census (assets_build/a10/models.json, placements.json).** One `vehicles\lifepod\lifepod` is 4615 triangles / 6828 vertices (4 placed); 3080 triangles / 5123 vertices of it are the sealed cut's interior_vinyl, interior_metal, interior_seats, which also carry object detail layers (a second transform of the same vertices near the pod). Hull + glass are 1535 triangles / 1705 vertices. Next biggest placed models: door blast 1008 (73 placed), marine 2444 (72), crewman 2982 (25), cryotube 2031 (11).
- **Change (src/level.c).** `model_t.interior_mask` (the lifepod's `interior_*` shaders, from the tag names at load), `interior_hide_mask`: in gameplay, more than `LIFEPOD_INTERIOR_WU` 5 wu (15 m) from the pod, `draw_regions` skips those shaders (`draw_hide_mask`) in the opaque/translucent pass, the object-detail walk and the planar-fog walk. Cutscenes (cinema_mode, cinematic_on) and the ONI DATABASE viewer draw everything. Expected: a pod beyond 5 wu costs about 1.7k vertices instead of 6.8k, roughly 7-9 ms per pod in view at 1.8 us a vertex (estimate, not measured).
- **OpenCE.** Not in OpenCE: it draws every part (one geometry in the lifepod's slots, models.c:1059-1064 picks nothing cheaper). Dreamcast departure, platform reason: measured SH4 model cost. Remaining difference: from further than 5 wu the seats and walls behind the pod's glass are missing.
- **Not done / next if the bay is still slow.** Door blast (1008 triangles, 73 placed) is the next model cost; the model path itself (1.8 us a vertex against 1.0 for the BSP) is PERF_PLAN phase 10 (strips) territory, gated.
- **Boot.** a10 lifepod bay and tunnel, Frame tab Model draw and MODSPLIT op verts before/after; walk up to a pod: the interior must appear by 5 wu without a visible pop through the glass; x10 launch and cutscenes unchanged.

- a30 ambience is the first to go (2026-10-28, lead ruling): with the vehicle loops loaded first the a30 sound budget (1728 KB) has no room left for the ambient loops; gunfire, footsteps and vehicle sound never give way. Proof on the next boot: `CAMPAIGN vehicle sound first` row, then `SFX block ... NOT loaded` rows for the ambient blocks (ambl*) and none for weapons / footsteps.
- OUTPOST contracts on a10 / a30 / a50 / b40 / c10 / c20 / d20 now bake anims_ff.pak and ffbody.bin like the hosts (build_map.py ANIMS_FF_MAPS, convert_anims.py FIREFIGHT_BODY_MAPS), about +0.6 MB a map on disc (disc fit is the deferred item); needs the all-maps rebake. Voices, roster and discography stay host-only.

### 2026-10-28 (later) a10c hall: what the slow frame really is, and the blast door swap (code only, nothing booted)

- **Correction to the entry above.** `vehicles\lifepod\lifepod` is `in_campaign False` in the a10 placements (cutscene-only, plus the a10g launch pod): the pods in a10e/a10g gameplay are `lifepod device` (1679 triangles, 3 in a10e at y 39.4, 36+ wu from the tester's position). The interior cut is kept (her call) but cannot touch the tester's hall.
- **The hall (tester POS -27.7 36.9 0.6, BSP a10c; placements.json + models.json, `python` census within 13 wu).** 8 x `door blast` (1008 triangles / 1714 vertices / 7 parts each = 8064 triangles), the crewman 2982 / 2364 / 22 parts at 1.5 wu, 2 x door airlock 478, barricade 372, gun rack 198, oxy tanks 335, ammo pickups: about 12.57k triangles and 92 parts, the report's 12565 / 92. Blast doors are 64 % of the triangles, about 3 ms each at 1.8 us a vertex. They are never portal-gated (a gating door must be all opaque; `door blast` has a glass pane and a reflection, tests/test_portal_door.py), so every one in the line of sight draws.
- **Change (src/level.c `door_far_model`, `door_far_attach`, KEPT_DOOR).** In the campaign a blast door that is shut, still and powered (`!device_posed`) and more than `DOOR_FAR_IN_WU` 8 wu from the camera is drawn from Halo's own `door blast closed` (424 triangles / 678 vertices, same 2.66 x 1.3 wu box: bbox compared in the pak) until the camera is inside `DOOR_FAR_OUT_WU` 6.5 wu (1.5 wu hysteresis). The placement, its device, collision boxes and portal gate are untouched; a door that starts to open is posed and draws whole in that frame; cutscenes and the viewer are exempt; `door blast closed` is loaded next to the full door in campaign gameplay (about 30 KB, same shaders).
- **OpenCE.** render/render_objects.c:473 `render_object_list` draws each visible object from its definition at the LOD slot `object_get_level_of_detail_pixels` picks; the door tag stores one geometry. Dreamcast departure (SH4 vertex cost, measured). Remaining difference: beyond 8 wu a shut door has no window pane and a plainer face (shaders steel / tech rack plate instead of panel generic / detail strips / cryo glass).
- **Estimate for the hall (not measured).** Doors beyond 8 wu in the line: 9.0, 10.4, 12.2, 12.6, 13.2 wu = 5 doors, 2920 triangles / 5180 vertices fewer, about 9 ms of vertex work plus about 2.7 ms of triangle loop plus their glass and reflection passes: Model draw 28.7 -> about 16 ms, frame 49 -> about 35 ms (the 20 fps -> 28 fps range). Still above 30 fps: next are the crewman (2982 triangles at 1.5 wu) and the 4 doors inside 8 wu.
- **Boot check.** The a10c hall at that position: Frame tab Model draw, MODSPLIT op verts (10892 before), parts (92). Walk toward the far doors: the full door returns at 6.5 wu without a visible flip; open a door from 5 wu; look for the missing window pane at 8-12 wu and say if it is noticeable.

### 2026-10-28 (last) a10c hall, step to 30 fps: door band 6.5 / 5.0 wu, crewman traced, rumble fd

- **Door band** `DOOR_FAR_IN_WU` 8 -> 6.5, `DOOR_FAR_OUT_WU` 6.5 -> 5.0 (1.5 wu hysteresis kept): the door 6.8 wu down the hall now swaps too, 6 of the 8 hall doors (6.8, 9.0, 10.4, 12.2, 12.6, 13.2 wu): -3504 triangles / -6216 vertices, about -11 ms vertex work, -3.2 ms triangle loop and the glass/reflection passes: Model draw 28.7 -> about 14 ms, frame about 49 -> about 33 ms (estimate). At 6.5 wu a door spans about 22 degrees (about 150 px); whether the missing window pane shows there is the boot question.
- **Crewman (2982 triangles, 22 parts, 1.5 wu).** OpenCE: models.c:1059-1063 render_model walks the slots by projected pixels, but the crewman tag has `detail_cutoff_pixels` 0 in every slot (one geometry; PERF_NOTES "character LOD" entry above), so OpenCE draws all 2982 at every distance. There is no Halo tier to select; the per-OBJECT DETAIL pak holds the same blob. Cutting it needs a hand cut (never machine decimation; her rule), so it is not done; it costs about 5.4 ms at 1.8 us a vertex (2364 vertices). A card past a distance (the Performance rule) is the only non-asset lever and it does not apply at 1.5 wu.
- **Left in the hall after the swap** (est.): crewman 2364 vertices, 2 doors inside 5 wu (3.1 ms each), airlock doors 2 x 892 vertices, oxy tanks 4 x 482, barricade 668, ammo pickups (6 parts each). No Halo-own cheaper variant exists for these.
- **Rumble fd.** `rumble_init` now closes an open tags.pak first (`resident_fallback -> full_start` calls it twice without `rumble_shutdown`): one FILE and its entry table per fallback. tests/test_rumble_init_reopen.py.

- OUTPOST / FIREFIGHT trees and rocks are XFAR-only from the first metre (FF_XFAR_MESH_WU 0, user ruling 2026-10-28, 60 fps; replaces the 2026-10-26 whole-mesh-to-200-wu rule): the mesh fades into the cross-quad (trees) or her hand-cut rock (models_x.pak) which reaches XFAR_WU 50; the OBJECT DISTANCE slider is not read there. Cause found by census: a30 pines have no lower tier (tree_pine_tall near 541 = far 541 tris, tree_pine 522 = 522; 315 tree placements, 308 rock placements), so ff_lowest_tier drew them whole. Boot proof: `XFAR (OUTPOST / FIREFIGHT): N cross-quads` row, the VERBOSE PROPS row (XFAR cross-quads drawn/loaded) and `VRAM LEDGER` rows.
- Follow-up (not done): a hand-cut lower tree mesh (Blender, never machine decimation) would let the 12 wu mesh reach shrink further and cut the vertex bill; tree_pine_tall 2164 triangles whole.

### 2026-10-28 (boot) a10c hall measured, open doors culled (her ruling)

- **Boot (user-approved throwaway images, Flycast, her walk to the tester's spot, Frame tab).** Door swap off: Model draw 29.34 ms, Tris 8292, 49.6 ms; swap on: 27.05 ms, Tris 8024, 49.6 ms (frame quantized at 3 vblanks). ASSETS there: blast door 3x 6792 v / 4000 t (glass and reflection passes add about 550 v a door), first person rifle + arms 2496 v / 2600 t, marines 3x Halo low (558 t each), airlock door 2x 1784 v / 956 t, oxy tank, barricade. The blast door, airlock door, small door and oxy tank have one Halo geometry (models.json prop_lod near = far). The reflection passes stay (her ruling: the REFLECTIONS settings decide).
- **Open doors (`door_open_hidden`).** A door (device type 0) fully open (position 1) and not closing is not drawn, every map, until it starts to close. Departure (SH4 vertex cost); the device, collision and portal gate are untouched; an open door's frame edge in the doorway is gone while it stays open. tests/test_door_open_hidden.py.
- **Hand cuts in progress (Blender, her picks):** blast door (full replacement, keypad parts whole, about 531 t), airlock door (E, about 290 t), small door (her flat plane with the door baked onto it, 4 t, a new 512x512 texture in place of the door's own), oxy tank (primitive mock, 166 t). Not exported yet.
- **Open doors, narrowed (lead review).** OpenCE: render/render_objects.c:473 `render_object_list` draws every visible object, an open door too; this is a departure for the SH4 vertex cost, her ruling 2026-10-28. Device type 0 is Halo's default machine type (cryotubes, lifepod devices, holo controls, alert lights are type 0 too), so only machines whose tag name contains "door" are hidden (`model_t.door_named`). Per map, the models it can hide (census of placements.json, open pose NOT verified against the doorway; check at boot that none still shows in its doorway when open): a10 door airlock, door blast (+ closed, half), door cryo chamber, door jeff tube (+ burnt), door small (+ burnt, no glass), d40_door_small_noglass_bashed; a50 / d20 mustering_door, prison door, shuttle bay doors, small door; b30 door small; b40 / c40 b40_garagedoor, b40_giantdoor, b40_outerdoor, door small, c40_brokendoor; c10 door small, door_small_bashed; c20 door_large, door_mainshaft; d40 the a10 set + door airlock burnt, d40_door_small_bashed. Kept (not named door): cryotube, lifepod device, holo *, alert_light, lifts, platforms, elevator, bridge, teleport device and the rest.
- **Shut blast doors gate (her ruling 2026-10-28).** The scripted Covenant chasing crew behind shut blast doors were drawn. A `door blast` (model_t.blast_gate) now gates its portal like the opaque doors although its window is translucent (portal_door_cand_t.glass_ok: its glass triangles cover like the rest); the other run-time conditions are unchanged (shut, still, drawn whole last frame, in reach). Departure: OpenCE floods every portal; the room behind is not seen through the pane while the door is shut. The actors behind it stay (the script may still count or command them); they are only not drawn.
- **FRAME FAR (her ruling 2026-10-28).** While frames run past two vblanks (`FRAME_FAR_SLOW_US` 34 ms), non-hero characters, enemies and allies, take their far geometry, the furthest first: 2 more a slow frame, 1 back after `FRAME_FAR_CALM` 15 fast frames (< 30 ms) in a row. Never the Chief, Cortana, HERO_MODELS, riders, bots, the player's body, cutscenes or the viewer. OpenCE picks by screen size (models.c:1059-1064); departure for the SH4 vertex cost. Cost: one timer read a frame, a sort of at most 64 distances. tests/test_frame_far.py. Superseded 2026-10-29 (perf-T, not booted): `src/framefar.h`, the frame's work (not wall time) over 31 ms for 0.25 s drops ONE character (furthest near first, 0.25 s dwell), a restore only with 30 ms - EMA > its vertex cost (1.75 us a vertex) + 1.5 ms for 4..16 s, a sticky far set by placement id (no re-rank, no clamp to the seen ones, prune after 5 s unseen); host test tests/framefar_test.c (replay: about 700 flips a minute for the old rule, 1..5 for the new one, on a modelled a50 crowd).
- **DYNAMIC DRAW DISTANCE (user 2026-10-28; Halo: DCE DEPARTURE).** OpenCE has no frame-time driven distance: `render_object_list` (render_objects.c) and the structure PVS / cluster frustum (structure_visibility.c) cull by visibility only. DRAW DISTANCE gains a value DYNAMIC (index 15, byte 101; the default and the Balanced preset only, user ruling 2026-10-28: Performance stays a fixed 30 %, Fidelity and Xtreme a fixed 90 %; OUTPOST / FIREFIGHT keep their fixed 30 %). OBJECT DETAIL DYNAMIC (menu value 0, the Balanced tier's models + FRAME FAR, and the first person arms as its last drop) is a separate setting: Balanced and Fidelity have it, Performance LOW, Xtreme SUPER HIGH. `src/dyndist.h` (host test tests/dyndist_test.c): starts 90 %, 5 % steps 30..100 %, EMA (0.35 s) of the frame's own work (`last_total` less FP_VBLANK idle and FP_OVERLAY), > 33 ms for 0.5 s: down; < 29 ms for 4 s: up (x2 wait after a down, max 16 s, reset after 30 s calm); a step lerps 0.75 s. `level.c dd_frame` re-derives `draw_scale`, `far_gameplay`, `model_far`, `card_far` and the scenery low line (`scenery_low_line`) each frame; the fog table is rebuilt for the moving clip (`atmofog_table_clipped`, it is solid from 90 % of the clip). Fade: nothing new is drawn for the edge: world, cards and far models end in that fog; props, doors, pickups and `.pl` Visible-up-to already ramp alpha over the last `REACH_FADE` of a reach capped by `far_gameplay`, so they follow the edge. Cannot fade cheaply: a hostile enemy's mesh to flat-card switch at `MODEL_FAR` (a card has no alpha). A map without fog shows the BSP cut at the clip as it did at a fixed percent. Not booted; thresholds are first guesses to tune on a Flycast / SH-4 boot. Cost: one float update a frame.
- **OBJECT DETAIL DYNAMIC gates FRAME FAR (user 2026-10-28; Halo: DCE DEPARTURE).** FRAME FAR (above) was always on; now it runs only with OBJECT DETAIL DYNAMIC, a new first menu value (HALOCFG v39 byte 305: 0 DYNAMIC, 1..4 LOW..SUPER HIGH, old N loads as N + 1, an exact old Balanced save loads as DYNAMIC). DYNAMIC = the Balanced tier (`menu.h video_object_tier`, BALANCED NEAR included) + FRAME FAR; the Balanced QUALITY preset uses it, Performance / Fidelity / Xtreme keep LOW / HIGH / SUPER HIGH without FRAME FAR. Its 34 ms / 30 ms / 15-frame rule is unchanged. `frame_far_on` (level.c video_apply_options) gates `frame_far_eligible` and clears `frame_far_frame`'s state when off. VERBOSE prints `FRAME FAR n of m characters far` once a second in gameplay (n far now, m eligible in view). Cost pips: DYNAMIC shown as MEDIUM. Not booted.

### 2026-10-28 (boot) a10 airlock doors drawn near only, G1 heap walk

- **Airlock doors (`door_airlock_hidden`, her ruling 2026-10-28; Halo: DCE DEPARTURE).** Her a10c boot: 15 fps, 17117 model vertices in view, of them 6 `door airlock` (892 v / 478 t each, 5352 v), 2 `lifepod device` (1960 v / 1679 t each, no Halo low), first person arms + rifle 3404 v, 3 blast doors (our cut, 2304 v). An airlock door is now drawn only while the camera is within `AIRLOCK_DRAW_WU` 4 wu of it, in campaign gameplay; cutscenes, the ONI DATABASE viewer and the gallery draw it as before. OpenCE draws every visible object (render_objects.c render_object_list). Constraint: SH4 vertex cost. Only the drawing goes: device, collision boxes and portal gate untouched. Remaining difference: an airlock door past 4 wu is not seen (her call: "you never see it anyway"). tests/test_door_airlock_hidden.py. Not booted.
- **G1 reproduced (her boot, throwaway image).** After the a10 tunnel the full reload to a10f failed: `HEAPFRAG menu buffers: free 11452 KB, largest 3576 KB, arena 11644 KB, ordblks 31`; a10f.dcb needs 3750 KB in one block. The largest hole is the freed a10e.dcb's size (3579 KB): a block allocated after a10e's BSP outlives `unload_assets`. `heap_walk_row` (level.c, before every BSP block and after a failed one) prints `HEAPWALK` rows: the four largest holes and the live chunk on each side (size, first 16 bytes) to name it. KOS malloc unchanged.
- **Resting lifepods as cards (`machine_card`, her ruling 2026-10-28; Halo: DCE DEPARTURE).** The tag `lifepod device` (a10e launch bays lifepod_1_1..3, a10g lifepod_x30; 1679 t / 1960 v, no Halo low) is drawn as its baked 512 impostor card (about 90 KB VRAM) while it rests, in campaign gameplay; every other machine stays a mesh. A launching pod is off its bind pose (`device_posed`), so draw_models locks it to the mesh and the launch animates as before; cutscenes keep the mesh. OpenCE draws every object as a mesh. Remaining difference: a resting pod is a flat picture, also up close. tests/test_machine_card.py. Not booted.

## 2026-10-29 XFAR vertex share and the a30 campaign row (level.c; compiled, not booted)

- Question (lead, user screenshot a30 Balanced DYNAMIC): do the far trees / rocks go through DYNAMIC DRAW DISTANCE? They read far_gameplay, but the window stays open: a30 map_far 160 wu; Balanced object reach 16 wu. At 90 % far_gameplay 144, xfar_reach 50; at the 30 % floor far_gameplay 48, xfar_reach 48 (card fade 40.8-48 wu, fog solid from about 43). xfar_near_reach (16) < xfar_reach holds at every percent; it closes only when OBJECT DISTANCE >= xfar_reach (55 wu at the floor, 36 / 55 wu on a 90 wu map).
- Assets checked in assets_build/a30: cross_quads.pak tags 69 + 80, models_x.pak rows 88 / 100 / 104, 315 tree and 308 rock placements, impostor cutoff0 0, no .pl cull. UPFAIL 0 = no card refused for VRAM.
- Open cause: nearest-first drawing lets near tree meshes (522-541 tris) spend OBJECT_VERTEX_BUDGET (12000 vertices) before XFAR, drawn last, is reached. Fix: XFAR_VERTEX_SHARE 1800 vertices per pass of its own (about 225 cards of 8 vertices); inside the object budget XFAR draws as before, past it the share, down to the list reserve. Worst case objects = 12000 + 1800 vertices (the world keeps the rest, as it did); about 1.5 ms at 30 fps is an estimate, not measured.
- Boot proof: campaign VERBOSE row `XFAR cross-quads drawn/loaded meshes drawn/loaded  budget skip N  reach: mesh 16 xfar 50 clip 144 wu  draw 90%`. Cards are flat crossed quads beyond about 16 wu (mesh fades 13.6-16 wu); budget skip should stay 0 or small.
- **Lifepod low tier: parked (her answer 2026-10-29: deferred; no hand cuts now).** Census of the built maps (models.pak geometries; the parts listed are permutation parts that all draw, not LODs, unless said): `levels\a10\devices\lifepod device` 1147 + 532 t (no Halo low; resting = card, see above; launching = this mesh); `vehicles\lifepod\lifepod` (a10, a30, b30) 4083 + 532 t = 4615 t, no Halo low; `scenery\vehicles\lifepod_atmosphere_entry` (a10 cutscene) geometries 1021 / 1508 t, lod refs (1, 0), which one the cutscene draws not checked; a30 `lifepod_crashed` hand cut near 3974 / far 527 t; a30 `vehicles\lifepod_entry` Halo LODs (near slot low, 1489 t).

## 2026-10-29 Dead enemies with no death animation fade out instead of vanishing (tester report; code only, nothing booted)

- OpenCE: no fade anywhere. A dead unit is `object_set_garbage` at death (units.c:2787), deleted at once by `object_delete` when garbage collection needs room and no player sees it (objects.c:4261-4400), or after 900 ticks at rest by `game_engine_update_purge` (game_engine.c:3771-3777). No dissolve field in the source read (grep "dissolv" finds nothing; the tag definitions were not checked). The corpse fade is the user's departure (rulings 2026-10-19 and 2026-10-27, `corpse_fade_alpha`: 1 s hold, 1 s fade).
- The pop: a model with no DCDA row has no corpse; it stays an actor placement, drawn rolled over for `GP_DEATH_DURATION_DEFAULT` (1 s), then `sync_actor_models` skips it. Now `placement_veil` fades that placement over the same second (the translucent list, the ENEMY HIDE path), so it leaves like a body does. Cost: one dying actor on the translucent list for a second, the same as a fading body; no new state.
- Still instant, not changed: a corpse evicted from a full pool (`corpse.c pick_actor_slot`, 15 actor slots; unseen bodies go first, "every body in sight" is a DC departure), the HERO_MODELS and the player body (never fade by ruling), and carrier / infection forms that burst (`destroyed_after_dying`, the burst replaces the body).

## 2026-10-29 Blood on body hits: spatter particles and splat decals (lane: level.c writer; code only, nothing booted)

- OpenCE: a round that hits a biped makes the struck material's response effect, default or potential (items/projectiles.c:1581-1616); the material is the shield's when the shield damage is more than the body damage (objects/damage.c:1868-1884). The port takes the shield-aware actor material from shield > 0 before the hit (a departure, see the list below). The effect hangs off the body, colour NULL = white (effects.c:1565), at the five markers incident / negative incident / gravity / normal / reflection (projectiles.c:333-340, :1751-1757). Its decal part casts a ray along the marker for |velocity| wu against STRUCTURE only, never objects (effects.c:1706-1735, decals.c:2305-2328); colour random in the deca tag's bounds, the tag's lifetime and decay (decals.c:2160-2183, 2349-2398).
- Port: weapons.bin v11 keeps per projectile x body column (13 columns: the materials gameplay.c can hit a body with) x (default, potential) a 12 B row (`wpn_spatter_row_t`: tint, burst / trail counts, decal marker, u8 sizes; `wpn_projectile_spatter` decodes it into `wpn_spatter_t`; export_weapons.py `spatter_record`, quantised before the dedupe). `gameplay.c emit_body_impact` sends `GP_EVENT_BODY_IMPACT` at the hitscan body hit (default effect, as the hitscan sound) and in `collide` for a unit (default or potential, the sound's 1/120 threshold), for every projectile, grenades too (projectiles.c:1751-1783 has no grenade exception); `level.c body_impact_fx` makes `fx_blood_spatter` and casts `coll_trace_vision` (the BSP's solid hull: no placed scenery, no doors) along the marker for `fx_blood_decal`. No new pool.
- Matches CE: which effect (material, shield override, default / potential), the species colour and sizes from the tags, the marker, a decal only on the structure within the part's reach.
- Ours (Dreamcast): particles are the smoke sprite tinted (no blood bitmaps: 128 x 128 per species is VRAM), in the PARTICLES ring (32/64/128/256; CE 1024), trails held to cap / 8 and to the row's cap of 12 (4/8/12/12 a hit at 32/64/128/256 particles; the first v11 layout allowed 20, so 4/8/16/20); at most 4 body hits a frame make effects and particles only within 25 wu (CE: local PVS only, effects.c:2297-2331); one splat per hit where a tag has two, no cone jitter, tint from the effect's particles (not the deca tag's colour bounds); splats share the scorch ring: count 24/64/128, life 8/22/45 s, fade 2/5/10 s, oldest recycled (CE 2048 decals, 160 KB LRU vertex cache with ~10 % locked, tag life 180 s, decay 20 s: decals.c:244-250, 2469-2524). Drawn alpha blended in a second pass after the scorches (`draw_decals` runs two passes): at most one header change a frame (scorch to blood).
- Cost: per hit at most 2 + 12 = 14 sprite slots (the row's burst and trail caps, ring, no allocation) and one BSP ray; per splat 4 vertices in `draw_decals` (the `verts_left` gate as for scorches). Needs the maps' weapons.bin rebuilt to v11; an older bin loads without spatter (no blood, as before).
- Undeclared departures (the port's own, not CE's; each is a difference from OpenCE's behaviour): (a) every event of an effect fires at once, where OpenCE (effects.c) plays the events in sequence with a delay and a skip fraction. Why (Dreamcast): one record per material keeps the table small (RAM: 128 rows at most, 1.5 KB), and an effect's events are not timed per hit (no per-event timers on the SH-4); the particle cap bounds the cost; (b) particle counts are the tag's maximum, with no effect_scale and no material_effect_scale (projectiles.c:1579-1604, :1736-1744, :1763-1768). Why (Dreamcast): the same one-record-per-material reason (the row keeps one count, the max: no per-event scaling on the SH-4), and the particle cap bounds the cost; (c) the decal ray is the part's velocity upper bound, with no random velocity, no cone, no front-facing test and no media test (decals.c:2296-2300); (d) the splats are alpha blended, not the deca tag's multiply for Elites and Jackals (a multiply over the smoke sprite would show its square); (e) the shield rule: the port uses the shield material when shield > 0 before the hit, OpenCE when shield damage > body damage (damage.c:1868-1884; a shot that drains a shield and goes on into the body keeps the shield material here). Why (Dreamcast): the port picks the hit material in find_hit (gameplay.c, before the damage is worked out) while CE splits the damage first (damage.c:1868-1884); matching CE needs that split before the impact effect, a second pass over each hit, and the smallest change keeps one pass; (f) RAM (2026-10-29 cut): the static spatter tables are 2368 B in weapon.c: 128 rows x 12 B = 1536 B, and the link 832 B (32 projectiles x 13 body columns x default / potential x 1 B), plus a 32 B decode record (was 12,416 B: 256 rows x 32 B and a 33-material link of u16). Per map, the distinct rows after the quantise and dedupe (13 body columns): a10 53, a30 64, a50 62, b30 68, b40 73, c10 72, c20 72, c40 84 (the largest), d20 76, d40 80; so a 64-row table does not fit: 7 maps exceed 64 (b30, b40, c10, c20, c40, d20, d40) and the cap is 128 (`MAX_SPATTER`, pinned by tests/test_weapons.py FreshSpatterEveryMapTests). A merge by nearest tint would reach 64 (768 B) at a colour cost; not taken; (g) a Hunter's blood uses its armour material (MAT_HUNTER_ARMOR, pale sparks, no splat), not the orange skin of the tags. (h) the Chief's armour (MAT_CYBORG_ARMOR 21) bleeds the human red default, not the pale peach of its tag: Halo: DCE DEPARTURE, her ruling 2026-10-29, `level.c body_impact_fx` overrides the tint by material (the row keeps the tag's tint; the shields and the Hunter's armour keep theirs). Not a platform limit: no Dreamcast constraint forces it; it is a departure by her ruling, recorded as hers. (i) The splat and the particles take one colour: the tint of the largest non-white particle entry (export_weapons.py spatter_tint565), not each entry's own colour and not the tags' coloured bitmaps, since the smoke sprite is one tint (a white trail under a purple mist is purple). An effect whose entries are all white is white (0xFFFF: OpenCE's colour NULL, effects.c:1565); before this rule such a row fell back to the engine's red default.
- Quality the RAM cut (2026-10-29, the v11 layout) took, per hit: bursts 4 -> 2 (the sum of the bursts' max counts, capped); trails 20 -> 12 (fewer drops: at 128 particles 16 -> 12, at 256 20 -> 12); the sizes are u8 steps: burst / trail / decal radius 1/100 wu (was exact floats; 0.01 wu, a non-zero size at least 0.01), trail speed 1/20 wu/s (0.05), trail life 1/50 s (0.02), decal reach 1/50 wu (0.02); nothing clamps on the shipped maps (the largest radius 2.19 wu, speed 10.25 wu/s). One splat per hit, the row keeps the first decal part's marker and sizes, no count (a second decal was already one splat). The decal blend and the sound flag are not kept (the engine never read them: the splat is always alpha blended, the sound plays from the GP_EVENT_SOUND). Both default and potential effects keep their links; a material with no body column has no blood (no body hit gives one, gameplay.c actor_material and the player's rule). The Chief's blood is red by the override above, the tag's tint is still in the row.

## 2026-10-29 Eviction fade: a full corpse pool fades its oldest bodies before a kill needs a slot (her ruling; code only, nothing booted)

- OpenCE collects garbage by deleting it (objects.c:4261-4400, `object_delete_immediately`), so a fade is a departure, like the 1 s hold + 1 s fade of `corpse_fade_alpha`. The pool has 15 actor slots (`CORPSE_MAX` 16, one reserved for the player) and a kill needs a slot in the same tick, so there is nowhere to keep an evicted body while it fades without a new pool.
- So the fade starts before the pool is full: `corpse_tick` calls `corpse_pressure` (corpse.c). When fewer than `CORPSE_PRESSURE_FREE` (3) actor slots are free, the oldest bodies whose death clip has ended, that are not placed, not the player's and not a hero model, are marked `evicting` (their `evict_tick` is the start of a `CORPSE_EVICT_FADE_TICKS` (20 tick, 2/3 s) fade) until `CORPSE_PRESSURE_FADING` (4) bodies are fading, counting bodies already inside their normal fade window. `corpse_fade_alpha` takes the lower of the normal and the early fade; the placement loop removes a body at alpha 0, which frees its slot.
- `corpse_add` (pick_actor_slot) takes a free slot, then the oldest fading body, then the old rule (oldest unseen, else oldest, placed last). A kill therefore recycles a body that is already nearly gone. It still pops an opaque body only if kills arrive faster than 4 bodies per 2/3 s drain (about 6 a second) with every fading body already taken.
- Cost: at most 4 extra whole skinned bodies on the translucent list (the PVR transparent list, per-polygon sorted; the same path as a normal fade), on top of the normal fades that already exist; the pool is not larger, `CORPSE_MAX` is unchanged, `corpse_t` grew 48 to 56 bytes (900 bytes for the pool). Under pressure a body leaves up to about 1.5 s earlier than its 2 s hold + fade, only when 13+ bodies are resident.

## 2026-10-29 Cull leaks F1-F3 and the C1 probe (level.c; host tests and SH-4 compile, nothing booted)

- F1: a portal walk overrun no longer turns rectangles off for the frame; finished walks keep their rectangles, unfinished PVS clusters take the full screen. OpenCE has no depth or visit cap; its only cluster limit is MAXIMUM_RENDERED_CLUSTERS = 128 (render/render.h:25). The port's PORTAL_DEPTH 16 and PORTAL_WALK_MAX 4096 are departures (docs/archive/graphics/CULLING.md "Cull leaks").
- A1 (review fix): a cluster whose wider route was refused after the overrun is taken whole (`walk_skipped[]`). Before it stayed narrow and hid what OpenCE draws. Runtime test: `tests/test_visibility.py` `CullWalkRuntime`.
- A3 (review fix): a portal with fewer than three corners is walked with the whole screen, not skipped (OpenCE's edge-on portals pass the parent region unclipped, structure_visibility.c:1784).
- F2 reverted (A4): a leaked object skips the cluster test and the rectangle test again (the pre-F2 rule). The F2 narrowing popped a leaked prop whose reach missed the gated portal's clusters when the door flipped.
- F3 narrowed (A5): only the normal gameplay camera (walk mode, not a cutscene, not the scripted camera) reuses its last valid home cluster when in no leaf. Fly and cutscene cameras keep every cluster.
- F4 (placements in no cluster): not changed; 264 of about 11.3k placement/BSP pairs, host count, see docs/archive/graphics/CULLING.md.
- C1: now compiled only with `-DHALO_CULL_PROBE` (and VERBOSE, show_stats == 2); the slot table is 256 entries (the old 8-slot key printed every call on a clash).
- Read on boot: CULL ovf, VIS pvs vs clu, portal_door_skips, C1 lines (only with the probe build). Patches in the scratch folder for the lead to apply; nothing committed.

## 2026-10-29 Hunter fuel rod: the charge cycle (ai_fire.h ai_fire_step, gameplay.c in.charge_ticks; host tests, nothing booted)

- OpenCE (items/weapons.c, `<OpenCE checkout>/source`): weapon_update 3425-3446 ramps the rate of fire by rof_accel / rof_decel per tick; `_trigger_idle` 3283 (idle, no shot); `weapon_trigger_begin_firing` 2863-2935, including the fired-before-charging branch 2918-2921 (a trigger that has not charged yet does not fire on the press); charging 3324-3350; charged 3352-3378; `weapon_trigger_overcharged` 2993-3010; `weapon_trigger_release_charge` 2963-2988, which fires nothing for a one trigger weapon and returns the trigger to idle (rate 0, idle_ticks 0); `weapon_trigger_can_fire_again` 1935-1981.
- Data (assets_build weapons.bin, the Hunter's fuel rod trigger, export_weapons.py `charging time` x 30 ticks): charging 37 ticks, rate 10, rof accel 1.0 and decel 1.0 per tick, charged 0 (no overcharge).
- Cadence we implement: the first press shoots nothing; the trigger's charge plus one tick plus the AI minimum interval (37 + 1 + 3) gives the period of 41 ticks (1.37 s). A shot comes at the 41st tick the trigger stays down, then every 41 ticks while it stays down. A burst shorter than 41 ticks shoots nothing. A 2 s burst (60 ticks) fires once; a 100 tick burst fires twice, 41 ticks apart; with 2 s bursts and 2 s pauses the shots come 60 + 60 ticks apart (4 to 6 shots in 20 s).
- Lost decision or blocked line: the trigger lets go (actors.c:2149), `held` resets to 0, and the cycle starts over; nothing is shot for the released charge (weapon_trigger_release_charge fires nothing).
- Dreamcast simplifications: actors turn instantly (no turn gate before the trigger), no overcharge and no charged_time (the export has charged 0), and the AI fire model keeps one `held` counter per burst instead of OpenCE's per-trigger state. HYPOTHESIS: the runtime acceleration is the exported rof_accel (1.0 per tick), taken from weapons.bin and not verified against a live OpenCE run.
- Tests: tests/gameplay_test.c (the charge cycle block, the 40 tick short burst, the 41 tick burst, the 100 tick burst, the lost decision at tick 60 and the blocked line at ticks 50-59); tests/test_weapons.py test_actor_charge_is_fed_to_the_fire_model. Both pass on the host.

## 2026-10-29 Scorches only on structure: none on door panels, machines or scenery (lead-approved fidelity fix; code only, nothing booted)

- OpenCE: an effect's decal part (effects/effects.c:1706-1735) calls `decal_new` (effects/decals.c:2273); it runs ONE `collision_test_vector` (:2305-2313) with the flags front facing surfaces, structure, media and try-to-keep-location-valid: no object bit, so device machines, scenery, units and vehicles are never tested. A media hit makes `decal_new_from_media_collision` (:2315-2318), a structure hit `decal_new_from_collision` unless the decal is a water effect (:2320-2328); nothing else makes a decal.
- Port: the hitscan's world hit (`world_trace_n`: coll_trace = BSP + the objcoll scenery hook, plus `devices_trace` door panels) cannot tell a panel or a prop from the BSP, so a shot on a closed door left a scorch that hung in the air once it opened (a50 brig small doors). `level.c fx_scorch_on_structure` (src/scorch_probe.h) now decides the scorch flag of `fx_impact_ex` / `fx_explosion_ex`: no scorch on a vehicle hull (the old `fx_on_vehicle_hull`), and none when a door panel (`devices_trace`) or a scenery part (`objcoll_trace`) is met at or before the world surface on a probe from 0.1 wu before the impact point to 4 wu past it along the shot (a blast: straight down). Only the order of the surfaces decides, so the long reach is safe; it covers devices.c's plain box (a door without baked collision), which stops a trace 0.001 of its length early: up to 1 wu on a 1000 wu hitscan. Sparks and smoke still play. Sites: the player's hitscan, the vehicle guns' hitscan, the projectile detonation (`GP_EVENT_EXPLOSION`) and the free view's `fx_impact`.
- Gaps (a) and (b) closed by the follow-up (lead-approved, same day, below); still open: (c) the cutscene `scripted_effect` (hs effect_new at a flag, not a trace result) keeps `fx_explosion` with decal 1, unprobed: probe it later (no struck surface: a down probe, or the flag's own facing). (d) OpenCE's decal vector may pass through a thin object to a structure surface within the decal's velocity and place the decal there; the port has no decal velocity and drops the scorch instead. Left alone: the vehicle death blast already passes 0; blood decals (spatter patch) already use `coll_trace_vision` (structure only).
- (a) closed, blast direction: OpenCE `projectile_detonate` (items/projectiles.c:1356-1364) makes the detonation effect at two markers, "" with the projectile's own forward and "gravity" with `global_down3d`; the decal part runs along its marker's forward (effects.c:1706-1735). The port has no per-part marker, so it probes into the surface the projectile last struck (Dreamcast adaptation, the struck surface is classified as above): gameplay.c `collide` keeps `-normal` in `gameplay_projectile_t.into` (a union with `attach_off`, so the struct does not grow; a body hit, a unit attach or a detached needle leaves 0 0 0), `detonate` packs it into `GP_EVENT_EXPLOSION` target[1..2] (`scorch_dir_pack`, an octahedral map with z flipped so 0 0 = straight down, in src/scorch_probe.h; a combined or unit-stuck blast sends 0 0) and level.c unpacks it for `fx_scorch_on_structure`. A rocket on a door face high above the floor, or a grenade stuck on a door side, now meets the panel: no scorch. A grenade at rest on the floor probes down as before. The needle pop packs its direction the same way (target[0] 0 free, -1 stuck to a unit: no scorch; the decal lies on the struck surface); level.c tells it from an area blast by the cutoff (`target[0]<=0`). Left as before: the blast scorch is still the flat disc of `fx_explosion_ex` (up normal), a mid-air blast with no struck surface still scorches unless a panel is below, and a rocket into water still probes down to the bed (no media flag on the blast event).
- (b) closed, actor bullets: `projectile_impact_fx` (WPN_RENDER_BULLET, an actor's round) now passes `fx_scorch_on_structure(pos, -normal)` like the player's hitscan (OpenCE decals whoever fired); none on a body (event bit 13) or water (new bit 14 from gameplay.c `collide`: `decal_new_from_media_collision`, decals.c:637, is empty). Plasma bolts keep `fx_plasma_impact` (no scorch), the needle on the world keeps the spark only. Cost: behind the existing gates (25 wu from the camera, at most 4 impacts a frame), so at most 4 probes (12 traces of 4.1 wu) a frame more in a firefight. The decal pool is the one ring of fx.c (DECALS quality 24 / 64 / 128, recycle oldest): it cannot overflow, but in FIREFIGHT / OUTPOST enemy rounds now share it, so the player's own scorches are recycled sooner (at Performance's 24 within a few seconds of heavy fire); not booted, her eye.
- Cost: on a scorching hit, one coll_trace, one objcoll_trace and one devices_trace over 4.1 wu, counted as FP_PHYSICS (frame_profile, as `world_trace_n`). The direct `objcoll_trace` is not a double trace to drop: coll_trace's hook returns only the nearer of BSP and prop (it cannot say which), and the hook is not always `objcoll_trace` (campaign: only after `objcoll_build()==0`; FIREFIGHT: `firefight_extra_trace`, objcoll only while `ff_world.live_count||bsp`). Tests: tests/test_scorch_structure.py (wiring pins incl. the profile bracket and SH4ZAM use + tests/scorch_probe_test.c against a real devices.c panel, incl. the 4 wu margin). Follow-up: test_scorch_structure.py `BlastDirection` / `ActorBullets` (wiring, gates first, water bit, the decal ring), scorch_probe_test.c (pack / unpack round trip, the rocket on the panel face: down meets the floor, the packed direction meets the panel), gameplay_test.c (rocket on a wall: +x; rocket into a hunter, frag at rest, super combine: down; a grenade off the wall at rest: down; stuck on a wall: +x), test_needle_pop.py re-pinned.

## 2026-10-29 First person hands: one draw, the second detail pass removed (lead ruling, her word; code only, nothing booted)

Ruling (via the lead, 2026-10-29): the hands' second pass for ARMOUR DETAIL goes. The ASSETS debug row for `characters\cyborg\fp\fp` (tag 3081) showed 2 passes = 2084 vertices / 1980 triangles, the hands' single pass being 1042 / 990: `draw_viewmodel(0)` drew the hands in the opaque pass and `draw_hero_detail` drew them again as the detail layer, on the translucent list.

OpenCE (the authority; `<OpenCE checkout>`, paths as in config OPENCE_SOURCE): `render/render_objects.c:344-366` `first_person_weapon_draw` and `interface/first_person_weapons.c` (~574-600) call `render_model` on the hands once. Nothing in OpenCE draws them a second time; the armour's detail map is the shader's own stage on that one draw.

Change: `src/level.c` drops `fp_arms_detail` (declaration, both resets, the assignment in `draw_viewmodel`) and the arms branch of `draw_hero_detail`, which now lays only the Chief bodies (`draw_model_detail(1)`). `draw_detail`'s early-out and its `if` now test `model_detail_count` only. `fp_arms_drawn` and `fp_arms_tier` stay (FRAME FAR uses them). The Chief's detail layer, its queue, its DETAIL DISTANCE rules and the HERO_DETAIL_VERTEX_BUDGET share are unchanged. The hands' detail map stays in `convert_bitmaps` and on the disc (no asset change): the hands keep their base texture (`cyborg hands`).

Saving: per frame on the translucent list, 1042 vertices and 990 triangles (the hands' second pass). CPU: no second transform of the hands.

Departure status ("Halo: DCE"): the second pass was our emulation of the shader's detail map (the PVR has no second texture). Removing it restores OpenCE's single draw, so the hands are the one thing that loses the armour grain; the look is NOT seen yet (not booted). Armour detail on the Chief's own bodies is unchanged. Menu note, GAME_GUIDE and CONTROLS now say the armour only.

Tests: `tests/test_object_detail_runtime.py` (`test_detail_regions_and_queue` re-pinned; new `test_hands_drawn_once_no_detail_pass`), `tests/test_frame_far.py` (`test_arms_drop_last_recover_first`: the hero detail no longer carries `fp_arms_tier`).

Not booted: how the hands look without the grain (her eye), and whether the hands' translucent list drops the 990 triangles as expected at a10 with the Chief on screen.

## 2026-10-29: first person hands' armour detail pass restored, gated by S1 (supersedes the "one draw" entry above)

Ruling (her, via the lead, 2026-10-29): the hands' detail pass is NOT a permanent drop. It stays on normally and is dropped only while the
dynamic controller's S1 stage sheds load (OBJECT DETAIL DYNAMIC only), and comes back when S1 recovers. The hysteresis is FRAME_FAR_CALM
(`frame_far_frame`, level.c: 15 fast frames in a row) plus `dyndist_s1_may_recover`; `dyndist_s1_active` (`s1_on && s1_shed`) keeps no
state of its own, so restore needs no extra state. With OBJECT DETAIL DYNAMIC off the pass always draws.

Player text (menu note, GAME_GUIDE and CONTROLS Armour detail): as of this entry the hands simply have the grain like the armour. The
under-load sentence is NOT claimed there, because nothing shed it yet (FRAME FAR step 0 has landed since: see "Hands armour detail shed first" at the end of this file).

DONE when the shed landed (2026-10-29, FRAME FAR ramp step 0 reports shed): restored the player sentence in the three places (src/menu_draw.c ARMOUR
DETAIL note, docs/GAME_GUIDE.md Armour detail, docs/CONTROLS.md Armour detail: the hands lose the grain first under load, OBJECT DETAIL
DYNAMIC only, and get it back when the frame rate recovers), and fix dd_frame's feed: S1 inputs (`dyndist_stages`) must run above the
`!dd_on` early return, and stale `s1_on` / `s1_shed` must be cleared when frame_far is off or the game is not in campaign. The "one draw" entry above is kept as history; this entry replaces it.

OpenCE source: `interface/first_person_weapons.c:601` (render_model of the hands, one call applies the shader's detail stage) and
`render/render_objects.c:344-366` (first_person_weapon_draw, once per frame). The Dreamcast departure: the PVR has no second texture stage, so the
detail layer is a second transform and draw of the hands on the translucent list (1042 vertices, 990 triangles a frame).

Code (src/level.c): `fp_arms_detail` (declaration, both resets, and `draw_viewmodel`'s assignment `armsmodel->detail && armour_detail &&
verts_left > 6 && !dyndist_s1_active(&dd_ctl)`), `draw_hero_detail`'s arms branch (`viewmodel_place`, `VM_NEAR`, `fp_arms_tier`, the same
draw_ctx as the opaque pass), and `draw_detail`'s early-out and hero-share condition. Accessor: `dyndist_s1_active` (src/dyndist.h), which is
`s1_on && s1_shed`. `dyndist_s1_shed(&dd_ctl, 0)` runs in `dd_frame` next to `dyndist_stages`; shed was 0 then, so the hands never dropped;
FRAME FAR's ramp step 0 (framefar.h `hands_shed`) now feeds it and the hands drop first under load (entry at the end of this file).

Saving under load: the 1042 vertices / 990 triangles a frame of the second transform, shed while S1 sheds.

Caveat: `dd_frame` returns while DRAW DISTANCE is not DYNAMIC, so `dyndist_stages` (and with it `s1_on`) is not refreshed then. With shed at 0
this is inert; before shed is wired, the controller's inputs must run regardless of DRAW DISTANCE.

Tests: `tests/test_object_detail_runtime.py` `test_hands_detail_pass_gated_by_s1` (the gate, one draw each, no queue writes, the shed call and
TODO), `tests/test_frame_far.py` (`draw_tier = fp_arms_tier` in `draw_hero_detail` again). Controller both ways: `tests/dyndist_test.c`.

Not booted (the user boots). Unverified: the look of the hands at each state, and the frame-time saving under load.

## 2026-10-29 a50 Collision + physics 24 ms: PHYSDIAG split, one trace per projectile hit (level.c; compiled, not booted)

- Report: a50 (map 2, The Truth and Reconciliation) `CAMDIAG tick map 2 frame 56`, Collision + physics 23.87 ms (29%), 12 fps. No per-caller numbers existed: the phase also holds every
  actor step, AI body probe, body slide and world / sight trace that gameplay_update and ai_frame switch into it, not only "player move, devices, vehicles, actor settle".
- Census by code reading (CONFIRMED that these run; which one dominates on a50 is NOT measured): **walk** actor_move_slot -> bip_step -> amove_step (OpenCE collision_move_pill, every tick
  for every moving actor since WP7, GP_MOVE_GROUPS 1); **probe** ai_body_trace_for -> amove_probe_reach (up to AMOVE_PROBE_MAX_WORK 72 mover calls each: the corner skip of each new waypoint,
  2 per pick_position, 6 per stuck detour; a port substitute for OpenCE's pathfinding surface, not an OpenCE call); **sight** world_trace_sight after the PVS gate (every fourth tick per armed
  actor not bursting, sense budget 4 a tick); **trace** projectiles (trace budget per tick), hitscan, melee, explosions (2 rays per body in radius), pickups in reach; **settle** airborne only;
  **dev** cheap (AABB rejects); **veh** at_rest vehicles skip their physics. GP_MAX_STEPS 2: a frame under 15 fps runs two sim ticks, so every per-tick part doubles.
- Sleep check against OpenCE: items/items.c:615 (an item at rest skips its move and collision test; :717 sets the bit), items/projectiles.c:736 and :1727 (a projectile at rest), units/bipeds.c:3536-3541
  biped_update_moving (only a DEAD biped at rest with ignore-translation skips its physics; a living biped runs collision_move_pill every tick) and objects/objects.c:3969 object_update. The port
  already matches or undercuts each: no item physics, GP_PF_AT_REST projectiles do not trace, vehicle at_rest, an idle actor makes no mover step, a corpse moves only with its clip's root motion.
  No further sleep is OpenCE-equivalent.
- Change 1 (diagnostic): `src/phys_split.h` + level.c `PHYS_JOB` / `PHYS_ENTER`: the PHYSDIAG serial line (docs/archive/build/PROFILING.md) splits the phase into plyr / dev / veh / settle / walk / move /
  probe / corpse / trace / sight, ms and entries per frame over 120 frames. Boot a50 at VERBOSE and read it before cutting anything.
- Change 2 (exact, OpenCE-equivalent): gameplay.c find_hit swept every projectile / shot hit twice (world_trace_n for the hit, world_trace_m for the material, same segment, nothing moving in
  between). OpenCE physics/collisions.c:479-556 collision_test_vector fills the plane and the material type from one test. world_trace_n now keeps world_trace_m's answer for its segment
  (`trace_nm`, one shot, a hit only, exact args) and world_trace_m takes it: one BSP + device sweep per hit instead of two. Host test: the level.c block over stub sweeps answers bit for bit what
  a second trace answers (tests/test_phys_split.py). The COLL row's point traces drop by one per hit.
- Not changed: the mover, the probes, the sight rays (each OpenCE-equivalent or a WP7 behaviour); a probe cache would need world state keys (doors) for little reuse. If PHYSDIAG shows probe
  or walk dominating, the levers are AI behaviour (probe length / count, GP_MOVE_GROUPS) and need her ruling, not a silent cut.
- Collision vs render tier (lead question, her ruling 2026-10-29: one fixed collision shape for every tier): NO swap exists. Every shape is built once at load from its own pak and
  only posed by the simulation: scenery level.c add_object_collision (objcoll_add, called once from the BSP setup after devices_refresh_poses(1)), doors devices_refresh_poses /
  devices_box_pose (re-posed when a door moves, never by draw), vehicles vehcoll.pak per type, actor shot material body_test_slot (bodymesh.bin of the actor's own model tag; the
  far mesh, cards and the a10 door swaps are a local `m` inside the draw only). collision.c / objcoll.c / vehcoll.c / bipmove.c / actor_mover.c / devices.c / body_mesh.c read no
  render tier state; tests/test_phys_split.py CollisionIgnoresRenderTier pins it. Related but not a shape: ENEMY HIDE (actor_veil_frame, her ruling 2026-10-27) lets the player's
  rays pass an enemy veiled past OBJECT DISTANCE (object_reach); that is a ruled draw-distance departure, unchanged here. No cheaper-shape patch: nothing to swap.

## 2026-10-29 Hands armour detail shed first (FRAME FAR step 0; compiled, not booted)

- Her ruling: the first person hands' armour detail second pass (about 990 triangles a frame) is part of the dynamic LOD: the first thing shed under load, the last given back. `framefar.h` ramp step 0: the first slow decision (smoothed frame work over 31 ms for 0.25 s) sets `hands_shed` before any character goes far; characters follow one a step, the arms last; recovery in reverse under the same headroom rule (restore only if the headroom beats the step's cost plus 1.5 ms, held 4 s, backed off to 16 s), hands last. It runs only while the pass is drawn (ARMOUR DETAIL on, arms visible), OBJECT DETAIL DYNAMIC and campaign play (`frame_far_hands_live`).
- Wiring: `dd_frame` feeds `dyndist_stages` (when DRAW DISTANCE is not DYNAMIC) and `dyndist_s1_shed(&dd_ctl, frame_far_hands_shed && frame_far_hands_live())` above the `!dd_on` return, so a fixed setting, FIREFIGHT / OUTPOST, a pause, a cutscene or the gallery never leave a stale shed. `draw_viewmodel` / `draw_hero_detail` read `dyndist_s1_active(&dd_ctl)` (one gate copy). Player text restored: menu notes (ARMOUR DETAIL, OBJECT DETAIL DYNAMIC), GAME_GUIDE, CONTROLS. The 990 figure is a model number (propstrees owns the real pass); the unit is triangles x the per-vertex cost, so the true cost may be higher.

## 2026-10-29 Plant cut and far props on every map (convert_models.py, xfar.py; coded, host tested, NOT rebaked, nothing booted)

- Her order (b10 boot, "c10 plants far too many polygons", then "same far-prop treatment on every map"). Halo: DCE DEPARTURE on looks only (SH4 vertex cost; OBJECT_VERTEX_BUDGET 12000). OpenCE draws a prop's whole mesh (`models/models.c:1059-1064`, `render/render_objects.c:456-471`); Halo gives c10 plantclump 616 / smallplant 280 / bigplant 352 and d20 plant_yellow 440 triangles ONE LOD (near = far).
- **Census (assets_build, 10 maps):** a10, c20, d40 have no scenery rocks, trees or plants. Trees (a30, a50, b30, b40, c40): all carded, near = far, untouched (her 10-26 no-QEM ruling). Rocks: Halo's own 124 triangle boulders (reduced); an xmesh row only existed for hand cuts and props over 150 triangles. Plants: shrubs 54-63 triangles fine; c10 and d20 plants had no tier at all.
- **Changes:** (1) plants join `ARENA_ORGANIC`, so they get the 40 triangle far-far mesh (models_x.pak, out to 50 wu); `xfar.py` cross-quads (`is_plant`, `has_card`) stay as the fallback when the cut stretches UV. (2) `XFAR_MESH_MIN_TRIS` 100: Halo's 124 triangle boulders (c10 moss, b40/c40 snow, a50 granite_medium) get the 40 triangle xmesh too; the card gate `XFAR_MIN_TRIS` stays 150. (3) `PLANT_CUT` (`PLANT_CUT_ON`, `PLANT_CUT_TRIS`): models.pak near = 160 (clump), 110, 140, 150 triangles, far = FAR_SHARE of it, the better of `uv_cut` / `decimate_to` by `uv_stretch`; models.json gets `plant_cut.uv_stretch_max` as the preview number. False restores Halo's mesh.
- **Estimate (placement math, whole circle, not measured):** c10 crash site (-105,-65) plants inside 16 wu 43 placed: 19432 -> 5830 triangles, 25049 -> ~7515 vertices; densest spot (-74,70): 29792 -> 8260 triangles, 38402 -> ~10647 vertices (was over the 12000 budget). The ring 16-50 wu adds 96-120 plants at ~40 triangles (3800-4800).
- **Open:** leaf cards are alpha planes, a QEM cut may thin them: look at uv_stretch_max and a preview before a boot, hand cut only if it looks bad. `a50_rock_large` (222 triangles) stays on its own mesh: its xfar cut stretches UV past XFAR_UV_STRETCH at XFAR_MAX_TRIS 60; it needs her hand `_xfar.obj` or a higher XFAR_MAX_TRIS (not forced). b30 'no far props': its data has 6 tree cross-quads; runtime gating (heap 512 KB, VRAM 256 KB) to be checked from the VERBOSE XFAR row after the vehicle cards are gone.
- Tests: tests/test_xfar_plants.py, tests/test_plant_far_tiers.py, tests/test_arena_far_tier.py.

## 2026-10-29 Impostors deprecated (her ruling after the c40 UPFAILS)

Cause: the enemy ship far cards failed to load on c40 ("card vehicles wraith / ghost: VRAM below the card reserve"); she ruled first no vehicle or character cards in gameplay, then no impostors anywhere, cutscene editor cards included. The cards are a port invention (OpenCE draws every object as its mesh), so the departure is a removal. `src/level.c IMPOSTORS_DEPRECATED 1`: `impostors.pak` and `campaign/scripted_impostors.pak` are never opened, requested cards degrade to the mesh (the existing NO_PAK path); `tools/assets/build_map.py IMPOSTORS_DEPRECATED`: the `impostors` and `scripted-impostors` steps are skipped and neither file is staged. Nothing deleted. XFAR cross-quads stay. Disc space no longer used per map (KB, static + scripted; sectors of 2 KB): a10 4100 + 3228 (3665), a30 2759 (1380), a50 4369 (2185), b30 4521 (2261), b40 5020 (2511), c10 5019 (2510), c20 2323 (1162), c40 5415 (2708), d20 4444 (2223), d40 5211 (2606); disc 1 (a10 a30 a50 b30 b40) 12,002 sectors, disc 2 (c10 c20 c40 d20 d40) 11,209 sectors, 23,208 in all. VRAM: the card reserve (768 KB, held weapons 192 KB) and CARD_VRAM_MAX (2 MB) no longer apply; the CARDS debug rows are n/a. Tests: tests/test_no_auto_cards.py.
- **Update, her approval the same day (textured Blender preview of all 61 models):** the far tier of trees, plants and rocks is the CROSS-QUAD (two crossed quads, 4 triangles; "card" stays the deprecated impostor system) on every map, whatever the triangle count: `xfar.py has_card` = tree, plant (plants, shrubs, bushes, snow bushes, c10 plants) or rock (not the cutscene pebbles or the burning rubble), `XFAR_MIN_TRIS` 0. 61 models: a30 5, a50 13, b30 13, b40 8, c10 7, c40 8, d20 7 (a10, c20, d40 have none). Plants are NOT in ARENA_ORGANIC (no 40 triangle mesh) and `XFAR_MESH_MIN_TRIS` stays 150; `PLANT_CUT_ON` is False until she has seen the near cut in Blender. A rock that already has a models_x.pak far mesh (her hand granite boulders, the a50 small / large granite, the d20 QEM shards) keeps it: `level.c xfar_load_cross_quads` skips a model with `m->xfar`. Cost (bake): 7,574 B disc and 7,520 B VRAM per model, about 64 B RAM; +46 models = ~340 KB disc (disc 2 ~148 KB, it is already over a CD-R), at most +66 KB VRAM on a map (a50). Loaded only while 256 KB VRAM stays free. Rock cross-quads show a thin seam where the quads cross.

## Glossary: cross-quad (2026-10-29, her ruling)

- **Cross-quad**: the far form of a tree, plant or rock: two textured quads crossed in an X (4 triangles, 8 vertices), fixed to the model, not turning to the camera (industry terms: crossed billboard, X-billboard). Built by `tools/assets/xfar.py` into `cross_quads.pak` / `cross_quads.json` (build step `cross-quads`), loaded by `level.c xfar_load_cross_quads` (`xfar_quad_t`, `model_t.xquad`; serial `XFAR: N cross-quads`; debug row CROSS-QUADS OFF, `MENU_DBG_QUADS_OFF`). **XFAR** stays the name of the far tier (OBJECT DISTANCE out to 50 wu). **Card** means only the deprecated impostor system (docs/archive/graphics/IMPOSTORS.md). The loader still opens the old `xfar_cards.pak` when `cross_quads.pak` is missing, for one release; the pak format ('DCXP' / 'DCXC') is unchanged.

## 2026-10-29 DYNAMIC draw distance: per-map ceiling (her approval)

Why: a50's exterior (far clip 90 wu) submits up to ~13,000 vertices facing the lift at 100 %; the engine pays 1.0-1.7 us a vertex. Replay (tools-less script kept in the session scratch): the chunk cull of level.c chunk_in_view over every BSP's open chunks (clusters under a sky; 100 random poses a BSP, a vertex + 1.5 wu, yaw random, 70 deg x 4:3; a chunk counts its whole vertex_count; no PVS, no portal rects, so an upper bound). Rule: the highest 5 % step whose 90th percentile of submitted vertices stays under 10,000; BSPs the clip cannot bring under it even at 30 % (interiors, a10, d40 a-h, the c40_b hall) are ignored; never under 50 % because of the missing PVS. Table (map, ceiling = wu, p90 vertices at the ceiling against 100 %): a30 50 % (72 wu; a30_b 9,713 vs 18,572), a50 80 % (72 wu; exterior 9,811 vs 10,171), b30 65 % (58 wu; b30a 9,541 vs 12,922), b40 50 % (100 wu; b40_b 35 % would be 9,336 vs 20,302, b40_c 11,965 at 100), c10 50 % (45 wu; exteriora 9,034 at 45 % vs 15,692), c40 50 % (60 wu; c40_a 8,822 vs 16,052), d20 50 % (45 wu; exterior 9,721 at 45 % vs 17,446), d40 65 % (260 wu; terrain 9,974 vs 10,794), a10 and c20 100 %. Mechanism: dyndist.h dyndist_set_ceiling / dyndist_top (floor wins, cave pin may exceed), level.c dd_ceiling_table, VERBOSE DYN row `ceil N%`. Baked chunk visibility (cells with a precomputed visible-chunk set) is NOT started: the replay has no occlusion, so it cannot say how many chunks terrain blocks; the PVS/portal data would have to be replayed first. Tests: tests/dyndist_test.c (ceiling cases), tests/test_dyndist.py.

## 2026-10-29 DYNAMIC ceiling, revised with the portals (PVS-aware replay); baked chunk visibility sizing

The first table (above) counted every chunk that passes the box tests, without the portals, so it overshot. The same 100 poses a BSP were replayed with the cluster flood (camera cluster = the cluster whose smallest chunk box holds the eye; portal polygons projected, screen rect clipped, level.c portal_walk in miniature). p90 submitted vertices at 100 %, no-PVS -> portals: a50_exterior 10,171 -> 7,497; b30a 28,154 -> 5,661; b40_a/b/c 16,478/20,842/16,749 -> 6,982/8,331/9,595; d20_exterior 17,446 -> 9,529; a30_a/b 17,295/20,178 -> 8,831/10,033; c10_exteriora/b 17,064/14,042 -> 12,851/10,014; c40_a/b/c 16,056/21,115/19,341 -> 8,877/11,413/11,464; d40_terrain 10,794 -> 10,794. Rule as before (highest 5 % step with p90 <= 10,000), the 50 % clamp dropped. Applied table (her order): a30 95, c10 50, c40 50, d40 65, every other map 100 (a50, b30, b40, d20 were 80 / 65 / 50 / 50 and only shortened the view for nothing; the replay says c40 would be 35 / 50 and c10 exteriorb 95, within noise of the applied values). Baked chunk visibility (cells with a precomputed visible-chunk set), sizing only, NOT built: of the chunks the portals still send, a ray test (5 points a chunk against the other opaque triangles, 20 poses a BSP at 100 %) finds terrain and buildings block a mean 33-57 % on the outdoor BSPs (d40_terrain 57 %, d20_exterior 46 %, d40g 45 %, a50_exterior 44 %, a30_b 42 %, b40_b 37 %, c40_c 36 %, b30a 33 %), 15-25 % on the room-heavy ones (a10, a50_hangar, c10 exteriorb, c40_b); that is about 2.5-5k vertices on a50_exterior, b30a, d20_exterior, d40_terrain, and the largest on d40_terrain, c10 exteriora, c40 and d20 / b30. A +-10 point estimate. Mechanism files: src/level.c dd_ceiling_table, dyndist.h dyndist_set_ceiling.

## 2026-10-29 512 px VQ: a10 command display, Keyes, Johnson (convert_bitmaps.py HIRES512_BITMAPS, texcap.h TEXCAP_F_KEEP512; coded, host tested, not rebaked, not booted)

- Her quality pick ("we can afford it": the impostor cards and their 768 KB reserve are gone). Table and bytes: docs/archive/reference/ASSETS.md "512 px VQ picks". Only the 512x512 sources (command display, d20 flood_captain) reach 512; Keyes' and Johnson's other maps reach 256 (no upscale). Gameplay VRAM: a10 +128 KB (worst), d20 +80, a50 / c10 +64, d40 +48, a30 +32, b30 / b40 +16. At Performance the actor cap keeps Keyes and Johnson at 128, so only the command display (+80 KB) and flood_captain cost there.
- Not proved by a boot: the last a10 bridge measurement (Performance, before the impostor removal) was `free 1 KB`, UPFAIL 6. Uploads stay lazy (texture_for at first use); if the pool is short, the FIT shrink drops these mips first, so a failure shows as a smaller texture, not a missing one. Cross-quad gate: a50, c10, d20, d40 load cross-quads only while 256 KB stays free, and these maps lose 48-80 KB of room; a10 has no cross-quads. Boot check: VERBOSE `TEX` free / UPFAIL on the a10 bridge and Keyes' and Johnson's maps, `XFAR: N cross-quads` on a50 / c10 / d20 / d40.
- Tests: tests/test_hires512.py, tests/texcap_test.c (via test_texcap.py).

## 2026-10-29 c10 cutscenes on OpenCE's camera observer (level.c play_campaign_scene; host tested, not booted)

- Her choice (asked in session): the observer (src/cam_observer.c, OpenCE camera/observer.c quintic with acceleration caps and velocity carried across keys) on c10's baked scenes only; docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Camera motion". Cost: one observer update per frame in a cutscene (already paid on x10's flyby), no RAM or data change.

## 2026-10-29 343 Guilty Spark at the ONI DATABASE's fidelity (convert_bitmaps.py HIRES512_BITMAPS, convert_models.py FULL_FIDELITY_MODELS; coded, host tested, not rebaked, not booted)

- Her ask: "512 VQ and FULL FIDELITY like in the ONI DATABASE". The viewer (build_gallery.py) draws him with Halo's one geometry (1126 triangles a permutation, the game already draws it in every slot: nothing to change), monitor_base at 512 and the cube-map reflection on his monitor shader. The game now has both: monitor_base 512 VQ (the cutscene twin is no longer made) and the env record through env_reflect.vehicle_env_source / VEHICLE_ENV_SPEC (the viewer's branch), drawn while ARMOUR SHINE is not OFF (level.c: a non-vehicle env record). Not the same: the viewer stores his reflection sphere raw at 128 px, the game uses the 64 px VQ sphere it already bakes for the map. monitor_multipurpose stays 128 (the viewer does not use it).
- Cost: VRAM +81,920 B on c10 and c20 while he is loaded (lazy, texture_for at first draw; FIT shrink drops mips under pressure); disc -7,510 B per map (no twin). The reflection is a second pass over his 1126 triangles while he is in view, a few KB more in models.pak for the mask. Not measured: c10 / c20 RAM floor (campaign_floor.py needs the rebuilt models.pak) and VRAM headroom; boot check: VERBOSE TEX free / UPFAIL and the cross-quad row where he appears.

## 2026-10-29 World depth ladder: coplanar metal, water and glass (her priority: "awful z-fighting on all the maps")

Cause (by data): the converted BSPs hold thousands of coplanar, overlapping triangle pairs of different materials (plane-and-box census: a50_control 5,142, a50_muster 5,139, a50_hangar 4,661; a50_exterior 1): grates, panels, glass and light plates laid on floors and walls. OpenCE draws them with ZFUNC LESSEQUAL and the same plane equation (equal z, the draw order decides); the PVR (depth GREATER on 1/w floats, the plane set up per triangle from fsrra values, 4.8e-7 relative error) turns that tie into per pixel noise, and the world's reflection passes sat at 1.0006, ABOVE every coplanar material's base, so a metal reflection beat the grate on top of it. Passes that put geometry at one depth (before): BSP base pass 1.0, lightmap layer 1.0, detail layer 1.0 (GEQUAL, a tie by design), bump 1.0, flow / ripple sheets (the asset lifts them 0.05 wu, COINCIDENT_NUDGE / DETAIL_NUDGE_WU), additive and multiply layers 1.0, wall / metal reflection 1.0006 (ENV_Z_BIAS), glass reflection 1.0006; models: base 1.0, detail 1.0003, reflection 1.0006, shield and decal 1.0009, Gallery bump 1.0012; texanim extra layers and screens drawn at the part's scale. Fix (src/env_reflect.h BSP_*, src/level.c draw_chunk_ranked, mat_zs): ONE relative ladder on 1/w. Every pass of a chunk (all nine draw_chunk call sites) takes its MATERIAL's rung 1 + rank x 5e-6 (rank = place in the order opaque < alpha tested < alpha blend (water, glass) < additive < multiply, then material index = the build's draw order, capped at 200; a later material wins a coplanar overlap, as the draw order does in OpenCE); the world reflection is a rung of 2.5e-6 over its own material and the glass reflection 3.5e-6, both under one rank step (so a lower material's reflection never beats a higher coplanar base) and over 5-7x the noise. Float32 1/w precision: 24 bit mantissa, one ulp 1.2e-7 relative; a relative rung is the same at every distance and its world size is z x rung: a rank step is 0.00045 wu at 90 wu (a50, b30, c10, d20 far clip), 0.0007 wu at 120 (c40), 0.001 at 200 (b40), 0.0013 at 260 (d40 ceiling), 0.002 at 400 (41 ulps); the capped total 1e-3 is 0.09 wu at 90 wu, 0.4 wu at 400 wu (it only reorders surfaces closer together than that). Models and the a10 screens: a translucent screen part (screen shader) of a model now takes the decal rung over its opaque frame (MODEL_DECAL_Z_BIAS) like the door symbols. Not baked (computed at load from the material table), so NO rebake. The map editor viewer (tools/mapeditor) draws with its own GL pipeline and was not changed. Unverified on hardware: the rung sizes are from the noise model, the first boot must look at a50_control / a50_muster grates and a10 screens; tune BSP_RANK_STEP (larger = more robust, more reordering) and the two reflection rungs in env_reflect.h. Tests: tests/test_world_depth_ladder.py (order, no shared scale, float32 separation at 1 to 400 wu, wiring), test_detail_fade, test_glass_env, test_depth_cues.

## 2026-10-30 Baked chunk visibility for outdoor BSPs (src/chunkvis.h, tools/assets/export_chunk_vis.py; coded, host tested, NOT baked, not booted)

Halo: DCE DEPARTURE (OpenCE draws every chunk its cluster flood reaches). Lead's GO after the sizing of 2026-10-29. No gameplay change: only the chunks the terrain and buildings hide are skipped.
- **Table.** `bsp/<name>.vis` per allowed outdoor BSP (`OUTDOOR_BSPS`: a50_exterior, d20_exterior, d40g, a30_b, b40_b, c40_c; never a10, interiors or the 2.4 km terrains). Plan cells of 3 wu (grown to 6 wu at most to keep the grid under 6,000 columns), one cell per walkable floor (slope nz >= 0.5, 2 wu headroom), band [lowest floor under the samples + 0.3, highest + 4.2]; a camera outside every cell (a vehicle, the air, a rooftop out of the band) has no data and draws everything. Eyes of a cell: 5 x 5 in plan x 4 heights (0.6 1.6 2.6 3.8) above the floor under each sample, an eye with solid inside 1 wu above it dropped; fewer than 30 valid eyes, or a floor that varies by more than 3 wu over the cell: no cell. A chunk is hidden only if no ray from any eye reaches any of up to 96 surface samples (triangle corners and centroids) of the chunk past the opaque triangles (the materials `pvs_replay` counted as opaque; water, glass and foliage never occlude); a chunk within 3 wu of an eye is always drawn.
- **Runtime.** `level.c build_chunk_order`: `chunk_vis_cell` = the cell of `cam`, only in campaign gameplay on foot (`campaign_mode && walk_mode && !cinema_mode && !firefight_mode`), none with the TOOLS toggle SHOW HIDDEN WALLS (dev images, session only, `MENU_DBG_VIS_OFF`); after the portal flood and `leak` test a chunk with its bit clear is skipped. Missing file, chunk count mismatch, damage: no culling. VERBOSE CULL row: `vis N` = chunks skipped this frame.
- **Measured (host), final eyes (6 heights across the band, after the review).** a50_exterior: 2,291 cells (151 KB file = main RAM while that BSP is loaded), 73 % of all chunks hidden in the average cell. Replay of 159 random poses (`pvs_replay` poses, the cell looked up at the pose; 94 had a cell): of the vertices the portals still send, **42.1 % are removed** (mean 3,323 -> 1,925 per pose with a cell; the p90 pose sends 7.4k). Soundness (independent random eyes inside the cell, every vertex and centroid of every culled chunk, 14 cells x 8 eyes): 0 chunks wrongly culled; the first 6 wu / 3 x 3 eyes version culled chunks that showed 50 % of their points and was rejected, the 4 heights version left 2 one-vertex slivers. Sampling is not a proof: a sliver between samples can still pop. Bake time a50_exterior ~4 min (numba BVH, parallel).
- **Tests.** `tests/test_chunkvis.py`: the reader (lookup, bits, damage, chunk count mismatch, an empty table), the bake on a synthetic scene (a 12 wu wall hides a platform; no culled chunk is visible from independent random eyes inside its cell), refusal of tiny / huge plans, the allowed list, the `level.c` / build wiring.
- **Bake steps to list for the lead:** `build_map.py --map <m> --only chunk-vis` then stage, for a50, d20, d40, a30, b40, c40 (the exporter writes only the six BSPs; it overwrites a stale table of any other BSP with an empty one). Disc: `.vis` is in `BSP_EXTENSIONS` (read right before `.dyl`). RAM: 154 KB a50_exterior; the others are listed by their `vis_<map>.json` after the bake (read `campaign_floor.py` for headroom first).
- **Boot checks:** a50 outdoors frame time with SHOW HIDDEN WALLS ON vs OFF; look for a chunk that pops (a sliver of a far hill appearing when stepping between cells).

## 2026-11-01 Load speed: loading-screen throttle (F141-LOAD) and keep across BSP (F142K) (her boot b19/b20: good; F142 default OFF in release, opt-in DEBUG COMPARE 'KEEP ACROSS BSP')

- **Measured (b15 serial, a30_a -> a30_b, Junior's table):** 49,059 ms switch, 41,262 ms in `progress()` = the loading screen (1,381 screens, about 30 ms each: two `pvr_wait_ready` frames + `pvr_wait_render_done`). Disc + parse only 7,797 ms. Sounds phase 16,140 ms of which 329 ms real work.
- **F141-LOAD throttle (`src/loading.c`):** `progress()` runs the stream tick every call; it draws only every `LOADING_DRAW_MS` 200 ms. `loading_show_now` draws at once: INSERT DISC prompt (`disc_prompt.c`, a wait loop with no further call), the 768x480 note (2.5 s sleep), "Reloading everything". Per-file KB/% line removed from the screen (her ruling: too fast to read). Serial rows: `LOADTIME screen: N drawn, M skipped, vsync wait, draw, stream tick`; `LOADTIME kind models|anims|textures n KB ms`; `LOADTIME slow` 6 slowest items; `LOADTIME sound <section> ms AICA +KB` (index/area, vehicle loops, footsteps, weapons/fx/hud, voices, tables, ambient beds, variety/chatter, vehicles). Aggregated, not per item: 1000+ rows would cost serial seconds.
- **F142 keep across BSP (`src/level.c`, default OFF, DEBUG COMPARE 'KEEP ACROSS BSP' ON, session only):** OpenCE `scenario/scenario.c:1056 scenario_switch_structure_bsp` (caller `main/main.c:2178`) unloads and loads only the structure BSP; object tags stay. The port left `level_view` on status 2: cleanup `menu_pvr_start` and the next `level_pvr_start` both `pvr_shutdown`, so every texture died, and every model and graph was read again. Now `campaign_events` 2 -> `level_switch_keep_ok` (toggle, gameplay campaign, load complete, PVR mode unchanged, event names another BSP, keep set built) -> `level_bsp_switch`: the cleanup's list minus PVR/HUD (sounds as before: `sfx_shutdown`, stage 2 = keep clips), `unload_bsp`, `actor_death_reset(1)`, `unload_models_resident`, non-K models and unreferenced graphs freed into holes (tag `KEEP_HOLE_TAG`; `model_slot_next` / `load_graph_read` fill holes first; no index remap), `trim_scene_textures` with no BSP materials, freed texture entries restored to baked size (the load's `fit_shrink_one` / texture cap edit entries in place), `max_part_vertices` from kept models; then level_campaign's step (LEVEL EXIT row, `campaign_bsp_level_end`, `campaign_step(0)`, event recheck, `campaign_bsp_hold_named`) and `goto reload_scene`.
  - Keep set K: next `.pl` rows (as load_models: no r[28] 1, no non-cryo 2), spawn rows of that BSP (+ carrier born template, + variant weapon), placed bodies, vehicle models, held weapons, grenades, fp guns/hands, body, owners of kept shared meshes (hands copies, body) and far blast doors (`door_far_p1`).
  - Peak: everything not kept is freed before the load: peak RAM / VRAM = a fresh load's (Junior's size model, scratch: kept 76-99 % of model KB, new load 1-23 %).
  - Fallback (`resident_fallback`: full unload, fresh PVR, full load before a frame): load failure, no collision, actor model failure, any texture upload failure (fragmented pool), `keep_check_ok` (a placement, gun, hand or body naming a hole).
  - Traps pinned (`tests/test_keep_across_bsp.py`): shared-mesh `proxy_row` (copies never remade: kept with owners, `load_viewmodel` skipped), `door_far_p1`, `lift_model_find` (model_epoch), `jet_cache` (cleared), `ta_model`, matcap/shield/sun/shadow VRAM forgotten only at PVR restarts.
  - Cost: RAM ~40 B static + a model_count-byte K array during the switch, VRAM 0, AICA 0. No rebake.
- **Boot checks:** a10a..g, a30, a50, b30 switches: `KEEP:` rows (kept/freed KB), `KEEP: <bsp> loaded in N ms`, `KEEP CHECK`, UPFAIL 0, HEAP after load >= 2 MB free on gameplay maps; DEBUG COMPARE 'KEEP ACROSS BSP OFF' for the old timing. LOADING row `N skipped`; the bar moves; INSERT DISC prompt visible on a release disc.
- **Measured:** her b19/b20 boot good (A ships; B on: all of Pillar of Autumn, most of Halo, death reloads fine). Her b30 serial (A on, B OFF, lead's read): b30a first load 9,042 ms (screen 640 ms: 31 drawn, 1,509 skipped, vsync wait 570 ms); b30a->b30b switch 6,067 ms (models 3,149, anims 1,746, textures 434: the real work B removes when ON); b30b->b30a 22 screens drawn, 1,138 skipped. Before (b15 a30): 46-52 s a load, 49 s a switch. Its 'Hitch #1 6410ms: update 5942' was the load counted as the first frame (b15: 'Hitch #2 49333ms' after a 49,059 ms load): the frame clock now restarts after load_files_report. KEEP: rows (B ON) not yet in a log.

## First person hands: fingers cut one by one (F158, her pick 2026-11-01)

- **Wording fix.** Notes above that say "Halo's low hands" are wrong for the arms: `characters\cyborg\fp\fp` has ONE geometry in every LOD slot, cutoffs 0. Lod0 is our own cut. Older figures (990 triangles, 1042 vertices, 115,236 B blob) are the cut before this one.
- **Cause.** `decimate_part` spent one 0.5 budget over the whole rubber part: fingertips of 4 vertices, stakes and flat slabs.
- **Change.** `convert_models.py HAND_PART_CUTS` (0, 38, 313): each of 10 fingers cut alone from source to 38 triangles, rest of the part to 313. Same `decimate.py`, open edges locked, so pieces meet without moving a vertex. Armour part keeps the 0.5 cut. Balanced, Fidelity read raw source, unchanged.
- **Cost.** 1067 triangles (+77), 1093 vertices (+51), lod0 32,634 B (+1,686 B RAM on every map with hands), blob 116,932 B (+1,696 B). VRAM 0, audio 0. No offset yet. Vertex time not measured.
- **Quality, host.** Finger distance to source, mean / max: 0.00031 / 0.00268 wu (old 0.00118 / 0.00423). Open edges 20, same as source. Not booted.
- **OpenCE.** Departure: OpenCE draws whole source (`first_person_weapons.c:601-614`, cited from converter comment, Parity to confirm).

## 2026-11-01 DYNAMIC recovery, S3 off (F-DYNAMIC-RECOVERY; host tested, not booted)

- **Stuck down.** The 29-33 ms dead band reset the up wait, so a scene at 30 ms never recovered (Junior: a30_a b17, 55 of 122 DYNDIST rows at the floor, no recovery). Now up under 31 ms; the band 31-33 ms holds and keeps the wait. S1's own headroom law (framefar.h, 30 ms budget) is unchanged: S1 can stay down at 30 ms by design (hands, far characters), restore needs 30 ms - EMA > its cost + 1.5 ms; her call later. Its gate opens when S2 is back. Possible pump: one 5 % step about every 17 s at the doubled wait.
- **S3 off.** DYN_S3_ENABLE 0 (Lead's ruling). OpenCE fades detail in the mips (bitmaps/bitmap_extract.c:1672-1674, Parity). work_ms counts AI and collision, S3 cuts render only. The 3 wu floor in the b17 log is the old floor (6 wu since 2026-11-01). Back only with over 1 ms measured, a render-only trigger, a floor one step under the menu value, her call.
- **Is the blur S3?** Not proven. SHADERS_TEST row DYNPOS (position, ms, live detail, detail vertices spent of avail, list left, resolution, hand detail shed) every 2 s on SERIAL LOG FULL or VERBOSE; DYNSTEP one row a step, 40 a level, all images. Test rows FORCE DETAIL, DETAIL FADE, MIP BIAS: session only, default OFF, no release code.

## 2026-11-03 CALIBUR as SoulCalibur: one layer, one header, in play too (F-CALIBUR-LAYER; host tested, not booted)

Her yes 2026-11-03 via the lead. CALIBUR flat (above) was a slab prism per lit triangle (8 modifier triangles each). SoulCalibur's own shadow (1ST_READ, base 0x8C010000):
- **Confirmed.** Shadow matrix 0x8c03ebd6..0x8c03ec48: planar projection onto y = 0, slide Lx/m, Lz/m with m = max(|Ly|, 0.5). Light 0x8c01fe00 -> 0x8c03da80: per stage angles, elevation floor about 9.9 degrees (inert here: OpenCE's shadow vector stays within 45 degrees of down). Emit 0x8c03da98 -> 0x8c03cd18: ONE header (PCW 0x81800031, ISP 0x20000000, INCLUDE_LAST_POLY, no cull), then one 64 B triangle record each, one winding kept.
- **Hypothesis.** Each triangle closes its own volume (OR); boot check.
- **Ours.** `shadow_mesh.c sm_layer`: one triangle per lit triangle, lifted 2 cm (`SM_LAYER_LIFT`, DEPARTURE: our floor is the ray's plane, not exact y = 0), slide capped at 1 / max(facing, `SM_LAYER_STRETCH` 0.5). `level.c sv_emit_layer`: clip per triangle (off screen, before near z), ONE `sv_hdr_last`. Light: OpenCE `shadow_dir` (`CALIBUR_LEANS` 1). WORLD SERIES unchanged (`WS_LEANS` 0, `sm_prisms`), output-identical host check.
- **In play.** Nearest `video_shadow_play_cap` 6 (`CALIBUR_PLAY_CASTERS` until 2026-11-03) unseated characters within `CALIBUR_PLAY_RANGE` 10 wu with a proxy row get the layer; the rest keep FAIRY cones (never both, never neither). Mesh slots 8 on CALIBUR (`ws_heroes_cap`), 4 on WORLD SERIES.
- **Cost.** Modifier triangles a 78-lit caster: 624 -> 78. SH-4 text: level.o +844 B campaign / +776 B MP, shadow_mesh.o -968 B: net -124 / -192 B. BSS -22,343 B (compact `sm_lit_t` slot + one `ws_walk_t` scratch). CPU about 0.17 ms a proxy caster (78 v skin + light); 6 in play about 1 ms worst, estimate.
- **Boot gate.** VERBOSE VOL ms on c10 and d40 crowds; over about 1.5 ms: cut CALIBUR's `video_shadow_play_cap`.

## 2026-11-03 WORLD SERIES leans (F-WS-LEAN; host tested, not booted)

Her call from the leaning sheet (straight / 30 / 45 degrees; Keyes, Johnson, crewman, pilot): `level.c WS_LEANS` 1, the WORLD SERIES prisms along OpenCE's shadow vector (object_lights.c:2392-2413, port objlight.c:173-186, at most 45 degrees from down), as CALIBUR. DEPARTURE from Brooks: World Series 2K2 has no light vector (Render.c Ren_ShadowStrips :412-497 extrudes each triangle straight down the screen); credit kept.
- **Cost.** SH-4 level.o text -28 B, data / bss 0, RAM / VRAM / AICA 0. Lit triangles (bind pose) straight / 30 / 45: Keyes 78 / 81 / 83, Johnson 73 / 83 / 83, crewman 65 / 83 / 83, pilot 83 / 79 / 81: worst +144 modifier triangles a hero (8 a lit triangle), about +9 KB TA a hero, +37 KB for 4 heroes against about 80 KB headroom (HYPOTHESIS: bind-pose counts; boot is the gate). Characters and vehicles alike (ws_capture). Longer prisms on screen: more ISP fill.
- **Boot gate.** VERBOSE VOL ms on c10 and d40, WORLD SERIES, cutscenes with 4 heroes; TA overflow none.

## 2026-11-03 YOKOSUKA: ROCKFORT (LOW) + CALIBUR (F-SHADOW-YOKOSUKA; host tested, not booted)

Her order via the lead. Stored value 15, appended (no HALOCFG step, in no preset; an older image clamps it to 14, WORLD SERIES). Labels ITALIAN -> CHAO, FOGGY HILL -> ROCKFORT the same day; identifiers unchanged.
- **Play.** `video_shadow_play_cap` 3 (CALIBUR 6): the nearest 3 characters with a proxy row get CALIBUR's layer, no soft shade (`video_shadow_soft_actors` 0); the rest FAIRY cones.
- **Cutscenes.** CALIBUR's heroes by range and class get the layer; ROCKFORT (LOW)'s soft columns (`video_shadow_soft` 3) run beside it, `shadow_soft_hero` does not look at the volume.
- **Cost.** SH-4 text: level.o +24 B (campaign and MP), bss +1 B; menu.o +4, menu_draw.o +28, credits_text.o +8. RAM / VRAM / AICA 0 beyond CALIBUR (same modifier list, next load). CPU in play about 3 x 0.17 ms. Cutscenes: CALIBUR's mesh walks plus the soft columns (HYPOTHESIS: the sum of each measured alone; never measured together).
- **Boot gate.** VERBOSE VOL ms and the FOGGY tier on a c10 / d40 cutscene with YOKOSUKA; TA overflow none.

## 2026-11-10 b12 PARITYTEST, hidden Flycast boot by Parity (EVIDENCE, NOT her boot; no percent moves)
HEAP free after load KB (b11 without the offset) / VRAM free at the end of load KB (reserve 448). All maps: SFX NOT loaded 0, Texture upload failed 0, no hitch rows; c10 shows 8 "no AICA room" clips (13 on the old c10 boots).
| map | HEAP free (b11) | VRAM free |
|---|---|---|
| a50_control | 2,118 (2,046) GATE 2,048 MET, +70 KB | 461 |
| a10 | 2,322 (2,250) | 533 |
| a50_hangar | 2,462 (2,390) | 461 |
| a30 | 2,987 (2,915) | 449 |
| c10 | 3,452 (3,380) | 462 |
| c40 | 3,665 (3,593) | 461 |
| Blood Gulch | 7,418 (7,384) | 720 |
| Sidewinder | 6,939 (6,867) | 798 |
| Hang 'Em High | 8,346 (8,274) | 1,149 |
| Midship (hosted arena) | 7,823 (7,751) | 1,258 |
| FIREFIGHT Purgatory | 7,332 (7,260) | 691 |
Every map gained about 72 KB (LEVEL_COLD, 19 never-in-gameplay-frame level.c functions). Load totals ms (b12 vs b11): a50_control 6,987 / 6,988, a30 7,320 / 7,319, c10 6,469 / 6,479, a10 6,139 / 6,096 (+0.7 %), a50_hangar 6,978 / 6,951 (+0.4 %): the cold loaders cost nothing measurable. Not measured: a50_muster (no start point reaches it), the NET link-up row (crossplay runtime off). a30 VRAM is 1 KB over its reserve (unchanged since b10). Her boot is still owed (F-HEAP-DIET gate stays open).

## 2026-11-10 b13 (v0.79 b1, 0b7f670d) PARITYTEST hidden Flycast reads (Parity; evidence, ESTIMATE until her boot; none counts as her boot)
No gate failed. Logs: Parity's scratch logs b79_*.txt (local). VRAM free after load, reserve 448 KB (b12 -> b13): a10 642 (642), a30 449 (449), a50 453 (461), a50_control 449 (461), b30 448 (451, exactly at the reserve, zero margin), b40 450 (451), c10 455 (462), c40 454 (461), d20 453 (458), d40 569 (551), ratrace 1,050.
Heap free after load b12 -> b13: a10 2,690 -> 2,681, a30 2,987 -> 2,959, a50 3,145 -> 3,383, b30 2,089 -> 2,515, b40 1,123 -> 1,861, c10 3,452 -> 3,462, c40 3,665 -> 3,675, d20 3,589 -> 3,463, d40 3,232 -> 3,108, ratrace 8,414. a50_control HEAP after load 2,122 KB (b12 2,118), gate 2,048 KB: met on every map; d20 and d40 are about 125 KB lower than b12 (cause not traced, far above the gate).
UPFAIL 0 and no "Texture upload failed" on all 11 boots; no SFX block NOT loaded; AICA pool 1,915 KB on all (the b10 value); FOOT PLAYER vol mean 255 (b12: 128, #258). The Jackal LOADRAM gain (about -33.5 KB per map) is not isolatable: other b13 changes move the same rows. Crossplay look: the MULTIPLAYER page has the ONLINE SETUP row, FIND MATCH has PC CROSSPLAY OFF/ON, no certificate card; the pins rows are not provable without a VMU setup and a network (her console / BBA boot). Watch for her boot: b30 VRAM exactly at the reserve, the a50 pair about 12 KB lower than b12 (generator / door textures), d20 / d40 heap.

## How to read a LOD boot log (Junior, 2026-11-13, #332)
Enemy tiers (Jackal, grunt, elite, Flood) and the SUPER XFAR mesh (under 24 px, gameplay only) are small on screen: read the serial log by number, not by eye. Checked on her b6 log: a10 SXFAR 1, b30 3, c20 5, 0 refused; every models_x.pak row crc matched its models.pak blob.
- `Character tier pak models_b.pak: N models`: N is at least the enemy types of the map (a10 3, b30 / c20 5). Missing = no Balanced tier.
- `SXFAR rows N loaded (B RAM), s stale, z size, r ram, d nodes, n no-row (pak ok|missing|bad), under 24 px` (#332, Senior 2026-11-13: once a load, always; before it the line was `SXFAR: N character meshes ..., k refused` and only when N or k was above 0): N = enemy types with a models_x.pak row loaded. stale = the row's crc is not the models.pak blob's (rebake); size = over 16 KB; ram = free RAM under the row + 512 KB; nodes = the load failed or the skeleton differs; no-row = a character the bake has no row for (silent before). `SXFAR: off (cutscene|viewer|mode)` = the load asks for none (MULTIPLAYER, cutscene loads, the viewer).
- When the 24 px tier can show (Senior by code, ESTIMATE numbers: FOV 60, focal 554 px, elite radius about 0.6 wu, grunt about 0.4): 24 px is at about 28 wu (84 m) for an elite, 18 wu (55 m) for a grunt. OBJECT DISTANCE hides every enemy that is not fighting past it (49 m = 16 wu on both presets), so the tier shows only on enemies that fight you from past 55-84 m, inside the draw distance and the fog. Per preset: Performance 49 m object distance, draw distance DYNAMIC (STRONG) 30-90 % (#333; was a fixed 30 %): a longer far clip than the old 30 %, so more fighting enemies can reach 55-84 m on open maps (a30, b30, c10, d20) and show it; the new OBJECT DETAIL DYNAMIC (STRONG) adds the Medium tier and FRAME FAR (the far head first), DETAIL DISTANCE 27 m does not touch it. Balanced: 49 m, DYNAMIC 50-90 %: unchanged. A longer OBJECT DISTANCE (73 m and up, by hand) is the only setting that lets non-fighting enemies get small enough.
- `XFAR cross-quads ... SXFAR <n>` (VERBOSE row): meshes drawn so far. Above 0 once a far enemy was on screen.
- `BALANCED NEAR k of n hostile characters` (VERBOSE, 1 per second): k below n = the rest draw their far head.
- Must NOT appear: `Model tier fallback: X -> models.pak`, `RAM LADDER L2: ... enemies load their base tier` (the tier lost to RAM).
- The Chief and hands are the only slimmed characters (`MODEL SLIM: ... low tier only`); an enemy never is.
- Release images log QUIET: the VERBOSE rows need a PARITYTEST image or SERIAL LOG = FULL with stats on VERBOSE. Test a30 / c20 / d20 with a Jackal group at distance.

## 2026-11-14 ELF sizes at staging 1008eae6 vs b7 (Cortana compile check; sh-elf-size, not booted)
Built in a scratch copy of the tree with kos-cc (-m4-single), MP flags as `tools/build-game.ps1` passes for a full image (`MP_CHUPATHINGY=1 DIRECTORY_CONSOLE_SETUP=1`). b7 = the TESTER ELFs of v0.81 b7 (03b776b2); no b7 PARITYTEST ELF was kept, so the PARITYTEST tier has no b7 row.

| ELF | text | data | bss | vs b7 |
|---|---|---|---|---|
| Campaign TESTER | 2,329,224 | 15,776 | 1,774,828 | text +6,048, data 0, bss +1,632 |
| MP crossplay TESTER (full image, clean tree) | 2,869,076 | 17,068 | 1,285,004 | text +5,892, data 0, bss +896 (the b7 ELF itself held 9 PARITYTEST crossplay objects, see below) |
| Campaign PARITYTEST | 2,393,208 | 15,880 | 1,808,684 | no b7 row |
| MP crossplay PARITYTEST | 2,934,108 | 17,200 | 1,319,372 | no b7 row |
| MP default TESTER (no crossplay, no console setup) | 2,731,416 | 17,068 | 1,302,700 | reference only, not shipped |

- Campaign bss +1,632 B: gameplay state +772 and its checkpoint copy +772 (#256), firefight allies +80.
- Crossplay against the default MP ELF (both clean, TESTER): MP_CHUPATHINGY + DIRECTORY_CONSOLE_SETUP text +137,660 B, data 0, bss -17,696 B (console setup moves the 22,972 B probe to the heap).
- Mixed trees (fixed in mk/mp.mk the same day): the 8 `crossplay_*.o` and `xp_route_kos.o` get `-DSERIAL_VERBOSE` but were not on the serial stamp, so a TESTER build after a PARITYTEST one in the same tree kept their verbose copies (+1,064 B text, the XPLIST / XPROUTE rows; the b7 TESTER MP ELF has both strings). `DIRECTORY_CONSOLE_SETUP` was not on the OpenCE stamp either, so flipping it rebuilt only some objects. A size is only comparable from a clean tree or after the fix.
- Offset (ESTIMATE until a LOADRAM / HEAP row of a crossplay match): the native load drops the tag names at its end (`level.c` TAGNAMES after the native load, `asset_tag_names_drop`), 65-72 KB of heap per crossplay map (Blood Gulch 74,028 B, Hang Em High 67,715 B, source comment). It covers the growth since b7 (text +5,892 B, bss +896 B) many times over; it does not cover the whole crossplay code (+137,660 B text, Lead's waiver as POC-only, EXECUTIVEACTIONS). The serial row to read: `TAGNAMES: <KB> KB of tag names freed after the native load`.
- Gotcha: an MP ELF built without `DIRECTORY_CONSOLE_SETUP=1` has 22,972 B more bss (`campaign.c campaign_opening_bsp` keeps its `campaign_snapshot_t probe` static; with console setup the probe is on the heap only for that check). Compare MP sizes only between builds with the same flags.
- Warnings: campaign 10, MP 20 (crossplay adds 4 missing-initializer rows in src/net/directory_*.c), all old kinds; no errors. `level.c` `r->blow[p]` array-bounds (MP) is a false positive: every writer of `game.count` caps it at 8 (mp_game_init, mp_level_seat p < NET_MAX_HUMANS 4, net_roster_take humans + bots <= NET_MAX_PLAYERS, the native roster <= OPENCE_PLAYER_SLOTS 8).

2026-11-20 F-AI-RATE-TIER coded (ESTIMATE, not booted): enemy walk 30 / 20 / 10 Hz by range, drawn interpolated. Basis F-AI-PERF-441 per-actor tick 0.37-0.74 ms (host x300). Expected 2-5 ms of ~75 ms with 2-3 enemies near; boot A/B with AI MOVE HZ TIERS vs 30 pending.

2026-11-27 F-SHADOW-MAP coded (ESTIMATE, not booted): OBJECT SHADOWS value 13 = SH4DOW MAP, 16x16 soft floor mask on the 4 nearest characters. SH-4 build vs base: level.o text +5,120 B, shadow_map.o text +2,652 B, bss -11,969 B (WS_HEROES 8 -> 4), net resident -3,423 B (level.o text +5,766, shadow_map.o +2,780, bss -11,969; the masks are taken at the load since the Parity send back). First attempt inlined the rasteriser into the LEVEL_HOT draw_shadows (text +9,948 B); moving shmap_tri / texture / build / update into shadow_map.c at plain -O2 saved about 4.8 KB of hot text. VRAM 12 x 512 B at the load (6 KB, named in the VRAM LEDGER), AICA 0. Boot: VERBOSE row SHADOW MAP, VRAM LEDGER, no Texture upload failed.

2026-11-27 F-CALIBUR-REMOVE coded (her order; host tests green, not booted): CALIBUR (mesh 3, the flat layer) and YOKOSUKA code removed, WORLD SERIES keeps its prisms. SH-4 text vs the stack before it (sh-elf-size, KOS build): level.o -940 B, shadow_mesh.o -760 B (sm_layer; the uncalled sm_extrude / sm_volume_tris were already gc-sections'd out of the image, deleting them frees 0 B), shadow.o -36 B, menu.o -16 B = -1,752 B; bss -2 B (level.o); data 0. Also one `shadow_setting` definition (the forward declaration before `shmap_load_vram` is the definition now). RAM / VRAM / AICA 0 beyond that.


2026-11-27 F-SHADOW-MAP vehicles / flyers coded (ESTIMATE, not booted): level.o text +3,955 B and bss +628 B over the CALIBUR-removed tree (sh-elf-size; was +6,223 / +1,364 before the trim: `part_view_vertex` shared with ws_part, one compiled 32 B quad header). VRAM at the load, only when the level has the models: near pool 4 x 2 x 2 KB = 16 KB, far pool 2 x 2 x 8 KB = 32 KB (VRAM LEDGER line). CPU not measured: one far-mesh stream per held vehicle slot (3 + 2 at most) in the opaque pass, BSP ray 400 wu cached 1 cm; SHADOW MAP VERBOSE row reports us per 240 frames.

2026-11-27 F-SHADOW-DEAD-LIMBS coded (Lead GO; host tests green, not booted): the unreachable limb-prism and caster-prism volume code removed from level.c (stored 5 / 6 / 7 load as SH4DOW MAP). level.o text -1,092 B, bss -3,648 B (shadow_hero_t lost its node spheres), plus gc-sections drops the uncalled shadow_volume.c sv_caster / sv_limb / sv_prism / sv_clip_near / signed_volume (-3,932 B): -8,672 B resident vs the vehicles tree. The ELF links with --gc-sections (KOS environ_dreamcast.sh), so an uncalled function is not in the image: a deletion only counts when something called it.

2026-12-08 a50 (Truth and Reconciliation) on her console, b45 (fd0708b9, PARITYTEST): 20 to 30 fps, against 6 to 8 fps on the images of a few weeks before (her read, no serial log). b45 carries the store-queue senders for models, world strips, particles and far cards, the skinning kernel, SH4ZAM v0.11 and the gun cuts; the earlier gain from the perf batch (b43 / b44) is in it too, so the share of each change is not separated.
