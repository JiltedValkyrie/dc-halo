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
Only a jeep with the new mass point physics is simulated (the Warthog); the Banshee, Pelican, c_dropship and lifepod_entry types are created and tracked and move by baked paths since phase C (Pelican P-C2, c_dropship P-C3, Banshee P-C4, lifepod_entry P-C5).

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
5. **Dev preview** (`DC_VEHICLE_PREVIEW=1` at staging writes the empty file `a30/vehicle_preview.flag`): the Warthogs of each BSP that have ground below exist from the load; the first of a30_a is put **across the bridge** (since 2026-10-19; it stood 9 wu ahead of the start, which is the downed pod `pod_of_death`, and could not be driven away from there): world (-234.0, -5.0), ground z 31.0 found by the downward `coll_trace` (accepted within 1.5 wu; otherwise, or for any start but the a30 one (31.6467, -103.456), the old 9 wu rule, side on, is the fallback), facing west (yaw pi, the way the route goes on). That is the west ledge of the chasm that the `bridge` machine (tag 1924 `torpedo_bridge`, (-189.35, -5.0, 30.16), model x axis = world x, 72 wu long) crosses, 8.6 wu past the arm's end (-225.5), at the mouth of the corridor to `cave_floor_exit`. Empty since P-B4, the player boards it. **Reachable since F1 (2026-10-19, boot pending):** the bridge starts retracted (device group `bridge_control_position` 0) until the player uses `bridge_control` (or `cutscene_bridge`, which is skipped, sets it, OpenCE `device_machines.c`); the torpedo_bridge `coll` tag is baked into `doorcoll.pak` (`campaign_maps/a30.py COLLIDING_MACHINES`) and the player's and the Warthog's traces include it, so once the 450 tick slide has finished the gap in the cave floor (measured 18 wu wide along the centre line, x -9 .. +9 of the machine, floor 1.84 above its origin) is closed by the deck. The older "31 wu gap (floor z -17)" described the drop below, not the span. [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "Controls (F1)". Test: `tests/test_vehicle_draw.py PreviewFarSideTests`, `tests/bridge_test.c`. A port diagnostic so a dev image can show a posed Warthog without six waves; it is off in a normal build and removed by the next restage. P-B5 added the real script path (`object_create @jeep` of `mission_first`) but that runs after the six first waves, so the preview stays as a diagnostic (the script's create is then a no-op).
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
  heading, looking along the facing, pulled in along one collision trace. The body of the player stays in the seat for the AI, the volumes and the saves; only the picture is the chase camera. Boarding and leaving ease the
  camera for one second (`src/chasecam.c`, "Differences" item 1): `chase_camera_frame` in `level.c` runs `vehicle_camera_command` (following_camera_update), the observer recurrence, then `vehicle_camera_place` (observer_postcheck).
* **Exit.** The press on the action button (while not entering or exiting) starts the exit clip (26 frames); the player keeps the controls until it ends, then lands on the floor beside the seat: where the clip's last root frame
  puts him if that is beside the seat, else left of the seat, right, above, the seat itself, each tested for floor, head room and nothing solid between the seat and the spot. The weapon is readied again. A death or a destroyed
  vehicle throws him out at once. A checkpoint or a save taken while seated stores that same spot, so a revert puts him beside where the truck was.

### Differences from OpenCE (constraint, smallest adaptation, what remains different)

