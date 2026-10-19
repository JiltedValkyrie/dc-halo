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
  A frozen dce-map-editor profile can disable, re-model or LOD-pin spawns
  (`--profile`; `CAMPAIGN_SPAWN_DISABLED`, flags bits 1-2 `CAMPAIGN_SPAWN_LOD_SHIFT`: 1 high, 2 low, 3 rejected).
- `src/map.c,h`: per-map disc root (`/cd/<map>`); the runtime reads the package
  from `<root>/campaign/<map>.dccp`.

Current `assets_build/a10/campaign/a10.dccp`: DCAM version 5, 160,652 bytes,
72 tracks (45 running from the start or by stage, 27 dormant scripts a `wake` starts), 126 oriented trigger volumes, 12 BSP switches, 233 source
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
| Setup | Normal difficulty wakes `tutorial_setup`, any other `fast_setup` (mission_a10) | The scripts themselves, compiled (see "The opening: tutorial_setup and fast_setup"), then the bridge objective and a checkpoint |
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

- The tutorial and fast_setup run as scripted (see "The opening" below). `unit_open cryotube_1` plays the source `stand opening` clip on the tube; `unit_exit_vehicle player0` plays Chief's `CT-driver exit` clip from the tube's `driver` marker. This is render-only because the cryotube has no a10 vehicle simulation. `unit_close` returns to bind pose because the OpenCE cryotube graph has no closing clip. The source trace is OpenCE `source/units/units.c::unit_open` and `::unit_try_and_exit_seat` (slot 8), with the clips and seat marker in the a10 cryotube vehicle tag and cyborg animation graph.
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
  forward movement state. The turn overlay remains absent; the fire overlay, pings and death clips are M4 (see "Actor and player death (M4)").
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
  still folds to completed after the compiled line sequence. Music alternates
  are played (see the table below).
  Original spoken subtitle transcript not reconstructed from tag filenames.
- Scene camera keys, BSP changes and audio use source evidence; static actor
  poses, attachment/choreography omissions remain visible. `CAMP_MOVIE` is legacy
  enum spelling for in-engine scene handoff; campaign does not require video.
- Checkpoints are RAM snapshots; quitting to the title, abandoning and winning write the last one to the VMU (`HALOSAV`, [SAVEGAME.md](SAVEGAME.md)),
  and CONTINUE reads it back. Absence of a VMU does not block play. Settings persistence (`HALOCFG`) remains separate.

## Actor and player death (M4)

Status (2026-10-16): coded and host tested; goes into the dev image at the next rebuild, waiting for the user's boot test (ROADMAP.md
"Death, pings and corpses"). OpenCE evidence, adaptations and the departure list: [WEAPON_AUDIT.md](WEAPON_AUDIT.md) "M4 (2026-10-16)". This
section is the runtime state and the lifetimes.

**Actor death.** `gameplay_damage_actor_ex` (`src/gameplay.c`) takes a `gameplay_hit_t` (travel direction, point, part, kind, flags, source);
`gameplay_damage_actor` is the NULL-context wrapper (tests, `CAMP_KILL`, `AI_ATOM_DIE`: a scripted kill records no direction, side BACK,
part gut, and the body is not turned, as OpenCE's zeroed `damage_data` does). `CAMP_KILL` and `AI_ATOM_DIE` (through `ai_world_t.combat`) pass
the level's combat world, so the death event reaches `combat_event` and a scripted kill gets its corpse, death clip and weapon drop. A lethal hit
that depletes the shield or carries `GP_HITF_FORCE_HARD` is a hard kill (`units.c:6582`). On a kill the death record (`death_dir`, `death_side`,
`death_part`, `death_hard`, `death_kind`, `death_flags`, `death_source`) is stored on the actor **before** `GP_EVENT_ACTOR_DEAD` is emitted.
`combat_event` then calls `actor_death_start` -> `body_start` (`src/level.c`): table row `((2 + hard)*4 + side)*11 + part` of the actor's
`DCDA`, the permutation walked once with the gameplay random stream (`anim_damage_pick`), the direction reset to FRONT when the clip is the
front entry's chain, the facing turned to the damage, a 3-tick blend from the pose the unit was in, a body added to the corpse pool. Where the
table has no clip (or a silent / no-ping kill, which nothing sets yet) the stand seat's `landing-dead` clip plays with the 6-tick state blend
and the weapon falls at once. A model with no `DCDA` row keeps the old death: the idle pose rolled 90 degrees, gone after 1 s.

**Dying time.** The four hard-coded one-second constants are gone. `gameplay_set_death_duration` sets the actor's `death_duration` to the clip
length (frames / 30). `gameplay_actor_dying` (dead and `death_age < death_duration`) drives `gameplay_danger_near_player` (and so
`game_all_quiet` and the autosave gate, OpenCE `any_unit_is_dangerous`, `units.c:2322`); `gameplay_actor_death_done` frees the slot
(`gameplay_spawn` reuse, `populate_actors` suspend). Clip lengths on a10: marine s-kill 40-68 frames, h-kill 40-60, elite s-kill 66 (back and
front) / 37 / 42, h-kill 44-54, grunt s-kill 40-41, h-kill 30-50, i.e. 1.0-2.3 s.

**Hold and slide.** The body plays its clip once and rests on frame `count - 2` (`corpse_hold_time`); frame `count - 1` is never shown
(`units.c:10351-10391`). `corpse_step` applies the clip's `frame_info` once per 30 Hz tick for frames 0..count-2 (dx forward, dy left, dyaw;
world units per tick) through `actor_move`, so a falling body slides along the BSP and doors; the last frame's info is never applied.
The player's body does not slide (`uses_player_physics`).

**Fire overlay.** On `GP_EVENT_ACTOR_SHOT` (`actor_fire_start`) an actor whose graph has a `DCFA` row plays its weapon label's fire-1
overlay (full weight, frames 0..count-2, one frame per tick); it is refused while the actor is in a hard ping or dead, restarts on the next shot,
and loops while the actor moves (OpenCE `unit_animation_overlay_action_loops`, CONFIRMED as code). Elite rifles, the needler and the sword have
no fire-1 clip and show none.

