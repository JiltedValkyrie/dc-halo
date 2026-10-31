# Campaign build validation

Dated a10 campaign build/test record (2026-10-14 to 2026-10-15). Test counts, image
sizes and hashes below are historical. Current status, test count and dev image:
[ROADMAP.md](../../ROADMAP.md). Builds go to the numbered image `out/halo-dce-v<M.m.p>-b<N>.cdi` (docs/VERSIONING.md).

## 2026-10-15 SH4ZAM audit and refreshed image

The runtime math review checked SH4ZAM's quaternion, vector, scalar reciprocal,
and XMTRX implementations against their call sites. `shz_quat_lerp` and
`shz_quat_nlerp` already choose the short quaternion arc. `shz_invf_fsrra`
returns `1/abs(x)`; its runtime uses here have positive denominators
(quaternion magnitude, frame count, camera depth, focal length, and validated
scene duration). OpenCE `source/math/real_math.c:quaternions_interpolate` uses
the same short arc. OpenCE
`source/math/matrix_math.c:matrix4x3_rotation_from_quaternion` divides by a
possibly nonunit quaternion's squared magnitude, so `anim_mat_from` retains
that source-specific formula instead of a unit-quaternion matrix shortcut.
SH4ZAM's `shz_vec3_triple_sh4` currently negates the result returned by its
software backend for the same vectors; the renderer uses SH4ZAM cross then dot
for the back-face test so Dreamcast and host keep the same winding.
OpenCE `source/scenario/scenario.c:scenario_trigger_volume_test_point` uses
strict open bounds after transforming the point; the campaign trigger's
SH4ZAM dot substitution preserves that test.

Equivalent SH4ZAM vector/quaternion primitives now cover animation key and
overlay interpolation, campaign trigger projection, collision sheet/slide
math, door proximity, cinematic card norms, back-face tests, card elevation,
and chunk distance. Host animation bounds and first-person weapon tests pass;
the full discovered suite passes **86/86**. The corrupt-font regression now
returns a normal nonzero process status on Windows instead of raising a modal
C assertion dialog. Dreamcast ELF compile/link and the `mkdcdisc` boot check
pass. Current `out/halo-dce.cdi`: 740,220,969 bytes, SHA-256
`04DBE0113FEA29CD88AAFF72DFAB5B09738E037812CDC4AE9A49384B129248F6`.
No emulator or hardware playthrough was run on this refreshed image.

## 2026-10-15 unattended campaign pass

The current source and freshly staged a10 assets pass all 86 Python-discovered
host tests. Those include native C fixtures, the Normal and Legendary source
routes (22 checkpoints and x10/x20/x30 once each), two deaths before the first
checkpoint, cutscene card residency and missing-card policy, and exact 30 Hz
pistol/rifle trigger cadence. The staged disc has 83 a10 files, with no missing
campaign model or audio dependency; the largest asset-only area floor is a10b
at 7,905,692 bytes. This is not a measured runtime RAM peak.

OpenCE `source/main/main.c:main_lost_map_private` calls
`source/saved games/game_state.c:game_state_revert`, which resets the map when
no valid save exists. The port now restarts the opening with fresh mission
state in that case, retaining difficulty and reusing its already loaded
package. OpenCE `source/main/main.c:main_setup_connection` and
`main_load_ui_scenario` dispose the UI map around gameplay; the port now
releases its 1.17 MiB title image/frame buffers during campaign play and
recreates them on title return. OpenCE `source/items/weapons.c`
`weapon_trigger_can_fire_again` with the a10 weapon tags sets the pistol's
9-tick and assault rifle's 2-tick held-fire intervals; the port now matches
those gates at 30 Hz. See [checkpoint audit](CHECKPOINT_AUDIT.md),
[pause/resource audit](../ui/PAUSE.md), and [weapon audit](../feature/WEAPON_AUDIT.md).

