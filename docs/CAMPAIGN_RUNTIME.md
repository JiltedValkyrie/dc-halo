# Campaign runtime handoff

Scope: the full a10 escape, x10 -> seven playable BSPs -> x20 bridge handoff ->
x30 -> Thank You -> title, with story cutscenes rendered in-engine. The other
nine maps load scriptless Alpha packages (docs/MAPS.md). Project status:
[ROADMAP.md](ROADMAP.md).

Code covers this flow as a Dreamcast adaptation. Host route checks pass.
Full physical playthrough and hardware budgets still open. No claim of original
Halo script fidelity or measured 30 FPS.

## Runtime and assets

- `src/campaign.c,h`: bounded parallel script tracks, predicates, acknowledged
  events, scoped actor ledger, device state, value-only snapshots.
- `src/level.c`: movement/render integration, actor residency, doors, pause,
  checkpoint/death/retry, cinematic handoff and Thank You.
- `src/gameplay.c,h`: health/shields, bounded combat actors, factions, hitscan,
  grenades, pickups and persistent actor state.
- `src/devices.c,h`: the OpenCE device model (groups, power, position, machines,
  moving-panel collision) and checkpoint state. See Devices below.
- `src/cinematic.c,h`: reduced source camera/object/audio timelines, rendered
  in-engine. Compressed actor choreography still replaced by static poses.
- `src/dialogue.c,h`: streamed dialogue/music; `src/hud.c,h`: runtime text.
- `src/hud_layout.c,h`, `src/hud_sensor.c,h`, `src/hud_sound.c,h`, `src/hud_game.c,h`, `src/aim.c,h`, `src/aim_tags.c,h`: the OpenCE tag HUD
  (crosshair, weapon, grenade, shield/health, motion tracker, damage arrows, messages) and OpenCE aim assist, look curve
  and zoom. Source trace and departures: docs/HUD.md.
- `tools/assets/convert_campaign.py`: compiler from inspector evidence and
  relocated tag dependencies. No retail cache reread; no raw tag pack on device.
  A frozen dce-map-editor profile can disable or re-model spawns
  (`--profile`; `CAMPAIGN_SPAWN_DISABLED`).
- `src/map.c,h`: per-map disc root (`/cd/<map>`); the runtime reads the package
  from `<root>/campaign/<map>.dccp`.

Current `assets_build/a10/campaign/a10.dccp`: DCAM version 4, 111,392 bytes,
28 independent tracks, 126 oriented trigger volumes, 12 BSP switches, 233 source
actor starts, one row per machine placement (named and unnamed), device group table. Its header flags word sets
`CAMPAIGN_FLAG_A10_STAGES` (cryo and bridge stage gates hold BSP switches).
Runtime load checks version, table sizes, checksum, geometry, expression stack
depth, jump bounds and event operands.

Generated host audit: `assets_build/a10/campaign/runtime_audit.json`.
Contains source-node substitutions, actor bindings, thread gates and sound/music
dependencies. Keep it with build evidence; only binary runtime data goes on disc.

## Source route and gates

Source graph remains parallel. Track order in package is scheduler order, never
a claim that every encounter happens sequentially.

| Phase | Evidence retained | Runtime completion |
| --- | --- | --- |
| x10/opening | Source cinematic timeline; scenario player start; initially created encounter flags | Acknowledged scene, cryo teleport, cryo-tech spawn |
| Setup | Normal difficulty selects tutorial; other difficulties select fast branch | Controls exercise/briefing, correct setup global, bridge objective, checkpoint |
| a10a | Cryo explosion, containment and first-contact player volume waits | Independent source tracks; door actions and scoped actor placement |
| a10b/bridge | `bridge_trigger_1`, `bridge_all`, two-second delay, then `bridge_trigger_3` OR leaving `bridge_all` | x20, original `chief_basea10` teleport, bridge globals, escape objective |
| a10b/escape | Shooting and cafeteria trigger/AI predicates | Equipment event, encounters and checkpoint events |
| a10c | `bsp1,2`, airlock and flank volumes | Independent source encounters and door state |
| a10d | Loop, second airlock and knot volumes | Source encounter gates and checkpoints |
| a10e | `bsp3,4`, stairs, containment, lifepod and tunnel volumes | Source predicates, door changes and checkpoints |
| a10f | Tunnel exits, motion-tracker checkpoint, cryo search, explosion corridor | Source trigger gates and scoped actor placement |
| a10g/final | `bsp5,6`, final volume groups, scoped enemy counts | Final resolution then x30 and win |

