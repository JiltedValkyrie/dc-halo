# M8 performance plan (approved 2026-10-18)

**Read this before touching perf, render, AI, collision, anim or culling code.** This is the approved plan for the M8 perf gate;
implementation is queued for a separate run (Sonnet Ultracode). It is self-contained: audit evidence with file:line refs is in the
appendix, OpenCE citations are inline, and the user's pre-authorized decisions are recorded below. Rules from [../../AGENTS.md](../../AGENTS.md)
apply throughout: OpenCE (`<OpenCE checkout>`) is authoritative for behavior, SH4ZAM first for math,
build to `out/halo-dce-dev.cdi`, the user boots Demul (never the agent), promote only on the user's word.

## Baseline and goal

- PERF-01 ([docs/archive/campaign/CAMPAIGN_VALIDATION.md](../archive/campaign/CAMPAIGN_VALIDATION.md)): gameplay 16 fps, worst frame 66 ms, GPU 9-14%, CPU~ 100% — CPU-bound, GPU mostly idle.
- M8 gate ([docs/archive/campaign/FULL_GAME_PLAN.md](../archive/campaign/FULL_GAME_PLAN.md) M8): stable 30 fps or a documented measured floor, worst a10 encounters first.
- Three audits (render path, sim/AI, SH4ZAM — the last verified against `build/*.o` disassembly) agree: SH4ZAM is already used
  correctly and heavily (606 refs; no libm trig/sqrt; XMTRX loaded per chunk). The remaining CPU cost is **out-of-line calls in
  per-vertex/per-plane loops, libc memcpy in hot paths, per-vertex `pvr_prim`, no prefetching, cache-thrashing collision sheet
  scans, AI traces OpenCE never performs, no actor dormancy, and culling that is computed then bypassed**.

## User decisions (2026-10-18, pre-authorized)

1. **KOS rebuild with `-DNDEBUG -DDBGLOG_DISABLED`** (uncomment `KallistiOS/environ.sh:132`). KOS-internal asserts and dbglog go
   quiet; the game's own printf/hitch lines compile in the game tree and keep printing. Rebuild KOS, then full game rebuild. This
   touches the user's whole KOS install and was explicitly approved.
2. **Boot A combines the pending W+M4 boot test with the Phase 0 baseline** (one dev image, one boot session).
3. **Phases 1-5 batch into one boot** (Boot B). Fidelity phases keep separate boots so AI feel bisects.

**Boot ladder:** A (W+M4+P0 baseline) → B (P1-P5) → C (P6) → D (P7+P8) → E (P9) → P10 only if gated in.

**Re-rank rule:** Boot A produces the first real bucket numbers. If AI+Physics+Script+Actors ≫ BSP+Models+Anim+Vis, land P6-P8
before P1-P5 (independent trees; swapping order is safe). Re-check after every boot and record the numbers in
[PERF_NOTES.md](../PERF_NOTES.md) (create it at Phase 0).

**Phase classes:** **[N]** behavior-neutral (host tests byte-identical) · **[F]** OpenCE-fidelity (moves the port toward OpenCE;
commit carries the re-verified OCE trace) · **[D]** departure (documented platform reason). Effort S/M/L per phase.

---

## Phase 0 — measurement hardening [N] (S) → Boot A

Goal: one boot that ranks everything later phases attack; stop the profiler polluting its own numbers.

1. New `src/perf_counters.h` (portable, no KOS includes): `perf_counters_t { uint32_t trace_sight, trace_fire, trace_steer,
   trace_pick, trace_move, trace_proj, trace_player, script_preds; }` + `PERF_ADD(f)` (one u32 add, always compiled). Definition
   in gameplay.c so host tests link; level.c reads+resets per frame. Increment sites: gameplay.c `sense()` (~:835, sight),
   `attack()` (~:1038, sight), `fire_line_clear()` (~:953, fire), actor moves (move), projectile updates (proj); ai.c `steer()`
   :329 (steer), `pick_position()` :374 (pick); campaign.c WAIT evaluations (script_preds); level.c player physics (player).
2. collision.c counters: `coll_stat_point_traces`, `coll_stat_sheet_boxtests`, `coll_stat_sheet_facetests` bumped in
   `point_trace` :185 and `trace_sheets` :203/:217; `coll_stats_read_reset()`.
3. level.c culling counters: `prof_portal_overruns` (where `portal_incomplete` is set, :972), `prof_rect_rejected`
   (`chunk_in_view` rect reject :1017), `prof_rect_bypassed` (the `counts[1] > 64 || !screen_rect` bail :1007 — splits the
   mask-limit cost from the near-plane cost), `prof_clip_emit`, `prof_ai_ticks`/`prof_gp_steps`.
4. VERBOSE overlay rows (draw_verbose ~:4107; zero cost when overlay off): `TRACE sight/fire/steer/pick/move/proj/plyr` |
   `COLL pt/boxT/faceT + PRED` | `CULL walks/ovf/rej/byp/clip` | `SIM ai/gp/drop`.
5. Gate `sample_resource_peaks()` (level.c:4901 — mallinfo free-list walk every campaign frame regardless of setting) behind
   `show_stats != 0`; keep the BSP-load samples so VERBOSE PEAK still catches load highs. The snprintf overlay is already
   VERBOSE-only (verified) — document, no change.
