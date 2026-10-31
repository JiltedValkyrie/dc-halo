# Enemy behaviour census (Jackal, Hunter, Flood, Sentinel)

Work package from the lead (dc-halo-3d), 2026-10-22: what OpenCE does for each enemy kind that is only partly ported, what the
port does, ranked by how often a player meets it on a30, a50, b30 and b40. Read-only census; nothing here is coded yet. Paths in
OpenCE are relative to `game-decomps/xbox/OpenCE/source/`.

## How often each enemy is met

Count = actors placed by encounters on normal difficulty (OpenCE `encounters.c:2158 encounter_create`: `normal diff count` on
easy/normal, `insane diff count` on impossible; locations are reused, `encounter_get_actor_starting_location`). Kind per actor =
the location's actor type, else the squad's; mixed squads counted as expected values. Respawns: 0 on every squad of every map.
Almost every encounter is placed by `ai_place` (an upper bound: unrun scripts are not filtered).

| Kind | a30 | a50 | b30 | b40 | a30-b40 total | c10-d40 total |
|---|---|---|---|---|---|---|
| Grunt (reference) | 96 | 230 | 68 | 276 | 670 | 256 |
| **Jackal** | 47 | 106 | 52 | 105 | **310** | 71 |
| Elite (reference) | 32 | 73 | 37 | 98 | 240 | 135 |
| **Hunter** | 0 | 11 | 8 | 20 | **39** | 16 |
| **Flood infection form** | 0 | 0 | 0 | 0 | 0 | **2079** |
| **Flood combat form** (elite / human) | 0 | 0 | 0 | 0 | 0 | **487 / 304** |
| **Flood carrier form** | 0 | 0 | 0 | 0 | 0 | **203** |
| **Sentinel** | 0 | 0 | 0 | 0 | 0 | **112** |
| Monitor | 0 | 0 | 0 | 0 | 0 | 6 |