Final track keeps exact source groups:

1. Enter `bsp5,6`; checkpoint; activate containment actors.
2. Any `final_trigger_1..4`; then `final_trigger_1` OR `final_trigger_5`.
3. `final_trigger_6` OR `final_trigger_11`; checkpoint; activate lifepod actors.
4. Any `final_trigger_7..10` OR `final_trigger_12`.
5. Wait for lifepod enemy count below three, then zero. Each wait has original
   `$delay_lost` timeout: 60 seconds. Kill designated remainder after waits.
6. Wait 45 source ticks (1.5 seconds), start final conversation, then wait for
   `end_trigger` OR `$delay_late` timeout (45 seconds).
7. Final door actions, x30, acknowledged win, Thank You/title.

No new mandatory kill-all rule. Reaching `end_trigger` alone cannot skip earlier
final gates. BSP transitions keep current player position; a volume-overlap latch
prevents immediate reverse transitions. `mission_bsp` preserves original closure
and power flags behind player.

## Preserved semantics

- Player trigger predicates use source oriented boxes, open boundaries and baked
  inverse basis. No world-axis box substitution.
- Boolean/arithmetic comparisons, scenario globals, difficulty, waits, finite
  timeouts, conditional branches and per-thread instruction position.
- Scoped AI datum encoding: encounter, platoon and squad stay distinct. Living
  counts use persistent activation/death ledger, including nonresident actors.
- `ai_strength` uses body vitality, excluding shields: each active body's health
  fraction contributes to the original actor count, with OpenCE's 0.001 bias.
  Scripted erase and death leave zero contributions in that denominator.
  Checkpoints retain the fractions even when actors leave the 32 resident slots.
- Explicit spawn/erase/kill, door position/power/automatic mode, equipment,
  objective, scene, teleport, checkpoint and win events.
- Event ID remains stable until acknowledgement. Failed asset/scene work must
  leave event pending. Checkpoint event must be acknowledged before snapshot.
- `sleep` evaluates duration once on entry. Sound-duration queries use remaining
  countdown from the source `snd!` longest-permutation timer, in 30 Hz ticks.
- Reduced `ai_conversation` lines now wait for each source sound timer before
  counting that line's post-speech delay and starting the next line. OpenCE
  `source/ai/ai_script.c:ai_scripting_conversation` starts the conversation;
  `source/ai/ai_communication.c:ai_conversation_line_begin` sets its delay timer,
  `ai_conversation_line_perform` waits for spoken audio to finish, then counts
  down that delay before advancing. `ai_conversation_status` reports active
  states 1-4, unable-to-begin 5, successful completion 6 and interrupted 7.
  The previous compiler queued all lines immediately and folded status to 5,
  letting mission waits pass before speech. The reduced sequence now substitutes
  6 after its compiled sound waits.
- `mission_containment_1` closes `containment_1_door_3`, then tests whether a
  repeated close returns false while waiting for `moving_crouch_success`.
  OpenCE `source/hs/hs.c:device_set_desired_position_evaluate` calls
  `source/devices/devices.c:device_set_desired_position`, which returns
  `device_group_change`'s boolean. That function returns false when the group's
  value already equals the requested zero. The compiler now folds this one
  source node to false after verifying the prior close event in the same track;
  other side-effecting predicate nodes fail conversion. The port does not model
  an automatic reopen between those two source calls, so this is a bounded
  Dreamcast script adaptation rather than a general device-set predicate.
- Single-player `volume_test_objects_all(players)` equals player volume test.
  No co-op claim.

Compiler rejects unknown required predicates/actions. Deliberate substitutions
are explicit allowlisted operations with owner/node audit records. This is not
support for all 189 opcodes in the original mission closure.

## Approximation limits

- Tutorial is look/shield/movement exercise. Original cryotube, assistant death,
  prompts and per-actor tutorial choreography not fully reproduced.
- NPC command-list arrival and witness/visibility checks can complete early.
  Player volume tests stay exact. Initial movement commands provide at most eight
  source waypoints per actor; later tactical routes and full navigation absent.
