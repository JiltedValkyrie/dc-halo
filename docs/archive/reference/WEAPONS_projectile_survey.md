# Projectile pool spec for Halo DCE: all player weapons, AI weapons and grenades share one pool

I did not edit or build anything. All tag values below come from `halotags.load_map` on a50 (pistol, AR, sniper, needler, plasma pistol, plasma rifle, matg grenades), c40 (rocket launcher, shotgun) and a10 (matg, bipeds). OpenCE paths are relative to `<OpenCE checkout>/source`.

## 1. OpenCE reference (functions and lines)

**`items/projectiles.c`**
- **Caps (:250-251):** `MAXIMUM_PROJECTILE_COLLISIONS_PER_UPDATE=10` and `MAXIMUM_COMBINING_PROJECTILES=6`. Enums are at :147-197: datum flags, definition flags (bit0 oriented along velocity, 1 ballistic aim, 2 max time if attached, 3 super combining, 4 combine with parent velocity), actions (none, detonate, disappear) and timer starts (immediately, after first bounce, when at rest).
- **`projectile_new` :521**
  - Timer delta is `1/(timer_ticks)`, using timer_lower if the "max time if attached" flag is set, otherwise a random value between lower and upper.
  - Arming delta is `1/(arming*30)`. Either delta stays 0 if it is under one tick.
  - Velocity starts as `forward*initial_velocity`, plus the velocity it was spawned with.
  - The contrail attachment index is found at :577.
- **`projectile_calculate_deceleration` :1165 and `_from_distances` :1110:** `decel = (v0² − vf²) / (2·(range_hi − range_lo))`. `deceleration_timer_delta = range_lo / v0`; if range_lo is 0, the deceleration timer starts at 1.
  - Quirk kept on purpose (:1197): `maximum_damage_distance` uses the *water* upper bound even in air.
- **`projectile_update` :665**
  - Arming and deceleration timers advance at :692-693.
  - Timer starts at :695-707. **Gotcha:** "after first bounce" (:697) falls through to "when at rest" (:700), so it behaves as when-at-rest. Keep this.
  - The timer is forced on while attached or already counting (:709).
  - The move loop (:727) runs while there is time left in the tick, the projectile is not attached or at rest, and it is not parented.
  - **Homing (:753-814):** the per-tick angle is `guided / 30`, scaled by the matg "guidance vs player" value when the target is a player. That value is 0.5 / 0.5 / 0.75 / 1.0 for easy, normal, heroic and legendary (a10). Wander offset scale is 1 beyond 10 wu, `(d−2)/8` between 2 and 10 wu, and 0 under 2 wu. Velocity is rotated by that angle about `cross(v, to_target)`, only when `dot(to_target, v) > 0`.
  - **Deceleration (:822-864):** the disappear branch at :849 fires when range and timer are both 0 and `vmin ≤ vf`. This is what retires plasma rifle bolts once they slow to their final velocity.
  - **Gravity (:872-877):** `global_gravity = 0.0035651792` wu/tick² (physics.c:287), times air_gravity_scale.
  - **Max range (:885-898)** sets the detonate action.
  - The collision call at :918-953: `t` gives the remaining time, the remaining time's gravity is added back, a hit with `n.k > 0.3` sets collided-once, and the ignore object is cleared after the first hit.
  - The 10th collision forces detonation (:956).
  - At the end, detonation waits until arming reaches 1 (:1084).
- **`projectile_collision_test_line` :1274:** one line trace, plus two side lines when `collision_radius > 0`. The port can use one swept-sphere trace instead.
- **`projectile_detonate` :1337**
  - Super-combine (:1357-1418) applies only when the parent is a biped with **no player index** (or the game engine is running). It needs **more than 6** unexploded children of the same definition. Children beyond 6 get timers set to 0; the remaining 6 are marked already-exploded with randomized timers. The super effect is placed at the parent's origin.
  - Detonation effect at :1435 (its `jpt!` parts produce the area damage).
  - Attached detonation damage goes straight to the parent (:1449).
  - Material detonation effect at :1465.
