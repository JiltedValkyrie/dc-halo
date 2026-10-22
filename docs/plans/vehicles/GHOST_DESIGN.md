# Ghost, player-driven (VEHICLES A, piece 1): design note

Status: **design only, 2026-10-22. No code written, nothing built, nothing booted.** Later pieces (not here): Scorpion (driver + gunner, treads),
player-flown Banshee. Roadmap slot: CE fidelity plan phase G, item V4 ([../CE_FIDELITY_PLAN.md](../CE_FIDELITY_PLAN.md) :67).

Caveman summary: Ghost is OpenCE `alien scout`. Hover = 2 antigrav powered mass points (3 mass points use them) + "magic" force and torque from
`update_alien_scout_physics`. Look steers, left stick drives AND strafes, jump = brake-lift, fire = ghost gun. **Halo CE Ghost has NO boost.** Do not add one.
Port already has almost everything (DCVH rows carry antigrav numbers, ghost gun in weapons.bin v6, seat, camera track, damage). Missing: the scout
solver, `hover` state, two small level.c fixes (strafe sign + unit-length throttle, camera marker fallback). Ghost lives on b40 (16 placed at load),
which still has `VEHICLES = False`: turning b40 on is the real cost (RAM: b40_a has about 0.26 MiB to the 11.0 MiB tripwire).

