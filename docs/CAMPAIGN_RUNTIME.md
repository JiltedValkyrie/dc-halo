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
3. No `locked` shader function, no door effects or sounds (F3), no elevator riding (F2). Controls: see "Controls (F1)" below.
4. A door model is a card only at rest, closed and powered, otherwise a mesh. A posed door between `MODEL_FAR` and `CARD_FAR`
   still draws as near mesh. Constraint: PVR vertex budget (door meshes 888-2016 triangles).
5. DCN2 has rotation and translation only; the d40 bashed door's scale channel is dropped (one melee door).
6. Node collision is refreshed only on ticks where a device moved (OpenCE relinks the same way). A door without a graph
   (`door blast closed`, `door blast half`) keeps its bind collision, as OpenCE.
7. Script events apply at the next 30 Hz device tick (one tick later than OpenCE's `hs_update` -> `objects_update`).
8. Non-door machines get no collision (`doorcoll.pak` bakes `\doors\` models only) except the ones a map module lists in `COLLIDING_MACHINES` (a30: the torpedo bridge, F1); OpenCE collides every machine's coll tag.

Smaller differences: `devices_set_power` clamps to 0..1 (OpenCE stores it raw). A model whose graph node count differs from its
model stays in bind pose. 15 a10 door rows (ids 413-427, 462-465) lie in no BSP chunk bounds, have no `.pl` row and stay unbound.

Open (see ROADMAP D): a10 `space_battle` type-door machines (bounding radius 100) auto-open whenever the player is within about
100 wu (placement flags unchecked). The baked door clip must be an overlay (`anim_is_overlay`) or the pose silently stays bind.
Node and clip correspondence is unverified in game. Follow-ups F1-F5 are in the ROADMAP.

Tests: `tests/devices_test.c` (accelerate values, delay, auto-open, stagger, close after open ticks, shared groups, change-once,
snap, one-sided, biped cap, live `to_node` trace), `tests/campaign_test.c` (the route driver owns the proximity rule),
`tests/test_campaign_integration.py` (all six aux events through the real `campaign_events`), `tests/door_collision_test.c` and
`tests/test_door_collision.py` (DCD2, 88 B parts, synthetic lift skins), `tests/anim_test.c`, `tests/test_scripted_impostors.py`.

## Controls (F1, 2026-10-19)

Status: coded, host tested, built into `out/halo-dce-dev.cdi` (the KOS build of `level.c`, `hud_game.c`, `devices.c` is clean), **not booted**. It exists because a30's `mission_cave` waits for
`device_group_get bridge_control_position` and the port had no way to set that group (Definition of done item 6, [VEHICLES.md](VEHICLES.md)).

OpenCE (read in `D:/Workspace-Claude/game-decomps/xbox/OpenCE/source/`):

- `devices/device_controls.c` `control_place` (:120-135): the placement's control flag 0 becomes the control's flag 0 (usable from both sides), `custom_name_index = scenario value - 1`
  (0 is NONE). `control_touched` (:137-148) toggles when the tag's `triggers_when` is 0 (touched by player); `control_destroyed` (:150-161) when it is 1. `control_toggle` (:164-221) on the
  control's POSITION group: type 0 toggle (`actual_value > 0.5 ? 0 : 1`), 1 on (1), 2 off (0), 3 call (the tag's call value), then `device_group_set_desired_value`; a change plays the on or the
  off effect, a refusal (a change-once group already used, or the value unchanged) the denied effect. Those effects are the tag's `on` / `off` / `deny` references.
- `devices/devices.c` `device_group_change` (:756-801): the group takes the value, sets `changed_once`, and every member eases there (so the control and the machines of group 1 move together).
  `device_can_change_position` (:895-925): a position group, not (change-only-once and already changed), the device not flagged not usable, power group exactly 1.
  `device_frontfacing` (:1075-1093): a control without "usable from both sides" and with a `front` marker is used from its front only (`dot(facing, front.forward) > 0` fails it).
  `device_touched` (:875-893) dispatches machine_bumped / control_touched.
- `game/players.c` `player_examine_nearby_objects` (:4494-4547) takes the objects within the unit's bounding sphere (`objects_in_sphere`: the two radii added) and for a control calls
  `player_examine_nearby_device` (:4367-4393): the aiming ray from the unit's camera (`fast_vector_intersects_sphere`, `math/real_math.c:408-460`, which is the SEGMENT camera .. camera + aiming vector,
  one world unit) must meet the control's bounding sphere, and `device_frontfacing` and `device_can_change_position` must hold; the result is `_player_action_result_touch_device` (10), which outranks
  enter_vehicle (8), swap_for_weapon (6) and reload (0) in `player_set_action_result` (:4033-4072; the nearer object wins between two of the same result). `player_handle_action` (:1900-1905) then
  calls `device_touched(action_object, unit)`. `interface/hud.c` `hud_show_action_response` (:441-468): `custom_device` (hud message 3, argument 0 the control's custom name, a string of the scenario's
  `custom_object_names`, `hud_messaging.c` :1629-1660) or, with no custom name, `touch_device` (message 2, argument 0 the control tag's `hud text message index`, an alternate icon text string).

Data (`tools/assets/convert_campaign.py` `control_rows`, `control_blob`; read from the control tag `levels\b30\devices\interior tech objects\holo control`, which is in `tags.pak`):

- The device half of a control is an ordinary row of the machine table with type 3 (`campaign.h`; `campaign_load` accepts types 0-3). `devices_load_scenario` therefore builds its groups the way it does
  for every machine (a30: no power group, so a runtime power group on; position group 1, `bridge_control_position`, change-only-once, shared with the `bridge` machine), checkpoints and saves
  keep it, and control rows are appended AFTER every machine row so no machine's runtime group index moves. `machine_tick` ignores type 3.
- The behaviour is `campaign/controls.bin` (`DCCT`, 40 bytes per control: object name, model tag, tag type, triggers_when, call value, placement control flags, custom name index, icon text index,
  position). It is written only for a map that has a control (a10 has none: its package and staging are unchanged), by the full compiler and by the Alpha package alike, staged by
  `build_map.py stage_map`, and read by `level.c controls_load`. Maps with controls: a30 1, a50 8, b30 6, b40 22, c10 13, c40 22, d40 5 (all rebuilt and load: `campaign_test <map>.dccp load`).
- a30's one control (`bridge_control`, object name 5, model tag 1947, (-178.04, 20.11, 35.04), bounding radius 0.35): toggle, touched by player, usable from both sides (so the `front` marker is not
  consulted), custom name 0 = "activate light bridge". Its tag names no on / off / deny effect (the ones `control_toggle` plays), but its device `open` and `close` references are both `effect\sound\impulse\panel\activate_panel`, which `device_update`
  (`devices.c` :507-527, the positive / negative start effects) plays when the control's own position starts to move: OpenCE clicks on the press, the port is silent (F3).

Runtime (`src/devices.c` `device_controls_parse`, `device_control_bind`, `device_can_change_position`, `device_control_frontfacing`, `device_control_examine`, `device_control_toggle`,
`device_control_touch`; `src/level.c` `controls_load`, `control_bind_placement`, `control_offer_update`, `control_player_touch`; `src/hud_game.c`):

- A kind 6 placement binds to its type 3 row (model tag and position, like the machines) in `load_models`; `devices_bind` gives the device its bounding sphere and the model's `front` marker
  (`vehicle_marker_named`) gives the world front direction. Each frame on foot `control_offer_update` examines (the player's pelvis sphere radius 0.45 as the vehicle seat test uses, with the same HYPOTHESIS for its centre height, the eye,
  `fwd_axis`), clears the vehicle offer and the swap prompt when a control is on offer, and sets the prompt (`hud_game_vehicle_prompt` kinds 3 and 4). The action key is the reload button
  (CONTROLS.md): its press calls `control_player_touch`; a press that touched does not also reload (`control_latch` until release).
- The group value reaches the script through the existing `campaign.group_value[]` feed (`level.c`, `device_group_get`), so `mission_cave`'s wait ends the frame after the press.

The bridge itself:

- **Collision.** `campaign_maps/a30.py COLLIDING_MACHINES` lists the torpedo_bridge mach tag; `convert_campaign.machine_collides` sets the collider bit of its row and `convert_door_collision.py` bakes its
  coll tag (4 nodes) into `doorcoll.pak` (it was an empty 16 byte file: the `\doors\` filter). The bake checks the coll vertices against the model bounds with 0.5 wu of slack for such a machine
  (this slab sticks out of the mesh by 0.24 wu). OpenCE collides every machine; a10's lights, displays and the lifepod device stay without collision on purpose (item 8 of the Devices list), which
  keeps a10's package byte identical.
- **Pose.** The device position overlay of the bridge (250 frames, the nodes slide 13.449 wu toward the centre) was baked with a rotation offset on its two west nodes: the tag flags NO rotation
  for any node (`overlay_animation_apply_scaled`, `model_animations.c` :1233, applies a rotation only when its flag is set) and keeps (0, 0, -1, 0) as unused default data, which the baker's
  "constant offset" rule turned into a 180 degree turn of the west half (arm and plate drawn and collided pointing the wrong way, 3.3 .. 19.5 wu into the gap). `convert_anims.bake_values` now keeps a
  constant rotation only for a node the tag flags. This changes the baked clips of a30's bridge, b30's `holo control room display` and c10's `door_small_bashed`; a10's graphs are unchanged. The same
  rule is still broader than OpenCE for TRANSLATION (it keeps constant unflagged translations: a10 `alert_light`, `shield charge device`, the bashed door); left alone on purpose, a10 is not touched.
- **Walking and driving.** The player's fall / jump trace and `vehicle_trace` (the Warthog's suspension rays and hull) now include the machines' collision (`body_devices_clip`; `devices_trace`):
  until now only the BSP and the scenery were in them, so a deck would have been a ghost. Doors can now also be stood on and stop a jump (OpenCE: bipeds collide with machines). AI actors still use the BSP
  only for their ground (`actor_move`'s `coll_ground`), so marines do not cross the bridge.
- **Measured** (`tests/bridge_test.c`, the real a30 data): the cave floor beside the bridge is 1.84 wu above the machine's origin, the gap along the centre line is x -9 .. +9 of the machine, retracted
  the arms rest inside the cliffs (x -36.2 .. -13.3 and 13.3 .. 36.2) and the gap is open, extended (position 1, 450 ticks = 15 s: the tag's inverse position transition 0.00222) the two arms meet at the centre
  and close the gap at 1.82 (a 0.2 wu dip at the seam), and a sphere walks ledge to ledge. The older notes of a "31 wu gap" were wrong for this line: the floor gap is 18 wu.
- **`cutscene_bridge` (a baked scene since 2026-10-22, docs/CUTSCENE_CENSUS.md C3).** In OpenCE `mission_cave` runs it after the control is used (`(if (game_all_quiet) (cutscene_bridge))`): the AI and the players' input go off, fade out, both players teleported to `player0_bridge_base` (-153.3, 20.2, 33.0), the holo showcase (`b30holomapshort`, `camera_set` x7, a looping sound, `device_set_position @bridge 1` at 4.5 s), fade in, fade out, the players teleported to `player0_bridge_done` (-178.1, 20.5, 34.5, beside the control), `wake save_cave_bridge` (a `game_save_totally_unsafe`), the input and the AI come back. The port plays the picture and sound as scene 0 of a30's `cinematics.bin` (23.5 s, `campaign_maps/a30.py CINEMATIC_SCENES`) and keeps the campaign effects in the VM around the movie (`convert_campaign.py scene_with_vm`: option `vm`, `movie_at`). The bridge machine is posed and run by `devices_update` on the scene clock during the shots (`cinematic.c` OP_DEVICE, `level.c cinema_devices`), so it slides out as in OpenCE. Before: this static was skipped (`SKIPPED_STATICS`) and the player stayed where he used the control.

Dreamcast departures: none beyond the ones above (the 30 Hz tick of every device, the pelvis sphere centre). Not done: co-op relay (`network_coop_devices_remote`), `control_destroyed` (nothing destroys a
control), every device effect and its sound (F3: the `activate_panel` click above, the bridge machine's own effects, the control's two `lsnd` hum attachments), `custom_object_names` for any map but by the convention `levels\<map>\custom_object_names`.

Tests: `tests/devices_test.c` (DCCT parser and its refusals, the ray test as OpenCE writes it including the one-unit reach, the bounding sphere overlap, front facing, both sides, the nearer of two controls,
toggle / on / off / call / destroyed, change-only-once spent, not usable, depowered, the bridge machine following the shared group), `tests/control_route_test.c` (the built a30 package and controls.bin
end to end), `tests/bridge_test.c` (the pose, the coll tag and the cave BSP), `tests/test_device_controls.py` (the converter rows, controls.bin, `machine_collides`, the overlay rotation rule, every
built map's controls.bin against its package, a10 unchanged), `tests/campaign_test.c` (the a30 route: `mission_cave` holds on group 1 until it is set, then goes on).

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
- The BSP has very large floor and ceiling triangles in dark rooms. The port traces one reticle ray, at most once per 33 ms, out to the
  authored 6 wu light radius and draws a tiny depth-tested additive splash at its hit. This makes the surface under the crosshair visible
  while keeping the OpenCE marker direction/range. It is a Dreamcast-only PVR fix for vertex-only lighting; OpenCE submits the dynamic
  first-person light itself (`object_lights.c:1182-1212`, `rasterizer_lights.c:725-742`).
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

K2-C2 (2026-10-21), the OpenCE mover: the player and the actors do NOT sweep these hulls any more. The same coll tag parts are also exported as OpenCE collision FEATURES
(`campaign/objfeat.pak`, [ASSETS.md](ASSETS.md) "Object collision features"), `objcoll_gather` hands the parts near a sphere to `bipmove.c` (`bipmove_set_objects`), and
`collision_get_features_in_sphere`'s object pass puts them in the SAME list as the structure's features (physics/collisions.c :930-960, collision_models.c :295), resolved by one
`collision_move_pill`. `level.c` loads `objfeat.pak` after `objcoll.pak` (`objcoll_load_features`); a map with parts but no usable `objfeat.pak` runs the old mover (the mover is declined at
the BSP load). `objcoll_trace` (the hulls) still serves rays, projectiles, sight, the fallback mover and the clearance traces. docs/PERF_NOTES.md "K2-C2".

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

Tests: `tests/test_object_features.py` (`objfeat_test.c`: the features against a polygon oracle), `tests/test_object_collision.py` (`object_collision_test.c`), `tests/test_object_collision_convert.py`,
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
rule 2 needs a few frames to clear a recess. (K2 2026-10-21: the `COLL_STEP` step-up this paragraph left untouched is DELETED, and with it rules 1 and 2 for every body on the OpenCE mover: see the next section and docs/PERF_NOTES.md "The player on OpenCE's mover". The rules still serve the fallback mover and the clearance traces.) Tests: `tests/collision_test.c`
`wall_bump_regression` (rib, recess, deep rib still blocks).

## Player collision: low blast-door jamb lips (K2 2026-10-21: `device_step` DELETED)

The port used to carry `device_step` in src/level.c: after a machine hit it retried the horizontal move `COLL_STEP` higher and dropped back onto a walkable landing, so a low
blast-door jamb lip did not stop the body. That was a second step-up invention (OpenCE has no step code). It is gone, together with the BSP one in `coll_slide_height`.

OpenCE evidence: `units/bipeds.c` `biped_update_physics` calls `physics/collisions.c` `collision_move_pill`, which gathers a machine coll tag's vertex, convex-edge and surface
features through `collision_get_features_in_sphere` and climbs a low lip with the edge cylinder. The player now walks on that mover (src/bipmove.c over the level's features);
the machine coll tags are NOT features of it yet (plan stage 6), so the panels clip the finished step with both spheres of the pill (`level.c player_clip`). What decides
whether a lip would now be a wall: what an open door really leaves at floor level. `tests/door_open_walk_test.c` poses EVERY node of every baked door model with the real device
overlay (`pose_device`'s path: models.pak + anims.pak, the `device position` clip at frame position x (frames - 1); closed, open and three part-open values, no lift, no hiding), walks
the body 0.3 wu in eight headings from a 0.1 wu lattice and walks each door's own axis on 0.05 wu lines across the width its panels cover. MEASURED (K2-C3, docs/PERF_NOTES.md): closed,
no axis line gets through (the control); open, a10 (9 posed models; 2 have no position clip and are NOT posed) lets 248 of 470 lines through, d40 (8 posed, 2 unposed) 236 of 418,
the one model b30 / b40 / c10 / c40 share 26 of 48; of the lines that do not get through, 12 (a10), 14 (d40) and 0 (b30) would pass with the body raised 0.12 wu, i.e. end at a
threshold edge the deleted `device_step` used to climb (2.5% of the a10 lines of the open pose): those are the lips of the post clip, and no longer rescued. The a30 torpedo bridge
(a floor machine, 636,008 of the 788,832 sweeps of the first version of this test) is reported separately: its deck blocks 0 sweeps. The first version of this claim ("0 blocked") lifted every panel 3 wu
instead of posing it and was true by construction. If a later boot finds a door that stops the player at its open threshold, the fix is stage 6b (the machine coll tags as features
of `collision_move_pill`), not a step in `player_clip`. Placed SCENERY was different (its rims stopped the ring-sampled sphere: the a30 start pod's open end, so `amove_player_clip` kept one prop-only lip step) and is now done: since K2-C2 the scenery
collision models ARE features of `collision_move_pill` (`campaign/objfeat.pak`, `objcoll.c objcoll_gather`, `bipmove.c append_part`; docs/PERF_NOTES.md "K2-C2", docs/ASSETS.md "Object collision features"),
the lip step and the actors' prop post clip are deleted, and the pod exit passes on the edge cylinders alone. Only the door panels / machines are still a post clip.


## a10 script gaps filled (events and predicates added after `CAMP_RUMBLE_STOP`)

`convert_campaign.py` used to drop about 50 hs operations (`optional` allowlist, `runtime_audit.json`). These are now real. Each row:
OpenCE source, what the port does, what stays different.

| Op | OpenCE | Port | Difference |
| --- | --- | --- | --- |
| `activate/deactivate_team_nav_point_flag` | `hud_nav_points.c` :140, :639, :678, :900; `hs.c` :14672 | `CAMP_NAV_ON/OFF`, 4 slots in `campaign_snapshot_t`, `hud_nav_place`/`hud_nav_render` (docs/HUD.md) | flag kind; `activate/deactivate_team_nav_point_object` (a30 work item C, `hud_nav_points.c` :506, :565, :934-945, :1020-1040) is `CAMP_NAV_ON/OFF` with `arg = CAMP_NAV_OBJECT or object name` (no format change; `level.c nav_object_position` resolves it each frame: vehicle table, then `objects.bin`); team != 1 emits nothing |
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
| `sound_looping_set_alternate` | `game_sound.c` :688; `sound_manager.c` :2711 | DCDL v4 carries the alternate loop and stop per looping sound; `CAMP_MUSIC` aux 2 calls `dialogue_music_set_alternate` | the alternate (and its stop tail) is used when the current loop next starts; no cross fade |
| Cutscene speech mouth | `sound/sound_manager.c` :3661-3665 -> `game_sound_set_mouth_aperture`; `sound/sound_definitions.c` :183-196; `units/units.c` :2677-2685, :11424-11442; `units/units.h` :230 (slot 10); `models/model_animations.c` :1197-1295 `overlay_animation_apply_scaled` | DCDL v4 keeps the selected permutation's byte curve; x10/x20/x30 keep `sound_impulse_start`'s source object (a stop of another or a zero-volume timing impulse does not clear it; the aperture is 0 once the voice ends), smooth ±0.3 per render tick, then apply its stand-seat mouth overlay at frame 0 (mapped by node name onto retargeted cinematic clips). `stand talk` is a ONE frame overlay: `convert_anims.py` keeps the tag's own rotation / translation flags for that clip only (`bake_values tag_flag_clips`), because the change-between-frames rule of the other clips dropped every node of it (OpenCE applies the flagged nodes only: jawbone, lip lower left / right, head, ponytail; `tests/test_anim_mouth.py`) | One streamed voice only; actors without a stand mouth clip (the Chief's empty cinematic graph) stay unchanged; the ±0.3 step is per render frame, OpenCE's per 30 Hz tick, so below 30 fps the mouth follows the curve slower; cues whose script object is `none` move no mouth, as in OpenCE. |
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
| `camera_set_relative` (P-C5) | `hs.c` :9296 (`scripted_camera_set_evaluate`), `camera_scripting.c` :277, :367-:448 | `CAMP_VEHICLE` op 14 `CAMP_VEH_CAMERA` (aux names the vehicle, arg the cutscene camera point, value the transition, which must be 0): the pose of the point, its position an offset from the vehicle's centre, followed every frame by object name; the object gone: the camera stays | HYPOTHESIS: camera = centre + point (the observer's offset and depth, `observer.c`, unread); no transition; only a simulated vehicle can be the object; a30's one use is the intro pod |
| `cinematic_start/stop`, `camera_control`, `camera_set` | `cinematics.c` :188, :242; `camera_scripting.c` :277 | `CAMP_CAMERA`: input off or on and the letterbox; the scripted camera is a pose at a cutscene camera point (`campaign/cameras.bin`, DCCM) eased to the next over the transition with the observer's rest-to-rest quintic (`observer.c` :540); `render()` draws the world from it and hides the viewmodel and HUD; gameplay never sees it |
| `player_action_test_accept/back`, look tests | `player_control.c` :1621, :1816 | `CAMP_ACT_ACCEPT/BACK` from the pad's A and B; actions are noted while unarmed too |
| `player0_look_pitch_is_inverted`, `player0_look_invert_pitch` | profile look setting | the control scheme's setting; the script's override lasts for the session (OpenCE changes the profile) |
| `player0_joystick_set_is_normal` | profile joystick set | true for the dual stick and keyboard schemes (a look stick or a mouse), false for the single stick schemes: the tutorial then shows the legacy messages |
| `sound_impulse_stop` | `game_sound.c` | `CAMP_DIALOGUE` aux 3 drops the line from the voice queue and stops it if it plays |
| `sound_looping_start/stop` of an sfx-only loop | | omitted (a10's plasma charging hum): the console's looping voices belong to the ambience bank. a30 has none: its 23 scripted loop events are 14 music streams and 9 cutscene foley streams (checked 2026-10-19, [AUDIO.md](AUDIO.md) "Vehicle sound") |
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
gives no pickup (the cafeteria rifle). The cinematic scenes apply the same absent state once per BSP load (2026-10-19): a not automatic prop does not exist during a scene until the scene's own events or an earlier script create it (`apply_scripted_objects` after `preload_scene_models`).
Differences: bipeds and vehicles have no `.pl` row in campaign mode (the lifepod chairs, the bridge bodies); the a10 cryotube is the render-only exception for the opening choreography, and a30's placed-dead bipeds are bodies from `campaign/bodies.bin` (next section). Creating other living bipeds changes nothing; vehicles come from `vehicles.bin`;
emitter scenery (steam, sparks, flames) is a 3 vertex marker mesh and has no particle emitter; a machine that is destroyed stays in the device
table (its collision box, if it is a door collider, remains).

### a30: things that did not spawn (work item B, 2026-10-19, coded, host tested, dev image pending, not booted)

Audit tool: `python tools/assets/audit_a30_spawns.py [--strict]` (reads the built package, writes nothing; `tests/test_placed_dead.py` runs it).

**1. Scenario bipeds placed dead.** OpenCE: `objects.c object_new_from_scenario` calls `units.c:4731 unit_place`; the scenario unit flag bit 0
(`_scenario_unit_dead_bit`, the placement's `flags & 1`) runs `unit_ping_animation` as a kill (`:6509-6953`) with damage direction BACK (angle 0 is inside
`UNIT_DAMAGE_REAR_CONE_ANGLE`), part gut (NONE becomes 0), no hard ping (`current_body_damage` is 0), no alignment vector (the placement's facing stays);
then `unit_delete_all_weapons`, grenades zeroed, equipment deleted, `frame_index = MAX(0, frame_count - 4)` at once (no clip plays, no root motion),
`_object_cannot_be_garbage_bit` and `_unit_placed_here_dead_bit` (never collected). a30 has 21 biped placements: 18 are dead (14 automatic: 5 in
`a30_a`, 9 in `a30_b`; `pilot_intro` and `dead_marine_1..3` are `not placed` and made by `setup_dead`'s `object_create`), 3 are living and script-made
(`gunner`, `shotgun`, `chief`, see the audit). Port: `convert_campaign.build_bodies` (`placed_bodies.py`) writes `campaign/bodies.bin` (`DCBD`, 60 byte
rows: name, model tag, BSP, position, yaw, flags, custom graph, custom clip) for maps whose module sets `PLACED_DEAD_OBJECTS` (a30 only; a10's package
and `.pl` stay byte-identical, `tests/test_campaign_split.py`); the BSP of a body is the one that holds it under `convert_placements.build_pl`'s rule.
`level.c placed_bodies_load / _sync` make a `corpse_pool` entry per resident row at the BSP load, on every object event and after a checkpoint
restore (idempotent; an automatic body always, a script-made one once `campaign_object_alive`, so `object_create` / `object_destroy` of the four named
bodies work; `objects.bin` lists them as kind 1, flags bit 1). The entry has `corpse_t.placed`: it holds `MAX(0, frames - 4)` from its first tick, never
moves, never fades (`corpse_fade_alpha`), and is evicted last (all 16 slots placed: the oldest placed one). The clip is the graph's soft-kill row for
BACK / gut (`anim_damage_head`; a30's `marine_armored` graph 1308 has `s-kill front gut`, 60 frames, so frame 56) or, where the table has none, the
stand seat's landing-dead clip. The permutation is hashed from the placement (OpenCE draws from the game's random stream): same clip on every load, the
gameplay stream is not consumed. Both BSPs hold 9 bodies, so 6 slots remain for actors' bodies, which evict each other first.

`setup_dead` (a dormant script woken after `cutscene_intro`; module `PLACED_DEAD_SCRIPTS`): `objects_attach` (`hs objects_scripting_attach` `objects.c:4056`,
`object_attach_to_marker :3969`: an empty child marker puts the child's origin and forward at the parent marker) of `pod_of_death`'s markers `rider left b`,
`rider right c`, `rider right a`, `driver` is baked: marker node chain at the bind pose, rotated by the pod's yaw / pitch / roll as `level.c rotation()`, 0.5 to 1.5 wu
from the pod's origin (the pilot's own placement is 170 wu away). `custom_animation` of the pilot is his model's own graph (antr 1305, `death_pose`, one
frame): used. The marines' `death_pose_1/2` belong to the cinematic graph `cinematics\animations\marines\x30\x30` (antr 2828), which a30's `anims.pak` does not hold:
DEPARTURE (asset budget), those three show the standard dead clip. `ai_disregard` of the four is a note (a body is not perceivable by the port's AI).
`cutscene_intro` also attaches and animates `pilot_intro`, alive, in the flying entry pod: not baked, still skipped and logged. Its `object_create` / `object_create_anew` of `pilot_intro` are not emitted either (noted, review fix): without the attach the body would stand in the crashed pod during the whole opening; only `setup_dead` makes it. Unverified: how the bodies sit in the
pod (never seen: markers inside the hull), the RAM / VRAM of the `marine_armored` (347) and pilot (1299) models per BSP, the cost of nine skinned static bodies.

**2. Script-made scenery in the `.pl`.** `build_map.py` no longer passes `--skip-not-automatic` to a compiled campaign (a30; an Alpha map still does): `intro_tree`
(scenery 295) and `rifle` (657) are in `a30_a.pl` / `a30_b.pl` and in `objects.bin` with flags bit 0, so `apply_scripted_objects` keeps them absent (not drawn, not solid, no pickup) until
`object_create`. Rotation needs no `objects.bin` column: the row's yaw is in the `.pl`. The same step also writes the 7 not-automatic bipeds and 31 vehicles into the `.pl`; the loader skips them
(`level.c` `r[28]==1`, `r[28]==2`), vehicles come from `vehicles.bin`. Of the 702 scenery placements 699 are automatic, 2 script-made, 1 has palette type -1 (`scenery:469`; OpenCE creates nothing for it).
Equipment 61, weapons 19, machines 4, control 1: all in exactly one BSP.

**3. `object_destroy (list_get (ai_actors <encounter>) 0)`** (`cont_first_kill`, `cont_cliff_kill`, `cont_rubble_kill`, `cont_river_kill`: delete one leftover wave unit the player cannot see, so it
stops holding one of the 32 actor slots). OpenCE: `hs_library_external.c:474 hs_object_destroy` -> `object_delete` (not the player), `:596 hs_object_list_get_element`, list from
`ai_script.c:1084 object_list_from_ai_reference` (living actors of the encounter). Port: `CAMP_ACTOR` aux `CAMP_ACTOR_DESTROY` (value = the list element), `campaign_nth_living_spawn`; the level picks the unit
before the ack and `gameplay_forget_actor`s it after (no death, no body, no drop: OpenCE deletes the unit with its weapon). Departure: OpenCE's list is newest actor first (`encounters.c:2091` links a new
actor at the head); the port counts lowest spawn id first, the order `objects_can_see_object (list_get ...)` already used, so the script tests and deletes the same unit.

**4. `the_last_stand` / `wolf` (actor type -1): not a bug.** All six starting locations and the squad have no actor palette entry; OpenCE `encounters.c:3208-3262 encounter_place_actor` only prints "cannot spawn actors ... because the actor
variant ... is NONE or invalid" and places nothing; the encounter is `not initially created` and no script places it. Unresolved in the package, as in OpenCE. Unused the same way: `jeep_marine_2`, `final_banshee`
(not initially created, no script places them), `first_jeep_marine`, `jeep_marine` (no starting locations).

**5. Encounters created at map load.** `encounters.c:1735 encounters_create_for_new_map` calls `encounter_create` (`:2150`, every squad placed) for each encounter whose flags bit 0 is clear. a30 has one: `mid_cliff_1`
(3 jackals at the cliff). a30's module now has `startup_tracks` (`dc_initial_encounters`, one `ai_place` of it on the first tick, like a10's opening); `mission_mid_cliff_1`'s later `ai_place` finds them alive. OpenCE would also add a second batch when the
script runs; the port keeps one.

**6. Pickups.** Placed pickups spawn within 3 wu of the player and take one of `GP_MAX_PICKUPS` slots, dropped weapons are held to `GP_MAX_DROP_RESIDENT` 16 of them. The crash site has 20 placed pickups within 3 wu of one
spot, so 32 slots less 16 for drops could leave 4 invisible until the player stepped away: `GP_MAX_PICKUPS` is 40. Pickup records: 80 placed + 250 possible drops is under `GP_MAX_PERSISTENT` 512, so `spawn_pickup` never
answers `GP_SPAWN_FULL`. A body's dropped weapon is not lost to a limit. Placed-dead bodies drop nothing (`unit_place` deletes their weapons).

**7. What the audit still lists** (each with its cause in the tool's `KNOWN`): the three living scripted bipeds; the unresolved squad. Vehicles: 31 placements, all `not placed`; 29 are `object_create`d by a script (all five types are simulated),
`river_pipe_cship` and `test_jeep_2` are named by no script (never exist in OpenCE). Whether each created ship flies, boards or fights is work items C to F, not spawning.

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
  cluster and portal graph, the portal centres as waypoints, `gameplay.c` `move_actor` steering with the collision slide. A unit with no route walks straight.
  WP7 (2026-10-19, numbers and citations in `docs/PERF_NOTES.md` "AI movement (WP7)"): a waypoint is dropped only when the real body move (`level.c ai_body_trace` -> `actor_move`, through `ai_world_t.body_trace`) can walk straight to the next
  one (it was a zero radius ray that cut corners the body then rubbed; OpenCE smooths a path once with a 0.3 wu pill, `path_smoothing.c:587`, `path.c:949`), a waypoint is
  passed within 0.15 wu (`actor_moving.c:2162`; was 0.35), a plan that found no route is retried after 15 ticks (it was cached empty), a path cut short at 8 points is planned
  on when it runs out, and the chase of a squad with no firing position goes through the same steering. A unit that is stuck (8 blocked moves in a row, or under 0.12 wu in
  30 ticks) plans again from where it stands and probes six headings with the body for a detour; the third time in a row it reports the destination out of reach and the squad
  takes another firing position; a unit that cannot reach the target it chases fights from where it stands (lane A, 2026-10-20: a unit that follows a MOVING body, the Flood's chase and charge at the player, keeps its plan, strikes and detour while the body moves under 1 wu, and plans again only when the body changes cluster: section "Lane A, 2026-10-20" at the end). Inside one cluster there is still no path round an obstacle (no pathfinding surface); the detour is a Dreamcast substitute for OpenCE's
  avoidance rays (`actor_moving.c:1380-1470`), HYPOTHESIS that it behaves alike.
* **Movement** (`gameplay.c` `move_actor`, WP7): every actor moves every 30 Hz tick (`actors.c:4200-4243`; `GP_MOVE_GROUPS` 1, it was 4: 7.5 Hz hops). The body turns toward its goal
  at its kind's turning speed (`bipeds.c:3428-3460`; WP7b: elite 338, grunt 180, the rest 300 deg/s, from the a10 bipd tags as read by an earlier investigation, not re-read) and the throttle opens
  only within 30 degrees of the desired facing (18 after a blocked tick; `actor_moving.c:2416, :2613-2636, :2682`; the a10 tag's own begin-movement cosine is computed in a tag postprocess that is not in
  the OpenCE source: unverified, kept at 30). `sense()` no longer writes the facing. WP7b (2026-10-19, `docs/PERF_NOTES.md` "AI facing while fighting"): a unit that holds its firing position
  (`GP_AI_HOLD`), and a command list unit that is armed and perceives a target (not while a go-to-and-face order owns the yaw, `GP_AI_KEEP_YAW`), turns to the target at its turning rate
  (`action_fight.c:100-122` aiming priority 5/7, `action_obey.c:1170-1176`). A moving unit that is engaged keeps one of OpenCE's four candidate facings of its movement
  (`actor_moving.c:2854-2929`, hysteresis `:2913-2916`, selected through `actor_look_affect_movement` `actor_looking.c:1961-1988`): front, back, or +-90 degrees, and plays the matching
  move-front / back / left / right clip (`bipeds.c:3607-3635`; candidate facing m+90 degrees is move-RIGHT). The world movement stays along the movement vector. The aim stays the body
  facing (OpenCE aims independently within `maximum_aiming_deviation`, `actor_looking.c:1501-1544`; and fires only when aligned, `actor_combat.c:2010`: not in the port). The walk clip and
  the footsteps follow `a->moving` (the throttle, `bipeds.c:3607-3634`), not the combat state. The sidestep shove is gone: a blocked move slides along the
  wall (`a->blocked` counts the thwarted ones, `actor_moving.c:2169`).
* **Squads**: a unit takes a firing position of its encounter whose group is in its squad's mask (attacking / defending by the platoon, search / guard by its state,
  the plain mask while it fights), the nearest one nobody holds, with a clear line to the target while it fights; it holds there and shoots, and gives a position
  up after 4 s without getting nearer (or at once when the steering reports it out of reach). WP7: the position it holds is kept against a near equal (3 wu), a position left or given
  up joins a four deep discard list (`actor_discard_firing_position`, `actor_firing_position.c:1078`, `actors.h:23`), and a position in its own cluster that the body cannot walk to in
  a straight line costs 60 wu more. Platoons toggle attacking / defending on their dead or strength rule (once) and by `ai_defend` / `ai_attack`. `ai_retreat`
  migrates the platoon to each squad's `maneuver to squad`. Squads with `automatic migration` follow the player with `ai_follow_target_players` (the squad whose
  positions are nearest, 2 wu of hysteresis). `ai_migrate` moves units to the target squad (the same squad index in another encounter when the reference is not a squad).
* **Stances**: braindead units do not sense, move or fire; playfighting units fire 1.7 times as seldom; `ai_try_to_fight` prefers its target (a quarter of the distance);
  `ai_magically_see_encounter/players` makes the sides targets of each other and refreshes it every second for a minute (OpenCE keeps the prop until it is lost).
* **Squad delays**: a squad with a delay or `delay forever` has no actor until the delay ends or `ai_timer_expire` (reinforcements are not visible, hittable or
  targetable); `magic sight after timer` points the released squad at the player. The delay always starts at `ai_place` (OpenCE: with the encounter's first
  contact unless `timer starts immediately`).

Differences from OpenCE that remain: no vehicles, swarms (Flood) or Sentinels; only the 32 units nearest the player run (the rest keep their last place); `ai_living_count`
and `ai_strength` use the unit's *scenario* squad (no a10 script reads them after a migration); no cover seeking or panic (except the Jackal's, ENEMY_BEHAVIOUR.md "J2b" / "J2c"), grenade avoidance, flee behaviour (fleeing squads
stand) or dialogue triggers (`ai_dialogue_triggers` is a no-op); firing position choice is a simplified `actor_select_firing_position` (distance, a free position,
line of sight while fighting, WP7's hysteresis and discards); no pathfinding surface, so two positions with a wall between them inside one cluster cannot be walked between
(the unit gives the position up after three detours). Since PERF_PLAN phases 6-8 (docs/PERF_NOTES.md "Phases 6-8"): a unit chooses a firing position only on its
timeslice (one unit per tick, OpenCE `actor_get_timeslice`), rated best first with at most 4 rays; encounters run their platoon and follow updates on their own phase
of the 15 tick cycle; a resident unit outside the player's PVS for 60 ticks goes dormant (no sensing, moving or firing) unless it fights the player, and
`ai_force_active` keeps an encounter's units awake (encounter->force_active). `sleep_until` evaluates its condition once per period (30 ticks by default).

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

`CAMPAIGN_VERSION` 5 (6 since 2026-10-20 raised the cap to 192 tracks, see "CAMPAIGN_VERSION 6" at the end): 160 tracks (a10 uses 72, the a30 compile 103), 64 conversation statuses (a30 reaches index 58), the event `CAMP_WAKE` and a per-track dormant bit. The loader refuses every other version, so every `.dccp`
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
dormant, 250 spawns, 2 device groups, 2308 instructions), `objects.bin`, `ai.bin`, `cameras.bin` and `runtime_audit.json`; `build_map.stage_map` stages the first four (no json). The editor profile (disabled spawns by id) is a10's and is  (2026-10-20: the package now holds 229 spawns, 228 units + the named gunner, because of `OPENCE_ZERO_COUNT`; the unit counts in this section are the earlier ones, see "Zero-count squads, a30" below.)
not applied to another map. The 256 precomputed spawns are 250 units placed (107 in `a30_a`, 143 in `a30_b`, not "all bsp 0": review log 43) plus the 6 locations of the one squad with no actor type (`the_last_stand/wolf`).

**What the runtime does differently for a map that is not a10** (`map.h`): the level select offers each BSP that has a `__start_<bsp>` point (`map_start_count`, `map_start_bsp`; level.c teleports to it and sets `state.bsp`, scripts start at their beginning; `campaign_section_count` stays 1; the six sections are a10's `cheat_*` teleports, `campaign_begin_at`
refuses a package without `CAMPAIGN_FLAG_A10_STAGES`); the BSP file names come from `campaign_bsp_name(map, bsp)` (a10 `a10a..a10g`, a30 `a30_a`, `a30_b`); the player starts with the scenario's starting profile when it has one
(`players.c:1491 player_add_equipment`: a30 assault rifle 60/120 and pistol 12/64; a10's profile is empty and its pistol comes from the cryo script, so a10 is unchanged); the dialogue index and the cutscene file are loaded only for a map
that has them (`map_has_dialogue`, `map_has_cinematics`: a10 has both; a30 has the dialogue and music index since F4 (2026-10-19) and no cinematics yet, vehicles spec adaptation 15). Without a dialogue index (an Alpha map) every scripted line is dropped by the voice queue (its duration is 0), the
script still waits the line's real length from the a30 audio manifest (the compiler reads `assets_build/a30/audio/audio_manifest.json` now, `halotags.audio_dir`), and music never starts. a30 plays its lines and music through the a10 path and its units speak (`aivox.py`, docs/AUDIO.md "Dialogue and music on a30").

**New predicates** (appended to `CAMP_P_*`, no enum value reused; `CAMPAIGN_VERSION` stays 5 because a10 must stay byte-identical and an old runtime rejects the new ops by its op check):

| Predicate | OpenCE | Port |
|---|---|---|
| `CAMP_P_GROUP` (group index) | `devices/devices.c:824 device_group_get_value` returns `group->actual_value`; hs `device_group_get` | `campaign_t.group_value[g]` from `devices_group_get`, published by the level each frame; the loader refuses an index past `group_count` |
| `CAMP_P_SAFE_SAVE` | `game/game.c:533 game_safe_to_save`: enemies see the player, dangerous projectiles / items / effects, a dangerous unit, a player in the air, a dead player, `vehicle_moving_near_any_player` | `!campaign.unsafe_save`, set from the test `autosave_frame` applies to a checkpoint request: `busy` (enemy aware or within 4 wu, a projectile in flight, a unit dying), `player_grounded`, player alive, and since P-B5 `vehicle_moving_near_player` (a vehicle moving within 10 wu of a player on foot). MISSING data: dangerous items and effects near the player |
| `CAMP_P_SAFE_SPEAK` | `game.c:590 game_safe_to_speak`: a dangerous projectile near the player, or the player dead | `!campaign.unsafe_speak` = no projectile in flight and the player alive (`gameplay_projectiles_near_player`) |
| `CAMP_P_LIVING_FRACTION` (ai ref) | `ai/ai_script.c:2026 ai_scripting_living_fraction`: living count over `original_count` (`:4620 ai_scripting_count_internal`), 0 when none was placed | living units over the sum of `spawn_original_count` (a death or a scripted erase keeps it, as `CAMP_P_STRENGTH` notes) |
| `CAMP_P_GAME_TIME` | hs `game_time` = `game_time_get`, "ticks elapsed since the start of the game" | `campaign_t.game_ticks` = `gameplay.tick` (restored with a checkpoint) |
| `CAMP_P_WEAPON_READIED` (WPN_* kind) | `units/unit_scripting_commands.c:274 unit_scripting_has_weapon_readied`: the unit's current weapon (`unit_inventory_get_weapon(current_weapon_index)`) has that weapon definition; FALSE with no unit or no weapon | the compiler resolves the weapon tag path (`Compiler.tag_paths`, the build's tag index; `WEAPON_KINDS` = `export_weapons.py ORDER`) to the WPN_* kind; `campaign_t.player_weapon` = kind + 1 (0 none) published by `level.c campaign_step`: 0 while dead or not yet armed |
| `CAMP_P_NIGHT_VISION` | `units/units.c:2432 unit_solo_player_integrated_night_vision_is_active`: one local player with a unit, `unit_integrated_night_vision_is_active` (`units.c:12458`): `current_zoom_level != NONE` and the current weapon has `_weapon_enables_unit_integrated_night_vision_bit` | `campaign_t.night_vision` = zoomed (`zoom_level >= 0`) with the sniper rifle. The weapon flag itself is not read from the tag (only the sniper has it in the campaign: unverified for the other 7 port weapons beyond that); it is NOT `src/flashlight.c` (that models the integrated light, `unit_integrated_light`, a different bit) |

**tutorial_sniper** (a30, continuous): `unit_has_weapon_readied` and night vision were skip-and-log, so both `sleep_until` waits passed at once and the continuous script re-showed "Click in [Y] to zoom the sniper rifle" every tick. Both are real now (112 -> 108 skipped nodes, gated waits 6 -> 4): the help shows once when the sniper is readied and hides when it is put away or the player zooms. Host tests: `tests/campaign_test.c test_tutorial_sniper_help`, `test_weapon_readied_and_night_vision`, `tests/test_campaign_a30.py test_tutorial_sniper_predicates_are_real`. `CAMPAIGN_VERSION` stays 5 (a10 does not use either op, its package is unchanged).

The unset defaults are the safe ones (`unsafe_*` 0, group value 0, ticks 0), so a host without a level (tests) passes `game_safe_*`.

**New AI orders** (`AI_OP_*` appended; `src/ai.c`, `src/gameplay.c`): `ai_disregard` -> `AI_OP_DISREGARD` (`ai/ai_script.c:4044 ai_scripting_ignore` sets `_unit_ignored_by_actors_bit` on the units of the object list;
`ai/actor_perception.c:3806` turns it into `prop->ignore`, so no actor targets that unit): the unit carries `AI_U_IGNORED`, mirrored to `GP_AI_IGNORED`, and `sense` skips it and lets an ignored target go. `ai_maneuver_enable` ->
`AI_OP_MANEUVER_ENABLE` (`ai_script.c:1232` sets `platoon->maneuver_disable = !enable`; `ai/encounters.c:3555` and `:3927` ignore the maneuver of a disabled platoon): `maneuver_off` platoon bits, and `ai_retreat`
skips those platoons (the port has no automatic maneuver rule, `ai_retreat` is its only maneuver trigger). `ai_free_units (ai_actors ref)` is `AI_OP_FREE` (`ai_script.c:3802` detaches the actors from their encounter; the
port's free flag is the same op as `ai_free`); `(vehicle_riders X)` over a Warthog is a `CAMP_VEHICLE` free-riders event since P-B5. `ai_erase_all` (`ai_script.c:2957 ai_erase(NONE, NONE, NONE)`) expands at compile time to one
`CAMP_ERASE` per encounter (22). `volume_teleport_players_not_inside` (`hs/hs_library_external.c:1066`) compiles to `if not (player in volume) CAMP_TELEPORT flag` for the one player (co-op spreading is not in the port).

**Still skipped and logged** (the audit's `skipped`; the expected set is frozen in `tests/test_campaign_a30.py EXPECTED_SKIPS`, 33 nodes since work item E (the 45 `ai_go_to_vehicle`, the 4 `ai_going_to_vehicle`, the gunner's `unit_enter_vehicle` and `ai_attach` became real), 84 after work item C, 112 in 22 (op, kind) groups since P-C5, 109 after P-C4, 117 after P-C3, 322 after P-C2 and 393 before): the vehicle class (
`object_teleport` (3, the Chief of the extractions) and `unit_enter_vehicle` (1) of the Chief; the 4 + 4 object nav points are real since work item C, 92 -> 84 skipped nodes), `object_set_collideable` (11,
the c_dropship only: no objcoll toggle), the cutscene and presentation ops (`custom_animation` (7), `objects_attach` (6), `objects_detach`, `recording_play` of the Chief, `camera_set_first_person`, `cinematic_set_near_clip_distance`, `ai`, `cutscene_bridge`), `damage_object`, `ai_allegiance`,
`ai_attach` (its one use, the gunner's, compiles since work item E) and the two `tutorial_sniper` predicates. Waits made only of skipped predicates: 6, all passing, none a deadlock risk; since work item E none is left (the four boarding waits are real).

**Work item F (ship presentation, 2026-10-19): the set above is now 12 nodes in 9 (op, kind) groups** (`ai_allegiance`, `objects_attach` x2, `objects_detach`, `custom_animation` x3, `unit_enter_vehicle` and `recording_play` of the Chief, `camera_set_first_person`, `cinematic_set_near_clip_distance`, `cutscene_bridge`). Became real or a single-player no-op: the 11 `object_set_collideable` (`CAMP_VEH_COLLIDEABLE`, a flag on the vehicle that nothing reads yet), the 34 `unit_open` / `unit_close` (they were notes, not skips: `CAMP_VEH_DOOR`, the dropship door clips), the 3 `ai` (`AI_OP_ACTIVE`), the 4 `damage_object` of `con_emitter_death` (`CAMP_PLAYER_DAMAGE`, the `shock explosion` effect: 30 to 50 damage) and the 3 `object_teleport (player1)` (NONE in single player). `cinematic_skip_start` is a real window for the bodies a map module lists in `SKIPPABLE_BODIES` (a30: `cutscene_intro`, and since C1 the three `mission_extraction_*_skip`): `CAMP_CAMERA_SKIP`, a totally unsafe `CAMP_CHECKPOINT`, a wait for `not game_saving`, a branch on `not` `CAMP_P_REVERTED` (`game_reverted`); every other use keeps the always-true predicate (the a10 package is byte for byte the same). Details, OpenCE lines and the boot list: [VEHICLES.md](VEHICLES.md) "Ship presentation and misc gaps".

**Known dependency, not a bug of the compiler:** `mission_cave` and `obj_cave_prompt` wait on `device_group_get` of `bridge_control_position` (group 1). Only the scenario's `bridge_control` (a device control, the one control
of a30) changes that group; with the predicate real, the cave holds at its gap wait until the player uses it. The control is in the port since 2026-10-19 ("Controls (F1)" above); the host route test of `campaign_test` still writes the group
itself where the player would press, and `tests/control_route_test.c` runs the real chain. Vehicles spec review log 44 and the ROADMAP F1 entry.

**Checkpoints:** 32 `CAMP_CHECKPOINT` events (14 `game_save`, 17 `game_save_no_timeout`, 1 `game_save_totally_unsafe`). The census counts 39 call nodes: five `save_*` scripts that nothing wakes in the scenario
(`save_rubble_arrival`, `save_rubble_wave_1`, `save_river_wave_1/3/4`), `save_cave_bridge` (woken only by the skipped `cutscene_bridge`) and the totally-unsafe save inside the static `cinematic_skip_start`. That static
(`cinematic_skip_start_internal`, `game_save_totally_unsafe`, wait for `game_saving`, `not game_reverted`) was the approximated-true predicate: a30 lost the checkpoint it would write before its intro and before each extraction. Work item F compiles it for real for `cutscene_intro` (below and VEHICLES.md "Ship presentation and misc gaps"); since 2026-10-22 (docs/CUTSCENE_CENSUS.md C1) the three extraction bodies are real skip windows too (`SKIPPABLE_BODIES`, 4 totally unsafe saves in all).

**The a30 opening (P-C5, F3).** `mission_a30` calls `cutscene_intro` under `(if (cinematic_skip_start) ...)`; (work item F: a real skip window now, see the paragraph above; before it the predicate was approximated true) the opening (about 23 s) is compiled and plays at every new game unless the player skips it with A / Enter / Space: black, three `camera_set` shots, the looping and impulse sounds, the chapter title, `intro_pod` flying its baked recording with `camera_set_relative` on it, the white fades and rumble, `intro_pod_2`. Left out and logged: the pilot (`objects_attach`, `objects_detach`, `custom_animation`), the Chief (`unit_enter_vehicle`, `recording_play`, `camera_set_first_person`) and `cinematic_set_near_clip_distance`. `cutscene_bridge` is still a skipped static by decision (the control and the machine collision it waited for exist since F1; what the skip costs is listed under "Controls (F1)"). The pod physics and the baked paths: [VEHICLES.md](VEHICLES.md) "Lifepods and the a30 opening".

Tests: `tests/campaign_test.c` (`test_a30_predicates`, `test_a30_predicates_are_validated`, `test_map_driven_names`, and the real a30 route: `campaign_test <a30.dccp> a30` walks the intro, `first_arrival`, the first waves, the cave,
the BSP switch and the cave exit that wakes the three missions), `tests/ai_test.c` (disregard, maneuver, the a30 `ai.bin`), `tests/gameplay_test.c` (`disregard`), `tests/map_test.c`, `tests/menu_test.c`,
`tests/test_campaign_a30.py`, `tests/test_maps.py`, `tests/test_campaign_conversion.py`, `tests/test_campaign_split.py` (a10 byte-identical against the golden of the end of P-A3).

## Pelican and extraction (vehicles spec P-C2)

Caveman notes. Four new ops and two new predicates, all appended (package version stays 5, no a10 byte changes). `CAMP_VEHICLE` ops: `CAMP_VEH_LOAD_MAGIC` 7 (player into a seat, `vehicle_load_magic`), `CAMP_VEH_HOVER` 8 (`vehicle_hover`),
`CAMP_VEH_RECORDING` 9 (`recording_play_and_hover` / `_and_delete`: arg the recording index, value 0 hover / 1 delete), `CAMP_VEH_CARGO` 11 (`unit_enter_vehicle` of a vehicle into a carrier seat: aux names the carrier, arg the cargo).
Predicates: `CAMP_P_VEH_REC_TIME` (`recording_time`, answered by the level through `CAMP_VQ_REC_TIME`) and `CAMP_P_CAMERA_TIME` (`camera_time`, `campaign_t.camera_ticks`, published by the level from the scripted camera
transition). `campaign_object_end` marks an object destroyed by the level (a `recording_play_and_delete` that ended). Validation: recording index below 1024 and mode 0/1, hover 0/1, load_magic only the player, cargo name below the table, hash 16 bit.

OpenCE: `recorded_animations.c recorded_animation_get_time_left` :615 (`recording_time`, `thread->ticks_left`, 0 without a thread), `units.c unit_scripting_enter_vehicle` :4799, `vehicle_scripting_load_magic` :5329,
`camera_scripting.c scripted_camera_time` :367 (timer * 30). The compiled a30 now has 7 teleports, 10 enterable flags, 3 `load_magic`, 8 hovers, 15 recordings, 7 cargo seats, 9 `recording_time` and 12 Pelican seat tests for the four
`foehammer_*` ships; the recordings come from `vehpaths.bin` ([VEHICLES.md](VEHICLES.md) "Pelican and cargo"). `mission_first` now waits the real flight (`sleep (recording_time)`: 1,258 ticks) before it wakes `objective_cave`,
and each extraction waits for the player to take `p-riderlf` or `p-riderrf` (or the `delay_lost` timeout), loads him, plays the takeoff cutscene (it sleeps on `camera_time`) and ends with `game_won`.
Host proof: `tests/pelican_route_test.c` (the compiled package, the real vehicle table, mission_first and the cliff extraction).

Found on the way: `(sleep (- (camera_time) 30))` with `camera_time` skipped was -30, and a negative `delay` is read as "sleep forever" (hs `sleep -1`), so the extraction cutscene never reached `game_won`, with or without the
skipped seat test. `camera_time` is now a predicate.

## Dropships and riders (vehicles spec P-C3)

Caveman notes. Two new `CAMP_VEHICLE` ops, appended (package version stays 5): `CAMP_VEH_LOAD_SQUAD` 12 (`vehicle_load_magic` of an `ai_actors` list: arg the ai reference, value the SEAT MASK) and `CAMP_VEH_UNLOAD` 13 (`vehicle_unload`:
value the seat mask, arg 0). The mask is the compile-time form of OpenCE's lower case seat substring (`units.c vehicle_scripting_find_available_seats` / `vehicle_scripting_unload`; the empty text is every seat); the map module's `SEAT_LABELS`
gives the labels (a30: the 14 seats of the c_dropship, bit 1..8 = the eight `CD-passenger` seats). Validation: a mask of 1 to 65535. The compiled a30 has 12 loads (100 units, the eight passenger seats take 94) and 96 unloads, the dropships'
16 teleports, 32 hovers, 38 recordings and 23 `recording_time` are real too (322 -> 117 skipped nodes). `DROPSHIP_INTERIM` is superseded (it compiles nothing where the ship is simulated). Runtime, differences and the dev image check list:
[VEHICLES.md](VEHICLES.md) "Dropships and riders". Host proof: `tests/dropship_route_test.c` (12 squads, 13 ships, 4 fly-bys, unloads exactly 5 ticks apart at 1/30 s frames).

## Marines boarding (work item E)

Caveman notes. The compile contract of the boarding; the run time, the OpenCE trace and the departures are in [VEHICLES.md](VEHICLES.md) "Marines boarding". All of it is appended (package version stays 5, no a10 byte changes).
- `CAMP_VEHICLE` op `CAMP_VEH_GO_TO` 15: `ai_go_to_vehicle` and `ai_go_to_vehicle_override` (`ai/ai_script.c` :2903 / :2930). `aux` = op | the vehicle's object name << 8, `arg` = the ai reference (encounter, platoon or squad: the loader rejects kind 3),
  `value` = the seat mask (bit n = the n'th seat of the type whose lower case label holds the script's text, from the module's `SEAT_LABELS`: a30 now lists the Warthog and the Pelican too, `test_the_seat_labels_of_the_module_are_the_ones_of_vehicles_bin`)
  + 65536 for the override form. The loader accepts masks of 1 to 65535 and the override bit, nothing above.
- Predicate `CAMP_P_VEH_GOING` (`ai_going_to_vehicle`, `ai_script.c` :2078): `arg` the vehicle's object name (range checked like the other vehicle predicates), answered by the level through `campaign_t.vehicle_query` kind `CAMP_VQ_GOING`; 0 with no
  vehicle table, so a package run by a host driver without vehicles (`campaign_test a30`) passes the waits at once as before.
- Named bipeds (`campaign_maps` `NAMED_BIPEDS`, a30: `gunner` = `first_marine/left_back`): the scenario biped is one more spawn row appended after the encounter rows (a30: id 250), `flags >> 8` = its object name + 1
  (`CAMPAIGN_SPAWN_NAMED_SHIFT`). The ai reference `CAMP_AI_NAMED | object name` (kind 3, bits 16-29 zero) matches only that row (`campaign_spawn_matches`); the encounter and squad references match it as a member, but a `CAMP_SPAWN`
  of the encounter or squad skips it (`ai_place first_marine` does not create a unit that `object_create` makes). Compiled: `object_create` = `CAMP_SPAWN` of the named reference, `object_destroy` = `CAMP_ACTOR_DESTROY` of it (no
  death, no body), `unit_enter_vehicle` = `CAMP_VEH_ENTER` with the named reference as unit, `ai_attach` to the squad the module names = nothing (any other squad: a skipped op). `campaign_named_spawn` finds the row,
  `campaign_erase_spawn` is `object_delete` of one unit (the level uses it for the riders of a deleted vehicle).
- a30 numbers: 45 `ai_go_to_vehicle` (masks: Warthog `gunner` 4, `passenger` 2; Pelican `rider` and the four `riderXX` texts), 4 `ai_going_to_vehicle`, 1 named enter, 251 spawns (the 250 encounter units, 107 in a30_a and 143 in a30_b, plus the gunner in a30_a), skipped nodes 84 -> 33, gated waits 4 -> 0.
- Tests: `tests/test_campaign_a30.py` (skip table, no gated wait, the four waits with the scripts' own periods and no timeout, the masks, the gunner row), `tests/test_vehicle_scripts.py` (the compiler, with a synthetic module), `tests/campaign_test.c`
  (validation, `test_named_spawns`), `tests/test_hsc_census.py`, `tools/assets/audit_a30_spawns.py` (`bipeds:gunner` ok).

## Dropship waves (vehicles spec P-A5)

Caveman notes (state before P-C3; the squads ride the real ship now, see above). OpenCE: `units/units.c:4912 vehicle_scripting_unload` makes riders in the seats whose label has the substring exit by seat animation 8; `vehicle_scripting_load_magic` seats a list at once. a30 has 12 loads of an
`ai_actors` list into a `c_dropship` (100 units, 8 `cd-passenger` unloads each = the 96 skipped `vehicle_unload`). Default: unchanged package; the squads are placed by `ai_place` at their start and the audit key
`dropship_squads` in `runtime_audit.json` lists them (script, dropship, encounter, squad or platoon, units, seat, unloads, landing flag, behaviour). Interim (OFF, HYPOTHESIS, vehicles spec Decision 3): map module
`DROPSHIP_INTERIM = True` compiles the first unload of a loaded squad to `CAMP_AI` value `CAMP_AI_OP_LAND` (20) with aux = the cutscene flag of the dropship's `object_teleport`; `ai.c ai_land` puts the squad on a ring (0.9 or 1.8 wu)
around the flag, `campaign_t.landing[]` + `campaign_spawn_start_pos` serve units that are not resident yet. Not in the snapshot; cleared by a fresh `ai_place`, `campaign_start`, `campaign_restore`. The loader refuses a land order whose flag
is missing. No format change: `CAMPAIGN_VERSION` stays 5, `a30.dccp` default bytes unchanged. Capacity: 250 spawns (107 + 143 per BSP) stream through `GP_MAX_ACTORS` 32 (`tests/stream_test.c`). Tests and open items: SPEC "P-A5 as built".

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


## A10 parity pass (2026-10-19)

User report: Xbox versus Dreamcast differences in the a10 opening and mission. Each row: what OpenCE does, what the port did, what changed. Nothing here is booted.

| Item | OpenCE (`D:/Workspace-Claude/game-decomps/xbox/OpenCE/source`) | Port before | Change |
| --- | --- | --- | --- |
| Doors and blast doors missing after the cryo room | `mission_a10` wakes `x10_post` after the cinematic; its 49 `object_create` calls make the not automatic doors and props (`objects/objects.c:3926-3932 object_new_from_scenario` skips them at load) | `dc_opening` (`campaign_maps/a10.py`) never woke `x10_post`; 36 not automatic doors were never created, hidden since `apply_scripted_objects` (4f209d0) | `dc_opening` wakes `x10_post` right after the movie; `campaign_begin_at` (level select) wakes it too (`wake_track`); an absent door is not solid (`devices_set_absent`); tests `test_real_a10_not_automatic_doors_are_created`, `test_real_sections` |
| Level select starts past the trigger | in single player OpenCE has no mid-mission entry but a saved game (`saved games/game_state.c:322,351 game_state_revert`); BSP switch volumes do not move the player (`game/players.c:5072-5114`); player start `game/players.c:1275 find_best_starting_location_index` | the sections used the scenario's developer `cheat_*` flags, 4.5 to 23 wu past the first trigger of each segment | each section starts at the middle of the first volume its mission thread waits on (`a10.py SECTION_TRIGGERS`: `bridge_trigger_1`, `bsp1,2`, `lifepod_1_trigger_1`, `tunnel_trigger_close`, `bsp5,6`) in a BSP that has floor there (the tunnel's is a10e, not a10f); `level.c settle_in_volume` puts the feet on the nearest floor with the body clear once the BSP's collision is loaded. Departure: the level select is a Dreamcast debug entry; earlier mission scripts do not rerun. `game_load_level` / `hs_startup` were not traced |
| Foreign doors and props in the hangar floor | an object exists on a BSP when `scenario_leaf_index_from_point` (`physics/bsp3d.c bsp3d_test_point`) finds a leaf for its position or bounding offset (`objects/object_types.c:1076-1158`); only objects in a rendered cluster draw | `.pl` membership was the cluster box alone; x10hangar's box overlaps a10a-g and held 370 rows (about 200 corridor props); the cutscenes drew every not automatic row | `convert_placements.py build_pl`: a row is in a BSP when a render cluster box holds it AND the BSP's collision tree (`bsp/<name>.dcc`) has a leaf at the position or 0.3 wu above it (271 of 273 scenery rows agree with the stored `on_bsp_flags`); x10hangar 370 to 92 rows, a10 gameplay BSPs lose 27 rows that belonged to a neighbour. Cutscene scenes also hide not automatic rows (above) |
| Cutscene soldiers vanish | no vertex budget; `render/render_objects.c:454-469 object_get_level_of_detail_pixels` gives a movie star in a cinematic the highest LOD; `models/models.c:991,1045-1049` lower LODs by projected size, none drops an object | `impostor_choose` returned NONE for a locked cutscene actor once the object share (`OBJECT_VERTEX_BUDGET`, 12000) was spent, so the rear ranks of a 15 marine formation vanished (HYPOTHESIS, 75 percent) | `impostor_choice_t.keep_far`: a cutscene character keeps its far mesh while 9000 list vertices (`CINEMA_WORLD_RESERVE`) remain; a movie star is exempt from the character LOD rule. Remaining difference: far mesh, not OpenCE's size LOD; a drop only when the list is that full. If the boot shows a starved hangar, the next rung is a static card per formation model |
| Chief outside the pod | `units/units.c unit_scripting_enter_vehicle` seats the player in the tube; `unit_scripting_exit_vehicle` leaves it | `unit_enter_vehicle` was a note: the Chief appeared only when the exit clip started | `CAMP_CHOREO_PLAYER_ENTER` (3): the Chief is drawn at the tube's `driver` marker with `CT-driver unarmed idle` while a scripted camera is on, until the exit clip. First person never draws it (the eye is inside his head). The x10 `cryo` scene was checked by arithmetic only |

## a50 as a compiled campaign (work item J1, 2026-10-19: compiler bring-up, host tested, assets built and staged, dev image NOT built, nothing booted, a50 is NOT complete)

OpenCE `main/main.c:712 scenario_paths` puts `a50` (The Truth and Reconciliation) after `a30`. a50 was an Alpha map (a scriptless package). Now `tools/assets/campaign_maps/a50.py` is PLAYABLE (`STRICT False`): `src/map.c` row alpha 0, `map.bin` bit 0 clear, `campaign.c campaign_bsp_name(2, ..)` returns `a50_exterior, a50_muster, a50_hangar, a50_control`, `campaign_section_count(2)` is 1 (beginning only), `build_map.CAMPAIGN` and `export_map_info.CAMPAIGN` list it. Package: `a50.dccp` 247,460 bytes, 139 tracks (19 automatic: 1 startup `mission_a50` and 18 continuous; 120 dormant scripts they wake), 689 spawns, 216 devices, 2826 instructions, 2999 predicates, plus `objects.bin`, `ai.bin`, `cameras.bin`, `controls.bin`, `vehpaths.bin` (47,462 bytes, 19 paths) and `runtime_audit.json`.

**Table sizes (what was measured, what was raised).**

| Table | a50 needs | Limit | Decision |
| --- | --- | --- | --- |
| Scenario globals | 128 (`inventory globals`), 113 referenced by a script node | 128 with scratch slots 116..126 (`SHAKE_TEMP` 116-121, `RANDOM_MASKS` 122-123, `RANDOM_DRAW` 124, `RUMBLE_TEMP` 125-126) and `CAMPAIGN_GLOBAL_STAGE` 127 | Pruned, table NOT raised. `PRUNE_UNUSED_GLOBALS` in the map module: `Compiler.gslot_map` keeps the referenced globals in scenario order (a node with `flags & 4` is a global reference), the 15 others are left out and listed in `runtime_audit.json pruned_globals` (`global_music_on`, `global_delay_music`, `global_delay_music_alt`, `default_encounter_delay`, `default_gravity_delay`, `default_muster_delay`, the five `grav_*_delay`, `hangar_second_limit_a/e/i/q`). 113 is below the shake scratch slots, which a new guard enforces (`player_effect_set_max_*` refuses a map whose globals reach slot 116). A map without the flag keeps the identity map: a10 and a30 are byte-identical to their packages on disk (checked 2026-10-19). `CAMPAIGN_VERSION` stays 5. |
| Spawn rows | 689 (one per placed starting location of the 33 encounters; 674 of them belong to an encounter or squad some script names, 15 do not (`muster_hangar_hall_cov`, `prison_marines_ini`), so pruning cannot reach 512) | `CAMPAIGN_MAX_SPAWNS` 512 | Raised to 768 (`src/campaign.h`; a multiple of 32 for the spawn bit arrays). `GP_MAX_PERSISTENT` 512 to 768 (`src/gameplay.h`: one record per spawn; `tests/stream_test.c` asserts it). `SAVE_VERSION` 2 to 3 (`src/savegame.h`: the spawn bit arrays are 24 words). The package format is unchanged (the header carries the counts), so `CAMPAIGN_VERSION` and the a10 golden do not move. RAM cost: `ai_state_t` 38 KB to 57 KB and `campaign_snapshot_t` +4 KB, each held twice (live and checkpoint), plus the `gameplay_t` persistent records: about 60 KB static on a 16 MB machine. Save size of a50 is measured (docs/SAVEGAME.md: `SAVE_VERSION` 5 packs the per spawn arrays; the late game fits with 56 of 200 units). |
| Tracks | 139 | 160 | fits |
| Encounters | 33 | 64 | fits |
| Device groups | 26 | 32 | fits |
| Object names / machines | 176 names, 216 machine rows | 640 | fits |
| Conversations | 44 | 64 | fits |

**What the compiler gained for a50** (each one is gated so that a10 and a30 do not change):
- `switch_bsp` (event `CAMP_BSP`). OpenCE `hs/hs.c:14974 scenario_switch_structure_bsp_evaluate` calls `scenario/scenario.c:1053 scenario_switch_structure_bsp(index)`, which loads that structure BSP and does nothing for the BSP that is already loaded (the `index != global_structure_bsp_index` test at its top). The script track blocks on the event like a trigger-volume switch (the level already loads the BSP of a pending `CAMP_BSP`, see the `level.c` comment "a script's own switch_bsp"); `campaign.c CAMP_OP_EVENT` acks a switch to the current BSP at once, and `validate()` refuses a BSP index past `CAMPAIGN_MAX_BSPS`. Uses: `mission_area5` `switch_bsp 1` (exterior to muster), `ini_prison_cleanup` and `ini_post_rescue` `switch_bsp 3`. The uses inside the skipped `cutscene_rescue` (3) and `cutscene_extraction` (2) are not compiled. The scenario's three BSP switch volumes (1 to 2, 2 to 3, 3 to 2) are the engine's (`players.c:5072-5114`). Unverified: where the player stands after a script switch (the level reuses its trigger-volume path).
- `cls`, `inspect` and `object_type_predict` are noted omissions: OpenCE `hs.c` `terminal_clear_evaluate` (console), `hs_evaluate_inspect` (debug print), `object_definition_predict_evaluate` (texture preload hint). No gameplay effect.
- `recording_play` of a ship (no end action) when the module sets `RECORDING_PLAY_ENDS_IN_HOVER`. OpenCE `cutscene/recorded_animations.c recorded_animation_play` (:633) sets no end flag and the thread end leaves the unit to its physics (:361-366); `recorded_animation_play_and_hover` adds `vehicle_hover(unit, TRUE)` at the end (:376-378). All six a50 calls are followed by `(sleep (- (recording_time x) 60)) (sleep 60) (vehicle_hover x true)`. Departure: the port holds the last pose of the baked path from the recording's end (path flag HOLD, the same as `recording_play_and_hover`), up to a tick or two before the script's own `vehicle_hover`.
- Constants: `MAX_SPAWNS` (`convert_campaign.py`, equals `CAMPAIGN_MAX_SPAWNS`). `hsc_census.py load()` now compiles with the map's own module.

**Vehicles.** The palette is `c_dropship` (3 placements: `c_dropship_a`, `hangar_dropship_a`, `hangar_dropship_b`), `c gun turret` (14 turrets, `area2_turret_a` .. `area5_turret_e`), `pelican` (`insertion_pelican`) and `wraith` (palette only: no placement and no script op). `VEHICLES = True`: `vehicles.bin` carries the four types (7 palette rows) and 18 placements. `SIMULATED_VEHICLES = ("pelican", "c_dropship")`, the two kinematic types the runtime flies from baked recordings (P-C2 / P-C3). `recorded_paths.py A50_PLANE_CHAINS` bakes the 10 chains the scripts play: `insertion_pelican` from seven flags (`cutscene_insertion` rec 0/1, `pelican_area4_a` 10/11, `pelican_area4_b` 12/13, `pelican_area5_a` 21/3, `pelican_area5_b` 16/17, `pelican_hangar_a` 5/6, `pelican_hangar_b` 8/9), `c_dropship_a` from two (14/15, 19/20) and `hangar_dropship_b` from its placement (rec 7). The chain key is `<object>#<script>` (one object plays several chains; a `(object, recording)` pair still names one path; `tests/test_campaign_a50.py` checks the table against the recordings the compiled scripts play). Ground contact uses `a50_ground_bsp` (the BSP whose `bsp_index.json` bounds hold the start flag, else free flight). Work item J2b (below, "a50 ships and gun turrets") made the gun turret a fixed vehicle (drawn, a squad unit sits in its gunner seat; it does not fire and the player cannot man it); the Wraith has no placement and no script op. `SEAT_LABELS` are the a30 tags' (the same `pelican` and `c_dropship` tags). The Pelican and dropship loads use the scripts' generic labels `rider` and `passenger` (lower case substring, `units.c`).

**Skip census** (`runtime_audit.json skipped`, 405 nodes in 143 rows, `tests/test_campaign_a50.py EXPECTED_SKIPS`; `python tools/assets/hsc_census.py --map a50` prints the same with the class of each op):

| Count | Op | Why / consequence |
| --- | --- | --- |
| 55 | `ai_automatic_migration_target` | the squads' automatic migration rule (OpenCE `ai_script.c`); migration scripts run without it (prison marines, gravity and muster waves) |
| 43 | `ai_go_to_vehicle` | the 14 gun turrets are not simulated |
| 39 | `ai_conversation` | `missing source duration for conversation sound`: a50's audio is sound effects only (no dialogue stream built, F4 not done for a50); the lines are silent |
| 33 | `ai_command_list_by_unit` | per-unit command lists (cutscene-like marine moves) |
| 25, 14, 4 | `custom_animation_list`, `custom_animation`, `unit_stop_custom_animation` | scripted animations (area5 hunters, captain, marines) |
| 22 | `ai_attach` | named bipeds turned into squad members (`enc_spawn_captain`, `enc_spawn_marines`, `mission_a50`, `mission_area5`, `mission_prison`); Keyes and the marine squads are not attached |
| 19 | `ai_status` (predicate) | encounter status (OpenCE `ai_script.c ai_scripting_status` returns the maximum `ai_scripting_assess_status` of the squad's actors); see the deadlocks |
| 16 | `object_set_permutation` | prison marine variants |
| 15, 1, 6 | `unit_exit_vehicle`, `unit_enter_vehicle`, `unit_set_seat` | Pelican passengers named as scenario bipeds (`ship_marine_*`, which are not squads) |
| 13 | `device_one_sided_set` | one-sided device power |
| 10, 9, 8, 8, 7, 5, 5, 4, 3, 1 | `ai_renew`, `ai_allow_dormant`, `ai_migrate_by_unit`, `ai_migrate_and_speak`, `ai_braindead_by_unit`, `ai_teleport_to_starting_location_if_unsupported`, `ai_kill_silent`, `ai_link_activation`, `ai_allegiance`, `ai_detach` | AI orders without a port equivalent |
| 7, 1, 1, 1 | `object_teleport`, `objects_attach`, `recording_play`, `recording_kill` | teleports of non-player objects (named bipeds), one attach, the Chief and marine recordings of `mission_area5` |
| 5, 4, 4, 3, 2, 2, 1 each | `sound_class_set_gain`, `sound_impulse_time`, `units_set_desired_flashlight_state`, `camera_set_relative`, `object_set_facing`, `object_destroy_containing`, `players_unzoom_all`, `object_create_anew_containing`, `camera_set_dead`, `activate_team_nav_point_object`, `device_group_change_only_once_more_set`, `unit_get_health`, `ai_allegiance_broken`, `game_lost` | presentation and rare ops; `game_lost` (Keyes dies) never fires, `unit_get_health` is the predicate that would trigger it |
| 1, 1 | `cutscene_rescue`, `cutscene_extraction` | the two in-level cutscenes the module skips (SKIPPED_STATICS, spec D3b). `game_win_script` still reaches `game_won`; `cutscene_insertion` and `cutscene_energy_lift` compile as written |

**Deadlock-risk waits** (6 `sleep_until` made only of skipped predicates, `runtime_audit.json gated_waits`): three can never pass, because the proceed value of a skipped `ai_status` is 0 and they wait for status 6: `mission_gravity_room` (`(= (ai_status 17:0) 6)`: the gravity-room script never goes on), `mig_marines_area5` (`(= (ai_status 17:21) 6)`) and `dialog_area5_guns` (five `or`ed status tests). The three that pass at once: `traitor_bitch` (`ai_allegiance_broken`), `dialog_muster_clear` (`(< (ai_status 17:2) 4)`) and `game_lost_script` (`unit_get_health <= 0`, so Keyes cannot lose the mission). The fix is the `ai_status` predicate (OpenCE `ai_scripting_assess_status`) in `src/ai.c` plus a new campaign predicate: not done in J1.

**Unresolved spawns:** `hangar_marines/marines_ini` (its locations have actor type -1, like a30's `the_last_stand/wolf`): 1 squad, `ai_place` cannot place it either (cause traced in J2b below: the tag's counts are 0/0 and its actor palette entry is NONE, so OpenCE places nothing either). Initial encounters (OpenCE `encounters.c:1735 encounters_create_for_new_map`, flag bit 0 `_encounter_not_initially_created_bit`): none, all 33 encounters are placed by scripts, so `startup_tracks` emits no track.

**Not done / known gaps (a50 is not playable end to end):** the `ai_status` predicate (three stuck scripts); the gun turret's gun (the turrets stand and take a gunner since J2b, they do not fire); dialogue, music and unit vocals (`aivox.NO_VOCALS_YET` lists a50, `map_has_dialogue(a50)` is 0, `ai_conversation` is skipped); the mission chain a30 to a50 in `level.c` (work item I); `ai_attach` of the named bipeds (Keyes, the marine squads); placed-dead bodies (`PLACED_DEAD_OBJECTS` not set); save size; (J2b ran the vehicle audio step again and flew the baked paths in `tests/a50_ship_route_test.c`); the dev image was not built here, and `level.c` / `vehicle.c` were not compiled for SH4.

Tests: `tests/test_campaign_a50.py` (module contract, pruning, spawns, `switch_bsp`, skip census, gated waits, baked recordings), `tests/campaign_test.c` (`campaign_bsp_name`, `campaign_section_count`), `tests/map_test.c`, `tests/menu_test.c`, `tests/test_maps.py`, `tests/test_campaign_a30.py` (registry), and the C package load of `a50.dccp` (`test_campaign_conversion.py test_every_built_package_loads_at_version_5`).

## a50 script ops (work item J2a, 2026-10-19: coded, host tested, dev image NOT built, nothing booted)

Supersedes the J1 lists above for these ops: `ai_status`, `ai_attach` (and what depends on a named biped), `ai_automatic_migration_target`, `ai_command_list_by_unit`, `ai_conversation`, `ai_migrate_and_speak`, `ai_migrate_by_unit`, `ai_kill_silent`, `ai_renew`, `ai_allow_dormant`.
The skip census falls from 405 nodes (143 rows) to 134 (`tests/test_campaign_a50.py EXPECTED_SKIPS`; the gun turrets of work item J2b took 43 more). The package grew from 689 to 711 spawn rows; `CAMPAIGN_VERSION` stays 5 (the format did not change: predicate and AI op numbers are appended), so a10 and a30 are byte identical (`test_campaign_split`, `test_campaign_a30`). `SAVE_VERSION` did not move: `ai_state_t` is not part of the VMU save (only the in-memory checkpoint copies it).

**`ai_status`** (OpenCE `ai/ai_script.c:2988 ai_scripting_status` = the maximum of `ai_scripting_assess_status` (`:4578`) over the living actors of the reference; hs `hs.c:14238 ai_scripting_status_evaluate`): predicate `CAMP_P_AI_STATUS` (`campaign.h`, appended after `CAMP_P_REVERTED`), answered by `campaign_t.ai_status`, which `level.c ai_frame` sets to `src/ai.c ai_status`. Confirmed from the source: the order of the tests and the numbers. The reading of the actor model is the port's:

| Status | OpenCE test (`ai_scripting_assess_status`) | Port reading (`ai.c actor_status`) |
| --- | --- | --- |
| 0 | `!actor->meta.active` (no actor, or dead) | the unit is dead or erased, or its squad delay has not ended (no actor yet): it adds nothing |
| 1 | `state.mode < _actor_mode_combat` | a living unit that never had a target (`seen_ever` clear), and every living unit with no resident actor (the persistent record keeps no state) |
| 2 | `!state.combat_status` | not produced: the port has no combat status of its own |
| 3 | `target_type < _actor_target_definite_orphan` | it fought (`seen_ever`) and holds no target |
| 4 | `target_type < _actor_target_visible_enemy` | it holds a target it does not see now (`target != -2`, `last_seen` 0) |
| 5 | otherwise | a visible enemy (`actor_engaged`) and the fire state idle |
| 6 | `shoot_at_target` or `throw_grenade` | a visible enemy and the fire model running (`fire.state != AIF_NONE`: holding, bursting or pausing) |

The scripts only compare against 6, 3 and 4 (`= 6`, `< 3`, `< 4`, `= 0`), so the missing 2 changes nothing they read. Departure: a unit that is not resident (the 32 nearest are) counts as idle, so a fight far from the player is not seen by `ai_status`. The J1 deadlocks (`mission_gravity_room`, `mig_marines_area5`, `dialog_area5_guns`) now wait for a real status; `runtime_audit.json gated_waits` lists two waits (`traitor_bitch`, `game_lost_script`), both pass at once.
Unverified: that a firing actor reaches 6 in play (host test only: `tests/ai_test.c`).

**Named bipeds** (OpenCE `ai_script.c ai_scripting_attach`: the unit becomes an actor of the squad; the scripts `object_create` it first): `a50.py NAMED_BIPEDS`, the a30 `gunner` mechanism (`convert_campaign.named_bipeds`, `CAMPAIGN_SPAWN_NAMED_SHIFT`), now 22 bipeds: `ini_marine_1..7` (`marines_initial/marines_ini_left` and `_right`), `keyes_prison` and `jailed_marine_1..3` (`prison_marines_ini/captain`, `marines_cellblock_d`), `captain_keyes` and `free_marine_1..3` (`prison_captain/mig_cap_u`, `prison_marines/mig_marines_u`), `ship_marine_1..7` (`marines_area5/gravity_pad_fodder`). Each is one more spawn row after the encounter rows (ids 689..710, the actor type of its squad, the biped's own placement as its start), made by its `object_create` and erased silently by its `object_destroy`. `ini_marine_3`, `ini_marine_6`, `ship_marine_2` and `ship_marine_6` are attached and loaded by the original scripts but never created: no row is alive, as no object exists in OpenCE. What a named biped now reaches: `ai_command_list_by_unit` (the 28 marine exits of the two Pelican scripts and the ledge moves; event `CAMP_AI` with the named reference and the first unit), `ai_migrate_by_unit` (8), `vehicle_load_magic` of one unit into the Pelican (the squad form `CAMP_VEH_LOAD_SQUAD`, whose match already knew kind 3), `unit_exit_vehicle` (15), the `ai_*` orders by reference. For that `src/ai.c member_of` answers a kind 3 reference from the spawn row (`campaign_spawn_matches`), where `ai_member` only knows the unit's encounter, platoon and squad. The `(player1)` forms of `unit_enter_vehicle` and `unit_exit_vehicle` are notes now: one player.
Unverified: the Pelican cargo runs (`pelican_area5_b`, `cutscene_insertion`) with real riders have no route test; the unit models are the squads' actor types, not the original bipeds' variants (`object_set_permutation` is still skipped).

**`ai_automatic_migration_target`** (`ai_script.c:1462`: `squad->automatic_migration_target = automatic` for every squad of the reference; the squad starts with its definition bit, `encounters.c:2626`): `AI_OP_AUTO_MIGRATION` (22), the flag kept in `ai_encounter_state_t.auto_flip` (a squad whose runtime flag differs from its definition bit; squads 0..63, a50 has 51 at most). The follow rule that reads it, `encounters.c:3594 encounter_update_follow` (`ai_follow_target_players`), was a shortcut in the port; `ai.c follow_tick` is now the OpenCE rule. "Present" squads are the ones with the definition bit, "migrating" ones have the runtime flag. A migrating squad is measured by the nearest of its platoon's attacking (defending, when the platoon defends) firing position groups, as the 3D distance from the position to the player's feet. The best squad is the nearest, the current one the migrating squad with a living unit whose distance is the largest; the units of every present squad move to the best one when there is no current squad or `best < current - 2 wu`. Departures: the tolerance is `follow_target_distance` when set, and the port has no `ai_follow_distance` order (2 wu, OpenCE's default); the target is the one player; the toggles are not in the VMU save (a loaded game starts with the definition bits, a checkpoint keeps them).

**`ai_conversation` durations.** OpenCE times a conversation line by its sound (`ai_communication.c`: the line ends when the sound is done, then its line delay; `game_sound.c scripted_sound_new` takes the `snd!` longest permutation length). a50 has no dialogue stream (`audio/` holds the effects only), so the compiler had no duration for the 82 line sounds and skipped the 39 calls. `a50.py SILENT_CONVERSATIONS` makes it take the length from the audio manifest's `source_sound_duration_ms` (the same source as a30's, 30 Hz ticks, integer truncation) for a sound the console has no clip for. The 39 calls, the four `sound_impulse_time` of `dialog_insertion` and their waits compile, `ai_conversation_status` runs 1 then 6, a conversation with a missing participant ends as unable (5) as in a30, and only the voice is missing. The tags are listed in `runtime_audit.json silent_sound_tags` and left out of `sound_tags` (the staging check `build_a10.audio_dependencies` asks every `sound_tags` entry to be streamed or an effect). A map without the flag, a10 and a30, is unchanged. What it does not do: the voices. They need `convert_audio.py --map a50` with every category, `stitch_music.py`, `build_dialogue.py`, `build_map.DIALOGUE_MAPS`, `map.c map_has_dialogue(2)`, `sfx_areas` and `ambient_bank` `CAMPAIGN_MAPS` and disc space (a30's dialogue and music are 22 MB staged); then the flag is removed and the durations come from the clips.

**`switch_bsp` and where the player stands (analysis, no code change).** `scenario_switch_structure_bsp` (`scenario.c:1053`) unloads and loads the structure BSP and moves nobody: the objects keep their positions, and the three a50 scripts follow the switch with a teleport (`mission_area5`: `object_teleport (player0) gravity_teleport0_flag`; `ini_post_rescue`: `object_teleport (player0) prison_player0_teleport`; `ini_prison_cleanup`: `volume_teleport_players_not_inside ... prison_teleport_flag`). The port does the same: `level.c` keeps `cam` (the player) across `level_view` loads in campaign mode, `campaign_ack` of `CAMP_BSP` sets the BSP and the transition latch (the switch volume the player stands in does not fire again), and the track goes on into the teleport event. `tests/campaign_test.c test_script_switch_bsp` pins the campaign half (a switch to the loaded BSP passes at once, another is one event, the latch, the track continues, an index past the table is refused). Unverified on the console: that no frame of physics runs between the load and the teleport.

**Not done in J2a.** `custom_animation`, `custom_animation_list` and `unit_stop_custom_animation` (25 + 14 + 4): the area 5 Covenant (`enc_area5_*`: elites, grunts, jackals, hunters) play `A50energylift` (80 frames, base animation with `dx dy` frame info: about 2.7 s of walking off the lift pad), the prison marines and Keyes play `A50CellSit`, `A50KeyesSit` and `A50CellCelebrate` (idle poses). The animation graphs of `cinematics\animations\*\level_specific\a50\a50` are not exported for a50 (`anims.json` has the units' own graphs only) and an actor has no scripted animation channel with root motion, so they stand at their start and the AI takes over at once. Presentation, not progress, but the lift walk-off leaves them on the pad until their first order. Still skipped and logged: `ai_link_activation` (4), `ai_teleport_to_starting_location_if_unsupported` (5), `ai_braindead_by_unit` of ships (7), `ai_allegiance` (3), `ai_detach` (1), `object_set_permutation` (16, prison marine variants), `object_teleport` of named bipeds (7), `unit_set_seat` (6) and the lift cutscene's chief and marines. `ai_migrate_and_speak` keeps the migration and drops the "advance" line (`ai_scripting_migrate_internal(.., generate_stimulus TRUE, advancing)`: the units have no such speech yet); `ai_kill_silent` is `ai_kill` (the silent form only drops the death vocal).

**`ai_renew` and `ai_allow_dormant`.** `ai_renew` (`ai_script.c:3353`: body and shield vitality of the reference's living actors back to full, grenades topped up): `AI_OP_RENEW` (23) sets `health` / `shield` of the resident actors to their scaled maxima (the damage fractions decay on their own, as in OpenCE; the grenade top-up and units that are not resident are not done). `ai_allow_dormant` (`ai_script.c:1363`: `squad->disable_dormant = !allow`): `AI_OP_ALLOW_DORMANT` (24), per squad bits in `ai_encounter_state_t.dormant_off`; `encounters.c:776` makes such a squad's actors never desire dormancy, which the actor update treats as `force_active` (`actors.c:3978`), so `ai.c unit_force_active` sets `GP_AI_FORCE_ACTIVE` for them (the PERF_PLAN phase 7 wake in `gameplay.c`).

Tests: `tests/ai_test.c` (status mapping, named reference orders, automatic migration and the follow rule, renew, allow dormant), `tests/campaign_test.c` (`test_ai_status_predicate`, `test_script_switch_bsp`, the predicate table), `tests/test_campaign_a50.py` (named bipeds, `ai_status`, automatic migration events, silent conversations, the census). The package was rebuilt with `build_map.py --map a50 --only campaign-runtime` (264,112 bytes, 711 spawns).

## a50 ships and gun turrets (work item J2b, 2026-10-19: coded, host tested, dev image NOT built, nothing booted)

Detail, OpenCE trace and departures: [VEHICLES.md](VEHICLES.md) "Gun turrets and the a50 ships". What changed in the campaign side:

* `a50.py`: `SIMULATED_VEHICLES` gains `c gun turret` (seat label `GT-gunner`), `PELICAN_SQUAD_LOADS` (the reinforcement Pelicans seat their `ai_actors` squad over `"rider"`: `vehicle_load_magic @insertion_pelican "rider" (ai_actors X)` is `CAMP_VEH_LOAD_SQUAD`, it used to be a noted omission), `SHIP_EXTRA_BSPS` (the Pelican also exists in the hangar BSP, where `pelican_hangar_a/b` fly it), `NOTE_UNRESOLVED`. The skip census loses its 43 `ai_go_to_vehicle` rows (`tests/test_campaign_a50.py`). a10 and a30 are byte identical (`test_campaign_split`, `test_campaign_a30`): every new compiler branch is gated by a module attribute only a50 sets.
* Route test: `tests/a50_ship_route_test.c` (wrapper `tests/test_a50_ships.py`) flies `cutscene_insertion`, `pelican_area4_a/b`, `pelican_area5_a/b`, `pelican_hangar_a/b`, `c_dropship_area4/5` and `hangar_dropship_b` from the compiled package over the real vehicle table: the two recordings of each chain in order, the ship at its flag, no jump, deleted at the end, its squad out of every seat first. The wrapper gives the eight static ship scripts a track each in a TEST COPY of the package (the shipped package runs them inlined in callers that wait for the player). Unverified: the callers themselves (`ini_area4_marine_reins`, `ini_area5_pelican`, `ini_hangar_pelican_a/b`, `ini_hangar_initial`, `mission_area5`) and their conditions (`$area4_location_index`, volumes, difficulty) were not driven.
* **`hangar_marines/marines_ini`, the unresolved spawn.** The squad has actor palette index -1 (NONE) and every one of its 7 starting locations has actor type -1, and its normal and insane counts are both 0. OpenCE `encounters.c:2158 encounter_create` places `min_count` actors (:2209, normal difficulty; 0 here, the same at every difficulty because the insane count is 0 too); `encounter_place_actor` (:3128) given a NONE or invalid palette entry only logs "cannot spawn actors in %s/%s because the actor variant specified for this squad is NONE or invalid" (:3235). So OpenCE places nothing for this squad; the port places nothing (`runtime_audit.json unresolved_spawns` now carries an `opence` note on the row). a30's `the_last_stand/wolf` (count 6, palette NONE) is the same result by the second rule. Observation for the owner of the spawn compiler (not changed, a10 and a30 packages depend on it): `convert_campaign.py` spawns `len(locations)` units for a squad whose counts are both 0 (`if count <= 0: count = len(locations)`), where OpenCE `encounter_create` places none; a50 has 44 such squads with a valid actor type (45 with `marines_ini`) (the prison `mig_marines_*` / `mig_cap_*` migration targets, `marines_u`, ...), and a30 has 10. Whether a script's `ai_place` of the whole encounter then creates more units than OpenCE does was not measured.
* **Zero-count squads, a30 (2026-10-20, `OPENCE_ZERO_COUNT`).** The observation above is now acted on for a30 only: the module flag turns off the `len(locations)` fallback in `convert_campaign.py`, so a squad
  with both counts 0 places nothing, as `encounters.c:2158 encounter_create` does (a30: `wave_2_grunt` 5, `cave_floor` bridge jackals 10, `river_marine/wounded_marine` 1, `final_banshee` pilots 6; the package has
  229 spawns, was 251). Reason: `first_wave` wave 2 had 11 units for 8 dropship seats; the 3 left over hung in the air, kept `(> 3 (ai_living_count first_wave))` of `mission_first` false and the script has no timeout
  there (the Pelican never came). `tests/test_a30_full_route.py` pins the end of `mission_first` and runs the old package without the level's overflow rule to show the stall; a10 and a50 are unchanged (a50's 44 squads
  stay as they were: measuring them is open). The count itself is still `max(normal, insane)` and not OpenCE's difficulty rule (Easy and Normal `min_count`, Hard the average, Impossible `max_count`): open.
* **Elites, stealth elites, sword elites, hunters (verified, nothing missing in the kind mapping).** The unit path rule (`hunter` 5, `elite` 4, `jackal` 3, `grunt` 2, `marine` 1, anything else 0) covers every a50 unit: `elite` and `elite special` are kind 4, `hunter` kind 5, `marine_armored` kind 1, `jackal major` kind 3, Keyes (`captain_ingame`) kind 0 (GP_CREW: unarmed, friendly, as he is in the cell). The 21 variant rows in `weapons.bin` cover all of them. `gameplay.c` has `GP_ELITE` and `GP_HUNTER` bodies (elite 110 + 70 shield, hunter 300), turn rates and speeds. Not in the port, and not added here (no OpenCE evidence was traced for a Dreamcast adaptation, and each is a feature): (1) **AI melee**: `weapon.h wpn_ai_fire_t melee_range / melee_attack_delay` are exported but nothing reads them. The 14 energy sword elites of a50 (8 `stealth elite major energy sword`, max firing range 0, and 6 `elite commander energy sword`, range 12; trigger NONE, so `gameplay.c actor_shoot` takes its `flat_shot` fallback, a 12 damage ray inside the firing range: the commander shoots like a rifle, the range 0 stealth sword elite never fires at all; HYPOTHESIS from the code, not seen running) and the 11 hunters (whose weapon is the fuel rod gun trigger, and whose melee is their main attack) do not lunge or strike; (2) **active camouflage**: the 6 stealth plasma rifle elites and the 8 stealth sword elites are drawn solid (`aim.c`, `shadow.h` and HUD.md already say the port has no active camouflage). Both differ from OpenCE's fights in either direction (harmless sword elites, a rifle with a sword's name, visible stealth elites).

## b30 as a compiled campaign (work item K1, 2026-10-20: compiler bring-up, host tested, assets rebuilt and staged, dev image NOT built, nothing booted, b30 is NOT complete)

OpenCE `main/main.c` `scenario_paths` puts `b30` (The Silent Cartographer) after `a50`. b30 was an Alpha map. Now `tools/assets/campaign_maps/b30.py` is PLAYABLE (`STRICT False`, `PRUNE_UNUSED_GLOBALS`, `SILENT_CONVERSATIONS`; K1 had no vehicles and `VEHICLES False`, K2 below set `VEHICLES True`, so every "no vehicles" in this K1 text is the state of K1 only): `src/map.c` row alpha 0, `map.bin` bit 0 clear, `campaign.c campaign_bsp_name(3, ..)` returns `b30a, b30b`, `campaign_section_count(3)` is 1 (level select offers its beginning only), `aivox.NO_VOCALS_YET` lists b30 (units are silent), `build_map.py` / `export_map_info.py` `CAMPAIGN` hold it. b40 is now the first Alpha map. The chain extends by itself: a50 -> b30, the THANK YOU screen shows at b30 (`map_info(next)->alpha`), CONTINUE after a won save at b30 begins b30 again.

**Measured package** (`build_map.py --map b30 --only placements,map-info,campaign,campaign-runtime,object-lights`, then `aivox`, staged with `stage_map`; the anims step belongs to another lane): `b30.dccp` 96,516 bytes, 11 automatic entry points (2 startup, 9 continuous) plus 56 woken dormant scripts = 67 tracks, 235 spawn rows (no unresolved squad), 135 devices, 6 controls, 74 scenario globals of which 41 are referenced (33 pruned), 63 conversation sounds timed from the source length (`silent_sound_tags`). The tables fit (spawns 768, tracks 160, conversations 64, objects 640).

**What the compiler gained for b30** (each gated by the script that uses it; a10, a30 and a50 packages are unchanged):
- `ai_conversation_line` (predicate). OpenCE `ai/ai_script.c:1128 ai_scripting_conversation_line` returns `ai/ai_communication.c:2691 ai_conversation_line`: the `line_index` of the `conversation_datum` of that scenario conversation, 999 when it has none (not begun, unable to begin, or finished and deleted). It was a skipped predicate (value 0), so `mission_beach_lz` waited `(< 1 (ai_conversation_line 1))` forever (the only deadlock-risk wait of the first b30 build). The port's `ai_conversation` runs its lines inline in the calling thread (it waits each line's sound and delay), so a read after it in the same thread finds the conversation finished: the predicate compiles to 999. Departure: in OpenCE the wait passes when line 2 starts, another thread would see the line index count up; here it passes when the conversation ends (the beach marines are sent to the Pelican after the talk, not during it). b30 reads it only in that one place.
- `object_create_containing` / `object_create_anew_containing`. OpenCE `hs/hs_library_external.c:580 / :933` call `hs_object_iterate_names_containing` (:549): `strstr` over every scenario object name in order, then `hs_object_create` (:446, a warning when the object exists) / `hs_object_create_anew` (:916, destroy then create). Each match compiles to the same `CAMP_OBJECT` create event as `object_create` of that name. b30 uses it twice: `mission_crash` makes the 23 `downed_smolder_*` scenery names, `cutscene_extraction_exit` (inlined into `obj_shafta_goal`) makes the 8 `dust_*` names. A matching biped, or a name beyond the 640 object table, is a compile error (not met on b30).
- `SILENT_CONVERSATIONS` (as a50, J2a): b30's audio has no dialogue stream, so the 19 `ai_conversation` calls (OpenCE `ai_communication.c`: a line ends when its sound has played, then its line delay) are timed from the `snd!` source length in the audio manifest; only the voice is missing.

**Skipped, on purpose** (K1 census, `runtime_audit.json skipped`: 102 nodes in 21 ops; since K2 it is 47 nodes in 11 ops, `tests/test_campaign_b30.py EXPECTED_SKIPS`; `hsc_census.py --map b30` prints the same):

| Count | Op | Why / consequence |
| --- | --- | --- |
| 35 | `object_teleport` (non-player) | `obj_shafta_goal` moves 26 objects to flags, the rest are the dropships and Pelicans of `mission_beach_lz`, `flavor_*` and `mission_shaftb`: no scripted teleport of non-player objects in the port |
| 10, 8, 7, 4, 3 | `vehicle_hover`, `recording_play_and_delete`, `recording_time`, `recording_play_and_hover`, `recording_play` | K1 only (`VEHICLES False`): the Pelicans and dropships of b30 were not simulated and the scripts that fly them carried on without them (a `recording_time` sleep is 0). K2 below simulates them: 47 skipped nodes in 11 ops remain |
| 5, 5, 3, 2, 2 | `vehicle_test_seat_list`, `sound_class_set_gain`, `unit_set_enterable_by_player`, `ai_go_to_vehicle`, `vehicle_unload` | vehicle seats and sound class gain: no port equivalent |
| 4 | `object_pvs_activate` | visibility hint for scripted cameras |
| 3, 2, 2, 1, 1, 1 | `camera_set_relative`, `unit_set_seat`, `objects_attach`, `custom_animation`, `scenery_animation_start`, `unit_custom_animation_at_frame` | cutscene-like scripted poses (`flavor_cutscene_ledge`, `obj_shafta_goal`) |
| 1, 2, 1 | `ai_allegiance`, `ai_set_blind`, `ai_going_to_vehicle` | see below |

- `ai_allegiance player human` (`main_b30`): OpenCE `ai_script.c:3297 ai_scripting_allegiance` calls `game_allegiance_create` with the friendly-fire incident threshold 5 and a difficulty decay time (300 / 450 / 1200 / 2700 ticks) when one team is the player's and the other is human (`requires_communication`). Not implemented: it is not cheap (a per-team incident counter and a betrayal rule in `ai.c` / `gameplay.c`, not files of this item). The marines are friendly to the player from placement anyway; only the turn-hostile-after-5-incidents rule is missing. Confirmed by reading `ai_script.c`; no runtime trace.
- `ai_set_blind` (`obj_shafta_goal`, 2 calls): OpenCE `ai_script.c:1707` calls `encounter_set_blind(encounter, blind)`. **Real since CAMPAIGN_VERSION 6 (2026-10-20): `AI_OP_SET_BLIND`, see "CAMPAIGN_VERSION 6" at the end** (the shaft ambush Covenant are blind while the script says so; the note that they saw the player early no longer applies).

**Deadlock-risk waits** (`gated_waits`, 3, all pass): `mission_beach_lz` `ai_going_to_vehicle` (skipped, has a 10 s timeout), `obj_shafta_goal` x2 `vehicle_test_seat_list` (skipped, proceed value 1: the player is taken as seated). `game_won` is the last statement of `obj_shafta_goal` and compiles to the `win` event; every wait before it is a device group, a volume test or one of those passing waits.

**Not done / known gaps (b30 is not playable end to end):** the beach Pelican and the shaft dropships (no simulation or baked paths; marines never ride), the holo map room beats, unit vocals and dialogue (`map_has_dialogue(b30)` is 0), allegiance and blind (above), any new actor type b30 places that the port lacks. No boot has happened; every b30 statement here is a host result.

Tests: `tests/test_campaign_b30.py` (module contract, tables, 235 spawns, 67 tracks, globals, skip census, 63 silent sounds, `ai_conversation_line` 999, the 23 smolder and 8 dust creates, zero deadlock risk, `game_won`, the built package), `tests/campaign_test.c` (`campaign_bsp_name(3, ..)`, `campaign_section_count`), `tests/map_test.c` (alpha only from b40, b30 `map.bin`), `tests/menu_test.c` (b40 is the Alpha stand-in), `tests/test_maps.py` (the Alpha package is b40's), `tests/test_campaign_integration.py` (a50 -> b30, thanks at b30, four Continue cases), `tests/test_placed_dead.py`, `tests/test_campaign_a30.py` (registry).

## b30 ships (lane B, work item K2, 2026-10-20: assets rebuilt and staged, host tested, no C source changed, dev image NOT built, nothing booted)

`b30.py` now has `VEHICLES = True`, `SIMULATED_VEHICLES = ("warthog", "pelican", "c_dropship")`, the a30 tags' `SEAT_LABELS`, `VEHICLE_PATH_OBJECTS` (8 scenario objects), `RECORDING_PLAY_ENDS_IN_HOVER`, `PELICAN_SQUAD_LOADS`, `CAMERA_RELATIVE_JUMP` and, since the correction below, `NEVER_CREATED_VEHICLES` (the first pass also had `SHIP_EXTRA_BSPS`; it was wrong and is gone). The palette is warthog (3 placements: `jeep`, `downed_hog`, one unnamed that exists from the start), banshee (3), lifepod (none), pelican (6), c_dropship (4), `b30_falling_box` (7) and ghost (4). No script creates a Banshee, Ghost or falling box (their objects are `not placed` and no `object_create` names them; the extraction cutscene only `object_teleport`s the boxes; CONFIRMED in `OpenCE/source/hs`: an object name that no object carries casts to NONE (`hs_runtime.c` :1860 `hs_cast` -> `object_index_from_name_index`, and :1750 `hs_object_name_to_object_list` gives a NONE list), and `hs_library_external.c` :1037 `hs_object_teleport` does nothing for `object_index == NONE`), so they need no runtime support and stay out of `SIMULATED_VEHICLES`. `vehicle_type_simulated` is true for any jeep type, so `level.c vehicle_models_load` loaded the box model (10 KB + 23 KB of texture) in b30a although no box is ever made; the correction below gives the box placements no BSP, so it does not load any more.

**Skip census.** 102 nodes in 21 ops (K1) fall to **47 nodes in 11 ops** (`tests/test_campaign_b30.py EXPECTED_SKIPS`): `vehicle_hover`, `recording_play_and_delete`, `recording_play_and_hover`, `recording_time`, `vehicle_test_seat_list`, `unit_set_enterable_by_player`, `ai_go_to_vehicle`, `ai_going_to_vehicle`, `vehicle_unload` and `camera_set_relative` are real, and so are the 8 ship teleports. The 3 gated waits of K1 are gone (`gated_waits` is `[]`). What is left is no ship op: `object_teleport` 27 (7 falling boxes, 16 dust emitters, 4 bipeds), `sound_class_set_gain` 5, `object_pvs_activate` 4, `unit_set_seat` 2, `objects_attach` 2, `ai_set_blind` 2, `ai_allegiance` 1, `custom_animation` 1, `scenery_animation_start` 1, `unit_custom_animation_at_frame` 1, `recording_play` 1 (a biped in `flavor_cutscene_ledge`). The package is 97,536 bytes (was 96,516).

**The chains** (`recorded_paths.py B30_PLANE_CHAINS`, key `<object>#<script>`, 9 chains, 13 baked paths, `vehpaths.bin` 43,082 bytes; decoded with `hsc_census.py --map b30 --dump`): `cutscene_insertion` insertion_pelican_1 flag 4 rec 15 hover / 18 delete and insertion_pelican_2 flag 5 rec 16 / 17; `mission_beach_lz` hog_pelican flag 23 rec 28 / 29 (it carries the jeep in its cargo seat); `obj_shafta_goal` extraction_pelican flag 10 rec 19 hover, then `cutscene_extraction_exit` (inlined) `vehicle_hover false` and `recording_play` rec 20, and extraction_pelican_2 flag 21 rec 22; `flavor_lid_cship` flag 2 rec 9; `flavor_shafta_inv_cship` flag 22 rec 33; `flavor_shafta_entrance_cship` flag 24 rec 27 (player at beach_5) or rec 26 (beach_3 and the default branch), two chains of the one object (the chain key carries a suffix, the object is the part before `#`). Recordings 20 and 22 are plain `recording_play`: OpenCE `recorded_animations.c recorded_animation_play` (:633) sets no end flag and the thread end leaves the ship to its physics (:361-366), and no `vehicle_hover` follows them in b30 (a50's six did). Departure: the port holds the last pose of the baked path from the recording's end (`RECORDING_PLAY_ENDS_IN_HOVER`, path flag HOLD). Rec 20 is 804 ticks and ends about where the script destroys the Pelican; rec 22 is 1215 ticks and the cutscene ends with `game_won`, so the held pose is on screen for at most the tail of the cutscene (HYPOTHESIS from the script waits, not measured).

**Ground contact of the bake.** OpenCE collides a ship with the structure BSP that is loaded. `B30_GROUND` names the three chains whose scripts run after `obj_shafta_goal`'s `switch_bsp 1` (extraction_pelican, extraction_pelican_2, shafta_inv_cship): they fly over b30b, every other chain over b30a (`b30_ground_bsp`). WRONG, corrected below: the three shaft A ships fly while b30a is loaded, `B30_GROUND` is gone and every chain is baked over b30a. The deviations measured here stand (free flight against the BSP's `.dcc`, largest position deviation over b30a: extraction_pelican 4.6 wu, shafta_inv_cship 7.0, shafta_cship rec 27 2.5, lid_cship 1.6, insertion_pelican_2 0.9; over b30b every path was 0.000 only because the ships never touch b30b's geometry).

**BSP masks (`SHIP_EXTRA_BSPS`).** WRONG, removed (see "b30 ship BSP correction" below). The first pass added b30b to the masks of extraction_pelican, extraction_pelican_2 and shafta_inv_cship; every b30 ship exists only in b30a (mask 1). The jeep is in b30a, where `flavor_shafta_inv_cship`'s `volume_test_objects vol:shaftA_platform @jeep` finds it, as OpenCE does.

**Marines (OpenCE `units.c:5329 vehicle_scripting_load_magic`).** A unit that already sits in a vehicle leaves its seat first and boards the new one (:5385-5395). `cutscene_insertion` loads two different squads (`beach_lz_marine` squad 0 `left_marine` into pelican 1, squad 1 `right_marine` into pelican 2; the two `ai_actors 17:22` of the dump are the squad references 0x80000016 and 0x80010016), so each Pelican keeps its own: 4 and 5 marines at Normal, all 9 leave by `vehicle_unload` before their ship flies off. `PELICAN_SQUAD_LOADS` is what compiles them. The player rides pelican 1 (`unit_enter_vehicle (player0) @insertion_pelican_1 "p-riderlf"`) and leaves it before it departs.

**Departure that remains: `camera_set_relative` with a transition.** `cutscene_extraction_exit` sets 13:19 at once and 13:20 over 240 ticks, both on the extraction Pelican. The compiler refused any transition (`ValueError`), `campaign.c` still refuses a `CAMP_VEH_CAMERA` value other than 0 and `level.c script_camera_set_relative` jumps. `CAMERA_RELATIVE_JUMP` (a localized change in `convert_campaign.py`; only b30 sets it, the a30 and a50 packages are byte identical) compiles the 240 tick one as the jump and logs it (`runtime_audit.json approximations`). Remaining difference: the camera is at the end offset from the start of the 8 second sweep. Not applied; patch for whoever owns `level.c` / `campaign.c` (the offset eases with the same quintic as `script_camera_update`; orientation and field of view already ease through `script_camera_set`):

```c
/* campaign.c:426 */  if (op==CAMP_VEH_CAMERA && (in->b>=65536u || !(in->value>=0.0f && in->value<32768.0f))) return 0;
/* convert_campaign.py camera_set_relative: the last line */  self.veh_event("camera", vname, point, float(self.constant(args[1])))   /* and drop the CAMERA_RELATIVE_JUMP note */
/* level.c script_camera_t */  float rel_from[3]; int rel_ease;
static float script_camera_ease(void) {   /* the factor script_camera_update applies to the running transition, 1 when none */
    if(scam.timer<=0.0f || scam.total<=0.0f) return 1.0f;
    float t=1.0f-scam.timer/scam.total;
    return t*t*t*(t*(t*6.0f-15.0f)+10.0f);
}
/* script_camera_follow: replace `float eye[3]={focus[0]+scam.rel_off[0],...};` */
    const float k=scam.rel_ease ? script_camera_ease() : 1.0f;
    float eye[3];
    for(int i=0;i<3;i++) eye[i]=focus[i]+scam.rel_from[i]+(scam.rel_off[i]-scam.rel_from[i])*k;
/* script_camera_set_relative(uint32_t index, uint32_t name, float ticks) */
    if(index>=camera_point_count || name>=CAMPAIGN_MAX_OBJECTS) return;
    const int chained=scam.have && scam.rel_name==name+1u;   /* already relative to this object: the offset eases */
    float start[3]; memcpy(start,scam.rel_off,sizeof(start));
    script_camera_set(index,ticks);
    scam.rel_name=name+1u;
    memcpy(scam.rel_off,camera_points[index].pos,sizeof(scam.rel_off));
    scam.rel_ease=chained && scam.timer>0.0f;
    memcpy(scam.rel_from,scam.rel_ease ? start : scam.rel_off,sizeof(scam.rel_from));
    script_camera_follow();
/* vehicle_script_event: */  if (op == CAMP_VEH_CAMERA) { script_camera_set_relative(e->arg, name, e->value); return; }
```

**Build.** `build_map.py --map b30 --only bitmaps,bsp,models,anims,vehicles,vehicle-audio,sfx,vehicle-paths,campaign-runtime` (`anims` runs with `--vehicles`, `models` and `bitmaps` with `--vehicle-lod`), then `stage_map("b30")` into `assets_build/disc`. Not rebuilt: tags, hud-sprites, object-lights, placements, weapons, map-info, collision (the `.dcc` and `.dcv` came out byte identical), impostors, audio, footsteps, ambient. Three things to know. (1) The b30 `bitmaps.pak`, BSPs and `models.pak` were stale against the converters (the BSPs were DCBS v5 of 2026-10-16, the bitmaps had the old 64 px cube category and skipped the p8 bump maps), so rebuilding them for the vehicle policy also brought b30 up to the current format (BSP v6 with the world_env row: b30a 2.37 MB, 1193 chunks; env cubes 128 px; the elite, grunt, hunter and jackal models changed bytes, not triangle counts). The runtime reads v5 and v6. (2) `impostors.pak` was already stale for 35 of 86 cards before this item; `scenery\c_storage\c_storage` is now one more (it is also the falling box model, which the vehicle policy gives 208 triangles and no card). Not rebuilt. (3) Somebody ran `convert_anims.py --map b30` without `--vehicles` at 12:48 and wrote an `anims.pak` with no vehicle graph; `tests/test_b30_ships.py test_b30_anims_keep_the_actor_palette_graphs` caught it. b30 anims must be built with `build_map.py --map b30 --only anims`: the result has the 7 vehicle graphs, the riders rows, the melee rows and the jackal and hunter actor-palette graphs (24 graphs, 75 model maps, 4.28 MB).

**Numbers (host, `tests/b30_ship_route_test.c` via `tests/test_b30_ships.py`).** The compiled package is driven with the real `src/vehicle.c` over the built `vehicles.bin` + `vehpaths.bin`. Every chain plays exactly its recordings in order (`cutscene_insertion` 15:1031 + 18:1020 and 16:1072 + 17:957 ticks, `mission_beach_lz` 28:838 + 29:864, `obj_shafta_goal` 19:818 + 20:804 and 22:1215, the flavor ships 9:468, 33:981, 27:1182, 26:831). Each ship starts 0.003 wu from its flag, the largest step is 0.38 wu per tick (no jump), and the start of a later recording is 0.000 wu from the end of the one before it (the bake is continuous through the hover pause). The delete chains end with the ship and its object gone, nobody is aboard when a ship flies off for good, the 9 beach marines are loaded and all leave, the jeep rides in the cargo seat of hog_pelican (cargo loads 1, unloads 1) and two marines then take its gunner and passenger seats, `obj_shafta_goal` holds at the extraction seat test until the player takes `p-riderlf`, then flies recordings 20 and 22 and reaches `game_won`. `tests/test_b30_ships.py` has 19 tests since the correction below (module, step order, the chain table against the recordings the compiled scripts play, seat labels against `vehicles.json`, palette and masks, vehpaths contents, census, vehicle audio bank, anims keep the jackal and hunter graphs, and the six BSP tests of the correction). Edited because b30 stopped being a map without vehicles: `tests/test_campaign_b30.py` (census, no gated wait), `tests/test_export_vehicles.py`, `tests/test_vehicle_audio.py`, `tests/test_vehicle_draw.py` (b40 is the vehicle-less stand-in). The a10 `anims.pak`, `models.pak` and `a10.dccp` are byte identical (md5 before and after), and the a30 and a50 `.dccp` and `vehpaths.bin` compile again byte identical with the new code.

**Not proven.** Nothing was booted and `level.c` was not compiled for the SH4 by this item (no C source under `src/` changed). The host route stands the level's vehicle glue in with a flat floor for the jeep. The marines' walk, the exit spots, the seated Chief in a Pelican over the b30a platform, the draw of the three types in b30a, the sound of the loops and the camera follow of `camera_set_relative` are the level's and were not seen. Which BSP is loaded when a ship script runs is read from the scripts, the switch volumes and the collision files (see the correction below), not seen running. Memory after the correction: b30b loads no vehicle model (`vehicle textures per BSP`: b30a 339 KB, limit 1024).

## b30 ship BSP correction (lane A, 2026-10-20: assets rebuilt and staged, host tested, no C source changed, dev image NOT built, nothing booted)

**Defect (a reviewer's HIGH finding, CONFIRMED independently).** The K2 item above added b30b (BSP 1) to the masks of `extraction_pelican`, `extraction_pelican_2` and `shafta_inv_cship` (`SHIP_EXTRA_BSPS`) and baked their paths over b30b (`B30_GROUND`), on the belief that these ships fly while `obj_shafta_goal`'s `switch_bsp 1` is in force. They fly while b30a (BSP 0) is loaded. The first half of the belief is right (OpenCE keeps a named object through a BSP switch: `objects/object_types.c` :1030-1042 deletes only unnamed objects of the remove-on-switch types, and `scenario/scenario.c scenario_switch_structure_bsp` :1053 moves nobody); the second half, which BSP is loaded, was read from the script order alone and is wrong because the script order ignores the player.

**OpenCE trace (CONFIRMED by reading `OpenCE/source`).**

| Function | Establishes |
|---|---|
| `game/players.c players_update_after_game` :4999, the block at :5072-5114 | every tick, a player whose unit is inside a scenario bsp switch trigger volume whose `source_structure_bsp_index` is the loaded BSP calls `main_switch_structure_bsp(destination)`. The BSP follows the player, not the script. |
| `hs/hs.c scenario_switch_structure_bsp_evaluate` :14974 | the script `switch_bsp N` is the same switch with no player involved |
| `hs/hs_library_external.c hs_object_teleport` :1037-1055 | an object that is not there (`object_index == NONE`) is not moved: the seven falling boxes the extraction cutscene teleports |
| `objects/object_types.c object_types_place_objects` :1046-1170 | an object with the `not automatic` placement bit is created by a script only |

**Evidence (measured offline with the real `src/collision.c` on the built `bsp/*.dcc`, `bsp_index.json` and `campaign/inventory.json`).**

* b30 has two switch volumes: `bsp0,1` (corner 4.94 -14.11 3.57, size 1.8 x 2.5 x 2.7) and `bsp1,0` (11.62 -14.25 6.01, size 1.2 x 2.2 x 2.2). They sit on the walkway that leaves shaft A: walkable floor from z 3.6 at x 5 to z 6.3 at x 13 along y -13 in both BSPs. The corridor after it (x 13 to 15) rises from y -12 (z 6.3) to y -18 (z 8.8) in both BSPs, and from y -19 on (z 9.3) and on the whole pickup platform (z 9.0..9.3, x 20 to 36) only b30a has floor. The walkway is the only way from the control room (b30b, z -15) to `vol:shaftA_entrance` (corner 12.9 -25.7 7.2, size 2.8 x 10 x 5), and it crosses `bsp1,0` (source 1, destination 0). So the player is in b30a before he reaches the entrance.
* `obj_shafta_goal` waits for the player in `vol:shaftA_entrance` with no timeout, then wakes `flavor_shafta_inv_cship`, waits 210 ticks and creates the extraction Pelican. Its end is a hover over the platform where the player boards. Vertical rays from z 14 over (30 -24), (33 -18), (28 -28) and (32 -26) hit z 9.0 in b30a and nothing in b30b (`tests/test_b30_ships.py test_b30b_has_no_floor_under_the_pickup_platform`).
* 0 of the 12,081 tick poses of the 13 baked recordings lie inside b30b's bounding box (x -42.4 to 29.2, y -37.9 to -7.3, z -108.7 to 18.9).
* The wrong bake ended the extraction Pelican's rec 19 at (36.8, -20.5, 10.6): floor z 4.4 there, about 3 wu past the platform edge (the platform edge at y -20 lies between x 32, floor 9.0, and x 34, floor 4.5).

**What changed.** `campaign_maps/b30.py`: `SHIP_EXTRA_BSPS` removed (the comment keeps the evidence), `NEVER_CREATED_VEHICLES = falling_box_1..7` added. `recorded_paths.py`: `B30_GROUND` removed, `b30_ground_bsp` returns b30a. `export_vehicles.py`: `never_created_names()`; those placements get no BSP (`bsp_mask 0xFFFF`, which `level.c vehicle_models_load` and `vehicles_reconcile` read as never loaded and never made), the VRAM budget leaves them out, the report has `placements_never_created`. a30 and a50 have no such attribute and are unchanged (a50 keeps `SHIP_EXTRA_BSPS`: its hangar Pelican really flies in the hangar BSP).

**Numbers.** All ship masks are 1 (b30a only), the seven boxes 0xFFFF. `vehpaths.bin` is 43,082 bytes as before, with other contents in the three shaft A chains only: extraction_pelican rec 19 now ends at (33.07, -18.11, 11.26) over floor 9.05 (was 36.8, -20.5, 10.6), rec 20 starts there and ends at (21.3, 24.6, 22.0) (was 25.0, 22.2, 21.3), shafta_inv_cship rec 33 ends at (-20.1, -35.4, 22.2) (was -24.0, -29.9, 20.2); extraction_pelican_2 is identical (0.00 deviation over either BSP); the ten other paths come from chains that were baked over b30a before and after, so they have the same inputs (not compared byte for byte: the old file was overwritten). Ground contact over b30a (largest position deviation against free flight): extraction_pelican 4.60 wu, shafta_inv_cship 7.02, shafta_cship rec 27 2.54, lid_cship 1.56, insertion_pelican_2 0.85, the rest 0.00. `vehicles.bin` 15,600 bytes (same size). Vehicle textures per BSP: b30a 362.7 KB to 339.3 KB (347,490 B: the box bitmap, 23,894 B, plus the 10 KB box mesh no longer load), b30b 92.0 KB to none (the Pelican and c_dropship models, 65 KB, and their 94,212 B of textures no longer load there). Sound: one block `vehl0` 154 KB in b30a (was `vehl0` 61 KB in b30a and `vehl1` 97 KB in b30a and b30b), so b30b's AICA residency is 95 KB lower; `vehsfx.bin` 1,104 to 1,088 bytes, `sfx_index.bin` 46,368 to 46,336, `sfx_play.bin` 498,428 to 498,408. `b30.dccp` (97,536 bytes, md5 0fcde7e9...), `anims.pak` (c4bcba8a...), `models.pak`, the BSPs and every other b30 file are byte identical; `runtime_audit.json` differs from the previous build's (23b2e62c to 23563c0c) with an identical package and a second run reproduces the new md5; cause not looked at (HYPOTHESIS: the earlier build ran an older `convert_campaign.py`, which another lane edits).

**Extraction boarding (computed offline, not run through the C code).** At the hold of rec 19 the Pelican's centre of mass is 2.2 wu over the platform (floor 9.05). The entry points of `P-riderLF` and `P-riderRF` (`units.c unit_find_nearby_seat`, `VEHICLE_ENTER_DISTANCE` 1.0 wu from the player's bounding sphere centre to the nearer of entry and seat point) are (33.44, -18.14, 9.79) and (32.84, -18.19, 9.85), 0.74 and 0.80 wu over the floor, so a Chief standing on the platform (centre about 0.35 over the sole, `level.c vehicle_body_centre`, HYPOTHESIS for the height) is 0.39 to 0.45 wu under them: reachable without a jump, with about 0.9 wu of horizontal reach to spare. The marker maths mirrors `level.c vehicle_markers_setup` (bind[node] times marker), `vehicle.c vframe_of / seat_points_in` and `path_eval`; `tests/test_b30_ships.py test_the_extraction_pelican_hovers_in_reach_of_the_platform` pins it. Whether the Pelican's hull blocks the player on the platform is the level's collision and was not looked at.

**Falling boxes (`b30_falling_box`, jeep type).** The seven placements are `not placed`; no compiled script creates one (`test_nothing_creates_the_falling_boxes` reads the CAMP_OBJECT events of the compiled package; the `object_create_anew_containing "dust"` and `object_create_containing "downed_smolder"` strings match no box name; the static script `extraction_build` is called by nobody and `hsc_census.py --dump` cannot decode it, an index error in a global lookup, so its body was not read). The clean rule is data, not a runtime change: `NEVER_CREATED_VEHICLES` names the objects, the exporter gives them no BSP, `vehicle_models_load` finds no placement for the type and loads nothing. Saves the 33 KB of the box in b30a (10 KB mesh, 23.9 KB texture). `models.pak` still holds the box model (disc size unchanged; `scenery\c_storage\c_storage` is also in it).

**Host route.** `tests/b30_ship_route_test.c` now checks that every ship placement is in b30a only and the box placements have no BSP, and its `obj_shafta_goal` run walks the player across `bsp1,0` (campaign.c :610-626 switches 1 to 0 at the volume) before the entrance; with the crossing removed the run fails on `c.state.bsp == 0`. The `flavor_shafta_inv_cship` run now starts in BSP 0.

**Build and staging.** `build_map.py --map b30 --only vehicles,vehicle-audio,sfx,vehicle-paths,campaign-runtime` (table order; `sfx` is needed because `vehicle-audio` rewrites the `vehl` play blocks that `sfx` merges into `sfx_index.bin` / `sfx_play.bin`), then `stage_map("b30")` into `assets_build/disc` instead of `build_a10.py --stage-only`: that one removes and rebuilds the whole disc folder while other lanes work, and a b30 change needs nothing else. Checked right after that call: the 105 files of `assets_build/disc/a10` and the other 520 files outside `disc/b30` were byte identical before and after (other lanes rebuilt a10 and b30 bitmaps, models and cinematics and restaged the whole disc at 13:51, after this lane; `vehicles.bin` was re-exported in memory against the new b30 `models.pak` and `bitmaps.pak` and is byte identical, the vehicle sounds have no marker, so nothing here needed a rebuild); `assets_build/a10/campaign/a10.dccp` is 4010fa6d... and `a10/anims.pak` f5691c1d... as before. `convert_anims.py` was not run.

**Tests.** `tests/test_b30_ships.py` (19 OK: the ground rule is b30a for all 9 chains, no ship mask names b30b, the switch volumes, no baked pose in b30b's box, no floor under the platform in b30b, boarding reach, nothing creates the boxes, loops in b30a only, and the C route), `test_campaign_b30` + `test_export_vehicles` + `test_vehicle_audio` + `test_vehicle_draw` (79 OK), `test_a50_ships` + `test_campaign_a50` (22 OK, a50 is untouched).

**Not proven.** Nothing was booted and `level.c` was not compiled for the SH4 (no source under `src/` changed). That the player cannot reach the entrance without crossing `bsp1,0` is read from the floor probes and the volume placement, not seen running; the Chief's trigger test point at the low end of `bsp1,0` (floor z 6.0 to 6.2, box from z 6.009) is HYPOTHESIS. Boarding reach is arithmetic on the baked pose, not a played boarding. A known limit that is not new: a BSP switch rebuilds the vehicle table from the placements (`level.c vehicle_models_load` / `vehicles_reconcile`), so a player who walks back down shaft A (`bsp0,1`) while the extraction Pelican waits drops it, and it comes back at its placement, not on the hover pose; OpenCE keeps the named Pelican through the switch. The old mask did not fix that either; not changed here.

## Actor-palette animation graphs on a30 and a50 (lane A, 2026-10-20: anims rebuilt and staged, host tested, dev image NOT built, nothing booted)

**Why.** An encounter squad names an `ai_actor_palette` entry (an `actv` tag), not a biped (OpenCE `ai/ai_script.c` :2135-2147 reads the palette entry; `ai/actors.c` :2708-2711 and :2899 create the unit object from `actor_variant_definition->unit_reference`; `units/units.c unit_new` :2505 sets up the unit's animation state from `unit_definition->object.animation_graph`). The scenario `biped palette` that `convert_anims.py` read before never lists a jackal, a hunter, the a30 crewman or the a50 elite special, so those models had no `DCAR` row: `src/level.c load_anims_graph` returns at the missing row with `m->graph == NULL` and `m->idle == -1` (CONFIRMED by reading the code; how that looks on screen was not seen). `convert_anims.py actor_palette_bipeds()` (new, `tests/test_anims_actor_palette.py`) adds the palette's biped graphs, `setdefault` so a model an earlier pass mapped keeps its graph.

**What the rebuild added** (`python tools/assets/build_map.py --map a30 --only anims`, same for a50; 4-5 s each):

| map | `anims.pak` before | after | new rows |
|---|---|---|---|
| a30 | 3,558,940 B | 4,022,124 B (+463,184, +0.44 MiB) | jackal graph `0x80000000 \| 2486` 453,932 B + `DCDA` 8,376 + `DCWC` 68 + `DCFA` 100 + `DCMA` 8 + `DCVS` riders 396, model maps jackal (2468, 40 B) and crewman (2102, 32 B; the crewman shares the resident marine graph 398) |
| a50 | 4,050,876 B | 4,514,092 B (+463,216, +0.44 MiB) | the same jackal rows for antr 2499, model maps jackal / jackal major (2483) and elite special (2237, 40 B; shares the resident elite graph 1537); the hunter was already baked through a50's biped palette |

Every spawn model of a30 (6 models, 229 rows) and a50 (8 models, 711 rows) now has a rig map and a graph, none with an unmapped node (`tests/test_anims_alpha_maps.py`). Jackal and jackal major share one graph; the `DCDA` has per-tag rows (`THRESHOLDS DIFFER`, the same mechanism as the marines).

**a10 is untouched (proved).** The converter run for a10 with the old `HEAD` `convert_anims.py` and with this one gives the same `anims.pak` (md5 `d1eb5934a06ea5aff2f69405af4abf58`) and `anims.json`. The shipped `assets_build/a10/anims.pak` (`f5691c1d...`) is that file plus one row, key 3363, the `H2_Cortana` custom-actor rig `custom_models.py apply` appends afterwards; rebuilding the shipped file from the regenerated one plus that row reproduces the md5. `assets_build/a10/{anims.pak,models.pak,campaign/a10.dccp}` md5 and all 105 files of `assets_build/disc/a10` were identical before and after `build_a10.py --stage-only`. Running `convert_anims.py --map a10` in place would drop the custom-actor row until `custom_models.py` runs again (existing behaviour, not new).

**Residency per BSP (CONFIRMED by reading `src/level.c`).** `level_view` loads one BSP and `unload_assets()` (`unload_bsp` + `unload_models`) frees every model and graph when it returns, so a BSP switch reloads; nothing accumulates across BSPs (OpenCE `scenario/scenario.c scenario_switch_structure_bsp` :1053 unloads the old structure first). `load_models` loads the graphs of the BSP's `.pl` rows, of the spawn rows whose `bsp` is this one (`load_slot` -> `load_anims` -> `load_graph`), of the first-person weapons and of the Chief's body (`MAX_GRAPHS` 48). The jackal spawns in every BSP of both maps (a30 15 / 34 rows, a50 30 / 35 / 33 / 12), so limiting the graph to the BSPs that need it saves nothing; no smaller adaptation was built. The jackal skeleton (27 nodes) is shared with no other unit.

`python tools/assets/campaign_floor.py a30 a50 b30` (new; the `build_a10.py campaign_dependencies` sum for any compiled map: BSP + collision + light grid + models + graphs with their `DCDA / DCWC / DCDV` rows + the Chief's body + `campaign/*.bin`; a floor, not a runtime peak):

| BSP | graphs | before | after |
|---|---|---|---|
| a30_a / a30_b | 20 / 17 | 8.16 / 8.25 MiB | 8.60 / 8.69 MiB |
| a50_exterior / muster / hangar / control | 15 / 16 / 17 / 16 | 7.03 / 9.27 / 9.38 / 9.18 MiB | 7.47 / 9.71 / 9.82 / 9.63 MiB |

For scale: b30a 9.79 MiB (built before this lane), a10b 9.34 MiB (the worst area `build_a10.py` prints today). The printed hard gates do not move: first-person rigs 815 KB of 1280 KB (`FP_LIMIT`), Chief body 864 KB of 1024 KB (`PLAYER_BODY_LIMIT`), sound RAM untouched. a50_hangar is now the highest floor of the built maps, +0.48 MiB over a10b. **Judgement:** inside the repo's gates, so no adaptation; HYPOTHESIS that it fits the 16 MiB console with executable, stacks and scratch on top (the floor leaves those out; a quiet a10 scene read 62% RAM in a PROFILING screenshot). Unproven until a VERBOSE PEAK reading on a50_hangar and b30a. If the console says it is tight, the least invasive cut is baking only the clips the AI plays for the jackal (idle, move, fire overlay, melee, death, ping, seat clips) instead of all 73; not built, not sized.

Tests: `tests/test_anims_alpha_maps.py` (spawned models mapped, jackal rows, graphs per BSP below `MAX_GRAPHS - 8`, floor under 10 MiB as a tripwire, not a measurement), `tests/test_anims_actor_palette.py`, `tests/test_a10_pak_unchanged.py` (structural; the regeneration case needs `A10_PAK_GOLDEN`, which would have to exclude the custom-actor row).

## AI melee animation (lane C, 2026-10-20: coded, host tested, `level.c` / `anim.c` compile for the SH4, dev image NOT built, nothing booted)

**What it does.** `gameplay.c` already ran the AI swing (hunters, sword and rifle elites: "AI melee" in `gameplay.c`, `GP_EVENT_ACTOR_MELEE` at the strike, `melee_state` / `melee_age` for the swing, the blow on the key tick) but nothing drew it: the unit slid forward in its walk or idle pose and the damage landed from nowhere. `level.c` now plays the unit's melee attack clip for the whole swing. b30 only at the time (the `DCMC` row is written only for a map in `convert_anims.py MELEE_MAPS`, so a10 keeps its `anims.pak` byte for byte; since lane B's "AI melee permutations ..." section below the set is every map but a10 and a30 / a50 / b30 are rebuilt with the rows).

**OpenCE trace** (read 2026-10-20, source paths relative to `OpenCE/source`):

| Function | Establishes (CONFIRMED) |
|---|---|
| `ai/action_charge.c` :714 -> `units/units.c unit_melee_attack_begin` :4334 | refused in hard ping, dying, seat transitions, ai impulse, another melee, grenade, resurrect, leap (4345-4361); else `unit_animation_set_state(_unit_state_melee_attack)` (4388), `melee_attack_state = 1` (4412) |
| `unit_animation_set_state` :10501, state switch :10611 | the clip is the **weapon class** animation `_unit_weapon_class_animation_melee_attack` (slot 39 of `units.h:255-309`, not a weapon *type* slot like fire-1) of the `stand` seat's class that `unit_set_or_test_seat_and_weapon_label` (:8151) chose for the unit's weapon label; permutation drawn with `animation_choose_random_permutation_internal` (:10753); frame 0; `object_start_interpolation` 6 ticks (:10762, `unit_animation_compute_interpolation_frame_count` :10027); no clip = the state is refused (:10739, `unit_animation_state_can_be_entered_without_animation`) |
| `unit_update_animation` :10312-10341, :10445-10496 | one frame a tick; the counter reaching the key frame (`animation_update` result 1) is `unit_cause_melee_damage` (:8840); reaching the last frame (result 2) ends the state and the desired state applies again (6 tick blend): the clip shows frames 0 .. n - 2 |
| `anim_overlay_may_start` (:3533) | a unit in melee_attack starts no weapon overlay; a running overlay and the soft ping stay on top of the base clip (`unit_preprocess_node_orientations` :11327) |
| `unit_get_melee_range_and_ticks` :1342 | reads the same slot WITHOUT the permutation pick: gameplay.c's `melee_def_t` numbers are the head clip's |

**Bake** (`tools/assets/convert_anims.py bake_melee`, `src/anim.c anim_melee_find`). New row `DCMC`, key `0x30000000 | antr` (`ANIM_MELEE_KEY`; layout in the converter docstring): per weapon type label of the `stand` seat, the head melee-attack clip of the class that label selects (-1 none), then the permutation chain with weights, `next` and the antr `key frame index`. b30: `anims.pak` 4,464,536 -> 4,464,824 B (+288 B), two rows: elite 184 B (labels pr hp pp ne -> "stand pistol melee" 40 frames key 20; pb, c needler, fb -> "stand sword melee%0" 28 frames key 15, weight 0.5, next "stand sword melee%1" 35 frames key 13) and hunter 40 B (fr -> "stand unarmed melee" 61 frames key 18). Jackal, grunt, marine and cyborg have no melee clip, no row. These are exactly the numbers gameplay.c's `melee_hunter` / `melee_sword` / `melee_elite` were read from: `tests/test_anim_melee.py` compares the frame counts and key ticks with gameplay.c's `melee_def_t` initialisers; the x offsets 0.6409 / 1.4831, 0.8148 / 0.9897 and 0.9425 / 2.566 of gameplay.c also reproduce from the frame info of the same clips with the rule of `animation_get_x_offsets` (model_animations.c:387; checked once by hand, not by a test).

**Runtime** (`src/level.c`, block "AI melee animation" above `actor_ping_t`). `graph_t.melee_blob` loads the row. `combat_event` queues `GP_EVENT_ACTOR_MELEE` (id, tick) in `actor_melee[slot]`; `sync_actor_models -> actor_animate` starts the clip at that tick (the same split as a ping): `animator_start(clip, non-looping, 6 tick blend)` from the pose the unit is in (no idle in between: the locomotion follow is skipped for the tick the swing begins). The clip is **posed from `gameplay_actor_t.melee_age`**, not advanced by a counter of its own: `base.t = max(melee_age - 1, 0)`. `melee_swing` lands the blow on the tick that starts with `melee_age == key tick` and then counts up, so the key frame is on screen on the tick of the blow (OpenCE: the counter reaching the key frame is the blow) and the last frame shown is `frame_count - 2` (OpenCE's). That also makes a checkpoint restored mid swing resume it (`melee_state` is in the snapshot, the level side is not: `actor_animate` starts the clip at the frame's first tick when no event came). When gameplay's swing ends the unit returns to locomotion with the 6 tick blend. A hard ping ends the swing in gameplay.c's next tick; the ping's clip is blended in from the swing's pose and is not overwritten by the locomotion restart (`actor_melee_end` checks the base is still the swing clip). `actor_unit_state` answers `ANIM_UNIT_MELEE_ATTACK` while a swing runs, so `anim_overlay_may_start` refuses a weapon overlay and a running one clears at its last frame instead of looping. A map without the row, a label without a clip or a clip shorter than two frames: no clip, the swing stays gameplay.c's timer alone (the old behaviour).

**Departures and what differs from OpenCE.**

1. **Only the head permutation plays.** The sword class has two clips and OpenCE draws one (weights 0.5 / 1.0): `%0` 28 frames key 15 and `%1` 35 frames key 13. gameplay.c times every sword swing from `%0`. Playing `%1` under that timer would cut it at tick 28 of 35 and land the blow at the wrong frame, so level.c plays `%0` always. The visible difference: the second sword swing never appears. CONFIRMED (frame counts and keys read from the tag); the limit is gameplay.c's timer, not the level glue. **Update 2026-10-20 (lane C, "Flood charge, melee permutations, pops ..." below): gameplay.c now draws the permutation and times the swing from the picked clip (`melee_perm`, `GP_EVENT_ACTOR_MELEE` `target[2]`). CLOSED the same day by lane B ("AI melee permutations, ..." below): `level.c` plays the permutation gameplay.c drew (`anim_melee_next`); the limit above no longer holds.**
2. **Pose follows gameplay's timeline, which is 1-2 ticks later than OpenCE's.** gameplay.c's first swing tick is the tick after the strike (the strike tick itself only sets `melee_age 0`), so the blow lands `key + 1` ticks after the strike tick; OpenCE's counter reaches the key frame after `key` unit updates from the begin, i.e. `key` or `key - 1` ticks after the strike tick depending on the order of the actor update and the unit animation update inside one game tick (HYPOTHESIS, not traced). The clip is shifted to match gameplay's blow, not the other way round.
3. **No airborne melee** (`melee_airborne`), no continuous melee, no leap melee (the actors never leave the ground; gameplay.c does not port them either).
4. **Sounds: not played, not trivial.** (a) the clip's own `sound` reference (antr `sound references` entries 13 pistol, 24 / 15 sword, 5 hunter, frame 0 = the start of the swing): the sfx pack of b30 does not carry those snd! tags, adding them is an audio-list change; (b) `unit_melee_sound` (:8802, called from `unit_cause_melee_damage` :8946 when the blow hit a material): the material's `melee_hit_sound` and the jpt's `sound`; gameplay.c's `melee_blow` reports no hit material or sound (the player's blow does, `gameplay_melee_t.material`). Both need a new event in `gameplay.c` (blow landed: material, damage effect) and a sound list entry per jpt; neither was added.

**Done in gameplay.c by lane C, 2026-10-20 (`melee_pad` is `melee_perm`, `melee_def_of` takes the sword class labels), and in the level by lane B (below).** What was described here: to draw the sword permutation the way OpenCE does: at `melee_try_strike` draw one `r` from the gameplay stream and store the chain index in a spare byte (`gameplay_actor_t.melee_pad` is unused today; name it `melee_perm`), have `melee_swing` / `melee_end` use the picked clip's numbers instead of the head's (`melee_def_t` for `%1`: frames 35, key 13, `key_x` 0.9928, `total_x` 1.3117; computed from the frame info as the head's are), keep the strike condition on the head (`unit_get_melee_range_and_ticks` :1342). Then `level.c actor_melee_clip` walks `melee_perm` links of the `DCMC` chain from the head (a 6 line change plus an `anim_melee_next` reader; the chain rows are already in the blob). `melee_def_of` also picks the sword numbers by `strcmp(label, "fb")` while OpenCE picks by the **class** the label selects (labels `pb` and `c needler` select the sword class too: "stand sword melee%0"); no b30 variant carries those two labels, so nothing shows today.

**Verification** (host, 2026-10-20). `tests/test_actor_death.py` (the real `level.c` M4 block over the real b30 hunter and elite graphs, b30 `weapons.bin` and the real `gameplay.c` swing): for the hunter, the sword elite and the rifle elite, with one tick and with three ticks per animated frame: the clip is the antr clip by name, its frame count and key frame equal gameplay's (`swing_ticks == frames`, blow tick == begin tick + key + 1), the pose after every tick is frame `melee_age - 1`, the key frame is shown on the tick of the blow, the last frame is `frame_count - 2`, the blend is 6 ticks counted from the event's tick, from the pose the unit was walking in, and back to locomotion with 6 ticks afterwards; a hard ping in a swing; a swing restored with no event; a reused slot; no row; the weapon overlay refused in a swing. `tests/test_anim_melee.py` (19: bake, key space, gate, b30 report, gameplay constants, level wiring), `tests/anim_test.c synthetic_melee` (reader). Every other host test that copies functions out of `level.c` was run: green except three files (4 tests: `test_vehicle_audio` 2, `test_vehicle_draw` 1, `test_export_vehicles` 1) that assert b30 has no vehicles, which another lane's `VEHICLES = True` in `campaign_maps/b30.py` now contradicts (none of them touches this lane's code). `src/level.c` and `src/anim.c` compile for the SH4 with the real KOS toolchain (`kos-cc -O2 -Wall -Wextra -c`, no warnings; objects kept out of `build/`). a10 untouched (md5, before / after, `convert_anims.py` run for a10 into a scratch root): regenerated `anims.pak` `d1eb5934a06ea5aff2f69405af4abf58` both times, `anims.json` identical; the built `assets_build/a10/anims.pak` `f5691c1d72fccf555a5e6d605d67ec8e`, `models.pak` `05e2dc8e7cd98220cb21d5adb3aa5db9` and `campaign/a10.dccp` `4010fa6dde2af0b0fda24b2012023039` were not touched. `assets_build/b30/anims.pak` was rebuilt with `convert_anims.py --map b30` (without `--vehicles`: b30 declares `VEHICLES` now, so the next `build_map.py b30 --only anims` re-adds the riders; the melee rows are independent of them, checked with `--vehicles` in a scratch root, no key clash).

**Not proven (needs the dev image).** That the blend from the walk or idle pose into the swing and back does not pop; that the hunter's 61 frame lunge reads correctly with the root motion gameplay.c applies as an even advance (the clip's own node motion is in place, the travel is gameplay's); that a sword elite's swing is not visually early or late by the one tick gameplay's timeline is off OpenCE's; that no overlay (fire-1 of a rifle elite that shot just before the strike) looks wrong on top of the swing (OpenCE applies it too). Nothing here was booted.

## Flood, sentinel and monitor actors (lane D, 2026-10-20: coded, host tested, dev image NOT built, nothing booted)

**What it does.** Before this the converter knew five unit path tokens (`hunter`, `elite`, `jackal`, `grunt`, `marine`), so a Flood combat form that is a `floodcombat elite` became a covenant elite and every other Flood form, the sentinel and the monitor became kind 0, `GP_CREW`, faction `GP_HUMAN`: a friendly 40 hp crewman. Needed by c10, c20, c40, d20 and d40 (the b30 package and the a10, a30, a50 packages have none of these units; their dccp files are unchanged). Now:

* `tools/assets/actor_kinds.py` is the one rule for both `convert_campaign.py` (the two spawn row sites) and `export_weapons.py` (`gp_kind`): kinds `GP_FLOODCOMBAT` 6 (both combat forms), `GP_INFECTION` 7, `GP_CARRIER` 8, `GP_SENTINEL_K` 9, `GP_MONITOR` 10 (`gameplay.h`), tried before the old tokens ("floodcombat elite" holds "elite"). Faction for these kinds is the tag's team: the encounter's `team index`, and for `default by unit` the bipd `default team` (OpenCE `ai/actors.c` :3687 and :3820 set `unit->object.owner_team_index = encounter->team_index`; `encounters.c` :2558 takes it from the encounter definition; `units/units.c` :2622-2625 gives a unit with team 0 or NONE the `unit_definition->unit.default_team`). Flood forms -> `GP_FLOOD`, sentinel -> `GP_SENTINEL`, monitor -> `GP_NEUTRAL` (Dreamcast adaptation below). Older kinds keep the rule they were compiled with.
* `gameplay.c` `hostile()` reads OpenCE's team table: `game_allegiance_initialize_for_new_map` (`game/game_allegiance.c` :142) makes only a team's own diagonal friendly, `game_team_is_enemy` (:192) tests that bit, so Flood, covenant, sentinel and human are enemies of each other until a script allies a pair (`game_allegiance_create` :477, `game_allegiance_remove` :555; hs `ai_allegiance`, `ai_allegiance_remove`). CONFIRMED. The Flood are hostile to the player, the marines, the covenant and the sentinels; a sentinel is hostile to the Flood and to the player. The old special case "human and sentinel are never enemies" is gone (it was a stand-in for a unit no map spawned). `gameplay_t.friend_mask[]` holds the table (part of the in-memory checkpoint; part of the saved game since lane B, wave 2), `gameplay_set_allegiance`, `gameplay_faction_of_team` and `gameplay_factions_hostile` are the API.
* Health, shield, pill and speed per kind (`gameplay.c kind_defs`, every number printed by `tools/assets/probe_actor_kinds.py` from the c10 / c20 / c40 / d20 / d40 tags and asserted against the source by `tests/test_actor_kinds.py`):

| kind | actv body / shield (replaces the collision model's, actors.c:2400) | height x radius | autoaim | speed (x the port's marine 1.0 wu/s) | turn rad/s |
|---|---|---|---|---|---|
| floodcombat_human form | 100 / 0 (unarmed; 100 armed) | 0.60 x 0.18 (standing collision height, `collision radius`) | 0.06 | 0.85 | 5.894 |
| floodcombat elite form | 100 unarmed, 120 armed | 0.70 x 0.20, refined at the variant link from the body's standing height | 0.07 | 0.85 | 5.894 |
| infection form | 0.01 / 0 (the collision model's 80 is replaced) | 0.214 (collision model top: standing height 0) x 0.12, `inconsequential` for the aim assist (unit flags 0xc7ca2 bit 19) | 0.06 | 0.6 | 5.894 |
| carrier | 50 / 0 | 0.70 x 0.20 | 0.0 | 0.46 | 5.894 |
| sentinel | 80 / 0 (`sentinel major` 120, `sentinel_shielded major` 80 / 80: the bin's rows win) | 0.233 x 0.38 | 0.18 | 0 (hovers) | 5.236 |
| monitor | 200 / 100 | 0.182 x 0.20 | 0.15 | 0 | 10.472 |

The speed is the `stand` seat's move-front clip root motion over its length (1.875, 1.842, 1.293, 1.0 wu/s) over the marines' 2.175 (the port walks a marine at 1.0 wu/s, an existing port number that is not the clip's: the grunt 0.75 and the hunter 0.55 already there are not clip ratios either and are untouched).

* **Melee** (`gameplay.c` "AI melee", the machinery lane C animates): `melee_flood_elite` (jpt `floodcombat elite\melee` 10 / 12..16, radius 1.0, antr `stand pistol melee%0` 51 frames key 16, root motion 0.3745 / 0.9895), `melee_flood_human` (jpt 20 / 20..30, `stand pistol melee` 50 frames key 15, 0.4655 / 0.8959), `melee_infection` (jpt 0.2 / 3..3, `stand unarmed melee` 40 frames key 0), `melee_carrier` (the combat elite's jpt, 40 frames key 0, 0.009 / 0.4886); actr fudge 0.75 / 0.75 / 1.0 / 0.1, charge time 3 s. A weaponless actor charges with the **berserk** melee range (`ai/actions.c` :2283-2304 `!actor_has_ranged_weapon -> use_berserk_range`, weapons.bin `berserk_melee_range`): unarmed elite form 14 wu, unarmed human form 6, infection 1.5, carrier 4.5; with a gun it uses `melee range` (1.75). `sense()` lets a weaponless Flood form target (the old "unarmed never fights" stays for crew), `move_actor` closes it in to 0.4 wu instead of holding 4 wu off and ignores `GP_AI_HOLD` (src/ai.c holds an engaged unit at its firing position; a weaponless unit has nothing to shoot with; `gameplay_actor_melee_only` is the question for ai.c). **Update 2026-10-20 (lane C): `ai.c` now asks (`gameplay_actor_charges`) and never sends a charging Flood unit to a firing position.**
* **Carrier** (`actor_type_carrier.c`, actr flags `suicidal_melee_attack`, `always_berserk_in_attacking_mode` (`ai/actions.c` :1258), unit flag `melee_attack_is_fatal` (`units.c` :4395)): `action_charge.c` :643-660 and :680: it strikes when closer than 0.8, or than the fudge factor 0.1, or inside `suicide sensing dist` 3.7 while the target is moving away from it faster than 0.0233 per tick, skips the alignment test. ~~and the blow (key frame 0) kills it~~ **Corrected by lane C, 2026-10-20 (CONFIRMED in `units.c` :4395 and :10312-10345): the strike sets the unit's state to dying, so the key frame reaches no `unit_cause_melee_damage` and the carrier has NO blow (the 12..16 jpt is never applied to it); it is destroyed when its 40 frame swing ends and the pop (area damage 40 / 70..85 inside 1 / 2 wu) and the burst of infection forms follow. The kill is still a scripted death with `GP_EVENT_ACTOR_DEAD`, at the swing's end.**
* **Sentinel** (`actor_type_sentinel.c`; the monitor runs the same decision function, `actor_types.c` :106 table): its weapon is already exported (a hitscan beam trigger at 30 shots a second, actv burst 0.8-1.2 s, separation 1-1.5 s, 12 wu) and the fire model drives it. **Dreamcast adaptation**: it hovers where it was placed (`move_actor` returns early for `GP_SENTINEL_K` and `GP_MONITOR`), turns to what it perceives and fires from there. OpenCE flies it (actr flag `flying`, `free flying sidestep` 2.0, bipd max velocity 2.25) along paths and command lists; the port has no flight navigation or flying collision. Difference: no patrol, no evasion, no pursuit; a sentinel that never saw the player stays where it is.
* **Monitor**: faction `GP_NEUTRAL`, no weapon. Nobody targets it, the player's shots are blocked by it and do no damage, it never fights. Adaptation: OpenCE keeps it on the sentinel team and the mission script allies it (c10, c20); the port has no behaviour for a character with no weapon and no scripted direction, so neutral is the smallest stand-in.

**Evidence kept.** `tools/assets/probe_actor_kinds.py [MAP...]` prints every number above from the tags (`bipd`, `actv`, `actr`, `jpt!`, `antr` frame info). `tests/test_actor_kinds.py` (14): the token and faction rule, the enum values against `gameplay.h` and `campaign.c`, no unit of the ten maps that existed before changes its kind or faction, the new kinds are exactly the Flood / sentinel / monitor units, every `weapons.bin` on disk carries the rule's `gp_kind`, and `gameplay.c`'s `kind_defs` / `melee_*` equal the tag values. `tests/gameplay_test.c` (`flood_relations`, `flood_spawns`, `flood_no_bin`, `flood_c40`, against c40's `weapons.bin`): the team table, allegiance and snapshot; the five spawns; a weaponless form targets a marine and a crewman; `GP_AI_HOLD`; the monitor; a hovering sentinel fires, never moves and is silenced by an allegiance; the elite form's blow 12..16, the human form's 20..30 and its 6 wu charge range, the rifle form shoots and does not charge, the infection form bites for 3 and waits its 3 s, the carrier bursts at the player and dies (10..18 damage; lane C: swings 40 ticks, dies at the end, its pop hurts 68..87), a form cuts a marine, a sentinel's beam from `weapons.bin` hurts the player. `tests/test_weapons.py` `test_gp_kind_follows_the_spawn_row_rule` (twelve paths; it asserted the old wrong kinds for a Flood elite and a sentinel before) and `tests/weapon_test.c` `v4_c40` (the Flood, carrier, infection and sentinel rows: kind, vitality, melee ranges).

**Files that changed bytes.** `weapons.bin` of **c10, c20, c40, d20, d40** (re-exported): only the `gp_kind` byte (offset 8 of an `aifire` row) of the Flood, sentinel and monitor variants (20-24 rows each; proven by building both rules over the same tags and diffing). The layout and the version are unchanged, every reader stays valid. **a10, a30, a50, b30, b40 `weapons.bin` are byte identical** (md5 before and after), and so are the a10, a30, a50 and b30 packages: a dry run of `convert_campaign.package` with and without the `actor_kinds` edits gives identical `*.dccp`, `ai.bin`, `cameras.bin`, `objects.bin`, `controls.bin`, `bodies.bin` and `runtime_audit.json` for all four. `assets_build/a10/anims.pak`, `models.pak` and `campaign/a10.dccp` md5 before = after.

**Small edits outside the lane's list.** `src/campaign.c` (load check): `s->kind>5` -> `s->kind>10` (kind 6..10 would have failed `campaign_load`). `tools/assets/convert_campaign.py`: `import actor_kinds` and the two kind/faction lines (the encounter rows and the named bipeds).

**Open, in order of what a player would meet first.**

1. ~~**`ai_allegiance` is not wired.**~~ **Done by lane B, wave 2 ("Allegiance and faction tests" below): the converter compiles both ops, `level.c` applies them, the save keeps them.** What stood here: the mission scripts make the pairs (c10: player+sentinel, human+sentinel, player+human, player+flood then removed; c20: sentinel+player; none in c40 and d40, so their sentinels are enemies of the player as in OpenCE) and nothing calls `gameplay_set_allegiance` yet: c10 and c20 sentinels will shoot the player. Needs the converter to compile the two ops and `campaign.c` / `level.c` to call `gameplay_set_allegiance(g, gameplay_faction_of_team(a), gameplay_faction_of_team(b), friendly)`. The port merges the player and human teams, so c10's temporary player+flood allegiance would also ally the Flood with the marines.
2. ~~**Faction tests outside gameplay.c.**~~ **Done by lane B, wave 2:** the motion tracker, `scripted_actor_health`, the one-sided machine list and the shooter list in `level.c`, and `aim.c`, now ask `gameplay_factions_hostile(g, f, GP_HUMAN)`. What stood here: `level.c` :6948 (the motion tracker shows covenant and Flood only, not a hostile sentinel), :10219 (`scripted_actor_health` takes the friend row for a sentinel), `aim.c` :11 `hostile_to_player` (no aim assist on a sentinel).
3. **Not modelled Flood behaviour:** the leap (combat forms: actr `melee leap range` 2.0-4.5 / 2.5-5.0, velocity 0.15 / 0.18; infection 1.0-3.5; `action_charge.c` `_charge_goal_melee_leaping`), the infection form's attach and continuous melee (`infection_swarm_control`, unit flags impact_melee_attaches / die_on_shield: a form dies touching a shield in OpenCE), the swarm (one actor, several infection units), ~~the armed combat forms' `charge_in_attacking_mode` (they stand and shoot, and melee only inside 1.75 wu)~~ (done by lane C, 2026-10-20: they leave the fight action and come inside their weapon range), the Flood reviving corpses, the crouch shamble. The infection form only walks up and bites once per melee delay.
4. **Carrier death burst:** `unit_destroy` (`units.c` :2689) -> `unit_test_spawning` (:1617) -> `actors_spawn_from_unit` (`actors.c` :2851): 3 to 6 infection forms (bipd `spawned actor`, `spawn actor lower/upper bound`), joined to the carrier's encounter and squad, thrown out at 3.0/30 per tick from 0.3 above and 0.3 along a random angle. Not implemented: it needs a runtime spawn of persistent actors, model and variant links (level.c / campaign.c), not a `gameplay.c` change. Also not traced: the carrier's death effect (explosion damage). **Update 2026-10-20 (lane C): traced; `GP_EVENT_CARRIER_BURST` and the pop's area damage are in `gameplay.c`, the runtime spawn is still the level's (hook described in the lane C section).** **Update 2026-10-20 (lane C, later): the forms are spawned, see "The infection forms" under the carrier burst section (runtime spawn rows).**
5. **Hit volume of the hovering kinds.** The sentinel, the monitor and the infection form are bipeds with `pill centered at origin` (and spherical): their placement is the centre of the volume, `gameplay.c` stands the capsule on `pos` like every actor. ~~A shot at the lower half of a sentinel (0.23 wu) misses.~~ **Corrected by lane C, 2026-10-20: it does not (the capsule's three spheres of radius 0.38 sit at 0.38, 0.12 and -0.15 above `pos`); the volume is over-tall instead, and only the sentinel straddles its origin (lane C section, item 4).** **Lane A, 2026-10-20: fixed for shots and blows inside `gameplay.c` (`body_volume`: one sphere of the model's half width at the middle of its z extent), with `pos`, `height` and `radius` untouched, so `level.c` and `aim.c` needed no edit (section "Lane A, 2026-10-20" at the end).** A base offset in every `pos + height` user would still be needed to move the other users (the aim pill, the occlusion samples, the motion sensor centre), none of which matters for a body that hovers.
6. **Not resolved:** (`marine_suicidal` was resolved on 2026-10-20 by the sixth faction `GP_UNUSED6`, see "CAMPAIGN_VERSION 6" at the end) b30's engineer is team covenant in the tag and a friendly `GP_CREW` in the port (kept: changing it would change the b30 package); the spawned sentinel is placed at the scenario position, whether `level.c` drops it to the floor was not checked.
7. **Not proven:** nothing was booted. The Flood and sentinel numbers (speeds 0.46 .. 0.85 of a port marine, 3 s charges that abort and retry) are the clip ratios applied to the port's own speeds; how they feel against the player's 1.6 .. 3 wu/s is a boot question.

## Allegiance and faction tests (lane B, wave 2, 2026-10-20: coded, host tested, `level.c` / `aim.c` / `campaign.c` / `savegame.c` compile for the SH4, dev image NOT built, nothing booted)

Three jobs: a hard ping that interrupts an AI melee swing, the faction numbers the level glue still compared by hand, and `ai_allegiance` / `ai_allegiance_remove`. Source paths are relative to `OpenCE/source`. CONFIRMED means read in the source, HYPOTHESIS means not traced.

**1. Hard ping in a swing (`level.c actor_animate`).** A hard ping ends the swing and replaces its clip at the ping's tick: `units/units.c` :6683-6720 `unit_ping_animation` picks `_unit_state_hard_ping` and applies it at once (`apply_animation` = `unit_animation_state_interruptable`, :7965-7985: the melee_attack state gives way to a hard ping and to nothing else; a running hard ping gives way again after the minimum interrupt ticks, :6703), then :6786-6805 sets the new state and animation with `object_start_interpolation(unit, 3)`; `unit_update_animation` :10425-10500 counts every later tick (CONFIRMED). The port ended the swing flag (`actor_melee[slot].active`) only AFTER the second `actor_advance`, and `actor_advance` skips the base clip and the blend of a swinging actor, so for a frame that spans several ticks the ping clip lost `delta - before` ticks of its play and of its 3 tick blend and showed its first frame for the whole frame (a pop). Now a hard ping ends the swing right after `actor_ping_start` and before the second advance.

One case is different and was found by the new test: a hard ping whose table has NO clip for that hit (the b30 hunter's back / chest row) is freed at once by `actor_ping_start` (`gameplay_ping_finished` clears the kind), and OpenCE then changes no animation state (:6786 needs an `animation_index`), so the swing goes on. The animator now keeps the swing while `actor_swinging(a)` is still true; it used to drop to locomotion for a frame and restart the clip (a flicker: that path existed before, only its timing changed). If gameplay.c has already ended the swing, the unit returns to locomotion with the 6 tick blend at the ping's tick. **Closed by lane A, 2026-10-20:** `gameplay.c` no longer ends a swing on any hard ping: `classify_ping` decides it in the tick of the damage, from `gameplay_set_ping_clip_query` (a hard ping with no clip is dropped whole, the carrier's dying-state swing is never interrupted; section "Lane A, 2026-10-20" at the end). Until `level.c` registers the query the answer is "every actor has a clip" and the swing ends on any hard ping, as it did.

Test: `tests/test_actor_death.py` `melee_interrupt_span` for the hunter, the sword elite and the rifle elite, the ping on the 1st / 2nd tick of a 3 tick frame and the 1st of a 2 tick frame: the ping clip's `t` and the blend index equal the ticks after the ping, the swing flag is gone, the next frame goes on; the hunter case checks the no-clip rule. With the fix removed from a copy of the file 18 of its checks fail (the 8 older tests of the file stay green with the fix).

**DCMC rows `load_graph` cannot keep are logged.** The `DCMC` blob (`ANIM_MELEE_KEY | antr`) was dropped without a word when it was outside 8..1024 bytes, when `malloc` failed or when the read failed; the actors of that graph then simply swung without a clip, which looks like a map baked before DCMC. `load_graph` now prints `DCMC row of antr N dropped: ...` for all three (`MELEE_BLOB_MAX` 1024). The b30 rows are 40 and 184 bytes. The converter side (`convert_anims.py bake_melee`) is not this lane's file; `tests/test_campaign_allegiance.py test_every_baked_melee_row_fits_the_runtime_limit` reads the built `anims.pak` and fails if a row leaves 8..1024.

**2. Faction tests.** `level.c` has one helper, `faction_hostile_to_player(faction)` = `gameplay_factions_hostile(&gameplay, faction, GP_HUMAN)`: the table `gameplay.c` reads, so a sentinel is an enemy of the player until a script allies it, and a Flood or sentinel counts like a covenant. Sites replaced, each with its OpenCE reason (CONFIRMED):

| Where | Was | OpenCE |
|---|---|---|
| HUD motion sensor unit flags | covenant or flood | `interface/motion_sensor.c` :901 blip type = `game_team_is_enemy(unit owner team, the local player's team)` |
| `scripted_actor_health` (the enemy / friend difficulty row of `units_set_current_vitality`) | not neutral, not human, not sentinel | `game/game_globals.c` :203 `game_difficulty_get_team_value`: the friend row when `!game_team_is_enemy(_game_team_player, team)`; `objects/damage.c` :449 scales the maximum with it |
| device list `enemy` (a CLOSED one-sided machine is NOT opened by a friendly unit standing in front of it; an enemy of the player, or a unit behind it, still opens it) | `faction >= GP_COVENANT` | `devices/device_machines.c` :257-265 (`!game_team_is_enemy` is :259): the unit is skipped when `one_sided && position == 0 && !game_team_is_enemy(_game_team_player, unit owner team) && dot(unit - centre, forward) > 0`; the port's `src/devices.c` :254 is the same test (`continue`) |
| `placement_shooter` (an enemy with a sniper rifle is always drawn) | `faction >= GP_COVENANT` | the same test: an enemy of the player |
| `aim.c hostile_to_player` | covenant or flood | `game/aim_assist.c` :430 `game_team_is_enemy(ignore_team_index, object owner team)` |

Behaviour that changes: a hostile sentinel now shows on the motion sensor, draws aim assist, takes the enemy health row and is a shooter-list member; none of the a10 / a30 / a50 / b30 packages has one. A sentinel allied by a script (below) is none of these. Tests: `tests/aim_test.c` (hostile and allied sentinel, Flood, allied Flood, neutral), `tests/test_campaign_allegiance.py` (no `GP_COVENANT`, `GP_FLOOD` or `faction >=` left in the code of `level.c` and `aim.c`; five uses of the helper). Not this lane's file: `src/aivox.c` :182 `team_of` still maps `GP_HUMAN` and `GP_NEUTRAL` to team 0 and everything else to 1 (voices only).

**3. `ai_allegiance` and `ai_allegiance_remove`.**

| Function | Establishes (CONFIRMED) |
|---|---|
| `ai/ai_script.c` :3297 `ai_scripting_allegiance(team0, team1)` | nothing for a NONE team; else `game_allegiance_create`. When one team is the player's and the other the human or sentinel team the record is `suspicious` (incident threshold 5; decay 300 / 450 / 1200 / 2700 ticks by difficulty; `requires_communication` for human) |
| `ai/ai_script.c` :2758 `ai_scripting_allegiance_remove` | nothing for a NONE team; else `game_allegiance_remove` |
| `ai/ai_script.c` :2778 `ai_scripting_allegiance_broken` | `game_team_is_ally && game_team_is_enemy` (the incident rule has broken the friendship) |
| `game/game_allegiance.c` :477 `game_allegiance_create` | finds the pair's record or adds one (max 8; "too many allegiances" is a silent error and the pair is dropped), then `game_allegiance_broken(record, FALSE, FALSE)` (:363): the ally and friendly bits of both orders are set, so `game_team_is_enemy` (:192) is false both ways |
| `game/game_allegiance.c` :555 `game_allegiance_remove` | `game_allegiance_broken(record, TRUE, TRUE)`: both bits cleared for good, the record dropped |
| `game/game_allegiance.c` :593 `game_allegiance_incident` | 1 per accident, 3 per betrayal against the suspicious team; at the threshold `game_allegiance_broken(.., TRUE, FALSE)` clears the friendly bit (the ally bit stays) |
| `game/game_allegiance.c` :142 `game_allegiance_initialize_for_new_map` | only each team's own diagonal is friendly at the start of every map |

**Where the scripts use it** (read from `scripts.json` of every built map): a10 `mission_a10` player+human, and `bridge_kill_kill_kill` removes player+human (neither is reached by the strict a10 compile; the a10 package is unchanged); a30 `mission_a30` player+human; a50 `mission_a50` player+human, `cutscene_energy_lift` human+player and player+human, plus the predicate `ai_allegiance_broken player human` in `traitor_bitch`; b30 `main_b30` player+human; b40 player+human and human+player; **c10** `mission_c10` player+sentinel, human+sentinel, player+human, player+flood, then `ai_allegiance_remove` player flood; **c20** `mission` sentinel+player. Team numbers: default 0, player 1, human 2, covenant 3, flood 4, sentinel 5 (`game.h`). Only c10 and c20 make a pair of two different port factions. c10 and c20 have no campaign module (`campaign_maps.AVAILABLE` is a10, a30, a50, b30), so a `--dry-run` of them is refused ("has no campaign module") and no package exists yet that carries the new event.

**Compiler** (`tools/assets/convert_campaign.py allegiance`): a NONE team does nothing and is a note (as OpenCE); a pair of two different real factions (`TEAM_FACTION`: player and human 1, covenant 2, flood 3, sentinel 4, the table of `gameplay_faction_of_team`, pinned to the C by `tests/test_campaign_allegiance.py`) is `CAMP_ALLEGIANCE` (new event type 32, after `CAMP_VEHICLE`; arg and aux the two game teams, value 1 create / 0 remove) plus a note. Everything else stays a skipped, logged op: **player+human is one faction in the port** (the marines share the player's team), so that pair is already the start state, and what it adds in OpenCE, the incident counter and betrayal rule, is not ported (the skip reason says so; the remove form says OpenCE would make the player and the marines enemies and the port keeps them friends); a default or unused team has no faction; a team past the ten, or a team that is not a literal, is refused. Strict mode (a10) still raises for the skipped cases, as it did for every unsupported action. Consequence: the a30, a50 and b30 skip censuses (`ai_allegiance` 1, 3, 1) and their packages are exactly as before; the a50 `runtime_audit.json` changed only in the reason text of those rows.

**Format.** `CAMPAIGN_VERSION` stays 5: a new event type is not a format change (the validator in `campaign.c` accepts `in->a <= CAMP_ALLEGIANCE`, requires both teams below `CAMPAIGN_GAME_TEAMS` 10 and a value of exactly 0 or 1). No campaign state is added: the allegiance is `gameplay_t.friend_mask`, which the in-memory checkpoint copies with the rest of `gameplay_t` (`checkpoint.combat = gameplay`, put back by `restore_checkpoint`; a revert to a checkpoint made before the script ran un-allies the pair, and the script, restored to the same instant, makes it again). A new map or a retry from the map's start begins with `gameplay_init` (`campaign_begin_state`), which is `game_allegiance_initialize_for_new_map`.

**Runtime** (`level.c script_allegiance`, called in `campaign_events` after the acknowledgement): `gameplay_set_allegiance(&gameplay, gameplay_faction_of_team(a), gameplay_faction_of_team(b), friendly)`. A pair of one faction or a neutral team is refused by the function, so nothing changes.

**Saved game** (`savegame.h/.c`, `level.c save_build` / `save_apply`): the pairs ride in the header's reserved 16 bit word (offset 18, it was written as 0), `save_t.allegiance`, bit n for each pair of the four fighting factions in the order human+covenant, human+flood, human+sentinel, covenant+flood, covenant+sentinel, flood+sentinel; a bit above the sixth makes the file `SAVE_CORRUPT`. `SAVE_VERSION` stays 5 and the file size does not change: an older file reads 0, the start state. `save_build` writes `allegiance_pack(&checkpoint.combat)` (not into a header-only won save), `save_apply` applies it after `gameplay_init`. Like the rest of the header the word is outside the body checksum (only its range is checked).

**What is not modelled (differences from OpenCE).**

1. The incident counter and betrayal rule: the pair never breaks by itself. a50 `traitor_bitch` waits on `ai_allegiance_broken`, which the compiler still skips (see J1: the skip constant lets that script run at once; a real predicate would stay 0 forever without the rule, so it was left alone).
2. The 8 record limit and the per-record bookkeeping: c10 allies player+sentinel and human+sentinel, which are one pair here (in OpenCE they are two records, so removing one would leave the other); c10 removes only player+flood.
3. The player and the marines are one faction, so c10's temporary player+flood also allies the marines with the Flood while it lasts (HYPOTHESIS about the visible effect: nobody on the Flood side shoots a marine for that window).
4. The maximum health an actor was given at its variant link (the enemy or friend difficulty row) is not rescaled when an allegiance appears later (OpenCE reads the row each time it asks for the maximum, `damage.c` :449). The c10 and c20 sentinels are allied by the first statements of the mission script, normally before the player meets them.
5. Actors already targeting a unit that has just become a friend drop it at their next `hostile()` test (gameplay.c tests every tick); OpenCE refreshes its props on the next update (HYPOTHESIS, not traced).

**Stale text elsewhere (fixed 2026-10-20, lane B).** `src/gameplay.h` said the mission scripts' calls were "UNWIRED today": lane C rewrote that comment on `gameplay_set_allegiance` (see "Files that changed" of its section below) and nothing in `src/` says UNWIRED any more. `tests/test_campaign_allegiance.py` pins the wiring. Lane D's "Open" items 1 and 2 above are struck.

**Verification** (host, 2026-10-20). `tests/test_campaign_allegiance.py` (the compiler on synthetic scripts and on the real c10 and c20 scripts through a stub module, the dry runs of the three playable maps, the enum and the validator, the wiring, and `tests/allegiance_test.c` over `level.c`'s own `script_allegiance` / `allegiance_pack` / `allegiance_apply` text, `campaign.c` event validation and the real `savegame.c`), `tests/savegame_test.c` (`test_allegiance`: all 64 values, a seventh pair refused, a damaged word refused, an old pad reads as none), `tests/aim_test.c`, `tests/test_actor_death.py`, `tests/test_campaign_integration.py` (its harness now also copies `faction_hostile_to_player` and `script_allegiance`). Every Python test that mentions `level.c`, plus the campaign, converter, actor-kind, weapon and route tests, were run together at the end: 1370 tests, OK, 7 skipped (an earlier run had one harness error, `test_campaign_integration`, from the new functions; fixed by the line above); `campaign_test.c`, `gameplay_test.c`, `savegame_test.c` and `aim_test.c` were also built and run by hand. `level.c`, `aim.c`, `campaign.c` and `savegame.c` compile for the SH4 with `kos-cc -O2 -Wall -Wextra -c` and no warning (objects kept out of `build/`). md5 before / after: `a10.dccp` `4010fa6d...` (the harness trap in `test_real_a10_machine_rows` fired in the last run, `726ebed0...`; restored with `build_a10.py --only campaign-runtime` and checked: `4010fa6dde2af0b0fda24b2012023039`), `a10/anims.pak` `f5691c1d...`, `a50.dccp` `9e43feb0...` (rebuilt with `build_map.py --map a50 --only campaign-runtime`: identical), `a30.dccp` `5ce61c0b...`. b30 was not rebuilt by this lane (lane A rebuilds it; run `build_map.py --map b30 --only campaign-runtime` last).

**Not proven (needs the dev image).** That the ping clip no longer pops in a multi-tick frame and that a hunter hit mid-lunge keeps its lunge on screen; that c10 and c20 behave (no package exists yet: nothing has run the event end to end, only the compiled instruction rows, the validator, the glue text and the save word on the host). Nothing was booted.

## Flood charge, melee permutations, pops and the hover volume (lane C, 2026-10-20: coded, host tested, `gameplay.c` / `ai.c` compile for the SH4, dev image NOT built, nothing booted)

Five jobs from the review of the Flood work. Source paths are relative to `OpenCE/source`. CONFIRMED means read in the source, HYPOTHESIS means not traced to the end. `tools/assets/probe_actor_kinds.py c40` prints every tag number below (it now also prints the actr charge flags, the melee permutation chains, the pop jpts, `spawned velocity`, the biped flags and the collision model's z extent).

**1. Flood in real maps: the charge action, not the fight action** (`src/ai.c` `charge`, `src/gameplay.c` `gameplay_actor_charges`).

The review was right, and the host reproduces it: with the new `tests/ai_flood_test.c` run against the OLD `ai.c` (the one line that sends an engaged unit to its firing position, `squad_tick`) a weaponless human form 14 wu from the player never comes nearer than 9.6 wu, an infection form nearer than 5.6 wu, nobody swings (0 swings in every scenario) and an armed combat form takes the firing position while it sees the player. `gameplay.c move_actor` takes `goal` (the firing position) before the chase, so `gameplay_actor_melee_only` was never reached.

| Function | Establishes (CONFIRMED) |
|---|---|
| `ai/action_fight.c` :211, `action_avoid.c` :86, `action_uncover.c` :137 | the ONLY callers of `actor_active_select_firing_position` (`actor_firing_position.c` :2477); `action_charge.c` has none, and `actor_moving.c` :2360 (in `actor_move_to_prop`, :2352) clears `firing_positions.current_position_index`. A charging actor holds no firing position |
| `ai/actions.c` :2411-2455 `actor_action_handle_combat_selection` | `desires_charge = emotions.forced_to_charge && !disable_charging`; also true for a weaponless actor whose actr has `charge_in_attacking_mode` (:2418-2423); a desire starts `action_charge_setup(_charge_goal_close_range)`; no desire = the fight action (:2462) |
| `ai/actor_perception.c` :3365-3379 | `forced_to_charge = berserk \|\| actr always_charge`; in a vehicle false; else `charge_in_attacking_mode && !currently_defending` |
| actr flags (probe, c10 c20 c40 d20 d40) | infection form `always_charge` + `swarm_actor`; carrier `always_charge` + `stalking_behavior` + `always_berserk_in_attacking_mode` + `suicidal_melee_attack`; both combat forms `charge_in_attacking_mode`; sentinel and monitor `flying` only; elite, hunter, grunt, jackal, marine none |
| `ai/action_charge.c` :463 | a weaponless charger (or underwater) always advances; `:465-509` an armed one advances while the target is beyond its `desired combat range` (the actv's `combat range` pair, (1.0, 5.0) for most Flood variants) or `distance > 0.7` (:505) with no clear line of sight |
| `action_charge.c` :155-205 `find_target_range`, `ai/actor_combat.c` :1719 | `target_range` of close range = `weapon_maximum_range` (= the firing actv's `maximum firing distance`, 12 for the Flood assault rifle forms) for an armed actor, 0 without a ranged weapon; `move_range = MAX(1.5, target_range)` (:771) is the accept radius of `actor_move_to_prop` |
| `actor_moving.c` :467, :2657 | `actor_move_keep_moving_past_destination` only stops the slow-down ramp near the destination (`keep_moving`); it does not move the destination |

Port rule: `gameplay_actor_charges(a, defending)` = infection form and carrier always; combat form while weaponless, or while its platoon is not defending; nobody else. `ai.c squad_tick` asks it first, for an engaged unit, and calls `charge` instead of the mask / firing position logic: the unit leaves its position (`position = -1`) and (weaponless) steers along the portals to its target until it is inside the accept radius 1.5 wu (`CHARGE_ACCEPT_RADIUS`), then `gameplay.c move_actor` goes straight; its melee CHARGE state follows the steered goal too (`move_actor`: a weaponless unit's `goal_valid` can only be `charge`'s, it fights no firing position), where before it ran straight at the target through any wall. An armed combat form steers to its target until the fire model's `vis` (target inside `maximum_firing_range` and in clear sight) is true, then holds (`GP_AI_HOLD`) and shoots. Not engaged = unchanged (guard / search positions); a defending armed combat form = unchanged (the fight action, its firing position, `tests/ai_flood_test.c` proves it holds it within 0.4 wu); covenant and human units = unchanged (a grunt still holds its firing position).

Departures and HYPOTHESES:

* The armed form's stop: OpenCE's path ends when the target is inside the accept radius (12 wu) by straight distance, which may leave a form standing behind a wall that is inside 12 wu with no sight (HYPOTHESIS: `path.c` :1801 `closest_distance <= target_radius` is a straight distance). The port keeps walking until it sees the target (the :505 intent). It also has no `advancing` hysteresis (the (1.0, 5.0) band): inside the weapon range and in sight it stands, which is what the accept radius gives the OpenCE form too.
* ~~`move_actor`'s `keep` for a weaponless unit stays 0.4 wu~~ **Wrong, replaced by lane A, 2026-10-20:** the 0.4 wu keep was compared with the 3D distance to `last_target`, whose z is the target's chest (player feet + 0.44), so it never held and the Flood body walked onto the player's xy (closest 0.02 .. 0.05 wu, inside the first person camera). A weaponless unit now closes to the touch of the two pills (`contact_goal`, section "Lane A, 2026-10-20" at the end). The infection form is a swarm actor whose own control closes in (`actor_type_infection.c` :285) and which leaps and attaches: the port bites from the pill's edge instead (DIFFERENCE).
* Not modelled: berserk (`actor_berserk`), `ai_allow_charge` (`external_orders.disable_charging`, `ai_script.c` :1357; the op is not compiled), the carrier's stalking, vehicle riders (they do not reach `squad_tick`), a unit under a command list (OBEY, unchanged).

**2. The melee attack permutation** (`gameplay.c`, `gameplay.h`).

CONFIRMED: `animation_choose_random_permutation_internal` (`models/model_animations.c` :692, called from `units.c` :10753 as the swing begins) draws `real_seed_random(global seed)` (the game-state stream) and walks the chain taking the first link with `random <= runtime_normalized_weight` (:743). Two chains exist in the maps' graphs (probe, c40 and b30): the elite's `stand sword melee%0` (28 frames, key 15, key_x 0.8148 / total_x 0.9897, weight 0.5) -> `%1` (35 frames, key 13, 0.9928 / 1.3117, weight 1.0), and the combat elite form's `stand pistol melee%0` (51 frames, key 16, 0.3745 / 0.9895, 0.5) -> `%1` (37 frames, key 16, 0.3406 / 0.6941, 1.0). The strike test reads the head clip (`units.c` :1342, unchanged here).

Done: `gameplay_actor_t.melee_pad` is `melee_perm` (same byte, struct still 424 bytes, `gameplay_t` 66512 bytes; the checkpoint copies it); `melee_try_strike` draws `frand(g) > 0.5 ? 1 : 0` from the gameplay stream when the head has a chain (`melee_next`), once per strike; `melee_update` times the swing from `melee_picked(head, melee_perm)` (`melee_sword_b`, `melee_flood_elite_b`: frames, key tick, root motion of the picked clip); `GP_EVENT_ACTOR_MELEE` carries it in `target[2]`; `gameplay_actor_melee_perm(a)` answers it while the actor swings (0 otherwise); `melee_end` clears it. A hunter, a pistol-class elite, a human form, an infection form and the carrier have one clip and draw nothing (their stream use is unchanged). `melee_def_of` now picks the sword numbers by the weapon CLASS: labels `fb`, `pb` and `c needler` (the elite graph of all ten maps, probe + `tests/test_actor_kinds.py test_the_sword_class_labels_of_every_map`).

**The exact `level.c` change (lane that owns it).** (a) `anim.h` / `anim.c`: `int anim_melee_next(const void *blob, size_t size, int16_t clip, int16_t *next);` reads the chain rows that follow the label rows of the `DCMC` blob (12 bytes each: clip s16, next s16, weight f32, key u16, spare u16; `anim_melee_find` already computes `MELEE_HEADER + count * MELEE_LABEL`), returns 0 and `*next` (-1 at the end), -1 when the clip has no row. (b) `level.c actor_melee_t`: add `uint8_t perm;` and in `combat_event` (the `GP_EVENT_ACTOR_MELEE` branch) `actor_melee[i].perm = (uint8_t)to[2];`. (c) `actor_melee_clip(a, m)` takes a `perm` argument; after `anim_melee_find` gives the head `clip`, `for (int k = 0; k < perm; k++) { int16_t n; if (anim_melee_next(blob, size, clip, &n) < 0 || n < 0) break; clip = n; }`, then the existing range / frame count test. (d) `actor_melee_start` passes `actor_melee[slot].perm`; `actor_animate`'s checkpoint-resumed branch (a swing with no event) passes `gameplay_actor_melee_perm(a)`. (e) The comment block "AI melee animation" and the line `The permutation is NOT drawn` change. Tests that follow: `tests/test_actor_death.py` `melee_cases` "sword elite" expects `stand sword melee%0` 28 frames key 15 and passes today only because `gameplay_init(..., 7)` draws `%0` (xorshift32 of a tiny seed starts near zero); it must read `melee_perm` and pick the clip / numbers by it; `tests/test_anim_melee.py LevelWiring.test_nothing_in_the_swing_draws_the_permutation` and the `names[names[sword]["next"]]` comment "the permutation gameplay.c does not draw" are the other two places. The `DCMC` row is baked for b30 only (`convert_anims.py MELEE_MAPS`); the combat form's chain needs the c-maps added there.

**3. Carrier burst and the pops of units destroyed after dying** (`gameplay.c` `destroyed_after_dying`, `carrier_pop`, `infection_pop`, `suicide_end`, `gameplay_burst_form`).

CONFIRMED (`units/units.c`):

| Function | Establishes |
|---|---|
| :4395-4399 `unit_melee_attack_begin` | a `melee_attack_is_fatal` unit (the carrier, unit flag bit 8) has its animation state set to `_unit_state_dying` as the swing begins |
| :10312-10345 `unit_update_animation` | the key frame event (result 1) switches on the unit's state: `melee_attack` / `melee_airborne` / `leap_melee` call `unit_cause_melee_damage`, `dying` does not. **The carrier's suicide swing has no melee blow; lane D's "the blow (jpt `floodcombat elite\melee` 12..16) kills it" was wrong.** |
| :10374 `unit_update_animation`, :6896 `unit_ping_animation` | a unit with `_unit_is_destroyed_after_dying_bit` (unit flag bit 1: the carrier, the infection form and the sentinel) is destroyed when its dying animation reaches the last frame (not airborne), or at once when a kill finds no animation |
| :2689 `unit_destroy` -> `objects/damage.c` :623 `object_destroy` | `damage_effect_new_on_object(collision model body_destroyed_effect)`, then `object_delete`; then `unit_test_spawning` (:1617): `random_range(lower, upper + 1)` forms, once (`_unit_spawned_actors_bit`) |
| `effects/effects.c` :1741 | an effect's `jpt!` part is `area_of_effect_cause_damage` at the effect point (the object origin for location `''`), owner = the unit |
| `ai/actors.c` :2852 `actors_spawn_from_unit` | only when the source actor has an encounter and squad (or the unit's fake ones); per form: angle `real_random_range(0, 2 pi)`, placed 0.3 up and 0.3 along it (`biped_fix_position`), the actor made in the carrier's encounter and squad in `actor_default_state_alert`, then `speed_factor` (0.5, 1), `vertical_factor` (0.8, 1.5), `biped_accelerate((forward * speed, vertical) * throw velocity)`, throw velocity = bipd `spawned velocity` 3.0 x 0.033333335 |
| `objects/damage.c` :2369 `area_of_effect_cause_damage_to_object` | scale = linear from 1 at the jpt's falloff radius to 0 at its cutoff; flags: `does_not_hurt_owner` (bit 0) and `does_not_hurt_friends` (bit 3) are the only flag-based exclusions (a body the epicentre cannot see is skipped too); `infection_form_pop` (bit 12) limits the damage to other units with the inconsequential bit, one object only while the matg `infection forms` value is above 0, and each escapes with 0.25 x that value (:2517-2535, :2599) |

Tag numbers (probe, c40): carrier `body destroyed effect` -> `jpt! characters\floodcarrier\bdoy destroyed`: radius 1.0 / 2.0, lower 40, upper 70..85, flags 32 (detonates explosives); spawned actor `flood_infection` x (3, 6) at 3.0. Infection form -> `jpt! characters\flood_infection\body destroyed`: radius 0.5 / 0.75, 1.0 / 1.0..1.0, flags 4096 (`infection_form_pop`); matg `infection forms`: easy -0.4, normal 0.0, hard 0.5, impossible 1.0 (the same in every map).

Done: the carrier's swing no longer has a blow; at the swing's last tick (`suicide_end`) it dies (`GP_EVENT_ACTOR_DEAD`, scripted-kill record) and pops at once; a carrier killed any other way pops when its death clip has run (`death_age >= death_duration`, the level sets the clip's length; once, `pop_done`). The pop deals the jpt through the existing explosion code (`area_damage`, now taking owner / faction / definition instead of a projectile): 40 lower, 70..85 upper, falloff 1.0, cutoff 2.0, no flags, then draws the form count and emits `GP_EVENT_CARRIER_BURST` (id, feet, `target[0]` = count 3..6, `target[1]` = `GP_BURST_THROW` 0.1 wu per tick). The infection form pops the same way (`infection_pop`): 1 damage to the other infection forms inside 0.75 wu with a line of sight, with the toughness rule above (the matg row is compiled in: `infection_toughness[]`, checked against all ten maps by the tests); a marine, the player and every other kind are untouched. Easy / Normal: every neighbour inside the cutoff dies and the chain goes on; Hard / Impossible: one neighbour per pop at most.

**(Superseded: the forms are made by runtime spawn rows, see "The infection forms".) The hook for the level / campaign (2026-10-20: step (1) and the draws of step (2) are done in `level.c carrier_burst`, the forms are not: see "AI melee permutations, a30 / a50 / flood clips, the carrier burst and stale lines" at the end).** On `GP_EVENT_CARRIER_BURST`: (1) the carrier is gone at once: hide its model / corpse (it is destroyed, `object_delete`; no corpse stays, no weapon drop of a carrier); (2) for each of `target[0]` forms call `gameplay_burst_form(&gameplay, offset, velocity)` (draws the angle, then the two throw factors, in OpenCE's order), spawn an infection form at `carrier pos + offset` in the carrier's encounter and squad (`ai_unit_t.encounter` / `squad` of the carrier's spawn id; none = no forms, as `actors_spawn_from_unit` :2866), make it a persistent actor with a new id that `campaign` knows (the count of living units of the squad changes: `gameplay_living_count`, the script predicates), start it alerted (`target = -1`, `last_seen = 2`, `last_target` = the player), add `velocity` to the form's `vel` and let `move_actor` / the level's actor move apply it (HYPOTHESIS: `gameplay.c` has no airborne state: `world->move` slides along the floor, so a thrown form lands at once); (3) variant: the infection form's own `actv` (`spawned actor` names a variant tag; its `weapons.bin` row exists in c20 / c40 / d20 / d40). The pop of the infection form's neighbours is already in `gameplay.c`.

**Implemented by lane A, 2026-10-20 (`gameplay.c sentinel_pop`):** the **sentinel's death explosion** (unit flag bit 1 is set on it too): collision model `body destroyed effect` -> `jpt! characters\sentinel\explosion`, radius 0.3 / 1.0, lower 30, upper 60..60, flags 32, at the model's centre (its origin). It is the same `destroyed_after_dying` hook (a third kind and its numbers). The jpts' material modifiers (carrier pop: flood combat form 2.0, carrier form 4.0, elite 0.4, hunter armor 0.2, sentinel 0.2) are not applied (`weapons.bin` carries no jpt for them), and the jpt flags 32 do not spare the owner or friends (`objects/damage.c` :2507-2517): the pops hurt everyone in range, other Flood forms and an allied player included, in the port too (`gameplay.c area_damage`, no ally exemption; the earlier "spares allies" departure was removed on 2026-10-20 and is no longer true).

**4. The sentinel hit volume** (report; lane A, 2026-10-20 fixed the shot volume inside `gameplay.c`, see the section at the end).

Position convention: `gameplay_actor_t.pos` is the biped ORIGIN, the base of the capsule (`body_hit`: `pos` .. `pos + height`). For the sentinel the origin is the centre of the model: bipd flags `flying`, `pill_centered_at_origin`, `spherical` (probe), and `biped_adjust_placement` (`units/bipeds.c` :952) does not lift a flying biped; `biped_get_physics_pill` (:674) puts the sphere at the origin when the flag is set. Its collision model spans z -0.200 .. +0.233 about the origin (probe, bind pose; x -0.34 .. 0.45, y +-0.26). The monitor (0.018 .. 0.182) and the infection form (-0.020 .. 0.214) stand ON their origin, so the capsule on `pos` is right for them. Only the sentinel straddles it.

What `gameplay.c` makes of that: `height` 0.233 (the model top) and `radius` 0.38 (the collision radius, the physics sphere); `body_hit`'s three spheres sit at `r + s (height / 2 - r)` above `pos`, which for `r > height / 2` is 0.38, 0.117, -0.147: a column of radius-0.38 spheres from -0.53 to +0.76 around the origin. **So the lower half is NOT unhittable (the claim in lane D's open item 5 is struck): a shot at the lower half hits.** The real mismatch is the other way: the blob is about 3 times as tall as the model (top 0.76 against 0.233, bottom -0.53 against -0.20) and 0.38 wide against y +-0.26 / x -0.34 .. 0.45, so shots just above or below a sentinel register as hits. Damage materials are unaffected (the bands are origin-relative and `z_fraction = (z - pos) / height` has the same origin). Nothing was changed by lane C: a correct volume needs a base offset (-0.20) and a height of 0.433 in every `pos + height` user (`body_hit`/`body_part` call sites, `target_position`, the melee centre, `area_damage`, and `aim.c` / `level.c` outside this lane), or an ellipsoid test in `body_hit`; for an enemy that does not move and is rare, it is not worth the risk before a boot shows a problem.

**5. `marine_suicidal` (report only).** c10 only. Tag: bipd `characters\marine_suicidal\marine_suicidal`, `default team` `unused6`, unit flags 18 / 20 / 21, actv uses `characters\marine\marine` (actr type marine, flags `sneak_uncovering_target`, `shoot_at_targets_last_location`, `helps_players_in_vehicles` and the bits `crouch_in_line_of_fire` and `avoid_friend_line_of_fire`) with a pistol. One user: encounter 19 `int_b_crazy_marine`, squad `crazy_marine`, team index `default by unit` (so team `unused6`), normal / insane counts 0 / 0 (placed by script). `game_allegiance_initialize_for_new_map` leaves `unused6` friendly to itself only (CONFIRMED, :142), so in OpenCE these marines are enemies of the player, the marines, the covenant and the Flood. The port before 2026-10-20: `actor_kinds.py` kept the legacy rule (marine = `GP_HUMAN`), so the crazy marines were friendly marines (`UNRESOLVED`). **Done 2026-10-20 (CAMPAIGN_VERSION 6): the sixth faction, see "CAMPAIGN_VERSION 6" at the end.**

**Verification** (host, 2026-10-20). `tests/ai_flood_walk_test.c` (new, over the REAL a10a collision BSP, nav portals and `ai.bin` with the c40 `weapons.bin`, the world of `tests/ai_walk_test.c`; 16 legs from the real encounters, 7 through a portal: the weaponless form strikes the player on 16 of 16, the defending platoon's too, the infection form on 15 (the 16th is jammed against a wall inside one cluster 4 wu from the player: the port has no pathfinding surface, the known limit of `steer`), the armed form shoots on 16, none holds a firing position while it sees the player; wired as `test_the_flood_over_the_real_a10_map`) and `tests/ai_flood_test.c` (new, synthetic tables, `ai.c` + `gameplay.c` + `campaign.c` + `weapon.c` together on c40's `weapons.bin`; wired as `tests/test_actor_kinds.py test_ai_and_gameplay_together_on_the_flood`): unarmed human form, unarmed elite form, infection form (attacking and defending platoons), carrier, armed form attacking (no firing position, shoots from inside 12 wu) and defending (holds its firing position within 0.4 wu), a covenant grunt (holds its position, no melee); the OLD `ai.c` fails 10 of those checks. `tests/gameplay_test.c` (`charge_rule`; `sword_permutation` against b30: 60 seeds, both permutations drawn 28 / 32, swing length and blow tick equal the picked clip's, same seed same pick, rifle elite and hunter unchanged; `flood_permutation` against c40: 51 / 37 frames; `flood_pops`: carrier pop 68..87 at 0.9 wu and none at 3 wu, one burst of 3..6 per carrier, `gameplay_burst_form` geometry, infection chain on all four difficulties, a marine and the player untouched; `flood_c40` carrier: swing of 40 ticks with the key frame hurting no one, dies at its end, pop 70..85). `tests/test_actor_kinds.py` (30): the charge flags of every unit against `gameplay_actor_charges`, the permutation chains and both second-clip definitions against the antr, no other unit has a chain, the sword class labels of all ten maps, the burst and both pop jpts against the tags, the infection toughness row of all ten maps, the hover facts. Also green: `tests/test_weapons.py`, `test_ai_walk.py`, `test_perf_fidelity.py`, `test_anim_melee.py`, `test_actor_death.py`, `test_campaign_allegiance.py`, the `test_campaign_conversion.py HostRuntimeTests` (`tests/ai_test.c` included), `test_campaign_integration`, `test_level_regressions`, `test_hud`, `test_cutscene_profiles`, `test_script_names`, `test_vehicle_*`, `test_banshee`, `test_player_death`, `test_placed_dead`, `test_models`, `test_scripted_impostors`, `test_ship_presentation`, `test_pelican_glue`, `test_device_controls`, `test_object_collision_level`, `test_cinematic_residency`, `test_mapeditor_core`, `test_mapeditor_state`. `src/gameplay.c` and `src/ai.c` compile for the SH4 with the real KOS toolchain (`kos-cc -O2 -Wall -Wextra`, no warnings, objects kept out of `build/`). The a10 package: `campaign/a10.dccp` was overwritten by a test of this run (the known `test_real_a10_machine_rows` trap) and rebuilt with `build_a10.py --only campaign-runtime`: md5 `4010fa6dde2af0b0fda24b2012023039` again; `anims.pak` `f5691c1d72fccf555a5e6d605d67ec8e` untouched.

**PERF_PLAN check** (`docs/plans/PERF_PLAN.md`, AGENTS.md: read before touching AI code). No new per-tick world trace: `charge` steers with the existing `steer` (the body sweep runs once per waypoint, phase 6 item 4) and an armed form that sees its target stands without steering; a charging unit no longer runs `pick_position` (phase 8: fewer rays, not more); dormant actors still skip `squad_tick` (phase 7); the strike draws one number per strike and only for the two chain kinds; the pops trace once per death, only for the bodies inside the cutoff (at most 33, sphere test first), at the end of the death clip. Nothing here changes the 30 Hz cadence, `GP_MAX_STEPS` or the encounter phasing.

**Files that changed.** `src/ai.c`, `src/gameplay.c`, `src/gameplay.h` (`melee_pad` -> `melee_perm`, `pad_move` -> `pop_done`, `GP_EVENT_CARRIER_BURST`, `GP_BURST_*`, three functions, the stale "UNWIRED" comment on `gameplay_set_allegiance`), `tests/gameplay_test.c`, `tests/ai_flood_test.c` and `tests/ai_flood_walk_test.c` (new), `tests/test_actor_kinds.py`, `tools/assets/probe_actor_kinds.py`. `export_weapons.py` and `actor_kinds.py` unchanged; no `weapons.bin` or package byte changed. Save layout: `gameplay_actor_t` is 424 bytes before and after (two pad bytes renamed); the VMU save does not store actors' combat state.

**Not proven (needs the dev image).** That the Flood come at the player in a real Flood map the way the host scenarios show (the real-map test uses a10's BSP and positions, no door panels or scenery, no Flood encounter data: c10 .. d40 have no built `ai.bin` yet); how the armed forms' hold at weapon range reads against the OpenCE feel (HYPOTHESIS above); that the thrown forms and the pop read right once the level spawns them (not written); the sentinel volume on screen; nothing was booted.

## AI melee permutations, a30 / a50 / flood clips, the carrier burst and stale lines (lane B, 2026-10-20: coded, host tested, `level.c` / `anim.c` / `aim.c` / `campaign.c` compile for the SH4, assets rebuilt and staged, dev image NOT built, nothing booted)

Source paths are relative to `OpenCE/source`. CONFIRMED = read in the source; HYPOTHESIS = not traced; DEPARTURE = the port differs on purpose.

**1. The sword permutation in the level.** Cross-lane desync closed: `gameplay.c melee_try_strike` draws the permutation as the swing begins (`melee_perm`, `GP_EVENT_ACTOR_MELEE` `target[2]`) and times the whole swing and the blow from it (`melee_picked`: `%1` is 35 frames, key 13), while `level.c` still played the head clip (28 frames, key 15), so half the sword swings ended their animation 7 ticks early. Now (the change lane C specified in its section above, all five points):
- `src/anim.c` / `anim.h`: `int anim_melee_next(blob, size, clip, int16_t *next)` reads the chain row of a clip (the 12 byte rows after the label rows: clip s16, next s16, weight f32, key u16, spare u16): 0 and `*next` (-1 = the chain ends), -1 for an unlisted clip, a negative clip, a malformed or truncated blob; `*next` is left alone on -1.
- `level.c`: `actor_melee_t.perm`; `combat_event` stores `(uint8_t)target[2]` of the event; `actor_melee_clip(a, m, perm)` steps `perm` links from the `anim_melee_find` head (a chain a bake cut, `next < 0`, plays the head: the swing then outlasts its clip and holds the last frame); `actor_melee_start(.., perm)`; `actor_animate` takes the event's `perm` and, for a swing it first sees with no event (a checkpoint restored mid swing: `melee_state` and `melee_perm` are in the `gameplay_t` copy, the animator is not), `gameplay_actor_melee_perm(a)`. The level draws nothing itself (`gameplay_random01` is not called by any of the three). The block comment lost "The permutation is NOT drawn".
- OpenCE basis (CONFIRMED, lane C's trace above): `units.c` :10501 `unit_animation_set_state` draws the permutation with `animation_choose_random_permutation_internal` (`models/model_animations.c` :692; `random <= runtime_normalized_weight` takes the link, :743) as the swing's clip starts, the clip's key frame is the blow (:10326), `unit_get_melee_range_and_ticks` :1342 reads the head for the strike test. DEPARTURE (unchanged from lane C): the draw is `gameplay.c`'s, from the game state stream at the strike, not at the first animation update; the level shows what it drew.

**2. DCMC rows for a30, a50 and the Flood** (`convert_anims.py MELEE_MAPS` is now every map but a10: a30, a50, b30, b40, c10, c20, c40, d20, d40). Rebuilt with `build_map.py --map X --only anims` (so `--vehicles` and the actor palette graphs stay), restaged with `build_map.stage_map` (the staged files differ from the built ones only in `anims.pak`; checked file by file before and after):

| Map | `anims.pak` before | after | md5 after | DCMC rows |
|---|---|---|---|---|
| a30 | 4,022,124 | 4,022,348 (+224) | `96cbd5ab...` | elite 184 B (the same sword and pistol classes as b30); jackal, grunt, marine, cyborg, sitting_1, the cinematic pilot: no melee clip |
| a50 | 4,514,092 | 4,514,380 (+288) | `91d96e96...` | elite 184 B, hunter 40 B |
| b30 | 4,483,308 | 4,483,308 | `c4bcba8a...` | byte identical (it already had both rows; rebuilt and restaged anyway) |

Every other row of the a30 and a50 packs is byte identical (compared row by row: 87 -> 88 and 95 -> 97 rows, only `0x30000...` keys added, the 11 and 10 `DCVS` rows and all graphs unchanged); `anims.json` gained only the `melee ...` keys. a10 `anims.pak` `f5691c1d72fccf555a5e6d605d67ec8e` (built and staged) and `a10.dccp` `4010fa6dde2af0b0fda24b2012023039` unchanged. The Flood: no flood map was rebuilt (c10, c20, c40, d20, d40 and b40 are listed so the rows appear whenever someone rebuilds them or gives them a campaign module); the bake was run in memory on c20's tags instead (`tests/test_anim_melee.py FloodBake`): the floodcombat elite's graph gives one head for all nine weapon labels, `stand pistol melee%0` 51 frames key 16 weight 0.5 -> `%1` 37 frames key 16 weight 1.0, the human `stand pistol melee` 50 / 15, the infection form and the carrier `stand unarmed melee` 40 / 0, exactly `gameplay.c melee_flood_elite(_b)`, `melee_flood_human`, `melee_infection`, `melee_carrier`.

**Residency.** The rows add 184 B (a30) and 224 B (a50) of index over clips the graph bakes anyway. `campaign_floor.py a30 a50 b30`: a30_a 8.80, a30_b 8.88, a50_exterior 7.66, a50_muster 9.90, a50_hangar 10.01, a50_control 9.82, b30a 9.82, b30b 8.33 MiB (unchanged at the printed precision); `tests/test_anims_alpha_maps.py` (the 10.5 MiB tripwire) passes. `load_graph` keeps a row up to `MELEE_BLOB_MAX` 1024 B; the biggest is 184 B.

**3. The carrier burst: what the level does, and the forms.** `GP_EVENT_CARRIER_BURST` (id, feet, `target[0]` = forms 3..6, `target[1]` = the throw) is consumed by `level.c carrier_burst` (`combat_event` calls it).

OpenCE (CONFIRMED): `units.c` :10374 (dying animation ended) -> :2689 `unit_destroy`: `object_destroy` first (`objects/damage.c` :623: the `body destroyed effect`, then `object_delete`), then `unit_test_spawning` :1617 (once per unit, flag `_unit_spawned_actors_bit`): `random_range(lower, upper + 1)` forms -> `ai/actors.c` :2866 `actors_spawn_from_unit`: the encounter and squad of the carrier's actor (a unit with no actor: `fake_encounter_index` / `fake_squad_index`), forms only when both exist (:2897); per form a random angle, `object_new` at the origin + 0.3 up and 0.3 along it, `biped_fix_position`, `actor_customize_unit`, `actor_create_for_unit` into that encounter and squad in `actor_default_state_alert`, `actor_verify_activation`, then `biped_accelerate` by (forward * `real_random_range(0.5, 1)`, `real_random_range(0.8, 1.5)`) * the throw velocity (3.0 * 0.033333335).

Done in `carrier_burst`: (1) the carrier's body goes with the pop (its `corpse_pool` entry is removed and its visibility cache dropped; the dead actor's own placement is already skipped once its death is done); (2) a carrier whose spawn row has no encounter or no squad makes no form, as :2897 (every row the compiler writes comes from an encounter squad, so this is the guard for a row that is not one); (3) for each form it makes the placement draws in OpenCE's order (`gameplay_burst_form`: angle, speed factor, lift factor) from the gameplay stream, so a replay or a checkpoint sees the same stream whether or not the forms can exist; (4) each burst is logged and counted (`carrier_burst_log`: bursts, forms drawn, forms not made); (5) the forms are made (next paragraph).

**The infection forms (lane C, 2026-10-20, host tested; supersedes the gap this section listed).** Design: **runtime spawn rows**, no package or save format change (`CAMPAIGN_VERSION` 5, `SAVE_VERSION` 5, every shipped `.dccp` byte identical: a10 `4010fa6d...`, a30, a50, b30 untouched; the rows exist only in memory).
- `campaign.c campaign_dynamic_enable` (called by `level.c` after `campaign_load`) appends `CAMPAIGN_DYNAMIC_SPAWNS` = 24 spare rows to the spawn table (the storage block is re-laid with a gap after the table; the later tables move; capped by `CAMPAIGN_MAX_SPAWNS` 768, a50's 689 leaves room) **only** when the package has a carrier row (kind 8) and an infection-form row (kind 7), so every package that has none (all four maps with a campaign module today) allocates nothing. `campaign.spawn_count` is then the total; `campaign_package_spawns()` is the package's count and what the save header keeps (a map without spare rows saves exactly as before).
- A spare row is a unit like any other: `spawn_active` / `spawn_dead` / vitality / flags / health bits, `campaign_spawn_matches` (its encounter, platoon and squad are the parent carrier's), `living_count`, `living_fraction`, `body_strength`, `campaign_nth_living_spawn`, `actors_in_volume`, `ai.c` (`ai_place_spawned`: the squad's start state, no command list, no squad delay), `populate_actors`, the per-spawn save arrays. `CAMP_SPAWN` skips them (`ai_place` of the encounter again does not revive a dead form: OpenCE's squad starting locations make no forms). OpenCE counts the form in the encounter, squad and platoon `original_count` (`encounters.c` :2138), so the row's `spawn_original_count` is 1 once made (`ai_strength` / `ai_living_fraction` see N more placed).
- **Identity without a format change.** A spare row's content is derived: `spawn_original_count[row]` = (parent spawn id + 1) << 6 | placements (low 6 bits; `original_of` masks them), 0 = unused. Encounter, squad, platoon and bsp come from the parent; model, variant, kind and faction from the package's infection-form row of the parent's encounter (else the first one). `campaign_restore` and `campaign_start` rebuild every spare row from the state they are given (`campaign_dynamic_rebuild`), so a checkpoint revert brings back exactly the forms the checkpoint had (none if it predates the burst: no ghost row, no duplicate) and a VMU save (`save_apply` rebuilds before `ai_reset`) restores them with the package count in the header. A save written before this change (no spare bits set) loads into the same package unchanged.
- `level.c carrier_burst` (event) draws the placement per form as before and **queues** `feet + (0.3 along the angle, 0.3 up)`; `carrier_burst_flush` (right after `gameplay_update`, because `gameplay_spawn` could reuse the dead carrier's own slot inside its update) makes a row (`campaign_dynamic_spawn`), clears a reused row's old record and body, puts the point on the floor (`coll_ground`, `biped_fix_position`), `ai_place_spawned`, runs `populate_actors`, and **alerts** each resident form (`target` -1 = the player, `last_seen` 2, `last_target` the player: `actor_default_state_alert` as the port's alert fields). `restore_checkpoint` drops the queue.
- **Limits (kept apart from the OpenCE rules).** Bounded pool: when no row is unused a dead or erased form's row is reused (its placement count goes with it); when 24 are alive, or `GP_MAX_PERSISTENT` has no free record, the form is not made (`actors.c` :2917 can fail the same way) and leaves no row. The 32 resident slots: a form is a squad unit even when not resident; `populate_actors` keeps the nearest 32, and a dying body is never evicted. The throw velocity is drawn and not applied (no airborne actor state in `gameplay.c`; HYPOTHESIS: OpenCE's form lands about 1 wu from the carrier, ours stands at the offset). The variant (`spawned actor`) is not baked: a package with a carrier and no infection-form row makes no forms (the draws are still made). The rule `target` -1 / `last_seen` 2 is the earlier trace's alert, not a fresh read of `actor_default_state_alert`. The carrier's pop hurts allies too, as OpenCE's jpt does (`damage.c` :2507-2517; the old "spares allies" departure is gone).
- **Verified (host):** `tests/test_carrier_burst.py` (24 seeds through `gameplay.c`'s real pop, the real `level.c` text, `campaign.c`, `ai.c`, `savegame.c`): 3..6 forms, each a live row in the carrier's encounter and squad that the squad and encounter references count, one placement each, an actor at 0.3 wu from the carrier on the tick it is made, alerted; the draw order unchanged; no encounter / no squad / no row / no infection form row: nothing made; the pool (24 rows, a 25th refused, a dead row reused, a living one never, `CAMP_SPAWN` leaves rows alone); a full persistent table makes nothing and releases the rows; a checkpoint revert to before and after the burst (no duplicate, no ghost), and a `save_pack` / `save_unpack` round trip into a freshly loaded package with the header count equal to the package's. Not proven: any of it in a level (no c-map has a campaign module; the extra model residency for a carrier BSP, the model of the form being loaded with the carrier's BSP, is written in `level.c` and unrun), nothing on screen.

**4. Stale text fixed** (each against the source): K1's "no vehicles / `VEHICLES False`" and its skip census (K2 replaced both); the K2 intro's teleport-of-NONE HYPOTHESIS (CONFIRMED: `hs_runtime.c` :1750, :1860 and `hs_library_external.c` :1037); the one-sided machine row of the allegiance table (a closed one-sided machine is NOT opened by a friendly unit in front of it, `device_machines.c` :257-265, `devices.c` :254; the table said the opposite); the "UNWIRED" line (the `gameplay.h` comment was rewritten by lane C); `tools/assets/campaign_maps/b30.py` (rec 19 ends at (33.07 -18.11 11.26) in the built `vehpaths.bin`, not (36.8 -20.5 10.6)); `docs/AUDIO.md` item 7 (b30 has a vehicle bank since K2), `docs/SAVEGAME.md` (the header's allegiance word), `docs/CHECKPOINT_AUDIT.md` (a bullet for `friend_mask`: copied by value, `save_apply` = `gameplay_init` + `allegiance_apply`), `docs/WEAPON_AUDIT.md` (the sentinel is hostile until a script allies it; a10's one call is player+human). This section's lane C text above carries an update note at the two places it said the level was still open.

**Verification** (host, 2026-10-20). `tests/anim_test.c synthetic_melee` (`anim_melee_next`: found, end of chain, unlisted, negative / past s16, no blob, bad magic, every truncation, huge counts), `tests/test_actor_death.py` (the real `level.c` M4 block over the real b30 graphs and `weapons.bin`: the sword elite for BOTH permutations, the permutation forced in the event and in the actor so no seed matters, one and three ticks per frame; every older melee case again; a swing restored with no event plays the permutation the actor holds, both; `actor_melee_clip` stepping past the end of the chain stays on `%1`, a bake with the head's `next` cut plays the head; and gameplay.c's own draw over 48 mixed seeds: both permutations occur, every swing lasts 28 or 35 ticks and shows the clip of the permutation its event carried), `tests/test_anim_melee.py` (a30, a50 and b30 report and pak, gameplay's `melee_sword_b` equal to the baked `%1`, the chain no longer than the two links gameplay draws, the flood bake of c20, the level wiring), `tests/test_carrier_burst.py` (24 seeds: the event arrives once, the corpse is removed, the stream is left exactly where `count` calls of `gameplay_burst_form` leave it; no encounter / no squad / no row: nothing drawn; a carrier with no body). A mutation check: with the `perm` walk removed from `actor_melee_clip` the new sword cases fail. `src/anim.c`, `src/level.c`, `src/aim.c` and `src/campaign.c` compile for the SH4 with the KOS toolchain (`kos-cc -O2 -Wall -Wextra` plus the SH4ZAM math flags, objects in the scratchpad, no warning).

**Cross-lane findings of the final test run (2026-10-20).** (a) `gameplay.c` (lane A, in flight) now decides a hard ping in the tick of the damage (`classify_ping`: the swing ends there, a hit with no clip is dropped whole) and asks the level through the new `gameplay_set_ping_clip_query`; **`level.c` never calls it**, so the query is NULL ("every actor has a clip") and a hard ping with no clip (b30's hunter, back / chest) still ends the swing and emits a ping event, as before that change. The callback is not written (not in this lane's brief, and the API may still move): `static int level_ping_clip(void *user, int actor, unsigned kind, unsigned side, unsigned part)` answering `animated_model(actor's model_tag)`, `graph->has_damage && anim_damage_head(&graph->damage, ANIM_DAMAGE_HARD_PING, side, part) >= 0` and a first clip with frames (what `actor_ping_start` finds, without drawing from the stream), registered once with `gameplay_set_ping_clip_query(level_ping_clip, NULL)`. (b) `tests/test_actor_death.py melee_interrupt` set `ping_kind` by hand and expected `melee_swing` to end the swing on the next tick; it now hits the actor through `gameplay_damage_actor_ex` with `GP_HITF_FORCE_HARD` and passes with either place ending the swing. (c) Two fixtures that copy text out of `level.c` had gone stale against code that was already there (not this item's): `tests/test_scripted_impostors.py` (the copied `impostor_choice_t` initialiser reads `performance_chief_far`; the fixture now declares it 0) and `tests/test_mapeditor_state.py test_hero_list_matches_level_c` (`HERO_MODELS` names the Chief through the `CHIEF_MODEL_NAME` macro; the test now resolves `#define *_MODEL_NAME`).

**Not proven (needs the dev image).** That the second sword swing reads right on screen (its blend from the walk pose, the 7 extra ticks); that the a30 and a50 elites and the a50 hunter swing with the clips (nothing booted: the rows are in the staged paks, the host harness plays the b30 graphs); the Flood rows have never been baked into a built map; the carrier burst has never run in a level (above). Files: `src/level.c`, `src/anim.c`, `src/anim.h`, `tools/assets/convert_anims.py`, `tools/assets/campaign_maps/b30.py` (a comment), `tests/anim_test.c`, `tests/test_anim_melee.py`, `tests/test_actor_death.py`, `tests/test_carrier_burst.py` (new), the docs above; assets rebuilt: `assets_build/a30` and `assets_build/a50` `anims.pak` / `anims.json` and `assets_build/disc/a30`, `a50` (`anims.pak` only).

## Lane A, 2026-10-20: Flood contact distance, hard ping vs melee swing, steering at a moving body, sentinel volume and explosion (coded, host tested, dev image NOT built, nothing booted)

Source paths are relative to `OpenCE/source`; CONFIRMED means read in the source this session, HYPOTHESIS means not traced. Files: `src/gameplay.c`, `src/gameplay.h`, `src/ai.c`, `src/ai_nav.c`, `tests/gameplay_test.c`, `tests/ai_flood_walk_test.c`, `tests/ai_steer_follow_test.c` (new), `tests/test_actor_kinds.py`. `level.c` was read, not edited.

**1. The Flood body stops where the pills touch (`gameplay.c contact_goal`, `move_actor`).** The bug: the weaponless forms' keep distance (0.4 wu) was compared with `distance2(a->pos, a->last_target)` in 3D, and `last_target` is the target's CHEST (player feet + 0.44, `target_position`), so the distance never fell below 0.44, the keep never held, and the body walked onto the player's xy: closest approach 0.02 .. 0.05 wu in `tests/ai_flood_walk_test.c` (the form sits inside the first person camera). CONFIRMED OpenCE: a charging unit has no stand-off of its own. `ai/action_charge.c` :773 `actor_move_to_prop(prop, MAX(1.5, target_range))` followed by `actor_move_keep_moving_past_destination` (`ai/actor_moving.c` :467) keeps it walking until the strike (:540 `distance < 0.8`, else the danger range + fudge test :673); what stops it is the biped physics: `units/bipeds.c` :2600-2606 collides a living biped with other bipeds (`_collision_test_for_bipeds_living_flags` 0x20C3A0 holds the bipeds bit, `physics/collisions.h` :76; the pass-through variant 0xC2A0 does not) as a pill of width `collision_radius` (:664-693 `biped_get_physics_pill`, :2633 `collision_move_pill`), unless the tag sets `passes_through_bipeds` (:3988). The port's actors do not collide with the player (`level.c actor_move` sweeps the world only), so `move_actor` now walks a charging or weaponless unit to the point `a->radius + target radius` short of the target in 2D (human form 0.18 + 0.20 = 0.38, infection 0.12 + 0.20, carrier 0.20 + 0.20, a marine target 0.18 + 0.18) and then stands, turns to it (`face_target`) and strikes. The charge branch (`melee_state == GP_MELEE_CHARGE`) uses the same point for every kind (hunter, sword elite too). The armed 4 wu keep is unchanged (still the 3D distance). Measured: closest 0.38 / 0.35 over 16 real a10 legs (was 0.02 .. 0.05); the body stops within 0.05 wu of its goal, so 0 .. 0.05 wu beyond the touch. DIFFERENCE (probe, c10 / c40): the infection form's biped sets `passes_through_bipeds` and in OpenCE leaps onto the player and attaches (`actor_type_infection.c` `infection_swarm_control`, `infection_swarm_aim_jump`); the port has no attach and bites from the pill's edge so it is not inside the camera. HYPOTHESIS: the elite and human forms' pill radii are the tag's `collision radius` (0.20 / 0.18, `kind_defs`).

**2. A hard ping ends a melee swing only when the ping has a clip (`gameplay.c classify_ping`, `gameplay_set_ping_clip_query`).** CONFIRMED: `units/units.c` :6683-6725 `unit_ping_animation`'s hard branch sets `apply_animation = unit_animation_state_interruptable(anim, hard_ping)` (:6697-6702); :7965-8018 lets the melee_attack state give way to a hard ping (:7973-7985) but a unit whose state is dying is not interruptable (:7987-7996; `hard_ping` sorts before `dying_airborne` in `units/units.h` :172-174); :6797-6808 the new state and animation are set only when `animation_choose_random_permutation_internal` found a clip (`animation_index != NONE`). `unit_melee_attack_begin` puts the carrier (melee_attack_is_fatal) in the dying state (:4393-4398), so a hard ping never interrupts the carrier's swing and is dropped whole (no soft ping either: a hard_ping verdict never takes the soft branch, :6628). The key frame event (:10325) is a switch on the unit state, so an interrupted swing deals no blow. The old rule (`melee_swing`: end the swing on any hard ping) was decided on `ping_kind`, which the level's animator clears a FRAME later when the hit has no clip; with up to `GP_MAX_STEPS` ticks in the frame, whether the swing survived depended on the tick batching. Now `classify_ping` decides in the tick of the damage: a hard ping with a clip ends the swing at once (`melee_end`, no blow); one with no clip is dropped whole (no ping record, no `GP_EVENT_ACTOR_PING`, no interrupt gate: OpenCE changes no state); the carrier's swing refuses it. The clip question goes to the level through `gameplay_set_ping_clip_query(fn, user)` (process-wide like `gameplay_set_projectile_defs`: a new `gameplay_world_t` member would break every positional initialiser, and the callback must stay out of the snapshot); NULL answers "every actor has a clip". `melee_try_strike` still refuses a unit with `ping_kind == HARD` (`unit_melee_attack_begin` :4347-4361): that is now exactly the running ping state. The wrong comment citing `units.c:4504` (the grenade-throw state list, not a melee rule) is gone from `gameplay.c`; `level.c` :8655 still quotes it. Tests (`tests/gameplay_test.c ping_vs_swing`, `hunter_ping_swing`): the damage lands INSIDE `gameplay_update` (from the swing-begin event), the level's animator is modelled after every frame (a 20 tick hard ping, freed by `gameplay_ping_finished`), frames of one and of two ticks; no clip: the 50 frame swing (human form) / 61 frame swing (b30 hunter) runs, the blow lands, no event, no gate, identical swing state on every even tick for both batchings; clip: the swing ends in the ping's tick, no blow, the hunter's next strike waits for the end of the ping (tick 23 = 2 + 21), carrier: refused, 40 frame swing, dies at its end; the query is passed the real side and part (front, chest); with the query unset every actor has a clip. With the old rule restored in a copy the new checks fail (17 of them).

**What `level.c` must do (not done here, not this lane's file).** Register a query once (after `gameplay_init`/level load): `static int level_ping_clip(void *user, int actor, unsigned kind, unsigned side, unsigned part)` returning 1 only when `animated_model(gameplay.actors[actor].model_tag)` has `graph->has_damage` and `anim_damage_head(&graph->damage, kind == GP_PING_HARD ? ANIM_DAMAGE_HARD_PING : ANIM_DAMAGE_SOFT_PING, side, part) >= 0` with a first clip of at least one frame (what `actor_ping_start` finds, without drawing from the random stream); then `gameplay_set_ping_clip_query(level_ping_clip, NULL)`. After that the no-clip branch of `actor_ping_start` and the `if (actor_swinging(a)) end = 0;` line in `actor_animate` are dead code, and `actor_swinging`'s `a->ping_kind != GP_PING_HARD` term is redundant (gameplay.c has already ended the swing). Without the registration nothing breaks: a hard ping with no clip ends the swing, as before this change.

**3. Steering at a moving body (`ai.c steer_follow`, `ai_nav.c`).** `steer` keyed its plan on the exact float bytes of the destination (`dest_key`); `chase` and `charge` pass `last_target`, which `sense()` rewrites whenever the player moves, so a moving player made a new key every few ticks and each new key cleared the strikes, the stuck window, the progress reference and the detour in progress, and planned again (A* over the portals). A Flood form rubbing a wall while the player ran about never completed a stuck window or a detour (the detour lasted one tick, never gave up), and every form planned about every tick. `steer_follow` keys on "walking at this unit's target" (`follow_key`), keeps all of that while the body moves under `FOLLOW_REPLAN_DIST` (1 wu), plans again beyond it only when the body's CLUSTER changed (the route is a chain of clusters), and lets a unit that had given up (stuck three times) try again once the body has moved. Other callers (firing positions, command lists, boarding, `ai_walk_to`) keep the exact key. Dreamcast cost control, not an OpenCE rule (OpenCE re-paths a prop destination from `actor_move_to_prop` / `actor_path_refresh` on the actor's timeslice and keeps `control.movement_thwarted`, `actor_moving.c`). Measured in `tests/ai_steer_follow_test.c` (synthetic world, 6 forms chasing a player who runs across a two cluster split at about 2.5 wu/s for 900 ticks): `ai_nav_path` calls 4589 with the old key, 54 now (9 per form: the start plus one per cluster change of the player); wall jam with the player moving: longest detour 1 tick and never gives up (old), 40 ticks and gives up like with a still player (new). `tests/ai_walk_test.c` output is byte for byte the same before and after (its destinations are fixed). `ai_nav.c` counts its searches in `ai_nav_path_calls` (host tests declare it extern; not game state).

**4. `action_charge.c` :505 and the swarm (comments in `ai.c charge`, no behaviour change).** CONFIRMED: an armed charger advances while the target is beyond its combat range (:494-501, with a lower / upper hysteresis) or, farther than 0.7 wu, when the line of sight is NEITHER clear NOR occluded (:505-509; `ai/ai.h` :15-19 clear, occluded, from_cover, to_cover, obstructed). The port's single `vis` has no `occluded`, so a target seen through an occluder keeps the unit walking (OpenCE: not an advance reason): DIFFERENCE, comment. The infection form (a swarm actor) is not walked by `actor_move_to_prop` at all: the advance block is under `!actor->meta.swarm && actor->meta.timeslice` (:760), the melee goal asserts `!swarm` (:365, :543), and the form moves by `infection_swarm_control` (`_swarm_movement_towards_prop` while its attack delay is 0, away from it while it runs, :466-472; a direct vector to the prop's body position, :643-657). The port steers it along the portals like the others: DIFFERENCE kept (no swarm components), documented in `ai.c` and above.

**5. Sentinel: shot volume and death explosion (`gameplay.c body_volume`, `sentinel_pop`).** The shot volume: `gameplay_actor_t.pos` of a sentinel is the CENTRE of its model (bipd flags `flying`, `pill_centered_at_origin`, `spherical`), the model spans z -0.1997 .. +0.2329 about it (probe, re-run this session; x -0.34 .. 0.45, y +-0.26 from lane C), while `height` 0.233 and `radius` 0.38 stand on `pos` like a biped's, so `body_hit` tested a column of radius-0.38 spheres from -0.53 to +0.76. `body_volume(a)` gives shots and blows (`gameplay_hitscan_kind`, `gameplay_melee`, `find_hit` for projectiles, `flat_shot`, `fire_line_clear`'s friend pills, `melee_blow`'s victim sphere) one sphere of radius 0.26 (the model's narrow half-width) centred 0.0165 above `pos`; every other kind keeps its own pill. Dreamcast adaptation of OpenCE's per-region collision model test (the port tests capsules); DIFFERENCE: the sphere is as wide as the model's narrow axis, so a shot at the ends of its 0.79 length (x past +-0.26) misses, and it reaches 0.04 above and below the model. `pos`, `height`, `radius`, `body_part`'s bands and `kind_defs` are unchanged, so `aim.c` (:116-117, pill pos + 0.07 .. 0.20) and `level.c` (:5069 occlusion samples, :7033 motion sensor) read the numbers they always read and none needed an edit. Not moved: `area_damage`'s body centre (pos + height / 2 = 0.117 against the model centre 0.0165, a 0.1 wu shift of the blast distance). The explosion: unit flag bit 1 (`_unit_is_destroyed_after_dying_bit`) is set on the sentinel (flags 0x8002, probe), so the end of its dying clip is `unit_destroy` (`units.c` :10346-10375, :2689) -> `object_destroy` (`objects/damage.c` :623) plays the collision model's `body destroyed effect` `characters\sentinel\effects\death` -> `jpt! characters\sentinel\explosion`: radius 0.3 / 1.0, lower 30, upper 60..60, flags 32 (does not spare the owner or friends); `sentinel_pop` runs `area_damage` at `pos` (the origin is the model centre, no lift): 60 x the enemy damage row inside 0.3 wu, falling to 30 at 1.0 wu, none beyond. Tested as ratios of the full blow (1.0 / 0.75 / 0.535 / 0 at 0.2 / 0.65 / 0.95 / 1.5 wu), once, not before the clip has run. The explosion hurts everyone in range, an allied player and the other sentinels included, as OpenCE's jpt does (the earlier "spares allies" departure is gone). DEPARTURES: the jpt's material modifiers are not applied (`weapons.bin` has no jpt), the effect's particles, sound and the deletion of the body (`object_delete`) are the level's and nothing is emitted for them (the wreck stays), and HYPOTHESIS that a sentinel killed in the air is `dying_airborne` in OpenCE (`bipeds.c` :1961-1970) and is destroyed when its limp body comes to rest (:10347-10356) while the port pops where it hangs when the clip has run.

**Verification** (host, 2026-10-20). `gameplay_test` (a10, c40, b30 `weapons.bin`): `flood_contact` (combat form, infection form, carrier, against a marine; stand still; the armed 4 wu keep), `flood_contact_strikes` (human form, elite form, infection form: several swings in 23 s, never inside the pill), `ping_vs_swing`, `hunter_ping_swing`, `sentinel_volume` (hits inside the model, misses a hand above, below and beside), `sentinel_pop_test`; `ai_flood_walk_test` (closest approach >= 0.25 for the form, the infection form and the defending platoon's form: 0.38 / 0.35 / 0.38; it fails with the old keep: 0.02 / 0.03 / 0.02); `ai_steer_follow_test` (new; fails against the old `ai.c`: 3 checks); `tests/test_actor_kinds.py` (32, two of its checks updated: the sentinel now pops, and the hit volume constants), `test_weapons`, `test_ai_walk`, `test_perf_fidelity`, `test_actor_death`, `test_anim_melee`, `test_carrier_burst`, `test_level_regressions`, `test_perf_counters`, `test_campaign_allegiance`, `test_banshee`, `test_campaign_conversion -k test_ai_` all green; `tests/test_hud.py` `test_menu_and_remap` and `test_settings_blob` fail in `menu_test.c` / `settings_test.c` (`menu.c`, `settings.c`, `map.c`: another lane's files, not touched here). `gameplay.c`, `ai.c` and `ai_nav.c` compile for the SH4 with the real KOS toolchain (`kos-cc -O2 -Wall -Wextra` with the Makefile's math flags, no warnings, objects kept out of `build/`). PERF_PLAN checked (`docs/plans/PERF_PLAN.md` phase 6 / 8: no new per-tick world trace; the follow mode only removes `ai_nav_path` searches; the added `cluster_of` call runs only when a tracked body moved more than 1 wu). a10 untouched: `campaign/a10.dccp` `4010fa6dde2af0b0fda24b2012023039`, `anims.pak` `f5691c1d72fccf555a5e6d605d67ec8e` before and after.

**Not proven (needs the dev image).** That the Flood body at the pill's edge reads right in first person; that the follow steering gets a Flood form round a real corner while the player runs (the synthetic wall is a 2 wu slab; the real a10 legs are static player); the sentinel volume and explosion on screen; the wiring of `gameplay_set_ping_clip_query` in `level.c` (not done: until it is, a hard ping with no clip still ends the swing). Nothing was booted.

## b40 as a compiled campaign (work item L1, 2026-10-20: compiler bring-up, host tested, assets rebuilt and staged, dev image NOT built, nothing booted, b40 is NOT complete)

OpenCE `main/main.c` `scenario_paths` puts `b40` (Assault on the Control Room) after `b30`; `c10` follows and is an Alpha map here. `tools/assets/campaign_maps/b40.py` is PLAYABLE (`STRICT False`, `PRUNE_UNUSED_GLOBALS`, `SILENT_CONVERSATIONS`, `VEHICLES False`, `OPENCE_ZERO_COUNT`, `INLINE_DORMANT`). `src/map.c` row alpha 0, `map.bin` bit 0 clear, `campaign.c campaign_bsp_name(4, ..)` returns the 13 BSPs in scenario order (`b40_a, b40_b, b40_c, b40_a1, b40_a2, b40_a3, b40_b1 .. b40_b5, b40_c1, b40_c2`), `campaign_section_count(4)` is 1, `aivox.NO_VOCALS_YET` lists b40, `build_map.py` / `export_map_info.py` `CAMPAIGN` hold it. The chain a10 -> a30 -> a50 -> b30 -> b40 extends by itself (`map_info(next)->alpha`): THANK YOU now shows at b40, CONTINUE after a won save at b40 begins b40 again, c10 is the first Alpha map.

**Measured package** (`build_map.py --map b40 --only placements,map-info,campaign,campaign-runtime,object-lights`, then `bitmaps,bsp,models,anims,aivox`, staged with `stage_map`): `b40.dccp` 198,996 bytes, 18 automatic entry points (1 startup, 17 continuous) plus 142 woken dormant scripts = 160 tracks, 628 spawn rows, 94 devices, 22 controls, 36 of 45 scenario globals referenced, 61 conversation sounds timed from the source length. 337 skipped nodes in 40 ops (`tests/test_campaign_b40.py EXPECTED_SKIPS`), 7 waits made only of skipped predicates, **0 deadlock risks**.

**Capacity.**
- *Tracks: 170 compiled, the table holds 160* (`CAMPAIGN_MAX_TRACKS`, which also sizes the save's dormant bit array). Raising the cap changes `campaign_t`, `SAVE_VERSION` and the pins in `campaign_test.c`, so it was not done here. Instead `INLINE_DORMANT` (a `convert_campaign.py` wake-site option, only b40 sets it) lists ten dormant scripts that never sleep (no wait, no delay, no backward jump in the compiled body) and have one wake site each: `a2_setup, ext_c_bridge_setup, insertion_turrets, enc_a_bridge_reins_sword, ext_c_setup, a1_setup, ext_b_setup, pelican_up, ext_a_setup, ini_ext_a_area_c_turrets`. Their body is compiled at the wake site like a static script (`inline_static`), no track. Result: exactly 160 tracks, **no headroom** (a new sleeping dormant script needs the cap raised). **Superseded 2026-10-20: CAMPAIGN_VERSION 6 holds 192 tracks, b40's `INLINE_DORMANT` is empty and every dormant script has its own track (170), woken by `CAMP_WAKE` as OpenCE `hs_wake` does.** Departure (ADAPTATION, table limit): OpenCE `hs_runtime.c hs_wake` ends the sleep of the dormant thread and it runs on the next script update; here the body runs in the waker's tick. A script that never sleeps runs to its end either way, so the only difference is one tick of ordering. `tests/test_campaign_b40.py test_inlined_dormant_scripts_never_sleep` proves the no-sleep premise from the compiled bodies.
- *Spawns: 628 rows against 768* (`CAMPAIGN_MAX_SPAWNS`, `GP_MAX_PERSISTENT`). b40 places 340 grunts, 125 jackals (+5 major), 95 elites (+19 special), 22 armored marines (+2 snipers), 20 hunters. The rows are one per starting location up to `max(normal count, insane count)`. `OPENCE_ZERO_COUNT` (as a30) turns off the fallback that placed every location of a squad whose counts are both 0: OpenCE `encounters.c:2158 encounter_create` places `min_count` (Easy, Normal), the average (Hard) or `max_count` (Impossible) actors, so such a squad places nothing (b40: `a2_top_cov/a_bridge_cleanup` 17, `ext_b_area_a_cov/squad_y` 32, `a_bridge/a1_cleanup` 14 ...). 649 rows without it, 628 with it, and no unresolved squad remains (the four `actor_type -1` squads are zero-count ones; OpenCE `encounter_place_actor :3235` refuses a NONE palette entry anyway). The difficulty rule itself is still `max(normal, insane)` (open, as for a30); the table fits at the highest count, so no fix beyond the zero-count rule is needed. HYPOTHESIS: the zero-count squads are not needed by any script wait (a30 had one that was; none was looked for here beyond the 0 deadlock risk of the census, which covers skipped predicates only, not `ai_living_count` waits).
- *Save: fits.* `tests/savegame_b40_test.c` (160 tracks all asleep with targets, 649 spawns placed, 300 alive, 94 devices busy, 32 groups, 200 units asked): **13,593 of 14,208 bytes (13,773 with 170 tracks and the blind / deaf bits since CAMPAIGN_VERSION 6), 154 of 200 units kept**; the absolute worst (every sparse spawn array full) is refused, never cut, as a50's. No vehicle table (VEHICLES False). Measured on the host with `save_pack`, not on a VMU.
- *Conversations 64, objects 640, globals:* fit (36 of 45 globals used).
- *RAM floor* (`campaign_floor.py b40`): worst BSP `b40_a` **10.15 MiB**, then `b40_b` 9.90, `b40_c` 9.23, `b40_a2` 8.46; every other BSP is 8 MiB or less. Under the 10.5 MiB tripwire of `tests/test_anims_alpha_maps.py`, which now has a `B40` class (no raise needed). The floor is a tripwire from built files, not a runtime reading (HYPOTHESIS until a VERBOSE PEAK on the console). Anim graphs: jackal, hunter and elite special bake with no unmapped node; 24 graphs, 70 model maps, 4.39 MB; melee rows (DCMC) are baked (`MELEE_MAPS` already held b40).

**Vehicles: not simulated (`VEHICLES False`, nothing baked).** The palette is Scorpion, Wraith, Ghost, Banshee, Pelican, c_dropship and turrets. Every vehicle op is skipped and logged: `ai_go_to_vehicle` 47, `ai_vehicle_encounter` 42, `ai_exit_vehicle` 26, `vehicle_unload` 19, `ai_vehicle_enterable_disable` 15, `ai_vehicle_enterable_distance` 13, `vehicle_test_seat_list` 13, `recording_time` 5, `recording_play` 5, `recording_play_and_delete` 4, `vehicle_hover` 4, `recording_play_and_hover` 2, `recording_kill` 2, `ai_vehicle_enterable_actor_type` 3, `unit_set_enterable_by_player` 1, `unit_set_seat` 2. The rest of the census: `custom_animation` 24, `unit_stop_custom_animation` 22, `object_create_containing` 13 (every one matches a `*_dump_*_unit_*` biped, which the object table cannot create, so the whole create is skipped: the dumped bodies of `a2_dump`, `ext_a_marine`, `ext_a_dump_4`, `ext_b_dump_1`, `b3_dump`, `b4_dump`, `b5_dump`, `ext_c_dump`, `c1_dump` are missing) and `object_destroy_containing` 13 (unsupported op: what a script made stays), `unit_set_emotion` 9, `object_teleport` 8, `ai_follow_target_ai` 4, `device_one_sided_set` 4, `device_set_never_appears_locked` 4, `object_set_scale` 4, `unit_get_health` 4, `cinematic_set_title` 3, `object_pvs_activate` 3, `ai_allegiance` 2, (`ai_set_blind` 2 and `ai_set_deaf` 2 are real ops since CAMPAIGN_VERSION 6) `objects_attach` 2, `sound_class_set_gain` 2, `rasterizer_model_ambient_reflection_tint` 2, `unit_get_custom_animation_time` 2, and one each of `ai_teleport_to_starting_location`, `cinematic_set_near_clip_distance`, `effect_new_on_object_marker`, `game_difficulty_get_real`, `unit_suspended`. The 7 gated waits all pass with the proceed value of their call site. Consequence (CONFIRMED from the census, not seen running): no vehicle exists, scripted dropships and Pelicans never arrive, squads that the scripts load into them stay where `ai_place` put them, and the Wraith / Scorpion / Banshee beats of the level do not happen. `unit_get_health` is a skipped predicate (value 0).

**What changed in the compiler for b40:** `INLINE_DORMANT` in the `wake` branch of `convert_campaign.py` (a few lines, only b40 sets it; the a10, a30, a50 and b30 packages are unchanged: a10.dccp md5 starts 4010fa6d, a10 anims.pak f5691c1d). `OPENCE_ZERO_COUNT` already existed.

**Stale assets rebuilt (as in b30's experience):** `bitmaps`, `bsp` (DCBS v5 of 2026-10-16 -> v6), `models` and `anims` were older than the converters. `anims` was built with `build_map.py --map b40 --only anims`. `impostors.pak` (2026-10-16) was not rebuilt.

**Not done.** `object_create_containing` of the dump bodies, `object_destroy_containing`, `ai_allegiance` (2), the cutscene scripts (spec D3b), dialogue (`map_has_dialogue(b40)` is 0) and unit vocals (silent), all vehicles.

**Not proven.** Nothing was booted and the dev image was not built. Every b40 statement here is a host result: the dry run, the package tables, the host save pack and the floor tool. Whether `b40_a` (10.15 MiB floor) loads on the console, whether the level is playable end to end (no vehicles) and whether `game_win_script` is reached were not observed.

Tests: `tests/test_campaign_b40.py` (module contract, tables, 160 tracks, the ten inlined scripts never sleep, 628 spawns, globals, skip census, 0 deadlock risks, `game_won`, built package, host save fit), `tests/savegame_b40_test.c`, `tests/test_anims_alpha_maps.py` (`B40`), `tests/campaign_test.c` (`campaign_bsp_name(4, ..)`), `tests/map_test.c`, `tests/menu_test.c` (c10 is the Alpha stand-in), `tests/test_maps.py` (c10 Alpha package), `tests/test_campaign_integration.py` (b30 -> b40, thanks at b40, five Continue cases), `tests/test_placed_dead.py`, `tests/test_campaign_a30.py` and `tests/test_campaign_b30.py` (registry).


## CAMPAIGN_VERSION 6 and SAVE_VERSION 6 (2026-10-20)

The user authorised a save format change (no save games exist), so these items of the wave 5 list were done together. Every `.dccp` carries version 6 and `SAVE_VERSION` is 6; an older package or save is refused. a10, a30 and a50 are the same
bytes as before except the version word (proved by patching byte 4 back to 5 and comparing the md5 of the old files: a10 `4010fa6d...`, a30 `5ce61c0b...`, a50 `9e43feb0...`; a10 `anims.pak` `f5691c1d...` untouched). b30 changes
(its two `ai_set_blind` calls are real: +40 bytes) and so does b40 (170 tracks, the two blind and two deaf calls).

**1. The sixth faction (`marine_suicidal`, c10).** CONFIRMED (OpenCE): the bipd's `default team` is `unused6` (game.h `_game_team_unused6`), the encounter `int_b_crazy_marine` says `default by unit`, and
`game_allegiance_initialize_for_new_map` (`game_allegiance.c` :142) leaves every team friendly to itself only, so the crazy marines are enemies of the player, the marines, the Covenant, the Flood and the sentinels, and `game_team_is_enemy` (:192) answers the
same for any pair that no script allied (no script allies `unused6`). Port: `GP_UNUSED6` = 5 after `GP_SENTINEL` (`gameplay.h`, `GP_FACTIONS` 6, `friend_mask[6]` still one byte per faction), `gameplay_faction_of_team(6)`, `campaign.c` accepts a spawn faction up to
`CAMPAIGN_FACTION_LAST` (5), `level.c` asserts it equals `GP_FACTIONS - 1`, the allegiance word has 10 pairs (`SAVE_ALLEGIANCE_PAIRS`; order in [SAVEGAME.md](SAVEGAME.md)), `actor_kinds.py` and `convert_campaign.py TEAM_FACTION`
map team 6 to faction 5 (any kind but the monitor; the other older kinds keep their kind rule). `ai_allegiance` / `_remove` with team 6 is now a real event. Every faction test already goes through `hostile()`, so the marines shoot the player and
are shot by everyone with no further code. Pinned by `tests/test_actor_kinds.py` (the only unit on unused6 in the ten maps is c10's `marine_suicidal`; no map before c10 has one, which is why the a10, a30, a50, b30 and b40 spawn rows did not move),
`tests/allegiance_test.c` (hostility to all, the pairs 3 and 9, the spawn faction range at load), `tests/gameplay_test.c`. Not seen running: c10 has no campaign module. **b30's engineer stays as decided**: team covenant in the tag, a friendly `GP_CREW` in the port (the
rule for the older kinds is unchanged; changing it would change the b30 package and its meaning in the story).

**2. `ai_set_blind` and `ai_set_deaf`.** CONFIRMED (OpenCE): `ai_script.c` :1707 / :1681 call `encounter_set_blind` / `encounter_set_deaf` (`encounters.c` :1097, :1107) with `ai_reference & 0xffff` (the ENCOUNTER, whatever child the reference names;
a NONE reference does nothing) and only once the AI is initialised for the map. A blind encounter: `actor_perception.c` :3795 `blind` (or the actor asleep) gives every prop `perception`, `ineffability`, `audibility`, `visibility` none (:4007),
no visibility is computed (:4140), `invisible = blind` (:4173) and a dangerous object is not seen (:4978-5007, :5077). A deaf encounter: `actors.c` :3473 the shooting and death-scream unit effects are ignored (:3498, :3513) and
`actor_perception.c` :4238 sets `audibility` none. Port: `AI_OP_SET_BLIND` = 25, `AI_OP_SET_DEAF` = 26 (`ai.h`), `ai_encounter_state_t.senses` (the byte that was struct padding, `AI_SENSE_BLIND` / `AI_SENSE_DEAF`), mirrored to each resident actor every tick (and at once
by the op, and on creation by `ai_apply_actor`) as `GP_AI_BLIND` (256) / `GP_AI_DEAF` (512) in `gameplay_actor_t.ai_flags`, which is now 16 bits (the `uint8_t` casts of `GP_AI_SEATED` in `level.c` were widened). The mirror uses the unit's CURRENT encounter, as OpenCE
reads `actor->meta.encounter_index`, so a migrated unit takes its new encounter's state. The state is part of `ai_state_t` (the checkpoint copies it) and of the save (`save_t.blind` / `.deaf`, two 64 bit arrays of encounters, 16 bytes).
Effect in `gameplay.c sense()`: a blind actor acquires nothing by sight (the player and other actors); what it already perceives runs down with `last_seen`; sight resumes the tick it is cleared (`tests/gameplay_test.c blind`, `tests/ai_test.c`).
*Differences, kept apart:* (a) the port has no hearing model and no prop table, so a blind actor that is not deaf does not hear gunfire either, where OpenCE's `actor_handle_unit_effect` would still give it an unmistakable shooting prop; damage it takes still makes it react
(`gameplay.c` sets the target when the actor is hurt), which stands in for that path. (b) `GP_AI_DEAF` is stored, saved and mirrored but nothing reads it yet, because the port has no hearing to switch off: `ai_set_deaf` changes nothing the player can see today. It is there so
the state is right the day a hearing model exists. b30's two `ai_set_blind` calls (`obj_shafta_goal`) and b40's two blind and two deaf calls are compiled. Not seen running.

**3. 192 tracks, b40 wakes like OpenCE.** `CAMPAIGN_MAX_TRACKS` 192 (the smallest step that leaves room: b40 needs 170, 22 spare). `campaign_snapshot_t` grew from 16,804 to 17,192 bytes (the checkpoint copy, host and SH4 agree: 4 byte members only), the dormant bits are 6 words.
b40's `INLINE_DORMANT` is empty: its ten former inline scripts are tracks again and a CAMP_WAKE starts each, as `hs_wake` (hs_runtime.c) does, instead of running in the waker's tick (a one tick ordering departure that is gone). The compiler hook stays for a later map.
Save size, measured (`tests/savegame_b40_test.c`, 170 tracks asleep with targets, 649 spawns placed and 300 alive, 94 devices and 32 groups changed, two blind encounters and one deaf, 200 units asked): **13,773 of 14,208 bytes** (13,593 before), 154 of 200 units kept; the script and devices are never cut. The a30 synthetic worst case with all 192
tracks running and 64 conversation statuses is 12,518 bytes (12,078 at 160 tracks), 13,385 with an 8 vehicle table and 14,198 with the absolute worst table; the a50 late game is 14,147 (56 units kept). RAM: the checkpoint snapshot grew 388 bytes; not measured on the console.

**4. Carrier burst throw velocity: still not applied.** OpenCE `actors_spawn_from_unit` (`actors.c` :2852-2950) calls `biped_accelerate` on the new form with `(forward * random(0.5, 1), random(0.8, 1.5)) * throw_velocity`, after which the biped's own physics carries it.
The port's actors have no velocity integration with gravity and no airborne state (`gameplay_actor_t` only holds a walking velocity for the animator; `level.c` documents that the actors never leave the ground in the melee, death and ping paths), so applying it would need a new
airborne locomotion mode with ground collision and landing for every actor kind, which is a design change and not a small adaptation. The throw is drawn (the random stream matches OpenCE's order) and not applied; the form stands at `feet + 0.3 up + 0.3 along the angle`, put on the floor. HYPOTHESIS: OpenCE's form lands within about 1 wu.

**5. Doc fixes.** The three "spares allies" lines above are corrected: the carrier and sentinel pops hurt everyone in range (`damage.c` :2507-2517, flags 32), in the port too.

Tests run for this change: `savegame_test`, `savegame_b40_test`, `allegiance_test`, `ai_test`, `gameplay_test`, `campaign_test` and the Python wrappers (`test_actor_kinds`, `test_campaign_allegiance`, `test_campaign_b30`, `test_campaign_b40`, `test_carrier_burst`, `test_campaign_conversion`, `test_checkpoint_route`, ships route tests).

## c40 and d20 as compiled campaigns (disc 2 bring-up, 2026-10-22: compiler bring-up, host tested, assets rebuilt, dev image NOT built, nothing booted, c40 and d20 are NOT complete)

OpenCE `main/main.c:712` `scenario_paths` runs a10, a30, a50, b30, b40, c10, c20, c40, d20, d40. c40 (Two Betrayals) and d20 (Keyes) are the 6th and 7th compiled campaigns, made by the b40 method (work item L1): `tools/assets/campaign_maps/c40.py` and `d20.py` are PLAYABLE (`STRICT False`, `PRUNE_UNUSED_GLOBALS`, `SILENT_CONVERSATIONS`, `VEHICLES False`, `OPENCE_ZERO_COUNT`), the tracks are the scenario's automatic entry points plus the `dc_initial_encounters` startup track (the encounters not flagged "not initially created"), `src/map.c` rows alpha 0, `campaign.c campaign_bsp_name(7 / 8, ..)` the 13 c40 and 5 d20 BSPs in scenario order, `campaign_section_count` 1, `aivox.NO_VOCALS_YET`, `build_map.py` / `export_map_info.py` `CAMPAIGN`. `map.c no_start_mask`: d20's `d20_exterior` (BSP 1) has neither a player start nor a bsp switch volume leading to it (a script switches there), so the level select skips it as it skips a50's muster.

**c10, c20 and d40 stay Alpha maps.** Their dry runs fail on the spawn table: 1196, 847 and 947 rows against `CAMPAIGN_MAX_SPAWNS` 768. The rows are real: OpenCE places one unit per starting location up to the squad count (`encounters.c:2158 encounter_create`, `:3128 encounter_place_actor`), infection forms too (they are swarm units, attached to one swarm actor by `actors.c:2650 actor_swarm_attach_unit`; c10 has 765 infection-form locations). A static raise to 1216 costs about 112 KB on every map (the per-spawn tables live in `ai_state_t`, `gameplay_t`, `campaign_snapshot_t` and their checkpoint copies), so the lead's decision is to size those tables at campaign load instead, as a separate change (open).

**CAMPAIGN_MAX_ENCOUNTERS 64 -> 96 (own change, lead approved).** c40 has 67 scenario encounters and 17 spawn rows in encounters 64-66 (c20 has 81): `campaign.c validate` refused the package. RAM (host sizeof, x86-64): `ai_state_t` 57,896 -> 58,664 B (+768, held twice: live and `checkpoint.ai`), `campaign_t` 19,552 -> 19,680 (+128, `living[]`), `save_t` 57,388 -> 57,396, `campaign_snapshot_t` unchanged 17,192: about 1.7 KB on every map. Save: `savegame.c save_encounter_words` writes the blind / deaf arrays 64 encounters wide (`CAMPAIGN_DISC1_ENCOUNTERS`) for a map index below `CAMPAIGN_DISC2_MAP` (5, c10), so a10 .. b40 files are byte for byte the v0.3.0 layout (`SAVE_VERSION` 6; `tests/fixtures/save_v6_map0.bin` / `save_v6_map4.bin` were written by the v0.3.0 `savegame.c` and `tests/test_encounter_cap.py` packs the same save to the same bytes and loads them), and 96 wide for disc 2 (+8 bytes). Compiler: a spawn row of an encounter >= 96 fails the conversion; a disc 1 map may not `ai_set_blind` / `ai_set_deaf` an encounter >= 64. b40's encounters 64-74 (ghost migration targets, tank / jeep encounters) are empty in the scenario (every squad 0 / 0 with no location), so their now-live AI state changes nothing.

**Chain.** c40 won begins d20 (`map_info(next)->alpha` 0); d20 won shows THANK YOU (d40 is Alpha). b40 still shows THANK YOU (c10 is Alpha); c40 is reached from the level select.

**Measured packages** (dry run = built package, `tests/test_campaign_disc2.py`):

| | c40 | d20 |
|---|---|---|
| tracks (automatic + dormant woken) | 93 (5 + 87, 1 startup) | 83 (20 + 62) |
| spawn rows (+ 24 runtime rows) | 686 | 581 |
| devices | 101 | 203 |
| globals used / pruned | 33 / 8 | 50 / 8 |
| skipped nodes / ops | 85 / 21 | 133 / 31 |
| waits made only of skipped predicates / deadlock risks | 5 / 0 | 2 / 0 |
| conversation sounds timed from the source length | 26 | 24 |
| `game_won` in | `end` | `enc7_2` |
| late-game save (`tests/savegame_disc2_test.c`, rows + 24 runtime rows) | 14,002 of 14,208 B, 200 of 200 units kept | 14,028 of 14,208 B, 154 of 200 units kept |

Units (rows): c40 211 infection forms, 125 combat elites, 84 combat humans, 24 carriers, 87 grunts, 9 spec-ops grunts, 61 elites, 12 special elites, 49 jackals, 4 hunters, 20 sentinels. d20 222 infection forms, 79 combat elites, 77 combat humans, 54 carriers, 60 grunts, 32 spec-ops grunts, 34 elites, 19 special elites, 4 hunters.

**New ops (shared compiler and runtime; appended values, the a10 .. b40 packages do not change: none of them compiles these ops).**
- `ai_nonswarm_count` = `CAMP_P_NONSWARM` (c40 5, d20 10). OpenCE `ai_script.c:2014` -> `:4656` `FLOOR(current_count - current_swarm_count, 0)`; `encounters.c:960-989` adds every living unit to `current_count` and a swarm actor's units to `current_swarm_count` too. Only the infection type is a swarm (`actor_type_infection.c:164` swarm TRUE; every other `actor_type_definition` FALSE), so the port counts the living rows of the reference whose kind is not `CAMPAIGN_KIND_INFECTION`.
- `/` = `CAMP_P_DIV` (d20 1, `enc1_5_spawner`). `hs_runtime.c:2286` `*result = *result/argument`, the float quotient as written.
- `ai_spawn_actor` = CAMP_AI value 27 `AI_OP_SPAWN_ACTOR` (c40 2, d20 19: d20's `enc*_spawner` continuous scripts feed the Flood fights). OpenCE `ai_script.c:3013 ai_scripting_spawn_actor`: a squad reference, or the first squad (index order) of a platoon reference; an encounter reference places nothing (`squad_index NONE`). `encounters.c:1846 encounter_spawn_actor` -> `:3128 encounter_place_actor(spawning TRUE)` puts ONE more unit at a starting location drawn at random among the unused ones (`:1520 encounter_get_actor_starting_location`). Port: `campaign_dynamic_spawn_actor` draws one of the squad's package rows with the campaign random seed and clones it into a runtime row (the carrier forms' pool, `CAMPAIGN_DYNAMIC_SPAWNS` 24; bit 5 of the row's `spawn_original_count` is `CAMPAIGN_DYN_CLONE`, so a revert or a saved game rebuilds it with its own model and kind, not the infection-form template); `level.c script_spawn_actor` frees a reused row's old record and body and gives the unit its starting location's state (`ai.c ai_place_clone`: the squad's initial state and the location's command list). `campaign_dynamic_enable` gives the runtime rows to a package that has an `ai_spawn_actor` event, not only to one with a carrier and a form. Save format unchanged (`SAVE_VERSION` 6: the bit lives in an existing field; a save from before never has it).
- DREAMCAST ADAPTATIONS of `ai_spawn_actor`: (1) the location is drawn among the squad's ROWS (its starting locations up to the squad count), not among all its starting locations, and without OpenCE's used / unused bookkeeping; (2) the pool is bounded: with every runtime row alive (carrier forms and spawned units share the 24) or no persistent record left, no unit is made (one log line), as OpenCE's `encounter_place_actor` can return FALSE; (3) not done: `respawn_actors_left` / `respawn_delay_ticks` (the port has no squad respawn); (4) a spawned unit is not alerted (OpenCE places it in its squad's initial state, as here).

**c40's opening cinematic.** `mission_c40` runs `(if (cinematic_skip_start) (cutscene_insertion))`; `cutscene_insertion` switches to BSP 2, teleports the player to flag 33, plays four scenes (`return`, `handoff`, `chill_woman`, `revelation`), destroys the cutscene bipeds and teleports the player to flag 35. The scenes are camera shots, Chief and Cortana `custom_animation` clips and the monitor's command lists; the monitor is made a FREE actor (`ai_attach_free`, `ai_script.c:3513` -> `actor_create_for_unit` with no encounter), which has no spawn row in the port, so its `ai_command_list_by_unit` is skipped and the three `(sleep_until (= 2 (ai_command_list_status monitor)) 1)` of `return` / `handoff` would wait forever (no timeout: the 3 deadlock risks of the first dry run). The four scenes are `SKIPPED_STATICS` (spec D3b, as a50's `cutscene_rescue`); the frame of `cutscene_insertion` compiles as written, so the player arrives at flag 35 in `c40_c` as after the OpenCE opening. DREAMCAST ADAPTATION: the opening is not shown.

**Not done (skipped and logged, see the census in the test).** Vehicles (c40: Banshee, Ghost, Wraith, Warthog, c_dropship, covenant gun turret; d20: Banshee, banshee_oldplayback, Ghost, c_dropship, turret): every vehicle op and recording is skipped and nothing is baked. d20 `ai_link_activation` (7), `ai_maneuver` (3), `object_set_permutation` (10), `object_pvs_set_camera` (9), `garbage_collect_now` (5), `object_teleport` (15), `custom_animation` (5), `unit_suspended` (4), `object_create_containing` (2) / `_destroy_containing` (3); c40 `ai_prefer_target` (7), `damage_object` (5), `unit_get_health` (2). Dialogue streams and unit vocals (silent). In-level cutscenes of d20 compile as far as the port has their ops (camera, fades, titles).

**RAM floor** (`campaign_floor.py`, built files, not a runtime reading): d20 worst `d20_hangar` **10.87 MiB** (`d20_muster` 10.45, the others 8.4 or less), 0.13 MiB under the 11.0 MiB tripwire of `tests/test_anims_alpha_maps.py` (new `C40` / `D20` classes). The Flood graphs (combat forms, carrier, infection) and the cyborg body make it. HYPOTHESIS until VERBOSE `PEAK RAM` on the console. c40 worst `c40_b` **10.93 MiB** (`c40_a` 10.28, `c40_c` 8.42, the eleven small BSPs 3.4 to 7.6), 0.07 MiB under the tripwire: the two tightest BSPs of the ten maps; a lever if the console disagrees is the Flood graphs (4.5 MiB on `c40_a` / `c40_b`).

**Not proven.** Nothing was booted and the dev image was not built by this work. Every statement is a host result: the dry runs, the package tables, the host save pack, the floor tool and the C harnesses (`tests/campaign_test.c` nonswarm / div pins, `tests/test_carrier_burst.py spawn_actor_rows`).

Tests: `tests/test_campaign_disc2.py` (module contracts, tables, both dry runs, skip census, 0 deadlock risks, new ops compile, `game_won`, built packages, start points, host save fit), `tests/savegame_disc2_test.c`, `tests/test_anims_alpha_maps.py` (`C40`, `D20`), `tests/map_test.c` (alpha, start counts, d20's skipped exterior), `tests/campaign_test.c`, `tests/test_carrier_burst.py`.

## Spawn tables sized at load (disc 2, lead decision A', 2026-10-22: coded, host tested, dev image NOT built, nothing booted)

**Why.** c10 compiles to 1196 spawn rows, d40 947, c20 847, against `CAMPAIGN_MAX_SPAWNS` 768. The rows are real (OpenCE places one unit per starting location up to the squad count, infection forms included: `encounters.c:2158`, `:3128`, `actors.c:2650`). A plain raise to 1216 would have added about 112 KB to every map, a10 included.

**What changed.** `CAMPAIGN_MAX_SPAWNS` is 1216, `GP_MAX_PERSISTENT` 1216 (the largest record pool). Only `campaign_snapshot_t` keeps its per-spawn arrays by value at that size (+5,040 B a copy: 17,192 -> 22,232), so every snapshot copy (`campaign_save` / `campaign_restore`, `checkpoint.script`, `save_t.script`) stays a plain struct copy and nothing about it changed. The heavy per-spawn tables are now heap blocks sized to the campaign's rows (the package's rows plus the runtime rows `campaign_dynamic_enable` adds, rounded up to 32):
- `ai.h ai_state_t.unit` / `.service` (73 B a row): one block of `rows` entries, made by `ai_reset` (which now returns 0 / -1), copied only by `ai_state_copy`, freed by `ai_state_release`. Every index guard in `ai.c` is `s->rows` (was `CAMPAIGN_MAX_SPAWNS`).
- `gameplay.h gameplay_t.persistent` (32 B a row): a pool of `persistent_cap` records. `gameplay_init` keeps the state's pool (emptied) or makes `GP_DEFAULT_PERSISTENT` (768, today's size) when it has none (an Alpha map, the host tests); `gameplay_reserve` sizes it; `gameplay_copy` is the one deep copy, `gameplay_same` the comparison, `gameplay_release` frees it. `pickup_save` stays a fixed array (`GP_MAX_PICKUP_SAVE` 768).
- `level.c`: `campaign_spawn_pos` (12 B a row) and `populate_actors`' candidates and seat marks (9 B a row, were 6.9 KB on the stack) are heap scratch (`spawn_tables_reserve`).

**The copies.** `save_checkpoint` and `restore_checkpoint` call `gameplay_copy` / `ai_state_copy` (no `=` of either state is left in `src/` or `tests/`; `tests/test_spawn_tables.py` greps for one). `campaign_begin_state` sizes the live tables (`gameplay_reserve`, `ai_reset`, `spawn_tables_reserve`) and then copies them into `checkpoint.combat` / `checkpoint.ai`, so the checkpoint owns blocks of the same size from the start and a save or a revert never allocates; an allocation failure there fails the map's start (`campaign_begin_state` returns -1, the level reports it as it reports a missing package). `save_build` takes a private deep copy of `checkpoint.combat` (it suspends the actors of the copy, which writes records) and releases it. `save_apply` keeps `checkpoint.combat`'s pool (`gameplay_init`), fills at most `persistent_cap` records, and `ai_reset`s `checkpoint.ai` at the campaign's rows. A new map releases all four blocks and the scratch before its assets load (`level_campaign` begin_map), so they never sit on the heap through the next map's loads.

**Follow-up (reviewers):** `gameplay_copy` / `ai_state_copy` detect a destination that already shares the source's block (a shallow `=` somewhere) and give it its own block without freeing the source's, so an alias left by a future raw copy cannot corrupt the checkpoint; `campaign_begin_state` reserves the record pool before `gameplay_init` (which keeps it), so no 768-record default is made and freed on the way; `tests/test_spawn_tables.py` scans whole statements of `src/`, `tests/` and `tools/` with each function's declared `gameplay_t` / `ai_state_t` names, and `tests/fail_alloc.h` makes malloc fail on demand to test every failure path (dst unchanged, -1; `ai_reset` -> empty state). `AMOVE_RAM_TRANSIENT`'s save_build term is `save_t` + the larger of its gameplay copy (with pool and keys) and `devices_t`: 253,692 B, under 320 KB.

**Saves.** A file of a map before c10 (map index < `CAMPAIGN_DISC2_MAP`) still holds 768 spawn rows (`savegame.c save_spawn_rows`), byte for byte the v0.3.0 layout (`SAVE_VERSION` 6; `tests/fixtures/save_v6_map0.bin` / `_map4.bin`, written by the v0.3.0 `savegame.c`, pack to the same bytes and load); a disc 2 file holds 1216 (+176 bytes with the 96 encounter words). The compiler keeps a disc 1 package within 768 rows including the 24 runtime rows (`convert_campaign.py DISC1_SPAWNS`).

**RAM** (resident bytes of these tables, live + checkpoint, against the old fixed 768 row layout; `tests/test_spawn_tables.py RamPerMap`): a10, a30, b30 (256 rows) **-100,384 B**; b40 (640) -11,680; d20 (608) -19,072; a50 and c40 (736 rows) **+10,496 B** (the snapshot's +10,080 and the heap scratch that used to be stack outweigh 32 rows of savings; the lead accepted it); c10 (1216 rows) and c20 / d40 are sized by their own rows when their modules exist. `campaign_t` grows by the snapshot's 5,040 B and `landing[]`'s 896 B (both counted above). The stack of `populate_actors` drops by up to 6.9 KB.

**Tests.** `tests/spawn_tables_test.c` (save, mutate, restore, byte compare and no aliasing for both types; sizing, same-size reuse, refused reserve keeps the pool, full pool refuses a unit, release), `tests/test_spawn_tables.py` (the grep, the level wiring, the RAM pins), `tests/test_encounter_cap.py` (new sizeof pins: `ai_state_t` 2,624, `campaign_t` 25,616, `save_t` 62,436, snapshot 22,232), and the existing harnesses moved to the copies (`gameplay_test.c` checkpoint replays, `allegiance_test.c`, `test_carrier_burst.py`, `test_campaign_integration.py`). Not proven: the SH4 build and the console's `PEAK RAM` (lead builds).

## c10, c20 and d40 as compiled campaigns: all ten maps (disc 2 bring-up, 2026-10-22: compiler bring-up, host tested, assets rebuilt, dev image NOT built, nothing booted, NOT complete)

With the spawn tables sized at load (section above), c10 (343 Guilty Spark), c20 (The Library) and d40 (The Maw) compile by the same method as c40 / d20: `campaign_maps/c10.py`, `c20.py`, `d40.py` (PLAYABLE, `STRICT False`, `PRUNE_UNUSED_GLOBALS`, `SILENT_CONVERSATIONS`, `VEHICLES False`, `OPENCE_ZERO_COUNT`). **Every map is now a compiled campaign**: `src/map.c` alpha 0 for all ten, `campaign_bsp_name(5 / 6 / 9, ..)`, `campaign_section_count` 1 for maps 1 .. 9, `no_start_mask` also skips d40's `d40_terrain` (BSP 8: no player start, no switch volume leads to it). The chain is OpenCE's `scenario_paths` order end to end: a10 -> a30 -> a50 -> b30 -> b40 -> c10 -> c20 -> c40 -> d20 -> d40, and the THANK YOU screen shows after d40 (OpenCE rolls the credits past the last level, `main.c main_won_map_private`). The Alpha machinery (`convert_campaign.py --alpha`, `level.c`'s Alpha branch, the menu's ALPHA line) stays in the code; no map uses it (`tests/test_maps.py` builds an Alpha package from c10's sources in a scratch folder to keep it tested).

| | c10 | c20 | d40 |
|---|---|---|---|
| tracks (automatic + dormant woken) | 99 (15 + 83) | 150 (29 + 120) | 136 (16 + 120) |
| spawn rows (+ runtime rows) | 1196 (+20: the table's 1216) | 847 (+24) | 947 (+24) |
| devices | 156 | 357 | 161 |
| skipped nodes | 346 | 58 | 396 |
| waits made only of skipped predicates / deadlock risks | 0 / 0 | 0 / 0 | 0 / 0 |
| `ai_spawn_actor` / `ai_nonswarm_count` compiled | 0 / 0 | 49 / 4 | 12 / 0 |
| `game_won` in | `mission_swamp_b` | `enc7_10` | `endgame_cinematics` |
| worst BSP floor (`campaign_floor.py`) | `c10_interiord` 9.53 MiB | `c20_3` 9.12 | `d40b` 10.37 |

c10's rows are 765 `flood_infection nopop` infection forms, 54 ordinary ones, 214 combat elites, 35 combat humans, 60 grunts, 44 jackals, 19 marines, 4 sentinels and the monitor (a spawn row: OpenCE's encounter places it). c20: 392 infection forms, 175 carriers, 241 combat forms, 35 sentinels, 4 monitors. d40: 610 infection forms, 21 carriers, 158 combat forms, 23 special elites, 58 spec-ops grunts, 8 hunters, 68 sentinels, the monitor; one squad (`enc2_2_cov/squad2`) has no actor type and places nothing, as in OpenCE (`encounter_place_actor :3235`).

**Compiler changes for these maps (shared, nothing for a10 .. b40 changes: their packages compile none of them).**
- `ai_command_list_status` of `(list_get (ai_actors ref) n)` (c20 `monitor1_10` / `_11`, the monitor's encounter: one unit) compiles as the status of the reference's units (`ai.c ai_command_list_status`: the highest), noted in the audit. With one unit it is exact; with more it is not only the nth unit's. It removed c20's two deadlock risks.
- `EMPTY_BSPS` (map module): a BSP the converter never builds (d40's `d40_space`, no surfaces) owns no device; its `.dcb` is not read.
- `SKIP_VALUES` (map module): what a skipped predicate reads at a non-gate call site, instead of the table's 0.

**d40 departures.** (1) The ending (`x70_finale`, and its `happy_easter`) plays in `d40_space`, which is not converted: both are `SKIPPED_STATICS` (spec D3b); `endgame_cinematics` still runs `game_won` after them. (2) [superseded by "d40 HUD timer and game_lost" below: the timer is real now] The escape's HUD timer is not in the port (`show_hud_timer`, `hud_set_timer_time`, `pause_hud_timer`, `hud_get_timer_ticks`: all skipped). `endgame_cinematics` reads `(<= (hud_get_timer_ticks) 0)` to choose the lost ending (`cinematic_time_up` -> `cutscene_lose`) or the finale and `game_won`; with the skip's default 0 the game could never be won, so `SKIP_VALUES` makes the read 1 tick: the timer never runs out. (Since "d40 Warthog" below the escape is driven; the time limit is still missing.) (3) The 155 `effect_new` of the reactor sequence are skipped (no effect at those references).

**Open.** Vehicles on c10 / c20 / d40 (d40's Warthog run, c10's Pelican and dropships), the free-actor monitor's command lists on c10 / c20 / d40 (`ai_attach_free` + `ai_command_list_by_unit`: the monitor stands where he is placed), the HUD timer, in-level cutscenes (camera shots, custom animations), dialogue and unit vocals (silent). **c20 save risk:** with all 357 machines changed, every track asleep and every spawn placed, the VMU save does not fit even with no unit (`save_pack` refuses it, the file is not written; the checkpoint in RAM is unaffected); 250 changed devices fit with 56 units (`tests/test_campaign_disc2.py`). A disc 2 save written by a dev build before the spawn tables (768-row layout) does not load now; no tester has one.

Tests: `tests/test_campaign_disc2.py` (`RealC10Tests`, `RealC20Tests`, `RealD40Tests` with the same checks as c40 / d20), `tests/test_anims_alpha_maps.py` (`C10`, `C20`, `D40`), `tests/map_test.c`, `tests/menu_test.c`, `tests/campaign_test.c`, `tests/test_campaign_integration.py` (the full chain and ten Continue cases), `tests/test_maps.py`, `tests/test_campaign_a30.py`, `tests/test_campaign_b40.py`, `tests/test_placed_dead.py`.

## d40 Warthog (disc 2, 2026-10-22: coded, host tested, d40 vehicle assets built, dev image NOT built, nothing booted)

OpenCE's d40 ends with a drive out through the trench. The scenario places 8 Warthogs (`trench_jeep1` .. `4`, `asspain_1` .. `3`, one unnamed). `campaign_maps/d40.py` now says `VEHICLES = True`, `SIMULATED_VEHICLES = ("warthog",)` and the a30 tag's `SEAT_LABELS` (the b30 method, work item K2): `build_map.py` runs `convert_models --vehicle-lod`, `convert_anims --vehicles`, `export_vehicles` (`vehicles.bin` 28,156 B: 11 types, 20 placements, within `VEHICLE_MAX` 36 and the 12 types; no shared limit changed), `attachments`, `vehicle-audio` and `sfx`; the Warthog is placed, enterable and drivable with the port's Warthog code (docs/VEHICLES.md P-B), and the scripts' 14 `vehicle_test_seat_list` tests compile (`units.c:1686 unit_scripting_vehicle_test_seat_list`; they were skipped, so they passed at once).

**Skipped and logged (every other vehicle class; none silently dropped, `tests/test_campaign_disc2.py D40Warthog`).** The runtime does not simulate the Banshee (`trench_banshee1/2_thread`, `v_trench_banshee_*`), the crashing Pelican (`trench_pelican_thread`, `v_trench_pelican`), the c_dropship and the gun turrets (`enc6_5_6`), so their ops are skipped: `recording_play` x6 (OpenCE `cutscene/recorded_animations.c:634 recorded_animation_play`; one of them plays a unit, not a vehicle), `recording_time` x4 (`:615 recorded_animation_get_time_left`), `recording_kill` x2 (`:599 recorded_animation_kill`), `vehicle_hover` x1 (`units/vehicles.c:371 vehicle_hover`), `ai_go_to_vehicle` x1 (`ai/ai_script.c:2903 ai_scripting_go_to_vehicle`), `ai_vehicle_encounter` x2 (`ai_script.c:3063 ai_scripting_vehicle_encounter`), `unit_set_seat` x1 (`units.c:3639`). Consequence: the trench's Banshees and the falling Pelican are not seen; the scripts that wait on their recordings take the skip's value and go on.

**RAM:** worst BSP `d40b` 10.37 -> **10.38 MiB** with the vehicle assets (`campaign_floor.py`), under the 11.0 MiB tripwire; every other d40 BSP 10.04 or less.

**Not booted (vehicle code is the least booted part of the port).** Nothing of the vehicle path has run on a console for d40 or for b30 (the b30 Pelicans / c_dropships / beach Warthog of K2), a50 (ships, turrets) or a30 beyond the user's earlier sessions: driving on d40's terrain and trench collision, the chase camera there, entering from the d40 placements, the Warthog's RAM / VRAM on `d40_terrain` and `d40b`, and the escape on foot vs by Warthog with no HUD timer. Boot checks: find a Warthog at the trench start, drive the run to `endgame_cinematics` and `game_won`.

## Free actors (disc 2, 2026-10-22: coded, host tested, c10 / d40 packages and anims rebuilt, dev image NOT built, nothing booted)

OpenCE `ai/ai_script.c:3513 ai_scripting_attach_free(unit, variant)` makes an actor for a unit that is in NO encounter (`actor_create_for_unit(..., NONE, NONE, ...)`), and the scripts then drive it with `ai_command_list_by_unit`, `object_teleport` and `object_destroy(_containing)`. c10 does it for Jenkins' infection forms (`the_horror`), the cinematic marines and the monitor; d40 for the engine and bridge sentinels (`engine_sentinels_*`, `sentinels_enter_*`), the hangar Flood that pursue the player (`flood_pursuit`), the launch Flood (`launch_1`), the monitor and an easter egg (`food_nipple_test`). These bipeds were never made in the port: their `object_create_anew_containing` matched bipeds (not creatable) and the rest was skipped.

**Port (map modules opt in with `FREE_ACTORS`: c10 and d40; no other package changes).** The compiler makes each biped named by an `ai_attach_free` a named spawn row (`CAMP_AI_NAMED`, as `NAMED_BIPEDS`) in encounter FREE = the scenario's encounter count (c10 39, d40 56; below `CAMPAIGN_MAX_ENCOUNTERS` 96), squad 0: no scenario encounter, squad or platoon reference matches it, so `ai_living_count` and the other encounter counts never count it, as in OpenCE. Its model and kind are the biped's OWN unit (the placement's biped palette type: `actor_create_for_unit` keeps the unit), its variant is the call's. Its BSP is the one holding its placement, else the one holding the first flag a script teleports it to (c10's infection forms are stored outside every BSP). `object_create(_anew)(_containing)` of it is the `CAMP_SPAWN` of its row; `ai_attach_free` is a note; `ai_command_list_by_unit` takes the existing named path; `object_teleport` of it is `CAMP_AI` op 28 `AI_OP_TELEPORT` (`ai.c ai_teleport`: the row, the resident actor and the record go exactly to the flag, position and facing; a biped that does not exist is not moved, as `hs_object_teleport` of NONE); `object_destroy_containing` (only on these maps) deletes a named biped's row (`ACTOR_DESTROY`, no death, no body) and destroys any other match as `object_destroy`. c10 13 rows (1196 -> 1209), 22 teleports; d40 35 rows (947 -> 982), 11 teleports.

**DREAMCAST ADAPTATIONS / differences.** (1) A teleport moves the spawn row itself, which a checkpoint revert does not undo (the row's start position is package data); the scripts that teleport a free actor create it first, so a revert to before the create brings no stale unit. (2) The free actor has no squad: no squad delay, no firing positions of an encounter, no maneuver; it fights by `gameplay.c`'s kind rules and walks its command lists. (3) The cutscene bipeds of c10 (`pelican`, `cutscene_extraction`: Johnson, Mendoza, Bisenti, the monitor) now exist while those scenes run and are deleted by the scripts' own `object_destroy(_containing)`; their recordings and seats are still skipped, so they stand where they are made. RAM: c10 worst BSP 9.54 MiB, d40b 10.38 (unchanged).

Tests: `tests/test_campaign_disc2.py FreeActors` (only c10 / d40, rows, teleports, encounter FREE, no `ai_attach_free` / `ai_command_list_by_unit` skip left), `tests/spawn_tables_test.c teleport_free_actor`, `tests/campaign_test.c` (the teleport flag must exist), the c10 / d40 census classes.

## d40 HUD timer and game_lost (disc 2, 2026-10-22: coded, host tested, d40 package rebuilt, dev image NOT built, nothing booted)

d40's escape has OpenCE's time limit again (the earlier `SKIP_VALUES` stand-in that made the timer never run out is removed in the same change).

**OpenCE (interface/hud_messaging.c).** The timer is `hud_timer_data_definition` (:338: reference_time, ticks, flash_cutoff, position, corner, paused, enabled), zeroed for a new map (:585). `hud_set_timer_time m s` (:696) sets ticks = 30 * (60 m + s), unpaused, shown, reference = now; `hud_set_timer_warning_time` (:715) the flash cutoff; `hud_set_timer_position x y corner` (:723); `show_hud_timer` (:736); `pause_hud_timer` (:784) folds the time that passed into the ticks; `hud_get_timer_ticks` (:808) is 0 when not shown, NONE once out, the ticks when paused, else ticks + reference - now. `hud_render_timer` (:837-944, called by `interface.c:384 interface_draw_fullscreen_overlays`, so it shows whether the HUD does or not) draws mm, ss, hundredths (two digits each, leading zeros, scale 2) and WRITES the state: below the cutoff it flashes and rebases the ticks on the cutoff; at zero it sets ticks NONE and draws in `time_up_color`. `game_lost` (hs.c:10273 `main_lost_map`) reverts to the last checkpoint 92 game ticks later (main.c:2169 `main_lost_map_private`), the same clock as a death.

**d40's use.** `diff_control` puts the escape's minutes and seconds in globals by difficulty; the run sets `hud_set_timer_time` from them, a warning time, `hud_set_timer_position 0 0 3` (bottom right), shows and pauses / resumes the timer around its scenes; `endgame_cinematics` reads `(<= (hud_get_timer_ticks) 0)`: time left -> the finale (`x70_finale`, skipped: not converted) and `game_won`; out -> `cinematic_time_up` -> `cutscene_lose` -> `game_lost` -> **the game reverts to the last checkpoint** (no other game over).

**Port.** The state is six fields at the end of `campaign_snapshot_t` (16 B; a revert brings the time back, as OpenCE's game state does). `CAMP_HUD_TIMER` (aux `CAMP_TIMER_SET / WARNING / POSITION / SHOW / PAUSE`; minutes and seconds go through two scratch globals, `TIMER_TEMP` 122/123, as `CAMP_SHAKE` does) is applied by `campaign_ack`; `CAMP_P_HUD_TIMER` reads it (`campaign_hud_timer_ticks`); `campaign_hud_timer_frame` is the state `hud_render_timer` writes, run by the level once a frame while the timer is shown, then `hud_game_timer` -> `hud_layout.c hud_timer_render` draws it with the HUD digits bitmap the ammo counters already use (no new texture, no VRAM: nothing to add to the TEX / UPFAIL rows). `CAMP_LOST` (compiled only where the map module sets `GAME_LOST`: d40; a50's `game_lost` stays skipped) starts the same 92-tick death clock; the frame loop reverts on it (`map_lost`, cleared by `player_death_reset`). **Saves:** the timer is written only for a disc 2 map (map index >= 5, +16 bytes); a10 .. b40 files are unchanged (the v0.3.0 fixtures pack to the same bytes). Floors unchanged (no asset).

**Not proven.** The timer's on-screen position (bottom right, two pixel digits at scale 2) and colours were not seen; the revert after `cutscene_lose` was not run on a console. Tests: `tests/campaign_test.c test_hud_timer` (set, pause / resume, warning and the cutoff rebase, time up, position pin, hide), `tests/hud_test.c test_timer` (digits, order, colours, scale, corners), `tests/savegame_compat_test.c` (disc 2 round trip, disc 1 bytes), `tests/test_campaign_disc2.py` (d40 census: the timer ops and `game_lost` compile).

## Credits (2026-10-22: coded, host tested, d40 credits music built, dev image NOT built, nothing booted)

The THANK YOU screen is gone. OpenCE past the last level: `main.c:1923 main_roll_credits` (from `main_won_map_private`) loads the main menu and plays `bink/credits.bik` through `attract_mode.c:222 game_end_credits_start` (skippable, `bink_playback_start` flags 0x2e), then the main menu is back. Here `level.c campaign_credits` (d40 won, no next map) stops the campaign sound streams, runs `credits_roll` (`src/credits_play.c`) and returns to the title as before.

**Dreamcast adaptation (the user's ruling 2026-10-22: no full-motion video, disc space):** the movie is drawn in engine, not played. `src/credits_text.c` holds the port's own credits first (the names the user gave), then the movie's text transcribed from its frames (order, spelling, the "Addtional Voices:" typo; the Bink copyright line left out). `src/credits.c` (host tested, SH4ZAM math) times it as the movie, measured from its frames: 640 x 360 band between black bars (y 60 .. 420), text at x 79, 21.5 px a line, first line in at 2.55 s, last out at 151 s (40.9 px/s with the port's 24 lines; the movie alone is 37.5), stars 157 s, white flash 165 s, Bungie logo 167 s, end 175 s. `credits_play.c` draws untextured PVR polygons (the ring emblem, streak, left rule, starfield, blue star, flash, logo backdrop) and the resident HUD font (no new VRAM). Departures from the movie: the background art, the stars and the Bungie logo are drawn approximations, not the movie's pictures. The music is the movie's own audio track: `tools/assets/export_credits_audio.py` (build_map step `credits-audio`, d40 only) writes `assets_build/d40/audio/credits.dcm` (DCM1 like the title music, 22.05 kHz stereo, 15.4 MB, 175.1 s), staged to the ROOT of every disc (`build_map.stage_credits`, so the menu's CREDITS item has its music on disc 1 too; disc 1 +15.4 MB, nothing in d40/audio); a missing file plays silent. Tests: `tests/test_credits.py` (+ `tests/credits_test.c`); `tests/test_campaign_integration.py` counts the credits call where it counted the thanks screen.

**Picture carousel behind the roll (2026-10-22, the user's request: "a carousel of any art from the ISO that goes from the beginning to the end of the story"):** two departures are stacked here, both on request and neither in OpenCE. (1) The roll is drawn in engine, not played (above). (2) Behind the text the engine shows real pictures from the user's own disc instead of the drawn emblem and streak, in story order, about 7.5 s each with a 1.5 s crossfade and a slow push in. OpenCE shows no stills there: `attract_mode.c:222 game_end_credits_start` plays `bink/credits.bik` (flags 0x2e, any button stops it) and that movie is its own picture. Kept from OpenCE and the earlier port: the text and its order, the timeline (text 2.55 .. 151 s, stars 157 s, flash 165 s, logo 167 s, end 175 s), the music, the skip keys. There is no concept art or character sheet on the Xbox disc (the survey found only UV atlases, HUD and widgets), so the carousel is what the disc has: the a10 loading picture (above its baked LOADING caption), Bink stills of the attract movies (`attract3` at 6 / 10 / 14 s, `attract2` at 4 / 8 / 124 s), the ten mission screenshots of `ui.map` `ui\shell\bitmaps\sp_levels` (140 x 114 texels: enlarged 3.2x, soft, over a blurred copy of themselves with grain and a vignette), the planets Threshold and Basis over stars, the galaxy strip. Left out on purpose: the a10 `blastoff1` Earth photograph (rights unclear), HUD, widgets, multiplayer pictures, character renders, UV atlases, Halo 2.

`tools/assets/build_credits_art.py` (build_map step `credits-art`, d40 only, like `credits-audio`) reads the disc (`HALO_XISO`, FFmpeg for the stills) and writes `assets_build/d40/credits_art.pak` (never committed), staged to the ROOT of every disc by `build_map.stage_credits` and sorted after the maps (`disc_sort.ROOT_STREAMS`). Format (`src/credits_art.h`): `DCCA` header, a 32 byte row per picture, then 512 x 512 RGB565 PowerVR textures (the 640 x 480 picture squeezed into the square, the quad un-squeezes it, like the intro movie's frames): VQ (2 KB codebook + 64 KB indices) where its own error against the source is at least 33 dB, raw twiddled (512 KB) for the smooth skies and wherever VQ bands (the build prints the choice and writes a decoded preview and contact sheet: what the Dreamcast shows). Twenty pictures, about 2.6 MB. `src/credits_art.c` validates the head and decodes (host tests: `tests/credits_art_test.c`, `tests/test_credits_art.py`, the Python and C decoders agree texel for texel); a missing or damaged pack leaves the drawn background. The draw (resident textures, loading between music refills) is the next piece.

## Baked cutscene scenes on any map (2026-10-22: coded, host tested, SH4 compiled, dev image NOT built, nothing booted)

The baked in-engine scenes (`build_cinematics.py` -> `campaign/cinematics.bin`, `src/cinematic.c`, `level.c play_campaign_scene`) were a10's three movies only. Now every campaign map module may declare its own table, so d40's x70 ending and a30's bridge cutscene use the same mechanism:

* `campaign_maps/<map>.py` `CINEMATIC_SCENES = ((scene name, static script, options), ...)`, read through `campaign_maps.cinematic_scenes(module)` (a module with only `MOVIES` reads as name = script, skippable). The row's index is the scene number: the campaign `movie` event's argument and the DCCI scene. Options: `bsp` (the first camera's BSP when no `switch_bsp` precedes it), `skippable` (OpenCE wraps the scene in `cinematic_skip_start`), `difficulty` (the `game_difficulty_get_real` values the scene is compiled for and played on: several scenes of one script, d40 `x70_finale` and its Legendary branch), `tail` + `player_camera` (only the statements after that call, shot from the unit camera at that flag: a10's x20 handover).
* a10: `x10`, `x20`, `x30` keep scene ids 0 / 1 / 2 and their bytes; `x20_handover` is scene 3 (dc-halo-01, CUTSCENE_CENSUS C2).
* Compiler (`convert_campaign.py`): `(if (cinematic_skip_start) (script))` and any static call of a scene's script (`inline_static`) become the scene's `movie` event; a scene with `difficulty` is guarded by a branch on the difficulty predicate. A `tail` scene is never substituted (its script emits the event itself).
* `build_cinematics.py --map <map>`: the map's tags, audio manifest (`assets_build/<map>/audio/audio_manifest.json`; a10 keeps `assets_build/audio/`), animation catalog and vehicle baker; `game_difficulty_get_real` folds to the row's difficulty (else 1, the normal branch as before). The cutscene editor profile and the imported actor library stay a10's.
* DCCI v1 is unchanged except: header word 2 is the scene count (1 .. 8, `CINEMATIC_MAX_SCENES`), a scene's bsp word holds the BSP index of the map's own list in its low byte and `CINEMATIC_SCENE_LOCKED` (0x100) for a scene OpenCE does not let the player skip (START does nothing there; a10's movies are 0, so their scene words are unchanged).
* Runtime: `cinematic.c` keeps up to 8 scenes, `cinematic_scene_skippable()`; `level.c` names the scene's BSP with `map_bsp_name` (was a10's fixed list), and a10's own rules (the chapter titles, the x10 flyby on the observer, the pistol after x20) are gated on `MAP_A10`. `map_has_cinematics` still answers a10 only until a map's `cinematics.bin` is built and staged.
* Readers of `cinematics.bin` (`build_a10.cinematic_dependencies`, `cutscene_profiles.read_cinematics`, `mapeditor/formats.parse_dcci`) accept 1 .. 8 scenes and mask the flags off the bsp word. The editor still lists a10's three movies (`formats.EDITOR_SCENES`).
* Tests: `tests/test_cinematic.py` (`test_scene_tables_agree`, header-driven offsets), `tests/test_cinematic_vehicles.py`, `tests/test_cutscene_handover.py`, the mapeditor suites.

## d40's x70 ending (2026-10-22: coded, host tested, SH4 compiled, d40 assets rebuilt, dev image NOT built, nothing booted)

OpenCE: `endgame_cinematics` (dormant, d40) -> `cinematic_finale` -> `x70_finale`, then `game_won` (and past the last level `main_roll_credits`, section "Credits"). `x70_finale` plays `hangar_1` .. `hangar_3` in d40h (BSP 7); then by `game_difficulty_get_real`: easy .. heroic `launch_1` / `launch_2` in d40_terrain (8), legendary `happy_easter` there instead; then `int_1` .. `int_4` / `space_1` .. `space_3` in d40_space (9) and "cue credits". No `cinematic_skip_start` surrounds it: OpenCE does not let the player skip it.

* `campaign_maps/d40.py` `CINEMATIC_SCENES = (("x70", "x70_finale", {"difficulty": (0, 1, 2)}), ("x70_legendary", "x70_finale", {"difficulty": (3,)}))`: the call compiles to the movie of the player's difficulty (section "Baked cutscene scenes on any map"); both scenes are locked (START does nothing). `CINEMATIC_WAKE_INLINE`: the hangar fires and tanks, `flood_chase`, the launch pyrotechnics, `x80_elite_speech`, `helmet`. `SKIPPED_STATICS` is empty (x70_finale and happy_easter were skipped before).
* Baked (`build_map.py` step `cinematics` = `build_cinematics.py --map d40`): x70 576 events, 59 cameras, 166.7 s, peak 41 actors; x70_legendary 425 events, 63 cameras, 167.2 s. The Longsword and the other sets move by their scenery animations (`scenery_animation_start(_at_frame)`, OpenCE scenery.c:215), the Chief's hangar run is his recording (cyborg_unarmed has `alert unarmed idle` only: the walk simulator's alert fallback), the marching and running Flood (`ai_attach_free` actors) walk their command lists (55 / 40 walks: each "go to" is forward throttle at the unit's own move clip; Flood humans have no unarmed walk and use their pistol walk: an approximation). cinematic_anims.pak 0.77 MB, paths 228 KB.
* d40_space has no surfaces: `convert_bsp.py convert_set` writes a DCBS with its one cluster (sky 4, the x10 space sky model) and nothing to draw or walk; `level.c load_assets` lets a cluster with no chunk span the world so its sky is drawn; `src/map.c` d40 lists 10 BSPs, `no_start_mask` bit 9. `convert_placements.py` leaves such a set out of leaf membership (its empty collision tree held every point and moved 28 rows out of d40_terrain / d40e).
* `map_has_cinematics(9)`; a map other than a10 loads `cinematics.bin` at the movie and frees it after (d40's ~270 KB stay out of the gameplay RAM); `build_map.py stage_map` copies cinematics.bin, cinematic_paths.bin, cinematic_vpaths.bin, cinematic_anims.pak.
* Gaps: silent (d40 has no dialogue / music stream yet: the sound session's disc 2 work; the scene's timing already uses the source lengths); the screen filters (`cinematic_screen_effect_*`, session b1); no AI on the command-list walkers (no pathfinding, the set radius not honoured); the vehicle recordings are not baked for d40 (the baker's cutscene vehicle list is a10's); `rasterizer_model_ambient_reflection_tint`, `sound_class_set_gain`, `device_set_power` in the scene not played.
* Tests: `tests/test_campaign_disc2.py` (`test_the_ending_is_two_baked_scenes`, the skip census without x70_finale), `tests/map_test.c` (d40 has cinematics, BSP 9 d40_space).
* Fidelity tables (every statement with its tick, OpenCE location, port rows and status, the sounds, the actors' level of detail, a boot checklist): [cutscenes/d40_x70.md](cutscenes/d40_x70.md), [cutscenes/d40_x70_legendary.md](cutscenes/d40_x70_legendary.md), generated by `tools/assets/cinematic_table.py --map d40`; the credits: [cutscenes/credits.md](cutscenes/credits.md).

## Squads per difficulty (2026-10-22: coded, host tested, SH4 compiled, all ten packages rebuilt, dev image NOT built, nothing booted)

OpenCE `ai/encounters.c:2205 encounter_create` places, per squad, `min_count` actors on easy and normal (the tag's "normal diff count"), `(min_count + max_count) / 2` on hard (heroic) and `max_count` on impossible (legendary, "insane diff count"), one `encounter_place_actor` each, at a starting location (`:1552 encounter_get_actor_starting_location`: a random unused one, the set refilled when all are used). The port placed `max(normal, insane)` actors capped at the location count on every difficulty (a 0/0 squad got every location on a10, a50, b30): too many on easy / normal on most maps, too few where a squad needs more actors than it has locations (c40's infection forms).

Now `convert_campaign.py squad_difficulty_counts` gives the four counts; a squad has one row per actor of its largest count, row k at location k mod the location count, and spawn flags bits 3..6 (`CAMPAIGN_SPAWN_SKIP_SHIFT` + d) mark the rows difficulty d does not place; `campaign.c` skips such a row on CAMP_SPAWN exactly like an editor-disabled one (never placed, never counted). DEPARTURE: the locations in order, not OpenCE's random pick (no random number parity), accepted by the lead.

Actors placed (squad rows; the named bipeds of FREE_ACTORS / work item E are apart). Before: the old rule, the same on every difficulty. Now = OpenCE (tests/test_squad_counts.py compares every map with OpenCE's rule over its inventory and pins the totals):

| map | before (all) | easy / normal | heroic | legendary |
| --- | ---: | ---: | ---: | ---: |
| a10 | 233 | 210 | 193 | 213 |
| a30 | 228 | 200 | 174 | 188 |
| a50 | 689 | 467 | 457 | 462 |
| b30 | 235 | 178 | 182 | 219 |
| b40 | 628 | 523 | 553 | 625 |
| c10 | 1196 | 1125 | 1082 | 1077 |
| c20 | 847 | 615 | 705 | 843 |
| c40 | 686 | 669 | 691 | 770 |
| d20 | 581 | 484 | 528 | 606 |
| d40 | 947 | 795 | 855 | 950 |

The game feels easier on easy / normal than in the last builds (a10 210 actors instead of 233) and matches Halo CE on every difficulty.

* Rows per package (largest count): a10 233, a30 230, a50 498, b30 230, b40 630, c10 1249, c20 854, c40 781, d20 607, d40 991 (named rows included). `CAMPAIGN_MAX_SPAWNS` 1216 -> 1280 (c10 1249 + up to 24 runtime rows): the campaign snapshot 22,248 -> 22,968 B (`campaign.c` size check), `GP_MAX_PERSISTENT` 1280. The heap spawn tables per map against the old fixed layout (tests/test_spawn_tables.py): c10 +134.4 KB, d40 +76.7 KB, c20 +47.8 KB, c40 +33.3 KB (was +10.3), a50 -38.8 KB (was +10.3), a10 / a30 / b30 -96.6 KB, b40 / d20 -10.0 KB. Asset floors (campaign_floor.py) stay under the 11.0 MiB tripwire: worst c40_b 10.98, d20_hangar 10.91 MiB.
* Saves: the save header holds the package_id (the .dccp hash), which every package rebuild changes, and `level.c save_apply` refuses a save of another package before it applies anything. A CONTINUE of such a save (every v0.3.0 save of a10 .. b40) now begins the saved map at the saved difficulty with the loading-screen notice "SAVE FROM ANOTHER VERSION: THE LEVEL STARTS FROM ITS BEGINNING" (it used to stop with "The saved game belongs to another version"). The save format is unchanged for disc 1 (768 rows). A disc 2 save (1216 -> 1280 rows) of an earlier dev image either fails to read ("The saved game cannot be read", back to the title) or reads and is refused by its package_id (the level starts anew): never applied. No tester has one. Tests: tests/test_save_package_change.py (the v0.3.0 fixtures are not today's packages, save_apply checks first), tests/test_campaign_integration.py (the fresh start).

## c40's opening cinematic (2026-10-22: coded, host tested, SH4 compiled, c40 package and cinematics rebuilt, dev image NOT built, nothing booted)

OpenCE: `mission_c40` runs `(if (cinematic_skip_start) (cutscene_insertion))` then `(cinematic_skip_stop)`; cutscene_insertion frames the four scenes `return`, `handoff`, `chill_woman`, `revelation` (88 camera shots, the Chief's, Cortana's and Keyes' custom animations, the Monitor, an `ai_attach_free` actor flying its command lists while the scripts wait on `ai_command_list_status`). The port skipped the four scenes (the waits had no timeout) and the player arrived at flag 35 with no cutscene.

* `campaign_maps/c40.py`: `CINEMATIC_SCENES = (("insertion", "cutscene_insertion", {"bsp": 2, "skippable": True, "vm": ("switch_bsp", "object_teleport", "sleep", "fade_in"), "movie_at": "cinematic_start"}),)`, `SKIPPABLE_BODIES = ("cutscene_insertion",)`, `CINEMATIC_WAKE_INLINE` (the music cue, chief_puzzled, animation_fix_1, chip_insert), `SKIPPED_STATICS` empty. The campaign compiles the skip window (CAMP_CAMERA_SKIP, the save, the revert test), the VM runs the frame's BSP switch, the players' teleports to flags 33 and then 35 / 36, the sleep and the fade-in around the movie of scene 0.
* `build_cinematics.py`: `command_list_fly` bakes a flying biped's command list (the Monitor: bipd flags bit `_biped_flying_bit`, units/biped_definitions.h:27) with OpenCE's flying biped physics (units/bipeds.c:3889: desired velocity `flying_velocity` x throttle / 30 per tick along the facing; :2390: the velocity changes by at most `flying_acceleration` / 30 per tick, `flying_deceleration` while braking) into cinematic_vpaths.bin (the flight has height); `ai_command_list_status` answers 2 once a unit's baked walk or flight is over, so the scripts' waits end where they would. Scene: 395 rows, 88 camera keys, 228.7 s, 9 flights, 19.0 KB + 17.6 KB of biped paths + 11.6 KB of flights + 0.74 MB anims on disc 2.
* `level.c`: START in a skippable scene inside an open skip window (the save written) reverts to that save through the death revert (status 5), as OpenCE `main_skip_cinematic` (player_control.c:1804, main.c:2013): the script resumes with `game_reverted` true, so cutscene_insertion's statements after the scene do not run either (a10's movies open no window and go on as before). `map_has_cinematics(7)`.
* Departures and gaps (docs/cutscenes/c40_insertion.md, 522 statements: 446 CONFIRMED, 26 DEPARTURE, 6 HYPOTHESIS, 44 MISSING): the Monitor's flights without the AI's throttle easing; its 11 look-only command lists (the eye turning to the Chief, Cortana, the core) not baked; the screen filters (b1), `unit_set_emotion`, `sound_class_set_gain`, the ambient tint, `unit_custom_animation_at_frame`, `device_set_position_immediate` not played; the scene is silent until c40 has its dialogue stream (4d).

## d20's four cutscenes (2026-10-22: coded, host tested, d20 package and cinematics rebuilt, dev image NOT built, nothing booted)

OpenCE d20 runs four in-level cutscenes, each a static with `cinematic_start` inside, none wrapped in `cinematic_skip_start` (so none can be skipped, in OpenCE nor here): `cutscene_insertion` (through cinematic_intro from mission), `cutscene_lift` (cinematic_lift from enc3_8), `cutscene_fall` (cinematic_drop from section1) and `cutscene_captain` (cinematic_captain from enc6_3, Keyes). The port ran their cameras in the level with the actors' custom animations, attaches and recordings skipped.

* `campaign_maps/d20.py` `CINEMATIC_SCENES` insertion / captain / lift / fall, each with option `vm` = `D20_SCENE_VM` (the BSP switch, the players' teleports, the woken scripts, the objects created or destroyed, the globals set, the saves, the AI placed or erased: what the gameplay after the scene keeps) and `movie_at` cinematic_start; locked (CINEMATIC_SCENE_LOCKED). `map_has_cinematics(8)`.
* Baked: insertion 55 rows 49.5 s, captain 57 rows 42.8 s, lift 24 rows 7.5 s, fall 29 rows 6.0 s; cinematics.bin 8.0 KB, biped paths 5.1 KB, anims 0.18 MB.
* Tables: docs/cutscenes/d20_insertion.md (79 CONFIRMED, 15 DEPARTURE, 18 MISSING: class gains, the ambient tint, PVS), d20_captain.md (77 / 3 / 1 HYPOTHESIS / 2 MISSING: Keyes' object_set_permutation, DISC2_GAPS rank 5, and the effect on a marker until dc-halo-01's effect_new_on_object_marker lands), d20_lift.md (36 / 2 / 9 MISSING: the screen filters, b1), d20_fall.md (41 / 2, nothing missing). Silent until d20 has its dialogue stream (4d).

## c10's x50 and extraction cutscenes, the first person camera (2026-10-22: coded, host tested, KOS compiled, data NOT rebuilt after the assets_build loss, dev image NOT built, nothing booted)

OpenCE c10 runs two skippable cinematics: `mission_control` `(if (cinematic_skip_start) (x50))` (Jenkins' helmet recording: setup, intro, pelican, door, check, lab, final; 37 shots, 308.8 s) and `mission_swamp_b` `(if (cinematic_skip_start) (cutscene_extraction))` (33.6 s). The port ran their cameras in the level with every actor animation, attach and recording skipped.

* `campaign_maps/c10.py`: `SKIPPABLE_BODIES` x50 and cutscene_extraction (the skip window, the save, the revert test: START reverts to that save as OpenCE main_skip_cinematic); `CINEMATIC_SCENES` x50 (bsp 2) and extraction (bsp 5), `movie_at` cinematic_start, option `vm` (x50: set, device_set_position, object_destroy, object_create_anew_containing, switch_bsp, object_teleport, wake; extraction: wake, switch_bsp, object_teleport, device_set_position). `map_has_cinematics(5)`.
* **First person camera, op 35 FIRST_PERSON** (hs camera_set_first_person; OpenCE camera_scripting.c:225 / :488, first_person_camera.c:159 first_person_camera_for_unit_and_vector, units.c:7377 unit_get_camera_position, render_objects.c:488). The camera sits at the unit's camera position: standing, the origin raised by the biped's standing camera height (bipeds.c:995 biped_get_sight_position, 0.45 wu for the marine); seated, the parent seat's camera marker (`camera P-riderLM` on the Pelican), node -1 the vehicle origin when the seat names none. It looks along the unit's aiming vector, up from forward (in the vehicle's frame when seated), 70 degrees. The unit and what it carries are not drawn. The next camera_set ends it. `build_cinematics.py` bakes the aiming vector of the unit's live recording as a look track (a DCVP path in cinematic_vpaths.bin, origin zero): `recorded_animations.c:333` unit_control sets the desired aiming vector; units.c:5869 turns the aiming vector toward it with `angular_accelerate_to_position` (real_math.c) at the unit's aiming velocity / acceleration maximum (x casual aiming modifier at casual speed). HYPOTHESIS: a unit whose animation has an aiming screen runs `unit_euler_aiming_update` (:5848) in OpenCE, the same limits per yaw / pitch, its screen bounds not clipped here. `src/cinematic.c` hands the frame `fp_object`, `fp_height`, `fp_marker`, `fp_node`, `fp_seated`, `fp_forward`; `level.c cinematic_first_person` resolves the eye on the posed actor (`cinematic_actor_marker`, shared with effect_new_on_object_marker).
* **unit_enter_vehicle** (units.c:4799 -> unit_enter_seat, at once): baked as vehicle_load_magic is (ATTACH to the seat marker, the seat's idle clip). A seated biped no longer walks: the later segments of a walk baked before the seat are dropped, and a recording on a seated unit turns its aim only. The marine graph has seat idles for P-riderLF / LM / RF only; Johnson, Mendoza and Bisenti (RB, LB, RM) sit on their markers in the stand idle (DEPARTURE, not verified against OpenCE's fallback).
* Long recordings (the marines walk up to 117 s) are cut into consecutive DCRP paths of at most 1024 ticks within 31 wu (`simulate_recording` segments). `objects_attach` uses objects.c:1979's absent marker rule (node 0) in every scene. The vehicle baker takes every vehicle of a map's palette with physics (the Pelican); a10 keeps its own list, its bake byte for byte.
* a10's compiled scenes (events, paths, vpaths) are unchanged by these rules (compared in memory against the tools without them).
* Tables (generated before the data loss): docs/cutscenes/c10_x50.md (521 CONFIRMED, 22 DEPARTURE, 33 HYPOTHESIS, 118 MISSING: class gains 72, screen effects 16 (b1), titles 5, look-only command lists 9, unit_custom_animation_at_frame 5, object_cannot_take_damage 3, vehicle_hover, ai_* 3, wake 3), c10_extraction.md (74 / 4 / 1 MISSING). Silent until c10 has its dialogue stream (4d).

Boot checks: c10 start -> the x50 scene plays (Pelican ride seen from Jenkins' helmet: the camera inside the cabin, rocking with the Pelican, turning as Jenkins looks), START skips to the swamp; the door / check / lab shots from Jenkins' eyes at head height, his body never in view; the extraction at the end of the swamp, skippable.

## CAMPAIGN_VERSION 7: spawn rows without the waypoint block (Fix B, 2026-10-22)

A spawn row carried 8 x 3 waypoint floats (96 of its 156 bytes) that nearly no row uses (c40: 23 of 781 rows, 44 points) and that only an Alpha map without
ai.bin reads (level.c gameplay_set_waypoints; with ai.bin the command list walks them). Version 7 drops the block: `campaign_spawn_t` is 60 bytes, `waypoint_first`
/ `waypoint_count` (u16) index a table of points after the groups (header `reserved[1]` = its point count; `campaign_t.waypoints`). The converter still builds the
156-byte `SPAWN_ROW` and packs it (`convert_campaign.pack_package`); `read_package` gives v7 rows back as those tuples, so the editor and every Python reader are
unchanged. The loader checks every row's range (count <= 8, inside the table) and every point (finite); `campaign_dynamic_enable` moves the table with the spare rows.
Storage only: no OpenCE behaviour changes. The save file holds per spawn state, not rows (unchanged); every package's id changes, so an older save starts its level
anew with the existing notice. A version 6 package is refused ("Campaign header invalid"): all ten packages are rebuilt together.

| map | .dccp v6 | .dccp v7 | saved | rows | rows with waypoints | points |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| a10 | 162,392 | 140,072 | 22,320 | 233 | 4 | 4 |
| a30 | 134,128 | 112,048 | 22,080 | 230 | 0 | 0 |
| a50 | 231,404 | 184,172 | 47,232 | 498 | 13 | 48 |
| b30 | 96,796 | 74,716 | 22,080 | 230 | 0 | 0 |
| b40 | 200,248 | 140,560 | 59,688 | 630 | 12 | 66 |
| c10 | 294,632 | 176,096 | 118,536 | 1249 | 49 | 114 |
| c20 | 255,280 | 174,220 | 81,060 | 854 | 25 | 77 |
| c40 | 189,048 | 114,600 | 74,448 | 781 | 23 | 44 |
| d20 | 174,588 | 116,676 | 57,912 | 607 | 17 | 30 |
| d40 | 290,388 | 195,828 | 94,560 | 991 | 32 | 48 |

The package is heap resident in play, so each map's floor (tools/assets/campaign_floor.py) falls by the same bytes: worst BSPs c40_b 10.999 -> 10.928 MiB (room for
the full 32.5 KB bodymesh under the 11.0 MiB tripwire), d20_hangar 10.979 -> 10.923, b40_a 10.812 -> 10.755, d40b 10.593 -> 10.503. A map with spare spawn rows
(a carrier and a form) also saves 96 bytes on each of its 24 runtime rows.