- **`projectile_collision` :1501**
  - `damage_scale = clamp((speed − vf) / (v0 − vf))`, or 1 when v0 equals vf (:1534).
  - Impact damage on an object hit (:1545).
  - Response selection (:1591-1614): impact velocity and angle get noise, then the potential response is used if it passes the angle and velocity bounds (an upper bound of 0 means unbounded), the only-against-units flag, and the skip fraction.
  - **Overpenetrate (:1645):** on an object, velocity is scaled by `1 − initial_friction` and that object is ignored next. On the world, it becomes attach if `timer_hi != 0`, otherwise detonate.
  - **Reflect (:1675):** `v = (1−perp_f)·tangent − (1−par_f)·normal_component`. Here "parallel" means along the normal.
  - Detonate if `|v| < vmin` (:1716). At rest if `|v|² < 1e-4` (`_real_epsilon`, real_math.h:17) and `n.k > 0.3`; with `timer_hi == 0` it then detonates (:1722-1731).
  - **Attach (:1800):** for super-combining projectiles, each hit zeroes the timers of all same-definition siblings already on that object. The projectile is attached to the node, and "max time if attached" switches to timer_hi.

**`items/weapons.c`**
- **`projectile_distribute` :2321:** quirk: with an odd count, index 1 also gets offset 0. No player weapon uses a fan distribution, so this is irrelevant here.
- **`trigger_create_projectiles` :2373**
  - Player shots get `first_person_weapon_offset` (:2460) and a target from `player_aim_projectile` (game/aim_assist.c:550). In the port that is `aim_cur.actor`, used as the homing target. Actors take their target and error from `actor_aim_projectile` (:2480).
  - **Error (:2531):** `lerp(error_lo, error_hi, trigger->error)` (or the analog primary trigger), then `random_vector_in_cone(inner, error)`. This is skipped when the trigger has use-error-when-unzoomed **and** the weapon is zoomed (:2540). The sniper trigger flags 1032 include bit10, so a zoomed sniper shot has no error.
  - Projectiles-per-shot loop at :2514. Tracer every `rounds_between_tracers` (:2525).
  - Quirk: :2521 always spawns the primary trigger's projectile.

**`objects/damage.c`**
- **`area_of_effect_cause_damage` :1929:** finds objects within `cutoff_radius`.
- **`area_of_effect_cause_damage_to_object` :2369**
  - For units with core radius > ε (:2406): 4 offset rays, each followed by a ray to the target (8 traces). Otherwise a single direct trace (:2487).
  - The "does not hurt owner" and "does not hurt friends" flags are checked at :2507 and :2513.
  - **Scale (:2565):** `scale = clamp(1 − (d − falloff) / (cutoff − falloff))`. Damage is applied only if scale > 0.
- **Damage amount (:1471-1478):** `((1 − s)·damage_min + rand(lo, hi)·s) · multiplier`. Area damage is triggered from effects.c:1759.

**Grenade throw (units.c:11917-11967):** velocity is `aim · unit.grenade_velocity / 30`. The cyborg value is **10 wu/s** (elite 15, grunt 10). The origin is the camera plus matg `grenade_origin` (0, 0.05, 0) along forward, up and left. A premature throw scales the power.

## 2. Real tag values

Velocities are wu/tick (the cache stores them already postprocessed). Guided angular velocity is rad/s, which OpenCE divides by 30.