All OpenCE paths are under `D:/Workspace-Claude/game-decomps/xbox/OpenCE/source/`. Tag numbers are read with `tools/assets/halotags.py` (b40 map, and the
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
| | HUD | new hud interface `ui\hud\ghost` (not drawn: the port has no vehicle HUDs, [HUD.md](../../HUD.md) :264) |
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

## 4. What exists in the port

- **Solver** (`src/vehicle.c`): `vehicle_type_simulated` (:62) is type 1 (jeep) only. `make_drive`, `point_forces`, `compute_forces`, `physics_step`
  (:551), `vehicle_tick` (:667) are the Warthog's; the seat-power ramp, brake flag, steering angle, seeks, wake rule, upend, coast-down are generic and
  already right for the Ghost. `point_forces` reads `dcvh_powered_t.flags & 1` (ground drive) only; **antigrav (bit 6) is not computed**. No `hover`
  field in `vehicle_t`; `physics_step` adds no magic force ("no magic force for the jeep"). `make_drive` gives ANY type with 2 powered points the jeep's
  drive (harmless for the Ghost because its powered flags lack bit 0, but wrong in principle).
- **Data** (`tools/assets/export_vehicles.py`, DCVH v2): the Ghost row is complete already (b30 `vehicles.json`: type 4, 5 points, 2 powered rows with all
  antigrav fields, 2 seats, physics with inertia and inverse, body 160, hull spheres, lod cutoffs). **No format change is needed.**
- **Maps**: b30 `vehicles.bin` carries the Ghost (palette 6, 4 placements, all `not placed`, no script creates them; `SIMULATED_VEHICLES` excludes it;
  `level.c` :4902 skips loading its model because it is neither simulated, kinematic nor fixed). Census (halotags, this note): **b40 23 Ghost placements,
  16 placed at load**; c40 6 (1 at load); b30 4 (0); d20 palette only (0); a30, a50, c10, c20, d40 none. b40, c40, d20 have `VEHICLES = False`
  (no `vehicles.bin`; vehicle ops skipped and logged). d40 just showed the rollout pattern (commit 6248b50: `VEHICLES = True`, `SIMULATED_VEHICLES = ("warthog",)`).
- **Seats / enter / exit / camera**: generic (`vehicle_find_seat`, `vehicle_enter` sets driver AND gunner for a seat with both flags, `vehicle_exit_*`,
  chase camera with the seat track). The exporter reports `G-driver` enterable (the Chief's antr has its enter clip). Camera: `vehicle_camera_command`
  uses the COM when the seat's camera marker did not resolve; the Ghost names `driver camera`, which the model does not have. OpenCE then uses
  **node 0** (`objects/objects.c` :1979-1993 `object_get_marker_by_name`: no marker -> the object's node 0 matrix; `units.c` :7406-7419 `unit_get_camera_position`). Small fidelity fix.
- **Input** (`src/level.c` `vehicle_seated_input`, `src/controls.c` `controls_vehicle_map` :362): `strafe = right - left` is passed as `throttle_j`:
  **the opposite sign of OpenCE**, and throttle is clamped per component, not to unit length. Invisible on the Warthog (its slide is 0); the Ghost would
  strafe the wrong way and go 41% faster on diagonals. Fix both.
- **Weapon**: weapons.bin v6 carries `ghost gun` on every map whose palette has it (WEAPON_AUDIT "Vehicle weapons"; `tests/vehweapon_test.c` "ghost
  reload" on the b40 bin). The seated player in a gunner-flag seat fires through `level.c vehicle_guns_frame`. Nothing to add.
- **Sound** (`src/vehsound.c`): `engine hack` (speed blend), driver seat power, hover, thrust are evaluated; a simulated type feeds seat power, speed and
  airborne ticks (:199-205). The Ghost loop needs nothing new once it is simulated.
- **Damage** (phase F): body 160, hull spheres, hits: done. **Wrecks** (V2): not done. **Run-over / un-flip** (V2): gated on `vehicle_type_simulated`,
  so the Ghost gets them for free once simulated. **AI Ghost drivers** (V6, `ai_vehicle_encounter`, `ai_go_to_vehicle` for ground vehicles): not done.
- **Not ported for any vehicle**: rider falling damage (vehi flag 6, `vehicles.c` :2711-2730), water forces (adaptation 5), vehicle HUDs.

## 5. Plan (smallest steps; each host tested before the next)

**G1. Scout solver in `src/vehicle.c` (no format change).**
- `vehicle_type_simulated`: type 1 or 4 (radius <= 0, points > 0).
- `vehicle_t`: `float hover_level` (OpenCE `vehicle.hover`; named apart from `VEH_F_HOVER`, which is OpenCE flag 1). Zeroed by create (`vehicle_reset`).
- `make_drive`: the jeep path only for type 1; type 4 gives no tyre drive, identity rotation, and `antigrav_fraction = seat_power[0]` for every powered point.
- Antigrav in the point loop, in its **own `noinline` function** (sh-elf gcc 14 hit a reload ICE when the point loop grew; see the comment on
  `point_forces`): for a powered point with flag 64, reuse the point's single ground ray, extended to reach `radius + antigrav_height` below the point
  (departure D1). Hit below the point -> OpenCE's force along the hit normal and the antigraving bit. A wall or steep hit still counts for antigrav
  (OpenCE takes any plane); ground contact keeps today's rule.
- `scout_magic(...)`: :2142-2352 line for line (drive, yaw, air attitude, jump), all with SH4ZAM (`shz_vec3_*`, `shz_mat3x3_*`, `shz_sqrtf`, `shz_clampf`).
  `water_depth` is 0 (D2). Added to the solver's totals in `physics_step` before the integration.
- After the step: the hover update (:2356-2388) and the airborne rule with antigraving points (:917-918).
- Seat power: power down also when the vehicle is dead (`units.c` :6079, `VEH_F_DEAD`), for every type.
- Trace cost: 5 ground rays + at most 5 sweep rays = 10 a tick (the Warthog's measured 30; `VEHICLE_TICK_TRACES` 34 unchanged).

**G2. Two small level / controls fixes (`src/controls.c`, `src/level.c` vehicle area, no new state).**
- `controls_vehicle_map`: strafe in OpenCE's sign (left positive); `vehicle_seated_input`: throttle clamped to unit length (`player_control.c` :1593-1598).
- `vehicle_markers_setup`: a seat that NAMES a camera marker the model lacks gets node 0's bind matrix (OpenCE fallback), not "no marker".
- `docs/CONTROLS.md` vehicle table: a Ghost column (strafe slides, jump lifts, fire shoots); the Warthog rows unchanged.

**G3. Turn b40 on (`tools/assets/campaign_maps/b40.py`), the d40 pattern.** `VEHICLES = True`, `SIMULATED_VEHICLES = ("ghost",)` (add `"warthog"` only if the
lead wants b40's two hogs in the same step), `SEAT_LABELS["ghost"] = ("G-driver", "G-driver elite")`. Every other class stays skipped and logged.
**Open decision for the lead:** with `VEHICLES = True` the armed covenant turrets (fixed type, a50 J2b rule) are created and loaded too. That is OpenCE
behaviour but costs RAM on b40_a (25 turret placements on b40) and is not this piece. Either accept and measure, or keep them out for now with a module
list (a new knob, small, a recorded temporary gap).

**G4. Docs**: `docs/VEHICLES.md` new section "Ghost (V4)" with this trace and the departures; `docs/BOOT_CHECKLIST.md` b40 rows; ROADMAP M10-11 line.
README video settings are untouched (no video option changes).

**Host tests to add.**
- `tests/vehicle_test.c` (or a new `tests/vehicle_ghost_test.c`) on the **already built** `assets_build/b30/vehicles.bin` (Ghost = type 6), flat world and
  the existing slope / wall worlds:
  unpowered Ghost reaches rest on its hull (at least 3 ground points, else it would simulate for ever); driver enters: seat power 60 ticks to 1, hover
  level rises to 1, antigrav sum = M g within 1%, point bottoms 0.35-0.45 wu over the floor, pitch under 5 deg; throttle 1: 0.2244 +- 0.002 wu/tick, jump
  held: 0.180; strafe +1 (left): moves along +left; diagonal capped at 0.225; facing 90 deg left: yaw rate capped near 0.105 rad/tick, settles without
  oscillation (record the ticks); turn in place with hull contact: acceleration cut; upside down (up.z < -0.2): no magic force; dropped from 3 wu: air
  attitude levels it; driver leaves: settles within 30 ticks + coast-down; traces per tick <= 10; random input soak (as `test_random_input`): no NaN.
  The jeep tests must stay bit-identical (the Warthog path does not change).
- `tests/controls_test.c`: strafe sign and unit-length clamp of the seated mapping.
- `tests/vehicle_test.c test_camera`: a named but missing camera marker uses node 0.
- Python: `tests/test_campaign_b40.py` (the D40Warthog style): b40 compiles with the Ghost ops real and every other vehicle op skipped and logged;
  `vehicles.bin` loads, Ghost row matches the tag numbers above; `tests/test_anims_alpha_maps.py B40` floor stays under 11.0 MiB.
- SH4 compile of `vehicle.c` (`-O2 -ffast-math`): the ICE risk is real, compile before the dev image.

**RAM.** Main RAM on a BSP that holds a Ghost: model 190,304 B (all Halo tiers resident) + graph 916 B + `vehicles.bin` about 25-30 KB (d40, 11 types: 28,156 B)
+ DCVS seat rows (hundreds of bytes) + code about 3 KB + `vehicle_t.hover_level` 36 x 4 B x 2 (live + checkpoint) = 288 B: **about 0.22 MiB**.
VRAM: Ghost textures 46,424 B. Sound RAM: the loop, about 15 KB ADPCM in the BSP's vehicle block. `python tools/assets/campaign_floor.py b30 b40`
today (2026-10-22, built files): b30a 10.24, b30b 8.09, **b40_a 10.74**, b40_b 10.03, b40_c 9.26 MiB, the rest under 8.2. The tripwire is 11.0 MiB
(`tests/test_anims_alpha_maps.py` `FLOOR_CEILING`), so b40_a keeps about 0.04 MiB after the Ghost: **tight**. Turrets on top would very likely break it.
After G3's build run `python tools/assets/campaign_floor.py b40` again (it reads `assets_build/b40`) and compare; the true peak is VERBOSE `PEAK RAM`
on the console (the 576 KiB `AMOVE_RAM_RESERVE` of PERF_NOTES K2-C3 is the runtime margin, not part of the floor).

**Host vs boot.** Host: the whole solver, numbers, controls mapping, camera fallback, compile and data checks, RAM floor. Boot only (the user): handling
feel on b40 terrain, chase camera through the Ghost, enter / exit clips (G-driver), gun from the driver seat, engine loop pitch, frame time with 16 parked
Ghosts (at rest: no physics) and one driven, VRAM, `PEAK RAM`. Dev image only (`out/halo-dce-dev.cdi`).

## Departures (Dreamcast reason, smallest adaptation, what stays different)

- **D1. One ray per mass point for ground AND antigrav.** CPU (vehicle traces are budgeted, D13) and the port has no feature query (adaptation 3). Same
  vertical line and the same 0xC0A0 flags as OpenCE's antigrav ray; the ray is extended to `radius + antigrav_height`. Difference: none for antigrav when
  the point is above the surface; the ground contact keeps adaptation 3's limits.
- **D2. No water.** Adaptation 5 (no water depth or forces in the port). The scout's `water_depth < 0.5` test always passes: over water the Ghost keeps
  its drive if its antigrav ray reaches the bed (0.97 wu), and in deeper water it sinks with no drag or buoyancy. Whether b40 has Ghost-reachable water
  is NOT checked.
- **D3. One sweep pass, 2 awake vehicles, 60 wu radius** (adaptations 4, 6, D13): unchanged, they already apply to every simulated vehicle.
- **D4. VMU save keeps no seat power / hover / angular velocity** (as for the Warthog today): a Continue in the Ghost re-powers it over 2 s. The RAM
  checkpoint keeps everything (`vehicles_t` is copied whole).
- Not departures, gaps recorded: vehicle HUD `ui\hud\ghost`, wrecks (V2), AI Ghost drivers (V6), rider falling damage (flag 6, every vehicle).

## Could not verify

- Halo CE handling by feel (only code and tag numbers here); the hover height and turn numbers above are hand math until the host test prints them.
- Whether campaign_floor counts vehicle models on b40 before a build (it counts what the BSP `.pl` names; the d40 report says its floor rose "with the
  vehicle assets"), so the 0.22 MiB is my estimate, not a measurement.
- The c gun turret's RAM on b40 (not measured).
- Water on b40 near Ghost placements.
- WEAPON_AUDIT says the ghost gun reloads "instant"; the tag says reload 2.0 s and 300 rounds. Not this piece; the weapons owner should re-check.
- Whether the cyborg antr's `G-driver` exit clip exists (the exporter checked enter; `unit_try_and_exit_seat` needs exit, `units.c`); check in G3's anims report.
