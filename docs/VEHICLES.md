# Vehicles (a30 gameplay vehicles)

Status 2026-10-18: **P-B1 (export), P-B2 (the Warthog solver, `src/vehicle.c`), P-B3 (placement and drawing), P-B4 (driver mode), P-B5 (scripts) and P-B6 (checkpoint, save, perf) done.** The data a driver needs is baked and measured, a Warthog drives on the host, the game creates,
simulates and draws the Warthogs of a30 as meshes, and the player can walk up to one, board it, drive it with the chase camera and get out and the a30 scripts see it (seat tests, volume tests, enter / exit, rider freeing, the save rule: "Scripts"; checkpoint, save and the trace budget: "Checkpoint, save and performance"). A dev image with a Warthog beside the player's start exists (see "Driver mode"); the agent never boots it. Plan, evidence and review log: [plans/vehicles/SPEC.md](plans/vehicles/SPEC.md). OpenCE
(`<OpenCE checkout>/source`) is authoritative; every departure below has its Dreamcast constraint. Roadmap: [ROADMAP.md](ROADMAP.md) "Vehicles and a30".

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
| `vehicles.bin` `DCVH` v2 (v1 until CE fidelity F added the body / AI tail and the hull spheres, "Banshee combat and damage") | `assets_build/a30/`, staged to the disc | types, physics, mass points, powered points, suspension rows, seats, placements, camera tracks, ground material scales, hull spheres. Field by field in the `tools/assets/export_vehicles.py` docstring and SPEC D5; 14,824 B on a30. `vehicles.json` (decoded twin and budget report) stays on the PC. |
| `models.pak` | `DCMD` | every vehicle model (all maps) is Halo's own levels of detail, never decimated (user ruling 2026-10-21, `convert_models.py HALO_LODS`): near (lod0) the `low` slot, far (lod1) `super low`, and the OBJECT DETAIL Balanced / Fidelity / Xtreme near geometries `medium` / `high` / `super high` in the tier table (`src/model_tier.h`). Exception: `vehicles\lifepod\lifepod` (one 7,486 triangle geometry) keeps FAR_ONLY; the c_dropship and the Wraith carry hand cuts ([PROP_REDUCTIONS.md](PROP_REDUCTIONS.md) "Vehicle hand cuts"). Before: the vehicle policy (the `low` slot decimated to 600 triangles, a decimated far). |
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

1. **Superseded 2026-10-21 (user ruling, after a Blender compare: the decimated a30 dropship had holes through the hull, the b40 far Warthog flat wheel shards): vehicles are Halo's own LODs, never decimated, never cards.** Near = `low` (Warthog 588, Banshee 181, Ghost 236, Scorpion 575, Pelican 972), far = `super low` (the same geometry on all of these), switched at the tag's `detail_cutoff_pixels[1]` by `vehicle.c vehicle_lod` (gameplay) or `model_tier_far` (cutscene / scripted placements). OBJECT DETAIL Balanced / Fidelity / Xtreme draw `medium` / `high` / `super high` (Warthog 924 / 1772 / 2798). The c_dropship (2,956), its gun (280), the turret (924), the Wraith (1,086) and the Longsword (2,514) have one geometry in every slot: Halo never drew them lower. **Exception 2026-10-21 (the user: the dropship "tank framerate when in screen"):** the c_dropship and the Wraith carry hand cuts signed off in Blender, never machine decimation: dropship near 1,504 (the most the port draws, every slot and tier) and far 537, Wraith far 415 (near stays Halo's 1,086); an invented far switch (Dreamcast departure, `export_vehicles.INVENTED_FAR_PIXELS`: dropship 100 px, Wraith 60 px) since their tag cutoffs are all 0. **Also 2026-10-21 (the user: "Tank needs a far LOD", "need Far model for Pelican"):** the Scorpion and the Pelican, whose super low slot is their low geometry again, carry hand cuts of that geometry: Scorpion near 423 (Performance / Balanced and the gameplay near; Fidelity 1,298 and Xtreme 1,628 stay Halo's) and far 331 at OpenCE's own 20 px tag cutoff, Pelican far 670 at an invented 115 px (its tag's low cutoff is 0; near stays Halo's 972). The old seams-locked machine passes stalled at 521 (Scorpion far, barrel split) and 704 (Pelican, rear engines turned to spikes). Rows, numbers and the departure note: [PROP_REDUCTIONS.md](PROP_REDUCTIONS.md) "Vehicle hand cuts". Gate `VEHICLE_MAX_TRIANGLES` applies to decimated models only. The text of this item below is the history.
   Before: **Vehicles are meshes of about 600 triangles, never cards.** 8 MB VRAM and the 12,000-vertex object budget. OpenCE draws up to the super high slot (the Warthog's is 5,640 triangles). The Warthog is 558 near / 508 far (2026-10-19: the far version is decimated per bone with seams locked and any bone of 40 triangles or fewer kept whole, so the wheels and gun rack stay; before it was 408 and lost wheels and rack sides). The Pelican stays seams-locked (708 near, far = near). The c_dropship and lifepod_entry only fit with their seams free; a collapse moving the surface more than 1% of the part is refused (`VEHICLE_DEVIATION`, no holes), so they are 655 / 839 near and far = near. Gate `VEHICLE_MAX_TRIANGLES` 900. Dreamcast departure: more far triangles than Halo-64's 600 policy, because holes and missing wheels were visible; OpenCE itself draws the real lower slots without a budget.
1a. **Scoped exception to "never cards" (user ruling 2026-10-21): enemy ships far away are cards.** This covers the Banshee,
   Ghost, Wraith and c_dropship. Each stays visible out to the map's fog distance, and far away "needs cards/LODs". Near, it
   keeps item 1's Halo LODs; only when it is small on screen or far does it become its impostor card.
   - OpenCE `models.c render_model` draws only meshes, down to `detail_cutoff_pixels[0]`.
   - Constraint: SH4 vertex work and the object vertex budget for ships across a valley.
   - Bake: the 58-view 512 atlases (87.3 KB VRAM each) already existed in every map's `impostors.pak`. They were rebaked
     2026-10-21 against the current `models.pak`.
   - Runtime wiring is in `src/level.c`. The gates are listed in [IMPOSTORS.md](IMPOSTORS.md) "Enemy ship far cards".
   - What remains different: a far ship is a flat picture in its baked pose (frame 0 of `anim_find_idle`, else the rest pose), lit without per-placement lighting, and the
     card has no engine glow (additive parts are left out).
   - The dropship's `cd_gun` is the seat's built-in gunner biped, never its own placement in the port.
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

OpenCE traced for it (read again from `<OpenCE checkout>/source`; SPEC "OpenCE evidence" has the rows):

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
   puts the saved table back after its BSP load. The saved game (VMU) keeps no vehicle poses. A baked scene (`play_campaign_scene`, e.g. a30 `cutscene_bridge`) reloads the BSP of the same map: the table is kept across it (`vehicle_movie_keep_*`, a heap copy while the scene plays), as OpenCE keeps every object (the script only teleports the players); a real BSP switch still starts empty.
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
| the player's Warthog near 558 + the seated Chief 1,379 + two Warthogs far 2 x 508 | 2,997 | 8,991 (74%) |
| three Warthogs, nobody seated: 558 + 2 x 508 | 1,574 | 4,722 (39%) |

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

| Port | OpenCE (`<OpenCE checkout>/source`, re-read for this phase) |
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
  follows `unit_find_nearby_seat`. A seat taken by a friendly AI unit is offered for eviction (9c P1, "Riders get out"); a seat held by anything else is never offered.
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
7. **No un-flip** (F13), **no gunner or passenger weapons** (D14), **no hand IK** on the wheel (AI eviction: 9c P1, "Riders get out"). A BSP switch while seated empties `vehicles_t` and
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
* A table saved in another BSP is dropped by the load of this one (a baked scene's reload of the same BSP keeps it: `vehicle_movie_keep_*`, put back in the gameplay load, not the scene's own loads): a BSP switch always starts empty (the seat does not travel between BSPs: `vehicle_models_load` puts the player on foot), and the vehicles come back from the object bits at their placements.
* A checkpoint that names the player in a seat the table does not give him (a stale slot) clears that rider and the driver flag rather than driving an empty truck (tested).
* `checkpoint.eye` is the spot OUTSIDE the seat (`vehicle_checkpoint_eye`, the exit spot of D8), not the seat position. After a revert the seat snap overwrites `cam` at once; the eye matters for the saved game below.
* Actor riders (`GP_AI_SEATED`) are in the table, so a revert seats them again at the same seats (their `ai_flags` already travelled with the AI state).

### The saved game (VMU), F11 (work item H, `SAVE_VERSION` 5)

OpenCE writes the same game state to persistent storage: `game_state_save_to_persistent_storage` (saved games/game_state.c :375) reverts to the checkpoint and writes the whole image, objects included. The
port writes the vehicle table of the checkpoint's BSP (`src/save_world.c`, about 85 bytes a vehicle, 125 with a playing path, 4 a rider; a30's worst table of 8 vehicles and 30 riders is +867 bytes): pose,
velocity, flags, door clip, path cursor, riders (units by spawn id, a cargo vehicle by its carrier's seat, the player by seat), the marines walking to a seat, the driver and gunner seats. `save_apply` puts it in the
checkpoint (`vehicles_valid`), `restore_checkpoint` and the BSP load bring it back (`vehicle_checkpoint_apply`), `vehicle_ride_bind` binds the units once they are resident, and a player who was seated is snapped
into the seat again (`checkpoint.eye` is the exit spot until then). Differences: a driven truck restarts at rest (velocity kept, wheel and suspension state not); a player whose exit clip was running is outside;
the marines restart their AI; only the vehicles of the checkpoint's BSP are kept (the others come from the object bits at their placements, as they do after any BSP switch); a table row whose placement no longer
has the saved type is dropped. Tests: `tests/save_world_test.c`, `tests/checkpoint_route_test.c` (quit and continue in a dropship wave), `tests/savegame_test.c`.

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
  8. **Squads larger than the seats (2026-10-20, mission_first stall).** OpenCE: `vehicle_load_magic` seats the units that find a free seat of the mask; a unit left over keeps the place `ai_place` gave it and
     falls to the ground (physics on its biped) and fights. Port: the same seating (`vehicle_ride_load`), but no actor has gravity (`actor_move` snaps 0.4 wu), so a left-over unit that starts in the air of the ship's
     start (the fort ship starts 98 wu up) hung there alive and out of reach. `ai_living_count first_wave` never fell to 3, and `mission_first` waits on `(> 3 (ai_living_count first_wave))` with no timeout, so waves 3 to 6,
     the Pelican and the jeep never came. Two causes, two fixes. (a) The compiler placed `len(locations)` units for a squad with counts 0/0 (`wave_2_grunt`: 5 grunts), OpenCE `encounters.c:2158 encounter_create` places
     `min_count` (Easy, Normal) or `max_count` (Impossible) and so none: a30 sets `OPENCE_ZERO_COUNT` (22 fewer units: wave 2 is 6, was 11; the 2 cave bridge jackal squads, the river wounded marine and the 6
     `final_banshee` pilots had the same rule and are gone, as in OpenCE; a10 and a50 keep the old rule, a50 has 44 such squads, unmeasured). (b) The port still places `max(normal, insane)` units (the compiler has no difficulty),
     so 3 of the 12 ships (`lz_cship`, `rubble_middle_cship`, `rubble_rock_cship`) carry 9 units for 8 seats. Dreamcast adaptation: `vehicle_ride_overflow` (vehicle.c) lists the units of a `CAMP_VEH_LOAD_SQUAD` that hold no seat
     of any vehicle when the carrier is a kinematic ship (not a fighter), and `level.c` erases them (`campaign_erase_spawn`, no death, no body). Remaining difference: up to one enemy fewer on those 3 ships; the proper
     fix is the OpenCE difficulty counts at `ai_place` time (not done). The Warthog is not a kinematic ship: its left-over units stand on the ground and are not touched.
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

## Banshee combat and damage (CE fidelity plan phase F, item 12, 2026-10-21)

Caveman note. The a30 Banshees were frozen in the air: the pass pair ended `lz_banshee_1` / `_2` in HOVER until the player reached `pass_mouth`, the mid pair were never ordered, nothing
could hit a hull and only a shot on the pilot brought one down. Now: the pilots fly their command lists live and then fight (firing positions, strafing runs), the hull is a hit
volume with a body, and an empty body kills the pilot and drops the ship. Host tested, SH4 compiled (level.o, gameplay.o, vehicle.o, save_world.o, savegame.o), no CDI, nothing booted.
Supersedes differences (3), (4) and the "no weapon" part of (8) of "Banshees (P-C4)" above; the Banshee bolt and fuel rod are phase G (weapons.bin v6, the hook below).

**OpenCE traced (CONFIRMED, file:line).**
* `ai/action_obey.c` :539-541: when a pilot's command list ends his action is none, so he searches / fights; nothing hovers. `ai/actor_moving.c` :2226-2243: a flying driver with no path moves
  at a point 3 wu ahead of its facing (it never stops); :3251-3270: `_actor_vehicle_driver_directional_flying` moves in 3D with every turn allowed. Vehicle AI bits `ai/actors.c` :358-365 (flying 12, hovering 14).
* `ai/actor_firing_position.c` :1797 a driver's range 80 wu; pre_evaluator_global :1290-1340 (vehicle heading within 30 wu: behind 0..15, ahead up to 30, rejected inside 8 wu when
  facing away more than 45 degrees, "cannot stop"); pre_evaluator_attack :2664 (attack range 10 inside 0.8 x maximum firing distance; combat range 20 inside [lower, upper] with a 2 wu ramp);
  pre_evaluator_combatmove :484; pre_evaluator_guard :449; post_evaluator_global :589 (flying: a clear 3D line +15, else rejected); post_evaluator_attack :827 (line of sight +15, else rejected).
* `ai/actions.c` :2362-2402 (vehicle strafing charge: a flying driver, `ai charge repeat timeout` elapsed, target farther than the firing variant's melee range with a clear line);
  :2449-2492 (it ends inside `ai strafing abort range` (the tag field OpenCE calls ai_strafing_stop_range), or inside twice it while facing away from the target, dot < 0.5);
  `ai/action_charge.c` :746 (the repeat clock restarts every tick of the charge), :111 (special fire situation strafing). `ai/actors.c` :1485 a vehicle's destination tolerance = `ai destination radius`.
* `units/vehicles.c` :2395-2412: the Banshee's physics radius is -1, so `update_alien_fighter_physics_new` (:936), not the old law. CONFIRMED from vehicles.json (radius -1.0).
* `objects/damage.c`: object_cause_damage walks the struck object and its parents (:1517-1543), outermost first (:1678); a vehicle with `takes body damage for children` takes the
  body damage of a hit on its rider and the walk stops there (:1815-1848) unless the rider's coll says `parent never takes body damage for us` (:1569); object_damage_body (:1158):
  x the struck material's body multiplier (:1173), nothing while nobody drives a vehicle `only damaged while occupied` (:1179), / the difficulty scaled maximum (:1193-1211, :449-460 team
  value 1), x the jpt modifier of the material type (:1222), body vitality -= (:1253); below 0 object_deplete_body (:1346, :550-600: dead bit, unit_kill of every seated biped); the
  pass-through (:1588-1630): a non-area hit gives (1 - jpt `vehicle passthrough penalty`) x the unit's `rider damage fraction` to the driver and player riders, an AI driver's shield
  bypassed. `objects/objects.c` :1843-1850: an attached object has no cluster, so objects_in_sphere (:2191) never finds a rider; only `children take area damage` (damage.c :2600) passes a blast on.
  `units/units.c` :5553: a vehicle takes its driver's team; :4737 a placement's body vitality > 0 replaces 1.

**Tag values read (halotags, a30).** Banshee coll `vehicles\banshee\banshee`: maximum body vitality 100, shield 0, flags 0x42 (takes body damage for children + only damaged while occupied),
indirect material 2 `col body` (metal thick, body multiplier 1; all three materials are), body destroyed threshold 0, 11 pathfinding spheres. vehi: rider damage fraction 0, ai destination
radius 5, ai avoidance distance 8, ai strafing abort range 5.5, ai charge repeat timeout 9 s, ai steering maximum 40 degrees. `banshee gun` actor firing parameters = actv `banshee pilot`:
maximum firing distance 35, desired combat range 25-50, melee range 17. Elite coll flags 3 (no "parent never takes"), so a hit on a Banshee pilot is the Banshee's damage. Warthog coll body 0
(the campaign Warthog cannot be hurt), flags 0x28, rider fraction 0.18. a50 wraith body 450, b30 ghost body 160 (also hittable now; their wrecks and weapons are phase G).