- Tactical migration, playfight/invulnerability staging, seating, special
  effects and many object-create/destroy actions omitted or use preplaced assets.
  See per-node audit before adding another shortcut.
- 233 starts are asset records. Maximum 32 combat actors resident at once;
  distant actor state survives unloading. Original spawn counts use deterministic
  source start selection with maximum listed difficulty count. `ai_erase`
  discards resident and dormant state; a later `ai_place` creates a fresh actor
  at that start and advances the original actor count. A repeated place while
  the same start remains alive cannot add a second simultaneous actor, unlike
  OpenCE's full encounter allocator.
- Moving residents select a cached `move-front` clip matching their idle
  seat/weapon entry; missing clips fall back to idle. OpenCE
  `source/units/bipeds.c` selects movement animation from throttle in its biped
  update, and `source/units/units.c` (`unit_animation_set_state`) resolves the
  matching state. The Dreamcast runtime uses DCN2 clip-name lookup and only a
  forward movement state. Turn, fire and death animation overlays remain absent.
- Body health and damage still use bounded kind defaults rather than per-tag
  OpenCE damage profiles. This Dreamcast combat simplification can change when
  the three a10 `ai_strength` waits trip, though they now respond to wounds as
  well as deaths. The source path is `source/hs/hs.c` (`ai_strength_definition`),
  `source/ai/ai_script.c` (`ai_scripting_strength`,
  `ai_scripting_count_internal`) and `source/ai/encounters.c`
  (`encounter_update_status`, `encounter_detach_actor`), plus
  `source/ai/actors.c` (`actor_erase`, `actor_died`). The source computes
  average body vitality and subtracts 0.001. Scripted erase routes through
  actor death and keeps original count. The a10 airlock waits are in
  `assets_build/a10/campaign/scripts.json`.
- Bridge crew placements retained; captain staging handled by reduced cinematic.
  Runtime grants pistol after x20; original shooting-area equipment event remains.