6. Update [docs/archive/build/PROFILING.md](../archive/build/PROFILING.md) (new rows, PEAK semantics); create [PERF_NOTES.md](../PERF_NOTES.md) decision log.

Host tests: new `tests/test_perf_counters.py`; extend `tests/test_collision.py` for stats read/reset.
Expected: no fps change (±1); new rows populated; overlay OFF vs SIMPLE fps delta = the mallinfo gating.
Boot A checklist (plus the pending W/M4 items): a10a spawn → long corridor → biggest room → one real firefight; VERBOSE
screenshot each; report FRAME ms, DRAW row, the four new rows, worst ms, hitch lines. This is the baseline for the re-rank rule.

## Phase 1 — render/submit mechanical + KOS flags [N] (M)

Per-vertex BSP path; zero pixel changes. All in src/level.c unless noted.

1. `outcode()` :1126 force-inline; hoist kx/ky/near_z/far into draw_chunk locals; replace the per-vertex `FAR_Z` macro re-eval
   (:59) with a per-frame `frame_far_z` set in `render()`.
2. `pack_color()` :1026 inline and move into the transform loop: parallel `uint32_t xf_argb[]` filled where o[5..7] are written
   (:1214-1244); strip_put reads it; the clip path keeps float rgb for interpolation.
3. **Direct SQ submission**: replace per-vertex `pvr_prim` in strip_end/strip_put (:1137-1160) and the clip emit with
   `pvr_dr_target()` field writes + `pvr_dr_commit()`. Verified safe in this KOS: `pvr_list_begin` sq_locks TA input
   (KOS `pvr_scene.c:198`) and `pvr_dr_init` is a deprecated no-op (`pvr_legacy.h:282-285`). Headers keep `pvr_prim` (one per
   chunk, cold). Precompute per frame: `focal*xsq*rscale`, `focal*rscale`, `320*rscale`, `240*rscale` (today per vertex
   :1152-1153).
4. `SHZ_PREFETCH(&src[i+2])` in both draw_chunk transform loops (:1198, :1214) — `bsp_vertex` is exactly one 32 B cache line,
   read cold every frame.
5. `xf`/`xf_out` `malloc` → `memalign(32)` (:767-768); `shz_dcache_alloc_line(o)` before each full 8-float record write
   (non-detail loop only; the detail path rewrites partial records).
6. `flashlight_sample`/`flashlight_floor`/`flashlight_term` (flashlight.c:13,:45) → `static inline` in flashlight.h (today a
   cross-TU call per vertex, level.c:1233-1236); share d2 via `shz_vec3_magnitude_sqr`; hoist per-chunk invariants (power>0,
   floor_on, additive) into per-chunk specialized loops. Same arithmetic and output — `tests/test_flashlight.py` must pass
   numerically identical; keep float expression shapes (`-ffast-math` is on).
7. Sky: `gsky_draw` (:4796) transforms all sky verts twice per frame → transform once into a frame cache; add outcode trivial
   accept/reject before the unconditional near+4-side clip chain (:4594-4601).
8. KOS rebuild with the approved flags (decision 1), then full game rebuild.
9. Fold-in cleanup: :4931 double literals → `f` suffix; fix wrong comments met en route.

Expected: FP_BSP −30-50%; FP_OTHER down (sky); DRAW transformed/submitted UNCHANGED (the regression check); FP_WAIT may appear
as the CPU stops hiding GPU waits — success, not regression.
Risks: `pvr_dr_target` misuse corrupts the TA stream (garbage frame) — convert the strip path first, commit per path.

## Phase 2 — model/anim/FX/HUD mechanical [N] (M)

1. draw_part 2-bone skinning ping-pong (level.c:2616-2641): keep n0 in XMTRX; build_ctx additionally stores per-node transposed
   rows (3× shz_vec4); a blended vertex computes the n1 image with three FIPR dots (`shz_vec4_dot3`) instead of two full XMTRX
   reloads (~22 instructions each). `memcpy(&w16, vb+22, 2)` :2626 (a real `jsr _memcpy` per skinned vertex, confirmed in the
   .o) → direct uint16_t load.
2. clip_emit fast path in draw_part (:2678-2686): when `(oA|oB|oC)` has no near/guard bits, emit directly (Phase 1 path) instead
   of entering `clip_emit`. `prof_clip_emit` proves the delta.
3. `SHZ_PREFETCH(vb+48)` in the draw_part vertex loop (24 B stride).
4. anim.c: `anim_mat_mul` :208-212 → `shz_xmtrx_load_apply_store_3x4`; per-bone pose-eval memcpys (:245-251, :274-300,
   :321-349, 8-12 B each) → typed loads with an alignment assert at blob load and memcpy fallback; `adata()` stride re-walk per
   call (:233-243) → cache the stride per entry at load.
5. fx.c:164-172: `inv_life = shz_invf_fsrra(life)` at spawn; inline the two cross-TU helpers in fx.h.
6. Streak/tracer fsqrt+fdiv (level.c:3744, :3785, :3814) → `shz_inv_sqrtf`.
7. hud_sensor.c `powf` per blip-slot (:73, :82 — up to ~170 calls/frame) → const table computed at refresh (same powf values).
8. hud_layout.c `fmodf_pos` → `shz_wrapf` (:160); :834 powf; :908 → `shz_fmodf`; fix the wrong "SH4ZAM has no equivalent"
   comments.