| projectile | v0 / vf | grav | range | dmg range | radius | flags / timer | damage (min, lo..hi) | key responses |
|---|---|---|---|---|---|---|---|---|
| pistol bullet | 10 / 10 | 1 | 40 | 0-100 | 0 | 0 | impact 25, 25..25, flags 2 | glass(9), leaves(29) overpenetrate; hunter shield(32) reflect; else disappear |
| AR bullet | 10.8 / 10.8 | 1 | 40 | 5-15 | 0 | 0 | 10, 10..10 | **overpenetrates flesh** (11,13,14,15,17,21,23,24, friction 0.7); 16, 32 reflect |
| sniper bullet | 33.3 / 33.3 | 0 | 1000 | 1000 | 0 | 0 | 101, 101..101 | overpenetrates all flesh and the elite shield (30) |
| shotgun pellet ×15, error 0.1745 | **4.667** / 3.333 | 1 | 40 | 1.5-3.0 | 0 | 0 | 8, 18..25 | 9, 28 overpenetrate; 29 overpenetrate with skip 0.9 |
| plasma pistol bolt | 0.833 / 0.5 | 0.1 | 50 | 20-50 | 0 | 0 | 10, 16..20, flags 4 | all disappear except 32 reflect |
| charged bolt (trigger 1) | 0.5 / 0.3 | 0 | 40 | 5-20 | 0.1 | flags 1, guided 0.506 | 70, 70..70 | potential **detonate** everywhere; effect "detonate" has no `jpt!` |
| plasma rifle bolt | 1.667 / 0.833 | 0 | 0 (→ disappear at vf, about 50 wu) | 20-50 | 0 | 0 | 10, 12..14, flags 2052 | disappear; 32 reflect |
| needle | 0.1333 / 0.1333, vmin 0.0667 | 0 | 20 | 0-100 | 0 | flags 11 (orient, ballistic, super), at rest, timer 0.75, guided 1.5708 | impact 0; attached 10, 10..10; super "explosion" 40, 60..60, r 0.5/1.0, core 0 | **attach** on world and flesh; stone(2) potential reflect at angle ≤ 0.436; metal(5-7) ≤ 0.611; 10, 16, 18, 32 reflect; water overpenetrate |
| rocket | 0.4 / 0.333 | 0 | 128 | 0-100 | 0.1 | 0 | area 80, 300..330, r 0.5/2.0, **core 0.6** | detonate everywhere |
| frag (matg 0) | thrown | 1 | 0 | – | 0 | flags 2, arming **1.5**, timer **0.5**, after first bounce (= at rest) | area 80, 120..120, r 1.5/2.5, core 0.4 | **reflect**, par/perp friction 0.8/0.9 (stone 0.7/0.8, snow 0.9/0.95, glass 0.8/0.9) |
| plasma grenade (matg 1) | thrown | 1 | 0 | – | 0 | flags 6, at rest, timer **2.0** | attached 80, 120..120 to parent; area 80, 120..120, r 0.5/2.0, core 0.4 | reflect 0.9/0.95; potential **attach**, potential flags = **only against units** |

Every projectile has 33 material responses.

Visual attachments:
- AR bullet: `cont`.
- Sniper: `cont`.
- Plasma rifle bolt: `ligh` + `cont`.
- Charged bolt: `ligh` + `effe` sparks + `cont`.
- Needle: `cont`, model `weapons\needler\projectile\projectile`.
- Rocket: exhaust `effe` + `cont` + `pctl` + `lsnd`, model `weapons\rocket launcher\projectile\projectile`.
- Frag: smoke `effe` + `ligh`, model.
- Plasma grenade: armed `effe` + `ligh` + `lsnd`, model.

## 3. Problems in the current port

1. **Shotgun pellets fall on the wrong side of the hitscan cutoff.** Their v0 is 4.667, under `HITSCAN_VELOCITY = 5.0` (`tools/assets/export_weapons.py:68`), so they would become 15 pool entries per shot. Lower the cutoff to 4.0 so pellets stay hitscan. Hitscan then needs OpenCE's distance damage scale: `s = 1 − clamp((d − lo) / (hi − lo))` when v0 ≠ vf. For pellets that is full damage to 1.5 wu, falling to `damage_min` 8 at 3.0 wu.
2. **Hitscan stops at the first actor.** `gameplay_hitscan` (`src/gameplay.c:271`) has no overpenetration. AR and sniper rounds should pierce flesh: the AR keeps full damage because v0 equals vf, and its speed is restored to vf at :857.
3. **Explosion damage is wrong.** `explosion()` at `gameplay.c:419-440` uses 180·(1 − d/2.5). It should use `((1−s)·min + rand(lo,hi)·s)` with the falloff/cutoff scale. For a frag that is 120 inside 1.5 wu and 80 near 2.5 wu.
   - `combat_event` hardcodes radius 2.5 (`src/level.c:3916`).
   - Only one explosion is processed per tick (`gameplay.c:449`); later ones are skipped.