Cutscene card selection now carries OpenCE `source/objects/objects.c`
`object_beautify` movie-star calls into the timeline, preserving those actors
as meshes. Distant/unimportant nonhero extras use the staged card assets;
eligible card-only extras do not fall back to a mesh on an atlas miss. Required
scripted actor, vehicle and gate cards fail scene load if missing (superseded: a
card request that cannot be met now degrades to the mesh and never fails scene
load or hides the object, and since 2026-10-18 vehicles default to Model like
every kind, see [docs/archive/graphics/IMPOSTORS.md](../graphics/IMPOSTORS.md)). This is a
Dreamcast VRAM and submission adaptation, not OpenCE rendering behavior;
[card audit](../graphics/IMPOSTORS.md) records the source caller trace and limits.

The Dreamcast ELF compiled and `mkdcdisc` finished its boot-prerequisite check
and wrote a 740,220,969-byte image. The prior CDI was briefly held open by
Demul, so `Makefile` now accepts `CDI_OUT` for an alternate output path. That
pass used `CDI_OUT=out/halo-dce-20261015.cdi`; after Demul exited, the
same image was copied to `out/halo-dce.cdi`. Its historical SHA-256 was
`468EDB826E5F9FA1161D42AE82FC3E6E2621CB11E6C9E79D3A8953DBCF763D0B`.
No new emulator or hardware playthrough was run. Physical route, cinematic
visuals, sound and measured frame/RAM/VRAM/AICA budgets remain open.

## 2026-10-14 combined campaign build

The phase 1-12 code and Claude's collision/crouch changes are integrated in
`out/halo-dce.cdi`. The rebuilt audio, dialogue, campaign, cinematic and scripted
impostor assets staged successfully: 83 a10 files, no missing campaign model or
audio dependencies. The largest area asset-only RAM floor is a10b at 7,903,588
bytes (7.54 MiB); this excludes executable and runtime allocations.

With native Windows Python, host GCC and a workspace temporary directory, all
83 discovered tests passed against the rebuilt assets. Dreamcast ELF compiled,
linked and mkdcdisc checked boot prerequisites and wrote the CDI. No emulator or
hardware playthrough was performed in this pass. Visual route, gate/crouch,
sound on long pause, and measured frame/resource budgets still need live review.

## Non-collision campaign pass

The user assigned collision and crouch work to Claude. The following campaign
changes are source-traced code edits included in the combined build above;
they are not a new visual or hardware acceptance claim.

- A failed campaign asset/scene load now clears the active session and checkpoint
  after recording the error, so the title cannot offer a broken resume. OpenCE
  `source/main/main.c:main_new_map` treats failed `game_load` as an error;
  `main_new_map`/`main_change_map` dispose and unload the old map before a new
  one. The Dreamcast frontend keeps its title alive, so it must drop this
  failed campaign state itself.
- Gameplay actor poses now use a matching `move-front` graph clip when the actor
  is moving. OpenCE `source/units/bipeds.c:biped_update_animation` chooses a
  movement state from throttle; `source/units/units.c:unit_animation_set_state`
  resolves the clip in the current seat/weapon class. The converted graph keeps
  clip names but omits that slot hierarchy, so the port caches a same-family
  name lookup and falls back to idle if absent. Turning, firing, hit and death
  overlays are still absent in gameplay.
- `ai_strength` now uses the active actors' body vitality over original placed
  count, instead of a living-head count. OpenCE `source/ai/ai_script.c`
  `ai_scripting_strength` reads the fraction maintained by
  `source/ai/encounters.c:encounter_update_status`; `source/hs/hs.c` exposes it
  to scenario script. The port uses its existing kind-based health values, so
  damage thresholds may still differ from original tag profiles.