9. aim.c: cache powf per zoom level (:60); `shz_divf_fsrra` (:93, :115); `shz_sincosf` (:211). **Never `shz_powf` for
   zoom/FOV/radar** — it is a bit-trick approximation with 5-10% error.
10. `floorf` → `shz_floorf` (level.c:1189, :2613); weapon.c:703 `ceilf` → `shz_ceilf`; gameplay.c:1553-1560 → two
    `shz_sincosf` + `shz_vec3_normalize`.
11. ftrc overflow: level.c:3796 `tick*0.5f` overflows the ftrc conversion after ~3.8 h → wrap like gameplay.c:1552.
12. objcoll.c:127-134: keep float copies of the grid dims (uint→float conversion flips the FPU into double mode under
    `-m4-single`, per trace).

Host tests: aim/fx/hud/anim suites pass unchanged; add equivalence asserts where a formula moved; `tests/test_fp_rigs.py` pins
poses for the 2-bone refactor.
Expected: FP_MODELS + FP_ANIMATION −20-40% in firefights (the first-person rig alone is ~1.75k tris every frame); CULL clip
counter drops hard.

## Phase 3 — collision mechanical [N] (S-M)

1. `dist()` collision.c:97 force-inline — today a 44-byte out-of-line call per BSP plane test (`hull` :140/:160, `point_solid`,
   `coll_point_leaf`, `trace_sheets` inherit); hundreds of calls per 14-point sphere trace. Biggest single collision win.
2. `trace_sheets` :202-237: hoist the swept AABB out of the per-sheet loop; then **sheet bucketing**: a 16×16 XY grid over the
   sheets built at coll_load (per-cell u16 index lists; sheets are static); a trace tests only the cells its swept XY AABB
   covers. Today up to 912 sheets × 80 B = 73 KB scanned per trace against a 16 KB dcache (a10a/b/e/f). Identical hit set (the
   grid is a conservative superset); the COLL boxT counter proves it. A degenerate grid falls back to the linear scan.
3. :214 `/travel` → `shz_divf_fsrra` (positive guard exists); `slide()` :398 sqrtf → `shz_sqrtf`.
4. populate cadence bug (level.c:6973): `(gameplay.tick&7)==0` is tested per frame — below 30 fps ticks advance by 2-3 and skip
   multiples of 8; above, it double-runs. Replace with a `next_populate_tick` while-loop. Exact 8-tick cadence restored.

Host tests: collision suites produce identical traces; a recorded-trace regression set (fraction/normal/material pre/post
grid); grid unit test.
Expected: FP_PHYSICS −25-40%; FP_AI partially (same core); COLL boxT ~10× down; worst-ms down.

## Phase 4 — a10 vertex diet: per-BSP split-depth [N, assets only] (S)

The global lightmap split inflated interior triangle counts 40-70% ([docs/archive/reference/N64_PORT_NOTES.md](../archive/reference/N64_PORT_NOTES.md)).
`tools/assets/convert_bsp.py`: SPLIT_DEPTH global (~:869) → per-BSP table (default 2; a10a..a10g → 1); rebuild the a10 BSP
paks; record the converter "split a→b" deltas. No runtime code.

Host tests: test_maps/test_bsp_cells pass; pin the a10a split ratio at depth 1.
Expected: DRAW transformed + Tris −25-40% on interiors; FP_BSP down proportionally (multiplies with Phase 1). **The user judges
the lightmap look in Boot B** — any BSP that looks worse goes back to depth 2 in the table (per-BSP revertable).

## Phase 5 — culling repairs [N, render-only] (M) → Boot B closes P1-P5

Make computed culling respected on every map. a10 is ≤58 clusters, so the mask fix is the enabler for the 11 later BSPs
(a50_hangar, a50_muster, c10_exterior a-d, c20_2/3, d20_hangar, d20_muster, d40e); the budget/near-plane/adjacency items pay on
a10 now.

1. **DCO2 — kill the 64-cluster mask limit.** 256-bit bitset `uint32_t owner[8]` per chunk (matches the existing
   `vis_bits[8]`/`visible[256]` shapes; worst case 8 word ANDs). The truncation happens at convert time
   (`convert_bsp.py` :835/:899 masks owners to u64) → "DCO2" format: count + 4×u64 per chunk; regenerate all `.dco`. Runtime:
   loader level.c:628-636 → `uint32_t (*chunk_owner)[8]`; `build_chunk_order` :4434 ANDs 8 words (drop `vis64`);
   `chunk_in_view` :1007 drops the `counts[1] > 64` bail; the owner-rect loop iterates set bits via `__builtin_ctz` per word.
2. **Portal adjacency lists** built at BSP load (front/back clusters are known): `portal_walk` :870 loops its cluster's list
   instead of scanning every portal per visited cluster; hoist `shz_xmtrx_load_3x4(&view_mat)` out of the per-portal loop
   (:877) — nothing in the walk clobbers XMTRX.