**Pings.** `GP_EVENT_ACTOR_PING` marks a pending ping; `sync_actor_models` starts it at its own tick. Soft ping: an overlay at frame 0, full
weight, cleared when its counter reaches the last frame, with the per-biped interrupt gate (marine 0, elite 0, cyborg 9 ticks). Hard ping: the
base clip with a 3-tick blend, the unit turned to the damage, back to idle or move at the end of the clip with a 6-tick blend; the
gate (marine 9, elite 15, grunt 6 ticks) is freed with `gameplay_ping_finished`. Which hits ping (OpenCE `unit_ping_animation` :6542-6586):
`current_body_damage` (fraction of max vitality, +damage/max, clamped to 1.0, falls 1/60 per tick from the tick after the hit; shield
damage is 1.0 while the shield holds) above the soft threshold, hard above the hard threshold (marine 0 = any body damage; elite 0.3 or a
broken shield; grunt 0.25; grunts have no soft ping clip, the cyborg no hard ping clip), forced hard by a shield break.

**Animators.** Each actor owns a 28 B animator inside `gameplay_actor_t` (base clip, overlay, blend). `sync_actor_models` advances it by the
gameplay tick delta (no `tick % frames`); idle <-> move blends over 6 ticks (new: before, the clip switched), loops use the clip's loop
frame, a clip starts at frame 0 on a switch. A mid-fight suspend by `populate_actors` restarts the animator in idle.

**Weapon drop.** `weapon_drop_delay_ticks = max(1, random_range(n/4, n/2 + n/4))` with n the clip's frame count (0 for the seat fallback);
`level.c` queues the drop (`weapon_drops[]`, one per actor slot) and spawns the pickup when due; a BSP unload spawns the pending ones, a
revert or new game discards them. The port has no other items to drop.

**Corpse life.** The pool holds 16 bodies, slot 15 reserved for the player, 15 for actors. A body stays until the pool needs its slot (the
oldest body that was not drawn in the last 8 frames first, else the oldest), a BSP unload, a checkpoint restore or a new game
(CHECKPOINT_AUDIT.md). A `CAMP_SPAWN` that re-places the id of a body replaces that body in place instead of deleting it. Bodies are drawn
as extra placements (never as cards, no 22 wu bind-pose fallback, they obey the normal draw range), skipped by `update_placement_anims` and
`capture_held`, and do not take part in any gameplay test: a dead actor is out of hit tests, aim, AI and doors (OpenCE keeps hitscan and
projectile hits on corpses; not ported).

**Player death.** On `GP_EVENT_PLAYER_DEAD` (`player_died` in `level.c`, in the tick of the death) the first-person weapon, input and HUD
panels stop at once (messages stay), the lethal hit's flash and rumble are wiped, and the player's body (the Chief,
`characters\cyborg\cyborg`, graph 1393, loaded with the BSP: 824 KB) is added to the reserved pool slot and plays the cyborg's s-kill row (always
s-kill: `hard_death_threshold` 0; front gut = clip 102, 69 frames) of the damage's side, part gut. The world and `campaign_step` keep running
while the player is dead (OpenCE `game_tick` has no gate; the port skipped them before); autosave stays blocked. A dead player has no unit
(`players.c:815`, `hs_players` lists nobody), so `campaign_t.player_absent` makes the player volume tests, the BSP switch volumes and the can-see
predicates false, and a pending BSP / movie / win / teleport event waits for the revert. A body killed in the air is snapped to the floor. The dead camera
(`src/deadcam.c`, `dead_camera_frame`, drawn by `render()` in place of the first-person view): runs in **real** frame seconds; focus = the body's
pelvis (node 0 times (-0.02, 0, 0), the bounding-sphere centre) every frame; the first frame snaps to distance 0.5, then eases (the observer's
quintic, closed form `10u^3 - 15u^4 + 6u^5`) to a random 2..6 wu over 3 s; fixed random yaw, pitch 27..63 degrees down, FOV 70; the
distance is clamped by a ray from the focus with 0.02 spare. The revert is a **game tick counter** (`src/death_timer.h`, on
`gameplay.tick`): 92 ticks (3.067 s) from the death tick (`main.c:main_death_timer_expired`), counting only while the game runs (a pause
extends it), reset by `player_death_reset` (a god-mode revive, every restore, a new game, a BSP unload, leaving the level); then level
status 5 runs `restore_checkpoint`, or `campaign_begin_state` when there is none. The two timers (real-time camera, 92-tick revert) can
drift by about 0.07 s, as in OpenCE. "YOU DIED - RETRYING" and the red rectangle are removed (OpenCE has neither). If the Chief's body
cannot be loaded (no cyborg tags, no `DCDA` row on a map not rebuilt, `MAX_GRAPHS`, RAM) the camera-only dead camera runs, focused on the
eye the player died at, and the console says so.

Remaining differences from OpenCE (the full list is in WEAPON_AUDIT.md): the part comes from the hit height, not the struck collision node;
no limp body physics; no airborne death; no root motion for a hard ping; a body carries no fire overlay (OpenCE clears it at death too) and no
soft ping (OpenCE keeps it); bodies are not checkpointed and cannot be hit.

## Actor and player vitality (2026-10-17)

Evidence, numbers and departures: [WEAPON_AUDIT.md](WEAPON_AUDIT.md) "Difficulty, enemy fire and headshots (2026-10-17)". The campaign layer sees
these changes (CONFIRMED by reading `level.c`; coded and host tested, not booted):