- Scripted erase now discards resident and dormant combat state; later place
  starts a fresh actor. OpenCE `source/ai/ai_script.c:ai_scripting_erase`
  reaches `actor_erase`/`actor_died` and a later `ai_place` creates a new one.
  The port retains one fixed start per extracted actor ID, so repeated-place
  multiplicity still differs. Scripted sound replays of the same streamed tag
  stop its prior queued/playing instance; OpenCE `source/sound/game_sound.c`
  `scripted_sound_new` stops that definition's previous impulse and uses its
  longest permutation length for script time. Conversation lines remain queued.
- VERBOSE now records sampled RAM, VRAM and tracked AICA high-water values
  across a campaign. The AICA sum includes SFX and two KOS stream buffers,
  excluding driver/allocator overhead. OpenCE `source/render/render.c:render_window`
  separates diagnostic render passes; these counters change no game behavior.
  Actual device readings and transient allocation peaks still need a full run.

Code and local disc built. Physical campaign acceptance still open.

Outputs: `out/halo-dce.elf` and the numbered image `out/halo-dce-v<M.m.p>-b<N>.cdi`.
CDI build completed with boot prerequisites checked by mkdcdisc.
No emulator launched during this work.

Implemented route: opening x10 -> cryo controls exercise -> bridge x20 ->
combat across a10a..a10g -> lifeboat escape x30 -> Thank You -> title.
New campaign, difficulty, pause/resume, checkpoint retry and abandon connected.
Where crouch and weapon swap share a button (`controls.c`), a hold crouches and a
tap crouches. Standing blocked by low ceiling.

## Checks passed

- 42 Python-driven tests, including actual C runtime and renderer helper fixtures.
- Eight standalone C test executables: menu, settings, gameplay, devices,
  collision, weapon, animation and particles. Host builds use optimization and
  warnings as errors; relevant math tests also use fast-math.
- Actual source event route on Normal and Legendary: all seven gameplay BSPs,
  all three scenes exactly once, 22 checkpoint restores each, final win.
  Driver supplies trigger-center movement and completed combat; no manual
  stage/PC advancement.
- Actual level lifecycle helpers: watched/skipped opening produces identical
  handoff state. Checkpoint restores vitals, inventory/reload, RNG, doors,
  crouch height, falling speed and grounded state. Invalid restore leaves live
  values intact. Failed event handling retains pending event.
- Real x10/x20/x30 cinematic timeline traversal, camera interpolation,
  skip/restart and malformed-data rejection. Audio callback/lifecycle tests
  use a fake KOS backend.
- Crouch collision tests: low ceiling, step under ceiling, blocked uncrouch,
  standing clearance outside. Existing real a10 collision traces still pass.
- Staged model, animation, nine collision BSP and audio dependencies validated.
  Runtime package: 88,896 bytes; 28 tracks, 233 actor starts, 229 devices.
- Dreamcast compilation/link and CDI packaging pass.

Reproduce Python suite with host GCC on PATH:

```powershell
python -m unittest discover -s tests -p 'test_*.py'
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build-game.ps1 -MakeArgs disc
```

## Bounds and approximations

32 resident actors; 512 persistent actor/pickup records; eight grenades.
Combat state 35,772 bytes. Simulation 30 Hz, four catch-up steps maximum,
four senses and eight actor movement slots per tick. Door traces first reject
distant world bounds, then sweep expanded oriented boxes with signed SH4ZAM
reciprocals. Actor sorting uses current/persisted positions. Pause retains live
grenades and AI state. Dropped ammo survives area unloading.

Asset-only main-RAM floor peaks around 7.32 MiB. This excludes executable,
runtime allocations, scratch buffers and renderer buffers; **not measured peak
RAM**. Staging report (PC only, not on the disc): `assets_build/disc_report/a10_index.json`.

AI uses authored waypoints and local sidesteps. Covenant shots use hitscan.
Grenades settle on first world collision. Doors collide where their OpenCE collision nodes are
(baked DCD2 nodes, posed with the door animation) and are drawn open, not hidden; a door without a baked model keeps a
whole-bounds box. See [runtime](CAMPAIGN_RUNTIME.md) Devices. Cinematic actors use static/idle poses;
compressed cinematic animation, attachments and full choreography absent.
No spoken subtitle transcript reconstructed. One voice plus one music/foley
stream; simultaneous background layers approximate each other.

