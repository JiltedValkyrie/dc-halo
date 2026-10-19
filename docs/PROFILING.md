# On-screen profiling

Press START during gameplay to open PAUSED. Set DEBUG INFO to SIMPLE or VERBOSE, then
RESUME GAME (or B). Pause/resume keeps the loaded level, models, textures and sound resources
resident; simulation does not advance while the menu is open. The setting also applies to
subsequent cutscenes, is in SETTINGS too, and is saved with the settings on the VMU. SETTINGS /
MAIN MENU opens the regular Halo menu; B there returns to PAUSED. Restart checkpoint
and quit to title remain explicit pause actions. The hidden fly-mode stats shortcut
also cycles this overlay (OFF, SIMPLE, VERBOSE).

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

VMU1 (first LCD in Maple enumeration) keeps title/TRIS/VERT, then RAM/VRAM
percentages from the same `sys_usage` sampler as the screen overlay. VMU2 shows
four rows: `X-0.0`, `Y-0.0`, `Z-0.0`, `R0.0` (minus only for negative values).
XYZ are camera coordinates rounded to one decimal; R is yaw in degrees, wrapped
to 0–359.9. Updates remain twice per second. Missing LCDs are skipped.
No log files written. A frame over 100 ms prints a `Hitch #n` line with its buckets of 1 ms or more
to the console (first 40 hitches only).

Source: OpenCE `source/render/render_debug.c`, `render_debug` calls
`render_debug_camera`, which displays `render.camera.position` for diagnosis.
VMU layout is a Dreamcast diagnostic adaptation for memory/culling investigation;
simulation unchanged. SH4ZAM `SHZ_RAD_TO_DEG` and `shz_fmodf` handle yaw conversion.

Check a10a, a10f and a10g at spawn, in a long corridor, and in the biggest room.
Emulator host CPU usage is not Dreamcast CPU load; compare on hardware when possible.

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
  list; [DETAIL_MAPS.md](DETAIL_MAPS.md)). Shown as `detail` on the AI/physics row.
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
draws (`frame_detail_chunks`: one per chunk per layer, so up to two per chunk),
transformed vertices, submitted vertices and exhausted lists. Detail draws reuse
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

## Reduced-resolution RTT: wait accounting and pipelining (2026-10-16, REMOVED the same day)

**Removed.** Measured on hardware: 26 fps at 100% against 21 fps at 25%. The second scene (stretched world texture plus HUD) and its
wait cost more than the fill rate saved. The resolution option is now the real 320x240 video mode ([CONTROLS.md](CONTROLS.md)); the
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