- **A campaign needs `weapons.bin` v4.** `level_set_map` refuses a campaign whose `weapons.bin` is missing or not v4 ("weapons.bin missing or
  outdated: restage the assets"); the non-campaign test maps keep the built-in pistol and rifle. Restage after the v4 export.
- **Every spawned actor is linked to its variant** (`gameplay_set_actor_variant_tag` in `populate_actors`, also on a respawn after a suspend):
  max body and shield are the variant's resolved vitality times the enemy or friend row. `CAMP_ACTOR_HEALTH` (`units_set_current_vitality` on an actor)
  is the absolute value over the unscaled variant maximum, capped, times that row (`scripted_actor_health`); the shield is set to 0. Actor health in
  `gameplay_actor_t` and in the persistent records is therefore in scaled units; an older save is clamped to the new maximum on link.
- **The player's maxima.** `CAMP_PLAYER_MAX` sets `gameplay_set_player_max`; a new game, map reset or `campaign_begin_state` returns to the cyborg's
  75 / 75; a save restore passes the saved maxima. The percent math of `CAMP_PLAYER_CURRENT` divides by the unscaled script maxima, as
  `unit_scripting_commands.c:93` does.
- **Instant kills.** A pistol or sniper head shot sets `GP_HITF_KILLED_INSTANTLY` in the actor's `death_flags`; `aivox` reads it for the death line.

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
  Posed devices are `locked` so the impostor chooser never turns them into a card. Machines are never cards (`placement_may_card`); `prop_requires_card` is gone (2026-10-18).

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

## Player collision: flank bumps (src/collision.c `trace_tree`, `slide`)

OpenCE evidence: `units/bipeds.c` `biped_update_physics` (:2371) calls `physics/collisions.c` `collision_move_pill` (:1553),
which gathers `collision_features.c` features: vertex spheres, edge cylinders and surface prisms. `collision_features_from_edge`
(:362-385) keeps only convex edges, so concave seams never catch. A pill therefore deflects off a rib, a bulkhead frame or the
far jamb of a recess instead of stopping on its face. OpenCE has no step-up height.

Port problem: the sphere is 12 ring points plus two poles, each a point walk on the BSP, and the hit normal is the plane normal.
A flank point meeting a shallow rib or a recess jamb head-on gave a normal square to the travel, so the slide had no tangential
part and the player stopped (a10 jeffrey tubes, ribs between bulkhead frames).

Dreamcast adaptation (concrete limit: no per-feature sphere/cylinder sweep in the per-frame budget, and the DCCB data has no
edge or surface data to build features from). Two rules, both only for ring points 60 degrees or more off the horizontal travel
direction and only when the hit normal is within ~37 degrees of square to it:

1. The point retries pulled in to 70% of the radius. Bumps up to 0.06 wu (0.18 m) deep slide past. Front points and the
   start-in-solid test are unchanged, so walls still stop the body at the full radius and diagonal pressing cannot ratchet in.
2. If the retry still hits (a recess or deep frame), the trace reports `push` (away from that flank) and `slide()` moves the
   body sideways by that move's length once per slide, like an edge cylinder pushing OpenCE's sphere off.

Remaining differences: no real edge normals, scenery (`objcoll.c`) gets rule 1 but not rule 2 (the push is model space), and
rule 2 needs a few frames to clear a recess. `COLL_STEP` step-up is untouched. Tests: `tests/collision_test.c`
`wall_bump_regression` (rib, recess, deep rib still blocks).


## a10 script gaps filled (events and predicates added after `CAMP_RUMBLE_STOP`)

`convert_campaign.py` used to drop about 50 hs operations (`optional` allowlist, `runtime_audit.json`). These are now real. Each row:
OpenCE source, what the port does, what stays different.

| Op | OpenCE | Port | Difference |
| --- | --- | --- | --- |
| `activate/deactivate_team_nav_point_flag` | `hud_nav_points.c` :140, :639, :678, :900; `hs.c` :14672 | `CAMP_NAV_ON/OFF`, 4 slots in `campaign_snapshot_t`, `hud_nav_place`/`hud_nav_render` (docs/HUD.md) | flag kind only; the object kind (a30, a50, b30) waits for the generic compiler |
| `effect_new` | `hs_library_external.c` :717 | `CAMP_EFFECT`: the effect tag's first `snd!` and damaging `jpt!` cutoff radius are resolved by the converter; `fx_explosion` plus `sfx_play` (volume and pan by the flag's place) | one fireball per effect; no shock wave, decal, debris, light or damage (the a10 scripts `ai_kill` the staged crew themselves). `lifepod device explosion` and `space beam` effects are only reached by the woken lifepod scripts |
| `object_cannot_take_damage`, `object_can_take_damage`, `unit_doesnt_drop_items`, `units_set_current_vitality` | `damage.c` :758; `units.c` :2268, :12104; `unit_scripting_commands.c` :103 | `CAMP_ACTOR` on an `ai_actors` reference; flags per spawn in the snapshot, mirrored to `gameplay_actor_t.flags`; `ai_kill` bypasses, a fresh `ai_place` clears them | only `ai_actors` lists, shield must be 0 |
| `wake` | `hs_runtime.c` :972, :1280, :1468 (`hs_wake`) | `CAMP_WAKE` (vehicles spec P-A3, "Wake and capacity" below): a woken dormant script is a dormant track the event starts; a wake on a track waiting in a `delay` or a `wait` ends that wait; a wake that finds nothing asleep is lost; a script that already is a running track needs nothing | lifepod set-piece, `containment_1_slam` and the two `_post` scripts run; a wake never queues (the earlier counter model did) |
| `volume_test_objects(_all)` on `ai_actors` / `list_get` | `hs_library_external.c` :205 | `CAMP_P_ACTORS_VOLUME` over the living units of a reference; positions from `campaign_t.spawn_pos` (live actor, persistent record or start point) | real only under `or` / `not` (the cafeteria door, the cryo explosion); an arrival wait stays "complete" until units can walk to it (command lists) |
| `objects_can_see_object/flag` | `hs_library_external.c` :307-360, `units.c` :2927 | `CAMP_P_CAN_SEE`: head to point against the looking vector, a cone, no line of sight, no range | a unit's head is 0.5 wu over its feet; a machine's centre is its origin plus half its height; a machine missing from the package counts as seen |
| `game_all_quiet` | `game.c` :518 | `CAMP_P_QUIET` = not (`gameplay_enemies_endanger_player` or `gameplay_danger_near_player`) | OpenCE's dangerous items and effects are not modelled; "dying" is the actor's death clip length (M4: `death_duration` = frames / 30 of the chosen `DCDA` clip, OpenCE `any_unit_is_dangerous` `units.c:2322`; the old one-second guess only remains for a model with no `DCDA` row); the aware-enemy test uses the actor's `target == -1` and sight memory |
| `show_hud_help_text`, `enable_hud_help_flash`, `hud_set_help_text`, `display_scenario_help`, `player_action_test_*`, `unit_get_total_grenade_count` | `hud_messaging.c` :610, :629, :1408; `hud.c` :293; `ui_widget.c` :4703; `player_control.c` :1611-1740 | `CAMP_HELP`, `CAMP_P_ACTION` (latched since `player_action_test_reset`), `CAMP_P_GRENADES`; the help screen is a modal `PAGE_HELP` | `accept`/`back` action tests are not mapped; the Xbox control names in the help text become the current scheme's bindings |
| `hud_set_objective_text` | `hud_messaging.c` :657 | `state.objective` indexes the level hmt; shown as a 4 s help banner (what `mission_a10` does with `show_hud_help_text` / `sleep 120`) and in the pause screen (`solo_game_objective_text`); the old permanent HUD line is gone | `dc_opening` sets message 28 for the Normal tutorial then 26, as `tutorial_setup` and `mission_a10` do |
| `cinematic_show_letterbox`, `show_hud`, `cinematic_set_title`, `fade_in`, `fade_out` | `cinematics.c` :295, :509; `hud.c` :299; `player_effects.c` :432, :448; scenario `cutscene titles` | `CAMP_SCREEN` (aux letterbox / hud / title / fade in / fade out); `hud_game_screen` draws them over the HUD even when it is hidden: bars of 12.5% growing over a second, the title right justified at 425..446 by 597 (white clamped to 0.8, black shadow, fade in 30, up 120, out 30 ticks), a fade quad with source alpha | the converter refuses a chapter title with another layout (all three of a10 share this one); the fade is a screen quad, not a post effect on the 3D view only; the title is drawn with the HUD font at message scale |
| `random_range` (integer) | `hs_library_external.c` | `CAMP_P_RANDOM_INT`, a LCG kept in the campaign state | the sequence differs from OpenCE's seeded generator |
| `sound_looping_set_alternate` | `game_sound.c` :688; `sound_manager.c` :2711 | DCDL v3 carries the alternate loop and stop per looping sound; `CAMP_MUSIC` aux 2 calls `dialogue_music_set_alternate` | the alternate (and its stop tail) is used when the current loop next starts; no cross fade |
| `ai_conversation`, `ai_conversation_stop` | `ai/ai_script.c` (conversation functions) | `CAMP_CONVERSATION`: begin asks the level (`ai_conversation_begin`: status 1 plays, 5 unable when a required participant is dead), end sets status 6 | actors do not run to the player; their speech does not interrupt |
| `player_effect_set_max_translation/rotation`, `player_effect_rumble`, `player_effect_impact` | `player_effects.c` :672, :397, :900-990 | `CAMP_SHAKE` (aux 0 translation, 1 rotation; three scratch globals 116..121) and the two static scripts compiled in place; `set_camera` draws the shake with the same ramp as the rumble (`rumble_scripted_scale`): roll, pitch, yaw, depth, horizontal, vertical as randoms in [-1, 1] times the maxima and intensity, one draw a tick (seed from the tick), translation as the source assigns it (x forward = vertical, y left = horizontal, z up = depth) | the view only: aim, collision and the weapon do not move; the rotation is a first order rotation of the axes (the angles are fractions of a degree); the random sequence is not OpenCE's |

