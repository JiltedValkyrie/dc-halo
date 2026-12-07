# On-screen profiling

Press START during gameplay to open PAUSED. Set DEBUG INFO to SIMPLE, VERBOSE, ASSETS (the per model list below), FOGGY or KOS (the KOS panel below), then
RESUME GAME (or B). Pause/resume keeps the loaded level, models, textures and sound resources
resident; simulation does not advance while the menu is open. The setting also applies to
subsequent cutscenes, is in SETTINGS too, and is saved with the settings on the VMU. SETTINGS /
MAIN MENU opens the regular Halo menu; B there returns to PAUSED. Restart checkpoint
and quit to title remain explicit pause actions. The hidden fly-mode stats shortcut
also cycles this overlay (OFF, SIMPLE, VERBOSE, ASSETS, FOGGY, KOS).

The overlay uses Halo's small UI font at native resolution, including when the
world renders at reduced resolution. It sits below the gameplay objective or in
the top cutscene letterbox.

- CPU~: estimated main-loop occupancy, frame wall time minus explicit PVR waits,
  divided by frame wall time. Includes simulation, submission and other work; this
  is not a hardware CPU utilization counter. Other blocking I/O is included.
- GPU: completed PowerVR rendering time divided by frame wall time. Reduced-resolution
  rendering includes the world RTT pass plus the final screen pass (pipelined, see the
  RTT section at the end). CPU and GPU
  overlap, so their percentages do not sum to 100. Timings show the preceding sample;
  unavailable/initial samples show dashes and percentages clamp to 0-100.
- RAM: used fraction of hardware system RAM, including code/static storage, heap
  allocations and reserved kernel stack. Free heap blocks and untouched heap space
  count as free. Allocator fragmentation can still prevent a large allocation.
- VRAM: used fraction of 8 MiB, including framebuffers, PVR buffers and textures.
- VERBOSE PEAK: highest sampled RAM and VRAM use in KiB since the campaign began,
  including samples after each BSP load and each rendered frame. Tracked AICA
  is resident SFX bytes plus two stream buffers (64 KiB while dialogue is live);
  it excludes the KOS sound driver and allocator overhead. These are runtime
  high-water readings, not the asset-only staging estimate. Loading allocations
  that are freed before the next sample may exceed the displayed peak.
- Tris: submitted world, model and particle triangles for the current frame.
- Cutscenes: scene title and one-based scene number out of three; zero-based frame
  number from elapsed source timeline seconds at 30 fps, independent of render FPS.

VMU TRIS and VERT count submitted world, model and particle triangles and vertices.
Vertices count strip sharing and particle quads directly. HUD and backdrop geometry
are excluded from these geometry counters.

SETTINGS / VMU SCREENS picks what VMU 1 and VMU 2 show while a level plays
(two VMUs since F-VMU-LOADOUT, her 2026-11-03; an LCD past them is dark in a level).
VMU 1 is the first LCD in Maple enumeration (port A first); LEFT/RIGHT or A cycles
a VMU's screen. Each VMU picks any offered screen on its own; the same screen may
show on both. Saved with the settings. The test screens (TRIS / VERTS, POSITION,
FRAME TIME) are offered only with menu_dev_image (the title debug code); a saved
one shows the VMU's default otherwise. The Halo logo is on every LCD at the title,
while loading and at INSERT DISC. Screens:

- LOADOUT (VMU 1 default): the guns and grenades (docs/archive/ui/VMU_LOADOUT.md,
  src/vmu_loadout.h), sampled every 250 ms, written only when it changed.
- CORTANA (VMU 2 default): chibi Cortana on the LCD, hand-pixelled in the solid
  Soulcalibur VMU look (her 11-05 ask). She stands and sways her hips (every 0.8 s),
  and every 2 to 6 seconds does something: a blink about 2 times in 3, otherwise a
  smile, two double knocks on the glass, a wave, a spin on the spot with a bounce after
  it (18 frames, 3,456 B), or a walk up to the glass (a step, her face fills the screen, a wink, back).
  Drawn about ten times a second, written to the LCD only when her picture changes.

- FPS COUNTER: `HALO: DCE`, `-FPS-`, then the frame rate in large digits.
- HALO LOGO: title, loading and INSERT DISC only (not offered in the list).
- TRIS / VERTS (test): title, TRIS, VERT, then RAM/VRAM percentages
  from the same `sys_usage` sampler as the screen overlay.
