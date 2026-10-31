# Jump Pack rumble

OpenCE source set rule:

- `source/game/player_rumble.c::rumble_player_impulse`, `rumble_calculate`,
  `rumble_update`: eight timed impulse slots, two summed motor channels,
  transition curves, output once per frame.
- `source/objects/damage.c::object_cause_damage` calls
  `source/effects/player_effects.c::player_effect_start` for local-player hits.
  That reads the hit's `jpt!` vibration values and schedules them with the AoE
  damage scale.
- `source/units/bipeds.c::biped_physics`: successful jump makes a 1.0 scale,
  0.3 second, transition-3 impulse.
- `player_effect_set_max_rumble`, `player_effect_start`, and
  `player_effect_stop` call the scripted mixer functions in `player_effects.c`.
  The a10 compiler now preserves these calls and their `real_random_range`
  expressions. Port RNG uses OpenCE's LCG with a fixed campaign seed.
- OpenCE's continuous environmental rumble path is
  `sound_manager.c::sound_refresh_looping` ->
  `player_effect_continuous_refresh` -> `player_effect_add_continuous_effect`;
  an `lsnd` must reference a continuous damage effect. I checked all 50 `lsnd`
  tags in the supplied Xbox `a10.map`: none has that reference. The separate
  `player_telefrag_effect_start/stop` continuous rumble path belongs to
  multiplayer, which this campaign runtime does not implement.
- Correction (03, 2026-10-25, after reading `items/weapons.c`): OpenCE does rumble on a
  shot, through a damage effect: `weapon_trigger_fire` (:2790-2805) makes a `damage_data`
  of the trigger's firing damage effect (`firing_effects[].damage_effects[]`: the tag
  `weapons\<weapon>\trigger`, whose `vibrate` block carries the motors) on the shooter and
  calls `object_cause_damage`, which reaches `player_effect_start` (damage.c :1656) for a
  unit with a player. There is no early exit between them (damage.c :1410-1660). Traced in
  the source, not booted. The line this replaces said OpenCE had no such impulse; the
  port's campaign did not model it until the last section.

Dreamcast uses KOS `dc/maple/purupuru.h`: find `MAPLE_FUNC_PURUPURU`, send
`purupuru_rumble`, and stop with a zero effect while keeping motor 1 selected.
Jump Pack has one 3-bit power motor. Port sums the two OpenCE channels, clamps
them, and quantizes to power 0..7. This is the required hardware mapping.
OpenCE transition curves come from 256-byte tables; port evaluates their
source equations with SH4ZAM math, so table quantization differs slightly.

The Xbox ISO `maps/a10.map` confirms the current campaign inputs. Runtime follows
each source actor variant's `weapon -> trigger -> projectile -> impact damage`
references in the current map's `tags.pak` (`map_root()`, `/cd/<map>/tags.pak`); weaponless variants use their biped melee
damage tag. Player grenade self-damage uses
`weapons\\frag grenade\\explosion`. The pistol/plasma projectiles author a
0.5 low channel for 0.3 seconds and a 0.75 high channel for 0.15 seconds;
frag explosion authors 0.5 low for 1.5 seconds and 0.5 high for 0.5 seconds.
Damage scales and fade types come from the tags.

Within this a10 campaign runtime, modeled player hits use the attacker's
source actor-variant tag to resolve its authored damage effect; self-damage
from the player's frag grenade uses the Xbox ISO's frag effect. Player shots (until the last section: the gun kicks),
wall hits, actor hits, generic untyped damage, enemy grenade attacks, fall
damage, and unsimulated effects do not create extra vibration. Those cases
either do not rumble in OpenCE or are not modeled by this campaign runtime.
This does not claim support for every Halo mode or map. Missing Jump Packs and
missing source tags are ignored. Level/map cleanup sends stop.

## Gunfire kicks (03, 2026-10-25; Halo: DCE DEPARTURE, campaign and FIREFIGHT, user-approved 2026-10-25)

What the campaign lacked (the correction above) and what both modes play now. The question was whether Halo 2 rumbles with oscillations for gunplay, and if so to copy that.

- **Halo 2 (her disc, retail default.xbe; addresses in `docs/dce_notes/h2_rumble.md` of the decomp clone, branch `dce-notes`)**: same shape as OpenCE. `jpt!` damage effects carry a
  player response block at +0x6c (elements of 0x4c bytes); each element has a type (0 alive, 1 dead, 2 both) and two motors `{ f32 duration, tag function }` at +0x24.
  `rumble_player_play_effect` @0x222cb0 queues it (8 slots per player); `rumble_player_evaluate` @0x222e90 sums `function_13b390(fn, t / duration)` * scale per motor
  (`function_13b390` @0x13b390 is the generic tag function: transition = lerp(p0, p1, curve(x)), periodic = `function_17c900` @0x17c900 of `freq * x + phase`).
