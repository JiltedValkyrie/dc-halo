# Vehicles and the a30 (Halo) campaign: OpenCE behaviour on the Dreamcast (spec)

Status: **plan, not coded** (2026-10-17; revised after a critic review against OpenCE, see the Review log at the end). Build to `out/halo-dce-dev.cdi` only. Never promote, never boot the emulator (user does).
Roadmap rows: M9 (generic compiler), M10-11 (vehicles), M14-16 (vehicle AI, recordings, dropships), M17 (a30 first)
in [../../ROADMAP.md](../../ROADMAP.md) and [../FULL_GAME_PLAN.md](../FULL_GAME_PLAN.md).

User request (verbatim): "wire up the the other missions now for gameplay starting with Halo, which means will need vehicles.
Vehicles in gameplay cannot be cards so use very low LOD like Halo-64 do."

Scope order, fixed by the user's request and dependency:

* **(A)** a30 buildable and playable in campaign mode through the generic compiler. For Alpha maps unsupported ops are skipped
  and logged, never silently dropped.
* **(B)** Warthog driver core: physics, seats, camera, input, mesh drawing at very low LOD.
* **(C)** The rest of what a30 places: Pelican, c_dropship, Banshee, lifepod_entry.

Files are edited concurrently (`src/level.c`, `src/gameplay.c`, `tools/assets/convert_models.py`, `convert_campaign.py` are dirty).
Anchor every edit on function names and quoted strings, never line numbers. Line numbers quoted below are OpenCE ones as read on
2026-10-17 and are hints only.

Evidence tags: **CONFIRMED** = read in OpenCE source or dumped from a tag. **HYPOTHESIS** = inference, must be tested before it is
stated as behaviour. **MISSING** = not read; a phase must read it before coding.

## Context (verified in the repo)

* The port has no vehicle code at all. `src/level.c load_models` has `if(campaign_mode && (r[28]==1 || r[28]==2)) continue;`, so `.pl`
  vehicle rows (kind 2) are never turned into placements in any campaign or Alpha map. `src/ai.c` skips `AI_ATOM_VEHICLE`.
  `convert_campaign.py` accepts `unit_enter_vehicle`, `unit_exit_vehicle`, `unit_open`, `unit_close`, `object_beautify` as logged no-ops
  and omits `vehicle_load_magic` silently (the `optional` set).
* Today vehicles are cards only (58 view atlas, `vehicle_card`, `prop_requires_card`, `impostor_choose`); the user has now ruled that out
  for gameplay. Cutscene (x10) vehicles keep the card path; this spec does not touch it.
* a30 is an Alpha map: `build_map.py alpha_package` writes only `a30.dccp` (8,176 B, one `dc_alpha` track that ends at once, no spawns).
  `convert_campaign.py package()` is hard-coded to a10 (THREADS list, `tutorial_setup`/`fast_setup` opening, `bridge` track, `CHEAT_BSP`,
  `a10{a..g}.dcb`, `range(7)`, `FLAG_A10_STAGES`, output `a10.dccp`). `main()` routes `--map != a10` to `alpha_package`.
* a30 script data exists: `assets_build/a30/campaign/scripts.json` and `inventory.json` (from `inspect_campaign.py`, 2026-10-15; that tool
  WRITES into `assets_build/<map>/campaign`, so rerun it only on purpose). 139 scripts (startup 2, continuous 16, dormant 92, static 29),
  108 globals, 22 encounters, 59 conversations, 74 trigger volumes, 2 BSPs, 148 distinct hs functions.
* A dry run of the unchanged `Compiler` over every a30 call node (node level, fake sound durations): 78 of 139 scripts contain at least one
  rejected node (14 of 16 continuous; `mission_a30` blocked, `mission_killer` clean).
* a30 vehicle facts (`placements.json`, `inventory.json`, decoded scripts): 31 vehicle placements, ALL "not placed" (script-created).
  Palette: warthog, banshee, pelican, c_dropship, lifepod_entry, lifepod. No turret, scorpion, ghost, wraith. warthog x4 (`jeep` near
  (-132,-31,92), `jeep2` and `jeep3` near (-474,138,87), `test_jeep_2` unreferenced); pelican x4 (`foehammer_first/cliff/rubble/river`);
  c_dropship x14; banshee x4 (AI-piloted); lifepod_entry x5 (31 total, `inventory.json` palette-index counts re-derived 2026-10-17; lifepod x0; all 31 carry a name index in
  the inventory). P-A1 regenerates these from the census tool and adds the peak number of concurrently created vehicles per type along the routes (not yet measured).
* The player does not need a recording to drive. In `mission_first`: `object_create jeep`, `unit_enter_vehicle jeep foehammer_first "cargo"`,
  `recording_play_and_hover` on the Pelican, later `unit_exit_vehicle jeep` once the player leaves volume `first_drop`. `objective_cave` waits on
  `vehicle_test_seat_list jeep "w-driver"` for the players. `jeep2`/`jeep3` arrive the same way in the cliff/rubble/river scripts.
  Extraction ends with `vehicle_load_magic foehammer "p-riderlf"` then `game_won`. The Warthog only exists after the six first waves
  (HYPOTHESIS from decoded flow; confirm in P-A1 by reading the decoded script).
* a30 cannot be completed on foot: the cave and save scripts test the jeep; extraction needs a Pelican seat.

## OpenCE evidence (record in the change description)

All under `D:/Workspace-Claude/game-decomps/xbox/OpenCE/source/`. Function names are authoritative.

| Source | Establishes |
|---|---|
| `units/vehicles.c` `vehicle_update` | CONFIRMED order for a vehicle: parented vehicle zeroes velocities and skips physics; brake flag = jump OR (vehicle flag bit4 and throttle opposes speed); `steering_angle = atan2(dot(left, desired_facing), dot(desired_facing, forward))` with `left = up x forward` (steering follows the LOOK vector, not a stick); upend block; speed seek via `physics_variable_speed_update_seek`; slide seek (all-zero params on Warthog, no strafe); jeep turn = position seek of `steering_angle` (negated when speed < 0) clamped to +-30 degrees at 180 deg/s (30 Hz); wake flags; then physics by `vehicle_type`; then slipping effects, `update_suspension`, crash effects, `compute_airborne_ticks`, floor/ceiling for plane and fighter, falling damage to children, animation, `~blur` permutation at speed >= 0.08. |
| `units/vehicles.c` `update_human_jeep_physics` | CONFIRMED wheel += speed mod circumference; `powered_mass_points.count == 2`: angle = turn * 0.5, front powered point ground_friction_velocity = speed with rotation pair (sin, cos), rear the same velocity with (-sin, +cos) (four-wheel counter steer); then `physics_update`. Quaternion sign convention MISSING: test, do not assume. |
| `units/vehicles.c` `update_suspension` | CONFIRMED Warthog 4 suspension rows (mass points 11-14, extension -0.3144, compression -0.1345); 4 rays along the mass point normal, `collision_test_vector(0xc0a0)`; low pass `(shift + current)/2` into a byte. Visual and sound only. |
| `units/vehicles.c` `update_human_plane_physics`, `update_alien_fighter_physics`, `update_alien_fighter_physics_new`, `update_alien_scout_physics`, `update_human_tank_physics` | Pelican/dropship use the plane path; hover flag (bit1) zeroes mass points in `update_human_plane_physics` (CONFIRMED by sim-sibling). Plane, banshee bodies NOT read in full (MISSING for phase C). |
| `units/vehicles.c` `vehicle_hover` | CONFIRMED stores `hover_position`, sets vehicle flag bit1. `hover_position` is never read in this source. |
| `physics/physics.c` `physics_update`, `physics_update_new`, `physics_compute_new`, `compute_ground_plane`, `physics_instance_new` | CONFIRMED `radius > 0` goes to `physics_update_old` (Pelican, c_dropship radius 4.0); `radius <= 0` (Warthog, Ghost, Banshee, Scorpion) goes to the mass point solver. Ground contact per mass point = `collision_get_features_in_sphere` (flags 0xC0A0 structure+scenery+machines) then depth = radius - distance. Normal force `N = M_total * (g/ground_depth * depth - v.n * ground_damp)` along the plane normal; friction `-m_pt * ground_friction * v_rel`; powered tire drive adds `-forward * ground_friction_velocity` projected on the plane, weighted by `alignment^2 * fraction^2 * mu`; `friction_evaluate` splits forward/perpendicular scales; air friction on every point; gravity `-M*g` with `g = 0.0035651792 wu/tick^2`. Semi-implicit integration `a = F/M; v += a; pos += v`; angular `Frame * invInertia[1] * Frame^T * torque`; up to 4 point-ray sweep passes (`collision_test_vector` per mass point); at-rest thresholds. `object.position` IS the centre of mass. |
| `physics/physics.c` `physics_compute_vehicle_collision`, `physics_compute_unit_collisions`, `physics_compute_biped_collision` | Vehicle-vehicle point-pair contact, run-over damage and push. CONFIRMED present; deferred (D14). |
| `units/units.c` `unit_update` | CONFIRMED vehicle copies the driver's `control_flags & UNIT_CONTROL_DRIVER_MASK`, `desired_facing_vector`, throttle; no driver = zero throttle. `seat_power` ramps by 1/(powerup*30) (Warthog powerup 1.0 s, powerdown 0.1 s); Warthog jeep physics does NOT read it. |
| `units/units.c` `unit_find_nearby_seat`, `unit_can_enter_seat` | CONFIRMED (re-read 2026-10-17). The distance is measured from the ENTERING unit (the player), not the vehicle: `min(distance3d(entry point, player.bounding_sphere_center), distance3d(seat marker position, player.bounding_sphere_center)) < 1.0` wu. A seat is a candidate only if: the vehicle is not dead and not `not_enterable_by_player`; `unit_get_seat_entrance_point` returned TRUE; seat flag `requires_driver` (bit 9, a local enum in this function) is clear OR the vehicle already has a driver; the label is non-empty; and the player's own antr carries that seat label (`unit_set_or_test_seat_and_weapon_label`, `_stricmp`). A free seat is state `available`; an occupied seat only counts when the occupant is an AI actor that `ai_try_vehicle_eviction` accepts (state `occupied`: an AI eviction, NOT a driver steal). Choice: take the candidate when `best == NONE || state > best_state || distance * scale < best_distance`, with `scale = 1.5` only when the current best seat is a driver seat and the candidate is not. |
| `units/units.c` `unit_get_seat_entrance_point` | CONFIRMED (re-read). Returns FALSE (the seat is not enterable at all) unless the entering unit's antr has a `unit_seat` with the same label (`_stricmp`) AND its enter animation (seat animation index 7) exists. `entry_position` = seat marker `<marker>` matrix x root matrix of that enter animation (frame 0); `exit_position` = seat marker position. The marker `'<marker> enter-hint'` is read only into `seat_transform`; `unit_find_nearby_seat` passes NULL for it, so the hint is NOT a distance input. |
| `units/units.c` `unit_enter_seat`, `unit_exit_seat_end`, `unit_try_and_exit_seat` | CONFIRMED enter attaches the unit to the seat marker (`object_attach_to_marker`), sets `parent_seat_index`, `unit_update_driver_and_gunner`, plays seat clip 7 if the graph has it (else instant). Exit: Action bit -> `biped_update` -> `unit_try_and_exit_seat`; biped needs clip 8 (returns FALSE otherwise); vehicle child exits instantly; `unit_exit_seat_end` places from the seat marker, sets `last_vehicle_index`, 90-tick run-over grace. |
| `game/players.c` `player_examine_nearby_vehicle`, `player_examine_nearby_objects`, `player_handle_action` | CONFIRMED preconditions: vehicle not dead, `up.k > cos(pi/2 - minimum_vehicle_flipping_angle 0.7854)` = 0.7071, player speed^2 < 0.01, vehicle angular speed^2 < 0.01; flipped + driverless = `flip_vehicle` action. Search radius 10 wu. |
| `game/player_control.c`, `game/players.c` `players_update_before_game`, `player_aiming_vector_from_facing` | CONFIRMED throttle.i = forward, throttle.j = strafe, clamped to unit length; look rotates desired angles with seat `yaw rate 60`/`pitch rate 30` deg/s overriding look rates (Warthog driver); jump = handbrake; third-person seat flag keeps the aim vector in world space; yaw/pitch clamps and pitch autolevel (0.08 * error * speed). |
| `camera/following_camera.c` `following_camera_update`, `camera_track_splut`, `units/units.c` `unit_get_camera_position`, `game/player_control.c` `player_control_get_unit_camera_info` | CONFIRMED camera unit is the vehicle with the seat camera; position = vehicle `object.position` (COM) when the seat camera marker is empty (Warthog driver); only the FIRST camera track is used (`MIN(0, count-1)`; `warthog_driver_loose`, 9 control points); `camera_track_splut` reads `camera_track_definition.control_points` (0x3C-byte points: a `real_vector3d` position i,j,k plus a quaternion), `t = (pitch + pi/2)/pi`, evaluates the 3D position through `uniform_cubic_spline_vector3d` (`math/real_math`) when count >= 4, and goes linearly between the points when count < 4; FOV is fixed at 70 degrees in `following_camera_update`. `camera/camera_track_definitions.c` is an empty 64-byte stub: do NOT read it for constants. Depth formula `depth = max((|track| - 0.6) * scale + 0.6, 0.6)`, `offset.j = -track.j` carried from the earlier read (not re-read 2026-10-17). `unit_camera_get` seat-flag selection (invisible/driver/third_person_camera) reported by review: HYPOTHESIS, re-verify in P-B4. Observer collision (`camera/observer.c`) MISSING. |
| `units/units.c` `unit_scripting_enter_vehicle`, `unit_scripting_exit_vehicle`, `unit_scripting_vehicle_test_seat_list`, `unit_scripting_unit_riders`, `vehicle_scripting_unload`, `vehicle_scripting_load_magic`, `vehicle_scripting_find_available_seats`, `unit_set_enterable_by_player` | CONFIRMED (re-read). `unit_scripting_vehicle_test_seat_list` compares the seat label with `_stricmp` (EXACT, case-insensitive: `w-driver` matches, `driver` does not) and is TRUE only when the unit parented to that seat is also a member of the passed object list (players / player0). Enter is also exact. `vehicle_scripting_find_available_seats` (used by `unload`, `load_magic`) lower-cases the label and matches by `strstr` (SUBSTRING). `load_magic` iterates the object list calling `unit_enter_seat` and returns a count. |
| `cutscene/recorded_animations.c` `recorded_animations_update`, `recorded_animation_play`, `_play_and_delete`, `_play_and_hover`, `recorded_animation_get_time_left`; `recorded_animation_playback.c` | CONFIRMED a recording is a unit control stream fed to `unit_control` each tick; the vehicle path therefore comes from full vehicle physics; delete destroys on completion; hover calls `vehicle_hover`; time = ticks left. |
| `objects/objects.c` `object_attach_to_marker`, `objects_scripting_attach`, `objects_scripting_detach`; `object_new_from_scenario` | CONFIRMED attach requires no parent; "not placed" scenario objects are skipped at load and created by `object_create`. `vehicle_new` raises physics vehicles by `bounding_radius * 0.5`. |
| `ai/ai_script.c` `ai_scripting_go_to_vehicle_internal`, `ai/action_vehicle.c` `action_vehicle_setup_specific` | CONFIRMED AI boarding needs the unit's enter animation and a path to the entry point; stuck check every 150 ticks. Deferred (C). |
| `models/models.c` `render_model`; `models/model_definitions.h` | CONFIRMED nothing is drawn when `level_of_detail_pixels < detail_cutoff_pixels[0]` (shadow pass excepted); the slot is the highest index k whose cutoff is <= the projected pixels (loop from the top index down while `pixels < cutoff[idx]`). Warthog cutoffs by index 0/50/80/120/250 px (cutoff[0] = 0, so it is never culled). Port cutoff names in `halotags` are reversed vs index; use index semantics. |
| `game/game.c` `game_tick` | CONFIRMED excerpt: `game_engine_update`, `hs_update`, `recorded_animations_update`, `objects_update` (vehicle physics inside), `players_update_after_game`. Earlier sections (units, ai, players, effects) carried from the first read, not re-read. Recordings feed `unit_control` between scripts and objects; the port runs them at its own point (D11). |
| `hs/hs_runtime.c` `hs_wake_by_name`, `hs_find_thread_by_name`, static `hs_wake` | CONFIRMED (re-read). `wake` finds a live thread by name; if `thread->sleep_until != NONE` it sets `sleep_until = 0` (restoring `previous_sleep_until` when thread flag bit 1 is set). So a wake cuts a finite or indefinite sleep short and starts a dormant thread (dormant = `sleep_until` NONE-1); it is a no-op when no thread exists or the thread is not sleeping; it NEVER queues and has no counter. |
| `hs/hs_runtime.c` `hs_evaluate_begin_random` | CONFIRMED (re-read). Re-entered once per child: each entry draws `random_range(0, count)` and runs the first not-yet-evaluated child at `(random + index) % count`; the result is the last child's. This is a cyclic-start pick per entry, NOT a uniform random permutation (order probabilities differ). |
| `game/game.c` `game_safe_to_save`, `game_safe_to_speak` | CONFIRMED (re-read). `game_safe_to_save` is TRUE only when none of: `ai_enemies_can_see_player`, `dangerous_projectiles_near_player`, `dangerous_items_near_player`, `dangerous_effects_near_player`, `any_unit_is_dangerous`, `any_player_is_in_the_air`, `any_player_is_dead`, `vehicle_moving_near_any_player` holds. `game_safe_to_speak` = no dangerous projectile near the player and no dead player. `vehicle_moving_near_any_player` body NOT read: MISSING (P-A1). |
| `physics/physics.c` `physics_update_new` (sweep and rest) | CONFIRMED (re-read). Up to 4 passes; each pass sweeps every mass point from its old position to its new world position with `collision_test_vector(_collision_test_for_vehicles_flags \| front_facing)` and keeps only the WORST (smallest t) hit; `epsilon = 0.0078125/\|n.delta\|` (0.03125 when `n.delta == 0`); `t = max(t - epsilon, 0)`; if `n.v < 0`: `v -= (t-1) * (n.v) * n` and the position is re-derived; `ang *= t`; forward/up re-rotated by `ang`. Rest = ALL mass points at rest (v^2 < 0.0011111) AND `on_ground_count >= 3` AND no volatile-surface point AND `\|v\|^2 <= 0.0011111`, `\|w\|^2 <= 0.0027416`, `\|a\|^2 <= 3.0864e-7`, `\|alpha\|^2 <= 3.0462e-6`. The suspension flag 0xC0A0 is the GROUND test; the sweep uses the vehicle test flags. |
| `physics/physics.c` `physics_compute_new` (material scales) | CONFIRMED (re-read, lines ~858-867). For the ground material of every contact, whenever the material's scale is > 0: `ground_friction *= physics_ground_friction_scale` (only when `physics->mass <= 7500`), `ground_normal_k1 *= ..._normal_k1_scale`, `ground_normal_k0 *= ..._normal_k0_scale`, `ground_depth *= physics_ground_depth_scale`, `ground_damp_fraction *= ..._damp_fraction_scale`. Applies to every material type, not only ice. The a30 `matg` values are NOT yet dumped: MISSING (P-B1). |
| `units/vehicles.c` `vehicle_update` rest branch, `slowly_stop_vehicle`; upend block; `players.c` `player_handle_action` | CONFIRMED (re-read). When the vehicle is at rest and `stop_time > 0` the else-branch runs `slowly_stop_vehicle` (stop_time--, velocities and angular velocity x 0.835, integrate, re-rotate) and `update_suspension`; physics is skipped only after that coast-down. The upend block reads `vehicle.upending_type` (1..4: torque +/-0.3), but `upending_type` is never assigned in this source (only reset to 0); `player_handle_action` writes `approach_type`/`unknown42A`, which are not fields of `vehicle_datum.h`. The mapping from the player's flip action to `upending_type` and the torque sign is therefore MISSING evidence. |