3. **Budget overrun**: keep the conservative all-on fallback (a stopped walk proves nothing about unexplored rooms; partially
   grown rects can wrongly cull). With adjacency each visit is ~10× cheaper; if Boot A's CULL ovf > 0, raise PORTAL_WALK_MAX
   (:277) until the counter reads 0.
4. **Near-plane rect**: `screen_rect_near_clipped()` — clip the polygon to z=near_z, then project (the exact conservative
   extent of the visible part) instead of today's full-screen pass-through. Portals first (:891 — a straddling portal currently
   passes the parent rect through whole), then chunk boxes (:836-841/:1007 — a near-crossing box currently returns "drawn" and
   bypasses the rect test). Separate commits: the failure mode is missing geometry.
5. Cutscene objects skipping culling: deferred to the Phase 9 optional item (not the M8 gameplay gate).
6. Update [docs/archive/graphics/CULLING.md](../archive/graphics/CULLING.md); wire `.dco` regeneration for all maps into the build scripts.

Host tests: converter DCO2 pack unit test (synthetic 70-cluster set, owners >64 preserved); adjacency builder as a pure
function (list walk reaches the same set as the brute scan).
Expected on a10: FP_VISIBILITY down; CULL ovf → 0; CULL rej up / DRAW chunks slightly down (tighter doorway rects); the mask
fix shows NO a10 delta (the byp counter splits the two bypass causes, so the claim is checkable). The big deltas arrive on
c10/c20/d20 later.

**Boot B checklist**: the 4 spots + stand IN a doorway (near-plane case) + spin in the biggest room + a firefight (P2
anim/tracers) + rub walls/doors/scenery (P3 feel) + judge the a10 lightmap look (P4). Watch for missing geometry (P5). Compare
every bucket vs Boot A; DRAW transformed should drop only from P4's diet; visuals otherwise identical.

## Phase 6 — OpenCE fidelity A: stop paying for traces OpenCE never does [F; one D] (M) → Boot C

One commit per item; re-trace each OCE citation in `<OpenCE checkout>` before coding and record the
trace in the change description (AGENTS.md).

1. **PVS gate before sight traces** [F — OCE `ai/ai.c:2314` rejects AI sight by cluster PVS before any raycast]:
   gameplay_world_t gains a `coarse_vis` callback (NULL = always visible, so host tests are unchanged); level.c implements it
   via the cached actor cluster (actors move every 4th tick) + PVS bits. Call in `sense()` and `attack()` before tracing.
2. **Sight/LOS skips two-sided sheets** [F — OCE sight/aim flags 0xC2AD exclude two-sided surfaces: `physics/collisions.h:75`,
   `ai/ai.c:2334-2335`, `game/aim_assist.c:249`]: collision.c `coll_trace_vision()` = point trace without `trace_sheets`;
   level.c `world_trace_sight()` = that + `devices_trace` (doors still block sight). Wire into sense/attack/pick_position. AI
   seeing through glass/foliage IS OpenCE behavior.
3. **Line of fire = friendly capsules, not a world trace** [F — OCE `ai_test_line_of_fire`, `ai/ai.c:2209-2262`, never traces
   the world]: gameplay.c `fire_line_clear()` ~:953 → capsule tests against same-faction actors between muzzle and target; drop
   the world trace. The 4-tick vis sample (now PVS-gated and sheet-free) keeps doors honest. Note: ai_fire.h:202-205 currently
   world-traces every bursting tick, even before the trigger-delay check — dies with this item.
4. **Steer without per-tick traces** [F — OCE `actor_moving.c:2116-2140` steers with 2D math only]: ai.c `steer()` :326-330
   drops the per-tick corner-cut world trace; waypoints advance on arrive radius; the path cache stays.
   **WP7 note (2026-10-19, docs/PERF_NOTES.md "AI movement (WP7)")**: the zero radius corner-cut ray is gone as planned, and the skip is tested once per new waypoint (phase 6 item 4),
   but with the real body move (`level.c ai_body_trace`), not a ray: a ray that cuts a corner the body then rubs was the user's "runs into walls". Waypoint reach is OpenCE's 0.15.
5. **Encounter tick phasing** [F — OCE `encounters.c:2305-2321` phases encounter processing]: ai.c :701-703 `platoon_tick`
   per-encounter phase `(tick + e) % 15` (same for follow 45 / magic sight). Same cadence per encounter; the spikes spread.
6. **Script WAIT period** [F — OCE `hs/hs_runtime.c:2518,2559`: sleep_until evaluates on a 30-tick default period]:
   `tools/assets/convert_campaign.py` (~:486-502, currently drops the arg) emits the period into the WAIT instruction's spare
   `c` field (campaign.h:129 `{op,a,b,c;value}` — verified free; confirm OCE arg order first); campaign.c :457-458 evaluates
   the predicate only at period boundaries; the timeout via `value` is unchanged. 88 a10 predicates × every frame → about once
   a second each.
7. **Catch-up cap** [D — platform: below ~15 fps the more-ticks→longer-frame spiral costs more than brief slow-motion; the
   30 Hz tick itself is untouched]: GP_MAX_STEPS 4 → 2 (gameplay.c:8) and cap the ai_frame loop (level.c:5956, currently
   uncapped) at the same shared 2, one policy so AI and gameplay never tick different counts. Departure note in docs.