Detailed scope: [runtime](CAMPAIGN_RUNTIME.md),
[presentation](CAMPAIGN_PRESENTATION.md), [phase gates](CAMPAIGN_IMPLEMENTATION_PLAN.md).

## Acceptance still needed

- Walk and fight entire route on rendered build, including crouch/tunnel doors.
- Watch and skip each scene; inspect camera composition and audio timing.
- Pause with grenade airborne and during reload; resume without losing state.
- Die/retry around BSP transitions, doors and crouched checkpoints.
- Finish, return to title, start another campaign without reboot.
- Measure worst encounter frame time and peak RAM/VRAM/AICA on Dreamcast.

Real-asset navigation probe found floor near 232 of 233 actor starts; all four
authored waypoint routes moved. Spawn 12 (`containment_1_anti/rear_elite`, BSP 0,
position -43.4534, -6.7591, 0.00124) had no nearby floor in that probe and needs
visual collision review. Probe success does not establish complete navigation.

RAM checkpoints survive pause and area loads. They do not survive executable
exit; VMU campaign saves remain absent. Missing VMU does not block campaign.

## Screenshot bug log — 2026-10-14

Seven user screenshots; order below matches chat attachments. Notes only, no
runtime/assets changed. Visible symptoms confirmed; causes still unverified.
IDE log `logs/halo-dce-20261014-213820.log` absent during review. Only
`logs/halo-dce-20261014-220635.log` present, zero bytes. No log correlation possible.
Frames below mean source timeline frames, not rendered-frame counts.

| ID / priority | Evidence | Finding / investigation needed |
| --- | --- | --- |
| VIS-01 / high | Shot 2, frame 1701, 56.7s, BSP 1 | Bridge floor/console area contains broad black gaps; chairs and consoles appear unsupported. Some wall/window areas also black. Check missing surfaces, culling and lighting separately; black pixels alone cannot prove missing geometry. |
| VIS-02 / high | Shots 2–3, frames 1701/3132, BSP 1 | Seated crew appear sunk into floor or detached from chairs; visible upper bodies/hands lack plausible seat alignment. Check actor origins, root transforms and missing cinematic choreography. Existing static/idle-pose limitation above does not establish exact cause. |
| VIS-03 / high | Shot 3, frame 3132, 104.4s, BSP 1 | Huge skin/face-like strips and shoulder surfaces surround camera, obscuring scene. Possible camera inside actor with near-plane/backface exposure, or broken skinning/transform. Still image cannot distinguish these. Nearest overlay: obj 205, tag 390, distance 0.52, anim -1; proximity does not identify offending mesh. |
| VIS-04 / critical visual | Shots 4–5, frames 4005/4195, 133.5/139.9s, BSP 8 | Hangar severely torn: oversized diagonal surfaces, black triangular gaps, broken wall/ceiling panels and jagged walkway/floor edges. Shot 5 mostly obscured by large surfaces. Check converted topology, imported replacements, strip indices/winding, bounds/culling and camera placement. More than merely hairline cracks. |
| VIS-05 / high | Shot 4, frame 4005, BSP 8 | Tank silhouettes look flattened/distorted around turrets and hull sections. Possible model/transform or occlusion fault; compare original model before declaring individual parts missing. Separate from BSP damage. |
| VIS-06 / high | Shot 5, frame 4195, BSP 8 | Several personnel show only heads/upper torsos above floor; left vehicle also appears partly buried/occluded. Check actor/vehicle elevation against rendered and collision floors. Shot alone cannot distinguish bad placement from bad floor geometry. |
| VIS-07 / high | Shot 6, frame 6352, 211.8s, BSP 0 | Green armored character at right appears cut off at floor, upper body/arm visible without lower body. Check placement/pose and floor occlusion. Issue reaches cryo BSP, so hangar-only rebuild cannot explain whole set. |
| VIS-08 / medium | Shots 2–7, especially 6 | Flat/patchy lighting, coarse repeated floor texture and stretched/aliased grate detail. Check UVs, material assignment, filtering and baked vertex lighting against source assets. Exact fidelity loss not measured; reduced-resolution capture may amplify artifacts. 2026-10-16: detail map pass coded ([docs/archive/graphics/DETAIL_MAPS.md](../graphics/DETAIL_MAPS.md)); Xbox census shows no senv detail maps on a10, so shots on a10 BSPs will not change; the coarse floor there stays open. Not booted. |
| TIME-01 / high | Shots 1–6 | Reported wall/timeline drift grows +0.1s -> +2.7s -> +3.4s; late counter 167 -> 341 -> 851 -> 1131 -> 1205 -> 1976. Investigate loading stalls/timeline accounting. No audible evidence supplied: lip-sync or dialogue desync not confirmed. |
| DIAG-01 / medium | All six cinematic shots | `worst 0ms` stays zero despite growing late counter and drift. Suspect missing/reset cinematic frame-time measurement; verify counter definitions before treating as contradiction. Gameplay shot reports `worst 66ms`. |
| PERF-01 / high | Shot 7; all shots CPU~ 100% | Gameplay overlay reports 16 fps, worst 66ms, GPU 9%; emulator title reports FPS 60 / RPS 17. Visible performance problem; emulator presentation FPS not game throughput. CPU~ estimated occupancy, not proof of CPU hardware saturation. Cutscene GPU 6–11%, RAM 43–65%, VRAM 80–84%; no leak/exhaustion established. See profiling deferred investigation. |

