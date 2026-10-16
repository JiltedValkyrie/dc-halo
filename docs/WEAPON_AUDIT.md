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
flattens a map's tags into `assets_build/<map>/weapons.bin` (DCWP version 2, layout in its header, records static-asserted in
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
  pickup gives one (players.c:4229; was 2), and enemy shots play their own weapon's fire sound (plasma 2596; was the pistol for all).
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
  - `weapon_damage` takes the middle of the damage range (OpenCE rolls it, `damage.c:1470`); a10 bullets have lo = hi.
  - The plasma first person rigs are not loaded yet (`FP_KINDS` 2 in `level.c`): they need anims.pak entries and the RAM budget (phase W6).
  - Timers still step with the capped frame `dt`, as before.
- **Tests:** `tests/weapon_test.c` (cadence, reload, auto reload, dry fire per pull, the file against the built-in table, plasma
  heat/charge/battery/cadence) and `tests/gameplay_test.c` (armed/unarmed actors, grenade and per-kind ammo pickups) now run in
  `tests/test_weapons.py`, with the `weapons.bin` values checked against the a10 tags.

## M2 (2026-10-15): actors hold their weapons

Every armed actor shows its variant's weapon at the hand marker, as a card (docs/IMPOSTORS.md, held weapons). It stands and walks
in that weapon's class: the marine rifle class, the crewman pistol class, the elite and grunt plasma class. Unarmed crew and the
captain use the unarmed class.
