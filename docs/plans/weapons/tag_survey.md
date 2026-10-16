I surveyed all 13 `weap` tag paths across the 10 maps, read-only, with nothing written. Each path decodes to identical data on every map that has it, so the same path means the same weapon and a path-keyed global order is safe; tag indices still differ per map. Velocities below are in world units per tick (cache values). "Map count" means maps that contain the tag. In the map lists, `pal` = scenario weapon palette, `act` = carried by an actor, `start` = in a starting profile.

## Player weapons (8)

| Path (`weapons\...`) | Label | Present on (map count) | Magazine: loaded / initial / reserve max / reload | Trigger and projectile |
|---|---|---|---|---|
| `pistol\pistol` | hp | all 10; pal on a10 a30 b30 b40 c10 c40 | 12 / 60 / 120 / 12, ammo pickup 120 | rof 3.5, error angle 0.2–0.4°, projectile `pistol\bullet` v 10.0, gravity 1, range 40, impact 25. Zoom 1 level, 2x |
| `assault rifle\assault rifle` | ar | all 10 | 60 / 240 / 600 / 60, ammo 240 | rof 15, error 2–6.5°, `bullet` v 10.8, range 40, impact 10 |
| `plasma pistol\plasma pistol` | pp | all 10; pal on b40 c10 d20 | none (age/battery); weapon flags 0x800 (cannot fire at max age); heat recovery 0.25, overheat 1.0, loss 0.65 | T0: `bolt` v 0.833 → 0.5, gravity 0.1, range 50, impact 10 / 16–20, heat 0.16 per round, charging 0.6 s. T1 (flags 0x4): `plasma rifle\charged bolt` v 0.5 → 0.3, guided 29 (raw value printed as degrees), range 40, impact 70, heat 1.0, age 0.11, collision radius 0.1 |
| `plasma rifle\plasma rifle` | pr | all 10; pal on b40 c10 c40 d20 d40 | none; heat 0.25 / 1.0 / 0.30 | rof 7→10, error 0.25–2.5°, `bolt` v 1.667 → 0.833, impact 10 / 12–14, heat 0.08, age 0.005 |
| `needler\needler` | ne | 9 maps (not a10); pal only on b40 c10 | 20 / 80 / 80 / 20, ammo 80 | rof 3→10, error 4° (min 2°), `needle` v 0.133 (min velocity 0.067), gravity 0, guided 90 (raw value printed as degrees), range 20. Timer 0.75 s, starts "when at rest". Projectile flags 0xb (super-combining). Impact 0; attached detonation 10. Super detonation `needler\explosion` radius 0.5–1.0, damage 40 / 60, plus a shock wave with 0 damage |
| `sniper rifle\sniper rifle` | sr | a30 a50 b40 c40 d20 (5); pal on a30 b40 c40 d20 | 4 / 12 / 24 / 4, ammo 16 | rof 2, error 0.5°, trigger flags 0x408 (latched, use error when unzoomed). Weapon flags 0x4020 (aim assist only when zoomed, night vision). `sniper bullet` v 33.33, gravity 0, range 1000, impact 101. Zoom 2 levels, 2x→8x |
| `shotgun\shotgun` | sg | c10 c20 c40 d20 d40 (5); pal on c10 c20 c40 d40 | 12 / 24 / 60 / reload **1**, magazine flags 2 (every round chambered), ammo 60 | rof 1, **15 projectiles per shot**, error 10°, `pellet` v **4.667** → 3.33, gravity 1, range 40, impact 8 / 18–25 |
| `rocket launcher\rocket launcher` | rl | b30 b40 c10 c20 c40 d20 d40 (7); pal on b30 b40 c20 c40 d40 | 2 / 4 / 8 / 2, ammo 2 | rof 0.5, latched (0x8), error 0. `rocket` v 0.4 → 0.333, gravity 0, range 128, collision radius 0.1, no impact damage. Detonation `rocket launcher\explosion` radius 0.5–2.0, damage 80 / 300–330, plus a 0-damage shock wave. Zoom 1 level, 2x |

- **Material responses:** 33 entries on every player projectile.
  - The needle has 22 attach/disappear and 5 attach/reflect.
  - The sniper bullet overpenetrates 14 of its 33.
  - The rocket detonates on 32.
- **Third-person models:** each player weapon uses `weapons\<x>\<x>`. Only the pistol, sniper rifle and shotgun have a third-person animation graph (same path).

## AI-only, integrated and vehicle weapons (exclude from WPN_*)

- **`characters\sentinel\sentinel`** (label "ar", c10 c20 c40 d40): integrated, no model. Rof 30, `sentinel\beam` v 40 (it would pass as hitscan), range 30, impact 1.
- **`weapons\fuel rod gun\hunter fuel rod`** (a50 b30 b40 c40 d20 d40): integrated, no model.
- **`weapons\fuel rod gun\fuel rod`** (c40 d20 d40, carried by grunt specops; c40 really places squads with it): has a world model but no first-person model or HUD. Weapon flags 0x400 = detonates when dropped. Charging 1.25 s; v 0.467 → 0.167, gravity 1; detonation radius 0.5–1.5, damage 40 / 75.
- **`weapons\energy sword\energy sword`** (a50 b30 b40 c40): no triggers, flags 0x8400.
- **`weapons\flamethrower\flamethrower`** (c20 d20): has a first-person model and anims, but only flood "flame thrower" actor variants reference it, and those variants appear in no encounter squads on c20 or d20. Not a campaign weapon.
- **Vehicle guns:** warthog gun, scorpion cannon, ghost gun, banshee gun, wraith mortar, c gun turret, cd gun turret. All have no model.