Other review flags; not confirmed bugs from these stills:

- Shot 1, frame 976, 32.6s, BSP 7: ship very dark, large, almost vertical in
  composition; planet has visible dark limb. Need source camera/model/lighting
  comparison before calling orientation, scale or planet shading wrong.
- Shot 7: crew member holds one arm out. Could be authored gesture, idle fallback
  or frozen animation; motion cannot be judged from still. `armed 0` means absent
  first-person weapon and displayed ammo `0` alone do not prove weapon failure.
- Scene title and START SKIP persist across cinematic shots. Timing/layout need
  OpenCE trace before claiming UI bug. Debug overlay enabled intentionally.

Hangar rebuild hypothesis: plausible, not proven. At the time
`tools/assets/convert_bsp.py` set `BSP_RATIO = {"x10hangar": 0.4}` and
`FREE_BOUNDARY = {"x10hangar"}` (both now empty; see Repair pass). Comments describe ~10,000-triangle PVR list
constraint, reduction to ~6,947 triangles, boundary cracks and texture slivers
from decimation. Converter also supports imported chunk replacements. This
establishes risky conversion settings, not which settings/assets produced these
screenshots, nor a fault in Halo-64 itself. Preserve build/asset provenance and
compare original vs converted hangar chunks before assigning cause.

Next diagnosis: first isolate hangar geometry corruption, then shared actor/root
placement and camera intersection, then timing/performance. Before any behavior
fix, trace relevant functions/callers in authoritative
`<OpenCE checkout>`; record evidence and smallest
necessary Dreamcast adaptation. No OpenCE fidelity claim made by this visual
inventory. Halo-64 cannot establish intended behavior.

### Repair pass

- Hangar automatic 0.4/free-boundary decimation removed. Rebuilt `x10hangar.dcb`
  with source positions/UVs/surfaces: 18,940 packed triangles including weak-winding
  reverse faces, 35,146 strip vertices, 1,005,836 bytes. No imported override used.
  Regression compares every triangle's positions/UVs to source, not just counts.
  OpenCE `source/render/render.c:render_window` calls
  `source/structures/structure_render.c:structure_render_preprocess`, which builds
  source-visible surface arrays for `structure_render_lightmaps`; no topology
  simplification there. DC adaptation remains strip packing, baked vertex lighting,
  culling and bounded submission. Restored geometry increases RAM/submission work;
  actual camera views still need list-budget and visual confirmation.