Halo-64 (`D:/Workspace-Claude/game-decomps/n64/halo-64`), optimisation only, never behaviour:

| Source | Establishes |
|---|---|
| `tools/n64/models.py` `LOD_PREFERENCE`, `GROUP_BUDGETS`, `ModelConverter.write` | CONFIRMED every model, vehicles included, is written at ONE geometry (slot preference low, super low, medium, high, super high); `vehi` budget 600 triangles (300 in 3-4 player sets) via `decimate()`. |
| same, `self.units`, `convert_far` | CONFIRMED units (bipd, vehi) get NO colour-only far version and keep their textures at any distance. |
| `port/n64/HISTORY.md` (12 Oct), `n64_object_idle`, `n64_vehicle_physics_turn` | CONFIRMED vehicles pose at half rate; physics every other tick; parked vehicles skip updates. Informs D9 and D13 only. |

## Dreamcast adaptations (each with its constraint; copy into `docs/CAMPAIGN_RUNTIME.md` and a new `docs/VEHICLES.md`)

1. **Vehicles draw as one very low LOD textured mesh, never a card, in gameplay** (user ruling + Halo-64 policy). Constraint: 8 MB VRAM
   and the 12000 vertex object budget (`OBJECT_VERTEX_BUDGET`, 3 verts per triangle submitted, about 4000 triangles per frame). Remaining
   difference: OpenCE draws up to the Super High slot (Warthog 5640 triangles). Halo-64 target 600 triangles per vehicle (D9).
2. **Warthog gets no animated seated rider in v1.** Constraint: seat clips (`W-driver` and so on) live in the rider's antr and
   `convert_anims.py` bakes only the `stand` seat; the cyborg graph is already ~778 KB against `PLAYER_BODY_LIMIT` 1 MiB. The driver is
   invisible, the viewmodel is hidden. Difference: no Chief at the wheel, no hand IK on the steering wheel.
3. **Ground contact adapter.** Constraint: `coll_trace` is a sphere sweep that returns fraction/normal/push; it exposes no penetration
   depth or feature planes as `collision_get_features_in_sphere` does. HYPOTHESIS adapter in D7; calibrated by the equilibrium test
   (sum of contact depths = `ground_depth` 0.15 at rest). Difference: contact depth is approximate on edges and thin geometry.
4. **Sweep passes.** Constraint: CPU (16 fps measured, M8 gate todo). OpenCE runs up to 4 sweep passes per tick, each taking the worst-hit point; v1 runs
   pass 1 only (HYPOTHESIS: enough at 30 Hz with the spring contact; tested on the a30 slope fixture in P-B2). Difference: fast tunnelling and corner cases that need pass 2-4.
5. **Dropped in v1:** vehicle-vehicle contact (`physics_compute_vehicle_collision`), slipping/crash effects, `compute_airborne_ticks` outputs other than the flag, water forces and
   buoyancy (a30 has river sections: a Warthog in shallow water just drives through it with ground contact only, no water drag; labelled departure, F9). Ground MATERIAL scales are
   NOT dropped: `physics_compute_new` applies them for every material (evidence table) and `coll_trace_t.material` exists in the port, so v1 applies them from a baked material table (D5);
   the P-B1 report lists the dump for dirt/rock/snow/grass/water/ice. If a value cannot be mapped the difference is recorded, never assumed zero.
6. **Only vehicles near the player or occupied simulate.** OpenCE ticks objects in PVS-active clusters. Constraint: no PVS activity model
   (same constraint as doors adaptation 2). `VEHICLE_SIM_RADIUS` 60 wu (tune), at-rest vehicles skip as OpenCE does.
7. **Scripted air vehicles (Pelican, c_dropship, Banshee) are kinematic**, driven by baked paths (phase C), not by running the recording
   through the plane physics at run time. Constraint: the plane/fighter solvers are not ported and 16 fps. Difference: they do not react to
   collisions or damage. Needs the C1 evidence spike first.
8. **Single enter/exit button = the existing reload/action button** (`CAMP_ACT_ACTION` maps to `ACT_RELOAD`). OpenCE has a dedicated
   Action bit; this is the same prompt button as weapon swap. Constraint: HALOCFG binding layout ends at byte 304; adding an `ACT_` changes it.
9. **Alpha-style skipping on a30** (labelled departure, D1): unsupported hs ops are skipped and logged to `runtime_audit.json`. a10 stays fail-closed.
10. **Wake becomes OpenCE's "set sleep to 0 on a live thread"** (D2). Constraint: a30 wakes 86 distinct dormant scripts and the 128-slot global table has 8 free, so the `Compiler.wake_slot` counters
    cannot stay in globals. `CAMPAIGN_VERSION` 5 (a package-format change that forces a rebuild of every `.dccp`; saves are already tied to the package id, see D2).
11. **Dialogue/music/cutscene audio for a30 deferred.** Constraint: stale 70.8 MB dialog + 15.9 MB music must be trimmed like a10 first
    (disc 1 budget). Conversations resolve as "unable" until then (D3).
12. **Vehicles are not obstacles for on-foot units in v1** (D14). OpenCE's vehicle collision model (33 coll tags in a30) is a solid for bodies. Constraint: the objcoll hook has no moving
    solids and 16 fps. Difference: the player and actors walk through a parked or driven Warthog; exit never places the player inside the cab (D8).
13. **Optional half-rate physics (Halo-64 `n64_vehicle_physics_turn`)** is a named CPU option (D13), off by default. Difference: forces are scaled over the covered ticks; not OpenCE behaviour.

## Design

### D1. Generic campaign compiler (`tools/assets/convert_campaign.py`, new `tools/assets/campaign_maps/`)

* Factor out a per-map module: `a10.py` (moves THREADS, `opening`, `bridge`, `CHEAT_BSP`, `a10{a..g}.dcb` names, `FLAG_A10_STAGES`,
  `range(7)` / `bsp > 6` filters, startup root) and `a30.py`. `package(map)` loads the module by name.
  **Gate (P-A2 only):** before touching the compiler, run the unchanged converter and keep its `a10.dccp`, `objects.bin`, `ai.bin`, `cameras.bin`, `runtime_audit.json` as a golden set in a scratch
  directory, recording `git rev-parse HEAD` and `git status --porcelain` for the converter files in the phase notes (the tree is dirty and edited concurrently, so a stored hash goes stale); the test
  (`A10_GOLDEN=<dir>`) compares SHA-256 after the split and SKIPS (never passes) when the env var is unset; regenerate the golden only on purpose. P-A3 deliberately changes the bytes (D2) and
  carries its own gate.