4. **Grenade throw doesn't match OpenCE.** `gameplay_throw_grenade` (`gameplay.c:614-616`) uses 4 wu/s plus 1 upward, a 2.0 s fuse, and sticks on any hit. OpenCE uses 10 wu/s along the aim, the matg origin offset, arming 1.5 s and the at-rest timer.
5. **Trace callbacks don't return a surface normal.** The `gameplay_world_t.trace` callback (`src/gameplay.h:97`) and `world_trace` (`level.c:3855`) return only a fraction. `coll_trace_t` (`src/collision.h:7-10`) and `devices_trace` (`src/devices.h:29`) both have the normal, which reflect and attach need.
6. **No surface materials.** `src/collision.c` has none. Use material 2 (stone) as the BSP default for now; adding a material byte per collision surface can come later.
7. **Particle sheets only work on a10.** `fx.c:7` hardcodes the sheet tag indices {1323, 1254, 84, 83}, which are per-map. Resolve them by path per map.
8. **`weapons.bin` can't carry rocket damage.** `trigger_record` (`export_weapons.py:175`) only stores impact or attached damage, so the rocket gets damage NONE (its damage lives in the effect's `jpt!`). Charged bolt and needle area damage are also missing.
9. **Leftover grenade code.** The debug grenade draw at `level.c:3728`, `GP_MAX_GRENADES`, and `tests/gameplay_test.c` all reference `grenades[]`.
10. **Combat event is built for the pistol.** `combat_event` (`level.c:3907`) defaults to the pistol sound. Add `GP_EVENT_PROJECTILE_IMPACT` and `GP_EVENT_DETONATION` (id = projectile def, `to` = normal or radius).

## 4. `weapons.bin` v3 (`export_weapons.py`, `src/weapon.c` and `weapon.h`)

**Header:** add `projectile_count`, `response_count`, `projectile_off`, `response_off`. The header grows to 48 B (`HEADER` at :71, `header_t` assert at `weapon.c:25`). Bump `VERSION` (:64) to 3.

**`wpn_projectile_def_t`, 160 B, one per unique `proj`.** Collect them from the 8 weapon triggers, the matg grenades, and every actor-variant weapon trigger (so AI-only weapons work). Exporter-precomputed fields:
- Header: `tag`, `flags`, `timer_starts`, `render_class`, `response_index[33]` (u8 into the response table).
- Motion: `collision_radius`, `v0`, `vf`, `vmin`, `max_range`, `gravity_per_tick²` (= scale · 0.0035651792), `decel`, `decel_timer_delta`, `max_damage_distance` (water upper, the OpenCE quirk), `guided_rad_per_tick` (/30).
- Timers: `arming_delta`, `timer_delta_lo`, `timer_delta_hi`.
- `impact {min, lo, hi, flags}`, `attached {min, lo, hi}`.
- `area {min, lo, hi, falloff, cutoff, core, flags}`: the first damaging `jpt!` of the detonation effect, reusing `effect_damage()` at :117.
- `super {min, lo, hi, falloff, cutoff}`.
- Tags: `model_tag`, `contrail_tag`, `detonation_sound`, `flyby_sound`, `impact_effect_sound`, light color as RGB565.

**`wpn_response_t`, 48 B, deduplicated** (at most about 10 per projectile): `default` u8, `potential` u8, `pflags` u8, `scale_by` u8, `skip`, `angle_lo`, `angle_hi`, `vel_lo`, `vel_hi`, `angular_noise`, `velocity_noise`, `initial_friction`, `parallel_friction`, `perpendicular_friction`, plus 4 B of padding. Schema field names: "projectile material response", "potential between", "potential and".

**Other record changes:**
- Trigger record: replace the `projectile` tag in its 192 B with a `projectile_def` u16 index; keep `hitscan`.
- Grenade record (64 B): add a `projectile_def` index.
- Also export `unit.grenade_velocity` per variant unit and the matg `grenade_origin`.

