# Ghost, player-driven (VEHICLES A, piece 1): design note

Status: **design; scout solver coded 2026-10-29 (see below); first written 2026-10-22, restarted 2026-10-24 against HEAD 4f449aa (Emerald May: "restart the design of a playable Ghost").** Update 2026-10-29: the scout solver (G1) and the G2 wiring are coded (src/vehicle.c `update_alien_scout_physics` port, controls.c, level.c), host tested, not booted. The sections below are the 2026-10-24 design text. Sections 1-3 (OpenCE trace, tags, controls) stand as written; **sections 4-5 and the departures are rewritten**:
what HEAD has now, where the Ghosts are, RAM / CPU / checkpoint measured today, pieces G1-G6, open questions. The Ghost model is already inside every
b40 floor (the 2026-10-22 RAM estimate counted it twice). Later pieces (not here): player-flown Banshee (the Scorpion is coded, 9c P5b, see docs/archive/feature/VEHICLES.md). Roadmap slot: CE fidelity plan phase G, item V4 ([../CE_FIDELITY_PLAN.md](../graphics/CE_FIDELITY_PLAN.md) :67).

Caveman summary: Ghost is OpenCE `alien scout`. Hover = 2 antigrav powered mass points (3 mass points use them) + "magic" force and torque from
`update_alien_scout_physics`. Look steers, left stick drives AND strafes, jump = brake-lift, fire = ghost gun. **Halo CE Ghost has NO boost.** Do not add one.
Port already has almost everything (DCVH rows carry antigrav numbers, ghost gun in weapons.bin v6, seat, camera track, damage). Missing when written (2026-10-24): the scout
solver, `hover` state, two small level.c fixes (strafe sign + unit-length throttle, camera marker fallback). Since 2026-10-29 the solver and the `hover` state are in `src/vehicle.c` (`update_alien_scout_physics`, :635-645); the two level.c fixes are not checked here. Ghost lives on b40 (16 placed at load),
where `VEHICLES = True` is set now (campaign_maps/b40.py:15); the 2026-10-24 estimate for turning it on was about 30 KB (up to 85 KB with ship hulls) of the 176 KB b40_a has left under the 11.0 MiB tripwire.