Side finding (66's area, not touched): `convert_campaign.py` places `locations[:max(normal, insane)]`, capped at the location count
and in fixed order. a30-b40 therefore get about the legendary count on every difficulty, and squads that reuse locations in OpenCE
come out short (c40 infection forms: 211 against OpenCE's 279 normal / 295 legendary).

## What decides the damage rules: tag data, not species code

OpenCE has no Jackal, Hunter or Sentinel damage code. `objects/damage.c` applies the collision model's materials generically:
shield first (`object_damage_shield` :816-1013: per material `shield_leak_fraction`, `shield_damage_multiplier`), then body
(`object_damage_body`: `body_damage_multiplier`, the damage effect's per-material modifiers), then the headshot rule (:1229-1249:
the struck material has the head flag, damage reached the body, the damage effect has `can cause headshots` -> an AI biped dies).
The materials `jackal`, `jackal energy shield`, `hunter armor/skin/shield` are enum values only (`game/game_globals.h:37-56`).

Collision tags (b30, read 2026-10-22):

| Model | Material | Head flag | Shield leak | Shield mult | Body mult |
|---|---|---|---|---|---|
| `characters\jackal\jackal` (body 60, shield 100, shield material `jackal energy shield`) | unarmored, armored | no | 1.0 | 0 | 1 |
| | head | **yes** | **1.0** | 0 | 1 |
| | shield (region `shield`, flags 16) | no | 0 | 1 | **0** |
| `characters\hunter\hunter` (body 200, no shield) | body (`hunter armor`) | no | 0 | 0 | 1 |
| | shield (`hunter shield`) | no | 0 | 0 | **0** |
| | **skin** (`hunter skin`) | **yes** | 0 | 0 | 1 |
| | spikes (`hunter armor`) | no | 0 | 0 | **0** |

So in OpenCE a Jackal head hit passes straight through the energy shield (leak 1.0) and a headshot-capable weapon kills it; only
the held shield blocks. A Hunter's skin is its weak spot and is head-flagged: a headshot-capable weapon on the skin kills it.
**There is no Jackal "slit" or special headshot rule in OpenCE**: the lead's open question is answered by the tags.

## Census, ranked (a30-b40 first, then the disc 2 Flood/Sentinel work)

| # | Kind | OpenCE | Port today | Gap | Code paths |
|---|---|---|---|---|---|
| J0 | Jackal | Shield at 0: `damage.c:2643-2671 object_permutation_shield_regions` sets the `shield` region (flags 16, missing when shield is zero) to permutation 1 `~shield_off`; collision follows the region's permutation (`physics/collision_models.c:106` and the other region tests), and the `frame shield` node's permutation-1 BSP is a small box (6 surfaces, 8 vertices; permutation 0 has 54). The broken shield stops blocking | The shield band stays at its full extent with body mult 0 whatever the shield vitality (`gameplay.c:737-752`; no region swap anywhere) | **Bug: a Jackal whose shield is down still takes 0 damage from every hit in the front shield band** until it recharges | `gameplay.c:737-752`, the body band bake |
| J1 | Jackal | Head material head-flagged, leaks the whole shield; region `shield` flags 16 = missing-when-shield-zero (`damage.c:2644-2675 object_permutation_shield_regions`) | Struck material from baked **height bands per view** (`weapon.c:531 wpn_body_band_material`, `gameplay.c:744`): from the front the shield band runs to 0.972 of the height, so the head is a 2.8% window; shield-at-0 hits on the shield band still do 0 body damage | Head shots near-impossible (WEAPON_AUDIT D1, ROADMAP "Open decision: jackal head shots"); whether OpenCE's broken shield stops blocking is untraced (collision of a missing region) | `gameplay.c:679-807 cause_damage`, `:803-805` headshot, `:446 GP_HEADSHOT_EXTENT`, `weapon.c:531` |
| J2 | Jackal | `actor_type_jackal.c:55-163 jackal_decide_action`: panic handlers (surprise, damage, attached projectile/melee, burning; level 4), active cover seeking (TRUE, TRUE); shield cower/peek (:93-112: cower while shield < `shield_fraction_emerge_attack/pursue`); defensive crouch by actr `defensive_crouch_type` (`actor_perception.c:3604-3620`), hide when shield <= `shield_fraction_hide` (`actions.c:1805`); **no berserk, no grenade throwing** | Generic Covenant fight/fire model only; no Jackal code | Cower / peek / shield crouch / cover missing; check the port does not let Jackals throw grenades or go berserk | `ai.c` fight action, `gameplay.c:1362` fire row |
| H1 | Hunter | Skin = head-flagged weak spot (table above); armour body 1 with per-weapon modifiers; shield and spikes body 0 | Bands: front/right/back all `hunter armor`, left `hunter shield`; **skin in no band** | Weak spot missing: back hits count as armour, no Hunter headshot (not listed as a gap anywhere; docs/archive/campaign/FULL_GAME_PLAN.md:269 "Hunter: back weak point" undone). `GP_HEADSHOT_EXTENT 1` would make skin count from every side: wrong | bands baked by the weapons/body exporter, `gameplay.c:310` shape (0.90 vs tag 0.8) |
| H2 | Hunter | `actor_type_hunter.c:53-115`: berserk from damage (`actions.c:1281-1303`: recent body damage > `damage_berserk_amount` and vitality < threshold) or an attached grenade (`actions.c:1672-1704`), level 3; no surprise, panic, cover, vehicle or grenade handlers. **No pairing / partner bond in OpenCE** (not found) | Fuel rod via AI trigger, melee charge/swing (`gameplay.c:1844 melee_hunter`); berserk "not modelled" (`gameplay.c:1785`) | Berserk missing; partner rage must NOT be added (not OpenCE) | `gameplay.c:1785-1870`, `ai.c` charge |
| I1 | Flood infection | Swarm actor: one actor drives up to 16 units (`actors.c:2545-2558`, `actors.h:266`); `actor_type_infection.c:285-861 infection_swarm_control` (target scoring, 0.8 wu spacing, wander, intermittent jumps every 6-8 s / swarm size, jump after 45 ground ticks); leap aim `:863-1021`; latch: `bipeds.c:4064-4135` -> `units.c:4606-4700 unit_impact_melee_damage` (attach + continuous melee; die on a shielded target with `shields_fry_infection_forms`); detach rules `:480-538`. **No corpse -> combat form conversion in OpenCE** | Charges along portal steering, bites once per delay (`gameplay.c:1861`), stops at contact; chain pops (`infection_pop` :2436-2460) | Swarm, leap, latch / continuous melee, die-on-shield, pass-through-bipeds missing (documented) | `ai.c:650 charge`, `ai.c:658-663`, `gameplay.c:1209, 1819-1821` |
| F1 | Flood combat form | Leap: generic `action_charge.c:588-640, 950-1030` from actr leap range / chance / velocity; shamble `actor_type_flood.c:160-416`; feign death (`units.c:2610-2619, 7067-7084, 5708-5720`); limb regions (`damage.c:2320-2360`: inhibit melee / ranged / walking, drop weapon) | Fire model when armed, berserk-range charge when weaponless, two melee permutations | Leap, shamble, feign death / getting up, limb destruction, berserk missing | `gameplay.c:161-168, 1855-1859`; leap hook: `actor_mover.h:12,119-133` airborne state |
| C1 | Flood carrier | Suicide melee inside `berserk.melee_attack_range` / `suicide_sensing_distance` (`action_charge.c:643-660, 1000-1005`); fatal melee (`units.c:4392-4397`), destroy -> `unit_test_spawning` (`units.c:1617-1647`): spawn `random(lower..upper)`, throw `spawn_throw_velocity/30`, `actors_spawn_from_unit` (`actors.c:2852-2975`: random yaw, +0.3 up / out, speed x0.5-1, vertical x0.8-1.5) | Suicide swing, pop damage, 3-6 forms spawned (`level.c:13601, 13639`) | Throw velocity not applied (the actor mover's airborne state now exists, `level.c:12966` still "not thrown"); pop jpt material modifiers; never ran in a level | `gameplay.c:1865, 2411-2421`, `level.c:13601-13660` |
| S1 | Sentinel | Flying actor (`actors.c:2296`, `actor_moving.c:3366-3372`, `bipeds.c:3982-3986`), fires while flying if the variant allows (`actor_combat.c:1931`); decide action: surprise 1, combat, danger avoidance | Documented Dreamcast adaptation: hovers where placed, turns to face, hitscan beam; pop on death | Flight / pursuit missing (adaptation, documented) | `gameplay.c:1237-1245, 2466-2471` |
| S2 | Monitor | Same type table entry as the sentinel (`actor_types.c:120`), flying, walks its command lists | Hovers: `move_actor` returns before any command-list goal | Contradicts BOOT_CHECKLIST.md:37 ("the monitor's own encounter walks its command lists" on c20) | `gameplay.c:1237-1245` |

Stale comments found (no behaviour change): `gameplay.c:1805` "the actors have no melee clips"; `gameplay.c:2411`, `:2466`
"spares allies" (the code hurts everyone, as ROADMAP.md:497 says).

## Proposed order

0. **J0 broken Jackal shield**: when the shield vitality is 0, a shield band hit falls through to the body band behind it (the
   `~shield_off` box is far smaller than a band; the arm-mounted emitter can stay shield material). Small, no RAM.
1. **J1 + H1, one piece: hit geometry for head / weak-spot materials.** Same mechanism (the baked height bands), both OpenCE tag
   data, the most-met enemy plus the Hunter's missing weak spot. Needs a lead decision on the method (below).
2. **J2 Jackal behaviour**: cower / peek / shield crouch / cover from `jackal_decide_action` and the generic defensive crouch, plus
   checking Jackals never throw grenades or go berserk.
3. **H2 Hunter berserk** (damage and attached grenade), no partner rage.
4. Disc 2, by count: **I1** infection swarm / leap / latch / die-on-shield, **F1** combat form leap, shamble, feign death,
   **C1** carrier throw velocity, **S2** monitor movement, **S1** sentinel flight only if RAM and CPU allow.

## Decisions for the lead

- **J1 / H1 method.** The port's hit test is a per-view height band, so the Jackal head is a 2.8% strip from the front, and a
  Hunter's skin (back, belly, neck) cannot be represented by height alone. Options: (a) bake finer bands per view (more views, or
  a horizontal split per band), asset change, no runtime cost; (b) a per-node test against the collision model's head / skin
  regions using the animated nodes the port already poses (closest to OpenCE, CPU per shot); (c) keep the bands and add a
  per-kind head band. (b) is the OpenCE-faithful one; (a) is cheap. I would start with (a) for the Hunter skin and measure the
  Jackal head window it gives.
- **Broken Jackal shield**: traced (J0): OpenCE stops blocking. The fix needs no decision unless the lead wants the small emitter
  box kept as shield material (the port's bands cannot place it; proposal: the whole band falls through).
- **RAM**: J1/H1 (a) is asset-only; J2 / H2 need a few bytes of state per actor slot (`gameplay_actor_t`, 32 slots, copied at
  checkpoints; a50's save has about 61 B of margin). I will report the exact growth per piece.

## J0 / J1 / H1 implemented (2026-10-22): the struck material from the posed collision mesh

Lead decisions: method (b), every biped body with a hard per-map floor check, every hit on an actor with a per-tick cap, J0 folded in.

**OpenCE.** `physics/collision_models.c collision_model_test_vector` tests the ray against each collision node's bsp of its region's current
permutation (:106) and returns the first surface; `objects/damage.c` applies that surface's material (shield leak, body multiplier, the head
flag of the headshot rule :1229-1249). `damage.c:2643-2671 object_permutation_shield_regions` puts a region flagged "missing when shield is
zero" on its second permutation while the shield is down.

**Port.**
- `tools/assets/body_mesh.py` -> `bodymesh.bin` per map (export_weapons runs it; weapons.bin body order): per body the collision pieces (node x
  region permutation) as node-local int16 vertices, u8 triangles with their collision material, a bounding sphere per piece, each region mapped
  to the render model's region and permutations by name. Only bodies an actor variant uses (the player's cyborg keeps the bands); bodies of one
  collision and render model share a block (Jackal / Jackal major).
- `src/body_mesh.c`: loader (every offset and index checked once), region permutation choice (the drawn render permutation's twin, the shield
  swap while the shield is down), and the ray test: the ray goes into each node's frame (no mesh transform), a piece whose sphere the ray misses
  is skipped, Moller-Trumbore on `shz_vec3_cross` / `shz_vec3_dot` (no SH4ZAM ray-triangle function exists); a zero-length ray never divides.
- `gameplay.c`: the capsule still picks the actor; `body_test` then asks the hook registered with `gameplay_set_body_test` (level.c
  `body_test_slot`: the actor posed as drawn by `pose_actor`, `placement_matrix`, model to world = place x skin x bind) for the struck
  material. The struck material, its head flag and multipliers then follow the unchanged OpenCE damage path.
- `level.c`: `bodymesh.bin` loads with weapons.bin and is freed with it; the VERBOSE TRACE line shows `body tested+capped` of the last tick.

**Dreamcast departures (labelled).**
- At most `GP_BODY_TESTS_PER_TICK` (4) actor hits a tick are tested; the rest take the height bands (CPU: a refined hit costs a pose and a ray
  test; a big AI-vs-AI fight could otherwise test many a tick). Effect: in a crowded fight the 5th and later hits of a tick may land on a band's
  material (a head hit can then miss the headshot, a Jackal shield band can block where the real shield is down).
- A ray that hits the capsule but misses the mesh keeps the band material (OpenCE would miss the actor). Accepted by the lead.
- The player's own body keeps the bands (only actors are posed here).
- The pose is the actor's last drawn placement (`pl`), so a hit within the tick after a move is tested against a pose up to one tick old.

**Gameplay consequences (faithful behaviour, for the testers).** A head hit passes a Jackal's energy shield and a headshot-capable weapon
(the sniper's bullet on b30) kills it (damage.c:1229-1249); a Jackal whose shield is down no longer blocks with its shield; a Hunter's skin
(belly gap between the armour plates from the front, the back of the neck) is its head-flagged weak spot. No setting changes; the README
does not change.

**RAM** (bodymesh.bin, the worst area floor before -> after, `campaign_floor.py`; tripwire 11.0 MiB; nothing dropped by `body_mesh.fit`):

| Map | Added | Worst area | Floor MiB |
|---|---|---|---|
| a10 | 10,788 B (5 meshes) | a10b | 10.266 -> 10.276 |
| a30 | 15,240 B (5) | a30_b | 9.765 -> 9.779 |
| a50 | 21,620 B (7) | a50_hangar | 10.579 -> 10.600 |
| b30 | 21,824 B (7) | b30a | 10.293 -> 10.314 |
| b40 | 17,476 B (6) | b40_a | 10.738 -> 10.755 |
| c10 | 24,924 B (9) | c10_interiord | 9.541 -> 9.565 |
| c20 | 17,584 B (6) | c20_3 | 9.115 -> 9.132 |
| c40 | 32,584 B (10) | c40_b | 10.934 -> **10.965** (0.035 MiB left) |
| d20 | 29,420 B (9) | d20_hangar | 10.873 -> 10.901 |
| d40 | 26,272 B (9) | d40b | 10.420 -> 10.445 |

No per-actor RAM growth (no `gameplay_actor_t` field, no save change). Staging (`build_map.stage_map`, `build_a10`) runs `body_mesh.fit` first:
a map over the tripwire drops its largest non-hero body mesh (logged in `bodymesh.json` `dropped`), never raises the tripwire.

**CPU.** Host (x86-64, gcc -O2): 406 ns per ray over the Jackal mesh (3.8 us before the piece spheres). SH4 ESTIMATE (not measured): ray test
10-20 us, the pose 50-100 us (the same `pose_actor` a drawn actor runs) -> under 0.15 ms per refined hit, under 0.6 ms in a tick that hits the
cap. VERBOSE `body N+M` shows how often the cap bites.

**Tests.** `tests/body_mesh_test.c` + `tests/test_body_mesh.py`: synthetic loading, refusals, permutation choice, scaled nodes, a zero ray, and
the **J0 regression** (`test_j0_broken_jackal_shield_stops_blocking`, plus the synthetic `J0:` checks); real b30 Jackal / Hunter meshes against a
numpy oracle on 1280-ray grids (J1: the head struck from the front, and a head lowered 0.15 wu still struck where the front bands say another
material; H1: skin from the front, 0.69-1.08 of the standing height, and the back of the neck). `tests/gameplay_test.c body_test_cap`: 4 of 6
hits in a tick reach the hook, the stats roll over (4 + 2), a returned material decides the damage, no answer falls back to the bands.

**Unbooted.** Everything above: shots on Jackals and Hunters in a30 / a50 / b30 / b40 (head shots, a broken shield, Hunter belly / neck), the
VERBOSE `body` counter under a firefight, PEAK RAM on c40_b (0.035 MiB under the asset tripwire).

## J2a implemented (2026-10-22): the Jackal defensive crouch

Split approved by the lead: J2a crouch, J2b cover + cower, J2c panic flee. Only the actr crouch type `hide behind shield` (3) is
modelled; in the ten maps only the two Jackal actrs (minor, major) use it. Kill switch: `-DJACKAL_CROUCH=0` (default 1) and the actors
stand as before whatever the data says.

**Rules and their OpenCE source** (CONFIRMED = the code says so; HYPOTHESIS = a port reading):

| Rule | OpenCE | Port |
|---|---|---|
| Crouch wanted when shield vitality > attacking threshold (0.01) and a visible threat faces me | `actor_perception.c:3581-3680` (`hide_behind_shield`, `cumulative_threats[visible_facing_me]`) | `gameplay.c defensive_crouch_update`, every tick (actor_emotion_update runs every tick, `actors.c:4212-4234`) |
| Facing me: `facing = -aim . actor_to_prop` > 0.5, or > 0 with miss distance under 1.5 wu | `actor_perception.c:3956-3988`, `:1625-1690` | `threat_facing_me`; the player's aim is the view vector (`gameplay_set_player_aim`, level.c each update), an actor target's is its yaw |
| Min crouch 1 s (minor) / 3 s (major), min stand 0.01 s -> `(short)0.3` = 0 ticks; 45 ticks when a time is 0 | `actor_perception.c:3581-3680` | `dcrouch_timer`, ticks x 30 |
| A fighting unit crouches only standing still (`moving_crouch` FALSE) | `action_fight.c:107-120`, `actor_moving.c:3173-3182, :3431-3451` | `GP_DCROUCH_DOWN` = wanted and not moving; the crouch seat idle of the weapon class (`anim_find_in_seat`, "crouch pistol idle") |
| Fires while crouched | `action_fight.c:107-120` (fight control at status >= 5) | the fire model runs unchanged |
| `crouch try not to move`: halt unless moving with no visible facing threat and the target beyond the combat range, or already at the firing position | `action_fight.c:142-193` | `crouch_halts` before the goal walk in `move_actor`; combat range = the firing actv's `desired combat range` upper bound (weapons.bin v7 `combat_range_cwu`) |
| Fixed crouch facing: fixed where the body faces once aligned (cos > 0.9); the aim leaving the cone (30° minor / 45° major) abandons it and stands for `change facing stand time` (5 s / 2 s) | `actor_looking.c:1868-1919`, `actor_stimulus.c:1099-1124` | `GP_DCROUCH_FIXED`, `dcrouch_yaw` quantised to 256 steps; `face_target` holds the fixed yaw |
| Crouched body: the crouching height of the collision body (sight eye, shot eye, hit capsule, band fraction) | `bipeds.c` pill follows the unit crouch | `actor_height_now` (height x crouching / standing) |
| Jackals never throw grenades nor go berserk | `actor_type_jackal.c:55-163` has no handler; the variants carry no grenades | pinned by `gameplay_test.c jackal_crouch` |

**HYPOTHESIS / Dreamcast departures.**
- One target, not every acknowledged prop: the port perceives one target per actor (RAM / CPU, 32 slots).
- `visible` = seen at the latest sense pass: `last_seen > GP_SIGHT_FRESH` (2 s minus one sense period + 1 tick). A hit may also refresh `last_seen`.
- The defending threshold is not used (no `currently_defending` emotion in the port; both Jackal thresholds are 0.01 anyway).
- Abandoning the fixed facing does not raise `perceived_danger` (no danger emotion in the port).
- `actor_nearby_firing_positions` is taken as true; the near-the-firing-position tolerance is 0.25 wu (`actor_destination_tolerance` not traced).
- The halt holds the body for the tick; src/ai.c keeps its firing position (OpenCE discards it and picks again).
- The stand fire overlay is kept while crouched (no crouch fire overlay looked up).
- The band hit fraction uses the crouched height (bands baked standing).

**Data.** weapons.bin v7 (`tools/assets/export_weapons.py`): header 112 -> 120 B (`defense_off` u32, `defense_count` u16), a defense
block of up to 4 rows of 76 B (`wpn_defense_t`: crouch type, flags from actr bits 5 / 28 / 29 / 23, 18 floats incl. the J2b/J2c fields
read now: hide / emerge shield fractions, hide behind cover and cowering times, panic thresholds and chances, cover damage threshold, max
seek cover distance), the AI fire row's spare words become `combat_range_cwu` (u16) and `defense` (u8, 0xFF none). A loader refuses v6,
a defense index past the table, non-finite rows. Sizes (B, before -> after): a10 21532 -> 21540, a30 28376 -> 28536, a50 28840 -> 29000,
b30 29900 -> 30060, b40 36532 -> 36692, c10 34780 -> 34940, c20 27220 -> 27228, c40 44060 -> 44220, d20 39504 -> 39664, d40 35428 -> 35436.
weapons.bin is not on the per-map floor; the `body_mesh.fit` refit after the rebuild leaves every bodymesh.bin unchanged (c40_b 10.999 floor
check passes, nothing dropped).

**RAM.** `gameplay_actor_t` stays 424 B (static assert): `dcrouch` (u8, offset 89), `dcrouch_timer` (u16, 106), `dcrouch_yaw` (u8, 265)
sit in former padding. `gameplay_t` +12 B (`player_aim`), twice (live + checkpoint copy) = 24 B. weapon.c static: the defense table 304 B
+ the load buffer. No VMU save change (`save_actor_t` untouched).

**Tests.** `tests/gameplay_test.c jackal_crouch` (b30 rows): the row matches the actr; crouch + fixed facing; the minor's 1 s hold and the
major's 3 s; stands when the threat looks away; no crouch at shield 0; the halt keeps the position; leaving the 30° cone stands it 5 s; an
Elite never crouches; no grenades; the `JACKAL_CROUCH=0` build never crouches. `tests/test_weapons.py` (v7 reader), `tests/weapon_test.c`
(v6 / v8 refused, bad defense index refused).

**Unbooted.** Crouch pose and timing on a30 / a50 / b30 Jackals, the halt in a firefight, the shots over a crouched Jackal.

## J2b implemented (2026-10-22): Jackal cover and cower

Jackals with a v7 defense row (both Jackal actrs, every map that has them) now run OpenCE's active cover seeking and cower. In OpenCE there
is no cover action of its own: the "cover" is the flee action with panic type none, and the flee ends in a guard that cowers. Kill switch:
`-DJACKAL_COVER=0` (default 1, `src/ai.c`): no cover, the fight as before. It is separate from J2a's `JACKAL_CROUCH`.

**Rules and their OpenCE source** (CONFIRMED = the code says so; HYPOTHESIS = a port reading):

| Rule | OpenCE | Port |
|---|---|---|
| Try cover on the timeslice, at most once per 30 ticks (stamped before the try), while shield vitality <= `hide shield fraction` (minor 0.8, major 0.1), fighting (action class 3/4, not berserk), combat_status >= 2 | `actor_type_jackal.c:55-163` -> `actions.c:1777-1859 actor_action_handle_active_cover_seeking` | `ai.c cover_tick`, from `squad_tick` (never under a command list); `ai_state_t.cover_last[slot]` |
| Allowed only with recent body damage >= `cover damage threshold` (0.1 for both); `hide target not visible time` gate (0 for every Jackal actr) | `actions.c:2170-2218 actor_action_allow_cover_seeking` | `a->recent_body_damage` (same decay: hold 2 s, then 1/60 per tick, damage.c:2129-2147) |
| The cover spot: a firing position of the unit's encounter and squad groups, free, not discarded, within `cover_max_distance` (0 in every Jackal actr -> 6 wu), hidden from the target. The line of sight runs from the crouched head at the spot to the target's last visible head. `clear` and `occluded` are rejected; the nearest of the rest wins | `actions.c:4408-4431`, `action_flee.c:149-260, 184-185`, `actor_firing_position.c:484-527` (range term), `:715-773` (hide), `:1547-1553`, `:1866-1874`, `bipeds.c:1054` | `ai.c pick_cover`: nearest first, at most 4 rays (PICK_TRACE_BUDGET) |
| On the way it still shoots what it sees | `action_flee.c:450-513` (cover case: shoot_at_target while visible) | gameplay.c fires as usual; J2a's `crouch try not to move` halt is off while seeking |
| Each timeslice on the way, a spot the target can see is dropped for another; none left -> unable to flee -> the fight | `action_flee.c:262-319, 658-664, 672-679`; `actor_type_jackal.c:120-129` | `cover_exposed`; SEEK cleared |
| A move that fails discards the spot and searches again | `action_flee.c` control | the squad_tick stall (4 s) and steering give-up |
| Arrival -> guard, cower TRUE (not panicked, not from a retreat) | `action_flee.c:614-632`, `action_guard.c:271-350` | `GP_DCROUCH_COWER` |
| Cowering: crouched while standing still, never shoots, holds the spot, faces its guard direction | `action_guard.c:753-936` (stationary_crouch; shoot_at_target only post-combat :893-899), `actor_combat.c:1667` | `defensive_crouch_update` crouches the body (also with JACKAL_CROUCH 0); `attack()` returns; GP_AI_HOLD faces the last known target point |
| The Jackal cowers while shield < emerge fraction (`attack` 0.75 at combat_status >= 4, else `pursue` 0.95; minor 0 / 0, so it gets up the tick after it arrives) and gets up the tick the shield is back. The `hide behind cover time` roll is overwritten every tick, so it is never used | `actor_type_jackal.c:93-112` | `cover_tick` COWER branch |
| A cowering guard leaves when combat_status >= 6 (target visible or damaging it) -> combat selection, the fight | `actions.c:1472-1496 actor_action_can_stop_guarding`, `:3040-3125` | `gameplay_actor_sees_target` (J2a's GP_SIGHT_FRESH; a hit refreshes it) |

**HYPOTHESIS / Dreamcast departures.**
- Straight 2D distance stands in for the path distance (no pathfinding surface, docs/archive/campaign/CAMPAIGN_RUNTIME.md).
- One line-of-sight verdict (blocked / clear), not OpenCE's from_cover / obstructed / to_cover / occluded classes. Every hidden spot scores the same, so the nearest wins. The friend line-of-fire term is not rated (as `pick_position`).
- The crouched head is the port's crouched eye: crouching collision height x 0.7. That is the same eye `sense()` and `attack()` use while crouched, 0.315 wu for a Jackal against the tag's crouching camera height of 0.30. No data change.
- The target point is the port's last seen point (`a->last_target`, the chest aim point), not the head.
- `combat_status` maps to the port's engaged state (a target with a sighting): >= 2 to seek, >= 4 for the emerge attack fraction.
- On arrival the spot is not re-tested; a target that can see the cowering Jackal ends the cower through the sight rule.
- The cower faces the target's last known point, not OpenCE's approach point (the path from the target to the spot).
- The retry stamp is kept per actor slot (`ai_state_t.cover_last`, 32 x int32), not per unit row (rows have no spare bytes, up to 1280 rows x 2). A new actor in a slot may wait out a stale stamp, under 1 s.
- When no cover spot is found, OpenCE panics (`actor_action_try_to_panic` type 4): done in J2c below.
- Elites have their own shield cower (`actor_type_elite.c:103-105`) and cover seeking: not in this package.

**Data and RAM.** No weapons.bin change: the defense row fields came with J2a v7. No data rebuild and no floor change. `gameplay_actor_t` stays 424 B:
the phase is two more bits in `dcrouch` (`GP_DCROUCH_SEEK` 8, `GP_DCROUCH_COWER` 16). `ai_state_t` grows by +128 B (`cover_last`), held twice
(live + checkpoint) = 256 B. No VMU save change (`save_actor_t` untouched; a loaded game starts out of cover).

**Tests.**
- `tests/ai_test.c jackal_cover` (b30 weapons.bin): the major picks the nearest hidden spot within 6 wu, walks there, cowers, stays down under 0.75, and gets up when seen. The emerge edge (0.74 / 0.76). The minor gets up the tick after it arrives. The hide fraction and damage threshold gates. The 30 tick retry. No spot -> no cover. An exposed spot -> the next hidden one -> none -> the fight. `JACKAL_COVER=0`.
- `tests/gameplay_test.c jackal_cower`: a cowering Jackal crouches and fires no shot, then stands and fights out of it (also with `JACKAL_CROUCH=0`).

**Unbooted.** Jackals running to cover and cowering in a30 / a50 / b30 / b40 / c10 / c40 / d20 firefights, and how often the 6 wu search finds a spot on real firing positions.

## J2c implemented (2026-10-22): Jackal panic

Jackals with a v7 defense row now panic as OpenCE's `jackal_decide_action` does. A panic stimulus sets a panic type; the transition starts a flee in
panic mode: no shot, the look on the movement, crouched when it stands. The flee ends in a panicked cower of `cowering time` (4-6 s for every Jackal).
Kill switch: `-DJACKAL_PANIC=0` (default 1, `src/ai.c`). It is separate from `JACKAL_CROUCH` and `JACKAL_COVER`.

**Stimuli modelled** (CONFIRMED = the code says so; HYPOTHESIS = a port reading):

| Type | Stimulus | OpenCE | Port |
|---|---|---|---|
| 1 damage (not forced) | hit this decision, recent body damage > `panic damage threshold` (minor 0.2, major 0.8) | `actions.c:1138-1175`, `actor_stimulus.c:653` | `GP_DCROUCH_DAMAGED`, set in `cause_damage`, read and cleared by `ai.c cover_tick` (stimuli last one decision, `actors.c:1962-1963`) |
| 3 friend killed (not forced) | a non-enemy dies within 8 wu; its killer is visible and faces the actor; roll < `friend killed panic chance` (0.2). `more flags` is 0 in every Jackal actr, so no group panic | `actor_stimulus.c:727-758` | `ai.c panic_from_death`. HYPOTHESIS: the killer counts when it is the actor's one target, which it sees (GP_SIGHT_FRESH) and which faces it (J2a's quantized facing) |
| 4 no cover (forced) | J2b found no cover spot | `actions.c:1840-1849` | `cover_tick` -> `try_to_panic(4, forced)` |
| 6 platoon retreat (forced) | the platoon flagged `flee upon maneuvering` maneuvers | `actor_stimulus.c:1068-1097`, `encounters.c:3942-3945` | `ai_op` AI_OP_RETREAT |
| 8 leader killed (forced) | a non-enemy of the actr's `leader type` (elite) dies; roll < `leader killed panic chance` (minor 0.4, major 0.2) | `actor_stimulus.c:698-771` | `panic_from_death`. HYPOTHESIS: OpenCE only asks that the leader is one of the actor's props (no distance); the port takes a leader within 18 wu, its sensing range |
| 10 delayed projectile attached (forced, blind) | a stuck grenade, or needles that will super-detonate | `actions.c:1177-1216`, `actors.c:1792-1804` | `gameplay_actor_attached_delayed` (grenade defs, GP_PF_WILL_SUPER) |

**The transition and the flee.**
- Transition (`actions.c:1707-1775`): a panic flee already running only takes the higher type. A failed flee holds panics off for 7 ticks (`last_flee_failed_time`). Types >= 4 force the flee: `forced_flee_ticks` 180.
- `try_to_panic` (`actions.c:3688-3711`, `action_flee.c:343-395`): a blind type stands still for 45 ticks with chance 0.4. A setup that finds no spot fails without the failure stamp.
- Panic spot (`actor_firing_position.c:1032-1033`, `:1405-1496`, `:715-773`, `:440-447`, `:2335-2356`):
  - candidates: the squad's defending-guard groups, free, not discarded, within 15 wu;
  - path term: < 4 rejected, < 8 `(d-4)*2`, else `(15-d)*8/7`;
  - target term: < 4 rejected, < 7 `(t-4)*10/3`, else 10;
  - approach term: `1 - closest/(0.8*target distance)` > 0.5 rejected, else `+(1-p)*8`;
  - hidden: +12; in sight: rejected.
  - A forced flee keeps rejected spots, and with nothing in range takes a random candidate.
- Flee (`action_flee.c:419-764`):
  - forced ticks count down;
  - a blind flee stays forced and ends when the projectile is gone;
  - at a spot while forced: on to another;
  - not forced: done, and each timeslice an exposed spot is dropped for another;
  - no spot: unable to flee (the stamp) -> the fight.
- Panicked cower (`action_guard.c:271-350`, `:598-656`):
  - `rand(cowering time) x 30` ticks, crouched, no shot;
  - the Jackal's emerge rule is not for it (`actor_type_jackal.c:94-96`);
  - it leaves early when its target sees it (`actions.c:1484-1487`);
  - at the end its spot is discarded.

**HYPOTHESIS / Dreamcast departures.**
- Straight 2D distance stands for the path distance. The path cost around the target (the 6 wu, weight 10 "attractor", `path.c:1343-1367`) is not modelled; the approach term uses the straight walk.
- One line-of-sight verdict: hidden = +12 (`from_cover`); `obstructed` / `to_cover` / `occluded` are not told apart. At most 4 rays per pick.
- A rejected spot in a forced flee ranks below every unrejected one (OpenCE's ordering of rejected spots is not traced).
- The flee target is the actor's current target (`a->last_target`), not the stimulus prop (the port has one target per actor).
- The panicked cower counts down every tick (OpenCE's countdown gate `path_begun && actor+0x484` is unclear).
- A death is noticed when the dead slot is first seen dead by `ai_update` (`ai_state_t.dead_seen`), not through the death scream / perception refresh.
- Panic state lives per slot in `ai_state_t.panic[32]` (12 B each): `flee_failed`, `cower`, `type`, `forced`, `pending`, `stationary`.

**Not modelled** (with the reason):
- Surprise panic (type 7): actr flag bit 10 is off in every Jackal actr.
- Friend fleeing (type 2): needs `more flags` bit 5, which is 0.
- Attached melee attacker (11): the port has no infection latch (I1).
- Burning (12): the port has no flaming death.
- Unopposable enemy (5, `actions.c:4262-4296` evasion): not in this package.
- Blind panic's "running blindly" movement: the port flees to a spot like any panic.

**Data.** The defense row's spare byte is now `leader_kind` (the actr `leader type` as a GP kind + 1; elite for both Jackals). weapons.bin
stays v7 and every size stays the same (before = after on all ten maps: a10 21540, a30 28536, a50 29000, b30 30060, b40 36692, c10 34940,
c20 27228, c40 44220, d20 39664, d40 35436), so the floors are unchanged. A v7 file exported before J2c has 0 there: no leader panic until the
weapons step runs again. The loader refuses a leader kind > 32 and `cowering time` out of 0..60 s.

**RAM.** `gameplay_actor_t` stays 424 B: two more `dcrouch` bits, `GP_DCROUCH_PANIC` 32 and `GP_DCROUCH_DAMAGED` 64. `ai_state_t` grows by
+388 B (`panic[32]` x 12 B + `dead_seen`), held twice (live + checkpoint) = 776 B. No VMU save change.

**J2b change.** A flee standing still now crouches too (`action_flee.c` control: `stationary_crouch` TRUE for the cover flee as well).

**Tests.**
- `tests/ai_test.c jackal_panic` (b30 weapons.bin with the leader byte):
  - damage panic: the spot, the cower 4-6 s counting down, the end and its discard;
  - under the threshold, or not hit this decision: no panic;
  - the early end when seen;
  - the type 4 fallback runs forced for 6 s;
  - the 7 tick failure stamp;
  - a stuck projectile: forced while it hangs, the cower when it is gone;
  - leader killed: about 0.4, none 25 wu off;
  - friend killed: about 0.2, none when the killer looks away;
  - the flagged platoon retreat, and none for an unflagged one;
  - `JACKAL_PANIC=0`.
- `jackal_cover` expects the type 4 fallback.
- `tests/gameplay_test.c jackal_cower`: a panicked flee fires no shot.
- `tests/test_weapons.py test_defense_leader_kind`.

**Unbooted.** Jackals breaking and running from a stuck plasma grenade, from a dead Elite, and when no cover is near, in a30 / a50 / b30 / b40 / c10 / c40 / d20.

## Jackal shield on screen, P1 (2026-10-22): a depleted shield is drawn broken, and comes back

User report (from X): the Jackals' shields never break or regenerate. Gameplay already depleted and recharged the shield as OpenCE
does (`gameplay.c cause_damage`, `tick_actor_vitality`). J0 swapped only the collision. The draw always showed `base00`, the raised
shield: in models.pak `~shield_off` carries flag 1 (cannot be chosen randomly), so `region_permutation` never picks it.

Full trace: `<scratch>\jackal_shield\FINDINGS.md` (47). The grey colour and the hit flash are P2.

**OpenCE** (CONFIRMED):
- `objects/damage.c:2644-2672 object_permutation_shield_regions` sets `object->region_permutations[region] = !active` for every
  collision region flagged `missing when shield is zero` (flags 16) that has more than one permutation. The model draw reads those
  permutations.
- It runs with FALSE when the shield is depleted (`:652-677 object_deplete_shield`), including on every death (`:549-598
  object_deplete_body`). It runs with TRUE on the first recharging tick (`:2079-2103`).
- Jackal tags (b30):
  - The `shield` region is `base00` (the energy shield, `jackal shield` sotr) / `~shield_off` (the bare arm emitter, `jackal arms`).
  - Stun time 15 s; any hit while the shield is down restarts it (`:1003-1008`). Recharge rate 1.0 per tick, so after the stun the
    shield returns in one tick.

**Port.**
- `src/body_mesh.c body_mesh_shield_swaps` reads the region rows bodymesh.bin already ships (flag 1, render region, render permutation
  of collision permutation 1). Its pairs are (render region, render permutation).
- `level.c shield_swap_prepare` runs from `build_ctx`. It covers:
  - a live actor whose shield is 0 of a positive maximum (the port's depleted state; the first recharge tick clears it, as `:2093-2103`
    clears the bit), using the body its weapons.bin variant names (the same body the shot test uses);
  - a corpse: always, using the first body of its render model.
- `draw_regions` then shows those permutations, for that model only.
- This covers every draw of the placement: the opaque and translucent passes, the detail layer, the planar fog pass, and WORLD SERIES.
- Cost: one compare per drawn actor while its shield is up; a few region rows read while it is down. 0 RAM, VRAM or disc.
- Kill switch: `JACKAL_SHIELD_VISUAL 0` (compile time) restores the old draw.

**Dreamcast departures (labelled).**
- A map whose bodymesh.bin is missing, or lacks that body (the area floor fit dropped it), keeps the shield drawn up. The shot
  test there also keeps the bands. Same data dependency as J0.
- A corpse has no variant, so it uses the first body of its render model. The Jackal and the Jackal major share one block, so the
  answer is the same.
- Not yet (P3): the depletion effect `characters\jackal\effects\shield depletion` (the `shield fx\deplete` sound, two particle bursts
  at marker `shield light`).

**Tests.**
- `tests/body_mesh_test.c` (synthetic):
  - swap pairs by index and by render model;
  - another model, no body, max 0, no set;
  - a permutation without a render twin;
  - no swap flag.
- `tests/test_body_mesh.py test_jackal_shield_drawn_broken` (b30 tags): the Jackal's one pair is `shield` -> `~shield_off`; found by
  model for a corpse; another model swaps nothing; the Hunter swaps only flagged regions.

**Unbooted.** In a30 / a50 / b30 / b40, shoot a Jackal's shield until it breaks: only the arm emitter remains. Then hide for 15 s;
the shield is back. A dead Jackal lies without its shield.

## H2 implemented (2026-10-22): Hunter berserk

The Hunter goes berserk as OpenCE's `hunter_decide_action` has it. A berserk Hunter charges its target, melees from far further out with no
melee delay, shoots its berserk pattern, and shrugs off hard pings. There is no partner bond in OpenCE, and none here.
Kill switch: `-DHUNTER_BERSERK=0` (default 1, `src/gameplay.c`).

**Rules and their OpenCE source** (CONFIRMED = the code says so; HYPOTHESIS = a port reading):

| Rule | OpenCE | Port |
|---|---|---|
| Damage: was damaged, recent body damage > `berserk damage amount` (0.001) and body vitality < `berserk damage threshold` (0.25) -> berserk. No roll, no shield test | `actions.c:1281-1303`, transition `:3158-3176` (the hunter passes level 3) | `gameplay.c berserk_from_damage`, as the damage lands (the same post-damage numbers OpenCE's decision of that tick reads) |
| Attached delayed projectile (a stuck grenade, needles that will super-detonate): combat_status >= 5, target within the upper `berserk firing range` (2 wu), roll < `berserk grenade chance` (0.7) every decision | `actions.c:1672-1705`, `actors.c:1776-1805` | `berserk_update` every tick: `gameplay_actor_sees_target`, `gameplay_actor_attached_delayed` |
| Berserk = `emotions.berserk`; unit flag `ignore hard pings` follows it; `forced_to_charge` | `actor_perception.c:2968-3010`, `:3365-3380` | `GP_UNIT_BERSERK` (with `GP_UNIT_IGNORE_HARD_PINGS`) in `ping_flags`; `gameplay_actor_charges` -> 1 (not in a seat) |
| Ends at combat_status none or out of combat mode (or full shields and below `definite`). No timer | `actor_perception.c:3336-3344` | the unit has no target sighting (`target == -2` or `last_seen <= 0`) |
| Close-range charge: advance beyond the upper berserk firing range, stop inside the lower one; beyond 0.7 wu without a clear line of sight, always advance; moves straight at the target | `action_charge.c:467-510`, `:773` | `ai.c charge` |
| Melee: from `berserk melee range` (9 wu, not `melee range` 4) with no melee delay (difficulty base only); a charge aborts past `berserk melee abort range` (10 wu) | `actions.c:2283-2304`, `action_charge.c:373-378` | `melee_update` |
| Fire: the berserk pattern (the Hunter's is all zeros, as in the tag) | `actor_combat.c:474-476` | `ai_fire_in_t.berserk` |

**HYPOTHESIS / Dreamcast departures.**
- Only the Hunter kind is berserk. The elite's own triggers (attacking mode, proximity) and the carrier's `always berserk in attacking mode` are not in this package.
- `actor_action_deny_transition` (a delayed command list, an obey without initiative) is not checked.
- The end rule uses the port's engaged state for combat_status. The `full shields and below definite` clause is not separate (the Hunter has no shield in the port's data path).
- The close-range charge is stateless: the Hunter advances while beyond the upper bound, 2 wu. Its bounds are 4 / 2, so OpenCE's hysteresis alternates advance / stop every tick between 2 and 4 wu; the port walks through that band. The weapon's `ai minimum target range` is not read. `vis` stands for the line of sight (as the existing charge).
- Not modelled: the berserk animation impulse (`actor_moving.c:3453-3489`, `_unit_weapon_class_animation_berserk`), the `berserk` dialogue (`_ai_communication_berserk`) and the death wildfire chance x4 (`actors.c:3316-3323`). `berserk use panic movement` is off for the Hunter (actr flags 0x6080), so there is nothing to do there.

**Data.** weapons.bin stays v7 and every size stays the same. The AI fire row's five spare bytes carry the Hunter's numbers:
- `berserk_threshold_pc` (25) and `berserk_grenade_pc` (70), in hundredths;
- `berserk_amount_pm` (1), in thousandths;
- `berserk_range_lo_dwu` / `_hi_dwu` (40 / 20), in tenths of a wu;
- zeros for every other kind.

The exporter fails if a value does not survive the byte exactly, and every Hunter on every map passes. A file exported before H2 has zeros there:
no berserk until the weapons step runs again. Sizes (B, unchanged): a10 21540, a30 28536, a50 29000, b30 30060, b40 36692, c10 34940,
c20 27228, c40 44220, d20 39664, d40 35436. The floors are unchanged.

**RAM.** No growth. The state is one bit of `gameplay_actor_t.ping_flags` (`GP_UNIT_BERSERK`); the struct stays 424 B. No VMU save change.

**Tests.**
- `tests/gameplay_test.c hunter_berserk` (b30), also with `HUNTER_BERSERK=0`:
  - the row bytes;
  - no berserk at half body, berserk under a quarter (charges, ignores hard pings);
  - a berserk melee charge from 6 wu, and none for a calm Hunter;
  - the 10 wu abort;
  - the end with no target;
  - the stuck needle at 1.5 wu (berserk) and at 3 wu (never).
- `tests/ai_test.c hunter_charge`: a calm Hunter fights from a firing position; a berserk one walks at a target it sees at 6 wu and stops inside 2 wu.
- `tests/test_weapons.py test_hunter_berserk_bytes`.

**Unbooted.** b30 / b40 / c10 / d20 Hunters going berserk under fire or with a grenade stuck on them.

## Jackal shield colour, P2 (2026-10-22): blue / gold, flashing red when hit

User report (from X): the Jackals' shields look grey.
- `convert_bsp.base_map` draws a sotr as its first map, which for the shield is `shield noise`, a pure grey noise (mean 0.59, r = g = b).
- `level.c draw_part` then colours an additive part with the body's lit grey shade.
- OpenCE colours the shield with the unit's change colour C and flashes it red on a hit.

**OpenCE** (CONFIRMED; tags read on all ten maps):
- `jackal shield` is a sotr, framebuffer blend add. Stage 3 has `color0 source` C and flag 4 ("A out controls color0 animation").
  - Its colours: lower (a 0, 1, 1, 1), upper (a 1, 1, 1, 1), color1 (a 0, **1, 0, 0**).
  - Its combiner: A = 1 - constant alpha 0, B = constant colour 0, C = constant alpha 0, D = constant colour 1, sum.
- `rasterizer_xbox_transparent_geometry.c:2328-2378`: constant colour 0 = lerp(lower, upper, A out), and its rgb is multiplied by the
  object's change colour [source - 1]. `shader_transparent_generic_preprocessor.c:560`: constant colour 1 = color1.
- So stage 3 = (1 - A) x change colour C + A x red.
- Change colour C:
  - biped `jackal` = (0.129, 0.212, 1.0), blue; biped `jackal major` = (1.0, 0.678, 0.102), gold;
  - the actv overrides only colour A, the skin (`objects.c:2977-3031`, `actors.c:2415-2437`).
- A out is the biped's function 0, `shield hit flash`: one x `a in` = recent shield damage, mapped very early (x^0.25), clip and
  normalize 0.5..1 (`objects.c:5154-5289`, `periodic_functions.c:356-400`).
  - The input is `current_shield_damage` (`objects.c:2344-2346`): 1.0 after a non-depleting shield hit, then -1/60 a tick
    (`damage.c:983-988`, `:2149-2167`).
  - The flash: full red at the hit, back to the change colour after about 56 ticks (damage 1/16).
- Census (`tools/assets/export_weapons.py` Tints): on every map, the only actor-model sotr stage with a change colour source is this
  one (a30, a50, b30, b40, c10, c40, d20; a10, c20, d40 have no Jackals).

**Port.**
- weapons.bin **v8** (`export_weapons.py`): header 120 -> 132 B (`appear_off`, `tint_off` u32, `tint_count` u16).
  - Per variant a 16 B `wpn_appear_t` (the four change colours rgb888: the actv's (lower + upper) / 2, else the unit's first
    permutation's; the unit model's tint rows).
  - Then up to 4 x 72 B `wpn_tint_t`. Today one row on the seven Jackal maps, shared by the minor and the major.
  - A stage, function or change colour the runtime cannot evaluate gives no row and is printed.
  - Every v7 block is byte-identical; disc +236 (a10) to +724 B (c40) per map.
- `src/actor_tint.h` (portable) evaluates the row: the unit function exactly (sqrt, x^2, SH4ZAM `shz_cosf`) and the stage colour.
- `level.c actor_tint_prepare` (from `build_ctx`) does this for a live, linked actor. `draw_regions` hands `draw_part` the colour of the
  tinted additive shader, which draws it flat and unlit instead of the lit grey.
- Kill switch: `JACKAL_SHIELD_VISUAL 0` (the same switch as P1).
- RAM: weapon.c's table + its load buffer +2.6 KB static (64 appearance rows + 4 tints, twice); level.c +60 B. CPU: a few multiplies
  per drawn Jackal.

**Dreamcast departures (labelled).**
- One flat colour over the part, the additive noise map under it. The second scrolling noise map, the mask map's own colour and the
  view-angle fade (vertex colour 1, fade perpendicular) of stages 0-2 and 4-6 are not drawn (single-pass PVR).
- Change colours are the (lower + upper) / 2 of OpenCE's random pick (the Jackals' colour C has lower = upper: exact).
- The transition is evaluated exactly, not from OpenCE's 256-entry byte table (under 1/255 apart).
- Cutscene actors and corpses keep the old colour: no variant (a dead Jackal's shield is `~shield_off` anyway, P1).
- The emitter's self-illumination glow (`jackal arms` soso, colour source B = change colour B scaled by shield strength) is not modelled.

**Tests.**
- `tests/actor_tint_test.c` (`test_actor_tint.py`): the b30 row at rest (minor blue, major gold), just hit (red), half way, the end of the
  flash at damage 1/16, input clamps, the constant / clip / scale-to-fit / scale-by modes, all six transitions.
- `tests/test_weapons.py`:
  - `test_jackal_shield_tint` (every built map: one row, its numbers, minor blue and major gold, no other variant tinted);
  - header 132, version 8.
- `tests/weapon_test.c`:
  - synthetic v8 rows read back and neutral after a reset;
  - refusals: a fifth change colour, a transition past cosine, a colour past 1, a NaN bound, appearance rows past the table, the tint count;
  - v7 / v9 refused; the real file's appearance / tint corruption.

**Unbooted.** In a30 / a50 / b30 / b40, a Jackal minor's shield is blue, a major's gold. A hit flashes it red, fading back over about 2 s.

## Change colours, step 1 (2026-10-22): Jackal skin, Flood, marine faces, crewmen (vertex mask)

Lead decision on the P4 design (`<scratch>\jackal_shield\P4_CHANGE_COLOURS.md`, user's standing rule: hue matters, fidelity
first, CPU is the limit): option C here, option A (tinted bitmap copies behind a VRAM guard) for the Elite / Grunt armour in step 2.

**OpenCE** (CONFIRMED unless marked):
- `rasterizer_xbox_models.c:1994-2016`: a soso with `change color source` A-D gets the object's change colour [source - 1], else white.
  `:2318-2323` passes it to the model pixel shader. The mask channel is in the precompiled shader (not in the source); the Chief's
  approved bake (`convert_bitmaps.py` TINT) reads the multipurpose map's BLUE. HYPOTHESIS: the same channel on every model.
- The object's colour:
  - `actors.c:2415-2437`: an actv's change colour replaces the unit's: an HSV point between the actv's bounds, drawn from the global
    random seed.
  - Else `objects.c:2977-3031`: the first of the unit's permutations whose weight is at least the object's position hash, then an HSV
    point between its bounds (`bitmap_utilities.c:2683-2741` with the conversions at `:2456-2600`).
  - No permutation: white (`objects.c:1239`).
- Who (all ten maps, actor palettes):
  - the Jackal skin (A, its actv: minor blue-grey, major red-grey);
  - the Flood combat human / elite and carrier skins (B, 3 weighted permutations);
  - the marines' and armored marines' faces (B, 2);
  - the crewmen (A uniform: 6-8 weighted permutations; B face).

**Port.**
- weapons.bin **v9** (`export_weapons.py` Palette), additive over v8: header 132 -> 144 B (`pick_off`, `palette_off` u32,
  `palette_count` u16).
  - Per variant an 8 B `wpn_ccpick_t` (first row + count per change colour).
  - Then up to 64 x 8 B `wpn_palette_t` (weight x 65535, rgb888 bounds): the actv's colour as one row, else the unit's permutations.
    Equal sequences are shared.
  - Every v8 block is byte-identical.
- `src/actor_tint.h actor_change_colour`: OpenCE's weighted pick and HSV interpolation (host tested).
- `convert_models.py`: for `CC_VERTEX_MODELS` (Jackal, the three Flood forms, marine, marine_armored, crewman):
  - a soso with a change colour source and a multipurpose map, drawn opaque or alpha tested, gets the BLUE mask fitted to its vertices
    (`env_reflect.fit_vertex_mask`, the least-squares fit the reflection mask uses) in the vertex pad byte;
  - shader flags bit 3 `SHADER_CC`, the change colour index in bits 16..17.
  - Where the pad byte already holds the RED reflection / detail mask (the Jackal's near mesh: the enemy matcap sheen), both share it:
    RED in the high nibble, the change colour mask in the low one, part flag bit 14 `PART_PAD_PACKED`.
  - The runtime's three RED readers (reflection, matcap, masked detail) decode it (`pad_red`).
- `level.c`:
  - `cc_colour_prepare` (from `build_ctx`) picks the four colours of a live, linked actor, or of its body (`corpse_t.variant1`, the
    variant + 1 the death keeps).
  - `cc_part_vertices` multiplies the lit vertex colour by lerp(1, colour, mask) after the lighting, the flashlight and the dynamic
    lights.
  - No texture, no pass, a multiply per vertex of a tinted part.
- Kill switch: `ACTOR_CHANGE_COLOURS 0`.
- RAM: weapon.c table + load buffer +2 KB static (64 picks + 64 palette rows, twice).
- Disc: weapons.bin + about 0.2-0.6 KB per map; models.pak unchanged in size (pad bytes and flags only).

**Dreamcast departures (labelled).**
- The mask is per vertex. Mean |texel - interpolated vertex| measured on the near meshes (point samples; the least-squares fit is closer):
  Jackal 0.00-0.04, Flood 0.00-0.07, marine faces 0.07-0.09, crewman body 0.08.
- On the Jackal's near mesh the reflection mask and the change colour mask have 4 bits each (16 levels) instead of 8.
- Both random values (the weight and the point between the bounds) come from the actor's persistent id, not the spawn position or
  the global seed. An actor, its checkpoint copy and its body keep one colour; the distribution follows the tag weights.
- Cutscene actors, placed bodies and impostor cards have no variant: they keep the untinted map.

**Tests.**
- `tests/actor_tint_test.c`: no rows -> white; equal bounds exact; the crewman's six permutations drawn in their weight shares over
  6000 ids (within 2.5%), deterministic per id; rgb -> hsv -> rgb; the hue's short way round.
- `tests/test_change_colours.py`: the converter's sources (Jackal skin A; not the shield sotr, not the Elite, not another model).
  On built paks: only change colour shaders pack, the Jackal's near mesh packs, the Flood never does, the sources A / B.
- `tests/test_weapons.py test_change_colour_palettes` (rows inside the palette, rising weights ending at 1; a30 crewman 8 rows, marine
  skin 2, Jackal minor 1), header 144 / version 9.
- `tests/weapon_test.c`: synthetic v9 rows read back and neutral after a reset; refusals: rows past the palette, a first row with no
  count, no row with a count, the palette count; v8 / v10 refused.

**Unbooted.**
- a30 / a50 / b30: Jackal skins blue-grey (minor) / red-grey (major); crewmen in varied uniforms (a10 / a30); marines' faces in two skin
  tones.
- c10 / c20 / c40 / d20 / d40: Flood skins in their three tones.

## Change colours, step 2 (2026-10-22): Elite / Grunt armour (tinted base map copies behind a VRAM guard)

**OpenCE** is the same as step 1 (`rasterizer_xbox_models.c:1994-2016`, `actors.c:2415-2437`, `objects.c:2977-3031`).
- The colours on these models:
  - Elite minor blue (0.31, 0.30, 0.53), major dark red (0.25, 0.08, 0.09), commander gold, stealth grey;
  - elite_special;
  - Grunt minor orange (from the biped), major red (from the actv), plus disc 2's.
- The P4 measurement: a per-vertex mask bleeds 8-19% across the armour plates, so these models take tinted maps instead.

**Port.**
- `convert_bitmaps.py cc_copy_table`: for `convert_models.CC_BITMAP_MODELS` (elite, grunt, elite_special), every soso with a change colour
  and a multipurpose map, every palette row the map's variants give it.
  - It walks `export_weapons.Palette` in `variant_records`' order, so copy row r is weapons.bin v9 palette row r.
  - The base map is baked once more per row as a second entry of the same tag at data index `0xC0 + row`:
    `apply_cc_copy` = base x lerp(1, the row's HSV midpoint, multipurpose BLUE), OpenCE's plain multiply (no gain or saturation tweak).
  - Same size, mips and VQ as the base entry.
- `convert_models.py`: shader flags bit 4 `SHADER_CC_MAP` (the change colour index in bits 16..17).
- `level.c`:
  - `cc_colour_prepare` also keeps the actor's picked palette row per change colour.
  - `draw_regions` draws that row's copy (`cc_copy_texture`) instead of the base map while the guard allows it.
- **VRAM guard** (the lead's rule).
  - `cc_copies_decide` runs right after the load's own `fit_room(FIT_SLACK)`. The copies are allowed only if the free pool is at least
    `CC_COPY_MARGIN` (= `FIT_SLACK`, 192 KB, the weapons' lazy reserve) plus every copy's bytes.
  - Each lazy upload must still leave `CC_COPY_MARGIN` free, else it is refused and counted.
  - Never in a cutscene load.
  - The load's fit and the HUD reserve are untouched: a copy never shrinks a map and never takes the weapons' slack. Refused or off, the
    actor keeps its base map (grey armour, as before).
  - Serial: `Change colour maps on|OFF: X KB VRAM free after the load, Y KB needed`. VERBOSE TEX second row:
    `CC on|off free/needK xN` (N = lazy uploads refused).
- Kill switch: `CHANGE_COLOUR_MAPS 0`.

**Costs** (each copy is one 128 px VQ base entry, 7,510 B; b30 built and measured: 23 copies, 172,730 B, every other entry byte-identical):
- Disc (bitmaps.pak), and VRAM only while the guard is on, from `cc_copy_table` on every map: a10 18 copies 132 KB, a30 21 / 154,
  a50 23 / 169, b30 23 / 169, b40 23 / 169, c10 9 / 66, c20 0, c40 26 / 191, d20 25 / 183, d40 4 / 29 KB. The P4 estimate counted
  the base map as the first colour; the copies replace it for every variant, so each row is a copy.
- TEX free after the load: the guard keeps it at least 192 KB after the copies (before = what the load leaves, VERBOSE TEX). The boots
  on file (PERF_NOTES: a10 bridge `free 1 KB`, a30 `free 0` before `FIT_SLACK`) say heavy maps will run with the copies **off** until
  the load leaves room. The boot's serial line tells.
- RAM: none beyond the pak index rows (32 B per copy); CPU: one `find_entry` (cached) per tinted shader per drawn actor.

**Dreamcast departures (labelled).**
- One copy per palette row, at the HSV midpoint of its bounds, instead of OpenCE's continuous random pick. The Elite rows have equal
  bounds (exact); the Grunt major's 0.82-0.64 red range is one shade.
- The armour stays grey whenever the guard says no.
- Cutscene actors and placed bodies have no variant and keep the base map.

**Tests** (`tests/test_change_colours.py Step2Copies`):
- the bake (mask 0 untouched, mask 1 base x colour; the HSV midpoint's short hue);
- b30's copy table equals the palette rows (Elite minor blue, major red; Grunt minor orange; the variant's row);
- the guard compiled from level.c on the host:
  - 300 KB free -> on, the copy drawn;
  - 200 KB -> off, the base map;
  - a lazy upload that would cut into the 192 KB -> refused and counted.

**Unbooted.** a30 / a50 / b30 / b40: read the serial `Change colour maps` line. When on, Elites are blue (minor) / red (major) and
Grunts orange / red.