**Other limits that must change:**
- `ORDER` (:65) grows by four. Record order must be `WPN_PISTOL`, `RIFLE`, `PLASMA_PISTOL`, `PLASMA_RIFLE`, `SNIPER`, `SHOTGUN`, `ROCKET`, `NEEDLER`.
- `WPN_TYPES` = `GP_WEAPON_KINDS` = 8. `held_models[WPN_TYPES]` at `level.c:1236` is initialized with only 4 values. `FP_KINDS` at `level.c:1230` also has to grow, along with the `convert_anims` and build fp budgets.

## 5. Pool spec (`src/gameplay.c` and `gameplay.h`)

```c
#define GP_MAX_PROJECTILES 48          /* replaces GP_MAX_GRENADES 8 */
#define GP_PROJ_TRACE_BUDGET 16        /* world traces per 30 Hz tick */
#define GP_PROJ_MAX_SUBSTEPS 3         /* OpenCE 10 (:250); port cap does NOT detonate */
#define GP_MAX_DETONATIONS_PER_TICK 2  /* area scans; extras wait one tick (deterministic) */
typedef struct {
    float pos[3], vel[3], prev[3];     /* wu, wu/tick; prev for render interpolation */
    float odometer, timer, arming, decel_timer;
    float timer_delta, arming_delta;
    float attach_off[3];               /* actor-local (yaw frame) offset from feet */
    int8_t target, attached, ignore;   /* actor slot | -1 player | -2 none (attached: -3 world) */
    uint8_t def, flags, action, faction, owner_player; /* flags = OpenCE datum bits :147 */
    uint8_t deferred, tracer, pad[2];
} gameplay_projectile_t;               /* ~96 B → 4.6 KB, pointer-free (checkpoint copy OK) */
```

**Interface**
- **Definitions:** `gameplay_set_projectile_defs(const wpn_projectile_def_t*, const wpn_response_t*, n)` (`gameplay.c` stays independent of `weapon.c` data).
- **Trace callback:** add `float (*trace_n)(void*, a, b, radius, float n[3])`; in `level.c`, `world_trace_n` returns the normal of whichever of coll/devices hit first.
- **Spawn:** `gameplay_fire_projectile(g, def, origin, dir, owner(-1 player | slot), target)`. It is used by:
  - `level.c` after `weapon_update` when the shot is not hitscan (`level.c:4494` today handles only hitscan). Apply the error cone and loop over `projectiles_per_shot` as at `weapons.c:2571-2613`.
  - `attack()` at `gameplay.c:378`, for actors whose trigger is not hitscan. Spawn with the cone in place of the accuracy roll; the target is -1 for the player or the actor slot.
  - `gameplay_throw_grenade(g, type, eye, dir)`, using the matg def and 10 wu/s.

**Update** (`update_projectiles`, called where `update_grenades` is at `gameplay.c:501`). Per tick, in index order, mirroring `projectile_update` :665:
1. Advance the timers, applying the timer-start rule *with the fallthrough*.
2. Skip attached or at-rest projectiles: 0 traces. Attached projectiles follow their actor: `pos = actor.pos + R(yaw)·off`. If that actor dies or is suspended, detonate in place.
3. Homing (needle, charged bolt): rotate by the angle from §1 toward the target's capsule center (`target_position`, `gameplay.c:300`), using `rotate_vector_about_axis` (`shz` sin/cos). Replace the periodic wander with a hash of (tick + 3·idx) and (tick + 7·idx).
4. Deceleration and gravity, then the range check.
5. If the trace budget is used up, set `deferred++` and do not move. The next tick moves `deferred+1` ticks' worth in one segment, so the projectile never moves without a trace.
6. World test is one `trace_n` with radius `collision_radius`. Actor test is `body_hit` (`gameplay.c:252`) against the player and all actors, skipping `ignore`. Broad-phase first: `|mid − actor center|² > (half_len + height)²` rejects most of them.
7. On a hit, run the port version of `projectile_collision` :1501:
   - Material: world uses 2 (stone). Actors map as: grunt 11, jackal 15, elite 14 (30 while shield > 0), hunter 12, marine/crew 24, player 21 (22 while shield > 0).
   - Impact damage uses the speed scale. Then reflect, overpenetrate or attach (unit-only potential response), at-rest, or detonate.