All OpenCE paths are under `<OpenCE checkout>/source/`. Tag numbers are read with `tools/assets/halotags.py` (b40 map, and the
b30 build's `assets_build/b30/vehicles.json`, which already carries the Ghost row; the two maps hold the same `vehicles\ghost\ghost` tag values).

## Contradictions in the request (tell the lead)

1. **Boost does not exist in Halo CE.** Searched: `units/units.h` :105-119 (every unit control bit: crouch, jump, user anim 1/2, light, exact facing, action,
   equipment, look-dont-turn, force alert, reload, primary, secondary, grenade, swap; no boost bit), `game/player_control.c` (no boost input),
   `units/vehicles.c` `update_alien_scout_physics` :2105-2393 (no boost term). The only "boost" in OpenCE is `_vehicle_function_boost` (`vehicles.c` :600,
   :775-781): a reconstructor's label for an **exported object function** (the tag enum calls it "wingtip contrail new"), computed from
   `vehicle.thrust`, which only the plane (:1524) and fighter (:1019-1033) solvers write. The scout never writes it, so for the Ghost it stays 0 from
   `vehicle_reset` (:418). Boost came with Halo 2. Per AGENTS.md (no invented features) **it must not be added**; no Dreamcast reason exists for it.
2. **"Plasma cannon"**: the Ghost's weapon is `vehicles\ghost\ghost gun` firing `vehicles\ghost\ghost bolt` (plasma bolts, 5 -> 6 per second), not a
   cannon. Naming only.
3. **"Ghost exhaust, create_ghost_effect"**: `create_ghost_effect` (`vehicles.c` :1224-1294) is the antigrav ground-dust effect, spawned per
   `hover thrusters` marker. The Ghost model has **no** `hover thrusters` marker (its markers: cockpit light, driver, driver_elite, engine, fire,
   left foot, left hand elite, primary trigger, right foot, right hand elite, running lights, submerged), so `object_get_marker_by_name` returns 0 and
   OpenCE spawns **nothing** for the Ghost, although the vehi `effect` field names `vehicles\banshee\effects\antigravity particles`. The Banshee model has
   the marker (it is the fighter's effect, :2409). Nothing to port for the Ghost; the Banshee's dust stays CE fidelity V11.

## 1. OpenCE movement model

**Type.** `units/vehicles.c` :173-181 enum: 0 human tank, 1 jeep, 2 boat, 3 plane, **4 alien scout**, 5 alien fighter, 6 turret. Ghost vehi
`vehicle type` = "alien scout" (4). Physics radius -1, so `physics/physics.c` `physics_update` :2248-2256 takes the mass point solver
(`physics_compute_new` + `physics_update_new`), the same one the Warthog uses.

**Per tick, `vehicle_update` :2449.**
- :2479-2480 crouch -> vehicle flag 2. :2482-2487 vehicle flag 3 ("brake") = jump held, OR (vehi flag bit 4 AND throttle opposes speed). Ghost vehi flags
  10693 = bits 0, 2, 6, 7, 8, 11, 13: **bit 4 is clear**, so on the Ghost flag 3 is jump only.
- :2489-2497 `steering_angle = atan2(dot(up x forward, desired_facing), dot(desired_facing, forward))`: steering follows the LOOK vector.
- :2565-2617 speed / slide / turn seeks. Ghost tag: max forward 0.225, max reverse 0, accel 0.005, decel 0, turn limits 0 / 0, turn rate 0, slides 0.
  So `vehicle.speed` lives in [0, 0.225] and only feeds exported functions (the engine sound, below); `vehicle.turn` is clamped to 0 for ever, so the
  Ghost's `vehicle steering` overlay never leaves its centre frame. None of these drive the Ghost's physics.
- :2620-2631 wake: bit 0 (speed != 0) and bit 2 (driver seat power != 0) clear at-rest.
- :2658-2660 `update_alien_scout_physics(vehicle, steering_angle, ...)`, then :2669-2672 slipping effects, `update_suspension` (Ghost has no suspension
  rows), crash effects, `compute_airborne_ticks`.
- :2711-2730 vehi flag 6 (set on the Ghost): a vertical speed below `-runtime_maximum_falling_velocity` damages every rider (`maximum_distance_damage`).

**`update_alien_scout_physics` (:2105-2393), the hover model.** CONFIRMED by reading the whole body.
- :2124-2140 `antigrav = seat_power[0]`; every powered mass point gets `antigrav_fraction = antigrav` and an identity rotation (no tyre steering).
- :2142 forces only while `water_depth < 0.5 && up.k > -0.2` (not deep in water, not upside down).
- :2153-2185 **drive** (when `hover > 0`): target LOCAL velocity = `0.225 * (throttle.i, throttle.j)` (forward AND sideways; reverse uses the same 0.225,
  the tag's max reverse is not read here), x 0.8 while flag 3 (jump) is set (:2161-2162); `accel = target - local_v` (k = 0), limited to 0.005 wu/tick^2
  (`unknown300`), cut by `1 - min(on_ground_ticks * 0.05, 0.98)` while hull points touch the ground and |steering| > 45 deg (:2172-2176);
  force = accel (world) x mass x hover.
- :2187-2206 **yaw** (when `hover > 0`): desired yaw rate = `sign * sqrt(|steering| * 0.0069813174)` rad/tick, or `steering / 2` when that is smaller
  (`steering / desired < 2`); torque about up = `clamp(desired - current, +-0.0034906587) * zz_moment * hover`.
- :2208-2294 **air attitude** (when `hover < 1`): level-seeking roll / pitch torque (`-alignment - 15 * rate`, scale `(1 - up.k) * 0.0038785094`) plus stick
  control torque `throttle * clamp(weight + 1, 0.3, 2.5) * 0.0015514038` about left (pitch) and forward (roll), times `yy` / `xx` moment and `(1 - hover)`.
- :2296-2344 **jump held (flag 3)**: nose-up torque `yy * speed01 * hover * -0.005817764` about left and lift `mass * speed01 * hover * 0.004` up
  (`speed01` = forward speed / 0.225 clamped 0..1); while airborne, a push along `left x up` (the level forward) `(1 - hover) * mass * fade * 0.002`
  and up `... * 0.001`, `fade = 1 - airborne_ticks / 30`.
- :2346-2352 all magic force and torque x `antigrav` (driver seat power).
- :2354 `physics_update(..., &magic_force, &magic_torque)` (`physics.c` :2301-2320 adds them to the solver's totals).
- :2356-2388 **hover state**: `ratio` = (powered mass points whose `_point_antigraving_bit` is set) / (powered mass points); target
  `clamp(ratio * max(up.k, 0.4))`, moved by at most 0.1 a tick.
- :2390 `create_ghost_effect` (nothing on the Ghost, see above).

**Antigrav force, `physics.c` `physics_compute_new` :1007-1041.** For a powered point with flag bit 6 (`_powered_mass_point_antigrav_bit`): a ray
straight down from the point, length `radius + antigrav_height`, flags `_collision_test_for_bipeds_dead_flags` = 0xC0A0 (`physics/collisions.h` :78,
the same set as the vehicle ground test :79). On a hit: `height = length * t - radius`; `alignment = pin_fraction(up.k, k0, k1)`;
`ground_effect = height > 0 ? 1 - height / antigrav_height : 1`; force along the hit plane normal
`(ground_effect^2 * g - dot(n, v) * damp) * antigrav_fraction * strength * total_mass * alignment`; sets `_point_antigraving_bit` (bit 4).
Ground contact, ground friction, air friction and gravity of every point are the Warthog's code (already ported).

**`compute_airborne_ticks` :895-925**: a ground point resets `airborne_ticks` and counts `on_ground_ticks`; an **antigraving** point also resets
`airborne_ticks` (:917-918) but does not count as ground. (The port's copy only knows ground points.)

**Seat power, `units/units.c` :6058-6098**: seat 0 is powered while the vehicle has a driver (or is actively controlled) and is not dead; it ramps by
`1 / (powerup * 30)` (Ghost 2.0 s up) and `1 / (powerdown * 30)` (1.0 s down). So the Ghost lifts over 2 s after the driver sits and settles over 1 s
after he leaves. With no driver: antigrav 0, no magic force: the Ghost rests on its hull points like any body.

**Controls into the vehicle.** `game/player_control.c` :1093-1129 the look rates (the SEAT's yaw / pitch rate when > 0, else the player's);
:1131-1132 `throttle.i = forward_movement`, `throttle.j = strafe`; :1593-1598 throttle clamped to **unit length**. `input/input_abstraction.c`
:643-651: `strafe` is **positive to the LEFT** (D-pad left = +1, `-left_stick.x`). `units/units.c` :5562-5567 the vehicle copies the driver's
control flags (`UNIT_CONTROL_DRIVER_MASK`, `units.h` :122-128: crouch, jump, ...), `desired_facing_vector` and `throttle`.

## 2. Tags and numbers (halotags, b40; b30 build identical)

| Tag | Field | Value |
|---|---|---|
| vehi `vehicles\ghost\ghost` | type, flags | alien scout; vehicle flags 10693 (speed wakes, driver power wakes, kills riders at terminal velocity, collision damage, AI weapon cannot rotate, AI driver enable, AI can sidestep) |
| | speeds | max forward 0.225 wu/tick (6.75 wu/s), reverse 0, accel 0.005, decel 0; turn 0 / 0, turn rate 0; slide 0 |
| | flip | min / max flipping angular velocity 0.2 / 0.75 |
| | body | bounding radius 0.8; powered seat (driver) up 2.0 s, down 1.0 s; seat acceleration scale 100 |
| | AI | sideslip 6, destination radius 1.5, pathfinding radius 0.8 (V6, not this piece) |
| | sounds | suspension `impulse\impacts\warthog_suspension`, crash `impulse\impacts\jeep_hit_solid`; attachment lsnd `sound\sfx\vehicles\ghost` (loop `ghost_lp`, "hvrlp", 29,136 samples at 11,025 Hz) scaled by function B = `vehicle b in` **engine hack** (= OpenCE `_vehicle_function_speed_blend`, `vehicles.c` :762-773) |
| | lights | `ghost cockpit` (marker cockpit light), `ghost running` (running lights), scale A = `unit a in` driver seat power |
| | effect | `vehicles\banshee\effects\antigravity particles` (unused on the Ghost: no `hover thrusters` marker) |
| | HUD | new hud interface `ui\hud\ghost` (not drawn: the port has no vehicle HUDs, [docs/archive/feature/HUD.md](HUD.md) :264) |
| | camera | vehicle FOV 70 deg; seat block below |
| seats | `G-driver` | flags 28 = driver + gunner + third-person camera; marker `driver`; yaw rate 80 deg/s, pitch rate 0 (the player's); pitch range -30..+30 deg, autolevel -5 deg; camera marker `driver camera`; track `camera\warthog_driver_loose`; hud text 13 |
| | `G-driver elite` | same flags; marker `driver_elite`; not enterable by the Chief (his antr has no such seat: exporter marks bit 31) |
| phys `vehicles\ghost\ghost` | body | mass 2000, COM (0.362, 0, 0.108), radius -1, xx / yy / zz 189.4 / 301.6 / 423.6, ground friction 0.2, depth 0.15, damp 0.05, k1 / k0 0.707 / 0.5, air friction 0.0025, water depth 0.25, density 3 |
| | mass points (5, 400 each) | hull back seat (-0.25, 0, 0.08) r 0.22, powered 1, node 4; hull mid (0.2, 0, 0.2) r 0.30; wing right (0.62, -0.4, 0.06) r 0.23, powered 0; hull front (0.62, 0, 0.14) r 0.32; wing left (0.62, 0.4, 0.06) r 0.23, powered 0 |
| | powered (2) | front antigrav, back antigrav: flags 64 (antigrav ONLY, no ground friction drive), strength 1.5, height 0.75, damp 0.02, k1 0.5, k0 0.2588, offset 0 |
| weap `vehicles\ghost\ghost gun` | trigger | 5 -> 6 rounds/s (accel 1 s, decel 0.25 s), error 0.5..3 deg, flags 4128 (projectiles use weapon origin, identical error), firing effect `ghost gun fire beam`, firing damage `vehicles\ghost\trigger` |
| | magazine | 50 loaded, 300 total / reserve, reload 2.0 s, chamber 0.3 s |
| | aim (antr `stand` / `fixed`) | yaw 0 frames (fixed ahead), pitch down 45 deg, up 20 deg |
| proj `vehicles\ghost\ghost bolt` | | initial / final velocity 1.667 / 0.833 wu/tick, range 50, gravity 0, impact damage `vehicles\ghost\ghost bolt`, plasma rifle impact effects |
| antr `vehicles\ghost\ghost` | | 4 clips: `stand fixed aim-still`, `stand fixed c ghost gun fire-1`, `suspension`, `vehicle steering` (+-30 deg, 1 frame each side) |
| mode `vehicles\ghost\ghost` | | LOD cutoffs 0 / 20 / 50 / 100 / 200 px; low 236-240 tris (near = far), 520 tris all tiers; **no `driver camera` and no `hover thrusters` marker** |
| coll | | body vitality 160, hull material 7, 6 pathfinding spheres; rider damage fraction 0 |

Derived (hand math, the host tests below must confirm): hovering level with full power, the 3 antigrav points carry `M g`: about 0.30 M g on the back point
and 0.35 M g on each wing (torque balance about the COM), ground effect 0.44 / 0.48, so the point bottoms float about 0.39-0.42 wu over flat ground
(nose a little down). Top speed with air friction: `0.225 / 1.0025` = 0.2244 wu/tick (6.73 wu/s), 0.18 with jump held; about 50 ticks to top speed.

## 3. Controls OpenCE gives the Ghost (evidence only)

| Input | OpenCE effect |
|---|---|
| Look (right stick) | turns the player's facing at the seat yaw rate 80 deg/s (pitch at the player's own rate, clamped -30..+30 deg, autolevel -5 deg); the Ghost **yaws toward the facing** even standing still (:2187-2206) |
| Move forward / back | `throttle.i`: target speed 0.225 forward or back |
| Strafe | `throttle.j` (left positive): the Ghost **slides sideways** at up to 0.225 |
| Move + strafe | clamped to unit length (diagonal 0.225, not 0.318) |
| Jump (held) | flag 3: speed cap x 0.8, nose up, lift proportional to forward speed; airborne forward / up push fading over 1 s |
| Crouch | passed to the vehicle (flag 2), not read by the scout solver |
| Fire | the driver seat has the gunner flag (`units.c` :8348-8395 `unit_update_driver_and_gunner`), so the driver fires the ghost gun |
| Grenade | secondary trigger: the ghost gun has one trigger, nothing |
| Action | exit (the Warthog's path) |

## 4. What exists in the port: HEAD 4f449aa (2026-10-24), the 2026-10-22 version of this section is replaced

**Unchanged since e0c689c, checked today (so all of G1 / G2 below is still open):**
- `src/vehicle.c:62` `vehicle_type_simulated` = vehicle type 1 only. No `hover_level`, no antigrav force, no scout magic; `make_drive` still gives any
  2-powered-point type the jeep drive. Seat-power ramp, brake flag, steering angle, speed seeks, wake rule, upend, coast-down: generic, right for the Ghost.
- `src/controls.c:440` `strafe = ACT_STRAFE_RIGHT - ACT_STRAFE_LEFT` (opposite of OpenCE) and `src/level.c:16315-16316` clamps `throttle_i` / `throttle_j`
  per component (OpenCE: unit length). Invisible on the Warthog (slide 0), wrong for the Ghost.
- `src/level.c:5506` `vehicle_markers_setup`: a seat naming a camera marker the model lacks keeps `ok = 0`; `vehicle_camera_command` (`vehicle.c:1396`) then
  uses the COM. OpenCE uses node 0 (`objects.c` :1979-1993, `units.c` :7406-7419). The Ghost names `driver camera`, its model has none.
- Data: DCVH v2 already carries the whole Ghost row (b30 `vehicles.json`: type 4, 5 points, 2 powered rows, 2 seats, G-driver enterable, G-driver elite not,
  model 190,304 B, low tier 240 tris near = far). **No format change.** Weapon: weapons.bin v6 has `ghost gun` on every map whose palette has it.
- The Warthog identity pins in `tests/test_vehicle_ghost.py` (strict `4a5c40c0`, fast `e718b119`) were run today on HEAD's `vehicle.c`: **both pass**. The
  32 changed lines in `vehicle.c` since e0c689c (below) are not in the jeep path.

**Changed or new since e0c689c (227 commits; the ones that touch the Ghost):**
- **Caps (CE fidelity G0).** `VEHICLE_MAX` 10 -> **36**, `SAVE_MAX_VEHICLES` 36, `VEHICLES_T_MAX_BYTES` 12,288. Measured today (host build of `vehicle.h`):
  `vehicle_t` 300 B, `vehicles_t` **11,500 B**, so **788 B** are left under the compile-time assert (`vehicle.h:271`). `hover_level` (4 B x 36) takes 144 B:
  644 B left. Another new field in that struct costs the next piece the same way: keep every new per-vehicle field `uint8_t` / `int16_t` where it can.
  The struct is copied whole into the checkpoint: live + checkpoint = 23 KB, paid on every map already, not a Ghost cost.
- **Save.** `savegame.c:219` `save_pack` drops vehicle rows nobody rides first, so 16 parked b40 Ghosts do not eat VMU blocks. Hover / seat power / angular
  velocity are not saved (design departure D4 stays).
- **Ships are solid (VEHICLES B, 1f871bc / c07926b).** `vehicle_runs_over` (`vehicle.c:66`) = simulated or a non-old fighter: the Ghost is **run-over capable
  the moment it is simulated** (VEHICLES B gave the Banshee that rule; `vehcoll.c` is its hull data). This is CE behaviour (V2) and comes free; it is a boot check, not code.
- **`vehsound.c` (+93 lines), `vehcoll.c` (new, 159 lines), `vehweapon.c`.** I did NOT re-read them for this note. G3 / G4 start by reading `vehsound.c`
  for the simulated-type feed (seat power, speed blend `engine hack`, airborne ticks) and checking the Ghost loop (`ghost_lp`) needs nothing new.
- **The seated Chief is `player_body` (2026-10-24, the a30 Warthog bug).** `sync_vehicle_placements` draws the seated Chief from it and `vehicle_seats_setup` reads the seat clips from
  its graph (the `DCVS` kind 1 rows); without the body no Chief sits in the seat. So the Ghost's driver needs (1) the body loaded on every Ghost map (`src/ram_policy.h`: a vehicle map reserves only the
  render buffers) and (2) a `G-driver` row (enter / exit / idle clips) in that map's cyborg `DCVS`: the a30 rows are the Warthog / Banshee / Pelican / lifepod ones; G5 step 0 checks the b40 bake.
- **Vehicle shadows (`level.c:3777-3786`, `shadow_is_vehicle`).** A feathered box on the vehicle's own x / y axes straight down, in every mode but OFF,
  never a volume. A hovering Ghost (point bottoms about 0.4 wu up) gets the box 0.4 wu under it; it tilts with the body. No code needed; a boot look.
- **b40 / b30 maps.** `b40.py` still `VEHICLES = False` (also c10, c20, c40, d20); b30 `VEHICLES = True`, `SIMULATED_VEHICLES = ("warthog", "pelican",
  "c_dropship")`; d40 `("warthog",)`. The b30 / b40 dropships and Pelican carry **`cargo_ghost01..03` seats** (b30 `vehicles.json` model seats 27-29): a Ghost
  can be a dropship's cargo (rider kind 3, `vehicle.parent` set, no physics while carried). New work item for G5 (below).

### Where Ghosts are (halotags + `assets_build/*/placements.json`, model tag match, today)

| Map / BSP | At load | Script-created (`not_automatic`) | VEHICLES |
|---|---:|---:|---|
| b40_a | 5 (3 + 2 shared with b40_b) | 5 | False |
| b40_b | 10 (8 + the 2 shared) | 2 | False |
| b40_c | 3 | 0 | False |
| b30a | 0 | 4 | True (Ghost skipped: not simulated) |
| c40_b / c40_a | 1 / 0 | 3 / 2 | False |
| d20 | palette only | 0 | False |
| a30, a50, c10, c20, d40 | 0 | 0 | |

b40 total: **16 at load** (3 + 2 + 8 + 3), 7 script-created. b40_a holds 10 Ghosts placed in all (the G0 census: 35 vehicles in b40_a, 10 of them Ghosts).
Some of the script-created Ghosts are probably dropship cargo (one is named `crev_ent_ghost_a`); which scripts create them is not traced yet (G5 step 1).

### RAM, CPU, checkpoint: measured / estimated today

- **The Ghost model is already in the floor.** `campaign_floor.py` takes the models from each BSP's `.pl` and `build_a10.placement_models` returns the Ghost's
  tag for b40_a, b40_b, b40_c and b30a (checked today): its 190,304 B are already inside the numbers below. The 2026-10-22 estimate ("0.22 MiB for
  model + data") double counted it. What enabling a map adds is `vehicles.bin`, the seat rows, code and (if built) the ship hulls.

| BSP (campaign_floor.py, built files, today) | floor | headroom to 11.0 MiB | Ghosts at load |
|---|---:|---:|---:|
| b40_a | 10.83 MiB | **175,972 B** | 5 |
| b40_b | 10.12 | 922,112 B | 10 |
| b40_c | 9.41 | 1,663,530 B | 3 |
| b30a | 10.37 | 657,294 B | 0 (4 scripted) |
| c40_b | 10.97 | **29,376 B** | 1 |

- **Cost of `VEHICLES = True` on b40 (estimate, nothing built):** `vehicles.bin` about 24-28 KB (d40, 11 types, is 28,156 B; a30 16,212; b30 17,096) +
  DCVS rows < 1 KB + `vehicle.c` code about 3 KB + `hover_level` 144 B (checkpoint copy included: 288 B) = **about 30 KB**; plus `vehcoll.pak` + `vehfeat.pak` if the b40
  build emits ship hulls (a30 53,408 B counted, d40 37,584 B: `campaign_floor.vehicle_collision_bytes` counts them as an upper bound) = **up to about 85 KB**.
  b40_a keeps 90-145 KB: **it fits, with a thin margin on the hull side. c40_b (29,376 B headroom) and d20_hangar (64,348 B) do not keep the 64 KB margin: they take the per-map degrade ladder, [../RAM_DEGRADE_LADDER.md](../campaign/RAM_DEGRADE_LADDER.md) (2026-10-24 ruling: the vehicles stay, our additions shed).** Estimates there: enable about 60 KB c40_b, 53 KB d20_hangar, 77 KB b40_a (every vehicle of the map, hulls included).
  Models of types that are neither simulated, kinematic nor fixed are not loaded (`level.c:5530`), so a Ghost-only enable loads no more models than the floor
  already assumes. Sound RAM: the Ghost loop about 15 KB ADPCM in the BSP's vehicle block (not measured today). VRAM: Ghost textures 46,424 B.
- **Per-frame CPU.** Ghost = 5 mass points: 5 ground rays (one per point, shared with the antigrav ray, D1) + at most 5 sweep rays = **at most 10 traces a
  tick** per awake Ghost (the host spec asserts it; the Warthog's measured peak is 30, `VEHICLE_TICK_TRACES` 34). `VEHICLE_MAX_AWAKE` 2 and
  `VEHICLE_MAX_STEPS` 4 ticks a frame give a worst case of **20 traces a tick, 80 a frame** with two awake Ghosts under a slow frame: a third of the Warthog's
  load. `scout_magic` adds about 150 float ops and one `shz_sqrtf` a tick. Sixteen parked Ghosts are `at_rest`: no physics (an unpowered Ghost rests on
  its hull, spec `test_rest_unpowered`). The new cost is **drawing**: today the b40 vehicles are not drawn at all; with `VEHICLES = True` each visible Ghost is
  240 tris (Performance / Balanced near = far) plus a shadow box. Not measurable on the host: a boot row (G6).
- **Checkpoint.** `vehicles_t` 11,500 B -> 11,644 B with `hover_level`, under the 12,288 B cap. Nothing else.

## 5. Plan: six pieces, each separately testable, each its own patch

The test-first spec already exists and is the definition of G1 (`tests/test_vehicle_ghost.py`, `vehicle_ghost_test.c`, `vehicle_warthog_hash.c`, in the tree,
untracked, not edited). It pins this API, so the code follows it, not the other way round: `vehicle_type_simulated` true for the Ghost row;
`vehicle_t.hover_level`; `make_drive` giving `d.n == 0` and `d.antigrav == seat_power[0]` for a scout; `static noinline int antigrav_force(...)`;
`static noinline void scout_magic(t, ph, &v, &force, &torque)` (`shz_vec3_t` outputs `.x/.y/.z`); `scout_hover(&v, powered_points, antigraving_points)`;
`static inline shz_vec2_t scout_normalize2d(...)`; the source citations `update_alien_scout_physics`, `physics_compute_new :1007-1041`, `:2356-2388`, `:917-918`,
`units.c :6058-6098`, `DEPARTURE D1`, `DEPARTURE D2` in `vehicle.c`; no double literals in the scout code (`-m4-single`).
Numbers it pins: seat power 1.0 in 59-61 ticks; falls to 0 in 29-31 ticks; hover level 1; antigrav sum = M g within 1%; point bottoms 0.35-0.45 wu; pitch < 5 deg;
top speed 0.2244 +- 0.002, jump held 0.180 +- 0.004, strafe +1 slides along +left, unit diagonal 0.2244, reverse same speed; yaw rate < 0.1047 rad/tick,
settles, overshoot < 2 deg; hull contact + |steering| > 45 deg halves the drive; upside down and unpowered: no magic; air levelling; <= 10 traces; soak, no NaN.

| Piece | Files | Tests | RAM / CPU | Risks | Rulings needed |
|---|---|---|---|---|---|
| **G1 solver on the host** | `src/vehicle.c` (simulated rule type 1 or 4, `hover_level`, `make_drive`, `antigrav_force`, `scout_magic`, `scout_hover`, airborne rule :917-918, seat power down when dead), `src/vehicle.h` (field) | the three untracked spec files as they are; the whole jeep suite unchanged; **SH4 compile of `vehicle.c`** (`-O2 -ffast-math`) | +144 B live + 144 B checkpoint; <= 10 traces | sh-elf gcc 14 reload ICE when the point loop grows (hence the own `noinline` functions); the Warthog pins already pass at HEAD, G1 must keep them; `hover_level` must stay out of every ground-vehicle path | none |
| **G2 level wiring and controls** | `src/controls.c` (strafe sign), `src/level.c` `vehicle_seated_input` (unit-length throttle), `vehicle_markers_setup` (node 0 camera fallback), `docs/CONTROLS.md` | new `tests/controls_test.c` rows (sign, unit clamp), `tests/vehicle_test.c test_camera` (named-but-missing marker uses node 0); `test_chasecam` pins stay | none | the strafe sign flips for the Warthog too; its slide is 0, so no change, and the Warthog hash test has no strafe input; a driven hog tag check in G2 | **the Ghost's button map** (open question 2) |
| **G3 camera and sound** | read `vehsound.c`; `level.c` camera if the node-0 fallback is not enough; `vehicle_camera_command` look at the seat track `warthog_driver_loose` and FOV 70 | host camera tests as above + `tests/vehsound_test.c` Ghost feed (speed blend, seat power, hover) | none | the camera sits at node 0 (a model origin, not a seat): the chase may clip the hull on tilt; only a boot shows | whether the Ghost keeps the loose chase only (OpenCE) |
| **G4 weapon** | `level.c vehicle_guns_frame` path; WEAPON_AUDIT note | `tests/vehweapon_test.c` ghost rows already exist; add a drive-seat fire row; reload number check | none | WEAPON_AUDIT says the ghost gun reloads "instant"; the tag says 2.0 s, 50 per magazine, 300 total: the weapons owner must settle which is right before G6 | reload ruling |
| **G5 enable (b40 first, then c40 / d20 by the same piece)** | `tools/assets/campaign_maps/b40.py` (`VEHICLES = True`, `SIMULATED_VEHICLES = ("ghost",)`, `SEAT_LABELS["ghost"] = ("G-driver", "G-driver elite")`), `build_map.py` b40 restage, `docs/archive/feature/VEHICLES.md` "Ghost (V4)" section, `docs/archive/campaign/BOOT_CHECKLIST_dev108.md` b40 rows, ROADMAP | `tests/test_campaign_b40.py` (D40Warthog style: Ghost ops real, every other vehicle op skipped and logged, `vehicles.bin` row matches the tag numbers); `tests/test_anims_alpha_maps.py B40` floor < 11.0 MiB; `campaign_floor.py b40` before / after | about 30 KB, up to 85 KB with hulls; b40_a headroom 175,972 B | **steps: (0) measure `vehicles.bin` and the hulls for the map in a scratch export, add `tools/assets/ram_ladder.json`, `tests/test_ram_ladder.py` and the margin check in `campaign_floor.py` ([../RAM_DEGRADE_LADDER.md](../campaign/RAM_DEGRADE_LADDER.md) section 4), (1) trace which scripts create the 7 scripted Ghosts, which come as dropship cargo, and what `ai_go_to_vehicle` / `vehicle_load_magic` do to them**, (2) check whether turrets (`fixed` type) need listing in `SIMULATED_VEHICLES` to be created (a50 lists "c gun turret"); leaving them out costs 0 RAM and is a recorded gap, (3) water near the b40 Ghost spawns (D2); a Ghost rider in a dropship's cargo seat uses the kinematic path: it must not be woken as a simulated body while `parent` is set | the scope of the enable (open question 1); turrets in or out |
| **G6 boot checks** | `docs/archive/campaign/BOOT_CHECKLIST_dev108.md` | the user, on `out/halo-dce-dev.cdi` only | VERBOSE `PEAK RAM`, `VEHICLE` rows, frame time with 16 parked + 1 driven Ghost | handling feel; run-over behaviour; camera clipping; a Continue inside a Ghost re-powers it over 2 s (D4); `vehsound` loop; shadow box height | her verdict on feel |

**Order and why.** G1 first: only the host, no map changes, the spec is written, the Warthog pins guard it. G2 next (small, needs no map). G3 / G4 are reads and
tests with little code. G5 is the first piece that changes a shipped map and the only one that costs RAM. G6 only after her dev image boots.
**Nothing in G1-G4 changes the image a tester sees** (the Ghost stays unsimulated on every map until G5). That gives a clean cut: G1-G4 can be committed while
G5 waits for her rulings.

### Host vs boot

- Host: the whole solver and its numbers, the controls mapping, the camera fallback, data and compile checks, the RAM floor, the trace count.
- Boot only (the user): handling feel on b40 terrain, chase camera through the Ghost, enter / exit clips for `G-driver`, the gun from the driver seat, engine loop
  pitch, frame time with 16 parked Ghosts and one driven, VRAM, `PEAK RAM`. Dev image only (`out/halo-dce-dev.cdi`).

## Departures (Dreamcast reason, smallest adaptation, what stays different)

- **D1. One ray per mass point for ground AND antigrav.** CPU (vehicle traces are budgeted, D13) and the port has no feature query (adaptation 3). Same
  vertical line and the same 0xC0A0 flags as OpenCE's antigrav ray; the ray is extended to `radius + antigrav_height`. Difference: none for antigrav when
  the point is above the surface; the ground contact keeps adaptation 3's limits.
- **D2. No water.** Adaptation 5 (no water depth or forces in the port). The scout's `water_depth < 0.5` test always passes: over water the Ghost keeps its
  drive if its antigrav ray reaches the bed (0.97 wu), and in deeper water it sinks with no drag or buoyancy. Whether b40 has Ghost-reachable water is NOT checked
  (G5 step 3).
- **D3. One sweep pass, 2 awake vehicles, 60 wu radius** (adaptations 4, 6, D13): unchanged, they already apply to every simulated vehicle.
- **D4. VMU save keeps no seat power / hover / angular velocity** (as for the Warthog today): a Continue in the Ghost re-powers it over 2 s. The RAM checkpoint
  keeps everything (`vehicles_t` is copied whole).
- **D5 (revised 2026-10-24, Emerald May: "We need 1:1 gameplay, so if the space is tight, downsample the upsampled things we added").** No map keeps its vehicles off for RAM. A BSP whose
  headroom is under the enable cost + 64 KB (c40_b, d20_hangar) sheds port additions by data, in the ladder's order (first the body graph trim L0, no visible loss, about 0.5 MB; then shadow proxy rows, character tier cap, object
  light grid; audio steps free disc / ring margin only; **the Chief's body is the seated driver and never a step on a vehicle map**, correction 2026-10-24), see [../RAM_DEGRADE_LADDER.md](../campaign/RAM_DEGRADE_LADDER.md). Gameplay is not touched; the departures are the shed additions, stated per map.
- Not departures, gaps recorded: vehicle HUD `ui\hud\ghost`, wrecks (V2: a dead Ghost sits and powers down), AI Ghost drivers (V6), rider falling damage (vehi flag 6,
  every vehicle), the `create_ghost_effect` dust (OpenCE spawns nothing for the Ghost).

## Open questions for Emerald May (the ones only she can settle)

1. **Scope of the b40 enable.** Ghost only (about 30 KB, fits), or the whole b40 palette in one step (Warthog, Scorpion, Wraith, Banshee, turrets)? The other
   classes are pieces V5-V8; I recommend Ghost only, and turrets only if she wants the 14 b40_a turrets live.
2. **Ghost buttons.** OpenCE: right stick looks and steers, left stick drives and strafes, jump = brake / lift, fire = ghost gun. Keep exactly that on the
   Dreamcast pad, with the L / B chord layout she already has? (No boost: Halo CE has none.)
3. **Dead Ghost.** No wreck code yet (V2): it sits there. Is that acceptable until V2, or should the Ghost wait?
4. **Save.** A Continue inside a Ghost re-powers it over 2 seconds (D4). Acceptable?
5. **Run-over.** Once simulated, the Ghost hurts and kills bipeds under it as in CE. OK, or hold it back until boot-tested?
6. **Gun reload.** The tag says 2.0 s and 300 rounds; the old audit says "instant". Which does she want to test first (the tag is the OpenCE answer)?
7. **c40 / d20: answered 2026-10-24** (ruling above): Ghosts and every vehicle on, tight maps shed our additions. Her remaining choices are in docs/archive/campaign/RAM_DEGRADE_LADDER.md "Open questions" (death body or light grid first, the 64 KB margin, tier cap).

## Could not verify

- Halo CE handling by feel (only code and tag numbers here); the hover height and turn numbers above are hand math until the host test prints them.
- `vehsound.c` changes since e0c689c and the `vehweapon.c` Ghost path (not re-read for this note).
- Whether the b40 build emits `vehcoll.pak` / `vehfeat.pak` when only the Ghost is simulated (the 85 KB end of the range assumes it does).
- Which scripts create the b30 / b40 / c40 scripted Ghosts and how the dropship cargo path behaves for a simulated type.
- Turret creation rule on b40 (a50 lists "c gun turret"; whether an unlisted fixed type is created is not checked).
- Water on b40 near Ghost placements; the c gun turret's RAM on b40 (not measured).
- Whether the cyborg antr's `G-driver` exit clip exists (the exporter checked enter; `unit_try_and_exit_seat` needs exit, `units.c`); check in G5's anims report.
- No emulator or console run of anything; the host spec was only read, not run (the Ghost rules are not coded); the Warthog pins were run today and pass.