- Source `vehicle_load_magic` and `objects_attach` now emit parent/node/marker
  transforms, rather than dropping them. OpenCE `source/units/units.c:unit_enter_seat`
  chooses seat marker and calls `object_attach_to_marker`; `unit_set_seat` changes
  the animation label, not an invented height offset. OpenCE
  `source/objects/objects.c:objects_scripting_attach` -> `object_attach_to_marker`
  aligns child marker to parent marker, then attaches to parent node;
  `object_compute_node_matrices_recursive` updates children. Port resolves parents
  first and samples their animated node matrices. Chair seats and rotated cryotube
  driver marker now place crew/Chief correctly by source coordinates. Child named
  marker alignment uses bind pose (current named-marker children are props);
  detach retains last rendered pose, not a separately simulated subframe pose.
- Removed unused per-frame cinematic cluster-reach rebuilding; cinematic drawing
  already bypasses those masks. No visibility behavior change.
- Real-time cinematic clock no longer discards elapsed time above five seconds
  during loading. Bound is scene end; audio continues across loads as before.
  Initial wall/timeline baseline set after initial model preparation. This repairs
  the port's internal clock mismatch; no claim of complete Xbox script scheduling.
- CPU~ retained; VERBOSE gains exclusive job milliseconds, frame busy percent,
  unclamped worst-frame measurement and draw/budget counters. See docs/archive/build/PROFILING.md.

Still not visually accepted: camera/actor intersection, all bridge black surfaces,
tank silhouette, lighting/UV appearance and measured runtime hotspots. Recorded
movement remains unimplemented: OpenCE `source/game/game.c` updates recorded
animations, `source/cutscene/recorded_animations.c` drives playback, and
`recorded_animation_playback_v1.c` decodes unit-control/throttle/facing events,
not a simple list of world positions. Guessing replacement paths would violate
source fidelity. Remaining animation seat labels and asynchronous script threads
also remain reported in `cinematics_report.json`. Screenshot inventory not closed
merely because build/tests pass.

Validation for this pass: 73 Python-discovered tests pass (including native C
fixtures, real source timeline playback, marker transforms, cycle rejection,
hangar surface/UV equivalence and exclusive profiler accounting). Dreamcast ELF
and CDI build pass; restored hangar staged hash matches conversion output.
Playable output: the numbered image `out/halo-dce-v<M.m.p>-b<N>.cdi`. No emulator visual acceptance performed in
this pass; CPU hotspot and restored hangar's actual submission budget unmeasured.
# 2026-10-14 visibility and thin-floor repair

OpenCE trace:

- `source/rasterizer/xbox/rasterizer_xbox_transparent_geometry.c` transparent shader path calls
  `rasterizer_set_framebuffer_blend_function` in `rasterizer_xbox.c`. Its `add` entry uses ONE/ONE;
  generic shader preprocessing treats `alpha_multiply_add` separately. Owned Cortana hair/body/teeth tags use `add`.
  Port now uses ONE/ONE for Cortana and removes invented vertex alpha/tint attenuation. Existing single-texture body-map
  approximation remains: Dreamcast lacks the Xbox register-combiner pipeline; animated noise/particle stages still omitted.
- `source/render/render_objects.c` `render_object_list` calls `object_get_level_of_detail_pixels`; cinematic movie stars
  get maximum detail. `source/objects/objects.c` `object_compute_node_matrices` updates bounding centre from animated nodes.
  Port previously culled walking clips against bind-pose origin/radius. Cinematic clips now retain per-triangle clipping
  without that invalid coarse rejection; soldiers submit before props spend the fixed PVR object vertex budget.
