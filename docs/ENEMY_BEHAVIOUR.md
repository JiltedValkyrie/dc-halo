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
| H1 | Hunter | Skin = head-flagged weak spot (table above); armour body 1 with per-weapon modifiers; shield and spikes body 0 | Bands: front/right/back all `hunter armor`, left `hunter shield`; **skin in no band** | Weak spot missing: back hits count as armour, no Hunter headshot (not listed as a gap anywhere; FULL_GAME_PLAN.md:269 "Hunter: back weak point" undone). `GP_HEADSHOT_EXTENT 1` would make skin count from every side: wrong | bands baked by the weapons/body exporter, `gameplay.c:310` shape (0.90 vs tag 0.8) |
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