8. **Detonate:**
   - If `area.cutoff > 0`, loop over the actors and the player: `d < cutoff`, then 1 LOS trace. When it is blocked and `core > 0`, try one perpendicular ray offset by `core` (OpenCE uses 8 rays; the port uses at most 2).
   - Respect the "does not hurt owner" and "does not hurt friends" flags. Your own explosives can still hurt you.
   - Attached damage goes to the parent.
   - Needle super-combine: when the parent actor (never the player) has 7 or more attached needles, do one super area explosion at its center, mark those needles, and set the excess needles' timers to 0.
   - Emit `GP_EVENT_DETONATION` (def, pos, cutoff).

**Caps and eviction:** if the pool is full, drop the oldest moving non-grenade owned by an AI. Never drop grenades or attached projectiles.

**Expected load:**
- Player: plasma rifle about 13 bolts in flight (10/s × 1.3 s). Needler 20 at most per magazine (5 s flight at 4 wu/s, 20 wu range). Rocket 2.
- AI: about 3 per actor with a plasma weapon.

## 6. CPU budget per 30 Hz tick

- **World traces:** at most 16 projectile traces, plus at most 15 shotgun hitscans in a shot tick (1 Hz), plus at most 2 detonations × (actors in radius) × at most 2 LOS traces. Each `world_trace` is `coll_trace` + `devices_trace` (`level.c:3855`), which are profiled under `FP_PHYSICS`.
  - Segments are long: about 1.67 wu per tick for the plasma rifle, 33 wu for sniper hitscan.
  - Measure before raising the budget. If physics exceeds about 1.5 ms per tick, drop to 12.
- **Actor tests:** about 48 × 33 broad-phase dot products plus a few `body_hit` checks. That is negligible.
- **Homing:** 1 sin/cos pair per guided projectile.

## 7. Rendering (`level.c` `draw_fx` :2798 and `src/fx.c`)

- **Draw from the pool, not the particle ring.** Iterate `gameplay.projectiles` directly in `draw_fx`, interpolating `lerp(prev, pos, accumulator/GP_STEP)`, so `FX_MAX` (128) is not consumed.
- **Plasma bolts:** additive `FX_SHEET_FLASH` quad stretched along velocity (head plus a tail at `pos − vel·0.5`).
  - Plasma pistol: green tint, size 0.03.
  - Charged bolt: green, 0.08, with 1 spark particle per tick.
  - Plasma rifle: blue, 0.025.
  - Take the tint from the exported `ligh` color.
- **Needle:** small magenta additive streak (0.015). Once attached, keep drawing it at the attach point with a pulsing glow; it is cheap.
- **Rocket:** projectile model if it is in the pak budget, otherwise a flash sprite. Its "contrail" is 1 `FX_SHEET_SMOKE` particle every other tick (15 per second, the OpenCE contrail rate; level.c projectile loop, `fx_trail`), its life by PARTICLES cap (`src/fx_trail.h`: 0.5 / 1 / 2 / 2.4 s at 32 / 64 / 128 / 256, so 7.5 to 36 live per rocket, never above a quarter of the pool) plus a flash sprite for the exhaust glow.
- **Frag / plasma grenade:** their models (add them to the `build_*.py` model budget). The plasma grenade also gets an additive blue glow sprite. Remove the debug rect at `level.c:3728`.
- **Hitscan tracers** for AR and sniper (both have a `cont`): a single streak quad from muzzle to impact, 2-3 frames, as an `FX_ADDITIVE` particle variant with a stretch flag.
- **Detonation:** `fx_explosion(pos, cutoff)` sized by the def's cutoff radius instead of 2.5. Plasma detonations use blue-tinted fire.