**Data (DCVH v2, `export_vehicles.py damage_and_ai`).** Header 56 (+ `off_spheres`, the last table), type row 244: body_vitality, body_destroyed_threshold, child_damage_fraction,
coll_flags, hull_body_mult, hull_material, first_sphere / sphere_count, the four vehi ai numbers and the four firing variant numbers; `dcvh_sphere_t` 16 B (the coll pathfinding spheres
composed with the model nodes' bind matrices: the vehicle model frame). Rebuilt: a30 16,212 B, a50 19,692 B, b30 17,096 B (`export_vehicles.py --map a30|a50|b30`).

**Runtime.**
* `vehicle.c` `vehicle_hull_ray` / `vehicle_hull_distance` / `vehicle_damage` / `vehicle_driven` / `vehicle_driver_actor`; `vehicle_t.body` (1 full; VEH_F_DAMAGED while not 1, VEH_F_DEAD once below 0).
  Depletion = the P-C4 path: the pilot is LOST (no power, `fall_tick` drops the ship with its velocity), `pilot_kill` queues him and `level.c vehicle_pilot_die` kills the actor.
* `gameplay.c` (`gameplay_set_vehicle_ops`, registered by `level.c vehicle_combat_register` like `gameplay_set_move_actor`): `find_hit` adds HIT_VEHICLE (the shooter's own vehicle is
  skipped), hitscan and projectile impacts on a hull call `vehicle_cause_damage` (the same opening as `cause_damage`: the AI weapon modifier, playfight, the enemy-damage row; friendly fire
  off spares an ally's hull), a direct hit on a seated rider whose vehicle takes body damage for children goes to the vehicle (`cause_damage`, not for area or scripted damage),
  `area_damage` adds the hulls in the sphere and skips riders unless the vehicle passes area damage on. Pass-through: `wpn_damage_def_t.vehicle_passthrough_penalty` (phase G's weapons.bin v6).
* The AI pilot (`vehicle_set_fighter_ops`, `level.c vf_*`: ai.bin lists, the actors' targets, the squad's firing positions, the sight ray). `ai_command_list` of a pilot
  (CAMP_VEH_RECORDING 900 + list) runs live (`vehicle_fighter_command`): set radius, go to (tolerance max(radius, 0.12, one tick of top speed), as the bake), die. At the end: FIGHT. A baked
  HOVER path of a piloted fighter (no ops at its start) also ends in FIGHT. FIGHT picks a firing position of the pilot's squad mask (attacking when engaged, else the search mask)
  with the evaluators above, best first with the rays (6 at most), reselects every 90 ticks engaged / 240 searching or 15 ticks after arriving within `ai destination radius`, discards a
  blocked one (two remembered); every `ai charge repeat timeout` it strafes (flies at the target, keeps going) until the stop rules. Nowhere to go: 3 wu ahead. A pilot who does not think
  (dormant, braindead, AI off) gives no input: the ship slows to a hover. `vehicle_hover` holds it.
* The flight law is the P-C4 bake's (`recorded_paths.py _flight_tick`): speed seek (tag numbers), forward turned toward the goal by angle x turn rate / pi, up = global up off the forward,
  velocity within the tag's acceleration / deceleration. The engine / contrail loops follow the real `speed` / `vel` (vehsound reads them).
* **Pilot bursts (2026-10-23, her report "banshees give so much damage on Normal"):** the AI pilot of a fighter held the trigger the whole time a target was within 35 wu and aligned (100 % duty). OpenCE actors fire in bursts: the `banshee pilot` actv holds burst duration 1.0-1.25 s and burst separation 0.6-0.8 s (x the difficulty's burst separation row, 1.0 on Normal), about 60 % duty. `level.c vehicle_guns_frame` now runs that burst clock per fighter (CONFIRMED tag values, `weapons.json` `vehicle_weapons[banshee gun].firing`; the clock itself is the Dreamcast port's 30 Hz form of actor_combat's burst state, not traced line by line). The fuel rod on a strafing run is unchanged. **2026-10-26 (her report, a30 Normal): three more mismatches fixed.** (M1) the pilot's shots now carry the burst damage modifier 0.5 (`weapon damage modifier`, ai.c:636, actor_combat.c:1285-1345; x `special damage modifier` on a secondary burst when above 0): the pilot's own burst clock never set it, so bolts and rods did 2x. (M2) the primary trigger is pulsed every max(2, 30 / (rate of fire 4 x the difficulty rate row)) ticks (actor_combat.c:2371-2404; 8 on Normal, rint(7.5)), not held at the weapon's own 5-6 per second. (M3) the fuel rod: the `special fire delay` 10 s + random 0..1.5 s (actor_combat.c:1763-1832, chance 1.0, strafing situation) makes the NEXT burst a secondary burst, which fires only the secondary (:2328; the weapon inhibits its primary); before, a rod left on every strafing tick the 4 s chamber allowed, beside the bolts. The delay is a constant in level.c (tag value, weapons.bin does not carry it: Dreamcast adaptation, no format bump); the burst, pause, pulse and special clocks tick every tick like actor_combat.c:1645-1656, the moving (speed over 1 wu per tick) and new target patterns scale burst length and pause (:466-495, :607-610; the new target clock follows the target, :1657-1701), the pulse delay rounds to nearest (fast_ftol: 8 ticks at rate 4), the fuel rod is held back as OpenCE does (actor_combat.c:1051-1090 allow rule, deny attempts 3 per rod, action_charge.c:146-150: rods at the player's vehicle or at a crowd of 3+ threats, none at a lone player on foot), the team-aware difficulty rows apply, and the state is cleared on a new vehicle, no pilot, level start and checkpoint revert (it lives outside gameplay_copy). **v4 (2026-10-26): the burst state machine is OpenCE's.** `src/pilot_fire.h` (pure, tests/banshee_pilot_fire_test.c runs the real header) ports the actor fire states none / holding / bursting / pausing with their timers, for the pilot only (gunners and the player's Banshee are unchanged). (1) The fuel rod roll (special fire delay 10-11.5 s, chance 1.0, strafing situation) runs whenever the pilot has a fire target and is not bursting, with no strafe charge and no alignment (actor_combat.c:330-334, :1763-1832, allow :1058-1090, burst start :1207-1212); strafing only counts the deny attempts down (action_charge.c:141-150). (2) A burst in progress keeps firing when the target leaves range or alignment (:1976-1979): it runs its full duration, then pauses; misalignment only holds the next burst (hold_burst_start :2025-2028); a lost target ends it to state none, then holding, then the burst a tick later (first burst delay [0,0]). (3) Burst separation: the pause begins the tick after the last shot and the next burst starts S ticks later (lastfire + 1 + S, :2065-2131, :617). (4) The new target clock increments first and resets on a target change, and the change is only read while not bursting (:1657-1701): a target switched mid burst counts from the end of the burst, so the next burst (after a 18-24 tick pause) is a new target burst. Pinned numbers on Normal: a plain burst is 30-37 ticks (1.0-1.25 s) with 4 or 5 bolts 8 ticks apart, the pause 18-24 ticks (0.6-0.8 s), so 48-61 ticks per cycle; a new target burst 22-28 ticks, rate x1.5 (5 tick pulses), pause x2; the first rod is chosen on the tick the target is first seen and fires as the first burst. Boot check: a30 Banshee, one fuel rod about every 10-11 s while it strafes, bolts 4 a second in 1.0-1.25 s bursts. Boot check: a30 mid Banshees, count bolts per second against a 1.1 s on / 0.7 s off rhythm.
* **Phase G hook:** `int vehicle_fighter_wants_fire(const vehicles_t *, const vehicle_defs_t *, int vi, float target[3], float *aim_dot)`: 1 while the AI pilot has a target within
  `ai_fire_range` (35 wu); aim_dot = forward . to target. Shot owner = `vehicle_driver_actor`. VEH_FLY_STRAFE = the strafing fire situation.
* Save: no SAVE_VERSION step. `body` is written only for VEH_F_DAMAGED rows, the live list (list, atom, radius) only for VEH_F_FLY_LIST rows (`savegame.c`), so a version 6 file reads
  unchanged; a50's late game stays 14,147 of 14,208 B (no damaged vehicle in it; worst +4 B per damaged vehicle, +7 per Banshee mid-list). The checkpoint copies `vehicles_t` whole
  (vehicle_t 300 B, vehicles_t 11,500 of 12,288 at VEHICLE_MAX 36). The fighter's firing position / strafe state is not saved (it chooses again), as every unit's AI.

**Dreamcast adaptations (constraint, smallest adaptation, what remains different).**
1. Hull test = the coll tag's own 11 pathfinding spheres, not its BSP (CPU: a coll BSP walk per projectile per tick). A shot through a gap between spheres misses; the struck material is always the hull's indirect one (the same multiplier on the Banshee).
2. Flight move = one point ray along the velocity, 0.6 wu longer, stopping 0.6 wu short (CPU: a sphere sweep is 14 BSP descents); OpenCE runs physics_update on 22 mass points. No bank, sway, antigrav bob (as P-C4).
3. Obstacle avoidance: one ray `ai avoidance distance` ahead every 4 ticks while fighting; blocked, the firing position is dropped (the next one needs a clear 3D line). Not during a strafing charge (follow-up B, below: OpenCE ends a charge only on its distance rules or `unable_to_advance`, actions.c:2449-2492, action_charge.c:764-782). OpenCE's `actor_move_vector_avoidance` is not ported. Measured 1.3 world traces a tick per flying Banshee (host test).
4. No line of sight test for a blast on a hull; no vehicle shield; no damage effects (body damaged / depleted explosion); a needle that sticks to a hull stays in the air where it struck.
5. Firing positions: 64 candidates per choice, straight 3D distances (HYPOTHESIS: `evaluation_context->flying` for a driver), the search state uses the guard evaluator (HYPOTHESIS).

**Tests.** `tests/banshee_combat_test.c` (56 checks, strict and fast math: tag numbers, hull ray, body / depletion / fall, live lists, baked end -> fight, one minute of fight: 370 wu flown,
8-11 positions, 4 strafes, the fire hook, dormant stop, hover hold, no shared positions, and the real lz_banshee_1 -> free flight -> lz_banshee_3 lists from flag 36), `tests/vehicle_damage_test.c`
(gameplay.c: hull stops the bullet, pilot hit routed to the hull, no-bit rider hurt, empty Banshee immune, ally shot, pass-through bypasses the shield, blast on hull not rider / with the bit),
both in `tests.test_banshee.CombatTests`; `savegame_test.c` round trip of the conditional fields; DCVH v2 in `test_export_vehicles`, `vehicle_test`, `test_vehicle_scripts`, `test_ship_presentation`.

**Dev image check list (not built).** (1) a30 pass: the two Banshees fly in, then keep flying (circling, coming at the player, pulling away), no hovering; (2) shoot a Banshee hull with the
AR / pistol / plasma: it takes about 100 x the vitality row of damage, then the pilot dies and it falls; shooting the visible pilot also damages the hull, not the pilot; (3) a grenade under a
Banshee hurts it, not the pilot; (4) mid Banshees at the cave fly and search; (5) the engine loop rises and falls with the motion; (6) frame cost with two Banshees flying (VERBOSE traces).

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
  1. *No facing test.* The unit takes the seat the tick it is within 0.7 wu of the seat marker (OpenCE walks a clip and checks `facing_dot > 0.6`). Since 9c P2 it then plays its graph's enter clip and
     sits in the seat's idle ("Riders' seats and weapons"); before that it appeared in the seat in the stand idle.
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

### A2 update (CE fidelity plan, phase A leftovers, 2026-10-21)

Caveman note. Relative camera now does OpenCE penetration check. Chief's last shot is real: camera in his eyes in the flying pod. Pilot and pod animations still not there. Host tested, SH4 compiled, no dev image, nothing booted.

* **OpenCE traced (CONFIRMED as read).** `camera/camera_scripting.c scripted_camera_update` :392-:448 (mode point with a relative object): focus = the object's `bounding_sphere_center`, `dot = point . forward` clamped to <= 0, `depth = -dot`,
  `offset = point - dot * forward` written in the heading frame; `result->flags = FLAG(3)` (+ FLAG(5) while paused) and FLAG(0): no `_observer_command_ignore_obstructions_bit`. `camera/observer.c observer_postcheck` :1150-:1203 turns the offset back
  with the same heading (so it is the point's part across the view in WORLD axes, no rotation by the object: item 2 of the differences above was right in effect and is now confirmed),
  runs `observer_check_penetration` (:1038-:1146) with safe distance 0.02, then `eye = focus - forward * depth` (focus + point when nothing is hit). The check: a ray from the focus over `depth + 0.02` along -forward
  (`observer_collision_test_with_t` :652: front facing, structure, media, objects, scenery), four more rays to that end pushed by +-up and +-(up x forward) times `depth * 0.174` (`sine_region_angle` :302); when one hits nearer than the centre ray,
  ten bisection steps find where the pushed ray stops hitting and the depth blends the two fractions, else the depth is scaled by the centre ray's fraction.
  `camera/first_person_camera.c first_person_camera_fake` :122 -> `first_person_camera_for_unit_and_vector` :160: 70 degrees, position `unit_get_camera_position` (`units.c` :7377: a unit seated in a vehicle = the seat's camera marker),
  forward = the unit's aiming vector, up = `observer_up_from_forward` (:469) in the vehicle's frame (the seat has no first person camera flag, bit 7), so the view rolls with the pod. `units.c unit_control` :11813 sets the desired aiming vector,
  :5839: with the unit's aiming velocity and acceleration maxima both 0 (the cyborg tags, read) the aiming vector IS the desired one.
* **Data read (halotags, a30).** lifepod_entry seat 1 `stand`: marker `cyborg stand`, camera marker `cyborg stand camera`, flags 0x80000001 (bit 0 `_unit_seat_invisible_bit`: the Chief is never drawn there). Recording 60 `chief_intro_cam` 176 ticks: aim yaw -66 to -95 degrees,
  pitch -2 to -15, within 27 degrees of intro_pod_2's baked frame; the cyborg stand / unarmed aiming screen is 90 degrees per frame, so the aiming-screen clip (`units.c` :7543) never bites (not modelled).
  The pilot's graph `cinematics\animations\pilot\x30\x30` (antr 1305): idle 50, heads_up 170, aye_aye_sir, hell_if_I_know are COMPRESSED (flag 1, skipped by `convert_anims.py`), only death_pose and stand talk are baked.
* **Compiler.** `campaign_maps/a30.py`: `CAMERA_UNITS = ("chief",)`, `CAMERA_SEATS = (("lifepod_entry", "stand"),)`, `SEAT_LABELS["lifepod_entry"]`, `UNPORTED_STAGING` (the reasons of what stays skipped). `convert_campaign.py`: `unit_enter_vehicle` of a camera unit
  into a CAMERA_SEATS seat emits nothing (the seat is remembered); `camera_set_first_person` -> `CAMP_VEH_FIRST_PERSON` 18 (aux the vehicle, arg the seat); `recording_play` of the seated camera unit -> `CAMP_VEH_AIM` 19 (aux the vehicle, arg the recording) and an audit row
  `aim_tracks`. The mislabelled reason of a biped's recording ("of a vehicle the runtime does not simulate") is now "of a unit that is not a vehicle". Package version unchanged (appended ops, `campaign.c` validates them); a10.dccp byte-identical.
* **Data.** `recorded_paths.py bake_aim_tracks`: the aiming vector per tick as the forward of a DCVP frame (position 0, up = level up made orthogonal), stride chosen for <= 0.5 degrees (stride 1, 2,496 B), keyed **(intro_pod_2, 60)**: the vehicle the unit sits in,
  so the DCVQ loader's owner rule (a row must name a vehicle placement) and format stay as they are. vehpaths.bin 48 paths. Build order note: `vehicle-paths` reads `campaign/runtime_audit.json`, so run it after `campaign-runtime` (as for the Banshee flights).
* **Runtime (`src/level.c`).** `observer_check_penetration` (+ `observer_ray`, `observer_ray_differential`) over `coll_trace` radius 0 (collision BSP + placed scenery hook); `script_camera_follow`: focus -> origin (focus + the point's part across the view) -> penetration -> eye.
  `script_camera_first_person`: eye = intro_pod_2's `vehicle_cam_marker` of the seat in world, forward = `script_camera_aim` (the DCVP quaternion row 0, the last aim held after tick 175), up in the pod's frame, 70 degrees. An absolute `camera_set` ends it; `camera_control false` ends the view.
* **Differences from OpenCE (constraint, smallest adaptation, what remains different).**
  1. The penetration rays see the collision BSP and the placed scenery only: no units, vehicles or water (the port has no object or media ray here); the water skin nudge of `observer_postcheck` (:1189) is not ported.
  2. DREAMCAST GUARD kept only where OpenCE tests nothing: the focus -> origin leg (0.44 wu for `intro_pod_follow`): the pod pose is a PC bake that skims the canyon floor, so a floor hit on that leg stops 0.15 wu in front of it. The old clamp of the whole focus -> eye ray is gone (the penetration check does that part, as OpenCE).
  3. The Chief has no unit: his aim is the baked recording (exact, since his aiming is instant), his camera follows the pod's baked pose. The aim row is keyed by the pod, not by the Chief.
  4. Still skipped (8 nodes in a30): `objects_attach` x2 / `objects_detach` (pilot_intro riding the pods: no attached biped in the runtime, and his clips are compressed cinematic animations a30's anims.pak does not bake), `custom_animation` x3 (the pilot's idle / heads_up; the pod's
     `vehicle airbrakes-off`, which IS baked, needs a vehicle custom-animation state the runtime does not have), `ai_allegiance`, the static `cutscene_bridge`. Smallest next step for the pilot: bake the two x30 clips (the offline cinematic decoder exists) and draw the pilot as a seated-rider placement at the pod's `driver` marker.
* **Tests.** `tests/test_pods.py` (penetration harness on the real `level.c` functions: floor pull-in, free ray, square wall = first_t; the aim reader against `decode_path`; the first person wiring), `tests/pod_route_test.c` (first person on intro_pod_2 seat 1 and aim 60 in the tick pod 2 starts, aim row 176 ticks),
  `tests/test_campaign_a30.py` (8 skips, the two events and the audit row, the seat invisible in vehicles.json), `tests/test_vehicle_scripts.py`, `tests/test_vehicle_paths.py` / `tests/vehicle_path_test.c` (48 paths), `tests/test_ship_presentation.py` (8 skips).
* **Dev image check list.** (1) The pod shot after the first white fade: the camera behind the pod, never under the canyon floor or inside a wall; near a cliff it pulls in toward the pod. (2) After the second white fade: the Chief's view from inside intro_pod_2, glancing left / right and down,
  the horizon rolling with the pod, about 9 s, until the fade out (the pilot is NOT there). (3) The rest of the opening as before.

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
| 5 | Warthog terrain physics, tips over, coasts, wakes, action exits beside it | `vehicle_test.c` on the real a30 file and BSPs (2,597 checks), `test_vehicle.py` | host verified; the un-flip action is deferred (MISSING evidence) (coded 2026-10-21, CE fidelity G / V2: the evidence is the struct layout, "Un-flip and run-over") |
| 6 | `objective_cave` completes when the player sits in `w-driver`; save volumes and `mission_cave` proceed | `test_vehicle_scripts.py`, `campaign_test` cave drive; `mission_cave` proceeds only after device group 1; `tests/control_route_test.c` (the built package: examine, touch, group 1, the bridge machine following it), `tests/bridge_test.c` (the real pose, coll tag and cave BSP: the gap is open retracted, closed extended, walkable ledge to ledge), `tests/test_device_controls.py` | **MET on the host (2026-10-19, F1), boot pending.** The bridge control (`bridge_control`, group 1) is a device in the port: the action key on the control the player looks at (`players.c player_examine_nearby_device` -> `device_touched` -> `device_controls.c control_toggle`), prompt "Press <action key> to activate light bridge" (`custom_device`); the `bridge` machine slides out along the same group in 450 ticks (15 s) and its torpedo_bridge `coll` tag is baked into `doorcoll.pak` (it was empty), followed by the player's fall trace and the Warthog's `vehicle_trace`. Also fixed on the way: the baked bridge clip turned its west half round (an unflagged constant rotation offset). Details and the limits: [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "Controls (F1)". Not done: `cutscene_bridge` (skipped by decision: no holo showcase, no teleport to `player0_bridge_done`, no `save_cave_bridge` checkpoint), no control sound, AI does not cross the bridge, and nothing here was booted |
| 7 | Part C: Pelican brings the jeeps, the extraction Pelican ends the map (`game_won`), dropships land with riders, Banshees fly their lists | `pelican_route_test` (jeep let go 1.7 wu from `first_drop`, `game_won`), `dropship_route_test` (12 squads, 94 seated, 96 unloads), `banshee_route_test`, and now `pod_route_test` | host verified; boot pending. Because of item 6 the player cannot reach the extractions in the game |

Honest remainder of A + B + C (all of it is in the ROADMAP row): `ai_go_to_vehicle` (49 skipped nodes, 45 `ai_go_to_vehicle` and 4 `ai_going_to_vehicle`: marines never board; the gated waits proceed) was real after work item E ("Marines boarding"); the gunner seat
fires nothing (the named biped `gunner` sits in it since work item E; it fires since CE fidelity G / V1, "Vehicle weapons"); the Chief, pilots and the pods' animations; `cutscene_bridge` (skipped by decision, see item 6); the skip button of the opening (work item F made it real; the three extraction bodies stay unskippable); the dropships' doors are real since work item F; player-flyable Banshee, Ghost, Scorpion (M11); effects on every scripted ship (the engine sound is coded: F7 below); the AI combat flight of the mid Banshees;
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

## Gun turrets and the a50 ships (work item J2b, 2026-10-19)

**Coded, host tested (`tests/a50_ship_route_test.c` via `tests/test_a50_ships.py`), not in an image, not booted, `level.c` not compiled for SH4 by this item.** Three things: a50's 14 covenant gun turrets exist and take a gunner, the ten baked ship chains of a50 are flown by their compiled scripts on the real vehicle table, and the reinforcement Pelicans carry their squads.

* **OpenCE trace (what each function established).** `units/vehicles.c` :177-179 `_vehicle_type_turret` (Invader order 6); :2664 `update_turret_physics` (:1811) is `physics_update(vehicle_index, NULL, mass_points, NULL, NULL)`: a rigid body on its four mass points, no powered points, no driver control, no steering; :868-869 the vehicle surface probe treats the turret like a jeep; `vehicle_new` (already traced, "Placement and drawing") raises the centre of mass by half the bounding radius and physics settles it. The tag: `c gun turret` has ONE seat `GT-gunner` (flags 28: driver and gunner) with the weapon `vehicles\c gun turret\c gun turret gun` and a `c_turret` hum on the vehicle `lsnd` function 2. Who sits in it: `ai/ai_script.c ai_scripting_go_to_vehicle` :2903 / `_internal` :4500 (already traced in "Marines boarding"): the scripts send an encounter squad to `"gunner"`, the substring of the lower case label `gt-gunner`. How the gunner fights: `ai/actors.c` :984, :1595-1630 set `input.vehicle_gunner`; `ai/actor_combat.c` :334, :415, `ai/actor_looking.c` :1256, :1366, `ai/actor_moving.c` :3284-3295 give a gunner its own target and aim rules (not ported, see departures).
* **What runs.** `a50.py SIMULATED_VEHICLES` lists `c gun turret` and `SEAT_LABELS["c gun turret"] = ("GT-gunner",)`: the compiler turns the 43 `ai_go_to_vehicle` calls (every one of the 14 turrets is somebody's gun, `tests/test_a50_ships.py`) into `CAMP_VEH_GO_TO` with seat mask 1 instead of skipping them. `vehicle_type_fixed()` (`src/vehicle.c`): `vehicle_create` raises the centre of mass by half the bounding radius, drops the turret on the floor under it once (`drop_to_ground`, the settle the Warthog gets outside the simulation set: the lowest mass point rests on the surface with the equilibrium penetration), marks it at rest and not enterable, and nothing moves it afterwards (`vehicle_tick` returns for a type that is not simulated). `level.c vehicle_models_load` loads the turret model of a BSP that holds a placement, `sync_vehicle_placements` draws it, a squad unit that walks to the seat (the existing `vehicle_board_step`: floor under the seat marker, within 0.7 wu, appears seated) takes the one seat as a reserved rider and stands at the `gunner` marker facing the turret's forward; both the `driver` and `gunner` slots of the vehicle are held. The `c_turret` hum plays through the existing vehicle sound (hover is 0 for a fixed vehicle, so the function is "always active at scale 0": a quiet loop within 8 wu; HYPOTHESIS that this is what OpenCE's function chain gives a turret, which has no hover value).
* **Departures (constraint, smallest adaptation, what remains different).**
  (CE fidelity G / V1, 2026-10-21: departures 1 and 2 are gone. The turret gun is weapons.bin v6 record 9.. with its mount; an AI gunner fires it (`gameplay.c gunner_attack`), the player can man an armed turret (`vehicle_defs_t.armed_mask`) and fire it; see "Vehicle weapons" below. The text is the history.)
  1. *The turret does not fire.* Firing needs the turret gun in `weapons.bin` (`export_weapons.py ORDER` has the eight infantry weapons; a ninth weapon changes `WPN_*`, the HUD and every map's `weapons.bin`), its projectile and damage table, a gunner branch in `gameplay.c attack` (a `GP_AI_SEATED` unit returns before it fires) and the turret yaw / pitch aim of `vehicle.c`. Not faked with the unit's own rifle (invented substitute, AGENTS.md). A manned turret is a visible, harmless gunner who dies like any actor; the 14 turrets are decoration plus a body to shoot until a turret weapon exists.
  2. *The player cannot man a turret.* The same missing weapon: a seat with no gun would trap the Chief. `vehicle_find_seat` refuses a fixed type and `vehicle_create` clears `enterable`, whatever `unit_set_enterable_by_player` says (OpenCE: `units.c` :1486 `_unit_not_enterable_by_player_bit`; the a50 scripts never set it for a turret).
  3. *No turret physics.* One settle at creation along the placement's yaw (its pitch and roll are kept); no tilt on a slope, no knock-over, no push from explosions.
  4. *A turret exists only near the player* (`vehicle_fixed_wanted`, `VEHICLE_FIXED_NEAR` 80 wu, `VEHICLE_FIXED_FAR` 110 wu). a50 places 14 turrets in the one exterior BSP beside the Pelican and the dropship, and the table has `VEHICLE_MAX` 10 slots (`vehicles_t` must stay in 4 KB, the checkpoint copies it): without the rule the level's reconcile and `pick_eviction` would evict and re-create one of them every frame once more than ten were alive. A turret beyond 110 wu is `vehicle_destroy`ed (the object lives on, as for another BSP) and comes back within 80 wu; the gunner that sat in it stands beside it afterwards (its seat reservation went with the slot). The units that far are not resident anyway (32 actor slots). The rule is measured against the focus the last `vehicles_update` got (the player's feet); with no focus yet everything exists.
  5. *Resident units only, no enter clip, no facing test*: as for every boarding (departures 1-3 of "Marines boarding"). A squad placed far from the player does not walk to its turret.
* **The ships (`tests/a50_ship_route_test.c`).** The compiled a50 package (plus a test only copy that gives the eight static ship scripts a dormant track each, `WithShipTracks` in `tests/test_a50_ships.py`: in the shipped package they run inlined in callers that wait for the player and for whole encounters) is driven with the real `src/vehicle.c` over the built `vehicles.bin` and `vehpaths.bin`; the other tracks are put to sleep so that a cleanup script cannot kill the squads a chain carries. Result (2026-10-19): `cutscene_insertion` (rec 0 hold, rec 1 delete), `pelican_area4_a/b` (10/11, 12/13), `pelican_area5_a/b` (21/3, 16/17), `pelican_hangar_a/b` (5/6, 8/9), `c_dropship_area4/5` (14/15, 19/20) and `hangar_dropship_b` (7) each play exactly their recordings in order (every one has a baked path, 374 to 1404 ticks), the ship stands within 0.01 wu of its flag when the first one starts, the path moves at most 0.38 wu per tick (no jump), the last recording ends with the ship deleted and its object gone, and the squad that rode (5 for each Pelican, 7 and 6 for the dropship, the 5 named marines of `pelican_area5_b`) has left every seat (`vehicle_unload`, or `unit_exit_vehicle` of the named marines) before the ship flies off. `hangar_dropship_a` is created and hovers (`ini_hover_hangar_dropships`), no recording. The turret check: `ini_area3_turrets_leg` places its squad, creates `area3_turret_b` and sends the squad to `"gunner"`: one unit is ordered (the turret has one seat), it sits in it, a second order finds no seat.
* **Two bugs the route found.** (a) The Pelican of the hangar scripts never existed: `vehicles.bin` gives a placement the BSPs its position lies in (`insertion_pelican`: the exterior), and `pelican_hangar_a/b` teleport it to flags that lie under the exterior and outside every BSP box, in the hangar. OpenCE keeps an object wherever a script puts it. `a50.py SHIP_EXTRA_BSPS = {"insertion_pelican": (2,)}` adds the hangar to its mask (`export_vehicles.py ship_extra_masks`; `vehicle_audio.py` reads the same table so the Pelican loops are resident in the hangar sound areas: `vehl1` 95 KB in the exterior and the hangar). a30 has no such table (its `vehicles.bin` is unchanged). (b) `vehicle_load_magic @insertion_pelican "rider" (ai_actors X)` was a noted omission (the squad of every reinforcement Pelican stayed where `ai_place` put it); with `a50.py PELICAN_SQUAD_LOADS` it is `CAMP_VEH_LOAD_SQUAD` over the ten `P-rider*` seats (mask 3966), the same seating and unload as a dropship. a30's Pelicans carry the player and Warthogs only, so its package is byte identical (`test_campaign_split`, `test_campaign_a30`).
* **The Wraith** has a palette row and no placement and no script op in a50 (`tests/test_a50_ships.py` greps the scenario scripts), and `cargo_wraith` of the c_dropship is never loaded. Nothing to implement; a map that places one needs the tank / scout solver (`vehicle_type_simulated` is the Warthog only).
* **Known difference found, not fixed.** `object_create_anew` compiles as `object_create` (`convert_campaign.py` treats the two alike): OpenCE (`hs_library_external.c` :916) destroys a live object first. The a50 scripts reach it only after the ship's `recording_play_and_delete` (the object is gone) or after an explicit `object_destroy` (`pelican_area5_a`), so the route is right; a script that calls it on a live ship would keep the old one.
* **Vehicle sound.** The a50 bank (`sfx/vehsfx.bin`: dropship roar, turret hum, Pelican engine, wind and jet) was built by the bring-up; the step is rerun after the hangar mask change (`build_map.py --map a50 --only vehicles,vehicle-audio,sfx`). `tests/test_a50_ships.py` pins the bank's shape. Nothing heard.
* **Boot checklist.** Exterior, area 2: the two turrets that exist from the start stand on the ground (no sinking, no floating, no lean) and a covenant unit walks to each and stands in the gun seat; approaching a turret never offers an "enter" prompt; a manned turret does not shoot (known); walking 110 wu away and back makes a turret disappear and reappear with its gunner beside it; the Pelican of the hangar fight is visible in the hangar and its marines get out; the `c_turret` hum within 8 wu of a turret.

## Caps for b40 .. d40 (CE fidelity G0, 2026-10-21, coded, host tested, SH4 compiled, not booted)

Caveman: tables were sized for a30. b40 / c40 / d40 have more. Raised, measured, written down.

| Cap | Was | Now | Why (scnr data, `tools/assets/halotags.py`) |
|---|---|---|---|
| `level.c VEHICLE_TYPES_MAX`, `vehsound.h VEHSND_MAX_TYPES` | 8 | 12 | vehicle palette sizes: d40 11, b40 9, a50 / b30 7, a30 / c40 6. 8 made the level refuse d40's and b40's vehicles.bin. |
| `vehicle.h VEHICLE_MAX`, `savegame.h SAVE_MAX_VEHICLES` | 10 | 36 | the most vehicle placements one structure BSP holds: b40_a 35 (14 turrets, 10 ghosts, 3 wraiths, 2 hogs, 2 banshees, 2 dropships, scorpion, pelican); b40_b 23, c40_b 27, d40_terrain 18. OpenCE keeps every created object alive, so no shipped BSP should evict. Census of the scripts (`hsc_census.py`): b40 peak 18 created by scripts (loose bound 19) + 49 placed at load (25 turrets, 16 ghosts, 5 banshees, 2 wraiths, 1 scorpion); a50 peak 13 (needed 15 > 10: the old table evicted). |
| `VEHICLES_T_MAX_BYTES` (was the 4 KB assert) | 4,096 | 12,288 | `vehicles_t` is copied whole into the checkpoint (RAM): 10,204 B at G0, 11,500 B with phase F's `vehicle_t` fields (300 B each). Two copies (live + checkpoint): 23 KB of RAM. |

Code that grew with it: `vehicle.c select_awake` slot mask is 64 bit, `pick_eviction`'s `protect` mask covers the first 32 slots (the level passes 0). The VMU save writes one row per created vehicle (u8 count, u8 slot: no format change, `SAVE_VERSION` stays 6); a full table on top of a30's worst script state does not fit the 30 blocks, so `save_pack` now drops vehicle rows nobody rides first, then the farthest units (as before), then the other rows the player does not ride (Dreamcast adaptation: a dropped vehicle comes back at its placement on Continue, like a vehicle of another BSP; the player's vehicle always stays). `tests/savegame_test.c`: 24 of 36 rows and 25 units kept in 14,152 of 14,208 B on that worst case. The fixed turret near / far rule (`VEHICLE_FIXED_NEAR` 80 wu) stays: a far turret costs a slot, a sound source and a draw for nothing. Not done here: b40 .. d40 still have `VEHICLES = False` in their campaign modules (no vehicles.bin is built for them; that is the rollout of phases V4+).

## Vehicle weapons (CE fidelity G / V1, 2026-10-21, coded, host tested, SH4 compiled, not booted)

The gunner seat fires. Full trace, data layout, departures and tests: [WEAPON_AUDIT.md](WEAPON_AUDIT.md) "Vehicle weapons". What the vehicle side owns:

* **Who guns** (units.c :8348 `unit_update_driver_and_gunner`, :5570-5600): `vehicle_t.gunner` (0 the player, actor slot + 1). The player in a gunner seat (the Warthog's W-gunner, a turret's GT-gunner, the Banshee / Ghost driver seat that also has the gunner flag) aims with his facing and fires with fire (primary) / grenade (secondary). An AI unit in the gunner slot fires through `gameplay.c gunner_attack` (registered by `level.c vehicle_gun_register`), with the vehicle weapon's `actor firing parameters` (a30 Warthog: `warthog gunner`, a50 turret: `c gun turret gunner`). A fighter's AI pilot (phase F) is a rider, not the gunner slot: its bolts follow `vehicle_fighter_wants_fire` and OpenCE's 0.97 alignment, its fuel rod the strafing run.
* **Where from**: the vehicle model's `primary trigger` / `secondary trigger` markers (weapons.bin v6 mount, bind pose, model frame) through the vehicle's pose (`vehicle_node_pose`). Since 9c AIM the gun nodes are posed by the aiming screen and the shots leave the posed barrel while a trigger is held ("Gun turrets turn (9c AIM)" below).
* **Turrets**: an armed fixed vehicle (`vehicle_defs_t.armed_mask`, set every frame from the weapons.bin mounts) is enterable by the player; an unarmed one stays a squad unit's seat. The turret itself still never moves (departure 3 of "Gun turrets").
* **Not checkpointed**: the weapon state (`level.c vehicle_gun[]`) is rebuilt from the vehicle's serial; a revert gives a fresh loaded gun.

Boot checks: see WEAPON_AUDIT.md "Vehicle weapons".

**Marines help the player's vehicle, and the hog's gun shows (2026-10-21, host tested, SH4 compiled `level.o`, not booted).**
OpenCE `ai/actions.c` :3787 `actor_action_handle_vehicle_entry`, the `helps_players_in_vehicles` branch (actr flag bit 12, run from `actor_type_marine.c` :74), with `action_vehicle.c` :942 `setup_impromptu`, :643 `find_impromptu_seat`, :261 `evaluate_seat`. Only `characters\marine\marine` has the flag (`tools/assets/probe_actor_kinds.py a30 b30`; elite, grunt and jackal do not), so the port keys on `GP_MARINE`. `level.c vehicle_help_player_tick`: one sweep every 45 ticks; the player must be the DRIVER of an alive, upright (up >= 0.5), stopped (|v|^2 <= 1/3600 wu/tick) vehicle; friendly marines within 10 wu that are not seated, obeying a command list, braindead or already boarding; the gunner seat (OpenCE weights it +3.5) goes to the nearest marine, the other free non-driver seats to the next nearest, through the existing `vehicle_board_order` / `vehicle_board_step`; a walk this rule started is cancelled once the vehicle is 8 wu away (`action_vehicle_perform` :801). A seated marine gunner fires through `gunner_attack` (V1) and stays aboard when the player gets out (OpenCE :4185 exits only for an enemy player in the vehicle, eviction or a stuck grenade: "Riders get out", 9c P1).
Departures (what stays different): no prop perception state (any resident friendly marine in the radius counts), no per-actor stagger, the seat-distance term of the weight is dropped (the seats of one hog are within 2 wu), the impromptu pathfinding limit of 5 is not applied, the `help_board` bitset is not checkpointed (the 180-tick `vehicle_ignore` after an exit is in since 9c P1).
Gun visuals (`vehicle_gun_shots`, same pattern as `fire_player_shot`): `fx_muzzle` at the muzzle on each firing-effect shot, hitscan impacts through `fx_impact_ex` (no world scorch on a hull), a contrail tracer from the muzzle marker when the projectile has one (the a30 `vehicles\warthogullet` has `weaponsssault rifleullet`). The hog gun has no spin loop in the data (its firing effect `warthog gun fire` is `sound\sfx\weapons\chaingunire`, already played and preloaded). Not done: the firing effect's casing particle and smoke puffs (the port has no casing pipeline for any weapon) and the weapon's muzzle light attachment.
Boot checks (a30): drive the hog and stop next to marines: the nearest walks to the gun seat, the next to the passenger seat; drive with them aboard: the gunner fires at Covenant with the chaingun sound, a muzzle flash, tracers and impacts (the player in the gunner seat sees the same); drive off while they walk: they give up beyond 8 wu.

## Riders get out (9c P1, 2026-10-24, coded, host tested, SH4 compiled `vehicle.o level.o`, not booted)

OpenCE trace:
* `units/units.c:5132 unit_find_nearby_seat`: a seat the player cannot enter (`units.c:2984 unit_can_enter_seat`: a child unit with that `parent_seat_index`) whose occupant is an AI actor that `ai/ai.c:876 ai_try_vehicle_eviction(actor, player, FALSE)` accepts (the entrant is a player and not an enemy of the actor's team) is `_unit_nearby_seat_occupied` (1); a free seat is `_available` (2). The best seat rule `best == NONE || state > best_state || distance * scale < best_distance` (scale 1.5 once the best is a driver seat) is kept, so a nearer occupied seat can win over a farther free one. `unit_can_enter_seat` is also FALSE for a player at every seat while a unit of an enemy team rides (the occupant of a taken seat is still reported).
* `game/players.c :4117-4155 player_examine_nearby_vehicle`: occupied -> `_player_action_result_evict_from_vehicle` (9, outranks enter 8); `interface/hud.c:557` shows the same `_hud_message_enter_vehicle` (seat icon text + vehicle name) for both.
* `game/players.c:1932-1959 player_handle_action`: enter or evict: `unit_can_enter_seat` -> `unit_enter_seat`; else an occupant that is an actor -> `ai_try_vehicle_eviction(.., TRUE)` (`actor_stimulus_vehicle_eviction`, `ai/actor_stimulus.c:926`). No swap: the player presses again once the seat is free. Any seat, the driver's too.
* `ai/actions.c:4185 actor_action_handle_vehicle_exit` (run by `marine_decide_action`, grunt, jackal and elite, `ai/actor_type_*.c :74-80`, every actor update through `actors.c:1962 actor_decision_loop`): want_exit for an acknowledged enemy PLAYER prop in the same vehicle (forced), the eviction stimulus, or a passenger (`actors.c:1631`: everyone but an AI driver of a vehicle it can drive) with a delayed attached projectile (`actors.c:1792`); then `unit_try_and_exit_seat` and `vehicle_ignore_index / time = game_time + 180`; `actor_action_allowed_to_enter_vehicle` (`:3771`, used at `:3841` by the helps-players rule) refuses that vehicle until then. The stimulus is cleared every call (`:4241`).
* `units/bipeds.c:4240-4256 biped_update`: `rider_ejection` (`:536`, an hs global, TRUE; no map script sets it) and the vehicle's `up.k < 0` and `_object_on_ground_bit` (`physics/physics.c:1653`: a mass point on the ground) -> `unit_exit_seat_end` at once, for every biped rider, the player too.
* `ai/ai_script.c:3840 ai_scripting_exit_vehicle`: `unit_try_and_exit_seat` for every actor of the reference that sits in a vehicle. Compiled as `CAMP_VEH_AI_EXIT` (20); b40's 26 calls are no longer skipped (b40 simulates no vehicle, so they do nothing at run time there, as OpenCE's iterator finds no rider).

Port: `vehicle.c vehicle_seat_state / vehicle_find_seat_for / vehicle_examine_player_for` (the entrant rule `vehicle_entrant_t`: evictable seats and enemy aboard, filled by `level.c vehicle_player_rule` from the resident actors), `vehicle_evict_request` (`vehicle_t.evict`, a seat bit), `vehicle_ejects_riders`, `vehicle_ignore_set / vehicle_ignored` (`vehicles_t.ignore`, 16 rows keyed by spawn id and the vehicle's creation serial). `level.c vehicle_player_action` (the press), `vehicle_riders_tick` (every 30 Hz AI tick, before the helps-players rule). State: `vehicles_t` 11,500 -> 11,836 B (cap 12,288), copied whole by the checkpoint.
Dreamcast adaptations and remaining differences:
1. The ejection is `unit_exit_seat_end` at once and drops the unit onto the floor below (the port has no gravity for actors). The AI exits play the seat's exit clip since 9c P2 ("Riders' seats and weapons").
2. The enemy-player prop rule uses the seated player of a hostile faction (the port tracks no per-actor props). In the campaign the player is never hostile to a rider, so it is generic only.
3. The enemy-aboard refusal and the eviction see only resident actors; a reserved squad seat whose unit is not resident counts as neither (it is far from the player).
4. The disk save does not write the stimulus (at most one tick in OpenCE) or the ignore window (180 ticks); the RAM checkpoint keeps both. A Continue within 6 s of an exit lets that unit board again at once.
5. `ai_handle_exit_vehicle`'s `_ai_communication_vehicle_exit` line is not spoken (aivox has no vehicle exit event).
Boot checks (a30): drive a hog with marines aboard, get out, walk to the gunner seat: the prompt reads as for entering; press: the gunner jumps out, press again: the player takes the gun; the marine does not hop back for about 6 s. Roll the hog onto its roof: everybody, the player too, is thrown out.

## Riders' seats and weapons (9c P2, 2026-10-24, coded, host tested, SH4 compiled `anim.o gameplay.o level.o vehicle.o`, not booted; the lead rebuilds the paks)

OpenCE trace:
* `ai/actors.c:984 actor_get_weapon`: the vehicle's weapon for the gunner only; every other rider uses its own unit weapon. `actors.c:1588-1636 actor_input_update`: `vehicle_passenger` = the driver type is at most `unknown`, so everyone but the AI driver of a vehicle it can drive (the Banshee pilot) is a passenger, the Warthog's AI driver and gunner too.
* `units/units.c:3075-3127 unit_enter_seat`: the seat's enter clip (unit seat animation 7), then `unit_weapon_next_index` readies only a weapon `unit_can_use_weapon` (`:2390`) accepts and the seat's weapon class is set by `unit_set_or_test_seat_and_weapon_label` (`:8151`: a weapon class of that seat with a weapon type whose label is the weapon tag's `label`; else the first class). A seat whose classes hold only the unarmed `''` type has the weapon put away.
* `units.c:4855 unit_try_and_exit_seat`: refused while the unit is busy; the seat's exit clip (animation 8), then `unit_exit_seat_end`.
* `units.c:10051 unit_animation_state_get_aiming_screen_index`: the idle state's aiming screen is the weapon class' `aiming still` (slot 25); `:11539-11549` its bounds (right yaw frames x delta .. left, down .. up); `:7543 unit_clip_to_aiming_bounds` clips the aiming vector to them in the unit's frame (the attached unit's frame is the seat marker's).
* `units.c:5998`: a busy unit's weapon gets `_weapon_control_user_busy_bit` (no shot during a seat transition).

The marine graph's seats (a30 data, `tests/test_rider_seats.py`): `W-driver` (unarmed) and `W-gunner` (fixed) cannot use a hand weapon; `W-passenger` takes `ar sg sr ne pr` (not the pistol or plasma pistol), aiming screen yaw +-90, pitch -22.5 .. +30; `P-riderLF/LM/LB/RF/RM/RB` take `ar sg sr hp`; `P-riderRB01/02`, `LB01/02` none. The covenant dropship seats (`CD-passenger*` of the grunt, jackal and elite) are unarmed: the units fire after they get out.

Port:
* Bake: `convert_anims.py bake_riders` writes extension rows after the DCVS kind 1 rows (header word 10 = 72; a v1 reader ignores it): the armed class' idle and aiming still clips, its bounds and the seat's weapon type labels. The clips are the graph's own (resident already); a30's anims.pak grows by 3.5 KB on disc, nothing else in it changes. **The lead must rebuild the paks** (`convert_anims.py --map <map> --vehicles` through build_map) for the riders to use them; an old pak reads as before (no extension: riders keep the stand pose and do not fire, as before P2).
* Runtime (`level.c`): `vehicle_rider_rows_setup` (after `vehicle_seats_setup`) reads the DCVS of every loaded biped graph, matches the loaded vehicle types' seat labels and keeps a 64 row index (60 B each, 3.8 KB BSS) with the weapon kinds the seat can use, the hand of the seat idle (frame 0) and the exit clip's last root. A seated actor is drawn in the seat marker frame and plays the seat's idle (`actor_locomotion`), the enter clip after a boarding walk (`board_done` -> `rider_enter_start`) and the exit clip on `unit_try_and_exit_seat` (`vehicle_actor_try_exit`: eviction, enemy player, stuck grenade, `ai_exit_vehicle`, `unit_exit_vehicle`); it stands at the clip's end (`vehicle_actor_place_at_seat` with the hint). The upside down ejection and `vehicle_unload` stay immediate (`unit_exit_seat_end`). A weapon the seat cannot use is not drawn in the hand.
* Fire (`gameplay.c attack` + `level.c vg_passenger`): a seated unit that guns nothing runs the normal actor fire model from the seat pose's hand, when its seat can use its weapon, no transition runs and it is no flying pilot; the burst aim is clipped to the seat's aiming screen (`gameplay_seat_clip_aim`).
* Cost: per seated rider per frame a few table scans (model by tag, then <= 64 rows) and two 3x4 products; per AI tick one more for the passenger test. Estimated well under 0.1 ms with the 16 riders of two loaded ships. RAM: 4.4 KB BSS (rows, transition state, enter flags); the DCVS blob is read into a short-lived malloc at load.
Dreamcast adaptations and remaining differences:
1. No aiming screen pose: the seated unit holds the seat idle and does not turn its upper body or gun toward the aim (on foot the port has no aiming overlay either); the shot direction follows the clipped aim.
2. The muzzle is the weapon hand of the idle's first frame in the seat marker frame (the weapon's own muzzle marker is not used); without a hand marker 0.5 wu over the seat marker (HYPOTHESIS).
3. No seat fire overlay: the stand seat's fire overlay is not played in a seat (the vehicle seats' weapon types have no fire-1 clip in the a30 data; other maps' seats are not checked).
4. The transition clips run on the AI tick and are not checkpointed (a revert mid-clip ends it); only a unit that walked to its seat plays the enter clip (scripted magic loads and the reserved squads appear seated, as `vehicle_load_magic` does).
5. A rider's own projectiles start at the hand: whether they can hit their own vehicle's hull is the existing projectile rule, not checked against OpenCE here.
Boot checks (a30): marines in the hog's passenger seat shoot at covenant with their rifles, the driver and gunner seats hold the weapon away; the Pelican riders fire on the way; marines climb in and out with the seat clips instead of popping.

## The player's weapon in a seat (9c_hog_passenger_fire, 2026-10-25, coded, host tested, SH4 compiled, not booted; the lead rebuilds the paks)

Her playtest 2, item 5: "only passenger [shoots] (unlimited ammo when passenger)". Before this the seated player had no weapon in any seat.

OpenCE trace (the AI riders' rules above, now for the player):
* `units.c:2390 unit_can_use_weapon` -> `:8151 unit_set_or_test_seat_and_weapon_label`: a weapon whose label one of the seat's weapon classes lists is usable in the seat. The cyborg's `W-passenger` lists 11 labels (`ar sg sr pr f`, `hp pp ne b`, `rl`, `ft`), `W-driver` and `W-gunner` none.
* `units.c:3105-3127 unit_enter_seat` -> `:7829 unit_weapon_next_index(current, 0)`: the weapon in hand when the seat can use it, else the other carried one, else it is put away; the next-weapon control walks the same usable list.
* `units.c:10051 / :11539`: the class' aiming screen and its bounds; `:7543 unit_clip_to_aiming_bounds` clips the aiming vector in the seat (the attached unit's) frame. `units.c:4974 unit_adjust_projectile_ray` gives the shot the (clipped) aiming vector.
* `items/weapons.c:2425-2445`: the gunner fires the vehicle weapon (`gunner_object_index`), not his own; the shot leaves the weapon's marker.
* `game/players.c:4858-4866`: the action press reloads only a unit on foot (`parent_object_index == NONE`); seated it is the exit. The magazine still reloads itself when empty (`weapons.c:3152-3156`).
* Ammo: `weapons.c:1546` (a reload spends `rounds_total` unless `cheat.infinite_ammo`), `:2636` (a shot spends `rounds_loaded` unless `cheat.bottomless_clip`), `:2793` (a player's weapon ages per round unless `cheat.infinite_ammo`).

Port:
* `src/seat_fire.h` (host tested, `tests/test_seat_fire.py`): the rule (`seat_fire_allowed`: seated, not the driver, not the gunner, the seat row lists the kind), the readying (`seat_fire_ready`), the switch (`seat_fire_switch_ok`), the clip of the look direction (`seat_fire_clip_dir` over `gameplay_seat_clip_aim`) and FIREFIGHT's ammo keep.
* `level.c`: `vehicle_rider_rows_setup` now reads the Chief's graph too (its rows were skipped before: the 64 row table gains the cyborg's seats of the loaded vehicle types, at most 8 on a30); `player_seat_fire_update` once a frame before the input; the weapon block after the input runs for a seat that can fire: the aim is the look direction clipped to the seat's screen, then the autoaim bends it as on foot; `weapon_update` and `fire_player_shot` take the seat pose's hand as the muzzle (`seat_fire_frame`, shared with `vg_passenger`); no first person weapon. The HUD shows the weapon and its reticle while the seat allows fire. FIREFIGHT third person: the seated Chief holds the weapon (`capture_player_seat_held`, its sprite) in the seat's armed idle.
* Bake fix (`convert_anims.py seat_weapons`): a row keeps the FIRST armed class with an idle clip (it kept the last; the cyborg's last class, the flamethrower's, has no clips and blanked the idle, aiming clip and bounds). The marine rows are unchanged; the paks must be rebuilt for the cyborg row to carry its screen (an old pak: the player fires unclipped from the seat).
* Cost: per seated frame two row scans (<= 64) and one aim search (as on foot); no RAM beyond 52 B of statics.

Departures and remaining differences:
1. Halo: DCE DEPARTURE (FIREFIGHT only, her request): a player passenger's magazine, reserve and battery are not spent (`seat_fire_keep_ammo`, as OpenCE's infinite_ammo + bottomless_clip would); the heat still builds. The campaign spends ammo as OpenCE; AI riders are unchanged.
2. One weapon class per seat row (the 72 B DCVS extension, P2): every usable weapon takes the first armed class' idle and aiming screen (the cyborg's rifle class: yaw +-90, pitch -22 .. +30); OpenCE picks the class of the weapon's label (the pistol and missile classes have their own clips).
3. The muzzle is the seat idle's hand, as P2's (no weapon marker); the campaign's seated Chief shows no weapon in his hand and keeps the seat idle (chase camera, HUD and reticle only); FIREFIGHT draws the held sprite.
4. No zoom, grenade or melee from a seat in the port (the passenger's zoom is not wired); the readying has no last-used-time tie break (the port keeps none).
Boot checks: a30 and OUTPOST FIREFIGHT: take the hog's passenger seat with the rifle: the reticle shows, fire hits what it shows within the seat's screen and stops turning past 90 degrees; FIREFIGHT: the ammo count never drops; campaign: it drops and the magazine reloads itself; the driver and gunner seats: no own weapon, the gun still fires from the gunner seat.

## Un-flip and run-over (CE fidelity G / V2, first slices, 2026-10-21, coded, host tested, SH4 compiled, not booted)

Caveman: tipped hog, press action, it rolls back. Fast hog hits marine or Covenant, they fly and die (1000 damage, OpenCE number).

**Un-flip (SPEC F13, was "MISSING evidence").** CONFIRMED by the struct layouts: `game/players.c` :376-383 `_players_vehicle_datum` {flags, unknown426, unknown_state, **approach_type**, **unknown42A**} is the prefix of `units/vehicle_datum.h` :24-30 `_vehicle_datum` {flags, stop_time, airborne_ticks, **upending_type**, **upending_ticks**}: the flip action's `approach_type` IS `upending_type` (byte 5) and `unknown42A` the tick count; `_vehicle_upending_bit` is flag 4 (`vehicles.c` :2500 `TEST_FLAG(flags, 4)`). `vehicle_examine_player` offers FLIP_VEHICLE (players.c :4161-4168) for a vehicle that is not dead, not upright (up.z <= cos(pi/2 - 45 deg)), not upending and has no driver, to a player whose bounding sphere (the cyborg's 0.45 wu) touches the vehicle's; `vehicle_flip` (players.c :1962-1991) picks the approach (nose up / down 3 / 4, else the side the player stands on 1 / 2), sets the bit, records the player's last vehicle exit and wakes it; `vehicle_tick` runs the upending block (vehicles.c :2500-2561: 30 ticks at most while up.z <= 0.9, angular velocity about forward (tilted by the nose pitch) or the left axis, -2 up.z clamped to the vehi `minimum` / `maximum flipping angular velocity`, Warthog 0.2 / 0.75; a fighter falls, a tank keeps its forward speed). The HUD shows the default hmt `flip_vehicle` message (hud.c :580, `hud_game.c` prompt 5) with the vehicle's name; the action button flips (`level.c`); the flip offer (11) outranks reload and weapon swap like enter (8). Dreamcast: only simulated types take it (a kinematic ship has no physics to roll). `tests/vehicle_test.c test_flip`: a Warthog on its side is upright again after 49 ticks on the a30 file.

**Run-over.** OpenCE `physics/physics.c` :1298 `physics_compute_unit_collisions` (a vehicle whose physics runs looks for bipeds in its bounding sphere) and :1059-1195 `physics_compute_biped_collision`: on contact the biped is accelerated by 0.5 (normalize(normalize(biped - vehicle centre) + 0.8 up) x max(|v|, 0.1) + v) and its pill moved 2x that (`collision_fix_pill`); damage unless it left this vehicle within 90 ticks or the vehicle is slow (|v| <= 1/15 wu/tick and |v - biped v|^2 <= 1/900); the damage is matg `falling damage` `vehicle collision damage` (`globals\vehicle_collision`: 1000 / 1000 / 1000, category vehicle, every map; weapons.bin v6 header, `wpn_vehicle_collision`); `vehicle killed unit damage` back to the vehicle is 0 in the data. Port: `vehicle.c vehicle_runover` (contact and numbers), `level.c vehicle_runover_frame` (actors moved by their mover and damaged; the player damaged). DREAMCAST ADAPTATIONS: the collision model is the coll's pathfinding spheres (15 on the Warthog; the pill against them, grown by its width); once a frame after the vehicle ticks (OpenCE every physics tick); the player is not pushed (his walk owns his position); the 90 tick grace is the player's only (the port does not track an actor's last vehicle); a vehicle at rest never runs anybody over (as OpenCE: its physics does not run). `tests/vehicle_test.c test_runover` (a30 file; the fixture blob has no spheres and skips).

**Not done in V2 yet:** wrecks (the destroyed vehicle's look and behaviour: region / permutation damage states, `body_destroyed_threshold` deletion is phase F's), crash damage to riders (still an open user question in the plan), vehicle vs vehicle and vehicle vs scenery contact. Boot checks: a30, tip the Warthog on a slope and press action beside it (the `flip_vehicle` prompt, the hog rolls back); drive into a grunt at speed (it flies and dies); creep into a marine (pushed, alive); step out and get bumped by the coasting hog within 3 s (no damage).

## Ship collision (VEHICLES B piece 1, 2026-10-22, coded, host tested, SH4 compiled `vehcoll.o vehicle.o level.o`, not booted)

Caveman note. Pelican, c_dropship and Banshee hulls are now solid for the player and the actors (their OpenCE coll models are features of the biped mover), a flying Banshee pushes and hurts what it meets, and every baked ship path is measured against the real collision BSPs. The Warthog and every other type stay walk-through (piece 2).

**OpenCE traced (CONFIRMED, file:line).**
* Biped against vehicle: `units/bipeds.c` :2593-2644 `biped_update_physics` -> `collision_move_pill` with `_collision_test_for_bipeds_living_flags` (`physics/collisions.h` :26-79: structure, objects, bipeds, vehicles, scenery, machines). `physics/collisions.c` :1847-1881 `object_get_features_in_sphere` takes a vehicle's features from its coll model; :1794 skips `_object_no_collisions_bit` (`objects.c` :763-771 `object_set_collideable`). An attached object has no cluster (`objects.c` :1843-1850): cargo is no feature source.
* Vehicle against biped: `physics/physics.c` :2232 `physics_update`: radius > 0 runs `physics_update_old` (:1669, no swept test, no unit pass); else `physics_compute_unit_collisions` (:1298-1341) -> `physics_compute_biped_collision` (:1059-1191: push away + 0.8 up, at least 0.1, plus the vehicle velocity, x 0.5; `vehicle_collision_damage` unless slow or within 90 ticks of leaving). Pelican and c_dropship are radius > 0 (vehicles.json `physics_old`): they never push or hurt a biped. The Banshee is radius -1 (`vehicles.c` :2395 `update_alien_fighter_physics_new`): it does.
* Leaving a seat: `bipeds.c` :1346-1368 `biped_exit_seat_end` -> `biped_fix_position` against the vehicle left (fallback: around its bounding sphere).
* Recordings: `cutscene/recorded_animations.c` :279-333 only feed `unit_control`: physics runs during a recording (P-C1 bakes it). `vehicle_hover` (`vehicles.c` :371-391, :1502-1506) freezes a human plane with physics off.

**Data.** `tools/assets/convert_vehicle_collision.py` (build_map step `vehicle-collision`, after `vehicles`): `vehcoll.pak` 'DCVC' (one row per DCVH type, parts = coll node BSPs in the vehicle model frame, the door layout `collision_parts.PART_DOOR`) + `vehfeat.pak` 'DCOF' (the parts' DCMF). Only the `SOLID` families get parts; rows of one coll tag share parts (a50 and d40 list ships twice). Sizes: a30 20,688 + 10,672 B (12 parts), a50 15,456 + 7,904 (8), b30 20,704 + 10,672 (12), d40 10,768 + 6,208 (7). a10 has no vehicles.bin: no file, nothing changes there.

**Runtime.** `src/vehcoll.c`: `vehcoll_load` / `vehcoll_gather` (the posed parts of every created, unparented, collideable vehicle a sphere reaches; reject by the farthest part-box corner, not the bounding sphere, which does not hold the Pelican hull) / `vehcoll_point_inside`. `level.c`: `vehicle_coll_load` after `vehicle_defs_load`, `level_objects_gather` adds `vehicle_objects_gather`; `bip_step` / `bip_probe` set `bipmove_set_ignore_object(vehicle_walk_ignore(...))`: a unit walking to board a vehicle, or riding it, does not collide with it. `vehicle_exit_fit` refuses an exit spot whose feet or head centre is inside the hull left; `vehicle_exit_position` tries two more spots beside the bounding sphere for a solid hull (`vehicle_body_t.hull`) before the seat. `vehicle_runs_over` = simulated types + the new-physics alien fighter: `vehicle_runover` / `vehicle_runover_frame` push and hurt with the Banshee too. `VEH_F_NO_COLLISIONS` (`object_set_collideable`) now has its reader.

**Dreamcast adaptations (constraint, smallest adaptation, what remains different).**
1. Hull parts in the bind pose (CPU: posing nodes per query). Pelican / dropship doors and Banshee flaps move no collision.
2. The boarding unit ignores its vehicle (the port's boarding walk ends on the floor under the seat marker, inside the hull; OpenCE walks to an entry point beside it, `action_vehicle_find_destination`). The unit can stand in the hull while it walks to its seat.
3. Exit: the port's candidate spots (`vehicle_exit_position`) with the hull test, not `collision_fix_pill`'s 17-offset search. The dropship drop (`vehicle_actor_place_at_seat`, 40 wu down) is not hull-tested after the drop (UNPROVEN).
4. Run-over keeps the hull spheres (V2) and the player is still not pushed (his walk owns his position): a Banshee flying into a standing player hurts him and its hull blocks his next step, but does not shove him.
5. Only Pelican, c_dropship and Banshee are solid (staged); OpenCE makes every vehicle with a coll tag solid. Not in AI line of sight either (`world_trace_sight`, unchanged).

**Ground contact of the baked paths (`tests/ship_ground_probe.c`, measurement, as baked: no runtime path_off).** Banshee flights: no contact (clear by 0.78 wu or more). Pelican landings: hull 0.07-0.4 wu over the floor, mass points at most ~0.2 wu in (the spring) except a30 rows 32 / 36 (0.7 / 1.1 wu for 2 sampled ticks) and a50 hangar row 4 (4.8 wu). c_dropship: the hull goes 0.1-1.1 wu into terrain where no mass point stands (OpenCE's old physics has no hull sweep: same there). Deep contacts (mass points 2-7 wu inside solid) on a30_b rows 28, 38, 40 and a50 hangar rows 0, 4. Follow-up A (2026-10-22) traced them and changes NOTHING: (1) the bake's probe is not short of OpenCE there: `compute_ground_plane` (physics.c :671-692) asks `collision_get_features_in_sphere` with the mass point's own radius, so OpenCE also finds no ground once the surface is more than one radius above the point's centre, which is exactly where the port's ray (p + r down to p - r) stops seeing it; (2) replaying the bake with a second ray from 3 wu above shows the real sinks are three fast impacts that the old physics' spring cannot stop at that speed, in OpenCE either: `rubble_boat_cship` the last 6 ticks of its delete leg (rec 41, 0.7 wu a tick down, 3.4 wu deep, then deleted), `river_boat_cship` 21 ticks of rec 44 (3.9 wu), a50 `insertion_pelican` 6 ticks (2.8 wu); the other rows are one-tick passes under a ledge (a surface over the point, no sink), and `hangar_dropship_b` / `c_dropship_a` sink nowhere in the bake. Whether OpenCE's own flights hit the ground there cannot be told without an OpenCE replay (P-C1: 1 degree of start yaw moves a path 18 degrees); no OpenCE-supported bake change exists, so the baked paths are unchanged. `tests/ship_ground_probe.c` keeps measuring them.

**Budget.** Main RAM per map (files + 288 B per part + the shared decode cache, counted at the scenery cache's 18,592 B): a30 53,408 B, a50 44,256, b30 53,424, d40 37,584 (`campaign_floor.py` now counts it). Worst floors: a50_hangar 10.58 MiB (431 KB under 11.0, was 474), d40b 10.42 (594, was 631), b30a 10.32 (698, was 750), a30_b 9.77 (1,265, was 1,317). Largest part gather at the ship placements with the scenery: 4 (cap 16, never over).

**Tests.** `tests/test_vehcoll.py`: bake = a fresh bake byte for byte, no parts outside `SOLID`, Warthog class empty; `tests/vehcoll_test.c` on a30 / a50 / b30 / d40 (real files): pills walked at each solid hull from 32 headings (Banshee 32/32 stopped, dropship 28, Pelican 23: the bay is open) and from below, never ending inside a part; the ignored, non-collideable and carried vehicle stop nothing; every enterable seat still reached within 1.0 wu; every seat has an exit spot outside the hull; `vehcoll_point_inside` agrees with the mover; a flying Banshee runs over at all 11 spheres, Pelican / dropship at none; `tests/ship_ground_probe.c` runs on every path (Banshee flights must stay clear); level glue source rules.

**Dev image check list (not built, not booted).** (1) a30: walk into a landed Pelican and the dropship: stopped by the hull, not by an invisible box; the Pelican's open bay can be entered. (2) Marines board the Pelican and still reach every seat (watch for a walk that circles under the belly). (3) Covenant dropped from a hovering dropship land beside it, not stuck in the belly. (4) A Banshee flying through the player hurts him; at rest it does not. (5) The player leaves a Banshee (b30 / d40) beside it, not inside. (6) VERBOSE: "vehcoll: N hull parts" at load; frame cost near ships.

## Banshee combat rules harness (VEHICLES B piece 2, 2026-10-22, host only, no runtime change)

Caveman note. `tests/banshee_rules_test.c` (run by `tests/test_banshee_rules.py`, strict and fast math, real a30 vehicles.bin) checks the AI Banshee flight of "Banshee combat and damage" tick by tick against the OpenCE rules cited there, with its own bookkeeping (it never reads `fly_charge`). Synthetic world: floor at z 0, a pillar, a sight function that blinds listed positions. Scenarios: A engaged on a still target (3 rings: 12 / 30 / 70 wu, pillar, 2 blind positions), B a target circling at 15 wu, C searching, D no firing positions, E two fighters.

**Proven on the host (0 violations in A-E, both builds).**
* S1 a strafing charge starts only engaged, 9 s (270 ticks) after the last charge tick, target beyond the melee range (17 wu), in sight (actions.c:2362-2402), and starts the tick it becomes eligible.
* S2 a charge flies at the target every tick and never goes on inside the 5.5 wu abort range (actions.c:2449-2492).
* F1 every firing position taken is inside 80 wu (actor_firing_position.c:1797), never inside 8 wu more than 45 degrees off the heading (:1290-1340), has a clear 3D line (:589) and, engaged, sight of the target (:827); two fighters never share one.
* F2 a position is chosen again only on the 90 / 240 (+ slot & 7) tick timer, 15 ticks after arriving within 5 wu (actors.c:1485), when stuck or when the avoidance ray dropped it.
* M1 it never stops; with nowhere to go it flies a straight line at full speed (actor_moving.c:2226-2243). W1 the fire hook is on exactly while engaged within 35 wu.

**FINDING, fixed by follow-up B (2026-10-22).** Before: of 20 strafing runs in A, B and E, 16 ended on the port's avoidance ray (8 wu ahead every 4 ticks) meeting the FLOOR while the ship dived at a ground target, 4 on OpenCE's rule. OpenCE: the avoidance only steers; a vehicle charge ends when `charge->unable_to_advance` (set only when `actor_move_to_prop` fails, action_charge.c:764-782), on the distance rules or at the target prop (actions.c:2449-2492). Now `fighter_tick` casts the ray only while fighting (it still drops a blocked firing position); a charge ends on the 5.5 / 11 wu rules or the stuck count (8 blocked ticks, the port's stand-in for unable_to_advance). After: A 8 of 8, B 8 of 8, E 4 of 4 runs end on OpenCE's rule, closest passes 1.9 / 3.5 / 2.2 wu, the harness checks no run ends on the ray. What it costs: the runs go lower: the lowest hull sphere on a whole fight in A is 0.15 wu under the floor (0.20 with fast math; was 0.02; the pathfinding spheres are coarser than the mesh) and after a floor contact the point ray response leaves the ship slow for 2-5 ticks in 2 minutes while it re-accelerates (counted apart as `blocked stops`). OpenCE's Banshee floats on its mass points and antigrav (powered points with antigrav height 0.75 / 0.25 wu, physics.c:1007-1041), which `fly_step` does not model (adaptation 2).

**UNPROVEN (the harness prints them).** (1) Real firing positions: `level.c vf_positions` feeds the encounter's ai.bin positions (floor points) as 3D goals with no altitude; whether OpenCE flies a Banshee to the floor point or above it is not traced, and `fly_step` keeps only 0.6 wu off a surface. (2) Obstacle avoidance among real BSP walls, scenery and ships (only `banshee_route_test.c` on a30_a covers real geometry). (3) The `flying` evaluation context and the guard evaluator while searching (HYPOTHESES), the 64-candidate / 6-ray caps, the weights. (4) The 90 / 240 tick reselect is the port's squad rule, not an OpenCE driver timer. (5) The shots (phase G) and whether the pilot fires only in the strafing situation (action_charge.c:111).

## Ghost (V4), piece G1: the alien scout solver (2026-10-24, coded, host tested, SH4 compiled `vehicle.o`, not booted)

Design: [plans/vehicles/GHOST_DESIGN.md](plans/vehicles/GHOST_DESIGN.md). `vehicle_type_simulated` now takes vehicle type 4 (alien scout) as well as the jeep.
OpenCE: `units/vehicles.c` `update_alien_scout_physics` :2105-2393 (the magic drive, yaw seek, air attitude, jump lift, hover state), `physics/physics.c`
`physics_compute_new` :1007-1041 (antigrav of each powered mass point with the antigrav bit), `physics_update` :2301-2320 (magic force and torque added to the
totals), `units/vehicles.c` `compute_airborne_ticks` :895-925 (:917-918 an antigraving point resets airborne ticks), `units/units.c` :6058-6098 (seat power,
off while dead). Code: `src/vehicle.c` `antigrav_force`, `scout_magic`, `scout_add_magic`, `scout_hover`, `make_drive` (no tyres for the scout, antigrav
fraction = seat power); `vehicle_t.hover_level` (+4 B a vehicle: `vehicles_t` 11,644 B of the 12,288 B cap).

Measured on the host (`tests/vehicle_ghost_test.c`, b30 `vehicles.bin`, DC fast math): seat power full at tick 61; hover with antigrav = M g, point
bottoms 0.38-0.46 wu over the floor, pitch 0.02 deg; top speed 0.2244 wu/tick (6.73 wu/s), 99 % at tick 48; jump held 0.1826; strafe and unit diagonal
0.2244; a 90 degree turn peaks at 0.073 rad/tick and settles in 43 ticks with 1 degree overshoot; 10 traces a tick at most (5 ground rays + 5 sweeps).
The Warthog stays bit identical (`tests/test_vehicle_ghost.py` WarthogIdentity, strict and fast hashes).

Departures: D1 one ray per mass point for ground and antigrav (CPU, the ray reaches `radius + antigrav_height`; a surface less than `radius` above the point
counts as height < 0), D2 no water (the `water_depth < 0.5` test always passes). Not in G1: the level wiring (strafe sign, unit-length throttle, camera
marker fallback: G2), sound / camera (G3), the gun from the driver seat (G4), b40 enable (G5), rider falling damage (vehi flag 6), wrecks.
Map effect: every map whose `vehicles.bin` has a Ghost row now treats it as simulated. Today that is b30 only (b40, c40, d20 build no vehicles): b30a's
script-created Ghosts would be created and drawn once a script names them; `convert_campaign.py sim_vehicle` names only `SIMULATED_VEHICLES` types, so
the b30 scripts do not create them, but `vehicle_models_load` now attaches the Ghost model on b30a (the floor already counts it, GHOST_DESIGN.md section 4).

## AI ground drivers (VEHICLES P4, 2026-10-24, coded, host tested, SH4 compiled `vehicle.o vehicle_ai.o level.o`, not booted)

An actor in the driver seat of a Ghost or a Wraith drives it: `src/vehicle_ai.c`, called by `level.c vehicles_frame` before the solver, writes
`vehicle_ctl[vi]` (throttle and facing) exactly where the player's seated input goes. OpenCE: `ai/actors.c` `actor_input_update` :1588-1636 (driver kind
from the vehi flags, bits named at :356-365: 11 AI driver enable, 12 flying, 13 nondirectional, 14 hovering), `ai/actor_moving.c` `actor_move_update`
:3015 (:3184-3248 the vehicle block), `actor_move_calculate_movement` :2387, `actor_move_calculate_free` :2931, `actor_get_stopping_distances` :1110,
`ai/actors.c` `actor_destination_tolerance` :1473, `actor_clear_output` :1421, `actor_unit_control` :4133 -> `units/units.c` `unit_control` :11799 ->
`unit_update` :5546-5568 (the vehicle takes the driver's throttle and facing), `ai/actor_firing_position.c` :1800 (a driver's positions reach 80 wu),
:1290 / :1923 (the heading evaluator is for flying drivers only), `ai/actions.c` :2361-2400 (the vehicle charge is for flying drivers only).

| Vehicle | vehi flags | Driver kind | What the AI driver does |
|---|---|---|---|
| Warthog | 3281 (bit 11 only) | unknown: a passenger | nothing: OpenCE gives an unknown driver no movement, so a marine at the wheel does not drive (campaign behaviour kept) |
| Ghost | 10693 (8, 11, 13) | nondirectional ground | drives to its firing position; within ai sideslip distance 6 wu it sidesteps (free movement), facing its target |
| Wraith | 10437 (11, 13) | nondirectional ground | the same, sideslip 6 wu, destination radius 2.8 wu |
| Banshee | 8, 11, 12 | directional flying | unchanged: vehicle.c's fighter pilot (Banshee combat above) |

Rules kept: beyond the sideslip distance the throttle is forward only once the facing is within 30 degrees of the movement (`:2641`); the throttle drops
to 0 inside the current stopping distance (speed^2 / 2 accel on the FORWARD speed); arrival within max(ai destination radius, 0.2); the steering clamp and
the oversteer hold (Ghost and Wraith tags: 0, so unused, but coded and tested). The Ghost's driver seat has the gunner flag (`units.c` :8348-8395), so
the driver is its gunner too and fires the ghost gun through the V1 gunner path (`gameplay.c gunner_attack`): no new firing code.

Data: DCVH v3 adds one 24 byte driver row per type (sideslip, steering maximum, throttle maximum, oversteer bounds, pathfinding radius;
`export_vehicles.py DRIVER_KEYS`). A v2 `vehicles.bin` still loads (no driver row: every number 0, so a Ghost drives but never sidesteps) until the
map is re-exported.

Departures (Dreamcast): no vehicle pathfinding (a straight line to the destination; a firing position counts as reachable when one ray from the centre of
mass to 0.6 wu above it is clear), no begin-moving wall test (no pathfinding surface), the driver memory is not checkpointed (the `vehicles_t` cap),
at most 6 candidates are ray tested per choice. Hypotheses: the actr begin moving angle (30 degrees, as gameplay.c), a driver that knows a target faces it.
A later opt-in mode plugs in through `vehicle_ai_set_kind_hook` with a kind from `VAI_DRIVER_DEPARTURE_FIRST` up; the campaign installs no hook.
FIREFIGHT / OUTPOST installs one: "Bot drivers" below.
Not here: `vehicle_load_magic` still refuses driver seats outside a fighter (`vehicle_ride_load`), so a script-loaded Ghost driver needs that rule
widened in G5; ground command lists (`ai_command_list` atoms are compiled for Banshee pilots only); hovering ground's jump.

Tests: `tests/test_vehicle_ai.py` (`tests/vehicle_ai_test.c`: kinds, hand computed movement numbers, the Warthog's driver writes nothing, a Ghost drives
to (25, 12) and stops 0.27 wu from it, a 5 wu sidestep without turning, the kind hook), `tests/test_export_vehicles.py` (v3 sizes).
Cost: host 0.05 us a driver tick (x25 for the SH4: about 0.001 ms) plus a firing position choice every 3 s (at most 12 rays); a driven Ghost 0.3 us a
solver tick against the Warthog's 0.8 us, 10 traces against 30.

## Bot drivers (HOGDRV, Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only; 2026-10-25, coded, host tested, SH4 compiled, not booted)

In FIREFIGHT a bot at a Warthog's wheel drives it, and the player rides on the gun or in the passenger seat. OpenCE has no such driver (the Warthog's AI
driver is `unknown`, a passenger: `ai/actors.c` :1588-1636) and the campaign keeps that: `level_firefight` installs `vehicle_ai_dce_kind_hook` right after
`firefight_mode = 1` and puts NULL back right after `firefight_mode = 0`; nothing else calls `vehicle_ai_set_kind_hook` (pinned by
`tests/test_vehicle_ai.py`). The hook turns `unknown` into `VAI_DRIVER_DCE_DIRECTIONAL_GROUND` for a human jeep, or a simulated human tank whose OpenCE kind
is unknown; the Ghost, the Wraith and a Scorpion OpenCE already drives keep their kinds.

The driver (`src/vehicle_ai.c vehicle_ai_move_directional`) is Halo 2's jeep / tank driver, recovered from the retail `default.xbe` (Halo 2 USA/Europe) with the
halo2-decompiled tooling; that decomp has unnamed drafts of these functions (0x00298C30 byte-matched since its batch r478, the others unmatched) (`src/unknown_298c30.cpp`, `unknown_1f5560.cpp`, `unknown_1f38c0.cpp`).
H2 retail VAs: 0x001E3B60 (mover kind 5), 0x001E3920 (the arrival radius), 0x001F38C0 (the movement update, the stuck counter), 0x0029A190 (the driver), 0x00298D90 (candidate maneuvers),
0x00298C30 (their score), 0x00299460 (the arc trace), 0x001F9E70 (the throttle scale), 0x001F9760 (the waypoint test), 0x001BCAB0 / 0x001BCC50 (vehicle_fight).

- Two turning circles (radius R) beside the vehicle; per circle the two tangent points to the goal, each driven forward (arc th) or in reverse (th - 2 pi);
  a goal inside the circle gives the quarter turns. Score 10, divided for reversing while rolling forward, for reversing near the circle, x 0.8 when the end
  points away from the goal, / (0.2 |arc| + 1); the held maneuver x 1.25. The maneuver is kept while the heading is far from its end heading.
- Steering: the remaining arc x the oversteer scale, clamped; the desired facing is the forward rotated by it (vehicle.c steers by the facing as for the player).
- Throttle: -1 on a reverse arc; else min(facing scale, approach scale inside the deceleration distance) x the velocity alignment; then the speed loop
  t += (t - v / Vmax) x 4.02, which brakes when too fast; a rise limit. The fraction is scaled to the solver's target speed (max_fwd / max_rev).
- Arrival within max(ai destination radius, 0.2) (the Warthog's 1.75 wu); stuck after 2 s within 0.03 wu.
- Goals: P4's firing positions within 80 wu or a go to; with a rider who can shoot (the gunner, or a P2 passenger) the driver keeps moving (no slow down)
  and takes the next position when two arrival radii are left (H2 vehicle_fight); engaged with no position (the FIREFIGHT arena has none) it circles the
  target at 12 to 25 wu, 0.6 rad ahead, and alone it holds at that range.

Dreamcast adaptations: one world ray (along the first 45 degrees of the arc, or 8 wu of a straight leg) instead of H2's arc trace through pathfinding sectors,
at most one ray a tick; a reverse-and-turn recovery when stuck (H2's driver has none of its own); a reverse arc is also divided by (1 + d / 4R) so a far goal
behind is reached by turning round. Hypotheses: the character tag numbers H2 reads (turning radius 5 wu, steering limit 0.35 rad, oversteer 1, goal and
facing throttle minimums, rise 0.05 a tick: `VAI_DIR_*` in `vehicle_ai.h`).

Seats (`src/firefight_hog.h ffh_assign`, the bots' drive trait and 83's orders): bots board while the player rides or when DRIVE / PICK_UP sends one to the
wheel; the wheel goes to an ordered bot, then LOVES, then IF_NOBODY (REFUSES never unordered); the gun to an ordered bot, then REFUSES, IF_NOBODY, LOVES;
the passenger seat to the nearest left; within 25 wu. A seated bot stays; it gets out on GET_OUT, as the chosen reviver, when the vehicle is dead or upside
down, when the player takes its seat (9c P1 eviction), or when the player has left without a DRIVE / PICK_UP order. STOP holds the bot driver.
`firefight_allies_drive.h ffa_frame` skips a seated bot's foot plan.

Sound and effects: `vehsound_sample` reads only the type and `vehicle_t` of every created vehicle, and the solver's slip and suspension events are every
vehicle's, so a bot driven Warthog sounds and shows like a player driven one (`tests/vehicle_ai_test.c`: a bot's control replayed as the player's gives the
same state every tick). The PARTICLES 1 gate `ridden` is the player aboard in any seat.

Not wired yet: FIREFIGHT has no vehicles (`level_firefight` loads no `vehicles.bin`; the arena is `ff_world`). When the MOTOR POOL brings them:
`vehicle_defs_load` and a `vehicle_world_t` for the arena, `ffh_assign` from `firefight_allies_frame` (BOARD -> `vehicle_board_impromptu`, EXIT ->
`vehicle_exit_actor`, driver_hold -> `vehicle_ai_go_to`), a bot driver's goal (`vehicle_ai_go_to` the player's side while not engaged), `ff_allies.bot[i].pos`
from the seat and the seat freed before `ffa_bot_died`, and the sound blocks: `sfx_enter_area("ff")` matches no area, so `vehl<n>`, `vehfoot`, `vehdirt` need
explicit preloads (`footstep.c` / `vehsound.c` gate on `sfx_block_in_area`). The arena floor reads stone (`firefight_extra_trace`, `WPN_MAT_STONE`), so the
dirt skid and dust rows would not fire on it.

Tests: `tests/test_vehicle_ai.py` (`vehicle_ai_test.c`: the campaign hook NULL, the kinds with the hook, the driver's math, stuck recovery, the engaged goal,
a five goal slalom on the real Warthog solver that ends 0.41 wu from the last goal and stops, circling a target with a gunner, P1 eviction of a bot driver, the
bot / player replay), `tests/test_firefight_hog.py` (`firefight_hog_test.c`, 20 checks).

## AI boarding vehicles on their own (9c P3, 2026-10-24, coded, host tested, SH4 compiled, not booted)

What it is: the three OpenCE pieces that let an actor take a vehicle without a script naming it, and the vehicle's own encounter for its riders.

* **`ai_vehicle_enterable_distance / _team / _actor_type / _actors / _disable`** (OpenCE `ai/ai_script.c` `ai_scripting_find_vehicle_enterable` :1733, :1774, :1797, :1821, :1845, :1889; `ai/ai_globals.h` :34-42 the slot, :69 the table). A slot per vehicle: the first op makes it with radius 8 and no masks; distance sets the radius; team and actor type OR a bit; actors adds an ai index (6 at most); disable removes the slot and the last slot takes its place. A newly placed vehicle has no slot. Port: `vehicles_t.ai.enterable[]` (`src/vehicle.h vehicle_enterable_t`), keyed by the PLACEMENT, so it survives the port destroying and recreating a vehicle with its BSP (OpenCE's object stays); a slot whose vehicle does not exist is skipped, as OpenCE's `vehicle_try_and_get` fails. Team and type are stored as port factions / kinds (the compiler maps `team` by `actor_kinds.FACTION_OF_TEAM`, `actor_type` by `convert_campaign.ACTOR_TYPE_KINDS`; one with no port faction / kind sets the mask so that it matches nobody, as a bit no actor has).
* **`ai_vehicle_encounter`** (`ai_script.c` :3063-3170; `ai/actors.c` :1638-1717 `actor_input_update`). The vehicle gets a fake encounter and squad (an encounter reference: squad 0; a platoon: its first squad, else 0; a squad: that squad; NONE or invalid: none). Riders of the previous fake encounter move at once; every AI tick a rider of a vehicle with a fake encounter moves into it unless it is there already (another squad of it stays when the encounter follows and both squads are automatic migration targets), its own encounter and squad stored once; when it no longer rides it goes back. Port: `src/ai.c ai_vehicle_target`, `ai_vehicle_should_migrate`, `ai_change_encounter` (the reset of `ai_migrate`); `src/level.c vehicle_ai_script`, `vehicle_rider_encounters`; the rows `vehicles_t.ai.fake[]` (per placement) and `.migrated[]` (per spawn).
* **The impromptu entry** (`ai/actions.c` :3787 `actor_action_handle_vehicle_entry`, the enterable branch :3875-3975; `ai/action_vehicle.c` :942 `action_vehicle_setup_impromptu`, :211 `_desirable`, :643 `_find_impromptu_seat`, :261 `_evaluate_seat`, :775 `_perform`). Marines, elites, grunts and jackals (the actor types whose update calls it: `actor_type_marine.c` :74, `_elite.c` :79, `_grunt.c` :73, `_jackal.c` :74), every 46th tick (:3813: skipped while `last + 45 >= now`), not while obeying a command list or fleeing in panic, not during a squad delay (`actor_action_deny_transition` :1334), only after 60 ticks of certain combat (:3875; the port: a target perceived now, as `gameplay.c berserk_update` reads it). The helps-players branch (`level.c vehicle_help_player_tick`, work item E) runs first. Then the nearest slot whose vehicle is within its radius (3D, from the vehicle origin) and whose filters pass; attempt distance radius + 3, continue radius + 6. The vehicle must not be dead, moving (|v|^2 <= 1/3600) or on its side; the best seat weighs 10 / (d + 1), + 3.5 for a gunner seat (or for a non-gunner seat when the variant prefers passenger seats); the chosen seat must have the actor's enter animation (`units.c` :2953 `unit_has_animation_to_enter_seat`), with no second choice. The walk is the work item E boarding walk with the impromptu rules: the vehicle must stay within the ATTEMPT distance (`_desirable` with `already_attempting_entry` reads `attempt_start_distance`, as the decompile reads; the helps-players walk uses the same rule with 8 wu), more than 5 path failures end it (scripted: 50).
* **The enter animation** comes from the build: `export_vehicles.actor_seat_kinds` sets `dcvh_seat_t.ai_kinds` (the old zero pad) to the kinds whose actor biped's graph has a `units` entry of the seat's label. b40: G-driver marine + elite, GT-gunner marine + grunt + elite, W-driver / W-gunner marine + elite, wraith-driver and B-driver elite, scorpion-driver nobody (the Scorpion is also not an AI driver: vehicle flags bits 0, 4, 6, 7, 11, no flying / sidestep bit). A `vehicles.bin` built before this change reads 0 everywhere: nobody enters on their own until the map's `vehicles.bin` is rebuilt (scripted boarding does not read the field).

Dreamcast adaptations (RAM; the state is copied whole into every checkpoint, live + checkpoint): 16 enterable slots (OpenCE 32; the shipped scripts hold at most 13 at once, b40), 40 fake encounter rows (b40 names 31 vehicles), 24 migrated riders; `vehicles_t` 11,980 -> 12,976 B (after P1 and the Ghost), `VEHICLES_T_MAX_BYTES` 12,288 -> 13,312 (about 2 KB more RAM on a vehicle map). A seat another unit already walks to is not offered (OpenCE lets a farther friendly walk to it too, :331-366, the first to arrive takes it): the port's boarding table keeps one walker per seat. No facing test, as the scripted walk.

Remaining differences and gaps: the variant's `prefer_passenger_seat` bit (b40's marine sniper variants) and the definition's `disallow_vehicle_combat` bit are not in the port's data (weapons.bin carries no actv / actr flags): every actor weighs as a rifleman and every actor may take any seat. The 180 tick ignore after an exit (`actions.c` :3771) is 9c P1's `vehicle_ignored`, which `level.c vehicle_impromptu_tick` passes to the pick. The VMU save does not write the slots, fake encounters or migrations (it writes no `ai_migrate` either): after Continue a vehicle has none until a script sets them again, and an impromptu walk in progress is not written (`save_world.c`; a scripted walk is). What it changes on the shipped maps today: nothing. a30, a50, b30 and d40 have no enterable op; d40's two `ai_vehicle_encounter` calls name the trench Banshees, which d40 does not simulate, so they stay skipped; b40, c40 and d20 have `VEHICLES = False` until 9c P5. Tests: `tests/vehicle_impromptu_test.c` (run by `tests/test_vehicle.py`), `tests/ai_test.c` (`vehicle_encounter_checks`), `tests/campaign_test.c` (the event rows), `tests/test_vehicle_scripts.py` (the level glue harness: slot, impromptu walk, fake encounter in and out), `tests/test_campaign_b40.py` / `test_campaign_disc2.py` (with the palette simulated every call compiles: b40 42 / 13 / 3 / 15, c40 12 / 11 / 9).

## Vehicles on b40 and c40 (9c P5, 2026-10-25, built in a scratch copy, host tested, not booted)

**P5a (this piece).** `campaign_maps/b40.py`: `VEHICLES = True`, `SIMULATED_VEHICLES` = Ghost, Wraith (alien scout: the G solver, the P4 drivers), Banshee (alien fighter: the P-C4 pilot on its command lists), gun turret (fixed, J2b), Warthog, Pelican and c_dropship (kinematic on baked paths); `SEAT_LABELS` are the b40 tags' seats in tag order (pinned against `vehicles.json`); `VEHICLE_PATH_OBJECTS` = insertion_pelican, pelican_a, c_dropship_b with `RECORDING_PLAY_ENDS_IN_HOVER` (`recorded_paths.py B40_PLANE_CHAINS`, traced from the scripts: insertion_pelican flag 63, rec 19 then 20; pelican_a flag 11, rec 0 then 1; c_dropship_b flag 50 rec 11 / 12, flag 53 rec 14 / 15, flag 54 rec 16; ground BSP by `bsp_index.json` bounds). `campaign_maps/c40.py`: `VEHICLES = True`, Ghost, Wraith, Banshee, turret, Warthog (c40 places no c_dropship). The Scorpion is P5b.

What turns on (compiled package, `runtime_audit.json`): b40 skipped nodes 306 -> 141 (the vehicle ops left: the Scorpion's `ai_vehicle_encounter` 2 and `vehicle_test_seat_list` 6, the game_win and unit recordings); gated waits 7 -> 4. c40 skipped nodes 76 -> 27 (no vehicle op left; `objects_attach` 1 is unsupported anyway); gated waits 5 -> 0. b40 places 74 vehicles (32 turrets, 23 Ghosts, 7 Banshees, 5 Wraiths, 2 Warthogs, 2 Pelicans, 2 c_dropships, 1 Scorpion; at most 35 in one BSP, `VEHICLE_MAX` 36), c40 42.

Build fixes the enable needed: `vehicle_audio.py` evaluates only the functions a sound chain reads, as for machines (the Wraith's function 3 is a periodic `jitter` no sound reads; the census refused the whole tag); `campaign_floor.py` counts `vehicles.bin` + `vehpaths.bin` (resident per map).

Measured (scratch build `<scratch>/9c-p5`): main RAM floor (`campaign_floor.py`, 11.0 MiB): b40_a +146,658 B (vehicle anims 33 KB, hulls 53 KB, vehicles.bin + vehpaths.bin 54 KB) -> headroom 412,370 B; c40_b +74,926 B -> headroom 396,390 B. Both keep more than enable + the 64 KB margin: `ram_ladder.json` stays empty, no addition is shed. AICA: b40's vehicle loops pushed b40_a to 1,749 of 1,728 KB at the old sfx class rates; the sfx quality gate (ladder L6, our +50% rate upgrades) now applies 15 of 22 steps (weapon reload, weapon overheat, projectile impact back to 11,025 Hz; the four S steps of weapon fire, projectile detonation, first person damage, footsteps not taken): worst BSP 1,628 KB under the 1,632 KB line. c40 keeps all 22 steps (worst 1,628 KB of 1,696). Vehicle VRAM (`export_vehicles.budget`): b40 474,470 B in b40_a, c40 339,980 B in c40_b (limit 1 MB per BSP). `vehicles.bin` b40 26,456 B, c40 14,676 B; `vehpaths.bin` b40 27,682 B (9 paths).

Gaps: the Wraith fires its mortar through the vehicle weapon path (weapons.bin v6 `wraith mortar`, a projectile of the W8 pool), but the AI aims it like a direct fire gun: OpenCE's bombardment (`actor_combat.c` `weapon_bombardment_range`, `actors.c` `vehicle_gunner_bombardment`) is not ported. c_dropship_b's rec 16 (ext_b_b_dropship_b) is baked but no compiled code plays it. Frame time with b40_a's parked Ghosts and turrets in view is not measured (boot).

**P5b (the Scorpion).** OpenCE `units/vehicles.c:1877 update_human_tank_physics` (the two powered points are the treads: left = speed - turn, right = turn + speed, no steering rotation) was already in `vehicle.c make_drive` for the cutscene bake; `vehicle_update :2600-2616` (a tank's turn is a speed: seeked to 0 while it stands, else to PIN(steering_angle x 2 / pi, -1, 1) x the maximum forward speed at twice the rate) is now in `vehicle_tick`, and `vehicle_type_simulated` takes a human tank with two powered points. Size: about 15 lines of runtime code (the solver itself existed). The Scorpion's vehicle flags (bits 0, 4, 6, 7, 11, no 12 / 13) make an AI driver a passenger (`actors.c:1599-1636`): the player drives it, marines ride `scorpionLF/RF/LB/RB` (their graphs have those seats; nobody's graph has `scorpion-driver` but the Chief's). b40's last 8 vehicle skips (the Scorpion's 2 `ai_vehicle_encounter`, 6 `vehicle_test_seat_list`) are real: 141 -> 133 skipped nodes, gated waits 4 -> 1. Gaps: the treads' `left_tread` / `right_tread` texture scroll and the turret / cannon aiming overlay are not drawn (the hull drives, the cannon fires along its aim through vehweapon, the gun model does not turn: as every vehicle gun, WEAPON_AUDIT adaptation 1). Tests: `tests/vehicle_tank_test.c` (run by `tests/test_vehicle.py` on the built b40 `vehicles.bin`).

## Gun turrets turn (9c AIM, 2026-10-25, coded, host tested, SH4 compiled `vehicle.o level.o vehweapon.o anim.o`, not booted)

The user: "100% the turret needs to turn and wraith and scorpion". The aim state already existed (`vehweapon_t.aim`, CE fidelity G / V1); the model now follows it.

**OpenCE trace.**
* Who sets the vehicle's aim: `units/units.c:5514-5517`: a unit that is not actively controlled takes `desired_aiming_vector = object.forward` every tick. A vehicle never is: `:8313-8331 unit_set_actively_controlled` sets the bit only for a unit with an actor or a player, and its callers are `ai/actors.c`, `game/players.c` and `cutscene/recorded_animations.c`. So only the gunner's copy at `:5578-5592` (`desired_aiming_vector = gunner->desired_aiming_vector`, skipped while an AI gunner is entering or exiting) overrides it. The Ghost / Wraith / Banshee driver seat also has the gunner flag, so the driver guns.
* The rate limit: `:5833-5876`: `aiming_velocity_maximum / 30` and `aiming_acceleration_maximum / 900` of the unit tag (Warthog pi rad/s and 600 deg/s^2, Scorpion pi/2 and 800, c gun turret and Wraith pi and 400, Ghost 0 / 0 = the aim snaps, `:5839-5845`), inside the aiming screen bounds (`unit_euler_aiming_update`, `:7543 unit_clip_to_aiming_bounds`). This is `vehweapon_aim`, unchanged.
* Which overlay: `:2628 unit_new` calls `unit_set_or_test_seat_and_weapon_label(unit, "stand", NULL, TRUE)` (`:8151`): every weapon class of the `stand` seat that has a weapon type matches, and the LAST one sets `animation.weapon_index`. `:10772-10800 unit_animation_set_state` makes the idle states' aiming screen that class' `animations[25]` (`_unit_weapon_class_animation_aiming_still`, `:10051`).
* How it is drawn: `:11481-11556 unit_preprocess_node_orientations` turns the aiming vector into yaw / pitch relative to the object (`matrix4x3_inverse_transform_normal`, `euler_angles2d_from_vector3d`). It then calls `models/model_animations.c:1756 aiming_screen_apply` with the class' `aiming_screen_bounds` (`model_animation_definitions.h:115`: negative = right yaw / down pitch). That is a grid of (neg + pos + 1) yaw x (neg + pos + 1) pitch frames; the four frames around the angle are blended (quaternions nlerped along yaw then pitch, translations bilinear). `objects/object_types.c:874-886` runs the unit part before `units/vehicles.c:1371 vehicle_preprocess_node_orientations` (steering, speed, suspension).
* Where the shot leaves: `items/weapons.c:2420-2445 trigger_create_projectiles`: with a gunner, `use_aiming_vector = FALSE`, so the origin AND the direction are the posed `primary trigger` / `secondary trigger` marker.

**The data (b40 / c40, `tests/vehicle_aim_test.c` prints it).**

| Vehicle | aim-still | grid | yaw | pitch (screen) | the barrel's pitch drawn |
|---|---|---|---|---|---|
| Warthog | 15 frames | 5 x 3 | all round | -15..+35 deg | -15..+35 |
| Scorpion | 15 | 5 x 3 | all round | -15..+35 | -15..+60 |
| c gun turret | 15 | 5 x 3 | all round | -25..+45 | -25..+45 |
| Ghost | 3 | 1 x 3 | none (the Ghost turns) | -45..+20 | -30..+30 |
| Wraith | 9 | 3 x 3, yaw 0 rad per frame | none (the hull turns) | 0..+90 | 0..+57 |
| Banshee | none | | fixed guns | | |

Measured on the posed models, the barrel's yaw follows the aim within 0.72 deg everywhere. The animators' pitch rows do not match the screen bounds on three vehicles (last column). OpenCE draws the same frames.

**Port.**
* Bake: `convert_anims.vehicle_aim` picks the class and clip as above. A clip that is not an overlay, or is shorter than the grid, is dropped, as aiming_screen_apply would skip it. It goes to `vehicles.bin` **DCVH v4**: a 24 B `dcvh_aim_t` per type after the driver table (`export_vehicles.py AIM`, header 64 B).
* Rebuild: the clips were already in `anims.pak` (the vehicle graph keeps every usable clip), so **only vehicles.bin is re-exported** (`export_vehicles.py --map` for a30, a50, b30, b40, c40, d40). A v2 / v3 file still loads with `defs->aims` NULL: no gun turns, as before.
* Pose: `vehicle_aim_pose` (vehicle.c) is aiming_screen_apply's cell: the clamps at the grid ends, and a negative fraction moving to the cell before. `anim_orient_overlay_grid` (anim.c) is its node part. `level.c pose_vehicle` applies it after the door state and before the steering grid. `vehicle_pose_with_aim` gives the angles from `vehicle_gun[]` to the draw and to the seated riders, so the Warthog gunner rides the turned gun.
* Empty gun: `vehicle_guns_frame` aims an unmanned armed vehicle at its own forward at the tag's limits (`units.c:5514-5517`). Within 0.26 deg it copies forward and stops, so a settled gun costs nothing per frame.
* Shot origin: while a trigger is held, `vehicle_gun_posed` poses the vehicle once that frame. Each trigger gets the skin matrix of its marker's node (`vehweapon_frame_t.posed`), so the shot leaves the turned barrel.

**Departures.**
1. The shot direction: since 9c AIM_barrel as OpenCE ("Where the shots go (9c AIM_barrel)" below).
2. Not checkpointed (as before): after a revert the gun starts along the hull and slews to the gunner's aim at the tag's rate.
3. The posed marker uses the node of the FIRST marker of each trigger name for all its instances (the c gun turret's three primary instances; b40: one node).
4. The vehicle's own idle base animation is still not played (`stand fixed idle`, the Scorpion and the Wraith: weapon class `animations[0]`, the idle state's base). The overlays go onto the bind pose, unchanged from P-B3.

**Cost (SH-4, estimates, not measured).**
* Draw: per drawn armed vehicle, 2 refined atan2 + 2 sincos (`vehweapon_local_angles`), plus one grid overlay over the nodes the clip flags (4 quaternion reads + 3 nlerps per rotated node; the Warthog clip moves 2 nodes). Before: none.
* Tick: a settled empty gun costs one 3-term dot product. A swinging one costs the existing `vehweapon_aim` (4 atan2 + 2 sincos).
* Firing: one extra vehicle pose (~20 nodes of `anim_world`) per firing frame per vehicle.
* RAM: `vehweapon_frame_t` grows to 148 B on the stack. `vehicles_t` and the checkpoint are unchanged.

**Sound.** No vehicle on b40 / c40 has a turn or servo sound in its data. No vehicle function reads the unit's `aiming change` (`units.c:1154`). The inputs are driver seat power, jump, engine hack, speed absolute, hover and the tread positions; the vehicle weapons export illumination, rate of fire and charge, to lights only. Nothing is wired and no AICA packet is added; OpenCE plays nothing either.

**Scorpion treads:** done in 9c TREADS ("Scorpion treads (9c TREADS)" below).

**Tests.**
* `tests/test_vehicle_aim.py`: the baker on synthetic graphs, `tests/vehicle_aim_test.c` on the built b40 / c40, and the level.c wiring.
* `tests/test_export_vehicles.py`: the v4 round trip, and a v3 file still reads.
* `tests/test_weapons.py` (`vehweapon_test.c`): a shot from a posed marker.

**Boot checks (b40).**
* Sit in the Warthog gun and look round: the gun and the Chief turn with the view. Leave it: it swings back to the front.
* Drive the Scorpion: the turret and the cannon follow the view. Fire sideways: the shell leaves the barrel.
* Watch an AI Wraith: its mortar lifts before it fires.
* Ghosts: the guns tilt with the AI's aim.
* c40 turrets: they track the player.

## Vehicle death effects (53 VF1, 2026-10-25, coded, host tested, SH4 syntax checked, not booted)

**What OpenCE does (CONFIRMED, source/):** `objects/damage.c object_damage_body :1338-1370`: after a body hit, `body_vitality < body_destroyed_threshold` (a negative threshold only) calls `object_destroy :623`; else `body_vitality < 0` and not dead calls `object_deplete_body :549-602`:
`_object_dead_bit`, the collision model's **`body depleted effect`** on the object (`damage_effect_new_on_object :2212` -> `effect_new_from_object`), every seated biped killed (`unit_kill`), the shield depleted. `object_destroy` adds the **`body destroyed effect`**, notifies the children and deletes the object.
Both fields are `effe` tags. An effect event's parts include the damage effect: `effects/effects.c :1739-1759` (a DAMAGE_EFFECT part -> `damage_data_new`, scale, epicentre = the part's world point, owner = the effect's owner -> `area_of_effect_cause_damage`, `damage.c :1929` / `:2369`: objects in the cutoff radius, line of sight, `scale = 1 - (distance - falloff) / (cutoff - falloff)`, the owner and friends spared only by the jpt's flags).

**What the retail tags hold (read with halotags, b30 / b40 / a30 / d40):** only the **Ghost** (maximum body vitality 160), the **Wraith** (450) and the **Banshee** (100) have a depleted effect, the same tag for all three: `vehicles\wraith\effects\death explosion` (no destroyed effect; body damaged effects `vehicles\wraith\effects\partial damage` and `vehicles\banshee\effects\partial damage`).
Its event 0: damage part `vehicles\wraith\effects\destroyed explosion` (jpt: **radius 1.5 / 2.5** = falloff / cutoff, **damage lower 55, upper 55..65**, flags 0: it HURTS the owner and friends, instantaneous acceleration 2.0), sound `sound\sfx\weapons\frag grenade\expl`, damage part `weapons\frag grenade\shock wave` (radius 3.5 / 8.0, damage 0), particle system `explosion large`, decal `grenade char`, light `large explosion` (radius 10 wu, 1 s), particles flare 1, drifting smoke 20-30, panel impact 5-10, panel debris 5-7; events 1 and 2 (2 to 5 s): burning flames, smoke, sparks, 240 to 360 particles each.
**The Warthog, the Scorpion, the gun turret, the dropship and the lifepod have a maximum body vitality of 0 and NO death effect: they take no body damage and nothing plays** (a script's `object_destroy` plays two null effects and deletes them). The Pelican has an effect but a maximum body of 0. A Warthog or Scorpion explosion would be a Dreamcast invention: none is made (lead's decision, 2026-10-25).

**Data (this piece):** `tools/assets/export_vehfx.py` writes `sfx/vehfx.bin` (DCVD v1, build step `vehfx` after `matfx`, staged with the other `sfx/*.bin`): per vehicle with a death or damage effect its depleted / destroyed effect and the coll `body damaged threshold`; per effect the blast (falloff, cutoff, lower, upper lo / hi, flags, acceleration of the damage part with the largest cutoff), the first sound tag, the shock wave's radii (the visual size).
`tools/assets/export_matfx.py` adds the particle events of each death effect as a recipe, one pseudo foot per effect tag (event 0, material 0, keyed by the EFFECT's tag index in the `vehis` rows, `matfx_vehicle_foot(tag)`, no format change). **DEPARTURE:** the burning events (events 1 and 2) are capped to 40 particles in all (`DEATH_BURN_CAP`; the tag spawns 240 to 360) for the Dreamcast particle pool; the effect's light, decal and `pctl` particle system are not exported (the port's explosion flash and scorch stand for them).
Tests: `tests/test_vehfx.py` (round trip, bad files, the magic `DCVD` against vehsfx.bin's `DCVF`, the step order, the real maps: blast 1.5 / 2.5 / 55 / 55..65 / flags 0, Ghost 160, Wraith 450, Banshee 100, no Warthog or Scorpion row, the recipe keyed by the effect tag with capped burning events), `tests/test_matfx.py` (the foot order: footsteps, the vehicle foot, projectile feet, death feet).

**Runtime (piece 2):** `vehicle_cause_damage` (gameplay.c) calls `vehicle_death_blast` the tick `vehicle_damage` reports a depletion: `gameplay_vehicle_ops_t.death` (optional, appended at the end of the struct; level.c `vc_death` reads `sfx/vehfx.bin` through `src/vehfx.c` by the type's vehi tag) gives the blast, then `area_damage` runs the jpt at the vehicle's centre of mass with falloff 1.5, cutoff 2.5, damage 55 + 0..10 and the jpt's own flags (`(flags & 9) | GP_AD_JPT_ONLY`: the port's friendly fire gate is skipped, flags 0 hurt the owner and the friends, as OpenCE: **a dying Ghost kills the allies and the player beside it**; lead's decision: kept). The owner is the vehicle's driver, the faction its team (units.c:5553). A vehicle that dies inside a blast blows in turn (OpenCE does the same) to `GP_BLAST_DEPTH` 3 levels. `GP_EVENT_VEHICLE_DEATH` (id the vehicle slot, pos the centre, target the cutoff and falloff) tells the level.
**Riders:** `vehicle_damage` queues the slot in `vehicles_t.rider_kill`; the level's `vehicle_riders_frame` pops it and `vehicle_riders_die` kills every seated unit through the damage chain (`vehicle_seated`: the AI driver, the gunner, actor riders once each, the player; a reserved rider and a cargo seat are skipped), as `object_deplete_body :577-595` does (before this, only a fighter's pilot died with it).
**Effects:** level.c `vehicle_death_fx`: `fx_explosion_ex` at the size of the effect's shock wave (3.5 wu, no scorch: the epicentre is in the air), the particle events as a matfx recipe (`matfx_effect(effect tag, point, up)`: not gated by the PARTICLES tier, the count scale still applies; **at most `MATFX_DEATH_LIVE` 2 live death effects, the third replaces the oldest**), the explosion sound (`world_sound`, the frag grenade explosion already in the weapon preload). **Smoke of a damaged vehicle:** `vehicle_damage_smoke` (DEPARTURE for the tag's 4 x 60 s x 1000 particles): one grey puff (`fx_smoke_plume`) every 0.25 s from the at most 2 nearest vehicles within 60 wu whose body is below the coll `body damaged threshold`, living or wrecked (about 12 puffs alive at most).
**Not done (said plainly):** the effect's light (radius 10 wu, 1 s), decal and `pctl` particle system; the shock wave's camera shake and push; the jpt's instantaneous acceleration; material modifiers of the death jpt (weapons.bin carries none); the destroyed effect and the scripted `object_destroy` of a vehicle (a null effect for every retail vehicle); the body-damaged effect's sparks. The Warthog, Scorpion and gun turret have nothing to play (OpenCE: maximum body 0).
Tests: `tests/vehicle_damage_test.c` `test_death_blast` (the event once with the cutoff and falloff, the friend and the human both hurt 55..65, none past the cutoff, no blast when the body is not depleted or the type has no effect, flags bit 3 spare friends, flags 0 hurt the owner and bit 0 spares him), `tests/banshee_combat_test.c` (`vehicle_pop_rider_kill`, `vehicle_seated`), `tests/matfx_test.c` `death_tests` (tier 0 plays, burst of 10, two live, the third replaces the oldest, a slip effect keeps its slot), `tests/vehfx_test.c` (the loader), `tests/fx_test.c` (the smoke puff), `tests/test_vehfx.py` (wiring pins).
**Boot checks:** shoot a Ghost to death (b30 beach), a Wraith (b40), a Banshee (a30): the flash and fireball, the burning particles for 2 to 5 s with no frame hitch, the explosion sound, 55 to 65 damage to the player two metres away, the driver dying with it; two Ghosts killed close together (chain), three deaths at once (the oldest effect is replaced); a damaged Ghost smokes; a Warthog and a Scorpion never explode. Restage (b30 b40 a30 d40): `build_map.py --map <m> --only matfx,vehfx`, then the usual restage.


## Where the shots go (9c AIM_barrel, 2026-10-25, coded, host tested, SH4 compiled `vehweapon.o level.o`, not booted)

The lead's decision: fire along the posed barrel, as OpenCE.

**OpenCE trace.**
* `items/weapons.c:2408-2445 trigger_create_projectiles`: the origin and forward are the posed `primary trigger` / `secondary trigger` marker of the vehicle; with a gunner, `use_aiming_vector = FALSE`, so `units.c:4975 unit_adjust_projectile_ray` keeps the marker's forward.
* `weapons.c:2477`: an AI gunner's direction is then replaced by `ai/actor_combat.c:1093 actor_aim_projectile`: its burst aim vector (`:1891-1900 weapon_aim -> items/projectiles.c:2061 projectile_aim`: `:1878 projectile_aim_ballistic` for a projectile with the `AI must use ballistic aiming` flag and gravity, the Wraith mortar; else `:2022 projectile_aim_linear`, the line to the burst target), turned back to within 30 deg (`GRENADE_AIMING_ANGLE`, `:233`) of the weapon vector (`:402 actor_get_weapon_vector`: the vehicle's clipped aiming vector, its forward when `ai weapon cannot rotate`).
* A player gunner's forward goes through `game/aim_assist.c:542 player_aim_projectile`: since aim_line (2026-10-25, docs/HUD.md "Where the shot goes") toward what is under the reticle, within the weapon's cone (Warthog gun 10 deg).

**Port.**
* `vehweapon.c direction`: an AI shot uses `ai_direction` (the above); a shot with a posed barrel (`vehweapon_frame_t.posed_ok`) uses the posed marker's forward; without one, the clipped aim / bind marker as before.
* `vehweapon_projectile_aim`: `projectile_aim` with lob FALSE.
* `level.c vehicle_guns_frame`: the AI gunner's vehicle aim is that aim vector, so the Wraith mortar lifts to its arc. It fires once the weapon vector is within 0.97 of it (`actor_combat.c:2013-2030`), with the burst target handed to the shot. The barrel is posed every tick a trigger is held, not once a frame.

**Where shots land now vs before (`tests/vehicle_barrel_test.c`, b40).**

Player gunner: the shot leaves along the drawn barrel. Before, it left along the clipped aim:

| Vehicle | Change |
|---|---|
| Warthog chaingun, c gun turret | unchanged (the barrel is within 0.6 deg of the aim) |
| Scorpion cannon at full elevation (aim +35) | now 60 deg, 25 deg higher |
| Ghost at full depression (aim -45) | now -30 deg, 15 deg higher; at full elevation (+20) now +30, 10 deg higher |
| Wraith mortar at aim 0 | now 10 deg up (its marker is tilted); at aim 90 now 57 deg |

AI gunner: the shot goes at the burst target, from the barrel's posed muzzle. Misses in wu, the burst error aside, at 8 / 15 / 25 wu range and -2 / 0 / +3 wu height:

| Vehicle | Now | Before |
|---|---|---|
| Warthog, Scorpion, c gun turret (ahead and 70 deg left), Ghost (ahead) | 0.00 everywhere | the line to the target, also on target |
| Wraith mortar | 0.00 / 0.03 / 0.04, 0.15 / 0.01 / 0.30, 0.45 / 1.10 / 2.56 | the straight line, no ballistic aim: 1.64 / 0.29 / 1.24, 0.91 / 2.72 / 3.78, 6.06 / 7.70 / 9.15 |

The mortar's remaining miss is OpenCE's own: projectile_aim solves a parabola, but `projectiles.c:857-862` holds a rising projectile at 0.99 x its final speed, so the shell carries past the solution (b40 blast radii 1.5 / 2.5 wu).

A target more than 30 deg off a gun that cannot turn there (the Ghost, the Wraith's yaw) gets the 30 deg limit, as OpenCE: 60 deg off at 10 wu misses by 5.6 wu.

**Departures.**
* The AI's ballistic aim never lobs: the actv `super ballistic range` (30 wu on the Wraith and the Scorpion pilot) is not exported. Its mortar reaches 31 wu at most, so only 30..31 wu differ.
* The aim is solved from the shot's origin, not from the gunner's estimated gun position (`actor_combat.c:2250-2275`).
* The AI pilot of a fighter (the Banshee): since 9c BANSHEE_AIM as OpenCE ("The Banshee pilot's aim (9c BANSHEE_AIM)" below).
* Player autoaim: since aim_line (docs/HUD.md "Where the shot goes"), `vehicle_gun_player_converge`.

**Cost.**
* One extra vehicle pose per tick with a trigger held (was once a frame).
* AI shots: one `projectile_aim` (a few sqrt) and the 30 deg cone test per shot.

**Tests.** `tests/test_vehicle_barrel.py` (`vehicle_barrel_test.c` on b40 and c40, plain and fast-math flags, plus the wiring).

## Scorpion treads (9c TREADS, 2026-10-25, coded, host tested, SH4 compiled `vehicle.o level.o`, not booted)

**OpenCE trace.**
* `units/vehicles.c:1877-1898 update_human_tank_physics`: each tick `left_tread += speed - turn` and `right_tread += turn + speed`, fmod the wheel circumference, kept non-negative.
* `:716-722 vehicle_export_function_values`: `left / right tread position` = tread / wheel circumference.
* The Scorpion's `vehi` takes them as `a in` / `b in`; functions 0 / 1 (`one` x a in / b in, clip 0..1) give `a out` / `b out`.
* `vehicles\scorpion\shaders\tread_left` / `tread_right` (soso) scroll u by `a out` / `b out`: `shaders/shaders.c:563-697 shader_texture_animation_evaluate`, function `one`, scale -1. So the u offset is minus the tread position: the texture slides one repeat per circumference (2 wu).

**Port.**
* `vehicle_t.tread[2]` (+8 B a vehicle: `vehicles_t` 12,976 -> 13,264 of `VEHICLES_T_MAX_BYTES` 13,312).
  * It runs in `vehicle.c physics_step` for a tank as above.
  * It is in the RAM checkpoint (the table is copied whole).
  * The disk save (`save_world.c`, explicit fields) does not write it: a loaded game starts the treads at 0, visual only. Old saves load unchanged.
* The shader side already existed (CE fidelity Phase C, `texanim.h`, the DCMD v3 texanim section). The Scorpion's two records were baked, but their inputs read nothing:
  * The vehicle sound state evaluates only the functions its sounds read.
  * Its inputs had no tread mode.
* `tools/assets/texanim.py rest_incoming` now gives a tread input its own kind (`TEXANIM_IN_TREAD_LEFT` / `_RIGHT` = 3 / 4).
* `level.c texanim_object` hands the tank's tread / circumference to `texanim_object_values_tread`, which evaluates the model's own function chain with them.
* An older models.pak (kind 1 there) and an older runtime (kind 3 / 4 read as rest 0) both keep the treads still, as before.

**Rebuild.** b40 `models.pak` (the Scorpion model's texanim header). No other gameplay map has the Scorpion. Not done in my scratch copy: the test sets the kinds the new bake writes, and the bake's output was checked on the b40 cache map: `[3, 4, 0, 1]`.

**Departures.** For a model with a tread input, the chain runs with the other vehicle inputs at rest, not the vehicle sound state's values. On the Scorpion only the tread shaders animate, so nothing else changes.

**Cost.** Per Scorpion tick: 2 fmods. Per drawn Scorpion: one 4-function `objfunc_compute`.

**Tests.** `tests/test_treads.py`:
* the bake kinds;
* `tests/treads_test.c` on the built b40: straight driving runs both treads 0.14 wu a tick; a left turn runs them 0.056 / 0.224 (right faster by 2 x turn); they stay in [0, 2); the tread records' u offset is -position; a Warthog has no treads;
* the wiring.

**Boot check (b40).** Drive the Scorpion: the treads roll with the speed, and in a turn the outer tread runs faster.

## Shell and mortar tracers (53 VF2, 2026-10-25, coded, host tested, not booted)

**The finding (CONFIRMED, retail tags read with halotags):** the Scorpion's `vehicles\scorpion\tank shell` and the Wraith's `vehicles\wraith\wraith mortar` projectile tags have **no model** and no light: OpenCE draws them through their attachments only. The shell has one attachment, `cont:vehicles\scorpion\shell` (a contrail) and a fly-by sound (`scorpion_projectile`); the mortar has an effect (`vehicles\wraith\effects\wraith mortar`), a looping sound (`lsnd:sound\sfx\vehicles\wraith_projectile`) and a light volume widget (`mgs2:vehicles\wraith\wraith mortar`). `export_weapons.py` called both render class 0 (a bullet: not drawn at all), so both were invisible in flight. (The Banshee's fuel rod has a model and three attachments; the Ghost's, Warthog's and turret's bolts have a light.)
**The fix, a labelled DEPARTURE:** `export_weapons.py` gives an explosive projectile (detonation effect with area damage) that has no model and no light but draws itself through attachments (a contrail, an effect, a particle system, a light, a widget) **render class 4, `WPN_RENDER_TRACER`** (an existing byte of the record: no size or version change; the Scorpion's and Warthog's machine-gun bullets have no area damage and stay class 0). On the retail maps that is exactly the two projectiles. level.c draws a glowing streak: the shell (a contrail) a hot white-yellow streak 0.07 wu wide with a tail of up to 0.9 wu at its 100 wu/s, the mortar a large orange glow (0.14 wu) with a short tail and the rocket's smoke trail (one `fx_trail` puff every other tick). Not done: the contrail ribbon, the light volume, the mortar's particle effect, and its looping flight sound and the shell's fly-by (the port plays a projectile's impact sounds, not these).
Tests: `tests/test_vehfx_tracer.py` (the class value, the export rule needs area damage, the level.c branch, and on a built b40: shell and mortar class 4, the bullets class 0). Restage a map with these projectiles (b40, c40): `build_map.py --map <m> --only weapons`; an older weapons.bin keeps the shell invisible and breaks nothing. **Boot check:** fire the Scorpion's cannon: a bright streak leaves the barrel and ends at the explosion; an AI Wraith's mortar arcs as an orange glow with a smoke trail.

## The Banshee pilot's aim (9c BANSHEE_AIM, 2026-10-25, coded, host tested, SH4 compiled `level.o vehweapon.o`, not booted)

The lead's decision: the AI pilot aims its shots like OpenCE.

**OpenCE trace.**
* The pilot is the Banshee's gunner actor (its driver seat has the gunner flag). So `items/weapons.c:2477 trigger_create_projectiles` replaces the shot's direction with `ai/actor_combat.c:1093 actor_aim_projectile`.
* The new direction runs from the trigger marker at the target (`items/projectiles.c:2061 projectile_aim`). The bolt and the fuel rod are linear: their projectiles have no ballistic aim flag.
* It is held within 30 deg (`:233`, `:1145-1181`) of the weapon vector. For the Banshee (`ai weapon cannot rotate`) that is the hull's forward (`:418-428`).

**Port.** `level.c vehicle_guns_frame`, the pilot branch, now hands the flight's target (`vehicle_fighter_wants_fire`) to the shot (`vehweapon_frame_t.ai`), the same AI path as the gunners (9c AIM_barrel). The burst schedule and the 0.97 alignment gate (`actor_combat.c:2013-2030`) are unchanged.

**Where the bolts land.** Misses in wu at 10 / 25 / 50 wu, with the target 3 wu up and the line to it 0 / 6 / 12 deg off the nose (`tests/vehicle_banshee_aim_test.c`, b40):

| | Bolts | Fuel rod |
|---|---|---|
| Now | 0.00 everywhere | 0.27 at 10, 2.2 at 25, 16 at 50 |
| Before (along the hull) | 2.7 to 3.5 at 10, 2.7 to 6.0 at 25, 2.7 to 10.9 at 50 | 2.9 to 19.6 |

* The fuel rod's remaining miss is OpenCE's own: a linear aim at a decelerating rod with 0.6 gravity.
* The 0.97 gate keeps the nose within 14 deg of the target, so the 30 deg clip only applies inside 1.5 wu. A target 60 deg off would get the bolt 30 deg off the nose.

**Player pilot (b40 / c40 Banshees are enterable).** The bolts start along the marker's forward (`weapons.c:2440-2445`; the Banshee has no aiming screen, so that is the bind pose marker), then since aim_line (2026-10-25) `player_aim_projectile` turns them toward what is under the reticle, up to the Banshee gun's 45 deg cone (docs/HUD.md "Where the shot goes"). They also no longer strike the player's own Banshee: the bolt markers sit 0.04 wu inside its hull sphere 10, and a player-owned shot now skips his vehicle (projectiles.c:541). Tested on the host, not booted.

**Effect on play.** The AI Banshee's bolts now hit what it aims at, as in OpenCE. Its burst duty (1.0 to 1.25 s on, 0.6 to 0.8 s off) and the burst error are unchanged.

**Tests.** `tests/test_vehicle_banshee_aim.py` (b40, c40, plain and fast-math flags; the wiring).

## Impact sounds and particles (53 VF2b, 2026-10-25, coded, host tested, SH4 syntax checked, not booted)

**What OpenCE does (CONFIRMED, source/):** `items/projectiles.c projectile_collision :1575-1625` takes the struck material's response row (`projectile_material_responses[material]`) and picks its default or potential effect (the potential one when the angle, velocity, units-only and skip tests pass); `:1731-1745`: `if (impact_velocity > 1/120) projectile_effect_new(...)` plays that effect at the hit, for every hit on every kind of surface or body. An impact effect is an `effe` tag: its parts hold the impact **sound** (`snd!`) and a decal, its particle rows the sparks, dust or blood. **Not a departure but a gap:** the port played the response's sound only for water and for grenades (gameplay.c, "the port plays no other projectile's impact effects"), and drew a particle impact only for the player's own hitscan shots, so a plasma bolt's or an actor's bullet's hit made no sound and no particles, and no hitscan hit made a sound, although level.c already preloads every response's sound (`PRELOAD_ONCE(rs[i].default_sound ...)`).
**Sounds:** gameplay.c emits `GP_EVENT_SOUND` with the response's potential or default sound at every non-grenade impact above 1/120 (a projectile: `collide`, replacing the water-only emission, which it covers) and at every hitscan hit (`hitscan_sound`: the default row; the ray rolls no potential response). The row is the **struck surface's own material** when the world reports one (`gameplay_world_t.trace_m`, one more trace per hit): DEPARTURE, a hit's response row for BEHAVIOUR (bounce, overpenetrate, detonate) is still the stone row (`GP_MAT_STONE`: the world's surface material has not been fed to the responses yet), only the sound uses the real material. Bodies use their own material (elite armour, grunt, hunter skin ...).
**The level's gate (DREAMCAST ADAPTATION):** `impact_sound_ok`: the same sound once per 3 ticks, at most one impact sound every 2 ticks in all, none past 40 wu (each needs an AICA one-shot channel; a shotgun is 12 pellets, an assault rifle 10 shots a second; OpenCE's sound classes limit instances too).
**Particles (cheap, DEPARTURE):** the response effects are material effects (182 distinct `effe` tags on b30, 227 on b40, 33 materials per projectile); exporting them as matfx recipes would be about 200 recipes, the u8 recipe index (254) at its limit, and their particles and decals a few hundred KB: not done. `GP_EVENT_PROJECTILE_IMPACT` (emitted, until now never read) now draws, within 25 wu and at most 4 a frame: a plasma bolt a flash and 5 sparks in the bolt's own colour (`fx_plasma_impact`), a bullet fired by an actor the generic spark and dust (`fx_impact_ex`, no scorch). The player's hitscan keeps its own drawing.
Tests: `tests/gameplay_test.c impact_sounds` (the real a10 weapons.bin: a pistol round on a wall plays the stone row's sound, on dirt the dirt row's, an unknown material the stone row, a plasma bolt's impact plays its response sound, a miss plays none), `tests/fx_test.c` (the plasma impact), `tests/test_impact_fx.py` (the level.c gate and wiring). **Boot checks:** shoot a wall, a floor, a crate, an enemy: a different sound each; a plasma pistol bolt on a wall: a coloured flash and sparks and its sound; fire the shotgun and the assault rifle at a wall: no crackle or missing music (channel use); AI marines shooting at a Wraith: impacts nearby, nothing far.
