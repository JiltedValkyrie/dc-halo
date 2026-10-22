# First boot checklist: the ten compiled campaigns

What to look at on the first boot of the dev image that made all ten maps compiled campaigns (2026-10-22, `out/halo-dce-dev.cdi`, build 105 at 6248b50).
Nothing below has been booted. Each line comes from the bring-up docs, which hold the detail and the OpenCE traces: [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md)
("c40 and d20 as compiled campaigns", "Spawn tables sized at load", "c10, c20 and d40 as compiled campaigns", "d40 Warthog") and [ROADMAP.md](ROADMAP.md).

## Every map

- Start from LEVEL SELECT at the first start point, Normal. Watch the log for `campaign` / `RAM short` / `LOAD FAILED` lines.
- VERBOSE **PEAK RAM** on the map's heaviest BSP (floors from `campaign_floor.py`, built files, not runtime readings). The tightest are c40_b 10.93, d20_hangar 10.87,
  d40b 10.38 MiB (the test limit is 11.0).
- Units are silent (no unit vocals or dialogue stream on a50 .. d40), in-level cutscenes are mostly skipped or play without animations.
- Die once and let the checkpoint revert: the actors come back where they were (the spawn tables are now sized per map; this is the first boot of that code).
- Quit to the title and CONTINUE: the same map and checkpoint comes back.

## Per map

| Map | Start | First thing to check | Skipped / not there (expected) |
|---|---|---|---|
| a10 | the cryo bay | unchanged by this work; saves from the v0.3.0 tester image must still load (a10 .. b40 files are byte-identical) | nothing new |
| a30 | the lifepod | about 100 KB more free RAM than before (the spawn tables); the pod exit and the bridge as on the last boot | nothing new |
| a50 | the gravity lift exterior | about 10 KB LESS free RAM than before (711 spawn rows); a50_hangar floor 10.57 MiB | nothing new |
| b30 | the beach | about 100 KB more free RAM; the Pelican / c_dropship / Warthog of K2 (never booted) | nothing new |
| b40 | b40_a | win -> now begins c10 (it used to show THANK YOU) | vehicles (Scorpion, Wraith, Ghost, Banshee, turrets) |
| c10 | the swamp (c10_exteriora) | 1,209 spawn rows: the Flood waves, infection form swarms, the first Flood fight; frame rate with many forms | Jenkins' infection forms (`the_horror`, free actors) jump out where the script puts them; Pelican / dropships; cutscenes stand still |
| c20 | the Library entrance (c20_1) | the Flood spawner waves (`ai_spawn_actor`, 49 calls), the monitor's floor-by-floor guidance waits | the monitor's own encounter walks its command lists (it is not a free actor on c20; cutscenes skipped); a VERY late save with all 357 machines changed may not be written to the VMU |
| c40 | flag 35 in c40_c (no opening cutscene: its four scenes are skipped) | Flood + covenant + sentinel three-way fights, the generator overloads, the end volume -> win | the opening cinematic, vehicles (Banshee, Ghost, Wraith, Warthog, turrets); c40_b is the tightest BSP for RAM |
| d20 | d20_start (the Truth and Reconciliation, the intro plays without animations) | the Flood spawner waves (`ai_spawn_actor`), the script switch to d20_exterior (it has no start point of its own), RAM on d20_hangar | the Banshee ride at the end: the seat test passes at once, the outro then wins; vehicles |
| d40 | d40a | a Warthog at the trench start (8 are placed), drive the run, `game_won` at the end; the engine / bridge sentinels and the hangar Flood pursuit (free actors) appear; RAM on d40b | (the countdown is real: bottom right, mm ss hh; at zero the lost ending plays and the game reverts to the checkpoint) the ending cinematic (it plays in the unconverted d40_space), the trench Banshees and the crashing Pelican, 155 reactor effects |

## The chain

Win a map and the next one begins at the same difficulty: a10 -> a30 -> a50 -> b30 -> b40 -> c10 -> c20 -> c40 -> d20 -> d40, then the THANK YOU screen.
CONTINUE after a win begins the next map (after d40: d40 again).
