# Enemy perception from the actor tags: design and test plan

Status: write-up only (2026-10-30). No AI sensing code is changed until the b3 image has been booted and maintainers have judged the rest of the AI.
Sources: OpenCE `ai/actor_perception.c` (vision `actor_visibility_at_point` :2398, cones `actor_get_vision_distances` :1348, hearing `actor_audibility_at_point` :2582, camouflage :4181), `ai/actors.c`, the `actr` tags of the maps.

## What the port does now

`src/gameplay.c sense()` (called `GP_SENSE_BUDGET` = 4 actors per tick): the nearest hostile within a flat **18 wu** radius, no cone, no lighting or fog, no hearing, no acquisition delay. `last_seen` is a flat 2.0 s refreshed on every clear ray; the sight ray is `sight_clear` (PVS gate plus one trace). A player with camo above 0.5 is skipped (`camo <= 0.5f`).

## What OpenCE does (confirmed by reading; numbers from the a10/a30 `actr` tags)

Every infantry `actr` of the shipped maps carries the same block:

| field | value | notes |
| --- | --- | --- |
| max vision distance | 40 wu | all marines, grunts, jackals, elites, crewmen; the c gun turret gunner 25 |
| central vision angle | 0.873 rad (50 deg) | the wounded marine 2.0 (a degree field read as radians: a tag quirk) |
| max vision angle | 1.222 rad (70 deg) | |
| peripheral vision angle | 2.094 rad (120 deg) | |
| peripheral distance | 6 wu (grunts, jackals, elites, crewmen); 0 for marines | |
| hearing distance | 40 wu (elite minor 30) | |
| notice projectile chance | .5 grunt, .8 elite, 1.0 marine | |
| notice vehicle chance | .75 to 1.0 | |
| combat / guard / non combat perception time | .6 s / 1.4 s / 2.0 s (marines 0 non combat) | acquisition delays |

Visibility of a point (`actor_visibility_at_point`):
- `maxdist = max vision distance x knowledge factor {0.4, 0.6, 0.8, 1.0}` (by how much the actor already knows) `x perception factor` (1.0; 0.3 dark and 0.7 dim lighting unless the actor flag; fog above 0.8: 0.15, 0.2 to 0.8: `(0.8 - fog) x pf x 1.667`), or the variant's `modified vision range` when it is set.
- A target above +30 deg or below -45 deg of the head is not seen.
- `actor_get_vision_distances` by the angle off the look direction: past the peripheral angle 0; between central and peripheral the peripheral distance (partial); inside the central angle the max distance lerping to the peripheral between max-angle and central; "full" sight (result 2) inside 0.8 x max inside 0.7 x max; result 3 inside 6 wu.
- Hearing: `hearing distance` x 0.8 behind, x 0.7 / 0.4 by combat status, x 0.2 / 0.45 / 0.7 by the source type (projectile / footstep / ...), x 0.25 deafened, x 0.7 without line of sight, through the cluster-encoded sound distance.
- Acquisition: the three perception times above, a per-target ramp (an enemy must stay perceivable that long before the actor is aware).

## What would change if the port adopted it

A 40 wu look instead of 18 in the open (the biggest change, outdoor maps), a 120 degree cone instead of all around (the second biggest: units no longer see behind them unless they hear), a 0.6 s to 2 s delay before a target is acquired, hearing (shots, footsteps) replacing the all-round sight. Net: enemies see farther ahead and are blind behind, notice noise, and react after a beat. Without the hearing part the cone alone makes encounters easier; with 40 wu vision and no cone limit it makes them harder.

## Implementation plan (when she agrees)

1. **Export** per actor variant (weapons.bin v14, the AI fire record or a new block): max vision distance, the three angles, peripheral distance, hearing distance, the three perception times, the two notice chances, the variant's `modified vision range`. The `actr` is reached through the `actv`'s `actor definition`.
2. **Vision** in `sense()`: replace the 18 wu radius by the cone test with the actor's facing (`a->yaw`; the head look is the facing in the port), the pitch gate, the partial / full distances, and the existing `sight_clear` for line of sight. Lighting and fog stay 1.0 (no source in the port); keep the flat 18 wu where a tag value is missing (older bin, tests).
3. **Hearing**: treat the existing sound events (the player's and allies' shots, melee, footsteps by speed) as sources with the type factors above; distance is straight, not the cluster path (departure).
4. **Acquisition delay**: a per-target timer (combat when the actor already fights, guard when its encounter holds, non combat otherwise) that must fill before `last_seen` is set; it decays by the inverse perception time out of sight.
5. Keep the budget: `GP_SENSE_BUDGET` stays 4; the cone test is a dot product before the ray.

## a30 test plan (before / after, so no encounter becomes trivial or impossible)

Host harness (`tests/gameplay_test.c` style, a30 `weapons.bin` and the `ai.bin` start encounter), deterministic seed:
1. Place the a30 start encounter's squads at their starting locations (campaign rows with `encounter` = the first squad's encounter).
2. Put the player at the mission start point and at four rings (10, 20, 30, 40 wu) in the eight 45 degree directions, facing the encounter and facing away.
3. For each position run 300 ticks and record, per actor, the tick it first becomes aware (`last_seen > 0`) and the count aware at 60 and 300 ticks.
4. Run it with the flat sensing (today) and the tag sensing; assert: from the start point the aware count at 300 ticks is within +-1 actor of today's; facing away at 10 wu at least one actor is aware within 300 ticks through hearing once a shot is fired; at 40 wu facing them at least one actor is aware (today none); no encounter is aware of the player from the start point before tick 30 (no instant alert).
5. Record the table in `docs/PERF_NOTES.md` style; a result outside the limits blocks the change.

## Not decided

Whether `modified vision range`, the light and fog factors and the knowledge factors (0.4 to 1.0) are worth their cost on the SH-4; the cone and the delay are the visible part. hardware boot of b3 decides whether the sensing needs more than the flat 18 wu at all.
