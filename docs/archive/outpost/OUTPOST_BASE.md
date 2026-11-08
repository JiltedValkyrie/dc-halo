# OUTPOST O9: the base (as built)

**Halo: DCE DEPARTURE, not OpenCE.** OpenCE has no Firefight and no base. The plan is [docs/archive/outpost/OUTPOST.md](OUTPOST.md) 3.6: MEDIUM, no staffing.

`src/outpost_base.h` is portable C. d2's BASE page and the run's start both call it. It reads HALOPOST's `base[6]` levels and the `supply` BALANCE (d2's `outpost_save.h`) as plain pointers. A facility at level 0 is today's FIREFIGHT.

## Facilities

Each level costs 100, 250, then 500 SUPPLY: 850 for one facility, 5,100 for the whole base. The order is HALOPOST's: ARMOURY, BARRACKS, MOTOR POOL, MED BAY, COMMS, SHOOTING RANGE.

| facility | 0 | 1 | 2 | 3 | where it acts |
|---|---|---|---|---|---|
| ARMOURY | pistol, assault rifle, 2 frags | 3 frags | second weapon: rifle or plasma rifle | adds shotgun or rocket launcher | level.c run start (`obase_loadout`) |
| BARRACKS | roster 6, 2 walk-ins | 10, 4, the card shows the skill | 15, 6 | 20, 8 | d2's roster page (`obase_can_recruit`, `obase_walkin_slots`, `obase_skill_shown`) |
| MOTOR POOL | the Warthog | one vehicle more | two more | two more and a turret | level.c `firefight_pool_tick`: made once the Warthog stands; a Ghost on a COVENANT run (already loaded for the Ghost waves), else another Warthog; the gun turret on c40 / d40; back at a wave's end by the Warthog's rule; not counted against the Ghost waves' cap |
| MED BAY | 5 s revive | 15 % faster | 30 % faster | 45 %, capped at 40 % | 03's `outpost_caps.h`, through O3's revive factor |
| COMMS | affinity as earned | gains x1.1 | x1.2 | x1.3 | 83's affinity (`obase_comms_gain_pm`), topic tier `obase_comms_topics` |
| SHOOTING RANGE | closed | 6 targets | 10, 4 walking | 14, 6 walking, a test drive | level.c `level_outpost_range`: PURGATORY flat, the side's units as targets on spots 8 to 20 wu out (standing: braindead; walking: unarmed, 3 wu either side), back 3 s after they go down; no waves, no score, no record, solo; the Warthog only at 3 |

- **ENGINEER discount:** with an ENGINEER recruited, MOTOR POOL levels cost 90 % (90, 225, 450).
- **ARMOURY fallback:** when the host has no data for the picked weapon, the player gets the assault rifle and a serial line says so.

## SUPPLY a run earns

`obase_run_supply` is score / 100, +10 for the wave 10 clear, +2 a medal, +25 for the first clear of the contract, and on a FAILED run +1 for each wave it cleared (the consolation: a win never takes it), capped at 99,999. These are placeholders until real HALOFIRE scores tune them. BALANCE and EARNED both take it (`ops_add_supply`, `ops_add_earned`).

## For d2 (the BASE page)

- **List:** `obase_rows[f].name`, plus `.line[level]` for the current level and `.line[level + 1]` for the next. Each line is at most 38 characters, upper case.
- **Price:** `obase_cost(levels, f, engineer)`; 0 means MAX.
- **Buy:** `obase_buy(o->base, &o->supply, f, engineer)` returns `OBA_BUY_OK`, `_SHORT`, `_MAX` or `_BAD`.
- **ARMOURY choice:** `obase_armoury_picks(level, out)` gives the second weapons offered. The pick needs one byte in HALOPOST, which is d2's to add.
- **SHOOTING RANGE:** `level_outpost_range(controls, video, music, side, record)` (level.h); -1 when it is not bought. The record table is read for its flags only.
- **Before a mission:** `level_outpost_base(o->base, pick)` (level.h). Without OUTPOST_RELEASE it keeps every level at 0.