- Door collision uses baked `campaign/doorcoll.pak` (DCD2) collision-model nodes, posed with the door (see Devices). Per node
  the converter takes one BSP as OpenCE `physics/collision_models.c` `collision_model_test_vector` (:184-221) does:
  nodes with an invalid region (NONE, or 8+ per `collision_node_region_valid`) are skipped, the permutation is 0 (see Object
  collision), an empty bsp3d is skipped. A missing baked model keeps the whole-bounds fallback (node 0, no animation).
  Named source IDs retained; unnamed machine IDs follow the named ones (a10 needs 522 of 640). Flag bit 0 means door
  collider (path has `\doors\`), bit 1 means not machine flag bit0 (kept for the editor; the runtime uses `type` and
  `machine_flags`).
- Script position changes do not disable automatic operation (OpenCE has no such rule). Tunnel door 68 closes by script,
  then proximity opens it again. The runtime writes the actual position back to the campaign state every frame.
- Conversation variant 1 chosen; the compiler serializes lines with source
  longest-permutation timers because the Dreamcast voice stream does not expose
  OpenCE's actor speech status. This can hold a script longer than an actual
  chosen permutation, and the source call's asynchronous overlap with later
  script actions is reduced. Actor selection/interrupts remain omitted; status
  still folds to completed after the compiled line sequence. Music alternate
  layers omitted.
  Original spoken subtitle transcript not reconstructed from tag filenames.
- Scene camera keys, BSP changes and audio use source evidence; static actor
  poses, attachment/choreography omissions remain visible. `CAMP_MOVIE` is legacy
  enum spelling for in-engine scene handoff; campaign does not require video.
- Checkpoints are RAM snapshots. VMU campaign persistence not implemented
  (planned as M6, see ROADMAP.md); absence of VMU does not block play.
  Settings persistence remains separate.

## Devices (doors, platforms, gears)

Status (2026-10-16): coded, host tests green except one pre-existing editor texture-pak test (unrelated), Dreamcast compile of `devices.c`, `level.c`, `anim.c` and `campaign.c` clean. Dev
image `out/halo-dce-dev.cdi` built, not booted. Spec and OpenCE evidence table: [plans/doors/SPEC.md](plans/doors/SPEC.md).

OpenCE (confirmed in source, `D:/Workspace-Claude/game-decomps/xbox/OpenCE/source/`):

- `devices/devices.c` `device_group_change` (:756-801) and `device_group_set_actual_value` (:592-628): a group has one value.
  The "desired" path stores it (false if unchanged or change-once already used) and members ease toward it; the "actual" path
  snaps every member (position = value, velocity = 0).
- `device_add_scenario_information` (:1028-1073): the group's initial value wins. Placement flags (initially open, initially
  off) only seed ungrouped devices, through a new runtime group. Scenario group i is runtime group i.
- `device_update` (:426-540) and `math/real_math.c:3051-3141` `accelerate_to_position`: power eases by `A_pow/V_pow`, position
  by `lerp(dep, pos, power)` velocities, after `delay_ticks`. Depowered velocity 0 freezes a door (OpenCE's only lock). The call
  passes (A, V) into parameters named (maximum velocity, acceleration); the port keeps the call-site meaning and says so in a comment.
- `devices/device_machines.c` `machine_update` (:184-358): gear spin; type-door auto-open every 4th tick (`(tick + id) & 3`)
  by bounding-sphere overlap with root bipeds; one-sided rule; close after `door_open_ticks` at exactly 1.0. Platforms (type 1)
  never auto-open; only scripts and groups move them.
- `objects/objects.c` `object_compute_node_matrices`, `devices.c` `device_preprocess_node_orientations` (:352-424),
  `models/model_animations.c:1297-1337`: pose = default node orientations plus the device overlay (antr `devices[0]`: position
  clip, power clip) at `frame = (reversed ? 1 - pos : pos) * (loops ? N : N - 1)`.
- `physics/collision_models.c`: each collision node is tested in its current matrix space, so panels collide where drawn.
- `game/game.c:357-391` `game_tick`: `hs_update` (scripts set groups) runs before `objects_update` (device and machine updates).

Port:

- Package: DCAM v4 (see [ASSETS.md](ASSETS.md)). A row carries type, flags, groups, the tag's per-tick velocities, delay, open
  ticks, bound offset and radius, activation radius and graph tag. `devices_load_scenario` (called from `campaign_begin_state`)
  builds the scenario groups first, then a runtime power group and position group per ungrouped device (initial from the
  placement flags). Position and power take the group value.
- `src/devices.c`: `device_tick` (power ease, A/V lerp by power, delay ticks, velocity clamp, `accelerate_to_position`) and
  `machine_tick` for every valid device at 30 Hz, at most 4 ticks per `devices_update`. Auto-open needs `bound` (placed in the
  loaded BSP). `devices_trace` no longer skips an open door; boxes use the live `to_node`.
- Events (`CAMP_DOOR`, `campaign_event_t.aux`):

| aux | Script call | Runtime |
| --- | --- | --- |
| 0 | `device_set_position` | `devices_set_desired_position` (group change) |
| 1 | `device_set_power` | `devices_set_power` (device and power group) |
| 2 | `device_operates_automatically_set` | `devices_set_automatic` (machine flag bit0) |
| 3 | `device_set_position_immediate` | `devices_set_actual_position` (group snap) |
| 4 | `device_group_set` (b = group) | `devices_group_set` |
| 5 | `device_group_set_immediate` (b = group) | `devices_group_set_immediate` |

  `campaign_ack` writes only certain values: aux 1 power, aux 3 and 5 position. Positions from aux 0 and 4 come back from the
  per-frame write-back of `devices.dev[]` into `campaign.state`.
- Frame order in `level.c`: build the biped list (player plus living actors), `devices_update`, `devices_refresh_poses`,
  write-back, then `gameplay_update`, then `campaign_update` / `campaign_events`.
- Posing: `load_anims` reads a `DCDV` blob (key `0x20000000 | antr`) per machine graph. `pose_device` = `anim_orient_bind`
  (model default orientations), position overlay (`anim_orient_overlay` when the tag says not interpolated, else
  `anim_orient_overlay_continuous`), power overlay at `N * power`, `anim_world`, `rig_skin`. One function serves drawing and
  collision. `devices_refresh_poses` re-poses the boxes of devices whose position changed, and once for all after `load_models`.
- Drawing: a device is a mesh whenever it is not at rest, closed and powered (`device_posed`); the old "hide at 0.9" rule is gone.
  Posed devices are `locked` so the impostor chooser never turns them into a card. `prop_requires_card` no longer matches doors.

Dreamcast adaptations:

1. Biped spheres for auto-open: centre = biped origin (feet), radius `DEVICE_BIPED_RADIUS` 0.45 (cyborg; elite .44, grunt .48,
   captain .40; tag x offsets <= 0.15 ignored). Only the player and the 32 resident `gameplay.actors[]` open doors (OpenCE: every
   root biped). Constraint: actors are slots without tag data. Enemy for the one-sided rule: faction >= `GP_COVENANT`.
2. Every valid machine ticks at 30 Hz (OpenCE ticks PVS-active objects only), so a far scripted door finishes sooner.
   Constraint: no object activity model.
3. No `locked` shader function, no door effects or sounds (F3), no elevator riding (F2), no controls (F1).
4. A door model is a card only at rest, closed and powered, otherwise a mesh. A posed door between `MODEL_FAR` and `CARD_FAR`
   still draws as near mesh. Constraint: PVR vertex budget (door meshes 888-2016 triangles).
5. DCN2 has rotation and translation only; the d40 bashed door's scale channel is dropped (one melee door).
6. Node collision is refreshed only on ticks where a device moved (OpenCE relinks the same way). A door without a graph
   (`door blast closed`, `door blast half`) keeps its bind collision, as OpenCE.
7. Script events apply at the next 30 Hz device tick (one tick later than OpenCE's `hs_update` -> `objects_update`).
8. Non-door machines get no collision (`doorcoll.pak` bakes `\doors\` models only); OpenCE collides every machine's coll tag.

Smaller differences: `devices_set_power` clamps to 0..1 (OpenCE stores it raw). A model whose graph node count differs from its
model stays in bind pose. 15 a10 door rows (ids 413-427, 462-465) lie in no BSP chunk bounds, have no `.pl` row and stay unbound.

Open (see ROADMAP D): a10 `space_battle` type-door machines (bounding radius 100) auto-open whenever the player is within about
100 wu (placement flags unchecked). The baked door clip must be an overlay (`anim_is_overlay`) or the pose silently stays bind.
Node and clip correspondence is unverified in game. Follow-ups F1-F5 are in the ROADMAP.

Tests: `tests/devices_test.c` (accelerate values, delay, auto-open, stagger, close after open ticks, shared groups, change-once,
snap, one-sided, biped cap, live `to_node` trace), `tests/campaign_test.c` (the route driver owns the proximity rule),
`tests/test_campaign_integration.py` (all six aux events through the real `campaign_events`), `tests/door_collision_test.c` and
`tests/test_door_collision.py` (DCD2, 88 B parts, synthetic lift skins), `tests/anim_test.c`, `tests/test_scripted_impostors.py`.

## Flashlight

Baked BSP light leaves some a10 corridors near black, so the Chief carries OpenCE's integrated flashlight. The logic is `src/flashlight.c`
(portable, host tested by `tests/flashlight_test.c`); `level.c` owns the instance and adds the term to vertex colours.

OpenCE source: `units.c:6160-6265` (integrated light power ramps up 1/6 and down 1/24 per 30 Hz tick, advanced only by game ticks),
`first_person_weapons.c:689-720` (light at the weapon's flashlight marker), `object_lights.c:1669` (attenuation `1 - (d/r)^2`),
`object_lights.c:1815` (`lights_render_diffuse`: lights BSP and objects), `hud_unit.c:879` (aux meter flag).

The `ligh` tag `characters\cyborg\flashlight_cyborg` was read (`tools/assets/halotags.py dump ligh`): radius 6.0 wu, falloff angle
0.349066 rad (20 degrees, full strength), cutoff angle 0.785398 rad (45 degrees, light ends), colour white, flags 25 (dynamic, supersize in
first person, is first person flashlight; `dont_light_own_object`, bit 2 of `object_lights.c:195-202`, is NOT set). `FLASHLIGHT_RADIUS`,
`FLASHLIGHT_COS2_INNER` (cos^2 20 degrees) and `FLASHLIGHT_COS2_OUTER` (cos^2 45 degrees) in `flashlight.h` come from it, and the beam is
white. `FLASHLIGHT_STRENGTH` (0.85, the peak added to each channel) is a Dreamcast choice: OpenCE multiplies N.L diffuse by the light
colour, the port has only a vertex colour to add to.

Dreamcast adaptations, all because the PVR has no per-pixel or dynamic lights and the pad has no free button:
- The cone is added to vertex colours in `draw_chunk` (BSP) and `draw_part` (actors, scenery): Gouraud, so the beam is as coarse as
  the triangles. Additive surfaces (shader kind 2: fog, shafts, glow) take neither the beam, the floor nor part of the darkness sample,
  because black there means "adds nothing".
- The first-person gun and arms are NOT lit. OpenCE would light them (the flags above lack `dont_light_own_object`). Reason: the light starts
  at the eye, not the weapon marker, so the gun sits well inside the full-strength cone under 1 wu from the origin and a vertex-colour
  beam would saturate it to white. Remaining difference: the gun does not brighten with the light.
- The OpenCE toggle (Xbox White button) is replaced by an automatic switch: the mean baked luminance of the vertices drawn within
  3 wu of the eye (needs 8 in a frame, otherwise the state is held) is low-passed (rate 3 per second, about 0.33 s) and turns the light on
  below 0.12 and off above 0.22 (`flashlight_update`). No battery (OpenCE's drain is 2 minutes; its `lasts forever` unit flag is the
  closest behaviour), no AI "bright player" perception (`actor_perception.c:4067`). Thresholds are unmeasured on hardware.
- A small ambient floor (`FLASHLIGHT_FLOOR`, 0.10 on the brightest channel, hue preserved, gain at most 6, pure black becomes grey 0.05).
  OpenCE has no ambient floor; this is a departure so the beam has something to show before the light ramps up. It applies in campaign
  walk mode only: cinematics, the debug fly viewer and the space exterior render the baked colours unchanged.
- State resets on level entry (`flashlight_reset`; a checkpoint retry re-enters `level_view`, so it resets too), and the frame timer restarts after pause (`render` zeroes `flash_last_ms` while `pause_active`) so the first frame back has dt 0: power does
  not advance while paused, as in OpenCE.
- The HUD flashlight meter (`hud_layout.c:763`) draws, full, once the power has ramped to 1 (`hud_unit.c:879`: `integrated_light_power == 1`),
  so it lags the switch by up to 6 ticks and vanishes as soon as the power starts to fall, as in OpenCE.

Constants to tune on hardware: `FLASHLIGHT_*` in `flashlight.h`.

## Object collision (scenery, controls, light fixtures)

Status (2026-10-16): coded, host tests pass, ELF links. Not booted; `objcoll.pak` must be built (`object-collision` step in
`build_map.py` / `build_a10.py`) and staged first. Without the pak scenery stays walk-through, as before.

OpenCE (confirmed in source):

- `physics/collisions.c` `collision_test_vector`: structure first, then objects; the nearest hit wins. Player and biped
  traces include objects (`collisions.h` `_collision_test_for_bipeds_living_flags` 0x20C3A0).
- `physics/collision_models.c` `collision_model_test_vector` (:184-221): per node with a valid region, one BSP
  `bsps[PIN(region_permutations[region], 0, count - 1)]`, skipped when its bsp3d has no nodes. Node count is
  min(collision nodes, object node matrices) (`collision_model_instance_new`, :60-79).
- `objects/objects.c:3931` `object_new_from_scenario` skips placements with `_scenario_object_placement_not_automatic_bit`;
  only a script's `object_create` makes them.

Port:

- `tools/assets/convert_object_collision.py` bakes each palette object of kind 0, 6 or 7 that has a collision model into
  `campaign/objcoll.pak` (layout in [ASSETS.md](ASSETS.md)), keyed by render model tag, and prints a census per palette
  object (placements, coll tag or "none (walk-through)", parts, multi-permutation nodes). Scratch census: a10 10 models /
  14 parts, a30 7 / 14 (pines, granite boulders), b30 17 / 23. Shrubs, saplings and `tree_leafy_medium` have no coll tag
  and stay walk-through, as in OpenCE. When two palette objects share a model with different coll tags the first wins.
- `src/collision.c`: `coll_trace` runs the level BSP (`trace_tree`), then an optional hook (`coll_set_extra`) and keeps the
  nearer hit. So `coll_trace_body*`, `coll_slide*`, `coll_ground`, `world_trace` and weapon hitscan all see objects. The
  hook also runs with no level BSP loaded; it never runs inside itself or from `coll_model_trace`.
- `src/objcoll.c` (host testable): loads the pak (every blob bounds-checked and parsed), keeps instances
  `{pos, world->model rotation, 1/scale, world AABB}`, buckets them in a 4 wu XY grid (`OBJCOLL_CELL`) and walks only the
  cells the swept sphere reaches. A trace goes to model space, through each part's `to_node`, into `coll_model_trace`, and
  the normal back. SH4ZAM dot, FIPR, inverse and floor.
- `src/level.c`: `level_campaign` loads the pak after `doorcoll.pak` (a10 and Alpha maps). `add_object_collision` runs in
  `load_models` inside the campaign, non-cinema block after the door boxes: each static placement of kind 0/6/7 whose
  model has an entry is added with its position, rotation and scale, hidden placements are mirrored, then the grid is
  built and the hook set. `unload_bsp` clears the hook and instances; `level_set_map` frees the pak.
- Machines keep `doorcoll.pak` through `devices_trace`. `door_blast_collision` (a10, b30) is scenery, so it collides through
  objcoll; it is a different object from the doors, nothing counts twice.

Departures (Dreamcast):

- Permutation 0 per region, to match the renderer. OpenCE picks a random permutation per region at `object_new`
  (`objects.c:3627` -> `object_choose_random_region_permutations`). Real cases: the a30 granite boulders and
  `c_field_generator` (5 permutations); the census flags them.
- Script-created (`not automatic`) placements: the port has no `object_create`, so they stay drawn but never become
  solid. The pak lists them (model tag + position, matched within 0.001 squared) and `add_object_collision` skips them.
  On a10 that is 23 rows with collision (barricade, pelican, `door_blast_collision`, x10 props). Alpha maps already drop
  them at conversion (`--skip-not-automatic`).
- Hidden state is mirrored once at build. Only pickups and cutscene stand-ins hide at run time, neither collidable. A
  future feature that hides kind 0/6/7 placements must call `objcoll_set_hidden`.
- Campaign gameplay only, like doors; the debug viewer and cutscenes have none. No collision for the editor's model swap
  unless the new model is some palette object's model with a coll tag.
- Uniform placement scale only (`placement_t.scale`); the sweep is exact in scaled space.

Tests: `tests/test_object_collision.py` (`object_collision_test.c`), `tests/test_object_collision_convert.py`,
`tests/test_object_collision_level.py`, `tests/test_collision.py` (hook), `tests/test_door_collision.py`.

## Verification

```powershell
python tools/assets/inspect_campaign.py --map a10
python tools/assets/convert_campaign.py --map a10
python -m unittest discover -s tests -p test_campaign_conversion.py -v
```

Converter also needs converted BSP chunk bounds and audio manifest. Full builder
orders those dependencies and validates staged assets.

Eleven campaign test cases pass. Actual C runtime compiled with `-O2`,
`-ffast-math`, `-Wall`, `-Wextra`, `-Werror`. Coverage:

- Rotated trigger geometry and degenerate rejection.
- Exact AI scope encoding, unknown required predicate rejection and sound-tag
  class binding; scripted sound waits from the source tag timer; conversation
  line waits; the containment repeated-close fold.
- Editor profile spawn overrides (disabled and re-modelled spawns).
- Deterministic real-source package; truncation, checksum and NaN rejection.
- Pending event stability, duplicate/wrong acknowledgement rejection, branch
  gates, snapshot restore/rejection and fresh campaign reset.
- Enemy-count completion and original timeout fallback; BSP transition latch.
- Real a10 route on Normal and Legendary, no manual stage/PC changes: all seven
  BSPs, 22 acknowledged checkpoints per run, all three scenes exactly once,
  final win. Save/restore performed at every checkpoint.
- Level select: sections 1-5 of the real package each start on their own BSP
  with the earlier scripts finished.

Route driver visits source trigger centers and supplies simulated completed
combat, automatic door proximity and acknowledged presentation. It proves script
progression across the authored itinerary. It does not prove physical walking,
real enemy behavior, scene images, audio timing or Dreamcast frame rate.

Dreamcast ELF integration build passed during implementation. Hardware/emulator
acceptance still needed: uninterrupted title-to-escape run, death/retry under
combat, watched/skipped scenes, two consecutive campaigns, door/crouch passages,
peak RAM/VRAM/AICA use and worst encounter frame time. Status of that
evidence: [ROADMAP.md](ROADMAP.md).
