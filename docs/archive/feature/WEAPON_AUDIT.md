# Phase 6 weapon trigger audit (a10)

OpenCE trace:

- `source/units/units.c:unit_update` passes player controls to `weapon_owner_update` (line 6025); `source/items/weapons.c:weapon_owner_update` stores trigger input.
- `source/items/weapons.c:weapon_update` calls `weapon_trigger_can_fire_again` from its idle-trigger state (lines 3273-3299). That function gates shots using `TICKS_PER_SECOND / rate_of_fire` and `idle_ticks + 1` (lines 1935-1979). `weapon_trigger_recover` resets idle ticks after a shot (lines 1672-1688). `source/cseries/cseries.h` defines 30 ticks per second.
- The Xbox a10 `weap` tags, read with `tools/assets/halotags.py`, give pistol 3.5 rounds/s and assault rifle 15 rounds/s. Neither primary trigger has the latched flag. At 30 ticks, held-fire shots therefore separate by 9 and 2 ticks respectively.

The port previously used 0.17 s for pistol and 0.10 s for rifle. Phase 6 set 0.30 s and 2/30 s; since M1 (below) `weapon.c` computes the cooldown from the `weapons.bin` rate of fire, which gives the same 9 and 2 ticks. A tiny cooldown epsilon prevents floating-point frame-step error from delaying an exact 30 Hz boundary by one frame. `tests/weapon_test.c` checks first shot and the next 9-tick/2-tick gates; host compile/run passed.

Dreamcast adaptation: this port advances weapons with capped render-frame `dt` and emits at most one shot per frame. OpenCE uses fixed 30 Hz ticks. At unstable frame rates the elapsed cadence can differ; this patch matches the source gates at 30 Hz without changing the wider simulation loop. SH4ZAM checked; this change adds scalar timer arithmetic only, for which its vector/matrix routines have no equivalent.

## M1 (2026-10-15): weapons from the tags (`weapons.bin`)

Before M1 `weapon.c` hard-coded two weapons (magazine, reserve, reload 2.2/2.5 s, range 80/55, damage 25/10) and `level.c`
hard-coded their sounds. Now `tools/assets/export_weapons.py` (`--map`, default a10; `build_map.py` runs it for every other map)
flattens a map's tags into `assets_build/<map>/weapons.bin` (DCWP version 2 at M1, 3 since W1, 4 since the 2026-10-17 difficulty work (last section); layout in its header, records static-asserted in
`src/weapon.h/.c`; the `weapons.json` beside it is a PC-only review copy) and the runtime reads every number from the current map's
file. The values below are a10's:

- **Weapons** (record index = `WPN_*`): pistol 2136, assault rifle 1164, plasma pistol 2747, plasma rifle 2512. Vehicle weapons are
  left out. Per weapon: magazine, heat and age (battery), first person reload/ready/overheat animation frames and sounds, HUD
  interface, ammo box, pickup message. Per trigger: rate of fire and its ramp, error, charging, heat/age per round, projectile
  (speed, range, damage) and up to two firing effects with their sounds.
- **OpenCE trace** (`items/weapons.c`):
  - `weapon_trigger_can_fire_again` :1935: `idle_ticks + 1 >= 30 / rate * (1 + age * penalty)`. The port's cooldown is
    `ceil` of that (pistol 9 ticks, rifle 2, plasma rifle 5 ramping to 3 (4 once the battery is used)).
  - `weapon_trigger_fire` :2591: rounds per shot, heat and age per round, misfire chance past `age misfire start`, firing effects
    in turn; no rounds: the empty effect and the trigger locks until released (:2727, :2843: one dry click per pull).
  - `weapon_update` :3077: heat falls `heat loss rate` per second (less with age), not while a charge is held; overheated at the
    threshold until the heat drops below the recovery threshold.
  - `weapon_trigger_begin_firing` :2864 and the charging states :3325: a two-trigger weapon with a charging time (plasma pistol)
    charges on press; letting go early fires trigger 0, holding 18 ticks charges, release fires trigger 1 (`release_charge`).
  - Reload :1713 / :1524 / :1351: the timer is the first person reload animation's frame count, finishing when `state_timer - 1`
    reaches 0 (pistol 66 ticks, rifle 86: it was 2.5 s); an empty magazine reloads on its own once the recoil (pistol 5 ticks) is
    over (:3277).
- **Changes a player notices:** rifle reload 2.87 s (was 2.5), bullet range 40 world units (projectile `maximum range`; was 80/55),
  the rifle's own dry-fire sound 1382, ammo boxes give their magazine object's rounds (pistol 120, rifle 240; was 12/60), a grenade
  pickup gives one (players.c:4330; was 2), and enemy shots play their own weapon's fire sound (plasma 2596; was the pistol for all).
- **Actors:** `weapons.bin` also holds the 14 a10 actor variants (weapon, hand marker of the `stand` seat's weapon class, grenade
  type and count, drop values, dialogue). `populate_actors` gives each actor its variant's weapon and grenades (`actors.c:2440`
  actor_customize_unit; the count is drawn from the spawn id instead of a random seed, so a revisit gives the same count). An
  unarmed actor (crew without a weapon, the captain) never senses or shoots; the 8 security crewmen with pistols now fight.
- **Pickups** are matched by model tag against the scenario palettes (`weapons.bin` items) instead of the tag name. The over shield
  and other powerups are still not picked up (the name match never recognised them either).
- **Dreamcast adaptations:**
  - Plasma bolts are not fired yet: the weapon logic (heat, battery, charge) runs and is tested, but a bolt needs the projectile
    pool (phase W4 of the weapon expansion, docs/ROADMAP.md). Bullets stay hitscan: a projectile at 10 world units per tick (300 per second) crosses any a10 room in a tick or two
    (`HITSCAN_VELOCITY` 5 in `export_weapons.py`).
  - `weapon_damage` takes the middle of the damage range (OpenCE rolls it, `damage.c:1486`); a10 bullets have lo = hi.
  - The plasma first person rigs are not loaded yet (`FP_KINDS` 2 in `level.c`): they need anims.pak entries and the RAM budget (phase W6).
  - Timers still step with the capped frame `dt`, as before.
- **Tests:** `tests/weapon_test.c` (cadence, reload, auto reload, dry fire per pull, the file against the built-in table, plasma
  heat/charge/battery/cadence) and `tests/gameplay_test.c` (armed/unarmed actors, grenade and per-kind ammo pickups) now run in
  `tests/test_weapons.py`, with the `weapons.bin` values checked against the a10 tags.

## M2 (2026-10-15): actors hold their weapons

Every armed actor shows its variant's weapon at the hand marker, as a card (docs/archive/graphics/IMPOSTORS.md, held weapons). It stands and walks
in that weapon's class: the marine rifle class, the crewman pistol class, the elite and grunt plasma class. Unarmed crew and the
captain use the unarmed class.

## W1 (2026-10-16): weapons.bin version 3 (data only)

Phase W1 of the weapon expansion ([plans/weapons/SPEC.md](WEAPONS_SPEC.md), [ROADMAP.md](../../ROADMAP.md)). It changes the file and
its loader, not the player's behaviour: nothing reads the projectile or response tables yet (W4, W5), and the player can still only
pick up the first four kinds (`WPN_PLAYABLE` in `level.c`; lifted in W7 once the rest was built). a10 plays as before. (Superseded by DCWP version 4, which the loader now requires: see "Difficulty, enemy fire and headshots (2026-10-17)" at the end.)