Host tests: LOF ally-capsule-blocks / world-wall-does-not; `coarse_vis` NULL = old behavior, denying stub suppresses sight;
steer waypoint sequence without trace calls; phasing determinism; campaign period emitted + eval cadence + timeout unchanged;
0.2 s dt yields 2 steps + dropped ticks.
Expected: the TRACE row collapses (sight/fire/steer/pick each −80%+); PRED −95%; FP_AI + FP_PHYSICS down hard; worst-ms down.
Boot C: a full a10 encounter — cover, bursts, reactions when seen; sight through glass is EXPECTED (OpenCE); report TRACE/PRED
rows vs baseline.

## Phase 7 — actor dormancy outside the PVS [F] (M)

OCE trace (re-verify at implementation): actors outside the players' PVS go dormant after 60 ticks unless engaged — OCE
`ai/encounters.c:4066-4076`, `ai/actors.c:3978-4034`; dormant actors skip perception/movement/combat — `actors.c:4217`,
`actor_perception.c:6178`; objects outside the PVS are deactivated — `objects/objects.c:4459-4523`. Today all 32 resident
actors run AI + sight + vitality + movement + attack every tick, visible or not (level.c:5960-6010, ai.c:704-723,
gameplay.c:1831-1851) — the biggest OpenCE-backed sim lever.

1. gameplay.h: GP_ACTOR_DORMANT flag + dormant_ticks. Tick loop: an actor whose cluster is outside the player PVS
   (`coarse_vis` family, cached cluster) and not engaged (no target, no recent damage, no command list) accumulates
   dormant_ticks; at 60 → dormant: skip sense / track_sight / move_actor / attack. Confirm at OCE `actors.c:4217` exactly which
   subsystems keep ticking while dormant (vitality? shields?) and keep that set.
2. Wake: PVS re-entry (cheap cluster test per tick), damage (same tick), command-list activity (ai.c cl_tick), squad engaged
   (any member fighting wakes the squad — OCE `encounters.c:4066-4076` scope).
3. ai.c `ai_update` skips dormant actors' squad_tick/steer. `populate_actors` unchanged (residency is a different axis).
4. VERBOSE SIM row gains `dorm N` (live visibility that it works).

Host tests: out-of-PVS 60 ticks stops sensing/moving; damage wakes the same tick; PVS re-entry wakes; NULL `coarse_vis` =
never dormant (the existing suite passes byte-identical).
Expected: FP_AI + FP_PHYSICS −30-60% when other encounters exist unseen (a10 has 39 encounters); TRACE move/sight down;
actor-heavy hitches shrink.

## Phase 8 — firing-position search, OCE style [F] (M) → Boot D closes P7+P8

OCE trace: ~1 actor timesliced per tick — OCE `ai/actors.c:1381-1419`; candidates scored cheaply, sorted, raycast best-first
with early exit — OCE `ai/actor_firing_position.c:2362-2424`. Today: one world trace per candidate (up to 195 per encounter,
median 48) and the whole encounter re-picks on the same tick (ai.c:346-398) — a burst-hitch source.

1. Per-encounter round-robin cursor: at most one actor per encounter runs pick_position per tick.
2. pick_position: score all candidates WITHOUT traces (distance + claimed + mask, as now minus the trace); sort
   (chunk_key_cmp pattern); raycast (`trace_sight` from Phase 6) best-first, first clear wins, early exit. Cap raycasts per
   pick (~4) [D — Dreamcast budget; document it].
3. Stagger reselect: `(engaged ? 90 : 240) + (a->id & 7)` so the timers never re-align.

Host tests: deterministic pick order with a stubbed trace; one actor per encounter per tick; early-exit trace-count assert.
Expected: TRACE pick ≈0 steady-state, bounded on reselect ticks; hitch lines stop naming AI.
Boot D (with P7): approach encounters cold — enemies in sensible positions when first seen, engage normally (no statues, no
teleport catch-up); in the firefight enemies still spread, flank, fall back (selection QUALITY is the check); clear a room,
leave, return — state sane.

## Phase 9 — pose/skin once; the TR pass reuses the OP pass [N] (M) → Boot E

1. Frame arena (static buffers, no malloc): the OP pass stores, per drawn placement, its skin matrices
   (anim_mat_t[ANIM_MAX_NODES], posed-placement cap + re-pose fallback), impostor choice and order entry. `draw_models`
   (translucent) reuses it: no second placement loop, no second cluster/rect/frustum, no second qsort (:3119), no re-posing
   (:3192-3200) — walk the OP list and draw only translucent parts/shaders. Placements culled in OP for opacity reasons must
   still be RECORDED so translucent-only placements draw.
2. Viewmodel `rig_skin`/`build_ctx` once per frame; both passes read it (:3660-3666).
3. Doors posed once (:2293 vs :3193 — same arena).
4. Optional same-boot item (user call): cutscene placements get a frustum cull by animated node-0 position with a 2× radius
   margin, movie_star exempt (:3083-3108); cite the OCE animated-bounds visibility function in the change note.
5. Deliberately NOT here: detail-pass transform reuse — a10 has no detail layers; it goes with the outdoor-map milestone
   (a30/b30/c10/c20/d20 carry 50-250 layers).

