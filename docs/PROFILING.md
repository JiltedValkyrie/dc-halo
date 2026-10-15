# On-screen profiling

Press START during gameplay to open PAUSED. Set DEBUG INFO to ON, then RESUME GAME
(or B). Pause/resume keeps the loaded level, models, textures and sound resources
resident; simulation does not advance while the menu is open. The session-only toggle also applies to subsequent cutscenes. SETTINGS /
MAIN MENU opens the regular Halo menu; B there returns to PAUSED. Restart checkpoint
and quit to title remain explicit pause actions. The hidden fly-mode stats shortcut
also toggles this overlay.

The overlay uses Halo's small UI font at native resolution, including when the
world renders at reduced resolution. It sits below the gameplay objective or in
the top cutscene letterbox.

- CPU~: estimated main-loop occupancy, frame wall time minus explicit PVR waits,
  divided by frame wall time. Includes simulation, submission and other work; this
  is not a hardware CPU utilization counter. Other blocking I/O is included.
- GPU: completed PowerVR rendering time divided by frame wall time. Reduced-resolution
  rendering includes the world RTT pass plus the final screen pass. CPU and GPU
  overlap, so their percentages do not sum to 100. Timings show the preceding sample;
  unavailable/initial samples show dashes and percentages clamp to 0?100.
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
No log files written.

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
- Audio: stream polling, cinematic cue starts and campaign voice polling.
- Upload: texture upload, including read time; excluded from the drawing caller.
- Wait: explicit PVR ready waits, including reduced-resolution second pass.
- Present: scene begin/finish calls. HUD: HUD/debug/pause drawing. Other: remaining
  renderer work, sky, PVR list setup, VMU work and profiling overhead.

Worst frame now uses the same unclamped completed-frame interval in gameplay and
cinematics; old cinematic `worst 0ms` came from gameplay-only accounting. Loading
stalls remain visible. Initial incomplete frame excluded. GPU work overlaps CPU
work and is not added to these buckets. DRAW row counts current-frame transformed
vertices, submitted vertices, chunks and exhausted lists; processed geometry can
greatly exceed visible/submitted triangles. Instrumentation is wall-clock sampling,
not an assertion that the named job spent every measured microsecond executing.

Source trace: OpenCE `source/render/render.c:render_window` separates visibility,
objects and structure passes; `source/structures/structure_render.c` uses
`structure_render_preprocess` and `structure_render_lightmaps`. These motivate
diagnostic boundaries only. No source behavior changed by the profiler.