* `main()` routes by module, not by `--map != a10`. `alpha_package` stays for the other Alpha maps (a50, b30, ...), unchanged.
* a30 module: startup `mission_a30` + `mission_killer`; continuous = the 16 automatic entry points; BSP names `a30_a`, `a30_b` from `inventory.json`
  (do not hard-code letters); no cheat BSP; flags 0 (no stage gates); output `a30.dccp`.
* **Skip-and-log mode** (`Compiler(strict=False)` for non-a10): an unsupported ACTION emits nothing. An unsupported PREDICATE emits a constant chosen by ONE rule: the compiler computes the
  polarity of the call site (number of enclosing `not`, and whether the predicate gates a `sleep_until`/`wait`/`branch` condition) and emits the value that makes the gate pass ("proceed value", never
  a deadlock). Outside a gating context (a value used in arithmetic or a plain `if` guard) it emits the op's table constant, default `0`. So `(sleep_until pred)` gets 1 and `(sleep_until (not pred))`
  gets 0. Every skip is recorded as `{script, op, count, behaviour, polarity}` in `runtime_audit.json` under `"skipped"`; the summary prints per-op totals. Test: a30 compile must list every
  `sleep_until`/`wait` whose condition is made only of skipped predicates (so they proceed on purpose), and the list is compared with the expected set in the test. a10 keeps
  `ValueError('unsupported REQUIRED ...')`.
* Static helper scripts: generic inline of static scripts with no parameters or with scalar parameters (extends `INLINE_STATIC`, which today lists only
  `test_looking_tech`). Covers `cliff_build/rubble_build/river_build`, `music_a30_01..07`, `mission_extraction_*_skip`, `player0/player1/player_count`.
  Recursion or a wait inside an inlined body: inline once per call site, error on depth > 4.
* `begin_random` (12): OpenCE `hs/hs_runtime.c` `hs_evaluate_begin_random` is re-entered once per child; each entry draws `random_range(0, n)` and runs the first unevaluated child at
  `(random + index) % n` (a cyclic start per entry, not a uniform permutation). The compiler emits that exact rule: for each of the n entries one `CAMP_P_RANDOM_INT` and a branch chain over
  the cyclic-start choice among the children not yet run (evaluated bits kept in a compile-time-allocated local). n > 4 compiles to a skip-and-log. No departure is declared.
* New events/predicates are appended only (enum values never reused), see D4.
* Hand-built startup is NOT replicated: a30's `mission_a30` compiles from its own HSC; do not add an `opening` clone.

### D2. Runtime capacity and snapshot (`src/campaign.h/.c`, `src/savegame.c`, `docs/SAVEGAME.md`)

Evidence: a30 needs ~104 tracks (18 automatic + 86 woken dormant), 86 woken scripts (only 8 free global slots), 59 conversations.

* `CAMPAIGN_MAX_TRACKS` 96 -> 160. `CAMPAIGN_MAX_CONVERSATIONS` 32 -> 64 (a10 uses 20). `CAMPAIGN_MAX_GLOBALS` stays 128 (loader requires
  exactly 128; `STAGE_GLOBAL 127`, rumble 125/126, shake 116..121 unchanged).
* Wake (answers the P-A1 question; evidence table `hs_wake`): `wake X` = new event `CAMP_WAKE` (arg = track index) with OpenCE semantics: a track that is sleeping (`delay`/`wait`/indefinite
  sleep) has its target cleared so it continues; a dormant track (new per-track dormant bit vector, 160 bits) starts; a finished or running-but-not-sleeping track ignores it; a wake NEVER
  queues. This replaces `Compiler.wake_slot` globals and needs no `CAMP_P_WAKE` predicate. The current counter model ("each wake lets a `sleep -1` stage go on") keeps pending wakes OpenCE would
  drop, so a10 compiled output changes (D1 gate). HYPOTHESIS to test in P-A3: a10 does not depend on a queued wake; if the a10 route test fails, keep the counter for a10 ONLY and list it
  as a difference in `docs/CAMPAIGN_RUNTIME.md`.
* `CAMPAIGN_VERSION` 5. `campaign_snapshot_t` grows: pc/wait/delay_target arrays follow MAX_TRACKS, `conv_status[64]`, `dormant[20]` bytes. `check_snapshot_size` static assert updated.
  `campaign_load` rejects any `h.version != CAMPAIGN_VERSION`, so ALL ten `.dccp` must be rebuilt in P-A3 (`build_map.py --all --only campaign,campaign-runtime` plus `build_a10.py`).
  Checkpoints are in-RAM copies and follow automatically. Saves: `docs/SAVEGAME.md` shows the HSAV record is field by field with sparse arrays, HSAV version 1, and is valid only for the
  package id (a hash of the converted campaign); ANY rebuilt package already refuses an older save ("belongs to another version"). So no new compatibility break and no user decision
  (`CAMPAIGN_VERSION` is the dccp format, not the HSAV version). Save size estimate for a30 mid-mission (HYPOTHESIS, measured in P-A3): the arrays are sparse, so growth is only the non-default
  entries, at most about 160 tracks x ~10 B = 1.6 KB (a10: 96 tracks) plus 64 B conversation status, against `SAVE_MAX_BYTES` 14208 (a10 typical ~11 KB); `save_pack` drops the farthest units to fit and
  refuses only when devices and groups alone overflow. Test: serialise a worst-case a30 fixture (160 tracks active, 64 conversations, 256 spawn bits, 32 units) and assert it fits or that `save_pack`
  drops units rather than failing. Update the stale "limit raised to 48" line in `docs/CAMPAIGN_RUNTIME.md`.
* `tests/test_campaign_conversion.py` round trip for the new sizes; a10 package still loads (its tracks < 96); `tests/campaign_test.c` wake cases: wake cuts a `delay`, wake starts a dormant track, wake before the sleep is DROPPED, wake of a finished track is a no-op.

### D3. Op coverage for a30 (compiler + `campaign.c` + `level.c campaign_events`)

Classify every one of the 44 a30 ops with no handler (heuristic list; verify the count from the real compile). Policy per class:

| Class | Ops (a30 uses) | Treatment |
|---|---|---|
| Implement now (runtime exists) | `switch_bsp` (3, `CAMP_BSP` exists); `ai_free_units` (8, AI_OP_FREE exists, arg is an object list); `ai_erase_all` (3, expand `CAMP_ERASE` over encounters at compile time); `game_safe_to_save`/`game_safe_to_speak` (3/5, predicates over `gameplay_t` data with the real OpenCE conditions in the evidence table: enemy sees player, dangerous projectiles/items/effects/units near the player, player airborne, player dead, and `vehicle_moving_near_any_player` once vehicles exist (P-B5); conditions with no port data yet are listed in the audit with their default); `device_group_get` (4, predicate over door_position of group); `volume_teleport_players_not_inside` (1, `CAMP_TELEPORT` + volume predicate; OpenCE `hs_teleport_players_not_in_trigger_volume`); `objects_attach`/`detach` for the cutscene-only uses are D3b | compile |
| Implement now (new small op) | `ai_disregard` (29, AI ignore flag in `ai.c`; OpenCE `ai/ai_script.c` `ai_scripting_ignore`); `ai_maneuver_enable` (10, `ai.c` has maneuvering bits; OpenCE `ai_scripting_maneuver_enable`); `ai_living_fraction` (6, new predicate with fixed-point compare; no division op); `object_set_collideable` (11, needs objcoll toggle; if objcoll toggle is not trivial: skip and log, it affects pods/scenery only); `game_time` (9, tick predicate), `game_speed` (3: skip), `camera_time` (5, predicate from scripted camera transition ticks) | compile + runtime |
| Skip and log (a30 flow continues) | `damage_object` (4, `con_emitter_death`; skip means beam emitters never die: log), `activate/deactivate_team_nav_point_object` (4+4: needs vehicle object nav, becomes real in P-B6), `unit_has_weapon_readied` / `night_vision` predicates (2+2, `tutorial_sniper` help only: predicate 0), `cinematic_set_near_clip_distance`, `camera_set_first_person`, `camera_set_relative`, `ai_allegiance`, `ai_attach`, `game_reverted`, `list_count`, `hud_show_motion_sensor` if absent | skip + log |
| Vehicle class (phase B/C) | listed in D12; until their phase lands they are skip+log with the SAFE predicate default stated there | skip + log, then real |

Rules: one rule only, defined in D1 (polarity-computed proceed value in gating contexts, else the table constant, default 0). The table here only lists the non-gating constant and the reason.
`vehicle_test_seat_list` is the dangerous one: skipped before P-B5 its proceed value makes `objective_cave` complete without a vehicle (labelled temporary behaviour); it must be real from P-B5 on.
`recording_time` proceeds (wait ends); `ai_conversation_status` of an unsupported conversation = unable (5); `game_is_cooperative` stays approximated 0.

### D3b. a30 in-level cutscenes

`cutscene_intro`, `cutscene_bridge`, `mission_extraction_{cliff,rubble,river}[_skip]` use `camera_set`, `cinematic_start`, `custom_animation`,
`objects_attach`, `recording_play`. `build_cinematics.py` is a10 x10/x20/x30 only. Decision for v1 (labelled departure): the static calls
`cutscene_intro` and `cutscene_bridge` are skipped and logged; `mission_extraction_*_skip` is compiled (it is the skip path and ends in `game_won`).
`cinematic_skip_start` stays the approximated-true predicate. A real in-level cutscene path is a follow-up (F3).

### D4. Campaign events and predicates (append-only)

