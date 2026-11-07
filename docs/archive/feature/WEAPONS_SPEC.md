# Spec: add all 8 player weapons to Halo DCE (a10 behaviour unchanged)

Status: approved 2026-10-15, not started. Tracked in [docs/ROADMAP.md](../../ROADMAP.md). Line numbers are as of 2026-10-16 and drift: re-check before editing. Surveys: [docs/archive/reference/WEAPONS_tag_survey.md](../reference/WEAPONS_tag_survey.md), [docs/archive/reference/WEAPONS_inventory_survey.md](../reference/WEAPONS_inventory_survey.md), [docs/archive/reference/WEAPONS_projectile_survey.md](../reference/WEAPONS_projectile_survey.md).

Nothing was edited or built. I re-checked the key claims against the source, and all of them hold: `export_weapons.py:64-68` (VERSION 2, ORDER of 4, FP_SLOTS of 8, HITSCAN 5.0), `weapon.c:25` (40 B header) and `:100` (`version != 2`, `weapon_count == WPN_TYPES`), and `level.c:1221/1230/1231/1233/1236`, `:3728`, `:3855`, `:3900-3919`, `:4479-4480`, `:4495`, `:4539`, `:4992-4993`. In `gameplay.c` I checked `:378` attack, `:419` explosion, `:442` update_grenades and `:604` throw. In `gameplay.h` I checked `:14` and `:20` (GP_WEAPON_KINDS 4) and the `:97` trace callback, which takes no normal. I also checked `convert_anims.py:46/160`, `build_a10.py:292-327` (raises on missing first-person rigs), `fx.c:7` (sheet tags fixed to a10), `aim_tags.c:9/48`, `hud_game.c:38/258/274` (already loops over WPN_TYPES) and `anim.h:13` (ANIM_MAX_NODES 64, so the needler's 54-node graph fits). In OpenCE I confirmed `projectiles.c:253-254, 521, 665, 757` (guided angle ÷ 30, so the cache stores rad/s), `1337, 1380, 1501`, `weapons.c:2556-2562, 2540` and `player_control.c:1477`.

Three things the surveys missed:
- **No aiming error is applied.** `level.c:4462` `fire_dir` is the aim-assist direction; `weapon_t.error` is calculated but never used.
- **Actor deaths always drop pistol ammo.** `level.c:3905` drops `GP_PICKUP_AMMO+0`. Enemy weapon drops are required, because the needler is only placed on b40 and c10.
- **The trigger record is 192 B as a whole:** the `TRIGGER` format is 128 B, plus 2×32 B of effects.

The checkpoint is copied in RAM by value (`level.c:3831-3846`). Pickup kinds are only a runtime enum, so moving `GP_PICKUP_AMMO` doesn't break any save format.

## Decisions

| # | Decision |
|---|---|
| D1 | `WPN_*` order: 0 pistol, 1 AR, 2 plasma pistol, 3 plasma rifle, **4 sniper, 5 shotgun, 6 rocket, 7 needler** (two of the three surveys chose this order). `WPN_TYPES = GP_WEAPON_KINDS = 8`. Every map writes 8 weapon records; a weapon the map lacks gets a zeroed record with `tag = NONE`. |
| D2 | Shotgun pellets stay hitscan. `HITSCAN_VELOCITY` goes from 5.0 to 4.0. Hitscan gets OpenCE's distance damage scale and overpenetration. |
| D3 | One projectile pool, `GP_MAX_PROJECTILES 64` (about 96 B each, 6 KB, no pointers). It replaces `grenades[8]` and carries player shots, AI shots and grenades. |
| D4 | The player carries 2 weapons, as OpenCE does. Pickups are added automatically while a slot is free. Holding `ACT_RELOAD` for at least 7 ticks swaps. No new ACT, so the `settings.c` layout is unchanged. |
| D5 | Each BSP keeps resident the first-person rigs for every kind present in the map's `weapons.bin` with `fp_model != NONE`. The hands mesh is loaded once and shared. If the build budget fails for a BSP, it falls back to carried kinds plus kinds placed in that BSP. Nothing is ever read synchronously from GD-ROM during play. |
| D6 | AI projectile firing comes last (phase 8), behind `#define GP_AI_PROJECTILES 1`. Hitscan AI keeps the accuracy roll. |

## Phase 1: weapons.bin v3 (`tools/assets/export_weapons.py`, `src/weapon.h`, `src/weapon.c`)

1. **Exporter constants** (`:64-68`):
   - `VERSION = 3`.
   - `ORDER` becomes 8 paths in D1 order.
   - `FP_SLOTS` gets 11 (put-away, AR only) and 23, 24, 25 (shotgun enter, exit-empty, exit-full). `WFP_COUNT` becomes 12.
   - `HITSCAN_VELOCITY = 4.0`.
2. **Missing weapons:** `:209` `weapon_records` and `:386` `weapon_tags`: catch `KeyError` and emit a zeroed record with `tag/fp_model/fp_anims/hud_interface/model_tag = NONE`, `trigger_count 0`. `weapon_kind_for_tag` (`weapon.c:198`) already returns -1 for these.
3. **`wpn_def_t`:** `fp_ticks[12]` u16 and `fp_sound[12]` u32 take it from 160 B to 184 B; pad to 192 B. Add `zoom_levels` u8, `zoom_mag_lo`/`zoom_mag_hi` f32, `label[4]` (already present) and `flags` (sniper 0x4020). Update the `SIZES` asserts and the weapon.c `_Static_assert`.
4. **New `wpn_projectile_def_t`, 160 B,** one per unique `proj`. Sources: player weapon triggers, matg grenades, and the triggers of every actor variant's weapon. Fields are those in the [docs/archive/reference/WEAPONS_projectile_survey.md](../reference/WEAPONS_projectile_survey.md) §4:
   - `v0`, `vf`, `vmin`, `max_range`, `grav_per_tick2 = scale·0.0035651792`, `decel`, `decel_timer_delta`, `max_dmg_dist` (keep OpenCE's water-upper quirk), `guided_rad_per_tick = tag/30`, `collision_radius`
   - `arming_delta`, `timer_delta_lo`/`hi`, `timer_starts`, `flags`
   - `impact{min,lo,hi,flags}`, `dmg_dist_lo`/`hi`, `attached{min,lo,hi}`
   - `area{min,lo,hi,falloff,cutoff,core,flags}`, taken from the detonation effect's first damaging `jpt!` via `effect_damage()` at `:117`. This fixes the rocket, whose damage is currently NONE.
   - `super{…}` (needler)
   - `response_index[33]` u8
   - `model_tag`, `contrail`, `detonation_sound`, `light_rgb565`, `render_class`
5. **New `wpn_response_t`, 48 B, deduplicated.**
6. **Trigger record:** keep 192 B. Replace `projectile` (u32) with `projectile_def` u16 plus 2 pad bytes. `MAX_TRIGGERS` 16 becomes 32. Append AI-only weapon triggers after the player triggers.
7. **Variant record:** the variant's `weapon_tag` gets an `ai_trigger` u16 index, using the 32 B of spare room in `weapon_label`. Also add `unit_grenade_velocity` f32.
8. **Grenade record:** add `projectile_def` u16.
9. **Header:** grows to 48 B with `projectile_count`, `response_count`, `projectile_off`, `response_off`. Update the header assert at `weapon.c:25` and accept `version == 3` at `:100`.
10. **Builtin fallback** (`weapon.c:40-60`): give it a `projectile_def` sentinel (0xFFFF, meaning hitscan with flat damage) so tests without a pak still run.

## Phase 2: two-slot inventory (`weapon.h:94-110`, `weapon.c:241-315`)

- **State:** replace `slots[WPN_TYPES]` and `owned` with `weapon_slot_t inv[2] {uint8 kind (0xFF = empty), int16 mag, reserve; float heat, age; uint8 overheated}` plus `uint8 cur`. The active weapon's fields stay at the top level.
- **API** (remove `weapon_give`):
  - `weapon_has`, `weapon_count`
  - `weapon_can_autopick`: count < 2 and the kind is not carried
  - `weapon_can_swap`: mirrors `unit_approve_weapon_swap` (`units.c:1943`), including the exception for a fresher battery of the held kind
  - `weapon_take(w, kind, loaded, reserve, age)`
  - `weapon_drop_current(w, &kind, &loaded, &reserve, &age)`: returns 0 when the weapon can't be fired, meaning it is deleted (`units.c:7766`)
  - `weapon_refill(w)` for god mode and debug
- **Switching:** `weapon_switch` toggles between the slots.
- **Ready lockout:** replace the flat 0.25 s at `weapon.c:256` with `fp_ticks[WFP_READY]·TICK` (pistol 35, plasma pistol 14, rocket 22, shotgun 23, needler 23, others 29).
- **Rooms:** `weapon_ammo_room` and `weapon_pickup_room` are non-zero only for carried kinds.
- **`level.c` call sites:**
  - `:4479-4480` and `:4992-4993` (they run every frame) become `weapon_refill`.
  - `:4051`, `:5070-5071` and `:5121` become `weapon_take`.
  - `give_starting_profile` (`:5024`): primary goes in slot 0 and is readied, secondary in slot 1. Plasma "rounds loaded" values of 1 or 100 are ignored, giving age 0.
- **Shotgun reload:** with rounds reloaded = 1 and magazine flags bit1 set, `finish_reload` loops one shell per cycle until the magazine is full or fire is pressed (`weapons.c:1536`).

## Phase 3: pickups, swap, drop, HUD prompt, grenade type

1. **Pickup state:** `gameplay_pickup_t` and `_save_t` (`gameplay.h:65-77`) get `uint16 loaded; uint8 age_q`, about 1.5 KB more across 512 entries. Add `ignore_until_leave`.
2. **Automatic collection:** `gameplay_collect_inventory` (`gameplay.c:562`) stays automatic for health, shield, grenades and ammo items. It also drains same-kind weapons for ammo (`weapons.c:1092`); such a pickup is removed only once its rounds reach 0.
3. **Weapons:** add `gameplay_nearest_weapon(g, pos, &slot)`. In `level.c:4524` it autopicks, or sets `action_pickup` and shows the prompt. Hold `ACT_RELOAD` for at least 7 ticks, with a getter for `controls_state_t.hold`, and the swap fires once per hold. A tap still reloads.
4. **Drop:** `gameplay_spawn_pickup(0x20000000|serial, wpn_def(kind)->model_tag, GP_PICKUP_WEAPON+kind, …)`, placed 0.3 wu along camera-forward and then set on the ground with `coll_ground`.
5. **Actor deaths** (`level.c:3905`): drop the variant's weapon as a weapon pickup when it is a player kind, with `drop_loaded_lo..hi` × magazine and `drop_ammo_lo..hi`. Otherwise drop that weapon's ammo, not pistol ammo.
6. **Drawing dropped weapons:** pickups with model_tag 0 (procedural drops) are not drawn today. Add a dynamic-pickup draw path using `held_models[kind]` (`level.c:1236`; initialize it in a loop rather than with a 4-value initializer).
7. **HUD prompt:** new `hud_game_state(hmt_index=4 swap_weapon, kind)` using hmt `ui\hud\hud messages` and the wphi `messaging_icon`, with the pickup message as a text fallback. It is reset every tick.
8. **Grenade type:** `gameplay.player.grenade_type`. `ACT_SWITCH_GRENADE` (bound, but never read) cycles it, and it switches automatically when the selected type runs out.
9. **Unzoom triggers:** player hurt, grenade throw, `WPN_EV_RELOAD`, pickup or swap, and switching.

## Phase 4: projectile pool (`gameplay.h`, `gameplay.c`)

1. **Struct:** `gameplay_projectile_t` as in [docs/archive/reference/WEAPONS_projectile_survey.md](../reference/WEAPONS_projectile_survey.md) §5. Keep `prev[3]` for interpolation and `deferred` for trace-budget overflow. `GP_PROJ_TRACE_BUDGET 16`, `GP_PROJ_MAX_SUBSTEPS 3`, `GP_MAX_DETONATIONS_PER_TICK 2`.
2. **Trace with normal:** add `trace_n` to `gameplay_world_t` (`gameplay.h:97`). In `level.c`, `world_trace_n` returns the normal from whichever of `coll_trace`'s `t.normal` and the `devices_trace` normal hit first. `world_trace` at `:3855` already has both.
3. **`update_projectiles`** replaces `update_grenades` (`gameplay.c:442`). It mirrors `projectile_update` (`projectiles.c:668`):
   - timers, with the after-first-bounce case falling through to when-at-rest (`:697-700`)
   - homing at `:757`, scaled by matg "guidance vs player" (0.5, 0.5, 0.75, 1.0 by difficulty)
   - deceleration (`:822-864`), including the disappear-at-vf branch (`:849`)
   - gravity and the range check
   - one swept trace with the projectile radius, plus `body_hit` (`:252`) with broad-phase rejection
4. **`proj_collide`**, mirroring `projectile_collision` (`:1501`):
   - speed damage scale
   - response selection (world is material 2 stone; actor materials as in the [docs/archive/reference/WEAPONS_projectile_survey.md](../reference/WEAPONS_projectile_survey.md) table)
   - reflect, overpenetrate, attach (needles; plasma grenade only against units), at rest, or detonate
5. **`proj_detonate`** (`:1337`):
   - area damage `((1−s)·min + rand(lo,hi)·s)` with `s = clamp(1 − (d − falloff)/(cutoff − falloff))`
   - one line-of-sight trace, plus one ray offset by `core` when the first is blocked
   - "does not hurt owner" and "does not hurt friends" flags, as `explosion()` handles them today
   - attached damage goes to the parent
   - needler super-combine: an actor parent with 7 or more needles takes one super explosion; extra timers are set to 0 (`:1357-1418`)
   - emits `GP_EVENT_DETONATION(def, pos, cutoff)`
   - `combat_event` (`level.c:3916`) uses the cutoff instead of 2.5
   - the 2-per-tick cap defers the rest to the next tick (the current code skips them)
6. **Eviction:** when the pool is full, drop the oldest moving AI-owned non-grenade. Grenades and attached projectiles are never dropped.
7. **`gameplay_throw_grenade(g, type, eye, dir)`:** speed = unit grenade velocity / 30 (cyborg 10 wu/s), origin offset by matg `grenade_origin` (0, 0.05, 0). Frag: arming 1.5 s, at-rest timer 0.5 s, reflect friction 0.8/0.9. Plasma: 2.0 s timer, attaches to units.
8. **Remove leftovers:** `GP_MAX_GRENADES`, `grenades[]`, and the debug rect at `level.c:3728-3729`.

## Phase 5: player firing (`weapon.c` `fire()` `:363`, `level.c:4462-4496`)

1. **Error cone:** `weapon_update` reports each shot. `level.c` loops `projectiles_per_shot` times (`weapons.c:2571`), applying `random_vector_in_cone(error_inner, lerp(error_lo, error_hi, w->error))` around `fire_dir`. The cone is skipped when the trigger has bit 10 set and `zoom_level >= 0` (`:2540`, sniper).
   - Hitscan shots call `gameplay_hitscan(g, origin, dir, proj_def, owner = -1, world)`.
   - Projectile shots call `gameplay_fire_projectile(g, def, muzzle, dir, owner = -1, target = aim_cur.actor or -2)`.
2. **`gameplay_hitscan`** (`:271`):
   - damage by distance, `s = 1 − clamp((d − lo)/(hi − lo))` when v0 ≠ vf (pellets: full damage to 1.5 wu, down to the 8 minimum by 3.0 wu)
   - overpenetrates flesh (AR, sniper; the sniper also through the elite shield), at most 3 bodies, ignoring each one already hit
   - the impact fx move out of `weapon.c` `impact()` (`:348`) so all 15 pellets get impacts
   - pellet budget: 15 traces once per second, which fits the 16-trace frame cost
3. **Zoom:** the sniper has 2 levels at 2x and 8x (`weapons.c:1230`, geometric). Pistol and rocket have 1 level at 2x. `aim_tags` already scales with the number of kinds; `aim_tags.c:52` only requires pistol and AR.
4. **Plasma pistol charged bolt** (trigger 1): fire it as a guided projectile.
5. **Rocket:** latched trigger, area damage only.

## Phase 6: first-person rigs and tools

1. **Loading** (`level.c`):
   - `FP_KINDS` becomes `WPN_TYPES`. `MODEL_EXTRA` becomes `WPN_TYPES + 1`.
   - The hands mesh is loaded once and shared: each weapon gets its own rig but points at the same `data`, and `free_model`/`unload_models` (`:1583-1600`, `:1697`) must not free it twice.
   - FP graphs get their own `fp_graphs[WPN_TYPES]` array. `MAX_GRAPHS 12` stays for bipeds.
2. **`fp_weapon.c` states:** add `OVERHEATED` (plasma pistol slot 7), `SHOTGUN_ENTER` / `SHOTGUN_EXIT_EMPTY` / `SHOTGUN_EXIT_FULL` (slots 23-25), and the shell-loop reload. Put-away is not needed (OpenCE readies immediately).
3. **`convert_anims.py:46`:** `WEAPONS` lists all 8 paths. The filter at `:160` already skips weapons a map doesn't have.
4. **`build_a10.py:292-327` and `build_map.py`:**
   - derive `fp_paths` from the weapons in the tag index, without raising for optional ones
   - count the hands once
   - add an ARMS key for every first-person weapon
   - enforce a per-BSP first-person budget

   Size estimates: graphs 742,536 B in total (pistol 120,920, AR 104,852, plasma pistol 99,608, plasma rifle 92,756, needler 72,296, rocket 110,704, sniper 91,828, shotgun 49,572), about 300 KB of gun models, and hands 32,980 B. Worst case is c40 at about 1.1-1.25 MB of main RAM. First-person VRAM must be measured.

## Phase 7: rendering (`level.c` `draw_fx` `:2798`, `src/fx.c`)

- **Projectiles:** drawn straight from the pool (they don't use `FX_MAX`), interpolated between `prev` and `pos`.
  - Plasma bolts and needles: additive streaks tinted with the exported `ligh` colour.
  - Attached needles: a pulsing glow.
  - Rocket: its model if within budget, otherwise a sprite, plus 1 smoke particle per tick.
  - Grenades: their models.
- **Tracers:** AR and sniper get a stretched additive streak from muzzle to impact.
- **Explosions:** `fx_explosion(pos, cutoff)`.
- **Per-map sprite sheets:** `fx.c:7` sheet tags are hard-coded to a10. Resolve them by path for each map; the other maps currently get the wrong sheets.

## Phase 8: AI projectiles

`attack()` (`gameplay.c:378`): when the actor's `ai_trigger` is not hitscan, spawn projectiles with the trigger's error cone, targeting the player (-1) or an actor slot. The accuracy roll applies only to hitscan. A soft cap of 3 projectiles per actor sits under pool eviction.

## Phase 9: tests

1. **`tests/weapon_test.c`:**
   - v3 load and the 8 records, with a10's records 4-7 `tag == NONE`
   - a10 plasma tags still 2747 and 2512 (`:114`, `:132`)
   - 2-slot autopick, swap and drop
   - the fresher-battery swap exception
   - ready lockout ticks
   - shotgun one-shell reload loop
   - the `:60-91` and `:183` cases rewritten for the inventory
2. **`tests/gameplay_test.c`:**
   - homing turn rate
   - plasma rifle bolt disappears at vf
   - needle attaches, then 7 needles super-combine
   - rocket area damage at 0.5 and 2.0 wu
   - frag arming and at-rest timer
   - trace-budget deferral is deterministic
   - eviction policy
   - pellet distance falloff
   - AR overpenetration
   - the grenade cases ported to the pool
3. **`tests/test_assets.py`:**
   - every map has 8 records
   - a10 has 4 present
   - c40 has shotgun, rocket and sniper present
   - the shotgun pellet is hitscan
   - the rocket's area damage is exported
   - the first-person budget holds per BSP
4. **a10 regression:**
   - same starting pistol (12/48) and AR pickups
   - checkpoint copy by value still works
   - pickup persistence across BSP loads

## Documented Dreamcast departures (`docs/archive/feature/WEAPON_AUDIT.md`)

- Shotgun pellets and all bullets are hitscan (cutoff 4.0 wu/tick).
- Projectile collisions per tick are capped at 3, against OpenCE's 10, and hitting the cap doesn't force detonation.
- Projectile world traces are capped at 16 per tick, with deferral.
- One swept trace replaces OpenCE's 3 lines.
- Area line of sight uses 1-2 rays, not 8.
- The world surface is always stone. Actor materials come from a fixed table.
- At most 2 detonations per tick.
- Homing wander uses a deterministic hash.
- Weapon drops have no arc.
- Sniper night vision (0x4000) is not implemented.
- Fuel rod, energy sword, flamethrower and vehicle guns are not player weapons.
- First-person rigs are resident per BSP, with a fallback of no viewmodel.

### Critical Files for Implementation
- <repo>/tools/assets/export_weapons.py
- <repo>/src/weapon.c (and weapon.h)
- <repo>/src/gameplay.c (and gameplay.h)
- <repo>/src/level.c
- <repo>/tools/assets/build_a10.py (with convert_anims.py and fp_weapon.c)