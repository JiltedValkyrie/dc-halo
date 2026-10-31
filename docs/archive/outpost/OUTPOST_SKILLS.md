# OUTPOST O3: the bots' skills (as built)

**Halo: DCE DEPARTURE, not OpenCE.** OpenCE has no Firefight, no bots, no roster and no skills. The plan is [docs/archive/outpost/OUTPOST.md](OUTPOST.md) 3.1 and section 8.
A skill changes numbers that the bot AI already has. Nothing new is simulated.

## Where the pieces are

- `src/firefight_allies_skills.h`: the table of the 12 skills; `ffs_resolve` turns a roster row into one record per match slot (`ffa_t.skill`).
- An all-zero record is today's FIREFIGHT bot. With `OUTPOST_RELEASE` 0, every record is zero.
- `level.c firefight_bot_row` takes each slot's row from `src/outpost_roster_data.h`, looked up by the slot's callsign. When d2's slot indirection (slot -> roster id) lands, it replaces that lookup.
- The capped amounts are not in this file. They come from 03's `src/outpost_caps.h` (`oc_bonus`): MEDIC revive time -25 %, RUNNER speed +10 %, GUNNER turret aim +10 %, MED BAY, and affinity. A stat is capped at +10 %; revive time may fall to -40 %.

## The 12 skills

| skill | what changes (wu = world units) |
|---|---|
| DRIVER | drive skill 3: wins the wheel over a bot of the same driving rank (`firefight_hog.h`) |
| GUNNER | takes the gunner seat before a REFUSES bot; turret aim +10 % (vehicle gun error / 1.1) |
| SNIPER | fights from 22 wu (today 10), backs off inside 10, leash +18 |
| MEDIC | revive time x0.75; goes to a downed bot's body too; counts as half as far when the player's reviver is picked |
| SHOTGUN | fights from 4.5 wu, backs off inside 1.5, leash +16 |
| RUNNER | speed +10 %; fights from 7 wu; 5 wu sidesteps, strafe after strafe, no crouched stand |
| ANCHOR | leash +4, 1.2 wu steps: holds where the squad is; call-out hook for 83 (`FFS_F_CALLOUT_HIDDEN`) |
| SCOUT | first-sighting call-out hook for 83 (`FFS_F_SPOTTER`) |
| DEMO | +1 grenade (up to the matg maximum of 4) |
| ENGINEER | 4 s idle within 3 wu of the player, no enemy within 15 wu: one magazine for each weapon the player carries, once a wave |
| RIFLEMAN | the plain marksman: no change |
| MARKSMAN | fights from 14 wu |

- **Marines** that are not one of the three main companions walk at 0.9 and have 0.8 of the health and shield. REEF, KILN and QUILL keep today's numbers.
- **Weapons.** The roster's `pref_weapon` picks the stand-in actor variant that carries that weapon, where the host has one. Otherwise the slot keeps its old variant.
  - Flood hosts (c40, d40, the Maw): the `floodcombat_human` variants have the assault rifle, pistol, shotgun, needler and both plasma guns. c40 also has the rocket launcher.
  - b30: `marine_armored` has only the assault rifle.
  - No FIREFIGHT host has a sniper variant, so a SNIPER keeps its slot's gun and its range.
- **Accuracy:** `gameplay_set_aim_scale` (gameplay.c) scales an actor's burst and projectile error rows: one scale on foot, one for a vehicle gun.

## Not done, on purpose

- **Crash chance (DRIVER):** the vehicle AI has no crash-chance number to change, so drive skill only decides who takes the wheel.
- **Melee (RUNNER):** melee stays the actor's own OpenCE charge decision; it is not forced.
- **Call-outs (ANCHOR, SCOUT):** these are flags for 83's chat; this piece adds no new lines.
