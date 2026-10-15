# Phase 6 weapon trigger audit (a10)

OpenCE trace:

- `source/units/units.c:unit_update` passes player controls to `weapon_owner_update` (line 6025); `source/items/weapons.c:weapon_owner_update` stores trigger input.
- `source/items/weapons.c:weapon_update` calls `weapon_trigger_can_fire_again` from its idle-trigger state (lines 3273-3299). That function gates shots using `TICKS_PER_SECOND / rate_of_fire` and `idle_ticks + 1` (lines 1935-1979). `weapon_trigger_recover` resets idle ticks after a shot (lines 1672-1688). `source/cseries/cseries.h` defines 30 ticks per second.
- The Xbox a10 `weap` tags, read with `tools/assets/halotags.py`, give pistol 3.5 rounds/s and assault rifle 15 rounds/s. Neither primary trigger has the latched flag. At 30 ticks, held-fire shots therefore separate by 9 and 2 ticks respectively.

The port previously used 0.17 s for pistol and 0.10 s for rifle. `weapon.c` now uses 0.30 s and 2/30 s. A tiny cooldown epsilon prevents floating-point frame-step error from delaying an exact 30 Hz boundary by one frame. `tests/weapon_test.c` checks first shot and the next 9-tick/2-tick gates; host compile/run passed.

Dreamcast adaptation: this port advances weapons with capped render-frame `dt` and emits at most one shot per frame. OpenCE uses fixed 30 Hz ticks. At unstable frame rates the elapsed cadence can differ; this patch matches the source gates at 30 Hz without changing the wider simulation loop. SH4ZAM checked; this change adds scalar timer arithmetic only, for which its vector/matrix routines have no equivalent.
