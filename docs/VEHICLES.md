# Vehicles (a30 gameplay vehicles)

Status 2026-10-18: **P-B1 (export), P-B2 (the Warthog solver, `src/vehicle.c`), P-B3 (placement and drawing), P-B4 (driver mode), P-B5 (scripts) and P-B6 (checkpoint, save, perf) done.** The data a driver needs is baked and measured, a Warthog drives on the host, the game creates,
simulates and draws the Warthogs of a30 as meshes, and the player can walk up to one, board it, drive it with the chase camera and get out and the a30 scripts see it (seat tests, volume tests, enter / exit, rider freeing, the save rule: "Scripts"; checkpoint, save and the trace budget: "Checkpoint, save and performance"). A dev image with a Warthog beside the player's start exists (see "Driver mode"); the agent never boots it. Plan, evidence and review log: [plans/vehicles/SPEC.md](plans/vehicles/SPEC.md). OpenCE
(`D:/Workspace-Claude/game-decomps/xbox/OpenCE/source`) is authoritative; every departure below has its Dreamcast constraint. Roadmap: [ROADMAP.md](ROADMAP.md) "Vehicles and a30".

User rulings (2026-10-18): a gameplay vehicle is a textured mesh of about 600 triangles with a far version, never a card (Halo-64 policy); the first Warthog is created at its
scenario placement and physics settles it; enter and exit reuse the action / reload button; the driver is drawn seated (his clips are baked, RAM measured).

## What a map needs to have vehicles