## First-person budget

My size estimate uses the DCN2 bake formula from `convert_anims.py:71`. It matches the actual a10 `anims.json` bytes exactly for the pistol (120,920) and AR (104,852).

| Weapon | FP graph nodes / anims / total frames | Baked FP graph | FP model nodes / bytes |
|---|---|---|---|
| pistol | 44 / 10 / 492 | 120,920 | 7 / 35,696 |
| assault rifle | 42 / 13 / 630 | 104,852 | 5 / 27,898 |
| plasma pistol | 41 / 18 / 539 | 99,608 | 4 / 21,676 |
| plasma rifle | 42 / 14 / 569 | 92,756 | 5 / 36,602 |
| needler | 54 / 10 / 389 | 72,296 | 17 / 59,416 |
| rocket launcher | 42 / 10 / 593 | 110,704 | 5 / 65,048 |
| sniper rifle | 41 / 10 / 578 | 91,828 | 4 / 36,394 |
| shotgun | 41 / 12 / 377 | 49,572 | 4 / not built yet |

- All 8 graphs total 742,536 B, against 225,772 B today (a10 `anims.pak` is 2.49 MB). Add about 300 KB of FP models, plus the hands (`characters\cyborg\fp\fp`, 32,980 B) mapped once per graph. c40 is the worst case: it needs all 8.
- Today `convert_anims.py:46` WEAPONS and `build_a10.py:292` fp_paths only cover pistol and AR.
- **Frame counts per slot:**
  - Sniper: idle 80, posing 166, fire 19, reload-empty 94, reload-full 83, ready 29.
  - Rocket launcher: reload-empty 125, reload-full 111, fire 28.
  - Needler: fire 8, reload 70, ammunition slot 17 (21 frames).
  - Shotgun: reload 12, enter (slot 23) 15, exit-empty (24) 42, exit-full (25) 24.

## Gotchas

1. **The shotgun pellet is not hitscan.** Its velocity is 4.667 and `HITSCAN_VELOCITY` is 5.0 (`export_weapons.py`), so it will go to the projectile pool: 15 pellets per shot, each living about 9–12 ticks. Either lower the threshold or special-case it.
2. **Shotgun reload uses slots the exporter drops.** It reloads one round at a time (rounds reloaded 1, every-round-chambered flag), which needs FP slots 23/24/25. `FP_SLOTS` (7, 8, 9, 10, 12, 21, 22, 26) omits them, and `wpn_def_t` has 8 `fp_ticks`.
3. **Projectile behaviour the pool must cover:**
   - Needles: home in, stick on attach responses, start their 0.75 s timer once attached, and super-combine. OpenCE `items/projectiles.c` `projectile_detonate` :1337, super-combining check :1357.
   - Rockets: detonation-effect area damage only.
   - Charged plasma bolt: homing.
   - Rough pool sizing: a needle can live 150 ticks (range 20 / 0.133), so one player needler at 10 rounds/s can have about 50 alive, plus shotgun bursts of 15 and AI plasma bolts. 64–128 slots looks right.
4. **Zoom:** OpenCE `weapons.c:1218` `weapon_get_zoom_magnification` is geometric, so the sniper gives 2x then 8x. `weapon_rotate_zoom_level` :1200 cycles back to unzoomed after the last level.
5. **Weapon type enum:** it only reads needler, plasma pistol, plasma rifle or shotgun; human weapons are "undefined". Use the label instead (hp, ar, pp, pr, ne, sr, sg, rl).
6. **Starting profiles:** a50 starts with sniper 4/64 and AR 60/360. c40 starts with plasma pistol plus shotgun 12/48. c20 has an "easy_start" profile with shotgun and pistol. Plasma weapon profiles give "rounds loaded" of 1 or 100, which is battery, not rounds.
7. **Other OpenCE references:** `projectile_new` :521, `projectile_accelerate` :611, `projectile_update` :665 (timer :698–718, collided-once :934, attached :951), `projectile_collision` :1501, `projectile_aim_ballistic` :1878. In `weapons.c`, `weapon_trigger_fire` :2591 with the projectiles-per-shot count at :2499–2505. Flag bits are in `weapon_definitions.h` (weapon flags around :27, trigger flags :47).
8. **Angular velocity units are unconfirmed:** I printed the raw guided values (needle 90, charged bolt 29) as degrees, and didn't check whether the cache stores them per second or per tick.

## Recommended fixed WPN_* order

0 pistol, 1 assault rifle, 2 plasma pistol, 3 plasma rifle, 4 needler, 5 sniper rifle, 6 shotgun, 7 rocket launcher.

This keeps the existing indices 0–3 unchanged (`weapons.bin` and `GP_WEAPON_KINDS`) and appends the rest in the order they first show up in the campaign. `WPN_TYPES` and `GP_WEAPON_KINDS` both become 8, and the exporter's `ORDER` must skip paths a map doesn't contain: a10 has none of the four new weapons.