1. **Observer smoothing (built 2026-10-19, `src/chasecam.c`).** OpenCE moves the camera through `observer.c`'s per-frame quintic (`director_update` :1017-1043, `director_set_camera` :424, `following_camera_update` :191-322,
   `observer_update_command` :712, `observer_update_polynomial` :761, `observer_update_accelerations` :518, `observer_update_velocities` :585, `observer_update_positions` :861). Ported as written: a 1 s pause on every change between
   the first person and the chase view (boarding and leaving; the pause restarts on a reversal), each frame the three parameters focus position, focus offset and focus distance are re-fitted from their displacement, velocity and
   acceleration to reach the moving target at rest (the focus at the vehicle's own velocity), the 1500 / 1500 / 100000 wu/s^2 limit cancels an ease that would be too violent, a change of the crouch or jump control gives the offset a
   0.5 s timer, and on the way back to first person the focus and distance snap in the last 0.2 s while the offset finishes; the first person weapon stays hidden for the pause (`director_get_perspective`). The recurrence matches the
   closed form S(u) = 10u^3 - 15u^4 + 6u^5 to 3e-5 wu (`tests/chasecam_test.c`). **Left out, because the two views are identical in them:** parameter 3 (field of view: both views are the unzoomed 70 degrees and a zoom ends on
   boarding) and parameter 4 (orientation: both look along the player's facing, and the port has no free look around the vehicle, so `facing_offset` is always 0). Frame time is the real seconds of the frame, clamped to 0.25 s
   (OpenCE: the game tick time). HYPOTHESIS: the on-foot starting pose of a boarding is the eye of the last frame on foot (OpenCE's observer holds the same value, but the port's body walks to the seat during the enter clip, so the
   eye does not reproduce a position OpenCE would show at that moment). A level that starts seated (or a load while seated) has no on-foot pose and cuts. **Not yet booted.**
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

Dev image (`DC_VEHICLE_PREVIEW=1` at staging): built to `out/halo-dce-dev.tmp.cdi` because the emulator had `halo-dce-dev.cdi` open and `make` could not replace it (SPEC log 85); rename it over `halo-dce-dev.cdi` once the emulator has closed it. Start a30; a Warthog stands 9 wu ahead, side on. Walk to its door, the prompt appears, press the action button (the reload button: D-pad left on Classic and Southpaw, X on Dual stick). Never booted by the agent; never promoted.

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
3. **Named bipeds have no unit** (`object_create @gunner` is not an actor). Until work item E the one a30 `unit_enter_vehicle @gunner @jeep "w-gunner"` was skipped and logged; since then the biped is a spawn row of its squad and boards
   by name ("Marines boarding" below). A Warthog entering the Pelican's cargo seat (7 uses) was skipped and logged until P-C2: the jeep stands at its placement without a carrier.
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

The vehicle poses in the VMU save (F11) and the seat across a BSP switch, and all of Part C
(lifepod_entry in a30's scripts; the Pelican is P-C2, the c_dropship P-C3, the Banshee P-C4, below). Since P-C4 the compiled a30 runs the Warthog, Pelican, c_dropship and Banshee ops for real; since P-C5 the lifepod_entry's too, and `cutscene_intro` plays (112 skipped nodes, 109 before P-C5, 117 before P-C4, 322 before P-C3, SPEC D3); `objective_cave` waits for a driver.

## Scripted air vehicles: evidence (P-C1, 2026-10-19)

Caveman note. (P-C1 itself: no runtime code, nothing on the disc; the runtime reader is P-C2 below.) Pelican and dropship (both OpenCE "human plane") do NOT get runtime physics. A recording is only controls (throttle, facing, flags); OpenCE's plane physics turns them
into the pose. The port runs that physics once on the PC and stores the pose path (DCVP, stride 4, 14 bytes a key). All of it, with the OpenCE trace, the numbers and the file format, is in
[plans/vehicles/SPEC.md](plans/vehicles/SPEC.md) "P-C1 appendix".

* **Code:** `tools/assets/recorded_paths.py` (plane solver port `plane_tick`, `PlaneProbe` ground adapter on the real collision BSP through `tests/plane_probe.c`, DCVP codec, `A30_PLANE_CHAINS`, `bake_a30_planes`).
  `python tools/assets/recorded_paths.py [--no-ground] [--out DIR]` bakes the 17 chains (38 paths, 26,771 ticks, 95,534 bytes) and prints each path's format error (worst 0.048 wu, 1.88 degrees).
* **Numbers (38 paths, against the float32 reference):** DCVP stride 4 0.049 wu / 1.88 deg; float64 vs float32 0.001 / 0.005; an SH4-trig runtime solver stand-in 0.070 / 1.09; no ground contact 10.3 wu / 31.7 deg
  (28 paths over the bound). Acceptance bound 0.5 wu / 5 deg: passed by the bake.
* **Confirmed in OpenCE:** a recording holds no position; `vehicle_hover` freezes a plane with no physics at all and keeps its velocities; `object_teleport` zeroes velocities; a30's `vehicle floor` / `ceiling` are 0; a parented
  vehicle skips physics; the tick order is `hs_update`, `recorded_animations_update`, `objects_update`.
* **Not covered:** the Banshee's own physics (no recording is played on it; P-C4 flies it from its pilot's command lists with a simpler model, see "Banshees"), the lifepods (`update_alien_fighter_physics_old`: ported for the pods in P-C5, see "Lifepods and the a30 opening"), water, object collisions.
* **Unproven:** the contact chains (14 of 17 touch the collision BSP) are sensitive (1 degree of start yaw moves one path by 18 degrees); their absolute pose against real OpenCE is checked in one place only
  (`first_drop`, 0.41 wu). P-C2 plays the paths now: the host route lets the jeep go 1.7 wu from the `first_drop` centre, a second check; the dev image judges the rest.
* **Tests:** `tests/test_recorded_paths.py` (26 checks: solver behaviour on a small plane, the codec, the a30 chain table, the `first_drop` check, one real path inside the bound, the ground adapter on `a30_b.dcc`).

## Pelican and cargo (P-C2, 2026-10-19)

Caveman note. Pelican now exist in game. Four `foehammer_*` ships fly baked paths (P-C1), carry the jeeps in the cargo seat, hover, take the player in `p-riderlf`, and the extraction ends the map.
No plane physics at run time: the pose comes from `vehpaths.bin`, baked on the PC.

* **Data:** `assets_build/a30/vehpaths.bin` (`DCVQ` v1: 8 B header, 12 B rows `{object name index, recording, offset, size}`, then the DCVP blobs of P-C1 as they are) = 9 paths, 28,052 B. Baked by
  `python tools/assets/recorded_paths.py --map a30 --pack` (build_map step `vehicle-paths`, after `campaign`; the map module lists `VEHICLE_PATH_OBJECTS`; needs the host compiler for the ground contact of the bake),
  staged to `a30/vehpaths.bin`. Chains: `foehammer_first` 51 52 53, `foehammer_rubble` 0 1, `foehammer_cliff` 5 6, `foehammer_river` 48 62 (last of each chain = play_and_delete). Dropship chains wait for P-C3.
* **Runtime (`src/vehicle.c`):** `vehicle_paths_load` validates the file (magic, version, row ranges, each DCVP header and size, the owner placement) and sets `kinematic_mask` (palette type 2, the Pelican); a type in
  the mask is created, drawn and enterable like a Warthog but never simulated. `vehicle_record_play` starts (object, recording) at tick 0; each 30 Hz tick `ship_tick` applies pose(t) (`shz_vec3_lerp` of the keys,
  `shz_quat_nlerp`, forward / up from the unit quaternion rows), the thread ends the tick AFTER the last pose: hover sets flag 1 (`VEH_F_HOVER`, the ship stands, velocities zero), delete destroys the vehicle and
  tells the level (`vehicle_pop_gone` -> `campaign_object_end`, the same bits `object_destroy` sets, so `vehicles_reconcile` does not create it again). `vehicle_recording_time` = ticks left (all of them in the step that
  played it, 0 after the last pose). A play starting farther than 1.5 wu from the path's first pose translates the whole path (never rotates it; below 1.5 wu the one tick of motion is not an offset).
* **Cargo:** `unit_enter_vehicle @jeep @foehammer "cargo"` = `CAMP_VEH_CARGO`: `vehicle_cargo_load` parents the jeep to the first free seat with that label (rider kind 3 in the carrier's seat). Every tick the
  jeep's model origin sits on the carrier's seat marker, axes x forward and z up of the marker (`cargo_pose`, markers handed over in `vehicle_defs_t.seat_markers`); a parented vehicle skips physics (OpenCE
  `vehicle_update` :2465). `unit_exit_vehicle @jeep` = `vehicle_cargo_unload`: parent cleared, seat free, the jeep wakes where the seat left it and physics takes it. Destroying the carrier lets the cargo go,
  destroying the cargo frees the seat, `object_teleport` of the cargo detaches it. Entering again first exits (OpenCE `unit_scripting_enter_vehicle`).
* **Player:** `vehicle_test_seat_list @foehammer "p-riderlf"` is a real predicate (`CAMP_P_VEH_SEAT_TEST`); `unit_set_enterable_by_player` is real; the player enters P-riderLF / P-riderRF with the action button
  like the Warthog's passenger seat (the other ten Pelican seats are `not enterable`, no Chief clip). `vehicle_load_magic @foehammer "p-riderlf" (player0)` = `CAMP_VEH_LOAD_MAGIC`: a FREE seat with that label takes
  the player at once with no enter clip; the seat he already holds is not free, so nothing moves (that is `vehicle_scripting_load_magic`: it lists the free seats first). `player1` does not exist (noted in the audit).
* **Camera time:** `camera_time` (`CAMP_P_CAMERA_TIME`, `scripted_camera_time` = timer * 30) is published by the level from the scripted camera transition (`scam.timer`). The extraction cutscene
  `(sleep (- (camera_time) 30))` needs it: skipped, it was -30, which the runtime reads as sleep forever, so the map could never end (true before P-C2 too).
* **OpenCE:** `cutscene/recorded_animations.c` `recorded_animation_get_time_left` :615, `recorded_animation_play_internal`, the thread end (P-C1 appendix items 1 to 3); `units/units.c` `unit_scripting_enter_vehicle`
  :4799, `vehicle_scripting_load_magic` :5329, `unit_exit_seat_end`; `units/vehicles.c` `vehicle_update` :2465 (parent), `update_human_plane_physics` :1502 (hover flag); `camera/camera_scripting.c` :277, :367.
* **Script compile (a30):** the four foehammers are `SIMULATED_VEHICLES`: 7 teleports, 10 enterable, 3 `load_magic`, 8 hovers, 15 recordings, 7 cargo seats, 9 `recording_time`, 12 Pelican seat tests become real
  (393 -> 322 skipped nodes). Still skipped then: the dropships', Banshees' and pods' recordings, hovers and teleports, `ai_go_to_vehicle` / `ai_going_to_vehicle` (marines never board, the gated wait proceeds), the named
  biped `gunner` (the last two became real in work item E, "Marines boarding" below).
* **Host route:** the compiled package, mission_first: cargo 4,777, flight 4,777..6,035 (1,258 ticks), `objective_cave` woken 6,562 (after the flight, as `sleep (recording_time)` says), jeep let go at
  (-23.64, 31.41, 60.11) with the `first_drop` volume centre at (-22.99, 33.08, 61.37), then recordings 52 and 53 and the Pelican gone; extraction cliff: 1,324 ticks to arrive, holds on the seat test (the old skip
  constant is gone), the player boards, takeoff, `game_won` after 596 more frames.

### Differences from OpenCE (constraint, smallest adaptation, what remains different)

1. Baked paths instead of plane physics: see P-C1. Nothing can push a scripted ship.
2. A ship with nothing playing stands where it is (OpenCE would let an unpowered one fall). No a30 script leaves one so for more than a tick.
3. A play clears the hover flag itself (OpenCE stays frozen if the script forgot `vehicle_hover false`; a30 never forgets).
4. `vehicle_load_magic` is an exact label (OpenCE: lower case substring), instant, player only. a30 uses whole labels (`p-riderlf`); the squads are P-C3.
5. A BSP switch empties the vehicle table (as for the Warthog): a Pelican in flight across the switch would be created again at its placement. a30 does not do that (the cave switch happens between the missions).
6. Cargo pose is the seat marker's: HYPOTHESIS that OpenCE's `object_attach_to_marker` puts the model origin on it (units.c `unit_enter_seat`). Not checked against the real Pelican model on the host (synthetic markers).
7. No Pelican dust or door animation (`unit_open` / `unit_close` are staging notes), no collision of the ship with anything, no damage. (The engine, wind and jet sound exist since F7 below.)

### Tests

`tests/vehicle_path_test.c` (1,354 checks on the real files: loader refusals, play / hover / delete / chain / offset / teleport, the cargo seat on a synthetic marker), `tests/test_vehicle_paths.py` (container, and the
runtime pose against `decode_path` for all 9 paths: 0.01 wu / 0.002), `tests/test_pelican_glue.py` (compiler, level.c glue with the real a30 files, and `tests/pelican_route_test.c`), updated `test_vehicle_scripts.py`,
`test_campaign_a30.py` (322), `test_hsc_census.py`, `campaign_test.c` (validation of the new ops, `CAMP_P_VEH_REC_TIME`, `CAMP_P_CAMERA_TIME`).

### Dev image (not built in this phase)

Check list for the user: the first Pelican brings the jeep to the `first_drop` spot (cargo marker height, the jeep drops and settles); `objective_cave` starts when the Pelican has landed; the three build Pelicans bring
jeep2 / jeep3; at the extraction walk to the hovering Pelican and take the front seat with the action button: the map ends after the takeoff cutscene. The contact chains (P-C1) are judged here.

## Dropship waves (P-A5, 2026-10-19)

Caveman note. SUPERSEDED BY P-C3 (below, "Dropships and riders"): the c_dropship is a real carrier now and the squads ride it; the text of this section is the state before that, kept for the record. The c_dropship had no carrier in the port (old physics, stays at its placement, phase P-C3). So the 12 squads that a30 loads into a dropship (`vehicle_load_magic`, 100 units) are placed by `ai_place` at their starting
locations and fight from there; `runtime_audit.json` `dropship_squads` lists each one. The interim that lands a squad on a ring around the dropship's landing flag at its first unload is built and OFF (`DROPSHIP_INTERIM`, vehicles spec
Decision 3, HYPOTHESIS, not OpenCE; needs the user's yes). Details, evidence, tests: [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "Dropship waves" and SPEC "P-A5 as built".

## Dropships and riders (P-C3, 2026-10-19)

Caveman note. The c_dropship now exists in game. 13 scripted ships fly their baked paths (same DCVP as the Pelican), hover at their flag, carry the encounter squads in their passenger seats, and unload them seat by seat,
5 ticks apart. Host tested, no CDI built, nothing booted. The dev image is the judge (look at the list below).

* **OpenCE traced first (CONFIRMED).** `units/units.c vehicle_scripting_load_magic` :5329 (the loop over the object list; every unit of the list takes the FIRST free seat of the substring match, in the tag's seat order; a unit already
  riding exits first; units that find no seat stay where they are), `vehicle_scripting_find_available_seats` :5251 (lower case `strstr` of the seat label, empty text = every seat, `unit_seat_filled` skips a filled seat),
  `vehicle_scripting_unload` :4912 (every unit parented to the vehicle whose lower case seat label contains the substring: `unit_try_and_exit_seat` :4861, which plays seat animation slot 8 and ends in `unit_exit_seat_end`),
  `unit_scripting_enter_vehicle` :4799 (a label match, a different rule: whole label), `unit_enter_seat` / `unit_exit_seat_end`. a30's 12 scripts: `object_create`, `ai_place`, `ai_braindead true`,
  `vehicle_load_magic <ship> "passenger" (ai_actors <squad>)`, `object_teleport` to the ship's flag, `recording_play_and_hover` / `vehicle_hover true`, wait for the player or the recording, then 8 `vehicle_unload` of
  `cd-passengerl01` .. `r04`, each followed by `sleep 5` (in `begin_random`, which the compiler plays in order), the next recording(s), `recording_play_and_delete`.
* **Compiler (`tools/assets/convert_campaign.py`).** `c_dropship` is in the map module's `SIMULATED_VEHICLES`; `VEHICLE_PATH_OBJECTS` lists the 13 ship chains (SPEC P-C1 table). The substring rule is resolved at compile
  time into a **seat mask** (bit n = seat n of the type) from the module's `SEAT_LABELS` (checked against `vehicles.json` by `tests/test_campaign_a30.py`): `vehicle_load_magic <ship> "passenger" (ai_actors X)` is
  `CAMP_VEH_LOAD_SQUAD` 12 (arg the ai reference, value the mask 0x1FE = the eight CD-passenger seats), `vehicle_unload` is `CAMP_VEH_UNLOAD` 13 (value the mask of its seat; the empty text is every seat). A text that matches no seat
  is a skip, not a silent no-op. The P-A5 interim landing (`DROPSHIP_INTERIM`) is superseded when the ship is simulated: the flag then compiles nothing (Decision 3 is closed by the real thing). Package version stays 5.
  What became real in the a30 package: 16 teleports, 32 hovers, 38 recordings, 23 `recording_time`, 12 squad loads, 96 unloads of the dropships (322 -> 117 skipped nodes).
* **Data.** `vehpaths.bin` is now 96,036 B, 38 paths (the 9 foehammer paths and 29 dropship paths: lz_cship 21 23 24, pass_cship 15, fort_cship 27 28 29, pipe_cship 30 31 32, back_cship 13 14 15, rubble_rock 33-35, rubble_middle 36-38,
  rubble_boat 39-41, river_boat 42-44, midcliff_cship_1 57, _2 56, midriver_cship_1 58, midrubble_cship_1 59). `river_pipe_cship` (the 14th placement) has no script and no recording, so no path (P-C1). Baked with
  `python tools/assets/recorded_paths.py --map a30 --pack`; `assets_build/a30/campaign/a30.dccp` rebuilt (`convert_campaign.py --map a30`, 131,908 B). The c_dropship model (617 / 346 triangles, 15 KB of textures, P-B1 budget) is
  loaded for a BSP that has a dropship placement because the type is now in `kinematic_mask`.
* **Runtime (`src/vehicle.c`, `src/level.c`).** `vehicle_t.rider_spawn[16]` (spawn id + 1 of a squad unit; `vehicles_t` is still under 4 KB: 2,572 B). `vehicle_ride_load` reserves the free seats of the mask for the squad's living,
  placed units (driver and gunner seats are never reserved: there is no actor slot to put in the driver slot yet), `vehicle_ride_bind` (every frame) ties a reservation to the actor slot while the unit is resident, drops the tie when it is not,
  frees the seat of a unit that died; `vehicle_ride_unload` empties the seats of a mask in tag order and reports who left; `vehicle_ride_spawns` lists the riders. `level.c`: `populate_actors` sorts a rider before every other candidate
  (it stays one of the 32 residents, so the slot can be bound; the encounter may start far from the camera), `vehicle_riders_frame` binds, sets `GP_AI_SEATED` (the AI leaves it alone, P-B5) and holds the unit on its seat marker, the
  events `CAMP_VEH_LOAD_SQUAD` / `CAMP_VEH_UNLOAD` call the above; the unit that leaves is put at the seat's exit spot and dropped onto the floor below it (`coll_ground`, up to 40 wu) with the AI back.
  The hover, teleport, recording and delete of the ship are the Pelican's (P-C2), unchanged.
* **Host route (`tests/dropship_route_test.c`, the compiled package + the real vehicle table).** The route reaches 7 squads (lz_dropship, first_wave_1..6), the test wakes the 5 bsp 1 waves (rubble_wave_2..5, river_wave_3) and the four
  fly-by scripts (mission_mid_*). Results: 12 squads loaded (100 units, 94 seated: the 8 passenger seats take 8, so squads of 9, 11, 9 and 9 leave 1, 3, 1 and 1 outside, as OpenCE does), 96 unloads, every seat of every
  squad emptied, nobody aboard when the ship flies off, each unload empties a different seat in the order the script random-played, the unloads of the 5 squads that ran at 1/30 s frames are exactly 5 ticks apart (the route's
  quarter second frames give 7.5 to 15), 13 of the 14 placements created and flown by the scripts and the four fly-bys deleted after their recording. `river_pipe_cship` is the one nobody scripts.
* **Differences from OpenCE (constraint, smallest adaptation, what remains different).**
  1. The seat exit is instant. OpenCE plays seat animation 8 of the unit's own graph and the unit steps out. The baker only has the Chief's seat clips (P-B1) and the covenant and marines have none for the dropship's seats.
     The unit appears at the exit spot (left or right of the seat, else the seat) and is put on the floor below it at once (the port has no gravity for actors: `actor_move` snaps 0.4 wu). No jump, no fall, no fall damage.
  2. A seated unit stands in its idle pose at the seat marker (no seat clips, as the P-B5 riders). Nothing fires from a seat.
  3. SUPERSEDED BY WORK ITEM F ("Ship presentation" below): the doors are drawn and the collideable flag is kept. Until then: `unit_open` / `unit_close` were still the staging notes (no door clip is drawn); `object_set_collideable` of the dropship was skipped (11 uses, no objcoll toggle). The ship has no engine effect and no collision; its engine sound is F7 ("Vehicle sound" below).
  4. `vehicle_load_magic` is resolved at the compile time into a mask (OpenCE: substring at run time) and seats only the placed, living units of the reference that belong to the BSP that is loaded; a unit that is not placed yet
     (a later `ai_place`) is not loaded (OpenCE has the same list-at-the-call-time rule). Driver and gunner seats are not loaded (no a30 script does).
  5. A rider is kept resident while it holds a seat. At most 8 per ship; the host route shows 16 riders at once (two ships loaded together), so 16 of the 32 actor slots are pinned for a while. Nothing else is evicted for good (a unit that loses its slot is suspended and comes back), but the nearest fighters of that moment may wait.
  6. A BSP switch empties the vehicle table (as for every vehicle): riders of a ship in flight are freed, the ship is created again at its placement. a30 does not switch the BSP in a wave.
  7. `ai_go_to_vehicle` (marines boarding Pelicans and Warthogs) was still skipped here and became work item E ("Marines boarding" below); the 4 Banshees became P-C4 (below); the 3 lifeboats (`recording_play_and_delete`) and 2 intro pods became P-C5 (below).
* **Tests.** `tests/dropship_route_test.c` + `tests/test_dropship.py` (14: compiler masks, the substring rule, a module without the ship, the route, level wiring rules), `tests/vehicle_test.c test_squad_rides` (reserve, bind, unbind, gone,
  the player's driver slot is not freed by an unbound rider, one seat per unit, unload order, destroy), `tests/test_vehicle_scripts.py` section 9 (the real `level.c` glue functions in a host harness: LOAD_SQUAD / UNLOAD / bind / exit onto the
  floor / death), updated `test_campaign_a30.py` (117 skips, audit, mask), `test_vehicle_paths.py` (38 paths), `vehicle_path_test.c`, `test_hsc_census.py`, `campaign_test.c` (validation), `test_vehicle_scripts.py`.
* **Dev image check list (not built).** (1) The first wave at `first_trigger_1`: the pass_cship hovers at its flag, eight covenant step out one after the other and fight; (2) `lz_dropship` at the start: the ship flies in on its
  recording, lands, opens, unloads; (3) the rubble and river waves; (4) the riders are visible in the seats (idle pose at the marker height, HYPOTHESIS: the marker is the pelvis, `VEHICLE_ACTOR_SEAT_DROP` 0.35 wu) and do not poke
  through the hull; (5) the fall from the exit spot (if the ship hovers high the unit appears on the ground at once); (6) cost of the dropship model (VERBOSE row VEHICLES) and the 32 actor slots while two squads are aboard.

## Banshees (P-C4, 2026-10-19)

Caveman note. The 4 Banshee of a30 now exist in game. The 2 pass Banshee (`pass_banshee_1`, `_2`) fly their pilots' command lists as baked paths, the pilot dies at the end of `lz_banshee_3` and the ship falls and
stays; the 2 mid Banshee (`mid_banshee_1`, `_2`) get a pilot and stand at their flag. Host tested, no CDI built, nothing booted. The player cannot enter or fly a Banshee (`unit_set_enterable_by_player false`, as the scripts say).
Player-flyable Banshee (M11) stays a follow-up.

* **OpenCE traced first.** No a30 script plays a recording on a Banshee (P-C1 appendix), so the pose comes from the AI pilot. `ai/ai_script.c ai_scripting_place` :4242 -> `ai/encounters.c encounter_create` :2158 (every `ai_place`
  puts NEW actors; a30 places `lz_banshee/pilot_1` and `pilot_2` as two squads), `units/units.c vehicle_scripting_load_magic` :5329 / `_find_available_seats` :5252 (the units of the list take the free seats of the substring "driver"; the
  Banshee's one seat, `B-driver`, has the driver AND gunner flag in the tag), `ai/action_obey.c` (`go to`, `set radius`, `die`), `ai/actor_moving.c` :3057 / :3251 (`_actor_vehicle_driver_directional_flying`: the pilot moves in 3D, desired facing =
  toward the movement target, :3184 the vehicle's ai limits, :2226 straight ahead with no path), `units/vehicles.c vehicle_update` :2565 (speed = `physics_variable_speed_update_seek` toward the throttle, bounded by maximum forward speed, speed
  acceleration and deceleration) and `update_alien_fighter_physics_new` :936 (desired velocity = forward * speed, desired orientation = the desired facing with up = global up made orthogonal because `unit_driven_by_ai`,
  angular velocity = angle * turn rate / pi, thrust and antigrav through `physics_update`). CONFIRMED: all of the above as read. NOT read for numbers: `physics_update` with the two powered mass points (antigrav), `actor_move_vector_avoidance`, the AI's combat flying (`action_fight` for a pilot).
* **Script shape (CONFIRMED from the decoded scripts).** `mission_lz_banshee`: `object_create` + `unit_set_enterable_by_player false` + `ai_place lz_banshee/pilot_N` + `vehicle_load_magic @pass_banshee_N "driver" (ai_actors lz_banshee/pilot_N)` + `object_teleport` to flag 36 / 37
  + `ai_command_list lz_banshee/pilot_N lz_banshee_N` (one `go to` each), later `ai_command_list` of `lz_banshee_3` (`set radius 2`, four `go to`, `die`) for both pilots. `mission_mid_banshee`: the same without a command list (flags 28 / 29; ai_place of the whole encounter, loads of `mid_banshee/pilot_1` and `pilot_2`). `cont_banshee_kill` destroys the mid Banshees when no player sees them
  and erases the encounter. Each `ai_command_list` names ONE squad, so one pilot and one ship: the compiler needs no guess about which ship flies.
* **Compiler (`tools/assets/convert_campaign.py`, `campaign_maps/a30.py`).** `banshee` in `SIMULATED_VEHICLES`, `SEAT_LABELS["banshee"] = ("B-driver",)`. `vehicle_load_magic` of an `ai_actors` squad into a Banshee = `CAMP_VEH_LOAD_SQUAD` mask 1 (same op as the dropship squads); an `ai_command_list` of a reference whose pilot
  drives a Banshee ALSO compiles `CAMP_VEH_RECORDING` (recording = `BANSHEE_RECORDING_BASE` 900 + the scenario command list index, value mode 0 hover at the end or 2 = the list ends with `die`) and a row of `runtime_audit.json` `banshee_flights` ({object, list, recording, start flag or `after` list, mode}).
  The list may hold only `set radius`, `go to`, `die` (anything else is an error; the skip-and-log compile of a30 logs it and flies nothing). 117 -> 109 skipped nodes (the 4 Banshee teleports and 4 enterable flags are real now). Package version stays 5 (`CAMP_VEH_RECORDING` accepts mode 2: rebuild the package with the runtime).
* **Data.** `recorded_paths.py fly_list / bake_banshee_flights` bake each flight to a DCVP (the P-C1 format, stride 4): `vehpaths.bin` 104,532 B, 42 paths (38 + 4). Flights: `pass_banshee_1` rec 900 (390 ticks, flag 36 to the point of `lz_banshee_1`, ends hovering 1.3 wu past the point: the coast)
  and 902 (749 ticks, from there through the four waypoints, ends at speed 0.22 wu/tick at the last), `pass_banshee_2` rec 901 (396) and 902 (825). Rebuilt with `convert_campaign.py --map a30` (`a30.dccp` 132,228 B) and `recorded_paths.py --map a30 --pack`. The Banshee model (181 triangles, 22 KB of textures)
  is loaded for a BSP with a Banshee placement because the type is in `kinematic_mask`.
* **The flight model (the port's own, a DEPARTURE from `physics_update`).** Per tick: speed seeks full throttle with the tag's numbers (0.22 wu/tick, +0.008 / -0.016 per tick: OpenCE's `physics_variable_speed_update`), the forward turns toward the target by angle * 0.2 / pi (the tag's turn rate, first order, no angular inertia),
  up = global up pushed off the forward, the velocity follows forward * speed within the tag's acceleration / deceleration per tick. A `go to` ends within max(set radius, 0.12 wu, one tick of full speed) of its point in 3D; `keep moving` atoms do not slow down; after the last atom the ship coasts to a stop (hover),
  or with `die` the path ends at speed. Constraint: the antigrav mass points (mass 4000, inertia, two powered points) need `physics_update` and its traces (19 a tick on the Pelican) for a ship that only follows a script; the bake costs nothing at run time and gives the same flight every time.
  Remaining difference: no sway, no bank into the turn, no slip lean (`yaw = cross2d(desired, velocity) / max speed * max left turn`), no obstacle avoidance, no antigrav bob; the speed ramp and top speed are the tag's. HYPOTHESIS: the arrival tolerance and the first order turn stand for the AI's arrival test and the angular lag. NOT compared with a real OpenCE flight.
* **Runtime (`src/vehicle.c`, `src/level.c`).** `vehicle_ride_load` also fills the driver seat of a fighter type (`dcvh_type_t.vehicle_type` 5): rider kind 2 (an encounter unit, reserved by spawn id and bound to an actor slot while resident, kept resident by `populate_actors`), `vehicle_t.pilot` / `pilot_seat`; `v->driver` stays free
  (-1 is no driver, 0 would be the player). Leaving the seat (`vehicle_exit_actor`: the pilot died, was erased, was unloaded) makes the pilot LOST: the path stops and `kinematic_pass` -> `fall_tick` drops the ship under `VEHICLE_GRAVITY` with the velocity it had, one sphere sweep (radius 0.6 wu) a tick: a floor (normal.z >= 0.7) stops it for good,
  a wall or steep slope removes the velocity into it and it slides on (tested on the real a30_a: the first version stopped in mid air on a cliff face 9 wu above the floor). A flight with mode 2 ends the tick after its last pose: the pilot is LOST, `pilot_kill[]` tells the level, which kills the actor in the seat for real (`vehicle_pilot_die`:
  the combat world carries the death, as the `die` atom and `ai_kill` do). `vehicles_t` 2,620 B of 4,096 (`vehicle_t` 256 B).
* **Differences from OpenCE (constraint, smallest adaptation, what remains different).** (1) The flight model above. (2) The wreck: no tumble, no bounce, no crash damage, no explosion; it lies where its sphere stopped (a30: far below the pass, near z -73 in the host route). The corpse of the pilot stays where he died (no ragdoll):
  HYPOTHESIS that it hangs in the air at the death spot, check in the dev image. (3) The mid Banshee stand still at their flag with a seated, silent pilot: the AI's combat flying and the pilots' fire are not ported (a seated unit does not fire, SPEC D8). (4) Nothing can hurt the ship: vehicles take no damage in the port, so the only way to
  bring a Banshee down is to kill its pilot. (5) `ai_erase` of the encounter (cont_banshee_kill) frees the seat of every pilot at once, which drops a mid Banshee that the script has not destroyed yet; OpenCE deletes the actors the same way and leaves the ship pilotless (falling). (6) A pilot that is not resident when his flight ends
  is not killed (the level pins seated riders, so this needs the unit to be evicted by something else). (7) A BSP switch empties the vehicle table, as for every vehicle. (8) No weapon, no hover effect (the engine and contrail sound are F7, "Vehicle sound" below).
* **Tests.** `tests/banshee_test.c` (43 checks, strict and fast math: the pilot seat, the Pelican driver seat still refused, bind, exit, fall on a floor within 3 ticks of the ballistic time, the wall slide, the real flights end to end with the kill queue), `tests/banshee_route_test.c` (the compiled a30 package through
  `mission_lz_banshee` and `mission_mid_banshee` with the real vehicle table and the real a30_a collision BSP: both ships get their own pilot, fly to within 3 wu of the lists' points, the second flights end with the pilot dead and the wreck at rest on the world; the mid ships stay at their flags), `tests/test_banshee.py` (27: the compiler
  with a synthetic inventory, the flight bake on synthetic and real numbers, the runtime harnesses, the level wiring source rules), updated `test_campaign_a30.py` (109 skips, 16 squad loads), `test_vehicle_paths.py` + `vehicle_path_test.c` (42 paths), `test_vehicle_scripts.py` (the real `level.c` glue now holds `vehicle_pilot_die`), `dropship_route_test.c` (leaves the Banshee ops to its own test), `campaign_test.c` (mode 2 is valid).
  `src/level.c` cannot be built on the host (no KOS): its additions are covered by the source rules and the glue harness only.
* **Dev image check list (not built).** (1) At the pass: two Banshee appear at the cliff flags, fly in toward the landing zone (about 13 s) and hover; their pilots sit in the cockpits (idle pose at the seat marker, `VEHICLE_ACTOR_SEAT_DROP`); (2) after the wait they fly the long route west (about 25 s) and the pilots die at its end, the ships drop and stay;
  (3) shoot a pilot while a Banshee flies: it must lose its path and fall; (4) the mid Banshee at the cave side hover motionless with a pilot; (5) the pilot corpse after the `die` (does it hang in the air?); (6) frame cost with 2 Banshee + 2 pilots + a dropship wave.

## Lifepods and the a30 opening (P-C5, 2026-10-19)

Caveman note. Five lifepod_entry in a30 now fly their scripted entry. Three lifeboats in `mission_first` (after the Pelican brings the jeep) and two intro pods in `cutscene_intro`
(the opening of `mission_a30`, which is no longer a skipped static). Pods move by baked paths, same as Pelican, dropship, Banshee. Camera of the intro follows the first pod. Host tested, no CDI built,
nothing booted. The Chief, the pilot, the pod animations and the Chief's first person last shot are NOT there (listed below).

* **OpenCE traced first (CONFIRMED as read).** `units/vehicles.c` `update_alien_fighter_physics` :2395 picks `_old` (:1051) for physics radius > 0 (lifepod_entry 1.0), `_new` (the Banshee) for radius <= 0.
  `_old` with 2 powered mass points: desired facing, `perpendicular` = global up pushed off the facing, `thrust = (vehicle.speed - forward.v) * mass * 0.05`, `lift = |forward.v / max_forward| * mass * g * 1.05` (g NOT scaled by the
  physics gravity scale, which is 1 here), `force = lift * up + thrust * forward`, `yaw = (facing.i v.j - facing.j v.i) * pi/2 / |max_forward|`, `yaw_vectors`, the torque of the plane (quaternion of inverse(desired) * actual)
  with the factor **4/30** where the plane has 1/30, both scaled by `seat_power[0]`; the two powered points get `antigrav_fraction = seat_power[0]` and the identity rotation, then `physics_update` -> `physics_update_old`
  (`physics/physics.c` :1669). Its powered branch (:2050, flag bit 6 antigrav; both lifepod rows have flags 64) shoots a ray straight down of (point radius + antigrav height) from the mass point (`collision_test_vector`),
  `height = length * t - radius`, `alignment = pin_fraction(up.k, k0, k1)`, `force = plane normal * ((effect^2 * g - n.v * damp) * antigrav_fraction * strength * mass * alignment)` with `effect = 1 - height / antigrav height`
  (1 when touching). `units/units.c` :6058 `unit_update` ramps `seat_power[0]` by `+1 / (powerup * 30)` per tick while the unit is actively controlled (a running recording) and `-1 / (powerdown * 30)` otherwise: the lifepod's
  powered seat times are 2 s up and 1 s down (the Pelican's are 0, so its power is 1 at once). `vehicle_update` :2565 speeds exactly as for the plane. The recording thread ends the tick after the last control
  (P-C1 appendix item 2), so a `recording_play` pod is left to its physics (seat power falls in 30 ticks) until the script destroys it.
* **Script shape (CONFIRMED from the decoded scripts).** `mission_first`: `object_create @lifeboat_N`, `object_teleport` to cutscene flag 6 / 8 / 7, `recording_play_and_delete` of recording 9 / 8 / 10 (426 / 372 / 556 ticks),
  right after the Pelican's first recording. `cutscene_intro` (called by `mission_a30` under `(if (cinematic_skip_start) ...)`, 635 ticks plus the camera waits): fade, `camera_set` to the points 2, 3, 4 (210 and 150 tick
  transitions), `object_create` of `intro_pod` and its pilot, `objects_attach`, `custom_animation`, `object_teleport @intro_pod` to flag 11, `recording_play` 54 (328 ticks), sounds and the title, `camera_set_relative 13:24 0 @intro_pod`
  (the point is an offset from the pod, no transition) 160 ticks after the recording starts, rumble, the airbrake animation, `objects_detach`, `object_destroy`, `object_create_anew @intro_pod_2` / `@chief` / `@pilot_intro`,
  `unit_enter_vehicle @chief @intro_pod_2 "stand"`, flag 52, `camera_set_first_person @chief`, `recording_play` 60 (the Chief) and 61 (`intro_pod_2`, 160 ticks), fades, `cinematic_screen_effect_*`.
* **Compiler (`tools/assets/convert_campaign.py`, `campaign_maps/a30.py`).** `lifepod_entry` in `SIMULATED_VEHICLES`, the 5 pods in `VEHICLE_PATH_OBJECTS`; `cutscene_intro` leaves `SKIPPED_STATICS` (only `cutscene_bridge` stays);
  `recording_play` (no end action) of a lifepod_entry compiles to `CAMP_VEH_RECORDING` mode 0 (hold the last pose; `recording_play` of a ship stays refused, no a30 use); `camera_set_relative` compiles to the new
  `CAMP_VEH_CAMERA` 14 (aux names the vehicle, arg the cutscene camera point, value the transition, which must be 0: a30's only use, anything else is skipped and logged). Package version stays 5 (the validator accepts the new
  op: rebuild `a30.dccp` with the runtime). Skipped nodes 109 -> 112: the `cutscene_intro` static counted as 1, its unported lines are now listed one by one (below), minus the 5 pod teleports and 5 recordings that became real.
* **Data.** `recorded_paths.py`: `pod_model`, `pod_tick` (the solver above), `simulate_pod`, `A30_POD_CHAINS`, `bake_a30_pods`, `PlaneProbe.down` (the antigrav ray through `coll_trace`, `tests/plane_probe.c pp_down`); the planes'
  `PlaneModel` still refuses powered points, so a Pelican or dropship can never be baked by this solver by mistake. The five paths join `vehpaths.bin` (DCVQ v1, now **47 paths, 115,116 B**; `a30.dccp` 133,996 B), each bounded by
  the DCVP rule (<= 0.25 wu and 3 degrees against its own float64 run): stride 4 for lifeboat_1, lifeboat_3 and intro_pod_2, stride 2 for lifeboat_2 (3,938 B) and intro_pod (2,762 B), because their touchdown / skimming turns the pod
  within a few ticks (the stride is a field of each DCVP header, the runtime already reads it). `recording_play` pods get 60 (intro_pod) and 90 (intro_pod_2) ticks of uncontrolled tail baked after the recording and the hold flag;
  the scripts destroy them at +290 and +195 ticks, so the tail is never seen at full length. float32 and float64 runs agree to 0.000 wu (all five).
* **Runtime (`src/level.c`, `src/campaign.c`).** The lifepod_entry is a kinematic type because its placements own paths (`vehicle_type_kinematic`): created, moved by `vehicle_record_play`, drawn, deleted at the end of a delete
  recording; no `vehicle.c` change. New: `CAMP_VEH_CAMERA` -> `script_camera_set_relative`: the pose of the camera point (orientation and field of view) with its position taken as an offset from the vehicle, **followed every
  frame** by object name (`script_camera_follow`, called at the top of `render()`, so a recycled slot never captures the camera; when the object is gone the camera stays, as OpenCE's failed lookup leaves the result alone); an
  absolute `camera_set` ends a relative one.
* **What the opening plays now.** Black, fade in, the three camera shots, the looping and impulse sounds, the chapter title, the pod flying over the canyon with the camera on it, the white fades, the rumble, the second pod
  flying in, the final fades. **What it leaves out (skipped and logged, 11 nodes in `mission_a30`):** `objects_attach` x2 / `objects_detach` (the pilot sitting in the pod), `custom_animation` x3 (the pilot's idle / heads_up clips and
  the pod's "vehicle airbrakes-off"), `unit_enter_vehicle @chief` and `recording_play @chief` (the Chief in the pod: a named biped has no unit in the port, only the player and ai_actors units seat),
  `camera_set_first_person @chief` and `cinematic_set_near_clip_distance`, plus the older `ai_allegiance`. The last shot therefore keeps the camera where the previous `camera_set_relative` left it (the destroyed pod: the camera stays) while
  the sounds and fades finish, about 9 seconds (285 ticks).
* **Differences from OpenCE (constraint, smallest adaptation, what remains different).**
  1. Baked on the PC instead of simulated (as P-C1 for the planes; constraint: CPU, the shared trace budget, determinism). The solver is the one above on the collision BSP; what differs from OpenCE is the ground: the point ray of the P-B2 adapter
     for the ground spring and a plain downward ray for the antigrav probe, both against the collision BSP only (OpenCE's `collision_get_features_in_sphere` and a probe that also sees objects: scenery, other vehicles, the player). Nothing
     can push or block a pod. **Sensitive:** the pods skim the canyon (36 / 141 / 21 / 85 / 25 ticks of 426 / 556 / 372 / 388 / 250 have a surface within 4 wu of the origin), and a run with the ground and antigrav left out differs from the
     shipped one by 3.0 / 9.4 / 1.9 / 24.4 / 21.6 wu (up to 46 degrees): the absolute pose is the first thing to judge on the dev image (HYPOTHESIS: the point-ray ground and antigrav stand for the feature query closely enough). The
     only external anchor is that `intro_pod_2` ends about 13 wu south-south-west of the a30 start (31.6, -103.5) at 56 wu height and `intro_pod` ends over it at 59 wu, which looks like the scene's intent (the downed pod at the player's start); it is not a measurement.
  2. `camera_set_relative`: HYPOTHESIS (OpenCE `camera/observer.c` was not read): the camera sits at the object's centre plus the point, with the point's orientation and field of view. The source computes an offset and a depth in the object's
     yaw frame (`scripted_camera_update` :412-:448) for the observer to turn into a position; the port takes the unrotated sum. The object is the vehicle's centre of mass, OpenCE uses the bounding sphere centre. A transition > 0 is not supported.
  3. The recording of a pod holds its last pose (mode 0) instead of falling; the baked tail makes the visible difference small (a pod destroyed 290 ticks into a 328 tick recording never reaches it).
  4. SUPERSEDED BY WORK ITEM F for the opening ("The opening's skip" below). Until then: `cinematic_skip_start` was the approximated-true predicate: the opening (about 23 seconds) plays on every new game and cannot be skipped (OpenCE lets the player skip a cinematic; `cinematic_skip_start_internal` and the skip input are not ported).
  5. No pilot, no Chief, no pod animations, no impact sound and no effect on the pods (the entry roar is F7, "Vehicle sound" below), no collision (the pods fly through scenery; the lifeboats are deleted at the end of their recording, OpenCE too).
* **Tests.** `tests/test_pods.py` (21: the compiler on a synthetic inventory, the real a30 compile - cutscene_intro compiled, 11 skipped nodes in `mission_a30`, every pod teleported and playing exactly its recording, the solver - seat power ramp
  2 s up / 1 s down, the unpowered tail falls, powered cruise, float32 vs float64, the antigrav probe pushes only within radius + height, the five free-flight paths start at their flags and round trip the DCVP bound, the packed file equals the ground bake,
  the host cinematic test, the level wiring rules), `tests/pod_route_test.c` (the compiled a30 package through the opening and `mission_first` with the real vehicle table: intro_pod created, flag 11, recording 54 at tick 121, the camera on it 161
  ticks into its flight, destroyed 292 ticks after the call, intro_pod_2 on flag 52 playing 61, the three lifeboats on flags 6 / 7 / 8 playing 9 / 10 / 8 and gone 428 / 563 / 375 ticks after their recording started, every pod moved 118 to 313 wu from its start),
  `tests/vehicle_path_test.c` (47 paths, 1,469 checks), updated `test_campaign_a30.py` (112 skips), `test_vehicle_scripts.py`, `test_vehicle_paths.py`, `test_hsc_census.py`, `campaign_test.c` (the camera row of the validator; the route
  waits 700 frames for the opening).
* **Dev image check list (not built here).** (1) The opening: the three shots, the pod crossing with the camera on it (does it frame the pod? the offset rule is a HYPOTHESIS), the sounds, about 9 s of last shot after the second pod; (2) the pods
  skim the canyon: no pod through a wall; (3) after the Pelican's drop, three lifeboats cross the sky and vanish; (4) [work item F: the opening can be skipped with A / Enter / Space once the first checkpoint is written]; (5) frame cost of the pod model (603 / 348 triangles, 29 KB) during the opening.

## Ground and vanishing ships (P-C6, 2026-10-19)

Dev image boot report: enemy ships vanish, troops drop into the ground, the opening camera follows the pod below the ground, units sink in the x10 hangar.
Causes (host evidence; none boot tested):

* **Dropship seat markers never found** (`export_vehicles.py marker_index`): the model's markers are lower case (`cd-passengerl01`), the seat labels mixed case (`CD-passengerL01`). The exporter compared exactly, so all 8 passenger seats got marker -1 and used the model origin, which sits `com_local.z` 2.29 wu under the centre of mass: below the collision floor on 7 of 8 landings (0.02 to 1.04 wu). OpenCE `models.c:780` uses `_stricmp`. Fix: case-insensitive lookup; `assets_build/a30/vehicles.json` now has marker_index 4..11 for L01..R04. Rebuilt with `python tools/assets/build_map.py --map a30 --only vehicles` (stage it with `--stage` before the next image).
* **Drop trace from inside solid** (`level.c vehicle_actor_place_at_seat`): `coll_ground` reports a miss for a sphere that starts in solid and left the spot unchanged. Now it retries 3 wu higher (`VEHICLE_EXIT_LIFT`). Dreamcast adaptation (actors have no gravity).
* **Ship dropped whole when the object share was spent** (`level.c` vehicle draw): ships had no submission priority and sorted behind scenery that the far-scenery ruling draws out to 24/40/100 wu; `verts_left <= floor + 60` then set LOD NONE (c_dropship has no pixel cutoffs, so the full mesh was also the one drawn first). Now ships are promoted in the order with `distant`/`movie_star`/`kind==1`, a spent share gives the FAR mesh, and only a list with under 60 vertices left drops it. The 600-triangle policy and no cards are unchanged. Also: a ship outside every cluster (path point inside solid) is no longer culled past 7.5 wu.
* **Camera under the pod** (`level.c script_camera_follow`): camera point `intro_pod_follow` is 1.29 wu BELOW the pod; the baked pod comes within 0.5 wu of the floor from path tick about 296, so the eye is underground unless the script destroys the pod first (it does at about tick 290; drift between the path clock and the script clock is unmeasured). Now the focus is the bounding sphere centre (OpenCE `observer.c`), and a ray from the object to the eye that meets the collision floor stops 0.15 wu in front of it. This clamp is a Dreamcast guard, not OpenCE behaviour.
* **x10 hangar crew sink** (`cinematic.c update_paths`): a DCRP path has x, y, yaw only; z stayed at the start height while the hangar floor rises 0.4 wu (paths 18 to 26). `level.c cinematic_models` now snaps path actors to the collision floor within 1 wu above and below.
* Not fixed: baked pod and lifeboat paths dip into solid for a few ticks (`intro_pod` ticks 306 to 315, `lifeboat_2` 522 to 555); a10f `tunnel_anti/rear_grunt` start has no floor within 20 wu; `intro_pod_2` ends over a void. Check on a dev image.

Tests: `tests/test_ground_fixes.py` (marker lookup, real a30 `vehicles.json`, source rules); `test_vehicle_scripts.py`, `test_pods.py`, `test_pelican_glue.py` updated for the new glue.

## Marines boarding (work item E, 2026-10-19)

**Coded and host tested; `level.c` and `ai.c` not built for the SH4 here; no dev image built, nothing booted.** The marines of a30 walk to the vehicle seats the scripts name and sit down: the 45 `ai_go_to_vehicle`
(25 on the four Pelicans, 20 on the three Warthogs), the 4 `ai_going_to_vehicle` waits (they wait for the real boarding now), and the named biped `gunner` in the Warthog's gun seat. The skip table fell from 84 to 33 nodes.
The Warthog's gun still fires nothing (D14, below).

* **OpenCE trace (what each function established).**
  `ai/ai_script.c` `ai_scripting_go_to_vehicle` :2903 and `_override` :2930 (hs.c :3925-3933, :14903-14904 are the evaluators) call `ai_scripting_go_to_vehicle_internal` :4500: the available seats are
  `units/units.c vehicle_scripting_find_available_seats` :5252 (every seat whose lower case label contains the text, not filled), the actors of the ai reference are collected with their squared distance to the vehicle origin
  (3D, `dy*dy + (dx*dx + dz*dz)`, :4546) and whether their action is already `_actor_action_vehicle` (:4548), sorted by `ai_scripting_vehicle_candidate_qsort` :4481 (not going first, then nearest), and each one in that
  order takes the first free seat through `ai/actions.c actor_action_try_to_enter_vehicle` :3713 (the seat is then NONE'd, one seat per unit). Without `_override` the loop stops at the first unit that is already going
  (:4560). `ai_scripting_going_to_vehicle` :2078 counts the actors with `state.action == _actor_action_vehicle` and that vehicle. `ai/action_vehicle.c`: `action_vehicle_setup_specific` :707 (the unit must be in no
  vehicle, the vehicle desirable, a path to the entry point), `action_vehicle_desirable` :211 (not dead, `up.k >= 0.5`), `action_vehicle_perform` :775 (every tick: the 150 tick stuck check :813-830 with a 5 wu distance and 8
  strikes, the seat evaluated by `action_vehicle_evaluate_seat` :261, `within_range = distance_to_seat < 0.7` :387, then `unit_enter_seat` :870, `pathfinding_failures > 50` :912). `objects/objects.c object_delete_recursive`
  :5117 deletes the children of a deleted object: the units seated in a Pelican that `recording_play_and_delete` removes go with it.
* **Compile.** `CAMP_VEH_GO_TO` 15 (`arg` the ai reference of the encounter, platoon or squad, `aux` the vehicle, `value` the seat mask of the text plus 65536 for the override form; the mask is built from the module's
  `SEAT_LABELS`, now with the Warthog and the Pelican) and `CAMP_P_VEH_GOING` (`ai_going_to_vehicle`, answered by `CAMP_VQ_GOING`). A text that matches no seat, or a vehicle the runtime does not simulate, is skipped and logged.
  The package version stays 5 (appended ops, no a10 byte changes: `test_campaign_split.py`).
* **Run time (`src/vehicle.c`, `src/ai.c`, `src/level.c`).** `vehicle_board_order` is `ai_scripting_go_to_vehicle_internal` over a table of 16 rows in `vehicles_t` (so a checkpoint keeps the walks with the vehicles). Each
  AI tick `vehicle_board_step` is `action_vehicle_perform`: it gives the walker the floor under the seat marker as its destination, `ai.c` steers it there (`AI_U_BOARD`, the same `steer` as a command list go to: portals, body
  checked corners, the stuck detour; an order to move wakes a dormant actor, actor_moving.c:2262-2270), and within 0.7 wu of the seat marker (2D) the unit takes the seat as a reserved rider (the P-C3 mechanism: rider kind 2 with
  its spawn id, bound to an actor slot while resident, held at the seat marker by `vehicle_riders_frame`, `GP_AI_SEATED`). The walking units are pinned resident like seated ones (`populate_actors`: rider-pinned actors sort first),
  so `GP_MAX_ACTORS` stays 32; `tests/stream_test.c` still passes with the gunner in the table.
* **The named biped `gunner`.** `mission_first` runs `object_create @gunner`, `unit_enter_vehicle @gunner @jeep "w-gunner"` and `ai_attach @gunner first_marine/left_back`. The port has no unit outside the AI actors and the
  player, so the module's `NAMED_BIPEDS` makes the biped one more spawn row (id 250, after every encounter row) of that squad, with the biped's placement as position, marked in the row flags
  (`CAMPAIGN_SPAWN_NAMED_SHIFT`). Its `object_create` is a `CAMP_SPAWN` of the named reference (`CAMP_AI_NAMED | object name`, kind 3: matches only that row; the `ai_place` of `first_marine` does not create it), the enter
  reserves the gun seat by spawn (`vehicle_ride_reserve`, resident or not), the `ai_attach` compiles to nothing (it is the squad's row already; any other squad is a skipped op). It counts for `ai_living_count first_marine` from its
  object_create on. The jeep may be lifted with the gunner in it (`vehicle_cargo_load` refuses only a vehicle the player sits in; OpenCE `object_attach_to_marker` moves the children).
* **Departures (constraint, smallest adaptation, what remains different).**
  1. *No enter clip, no facing test.* The baker has only the Chief's seat clips; the marines' are not baked. The unit takes the seat the tick it is within 0.7 wu of the seat marker and appears in it (OpenCE walks a
     clip and checks `facing_dot > 0.6`). It stands in the idle pose in the seat.
  2. *The walk goes to the floor under the seat marker* (`VEHICLE_BOARD_FLOOR_DROP` 12 wu, retried 3 wu higher), not to the enter animation's entry point (`unit_get_seat_entrance_point`; those offsets are baked for the
     Chief's seats only). Under a hovering Pelican that is the ground below its belly. No floor within 12 wu: the walk fails after 50 steps like a pathfinding failure. HYPOTHESIS: the Pelican hovers low enough over its
     landing spots for that; not measured on the real BSP.
  3. *Only resident units walk.* The ordered units are the living, placed actors that exist now (32 slots); a unit far from the player is not made. OpenCE keeps every actor active. The scripts' boarding happens where the player is,
     so the units of the reference are near; a unit that is not near does not board and does not hold the wait.
  4. *A dead end ends the walk.* OpenCE's rules are kept (8 stuck windows of 150 ticks, 50 failed steps, a vehicle on its side, a taken seat). Added, Dreamcast: `VEHICLE_BOARD_MAX_TICKS` 3600 (2 minutes) ends any walk, so a
     path that circles can never hold a script. A walk that fails leaves the unit where it stands and its squad logic takes over.
  5. *One seat per unit at the order.* OpenCE can send two units to one seat and lets the race decide (`action_vehicle_evaluate_seat` :326-361); the port does not give a seat somebody walks to.
  6. *Marines do not board while braindead* (`ai_braindead` stops movement, actors.c:3444): the walk fails by the stuck rule after 40 s.
  7. *The riders of a deleted vehicle are erased* (`vehicle_delete`, queue `lost`): inactive like `ai_erase` of that unit, no body, no drop. A BSP switch still empties the vehicle table without deleting the riders (P-C3 item 6).
  8. *The gunner is a spawn row, created at its `object_create`*, OpenCE makes it an actor at the `ai_attach` a few ticks later. No difference a script can see.
  9. *No boarding voice.* OpenCE has `vehicle_entry` / `vehicle_exit` communication types (`ai/ai_communication.c` :158-160); `aivox.c` has no vehicle event, so the marines get in silently ([AUDIO.md](AUDIO.md) "Marines boarding").
  10. *A walking marine may still shoot.* `action_vehicle_control` (:166-197) clears `shoot_at_target` and the stances; the port's `GP_AI_OBEY` stops the chase, not the fire (all eight `ai_flags` bits are taken, no bit left to say "do not shoot"). A marine that sees an enemy on the way to the Pelican fires from the move.
  11. *The walk destination follows a moving seat marker only after a 0.4 wu drift* (`VEHICLE_BOARD_DEST_SLACK`, review fix). `ai.c steer` keys its path and its stuck strikes on the exact destination point; a landing Pelican moves the marker every tick, which would replan every tick for every walker and never reach a strike. Not traced in OpenCE how often `action_vehicle_perform` re-plans for a moving entry point; this is a pure Dreamcast cost guard.
* **The gun does not fire (D14, unchanged).** `GP_AI_SEATED` units neither move nor shoot (`gameplay.c`). What firing needs, from OpenCE: `ai/actors.c` :984, :1595-1630 set `input.vehicle_gunner` when the unit is the vehicle's
  `gunner_object_index`; `ai/actor_combat.c` :334, :415 and `ai/actor_looking.c` :1256, :1366 give the gunner its own targeting and aiming; the weapon is the seat's `weapon` tag (`dcvh_seat_t.weapon_tag` is exported, the
  chaingun and its projectile are not in `weapons.bin`: `export_weapons.py` ORDER has the eight infantry weapons) fired from the gun node's marker with the turret's yaw and pitch limits. That is a weapon export, a projectile
  damage table, a gunner branch in `gameplay.c attack` and the turret aim of `vehicle.c`: not cheap, so not done, and not faked with the marine's rifle (that would be an invented substitute, AGENTS.md).
* **Deadlock analysis.** The four boarding waits are `(sleep_until (= 0 (ai_going_to_vehicle @pelican)) 45)` in `mission_first` and `... 15` in the three build scripts, and the scripts give them no timeout, so the
  compiled waits have none either (`test_campaign_a30.py test_the_boarding_waits_are_real_and_keep_the_own_timeouts_of_the_scripts`). What bounds them is the walk: it ends by the OpenCE stuck rules or the 2 minute backstop,
  and a unit that is gone ends its row at once. The extraction scripts wait for the player (timeout `delay_lost`) and do not wait for the marines.
* **Tests.** `tests/vehicle_test.c test_boarding` (order: nearest first, tag order, one seat each, override, already-going stops the loop, seated units skipped, a vehicle on its side; step: destination, arrival, stuck, backstop,
  not resident, gone, no floor, seat taken by the player; destroy, delete and the lost queue; `vehicle_ride_reserve`), `tests/vehicle_path_test.c` (a jeep with an AI rider is cargo, the player's is not),
  `tests/ai_test.c` (`AI_U_BOARD`: walks to the spot, stands without one, clears itself), `tests/campaign_test.c` (`test_named_spawns`, GO_TO and `CAMP_P_VEH_GOING` validation), `tests/test_vehicle_scripts.py` (the compiler,
  and section 10 of the glue harness: the real `level.c` `vehicle_script_event`, `board_*`, `vehicle_boarding_tick` and `vehicle_lost_riders` over a host vehicle table), `tests/test_campaign_a30.py` (33 skips, no gated wait, the
  45 masks, the gunner row), `tests/pelican_route_test.c` (the compiled a30 package: the scripts wait for the real boarding, 6 marines walk to the `foehammer_first` seats and leave with it, the extraction seats the cliff marines,
  both still reach `game_won`), `tests/stream_test.c`.
* **Boot checklist (dev image, not built).** After `mission_first`'s Pelican has dropped the jeep: the gunner stands in the gun seat of the jeep from the moment it is created (also while the Pelican carries it); the
  base marines walk to the jeep (passenger seat) and the Pelican (rear seats) and vanish when the Pelican flies away; nothing waits for ever (the Pelican leaves a few seconds after the last marine sat; the host route needs 14 seconds from the first order); the cliff / rubble /
  river extractions seat their marines before the player boards; a dropped jeep with marines aboard drives with the gunner and the passenger in it.

## Ship presentation and misc gaps (work item F, 2026-10-19)

Caveman note. Dropship doors now open and close, `object_set_collideable` is a real flag, `ai false`, `damage_object` on the player and the `(player1)` teleports are handled, and the opening of a30 can be skipped. Host tested, nothing booted, no dev image built by this item. The riders' exit and seat clips and the mid Banshee's air combat are NOT done (reasons below). a30 skipped nodes 33 -> 12.

* **OpenCE traced first (CONFIRMED as read).**
  * Doors: `units/units.c unit_open` :5436 and `unit_close` :5448 (hs `unit_open` / `unit_close`, `hs.c` :14256) call `unit_animation_set_state(_unit_state_opening / _closing)`. `unit_animation_set_state` (~:10520) restarts nothing when `new_state == the current state` (:10551), looks the clip up in the unit seat of the graph at seat animation slot `_unit_seat_animation_opening` 27 / `_closing` 28 / `_hovering` 29 (`units.h` :247-:249; the lookup :10656-:10663), and blends from the previous pose over `unit_animation_compute_interpolation_frame_count` = 6 ticks (:10027-:10050). `unit_update_animation` (:10419) holds the last frame of an opening / closing clip (`--frame_index`), `unit_animation_state_interruptable` (:7966) lets the vehicle's per tick `state_desired = idle` (`vehicles.c vehicle_update` :2735-:2742) NOT interrupt it. Nothing in the tree ever sets `_unit_state_hovering`, so the 200 frame `stand hovering` clip of the dropship never plays in OpenCE either.
  * Collideable: `objects/objects.c object_scripting_set_collideable` :763 sets `_object_no_collisions_bit`. Its two readers: `physics/collisions.c` :1794 (object features of a sphere query skip the object) and `units/vehicles.c` :2677 (plane / fighter floor and ceiling push; both are 0 on the a30 BSPs).
  * `ai`: `hs.c` :14285 -> `ai/ai.c ai_globals_ai_active` :556; `ai_update` :1946-:1969: with `ai_active` off no conversation, encounter or actor update runs, `actors_freeze` zeroes the actors' control data once.
  * `damage_object`: `hs/hs_library_external.c hs_damage_object` :807 -> `objects/damage.c damage_data_new` :499 + `object_cause_damage` :1410: `total_damage = ((1 - scale) * damage_minimum + real_random_range(damage_lower_bound, damage_upper_bound) * scale) * multiplier` (:1458-:1465, scale and multiplier 1), no difficulty factor without an owner team (:1493-:1499).
  * `(player1)` is NONE in single player and `hs_object_teleport` does nothing for NONE (`hs_library_external.c` :1037).
  * Skip: see "The opening's skip" below.
* **The door data (baked, checked against the real a30 tags).** `vehicles\c_dropship\c_dropship` graph: 3 nodes (`frame root`, `frame bay_door_left`, `frame bay_door_right`), 4 clips: `idle` 2 frames, `stand closing` 14, `stand hovering` 200, `stand opening` 14; the `stand` seat's animation slots 27 / 28 / 29 point at opening / closing / hovering, the weapon class has no animation at all, so the idle state plays NO base animation and the doors are drawn at the model's default node orientations. Those are NOT closed: the default left door rotation is (-0.561, 0.561, -0.430, 0.430), the closed pose (`idle`, the first frame of `opening`, the last of `closing`) is (-0.707, 0.707, 0, 0). That is why every dropship script calls `unit_close` right after `object_create`, and why the port drew every ship with half open doors until now. The Banshee's graph also has `stand opening` / `stand closing` (22 frames, the canopy); no a30 script calls them.
* **Baker.** `convert_anims.py bake_vehicle` reports `door_open` / `door_close` (DCN2 clip index + 1, 0 none) from the `stand` seat's slots 27 / 28; `export_vehicles.py` writes them into the two bytes of the `vehicles.bin` type row that were pad (row size unchanged 184, an old file reads 0 = no clip). a30: c_dropship 4 / 2 (DCN2 clips 3 and 1), Banshee 2 / 1, everything else 0.
* **Compiler.** `unit_open` / `unit_close` of a simulated vehicle = `CAMP_VEH_DOOR` 16 (arg 1 opening, 0 closing), `object_set_collideable` of one = `CAMP_VEH_COLLIDEABLE` 17 (arg 1 / 0), `ai` = `AI_OP_ACTIVE` 21 on a `CAMP_AI` event, `damage_object` of `(player0)` = `CAMP_PLAYER_DAMAGE` 7 (value the upper, arg the lower bound as float bits) plus the effect's flash, two vibration motors and sound (the same helper `damage_new` uses, a10's events unchanged), `(player1)` teleport or damage = a note ("Single player"). The compiler refuses a `damage_object` whose tag has a player material modifier other than 1.0 (the runtime would get the number wrong): `effects\damage effects\shock explosion` has lower bound 30, upper bound 50 and 1.0 for `cyborg armor` / `cyborg energy shield`. A type with no door clips keeps the state and draws nothing. Package version stays 5 (appended ops; a10 bytes unchanged).
* **Runtime.** `vehicle_t.door_state / door_prev / door_tick / door_prev_tick` (8 bytes a vehicle, `vehicles_t` stays under 4 KB), `vehicle_door` (the OpenCE rule: the same state again changes nothing), `vehicle_node_pose` fills `door_clip` / `door_frame` / `door_prev_clip` / `door_blend` ((tick + 1) / 6 for the first 6 ticks), `kinematic_pass` counts the ticks, `anim.c anim_orient_state` makes the clip the whole pose (the default orientations only fill the blend's "from" when there was no earlier state) and `level.c pose_vehicle` applies it before the steering, wheel and suspension overlays. `VEH_F_NO_COLLISIONS` is the collideable flag (`vehicle_set_collideable` / `vehicle_collideable`): it travels in the checkpointed table, but NOTHING READS IT: the port's ships have no collision geometry for the player, the AI or the Warthog at all (`vehicle_trace` meets only the BSP, the doors and the bridge) and a30's `vehicle floor / ceiling` are 0. `ai_update` returns early while `ai_state_t.inactive` (the actors are held with `GP_AI_BRAINDEAD`, the gameplay freeze: no sensing, moving or firing; the squads' own braindead flags are untouched). `level.c player_script_damage` draws `lower + (upper - lower) * random01` from the gameplay stream and calls `gameplay_damage_player` (the shield and body pools, raw damage like a script's).
* **What the a30 scripts do with them.** Doors: 11 `unit_open` and 23 `unit_close` on the 11 scripted c_dropships (close at creation, open 60 ticks before the first `vehicle_unload`, close again after the last one and once the ship is on its way). Collideable: 11 `false` calls, each after the ship has unloaded and taken off (so the ship was collideable while it hovered; in the port it never collided). `ai false`: the three extraction cutscene bodies (`mission_extraction_*_skip`, which `ai_erase_all` has already emptied). `damage_object`: `con_emitter_death` (continuous): every 90 ticks, 30 to 50 damage while `(player0)` stands in `beam_emitter_killer_1` (1.5 x 2.6 x 2 wu at (6.8, 44.5, 59.6)) or `_2` (2.5 x 1.4 x 2.4 wu at (-554.5, 188.3, 65.7)). `(player1)` teleports: the same three cutscene bodies.
* **Differences from OpenCE (constraint, smallest adaptation, what remains different).**
  1. The blend's "from" pose is recomputed from the previous state's clip at the tick it was left (a retrigger inside the 6 tick blend blends from the older pose), as the actors' animator does; OpenCE snapshots the node orientations. A door call every few ticks would show it; a30 never does.
  2. The counter starts at frame 0 on the tick of the call and counts in `kinematic_pass`; up to one tick against OpenCE's `unit_update_animation` ordering (not measured).
  3. Collideable has no reader (above). Mechanism, not a decision: when something collides with vehicles (a Warthog against a landed dropship, an AI body test) it must read `vehicle_collideable`.
  4. The doors' clip is not tied to a hull collision (there is none); the unloaded troops still step out at the seat's exit spot and are dropped to the floor at once ("Dropships and riders" difference 1).
  5. `ai false` freezes through the existing braindead mirror and does not zero projectiles in flight or stop a unit's current animation (`actors_freeze` only clears control data). The AI's conversations and encounters are not updated either (the squad delay timers stop).
  6. `damage_object` draws from the gameplay stream (deterministic, checkpointed), not OpenCE's global random; no damage direction, so no directional ping animation (the player has none), no `instantaneous acceleration` push (2.0 in the tag; the player's physics has no impulse input from scripts). HYPOTHESIS: the player's `damage_flags` / shield stun of `shock explosion` are 0 (read from the tag), so nothing else is lost.
* **Rider exit clip and seat clips: NOT done.** The data exists: `anims.json` `riders` rows for the grunt (`CD-passenger*` idle clip 2, exit 0, 30 frames), the elite (idle 10, exit 8, 41 frames) and the marine (`P-rider*` exit 22 to 56 frames, `W-passenger` 26). Why not: (a) the actor animator treats every non-looping base clip as a hard ping (`level.c actor_unit_state`, `actor_advance` calls `gameplay_ping_finished`), so a one shot exit clip needs its own animator state; (b) a seated actor is drawn from `a->pos` / `a->yaw` with the standing pose and the 0.35 wu `VEHICLE_ACTOR_SEAT_DROP` hypothesis, while the Chief is drawn at the full seat marker matrix (`vehicle_seats_setup`, `sync_vehicle_placements`): a sitting clip's root height relative to the marker has not been judged for actors, and an unverified offset would make the riders float or sink; (c) OpenCE detaches the unit with the clip's exit velocity and lets physics drop it, the port has no actor gravity. Smallest adaptation (not coded): draw the seated actors like the Chief (full marker matrix, rider idle clip), hold an unloaded rider for the exit clip's length in a small level side table (the seat is freed at once), then place it at the exit spot. What stays: riders stand in the idle pose at the marker, leave 5 ticks apart (the script's `sleep 5`) at the seat's exit spot.
* **Mid Banshees (`mid_banshee_1`, `_2`): static hover, kept.** No command list exists for them (`ai_place` of the whole encounter, `vehicle_load_magic` of the two pilots, teleport to flags 28 / 29, no `ai_command_list`), their squads start `searching` with attacking / defending states 6/7/4, and the encounter has 157 firing positions in group `a`. What OpenCE's AI would do once the pilots see the player is a flying fight (`ai/actor_moving.c _actor_vehicle_driver_directional_flying` :3057 / :3251 toward firing positions of the encounter, the Banshee's guns); with no target an idle pilot has no movement order and `update_alien_fighter_physics_new` :936 holds the ship in place, which is what the port draws. NOT ported: the pilots' fight (target selection for a vehicle, firing position choice in 3D, Banshee weapons in `weapons.bin`, damage to the ship). The data to start from is the 157 positions; nothing was invented.
* **The opening's skip.** OpenCE skips: the scenario's static script `cinematic_skip_start` is `(begin (cinematic_skip_start_internal) (game_save_totally_unsafe) (sleep_until (not (game_saving)) 1) (not (game_reverted)))`; `cutscene/cinematics.c cinematic_skip_start` :163 sets `can_be_skipped`, `cinematic_skip_stop` :171 clears it, `game/player_control.c` :1804 calls `main_skip_cinematic` when the accept input is pressed while `cinematic_can_be_skipped()`, `main/main.c main_skip_cinematic_private` :2013 runs `game_state_revert` (the save the script just made) and `game_state_reverted` (`saved games/game_state.c` :442) is true on that tick, so the `if` is false and the cutscene body never runs. The compiler had `cinematic_skip_start` as an always-true constant (so the opening could not be skipped); it was NOT a decision of OpenCE. Now, for the bodies the map module lists in `SKIPPABLE_BODIES` (a30: `cutscene_intro`), `(if (cinematic_skip_start) X)` compiles to the four steps above (`CAMP_CAMERA_SKIP` 3, a `CAMP_CHECKPOINT` totally unsafe, a wait on `not game_saving`, a branch on `not CAMP_P_REVERTED`), and `(cinematic_skip_stop)` to `CAMP_CAMERA_SKIP` 0. `level.c`: accept (pad A, Enter or Space, an EDGE so a button held through the title does not skip) while the window is open and a checkpoint was written since it opened returns status 5 from `level_view`, `level_campaign` restores the checkpoint (the death revert's path) and sets `campaign.reverted`, which stays true until the window opens or closes again (every revert sets it: OpenCE's `game_state_reverted` is true on the tick of any `game_state_revert`, so a retry from the pause menu during the opening skips it too). `autosave_frame` now keeps `campaign.saving` true until the checkpoint is written (the port writes it one tick after the decision, after that tick's scripts, OpenCE writes it before any tick runs), so the saved thread waits at the wait and not already in the cutscene. Departures: the revert reloads the BSP (OpenCE reverts in place; the port's only revert goes through `level_campaign`); `game_reverted` is true until the window changes, not for one tick; accept before the script's own save is written does nothing (OpenCE would revert to an older save in that tick or two). NOT enabled: the three extraction bodies (`mission_extraction_*_skip` end the map with the player seated in a Pelican in flight: a revert to that state has not been exercised); they keep the old always-true predicate. No on-screen prompt (OpenCE has none).
* **Still skipped and logged (a30: 9 groups, 12 nodes).** `mission_a30`: `ai_allegiance` (the port's marines are friends by faction; the allegiance's betrayal rule, `ai_script.c` :3297 `game_allegiance_create` with 5 incidents and the difficulty decay, is not ported), the pilot / Chief staging of `cutscene_intro` (`objects_attach` x2, `objects_detach`, `custom_animation` x3, `unit_enter_vehicle @chief`, `recording_play` of the Chief, `camera_set_first_person`, `cinematic_set_near_clip_distance`: they need the Chief and pilot as scripted units, named bipeds have no unit outside the AI actors and the player) and the static `cutscene_bridge`.
* **Tests.** `tests/test_ship_presentation.py` (25: baker, type row, compiler on synthetic scripts including the skip window, the real a30 counts, host builds, source rules for `level.c`), `tests/ship_door_test.c` (39 checks on the real a30 `vehicles.bin`, `models.pak`, `anims.pak`: state machine, blend, held last frame, the closed pose against the default pose, collideable, checkpoint copy), `tests/skip_route_test.c` (the compiled package: window, save, wait, body or no body), `tests/test_campaign_integration.py` (the real `level.c` `campaign_events`, `save_checkpoint`, `autosave_frame` and `level_campaign` in a harness: the window opens and closes, only a save inside it arms the revert, `game_saving` holds until the write, a skip revert sets `game_reverted` and a death revert does not), `tests/ai_test.c` (`AI_OP_ACTIVE`), `tests/campaign_test.c` (the new ops and predicate are validated), `tests/test_campaign_a30.py` (12 skips), `tests/test_vehicle_scripts.py` (`VEH_OPS`).
* **Dev image check list (not built).** (1) At every dropship arrival the doors are shut while it flies, swing open about 2 s before the troops step out (the clip is 14 frames, half a second) and shut again after the last one; (2) a ship that is created far away never shows half open doors; (3) the first 3 seconds of a30: press A (or Enter) after the black and the first camera: the BSP reloads, you start at the lifeboat without the pods, the white fade in plays; (4) a held A from the title screen does not skip; (5) stand in a beam emitter killer volume (small boxes at (6.8, 44.5, 59.6) and (-554.5, 188.3, 65.7)): 30 to 50 damage every 3 seconds with a flash and a buzz; (6) in an extraction cutscene nothing fires at you.

## Definition of done (SPEC A + B + C): where each item stands (2026-10-19)

Verified = a host test or a reading of the source named here; "boot pending" = nothing was booted by the agent (the user boots). Item numbers are the SPEC's.

| # | Item | Evidence | State |
|---|---|---|---|
| 1 | Pick a30; no ALPHA banner; mission through `mission_a30`; skipped ops in `runtime_audit.json` | `export_map_info.py` (a30 is in `CAMPAIGN`, `alpha` false), `level.c` banner only when `alpha`; `test_campaign_a30.py` (20), `campaign_test a30` route; the audit lists 59 folded skip rows | host verified; boot pending |
| 2 | Waves of `first_*`, `lz_search`, `cave_floor` spawn from their scripts and fight; checkpoints at the `save_*` volumes, revert on death | `campaign_test a30` route (13 checkpoints, 11 spawn events, 37 wakes), `dropship_route_test`, `test_vehicle_draw.py` revert harness | host verified; fighting and revert feel boot pending |
| 3 | The jeep exists as a textured mesh (about 600 triangles, no card), sits on the ground, pose reacts to suspension | `test_export_vehicles.py`, `test_vehicle_pose.py` (1777 checks), `test_vehicle_draw.py`; Warthog 558 / 408 triangles | host verified; boot pending. `test_vehicle_textures.py` has 2 failures in this tree (hull texture 512 px / 10 mips against the expected 256 / 9, texture budget 532,480 against 524,288 B): probably the a30 bitmaps in `assets_build` were built under another texture cap (`src/texcap.h` is untracked work in this tree); not investigated, not touched by P-C5 |
| 4 | Walk up, prompt, action: seated, chase camera, Chief drawn seated, viewmodel hidden, throttle / steer / brake | `vehicle_test.c`, `chasecam_test.c` (116 checks), the `level.c` glue harness in `test_vehicle_scripts.py`, source rules | host verified; feel boot pending |
| 5 | Warthog terrain physics, tips over, coasts, wakes, action exits beside it | `vehicle_test.c` on the real a30 file and BSPs (2,597 checks), `test_vehicle.py` | host verified; the un-flip action is deferred (MISSING evidence) |
| 6 | `objective_cave` completes when the player sits in `w-driver`; save volumes and `mission_cave` proceed | `test_vehicle_scripts.py`, `campaign_test` cave drive; `mission_cave` proceeds only after device group 1; `tests/control_route_test.c` (the built package: examine, touch, group 1, the bridge machine following it), `tests/bridge_test.c` (the real pose, coll tag and cave BSP: the gap is open retracted, closed extended, walkable ledge to ledge), `tests/test_device_controls.py` | **MET on the host (2026-10-19, F1), boot pending.** The bridge control (`bridge_control`, group 1) is a device in the port: the action key on the control the player looks at (`players.c player_examine_nearby_device` -> `device_touched` -> `device_controls.c control_toggle`), prompt "Press <action key> to activate light bridge" (`custom_device`); the `bridge` machine slides out along the same group in 450 ticks (15 s) and its torpedo_bridge `coll` tag is baked into `doorcoll.pak` (it was empty), followed by the player's fall trace and the Warthog's `vehicle_trace`. Also fixed on the way: the baked bridge clip turned its west half round (an unflagged constant rotation offset). Details and the limits: [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "Controls (F1)". Not done: `cutscene_bridge` (skipped by decision: no holo showcase, no teleport to `player0_bridge_done`, no `save_cave_bridge` checkpoint), no control sound, AI does not cross the bridge, and nothing here was booted |
| 7 | Part C: Pelican brings the jeeps, the extraction Pelican ends the map (`game_won`), dropships land with riders, Banshees fly their lists | `pelican_route_test` (jeep let go 1.7 wu from `first_drop`, `game_won`), `dropship_route_test` (12 squads, 94 seated, 96 unloads), `banshee_route_test`, and now `pod_route_test` | host verified; boot pending. Because of item 6 the player cannot reach the extractions in the game |

Honest remainder of A + B + C (all of it is in the ROADMAP row): `ai_go_to_vehicle` (49 skipped nodes, 45 `ai_go_to_vehicle` and 4 `ai_going_to_vehicle`: marines never board; the gated waits proceed) was real after work item E ("Marines boarding"); the gunner seat
fires nothing (the named biped `gunner` sits in it since work item E); the Chief, pilots and the pods' animations; `cutscene_bridge` (skipped by decision, see item 6); the skip button of the opening (work item F made it real; the three extraction bodies stay unskippable); the dropships' doors are real since work item F; player-flyable Banshee, Ghost, Scorpion (M11); effects on every scripted ship (the engine sound is coded: F7 below); the AI combat flight of the mid Banshees;
contact chains and antigrav of the baked paths (planes, Banshees, pods) judged on a dev image only; `src/level.c` and `src/vehicle.c` have never been compiled for the SH4 in this tree by the agent (the last workflow step builds the dev image).

## a30 start inside pod_of_death (boot report 2026-10-19, no code change)

Caveman note. User: pod left of Chief, two glass hatch panels ahead, collision stays, can only go forward. Traced with the real a30 data, host only (`tests/test_pod_start.py`, `tests/pod_start_test.c`, 5 tests OK).

* **Not stale collision, not a draw/collision mismatch.** The scenario player start (`inventory.json` "player starting locations"[0]: (31.6467, -103.456, 58.71), facing 1.6545 rad = north) lies INSIDE the hollow hull of the scenery `pod_of_death` (`lifepod_crashed`, model tag 29, at (31.48, -102.57, 58.66)). In pod space the start is (0.90, 0.02): hull box x -1.37..2.09, y -0.82..0.82. Same coll tag (`convert_object_collision.py`, node 0 hull bsp, 253 vertices) and same `rotation()` matrix as `placement_matrix` draws; the coll bounds equal the render vertex bounds (-1.37..2.09 x +-0.71 x -0.07..1.14), and the drawn hull is symmetric about the pod axis (both walls exist).
* Body slide from the start, 8 wu per heading (pod alone = all scenery together): headings 112 to 135 degrees (north) and 90 reach 2.8 to 8 wu; 157 to 337 degrees (south half, both sides) 0.14 to 0.24 wu. Without scenery all headings run 7+ wu (22.5 degrees meets a terrain bank at 2.6). Trees and rocks start 8+ wu away; doors: none near; vehicles never block the player (the only `coll_set_extra` hook is the scenery one), so the held `intro_pod_2` is not a blocker.
* Hatch panels: model nodes 2 and 3 (x -0.99, y +-0.38) have coll region -1, no collision in OpenCE data either, so the player walks through them. They are the glass drawn ahead of the start.
* OpenCE reading (CONFIRMED data, interpretation HYPOTHESIS): the opening ends with `unit_enter_vehicle @chief @intro_pod_2 "stand"` + `camera_set_first_person @chief`, i.e. the Chief stands in a pod when control starts, and the scenario puts that start in the crashed pod's hull with the open end on his heading. Moving the start, the pod, or dropping the hull collision would be an invention beyond OpenCE; not done. The Dreamcast gap is cosmetic: the cutscene's pod and Chief are not replayed (see Lifepods above), so the pod just "is there".
* Unverified: how it looks on the Dreamcast (seats have no collision in OpenCE either; the camera sits 0.5 wu from both hull walls, near-clip and back-face culling inside the hull not judged); whether the pod's draw near the start is mesh or card.
* **Interior invisible: root cause (2026-10-19, boot report "inside of the pod invisible except the glass").** Proven on the real a30 `models.pak` (tag 29, DCMD): geometry 0 (near, 4,296 triangles) has hull_crashed, glass and the three INTERIOR shaders (`interior_vinyl` 1,769 triangles, `interior_metal` 1,651, `interior_seats` 424); geometry 1 (the low LOD, 296 triangles) has only `lifepod_hull_lod`, glass and the hull. A software raster from the start (model (0.90, 0.02, 0.62), looking along the heading, runtime back-face rule: front = (b-a)x(c-a) along the normals, non-two-sided shaders culled) covers 97 percent of the view with interior parts using the near geometry (vinyl 70, metal 22) and leaves 91 percent EMPTY with the low one (glass 3, hull 5). So culling, winding, the converter budget and near-plane clipping are NOT the cause: the interior exists, it faces the camera, and the low LOD simply does not contain it. The low LOD is drawn because `level.c draw_models` sends far scenery (`.pl` kind 0) to the far version past `scenery_low_by_option` (0 wu at VIDEO 60 percent, 16 wu at 80, 24 wu at 100) and `impostor_choose` does the same for `always_far` (Performance preset), LOD pressure (no card, not hero) or a spent object share. Which of these fired in the boot is UNVERIFIED (settings of that boot unknown).
* **Fix (Dreamcast departure, narrow).** `impostor_camera_inside` (impostor.c) tests the camera against the model's bounding box in placement space; `draw_models` turns a FAR far-scenery mode into NEAR while it is true. OpenCE picks the LOD by projected pixels (`render_model`, detail_cutoff_pixels), so a camera inside a model gets the highest LOD there; this restores that for the box only. Cost: the near mesh of a scenery object only while the camera is inside its box (the pod: 4,296 triangles, the whole interior; trees and rocks cannot be entered). Remaining difference: outside the box the low LOD (no interior) still draws, as for every far scenery. Tests: `impostor_test.c test_camera_inside` (via `test_impostors.py`), `test_pod_start.py PodInterior` (near has the interior shaders, far has none, the level hook exists).

## Cutscene vehicles (WP6, 2026-10-19)

Caveman note. The x10 hangar shows five Warthog runs, three Pelicans and a Scorpion that OpenCE drives with recordings on the vehicle itself (`recording_play @x10_warthog_N`, `x10_pelican_*`, `x10_tank_3a`). Until now the compiler never ran the woken scripts that start them, so none of them existed in the cutscene. Now the cutscene compiler runs those scripts inline, bakes each recording through the vehicle's physics on the PC and the cutscene plays the pose. The full trace (OpenCE sources and lines, per-run table, differences and hypotheses) is in [CAMPAIGN_PRESENTATION](CAMPAIGN_PRESENTATION.md) "Recorded vehicle movement"; this section is what changed for the vehicle code.

* **No runtime change for gameplay.** `src/vehicle.c make_drive` got a tank branch (`vehicle_type == 0`, two powered points: tread speeds `speed - turn` and `turn + speed`, no steering rotation, units/vehicles.c `update_human_tank_physics` :1877). `vehicle_type_simulated` still returns 0 for a tank, so `vehicle_tick`, `vehicle_probe` and the level never reach it; only the offline bake does (`tests/vehicle_bake_probe.c tank_tick` adds the tank `turn` speed seek of `vehicle_update` :2602-:2617). Tank physics at runtime remains M11.
* **The Warthog bake is the runtime solver.** `tests/vehicle_bake_probe.c` includes `src/vehicle.c` and links `src/collision.c` as a host DLL; `tools/assets/cinematic_vehicles.py GroundProbe` builds a `DCVH` blob from the a10 vehicle palette (`vehicles\warthog\warthog`, `scorpion_cinematic`, `pelican_astral`, `fighterbomber`: the a10 map has no `vehicles.bin`, and `export_vehicles.collect` would need the animation graphs of every palette entry) and runs `vehicle_tick` / `tank_tick` once per recorded control. Same adapters and same departures as the in-game Warthog (D7): one ground ray per point, one sweep pass, no vehicle against vehicle contact, no water; the offline bake also has no placed-scenery collision.
* Start and end: the vehicle is `object_teleport`ed to a cutscene flag (its COM is the flag, velocities and speeds zero, awake), a seated `w-driver` or an active recording gives it seat power, the last control is tick `length - 1`, the cutscene destroys it on the tick the script (or `play_and_delete`) says.
* **Paths hold the MODEL ORIGIN** (`origin = com - (forward * c.x + left * c.y + up * c.z)`, `objects.c` :2690-:2720), DCVP header flag bit 1 `PATH_FLAG_ORIGIN`; the a30 `vehpaths.bin` keeps centres of mass and its reader ignores the bit.
* Files: `tools/assets/cinematic_vehicles.py` (model, `GroundProbe`, `Baker`, `pack_vpaths`), `tests/vehicle_bake_probe.c`, `tools/assets/build_cinematics.py` (wake inline, `VPATH`), `src/cinematic.c/.h` (`OP_VPATH` 22, `cinematic_vpaths.bin` `DCCV`, `cinematic_actor_t.vpath`), `tools/assets/build_a10.py` (stages the sidecar), `tools/assets/cinematic_markers.py` (seat label compare is `_stricmp`).
* Tests: `tests/test_cinematic_vehicles.py` (22: container, origin conversion, Baker on the real a10 tags and hangar BSP: lengths, finite poses inside the BSP, determinism, Warthog speed limit and ground contact, Scorpion steering, the hog_2 -> hog_3 and tank -> Pelican continuity checks; compiler lifecycle of the hangar timeline and the mid-recording teleport; `cinematic.c` against the python reader to 1e-3 and 18 damaged sidecars refused), `tests/test_cinematic.py` (now builds with SH4ZAM), the a30 route tests (`pelican_route_test`, `dropship_route_test`, `banshee_route_test`, `pod_route_test`) and `test_recorded_paths.py` / `test_vehicle_paths.py` unchanged and green.

## What spawns (work item B audit, 2026-10-19)

`tools/assets/audit_a30_spawns.py` (docs/CAMPAIGN_RUNTIME.md "a30: things that did not spawn"): of the 31 scenario vehicles, all `not placed` (OpenCE `object_new_from_scenario` skips them at load), 29 are `object_create`d by a script and all five palette
types (warthog, banshee, pelican, c_dropship, lifepod_entry) are simulated; `river_pipe_cship` (c_dropship) and `test_jeep_2` (warthog) are named by no script, so they never exist in OpenCE either. No vehicle is silently
missing because of a type or a table limit. The Warthog gunner is not a vehicle problem: `gunner` is a living, `not placed` biped (`object_create` in `mission_first`, `ai_attach` and `unit_enter_vehicle`), which the port has no unit object for; since work item E it is a spawn row of `first_marine/left_back` ("Marines boarding").

## Vehicle sound (F7, work item D, 2026-10-19)

**Coded, host tested (`tests/vehsound_test.c`, `tests/test_vehicle_audio.py`), not in an image, not booted, not heard.** The `lsnd` attachments of the a30 vehicles play now: the Warthog engine, the Pelican engine, wind and jet,
the c_dropship roar, the Banshee engine and contrail, the lifepod's entry roar, and `lifeboat_crash` (a stereo one-shot the opening never played). Everything about it - the OpenCE trace (`attachments_new`, the function
chain, `vehicle_export_function_values`, `update_channel_for_looping_sound`), the bake (`tools/assets/vehicle_audio.py`, `sfx/vehsfx.bin`), the runtime (`src/vehsound.c`, hooks in `level.c`), the two-voice limit, the
derived flight values of the path ships and the departures - is in [AUDIO.md](AUDIO.md) "Vehicle sound". What the vehicles side owns: `vehicle_t` is unchanged (no new checkpointed state; the sound state is rebuilt
from the vehicle each frame and a revert simply restarts the loops); `vehsound_sample` reads `speed`, `flags`, `seat_power`, `airborne_ticks`, `vel`, `forward`, `driver`, `pilot`, `path_state`; the player in a
Warthog hears its engine from the seat (the listener is the player camera). A Warthog without a driver is silent (OpenCE: the engine function turns off with the driver seat power).
