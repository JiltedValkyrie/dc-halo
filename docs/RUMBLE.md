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
- OpenCE has no rumble impulse on weapon fire alone. Player rumble follows a
  damage effect or a scripted effect.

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
from the player's frag grenade uses the Xbox ISO's frag effect. Player shots,
wall hits, actor hits, generic untyped damage, enemy grenade attacks, fall
damage, and unsimulated effects do not create extra vibration. Those cases
either do not rumble in OpenCE or are not modeled by this campaign runtime.
This does not claim support for every Halo mode or map. Missing Jump Packs and
missing source tags are ignored. Level/map cleanup sends stop.