- `source/physics/collision_bsp.c` `collision_bsp_test_vector` -> `collision_bsp_test_vector_recursive` ->
  `collision_leaf_test_vector` tests leaf BSP2D surface references. `collision_surface_test_sphere` also tests surface edges.
  `collision_bsp_definitions.h` establishes surface/edge/vertex layout. Owned a10a surface 120, among others, is a two-sided
  cryo floor near (-54, 0, 0). Old DCCB v2 discarded all such surfaces; empty-to-empty hull traversal missed it.

Dreamcast adaptations:

- Screenshots show CPU saturated and model work around 58-68 ms. Stationary hangar vehicles now use Claude's existing
  baked cards even nearby; animated actors, including arriving Warthog, retain meshes. Only hangar vehicle atlases load in
  cutscenes, inside existing VRAM cap/reserve and loading boundary. Cards remain flat, fixed-pose approximations with view
  transitions and approximate depth. No authored spawn/destruction events changed. (Superseded 2026-10-18: vehicles
  default to Model everywhere, OpenCE `render_object_list` / Halo-64 vehicle models; hangar vehicles are meshes unless
  marked Card in the editor, and cutscenes load atlases only for Card actors.)
- DCCB v3 adds bounded triangles for authored two-sided surfaces, preserving v2 hull support. Sphere-face sweeps supplement
  existing ring-sampled solid hull. This avoids a full Xbox collision rewrite; exact rounded triangle-edge contacts and
  breakable-surface state remain unimplemented. Solid sheets remain solid; no synthetic floor added.
- Soldier budget starvation and stale animated bounds are confirmed code defects. Whether these explain every reported
  disappearance still needs emulator replay. No visual fidelity or frame-time improvement claimed without capture.

Validation: native collision regression covers both sides of a thin sheet, sphere/point hits, triangle-bounds false
positives, parallel motion, old crouch/step tests, and the owned cryo floor. Impostor tests cover forced parked cards,
locked hero meshes, and missing-card fallback. Dreamcast ELF builds successfully. Visual replay remains required.

## Half-closed gate crouch (2026-10-14)

- Report: Chief could not crouch under the half-closed gate after the cryo tube exit. Door table: `door blast half` (model tag
  2268, object 195, bsp a10a, starts position 0 power 0).
- Confirmed cause: `level.c` gave every door one box over the whole model bounds, so the gap under the gate was solid.
- OpenCE evidence: `bipeds.c biped_get_physics_pill` collides the player pill at a height that lerps standing -> crouching by
  `crouch` (0..1; ~3925 moves it by `runtime_crouch_transition_velocity`, 0.2 s), width = `collision_radius`. a10
  `characters\cyborg\cyborg`: standing collision height 0.70, crouching 0.50, radius 0.20 (camera 0.62 / 0.35). Machines carry
  their own `coll` tag (objects `collision_model`): the half gate's has a sill z -0.593..0.007 and a notched panel from
  z 0.55 to 1.3, so the gap is 0.55 over the door origin beside the 0.50 crouched pill.
- Fix, OpenCE collision baked unchanged: `tools/assets/convert_door_collision.py` writes `campaign/doorcoll.pak`, one DCCB per
  coll node of every door machine (a10, and each Alpha map through `build_map.py` step `door-collision`) (same BSP + two sided surface format as level collision), with the model-space ->
  node-space matrix from the model's default pose. Bake fails if a coll vertex lies outside the model bounds. Runtime:
  `collision.c coll_model_parse / coll_model_trace`, `devices.c devices_add_model`, `level.c add_door_boxes`. A door without a
  baked model keeps the old whole-bounds box.