Host tests: none reachable (DC-only file); per-item commits; boot-validated.
Expected: FP_MODELS −25-45%; FP_ANIMATION roughly halves in actor-heavy views.
Boot E: a firefight with corpses + translucent shaders (shields, plasma) + the viewmodel correct in both lists; a cutscene if
the optional item landed.

## Phase 10 — model strips + node-pair-sorted vertices, DCMD v4 [N] (L, **gated**)

Amended 2026-10-21 (CE fidelity plan Phase C): DCMD **version 3** is taken by the texture animation records (`tools/assets/texanim.py`
extend_dcmd: a 128 B header, `@96` texanim offset / `@100` count, only for models with an animated shader; every other blob stays v2). This
phase's strip format becomes **version 4**, read on top of the v3 header (128 B, texanim section kept); "v3" below means that v4.

Run only if FP_MODELS is still a top-3 bucket after Boot E. Models submit triangle lists today (3 verts/tri,
level.c:2677-2686) with source-order matrix churn; the BSP already proves the strip path.

1. `tools/assets/convert_models.py`: stripify per part (reuse the convert_bsp stripper); partition vertices into (n0,n1) runs
   (single-bone runs keep one XMTRX load; 2-bone verts cluster by node pair); per-run node-pair headers; DCMD version 2 → 3
   (:428 header, :471 cache check); rebuild models.pak (converter is deterministic; map editor pak too). Single format, full
   regen, no dual-version loader.
2. level.c loader accepts v3; draw_part does a per-run matrix load and strip submission via the Phase 1 dr_target path (3.0 →
   ~1.2-1.5 verts/tri); the clip_emit fallback stays for guard-band strips.

Host tests: `tests/test_custom_models.py`, `test_fp_rigs.py`, `test_held_weapons.py`, `test_model_detail.py` on v3; converter
round-trip (triangle set identical after stripping, winding preserved per `orient()`).
Expected: DRAW submitted (model share) −~50%; FP_MODELS −20-35%; list-full events down in heavy scenes.
Boot: every weapon viewmodel, each actor species, corpses, machines — mesh integrity is the risk. Largest blast radius in the
plan — last and gated.

---

## Deliberately NOT doing (and why)

- **Punch-through list migration** — GPU is 9-14% busy; autosort cost is GPU-side, not the bottleneck.
- **RTT reduced-res world** — tried 2026-10-16, measured slower on hardware, removed ([docs/archive/build/PROFILING.md](../archive/build/PROFILING.md)); stays dead.
- **KOS LTO** — dr_target removes the cross-TU pvr_prim hot path; whole-OS LTO is miscompile risk for scraps.
- **Vertex DMA** — KOS-side rework; direct SQ writes already remove the staging copy; GPU idle.
  (Double-buffered vertex buffers were listed here as "needs VRAM"; wrong: KOS allocates both banks anyway, `pvr_buffers.c:249-310`.
  Enabled 2026-10-19 at no VRAM cost, see PERF_NOTES.md Boot B wait row.)
- **Moving the CPU backface cull to the PVR** — the PVR culls only after the vertex spends TA budget; the CPU cull stays.
- **15 Hz sim or halo-64-style far-actor update skip** — OpenCE 30 Hz fidelity; dormancy (Phase 7) is the OpenCE-correct version.
  (WP7, 2026-10-19: actors also move at the full 30 Hz now, `GP_MOVE_GROUPS` 4 -> 1; the 7.5 Hz hops were the "jerky running". Cost in PERF_NOTES.)
- **shz_powf for zoom/FOV/radar** — bit-trick approximation, 5-10% error.
- **Sprite world→view via XMTRX** (level.c:3236/3725/3841) — would make sprites inherit camera shake (possibly closer to
  OpenCE but visible); parked pending an OpenCE render trace; not a perf need.
- **A*/nav rework, particle pool, projectile trace budget, object XY grid, spawn-id-indexed records** — the audits rate these
  fine as-is (revisit the last only if FP_ACTORS matters in Boot A).

## Workflow and verification