A map whose campaign module (`tools/assets/campaign_maps/<map>.py`) sets `VEHICLES = True` (a30 only). `build_map.py` then passes `--vehicle-lod` to `convert_models.py`,
`--vehicles` to `convert_anims.py` and runs `export_vehicles.py` (step `vehicles`, after `anims`); `stage_map` copies `vehicles.bin`. a10 and every other map convert as before
(a10's `models.pak` and `anims.pak` are byte-identical to the pre-phase files: `tests/test_a10_pak_unchanged.py`, `A10_PAK_GOLDEN=<dir>`), the cutscene vehicles of x10 / x20 / x30 are meshes by default like every kind (cards only where the editor marks Card; 2026-10-18, IMPOSTORS.md),
and the runtime treats a missing `vehicles.bin` as "no gameplay vehicles".

```
python tools/assets/build_map.py --map a30 --only models,anims,vehicles      # then build_a10.py --stage-only / tools/build-game.ps1 as for any map
python tools/assets/export_vehicles.py --map a30 --report-only               # the budget report without writing
```

## Files

| File | Where | What |
|---|---|---|
| `vehicles.bin` `DCVH` v1 | `assets_build/a30/`, staged to the disc | types, physics, mass points, powered points, suspension rows, seats, placements, camera tracks, ground material scales. Field by field in the `tools/assets/export_vehicles.py` docstring and SPEC D5; 14,824 B on a30. `vehicles.json` (decoded twin and budget report) stays on the PC. |
| `models.pak` | `DCMD` | the five placed palette vehicles (warthog, banshee, pelican, c_dropship, lifepod_entry) are converted by the vehicle policy: the `low` slot (Halo-64 preference low, super low, medium, high, super high), 600 triangles near, a far geometry of at least 250 triangles (40% of the near one) that keeps its textures; no DCMD format change. |
| `anims.pak` `DCVS` | key `0x20000000 | antr` | kind 0: the vehicle graph's steering / ground-speed / suspension clips; kind 1: the seat clips of a rider graph (cyborg, marine, grunt, elite). The graphs themselves are normal `DCN2` (`0x80000000 | antr`) with the model's own nodes (the Warthog antr has no node list) and an identity `DCAR` map. [ASSETS.md](ASSETS.md) has the layout. |

## OpenCE behind the data

| Source | What it fixes |
|---|---|
| `units/vehicles.c` `vehicle_update`, `vehicle_update_animation`, `models/model_animations.c` `aiming_screen_apply` | speeds, turn limits (degrees in the tag, radians in the file), the animation slots (steering 0, ground-speed 5) and the steering grid |
| `physics/physics.c` `physics_compute_new`, `compute_ground_plane`, `get_material_type` | the 15 Warthog mass points (`mass_point_definition->mass`), the ground scales per material type (a30: only ice, friction 0.125), the volatile bit (not a material property: breakable surface or a non-scenery hit) |
| `units/units.c` `unit_get_seat_entrance_point`, `unit_find_nearby_seat`, `models/model_animations.c` `animation_get_root_matrix` | seat labels (exact, case-insensitive), the enter clip (seat animation 7) whose node 0 frame 0 translation is `enter_offset`, the not-enterable rule |
| `units/unit_definitions.h` `unit_seat`, `unit_camera`; `camera/following_camera.c` | per-seat camera tracks (the first only; nine control points, all three components kept) |
| `models/models.c` `render_model`, `models/model_definitions.h` | `detail_cutoff_pixels[5]` by index (0 super low .. 4 super high), baked as `lod_cutoff` |

## Dreamcast departures (constraint, smallest adaptation, what remains different)

1. **Vehicles are meshes of about 600 triangles, never cards.** 8 MB VRAM and the 12,000-vertex object budget. OpenCE draws up to the super high slot (the Warthog's is 5,640 triangles). The decimator leaves the Warthog at 558 near / 408 far (not 250: its node seams stay locked so the wheels do not detach), the Pelican, c_dropship and lifepod_entry only fit 700 with their seams free (601 / 617 / 603 near).
2. **The seated Chief costs an index, not clip data.** `convert_anims.py` already bakes every clip with data, so the cyborg graph (778,168 B) holds the Warthog seat clips (27 clips, 86.2 KB of it); `DCVS` kind 1 adds 396 B. Remaining difference: no hand IK on the steering wheel, only the first weapon class' seat idle. His mesh (~1.2k triangles near) joins the triangle budget of the player's vehicle (P-B3 re-derives the gate).
3. **Ground contact, sweep passes, volatile surfaces, water, vehicle-vehicle contact, slipping and crash effects** are P-B2 / D7 adaptations (SPEC "Dreamcast adaptations" 3 to 5), listed with their constraint in "The solver" below. No point is treated as volatile (OpenCE: breakable surface or a non-scenery hit).
4. **`lifepod` (palette entry, no a30 placement) keeps the old FAR_ONLY conversion**; the decimator cannot bring it under 700 near triangles (1,652 with the seams free) and nothing creates it.
5. **Only vehicles the map places or scripts create get the policy.** Physics of Pelican, c_dropship, lifepod_entry and lifepod is the old `radius > 0` path (`type_flags` bit 0): baked, not simulated before phase C.

## Measured (a30, `export_vehicles.py` report)

| Vehicle | near / far triangles | seats (enterable) | textures | notes |
|---|---|---|---|---|
| warthog | 558 / 408 | 3 (3) | 155 KB (was 43 KB; hull 512 px, tires and chain gun 256 px, `convert_bitmaps.py` VEHICLE_TEXTURE_LIMIT 512, Warthog budget 256 KB) | 15 mass points, 2 powered, 4 suspension rows, mass 5000, COM (0.107, 0, 0.322), cutoffs 0/50/80/120/250 |
| banshee | 181 / 181 | 1 (1) | 22 KB | 22 mass points, 2 powered |
| pelican | 601 / 370 | 12 (2) | 29 KB | old physics (radius 4.0) |
| c_dropship | 617 / 346 | 14 (0) | 15 KB | old physics |
| lifepod_entry | 603 / 348 | 2 (0) | 29 KB | old physics |
| lifepod | not converted (4,378 stored) | 1 (0) | 22 KB | no placement |

Vehicle textures 379 KB in a30_a and 301 KB in a30_b (were 139 / 109 KB; limit 1 MB); vehicle models + bitmaps 580 KB (limit 6 MB); vehicle anims +40 KB (limit 256 KB); `vehicles.bin` 14.5 KB (limit 64 KB). The build fails above any of them.

## The solver (P-B2, `src/vehicle.h` / `src/vehicle.c`)

Portable and pointer-free (no KOS, no PVR); the world comes in through `vehicle_world_t.trace`, the data from `vehicles.bin` through `vehicles_load` (which refuses another magic or version, a table past the end, rows out of range, and a
simulated type without mass or ground depth). `vehicles_update` is one 30 Hz tick of every created vehicle; `vehicles_advance` is the fixed-step wrapper (4 ticks at most). `vehicle_t` is 188 B, `vehicles_t` 1,920 B (limit 4 KB, static assert).
Only a jeep with the new mass point physics is simulated (the Warthog); the Banshee, Pelican, c_dropship and lifepod types are created and tracked but stay where the scenario puts them until phase C.

OpenCE traced for it (read again from `D:/Workspace-Claude/game-decomps/xbox/OpenCE/source`; SPEC "OpenCE evidence" has the rows):

| Port function | OpenCE source |
|---|---|
| `vehicle_tick` | `units/vehicles.c vehicle_update`: control copy (`unit_update`), brake flag, `steering_angle = atan2(dot(left, desired), dot(desired, forward))`, speed seek (the throttle IS the target speed), slide seek, jeep turn = position seek, the five wake flags, physics unless at rest, `stop_time = 15`, else `slowly_stop_vehicle` + `update_suspension` |
| `speed_update`, `speed_seek`, `position_seek` | `physics/physics_variables.c physics_variable_speed_update(_seek)`, `physics_variable_position_update(_seek)` (hand written: no SH4ZAM equivalent) |
| `compute_forces` | `physics/physics.c physics_compute_new` (ground normal force `M (g/depth * d - v.n * damp)`, ground friction on `mass_point_definition->mass` with the powered tyre drive weighted by `alignment^2 * fraction^2`, `friction_evaluate`, air friction, gravity, material scales) and `update_human_jeep_physics` (front tyres steered `+turn`, rear `-turn`: CONFIRMED from `matrix4x3_rotation_from_quaternion` + `matrix4x3_transpose`) |
| `physics_step` | `physics/physics.c physics_update_new`: `a = F / M`, `alpha = F Iinv F^T torque`, rotate by the angular velocity, the front-facing sweep of every point with the epsilon and `v += (t-1)(n.v) n` rule, the at-rest decision (`vehicle_rest_test`), `compute_airborne_ticks` |
| `slowly_stop`, `suspension_update` | `slowly_stop_vehicle` (x0.835, 15 ticks), `update_suspension` (shift = `clamp(2 (1 - t))`, byte low pass) |
| `vehicle_create` | `vehicle_new` (+ `bounding_radius * 0.5` on z), `object_new_from_scenario` (a live name is a no-op) |

Math is SH4ZAM everywhere (vectors, the body frame and inverse inertia as `shz_mat3x3_t`, the angular step as a quaternion pair, `shz_sincosf`, `shz_atan2f`, `shz_sqrtf`, `shz_fmodf`); the quaternion pair equals the axis-angle matrix of
OpenCE to 7e-6 on 2,000 random cases, so no hand loop was needed. The only hand-written maths is the two seek rules above. Both DC math flag sets (`-ffast-math -ffp-contract=fast -fno-math-errno`) and strict math compile warning-free and pass.

### Departures in the solver (constraint, smallest adaptation, what remains different)

1. **Ground contact is one vertical point ray, not OpenCE's feature query.** `coll_trace` has no feature planes and no penetration depth, samples a sphere as 14 points, and reports a miss for a sample that starts inside solid. The ray runs from
   `p + z*radius` down to `p - z*max(radius, suspension reach)`; `depth = radius - h*n.z`. Equilibrium: depth sum 0.1500 for `ground_depth` 0.15, net force 0. Remaining difference: no contact at an edge or step until the ray under the tyre centre
   hits; walls have no spring (the sweep stops the body).
2. **One sweep pass instead of four** (CPU). After it the corrected velocity and position are applied (OpenCE would test again and, if all four passes hit, not move). A 20 and a 40 degree ramp at top speed and a wall: no point through the surface.
3. **No volatile surfaces, no water, no vehicle-vehicle contact, no slipping or crash effects, no upending/flip** (not in the v1 scope or no evidence: SPEC D14, the flip mapping is MISSING in the source).
4. **Suspension bytes come from the tyre ray** (no 4 extra rays); visual only. Initial bytes 0 as `vehicle_reset`.
5. **Simulation set** (CPU): only occupied vehicles and the `VEHICLE_MAX_AWAKE` 2 nearest not-at-rest vehicles inside `VEHICLE_SIM_RADIUS` 60 wu run physics; a vehicle outside holds its pose, one created outside is dropped to the ground with one trace
   and starts at rest, and an airborne one keeps simulating for up to 60 ticks (so it can exceed the awake limit, SPEC row 64). Kinematic types are not raised by `bounding_radius * 0.5` at create.
6. **A resting Warthog can sleep about 0.03 wu above its equilibrium**, because the OpenCE thresholds accept it while it rises through the equilibrium and the 15 tick coast-down carries it up (same as OpenCE as far as read; SPEC row 61).

### Tests and numbers

`tests/vehicle_test.c` (2,597 checks since P-B4, run on a fixture packed from the Warthog rows and on the real `assets_build/a30/vehicles.bin`), `tests/vehicle_timing.c` (the a30 Warthog placements dropped onto the real collision BSPs),
`tests/test_vehicle.py` (builds and runs both, plus source rules). Speed 0 to max in 93 ticks, max to 0 in 24, throttle 0.1 / 0.5 / 1.0 settle at 0.1 / 0.255 / 0.255, turn to 30 degrees in 5 ticks, full-throttle ground speed 0.234 (tyre speed
0.255), left look yaws left, brake stops, ice (scale 0.125) is 4 times slower to speed up, at most 30 traces per tick, no NaN in 10 s of random input. On the real BSP the grounded placements settle in 50 (a30_a, placement 9) and 36 ticks
(a30_b, placement 29); the Pelican-airlift placements 21 and 22 have no ground below them (phase C) and are skipped. Cost: 0.004 to 0.007 ms per driven tick on the host, 30 traces; the Dreamcast figure the test prints (about 0.1 to 0.2 ms
per tick) is a x25 extrapolation, a HYPOTHESIS until the user profiles it.

## Placement and drawing (P-B3)

A vehicle exists when the campaign's object bit for its name says so: `object_new_from_scenario` (OpenCE `objects/objects.c`) creates a placement at level load unless it is `not placed`, a script's `object_create` /
`object_destroy` decides after that. The compiler already turned those ops into `CAMP_OBJECT` with the object name index and the doors already use `campaign_object_alive`, so the level reconciles `vehicles_t` against that bit every
frame (`vehicles_reconcile`); there is no new event. All 31 a30 placements are `not placed`, so a vehicle appears when its script creates it (the first Warthog, `jeep`, after the first six waves of `mission_first`, at its scenario
placement, where physics settles it: the user's ruling).

| Port (`src/level.c`, `src/vehicle.c`) | OpenCE |
|---|---|
| `vehicle_defs_load`, `vehicle_models_load` (one `load_slot` per simulated type that this BSP's placements use, `card_tried` / `motion_tried` set so no atlas is ever loaded for it) | `object_definition` load; cards are the port's opt-in (editor Card) adaptation |
| `vehicles_reconcile`, `vehicles_frame` (reconcile, then `vehicles_advance`, after `devices_refresh_poses` and before `gameplay_update`) | `object_new_from_scenario`, `game_tick` order (`objects_update` carries the vehicle physics) |
| `vehicle_node_pose` (model origin `com - F * center_of_mass`, the steering grid cell, the wheel and suspension values), `pose_vehicle` (default node orientations, steering, ground-speed, the four suspension overlays) | `object_compute_node_matrices` (`T(position) R T(-center_of_mass) T(origin_offset)`, origin offset zero on all six), `vehicle_preprocess_node_orientations`, `aiming_screen_apply` |
| `vehicle_lod` (nothing under `detail_cutoff_pixels[0]`, the near mesh from `[1]`, else the far one) | `models/models.c render_model` |
| `sync_vehicle_placements`, `vehicle_seats_setup` (the Chief at the seat marker in the seat's baked idle clip) | `unit_enter_seat` / `object_attach_to_marker` |

The Warthog is posed at any range (a parked one far away keeps its wheels, like an open door), drawn out to the far plane, and culled or reduced only by the pixel cutoffs; the player's own (an occupied) vehicle is never culled and always
near, and under list pressure an unoccupied one drops to the far mesh. The VERBOSE overlay has a `VEHICLES` row: live and seated vehicles, the triangles they and their riders drew this frame, the solver traces, evictions, refused creates
and `verts left`.

### Dreamcast departures of this phase (constraint, smallest adaptation, what remains different)

1. **Only simulated types exist.** The Pelican, c_dropship, Banshee and lifepod_entry are kinematic phase C types and their scenario positions are carrier starts (`jeep2` and `jeep3` sit under their Pelican with no floor below, the
   timing test skips them for that reason). No model is loaded and nothing is created for them; their `object_create` is a state bit. A script that creates `jeep2` / `jeep3` before phase C gets a Warthog that falls from that placement.
2. **Vehicles are in the checkpoint since P-B6** ("Checkpoint, save and performance"). A BSP switch and a new game still empty `vehicles_t` and the reconcile recreates every vehicle the campaign state keeps alive at its scenario placement; a revert
   puts the saved table back after its BSP load. The saved game (VMU) keeps no vehicle poses.
3. **LOD.** The near mesh is the baked `low` slot (`VEHICLE_NEAR_SLOT` 1, every placed type; the file has no field for it). The diameter is `2 * radius * focal / distance` in pixels of the 640 wide reference (OpenCE uses the view depth);
   the occupied vehicle is exempt from the cutoffs (OpenCE would cull a Pelican under its cutoff[0], the player's vehicle must not vanish).
4. **The seated Chief** is the player body model in the baked `W-<seat> unarmed idle` clip (looped by the game tick) at the seat marker of the posed vehicle; since P-B4 he also plays the baked enter and exit clips ("Driver mode"). Not drawn: the hand IK on the wheel
   (no IK solver in the pose path), the acceleration and aim overlays.
5. **Dev preview** (`DC_VEHICLE_PREVIEW=1` at staging writes the empty file `a30/vehicle_preview.flag`): the Warthogs of each BSP that have ground below exist from the load; the first of a30_a is put **across the bridge** (since 2026-10-19; it stood 9 wu ahead of the start, which is the downed pod `pod_of_death`, and could not be driven away from there): world (-234.0, -5.0), ground z 31.0 found by the downward `coll_trace` (accepted within 1.5 wu; otherwise, or for any start but the a30 one (31.6467, -103.456), the old 9 wu rule, side on, is the fallback), facing west (yaw pi, the way the route goes on). That is the west ledge of the chasm that the `bridge` machine (tag 1924 `torpedo_bridge`, (-189.35, -5.0, 30.16), model x axis = world x, 72 wu long) crosses, 8.6 wu past the arm's end (-225.5), at the mouth of the corridor to `cave_floor_exit`. Empty since P-B4, the player boards it. **Not reachable in the port yet:** the bridge starts retracted (device group `bridge_control_position` 0; only the unported control `bridge_control` (F1) or `cutscene_bridge` sets it to 1, OpenCE `device_machines.c`) and a non-door machine has no collision (`doorcoll.pak` of a30 is empty, [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) Devices item 8), so the 31 wu gap (floor z -17) cannot be walked or driven over. Smallest OpenCE-faithful fix: bake the torpedo_bridge `coll` tag into the device collision pak (`convert_door_collision.py` filters on `\doors\`) and give the control its F1 behaviour so the group goes to 1. Test: `tests/test_vehicle_draw.py PreviewFarSideTests`. A port diagnostic so a dev image can show a posed Warthog without six waves; it is off in a normal build and removed by the next restage. P-B5 added the real script path (`object_create @jeep` of `mission_first`) but that runs after the six first waves, so the preview stays as a diagnostic (the script's create is then a no-op).
6. **SH4 compiler.** `vehicle.c` was host tested only in P-B2; the sh-elf gcc 14 cannot compile `shz_quat_transform_vec3` (fixed fr0..fr15 asm) inlined into the mass point loop (internal compiler error in the reload pass), so the tyre
   steering is `shz_vec3_rotate_z` in a noinline function and the per point work is `point_forces`. Same numbers (2,467 checks on the fixture and on the real a30 file); no behaviour change.

### Measured (host) and the budget gate

| Scene | Triangles | Object vertices (of 12,000) |
|---|---|---|
| the player's Warthog near 558 + the seated Chief 1,379 + two Warthogs far 2 x 408 | 2,753 | 8,259 (68.8%) |
| three Warthogs, nobody seated: 558 + 2 x 408 | 1,374 | 4,122 (34%) |

The gate (SPEC D9, re-derived: the P-B1 gate of 2,300 had "driver none") is 3,000 driving and 1,500 parked, asserted in `tests/test_vehicle_draw.py` from `models.json`. Driving leaves 3,741 object vertices for actors, props and pickups.
RAM: `vehicles_t` 1,912 B (1,920 B since P-B4), the seat table 3.6 KB, the Warthog model 56 KB, no new graph data (the Chief's seat clips are in the resident cyborg graph: the index is 396 B); VRAM: the Warthog's 43 KB of textures. The `verts left`
before and after, and the real frame cost, are for the user to read on the dev image (HYPOTHESIS until then).

**Open item for the user:** the Chief has ONE geometry of 1,379 triangles (no far version), so a seated driver is 51% of the vehicle scene. If the profile shows the object share is too tight while driving, the options are a decimated
seated-body copy of the Chief (a change to his model, like the vehicle policy) or drawing him only inside a distance; neither is coded.

### Pose bug of the first dev image (fixed)

Symptom (screenshot): chassis right, the four tyres as dark discs far to the sides and ahead, the turret far up and right with a thin streak to it. Cause: `bake_graph` baked the vehicle graph with the machine rule (`overlay_offsets`:
keep every node whose default is not the identity). A vehicle clip's default data is the node's whole rest pose, so every overlay (steering, ground speed, suspension) ADDED each node's bind translation and re-applied its bind rotation:
children sat at twice their parent distance, the chassis root was lifted 0.42 wu, and the vertices blended between two nodes were stretched into the streak. OpenCE `models/model_animations.c overlay_animation_apply[_continuous]` reads frame
data for the nodes flagged in the antr only (rotation multiplied, translation added) and never the default data. Fix: `convert_anims.py bake_values(tag_flags=True)` for vehicle graphs keeps exactly `Anim.rot_flags / pos_flags` (steering
10: nodes 6, 9-12 rotation; ground speed 9: 14-17; suspension 5..8: arms 2-5; no translation anywhere on the driven clips). Evidence and guard: `tests/vehicle_pose_test.c` (real a30 packs: rest pose equals the bind pose to 1e-3 wu, centred steering moves
nothing, each overlay moves only its own nodes and their children, all 64 extreme combinations stay within 0.35 wu of the bind position). The Warthog is lower on its tyres than before by the 0.42 wu root lift. Door and other machine graphs keep `overlay_offsets` (a10 byte-identical, not re-measured against the same bug: open item).
Memory: the Warthog costs 43 KB of VRAM (0.5% of 8 MB) and about 56 KB model + 3.6 KB seat table of RAM; the HUD's VRAM 95% is the impostor card atlas preload filling towards `CARD_VRAM_RESERVE` (level.c), not the vehicle (HYPOTHESIS from the source and the budget report, not profiled).

### Look at it on a dev image

```
$env:CDI_OUT = "out/halo-dce-dev.cdi"; $env:DC_VEHICLE_PREVIEW = "1"; .\tools\build-game.ps1
```

Start a30 (the first section). A Warthog stands across the bridge, on the west ledge (see Dev preview, item 5; it was 9 wu ahead of the start, side on, until 2026-10-19) (empty since P-B4: walk up and board it, see "Driver mode"); its wheels hang at the suspension rest pose. The a30_b Warthog (`test_jeep_2`) is at its placement (-408, 45, 46) after the
BSP switch. Without the variable the flag is not staged and the game behaves as before (the first Warthog arrives with its script). To promote nothing changes: only the user copies `halo-dce-dev.cdi` over `halo-dce.cdi`.

Tests: `tests/test_vehicle_draw.py` (create / destroy / BSP / preview logic of `level.c` on the host against the real solver; the draw wiring; the staging flag; the gate), `tests/vehicle_test.c` `test_pose_and_lod`,
`tests/test_vehicle.py` (SH4 workarounds), `tests/test_scripted_impostors.py` (vehicles are meshes unless marked Card; gameplay `DCVH` vehicles never cards).

## Driver mode (P-B4)

Walk up to a Warthog, press the action button, drive, press it again to get out. `src/vehicle.h` / `src/vehicle.c` hold the portable part (seat choice, action priority, the enter / exit state machine, the exit spot, the
camera), `src/level.c` the glue (`vehicle_offer_update`, `vehicle_player_enter`, `vehicle_seated_input`, `vehicle_player_frame`, `vehicle_player_leave`, `vehicle_view_position`, the `render()` branch),
`src/controls.c` `controls_vehicle_map` the action map, `src/hud_game.c` `hud_game_vehicle_prompt` the prompts.

| Port | OpenCE (`D:/Workspace-Claude/game-decomps/xbox/OpenCE/source`, re-read for this phase) |
|---|---|
| `vehicle_examine_player` (`vehicle_offer_update` calls it once a frame for every vehicle within 10 wu of a player who is on foot) | `game/players.c player_examine_nearby_objects` (only a unit with no parent object examines anything) -> `player_examine_nearby_vehicle`: not dead, `up.k > cos(pi/2 - minimum_vehicle_flipping_angle)` (matg player control of a30: 45 degrees, so 0.7071), `!unit_overcharged` (`weapon_overcharged`: the primary trigger charging or charged), the unit's speed^2 < 0.01 and the vehicle's angular speed^2 < 0.01, then `unit_find_nearby_seat` |
| `vehicle_find_seat`, `vehicle_seat_points` | `units/units.c unit_find_nearby_seat` (the seat's `min(|entry - sphere centre|, |seat marker - sphere centre|) < 1.0`, the `requires_driver` bit 9, an empty label, `unit_can_enter_seat`, the x1.5 distance scale for a non-driver seat after a driver seat, the comparison `state > best_state || distance * scale < best_distance`) and `unit_get_seat_entrance_point` (entry = seat marker x the root matrix of the enter clip, frame 0: baked `enter_offset`) |
| `vehicle_action_offer` and the `VEH_ACT_*` enum | `game/players.c player_set_action_result` (flip always wins, an equal result wins when nearer, a higher one wins) and `game/players.h enum player_action_result` read in order: reload 0, pickup powerup 1, pickup weapon 2, exit vehicle 3, swap grenades 4, swap powerup 5, swap weapon 6, add weapon 7, **enter vehicle 8**, evict 9, touch device 10, flip 11 |
| `vehicle_enter`, `vehicle_exit_request`, `vehicle_exit_finish`, the `sync_vehicle_placements` clip choice | `units/units.c unit_enter_seat` (attach to the seat marker, `driver_object_index` / `gunner_object_index`, play seat animation 7), `unit_try_and_exit_seat` (a biped starts animation 8, refused while `unit_animation_busy`), `unit_exit_seat_end` (detach at the node 0 position of the clip) and `unit_update` (`driver_unit->unit.player_index != NONE || state != entering / exiting`: a PLAYER driver's control reaches the vehicle in every state) |
| the action button | `game/player_control.c` (the action control flag is the button level) and `units/bipeds.c biped_update` (a seated biped with the action flag calls `unit_try_and_exit_seat`) |
| `vehicle_seated_input` look | `game/player_control.c get_local_player_input_blob` (the matg look function times the SEAT's `yaw_rate` / `pitch_rate`, the on-foot rate where the seat gives 0) and `player_control_modify_desired_angles` (the seat's pitch range turned by the tilt of the vehicle, the pitch auto level eased in proportion to the vehicle's speed, then the delta, then the clamp) |
| `vehicle_camera`, `vehicle_camera_offset`, `vehicle_view_position` | `camera/following_camera.c following_camera_update`, `camera_track_splut`; `camera/observer.c observer_postcheck`, `observer_check_penetration`; `units/units.c unit_get_camera_position` (the parent vehicle's position, unless the seat names a camera marker); `math/real_math.h uniform_cubic_spline` |
| `hud_game_vehicle_prompt` | `interface/hud.c` `_hud_message_enter_vehicle` (arg 0 = the seat's `icon_text_index`, arg 1 = the vehicle's) and `_hud_message_exit_vehicle` (arg 0 = the vehicle's), both strings of the globals' alternate icon text; the hmt runs of `enter_vehicle` / `exit_vehicle` are in the default hud messages |

What the player sees and does:

* **The offer.** A parked Warthog with the player's body within 1.0 wu of a seat's entry point or marker (the Chief's pelvis height is estimated, see Differences), upright, still, and nothing overcharged: the HUD shows the
  `enter_vehicle` message ("Press <action> to <seat word> the <vehicle name>", e.g. drive the Warthog) and the action button no longer reloads or offers a weapon swap (enter outranks swap in the enum). The choice between the three seats
  follows `unit_find_nearby_seat`. A seat that is taken is never offered (OpenCE offers an AI occupant for eviction; the port has no eviction, and a player or script occupant is never stolen).
* **Enter.** The press (the edge, not the hold) takes the seat: the Chief climbs in with the baked enter clip (50 frames for the driver), the weapon is put away, the view becomes the chase camera at once. The player drives from the first
  tick (OpenCE copies a player's control in every animation state). The gunner and passenger seats can be taken too; nobody drives then and the gunner has no weapon (vehicle weapons are D14).
* **Drive.** Forward / back is the throttle (`controls_vehicle_map`: -1..1, analog on a stick; the value is the target speed in wu/tick, so more than 0.255 is full throttle), jump is the handbrake, the look turns the **facing** at
  the seat's rate (60 deg/s yaw, 30 deg/s pitch for the Warthog driver) and the truck **steers toward the facing** (holding the look stick right turns it right). Fire, grenade, melee, zoom and the two switches do nothing seated.
  The facing's pitch is held in the seat's range (-30 to +15 degrees) and eases toward its auto level (-18) while the truck moves.
* **The camera.** Third person, 70 degrees: the camera sits where the seat's first camera track says for the facing's pitch (`warthog_driver_loose`, nine control points, the cubic through four of them), turned by the facing's
  heading, looking along the facing, pulled in along one collision trace. The body of the player stays in the seat for the AI, the volumes and the saves; only the picture is the chase camera.
* **Exit.** The press on the action button (while not entering or exiting) starts the exit clip (26 frames); the player keeps the controls until it ends, then lands on the floor beside the seat: where the clip's last root frame
  puts him if that is beside the seat, else left of the seat, right, above, the seat itself, each tested for floor, head room and nothing solid between the seat and the spot. The weapon is readied again. A death or a destroyed
  vehicle throws him out at once. A checkpoint or a save taken while seated stores that same spot, so a revert puts him beside where the truck was.

### Differences from OpenCE (constraint, smallest adaptation, what remains different)

1. **No observer smoothing.** OpenCE moves the camera through `observer.c`'s polynomial (a 1 s transition when the unit changes, parameter timers on crouch and facing changes). It was not read for this phase; the port places the camera
   directly and cuts between the first person and the chase view. Not a Dreamcast constraint: **MISSING, open item.**
2. **One collision trace for the camera**, not `observer_check_penetration`'s five (the focus ray and four perturbed ones at the distance times `sine_region_angle`): CPU. The trace is a 0.1 wu sphere, a guess for the missing perturbation;
   the camera can clip a wall corner OpenCE's probes would see.
3. **Seats keep the vehicle's own tracks.** OpenCE's `unit_camera_get` uses the seat camera only for seats that are invisible, driver or third person camera; the Warthog's passenger seat (flags 96) would use the vehicle's own (empty) camera
   block and the globals' default track. The port gives the passenger the track its seat carries (the same one as the driver's), and every seat the third person camera. Passenger and gunner views are therefore not OpenCE's (the gunner's
   first person view needs the gun, D14).
4. **The exit spot.** OpenCE detaches the biped where the exit clip leaves node 0; the port uses that spot when it lies beside the seat and passes the floor / head room / wall tests, and searches left, right, above and the seat otherwise
   (vehicles are not solids for on-foot units in v1, adaptation 12, so the hull itself never blocks). Remaining difference: a body can stand inside the footprint of a Warthog if both sides and the clip spot fail.
5. **The seated body's position** for gameplay is the seat marker plus 0.30 wu up (eye), HYPOTHESIS; the player's bounding sphere centre for the 1.0 wu test is the middle of the pill, 0.35 wu over the sole. OpenCE uses node 0 (the pelvis)
   transformed by the tag's `bounding_offset` (-0.02, 0, 0), radius 0.45; the port has no node 0 for the player.
6. **The HUD exit prompt** is shown whenever the player is seated and not busy; the OpenCE code that sets `_player_action_result_exit_vehicle` was not found (only the hud.c reader), HYPOTHESIS.
7. **No un-flip** (F13), **no gunner or passenger weapons** (D14), **no AI eviction**, **no hand IK** on the wheel. A BSP switch while seated empties `vehicles_t` and
   puts the player on foot at the seat position (he falls to the floor; OpenCE would carry the vehicle with its occupants, the table does not travel between BSPs). Since P-B6 a revert puts the truck and the player in the seat back as they were
   ("Checkpoint, save and performance"); Continue puts him on foot beside the spot where the truck stood.
8. **Preview.** `DC_VEHICLE_PREVIEW=1` no longer seats the Chief (P-B3 did, to look at the pose): the preview Warthog stands empty beside the start so the player can board it. Still a port diagnostic, still off in a normal build.

Math: SH4ZAM everywhere (`shz_vec3_*`, `shz_mat3x3_transform_vec3`, `shz_vec3_cubic_hermite`, `shz_sincosf`, `shz_asinf`, `shz_sqrtf`, `shz_clampf`). Hand code: only the scalar bookkeeping (the look rates, the autolevel
blend, the seat comparison). `uniform_cubic_spline` is evaluated as the Hermite segment of the same interpolating cubic with the cubic's own derivatives at the segment ends (the finite-difference formulas for four equally spaced
points), so `shz_vec3_cubic_hermite` is used and the SPEC's equality test holds: the worst difference to OpenCE's Newton form is 1.9e-6 over 2,001 pitches on all four tracks. `shz_vec3_magnitude` / `shz_vec3_distance` are not used where
a zero can occur: their fsrra square root is NaN for zero (found by the host harness: a player standing still); the code takes `shz_sqrtf` of the squared form. `shz_vec3_cubic_hermite` sits in a noinline function so its fixed
registers do not meet the compiler bug of the quaternion transform (the sh-elf gcc 14 builds `vehicle.c` and `level.c` without a warning).

Sizes: `vehicle_t` 188 B (the two seat-phase bytes fit in the padding), `vehicles_t` 1,920 B; `vehicle_marker_t` 52 B x 8 types x 16 seats x 2 tables = 13 KB of statics in `level.c`; the seat clips cost no data (the cyborg graph has them).

### Tests

* `tests/vehicle_test.c` (2,597 checks on the fixture, the same on the real `assets_build/a30/vehicles.bin`): action priority in both orders with a weapon nearby, seat selection (0.6 wu beside the door passes, 1.3 fails, 0.99 / 1.01, the seat marker
  alone, not enterable, no marker, empty label, `requires_driver`, taken seat, `enterable` 0, the x1.5 scale both ways, distance 0), the examine preconditions (player speed, vehicle spin, tipped, not enterable), the enter / exit
  state machine (driving while entering, busy refusals, driver / gunner slots, one player body, destroyed vehicle), the exit spot (left, right, above, seat, hint accepted and rejected, never inside the hull), the camera
  (control points 0..8 reproduced, the first / last values of `warthog_driver_loose`, hermite against OpenCE's `uniform_cubic_spline` on four tracks, the position formula at six facings, a camera marker, no track, a wall pulling the distance in).
* `tests/test_vehicle_draw.py` (15): the glue of `level.c` copied into a host harness over the real `vehicle.c`, `controls.c` and `anim.c`: the prompt and its arguments, a weapon-charged player refused, walking away and a running
  player, enter, the body following the seat, three seconds of full throttle, steering by looking (the truck turns right when the look is right), the handbrake, the chase camera behind the truck, the checkpoint eye outside the seat,
  exit on the press edge with the weapon readied, a death in the seat, the vehicle destroyed under the player; source rules for the wiring (press edge before the seated branch before the walking block, no weapon / pickup / footstep seated,
  the swap stands down, the chase camera first in `render()`, the saves) and for the math.
* `tests/controls_test.c` (`test_vehicle_map`, run by `tests/test_hud.py`): the action map on the dual stick and keyboard schemes.
* `tests/test_export_vehicles.py`: the two `icon_text` fields round trip.

Dev image (`DC_VEHICLE_PREVIEW=1` at staging): built to `out/halo-dce-dev.tmp.cdi` because the emulator had `halo-dce-dev.cdi` open and `make` could not replace it (SPEC log 85); rename it over `halo-dce-dev.cdi` once the emulator has closed it. Start a30; a Warthog stands 9 wu ahead, side on. Walk to its door, the prompt appears, press the action button (the reload button: X on Classic and Dual stick). Never booted by the agent; never promoted.

## Scripts (P-B5)

The Warthog answers the hs ops of a30. `tools/assets/convert_campaign.py` compiles them (the a30 module says `SIMULATED_VEHICLES = ("warthog",)`; a vehicle of any other type is skipped and logged as before), `src/campaign.c` validates and evaluates
them, `src/level.c` applies them to the live vehicle table. Event and predicate layout: `src/campaign.h`, SPEC D4 "P-B5 as built" and review log 86-89.

| hs op (a30 uses) | OpenCE | Port |
|---|---|---|
| `vehicle_test_seat_list @jeepN "w-driver" (players)` (29 on a Warthog, 12 on the Pelican: skipped) | `units/units.c unit_scripting_vehicle_test_seat_list` | `CAMP_P_VEH_SEAT_TEST`: some seat whose label equals the text (without case, whole text: `driver` is not `w-driver`) holds the player. A vehicle that does not exist, or an occupant that is not in the list, gives false |
| `volume_test_objects(_all) vol @jeepN` (27) | `hs/hs_library_external.c hs_trigger_volume_test_objects`, `scenario/scenario.c scenario_trigger_volume_test_object` | `CAMP_P_VEH_IN_VOLUME`: the bounding sphere centre of the vehicle in the volume; no such object leaves `all` (false for `volume_test_objects`) |
| `ai_free_units (vehicle_riders @jeep)` (8) | `units/units.c unit_scripting_unit_riders`, `ai/ai_script.c ai_scripting_free_units` | `CAMP_VEH_FREE_RIDERS`: the actors seated in the vehicle get `AI_U_FREE` (the player is no actor) |
| `unit_exit_vehicle @jeepN` (10, the jeep is the unit) | `units/units.c unit_scripting_exit_vehicle` / `unit_try_and_exit_seat` | `CAMP_VEH_EXIT` with the vehicle as its own unit: a carried vehicle is let go. No carrier exists before phase C, so on a30 these are no-ops. `(unit_exit_vehicle (player0))` starts the exit clip like the action button |
| `unit_enter_vehicle (player0) @jeep "w-driver"`, an `ai_actors` unit | `units/units.c unit_scripting_enter_vehicle`, `unit_seat_filled`, `unit_enter_seat` | `CAMP_VEH_ENTER`: the first empty seat of that label (the player: not a seat the Chief has no clip for); a unit that is seated gets out first. The player boards with the enter clip; an actor gets `GP_AI_SEATED` |
| `unit_set_enterable_by_player` (Warthog: none in a30) | `units/units.c unit_set_enterable_by_player` | `CAMP_VEH_ENTERABLE`: the flag the seat offer checks |
| `object_teleport @jeepN flag` (Warthog: none in a30) | `hs/hs_library_external.c hs_object_teleport` -> `hs_object_orient`, `objects.c object_reset` | `CAMP_VEH_TELEPORT`: the centre of mass at the flag, its facing, velocities zero, awake; physics settles it |
| `game_safe_to_save` (the vehicle rule) | `units/vehicles.c vehicle_moving_near_any_player`, `game/game.c game_safe_to_save` | `vehicle_moving_near_player`: a player with no parent object, a vehicle closer than 10 wu (bounding sphere centres) moving at 1/30 wu per tick or more defers the save; driving does not. Used by the script predicate and by the checkpoint request |

What changes in a30: **`objective_cave` waits for the player to sit in the jeep's driver seat** (`sleep_until (vehicle_test_seat_list @jeep "w-driver" (players))`, no timeout; the old skip constant made it pass), `save_cave_entrance` frees the riders
of the jeep when the player drives into the cave, and the 27 jeep volume tests of `mission_cliff` / `mission_rubble` / `mission_river` answer for the real position of the jeep. The jeep exists when `mission_first` creates it, after the six first
waves (`object_create @jeep`, at its scenario placement; physics settles it). A dev image built with `DC_VEHICLE_PREVIEW=1` has it from the start, 9 wu ahead of the player; the script's `object_create` is then a no-op.

### Differences from OpenCE (constraint, smallest adaptation, what remains different)

1. **Seat labels are 16 bit hashes in the package** (no string table, no format change). `tests/test_vehicle_scripts.py` proves the 33 seats of `vehicles.bin` do not collide; a new map's labels would need the same check.
2. **A vehicle op takes effect after the ack, a predicate sees the table one frame late.** OpenCE evaluates the script and the object in one tick. `vehicle_script_event` reconciles first, so `object_create` followed by an op works; a predicate asked in
   the same tick as an `object_create` (before the next frame's reconcile) still sees no vehicle. The doors have the same one tick delay (doors spec adaptation 7).
3. **Named bipeds have no unit** (`object_create @gunner` is not an actor). The one a30 `unit_enter_vehicle @gunner @jeep "w-gunner"` is skipped and logged; the marine never boards. A Warthog entering the Pelican's cargo seat (7 uses) is skipped
   and logged: the jeep stands at its placement (phase C).
4. **Seated actors stand in their idle pose** at the seat marker (the marines' seat clips are not baked), do not fire, do not drive and are not saved in the VMU save. `GP_AI_SEATED` is a flag of `gameplay_actor_t.ai_flags` and the riders are in `vehicles_t`, so a checkpoint carries both (P-B6). No a30 script uses actor riders before P-C3: they are built and host tested, not played.
5. **Teleport puts the centre of mass at the flag**, as `object_set_position` does for the vehicle; a flag set at ground level starts the Warthog inside the floor and the solver pushes it out. No a30 script teleports a Warthog.
6. **Cost.** 8 bytes in `campaign_t` (the callback and its user pointer), no per-frame work for a map without vehicles, a loop over at most 16 seats per seat test and a scan of the placement table (31 rows) per op. **Math:** SH4ZAM only (`shz_vec3_distance_sqr`, `shz_vec3_magnitude_sqr`, `shz_atan2f`, `vehicle_model_to_world`); no hand-written loop was needed, the scalar parts are bookkeeping. No departure here is forced by a Dreamcast limit except the hash (1) and the idle pose (4: ROM for clips).

### Tests

`tests/vehicle_test.c` (`test_script_ops`, `test_moving_near`), `tests/campaign_test.c` (the predicates with a fake vehicle table, the event validation, `test_a30_cave_drive` on the real package), `tests/test_vehicle_scripts.py` (the compiler on synthetic scripts and on
the real a30; the level.c glue in a host harness: ops on a vehicle that does not exist, create then op, teleport, enter / leave / re-enter by label, `driver` vs `w-driver`, actor riders held at the seat and freed on death, rider freeing, the save rule),
`tests/gameplay_test.c` (`seated`), `tests/ai_test.c`, `tests/test_hsc_census.py`, `tests/test_campaign_a30.py`.

### Dev image

`out/halo-dce-dev.cdi` (staged with `DC_VEHICLE_PREVIEW=1`, built with `tools/build-game.ps1 -SkipProfileBake`: the pinned-profile bake could not write `assets_build/a10/models.pak`, the map editor holds it open; a30 does not use that file). The Warthog stands 9 wu ahead of the a30 start, as in P-B4. To see the pure script path stage without the variable (`python tools/assets/build_a10.py --stage-only`, then `build-game.ps1`): the jeep then appears when `mission_first` finishes its six waves. Check list for the user: board the jeep (action / reload button) and drive; after the first fight (`mission_first` wakes `objective_cave` once the Pelican scene is over) the cave objective should only go on once you sit in the driver seat; park beside the truck while it rolls and a checkpoint request should wait for it to stop; getting out and back in works. Never booted by the agent, never promoted.

## Checkpoint, save and performance (P-B6)

### Checkpoint (SPEC D11)

`checkpoint_t` (`src/level.c`) holds the whole `vehicles_t` (1,920 B, pointer free, `_Static_assert` at most 4 KB in `vehicle.c`), the BSP it was saved in (`vehicles_bsp`), and the player's seat (`vehicle_seat_slot`, `vehicle_seat`). `save_checkpoint` calls
`vehicle_checkpoint_save`; `restore_checkpoint` calls `vehicle_checkpoint_restore`, which empties the live table and the player's seat state and arms `vehicle_checkpoint_pending`; the BSP load that follows a revert (`level_view` runs again) empties the
table in `vehicle_models_load` and, once the seat markers exist, `vehicle_checkpoint_apply` copies the saved table back (only if it was saved in that BSP, and only once). A player who was at the wheel is put in the seat on that same frame
(`vehicle_player_frame`), so the revert resumes with the same pose, velocity, enter / exit clip phase, riders and driver, bit for bit (`tests/test_vehicle_draw.py`, harness section 14: `memcmp` of the table).

* OpenCE evidence: `saved games/game_state.c game_state_save` / `game_state_revert` (callers `main/main.c` `main_revert_map_private`, `main_skip_cinematic_private`) write and read the whole game state, and the object datums (vehicles with their seats and riders)
  are game state data (`objects/objects.c`: `object_header_data = game_state_data_new("object", ...)`), so a revert restores every vehicle and a driver at the wheel. Confirmed from the source; the port copies one table instead of the object heap.
* A table saved in another BSP is dropped by the load of this one: a BSP switch always starts empty (the seat does not travel between BSPs: `vehicle_models_load` puts the player on foot), and the vehicles come back from the object bits at their placements.
* A checkpoint that names the player in a seat the table does not give him (a stale slot) clears that rider and the driver flag rather than driving an empty truck (tested).
* `checkpoint.eye` is the spot OUTSIDE the seat (`vehicle_checkpoint_eye`, the exit spot of D8), not the seat position. After a revert the seat snap overwrites `cam` at once; the eye matters for the saved game below.
* Actor riders (`GP_AI_SEATED`) are in the table, so a revert seats them again at the same seats (their `ai_flags` already travelled with the AI state).

### The saved game (VMU), labelled difference F11

OpenCE writes the same game state to persistent storage. The port does not write the vehicle table to the VMU (SPEC F11, about 60 B per vehicle that the save file has no room for in v2): `save_apply` marks the checkpoint `vehicles_valid = 0`. Continue therefore
rebuilds the vehicles from the object bits (`object_create` in the saved script state) at their scenario placements, and the Chief stands where `checkpoint.eye` was written, which for a checkpoint taken while seated is the exit spot beside the truck (never inside the
bounding box). Remaining difference: a vehicle driven away before the save stands at its placement after Continue, and a player who quit at the wheel is on foot beside where the truck was. `SAVE_VERSION` stays 2 (no field was added).

### Performance controls (SPEC D13)

* **Trace budget.** `VEHICLE_TRACE_BUDGET` 140 world traces per frame (`vehicles_advance` shares it between the frame's ticks; `vehicles_update_budget` charges the occupied vehicle first, whatever its slot, and never holds it). Once a tick of an unoccupied awake vehicle
  would not fit (fewer than `VEHICLE_TICK_TRACES` 34 left), that vehicle holds its pose for the tick (still awake, `budget_skips` counts it, VERBOSE keeps `vehicle_traces_frame`). 140 is 4 vehicle ticks at the worst tick of 34: the driven Warthog and one other, at
  the measured 2 ticks per 16 fps frame, always run whole (measured worst tick 30: 120 traces, `tests/vehicle_timing.c` prints it per BSP). A slow frame of 4 catch-up ticks cannot cost the unoccupied vehicles more than the budget. The first value, 100, was provisional and
  held the second vehicle at a normal frame (test `test_trace_budget`), so it was raised. Dreamcast reason: the 30 Hz catch-up multiplies the traces when the frame rate drops; without a cap the cost grows exactly when the frame is already late. OpenCE difference: an
  unoccupied vehicle can skip a physics tick on a late frame (it holds its pose, it is not integrated with a longer step); the occupied vehicle is unchanged.
* **Not done: Halo-64 half-rate physics** (D13 named option, off). The measured host cost is 0.0024 ms per tick (HYPOTHESIS about 0.06 ms on the Dreamcast at x25), far under the frame; nothing justifies a 1/15 s step, which would change OpenCE's ground spring stability.
  It stays a named option for the user's profile of the dev image.
* Awake limit (`VEHICLE_MAX_AWAKE` 2), simulation radius (`VEHICLE_SIM_RADIUS` 60 wu), settle-on-create and the sleep rules were measured in P-B2 and are unchanged.

### Tests

`tests/vehicle_test.c` `test_trace_budget` (occupied runs on a spent budget, charge order, NULL = unlimited, a resting vehicle is not a skip, 4 ticks stay within the budget, 2 awake vehicles at 2 ticks run whole); `tests/vehicle_timing.c` (prints the budget proxy on the real a30 BSPs);
`tests/test_vehicle_draw.py` (harness: revert at the wheel bit for bit, on foot, stale seat, saved game without a table, another BSP; wiring: `test_checkpoint_carries_the_vehicles`).

## Not yet (see the SPEC phases)

The vehicle poses in the VMU save (F11) and the seat across a BSP switch, the observer's camera smoothing, and all of Part C
(Pelican, dropships, Banshee, lifepod_entry in a30's scripts). Since P-B5 the compiled a30 runs the Warthog ops for real and skips and logs only the other types' (393 skipped nodes, SPEC D3); `objective_cave` waits for a driver.