- POSITION (test): four rows `X-0.0`, `Y-0.0`, `Z-0.0`, `R0.0` (minus
  only for negative values). XYZ are camera coordinates rounded to one decimal;
  R is yaw in degrees, wrapped to 0–359.9.
- FRAME TIME (test): mean frame ms, worst frame ms, CPU and GPU busy % (the SIMPLE
  overlay's numbers) and the level's peak triangles.

Updates remain twice per second; a fifth or later LCD shows the logo.
No log files written. A frame over 100 ms prints a `Hitch #n` line with its buckets of 1 ms or more
to the console (first 40 hitches only).

Source: OpenCE `source/render/render_debug.c`, `render_debug` calls
`render_debug_camera`, which displays `render.camera.position` for diagnosis.
VMU layout is a Dreamcast diagnostic adaptation for memory/culling investigation;
simulation unchanged. SH4ZAM `SHZ_RAD_TO_DEG` and `shz_fmodf` handle yaw conversion.

Check a10a, a10f and a10g at spawn, in a long corridor, and in the biggest room.
Emulator host CPU usage is not Dreamcast CPU load; compare on hardware when possible.

## VERBOSE perf overlay (2026-10-25): the new VERBOSE

DEBUG INFO VERBOSE opens on a profiler panel instead of the long text rows (shape taken from the in-game profiler of a Dreamcast game developer, cypressru: a phase table, share of frame bars,
a frame time graph, tabs). Diagnostic only, no gameplay change: it reads `frame_profile.h`'s exclusive buckets and `perf_window.h`'s rolling windows. Code: `level.c perf_*` (data and drawing),
`src/perf_window.h` (rings, percentiles, budget classes), `src/perf_layout.h` (regions and the phase table); host test `tests/perf_window_test.c`.

- Views (tab strip along the bottom): **Frame** (default), **BSP** (below), **Pie**, **Memory**, **Report**. Hold LT + RT, press X for the next, Y to freeze or resume the numbers (the windows stop and the text stops
  being rebuilt, FROZEN shows in the FPS line). While LT + RT are held the gameplay loop drops the frame's input. There is no Functions, Hotspots or Experiments view: the port has no sampling profiler
  or experiment switches to feed them, and a tab with no data would be invented.
- **Frame**: FPS and frame ms, p95 / max / min over the last 120 frames; the long window (480 to 600 frames, five blocks of 120: the oldest block is dropped whole, the line says how many frames it
  holds); a row per phase with avg over 120, avg over the long window, p95, max (coloured from 33 ms) and a share of frame bar (share = avg 120 over the frame's avg 120); the Frame row; "overlay N ms
  (excluded)"; a graph of the last 240 frames (2 px a frame, newest right) with guides at 16.7 / 33.3 / 66.7 ms (60, 30, 15 fps), bars green / yellow / orange / red by the budget they fit.
- Phases (ours, each sums frame_profile jobs, exclusive so the rows add up to the frame): Audio, Input (controls_dc_poll + controls_eval), AI + gameplay (ai_frame, gameplay_update, carrier burst),
  Script + actors (campaign / firefight / cinematic scripts, populate and sync of actors), Collision + physics (player move, devices, vehicles, actor settle, and every actor step, AI body probe,
  body slide and world / sight trace, which switch to it from inside AI + gameplay: the PHYSDIAG line below splits it), Animation + skin (every pose_*,
  viewmodel_update), Texture upload, Pre-draw (cull) (set_camera, compute_visibility, chunk order: everything in render_world before the first wait), World draw (BSP: the chunk loop of draw_list),
  Detail passes (lightmap layer, scenery and BSP detail, reflections, self illumination, planar fog), Model draw (first person rig, draw_models opaque and translucent), Particles + FX (fx_update,
  draw_fx, projectiles, decals, weapon effects, attachments), Shadows (draw_shadows, draw_shadow_volumes: were inside FX), HUD / UI build (hud_game and the frame's HUD calls), PVR submit
  (pvr_scene_begin / finish), PVR wait (pvr_wait_ready and the list begin waits), Vblank wait (frame_pace_wait: the idle out to the FRAME RATE cap; before 2026-10-25 it sat in Other), Update (rest)
  and Other (what no job claims). The overlay's own build and draw is the FP_OVERLAY bucket, left out of all of them.
- The overlay's cost: CPU only, measured (the note), about 100 text calls and 300 rects, text rebuilt twice a second with integer formatting. Its PVR render cost (a translucent panel over the
  screen, about 1000 quads) is NOT in the note: it lands in the GPU row. With the overlay off the only cost is the extra timer reads of the new jobs (about a dozen a frame, a few microseconds). That counted only the jobs added then: the whole profiler is 173 timer_us_gettime64 call lines (147 in level.c), ESTIMATE 60 to 120 timed jobs a frame, nothing measured on hardware (F-PERF-MARKS).
- **Memory** shows RAM / texture pool / TA vertex buffer / AICA used, free and peak, and the TEX rows. LOADRAM, STUCK and GRENADE LOST stay serial log lines. **Report** is the old VERBOSE
  rows, unchanged (FRAME, DRAW, TRACE, COLL, CULL, SIM with MOVE bip|old, FXSPLIT, MODSPLIT, PARTS, HUDSPLIT, CHARS, SKY, POS, SCRIPT, ACTORS, CARDS, VEHICLES, TEX / VRAM, VIS, HOT, POSE, audio
  rows, WATER, TYRE; in cutscenes SYNC, CAM, NEAR, CARDS), with the new Input / Shadow / Vblank buckets added to the ms rows.

## VERBOSE: the BSP view (2026-10-26)

What a slow frame spent, so a slow a30_a / d20 frame points at one cause. The second VERBOSE tab. Diagnostic only, no gameplay change; code: `src/bsp_spike.h` (pure, host test
`tests/bsp_spike_test.c`), `level.c bsd_*` (the counters), `draw_chunk` (a timing wrapper round `draw_chunk_body`).

- The World draw (BSP) phase (FP_BSP: `draw_list`'s chunk loop, both lists) in four parts: **transform + light** (`draw_chunk_body`'s vertex work up to the strips), **submit to TA** (its
  strips and triangles), **detail store** (`detail_store`: the copy into the detail pool and its malloc), **rest** (the phase minus those three: headers, texture lookups, glass).
- **AVERAGE** over the frames since the text was last built (half a second): the frame and the BSP parts.
- **SLOWEST frame of those**, and **LAST SLOW** frame (50 ms or more, or the frame of a `CAMDIAG SLOW` serial line: a frame past 200 ms after one under 60 ms), each with:
  its **cause** (the largest of the four BSP parts and every other phase whole; the Vblank wait is idle, never a cause), the BSP parts, cull / detail passes / models / upload / PVR wait
  ms, chunks drawn, vertices transformed and sent, list-full hits, texture uploads (and failures), shadow packs built, and the detail store: chunks stored, pool held or none, malloc tries,
  retries the alloc guard held back, failures so far, and the free heap (one `mallinfo`, read only for a frame that is kept). The last slow frame stays until the next one or the end of the
  level; the count of slow frames and of CAMDIAG crossings since the level began is on its line.
- **DETAIL store failed N (pool held / none)**: the a008d35 row, also on Report.
- Cost: the timers run only while this tab is shown (not frozen, not paused): two timer reads a chunk and two a detail store, inside the BSP phase it measures. On every other tab and value
  nothing is timed; the integer counts (stores, tries, packs) are a few increments a frame.

## PHYSDIAG: the Collision + physics phase by caller (2026-10-29)

A serial line every 120 frames at DEBUG INFO VERBOSE or higher (or an image built with `-DCAMDIAG=1`), next to the `CAMDIAG tick` lines. Diagnostic only, no gameplay change; code:
`src/phys_split.h` (exclusive parts like frame_profile.h, host test `tests/phys_split_test.c`), `level.c physdiag_frame` and the `PHYS_JOB` / `PHYS_ENTER` sites.

    PHYSDIAG map <id> cinema <0|1> frames 120 ms/frame <T>: plyr <ms>/<n> dev <ms>/<n> veh <ms>/<n> settle <ms>/<n> walk <ms>/<n> move <ms>/<n> probe <ms>/<n> corpse <ms>/<n> trace <ms>/<n> sight <ms>/<n>

- Each part is `ms per frame / entries per frame`, averaged over the 120 frames; `ms/frame` is their sum (the Collision + physics row of the Frame tab, give or take the timer reads).
  A trace made inside a mover step counts once, under the trace (nested parts suspend their caller).
  `<n>` counts every entry into the part from another one, and the return into a caller after a nested part is an entry too: a walk step with two traces inside it
  counts 3 walk and 2 trace entries. So a caller's `n` is its calls plus the nested parts it ran, not its calls alone.
- Parts: **plyr** the player's body (mover step, fallback slide, fall trace); **dev** devices_update; **veh** vehicles_frame (physics, vehicle AI, riders, guns, run-over); **settle** the
  gravity ticks of airborne actors that did not walk; **walk** an actor's walking step on the OpenCE mover (actor_move_slot); **move** the stateless move (actor_move); **probe** the AI's body
  probes (ai_body_trace_for: the corner skip of a new waypoint, a firing position's reach, the stuck detour; up to 72 mover calls each); **corpse** a body's root motion slide; **trace**
  world_trace / _n / _m (projectiles, shots, melee, explosions, pickups); **sight** the AI line of sight after the PVS gate.
- Read with the Report rows TRACE (call counts) and SIM ... MOVE (mover steps, probes, mover microseconds).
- Cost: two timer reads per site that already had them; none added to a frame without physics. The window restarts with each level or cutscene.

## DEBUG INFO KOS: the KOS panel (2026-10-25, its own value 2026-10-26)

DEBUG INFO KOS (the value after FOGGY; it was VERBOSE for one build, her order 2026-10-26 gave VERBOSE back and kept this as its own value) opens the same panel as VERBOSE
with three views (shape taken from the in-game profiler of a Dreamcast game developer, cypressru: a donut of the frame's phases, a phase table, tabs). Diagnostic only, no
gameplay change; OpenCE has no equivalent (`render_debug.c` only prints the camera). It reads `frame_profile.h`'s exclusive buckets and `perf_window.h`'s rolling windows, and the SH4 counters through
KOS. Code: `level.c perf_*` (data and drawing), `src/perf_window.h` (rings, percentiles, budget classes), `src/perf_layout.h` (regions and the phase table), `src/kos_perf_core.h` (the counter pairs
and their per frame values, pure) and `src/kos_perf.c` (the three hardware calls); host tests `tests/perf_window_test.c`, `tests/kos_perf_test.c`.

- Views (tab strip along the bottom): **Pie** (default), **Memory**, **KOS**; the same LT + RT chord. Hold LT + RT, press X for the next view, Y to freeze or resume (the windows stop, the text stops being rebuilt, FROZEN
  shows in the FPS line, and the SH4 counters stop). While LT + RT are held the gameplay loop drops the frame's input. There is no Functions, Hotspots or Experiments view: the port has no sampling
  profiler or experiment switches to feed them, and a tab with no data would be invented.
- **Pie**: FPS and frame ms, p95 / max / min over the last 120 frames; a donut of the phases' share of the frame and the table beside it (average ms over 120 frames and share), largest first.
  Phases (ours, each sums frame_profile jobs, exclusive so the rows add up to the frame): Audio, Input, AI + gameplay, Script + actors, Collision + physics, Animation + skin, Texture upload, Pre-draw
  (cull), World draw (BSP), Detail passes, Model draw, Particles + FX, Shadows, HUD / UI build, PVR submit, PVR wait, Vblank wait (the idle out to the FRAME RATE cap), Update (rest) and Other. The
  overlay's own build and draw is the FP_OVERLAY bucket, left out of all of them ("overlay N ms (excluded)").
- **Memory**: RAM, texture pool, TA vertex buffer and AICA used, free and peak, and the TEX rows. LOADRAM, STUCK and GRENADE LOST stay serial log lines.
- **KOS**: the two SH4 performance counters (KOS `kernel/arch/dreamcast/include/dc/perfctr.h`: `perf_cntr_start/stop/count` on PRFC0 and PRFC1), two events at a time. Each pair is measured for 30
  frames, then the next; a row is the last full pair's value per frame. Pairs: instructions issued + FPU instructions issued, instruction cache misses + operand cache misses, branches issued +
  branches taken, stall cycles by instruction cache + by operand cache, stall cycles by the FPU + by branches. Stall events are cycles: the row shows milliseconds a frame and its share of the wall time
  (the counters tick only while the CPU is awake, so a frame that sleeps in the vblank wait reads lower than its wall time). If every measured pair reads zero on both counters the panel says so
  (this machine or emulator does not count them: it is not an error of the panel).
  - PRFC0 is KOS's own nanosecond timer (`perf_cntr_timer_enable` in `kernel/arch/dreamcast/kernel/init.c`). Starting an event on it takes it over; leaving the KOS view, a freeze, a pause or
    DEBUG INFO changing away calls `perf_cntr_timer_enable` again (the way KOS `perf_monitor_exit` does). The game reads time with `timer_ns_gettime64` (TMU), not that timer. With the overlay
    off, or on Pie / Memory, no counter runs and none is read. Leaving a level or a cutscene stops them too (`perf_close` in `level_view`'s cleanup and at the end of
    `play_campaign_scene`); the next level opens on the same tab with fresh windows. The game's clocks (`timer_ms/us/ns_gettime64`) read TMU2, not PRFC0
    (`timer_gettimespec` -> `__dreamcast_get_ticks`): only `perf_cntr_timer_ns` reads PRFC0 and nothing in `src/` calls it.
  - `dbglog` is compiled out of our KOS (`-DNDEBUG -DDBGLOG_DISABLED`, PERF_PLAN decision 1), so none of this uses it; the game's own `printf` lines are the serial log.
- What the panel costs: CPU only, measured (the note), about 100 text calls and 300 rects, text rebuilt twice a second with integer formatting. Its PVR render cost (a translucent panel over the
  screen, about 1000 quads) is NOT in the note: it lands in the GPU row. With the overlay off the only cost is the extra timer reads of the jobs (about a dozen a frame, a few microseconds). That counted only the jobs added then: the whole profiler is 173 timer_us_gettime64 call lines (147 in level.c), ESTIMATE 60 to 120 timed jobs a frame, nothing measured on hardware (F-PERF-MARKS).
- The settings byte keeps its meaning: KOS is value 5, after FOGGY (`menu.h DEBUG_INFO_KOS`, `DEBUG_INFO_TIERS` 6), so a saved 0 to 4 is the same tier and HALOCFG has no
  version step; an older image clamps a saved 5 to FOGGY.

## Deferred investigation: quiet scene CPU reading (2026-10-14)

User screenshot: little visible activity, CPU~ 100%, GPU 14%, RAM 62%, VRAM 81%,
5,019 submitted triangles. CPU~ 100% means almost no measured explicit PVR wait;
it does not prove hardware CPU utilization or identify the bottleneck.

Suspect CPU-side rendering: the world is redrawn every frame, including vertex
transforms, clipping, triangle rejection and character skinning. Submitted triangle
counts exclude geometry processed and then rejected. Collision/AI, audio/I/O stalls
and diagnostic logging are other possible costs; none is confirmed by the screenshot.

Investigation resumed at user's request. VERBOSE now adds measured breakdown below.

## Frame timing breakdown — 2026-10-14

Main CPU~ percent kept. VERBOSE shows frame busy percent separately, plus average
milliseconds per completed frame over at least 0.5 seconds. Busy = 100 *
(frame time - explicit PVR waits) / frame time. CPU~ uses preceding individual
frame; verbose uses window average. Neither measures hardware CPU instructions.
At 100%, almost no explicit PVR waiting was measured; I/O and other blocking
calls still count busy. Low GPU percentage alone cannot identify the costly job.

Exclusive buckets sum to frame time; nested work charged once:

- Update: input, movement setup and remaining work between render calls, including
  uninstrumented loading. Not pure simulation time.
- Visibility: camera setup, cluster/portal traversal and BSP chunk sorting.
- BSP: world transformation, lighting, rejection, clipping and submission.
- Models: object sorting, skinning vertices, clipping, mesh/card submission and
  first-person draw. Animation: skeleton pose calculation and weapon animation update.
- AI: gameplay update excluding timed physics callbacks. Physics: player body
  motion/traces, actor movement/traces and device update. Script: campaign events
  and cinematic timeline. Actors: actor residency/synchronization and cinematic
  placements/mounts. FX: particle update/draw and weapon effects.
- Detail (`FP_DETAIL`): the BSP detail map pass (`draw_detail`, end of the translucent
  list; [docs/archive/graphics/DETAIL_MAPS.md](../graphics/DETAIL_MAPS.md)). Shown as `detail` on the AI/physics row.
  Build with `DETAIL_PASS 0` in `src/level.c` for an A/B comparison. Hitch lines
  name it `detail`.
- Audio: stream polling, cinematic cue starts and campaign voice polling.
- Upload: texture upload, including read time; excluded from the drawing caller.
- Wait: the first `pvr_list_begin` of every scene (`scene_first_list`), where KOS blocks
  for the previous render. Pipelined RTT frames wait twice (see the RTT section).
- Present: scene begin/finish calls. HUD: HUD/debug/pause drawing. Other: remaining
  renderer work, sky, PVR list setup, VMU work and profiling overhead.

Worst frame now uses the same unclamped completed-frame interval in gameplay and
cinematics; old cinematic `worst 0ms` came from gameplay-only accounting. Loading
stalls remain visible. Initial incomplete frame excluded. GPU work overlaps CPU
work and is not added to these buckets. DRAW row counts current-frame chunks, detail layer
draws (`frame_detail_chunks`: one per chunk per layer, so up to two per chunk), `chief`
(TR list vertices the Chief's and the first person hands' detail layers sent, `draw_hero_detail`; 0 = ARMOUR DETAIL off or no
eligible layer, e.g. an old models.pak), transformed vertices, submitted vertices and exhausted lists. Detail draws reuse
the base pass positions and do not add to transformed; the detail pass never
counts as list-full; processed geometry can
greatly exceed visible/submitted triangles. Instrumentation is wall-clock sampling,
not an assertion that the named job spent every measured microsecond executing.

## M8 sim and culling counters (PERF_PLAN phase 0, 2026-10-18)

Four VERBOSE rows under `GPU screen`, from `src/perf_counters.h`, `coll_stats_read_reset` (collision.c) and level.c. Sim counters
accumulate over the ticks since the previous render and are snapshot and cleared at the start of each render (`frame_counters_reset`);
culling counters are the previous render's. One frame of lag, shown as the last completed frame. They never feed gameplay.

- `TRACE sight fire steer pick move proj plyr`: world traces by caller. sight = `sense()` and `attack()` sight rays cast (after the PVS
  gate; sheet-free since PERF_PLAN phase 6); fire = `fire_line_clear()` evaluations per bursting tick (friend pill tests since phase 6,
  no world trace); steer = ai.c corner skip / stuck probes; pick = firing-position rays (best first, at most 4 per choice, one unit's
  choice per tick since phase 8); move = actor body
  sweeps (`actor_move`, one slide plus ground per call, each several traces); proj = `find_hit()` world sweep (projectiles and
  shots); plyr = the player's body sweeps.
- `COLL pt boxT faceT  PRED`: BSP point descents (a radius sweep is ~14), sheets that got a bounds test, sheets that reached the face
  test (boxT/faceT is the cost the phase 3 sheet grid removes), and campaign WAIT predicate evaluations.
- `CULL walks ovf rej byp clip`: portal-walk visits, walks that overran the budget and switched rectangle rejection off (the all-on
  fallback), chunks rejected by a portal rectangle, chunks that skipped the rectangle test (more than 64 clusters, or a box reaching
  the eye) and triangles sent through `clip_emit`.
- `SIM ai gp drop dorm`: AI ticks and gameplay ticks run since the previous render (at most 2 each since PERF_PLAN phase 6 item 7),
  gameplay's dropped-tick total, and the living resident actors dormant outside the player's PVS now (phase 7).

PEAK semantics changed: `sample_resource_peaks()` (a mallinfo free-list walk) now runs each frame only while DEBUG INFO is not OFF; it
still samples after every BSP load. With the overlay off, PEAK freezes at the last load sample, so read it with the overlay on. The
overlay snprintf rows were already VERBOSE-only (`draw_stats` is gated on `show_stats`, `draw_verbose` on `show_stats>=2`).

## ASSETS tier: what each model in view costs (2026-10-21)

DEBUG INFO has a fourth value, **ASSETS** (OFF, SIMPLE, VERBOSE, ASSETS; the pause menu, SETTINGS and the fly-mode shortcut all step through it). It
shows the SIMPLE line and, under it, one compact row per model drawn this frame, biggest first, to find which asset eats the vertex budget. It replaces
the VERBOSE rows rather than adding to them; the VERBOSE timers keep running (they gate on `show_stats >= 2`), nothing else changes. Diagnostics only:
no gameplay, drawing or budget code reads the table (`src/asset_stats.h`, `level.c assets_build`; `tests/test_asset_stats.py` pins that). The whole tier is in
dev and PARITYTEST images only (DEV_OVERLAYS): a release image has no table, no counting and no page.

```
ASSETS 41 models  9120 verts  5390 tris  (Nx placements, f far, ~ both)   [made-up numbers]
BSP in view 212 chunks  18460 tris  20110 verts  (all passes 31200 tris  33050 verts)   [made-up numbers]
MODELS loaded 96 412300 v  placed 388 905120 v  sent 9120 v (all passes)   [made-up numbers]
passes B base A alpha I additive G glass D detail R refl S sheen M matcap F flare H shadow
h oxy tank     59x  4412v 2950t BDM     | door blast     12x  3610v 2411t BR
```

- **Codename** = the last component of the model's tag path (`levels\a10\devices\h oxy tank\h oxy tank` -> `h oxy tank`), cut to 13 characters. A component
  shorter than 3 characters (`fp`) takes its folder in front (`weapons\pistol\fp\fp` -> `pistol/fp`). A tag the index does not name shows `#<tag>`.
- **Nx** = placements of the model that drew at least one part this frame (the opaque pass; the translucent pass only adds vertices). `f` after it: every
  one of them was the far mesh, `~`: some. `-x`: no placement (the first person weapon, held weapons, anything drawn outside `draw_models`).
- **verts** = vertices transformed for the model this frame, **every pass included**: a reflection, detail or matcap pass transforms the same part again,
  which is real SH4 cost. **tris** = triangles the part loops looked at (the PARTS row's count; backface and plane rejects are inside it). `k` units from 10000.
- **Pass letters** at the end of each cell: which kinds of pass drew a part of that model this frame. B base, A alpha test, I additive (self-illumination,
  glows), G glass (tint, veil or its reflection), D detail layer, R reflection, S ring sheen, M matcap sheen, F shield flare, H shadow receiver. Six letters show;
  a `+` after them means more.
- **MODELS** (the third row): `loaded` = models in memory and their whole vertex blocks (every LOD and permutation); `placed` = placements this frame and the
  vertices of their models (an upper bound: every LOD counted); `sent` = the vertices actually sent for models this frame, every pass, the header's figure.
  Read it next to the BSP row above it for the whole frame.
- Two assets to a row, 20 rows (40 models) by vertices sent, then triangles; a `+ N more models` tail sums the rest. The table keeps 64 models, any later one
  is only counted in the header and the tail. Rebuilt twice a second like VERBOSE. The sky, HUD and cards are not in the model list (VERBOSE has their rows).
- **BSP in view** (the second row, a dev image only: a release image has no ASSETS tier): the world's chunks as submitted this frame, after the PVS, portal and chunk-visibility cuts, back faces and clipping. The first pair is the base pass (the surfaces you see: chunks, triangles, vertices sent); the pair in brackets adds every extra pass over the same chunks (detail, lightmap, reflection and glass layers), which is the real load on the graphics chip. Triangles are the strip loop's own count, vertices are what it sent.
- Use: stand where the frame is slow, switch to ASSETS, read the top rows. A prop listed far (`f`) that still costs a lot means its far mesh is Halo's own whole
  mesh ([docs/archive/graphics/PROP_REDUCTIONS.md](../graphics/PROP_REDUCTIONS.md)); add it there if it needs a cut.

## Reduced-resolution RTT: wait accounting and pipelining (2026-10-16, REMOVED the same day)

**Removed.** Measured on hardware: 26 fps at 100% against 21 fps at 25%. The second scene (stretched world texture plus HUD) and its
wait cost more than the fill rate saved. The resolution option is now the real 320x240 video mode ([CONTROLS.md](../../CONTROLS.md)); the
VERBOSE row reads `GPU screen X ms (WxH direct)`. What follows is the history of the old path and the KOS facts it established
(the first-list wait still applies to every scene).

KOS (`kernel/arch/dreamcast/hardware/pvr`), checked in source:

- `pvr_scene.c` `pvr_start_ta_rendering`: the first `pvr_list_begin` after a `pvr_scene_begin*` calls `pvr_wait_ready`,
  then `pvr_wait_render_done` when the vertex buffer is not double-buffered. `level_pvr` disabled double buffering until
  2026-10-19, so the block happened at that first list begin, not at `pvr_scene_begin`. It now double buffers: KOS
  `pvr_buffers.c` `pvr_allocate_buffers` (:249-310) allocates both TA banks either way, so the single buffer saved no
  VRAM, it only serialised CPU and GPU. `render_drain` (`pvr_wait_ready` + `pvr_wait_render_done`) now fences every
  VRAM free, since the CPU runs a frame ahead of the render.
- `pvr_wait_ready` waits only for `ta_busy`, and `pvr_irq.c` `pvr_render_lists` clears `ta_busy` when a render
  **starts**. So `pvr_wait_ready` alone does not mean the last render is done.
- A render to texture starts without waiting for vblank; a screen render waits for the last flip.

Old behaviour: the screen pass's list begin waited out the whole world RTT render with the CPU idle, and `stats_rtt_ns`
was read straight after `pvr_wait_ready`, so it showed the previous render's time.

Now (`src/level.c` `render`):

- Every scene's first list goes through `scene_first_list`, booked as `FP_WAIT` and `prof_wait_us`, on all three paths.
- 100% (default): one direct screen scene, unchanged apart from the timing calls.
- Below 100%, once primed (`rtt_primed`): screen scene first, `present_rtt` draws the previous frame's world texture, the
  HUD draws, scene finish; then counters reset, `pvr_scene_begin_rtt`, this frame's world lists, scene finish, and
  `render` returns. The world renders while the next `update()` runs. One texture, no extra VRAM.
  - Cost: the world image lags input by one frame; the HUD, letterbox and screen markers do not. HUD stats show the
    previous frame's world counters (the reset moves to just before the world submit).
  - Remaining stall: the RTT scene's first list waits for the short present render (stretched quad plus HUD), which reads
    `rtt_tex`. It shows in `FP_WAIT` and cannot go with a single vertex buffer.
  - Draw order departure (Dreamcast only; OpenCE has no RTT): the HUD, and with it `flashlight_update`, runs before the
    world submit, so world vertex flash uses this frame's state.
- The first frame after `video_setup_target` or `rtt_drain` takes the old synchronous path once and primes.
- `rtt_drain()` (`pvr_wait_ready`, plus `pvr_wait_render_done` when RTT is on, then unprimed) runs before every VRAM free
  or PVR shutdown while a level runs: `play_level` cleanup, campaign BSP switch and exit, and the pause path when the
  resolution changed (before `pvr_mem_free(rtt_tex)`). A resume with the same resolution keeps the pipeline primed.
- VERBOSE row: `GPU world X ms (WxH RTT pipelined|sync) present Y ms` with RTT on, or `GPU screen X ms (640x480 direct)`
  at 100%. Times come from `rnd_last_time` (`last_render_ns`).
- Open: same-frame VRAM frees during play (sky swaps, texture trim) can race the in-flight world render, as they race
  the screen render at 100%; worst case a one-frame glitch. Check `FP_WAIT` and the GPU row at 320x240 vs 100% on
  hardware.

Source trace: OpenCE `source/render/render.c:render_window` separates visibility,
objects and structure passes; `source/structures/structure_render.c` uses
`structure_render_preprocess` and `structure_render_lightmaps`. These motivate
diagnostic boundaries only. No source behavior changed by the profiler.

## Vehicles row (vehicles spec P-B3)

On a map with `vehicles.bin` (a30) the VERBOSE overlay has one more row under CARDS: `VEHICLES n live  m seated  T tris drawn  K traces  evict E refused R  verts left V`. `T` is the triangles the vehicles and their
seated riders drew this frame (both passes), `K` the world traces of the solver in the frame (at most 34 per awake Warthog tick, up to four ticks), `E` / `R` the table-full audit counters of `vehicle_create`, `V` the object list
vertices still free after the frame's models. It is read-only; it never feeds gameplay. The host estimate of the solver cost (about 0.1 ms per driven tick on the Dreamcast) is a x25 extrapolation, a HYPOTHESIS until this row and the
frame profile are read on hardware.