- **No oscillation.** Of the 1,252 motors with a duration over 0 in her five maps, 1,243 are transitions, 8 exponents (the sentinel charge) and 1 a spline (the carrier flyby): none is
  periodic (tests/test_rumble_fire.py checks it when her maps are there). A trigger pull is one short envelope: smg 34 ms (0.5 -> 0.2 low, 0.6 -> 0.2 high), magnum 67 ms, shotgun and
  sniper 100 ms, gauss 65 / 90 ms, Ghost and Banshee bolt 67 ms. The "chatter" of an automatic weapon is the cadence: one 34 ms kick per round, ten rounds a second.
- Halo 2's kicks are shorter (34 to 100 ms) and start lower than OpenCE's trigger effects (0.1 to 0.4 s, the rocket 1 s); both are tabled in `src/rumble_fire.h` (`rf_h2`, `rf_ce`).
- **Both modes play `rf_h2`** (her ruling, 2026-10-25: the campaign gets the Halo 2 envelopes too; one path, no mode split): each round the player fires (his weapon, a passenger's, or the
  vehicle gun he works: Warthog chaingun, tank, Ghost, Banshee bolt and fuel rod) plays the kick of its class. The call sites in `src/level.c` call `rumble_fire_weapon` / `rumble_fire_vehicle`
  and `src/rumble.c fire_kick` reads `rf_h2`. **Halo: DCE DEPARTURE**: OpenCE's own trigger effect (`rf_ce`, `items/weapons.c` :2790-2805 above) is the original; it stays tabled in `src/rumble_fire.h`,
  pinned by `tests/rumble_fire_test.c`, and no longer plays. The remaining difference from OpenCE: kicks are 34 to 100 ms where OpenCE's are 0.1 to 0.4 s (the rocket 1 s), and the Scorpion's cannon kicks
  (Halo 2's `scorpion_cannon_trigger`) where the CE cannon has no trigger effect. Hits taken, grenades and explosions already rumble through `rumble_player_damage`; they are not changed.
- **RUMBLE STRENGTH** (SETTINGS row, 2026-10-25, Halo: DCE DEPARTURE; OpenCE has no such option): OFF, 25, 50, 75, 100, 125, 150 %, default 75 % (her ruling 2026-10-29; was 100 %, the tuned level below; saves keep a stored value, a save without one loads 75 %). `rumble.c send_level`, the
  single point where anything reaches the pack, multiplies the summed level by the percent (`rf_power_step_scaled`), then takes the same 0..7 power step (at least 1 unless OFF, never above 7), so it covers gun kicks,
  melee, damage taken, explosions and cutscene shakes. 100 % is bit for bit the old output. `level.c rumble_tick` reads `menu_t.rumble_strength` each frame (the pause menu changes it mid level).
  Saved in HALOCFG byte 321 bits 5-7 as index + 1, no version step; a save without the bits reads 75 %, never OFF (docs/CONTROLS.md).
  A pause (the pause menu and the help screen) stops the pack at once (`rumble_pause(1)`: gun kicks end, `rumble_update` sends nothing while paused) and the resume (`rumble_pause(0)`) starts from silence; a running
  scripted shake / rumble (campaign script, cinematic) is kept and carries on after the resume, as OpenCE's global scripted effect does (`rumble_clear` would drop it; it is for level changes). The paused menu hands a
  changed strength on (`rumble_apply_strength`). `tests/rumble_behavior_test.c` runs `src/rumble.c` against a stubbed pack: strength steps, OFF, pause silence, the scripted effect surviving a pause.
- **Dreamcast mapping** (one motor, 7 power steps, frequency preset 26 unchanged): the two motors are summed and clamped as before; `RF_SCALE` 0.30 keeps a shot subtle (a rifle round is
  power step 2 of 7, the loudest class, the shotgun, step 4); a kick lasts at least `RF_MIN_SECONDS` 0.08 s because a Jump Pack's motor needs about that long to be felt (an ESTIMATE,
  no boot yet) and its envelope is stretched with it. Halo 2's ranged functions and the `scale_floor` are not used (the triggers have neither).
- The only rumble setting is RUMBLE STRENGTH above; the pack either is plugged in or not.
- Tests: `tests/rumble_fire_test.c` (curves, every envelope monotone, pinned numbers, subtlety, power steps), `tests/test_rumble_fire.py` (wiring; with her maps: the table against the tags).