### The opening: `tutorial_setup` and `fast_setup`

`mission_a10` (a10 script 100) wakes `tutorial_setup` on Normal and `fast_setup` otherwise, then waits for `mark_tutorial_setup` or `mark_fast_setup`
(`dc_opening`: white `fade_out`, the wake, the same wait). Both are woken dormant scripts, so they are tracks that run beside `dc_opening`; the hand-built
stand-in (`CAMP_TUTORIAL`, the stage machine in `level.c`) is gone. What the compiled scripts use:

| Op | OpenCE | Port |
| --- | --- | --- |
| `player_enable_input` | `players.c` :893, :4856 ("the player can still free-look, but nothing else") | `CAMP_PLAYER_INPUT`; `level.c` masks every action but the four looks; the scripts' action tests still read the unmasked input (`player_control.c` :1805) |
| `unit_open` / `unit_close` on `cryotube_1` | `source/units/units.c::unit_open` / `::unit_close` | `CAMP_CHOREO` plays the vehicle graph's 154-frame `stand opening` clip from `levels\\a10\\devices\\cryotube\\cryotube`; no closing clip exists, so close returns to bind pose |
| `unit_exit_vehicle player0` | `source/units/units.c::unit_try_and_exit_seat` (seat animation slot 8), called by `unit_scripting_exit_vehicle` | `CAMP_CHOREO` plays the 250-frame `CT-driver exit` clip from `characters\\cyborg\\cyborg`, attached to the cryotube's `driver` marker; source tube stays render-only |
| `hud_show_*`, `hud_blink_*` | `hud.c`, `hud_unit.c` | `CAMP_PLAYER_HUD_SHOW/BLINK` on the existing `hud_hide` / `hud_blink` bits (saved in checkpoints) |
| `unit_set_maximum_vitality`, `unit_set_current_vitality` (player) | `unit_scripting_commands.c` :21, :46; `damage.c` :414 | `CAMP_PLAYER_MAX/CURRENT`: the maximums, then the fractions of them; a shield maximum of 0 sets `gameplay_player_t.shield_off` (no absorb, no recharge). Since 2026-10-17 the maximum also calls `gameplay_set_player_max` (the pools damage divides by) and the script maximums default to the cyborg's 75 / 75 (only the a10 Normal tutorial sets 100 / 75) |
| `damage_new` of the zapper | `hs_library_external.c`; `player_effects.c` :530 (flash), the jpt! fields | the jpt is read at conversion: yellow additive screen flash (`CAMP_SCREEN_FLASH`, linear fade over the effect's duration), high-frequency rumble impulse and the sound; applied unconditionally (the flag lies inside `yellow_square`, where the player is held) |
| `cinematic_start/stop`, `camera_control`, `camera_set` | `cinematics.c` :188, :242; `camera_scripting.c` :277 | `CAMP_CAMERA`: input off or on and the letterbox; the scripted camera is a pose at a cutscene camera point (`campaign/cameras.bin`, DCCM) eased to the next over the transition with the observer's rest-to-rest quintic (`observer.c` :540); `render()` draws the world from it and hides the viewmodel and HUD; gameplay never sees it |
| `player_action_test_accept/back`, look tests | `player_control.c` :1621, :1816 | `CAMP_ACT_ACCEPT/BACK` from the pad's A and B; actions are noted while unarmed too |
| `player0_look_pitch_is_inverted`, `player0_look_invert_pitch` | profile look setting | the control scheme's setting; the script's override lasts for the session (OpenCE changes the profile) |
| `player0_joystick_set_is_normal` | profile joystick set | true for the dual stick and keyboard schemes (a look stick or a mouse), false for the single stick schemes: the tutorial then shows the legacy messages |
| `sound_impulse_stop` | `game_sound.c` | `CAMP_DIALOGUE` aux 3 drops the line from the voice queue and stops it if it plays |
| `sound_looping_start/stop` of an sfx-only loop | | omitted (the plasma charging hum): the console's looping voices belong to the ambience bank |
| `object_teleport` (player) | | the existing teleport event to the cutscene flag |
| `test_looking_tech` | static script | its body is compiled into the callers |
| the continuous look-test scripts (`test_looking_cycle*`, `test_looking_choose_cycle`) | | tracks that run from the start (gate 0) |

No counterpart (noted in `runtime_audit.json`): `unit_enter_vehicle` (the player is not seated and controls stay locked), `object_beautify` as a separate render-state operation (the exit event draws the Chief body), `player_camera_control` (it only gates the zoom rotation),
`ai_grenades` (actors do not throw grenades), `game_skip_ticks` (hides a load stutter), and the screen filters of `cinematic_screen_effect_*` (a post pass the
console cannot afford). The marines speak from nowhere: `sound_impulse_start` with an actor as source plays the line without placing it.

A host check (`tests/campaign_test.c` `settle_opening`) walks the compiled package with a backend that looks, presses every control, visits `yellow_square`,
`red_square`, `moving_1_trigger_1` and `moving_2_trigger_1` and answers `ai_command_list_status`: Normal settles in 4675 ticks (about 156 s) with 40 voice lines,
the HUD pieces coming on one by one, the zap, the cryo exit camera and the teleport; the other difficulties in 347 ticks.

The tutorial hint scripts `tutorial_moving_jump`, `tutorial_moving_crouch`, `tutorial_ladder`, `test_melee`, `tutorial_light`, `tutorial_weapon`
are tracks gated like their wake points (jump and crouch after the tutorial, light after the bridge scene); `tutorial_melee`, `tutorial_grenade` and
`tutorial_motiontracker` are woken by the `tutorial_setup` track itself when the bridge scene is done (so on Normal only, as in OpenCE).

Exact no-ops (nothing to play or no state to keep): `print`, `objects_predict`, `object_pvs_*`, `game_is_cooperative`, `ai_berserk` (every a10 call turns it off),
`ai_dialogue_triggers` (the port has no actor chatter).

### Scripted objects (`object_create`, `object_destroy`)

OpenCE `hs_library_external.c` :446 / :916 / :474. `campaign/objects.bin` ('DCOB', count, rows of name, `.pl` kind, model tag, position, flags;
`convert_campaign.py` `object_table`) says which `.pl` row a scenario object name is (scenery, equipment, weapon, machine, control; found by
model tag and position, as the machine and scenery-collision matches already do). `CAMP_OBJECT` sets `object_touched` / `object_alive` bits in
the campaign snapshot; a placement is *absent* until created when it is 'not automatic' (OpenCE `object_new_from_scenario` skips those at level
load) and after it is destroyed. An absent placement is not drawn, not solid (its `objcoll` instance is hidden, no longer skipped at load), and
gives no pickup (the cafeteria rifle). The cinematic scenes keep the `.pl` as it was (their props come from the scene data).
Differences: bipeds and vehicles have no `.pl` row in campaign mode (the lifepod chairs, the bridge bodies); the a10 cryotube is the render-only exception for the opening choreography. Creating other bipeds or vehicles changes nothing;
emitter scenery (steam, sparks, flames) is a 3 vertex marker mesh and has no particle emitter; a machine that is destroyed stays in the device
table (its collision box, if it is a door collider, remains).

### Checkpoints (`src/autosave.c`)

OpenCE `main.c` :1609 `main_save_map_safe`, :1624 `main_save_map_no_timeout`, :987 `main_save_map_nonsafe`, :915 `main_save_cancel`, :2079
`main_save_map_private`, :2070 `main_saving_map_private`, `game.c` :533 `game_safe_to_save`, `hud.c` :867 `hud_autosave`. `game_save*` events are
requests: a check every 11 ticks, the fourth safe check in a row meets it ("Checkpoint..." and the hudg checkpoint sound), the state is written the
next tick ("Checkpoint... done"); `game_save` gives up after 240 ticks. `game_saving` is real. Safe means no aware enemy, nothing dangerous in flight or
dying (`gameplay_enemies_endanger_player`, `gameplay_danger_near_player`), the player on the ground and alive. a10's `cinematic_skip_start`
(`game_save_totally_unsafe`) is a checkpoint request just before the bridge and final scenes. Death reverts after 92 game ticks (`main_death_timer_expired`,
`src/death_timer.h`; M4: the clock counts `gameplay.tick`, it used to count real seconds), not 2.5 s. The checkpoint is written to the VMU on quit and win ([SAVEGAME.md](SAVEGAME.md)).


### AI orders, command lists, squads and navigation (`src/ai.c`, `src/ai_nav.c`, `campaign/ai.bin`)

OpenCE sources: `ai/action_obey.c` (command list executor: `action_obey_command_begin` :1674, `_perform` :2502, `_end` :1325,
`action_obey_individual_perform` :2802), `ai/ai_script.c` (the hs functions: `ai_migrate` :2558, `ai_defend` :1204, `ai_command_list` :3923,
`ai_magically_see_encounter` :3689, `ai_command_list_status` :4354), `ai/encounters.c` (platoon rules :3268, :3514, maneuvers :3899, follow :3594),
`ai/actor_firing_position.c` (firing groups), `ai/ai_scenario_definitions.h` (atoms, squad and platoon flags). `tools/assets/convert_ai.py` bakes the
scenario's command lists (124, 558 atoms), squads (144, seven firing-group masks each), platoons (41) and firing positions (2381) into `ai.bin`, and the
command list every spawn row starts with. `CAMP_AI` carries the hs orders (`ai_magically_see_encounter/players`, `ai_try_to_fight*`, `ai_braindead`,
`ai_playfight`, `ai_force_active`, `ai_free`, `ai_migrate`, `ai_defend/attack/retreat`, `ai_follow_target_players/disable`, `ai_timer_expire`,
`ai_command_list`, `_advance`, `_by_unit`); `CAMP_P_CL_STATUS` is the real `ai_command_list_status` (max over the units: 1 finished or none, 2 waiting for the
advance, 3 running, 1 for 150 ticks after a list). The state (`ai_state_t`: the unit's current encounter, squad, platoon, list, firing position) is saved in the
checkpoint.

* **Command lists** run for units that have an actor, one tick at a time, with OpenCE's begin / perform / end split: an atom that cannot begin is skipped, a
  `loop` repeats at most 10 times per perform and `until told to advance` holds the unit (status 2). Done: pause, go to (stop at the point: 10 ticks of
  stillness; keep moving), go to and face, look*, move immediate, shoot, grenade, set radius, wait (alerted, visible enemy, told to advance), loop, die,
  teleport, animation mode, crouch, targeting, initiative. Skipped as invalid (nothing to play them): animate, action, vocalize, vehicle, jumps, scripts,
  recordings. A go to that has not arrived in 20 s ends where it is told to, so a script waiting on the unit cannot hang.
* **Navigation** replaces OpenCE's `ai/path.c` search over up to 131072 surfaces (too much memory and CPU for the console, and not exported): A* over the BSP's
  cluster and portal graph, the portal centres as waypoints, waypoints skipped when the next is in plain sight, `gameplay.c` `move_actor` steering with the
  collision slide. A unit with no route walks straight.
* **Squads**: a unit takes a firing position of its encounter whose group is in its squad's mask (attacking / defending by the platoon, search / guard by its state,
  the plain mask while it fights), the nearest one nobody holds, with a clear line to the target while it fights; it holds there and shoots, and gives a position
  up after 4 s without getting nearer. Platoons toggle attacking / defending on their dead or strength rule (once) and by `ai_defend` / `ai_attack`. `ai_retreat`
  migrates the platoon to each squad's `maneuver to squad`. Squads with `automatic migration` follow the player with `ai_follow_target_players` (the squad whose
  positions are nearest, 2 wu of hysteresis). `ai_migrate` moves units to the target squad (the same squad index in another encounter when the reference is not a squad).