- Every phase: host tests green (`python -m unittest discover tests` plus the phase's named additions) before
  `make CDI_OUT=out/halo-dce-dev.cdi`. Never touch `out/halo-dce.cdi`. The user boots Demul per checklist; never promote
  without the user's word (AGENTS.md).
- [F]/[D] commits carry the re-verified OpenCE trace or the platform-constraint note (AGENTS.md).
- Docs per phase: [docs/archive/build/PROFILING.md](../archive/build/PROFILING.md) (P0), [docs/archive/graphics/CULLING.md](../archive/graphics/CULLING.md) (P5), [docs/archive/reference/N64_PORT_NOTES.md](../archive/reference/N64_PORT_NOTES.md) (P4), and the running
  [PERF_NOTES.md](../PERF_NOTES.md) decision log (the user's reported numbers, what moved, what did not).
- Small commits inside a phase so a bad boot bisects without a second boot where possible.
- Success criterion per boot is stated in each phase ("Expected"); regression criterion for [N] phases: DRAW submitted and
  visuals identical.

## Critical files

`src/level.c` (render loop, submit, visibility, culling, frame orchestration) · `src/collision.c` (trace core, sheets, vision
trace) · `src/gameplay.c` (sense/attack/LOF/move, dormancy, catch-up) · `src/ai.c` (steer, pick_position, phasing) ·
`src/anim.c` (pose eval) · `src/flashlight.c/.h` · `src/campaign.c` + `src/campaign.h` (WAIT period) · `src/fx.c`,
`src/hud_sensor.c`, `src/hud_layout.c`, `src/aim.c`, `src/objcoll.c` · `tools/assets/convert_bsp.py` (DCO2, split-depth table) ·
`tools/assets/convert_campaign.py` (WAIT period) · `tools/assets/convert_models.py` (P10) · `KallistiOS/environ.sh`
(NDEBUG+DBGLOG_DISABLED, user-approved) · new `src/perf_counters.h`, new `docs/PERF_NOTES.md`.

---

# Appendix — audit evidence (2026-10-18, file:line)

## Render path audit

Asset shape: a10 BSPs 635-986 chunks, 67k-108k verts; ~1.9 verts sent per triangle (short strips, ~2.2 tris/strip); the
first-person rig is ~1.75k tris every frame; 11 BSPs have more than 64 clusters.

1. **BSP vertex loop** (level.c:1209-1245): per vertex, three out-of-line flashlight calls (flashlight.c; `flashlight_floor`
   contains a divide), the FAR_Z macro re-evaluated (:59, :1126), baked ARGB unpacked to floats × brightness every frame, ~15
   forced reloads per vertex (the uint8 store + extern calls defeat register allocation).
2. **Per-vertex submit**: every 32 B vertex goes through `pvr_prim` = out-of-line call + KOS debug checks (KOS built without
   `-DNDEBUG`) + `sq_fast_cpy` staged copy. `pvr_dr_target`/`pvr_dr_commit` unused. `pack_color` per send (:1026). No vertex
   DMA, single vertex buffer, autosort on, OP+TR lists only (no punch-through).
3. **Model path** (:2616-2686): CPU skinning per vertex per frame; triangle lists (3 verts sent per tri); every model triangle
   goes through `clip_emit` even when outcodes show no clipping; 2-bone vertices reload both matrices each time; per-triangle
   index bounds checks.
4. **Double model pass**: `draw_models` runs in OP and TR; the TR pass redoes the placement loop, cluster/rect/frustum tests
   and qsort (:3119) and re-poses translucent-shader placements (:3192-3200); the viewmodel is skinned in both passes
   (:3660-3666).
5. **Sky**: `gsky_draw` transforms all sky vertices twice per frame (:4796); every sky triangle goes through near + 4 side
   clips unconditionally with no trivial accept (:4594-4601); the a10 star sphere draws whenever the camera's cluster has a
   sky. All booked in FP_OTHER.
6. **Visibility**: `portal_walk` scans every portal per visited cluster and reloads XMTRX per portal (:870-877);
   `build_chunk_order` loops all chunks every frame (:4430); `chunk_in_view` transforms 8 box corners per chunk; qsort with a
   callback.
7. **Detail pass** (:3910-3953): layer 0 fully re-transforms near chunks (including an fsqrt fade); only layer 1 reuses `xf`.
   a10 has no detail layers; a30/b30/c10/c20/d20 carry 50-250.
8. `xf` is malloc'd 8-byte aligned (:767) — 32 B records straddle cache lines; no prefetch anywhere in src.
9. `mallinfo` + `pvr_mem_available` run every campaign frame regardless of the debug setting (:4901).

Culling computed but bypassed: more than 64 clusters skips the rect test entirely (:1007) with `chunk_owner` a u64 mask (:264)
and `build_chunk_order` falling back to home-cluster-only (:4434) — 11 BSPs affected; a portal-walk budget overrun (4096
visits / depth 16) silently disables rectangle rejection for chunks AND objects that frame (:972-976), uncounted; a
near-plane-crossing box or portal returns a full-screen rect (:840); cutscene objects skip range/cluster/rect culling
(:3083-3108) and are always posed.

## Sim audit

a10 data: 233 spawns, 39 encounters, 2381 firing positions (up to 195/encounter, median 48); collision BSPs 13-20k nodes,
148-912 two-sided "sheets" at 80 B (235-375 KB vs the 16 KB dcache); 72 script tracks, 1883 predicates.

1. **Collision core** (collision.c): radius sweeps descend the BSP at 14 points (:194, :264-299); every trace — rays included —
   linearly scans ALL sheets (`trace_sheets` :202-237), up to 73 KB per call; `world_trace` adds a linear door-box walk
   (devices.c:279-334) and two timer reads (level.c:5302-5314). OCE cuts: sight/aim LOS ignore two-sided surfaces (OCE
   `physics/collisions.h:75` flags 0xC2AD, `ai/ai.c:2334-2335`, `game/aim_assist.c:249`); OCE rejects AI sight by cluster PVS
   before any raycast (`ai/ai.c:2314`) — the port already has PVS and per-actor clusters (level.c:261, :606, :2165).
2. **No dormancy**: the 32 resident actors (nearest by 3D distance) run everything every tick (level.c:5960-6010,
   ai.c:704-723, gameplay.c:1831-1851). OCE dormancy: `ai/encounters.c:4066-4076`, `ai/actors.c:3978-4034`, `:4217`,
   `ai/actor_perception.c:6178`, `objects/objects.c:4459-4523`.
3. **Actor movement**: 8 actors move per tick × ≥3 sphere sweeps each (≈42 BSP descents + 3 sheet scans + 2 door scans); a
   blocked actor costs 3-6×; moving corpses go through `actor_move` every frame (level.c:5714).
4. **AI traces**: line-of-fire world-traces every bursting tick (ai_fire.h:202-205) vs OCE capsules-only
   (`ai/ai.c:2209-2262`); `pick_position` does one world trace per candidate with the whole encounter reselecting on the same
   tick (ai.c:346-398) vs OCE timeslicing + best-first (`ai/actors.c:1381-1419`, `ai/actor_firing_position.c:2362-2424`);
   `steer` traces every tick while actors move every 4th (ai.c:326-330) vs OCE 2D math (`ai/actor_moving.c:2116-2140`);
   `platoon_tick` updates all encounters on the same tick every 15 (ai.c:673-701) vs OCE phasing (`ai/encounters.c:2305-2321`).
5. **Script WAITs are polled every render frame** (campaign.c:445-489); 88 a10 predicates scan all 233 spawns. OCE
   `sleep_until` evaluates on a 30-tick default period (`hs/hs_runtime.c:2518`, `:2559`); the converter drops the period arg
   (convert_campaign.py:499-502); the WAIT instruction's `c` field is free (campaign.h:129).
6. **Pose per render pass**: recomputed in OP and TR (:3192-3200); FP arms twice (:3660-3666); doors twice (:2293, :3193);
   `anim_orient_base` re-walks every node to compute the frame stride on each call (anim.c:233-243).
7. **Residency spikes**: `populate_actors` costs alive×records + qsort every 8 ticks (level.c:5962-6009); the `tick&7` check
   is per-frame (:6973) and double-runs or skips off 30 fps.
8. **Catch-up spiral**: frame dt capped at 0.1 s; the AI loop is uncapped (dt-capped to 3, level.c:5956) and gameplay runs up
   to 4 (gameplay.c:8) — below 30 fps, sim cost per frame grows 2-3×, lowering the frame rate further.

Rated fine as-is: particles (pool of 128), projectiles (≤16 traces/tick, budgeted), A* (cached, ≤67 portals),
ambient/aivox/footstep (event-driven or budgeted), object collision (XY grid broadphase, no O(n²)), no per-frame malloc in sim.

## SH4ZAM audit (verified against build/*.o disassembly)

SH4ZAM already in heavy use (606 refs, 27 files); no libm trig/sqrt calls remain; `-O2 -ffast-math -ffp-contract=fast -mfsrra
-mfsca` active; XMTRX stays loaded per BSP chunk. The remaining costs are call overhead and memory behavior, not missing libm
swaps:

- Tier 1 (per vertex / per BSP node): `dist()` not inlined (collision.c:97, a 44-byte function called per plane test);
  `outcode()`/`pack_color()` out-of-line per vertex (level.c:1126, :1026 — confirmed calls in the disassembly); per-vertex
  `pvr_prim` → `sq_fast_cpy` (two calls + a redundant 32 B copy); no prefetch (`bsp_vertex` is exactly one 32 B line); `xf`
  8-byte aligned; 2-bone XMTRX ping-pong plus a real `jsr _memcpy` per skinned vertex (level.c:2626, confirmed at .o offset
  0x49c); flashlight cross-TU calls per vertex.
- Tier 2: `anim_mat_mul` → `shz_xmtrx_load_apply_store_3x4`; per-bone memcpys in pose eval (anim.c:245-251, :274-300,
  :321-349); fx.c two fdivs + two cross-TU calls per particle (:164-172); streak/tracer fsqrt+fdiv (level.c:3744, :3785,
  :3814); hud_sensor powf up to ~170 calls/frame (:73, :82); floorf in the detail path (level.c:1189, :2613).
- Tier 3: aim.c powf/div/sincos (:60, :93, :115, :211); hud_layout wrapf/fmodf/powf (:160, :834, :908 — comments claiming "no
  SH4ZAM equivalent" are wrong); collision.c :214 fdiv, :207 swept-box hoist, :398 sqrtf; objcoll.c uint→float double-mode
  flips (:127-134); level.c:3796 ftrc overflow after ~3.8 h; :4931 double literals.
- Caveats: `shz_powf` is a bit-trick with 5-10% error — cosmetic curves only, never zoom/FOV/radar; `-m4-single` means real
  64-bit doubles (FPU mode switches in render_world/campaign/objcoll/impostor_uv); KOS NDEBUG and LTO are both off
  (environ.sh:132, :151 — NDEBUG+DBGLOG_DISABLED now user-approved, LTO stays off).
- Key API for the fixes: `shz_xmtrx_load_apply_store_3x4`, `shz_xmtrx_transform_point3` (no array helper — load once, loop),
  `shz_xmtrx_init_zero`+`shz_xmtrx_blend`, `shz_sincosf`, `shz_inv_sqrtf(_fsrra)`, `shz_divf_fsrra`, `shz_dot6f/8f`,
  `shz_vec3/4_dot*`, `SHZ_PREFETCH`, `shz_dcache_alloc_line`, `shz_sq_memcpy32_1`, `shz_memcpy32/64/128`,
  `shz_floorf/ceilf/roundf/wrapf/fmodf`.