- **What changed.** Every map's `weapons.bin` has eight weapon records in `WPN_*` order: pistol, assault rifle, plasma pistol,
  plasma rifle, sniper, shotgun, rocket launcher, needler. A weapon the map lacks is a zeroed record with `tag` NONE and no
  triggers (a10 has the first four; c40 and d20 have all eight). New in the file:
  - a **projectile block** (`wpn_projectile_def_t`, one per distinct projectile tag the player weapons, the matg grenades and the
    actors' weapons use) and a deduplicated **material response block** (`wpn_response_t`);
  - twelve first person slots per weapon (adds put-away 11 and the shotgun's enter / exit-empty / exit-full 23-25), zoom levels and
    magnification range;
  - per trigger a `projectile_def` index (was the tag index), per grenade the same, per actor variant an `ai_trigger` (the first
    trigger of its weapon; the triggers of weapons that are not player kinds, such as the fuel rod and the sentinel beam, are
    appended after the player ones) and the unit's `grenade_velocity`.
- **OpenCE evidence** (source `<OpenCE checkout>/source`; checked against the `halotags` view of c40,
  d20 and a10 tag values):
  - `items/projectiles.c projectile_new` :521-562: the detonation timer is `1 / (seconds * 30)` ticks (the lower bound alone with
    "max time if attached"), 0 under one tick; the arming delta is `1 / (arming * 30)`, 0 under one tick. Exported as
    `arming_delta`, `timer_delta_lo/hi`.
  - `projectile_calculate_deceleration_from_distances` :1110 and `projectile_calculate_deceleration` :1165-1214:
    `decel = (v0^2 - vf^2) / (2 * (range_hi - range_lo))` (0 when the velocities or the range match), `decel_timer_delta =
    range_lo / v0` (0: the timer starts at 1), `max_dmg_dist` is the *water* upper bound even in air (:1197, kept). Exported as
    `decel`, `decel_timer_delta`, `max_dmg_dist` (the runtime uses them in W4).
  - `projectile_update` :757 divides the guided angular velocity (stored as rad/s) by 30: exported as `guided_rad_per_tick`.
  - `physics.c:287` global gravity 0.0035651792 world units per tick squared, times the air gravity scale: `grav_per_tick2`.
  - `projectile_collision` :1579-1589 and `projectile_definitions.c:26`: a material past the projectile's response count uses
    `default_projectile_material_response`, all zero and disappear. The sentinel beam has 31 responses and the others 33; the
    exporter pads every projectile to 33 with that zero response.
  - Responses: default / potential action disappear, detonate, reflect, overpenetrate, attach (:1591-1800), taken from the tag's
    option order. The exported area damage is the detonation effect's first damaging `jpt!` (radius pair = falloff / cutoff,
    `damage aoe core radius`), which gives the rocket its 80 / 300..330 damage inside 0.5 to 2.0 wu (core 0.6); before this the
    rocket exported no damage at all.
  - Grenade throw speed `unit.grenade_velocity / 30` per tick (`units.c:11917`): exported per variant (cyborg 10 wu/s, elite 15,
    sentinel 5). The matg `grenade_origin` (0, 0.05, 0) is not in the file; W4 hard-codes it with this citation.
- **Dreamcast departures and adaptations:**
  - `HITSCAN_VELOCITY` goes from 5.0 to 4.0 wu/tick so the shotgun's 15 pellets (4.667) stay hitscan instead of becoming 15 pool
    entries per shot. Every shipped bullet (pistol 10, AR 10.8, sniper 33.3, sentinel beam 40) was hitscan already and still is;
    plasma bolts, needles, rockets and grenades are slower than 1.7. Difference from OpenCE: pellets are instant (W5 applies the
    distance damage scale to make up for their range loss).
  - Record sizes differ from the spec's estimates because the arithmetic there did not add up: weapon 200 B (not 192), projectile
    196 B (not 160), grenade 68 B. Header 48 B and trigger 192 B as specified.
  - Table limits (checked by the exporter and the loader): 32 triggers (c40 uses 12), 24 projectiles (13), 64 responses (36).
  - Actors that carry a sniper, shotgun, rocket launcher or needler (the flood variants, the elites with needlers on b40 and c10)
    now take that weapon's real trigger data instead of the unknown-weapon default. Rocket and needler are not hitscan, so such an
    actor fires like one with a plasma weapon does today (no projectile pool yet).
  - `hud_game.c` loads the HUD chain of all eight kinds (`MAX_BLOBS` 32 to 64); the four new HUD interfaces are in `tags.pak`.
- **Not verified in game.** The tables are checked against the tag values (`tests/test_weapons.py`, `tests/weapon_test.c`) and used by
  the projectile code below (W2-W8); the user has not booted a build with them.

## W2-W8 (2026-10-16): the eight player weapons, the inventory, the projectile pool

Everything below is coded, host tested (`tests/weapon_test.c`, `tests/gameplay_test.c`, `tests/test_weapons.py`) and in the dev image
`out/halo-dce-dev.cdi`. **None of it has been booted by the user**: the game-side behaviour (swap prompt, drawing, feel) is untested
on hardware. OpenCE sources are under `<OpenCE checkout>/source`.

### W2 Two weapons (`weapon.c`, `weapon.h`)

- **OpenCE evidence.** `units/units.c` `MAXIMUM_WEAPONS_PER_UNIT` 2; `unit_approve_weapon_swap` :1941 (a kind not carried is
  swappable; a carried kind only if it is the one in hand, its battery is used and the pickup's is fresher); `unit_drop_selected_weapon`
  :7743 and `weapon_can_be_fired` weapons.c:1464 (a spent battery, age >= 1, is deleted instead of dropped);
  `unit_add_weapon_to_inventory` :8414 mode "starting" (the new weapon is the one in hand); `weapon_magazine_finish_reload` :1524 and
  `weapon_magazine_start_reload` :1713 (rounds reloaded per cycle, the next cycle starts while rounds remain, the magazine flag
  "wastes rounds" is clear and no trigger is held; a shotgun's first cycle plays the enter animation, the rest the shell animation).
- **Built.** `weapon_has/count/can_autopick/can_swap/take/drop_current/refill`; `weapon_give` stays for starting profiles and now
  refuses a third weapon; `weapon_pickup_room` is 0 when two are carried. Ready lockout is the ready animation (`fp_ticks[READY]`:
  pistol 35, plasma pistol 14, others 22-29 ticks), was a flat 0.25 s. The reload chain loads one shell per cycle for the shotgun
  (12 shells, 15 + 11 x 11 ticks); holding the trigger ends the chain after the cycle in progress.
- **Adaptation.** The storage stays `slots[WPN_TYPES]` with an `owned` flag (at most 2 set) instead of `inv[2]`: the behaviour is the
  two-slot inventory, the layout keeps every `level.c` call site and the checkpoint copy as they were.
- **Behaviour change a player notices on a10:** switching weapons now locks the weapon for its ready animation (the pistol 1.2 s) as
  OpenCE does, god mode refills every carried weapon instead of adding a rifle.

### W3 Pickups, swap, drops

- **OpenCE evidence.** `game/players.c` :4261-4360 (autopick when a slot is free; otherwise `_player_action_result_swap_for_weapon`
  with the hud state message "swap_weapon", `hud.c` :471), `player_handle_weapon_swap` :3768 (drop the weapon in hand, add the new
  one, unzoom), `weapons.c` :1080 (a same-kind weapon on the ground gives its rounds and stays until empty), `actors.c` :2440
  `actor_customize_unit` (drop weapon loaded / ammo ranges), `weapons.c` :1330 (a battery weapon's loaded amount is 1 - age).
- **Built.** Weapon pickups carry their magazine (`loaded`, `GP_LOADED_FULL` for a placed weapon) and battery age; `amount` is
  reserve + 1 so a weapon with no spare rounds still exists (plasma weapons were un-pickable before: their reserve is 0).
  `gameplay_nearest_weapon`, `gameplay_remove_pickup`, `gameplay_spawn_weapon_pickup`. In `level.c`: a weapon walked over is taken
  when `weapon_can_autopick`, drained for ammo when its kind is carried, otherwise offered with the swap prompt; the reload button held
  7 ticks swaps (a tap still reloads), the dropped weapon lies 0.3 wu ahead on the ground (model_tag 0, persistent id, restored with
  its rounds after a BSP load). Dead actors drop their variant's weapon (a player kind) with a random share of its magazine or battery
  and spare rounds from `drop_loaded` / `drop_ammo`; an unarmed actor drops nothing (was always a pistol ammo box).
- **Departures.** The swap prompt names the weapon from the item message strings instead of drawing OpenCE's messaging icon
  (`hud_game_swap_prompt`). Dropped weapons are drawn as the weapon's card (the actors' held-weapon atlas) flat on the ground; a kind
  whose model is not in the BSP (the player picked it up elsewhere) is not drawn, the swap prompt still finds it. A drop has no arc.
  The prompt reach is 0.9 wu (OpenCE's action search is a facing test; the port keeps the pickup radius style).

### W4 Projectile pool (`gameplay.c`)

- **OpenCE evidence.** `items/projectiles.c`: `projectile_new` :521, `projectile_update` :665 (timers, "after first bounce" falls
  through to "when at rest" :697, homing :753, deceleration :822, gravity :872, range :885, collision loop :918),
  `projectile_collision` :1501 (damage scale, response choice with the potential response, overpenetrate :1645, reflect :1675,
  minimum velocity, at rest, attach :1800 with the six-needle count), `projectile_detonate` :1337 (super combine :1357-1418,
  attached damage to the parent :1449); `objects/damage.c` :2369 (area damage scale, line of sight, owner / friends flags).
- **Built.** One pool of 64 (`GP_MAX_PROJECTILES`) replaces the 8 grenades: player shots, actor shots, thrown grenades. Frag:
  10 wu/s throw, arming 1.5 s, timer 0.5 s once at rest, reflect 0.7/0.8 on stone; plasma grenade: 2 s, sticks to units; rocket:
  300-330 inside 0.5 wu, 80 at the 2.0 cutoff; needles home, stick, and the seventh in one body makes one 60-damage super explosion
  of radius 1.0 plus 10 per needle to the parent; plasma rifle bolts retire at their final velocity. Selected grenade type
  (`ACT_SWITCH_GRENADE`, HUD count and icon follow it, auto switch when empty). World traces carry the surface normal
  (`world_trace_n`: BSP or door panel, whichever is first).
- **Departures (also in the SPEC list).** Up to 3 collisions per projectile per tick (OpenCE 10) and hitting the cap does not
  detonate; 16 world traces per tick, a projectile over budget waits and next tick moves the missed time in one segment (those
  that waited go first); one swept trace replaces OpenCE's 3 lines; area line of sight is the direct ray plus one ray offset by
  the core radius instead of 8; the world surface is always stone, actor materials come from a fixed table; at most 2 detonations
  per tick, the rest wait; the homing wander is a deterministic function of tick and projectile; no material damage multipliers
  (the jpt! tables of grunt / elite shield / hunter armour are not applied: every body takes the base damage); allies take explosions
  only with friendly fire on (the port's earlier rule, OpenCE hurts them unless the flag says not); the player's own blasts hurt the
  player; a projectile cap of 3 per actor. The projectile code uses hand-written cross / dot in `rotate_about`: with
  `shz_vec3_cross` and `shz_vec3_dot` beside the sine and cosine the toolchain's sh-elf-gcc dies with an internal error
  (`gen_reg_rtx`); SH4ZAM has the operations, the compiler cannot build that function with them.

### W5 Player firing

- `weapon_shot_directions` (weapons.c :2514-2556 `trigger_create_projectiles`): `projectiles_per_shot` directions each turned by a random
  angle between the trigger's inner error and `lerp(error_lo, error_hi, error ramp)`; no error when zoomed with the "use error when
  unzoomed" flag (the sniper). `gameplay_hitscan_def`: damage by distance (`s = 1 - clamp((d - lo) / (hi - lo))` from the damage range:
  pellets full to 1.5 wu, the minimum at 3.0), overpenetration of flesh (AR, sniper, up to 3 bodies), impact fx for every pellet.
  Projectile triggers (plasma, charged bolt, rocket, needle) enter the pool at the camera, homing on the aim-assist target.
  Unzoom: reload, hit on the player, grenade throw, pickup / swap, weapon switch. The sniper zooms 2x then 8x from its tag.
  Sniper night vision (flag 0x4000) is not implemented.

### W6 First person rigs

- `convert_anims.py`, `build_a10.py`, `build_map.py` and `fp_rigs.py` produce a gun model, a hands rig and a graph per weapon the map
  carries (c40 and d20 hold all 8: 1.03 MiB; limit 1.25 MiB, `FP_LIMIT`). `level.c` loads all of them at BSP load (`FP_KINDS` 8,
  the hands' mesh loaded once and shared, each weapon's hands a copy over its own rig; `MAX_GRAPHS` 48). `fp_weapon.c` gained
  secondary fire, overheating / overheating again / overheated / overheated exit and the shotgun enter / exit empty / exit full
  states, driven by `viewmodel_update` (OpenCE `first_person_weapons.c` :946, :1015, :1479-1560). No put-away: OpenCE readies the new
  weapon at once. Nothing is read from the disc during play.
- Not done: OpenCE's `charged` / `overcharged` first person states, the per-BSP fallback of D5 (the build checks the per-map budget
  only), throw / melee first person animations (those stay M3).

### W7 Drawing

- Projectiles are drawn from the pool (not as particles): plasma bolts as additive streaks in the exported light colour, the
  charged bolt larger, needles as magenta streaks that pulse once stuck, the rocket as a bright head with a smoke puff every other
  tick, grenades as sprites (frag: a dark ball, plasma: a pulsing blue glow). AR and sniper rounds leave a 0.07 s tracer.
  Explosions use the projectile's damage cutoff radius. The four particle sheets are resolved by tag path per map (`fx_set_sheet_tag`;
  a10's tag indices were hard-coded, so every other map used the wrong bitmaps). Rocket trail puffs (src/fx_trail.h) share the one FX particle ring with blood and impacts: at the 32 tier two rockets fill about half of it.
- **Energy shots (2026-10-29, `src/energy_glow.h`, `src/needle_shape.h`, `level.c` draw_energy_shot / draw_energy_trail / draw_streak / draw_plasma_floor).** The entry above is superseded for the needler and the plasma bolts. One path, her pick (variant A: a fatter additive ribbon with a soft halo): a CORE quad (the CE width, at least 2 px half width, the shot's colour mixed 0.6 toward white), an additive HALO quad on the same axis (2.5 x the core, at least 4.5 px half width, the shot's colour) and a TIP glow at the head (the halo's size). The colour is the only difference: the needle's pink `0xffc060b8`; a bolt its own exported light colour (`d->light_rgb565`; pistol and rifle each carry theirs). OpenCE draws the needle's model (`items/projectiles.c:1021-1034`) and its contrail (`render/render_contrails.c:185-231`: 0.04 wu white at the head fading to 0.008 wu, halved at `:264`); a bolt is a streak of its tag's size. Neither has a halo or a tip: those are DEPARTURES (Dreamcast, no shaders, 480p). The core is the flash sprite, so the needler's own map is no longer drawn (0 VRAM).
  END-ON (a shot flying straight at the camera, projected axis under 0.5 px) is a round glow at the middle, never a stick. The old fallback forced a vertical width normal: a 3 px vertical stick for a flying needle or bolt within about 2-10 deg of the view axis, and for the stuck pulse, the charge flare and the grenade glow (head equals tail). `draw_streak` now draws the same round glow there, at least 1.5 px half width.
  A flying needle has a contrail: the head and three history points, one every 6 ticks (0.6 s, 2.4 wu at 4 wu/s), three tapered additive quads, full width 0.040 -> 0.008 wu (half 0.020 at the head). A stuck needle keeps the direction it flew (its velocity is zeroed, `:1831-1832`) and has no trail.
  Gates (verts left of the frame's list): the core while more than 12; the halo, the tip and the contrail while more than 400 (they go first). A full shot is 12 vertices (core 4, halo 4, tip 4), 8 without the tip; a flying needle adds its contrail, 12 more (three quads), so 24, and 64 flying needles = 1536 (a stuck one has no contrail: 64 stuck = 768). VERBOSE row `ENERGY` (shots, verts, drops by gate); the VB row cap rose from 45 to 50 so the row is not the one cut.
  The plasma floor light (two slots) takes the same colour path: the shot's colour scaled by the fraction left.
  Needle pop (2026-10-29): a needle that detonates draws `fx_needle_detonate` (flash, 5-8 spikes, smoke, scorch on a structure; 8 particles at the lowest PARTICLES tier), OpenCE `projectiles.c:1434-1450`. A needle that hits the world gets an approximate spark (`:1578-1613`). Parent dies: only a carrier, infection form or sentinel detaches its needles and detonates them one tick later (`projectiles.c:435-449`, called from `object_destroy`, `damage.c:610-652`); an ordinary death keeps them on the corpse (`damage.c:555-568`). The kind list is a GUESS: OpenCE also destroys an object when `body_vitality` falls under a tag threshold (`damage.c:1354-1358`) and those tags were not checked. Needles still do not ride the struck body node (`:1837`; the port keeps a feet-frame offset; a node index would need a `gameplay.h` struct change), a departure. The player's own needles do not super-combine in the campaign (`:1379-1380` needs a running game engine and the campaign has none), which the port matches. `GP_EVENT` bit 13 is shared by three separate events (needle body hit, `BODY_IMPACT` potential, `PROJECTILE_WATER` player-fired); they never meet in one handler.
  FIREFIGHT: the core is FFB_SIZE_K wider (src/ff_bullets.h), with no white core of its own.
  FIREFIGHT's flat streak (`draw_solid_streak`, held weapons and loot sprites) follows the same end-on rule since 2026-10-30: under 0.5 px projected length it is a square of the streak's half width at the middle, not the forced vertical stick (untextured, so a square, not the round glow).
- Departures: grenades and the rocket are sprites, not their models (the models are not in the pak budget); the plasma grenade HUD
  uses `ui\hud\plasma_flare`.

### W8 AI projectiles (`GP_AI_PROJECTILES 1`)

- Actors whose weapon trigger is not hitscan (plasma pistol / rifle, needler, fuel rod) fire into the pool: `projectiles_per_shot`
  shots, homing on their target, the weapon's rate of fire sets the next shot. **Changed 2026-10-17** (see "Difficulty, enemy fire and
  headshots"): the shots leave through the OpenCE burst aim model (projectile and burst error, difficulty rows, burst origin and return), at
  most `GP_AI_MAX_IN_FLIGHT` (now 8, was 3) in flight per actor, and the damage goes through the one OpenCE damage chain (actv weapon damage
  modifier, enemy damage, material modifiers). The old difficulty scale `0.65 + 0.25 d` and the hitscan accuracy roll `40 + 12 d` are gone: hitscan
  weapons (pistol, rifle, sniper, shotgun, the sentinel beam) use the same burst model and a miss is geometry. `GP_AI_PROJECTILES 0` still
  sends every actor shot as the flat hitscan fallback ray, but through the same burst model and chain.

### Tests

`tests/weapon_test.c` (inventory, swap rule, drop, ready lockout, shotgun chain, shot directions, v3 tables, corrupt blobs),
`tests/gameplay_test.c` (weapon pickups, grenade throw / bounce / blast falloff, plasma bolt life and damage, trace-budget deferral,
eviction, hitscan overpenetration, rocket radius, needle super combine, charged bolt homing, AI shots), `tests/test_weapons.py`
(weapons.bin of all maps), `tests/test_fp_rigs.py`.

## M4 (2026-10-16): death, ping, fire overlay, corpses, player death

(2026-10-19: scenario bipeds placed dead, `units.c:4769 unit_place`, are bodies of the same pool with `corpse_t.placed`: [docs/archive/campaign/CAMPAIGN_RUNTIME.md](../campaign/CAMPAIGN_RUNTIME.md) "a30: things that did not spawn".)

Status: coded and host tested; goes into the dev image at the next rebuild, waiting for the user's boot test. Nothing here was run in game
or on hardware; the SH4 cross compile was a `-fsyntax-only` check of `level.c`, the new modules were compiled on the host. Paths below are
relative to `OpenCE/source`. CONFIRMED means read in code or dumped from the a10 tags (`tools/assets/halotags.py`); HYPOTHESIS means inferred.

- **OpenCE trace.**
  - Kill chain: `objects/damage.c:object_damage_body` :1158 (`current_body_damage` and `recent_body_damage` += damage / max vitality,
    clamped to 1.0, :1211, :1295; vitality < 0 calls `object_deplete_body` :549, which sets `_object_dead_bit`), `object_damage_update`
    :2129 (the fractions fall 1/60 per tick, `recent` from tick 60), `object_damage_shield` :930-995 (a shield that holds sets
    `current_shield_damage` 1.0; the hit that breaks it sets `shield_depleted`, which forces a hard ping), `object_damage_aftermath` :1026
    -> `units/units.c:unit_damage_aftermath` :6955-7292. Order: `unit_ping_animation` -> sound -> `ai_handle_death` -> `unit_died` :2743
    (deletes the actor, `object_set_garbage`, `player_died`, drops items). The body is the persistent biped object with no actor.
  - Clip choice: `units.c:unit_ping_animation` :6509-6953; decision :6542-6586 (killed: hard if `hard_death_threshold > 0` and
    `current_body_damage` is above it; not killed: ping if body or shield damage is above `soft_ping_threshold`, hard if body is above
    `hard_ping_threshold`, no `> 0` guard, so threshold 0 means any damage; the `resists pings` unit flag vetoes a hard ping unless the damage
    pings resistant units, a shield break forces it: callers :7090-7150). Table: `models/model_animations.c:build_damage_animation_index` :365
    = `((type*4 + dir)*11 + part)`, type {s-ping, h-ping, s-kill, h-kill}, dir {front, left, right, back}, part {gut 0, chest 1, head 2,
    l-arm 3, l-hand 4, l-leg 5, l-foot 6, r-arm 7, r-hand 8, r-leg 9, r-foot 10}; the entry heads a permutation chain,
    `animation_choose_random_permutation_internal` :692-749 (first clip with `random <= weight`, else `next`).
  - Direction (CONFIRMED: `damage_data.direction` is the damage's **travel** direction, source -> target): `items/projectiles.c:1566`, `:1625`
    (projectile velocity), `damage.c:2579` (area damage: epicenter -> victim centre), `units.c:9257` (melee: the aiming vector),
    `projectiles.c:1459` (attached: the projectile's forward). `units.c:7126-7186`: angle = `math/real_math.c:signed_angle_between_vectors2d`
    :2158 of the 2D damage direction against the unit's forward (acos of the dot, negated when the cross is negative); |angle| < 0.7853982
    back, |angle| > 2.159845 front, else angle > 0 left, else right. A shot along the unit's facing is therefore BACK. A zero direction
    (act-of-god kills: `damage.c:1999-2043`) leaves `direction_valid` false and the angle 0, so BACK, part NONE = 0, no facing snap.
  - Facing: `units.c:6938-6986` (`unit_align_facing` :9309), for a hard ping or a kill, unless the unit has `don't reface during pings`:
    back v, front -v, left (-v.y, v.x), right (v.y, -v.x), v = the damage direction. The direction falls back to FRONT when the chosen
    clip is the front entry's chain (:6837-6872).
  - Playback: one-shot with `object_start_interpolation(unit, 3)` (:6804) for a ping or a kill; an ordinary state change blends **6** ticks
    (`unit_animation_compute_interpolation_frame_count` :10027-10050, also a hard ping's return to its desired state :10440-10450); the
    blend weight is (index + 1) / count, index + 1 per tick (`objects/objects.c:3990`, `model_animations.c:758`, restart rule
    `objects.c:1490-1514`). A dying unit holds frame **count - 2**, not count - 1 (`animation_update_internal` :481-554 returns "will
    restart" at count - 1, then `units.c:10398-10438` does `--frame_index` and sets `ignore_translation`; CONFIRMED by the arithmetic).
    `biped_start_limp_body_physics` runs only after that (`bipeds.c:708-730`).
  - Root motion: `units/bipeds.c:biped_update_moving` :3535-3774 reads the current base clip's `frame_info` while `ignore_translation` is
    clear (dx forward, dy left, dz, dyaw radians; types 1 = dx dy, 2 = dx dy dyaw, 3 = dx dy dz dyaw), **world units per 30 Hz tick**, as the
    unit's velocity with unlimited acceleration; it runs before `unit_update_animation` in a tick, so frames 0..count-2 apply once each and
    the last never. A player-physics biped (the cyborg) has dx dy overwritten by its throttle (:3762-3834): its body does not slide.
  - Soft ping: an **overlay** (the s-ping clips are overlay clips), started at frame 0 with no state change, facing snap or blend
    (:6628-6679); a new one is ignored while the old one's frame is at or below `soft ping interrupt ticks` (:6630); applied by
    `units.c:unit_preprocess_node_orientations` :11368-11376 -> `model_animations.c:overlay_animation_apply` :1101 (rotation = overlay *
    base, translation added, full weight); advanced and cleared at :10300-10310 when the counter reaches count - 1 (frames 0..count-2
    show). Death does not clear it (`unit_died` :2844 clears only the weapon overlay). Hard ping: state 23, `unit_animation_state_interruptable`
    :7965, gate `hard ping interrupt ticks`; non-looping, back to the desired state when the clip ends.
  - Thresholds (CONFIRMED, a10 tags): table below. Interrupt ticks are `(int)(seconds * 30)`, checked on every bipd of a10, a30, b30, c10, c20,
    d20 with no mismatch (a hunter's 0.25 s is 7).
  - Fire overlay (CONFIRMED): `items/weapons.c:weapon_fire` :2802 -> `weapon_set_state` :2249 (recoil states accept only `new >= old`,
    :2225) -> `units.c:unit_handle_weapon_state_change` :3590-3637 (primary recoil = overlay action 1, secondary 2, charged 3 / 4, chamber
    5 / 6) -> `unit_animation_start_overlay_action` :3517-3588: needs `new >= current`; refused in hard ping, dying, dying airborne, seat
    entry and exit, ai impulse, melee x3, grenade throw, resurrect x2, leap start and leap melee (:3527-3540); the clip is the weapon
    type's animation slot of the unit's **current seat** (overlay action 1 = slot 4 fire-1, 2 = slot 5, 3 = 6, 4 = 7, 5 = 2 chamber-1, 6 = 3;
    the enum in the code is mislabelled, the antr dump confirms 4 = fire-1), permutation by `animation_choose_random_permutation_internal`.
    Advance and clear :10454-10485: cleared on "will restart" or "looped" unless `unit_animation_overlay_action_loops` (:7951) holds, which
    is true only for the states turn right and move front, so the recoil overlay **loops while a unit walks forward or turns right**
    (CONFIRMED as code; that retail does the same is HYPOTHESIS). It is applied after the action animation and before the soft ping
    (:11358-11366), inside the blended pose. The `alert` seat has no fire clip in the marine, elite, grunt and cyborg graphs, so an AI in
    the alert seat plays none. a10 clips: marine ar fire-1 139 (4 frames) / fire-2 140 (15), sg 158 (14), hp 124 (12); elite pistol 100 (6);
    grunt pr 82 (9), pp 80 (9), ne 79 (8); cyborg ar 163 (4), hp 143 (9), rl 133 (25); jackal 65 (6). Elite rifles, needler and sword have none.
  - Weapon drop: `units.c:6853-6870`: `weapon_drop_delay_ticks = max(1, random_range(n >> 2, (n >> 1) + (n >> 2)))` with n the clip's frames, 0
    when `instantaneous_acceleration >= 2` (stored in a signed char); `random_range(lo, hi) = lo + (((hi - lo) * u16) >> 16)`, so `hi` is
    exclusive (`math/random_math.c:202`, CONFIRMED). Other items drop at the death (`ai/actors.c:actor_died`, `units.c:2707`).
  - Corpse lifetime: `objects/objects.c:4261-4409` collects garbage only under pressure (50 active garbage objects per 16 players triggers it,
    target 30), invisible bodies first, oldest first, never one a player can see. Dead bipeds are out of walking collision
    (`physics/collisions.c:1802`, `physics.c:1339`), aim assist (`game/aim_assist.c:431`), the motion sensor (`interface/motion_sensor.c:981`),
    nav points, AI props and door opening (`devices/device_machines.c:247`); projectiles and hitscan still hit them (`collisions.c:1678` has no
    dead test).
  - Player: `units.c:unit_died` -> `game/players.c:player_died` :807-832 (`dead_unit_index = unit_index; unit_index = NONE`; the weapon, HUD
    and input stop that tick), `players.c:5277-5285` `players_update_after_game` -> `main/main.c:main_lost_map` :930 ->
    `main_lost_map_private` :2169 / `main_death_timer_expired` :2145-2166: the timer counts game ticks (not while paused) and expires on the
    **92nd** 30 Hz update, then `game_state_revert` (no checkpoint: `main_reset_map`). `game/game.c:game_tick` :330-403 is not gated by the
    death, so AI, scripts and the body's clip keep running. `game_safe_to_save` :533-600 is false while any player is dead. Nothing in the
    source draws "You died", a fade or a red rectangle.
  - Dead camera: `camera/dead_camera.c` (:73-77 constants, `dead_camera_new` ~:84-118, `dead_camera_update` ~:121-157), `camera/director.c`
    :683-746, `camera/observer.c` :712-976 (a quintic fit per parameter) and :1038-1261 (`observer_check_penetration`, 0.02 spare),
    `objects/objects.c:3085` (the focus: `bounding_sphere_center`, node 0 `bip01 pelvis` times the bounding offset (-0.02, 0, 0)). Draw order of
    the local random seed (LCG 1664525 / 1013904223, `real_seed_random` = u16 / 65535, inclusive): distance 2..6, yaw 0..2 pi, pitch
    -(0.47123894..1.0995574) (27..63 degrees down); FOV 70 degrees; `dead_timer` 3.0; the first frame (`timer == 3.0` exactly) snaps the
    distance to 0.5; the focus snaps to the body every frame; the camera takes no look input. `interface/hud.c:1507-1514` draws the weapon
    panel, unit panel, nav points and damage indicators only while the player has a unit (messages and the motion sensor tick go on);
    `first_person_weapons.c:672` shows the viewmodel only in first person.

| biped (antr) | soft | hard | hard death | soft ticks | hard ticks | max body / shield |
| --- | --- | --- | --- | --- | --- | --- |
| marine_armored, _unarmed, crewman (marine 239) | 0 | 0 | 0.4 | 0 | 9 | 50 / 50 (crewman 25 / 0) |
| elite (2438) | 0 | 0.3 | 0.3 | 0 | 15 | 100 / 100 |
| grunt (2664) | 0 | 0.25 | 0.4 | 0 | 6 | 40 / 0 |
| cyborg, the player (1393) | 0 | 0 | 0 | 9 | 0 | 75 / 75 |
| captain (413) | 0 | 0.5 | 0.4 | 12 | 9 | not read |

Threshold 0 means any body damage hard pings a marine (the shield absorbs first, so a shield-only hit soft pings; a shield break forces a hard
ping). The cyborg never hard kills (`hard_death` 0) and has no h-ping clip. No a10 biped has `resists_pings`, `does not reorient` (the hunter
and the wounded marines only) or `no dying airborne`. Other maps differ inside one graph (jackal vs jackal major hard ticks 6 vs 9; marine
vs captain_fatigues hard 0 vs 0.5; grunt vs grunt specops hard 0.25 vs 0.3), so `DCDA` stores one row per biped tag and the lookup falls
back to row 0.

- **Collision node -> damage part (CONFIRMED, not used).** The map exists in the cache: the collision node field `name thing` at node offset
  50 is OpenCE's `collision_node.runtime_damage_part` (`physics/collision_bsp_definitions.h:94`, read at `damage.c:1728`), identical for
  marine, crewman, elite, grunt and cyborg: pelvis and spine = 0 gut; spine1 = 1 chest; neck, neck1, head, mandibles = 2 head; l clavicle and
  upperarm = 3; l forearm and hand = 4; l thigh, calf, foot, horselink = 6; r clavicle and upperarm = 7; r forearm and hand = 8; r thigh,
  calf, foot, horselink (and the marine ponytail) = 10; parts 5 and 9 never occur; damage with no node (area damage, a melee blow with no
  node) has part NONE = 0 (`units.c:6624`). A better mapping than the one the port uses is therefore possible. The port does not use it:
  its hit test is three overlapping spheres per actor (`gameplay.c:body_hit`), with no per-region or per-node collision against the posed
  skeleton. Using the table means testing each shot against the target's posed collision model (CPU on the SH4, every shot of every
  weapon) and baking the node table; see the part adaptation below.
- **What a player notices (expected, not seen yet).** Enemies stop vanishing after a second. A killed actor plays its OpenCE death clip chosen by
  where the shot came from (front, left, right, back) and where it hit (gut, chest, head), turns to face the shooter first, slides as the clip
  moves it, and lies there on its last-but-one frame until the pool needs the slot. Marines flinch on any body hit (a hard ping, any
  damage), elites on shield hits (soft overlay) and when the shield breaks or after 30% body damage (hard), grunts after 25% (hard only,
  they have no soft ping), so the same shots no longer all look alike. A dead actor's weapon falls a moment after the fall starts (n/4 up to
  3n/4 frames of the clip, roughly 0.3-1.7 s), not at the instant of death. Idle and walking actors now blend between clips over 6 ticks and
  loop on the clip's own loop frame instead of a global phase. Autosave waits until a falling body has finished its clip. When the player
  dies the weapon and HUD panels go at once, the Chief's body falls in third person, the camera snaps to the body and pulls back over 3 s
  while the world goes on, and after 92 game ticks the checkpoint loads; the "YOU DIED" text and the red rectangle are gone.
- **Dreamcast adaptations and departures** (each: the platform reason, the smallest change, what stays different):
  - **Data.** `DCDA` (key `0xA0000000 | antr`, `convert_anims.py bake_damage`, reader `anim_damage_*` in `anim.c`): the 176 table, per-clip
    cumulative weight, `next`, `main`, the stand seat's airborne-dead and landing-dead clips, per-biped threshold rows, and the raw
    `frame_info` (layout in docs/archive/reference/ASSETS.md). Baked for marine 239, captain 413, elite 2438, grunt 2664, cyborg 1393; a10's `anims.pak` grew 2.57 ->
    3.35 MiB (3,515,576 B), the cyborg graph being +760 KB. Additive: an absent key keeps the old death. Other maps' paks need
    `build_map.py --all --only anims`. No damage clip of any of the 10 maps is compressed, world relative, 25 Hz or looping (checked);
    `_animation_25Hz_bit` is never read by OpenCE. Not baked: per-clip sound index and frame (the death and pain voices on the kill clips,
    M5), feign death (Flood), the stun threshold.
  - **Direction by dot, not acos.** `anim_damage_direction` compares the dot product with cos(45 degrees) and cos(123.75 degrees) and uses the
    sign of the cross: the same classification as the acos test, without trig approximation at the cone edges (SH4ZAM `shz_vec2_*`;
    `anim_damage_angle` uses `shz_vec2_angle_between`). The permutation walk and the bounds checks are hand written, scalar: SH4ZAM has no
    equivalent.
  - **Part from the hit height, not the collision node.** `GP_PART_HEAD_FRAC` 0.78 (head), `GP_PART_CHEST_FRAC` 0.50 (chest), else gut, on the
    height of the hit point over the body height (HYPOTHESIS: the two fractions are guesses). Reason: DC has no per-region collision (above).
    Remaining difference: limb parts 3..10 are never produced, so the arm and foot rows of the h-ping front and back tables are never
    reached; area damage and attached needles give gut, as a hit with no node does in OpenCE. `body_hit` also reports the winning sphere
    (`hit_t.sphere`), but the part comes from the band because the spheres of a grunt overlap (centres .16 / .19 / .22).
  - **Damage fractions.** `current_body_damage` = the damage that reaches the body / the actor's SCALED maximum body vitality (the variant's
    resolved vitality x the enemy or friend row; elite 100 + 100, marine 60 + 45, grunt 30 or 60 + 0, jackal 60 + 100 on Normal; see "Difficulty,
    enemy fire and headshots"), shield first, with the material modifiers and the difficulty scaling (before 2026-10-17 it was the legacy DC scale:
    marine 100, grunt 45, elite 110 + 70 shield, jackal 65 + 35, hunter 300, crew 40, and no scaling). Only the damage-definition flag `can cause
    headshots` is baked into `weapons.bin` (it sets `GP_HITF_KILLED_INSTANTLY` on a headshot instant kill, `damage.c` :1229-1252). The other flags
    (`instantaneous_acceleration`, `does_not_ping`, `pings_resistant_units`, `silent`, `force_hard_ping`) are still not baked, so no caller sets those
    `GP_HITF_*` bits. The drop delay's "instantaneous" case and the silent / no-ping kill are therefore reachable only from tests.
  - **Random streams.** The permutation, the ping choice and the drop delay use the deterministic gameplay stream (xorshift32 on
    `gameplay.rng`), not OpenCE's LCG; the drop delay uses OpenCE's range with an exclusive upper bound. The dead camera draws from its own
    local render seed, never the gameplay stream (OpenCE `real_local_random_range`).
  - **No limp-noodle physics** (`biped_start_limp_body_physics`): a per-node relaxation against the BSP after the clip is CPU the SH4 cannot spare
    per body. The body shows the held clip frame.
  - **16-body ring, not an object pool** (`src/corpse.c`, `corpse_t` 48 B, pool 772 B, pure and host tested). Reason: the port has no object
    memory pool to be under pressure; the ring is the fixed RAM bound. Slot 15 is reserved for the player's body so a fight cannot evict it
    during the 3 s view; actors use 0..14. OpenCE's rule is kept where it can be (no collection while a slot is free, oldest first, skip bodies
    a player can see: a body counts as seen for 8 frames after it was drawn, and a new body counts as seen at its birth). Departure: when all
    15 were drawn recently the **oldest is evicted anyway**, where OpenCE declines to collect; `objects.h:41-42` (trigger 50 / target 30) does
    not map to a 16 ring and is not copied. Bodies reference the model **tag** and are re-resolved per BSP; a body whose model is not loaded is
    not drawn.
  - **Not checkpointed.** The pool is cosmetic (the user's choice); cleared on restore, new game and BSP unload (docs/archive/campaign/CHECKPOINT_AUDIT.md). OpenCE
    restores bodies with the rest of the object state. The dead ids stay dead through the persistent ledger.
  - **Dying time = clip length** (`death_duration` = frames / 30); slot reuse, `gameplay_danger_near_player` (OpenCE `any_unit_is_dangerous`
    :2322) and the actor draw cutoff follow it. Replaces the one-second hypothesis.
  - **Blend source.** OpenCE snapshots the final pose (`original[]`, 28 B per node, 1792 B per actor at 64 nodes). The port stores the frozen
    (clip, time) of the switch plus index and count and re-evaluates it for the 3-6 ticks: pointer free (it sits in the checkpointed actor),
    28 B instead of about 1.8 KB, identical for a single transition. A retrigger inside a running blend blends from the older pose, and a body
    blends from the actor's base clip only (a running overlay or an earlier blend is not carried over).
  - **Idle <-> move blend is 6 ticks.** The first plan said 3; 3 is only for a ping or a kill (`units.c:6840`), 6 for the ordinary state change
    (:10027-10050). Loops follow the clip's loop frame (`anim_update`), which changes how the a10 idle and move loops look compared with the old
    `tick % frames`; each clip starts at frame 0 on a switch (actors spawned together stay in lockstep, as the old global phase did).
  - **Hard ping root motion is not applied.** OpenCE applies `frame_info` through a hard ping. `gameplay.c` keeps walking the actor during the
    ping, so applying dx / dy too would double the motion. The facing snap is done. Remaining difference: a hard-pinged unit does not slide by
    the clip's dx / dy.
  - **No airborne death.** The DC actors are always grounded (`actor_move` grounds them with `coll_ground`); `airborne-dead` is baked and unused.
    Whether any retail a10 actor could be airborne (dropship drops) is unknown (HYPOTHESIS: rare). The **player** can be airborne (a jump, a
    ledge): OpenCE switches a dying airborne biped to `_unit_state_dying_airborne` (`units.c:6787-6793`) and its physics lets it fall and land.
    The port's dead player skips the walk physics (`goto after_input`), so `player_died` snaps the Chief's body to the floor under the death point
    (`coll_ground`, the way `drop_weapon` grounds a weapon; up to 8 wu) and plays the ground row there. The airborne-dead clip and the fall are
    not played for the player: that needs the player's fall physics to keep running for the corpse (the baked clip is there).
  - **A body carries no soft ping and no fire overlay.** OpenCE keeps a soft ping running on a dead unit (:10300) and clears only the fire overlay
    at death. Cosmetic: a flinch in flight at the kill is dropped.
  - **Dead bodies take no hits.** OpenCE's projectiles and hitscan still hit corpses (`collisions.c:1678`, `projectiles.c:1277`); the port's
    `find_hit` skips dead actors and the pool has no collision. Reason: no per-pose collision on the pool (CPU). Walking, aim, AI and doors ignore
    bodies as in OpenCE.
  - **Scripted kills** (`ai_kill`, `CAMP_KILL`, `AI_ATOM_DIE`): the NULL-context wrapper records a scripted kill, side BACK, gut, no facing snap
    (CONFIRMED against `damage.c:1999-2043`; the plan said front). Whether the falling-damage effect adds body damage is unknown (HYPOTHESIS:
    the code adds none). Both callers now pass the level's real combat world (`CAMP_KILL` in `campaign_events`, `AI_ATOM_DIE` through
    `ai_world_t.combat`), so `GP_EVENT_ACTOR_DEAD` reaches `combat_event` and a scripted death gets the corpse, the death clip and the weapon
    drop, as `ai_kill` -> `unit_kill` -> `unit_died` does (`units.c`); before, the NULL world dropped the event and the actor was the old idle pose
    rolled over, gone after 1 s. `gameplay_remove_encounter(killed=1)` (a whole encounter removed dead) still emits no event (no body).
    Whether `damage.c` `kill_instantly` also depletes a shield (it would force a hard kill row, as below) is not traced (HYPOTHESIS: no); the
    scripted kill is never forced hard here.
  - **A lethal hit that depletes the shield or carries `force_hard_ping` is a hard kill** (CONFIRMED, `units.c:6577-6622`: the killed branch sets
    `hard_ping` from `hard_death_threshold`, then `force_hard_ping` is applied after it; `animation_flag` is any bit of
    `UNIT_DAMAGE_AFTERMATH_ANIMATION_FLAGS_MASK` :771, :7141). `record_death` takes `shield_depleted` and `GP_HITF_FORCE_HARD`. Tested in `tests/gameplay_test.c`.
  - **A dead player is in no volume** (CONFIRMED, `players.c:821` `unit_index = NONE`, `hs_library_external.c:187-208` `hs_players` lists only
    players with a unit). `campaign_t.player_absent` (set by `campaign_step` while `gameplay.player.dead`) makes `CAMP_P_VOLUME`, the BSP switch
    volumes and the can-see predicates false; the frozen death eye cannot trip them. `campaign_events` leaves a `CAMP_MOVIE`, `CAMP_BSP`,
    `CAMP_WIN` or `CAMP_TELEPORT` pending (unacked) while the player is dead, so a script's own switch_bsp, cutscene or mission end waits for the
    revert, which replaces the state (departure: that script track stalls for up to 92 ticks; OpenCE keeps it running). A `level_view` that
    still loads with a dead player restarts the death from the frozen eye (`player_died`): a transition can no longer leave a bodyless view.
  - **RESOLVED 2026-10-17 (was OPEN): the DC actors now use the tag vitalities.** Before, `gameplay.c` `actor_max_body_health` and the spawn health were
    the legacy numbers (marine 100 body / 0 shield, elite 110 + 70, grunt 45, jackal 65 + 35, hunter 300, crew 40). Now every linked actor (a variant
    with a `weapons.bin` v4 row) takes the resolved vitality of its actv through OpenCE's rule (`ai/actors.c:actor_customize_unit` :2400-2407 calls
    `object_initialize_vitality` with BOTH variant values when EITHER is above 0; both 0 keeps the collision model's values) and scales it by the
    enemy or friend rows (`damage.c` :449-473). **Correction of an earlier claim here:** the text used to say the variant `body_vitality` /
    `shield_vitality` overrides are 0 in every a10 `inventory.json` entry. That was wrong: the variant block always held real values (grunt minor
    30 / 0, grunt major 60 / 0, elite minor 100 / 100, elite major 100 / 150, marine 60 / 45, crewman 25 / 0, captain 25 / 0 over a collision 60;
    pinned by `test_variant_vitality_is_not_zero`); no shipped variant is 0 / 0. Consequences (CONFIRMED by the tests): a marine (shield 45, hard ping
    threshold 0) now takes its first hits on the shield and soft pings, as OpenCE does; an elite's shield breaks after 100 (150 for a major), not 70;
    a grunt has 30 or 60, not 45; the damage fractions are against these maxima. Remaining difference: with no `weapons.bin` v4 loaded, or an actor
    with no variant link, the legacy numbers remain (the tables-off path: elite 110 + 70). The "tag scale" wording in 'Damage fractions' above
    now means these scaled maxima.
  - **Death wildfire not ported** (`actors.c:3291-3356` `actor_died`): a dying actor in combat rolls `death_wildfire_chance` (0.1..0.6, up to 4x when
    berserk or the target is within 3 wu) and fires its primary trigger for 0.8-1.3 s (`unit_persistent_control`, every 7th tick,
    `units.c:5563-5578`), which also overwrites `weapon_drop_delay_ticks`. Not ported: the dead body carries no fire overlay or weapon (below), and a
    firing corpse also needs the variant's wildfire chance and time baked. Remaining difference: no last burst, the weapon drops at the clip based delay.
  - **Carried grenades are not dropped** (`units.c` `unit_died` -> `unit_drop_grenades` :2840, :2853-2894: one grenade item per carried grenade
    after the `dont_drop_grenades_chance` roll, `actors.c:3366-3370`). The port keeps one grenade count and type per actor
    (`gameplay_actor_t.grenades`) and spawns no pickup for it. Not ported; it needs `v->dont_drop_grenades` in a roll and one `GP_PICKUP_GRENADE`
    spawn per grenade at the body. Remaining difference: the player loses that grenade resupply.
  - **Invulnerable actors skip all damage bookkeeping** (`GP_ACTOR_INVULNERABLE`, `object_cannot_take_damage`). OpenCE's
    `_object_cannot_take_damage_bit` only blocks the vitality subtraction (`damage.c:961`, `:1229`); the damage fractions, `unit_damage_aftermath`
    and so the ping still run. The port returns before the bookkeeping, so an invulnerable a10 squad never flinches or speaks when hit. Remaining
    difference: no ping, hurt voice or fraction on those units (the shield limit in CAMPAIGN_RUNTIME 'only ai_actors lists, shield must be 0' stays).
  - **A dying actor's held weapon card disappears at the instant of death.** `capture_held` skips dead actors and the body is a corpse placement,
    so the card is gone while OpenCE keeps the weapon in the hand until `weapon_drop_delay_ticks` (`units.c:5739`); the pickup appears after the
    drop delay. Reason: the held weapon is a card (vertex budget, docs/archive/graphics/IMPOSTORS.md) bound to the live actor's pose; a held card on the corpse needs a
    second pose lookup per body. At most about 1.5 s of difference, cosmetic.
  - **Attached needles** use the direction from where the needle stuck to the parent's centre (HYPOTHESIS; OpenCE uses the projectile's forward
    axis, which the port does not keep once the velocity is zero).
  - **"YOU DIED - RETRYING" and the red rectangle removed** (not in OpenCE).
- **Fire overlay (coded, same status).** Trace above. `DCFA` (key `0xE0000000 | antr`, `convert_anims.py bake_fire`, reader `anim_fire_find` /
  `anim_fire_pick`, the OpenCE timing rules as pure helpers `anim_overlay_restarts` / `_may_start` / `_loops` / `_tick` / `anim_soft_ping_tick`) holds
  per weapon label of the `stand` seat the six overlay clips and their permutation chains; rows exist for marine 239, elite 2438, grunt 2664 and
  cyborg 1393 (the player uses first person animations, so its row is unused). `load_graph` keeps the blob resident (144-420 B). In `level.c`:
  `actor_fire_start` on `GP_EVENT_ACTOR_SHOT` (the primary trigger: every actor shoots `ai_trigger`, the weapon's first), per slot state
  `actor_fire[]` (actor id, chain head, clip, frame, last tick, priority), `actor_fire_advance` once per 30 Hz tick, cleared at the death
  (`unit_died`) and on a reused slot, and `pose_layers` applies base -> fire overlay -> soft ping -> blend (`anim_orient_overlay` at scale 1.0
  equals `overlay_animation_apply`, CONFIRMED by an independent decode in `anim_test.c`).
  - Adaptations: the OpenCE unit state is derived from the animator (dead = dying, a non-looping base = hard ping, `GP_MOVE` = move front, else
    idle): the DC actors have no melee, grenade, seat or turn animations, so the refuse list and the turn-right loop rule only ever see those four
    states, and the recoil overlay loops while an actor walks (as OpenCE does for move front). Only the stand seat is baked (DC actors only
    stand; the `alert` seat has no fire clip in these graphs anyway). Secondary recoil, charged and chamber overlays are baked but unused (the
    AI fires its primary trigger). The weapon-side gate `weapon_set_state` :2225 is not modelled (shot spacing of at least 0.35 s makes it
    moot); weapon IK (`unit_animation_weapon_ik` :8056, off while an overlay runs) does not exist. A weapon whose type has no fire-1 clip
    (elite rifles, needler, sword) shows no overlay, as in OpenCE; a label the row does not list or a graph with no `DCFA` row changes nothing.
  - HYPOTHESIS: the first shown frame (0 or 1) depends on whether the shot falls before or after that tick's `unit_update_animation`, at most
    one tick, not traced. Lossless bake: no flagged node of the fire-1, chamber or s-ping clips is constant and not identity, so the DCN2 bake
    loses nothing there (checked against the authored flag bits).
  - Departure of the readers: `anim_fire_pick` and `anim_damage_pick` return the last clip when `r` exceeds the last weight (OpenCE returns NONE;
    unreachable, the last weight is 1.0) and return the head on a loop (the guard of `model_animations.c:720`).
  - The DCWC baker keeps the last type when a label repeats inside one weapon class, OpenCE the first; `DCFA` does it the OpenCE way. Retail stand
    seats never repeat a label in a class (pinned by a test), so both tables agree today.
- **Player death (coded, same status).** In `level.c`: `GP_EVENT_PLAYER_DEAD` -> `player_died(pos)` in the tick of the death, before anything else
  reads the new state.
  - The killing blow's flash and rumble are wiped (`player_effect_update` :626, `rumble_clear`; HYPOTHESIS: OpenCE's scripted camera shake is a
    global and may go on shaking, here the rumble clear ends both). `death_timer_start` and `deadcam_start` (eye and forward of the view the
    player died looking through, FOV 70 degrees, the local render seed, never the gameplay stream).
  - The body: `body_start` (the same function as an actor's death) with the Chief's model: the cyborg's s-kill row of the damage's side (side
    from `gameplay_damage_side` on the direction from `hit_source` to the player; a damage with no source has no direction: BACK, no facing
    snap), part gut (the DC has no per-node part for the player, labelled), never a hard kill (`hard_death_threshold` 0, CONFIRMED a10), the
    row's `does not reorient` flag honoured, reserved pool slot 15, 3-tick blend from the idle clip (HYPOTHESIS: the third person unit's real
    state is not simulated while the first person view hides it), no slide (`uses_player_physics`), holds frame count - 2. On a10 the usual
    row is s-kill front gut = clip 102 (69 frames).
  - Residency: **with the BSP**, not at the death (`player_body_load`, after the first person rigs, campaign gameplay only). Reason: loading the
    778 KB graph in the death tick would be a read on the main thread while the soundtrack streams from the same GD-ROM, on the frames the camera
    starts easing; with the BSP the read sits in the loading screen. Any failure (no cyborg tags, no `DCDA` row on a map not rebuilt, `MAX_GRAPHS`,
    allocation) leaves `player_body` -1: the death plays with the camera-only dead camera focused on the creation eye, and says so on the
    console. A placed Chief of the same mesh shares it (`shared_mesh`), so only the rig and the graph are new.
  - The dead camera (`dead_camera_frame` after `sync_actor_models`, `render()` swaps the view in like the scripted camera): real frame seconds
    (not the 30 Hz tick, not scaled; the modal pause does not tick it); focus = the body's node 0 matrix times (-0.02, 0, 0), placed with the
    body's yaw; the distance clamp uses the level's `world_trace` (BSP, scenery, door panels; no bipeds, matching OpenCE's ray set, 5-15 traces a
    frame). Adaptations in `deadcam.c`: no water handling (the DC level has no water query: OpenCE's `ignore_media` underwater case and the 0.05
    lift off the surface), ray radius 0 as OpenCE, orientation by quaternion slerp eased by the same quintic, the first person look rate taken
    as 0 at the start (HYPOTHESIS: only visible if the player was still turning, OpenCE then overshoots slightly), the distance ease anchored
    after the snap frame exactly as the observer does, the closed form `10u^3 - 15u^4 + 6u^5` verified against the per-frame re-fit.
  - The revert: `src/death_timer.h` (pure, `tests/death_timer_test.c`) = `main_death_timer_expired` on `gameplay.tick`: starts on the death tick,
    92 game ticks (3.067 s), a pause extends it, a clock that goes backwards zeroes it; on expiry `level_campaign` status 5 restores the
    checkpoint or, with none, `campaign_begin_state` (never a no-op). `player_death_reset` (clock, camera, player body) runs on a restore, a new
    game or map reset, a god-mode revive, a BSP unload and when the level is left.
  - The world goes on: `campaign_step` and `campaign_events` run while the player is dead (the port skipped them before), with the player absent
    from every volume and can-see test and the BSP / movie / win / teleport events held until the revert (below); `autosave_frame` does
    not (`game_safe_to_save`). Input, the first person weapon and the HUD panels stop at once
    (`f.visible = !dead`); HUD messages and the motion sensor tick go on (`hud_game.c` draws messages either way, `hud.c:1502`, :1457).
  - Removed: "YOU DIED - RETRYING", the red full-screen rectangle of the lethal hit and the real-seconds retry timer. A non-lethal hit's damage flash
    stays (stand-in for the damage effect's screen flash, `docs/archive/feature/HUD.md`).
  - Remaining differences: the real-time camera and the 92-tick clock can drift by about 0.07 s plus any pause (as in OpenCE); the player's health is a percent of the scaled cyborg maxima (since 2026-10-17 OpenCE's 75 / 75 times the friend rows: 60 / 75 / 90 / 105 on Easy .. Legendary; the a10 Normal tutorial script sets 100 / 75), so the lethal thresholds follow the tag; the
    co-op and spectator branches (`players_respawn_coop`) do not exist; the collision model's `body_depleted_effect` / `shield_depleted_effect`
    and the player's death vocalisation are not ported (not traced here; the vocals are M5).
- **Chief's body (assets).** CONFIRMED present and counted in every map's paks (docs/archive/reference/ASSETS.md): model 1386 (56,656 B, 19 nodes, 1930 vertices, about
  1379 triangles, 4 shaders), graph key `0x80000000 | 1393` (778,168 B, 195 clips), `DCDA` (8,440 B on a10), `DCWC` 268 B, `DCAR` 32 B, base
  bitmap 7,510 B VRAM: **843,564 B (824 KB) RAM of a 1 MiB port-chosen `PLAYER_BODY_LIMIT`, 7,510 B VRAM, one graph slot.** The loader takes
  the rig map from `anims.pak` key 1386 (on a10 it names the empty cinematic graph 1911; the node names and parents of 1911 and 1393 are
  identical) and the graph from 1393 by tag name (`load_anims(m, 1386)` would load the wrong graph). `tools/assets/player_body.py` fails the
  build when a piece is missing or the body is over the limit; the worst area floor is a10b at 9.09 MiB (8.34 without the body). HYPOTHESIS:
  the extra 0.8 MiB fits (a quiet scene showed 62% RAM in the user's PROFILING screenshot); read the VERBOSE PEAK on a10b at the first boot.
  HYPOTHESIS: the model's two additive shaders draw acceptably on the existing mesh path. Fallback if the body cannot be loaded: the
  camera-only dead camera, no body.
- **Tests.** `tests/gameplay_test.c` (new: death context and the cone table at 44 / 46 / 90 / 122 / 126 / 180 degrees in both signs, NULL wrapper
  and scripted kill, decay timing, ping and kill classification and gates, dying duration, animator state across a snapshot copy, a10 hit
  contexts; output `gameplay_actor_t 320 bytes (animator 28), gameplay_hit_t 32` and `gameplay state 47572 bytes; ok`), `tests/anim_test.c`
  (synthetic `DCDA` and `DCFA` readers incl. every truncation, permutation walk, front alias, thresholds, frame info, a 3600-angle direction
  sweep against OpenCE's acos formula, one-shot and dying hold, the overlay timing laws, an independent decode of `overlay_animation_apply`;
  real a10 marine, elite, grunt and cyborg), `tests/corpse_test.c` (ring, eviction, reserved slot, seen window, pose time, root motion incl.
  catch-up, 400-op determinism), `tests/deadcam_test.c` (the observer's quintic re-fitted per frame in double against the closed form at 60 /
  30 / 20 Hz, error below 6e-6; RNG order; ray clamp; fuzz), `tests/test_anim_damage.py` (24: bake, key space, a10 table index 44 = "h-ping front
  gut" and 132 = "h-kill front gut", the documented fallbacks, chains 107 -> 108 / 71 -> 72 / 49 -> 50 and the cyborg's three, thresholds, antr
  audit), `tests/test_anim_fire.py` (25, incl. parsing OpenCE `units.c` / `units.h` to pin the refuse list, loop rule, state enum and slot
  mapping), `tests/test_chief_body.py` (22), `tests/test_actor_death.py` (8: wiring checks and a host harness running the real M4 block of
  `level.c` over the a10 marine and elite graphs: four kill sides, silent kill, scripted kill, root motion sum, hold, weapon drop queue, player
  slot, blend, hard and soft ping), `tests/test_corpse.py`, `tests/test_deadcam.py`, `tests/death_timer_test.c` (the 92-tick clock: 91 ticks are not enough, the 92nd ends it, a
  pause extends it, a clock that goes backwards zeroes it) and `tests/test_player_death.py` (11: the clock on the host, and source-text
  assertions that the real-seconds timer, the text and the red rectangle are gone, the world keeps running while dead, the killing blow detaches
  the view, every revert and revive ends the death state, `render()` swaps in the dead view, the body loader and fire overlay wiring).
  Mutation spot checks tripped the tests (`<=` vs `<` in
  the pick, the cone test, the overlay laws, the ray clamp). Not run: UBSan (no libubsan here), any Dreamcast link or boot. Known failures
  of the full suite outside M4: `test_mapeditor_core` pak decode, `test_scripted_impostors` `prop_requires_card`.
- **Boot checklist (for the user).** Enemies fall in the direction of the shot and stay on the floor (shoot from behind and from the front, hit the
  head, use a grenade); marines flinch on any body hit, elites on shield hits; a weapon drops a moment after the fall starts and can be picked
  up; idle and walking actors blend instead of snapping; autosave waits for the fall; kill ten or more actors and watch the oldest bodies go;
  die to check the Chief's body, the dead camera pulling back for 3 s, no text, the revert after about 3 s (a pause extends it) and, on an
  Alpha map, the reset to the start point; read a10b RAM with the body (VERBOSE PEAK).

## Difficulty, enemy fire and headshots (2026-10-17)

Status: coded and host tested (data layer, damage chain, burst aim model, `level.c` wiring); not built into an image by this change, not
booted, not play-tested. Paths below are relative to `OpenCE/source`. CONFIRMED means read in the OpenCE code or dumped from the tags
(`tools/assets/halotags.py`) and checked by a test; HYPOTHESIS means inferred. Nothing here says the game now feels right: only the numbers
are measured, on the host, through the real `gameplay_update` path.

- **User report.** "Normal feels like Legendary", "enemy aim is too good", "headshots do no extra damage".
- **ROOT CAUSE (CONFIRMED by reading the old code and measuring it on the host, 60 seeds x 30 s, a10 `weapons.bin`, stationary player).**
  Normal was not Legendary-scaled by a multiplier (the old `0.65 + 0.25 d` gave 0.90 on Normal); it was that the port skipped most of what
  makes OpenCE's Normal gentle, and added a few things OpenCE does not have:
  1. **No actv `weapon_damage_modifier`.** Every covenant and marine variant carries 0.5-0.6 (grunt minor/major plasma pistol 0.5, elite
     plasma rifle 0.5, marine AR 0.6, crewman pistol 0.5). OpenCE multiplies the weapon's damage by it in `ai/ai.c:ai_adjust_damage`
     :625-651 (value set in `ai/actor_combat.c` :1285-1297). The port dealt the full tag damage: an elite bolt was 11.7 on the shield
     AND on the body.
  2. **No material modifiers.** The jpt! damage effects carry 33 per-material multipliers (plasma rifle bolt: cyborg armor 0.5, cyborg
     energy shield 2.0, elite energy shield 2.0; pistol: elite shield 0.8, jackal shield 0, cyborg armor 1.5; ...). OpenCE applies the
     shield one at `objects/damage.c` :918 and the body one at :1222. The port ignored them, so a plasma bolt hit the player's body at
     twice its OpenCE strength (0.5 armor) and the shield at half (2.0).
  3. **Zero aim error.** Elite and grunt plasma bolts (the `GP_AI_PROJECTILES` path, `gameplay.c` W8) were aimed straight at the player
     and homed: 100% of them hit a standing player. OpenCE gives each burst a projectile/burst error, a burst origin, a return pattern
     and per-difficulty error rows (below). Marine hitscan used a flat 52-60% chance plus a 20% close roll.
  4. **Invented numbers.** Enemy damage `0.65 + 0.25 d` (0.65 / 0.90 / 1.15 / 1.40 instead of the tag's 0.3 / 1.0 / 1.4 / 1.8), hitscan
     accuracy `40 + 12 d` percent (+20 under 2 wu), flat 8 / 12 / 45 damage in `attack()`, the 3-in-flight cap, a spawn cooldown stagger.
     The hitscan-projectile path (`gameplay_hitscan_def`) had no difficulty scaling at all.
  5. **No vitality or shield scaling and a flat player.** Player 100 / 100 with a flat 25 per second recharge on every difficulty; no
     enemy or friend vitality rows; legacy actor pools (marine 100, elite 110 + 70).
  Measured before (old code, Normal, 6 wu): elite 26.9 dps (27.4 at 3 wu, 100% hit, bolt 11.7 on shield and body), grunt 12.8 dps (bolt
  16.2), hostile marine 6.5 dps; Legendary elite 41.8. The old Normal elite did 2.0 times the old Legendary elite's hitscan figure (13.3).
  Measured after (Normal, 5 wu, steady fire): elite minor 21.8 dps on the shield and 5.4 on the body, grunt minor 2.8, marine 8.8;
  Legendary elite minor 114 / 28.5. Normal is now 11-19% of Legendary (elite 0.19, grunt 0.11, marine 0.17). HYPOTHESIS: this is what the
  user felt; the numbers support it, play has not been tried.
- **OpenCE trace** (all CONFIRMED by reading unless stated; the line numbers are the ones read):
  - `objects/damage.c`: `object_initialize_vitality` :414-447; `object_get_maximum_body_vitality` / `_shield_vitality` :449-473 (the maximum
    times the team's vitality row: enemy rows for enemy units, friend rows for the player team); the shield step :859 (leak), :861-870
    (failure), :892-904 (a friendly hit that was multiplied by difficulty has the enemy damage divided back out of the shield damage),
    :918 (shield material modifier), :931 (EMP), :1003-1008 (stun); the body step :1199-1211 (friendly damage resistance, with the same
    enemy-damage divide), :1222 (body material modifier), :1229-1252 (the headshot test, below); `object_cause_damage` :1470-1515
    (:1513 multiplies by `enemy damage` keyed on the ATTACKER's team only); :2087 (the shield recharge velocity times the team's recharge
    row, only when the stun ticks are 0); :836-841 and :1186-1191 (falling damage is exempt from the friend vitality scaling).
  - `game/game_globals.c`: `game_difficulty_get_value_by_difficulty` :166, the friend map :137-142, `game_difficulty_get_team_value`
    :203-224. Enemy damage is mapped to the friend-damage row, which no code reads, so for friends it is the Normal column (below).
  - `ai/ai.c:ai_adjust_damage` :625-651 (the actv `weapon_damage_modifier`, impact and attached damage only, not area damage).
  - `ai/actors.c:actor_customize_unit` :2400-2407 calls `object_initialize_vitality` with BOTH variant vitality pointers when EITHER is above 0,
    so a variant of 30 / 0 means no shield even if the collision model has one; only 0 / 0 keeps the collision values.
  - `ai/actor_combat.c`: :441-464 `actor_combat_get_firing_variant_definition` (the weapon's `actor firing parameters` actv when set, else
    the actor's variant); :466-496 (the firing parameters' reads); :584-655 (target and shot setup); :1196-1470 (the burst machine: first
    burst delay, burst origin, return, duration, separation, rate of fire, the new-target and moving patterns); :2010-2030 (the alignment gate);
    :2160-2215 (tracking and leading, gated by the difficulty rows); :2320 (the line of fire is traced every bursting tick); :2370.
  - `items/weapons.c` :2531-2543 (the trigger's error when the actor's own projectile error is 0).
  - `units/units.c`: no headshot logic of its own (grep for headshot over all of OpenCE finds only `damage.c` :220, :230, :1233, :1245). Its part
    is `unit_damage_aftermath` (:6955-7292, the ping/kill clip, M4); the instant kill's `killed instantly` flag reaches it through the being-damaged
    flags.
  - `items/projectiles.c` :769 and `ai/actions.c` :2089, :2299-2302, :3378 (guidance and the melee delay are read without a team; the
    melee and grenade fields stay the actor's own variant, not the weapon's firing parameters).
- **The matg difficulty table (CONFIRMED, a10 `globals\globals`, identical in all 10 maps; columns Easy / Normal / Hard / Legendary).**
  Rows used (20 of the tag's 35 are baked, `WPN_DIFF_*`):

  | Row | Easy | Normal | Hard | Legendary | Used for |
  | --- | --- | --- | --- | --- | --- |
  | enemy damage | 0.30 | 1.00 | 1.40 | 1.80 | total damage when the ATTACKER's team is an enemy of the player (shots at the player AND at allies) |
  | enemy vitality / shield | 0.60 | 1.00 | 1.20 | 1.40 | max body / shield of enemy units |
  | enemy recharge | 0.50 | 1.00 | 1.50 | 2.00 | enemy shield recharge velocity |
  | friend vitality / shield | 0.80 | 1.00 | 1.20 | 1.40 | max body / shield of the player and allies |
  | friend recharge | 0.50 | 1.00 | 1.50 | 2.00 | player and ally shield recharge velocity |
  | rate of fire | 0.80 | 1.00 | 1.20 | 1.50 | actor burst cadence |
  | projectile error | 0.75 | 1.00 | 0.80 | 0.50 | per-shot aim error (Easy is not monotonic) |
  | burst error | 1.25 | 1.00 | 0.80 | 0.50 | burst aim error |
  | new target delay | 1.40 | 1.00 | 0.60 | 0.30 | first burst delay on a new target |
  | burst separation | 1.20 | 1.00 | 0.80 | 0.50 | pause between bursts |
  | guidance vs player | 0.50 | 0.50 | 0.75 | 1.00 | homing of enemy projectiles on the player |
  | grenade chance / timer | 0.20 / 1.20 | 1.00 / 1.00 | 1.50 / 0.80 | 2.00 / 0.50 | stored, read by the grenade throw path |
  | melee delay base / scale | 1.5 / 2.0 | 0 / 1.0 | 0 / 0.8 | 0 / 0.5 | stored |
  | major upgrade (3 rows) | .15/.05/.25 | .25/.10/.50 | .50/.30/.75 | .75/.50/1.0 | stored (`ai.c` :608-618, `actions.c` :2090) |

  Rows deliberately NOT used, and why (CONFIRMED by grep over OpenCE): **friend damage** (0.4 / 1.0 / 1.4 / 1.8) is never read by any code:
  `damage.c` :1513 tests the attacker's team only, so the player and allies always deal unscaled damage, and a shot by an enemy at an ally is
  multiplied by the ENEMY damage row; **target tracking** and **target leading** (0 / 0 / 0.2 / 0.4) are read only as the gate at
  `actor_combat.c` :2169-2212 (a no-op below Hard; baked into the aim model as `target_track_fraction` / `target_lead_fraction` rather than
  as difficulty rows); **overcharge chance** and **special fire delay** are computed and never read (:1771, :1780); **infection forms**
  are Flood only. `wpn_difficulty_team(ENEMY_DAMAGE, ...)` for a friend therefore returns 1.0, and friend rows other than vitality, shield and
  recharge read the Normal column (`game_globals.c` :137-142, :203-224).
- **weapons.bin v4 (data layer).** `tools/assets/export_weapons.py` bakes, from the real tags, the difficulty block (1 x 320 B), one
  `wpn_ai_fire_t` (192 B) per actor variant (the actv ranged-combat fields resolved through the weapon's firing parameters, the raw and resolved
  vitality pair, burst geometry, patterns, melee/grenade fields), a deduplicated `wpn_damage_def_t` per jpt! (140 B: side effect, flags, all 33
  material modifiers), four damage slots per projectile (impact / attached / area / super), and one `wpn_body_t` (512 B) per distinct unit plus
  the player's cyborg (max body and shield, recharge velocity and time, stun time, failure threshold and leak, friendly resistance, standing and
  crouching height, up to 8 body materials with their shield leak / shield mult / body mult / z extent, and up to 8 height bands per view). The
  header grew from 48 to 80 B; the first 48 B keep their meaning. Layout, field order and sizes: the header comment of `export_weapons.py` and
  `src/weapon.h` (static-asserted; accessors `wpn_difficulty`, `wpn_difficulty_team`, `wpn_variant_ai_fire`, `wpn_projectile_damage`,
  `wpn_material_modifier`, `wpn_can_cause_headshots`, `wpn_body_at`, `wpn_player_body`, `wpn_body_band_material`). File sizes 14.5-31.3 KB per
  map; static RAM in `weapon.c` +25,376 B (caps `MAX_DAMAGES` 32, `MAX_BODIES` 16; the measured maxima per map are 16 and 13).
  - **DCWP v3 is refused.** `weapon_defs_load` returns -1 for version 2, 3 and 5 and for any malformed v4 (every block offset and the total size
    are checked) and keeps the old table, the way `campaign_load` refuses an old DCAM. `level.c` (`level_set_map`) then prints "weapons.bin missing or not v4 (restage assets)" and a campaign refuses to start (`campaign_error` "weapons.bin missing or outdated: restage the assets"), because without the tables every actor would fight on the legacy numbers; the non-campaign test maps keep the built-in pistol and rifle. The staged copies in `assets_build/disc/<map>/weapons.bin` are still v3 as of this change
    (the maps were re-exported to `assets_build/<map>/` only): restage (`build_map.py --stage` / `build_map.py --map a10 --stage-only`) before any disc
    or dev image build, or the campaign will not start.
- **The damage chain (`gameplay.c:cause_damage`, one function for every enemy hit, in OpenCE order).** roll -> actv `weapon_damage_modifier` (impact
  and attached only, never blasts) -> matg enemy damage when the ATTACKER is an enemy of the player (the player AND allies are hit; divided
  back out for friendly victims, `damage.c` :1202) -> shield step (leak, failure, shield material modifier, stun restart) -> body step (material
  body multiplier, friendly resistance, scaled maximum, jpt body modifier) -> headshot rule. There is no accuracy roll anywhere: a miss is
  geometry. Actors run the burst state machine of `src/ai_fire.h` (header-only, pure, unit tested): first burst delay, burst, pause; the
  new-target and moving patterns; rate of fire `max(2 ticks, 30 / (rof x row x pattern))`; burst error `projectile error x row x pattern`; the
  burst origin radius and return, tracking and leading; the aim cone from inner to error angle. Hitscan (marine AR, pistol), bolts and the flat
  fallback ray all fire through this model.
- **Effective numbers per difficulty (CONFIRMED, host, real `weapons.bin` of a10; `tests/gameplay_test.c` asserts them).**

  | | Easy | Normal | Hard | Legendary |
  | --- | --- | --- | --- | --- |
  | player body / shield pools (cyborg 75 / 75 x friend rows) | 60 / 60 | 75 / 75 | 90 / 90 | 105 / 105 |
  | shield recharge, delay then full | 6 s + 8 s | 6 s + 4 s | 6 s + 2.67 s | 6 s + 2.0 s |
  | enemy damage x | 0.3 | 1.0 | 1.4 | 1.8 |
  | elite minor body / shield | 60 / 60 | 100 / 100 | 120 / 120 | 140 / 140 |
  | elite major (100 / 150 base) | 60 / 90 | 100 / 150 | 120 / 180 | 140 / 210 |
  | grunt minor (30) / grunt major (60) body | 18 / 36 | 30 / 60 | 36 / 72 | 42 / 84 |
  | marine ally (60 / 45 base, friend rows) | 48 / 36 | 60 / 45 | 72 / 54 | 84 / 63 |
  | elite minor plasma bolt on the player shield | 3.9 | 13.0 | 18.2 | 23.4 |
  | elite minor bolt on the player body (armor 0.5) | 0.98 | 3.25 | 4.55 | 5.85 |
  | grunt PP bolt on the player (18 x 0.5 x 0.6 x row) | 1.6 | 5.4 | 7.6 | 9.7 |
  | marine AR bullet on the player (10 x 0.6 x row; legs x0.8) | 1.8 | 6.0 | 8.4 | 10.8 |

  Shield recharge: the shield starts to recharge 6 s after the last hit (the cyborg's stun time; restarted by every hit and while the shield is
  0), at 1 / 120 per tick of the maximum x the friend recharge row; actors use their own body's table (elite stun 12 s, 1 / 300 x the enemy row).

  Hit probability and damage per second against a stationary player at 5 wu (steady fire; P = hit probability, shots/s; dps on the shield / on
  the body):

  | Actor | | Easy | Normal | Hard | Legendary |
  | --- | --- | --- | --- | --- | --- |
  | grunt minor | P, shots/s | .26, 1.11 | .37, 1.46 | .49, 1.93 | .82, 3.19 |
  | | dps | 0.4 / 0.4 | 2.8 / 2.7 | 6.7 / 6.7 | 24.0 / 24.0 |
  | grunt major | P, shots/s | .43, 1.50 | .54, 1.97 | .72, 2.77 | 1.00, 4.74 |
  | | dps | 1.0 / 1.0 | 5.4 / 5.4 | 14.2 / 14.2 | 43.3 / 43.3 |
  | elite minor | P, shots/s | .55, 2.09 | .66, 2.59 | .79, 3.44 | .99, 5.06 |
  | | dps | 4.3 / 1.1 | 21.8 / 5.4 | 48.4 / 12.1 | 114.1 / 28.5 |
  | elite major | P, shots/s | .77, 3.25 | .90, 4.34 | .98, 6.33 | 1.00, 7.42 |
  | | dps | 9.5 / 2.4 | 49.6 / 12.4 | 110.5 / 27.6 | 168.6 / 42.2 |
  | marine AR (enemy) | P, shots/s | .61, 1.73 | .72, 2.02 | .89, 3.41 | 1.00, 4.85 |
  | | dps | 1.9 / 1.9 | 8.8 / 8.8 | 25.6 / 25.6 | 52.3 / 52.3 |

  Against the OpenCE reference model (the `actor_combat.c` burst model sampled against a player rectangle |x| <= 0.20, -0.50 <= z <= 0.32 around the
  aim point; a second, independent verifier run gave the same figures within 0.02): the port is 0.02-0.05 BELOW it (grunt minor Normal .37 / .31 against
  .39 / .34 at 5 / 10 wu; marine .72 / .60 / .52 against .75 / .65 / .55 at 5 / 10 / 12.9 wu) because the player's hit volume is the port's capsule
  (r 0.20, three spheres), which cuts the rectangle's corners; the asserted tolerance is 0.08. Shots per second match the OpenCE digest's bolts per
  second (elite minor 2.09 / 2.59 / 3.44 / 5.06 against 2.09 / 2.62 / 3.46 / 5.13). A grunt does not fire at 12.5 wu (max firing range 10.8), an
  elite not past 12.9, so a 13 wu point cannot be measured. The "digest" figure of about 5 dps for a Normal grunt omits the jpt cyborg modifiers
  (5.1 x 0.6 = 3.0): with them the engine's 2.8 is the intended value, not a bug. Easy is not monotonic by design (the matg Easy row has projectile
  error 0.75 but burst error 1.25 and rate of fire 0.8); copied as in the tag.
- **Headshots (CONFIRMED rule, HYPOTHESIS bands).** `damage.c` :1229-1252: after the shield step, if the damage that reaches the body is above 0,
  the struck collision material is the head material (`damage_material.flags` bit 0), the damage definition has `can cause headshots` (flag bit 1, 0x2 in the
  jpt! `flags`), the object is not `cannot take damage`, and the victim is not a player's unit (`unit.player_index == NONE` in the campaign), the body vitality becomes 0 (instant kill, `GP_HITF_KILLED_INSTANTLY` = 32 in `death_flags`).
  - **Which weapons.** In the campaign data only the pistol bullet and the sniper bullet carry flag 0x2 (all ten maps). The assault rifle, shotgun,
    plasma weapons, needler and rocket do NOT: the plasma rifle bolt's 0x804 carries the multiplayer headshot bit (bit 11, `damage.c` :230),
    which the campaign never honours. A headshot is therefore a pistol or sniper event.
  - **Shield gate.** The head hit only counts once the shield has been taken: the damage must exceed 0 after the shield step. An elite (100 shield,
    pistol shield modifier 0.8) needs six pistol shots, the last of them the instant kill; at 150 shield eight; the sniper (shield modifier 2.0)
    kills a shielded elite in one or two. A marine's shield leaks 0.2 to the body, so one head shot kills through the shield. A jackal's
    energy shield leaks 1.0 at the head, but the shield modifier for the pistol and the sniper is 0.0.
  - **The campaign player is immune** (`damage.c` :1229 tests the player index); enemy bullets never one-shot the player.
  - **Where the head is (port).** The material at the hit is looked up in the baked height bands of the victim's body, by view (front, left, right,
    back from the damage travel direction against the actor's yaw), as the hit height over the actor's capsule height taken as a fraction of the
    tag's standing height. Bands (fraction of standing height, head surface extent in brackets): elite head band from 0.861 front, left and right and
    from 0.892 back (extent 0.704-0.984); marine from 0.84 (extent 0.842-0.996); grunt from 0.639 in the FRONT view only (extent 0.645-0.928);
    jackal from 0.972 in front (extent 0.887-1.072); cyborg 0.865 (extent 0.830-1.007). Measured through the engine, steady front hit,
    fraction of capsule height that kills: marine .84-.99, elite .87-.99, grunt .64-.81, jackal .98-.99 (.94-.99 from the sides).
  - **Consequences (HYPOTHESIS, not play-tested).** (1) A grunt's head is a band only in the front view: the methane tank ("armor" material) owns the
    height from the left, right and back, so a pistol or sniper shot at a grunt's head from behind or the side does NOT instant kill (a test pins
    this as the current behaviour). Looked at from the front the grunt's head is the 0.64-0.81 band. (2) Jackals: the front head band starts at
    0.972 of the capsule height, so the pistol and the sniper only kill in a 1-3% window at the top, and because their jackal-shield modifier is 0
    they cannot hurt a jackal at all outside it. **D1 resolved 2026-10-22 by the per-shot mesh test** ([docs/archive/feature/ENEMY_BEHAVIOUR.md](ENEMY_BEHAVIOUR.md)
    "J0 / J1 / H1 implemented": the struck material comes from the actor's posed collision mesh, OpenCE's way; the bands below are now the
    fallback). Kept for the record: this was the verifier's defect D1; the options were `GP_HEADSHOT_EXTENT 1`
    (`gameplay.c`; reads the permissive head material extent, 0.887-1.072 for the jackal) or a wider jackal band. OpenCE has a real jackal shield
    that the player strips with plasma or by flanking, so "pistol does nothing" is not obviously wrong, but a pistol head shot reaching 0.972 only
    is a port artefact of the height-only estimate. (3) The part for the ping and death animation is unchanged (the old 0.78 / 0.50 bands of M4).
    Area blasts and attached needles use the body's indirect material (no struck node).
- **Dreamcast departures and OPEN items** (each: reason, smallest change, what stays different):
  - **No alignment gate** (`actor_combat.c` :2010-2030). DC actors have a facing but no turn rate (`sense()` snaps the yaw to the target), so the
    weapon vector . aim product is always at least 0.97; not evaluating it is the honest equivalent. Remaining difference: an actor never
    turns to line up a shot.
  - **Firing decision sampled every 4th tick** per actor while not bursting; the line of fire to the burst target is traced only on ticks the
    trigger is ready (OpenCE traces every bursting tick, :2320); a blocked line extends the burst timer on those ticks only. Reason: world traces
    are the port's expensive call on the SH4. Remaining difference: an actor can start or stop shooting up to 3 ticks late.
  - **One cadence number** per weapon (the maximum of the trigger's initial and final rate of fire, as a minimum interval in ticks): no heat, no
    battery, no magazine and no trigger rate ramp for actors. Elite major on Legendary is capped by the 10 per second cadence (168 dps against the
    digest's uncapped 256).
  - **`GP_AI_MAX_IN_FLIGHT` 3 -> 8.** The cap of 3 cut an elite's fire to about half of its cadence; OpenCE has no such limit and the 64 slot
    pool evicts under pressure (measured peak 22 of 64 with 12 elite majors on Normal and Hard). Cost: more per tick projectile traces on the SH4,
    HYPOTHESIS that this is acceptable; the SH4 CPU time was not measured.
  - **Not ported:** berserk, bombardment, special and overcharge fire, the actv `damage_per_second` modifier (no shipped variant has one), the gun
    offset (the head position is the muzzle), the trigger's rate-of-fire ramp (a trigger error of 0 uses the midpoint of the trigger error range),
    shield failure functions other than linear (the shipped marines are linear).
  - **Bands are a height-only estimate (HYPOTHESIS).** Rays from the side, nearest triangle owns the slice, bind pose, the first collision bsp of
    each node (OpenCE picks a random permutation; biped models carry one), no crouch or animated pose, a z fraction of the tag's standing height
    scaled by the port's capsule. The exact per-material z extents are baked too (`wpn_body_material_t.z_lo/z_hi`) for `GP_HEADSHOT_EXTENT`.
  - **Actor health is absolute against scaled maxima**, not OpenCE's normalised fractions: mathematically the same (`damage.c` divides by the
    scaled maximum), so a scripted `CAMP_ACTOR_HEALTH` value is in scaled units. The player keeps the 0..100 percent of the scaled maximum
    (`gameplay_player_t.health / shield`); `gameplay_player_pools` returns the scaled maxima. Actor health from a save written before this change
    is legacy absolute and is clamped to the new maximum on link.
  - **`GP_SENTINEL` is hostile to the player until a script allies it** (2026-10-20, was "treated as not hostile"): `hostile()` reads `gameplay_t.friend_mask` as OpenCE's
    `game_team_is_enemy` does (`game/game_allegiance.c` :192; only each team's own diagonal is friendly at the start of a map), so a sentinel reads the ENEMY rows unless
    `ai_allegiance` (c10 and c20 player+sentinel) has made the pair friendly, and `GP_NEUTRAL` (the monitor, the cinematic wounded marines) is nobody's enemy. a10's one
    `ai_allegiance` call is player+human, which is one faction in the port (the start state): resolved, see [docs/archive/campaign/CAMPAIGN_RUNTIME.md](../campaign/CAMPAIGN_RUNTIME.md) "Allegiance and faction tests".
  - **`gameplay_damage_player` is both falling and scripted damage**: raw tag units against the UNSCALED cyborg maxima, no enemy row, no
    material. OpenCE exempts only falling from the friend vitality row; no a10 script damages the player (not verified for other maps).
  - **The projectile damage modifier is read from the owner's slot at impact** (`cause_damage` reads `k->fire.damage_mod` from the attacker's
    CURRENT slot): a bolt in flight when its owner is suspended and the slot reused picks up the new occupant's modifier. Rare; a dead owner keeps
    its value.
  - **Weapon firing parameters.** A weapon's `actor firing parameters` actv wins over the variant in OpenCE; the palette variants' own weapons
    carry none in any map (checked), so the resolved block always equals the variant's. Vehicle weapons (warthog gun, scorpion cannon, banshee gun,
    turrets) do carry them in 9 of 10 maps and the gunner actvs are not baked. The weapon an actor actually holds at runtime (a picked-up weapon)
    may differ from the variant's initial weapon; the baked block is for the initial one. Melee/berserk melee ranges and the encounter grenade
    timeout stay the variant's own (`actions.c` :2391 reads one range through the firing variant; no shipped data differs).
  - **Actors without a linked variant** (`variant_tag` never set, not in the bin, bin missing, tables off) fall back to a per-kind table: flat
    8 / 12 / 45 damage, no `weapon_damage_modifier`, a10 burst numbers. That is legacy strength, i.e. the old "Normal feels like Legendary".
    All campaign actors carry `variant_tag`, and `tick_actor_vitality` links lazily on the first update after it is set.
  - **Weapon balance changes for the player.** Player weapons also go through the chain. Against LINKED actors they now get the tag material
    modifiers (plasma rifle bolt x2.0 on an elite shield, pistol x0.8, pistol and sniper x0 on a jackal shield, plasma pistol / charged bolt
    vs the human armor x0.2) and headshots. This is OpenCE's behaviour and it differs from the legacy DC numbers (flat per weapon, no materials).
  - **Memory.** `gameplay_actor_t` 324 -> 408 B, `gameplay_player_t` 40 -> 52 B, `gameplay_t` 47,700 -> 50,412 B (the checkpoint copy grows by the same
    2,712 B). A `gameplay.c` assembly compile with the project SH4 flags (`-S -O2`, RTL stage) is clean, no ICE; the SH4 build was not linked or run.
  - **bipeds with `indirect_material` NONE** (monitor in c10, c20, d40) are stored as 0xFF in a `u8`; a consumer must compare it as NONE.
- **`level.c` wiring (CONFIRMED by reading `src/level.c` on 2026-10-17 after the change landed; the host harness tests do not run it).**
  - `populate_actors`: after every successful `gameplay_spawn` (the first spawn and a respawn after a suspend, which clears the link) an unlinked slot
    calls `gameplay_set_actor_variant_tag(&gameplay, slot, s->variant_tag)` (actors.c:2400 `actor_customize_unit`), before the scripted health
    (`scripted_actor_health`: a `CAMP_ACTOR_HEALTH` value is the absolute amount over the UNSCALED variant maximum, capped at it, times the enemy
    or friend vitality row; an actor the bin does not list keeps the plain value). The setter leaves `a->variant_tag` alone: `level.c` still uses
    `variant_tag == GP_INVALID_ID` as its first-time marker.
  - `CAMP_PLAYER_MAX` (`unit_set_maximum_vitality`): also `gameplay_set_player_max(&gameplay, value, shield)` next to the existing percent refill
    and `shield_off` lines. The scripts' own maxima (`player_max_body` / `player_max_shield`) are the UNSCALED values `CAMP_PLAYER_CURRENT` divides by
    (`unit_scripting_commands.c:93`) and now default to the cyborg's 75 / 75 (were 100 / 75); only the a10 Normal tutorial script sets 100 / 75.
  - New game, map reset and `campaign_begin_state`: `player_max_body = player_max_shield = 75` and `gameplay_set_player_max(&gameplay, -1, -1)`
    (the cyborg's table values). A VMU save restore (`checkpoint.player_max_*` from the save, 75 when the save has none) calls
    `gameplay_set_player_max` on the restored combat state; the in-session checkpoint restore copies `gameplay_t` wholesale. A save written before
    this change stored 100 as the body maximum: it restores as a 100-point maximum (HYPOTHESIS: only the old a10 tutorial value, harmless).
  - The aivox death proxy reads `death_flags & GP_HITF_KILLED_INSTANTLY` (OpenCE `unit_make_damage_sound`'s killed-instantly input, damage.c :1229).
  - The HUD's shield charging flag still reads `gameplay.player.hurt_delay <= 0 && shield < 100` (`hurt_delay` is now `shield_stun / 30`, so the
    shield meter shows charging 6 s after the last hit).
- **Superseded statements.** The M4 section's "OPEN (user decision) - the DC actors use the legacy health model" is RESOLVED by this change
  (below, edited in place); the W8 text about 3 in flight and the difficulty-scaled accuracy roll is edited; the M1 line about `weapons.bin`
  version 2 is a history line (the current version is 4).
- **Tests.** `tests/weapon_test.c` (320 checks: every difficulty row, the team mapping, every a10 actv field, the vitality rule, modifiers, bodies,
  bands, a synthetic v4 blob with every field round-tripped and 21 deliberate corruptions each refused), `tests/test_weapons.py` (32: the exporter
  against the tag numbers, all-map invariants, fake tag tests for firing from the weapon, the vitality fallback and the `gp_kind` rule),
  `tests/gameplay_test.c` (rows and pools, the per-hit table per difficulty, ally and friendly hits, headshots, recharge rules, the fire machine,
  the Monte Carlo hit rates against the OpenCE model, determinism of a live fight across a checkpoint copy, player velocity; 14 mutations of the
  chain each killed; output `gameplay state 50412 bytes; ok`). Full `unittest discover`: 913 tests, the 2 known failures outside this change
  (`test_mapeditor_core` pak decode, `test_scripted_impostors` `prop_requires_card`). Fuzzing the v4 loader with 200,000 mutations: no crash
  (no ASAN available).
- **Boot checklist (for the user).** See ROADMAP.md "Difficulty, enemy fire and headshots": Normal enemies hit about half as hard as before and miss at
  range; Easy, Normal and Legendary feel distinct; pistol head shots kill; marines and elites flinch less (real shields); the player shield
  waits 6 s before it recharges; the tutorial shows 100 / 75.

## Player melee (2026-10-19)

The Chief's melee tap used to fire one invisible 0.8 wu ray for a flat 60 with a 0.7 s timer: no hand swing, no tag damage, no timing,
no block rules. It now follows OpenCE; weapons.bin is **version 5** (v4 files are refused; `tools/assets/export_weapons.py` rebuilds every map).

**Confirmed in OpenCE (read, not guessed):**

| What | Source |
| --- | --- |
| Start: no swing under way (`player_melee_ticks == 0`), the melee button (`_unit_control_use_equipment_bit`), the weapon does not prevent it (weapon flag bit 9 `prevents melee attack`, or trigger 0 charging / charged = `weapon_overcharged`), `current_zoom_level == NONE` | `units/bipeds.c:4348-4362`, `items/weapons.c:828,749` |
| The swing stops a reload (`weapon_stop_reload` -> `weapon_reset`: a reload past half completes, the triggers reset) and sends the first person `melee` message | `bipeds.c:4378-4381`, `items/weapons.c:764,2174` |
| Length = the melee first person animation's frame count (slot 13); the blow lands `key frame index` ticks in; both lose a quarter of the frames (`>> 2`) | `bipeds.c:4382-4397`, `items/weapons.c:1363,1387` |
| Per tick: `ticks == attack_tick` -> `unit_cause_player_melee_damage`, then `--ticks` | `bipeds.c:4401-4406` |
| While `player_melee_ticks > 0` the weapon is user-busy: no trigger is down (no firing) | `units/units.c:6047`, `items/weapons.c:3181` |
| First person melee state: any state may enter it, cross-fade 0 frames, returns to idle | `interface/first_person_weapons.c:1051,1731,2251,2299` |
| Blow: 5 x 5 rays from the head, `aim * 0.8 + (i * cross + j * perpendicular) * 0.1`, i, j in -2..2; a biped beats a non-biped, a nearer biped beats a farther one; a structure gives only its material while nothing was struck | `units.c:9037-9169` |
| Damage = the weapon's `player melee damage` jpt!, `damage_data.scale` = forward speed * 30 / run forward speed (0..1), 1.5 airborne more than 15 ticks; only a biped takes it; a machine struck calls `machine_try_to_open_with_damage`; the `player melee response` jpt! hurts the swinger | `units.c:9197-9347` |
| `machine_try_to_open_with_damage`: a machine with flag bit 3 `opened by melee attack` -> `device_set_actual_position(1.0)` | `devices/device_machines.c:170` |
| Sound when a material was struck: that material's `melee hit sound`, then the damage effect's `sound` | `units.c:8843-8880` (`unit_melee_sound`) |

**Where it lives:** `weapon.c` (`weapon_melee_begin` / `weapon_melee_update`, the `wpn_melee_t` record), `fp_weapon.c` (`FP_STATE_MELEE`),
`gameplay.c` (`gameplay_melee`, the damage chain with the jpt! passed directly), `devices.c` (`devices_trace_hit`, `devices_melee_open`),
`level.c` (`player_melee_blow`, the trigger, `world_trace_m`, sound preload).

**weapons.bin v5 melee block** (header `reserved` -> `melee_off`): per weapon 40 B `{damage sound, animation sound, damage min / lo / hi,
response min / lo / hi, damage idx, response idx, frames, key frame, sound frame}` then `u32[33]` of the materials' `melee hit sound`.
a10 values: pistol jpt 40 / 50-60, 45 frames, key frame 4 (34 ticks, the blow on the 5th); rifle 37 frames, key frame 3.

**Dreamcast adaptations (concrete platform reasons, smallest change):**

* Actors are struck through the existing 3-sphere body approximation (`body_hit`), not the collision model: the DC keeps no per-region
  collision for actors (hardware / memory). The body material for the sound and the damage comes from the baked height bands, as for bullets.
* The scale uses the movement throttle (1 = the run, x 0.55 crouched) instead of `translational_velocity . forward * 30 / run_forward_speed`:
  the DC player moves by throttle and has no velocity object. The two agree at a steady run. The airborne time is counted in seconds (0.5 s = 15 ticks).
* The head marker is the camera eye (`cam`), the aiming vector the camera forward.
* The animation's sound plays on its `sound frame index` tick of the swing (the Xbox animation system plays it from the frame; the swing runs on the same 30 Hz tick).
* NTSC frame counts (the port's PAL remap, `pal_tags_first_person_frames`, is not carried).

**Not done / evidence missing:**

* A vehicle struck is not shoved (`vehicle_accelerate`, `units.c:9227`): the player's vehicles are driven by the chief only seated, and no case needed it.
* A door's collision material is not baked (`coll_model_trace` reports none), so bashing a door opens it but plays no material sound. The BSP surfaces do carry one.
* The unit tag's `melee damage` fallback (a weapon with no `player melee damage`, `units.c:9204`) and the port's unarmed melee are not wired: every shipped player weapon has a melee jpt!.
* Not verified on hardware: user boot test pending (dev image only).

## Grenade sounds (2026-10-19)

Confirmed in OpenCE:
- Throw: `units/units.c:4613 unit_throw_grenade_begin` plays the matg grenade's `throwing effect` at the thrower (`weapons\frag grenade\effects	hrow` -> `throwgren`; the plasma grenade uses the same sound).
- Pickup: `items/equipment.c:64 equipment_handle_pickup` plays the equipment's `pickup sound` unspatialized at volume 1 (`grenade_ammo`, `grenade_plas_ammo`).
- Bounce: `items/projectiles.c:1705-1742` (`projectile_collision`) plays the material response's default (or potential) effect when the impact velocity is above 1/120; frag has dirt / metal / energy / water sounds, plasma has dirthits / med_splash.
- Detonation started (plasma, `detonation started` effect `dirthits`): `projectiles.c:1733`, once the grenade stops or sticks and its timer is not yet running.
- Explosion: `projectiles.c:1438` the projectile's `effect` (`expl`, `plasmagrenexpl`); `:1465` the struck material's `detonation effect`.

Port: `export_weapons.py` writes these sounds into weapons.bin (grenade throw / pickup sound, projectile started sound, response default / potential / detonation sound; records now 76 / 200 / 60 B, version 5 kept: it has not shipped). `gameplay.c collide / detonate` emit `GP_EVENT_SOUND`; `level.c world_sound` plays it louder when near and panned by side (the port has no OpenCE sound distance model). The explosion sound plays for every exploding projectile (rocket included), bounce / started / material sounds only for grenades.

Not done: the plasma grenade's flight loop (`lsnd plasma_projectile`, a projectile attachment) and its armed effect; the throw animation's own sound frames; actors throwing grenades (the port has no actor throw yet, so there is no enemy throw sound). Not verified by ear: the user boots the dev image.

## Needles (CE fidelity plan A2, 2026-10-21, coded, SH4 compiled, not booted)

User report: needler rounds are white and hard to see. OpenCE draws a needle as its model (`weapons\needler\projectile\projectile`, shader `needler luminous`, the `needler needles` map) plus the `needler contrail` contrail, both additive with white vertex colour: the pink is in the maps. The port drew a 0.012 wu magenta-tinted muzzle-flash streak (about one pixel, the flash sprite's hot white core). Now a needle is one additive quad of the `needler contrail` map (new fx sheet `FX_SHEET_NEEDLE`, resolved by path per map), 0.04 wu wide, white vertex colour; a stuck needle keeps a steady glow (OpenCE has no pulse). Without the map (a map that lacks the needler, or a failed upload) the old streak stays. Departure: the needle model itself (10 vertices, converted in a30 `models.json`) is not drawn; the contrail map stands in for both.

## Vehicle weapons (CE fidelity plan G / V1, 2026-10-21, coded, host tested, SH4 compiled, not booted)

Caveman summary: vehicle guns shoot now. weapons.bin **v6**. Warthog chaingun, gun turret, Banshee bolts + fuel rod, Ghost bolts, Scorpion cannon + machine gun, Wraith mortar are real weapon records; the seated gunner (player or AI) fires them through the W8 projectile pool. Plus the two phase A sound leftovers: plasma pistol charge start, needle super-combine boom.

**Data (`tools/assets/export_weapons.py` VERSION 6, `src/weapon.c` WEAPONS_BIN_VERSION 6; all ten maps rebuilt: `build_map.py --all --only weapons`, `build_map.py --map a10 --only weapons`).** Header 112 B (v5 80 + vehicle_weapon_count, mount_count, vfire_off, mount_off, sound_off, and for the V2 run-over the matg `vehicle collision damage` jpt! index and its 1000 / 1000 / 1000). Weapon records 8.. are every weap of every vehicle palette entry (palette order), packed like a player kind, their triggers after the AI variant triggers (the v5 trigger / projectile indices do not move). `wpn_def_t`: `chamber_ticks` (magazine `chamber time` x 30, in the old pad) and `charge_sound` (the old `reserved`). `wpn_damage_def_t` + `vehicle_passthrough_penalty` (144 B, read by phase F). New blocks: vfire (`wpn_ai_fire_t` of the weapon's `actor firing parameters`), mounts (`wpn_mount_t`, 228 B per armed vehicle type: trigger markers, aiming screen bounds, aiming speed limits, flags), sounds (each trigger's charging effect sound, each projectile's super detonation sound). Counts: b40 6 vehicle weapons / 7 mounts, c40 5 / 6, a10 2 / 2 (the cinematic hog and scorpion), c20 0. Limits raised: triggers 48, projectiles 32, damage effects 48.

| Weapon (b40 tag values) | Triggers | Ammo rule | Mount |
|---|---|---|---|
| `warthog gun` | 8 -> 15 rounds/s, hitscan bullet | none (magazine 0 rounds, rounds per shot 0) | aiming screen: yaw all round, pitch -15..+35 deg, pi rad/s, 600 deg/s^2; 1 marker |
| `banshee gun` | bolts 5 -> 6 /s (no magazine); fuel rod (magazine 1, chamber 4 s, chambered every shot) | reserve 9999, never spent | no aiming screen (fixed guns, AI cannot rotate); bolts from 2 markers, rod from 1 |
| `scorpion cannon` | shell (magazine 1, chamber 4 s); machine gun 15 /s | as the Banshee | aiming screen yaw all round, pitch -15..+35 |
| `c gun turret gun` | bolt 4 -> 5 /s | none | aiming screen yaw all round, pitch -25..+45; 3 markers per shot (`uses weapon origin`) |
| `ghost gun` | bolt 5 -> 6 /s | 50 loaded, reload instant, chamber 0.3 s | pitch -45..+20 only, AI cannot rotate; 2 markers |
| `wraith mortar` | 0.5 /s | 10 loaded, chamber 0.3 s | pitch 0..+90 |

**OpenCE trace (CONFIRMED, file:line).** `units/units.c` :5570-5600 the vehicle copies its gunner's `desired_aiming_vector` and trigger control; :8348 `unit_update_driver_and_gunner` (the gunner-flag seat; a driver seat with the flag guns too); :5833-5880 the aiming update (velocity / acceleration limits, a snap when both are 0), :9699 `unit_euler_aiming_update`, :7543 `unit_clip_to_aiming_bounds`, :11497-11550 the bounds = the vehicle antr `stand` seat weapon class aiming screen (right / left / down / up frames x deltas; slot 25 aiming still). `items/items.c` :188 a vehicle weapon never belongs to a player (the vehicle unit has no player_index) -> `weapons.c` :1546 its reserve is never spent, :2784 its heat stops at the overheated threshold. `items/weapons.c` :1935 can-fire-again (idle ticks + 1 >= 30 / rate; idle counts only while it does not fire, :3291-3299), :2591 trigger fire, :2640 the must-be-chambered flag, :1713 / :1351 the reload timer is the first person reload animation (a vehicle weapon has none: 0 ticks), :1564 the chamber timer, :2373 `trigger_create_projectiles`: an invisible vehicle weapon's effect object is the vehicle (:1885), markers `primary trigger` / `secondary trigger`, every marker when the trigger has `uses weapon origin` (flag 5), else the first; a gunner shoots along the marker forward (use_aiming_vector FALSE). `ai/actors.c` :984 `actor_get_weapon` (a gunner's weapon is the vehicle's), :1595-1630 `input.vehicle_gunner`; `ai/actor_combat.c` :441 the firing variant = the weapon's `actor firing parameters`, :402-436 the weapon vector (the vehicle forward when `ai weapon cannot rotate`), :2013-2030 a burst waits until weapon . aim >= 0.97. Charge sound: no shipped trigger has a `charging effect` (weapons.c :2915 reads a null tag on every map); the plasma pistol's charge is its lsnd attachment `plasma rifle\charging` on object function d, fed by weapon input b `primary charged` -> its start sound `startcharge` (export_weapons.py `charge_sound`). Super combine: `projectiles.c` :1410 the super detonation effect replaces the detonation effect.

**Runtime.** `src/vehweapon.c/.h` (portable): per vehicle slot the aim (yaw / pitch acceleration plan inside the bounds), trigger ramps, idle ticks, magazine / chamber, heat, and the shots (origin at the marker, direction = the clipped aim when there is an aiming screen, else the marker forward; error cone). `src/level.c vehicle_guns_frame` (30 Hz, after the vehicles ran): the seated player in a gunner seat aims with his facing, fire = primary trigger, grenade = secondary (Banshee fuel rod, tank machine gun); an AI gunner (`gameplay.c gunner_attack`, registered by `gameplay_set_gunner_ops`) runs the combat fire model with the vehicle weapon's firing variant and pulls through the level; a fighter's AI pilot (phase F) fires the bolts while `vehicle_fighter_wants_fire` and aligned (0.97), the fuel rod on a strafing run when its firing variant's special fire mode is the secondary trigger. Shots: hitscan -> `gameplay_hitscan_def`, else `gameplay_fire_projectile` (owner -1 the player, else the actor slot). The fire sound plays at the muzzle (`world_sound`). Armed gun turrets are enterable by the player now (`vehicle_defs_t.armed_mask`, `vehicle_find_seat`). Preload: vehicle weapon fire sounds, the charge start, the super detonation (`level.c` sound preload); the sfx gate (`sfx_areas.py`) also checks `charge_sound` / `super_sound` (all ten maps already pack them: no sfx rebuild needed).

**Dreamcast adaptations / not done (honest).** (1) Since 9c AIM (docs/archive/feature/VEHICLES.md "Gun turrets turn") the gun nodes are posed by the aiming screen and a held trigger fires from the posed marker; since 9c AIM_barrel a player shot goes along the posed barrel (`weapons.c:2497-2502`) and an AI shot at its burst target by `actor_aim_projectile` (ballistic for the Wraith mortar, within 30 deg of the weapon vector; docs/archive/feature/VEHICLES.md "Where the shots go"). (2) Since aim_line (2026-10-25, docs/archive/feature/HUD.md "Where the shot goes") a player gunner's rounds go through `player_aim_projectile`: toward what is under the reticle, bent to the autoaim target, within the weapon's cone. (3) Projectiles do not inherit the vehicle's velocity along the shot (`unit_adjust_projectile_ray` :5007). (4) The weapon state is not checkpointed (a revert gives a fresh, loaded gun). (5) The AI pulls the trigger one tick per AI shot interval (the port's actor model), not a held trigger. (6) The charge plays the lsnd start only; its loop (`charge`) needs a loop voice (SFX_MAX_LOOPS 8: ambient 6 + vehicles 2). (7) Banshee fuel rod: the special fire situation and chance are not exported (HYPOTHESIS: strafing runs only). (8) `shz_atan2f` is 0.01 rad off; vehweapon refines it with one Newton step so the aim does not creep.

**Tests.** `tests/vehweapon_test.c` (b40 bin: hog aim speed / bounds / cadence 8..15, Banshee 2 bolts + a rod every 4 s, tank shell every 4 s and machine gun 15/s, ghost reload, turret 3 markers, mortar), `tests/test_weapons.py VehicleWeaponTests` (records, fire rows, mounts, charge / super sounds on every map), `tests/weapon_test.c` (v6 synthetic blob and its breaks, `WPN_EV_CHARGING`), `tests/gameplay_test.c seated_gunner` (c40 turret gun: pulls, aims at the player, a passenger never fires) and the super detonation sound.

**Boot checks.** a30 / b30: sit in the Warthog gunner seat (W-gunner): the chaingun fires, spins up, hits; a marine in the gunner seat shoots enemies. a50: man a gun turret (now possible) and fire; covenant turret gunners shoot at you (3 bolts per shot). a30 mid Banshees (phase F flight): bolts from both wing guns, fuel rods on strafing runs. b30 needler: the super-combine boom. Plasma pistol: the charge start sound.

## Numbers parity pass 2026-10-30 (code + tests, nothing booted)

Audited against OpenCE with four read-only traces (weapons, damage model, player movement, enemy AI); the matches are listed in the session reports, the changes are:
- **Player movement** from the tags (`src/player_motion.h`, bipeds.c :3775-3864, :893-940, :2225-2250, :1879-1907; docs/CONTROLS.md "How the Chief moves").
- **Weapons.bin v12/v13**: the damage record carries camo damage, stun, maximum stun, stun time and instantaneous acceleration (164 B); the AI fire record carries the actv grenade decision (224 B). v10 to v12 files still load.
- **Player stun** (units.c :7231-7290): speed, turning and jump x(1 - 0.8 stun), clamped by the matg stun times. **Camo** falls by a damage's `active camouflage damage` (:7050). **Knock-back**: a hit's instantaneous acceleration x the cyborg's acceleration scale 0.7 throws the player (damage.c :1040-1110; actors and vehicles are NOT pushed yet).
- **Friendly damage** is on in the campaign (`gameplay_t.friendly_damage`, game_engine.c:7889); FIREFIGHT / OUTPOST keep their ally rule.
- **Major upgrades** (ai.c :586-624, encounters.c :3216): ai.bin carries each squad's `major upgrade`; level.c rolls it per spawn row from the id and difficulty (no error diffusion).
- **AI grenades** (actions.c :2066-3352, actor_combat.c :805-999): the decision chain in `gameplay.c` (`grenade_update`), the wind-up is the clip's key frame (37 ticks, grunt 29), no clip is played; `ai_grenades` is a script switch (CAMP_PLAYER_GRENADES).
- **Fall damage** is the capped `globals\falling` damage (155), not a kill; the **over shield** does not decay in the campaign (damage.c :2056).
Not done: perception from the actor tags (the flat 18 wu sense radius stays), the melee backstab kill (`lethal to the unsuspecting`), knock-back of actors and vehicles, the per-tick rate-of-fire re-evaluation (weapons.c :1935; it moves the plasma rifle's shots to overheat from 25 to 24, left as pinned), the rocket launcher's first person offset, the thrown grenade's origin and speed from the tags.