* **Stances**: braindead units do not sense, move or fire; playfighting units fire 1.7 times as seldom; `ai_try_to_fight` prefers its target (a quarter of the distance);
  `ai_magically_see_encounter/players` makes the sides targets of each other and refreshes it every second for a minute (OpenCE keeps the prop until it is lost).
* **Squad delays**: a squad with a delay or `delay forever` has no actor until the delay ends or `ai_timer_expire` (reinforcements are not visible, hittable or
  targetable); `magic sight after timer` points the released squad at the player. The delay always starts at `ai_place` (OpenCE: with the encounter's first
  contact unless `timer starts immediately`).

Differences from OpenCE that remain: no vehicles, swarms (Flood) or Sentinels; only the 32 units nearest the player run (the rest keep their last place); `ai_living_count`
and `ai_strength` use the unit's *scenario* squad (no a10 script reads them after a migration); no cover seeking, grenade avoidance, flee behaviour (fleeing squads
stand) or dialogue triggers (`ai_dialogue_triggers` is a no-op); firing position choice is a simplified `actor_select_firing_position` (distance, a free position,
line of sight while fighting). `ai_force_active` is accepted and ignored (the nearest 32 units are always active).

## Compiler modules and skip-and-log mode (vehicles spec P-A2)

`tools/assets/convert_campaign.py` is the generic compiler; one module per map in `tools/assets/campaign_maps/` says what is specific (contract in its `__init__.py`). `a10.py` holds what used to be
hard-coded (THREADS, cheat teleports, the opening and bridge tracks, `a10a..a10g`, the stage-gate flag word); `a30.py` derives its tracks from the scenario's 18 automatic entry points (2 startup, 16 continuous),
its BSP names from the scenario (`a30_a`, `a30_b`) and uses flags 0. Gate: the a10 package (`a10.dccp`, `objects.bin`, `ai.bin`, `cameras.bin`, `runtime_audit.json`) is byte-identical to the one the unchanged
converter wrote (`tests/test_campaign_split.py`, `A10_GOLDEN`).