New `CAMP_*` events: `CAMP_WAKE` (track; D2 semantics), `CAMP_VEHICLE` with aux: 0 create (arg = vehicle placement index; position/placement per D6), 1 destroy,
2 teleport (arg vehicle, b = flag index), 3 enter (arg vehicle, b = unit ref, c = seat id), 4 exit, 5 set_enterable (arg vehicle, b = 0/1),
6 unload (seat substring id), 7 load_magic (seat substring id, unit list ref), 8 hover (arg, b = 0/1), 9 recording_play (arg vehicle, b = path id,
c = mode: play / delete / hover). Predicates: `CAMP_P_VEH_SEAT_TEST` (vehicle, EXACT case-insensitive seat label id, unit list ref; TRUE only if the seat's occupant is in that list), `CAMP_P_VEH_RIDERS_COUNT`,
`CAMP_P_REC_TIME` (vehicle -> ticks left), `CAMP_P_LIVING_FRACTION`, `CAMP_P_GAME_TIME`, `CAMP_P_SAFE_SAVE`, `CAMP_P_SAFE_SPEAK`, `CAMP_P_GROUP`.
Unit references are an enum, not object values (port has no object-value type): `UNIT_PLAYER0`, `UNIT_PLAYERS`, `UNIT_AI(encounter,squad)`,
`UNIT_ANY_AI_IN_VEHICLE`. The compiler maps `(players)`, `(unit (list_get (players) 0))`, `(ai_actors <enc>/<squad>)` onto this; any other shape is
skip+log. `validate()` in `campaign.c` must reject out-of-range indices. All handled in `campaign_events` (`level.c`), acked like `CAMP_DOOR`.

### D5. Vehicle data: `vehicles.bin` `DCVH` v1 (`tools/assets/export_vehicles.py`, per map)

Reasons for a baked file instead of reading raw `vehi`/`phys` from `tags.pak`: the baker uses `halotags` with Invader field names, so no
unverified OpenCE struct offsets (`unknown2f8` etc. are mapped only by inference); no 5 MB of antr at run time; compact RAM. All tag indices are of the
SAME map; per-map build only. Little endian, `NONE = 0xFFFFFFFF`, 4-byte aligned tables, offsets from file start. **Which maps get a `vehicles.bin`:** only maps whose campaign module declares
vehicle support (a30 first). `export_vehicles` is NOT run for a10 or any other map, so the a10 cutscene vehicles (x10/x20/x30) stay on the card path, and `models.pak`/`anims.pak` of a10 stay
byte-identical (hash test in P-B1 against a golden captured at the start of the phase). The runtime treats an absent `vehicles.bin` as "no gameplay vehicles". Add `vehicles.bin` to the staging
tuples in `build_map.stage_map` and to `build_map.steps()` for those maps only; `build_a10.py` is not changed. Writer asserts every struct size with `struct.calcsize` against the constants below
(the same constants are asserted in `tests/test_export_vehicles.py`) and emits a `.json` twin for review. Reader refuses another `version` (like `weapon.c weapon_defs_load`).

All sizes below were recomputed by summing the fields (2026-10-17 review); the writer/test constants are `HEADER 52, TYPE 184, PHYSICS 152, POINT 60, POWERED 28, SUSPENSION 12, SEAT 152,
PLACEMENT 44, CAMERA_TRACK 108, MATERIAL 20`.

Header (52 B): `'DCVH'` (4), `u16 version=1, u16 material_count, u16 type_count, u16 placement_count` (8), then 10 `u32` offsets (40): types, physics, points, powered, suspension, seats, placements,
strings, camera_tracks, materials.

`vehicle_type_t` (184 B; one per distinct vehicle palette entry; a30: 6), in this order, running offsets in brackets: `vehi_tag, model_tag, antr_tag, phys_tag, coll_tag` u32 [20]; `vehicle_type` u8 (Invader
order: 0 tank, 1 jeep, 2 boat, 3 plane, 4 alien scout, 5 alien fighter, 6 turret) + 3 pad [24]; `vehicle_flags, unit_flags` u32 [32]; `max_fwd, max_rev, accel, decel` f32 (wu/tick as in tag) [48];
`turn_left, turn_right` f32 RADIANS (baker converts degrees; `vehicle_update` uses DEGREES_TO_RADIANS) [56]; `wheel_circumference` [60]; `turn_rate` rad/s [64]; `blur_speed` [68];
`slide_max_left, slide_max_right, slide_accel, slide_decel` [84]; `flip_min, flip_max` [92]; `bounding_radius` [96]; `bounding_offset[3]` [108]; `seat_accel_scale[3]` [120]; `powered_seat_up,
powered_seat_down` f32 seconds [128]; `first_point, point_count, first_powered, powered_count, first_susp, susp_count, first_seat, seat_count` u16 [144]; `steering_clip, ground_speed_clip` s16 (DCN2
clip index, -1 none) [148]; `steer_yaw_bound` f32 [152]; `steer_frames, speed_frames` u16 [156]; `marker_engine, marker_headlight, marker_taillight` s16 (-1 none) + `pad` s16 [164];
`lod_cutoff[5]` f32 (the tag's `detail_cutoff_pixels` by INDEX, D9) [184]. `camera_fov` is NOT stored: OpenCE fixes the following-camera FOV at 70 degrees (evidence table) and the tag field is unused.

`physics` (152 B = 20 + 18 floats; 1 per type): `mass, moment_scale, com[3], density, gravity_scale, ground_friction, ground_depth, ground_damp, ground_k1, ground_k0, water_friction,
water_depth, water_density, air_friction, xx, yy, zz, radius` f32 (20), `inertia[9], inertia_inverse[9]` f32 (18; engine uses index 1 = inverse).
`radius > 0` types are flagged `VEH_PHYS_OLD` and handled in phase C only; the baker records the flag, v1 runtime refuses to simulate them.

`point` (60 B = `mass_point_definition` summed: `powered_index s8, node s8, flags u16` 4 + `mass` 4 + `position[3], forward[3], up[3]` 36 + `radius` 4 + `friction_type u8, pad[3]` 4 +
`friction_par` 4 + `friction_perp` 4; no compaction to 64): friction_type 0 point 1 forward 2 left 3 up. Limit 32 points, 32 powered (OpenCE `MAXIMUM_MASS_POINTS_PER_PHYSICS`); retail max 22/2.
**Mass point mass is the relative share used as `mass_pt.mass` in friction; `physics.mass` is the total.**

`powered` (28 B): `flags u32, antigrav_strength, offset, height, damp, k1, k0 f32` (Ghost/Banshee later; zero for Warthog).

`suspension` (12 B): `point_index s16, clip s16, extension f32, compression f32` (clip = DCN2 index in the baked vehicle graph via the `usable_index` mapping in `convert_anims.py`, NOT the raw antr
animation index). Only first 8 kept, as `update_suspension`.

`seat` (152 B): `label[32]` (EXACT case-insensitive match key for `vehicle_test_seat_list` and the rider antr seat label), `marker[32]`, `camera_marker[32]` (96), `marker_index s16, pad s16` (4), `flags u32`
(bit2 driver, bit3 gunner, bit4 third person camera, bit6 third person on enter, bit7 first person camera, **bit9 requires_driver**, bit10 allows noncombatants; bit 31 = `not_enterable`, set by the
baker when the Chief's antr has no enter animation for this seat label, mirroring `unit_get_seat_entrance_point` returning FALSE) (4), `yaw_rate, pitch_rate` f32 rad/tick (8), `pitch_autolevel, pitch_min,
pitch_max, yaw_min, yaw_max` f32 (20), `camera_track s16, pad s16` (4; index into camera_tracks, first track only, -1 none), `weapon_tag u32` (4; gun export is D14), `enter_offset[3]` f32 (12).
`enter_offset` is the translation of the root matrix of the Chief's enter animation (animation index 7 of the matching antr seat) for this seat label, frame 0, in the seat marker frame: the baker computes
`entry_point = seat_marker * root_matrix` as `unit_get_seat_entrance_point` does and stores the offset (rotation of the root matrix is ignored in v1: difference). There is NO stored `enter-hint` marker
(it is not a distance input in OpenCE). Host test (P-B4): a player body centre standing beside the driver door, 0.6 wu from the entry point, passes the 1.0 wu test; 1.3 wu fails.
MISSING until P-B1: whether the Chief's antr in the tag set carries enter animations for the Warthog seat labels (`w-driver`, `w-gunner`, `w-passenger`); if it does not, OpenCE itself could not enter and the
baker fails the build with the label list instead of guessing an offset.

`camera_track` (108 B): `9 x (i, j, k) f32` position control points (the quaternion of each 0x3C point is not used by `camera_track_splut` and is not stored). The baker asserts `count >= 4` and
stores all three components (the camera offset uses `offset.j = -track.j`, so dropping j is lossy unless every j is 0; the baker does not assume it). First track only.

`material` (20 B, one per `matg` material index in the map, indexed by `coll_trace_t.material`): `friction_scale, normal_k1_scale, normal_k0_scale, depth_scale, damp_fraction_scale` f32 (0 = no scale,
as OpenCE ignores scales <= 0). P-B1 prints the dump for every material in the converter report.

`placement` (44 B = `block_index u16, type u16` 4, `name_index s16, flags u16 (bit0 not placed)` 4, `variant s16, team s16` 4, `pos[3]` 12, `rot[3]` (yaw, pitch, roll radians) 12, `body_vitality f32` 4,
`bsp_mask u16, pad u16` 4; replaces the lossy `.pl` vehicle row). Honour `not placed` exactly as `object_new_from_scenario` (skipped at load, created by `CAMP_VEHICLE` create). `name_index` is in the
`objects.bin` namespace (so `object_create jeep` resolves); that namespace is capped by `CAMPAIGN_MAX_OBJECTS` 640 and `level.c DEVICE_NAMES` (must equal it): a30 has 61 object names (31 vehicles, 24 bipeds), so
it fits. Unnamed placements (`name_index -1`; none in the a30 inventory today) get no slot and are never script-addressable. `object_create` on a name whose object already exists is a NO-OP
(`object_new_from_scenario` returns NONE when `object_name_list_lookup(name_index)` is live); `object_create_anew` destroys then creates.

Baker details: Warthog and ghost antr node lists are empty, so call `anim_lib.load_antr(blob, model_nodes=...)` as the doors spec did for machines and bake the vehicle graph (clips `vehicle steering` 3
frames, `vehicle ground-speed` 4, `suspension left/right back/front` 2 each). **Container decision (made now, not deferred):** use the doors `DCDV` pattern: a `'DCVS'` side blob keyed `0x20000000 | antr`
next to a normal `0x80000000 | antr` DCN2, and do NOT introduce the `0x60000000 | antr` prefix. Reasons: the `custom_models.apply` key rule, `tests/test_fp_rigs.py` hands-map predicate (not yet read; P-B1
reads it first) and `build_a10.py` `GRAPH_SIBLINGS` (0xA0000000, 0xC0000000, 0x20000000) and its per-map anims budget would all have to learn a new prefix. If P-B1 finds the `0x20000000 | antr` key also
collides, record it in the Review log and choose again before coding. Vehicle tags that the dependency walk never reaches are absent from `tags.pak`; palette vehicles are always reachable.

### D6. Runtime module `src/vehicle.h/.c` (portable, pointer-free, no KOS/PVR)

`Makefile SRCS = $(wildcard src/*.c)` links it with no list edit. Compiles standalone with `-Wall -Wextra -Werror` and `third_party/sh4zam/include`.
Use SH4ZAM; every name below was checked present in `third_party/sh4zam/include` on 2026-10-17: `shz_vec3_{add,sub,scale,dot,cross,normalize_safe,distance_sqr}`, `shz_mat3x3_{transpose,scale,transform_vec3,transform_vec3_transpose}`
(3x3 times vector: inertia, frames), `shz_quat_{from_axis_angle,mult,normalize_safe,nlerp,transform_vec3}` (rotating forward/up by the angular velocity: `from_axis_angle` + `transform_vec3`), `shz_vec3_cubic_hermite`
(camera spline, only after D10's equality test; otherwise port `uniform_cubic_spline_vector3d`), `shz_sincosf`, `shz_sqrtf`, `shz_atan2f`, `shz_invf`. No "if absent" fallback clauses: hand-written code is allowed only
for `rotate_vectors3d_by_angular_velocity` if the quaternion pair proves not equivalent in the P-B2 test, and for `physics_variable_speed_update`; list each such place in the change description.

```c
#define VEHICLE_MAX 8                      /* PROVISIONAL: P-A1 sets it from the measured peak of concurrently created vehicles along the a30 routes, plus 2 */
#define VEHICLE_MAX_POINTS 32
#define VEHICLE_MAX_SEATS 8
typedef struct {                           /* the checkpointed state; no pointers; about 170 B */
    float com[3], forward[3], up[3], vel[3], ang[3];   /* object.position is the centre of mass (CONFIRMED) */
    float speed, slide, turn, wheel, steering_angle;   /* vehicle datum fields, wu/tick and radians */
    float throttle_i, throttle_j, facing[3];           /* last driver control */
    float seat_power[2];                               /* ramps by unit_update; jeep physics does not read it, vehicle_update's floor/ceiling does */
    uint8_t susp[8];
    uint32_t flags;                        /* rt: bit2 crouch, bit3 brake, bit4 upending, bit1 hover; bit31 valid */
    uint16_t type, placement, stop_time, airborne_ticks;   /* stop_time: 15 on rest, CONFIRMED vehicles.c; drives slowly_stop_vehicle */
    int16_t on_ground_ticks;
    uint8_t upending_type, upending_ticks; /* in the datum; flip action is MISSING evidence, never set in v1 */
    int8_t driver;                         /* -1 none, 0 player, 1.. actor slot + 1 */
    int8_t gunner;
    uint8_t at_rest, enterable, created, parent;   /* parent: VEHICLE index + 1 of the carrier, 0 none */
    int8_t parent_seat;
    uint8_t rider[VEHICLE_MAX_SEATS];      /* 0 empty, 1 player, 2 actor */
    uint8_t rider_actor[VEHICLE_MAX_SEATS];
} vehicle_t;
typedef struct { vehicle_t v[VEHICLE_MAX]; uint32_t tick; } vehicles_t;
typedef struct {                           /* caller-supplied world access, same family as gameplay_world_t */
    int (*trace)(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out);
    void *ctx;
} vehicle_world_t;
```

API (all take `const vehicle_defs_t *` loaded from `DCVH`): `vehicles_load(const void *blob, size_t)`, `vehicles_init`, `vehicle_create(vs, defs, placement,
const float pos[3], const float rot[3])` (raises COM by `bounding_radius * 0.5`, CONFIRMED `vehicle_new`), `vehicle_destroy`, `vehicles_update(vs, defs, world,
const vehicle_control_t ctl[VEHICLE_MAX])` one 30 Hz tick, `vehicle_node_pose(...)`, `vehicle_find_seat(vs, defs, vi, const float unit_pos[3], int want_driver)`,
`vehicle_enter(vs, vi, seat, who)`, `vehicle_exit(vs, defs, vi, seat, float out_pos[3])`, `vehicle_seat_world(...)`, `vehicle_camera(...)`.

Per tick for an awake, unparented vehicle (OpenCE `vehicle_update` order): copy control from the driver (`unit_update`), steering angle from look vector,
speed seek (`physics_variable_speed_update_seek` port, comment the argument order: parameters `{positive_scale = max fwd, negative_scale = max rev,
accel, decel}` and `delta = 1`), brake rule, turn position seek (jeep), wheel advance, powered point steering quaternions, `physics_compute_new` analogue
(D7), integrate (D7), rest test, suspension bytes. Rest and wake (CONFIRMED `vehicle_update`): when the rest test (D7 step 7) holds, `stop_time = 15`. While not at rest the full physics runs; while at rest with `stop_time > 0` the vehicle runs
`slowly_stop_vehicle` (stop_time--, velocity and angular velocity x 0.835, integrate and re-rotate, port as a small function with a test that a resting-but-moving Warthog coasts to a stop in at most 15 ticks)
followed by `update_suspension`; only after `stop_time` reaches 0 are physics and suspension skipped, so the suspension never freezes mid-bounce. Wake: OpenCE wakes on any non-zero throttle result, so the rule
is `speed != 0` (Warthog flags 3281: speed wakes physics) plus an explicit wake on `vehicle_enter` and on `vehicle_create` (HYPOTHESIS for touch by the player, which v1 does not model, D14).
**Create/settle:** `vehicle_create` raises the COM by `bounding_radius * 0.5` (CONFIRMED), so a created vehicle must come down: a vehicle inside `VEHICLE_SIM_RADIUS` and the awake limit simulates from
the next tick; otherwise `vehicle_create` does ONE downward trace from the COM and places it at ground contact height (drop-to-ground) with `at_rest = 1`. A vehicle that leaves the radius or the awake set
while `on_ground_count < 3` keeps simulating until it is grounded or 60 ticks have passed, regardless of the gate.
**Table full:** `vehicle_create` first evicts the oldest unoccupied vehicle that is not a carrier/cargo and not referenced by a pending script wait; if none exists it logs, counts in the audit, and retries
each tick for 30 ticks (scripts waiting on the object keep waiting, a visible log line names the script).

Velocity units: wu/tick, 30 ticks/s. CONFIRMED consistent with the port: `g = 0.0035651792 * 900 = 3.2086 wu/s^2` vs port gravity 3.2.

### D7. Physics solver (Warthog first)

Port `physics_compute_new` / `physics_update_new` for `radius <= 0` physics. Per mass point per tick:

1. World position `p = com + R * (pos_local - com_local)` (CONFIRMED `physics_instance_new`), `r = p - com`, `v = vel + ang x r`.
2. Ground adapter (adaptation 3, HYPOTHESIS). OpenCE `compute_ground_plane` collects ALL nearby features with `collision_get_features_in_sphere` and then `collision_features_test_point`
   (not re-read; the exact feature filter is MISSING, re-read in P-B2), so walls and slopes give a contact plane at any angle. The port only has `coll_trace`, so v1 covers two cases: (a) FLOOR and
   SLOPE contact: `vehicle_world_t.trace` sweeps a sphere of the point radius from `p + z*radius` down to `p - z*radius` (2*radius) and returns fraction and `t.normal` (full 3D normal);
   `dist_along_normal = (p - hit_point) . n`, `depth = radius - dist_along_normal`; if fraction is 1 (miss) depth 0, no contact. (b) A trace that STARTS solid (fraction 0): `coll_trace_t.push`
   is only a horizontal unit direction (`float push[2]`, collision.h), so it cannot give an upward restoring normal. Rule: use `t.normal` if the trace reports a valid normal at fraction 0, else
   `(0,0,1)` for a floor-like start (point below the surface the previous tick was above), and `depth = radius`; the test below covers it. (c) LATERAL contact (walls) has no spring in v1: it is handled
   only by the step 6 sweep (the body stops against the wall), a labelled difference. Material: each contact reads `trace.material` and applies the baked `material` scales exactly as
   `physics_compute_new` does (evidence table). Tests (P-B2): equilibrium on a flat floor (sum of point depths = `ground_depth` 0.15 within 10%, `sum(M * g / ground_depth * depth) = M * g` from the
   CONFIRMED normal force law); a point spawned 0.05 wu below a flat floor is pushed up (positive upward force, no horizontal-only normal); a point driven into a wall is stopped by the sweep and does not pass
   through in one pass. Replace the adapter if the equilibrium cannot be met within 10%.
3. If `depth > 0`: `N = physics.mass * (g / ground_depth * depth - (v.n) * ground_damp)` along `n` (no clamp seen; add `max(N, 0)` only if the host test shows launch, and list it as a departure).
   Friction as in the evidence table, `friction_evaluate` split by type and scales.
4. Air friction `-mass_pt.mass * air_friction * v` on every point; gravity `-M * gravity_scale * g` on z.
5. Sum force and torque; `a = F/M; vel += a; com += vel`; `alpha = Frame * inertia_inverse * Frame^T * torque` (`shz_mat3x3_transform_vec3` and `_transpose`); `ang += alpha`; rotate `forward`, `up` by
   `ang` (`shz_quat_from_axis_angle` + `shz_quat_transform_vec3`) and re-orthonormalise (`shz_vec3_normalize_safe`, `shz_vec3_cross`).
6. Sweep, matching `physics_update_new` (evidence table): for every point trace from its old world position to its new one with the vehicle test flags (NOT the 0xC0A0 ground flags; radius-0 point trace if the
   world callback supports it, else radius 0.02) and keep only the WORST hit (smallest t) of the pass; `epsilon = 0.0078125 / |n.delta|`, or `0.03125` when `n.delta == 0`; `t = max(t - epsilon, 0)`; if `n.v < 0`:
   `v -= (t - 1) * (n.v) * n` and the new position is re-derived from the corrected velocity; `ang *= t`; re-rotate `forward`/`up`. OpenCE repeats this up to 4 passes; v1 keeps ONE pass (adaptation 4).
   Test: one pass is enough on the a30 slope fixture (a Warthog driven at top speed into the slope base does not end up below the surface) and on a wall; record the pass count that fails, if any.
7. At-rest test (CONFIRMED, all conditions): EVERY mass point at rest (`|v|^2 < 0.0011111`) AND `on_ground_count >= 3` AND no point on a volatile surface AND `|v|^2 <= 0.0011111`, `|w|^2 <= 0.0027416`,
   `|a|^2 <= 3.0864e-7`, `|alpha|^2 <= 3.0462e-6`. The volatile-surface flag comes from the contact material (baked flag in the `material` row); P-B1 maps which materials are volatile, MISSING until read.

Cost per awake Warthog per tick: 15 ground traces + 15 sweep traces + 4 suspension rays (visual, may reuse the tire ground traces; HYPOTHESIS: derive suspension bytes from tire depth and drop the 4 extra rays;
document if done). Budget gate: `tests/vehicle_test.c` counts `trace` calls; P-B2 done condition includes "at most 34 traces per awake Warthog tick". Profiling on hardware is the user's (MISSING). A knob
`VEHICLE_POINT_LOD` (0 = all 15, 1 = 4 tires + 4 hull corners) exists but defaults to 0 and is only turned on after a measurement (M8).

Fixed 30 Hz: `vehicles_update` accumulates like `gameplay_update` (`GP_STEP`, up to `GP_MAX_STEPS` 4). Sign of the steered-tire quaternion: MISSING, settle with a test that a positive `turn` yaws the vehicle left
of its heading consistent with `steering_angle` sign.

### D8. Seats, entry, exit, riders

* Enter (player): the existing action prompt path (reload button, `CAMP_ACT_ACTION`) gains a vehicle target. `vehicle_find_seat` ports `unit_find_nearby_seat` exactly as in the evidence table:
  distance = `min(|entry_point - player_bsphere_centre|, |seat_marker - player_bsphere_centre|) < 1.0` where the player's body centre is the port's player sphere centre (the constant is read from the player
  body code in P-B4: MISSING) and `entry_point` is the baked `seat_marker * enter_offset` (D5); seat flags `requires_driver` (bit 9: the seat is usable only if the vehicle already has a driver),
  not_enterable (bit 31), non-empty label; the player's own antr seat-label gate (`unit_set_or_test_seat_and_weapon_label`) is BYPASSED in the port because only the `stand` seat is baked into the
  cyborg graph (adaptation 2): the baker already enforced it (a seat the Chief has no enter animation for is flagged not_enterable). Candidate choice: available beats occupied; otherwise
  `distance * scale < best_distance` with `scale = 1.5` only when the current best seat is a driver seat and the candidate is not. Occupied seats: only an AI occupant can be evicted
  (`ai_try_vehicle_eviction`, state occupied); a player or script driver is NEVER stolen. Precondition set from `player_examine_nearby_vehicle` (up.z > 0.7071, player speed^2 < 0.01, vehicle ang^2 < 0.01,
  search radius 10 wu, vehicle not dead, `enterable`). `unit_overcharged` is not modelled (MISSING, read in P-B4).
  The un-flip action (`flip_vehicle`) is NOT in v1: its mapping (`approach_type` -> `upending_type`, torque sign) is MISSING evidence (evidence table), so a flipped vehicle just stays flipped; F13.
* Prompt priority (`player_set_action_result`, CONFIRMED): the candidate with the HIGHER `action_result` enum value wins; equal values pick the smaller distance; `flip_vehicle` always wins. The port
  keeps the same rule between enter-vehicle, weapon swap and pickup, using the OpenCE enum order (read the enum in P-B4: MISSING). Exit: while seated the only action is exit, taken on the button PRESS edge
  (no hold-to-swap timer applies while seated). Test: a weapon lying next to the Warthog and a seat in range resolve by that table, both orders.
* Enter is instant (no seat clip, adaptation 2; OpenCE also enters instantly when the graph has no clip 7). While seated the player is not walking: `level_view` skips the walk block
  (`if(walk_mode && coll_loaded())` after `after_input`) and the weapon/viewmodel (`viewmodel` condition extended with `player_vehicle >= 0`). The player's `cam/yaw/pitch/fall_speed` statics are frozen; on exit they
  are re-derived from the exit point.
* Exit (player): `unit_try_and_exit_seat`: a vehicle child exits immediately; the port treats the player's body as a vehicle-like child with no exit clip (departure, adaptation 2: OpenCE requires clip 8
  for bipeds and the Chief's graph is not baked). Position = seat marker moved out along the vehicle's left by `exit_dist = |seat marker lateral offset| + player body radius + 0.1` (from baked data), tried
  left, right, up with `coll_trace_body`, else the seat position. Because vehicles are not solid for the player in v1 (adaptation 12), the exit search checks the world only and always leaves the player
  outside the baked vehicle bounding box. Sets `last_vehicle` and a 90-tick no-run-over grace (used when D14 lands).
* Passengers/gunner: Warthog `w-gunner`/`w-passenger` seats exist in the data. v1 allows the player in any seat and NPC riders by script (`vehicle_load_magic` maps to `vehicle_enter` with an actor); the
  actor gets `ai_flags |= GP_SEATED`, position slaved to the seat marker each tick, `gameplay_update` skips its movement and AI, damage still applies (OpenCE transfers some vehicle damage to riders:
  MISSING). An actor in a gunner seat does not fire in v1 (gun export D14).
* `vehicle_riders`, `vehicle_test_seat_list` read `rider[]`. `CAMP_P_VEH_SEAT_TEST` matches the seat label EXACTLY (case-insensitive) and requires the occupant to be in the unit list passed (`players`, `player0`);
  only `unload` and `load_magic` use the substring rule. Test (P-B5): `w-driver` matches, `driver` does not; occupant not in the list gives FALSE.

### D9. Drawing: very low LOD, no cards (`tools/assets/convert_models.py`, `src/level.c`, `src/impostor.c`)

Policy (Halo-64, user ruling): **one textured mesh per vehicle, a "low" geometry decimated to the vehicle budget, near/far switched and culled by the tag's own cutoffs (LOD rule below).**

* Converter: new group budget for gameplay vehicles `VEHICLE_BUDGET = 600` triangles near (Halo-64 `GROUP_BUDGETS` vehi 600), slot preference
  `low, super low, medium, high, super high` (Halo-64 `LOD_PREFERENCE`; the Warthog's `super low` and `low` are the same 1404-tri geometry). lod1 (far) = max(250, 40% of lod0)
  so the existing two-geometry DCMD stays valid (no format change), a Halo-64 deviation because Halo-64 has no far version for units; the far geometry keeps textures.
  Do NOT use the current `vehi 1500` budget for gameplay maps: it undershoots on articulated models (Warthog shipped 1648/382 near/far, Banshee 98 far, Ghost 88 far).
  Seam locking: allow node-seam collapse for vehicles only if the output exceeds 700 triangles after the first pass; verify the real output counts per vehicle in
  the converter report (Halo-64 data shows the Warthog has 18 nodes and seams make the decimator overshoot). Report triangle counts per vehicle model per map.
  `convert_models.py` is being edited concurrently: add the budget as a table entry plus a flag `--vehicle-lod`, touch nothing else.
* Cutscene models keep today's rule (x10 cards and 1500 budget). The vehicle model is distinguished by whether the map's `vehicles.bin` lists its `model_tag`; `vehicles.bin` exists only for a30
  (D5), so a10, x10/x20/x30 and every other Alpha map behave exactly as today (hash test in P-B1: a10 `models.pak` and `anims.pak` unchanged).
* Runtime: vehicles created from `DCVH` bypass `vehicle_card` and `prop_requires_card`; `placement_t` gets `vehicle = index + 1` and `representation = mesh` forced.
  The card path in `impostor_choose` is not entered (`has_card = 0`). Textures: vehicle shaders are NOT skipped by `trim_scene_textures` for vehicles that exist in the
  map's `vehicles.bin` AND are created or placed in the current BSP (the "mesh-requested" rule, extended). `placement_reach` for vehicles = the gameplay far plane, not
  `MODEL_FAR_BASE` 15 wu. LOD rule (derived from `render_model`, evidence table; the earlier invented pixel numbers are removed): the converter stores the tag's `detail_cutoff_pixels[]` per type (`lod_cutoff[5]`, D5) and reports
the slot index `s_n` that the near mesh stands for (the slot picked by `LOD_PREFERENCE`) and `s_f` for the far mesh (the next lower-detail distinct slot; if none, the decimated far geometry). Runtime: with `px` the
projected bounding-sphere diameter (pixels scaled by render width / 640 for 320x240): draw nothing when `px < lod_cutoff[0]` (OpenCE rule kept; the Warthog's cutoff[0] is 0, so it is never culled; other types are
tabulated in the report, and the player's own occupied vehicle is never culled: departure), draw near while `px >= lod_cutoff[s_n]`, else far. Compare squared. The report table lists per vehicle type:
cutoff[0..4], `s_n`, `s_f`, near/far triangles. Halo-64's "kept at any distance" is NOT adopted where `lod_cutoff[0] > 0`; this is the declared difference from Halo-64, not from OpenCE. Under list pressure (`LOD_PRESSURE_ON`) force far for unoccupied vehicles; the player's vehicle always near.
* Pose: vehicle node matrices from `vehicle_node_pose`: body = COM transform (`translate(com)*R*translate(-com_local)`), steering overlay (frame = turn / bound),
  ground-speed overlay (wheel / circumference * frames), 4 suspension overlays (byte/255), turret/gun nodes at rest in v1 (gun aiming is D14). Use the existing device overlay
  machinery (`pose_device`, `anim_orient_overlay_continuous`) so the code is shared. Pose at half rate beyond 30 wu (Halo-64 `ANIMATIONS HALF RATE`) is optional (D13).
* Budget gate for P-B3: in the a30 outdoor scene with the player's Warthog near and two others far, vehicles cost <= 2300 triangles near+far combined
  (600 + 2 x 250 + driver none); report `verts_left` before/after. Real VRAM for Warthog textures: MISSING, measure from `models.pak`/`bitmaps.pak` shader sizes in the
  converter report (P-B1); if it exceeds 600 KB, drop the 2 largest non-essential shaders to flat colour (departure, record).
* The player's own Warthog is drawn in third person and is the chase-camera target (D10), so it is always `locked` near.

### D10. Camera and input

* Input (CONFIRMED sources): forward/back actions -> `throttle_i` (-1..1), strafe -> `throttle_j` (ignored by the Warthog, slide params are zero), look actions rotate `facing` at seat
  `yaw_rate`/`pitch_rate` (60/30 deg/s for the Warthog driver; the on-foot rate is replaced, `aim_look_rate` bypassed), jump = brake, crouch unused. Steering = angle between `facing` and the vehicle forward
  (so holding the look stick right turns the truck right). Weapon fire/grenade/melee/zoom are ignored by a driver (driver seat has no weapon). **Throttle semantics (CONFIRMED `vehicle_update` +
  `physics_variable_speed_update_seek`):** `throttle.i` (-1..1) is passed as the TARGET SPEED in wu/tick to the seek; the Warthog top speed is about 0.255 wu/tick, so any throttle above ~0.255 behaves as
  full throttle and a partial throttle t gives target speed t wu/tick, not a fraction of top speed. Port mapping: forward/back actions give `throttle_i` from the analog axis when the control is analog (full
  deflection = 1.0) and from the digital state (+1/-1) otherwise; the value is passed unscaled. Tests (P-B2): throttle 1.0 (max), 0.5 (= full, above top speed), 0.1 (steady speed 0.1 wu/tick), 0 (coast to 0),
  brake. Document the action-to-throttle mapping in `docs/CONTROLS.md` (P-B4). The existing user chord controls (L/B chord) are untouched on foot; in a vehicle the same physical sticks map to the action values above.
* Camera: `set_camera` accepts a driver mode that overrides `cam/yaw/pitch/focal`. Position = vehicle COM + offset from the baked first camera track exactly as `following_camera_update` /
  `camera_track_splut` (evidence table): `t = (pitch + pi/2)/pi`, the 3D control-point position through the cubic spline (all of i, j, k are baked, D5), `offset.i = (depth * cos(pitch) + track.i) * distance_scale`,
  `j = -track.j`, `k = depth * sin(pitch) + track.k`, `depth = max((|track| - 0.6) * scale + 0.6, 0.6)` where `|track|` is the full 3D magnitude, crouched/jump flag shifts the track. FOV is fixed at 70 degrees (the
  tag's `camera_fov` is unused by this path, D5). Spline: OpenCE evaluates `uniform_cubic_spline_vector3d` (`math/real_math`) over a window of 4 control points; P-B4 reads that function and uses
  `shz_vec3_cubic_hermite` ONLY if a test shows both agree to 1e-4 over the 9 baked points of `warthog_driver_loose`; otherwise port `uniform_cubic_spline_vector3d` directly. Do not read
  `camera/camera_track_definitions.c` (empty stub). Camera collision (`observer.c`) MISSING: v1 does one `coll_trace` from the vehicle COM to the camera point and pulls in along the hit (departure, listed).
* Dead camera (`deadcam.c`) and scripted camera (`scam`) keep priority over the driver camera.
* Pause: the START edge is inside `level_view`; the vehicle tick lives in the same frame loop so pause stops it with everything else.

### D11. Per-frame order and integration (`src/level.c`)

Campaign branch, after `devices_update` and its pose refresh, before `gameplay_update`: build `vehicle_control_t` for the player vehicle from `controls_out_t`, run
`vehicles_update` (30 Hz, up to 4 steps) with `vehicle_world_t` bound to `coll_trace` (level BSP + objcoll hook), slave the player and seated actors, then
`gameplay_update`, then `campaign_update`/`campaign_events`. OpenCE `game_tick` runs `hs_update`, then `recorded_animations_update`, then `objects_update` (recordings feed `unit_control` before vehicle physics); the port already accepts a one-tick event delay for devices
(doors adaptation 7) and applies the same here. `load_models` keeps the kind 1/2 skip for `.pl` rows (vehicles come from `vehicles.bin` placements); a new
`load_vehicles()` runs after `load_models` per BSP, instantiating `not placed == 0` placements and re-binding created vehicles after a BSP switch (`unload_models`
frees models; vehicle state in `vehicles_t` persists). `restore_checkpoint`/`save_checkpoint` copy `vehicles_t` (about 8 x 170 B, pointer-free) so a revert restores seat and pose; a checkpoint taken while seated restores the player in the seat. Quit-while-seated and Continue:
`savegame.c` documents "vehicles are not saved across quit" for v1 (the VMU saves only at map won / quit). Rule: when the player quits while seated, the saved player position is the EXIT point (computed with
`vehicle_exit`, D8), so Continue puts the player on foot beside where the vehicle was. The `created` bit of a script-created vehicle is kept in the existing created-object bits, and on Continue `load_vehicles`
re-creates it at its scenario placement (not at the saved pose): a labelled difference (vehicle pose in the save is F11, about 60 B per vehicle). Test: save while seated, `save_apply`, player not inside the
vehicle bounding box; `created` jeep present at its placement. Harness note: the tests that regex-copy
`campaign_begin_state`, `campaign_events`, `save_checkpoint`, `restore_checkpoint`, `level_campaign` from `level.c` need stubs for any new `level.c` static they call.

### D12. hs ops for vehicles (a30 counts)

| Op (a30 uses) | OpenCE | Port behaviour |
|---|---|---|
| `object_create` / `object_create_anew` / `object_destroy` of a vehicle name (51/3/25) | `object_new_from_scenario` skip rule, scripts create | `CAMP_VEHICLE` create/destroy via `placement.name_index`; create places at the scenario position, awake; create on an existing live name is a NO-OP, `create_anew` = destroy + create; unnamed placements are never addressed (test: double create) |
| `object_teleport` non-player (42 of 45) | `hs_object_teleport` | `CAMP_VEHICLE` teleport to a cutscene flag; non-vehicle object teleports (actors, pods) skip+log |
| `unit_set_enterable_by_player` (17) | `units.c` | `enterable` flag |
| `vehicle_test_seat_list` (41), `vehicle_riders` (8) | `unit_scripting_vehicle_test_seat_list`, `unit_scripting_unit_riders` | predicates over `rider[]`; seat label EXACT case-insensitive plus occupant in the unit list; MUST be real before the `objective_cave` run (P-B5) |
| `unit_enter_vehicle` (10), `unit_exit_vehicle` (11) | `unit_scripting_enter_vehicle`/`exit` | real for player and actor units; a carrier that does not exist yet (Pelican before phase C) logs and leaves the target un-parented, which for the cargo seat means "jeep appears on the ground" (see Decisions) |
| `vehicle_load_magic` (22), `vehicle_unload` (96) | `vehicle_scripting_load_magic`/`unload` | phase C for dropship/Pelican riders; the Warthog and the extraction `p-riderlf` (player) become real in P-C2; until then skip+log |
| `recording_play*` (63), `recording_time` (36), `vehicle_hover` (40) | `recorded_animations.c`, `vehicle_hover` | phase C kinematic path |
| `ai_go_to_vehicle` (45), `ai_going_to_vehicle` (4), `ai_vehicle_*` | `ai_script.c` | deferred, skip+log; marines never board |
| `objects_attach` (7)/`detach` (1) | `objects_scripting_attach` | cargo seat attach in P-C1; cutscene pod uses skip+log |

### D13. Performance controls (Halo-64 informs, OpenCE behaviour preserved)

Sleep rules (`at_rest` plus the `stop_time` coast-down, D6), `VEHICLE_SIM_RADIUS` gate, half-rate pose beyond 30 wu, parked vehicles skip pose, simulate at most `VEHICLE_MAX_AWAKE` 2 (player's vehicle first, then
nearest), with the settle-on-create and mid-air rules of D6 so a gated vehicle never floats. Everything is a Dreamcast optimisation, documented as such; none changes the gameplay of the occupied vehicle.
* **Cost model.** At the measured 16 fps the 30 Hz catch-up runs about 2 steps per frame, so one awake Warthog is about 68 traces per frame, two about 136. The trace count alone is not a CPU gate, so add a
  per-frame trace budget `VEHICLE_TRACE_BUDGET` (provisional 100, tuned in P-B6): when it would be exceeded the non-occupied vehicles skip this frame's physics (their pose holds). Host timing proxy
  (`tests/vehicle_timing.c`, printed not asserted): traces per tick multiplied by the measured ms per `coll_trace` on the a30 BSP gives the estimated ms per frame for 1 and 2 awake vehicles.
* **Named option, off by default: Halo-64 half-rate physics** (`port/n64/HISTORY.md` 12 Oct, `n64_vehicle_physics_turn`): physics every other tick with forces scaled to the covered ticks and the view moved in
  steps. It is the main CPU lever if the proxy says the budget fails. OpenCE difference: integration step 1/15 s instead of 1/30 s (ground spring stability to be re-tested at that step); turned on only after
  a measurement, and only for unoccupied vehicles first.

### D14. Deferred, with reason

* Vehicle weapons (`warthog gun`, banshee gun, ghost gun, cannon): not in `weapons.bin` v4 (readers refuse another version); needs `export_weapons.py` + `weapon.c` table. Gunner seat fires after this. Reason: weapons.bin version bump and a turret aiming path (`aiming_screen_apply` overlay MISSING).
* Run-over damage, vehicle-vehicle contact, vehicle health/explosion, enemy fire hitting the vehicle (needs a vehicle sphere list in `gameplay` `find_hit`). Reason: no `gameplay_t` field, CPU, not needed to complete a30's cave.
* **Vehicles as solids for on-foot units.** OpenCE's vehicle collision model (33 coll tags in a30) blocks the player and actors; v1 does not (adaptation 12): the player walks through a parked or driven Warthog,
  actors and marines inside the cab are not blocked, and a Warthog drives through bodies (run-over damage deferred below). Exit never places the player inside the bounding box (D8). Follow-up F12: vehicle
  `coll_model_trace` as a solid through the objcoll hook, and the entry geometry/exit search tested against it.
* Ghost, Scorpion, Wraith, turrets (not in a30). Banshee flight model (`update_alien_fighter_physics_new`) is only needed if the player flies; a30's banshees are AI-piloted (kinematic in C).
* Real plane/fighter solvers at run time; AI vehicle pathing; seated Chief and marine clips; sounds (engine loops, suspension, crash; `snd!` not in a residency group); vehicle HUD (`unhi`); nav point on object; co-op branches.

## Disc, RAM and VRAM budget (report printed by the converters; each limit fails the build when exceeded)

| Item | Estimate (HYPOTHESIS until P-B1 measures) | Build-time failure threshold |
|---|---|---|
| `vehicles.bin` (a30: 6 types, 31 placements) | types 6 x 184 + physics 6 x 152 + points <= 6 x 32 x 60 + seats <= 6 x 8 x 152 + placements 31 x 44 + camera tracks 108 each: well under 40 KB | 64 KB |
| Vehicle `models.pak` + `bitmaps.pak` growth, a30 | Warthog 600 near + >=250 far triangles; sizes printed per vehicle and per type | 6 MB for all six palette vehicles |
| `anims.pak` growth (vehicle graph, `DCVS` blob) | Warthog graph only in v1 | 256 KB |
| RAM resident | `vehicle_t` about 170 B, `vehicles_t` about 1.4 KB at `VEHICLE_MAX` 8; `vehicles.bin` loaded whole (< 40 KB) | `vehicles_t` <= 4 KB, static assert |
| VRAM per BSP | Pelican, c_dropship, Banshee, lifepod_entry and Warthog textures resident TOGETHER in the a30 BSPs: the report sums unique shader bytes of every palette vehicle placed or created in that BSP, not the Warthog alone | 1.0 MB of vehicle textures per BSP (tunable; above it the 2 largest non-essential shaders go flat colour, recorded) |
| Disc | a30 staged is 148 MB (97 MB audio) of a 544 MB ten-map stage | The 70.8 MB dialog + 15.9 MB music trim for the disc-1 budget (adaptation 11) is OUT OF SCOPE for the dev image and belongs to F4; the report prints the staged a30 size so the dev image can be judged, and no phase here claims the disc budget |

## Phases (dependency order; host tests green after each; dev image after P-A4, P-B3, P-B4, P-B6)

Host test command: `PATH="/c/Program Files/Python312:/c/msys64/mingw64/bin:$PATH" python -m unittest discover -s tests` (609 green on 2026-10-16; known failures outside this work: `test_mapeditor_core` pak decode,
`test_scripted_impostors` `prop_requires_card` as of M4). Never remove a test; a changed rule updates its test. Golden-hash gates are PER PHASE (below): a golden is captured from the tree at the START of
the phase (record `git rev-parse HEAD` and dirty state in the phase notes; the tree is edited concurrently) and regenerated only on purpose.

**Part A: a30 as a campaign map**

* **P-A1 Evidence and census (no runtime code).** Read: `game/game.c` `game_safe_to_save`/`game_safe_to_speak` and `units/vehicles.c vehicle_moving_near_any_player` (done 2026-10-17, evidence table: it only counts players
  NOT parented to a vehicle, so a moving vehicle within 10 wu of an on-foot player defers a save; driving itself does not), decoded a30 `mission_first`, `mission_a30`, `cutscene_intro`, `objective_cave`.
  Write `tools/assets/hsc_census.py --map a30` (read-only; stdout and `runtime_audit` only) that runs the real `Compiler` in non-strict mode and prints: per-op counts, vehicle placements by type, peak
  concurrently created vehicles per type along each route, and every `sleep_until`/`wait` gated only by skipped predicates. Tests: `tests/test_hsc_census.py` (fixture scripts: counts, c_dropship 14, gated-wait list).
  Done: the D3 table is regenerated from tool output and corrected, `VEHICLE_MAX` is set from the measured peak, the hypothesis in context about the Warthog existing after the six first waves is confirmed or
  corrected in the doc.
* **P-A2 Compiler split.** D1 without a30 behaviour change. **Gate: byte-identical** `a10.dccp`, `objects.bin`, `ai.bin`, `cameras.bin`, `runtime_audit.json` against the golden captured at the start of P-A2.
  Tests: `tests/test_campaign_split.py` (golden compare, skipped when `A10_GOLDEN` unset), `tests/test_campaign_conversion.py` unchanged, new `tests/test_campaign_a30.py` (module loads, 18 automatic entry points, 2 BSPs).
  Done: all existing a10 tests green and the golden compare passes.
* **P-A3 Runtime capacity and wake.** D2 (+ `savegame.c`, `docs/SAVEGAME.md`). **Gate (replaces byte-identical, which cannot hold: version word, wake statements, track gates change):** the a10 route test is unchanged and
  green; `runtime_audit.json` for a10 is unchanged except the listed fields (version, wake slot count); ALL ten `.dccp` rebuilt (`build_map.py --all --only campaign,campaign-runtime` plus `build_a10.py`) because the
  loader requires the exact version. Tests: `campaign_test.c` (wake cuts a delay, starts a dormant track, early wake dropped, 160 tracks, 64 conversations), `tests/test_savegame*.py` layout round trip and the a30
  worst-case save size test (fits `SAVE_MAX_BYTES` 14208 or `save_pack` drops units), `test_campaign_integration.py`. Done: the gate holds, snapshot size assert updated, a10 route green; if the a10 route fails because
  of dropped wakes the a10-only counter fallback of D2 is taken and recorded.
* **P-A4 a30 package + non-alpha switch.** D3, D3b, D4 (non-vehicle part). **Gate: a10 outputs byte-identical to the golden captured at the END of P-A3** (the map-driven `campaign_bsp_name`/`sections[]` change must not move a10).
  Output `a30.dccp`, `objects.bin`, `ai.bin`, `cameras.bin`, `runtime_audit.json`; `map.c` row alpha 0; `build_map.CAMPAIGN` set; `campaign.c campaign_bsp_name` and `sections[]` made map-driven, `level.c` area names, loading
  banner; checkpoints: `game_save*` compile to `CAMP_CHECKPOINT` (22+14+3 sites), `level.c` checkpoint code no longer returns NULL for a30. 256 precomputed spawns all bsp 0 (CAMPAIGN_MAX_SPAWNS 512). Tests: dry-run
  assertions (zero REQUIRED failures, skip table equals the expected set, gated-wait list equals the expected set), `tests/test_maps.py` a30 alpha package test updated, `tests/campaign_test.c` a30 route (host driver walks
  the first volumes), `test_campaign_conversion.py`. Build: `build_map.py --map a30` (`--only campaign,campaign-runtime`), `build_a10.py --stage-only`, dev image. Done: host tests green and the dev image builds; the user
  boots a30 into its scripts and the log lists skipped ops; no vehicles yet.
* **P-A5 Encounter capacity and dropship waves.** Tests: `tests/campaign_test.c` (a30 route with the first waves; the 256 spawns stream through `GP_MAX_ACTORS` 32 as in a10). The dropship-delivered squads (`*_cship`; the earlier
  quoted count of 16 is not verified, the census regenerates it, the c_dropship PLACEMENTS are 14) have no carrier until C: the compiler skips `vehicle_unload`, so passengers never exit. Default (no user decision yet): do nothing and
  the audit lists the skipped squads; the test asserts exactly that. **Interim** (HYPOTHESIS, needs the user's yes, Decision 3; AGENTS.md: no silent inventing): `vehicle_load_magic`+`vehicle_unload` pairs on a dropship become
  an `ai_place` of the same encounter at the landing flag; test asserts those squads spawn at the flag, and this branch is behind a compile flag until the user decides. Done: the default test green, interim branch tested but
  off.

**Part B: Warthog driver core**

* **P-B1 Export.** `export_vehicles.py` (D5), `DCVS` anims vehicle graph job, `--vehicle-lod` model converter mode (D9), staging, the budget report above, the material scale dump. First step: read `tests/test_fp_rigs.py` and confirm the
  `0x20000000 | antr` key does not collide. **Gate: a10 `models.pak` and `anims.pak` byte-identical** to a golden captured at the start of P-B1 (no a10 vehicles.bin). Tests: `tests/test_export_vehicles.py` (header, ALL struct
  sizes against the constants HEADER 52 / TYPE 184 / PHYSICS 152 / POINT 60 / POWERED 28 / SUSPENSION 12 / SEAT 152 / PLACEMENT 44 / CAMERA_TRACK 108 / MATERIAL 20; Warthog 15 points / 2 powered / 3 seats / 4 suspension rows /
  mass 5000 / COM (0.10692, 0, 0.32178) from a fixture or `tags.pak`, radians conversion, seat flags 20/96/408 plus the requires_driver bit, enter_offset present for each enterable seat, 9 camera points x 3 components),
  `tests/test_models.py` (vehicle triangle counts <= 700 per model, LOD table, report), `tests/test_a10_pak_unchanged.py`. Done: rebuilt a30 with real triangle counts, VRAM figure and budget table per vehicle in the report;
  Warthog values match the CONFIRMED dump; no threshold exceeded.
* **P-B2 `vehicle.c` core.** D6, D7 with a synthetic flat/slope/wall world. `tests/vehicle_test.c` + `tests/test_vehicle.py` (`gcc -std=gnu17 -O2 -Wall -Wextra -Werror -I src -I third_party/sh4zam/include ... -lm`, plus `-ffast-math` to
  match the DC build). Checks: speed seek table values (0 -> max in ~93 ticks, braking max -> 0 in ~23, accept +-3), partial throttle 0.1 / 0.5 / 1.0, turn seek, equilibrium (sum of depths 0.15 +-10%), start-solid point 0.05
  below a floor, wall stop in one sweep pass, slope fixture, vehicle at rest stays at rest, `stop_time` coast-down within 15 ticks, driving straight keeps heading, steering left yaws left, brake, all-points-at-rest rule,
  drop-to-ground on create, table-full eviction, `trace` call budget <= 34 per tick, no NaN over 10 s of random input. Done: all green and `vehicle_timing` proxy printed.
* **P-B3 Placement and drawing.** D9, D11 load/draw, `CAMP_VEHICLE` create/destroy. A scenario Warthog drawn as mesh at its placement, posed with steering/wheel/suspension overlays; no cards for any `DCVH` vehicle. Tests:
  `test_scripted_impostors.py` rule update (cutscene vehicles still card), `tests/test_vehicle_draw.py` (regex-copied selection function, LOD rule), `test_pause_residency.py`, `cinematic_residency` unchanged. Done: tests green,
  vertex budget assertion from the converter report, and a DEV IMAGE built for the user to look at a posed Warthog (the user boots; no emulator by the agent).
* **P-B4 Driver mode.** D8 (player enter/exit), D10 (input, camera, prompt text). Tests: `tests/vehicle_test.c` seat selection (1.0 wu from the player's body, 1.5x non-driver after a driver seat, requires_driver, enter-point
  beside the door passes at 0.6 wu and fails at 1.3, precondition failures, action priority with a weapon nearby, exit position outside the vehicle box), `tests/test_controls.py` action map for vehicles, camera spline
  sampling against the 9 control points of `warthog_driver_loose` (CONFIRMED first/last values (0.597, 3.543), (-1.021, -0.181) for the baked axes; all three components checked) and the hermite-vs-OpenCE equality test.
  Done: dev image; user can walk to a placed Warthog, press the action button, drive on the a30 terrain, exit.
* **P-B5 Scripts and gameplay flow.** D12 (create, teleport, enterable, seat tests, riders, enter/exit by script), actor riders (`GP_SEATED`), real `game_safe_to_save` including the vehicle-moving-near-player rule. Tests:
  `campaign_test.c` objective_cave route (jeep created, `w-driver` true when the player sits, `driver` false, occupant not in list false), a save volume with the jeep moving within 10 wu of the on-foot player defers and
  with the player driving does not, double `object_create`, `test_campaign_integration.py`. Done: the a30 cave section can be driven end to end in the host route test; `vehicle_test_seat_list` is no longer skipped.
* **P-B6 Checkpoint, save, perf.** D11 checkpoint copy and save rule, D13 trace budget, `docs/VEHICLES.md`, `docs/CAMPAIGN_RUNTIME.md` adaptations, ROADMAP row. Tests: `campaign_test.c`/`level` harness:
  `restore_checkpoint` after a death puts the player back in the seat and restores `vehicles_t` bit for bit; save while seated puts the player outside the vehicle after `save_apply`; `vehicle_timing` proxy for 1 and
  2 awake vehicles meets the budget (printed). Dev image. Done: the host tests above pass and the user boots a30 with the checklist below.

**Part C: the rest of a30**

* **P-C1 Evidence spike for scripted air vehicles (no runtime code).** Read `update_human_plane_physics`, `update_alien_fighter_physics_new`, `physics_update_old`, `recorded_animation_playback.c`, extend the `recorded_paths.py`
  plan: can recordings be baked offline into paths like `simulate_biped` (kinematic result)? Acceptance (measurable): a prototype bake of one Pelican recording is compared with a reference run of the ported plane
  solver; max path position error <= 0.5 wu and max orientation error <= 5 degrees over the recording, else runtime plane physics is chosen. Output a short appendix on this spec choosing runtime plane physics vs baked
  paths with those numbers. Do not skip: the 43 a30 recordings are all vehicles.
* **P-C2 Pelican + cargo.** Carrier/cargo `parent` link (CONFIRMED a parented vehicle skips physics), baked kinematic paths for `foehammer_*`, `recording_play_and_hover/delete`, `recording_time`, `vehicle_hover`, cargo
  `unit_enter_vehicle`/`exit_vehicle` for the jeeps, `vehicle_load_magic foehammer "p-riderlf"` for extraction then `game_won`. Tests: `campaign_test.c` mission_first Pelican/jeep route, extraction route ending in `game_won`.
  Done: in the host route test mission_first brings the jeep by Pelican and extraction ends the map; the user confirms on a dev image.
* **P-C3 c_dropship + riders.** Kinematic dropship paths, `vehicle_load_magic`/`vehicle_unload` of encounter actors (spawn at seat marker, exit with unload spacing 5 ticks, `ai_go_to_vehicle` still skipped),
  `unit_open/close` doors drawn if a clip exists. Tests: `campaign_test.c` dropship route: all 14 c_dropship placements park, unload their squads, and the squads leave their seats; `test_vehicle.py` unload spacing.
  Done: that host route test passes.
* **P-C4 Banshee.** AI-piloted kinematic paths (`lz_banshee_N` command lists, `mid_banshee`), pilot kill/destroy events. Player-flyable Banshee is a follow-up. Tests: `campaign_test.c` banshee route for `lz_banshee`
  and `final_banshee`. Done: the 4 banshee placements fly their paths and `final_banshee` completes in the host route test.
* **P-C5 lifepod_entry / cutscene vehicles.** With F3 (in-level cutscenes). Tests: `test_cinematic*.py` for the 5 lifepod_entry placements through the cutscene path. Done: the five pods play their scripted entry in the
  host cinematic test; blocked until F3 starts.

## Files

* Pipeline: `tools/assets/convert_campaign.py`, new `tools/assets/campaign_maps/{__init__,a10,a30}.py`, `tools/assets/hsc_census.py`, `tools/assets/export_vehicles.py`, `convert_anims.py` (vehicle job, additive),
  `anim_lib.py`, `convert_models.py` (`--vehicle-lod`, additive), `build_map.py`, `build_a10.py`, `recorded_paths.py` (phase C), `tools/mapeditor/gameplay.py` (campaign row only if the table layout changes).
* Runtime: `src/campaign.h/.c` (versions, events, predicates, snapshot), `src/savegame.c`, new `src/vehicle.h/.c`, `src/level.c` (`load_models`, new `load_vehicles`, `draw_models`, `set_camera`, frame loop, `campaign_events`,
  `save_checkpoint`/`restore_checkpoint`, names arrays), `src/map.c` (a30 row), `src/impostor.c` (vehicle bypass), `src/gameplay.c/.h` (`GP_SEATED`), `src/ai.c` (seated skip), `src/anim.c/.h` (overlay reuse), `src/controls.*` (docs only).
* Tests: `tests/vehicle_test.c`, `test_vehicle.py`, `test_export_vehicles.py`, `test_campaign_a30.py`, `test_vehicle_draw.py`, updates to `campaign_test.c`, `test_campaign_conversion.py`, `test_campaign_integration.py`,
  `test_scripted_impostors.py`, `test_maps.py`, `test_savegame*.py`.
* Docs: new `docs/VEHICLES.md`; `docs/CAMPAIGN_RUNTIME.md`, `SAVEGAME.md`, `MAPS.md`, `IMPOSTORS.md` (vehicle rule), `ASSETS.md`, `CONTROLS.md`, `ROADMAP.md`.
* Do not touch `src/collision.c`, `src/objcoll.*` except through the existing `coll_trace`/`coll_set_extra` API.

## Risks

* Driving feel depends on the ground adapter (adaptation 3); a wrong depth law gives a jittering or launching truck. Mitigated by the equilibrium test and the call budget; real feel is the user's boot judgment.
* CPU: 30+ traces per awake vehicle tick at a 16 fps baseline (M8 not done); `VEHICLE_POINT_LOD` is the fallback.
* VRAM: vehicle mesh textures were the reason for cards; unmeasured. Mitigated by the per-vehicle figure in P-B1 and the texture-drop rule.
* `CAMPAIGN_VERSION` 5 forces a rebuild of every `.dccp` (the loader rejects any other version). Saves are already tied to the package id, so a rebuild already refuses older saves; no new break (D2). Worst-case a30 save size is a hypothesis measured in P-A3.
* 256 spawns, outdoor terrain, cluster A* only: AI performance unproven; a30 outdoor fps unmeasured.
* Skipped ops make parts of a30 inert (no dialogue, no dropship riders until C, no cutscenes); the audit file lists them. Silent deadlocks are the main danger: the single polarity rule of D1 plus the gated-wait list test and a host route test that reaches the cave guard against it.
* Concurrent edits to `level.c`, `convert_models.py`, `convert_campaign.py`; each phase must rebase on the current file text, not these notes.
* The `DCVS` side blob key `0x20000000 | antr` is unverified against `tests/test_fp_rigs.py` and `GRAPH_SIBLINGS`; P-B1 checks first. The Chief's antr may lack enter animations for the Warthog seats (then OpenCE could not enter either; the baker fails the build).
* Ground adapter, start-solid normal, one sweep pass instead of four, and no wall spring are departures that affect driving feel; the unit tests bound them, the user's boot judges them.
* Vehicles are not solids for on-foot units (adaptation 12).
* Halo-64 shows only a 600-triangle policy and no per-vehicle numbers; Warthog quality at 600 triangles with 18 nodes is unmeasured.

## Follow-ups

F1 vehicle weapons and gunner firing (weapons.bin bump); F2 run-over/vehicle health/hit tests; F3 in-level cutscene path for a30 (`cutscene_intro`, `cutscene_bridge`, extraction); F4 dialogue/music/aivox for a30 trimmed like a10; F5 AI vehicle entry
(`ai_go_to_vehicle`, `action_vehicle.c`) and marines in the Warthog; F6 Banshee/Ghost/Scorpion player vehicles (M11); F7 vehicle sounds; F8 seated Chief and rider clips; F9 water; F10 b30/b40 reuse (same converter, `DCVH` per map); F11 vehicle pose in the VMU save; F12 vehicle collision model as a solid for on-foot units; F13 un-flip action once the `approach_type` -> `upending_type` evidence exists.

## Decisions the user must make

1. Vehicle mesh budget: Halo-64's 600 triangles one LOD (spec default, plus a 250+ triangle far geometry) or a higher budget (1000-1500) with a measured VRAM/vertex check.
2. How the first Warthog arrives before the Pelican exists: (a) spec default, `object_create` puts it at its scenario placement and physics drops it, labelled departure; (b) hold a30's vehicle section until P-C2.
3. Dropship waves before P-C3: do nothing (waves never arrive) or place the encounter at the landing flag (needs yes).
4. Skip and log `cutscene_intro` and `cutscene_bridge` in v1, or block a30 until an in-level cutscene path exists.
5. Enter/exit on the reload button (no new binding) or a new binding (HALOCFG change).
6. Driver invisible in v1 (spec default) or spend RAM on the seated clip.

## Definition of done: what the user can do on the dev image (A + B; C listed separately)

On `out/halo-dce-dev.cdi` (never promoted by the agent):

1. Pick Halo (a30) from level select. No "ALPHA: MAP ONLY" banner. The mission starts through `mission_a30`; `runtime_audit.json` lists skipped ops (cutscene, dialogue, dropship riders, until C).
2. Marines and covenant waves of `first_*`, `lz_search`, `cave_floor` spawn from their scripts and fight; checkpoints save at the `save_*` volumes and revert on death.
3. After the scripted trigger the `jeep` Warthog exists as a textured low-poly mesh (about 600 triangles, no card), sits on the ground, pose reacts to steering and suspension.
4. Walk up, see the prompt, press the action button: the player is in the driver seat, view switches to the chase camera, the Chief and weapon are hidden. Throttle with forward/back, steer by looking, jump brakes.
5. The Warthog climbs and drives the a30 terrain under the same mass-point forces as OpenCE (15 points, 0.255 wu/tick top speed, 180 deg/s steering rate limit 30 degrees), can tip over (the un-flip action is deferred: MISSING evidence), coasts to rest and wakes as OpenCE; action button exits beside the vehicle.
6. `objective_cave` completes when the player sits in `w-driver`; save volumes and `mission_cave` proceed.
7. Honest remainder at the end of A + B: Pelican delivery (jeep2/jeep3), dropship passengers, extraction and `game_won`, banshee pilots, gunner fire, dialogue and cutscenes are not there; the map cannot be completed until P-C2. Part C done adds: Pelican brings the jeeps, extraction Pelican takes the player and ends the map (`game_won`), dropships land with riders, banshees fly their command lists.

Verification: host tests above; ELF and dev image via `.\tools\build-game.ps1` to `out/halo-dce-dev.cdi`; report test output faithfully; the user boots; never promote.

## Review log (critic review, 2026-10-17; every cited OpenCE function re-read before the change)

| # | Defect | What changed |
|---|---|---|
| 1 | `unit_find_nearby_seat` distance, requires_driver, x1.5, eviction | Evidence row rewritten from the source: distance from the PLAYER bsphere centre to min(entry, seat marker); bit 9 `requires_driver`; exact x1.5 rule; occupied = AI eviction only; D5 seat flags and D8 updated; own-antr label gate bypass explained (baker flags not_enterable). `unit_overcharged` not read: MISSING. |
| 2 | `unit_get_seat_entrance_point` marker name and replacement | Marker is `enter-hint` and not a distance input; entry point = seat marker x enter-animation root; seat has `enter_offset[3]` baked; enter-hint dropped; 0.6/1.3 wu host test added; baker fails if the Chief lacks the enter animation (MISSING until P-B1). |
| 3 | `vehicle_test_seat_list` substring | Corrected to `_stricmp` exact plus occupant in list (evidence, D4, D8, D12, P-B5 test `w-driver` vs `driver`); substring only for unload/load_magic. |
| 4 | `hs_wake` counter | `hs_wake` re-read: sets `sleep_until = 0` on a live thread, never queues. D2 now models exactly that (dormant bit vector, no counters, no `CAMP_P_WAKE`); a10-only counter fallback listed as a hypothesis-driven escape. |
| 5 | a10 byte-identical contradiction | Gate stated per phase: P-A2 byte-identical against a golden captured at phase start (HEAD + dirty state recorded, skipped when unset); P-A3 replaced by route-test/audit gate plus rebuild of all ten `.dccp`; P-A4 compared to a golden from the end of P-A3; P-B1 a10 pak hash test. |
| 6 | Decision 4 / save premise | Decision 4 removed and the rest renumbered; D2, Risks and adaptation 10 reworded (saves die on any package rebuild already; `CAMPAIGN_VERSION` is the dccp format). a30 save size estimate and test added; quit-while-seated and `created` jeep rule defined in D11 (F11 for pose). |
| 7 | DCVH layout sizes | Recomputed by summing: header 52 (10 offsets, material_count replaces flags), type 184 (camera_fov dropped, lod_cutoff[5] added), physics 152, point 60 (not 64), powered 28, suspension 12, seat 152 (140 + enter_offset 12, enter marker index removed), camera track 108, material 20, placement 44. Constants asserted in the writer and in `test_export_vehicles.py`. |
| 8 | Camera files and 3D control points | MISSING stub file replaced by `following_camera.c camera_track_splut` + `uniform_cubic_spline_vector3d`; all three components baked (108 B); hermite only after an equality test; FOV fixed 70 degrees and `camera_fov` dropped; `unit_camera_get` seat-flag selection kept as HYPOTHESIS (not re-read). |
| 9 | Ground adapter | Start-solid fallback uses `t.normal` or (0,0,1) because `push` is horizontal only; lateral contact assigned to the sweep with a declared difference; tests for a point 0.05 wu under a floor and a wall. `collision_features_test_point` and the feature filter not re-read: MISSING. |
| 10 | Sweep and rest | Rewritten from `physics_update_new`: worst hit per pass, epsilon 0.03125 fallback, `t` clamp, `(t-1) n.v` velocity fix, `ang *= t`; rest needs all points at rest, >= 3 on ground, no volatile surface; v1 keeps one pass with a slope/wall test. |
| 11 | Material scales, water | `physics_compute_new` re-read: scales apply to all materials; baked `material` table applied in v1; a30 `matg` values still MISSING (P-B1 dump); water behaviour stated (drive through, no buoyancy). |
| 12 | LOD thresholds | Invented pixel numbers removed; rule derived from `render_model` (cutoff[0] cull, slot loop), per-type `lod_cutoff[5]` baked, table in the report, Halo-64 difference declared. |
| 13 | Flip, rest branch | `upending_type` confirmed never assigned; flip is MISSING evidence and deferred (F13); `upending_type/ticks`, `stop_time` (15 confirmed), `seat_power[2]` added to `vehicle_t`; `slowly_stop_vehicle` re-read and added to D6 with a test. |
| 14 | `begin_random` | Real cyclic-start rule documented and emitted as such; no departure. |
| 15 | `game_safe_to_save/speak` | Real conditions replace `saving/busy`. Correction to the review: `vehicle_moving_near_any_player` (re-read) only counts players NOT parented to a vehicle and vehicles within 10 wu moving at >= 1/30 wu/tick, so a moving vehicle beside an on-foot player defers a save and driving does not; P-B5 test written accordingly. |
| 16 | Skipped-op default conflict | ONE rule in D1: polarity-computed proceed value in gating contexts, table constant (default 0) elsewhere; gated-wait list test; D3 reduced to a pointer. |
| 17 | `game_tick` order | `recorded_animations_update` added between `hs_update` and `objects_update`; D11 notes the port's order. |
| 18 | a30 vehicle counts | c_dropship 14 (not 16); counts from `inventory.json` palette index re-derived (4/4/4/14/5/0 = 31); all 31 carry a name index in the inventory (review said 10 unnamed; not found, rule for unnamed kept); the "16 `*_cship`" squad count is flagged unverified; peak concurrency census added to P-A1. |
| 19 | `VEHICLE_MAX` | Provisional, sized from the P-A1 census; table-full eviction and retry rule defined. |
| 20 | vehicles.bin vs a10, GRAPH_SIBLINGS | `export_vehicles` runs only for a30 (a10 gets no file); a10 pak hash test; `DCVS` container chosen now, `0x60000000` dropped; `test_fp_rigs.py` read is the first P-B1 step. |
| 21 | Throttle semantics | `physics_variable_speed_update_seek` re-read: throttle is the target speed in wu/tick; partial-throttle tests and the action-to-throttle mapping (docs/CONTROLS.md) added. |
| 22 | Button priority | `player_set_action_result` re-read: higher `action_result` wins, equal picks the nearer, flip always wins; exit on press edge; test with a weapon nearby; enum order MISSING until P-B4. |
| 23 | No vehicle collision for on-foot units | Declared adaptation 12 / D14 with F12; exit never lands inside the bounding box. |
| 24 | Sim gating and CPU | Settle-on-create, mid-air rule, per-frame trace budget, timing proxy, Halo-64 half-rate option named in D13 with its OpenCE difference. |
| 25 | Disc/RAM/VRAM budget | Budget table added with build-time thresholds; the audio trim is declared out of scope for the dev image (F4). |
| 26 | SH4ZAM names | Names verified in `third_party/sh4zam/include`; `shz_mat3x3_transform_vec3(+_transpose)`, `shz_quat_transform_vec3`, `shz_vec3_cubic_hermite` named; the `shz_mat3x3_t` entry replaced; fallback clauses removed except `rotate_vectors3d_by_angular_velocity` / `physics_variable_speed_update`. |
| 27 | Phase tests and done conditions | Every phase P-A1..P-C5 now lists test files and an observable done condition; a dev image step added after P-B3; P-C1 error bounds set; P-A5 default and interim split. |
| 28 | Object names / double create | `CAMPAIGN_MAX_OBJECTS` check, unnamed placements, create-on-existing no-op and `create_anew` rule added to D5 and D12 with a test. |
