# First boot checklist: the ten compiled campaigns

What to look at on the first boot of the dev image that made all ten maps compiled campaigns (2026-10-22, `out/halo-dce-dev.cdi`, build 108 at c517006: also the free actors and the d40 HUD timer).
Nothing below has been booted. Each line comes from the bring-up docs, which hold the detail and the OpenCE traces: [docs/archive/campaign/CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md)
("c40 and d20 as compiled campaigns", "Spawn tables sized at load", "c10, c20 and d40 as compiled campaigns", "d40 Warthog") and [ROADMAP.md](../../ROADMAP.md).

## The riskiest unbooted pieces (read first)

| Piece | Where it shows | What a failure looks like (serial / VERBOSE / screen) |
|---|---|---|
| **Spawn tables sized per map** (`ai_state_t` / `gameplay_t` tables on the heap, sized at each map's start; the checkpoint copies them) | every map; c10 has the most rows (1,209), then d40 (982), c20 (847) | at map start: the title screen with **"Campaign assets unavailable"** (the tables could not be allocated: `campaign_begin_state` failed); during play: serial **`checkpoint: no memory for the actor tables, not saved`** (no checkpoint written); after a death or revert: actors in the wrong place or alive that were dead (a copy went wrong). VERBOSE **`PEAK RAM ... KB`** on a10 should be about 100 KB lower than the last boot, a50 about 10 KB higher |
| **Resident retry is OFF** (`LEVEL_RESIDENT_RETRY 0` since build 82) | every death / revert | a death always reloads the map (the loading screen shows). That is expected; a death that ends on the title with **"Campaign assets unavailable"** is the old bug and must be reported |
| **d40: the Warthog and the HUD timer** | d40 trench and escape | no Warthog at the trench start, or one that cannot be entered: VERBOSE row **`VEHICLES`** (vehicle count, the seated Chief); serial **`RAM short: ... - old mover`** (d40b is 10.38 MiB of the 11.0 tripwire). The timer: mm ss hh bottom right once the escape starts; at 00:00:00 in the time-up colour the lost ending plays and the game must revert to the checkpoint about 3 seconds (92 ticks) later. Stuck after the lost ending = the revert did not run |
| **Free actors** (script-made bipeds with no encounter) | c10 Jenkins' infection forms (`the_horror`), d40 engine / bridge sentinels and the hangar Flood (`flood_pursuit`) | nothing in the log on success or failure: watch for the units appearing where the script puts them (they teleport onto their flags) and walking their command lists; units standing at odd places outside the level, or never appearing, is the failure |
| **Flood spawner waves** (`ai_spawn_actor`, runtime rows shared with carrier forms) | c20 (49 calls), d20 (19), d40 (12) | serial **`ai_spawn_actor XXXXXXXX: no unit made (no squad row, or the runtime rows are all alive)`** now and then is expected (a 24-row pool, as OpenCE can fail to place); every call failing means the pool never frees. Carrier pops log **`carrier N burst: k of k infection forms queued`** |
| **Load failures** | any BSP | serial **`LOAD FAILED: <path>: ... free RAM N KB`** |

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
| c10 | the swamp (c10_exteriora) | 1,209 spawn rows: the Flood waves, infection form swarms, the first Flood fight; frame rate with many forms | Jenkins' infection forms (`the_horror`, free actors) jump out where the script puts them; Pelican / dropships; the x50 cutscene from Jenkins' helmet (first person camera, in the Pelican and on foot, his body hidden; START skips) and the extraction (skippable) |
| c20 | the Library entrance (c20_1) | the Flood spawner waves (`ai_spawn_actor`, 49 calls), the monitor's floor-by-floor guidance waits | the monitor's own encounter walks its command lists (it is not a free actor on c20; cutscenes skipped); a VERY late save with all 357 machines changed may not be written to the VMU |
| c40 | the opening cinematic (about 3:49: the Chief returns to the control room, the Monitor flies to him, Keyes' chip, Cortana; START skips it and the level begins as after a skip in Halo CE), then flag 35 in c40_c | Flood + covenant + sentinel three-way fights, the generator overloads, the end volume -> win | screen filters and the Monitor's gaze in the opening (docs/cutscenes/c40_insertion.md), vehicles (Banshee, Ghost, Wraith, Warthog, turrets); c40_b is the tightest BSP for RAM |
| d20 | d20_start after the intro cutscene (0:50, the Pelican insertion; SKIPPABLE: `mission` wraps `cinematic_intro` in `cinematic_skip_start`, corrected 2026-11-02); later the lift (0:08), the fall (0:06) and Keyes (0:43: the captain cutscene) | the Flood spawner waves (`ai_spawn_actor`), the script switch to d20_exterior (it has no start point of its own), RAM on d20_hangar | the Banshee ride at the end: the seat test passes at once, the outro then wins; vehicles |
| d40 | d40a | a Warthog at the trench start (8 are placed), drive the run, then the x70 ending (about 2:47, cannot be skipped: hangar, launch, the Longsword in space; on Legendary the easter egg happy_easter in place of the launch; silent until d40 has its dialogue stream) and the credits; the engine / bridge sentinels and the hangar Flood pursuit (free actors) appear; RAM on d40b | (the countdown is real: bottom right, mm ss hh; at zero the lost ending plays and the game reverts to the checkpoint) the trench Banshees and the crashing Pelican, 155 reactor effects |

## The chain

Win a map and the next one begins at the same difficulty: a10 -> a30 -> a50 -> b30 -> b40 -> c10 -> c20 -> c40 -> d20 -> d40, then the credits (no THANK YOU screen any more).
Credits after d40: the port's lines (Dreamcast Port .. Coffee) scroll up first, then Halo's, about 41 px a second between black bars, white headings, blue names, the
movie's music (credits.dcm in the disc root) from the first second; at 2:37 a starfield with a blue star, a white flash at 2:45, the BUNGIE logo at 2:47, back to the title at
2:55. A press of START, A, B, X, Y or a trigger on any pad skips to the title (OpenCE bink_playback.c:998). Failing: no music (serial has nothing; check the staged credits.dcm in the disc root), text clipped or
overlapping, a hang at the end, the title without its music afterwards (audio_init after the campaign).
CONTINUE after a win begins the next map (after d40: d40 again).