* a10 is STRICT: an unsupported operation fails the conversion. A map with `STRICT = False` (a30) is compiled in skip-and-log mode: an unsupported action emits nothing, an unsupported predicate emits one
  constant (the value that lets a `sleep_until` pass when only `and`/`or`/`not` lie between the wait and the predicate, 1 at an even `not` depth and 0 at an odd one; else 0), and every skip is a row of
  `runtime_audit.json` `skipped` (script, op, kind, count, behaviour, polarity). `gated_waits` lists the waits made only of skipped predicates and constants, with `passes` and `deadlock_risk`.
* Static scripts are compiled into their call site (OpenCE runs a static script in the caller's thread); recursion or more than 4 nested bodies fail; parameters are not supported (no script uses them).
* `begin_random`: exact OpenCE rule for up to 4 children (globals 122..124), larger sites run their children once each in order. Departure and constraint: vehicles SPEC D1 and adaptation 14.
* `python tools/assets/convert_campaign.py --map a30 --dry-run` compiles a30 in memory and prints the skip table; it writes nothing. Since P-A4 (below) `build_map.py --map a30` writes the full package.

## Wake and capacity (vehicles spec P-A3)

`CAMPAIGN_VERSION` 5: 160 tracks (a10 uses 72, the a30 compile 103), 64 conversation statuses (a30 reaches index 58), the event `CAMP_WAKE` and a per-track dormant bit. The loader refuses every other version, so every `.dccp`
was rebuilt (a10, a30 and the eight other Alpha maps all carry v5); a saved game from before is refused with the package id, as after any rebuild.

* A dormant script (`hs_thread_new`: `sleep_until` NONE-1) is a track whose gate word carries `CAMPAIGN_TRACK_DORMANT` (bit 8; the stage gate stays in the low byte). It does not run until a wake.
* `CAMP_WAKE` (arg = track index) is applied by `campaign_ack` (the level acknowledges it like any event): a dormant track starts at its first instruction; a track standing on a `WAIT` (`sleep_until`) or `DELAY` (`sleep`,
  including `sleep -1`, which the compiler emits as a wait on a false constant) moves on, because OpenCE's `hs_wake` sets `sleep_until` to 0 and pops the `sleep_until` frame; a running track, a track at an event and a finished
  track are left alone. A wake is never stored: a wake that comes before the script reached its sleep is lost. A track whose stage gate is not reached is not asleep either.
* The compiler gives each script that a `wake` names (and that is not already a running thread track) a dormant track in first-wake order and patches the event's track index once every track exists. Differences and the a10 evidence
  (the route test is unchanged): vehicles spec D2 "As built (P-A3)".
* Checkpoints copy the dormant bits with the rest of `campaign_snapshot_t` (13,924 bytes); the VMU save stores them after the conversation statuses (`SAVE_VERSION` 2, [SAVEGAME.md](SAVEGAME.md)).

## a30 as a compiled campaign (vehicles spec P-A4)

a30 (Halo) is no longer an Alpha map: `src/map.c` row alpha 0, `map.bin` flag bit 0 clear (`export_map_info.py`, `build_map.CAMPAIGN = {a10, a30}`), no "ALPHA: MAP ONLY" banner, checkpoints and the VMU save are on
(`level.c save_build` only refuses an Alpha map). `tools/assets/campaign_maps/a30.py` is PLAYABLE: `build_map.py --map a30 --only campaign,campaign-runtime` writes `a30.dccp` (126,668 bytes, 103 tracks of which 85 are
dormant, 250 spawns, 2 device groups, 2308 instructions), `objects.bin`, `ai.bin`, `cameras.bin` and `runtime_audit.json`; `build_map.stage_map` stages the first four (no json). The editor profile (disabled spawns by id) is a10's and is
not applied to another map. The 256 precomputed spawns are 250 units placed (107 in `a30_a`, 143 in `a30_b`, not "all bsp 0": review log 43) plus the 6 locations of the one squad with no actor type (`the_last_stand/wolf`).

**What the runtime does differently for a map that is not a10** (`map.h`): the level select offers the beginning only (`campaign_section_count`, `map_start_count`; the six sections are a10's `cheat_*` teleports, `campaign_begin_at`
refuses a package without `CAMPAIGN_FLAG_A10_STAGES`); the BSP file names come from `campaign_bsp_name(map, bsp)` (a10 `a10a..a10g`, a30 `a30_a`, `a30_b`); the player starts with the scenario's starting profile when it has one
(`players.c:1491 player_add_equipment`: a30 assault rifle 60/120 and pistol 12/64; a10's profile is empty and its pistol comes from the cryo script, so a10 is unchanged); the dialogue index and the cutscene file are loaded only for a map
that has them (`map_has_dialogue`, `map_has_cinematics`: a10 only, a30 has neither yet: vehicles spec adaptations 11 and 15, follow-up F4). Without a dialogue index every scripted line is dropped by the voice queue (its duration is 0), the
script still waits the line's real length from the a30 audio manifest (the compiler reads `assets_build/a30/audio/audio_manifest.json` now, `halotags.audio_dir`), and music never starts; the units are silent (`aivox.py` `NO_VOCALS_YET`, F4).

**New predicates** (appended to `CAMP_P_*`, no enum value reused; `CAMPAIGN_VERSION` stays 5 because a10 must stay byte-identical and an old runtime rejects the new ops by its op check):

| Predicate | OpenCE | Port |
|---|---|---|
| `CAMP_P_GROUP` (group index) | `devices/devices.c:824 device_group_get_value` returns `group->actual_value`; hs `device_group_get` | `campaign_t.group_value[g]` from `devices_group_get`, published by the level each frame; the loader refuses an index past `group_count` |
| `CAMP_P_SAFE_SAVE` | `game/game.c:533 game_safe_to_save`: enemies see the player, dangerous projectiles / items / effects, a dangerous unit, a player in the air, a dead player, `vehicle_moving_near_any_player` | `!campaign.unsafe_save`, set from the test `autosave_frame` applies to a checkpoint request: `busy` (enemy aware or within 4 wu, a projectile in flight, a unit dying), `player_grounded`, player alive, and since P-B5 `vehicle_moving_near_player` (a vehicle moving within 10 wu of a player on foot). MISSING data: dangerous items and effects near the player |
| `CAMP_P_SAFE_SPEAK` | `game.c:590 game_safe_to_speak`: a dangerous projectile near the player, or the player dead | `!campaign.unsafe_speak` = no projectile in flight and the player alive (`gameplay_projectiles_near_player`) |
| `CAMP_P_LIVING_FRACTION` (ai ref) | `ai/ai_script.c:2026 ai_scripting_living_fraction`: living count over `original_count` (`:4620 ai_scripting_count_internal`), 0 when none was placed | living units over the sum of `spawn_original_count` (a death or a scripted erase keeps it, as `CAMP_P_STRENGTH` notes) |
| `CAMP_P_GAME_TIME` | hs `game_time` = `game_time_get`, "ticks elapsed since the start of the game" | `campaign_t.game_ticks` = `gameplay.tick` (restored with a checkpoint) |

The unset defaults are the safe ones (`unsafe_*` 0, group value 0, ticks 0), so a host without a level (tests) passes `game_safe_*`.

**New AI orders** (`AI_OP_*` appended; `src/ai.c`, `src/gameplay.c`): `ai_disregard` -> `AI_OP_DISREGARD` (`ai/ai_script.c:4044 ai_scripting_ignore` sets `_unit_ignored_by_actors_bit` on the units of the object list;
`ai/actor_perception.c:3806` turns it into `prop->ignore`, so no actor targets that unit): the unit carries `AI_U_IGNORED`, mirrored to `GP_AI_IGNORED`, and `sense` skips it and lets an ignored target go. `ai_maneuver_enable` ->
`AI_OP_MANEUVER_ENABLE` (`ai_script.c:1232` sets `platoon->maneuver_disable = !enable`; `ai/encounters.c:3555` and `:3927` ignore the maneuver of a disabled platoon): `maneuver_off` platoon bits, and `ai_retreat`
skips those platoons (the port has no automatic maneuver rule, `ai_retreat` is its only maneuver trigger). `ai_free_units (ai_actors ref)` is `AI_OP_FREE` (`ai_script.c:3802` detaches the actors from their encounter; the
port's free flag is the same op as `ai_free`); `(vehicle_riders X)` over a Warthog is a `CAMP_VEHICLE` free-riders event since P-B5. `ai_erase_all` (`ai_script.c:2957 ai_erase(NONE, NONE, NONE)`) expands at compile time to one
`CAMP_ERASE` per encounter (22). `volume_teleport_players_not_inside` (`hs/hs_library_external.c:1066`) compiles to `if not (player in volume) CAMP_TELEPORT flag` for the one player (co-op spreading is not in the port).

**Still skipped and logged** (the audit's `skipped`; the expected set is frozen in `tests/test_campaign_a30.py EXPECTED_SKIPS`, 393 nodes in 27 (op, kind) groups since P-B5): the vehicle class of phase C (`vehicle_unload`, `ai_go_to_vehicle`,
`vehicle_test_seat_list` of the Pelican, `vehicle_hover`, `recording_*`, `object_teleport` of an object, `unit_set_enterable_by_player` and `unit_enter_vehicle` of vehicles that are not Warthogs, the object nav points, `object_destroy` of an actor), `object_set_collideable` (11,
the c_dropship only: no objcoll toggle), `camera_time` (3, cutscene scripts), the cutscene and presentation ops (`custom_animation`, `objects_attach`, `ai`, `cutscene_intro`, `cutscene_bridge`), `damage_object`, `ai_allegiance`,
`ai_attach` and the two `tutorial_sniper` predicates. Waits made only of skipped predicates: 6, all passing, none a deadlock risk.

**Known dependency, not a bug of the compiler:** `mission_cave` and `obj_cave_prompt` wait on `device_group_get` of `bridge_control_position` (group 1). Only the scenario's `bridge_control` (a device control, the one control
of a30) changes that group, and the port has no controls yet (doors spec F1). With the predicate real, the cave stays at its gap wait until the control exists; the old skip constant hid that. The host route test plays the control by
writing the group. Vehicles spec review log 44 and the open item in the ROADMAP.

**Checkpoints:** 32 `CAMP_CHECKPOINT` events (14 `game_save`, 17 `game_save_no_timeout`, 1 `game_save_totally_unsafe`). The census counts 39 call nodes: five `save_*` scripts that nothing wakes in the scenario
(`save_rubble_arrival`, `save_rubble_wave_1`, `save_river_wave_1/3/4`), `save_cave_bridge` (woken only by the skipped `cutscene_bridge`) and the totally-unsafe save inside the static `cinematic_skip_start`. That static
(`cinematic_skip_start_internal`, `game_save_totally_unsafe`, wait for `game_saving`, `not game_reverted`) stays the approximated-true predicate: a30 loses the checkpoint it would write before its intro and before each extraction.

Tests: `tests/campaign_test.c` (`test_a30_predicates`, `test_a30_predicates_are_validated`, `test_map_driven_names`, and the real a30 route: `campaign_test <a30.dccp> a30` walks the intro, `first_arrival`, the first waves, the cave,
the BSP switch and the cave exit that wakes the three missions), `tests/ai_test.c` (disregard, maneuver, the a30 `ai.bin`), `tests/gameplay_test.c` (`disregard`), `tests/map_test.c`, `tests/menu_test.c`,
`tests/test_campaign_a30.py`, `tests/test_maps.py`, `tests/test_campaign_conversion.py`, `tests/test_campaign_split.py` (a10 byte-identical against the golden of the end of P-A3).

## Vehicles: the export (vehicles spec P-B1)

Data only, no runtime code yet: `assets_build/a30/vehicles.bin` (`DCVH`) holds the six palette vehicles' tag values, the 31 placements and the ground material scales; the anim graphs carry `DCVS` side blobs. What is baked,
from which OpenCE function, the Dreamcast departures (meshes of about 600 triangles instead of cards, the Chief seated through baked clips, no volatile-surface bit, old-physics vehicles refused until phase C) and the
measured budgets are in [VEHICLES.md](VEHICLES.md) and the SPEC (`plans/vehicles/SPEC.md`, "P-B1 as built", review log 50-57). `campaign/objects.bin` and the `object_create` path are unchanged: `.pl` vehicle rows are
still skipped in campaign mode except the render-only a10 cryotube (`level.c load_models`); since P-B3 gameplay vehicles come from `vehicles.bin` placements (next section).

Tests: `tests/test_export_vehicles.py`, `tests/test_models.py`, `tests/test_a10_pak_unchanged.py` (a10 `models.pak` / `anims.pak` byte-identical against a golden, `A10_PAK_GOLDEN=<dir>`).

## Vehicles: placement and drawing (vehicles spec P-B3)

`object_create`, `object_create_anew` and `object_destroy` of a vehicle name stay `CAMP_OBJECT` events (the object name index, the checkpointed object bits that the doors and scenery use); `src/level.c vehicles_reconcile` creates
the `vehicles.bin` placement that carries that name (at its scenario position, awake, `vehicle_create`), destroys it when the bit says destroyed, and does nothing for a live name (OpenCE `object_new_from_scenario`: a live name is
not created again). A placement that is not `not placed` exists from the BSP load. Only simulated types (the Warthog) get a model and a vehicle; the other four palette types stay a state bit until phase C. The vehicles are reset by a BSP
load and a new game and recreated from the object bits at their placements; a checkpoint restore puts the saved `vehicles_t` back after its BSP load (P-B6, the saved game keeps no poses, F11). Drawing, the LOD rule, the seated Chief, the dev preview flag and the budget gate:
[VEHICLES.md](VEHICLES.md) "Placement and drawing", SPEC "P-B3 as built", review log 65-73. No campaign format change (`CAMPAIGN_VERSION` stays 5).

Tests: `tests/test_vehicle_draw.py`, `tests/vehicle_test.c`, `tests/test_campaign_integration.py` (stubs for the new statics).

## Vehicles: scripts (vehicles spec P-B5)

`CAMP_VEHICLE` (event 31; `aux = op | scenario object name << 8`, ops 2 teleport, 3 enter, 4 exit, 5 enterable, 10 free riders; 6..9 are phase C and refused by `validate()`) and the two predicates `CAMP_P_VEH_SEAT_TEST` (40) and `CAMP_P_VEH_IN_VOLUME` (41)
are appended to the enums; `CAMPAIGN_VERSION` stays 5 and a10 stays byte-identical. The level publishes the vehicle table through `campaign_t.vehicle_query` (NULL, as in every map without vehicles: both predicates are false, `_all` true) every
`campaign_step`. `level.c campaign_events` applies a `CAMP_VEHICLE` event after the ack, like `CAMP_OBJECT`. The checkpoint rule is `vehicle_moving_near_player` in both copies of `game_safe_to_save` (the script predicate and the checkpoint request).
Seat labels travel as 16 bit hashes (`campaign_label_hash`). Everything, the OpenCE sources and the labelled differences: [VEHICLES.md](VEHICLES.md) "Scripts", SPEC "P-B5 as built", review log 86-93.

Tests: `tests/campaign_test.c`, `tests/test_vehicle_scripts.py`, `tests/vehicle_test.c`, `tests/test_campaign_a30.py`.