- Standing collision height set to OpenCE's 0.70 (`COLL_HEAD` 0.30; was 0.75).
- Crouch blend and camera (OpenCE `bipeds.c` ~3925 crouch toward its target by `runtime_crouch_transition_velocity`, 0.2 s; `bipeds.c` ~1063 camera = lerp(standing 0.62, crouching 0.35, crouch) over the floor): `level.c` moves the head sphere (pill height) by (0.30 - 0.10) / 0.2 per second toward the target, held back by the ceiling trace while standing up, and `coll_eye_offset` places the eye at the OpenCE camera height (feet sphere centre is 0.2 over the floor). Eye is no longer the head sphere.
- Remaining differences: walk speed uses a flat 0.55 crouch factor, not the blended sneak speeds; the crouch input on a button shared with weapon swap is a 0.3 s hold (`CONTROLS_TAP_TIME`), not OpenCE's crouch control; door collision followed only the closed pose until the 2026-10-16 doors pass (below), which poses each collision node with the door animation. Still open: a door without an animation graph (`door blast closed`, `door blast half`) keeps its bind collision, as OpenCE; the baked clip being an overlay is unverified in game.
- Validation: `tests/test_door_collision.py` sweeps the real baked gate (feet and crouched head pass, standing head blocked,
  closed door blocks). Collision, devices and campaign integration tests pass; level, devices and collision compile for
  Dreamcast. Eye height test added to `collision_test.c`. Full Dreamcast ELF builds. Emulator replay required.

## Doors and device machines (2026-10-16)

- Report: doors and barriers in a10 did not open. Causes (data from `inventory.json` and `tags.pak`): only `door small`, `door jeff
  tube` and `door jeff tube burnt` are machine type 0 (door); `door blast`, `door small no glass`, `door airlock`, `door cryo
  chamber`, `door blast closed`, `door blast half` are type 1 (platform), which OpenCE never auto-opens. The port treated all 196
  doors as proximity doors with a 1.5 wu rule, slammed about 89 open-at-start doors shut, closed script-opened platforms again,
  ignored groups (`ship_power` is shared by 44 machines), ignored tag speeds and let the placement flags override the group
  initial value (OpenCE does the opposite).
- OpenCE evidence: `devices/devices.c` (`device_group_change`, `device_group_set_actual_value`, `device_add_scenario_information`,
  `device_update`), `math/real_math.c` `accelerate_to_position`, `devices/device_machines.c` `machine_update`, `objects.c`
  `object_compute_node_matrices`, `models/model_animations.c` overlay apply, `physics/collision_models.c`. Full table in
  [plans/doors/SPEC.md](../feature/DOORS_SPEC.md).
- Fix: DCAM v4 (machine rows, group table), `devices.c` ported to the OpenCE group model, six `CAMP_DOOR` aux events, `DCDV`
  device animation blobs, `anim_orient_overlay_continuous`, `pose_device` for drawing, `DCD2` door collision with per-node bounds,
  live pose refresh of the boxes. Adaptations 1-8: [docs/archive/campaign/CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) Devices.
- Validation run (host): `devices_test.c` passes (door small 0 -> 1 in 23 ticks, airlock 149, close 48 ticks after the biped
  leaves); `test_campaign_integration` drives all six aux events through the real `campaign_events`; `test_door_collision` and
  `door_collision_test.c` against the baked DCD2 gate (standing blocked closed, crouched passes, lifted panels pass, blast door
  blocks); a10 route at difficulty 1 and 3 passes (21 checkpoints). Full suite: 682 tests, one error left
  (`test_mapeditor_core.RealTextures.test_pak_decode_matches_the_exported_png`, a `decode_pvr` buffer error present before this
  work). `kos-cc -O2 -Wall -Wextra` compiles `devices.c`, `level.c`, `anim.c`, `campaign.c` with no warnings.
- Not done: Dreamcast link, dev image, any in-game check. Unverified: that the door position clip is an overlay; a10
  `space_battle` machines (radius 100) may auto-open from far away; the 15 unbound a10 rows.
- Remaining differences: biped spheres use the feet and one radius (0.45), only the player and the 32 resident actors open
  doors, every machine ticks (no PVS activity), no `locked` function, no door sounds or effects, no elevator carry, no controls.
