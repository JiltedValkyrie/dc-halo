# OUTPOST missions: a linear contract chain on real levels, and mission difficulty (plan, no code yet)

**Halo: DCE DEPARTURE, port-only extra, not OpenCE.** OpenCE has no Firefight, no OUTPOST and no story after the campaign, so there is no OpenCE behaviour to trace or keep for the mission list, the stars or the score multiplier. What a contract **spawns and how it fights** stays the campaign's own code, as in FIREFIGHT today (`src/firefight_waves.h` header). The Halo 2 multiplayer geometry (section 5) is a labelled departure. Any Halo 2 address or tag layout found while building it is recorded the same day in her Halo 2 decomp clone (`docs/dce_notes/`, branch `dce-notes`), per AGENTS.md.

Base: HEAD b5ca922. Owner: dc-halo-88. Items 1 and 5 of her post-boot OUTPOST feedback (2026-10-25). Items 2, 3 and 4 belong to d2 and 9c.

## 0. What she said, and her answers

Her feedback, item 1: "The maps aren't named after the missions; they scream FIREFIGHT free-play. We should have a MISSION LIST in the game to select from."

Her feedback, item 5: "FIREFIGHT free-play difficulty is fine, but it should ramp up by difficulty on the story missions. Show a star for difficulty 1/2/3/4 (fixed per mission, not changed by the player's armour upgrades, though better armour makes it easier in practice). Let the user set FIREFIGHT MISSION difficulty too. Earn fewer points for easier missions."

Answers she gave in this session, 2026-10-25:

| question | her answer |
|---|---|
| The current list | "Current list makes no sense. Missions let you pick the level... but missions should be specific! It currently plays like free-play, but it should be specific to levels. Include some Halo 2 maps for contracts and firefight. Figure out how to make the levels fit the contract mission story. The missions should be linear and tell the story." |
| Contracts per level | **2 or 3 contracts on each Halo CE level, in one linear chain** (contract n needs n - 1) |
| Halo 2 maps | **required now**: **Halo 2 multiplayer maps** (arena-sized), for contracts and for FIREFIGHT |
| Player difficulty | **EASY / NORMAL / HEROIC / LEGENDARY** (the campaign's four words) |
| Points and HIGH SCORES | **a score multiplier and one list**; each row shows its difficulty |
| Free play | **also gets the difficulty row**; NORMAL is exactly today's tuning |
| Story text | **several writer agents and a lead agent that checks lore and canon**, run **after she approves the contract list** |

## 1. What is there today (read 2026-10-25)

* `src/outpost_missions.h`: 8 invented arenas (LANDFALL .. TERMINUS) x 3 sides = 24 contracts. The side is the player's pick. The open graph: arena n + 1 opens when arena n is cleared on any side. A contract is cleared at the wave 10 victory.
* Arenas are either flat rooms (`ff_arenas`, any host) or real-level pieces (`src/firefight_arenas.h`, baked by `tools/assets/arena_bake.py` against the level's own collision BSP). There are four pieces: b30 beach (LANDFALL), b30 plateau (HIGH GROUND), c40 canyon (ICEFALL) and c40 snow bowl (WHITEOUT). A piece needs its own map as the host (`level_firefight_arenas`: the BSP must be the side's host map on this disc).
* Host per side: `firefight_host(side)` takes the first map of `ff_hosts[side]` on this disc. The roster of a side is resolved against that host's tags, so **a contract on level X with side S needs S's characters in X's tags**.
* Save: `HALOPOST` keeps the contract mask (u32, 24 bits), `best_wave[8]` and the story read mask. The story texts (`outpost_story.h`) number documents by arena * 3 + side (26 documents).
* Waves (`firefight_waves.h`): `ff_wave_units` 2 + 2w, `ff_wave_interval` 4.25 - 0.3w (at least 1 s), `ff_wave_burst` (2 from wave 6), `ff_wave_damage_scale` 0.40 .. 1.0, `ff_roster_reach` (the share of the side's roster a wave may draw), `FF_LIVE_CAP` 12, MAYHEM on TERMINUS wave 10. There is no difficulty today. `level.c` already scales the health of single spawns (a giant has 4x health), so a health factor per spawn has a path.
* Score: `ff_wave_score` = wave x kills + health x style x 0.14. `HALOFIRE` keeps 16 runs of 30 bytes each, with no spare byte (bytes 0..29 all used). Flags byte 5 bit 0 = FRAME RATE 30.
* Font: the Halo UI fonts are Latin-1 only, with no star glyph. HIGH SCORES uses `*` for "won" today.
* Halo 2: `tools/assets/h2map.py` reads Halo 2 **models, bitmaps and sounds** (Cortana, voices). There is **no reader for Halo 2 level geometry or collision** (`scenario_structure_bsp`). Halo 2 multiplayer maps place no AI characters.

## 2. The new shape

**MISSIONS** is the first row of the OUTPOST hub: a linear chain of about 27 contracts. Each contract has a fixed place (a real piece of a level), a fixed enemy side, a fixed star rating 1..4 and its own story texts. The player no longer picks the arena or the side for a contract. **FIREFIGHT** (free play) is its own entry: today's page (side, arena, players, frame rate) plus a DIFFICULTY row. Every arena piece baked for a contract, Halo 2 ones included, also joins free play's ARENA row.

```
OUTPOST
 > MISSIONS        the story, contract by contract
   FIREFIGHT       free play: any arena, any side
   ROSTER
   BASE
   CODEX
```

### 2.1 The chain (proposal for her approval; places checked by the census and bake)

Order = the Halo CE campaign order, split by disc, with a Halo 2 simulation pair inside each disc. The places are named by what they are in the level. **Every spot is a proposal**: `tools/assets/arena_census.py` + `arena_bake.py` must find standable ground, 4 starts, spawns out of sight and (where marked) Warthog ground before a spot is kept. A spot that fails is replaced by its level's next candidate. The side must exist in that level's tags (Covenant on every level; Flood from 343 GUILTY SPARK on; sentinels on THE LIBRARY, TWO BETRAYALS and THE MAW).

| # | level (disc) | contract (place) | side | stars |
|---|---|---|---|---|
| 1 | THE PILLAR OF AUTUMN (1) | MESS HALL | COVENANT | 1 |
| 2 | THE PILLAR OF AUTUMN | LIFEBOAT BAY | COVENANT | 1 |
| 3 | HALO (1) | CRASH SITE | COVENANT | 1 |
| 4 | HALO | THE CLIFFSIDE | COVENANT | 1 |
| 5 | HALO | THE RUBBLE | COVENANT | 2 |
| 6 | SIM: a Halo 2 multiplayer map (1) | WAR GAMES 1 | COVENANT | 2 |
| 7 | THE TRUTH AND RECONCILIATION (1) | GRAV LIFT FIELD | COVENANT | 2 |
| 8 | THE TRUTH AND RECONCILIATION | SHUTTLE BAY | COVENANT | 2 |
| 9 | THE SILENT CARTOGRAPHER (1) | LANDFALL (b30 beach, exists) | COVENANT | 2 |
| 10 | THE SILENT CARTOGRAPHER | HIGH GROUND (b30 plateau, exists) | COVENANT | 2 |
| 11 | THE SILENT CARTOGRAPHER | SECURITY CENTRE | COVENANT | 3 |
| 12 | ASSAULT ON THE CONTROL ROOM (1) | BRIDGE CANYON | COVENANT | 3 |
| 13 | ASSAULT ON THE CONTROL ROOM | CONTROL ROOM APPROACH | COVENANT | 3 |
| 14 | SIM: a Halo 2 multiplayer map (1) | WAR GAMES 2 | COVENANT | 3 |
| 15 | 343 GUILTY SPARK (2) | THE SWAMP | FLOOD | 2 |
| 16 | 343 GUILTY SPARK | THE FACILITY YARD | FLOOD | 3 |
| 17 | THE LIBRARY (2) | THE STACKS | FLOOD | 3 |
| 18 | THE LIBRARY | INDEX VAULT | FLOOD | 3 |
| 19 | SIM: a Halo 2 multiplayer map (2) | WAR GAMES 3 | FLOOD | 3 |
| 20 | TWO BETRAYALS (2) | ICEFALL (c40 canyon, exists) | QUARANTINE | 3 |
| 21 | TWO BETRAYALS | WHITEOUT (c40 snow bowl, exists) | QUARANTINE | 3 |
| 22 | TWO BETRAYALS | THE GENERATOR | QUARANTINE | 4 |
| 23 | KEYES (2) | SHUTTLE BAY, FLOODED | QUARANTINE | 4 |
| 24 | KEYES | THE CONTROL DECK | QUARANTINE | 4 |
| 25 | SIM: a Halo 2 multiplayer map (2) | WAR GAMES 4 | QUARANTINE | 4 |
| 26 | THE MAW (2) | ENGINE ROOM | QUARANTINE | 4 |
| 27 | THE MAW | THE LAST RUN (gives the reward, CHIEF (SIM)) | QUARANTINE + MAYHEM | 4 |

* **Linear:** contract n opens when n - 1 is cleared. The disc 2 chain needs disc 1's clears, read from the same HALOPOST. A disc shows its own contracts and greys out the other disc's ("ON DISC 2").
* **The SIM contracts** use the platform's crew-training simulator. It already exists in the story bible (liberty 9, and the reward's WAR GAMES framing; War Games simulations are canon in later Halo). So a Halo 2 multiplayer map can sit in the 2554 Alpha Halo story without moving the detachment. The lore lead (section 7) confirms or replaces this.
* **The roster unlocks** (`opr_contract_unlock`: 19 bots, the BASE, a facility slot, the reward) move from arena x side to contract number. The roster file keeps 21 rows, and a host test still lists each unlock once.
* **The old 8 x 3 contracts** stop being a list. The flat rooms (PURGATORY, TERMINUS and the others) stay as free-play arenas.

### 2.2 What the list shows

```
MISSIONS                                       DISC 1
  1  THE PILLAR OF AUTUMN   MESS HALL       *     12,480  CLEARED
  2  THE PILLAR OF AUTUMN   LIFEBOAT BAY    *      9,310  CLEARED
  3  HALO                   CRASH SITE      *          -
  4  HALO                   THE CLIFFSIDE   *          LOCKED
 ...
 ------------------------------------------------------------------
  HALO  CRASH SITE                       DIFFICULTY  < NORMAL >
  The lifeboat came down hard. Hold until the drop.
  ENEMY  COVENANT     BEST  -     WAVES  10
  [A] START   [B] BACK   LEFT / RIGHT  DIFFICULTY
```

* Row: number, level name, place, **stars** (1..4 filled stars drawn as small quads beside the text: the fonts have no star glyph; `*` above stands for one star), best score at any difficulty, and CLEARED / LOCKED / blank.
* Card: level and place, the two-line briefing (what-only, written by the story team), enemy side, best score with the difficulty it was made at, waves, and the DIFFICULTY row.
* Text rules: what-only wording, metres not wu, no triangle or vertex counts, upper-case ASCII, at most 38 characters a briefing line.

## 3. Difficulty

### 3.1 One ramp, seven steps

Free play and missions use **one table of 7 steps, 0..6. Step 3 is exactly today's tuning**, so free play at NORMAL does not change (a host test pins it to today's functions, number for number).

* Free play: `step = 3 + offset`.
* A contract: `step = stars + offset`. So a 3 star contract at NORMAL plays like today's free play, and 1 star at NORMAL is two steps easier. (Corrected in M1: the line said `stars - 1 + offset`, which contradicts both examples and never reaches step 6; `ff_step_of` in `src/firefight_difficulty.h`.)
* Offset: EASY -1, NORMAL 0, HEROIC +1, LEGENDARY +2. The step is clamped to 0..6.
* The armour tier, the base facilities and affinity perks never change the step. They make the player stronger, never the stars smaller (her rule).

| step | units a wave | burst gap | player damage taken | enemy health | roster reach | live cap | score x |
|---|---|---|---|---|---|---|---|
| 0 | 0.6 x | 1.3 x | table - 0.15 | 0.8 x | 2 waves later | 8 | 0.50 |
| 1 | 0.75 x | 1.2 x | table - 0.10 | 0.9 x | 1 wave later | 10 | 0.65 |
| 2 | 0.9 x | 1.1 x | table - 0.05 | 1.0 x | as today | 12 | 0.80 |
| **3** | **today** | **today** | **today** | **1.0** | **today** | **12** | **1.00** |
| 4 | 1.15 x | 0.9 x | table + 0.05 | 1.1 x | 1 wave sooner | 12 | 1.15 |
| 5 | 1.3 x | 0.8 x | table + 0.10 | 1.25 x | 2 waves sooner | 14 | 1.30 |
| 6 | 1.5 x | 0.7 x | table + 0.15, capped at 1.0 | 1.4 x | 3 waves sooner | 16 | 1.50 |

The numbers are a first proposal, tuned after a boot. The live cap above 12 has a frame-rate risk: steps 5 and 6 reuse the MAYHEM cap constant (16), which the lead already lowers if the frame rate asks.

* **Code:** a new `ffd_step_t` table in `firefight_waves.h`. `ff_dir_t` gains `step`. `ff_wave_units`, `ff_wave_interval`, `ff_wave_damage_scale`, `ff_roster_reach` and `ff_dir_live_cap` take the step. The enemy health factor goes through the spawn's existing health scale path in `level.c`.
* **Score:** a wave's points are multiplied by `score x` at `ff_wave_close`. HIGH SCORES stays one table of 16 rows; each row shows its difficulty word (EASY ... LEGENDARY) and, for a contract, its number.

### 3.2 Stars

Display only: a row of 1..4 filled star quads (white, outlined like the menu's other marks). They show in the list, on the card, in the briefing and in the carnage report. They never change in play.

## 4. Saves (no version step)

| what | where | how old files read |
|---|---|---|
| player's MISSION DIFFICULTY | HALOPOST body byte 14 (profile pad), 0..3 | 0 means EASY, so store `level + 1`: 0 reads as NORMAL |
| free-play DIFFICULTY | HALOFIRE flags byte 5, bits 4-6 as `level + 1` (bit 0 is FRAME RATE, bits 1-3 PLAYERS) | 0 reads as NORMAL |
| contract chain cleared | HALOPOST tail: u32 mask (27 bits used) | old file: nothing cleared on the chain (the old 24 bit mask stays where it is and is no longer read for the list) |
| best score and difficulty per contract | HALOPOST tail: 27 x (u32 score + u8 step) | old file: none |
| a HIGH SCORES row's difficulty and contract | HALOFIRE entry byte 7 (`endless`, 0/1 today): bits 1-3 = `step + 1`, bits 4-6 = `level + 1` (the word, so the list needs no contract table). Byte 6 (`won`, 0/1 today): bits 1-7 = the contract number (1..27, 0 free play). Corrected in M1: byte 5 is not free, it holds the side (bits 0-3) and the ARENA pick (bits 4-7) | old rows read 0: step 3, NORMAL and free play (exactly what they were) |

* **HALOPOST tail:** 4 + 27 x 5 = 139 B. The tail allocation is written into `docs/archive/outpost/OUTPOST_GLUE.md`: the share-code plan reserves 272..399 for its 8 import slots, so the missions block takes **400..538** (`used` 539: the block is 139 bytes, the first draft said 540; file still 896 B). Whichever lands first sets `used`. `ops_unpack` already accepts a longer `used` and `ops_sanitize` clamps every new field.
* **HALOCFG is not touched** (byte 321 is full).
* An older build that writes HALOPOST drops the tail (it writes 272): a tester must not mix images. Say so in the change notes.

## 5. Halo 2 multiplayer maps (required now, her answer)

**What is missing:** a reader and converter for a Halo 2 multiplayer map's level (`scenario_structure_bsp`: render geometry, collision, lightmap, shaders) into the port's own level files (`bsp/<name>.dcb` render, `.dcc` collision, textures), so the existing arena path can play it.

**How it plays:** on a Halo CE host map of this disc (the side's `ff_hosts` row, as the flat rooms do today). The enemies, weapons and bots are the host's Halo CE tags; only the place is Halo 2. Halo 2 multiplayer maps place no AI, so nothing of Halo 2's AI is needed.

**Sources (her pointer, 2026-10-25):** the Halo 2 decomp clone `<Halo 2 decomp checkout>` (branch `dce-notes`):
* `tools/xiso_extract.py` pulls the multiplayer `.map` files from her disc image (the `HALO2_XISO` path that `h2_cortana.py` already uses). Today only `01b_spacestation`, `03a_oldmombasa`, `mainmenu`, `shared` and `single_player_shared` are in `export/h2/maps`; no multiplayer map is extracted yet.
* The decomp's own view of the structure BSP is the layout reference: `include/globals.h` `s_structure_bsp_globals` (`g_4e0344`: count at +0x80, array at +0x84), with the geometry blocks read in `unknown_16e290.cpp` and the locations in `scenery.cpp`. It is work in progress: no tag-layout note for `sbsp` / collision is in `docs/dce_notes` yet.
* The new topic file is `docs/dce_notes/h2_mp_bsp.md` + `addresses/h2_mp_bsp.csv` in the clone. Every offset H2a reads off the data or the code goes there the same day, with its confidence.

**Phases:**

| phase | work | gate |
|---|---|---|
| H2a | `tools/assets/h2bsp.py`: read one map's structure BSP. Census the first candidates (her four: Lockout, Midship, Ivory Tower, a piece of Zanzibar), measure triangles, materials, lightmaps and texture memory | tell her the sizes; record every layout in the Halo 2 clone |
| H2b | convert one map to `.dcb` / `.dcc` + VQ textures (reuse the Halo CE level converter's back end), bake its arena with `arena_bake.py`, stage it beside a host | a dev image she boots: memory headroom and frame rate. If it does not fit, cut the map to an arena-sized piece (the census' radius) |
| H2c | the other three maps; they join MISSIONS (WAR GAMES 1..4) and the free-play ARENA row | |

**Risks, stated plainly:** Halo 2 BSPs use different shaders (no direct Dreamcast equivalent), lightmaps and portal data. The converter is new code of unknown size; a full Halo 2 map may not fit next to a host's tags in 16 MB. H2a measures before H2b promises. If a map is too big, it is played as a piece, not dropped, unless she says so.

## 6. Code map

| file | change |
|---|---|
| `src/outpost_missions.h` | replaced by the chain table (`opm_contract_t`: level map id, piece, side, stars, story ids) and the linear open rule; host tested |
| `src/firefight_arenas.h` / `tools/assets/arena_bake.py` | the new pieces of the CE levels, then the Halo 2 ones |
| `src/firefight_waves.h` | the 7 step table and the step-taking functions; step 3 equals today |
| `src/firefight_record.h` | the step and contract bits in the row; one list |
| `src/outpost_save.h` | the tail block, byte 14 |
| `src/outpost_roster_data.h` / `tools/assets/outpost_roster.py` | unlocks keyed by contract number |
| `src/outpost_story.h` / `tools/assets/outpost_story.py` | documents keyed by contract (the opening, one report per contract, the ending) |
| `src/menu.c`, `src/menu_draw.c`, `src/menu.h` | MISSIONS list and card, the FIREFIGHT free-play page with DIFFICULTY, stars as the Halo CE difficulty icon (docs/archive/ui/MENU_LAYOUT.md "Difficulty badge"), HIGH SCORES words |
| `src/level.c` | host selection per contract (the level's own map), difficulty into the director and spawns, score multiplier at the report |
| `README.md`, `docs/CONTROLS.md`, `docs/archive/outpost/OUTPOST.md`, `docs/archive/outpost/OUTPOST_GLUE.md` | what the rows do, in player words |

## 7. Story texts (after she approves section 2.1)

A workflow, her request: **writer agents** draft per disc (the briefing, 2 lines of at most 38 characters; the debrief, 2 lines; the diary page for each contract; the SIM framing). A **lore lead agent** checks every text against the story bible (`<patches>/83_story_opening_draft.md`) and public canon (2554, the SPARTAN volunteers, no canon person on stage, the liberties labelled) and returns the problems with fixes. She approves the whole set before anything is staged.

## 8. Tests

* `tests/outpost_missions_test.c`: the chain is linear; every contract's side exists in its level's tags (the census list); stars are 1..4 and never fall more than 1 between neighbours; each unlock is granted once.
* `tests/firefight_waves_test.c`: step 3 equals today's functions for waves 1..30; steps are monotonic; clamps hold at 0 and 6.
* `tests/firefight_record_test.c`: an old row reads as step 3, free play; new bits round trip; the score multiplier is applied once.
* `tests/outpost_save_test.c`: the tail round trips; a 272 byte or 400 byte file loads with an empty chain; byte 14 0 reads NORMAL.
* `tests/test_outpost_missions.py`: menu text (no wu, no counts, line lengths), README and CONTROLS pins.
* Halo 2: `tests/test_h2bsp.py` on a fixture, skipped without the map.

## 9. Phases and effort

| phase | work | days (estimate) |
|---|---|---|
| M0 | this plan, her approval of 2.1 | - |
| M1 | difficulty: the step table, free-play DIFFICULTY row, score multiplier, HIGH SCORES words (independent of the chain, can land first) | 2 |
| M2 | census and bake of the Halo CE spots (about 19 new pieces), drop the failures with her | 3 |
| M3 | the chain: table, linear open, save tail, unlocks and story ids by contract, MISSIONS list and card, stars | 3 |
| M4 | story workflow (writers and lore lead), her approval, staging | 2 (+ her review) |
| H2a / b / c | Halo 2 multiplayer maps | 3 + 5 + 4, uncertain |
| total | | **about 22 days**, Halo 2 the largest unknown |

One patch per phase, an agent review before the lead commits.

## 10. Her answers to the open questions (2026-10-25)

* **Q1. The chain in 2.1: approved as drafted.** The census and bake check each spot. A spot that fails is swapped for the next candidate on the same level, and the swap is shown to her.
* **Q2. The Halo 2 multiplayer maps are WAR GAMES simulations** run by the platform's crew-training simulator. The detachment never leaves the site.
* **Q3. The four WAR GAMES maps are Lockout, Midship, Ivory Tower and a piece of Zanzibar** (base or beach; the census picks the piece). The WAR GAMES 1..4 rows of 2.1 take these four; the order is the story team's.
* **Q4. The difficulty shape in 3.1 is approved:** 7 steps, step 3 = today, 0.5x .. 1.5x score. The numbers are tuned after a boot.
* **Q5. Start fresh.** The old 24 bit contract mask is not carried into the chain. Roster unlocks, supply, base and armour stay.

## 11. Sides, her correction (2026-10-25, after the answers above)

Her words: "Unless we have Halo 2 forerunner enemies added... only sentinels is wild... Should be (in this order): Covenant, Flood, ??? (mix of covenant, flood, and a few sentinels here and there... sentinels are VERY hard to kill and their beam doesn't even show yet in Halo: DCE--needs to be added and SFX for it fixed--and should be fewer of them/more points)." Asked for a name for the mix, she answered: "Randomise the wave unless it's a contract where it's set."

This replaces the sides in section 2.1 (the table there now shows them) and the free-play FIGHT row:

* **Three sides, in this order: COVENANT, FLOOD, QUARANTINE.** The sentinel-only FORERUNNER side is gone from contracts and from free play. **Her name for it: QUARANTINE** (2026-10-25, via the lead), used everywhere: this plan, the FIGHT row, the contracts, tests and code. The FIGHT row note (what-only): "Covenant, Flood and rare Forerunner sentinels fight together. Sentinels are worth triple points." A QUARANTINE wave draws Covenant and Flood units and **a few sentinels**, the sentinels only where the host map has them.
* **Free play, QUARANTINE:** each wave's make-up (the Covenant / Flood / sentinel shares) is **randomised per wave** from the run's seed (stable for a seed, different wave to wave).
* **Contracts, QUARANTINE:** the make-up is **fixed per contract**, a row of the chain table.
* **Sentinels in a QUARANTINE wave:** a small cap on how many are alive at once (proposal: 2) and **more points per kill** (her note: triple points, 3x a unit of the same roster weight). Both are numbers in the waves table, tuned after a boot (11.1: the cap became one SPECIAL cap shared with the sword commanders, by difficulty).
* **Chain sides (her yes):** contracts 1 to 14 (disc 1) COVENANT. 343 GUILTY SPARK, THE LIBRARY and WAR GAMES 3 FLOOD. TWO BETRAYALS, KEYES, WAR GAMES 4 and THE MAW QUARANTINE. KEYES has no sentinels, so its mix is Covenant and Flood. The table in 2.1 is read with these sides.
* **Save:** the old 24 bit mask is not read (Q5), so the side order needs no migration. The HIGH SCORES row's 2 side bits keep their numbers for old rows; new rows store the new order. The side code of a row is mapped once in `ffr_unpack` with a test.
* **Not this plan's work:** the sentinel beam is not drawn and its sound is wrong today. That fix needs an OpenCE trace of the sentinel beam weapon, its effect and its sound. It is sent to the lead to assign (her answer: "Lead assigns owner"). QUARANTINE waves can ship with sentinels at the low cap before that fix lands; their numbers are tuned after the beam shows.

### 11.1 How QUARANTINE is built (2026-10-27; her answers via the lead the same day)

Code: `src/firefight_waves.h` (`FF_SIDE_QUARANTINE`, the roster groups, `FF_SENTINEL_SCORE_K`), `src/firefight_mix.h` (`ffm_quar_share`, `ffm_quar_split`, `ffm_compose_mixed`, `ffm_add_guests`, `FF_SPECIAL_CAP_BY_DIFFICULTY`, `ffm_next_avoiding`), `src/outpost_chain.h` (`mix` and `guest` columns), `src/level.c` (`firefight_resolve`, `firefight_guests_resolve`, `firefight_spawn`). Halo: DCE DEPARTURE (OpenCE has no Firefight); the units, their AI and the sentinel flight stay the campaign's / OpenCE's.

* **The side.** QUARANTINE took the old sentinel-only side's slot (value 2), so menu indices, HALOFIRE rows and the chain's side code keep their numbers. Its roster is the host's Covenant, then Flood, then sentinels (each weakest first). Hosts: c40, then d40 (the maps that carry all three). A group the host lacks is logged and its share goes to the others. KEYES (d20, no sentinel) loads no sentinel.
* **A wave.** The wave's count (2 + 2w, the DIFFICULTY step's) is split by the shares; each group is composed by the same composer as its own side, with its share of the threat budget. So the Covenant in a QUARANTINE wave reaches its Spec Ops elites from wave 5, stealth elites from 6 and the commander at 10, exactly as in a COVENANT run on the same host (the existing kind table, `ffm_kinds`; no new thresholds). The groups are then shuffled together from the seed.
* **Free play:** each wave draws its shares from the run's seed (stable for a seed, different wave to wave): sentinels **10-25 %**, Covenant **30-70 % of the rest**, Flood the remainder (`FFM_QUAR_*`).
* **Contracts:** fixed shares, the `mix` column (Covenant / Flood / sentinel %, edit freely, each row sums to 100):

| # | contract | host | Covenant | Flood | sentinel |
|---|---|---|---|---|---|
| 20 | ICEFALL | c40 | 40 | 40 | 20 |
| 21 | WHITEOUT | c40 | 40 | 40 | 20 |
| 22 | THE GENERATOR | c40 | 40 | 40 | 20 |
| 23 | SHUTTLE BAY, FLOODED | d20 | 35 | 65 | 0 (KEYES: no sentinels) |
| 24 | THE CONTROL DECK | d20 | 50 | 50 | 0 (KEYES: no sentinels) |
| 25 | WAR GAMES 4 | c40 | 40 | 40 | 20 |
| 26 | ENGINE ROOM | d40 | 40 | 40 | 20 |
| 27 | THE LAST RUN | d40 | 40 | 40 | 20 |

* **SPECIALS: one shared cap.** Sentinels and sword commanders are "specials"; together at most **EASY 1, NORMAL 1, HEROIC (her "hardcore") 2, LEGENDARY 3** alive at once (`FF_SPECIAL_CAP_BY_DIFFICULTY`, every run, not only QUARANTINE). A special whose turn comes while the cap is full waits: it swaps places with the next normal unit of the wave's list. When only specials are left in the list, a normal unit (the weakest of the same group, else of the roster) is made instead, so the wave never stalls. A kill frees a slot. In KEYES only the commanders count (there are no sentinels).
* **Points:** a sentinel kill counts **3 kills** in the wave's score (`FF_SENTINEL_SCORE_K`: 3x a unit of the same roster weight, since a wave scores wave x kills). Style points are unchanged.
* **GUESTS.** A guest is a named elite put into a wave from a given wave on, on top of the normal mix: it **replaces one normal elite** (no elite in the wave: the last other non-heavy Covenant unit; none: no guest), so the wave's count never changes; it keeps its own weapon and is never the wave's first unit. A guest the host lacks is skipped with a serial line, except the sword commander, which falls back to the Spec Ops plasma rifle elite where the host has it. The **sword commander** (`elite commander energy sword`) comes from **wave 8** in every free-play COVENANT run and every QUARANTINE run (free play and contracts), at most the special cap of them a wave (1 / 1 / 2 / 3 by difficulty). The contract column (`guest`, two slots, edit freely; what each host carries is from the census of its tag index):

| # | contract | host | guest | from wave | why |
|---|---|---|---|---|---|
| 8 | SHUTTLE BAY | a50 | stealth elite (plasma rifle) | 7 | a50 carries the stealth elite |
| 11 | SECURITY CENTRE | b30 | stealth elite (plasma rifle) | 6 | the Cartographer's security area |
| 13 | CONTROL ROOM APPROACH | b40 | stealth elite (plasma rifle) | 7 | b40 carries the stealth elite |
| 14 | WAR GAMES 2 | b30 | sword commander (count by difficulty) | 8 | her rule: the last contract of act 1; b30 carries the commander |
| 22 | THE GENERATOR | c40 | sword commander (count by difficulty) | 7 | c40 has no stealth elite (asked for one): the commander instead, one wave early |
| 23 | SHUTTLE BAY, FLOODED | d20 | Spec Ops elite (plasma rifle) | 6 | d20 carries Spec Ops elites |
| 24 | THE CONTROL DECK | d20 | Spec Ops elite (needler) | 5 | |
| 26 | ENGINE ROOM | d40 | Spec Ops elite (plasma rifle) | 5 | her pick |
| 27 | THE LAST RUN | d40 | Spec Ops elite (plasma rifle) | 5 | her pick; the wave 8 sword commander of every QUARANTINE run falls back to the Spec Ops elite on d40 (the Maw has no commander) |

  Hosts without special elites (a10, a30, LANDFALL / HIGH GROUND / GRAV LIFT FIELD by choice) have no guest. d20 (23, 24) has no commander either: its wave 8 sword guest is a Spec Ops plasma rifle elite.
* **Tuned after a boot:** the free-play ranges, the contract shares, the cap and the guest waves.

## 12. The spot census and her answers (2026-10-25)

The census ran read-only over the staged levels (`<scratch>/outpost_census/CENSUS.md`, with a verify pass appended). Every one of the 23 Halo CE contracts has a spot with 4 starts. The 4 existing pieces re-bake byte for byte. Every contract's side exists in its level's tags (checked the way `level.c firefight_resolve` resolves them). None of a10, a30, a50, b40, c10, c20 or d20 is a FIREFIGHT host today, so running a contract on its own level is M3 code. Thin rosters: a10 resolves 3 Covenant units and d40 resolves 5.

Spots (centre in wu, radius; the verify pass moved 22 and 26 and widened 24):

| # | contract | BSP | centre | r | note |
|---|---|---|---|---|---|
| 1 | MESS HALL | a10b | (-22.2, -1.6, 0) | 12 | encounters `cafeteria` |
| 2 | LIFEBOAT BAY | a10e | (-68.7, 33.7, 2.0) | 12 | `lifepod_1_*`; small (76 cells) |
| 3 | CRASH SITE | a30_a | (24.0, -58.3) | 22 | `lz_*` |
| 4 | THE CLIFFSIDE | a30_b | (-523.9, 54.3) | 22 | `cliff_wave` |
| 5 | THE RUBBLE | a30_b | (-382.9, 174.1) | 22 | no "ridge" in the level; the story team may rename it |
| 7 | GRAV LIFT FIELD | a50_exterior | (25.9, 20.4) | 22 | no spawn out of sight; backup in area 2 has 32 |
| 8 | SHUTTLE BAY | a50_hangar | (37.3, -40.1, -26.8) | 14 | `hangar_cov_*` |
| 11 | SECURITY CENTRE | b30b | (13.9, -19.3, -13.4) | 12 | small; needs the collision-floor path |
| 12 | BRIDGE CANYON | b40_b | (260.7, -531.4) | 22 | under the bridges |
| 13 | CONTROL ROOM APPROACH | b40_c | (272.3, -651.9) | 22 | `ext_c_cov` |
| 15 | THE SWAMP | c10_exteriora | (-131.4, -54.1) | 22 | water cells dropped |
| 16 | THE FACILITY YARD | c10_exteriorb | (-135.9, 64.7) | 18 | `swamp_b_monitor` |
| 17 | THE STACKS | c20_2 | (78.5, -63.2, 11.4) | 14 | floor 2 |
| 18 | INDEX VAULT | c20_4 | (28.6, -7.1, 43.4) | 14 | the east ledge; the Index shaft edge is inside |
| 22 | THE GENERATOR | c40_a3 | (175.8, -45.3, 32.1) | 12 | moved by the verify pass |
| 23 | SHUTTLE BAY, FLOODED | d20_hangar | (-8.7, -61.5, -82.3) | 12 | |
| 24 | THE CONTROL DECK | d20_control | (17.7, -100.9) | 14 | widened by the verify pass |
| 26 | ENGINE ROOM | d40e | (-93.0, -1.3, 2.7) | 14 | the `engine_room` trigger centre |
| 27 | THE LAST RUN | d40h | (1052.1, -3.8) | 18 | `grand_finale` |
| 9, 10, 20, 21 | LANDFALL, HIGH GROUND, ICEFALL, WHITEOUT | | | 22 | as baked |

**Her answers:**

* **Contract step = stars + level offset** (she confirmed; section 3.1 is corrected by the M1 patch). A 3 star contract at NORMAL plays like today's free play, a 4 star contract at LEGENDARY is the hardest (x1.5), and a 1 star contract at EASY is the easiest (x0.5).
* **Rooms stay.** Her words: "Keep rooms. let there be multiple rooms for some maps. Arena can be a variety of sizes. Arena is mostly useful for open maps where we want to contain players. If a map is really small already, no need to contain." So M2 changes the arena model:
  * A contract's play area is the **connected floor** the bake's flood fill reaches from the start. It may join **several rooms** through doors and halls, up to a cell budget.
  * The **barrier is optional**. It is on for open ground (radius 18 to 22, as today), and **off** where the rooms' own walls already contain the fight. A contract row says which. Without a barrier, spawns, the weapon ring and the hunt use the joined floor, not a circle.
  * Arena size varies per contract. The spawn minimum distance (today a fixed 10 wu, `FFSP_NEAR_WU`) and the weapon ring scale with the area, in the bake **and in `level.c`** (the verify pass found the runtime never scales it).
  * The bake takes floor heights from the collision BSP inside buildings (b30b, c40_a3, d20_control, d40e: the render census misses floors there).
* **INDEX VAULT: a fall into the shaft kills, as in the campaign.** The bots must keep off the edge; their move and cover picks get the arena's no-go cells.
* **Halo 2 content in OUTPOST is not a secret** (her ruling 2026-10-25). The WAR GAMES maps, the Halo 2 converter and its notes are named openly in docs, README and commits.

### 12.1 What M2 built (2026-10-25, agent-reviewed)

* **The arena model** (`docs/archive/firefight/FIREFIGHT.md`, "The arena model and the contract pieces"). Each piece has its own radius and a `barrier` flag. The barrier is on for open ground and off for rooms. The floors come from the render census, or from the collision BSP for b30b, c40_a3, d20_control and d40e. The play area is the floor a flood fill reaches from the start, through doors and halls, up to 700 cells and 26 wu (30 wu for LIFEBOAT BAY, SHUTTLE BAY FLOODED and THE CONTROL DECK, whose floor ran a little past 26). Spawns, the weapon ring and the vehicle and drive spots all come from that area. A barrier-off piece must be closed in by its walls: the bake fails if joined floor goes on past the reach or the cell budget.
* **Runtime (level.c).** The spawn minimum is now per piece (`near_dm`, 4 to 10 wu, scaled from the area). The ring is baked to the area: it is smaller in small rooms, and no ring spot lies outside the area. The barrier exists only where the flag is on. A rooms piece keeps its props inside its play area. The hunt and the spawn rotation already work on the baked spots, so they need no circle.
* **INDEX VAULT.** c20's `fall_killer3` comes into the arena as a kill volume. The player dies in it, as the level's script kills him in the campaign. No wall is added. The bots' move and cover picks keep off the no-go cells over the shaft, and every walk (a follow, a revive walk, PUSH's chase) goes round the shaft's edge by side steps instead of over it. INDEX VAULT has no Warthog or drive spot (the vehicle code has no no-go test). The OpenCE fall rules (`biped_falling_damage`; the script's `damage_object`) and the campaign path are unchanged. A BOT that falls in is dead for good, not downed, so no bot goes down the shaft to revive it. **M3 (her ruling 2026-10-26): the fall is fatal for the player and he respawns dead, to be revived:** `firefight_kill_volumes` puts him back on his last safe ground (`okz_place`, as the kill floor of `outpost_killz.h` does) and kills him there, so he is downed where a friend can reach him; with no safe ground on record, or on a no-go cell, he is dead for good as before. Only INDEX VAULT has a kill volume today (b30's `shafta_killer` is in no baked piece).
* **The 19 pieces are baked as contract-only** (`FF_PICK_CONTRACT`) **and are not resident rows**: `arena_bake.py` writes them to `tools/assets/outpost_arenas/<map>.bin` (repo data, 10 files, about 17 KB in all), `build_map.py stage_map` stages each as `<map>/arenas.bin`, and `level_firefight_contract_arena(n)` reads ONE piece into a 5.4 KB heap block that `level_firefight` frees at its exit (`src/firefight_arena_file.h`, host test `tests/firefight_arena_file_test.c`). Only the free-play four stay rows of `firefight_arenas.h`. The ARENA row and free play are unchanged. The four existing pieces re-bake to the same numbers. README unchanged: no free-play behaviour changes.

| # | contract | barrier | spawn min (wu) | ring (wu) | note |
|---|---|---|---|---|---|
| 1 | MESS HALL | off | 8.5 | 3.2 | |
| 2 | LIFEBOAT BAY | off | 10.0 | 5.0 | reach 30 wu; ring spots up to 5.6 wu off their places (a long thin bay) |
| 3 | CRASH SITE | on | 9.7 | 4.8 | |
| 4 | THE CLIFFSIDE | on | 10.0 | 5.0 | |
| 5 | THE RUBBLE | on | 10.0 | 5.0 | the start sits by a drop: ring spots up to 9.2 wu off their places |
| 7 | GRAV LIFT FIELD | on | 10.0 | 5.0 | no spawn out of the start's sight (as the census found) |
| 8 | SHUTTLE BAY | off | 7.8 | 2.9 | |
| 11 | SECURITY CENTRE | off | 5.1 | 2.5 | collision floors, 107 cells |
| 12 | BRIDGE CANYON | on | 10.0 | 5.0 | |
| 13 | CONTROL ROOM APPROACH | on | 10.0 | 5.0 | |
| 15 | THE SWAMP | on | 10.0 | 5.0 | |
| 16 | THE FACILITY YARD | on | 8.2 | 4.1 | |
| 17 | THE STACKS | on (27.5 wu) | 10.0 | 5.0 | the library floor runs on to 44 wu: contained |
| 18 | INDEX VAULT | on (27.5 wu) | 10.0 | 5.0 | kill volume fall_killer3, 1039 no-go cells (844 holes); the Index ledge ring runs on past 60 wu: contained; no vehicles |
| 22 | THE GENERATOR | off | 5.9 | 3.0 | collision floors |
| 23 | SHUTTLE BAY, FLOODED | off | 10.0 | 5.0 | reach 30 wu |
| 24 | THE CONTROL DECK | off | 9.3 | 4.7 | collision floors, reach 30 wu |
| 26 | ENGINE ROOM | off | 9.9 | 5.0 | collision floors; the floor trace hits the cell's own deck on 86 % of cells (accepted, see docs/archive/firefight/FIREFIGHT.md) |
| 27 | THE LAST RUN | on | 8.5 | 4.2 | |

* **A barrier fix** came out of the walk test: a body on the barrier could round through it (CRASH SITE). `ff_barrier_trace` stops that step at the wall on the contract pieces only; free play keeps today's arithmetic byte for byte. Open for the lead: the same fix for the free-play four.
* **Memory (lead's ruling 2026-10-26: no resident contract rows).** The first M2 patch (88) held the 19 rows in `.rodata`: +17,675 bytes for the whole session. Now only the free-play rows are resident: `ff_bsp_arenas` is 10,560 bytes on HEAD 8c79b0d (12 rows of 880 bytes: the 4 Halo CE rows and the 8 Halo 2 rows of H2b) against 10,512 before (+48: `ff_bsp_arena_t` 876 -> 880 bytes, the new fields sit in the old padding). The 19 contract pieces are the disc files (15.8 KB in all); a run holds one piece (5.4 KB of heap, `ffaf_piece_t`) only while it plays. `ffa_t` 832 -> 848 bytes. Measured with `kos-cc -O2 -Wall -Wextra` on `src/level.c` (exit code 0, 0 warnings) and `sh-elf-size` / `sh-elf-nm -S` on `level.o`, HEAD 8c79b0d against the patch: text + rodata 777,092 -> 783,635 (+6,543 bytes), data 3,909 unchanged, bss +20. Why the code grew: the arena model's runtime (the bots' steering round a kill volume inlined into `ffa_frame`, +1,496, and `ff_nogo_blocks`, +936; cover and unstick for the barrier-off rooms, +about 700; the barrier, spawn scale and ground trace paths), the piece reader (`ffaf_load` and its cursor, about 2.1 KB, kept out of line in float runs so the parser is not pasted at every field: that took it from 3.0 to 2.1 KB) and `level_firefight_contract_arena` (428). M3 hosts the contracts: its host staging (`ffmaw`, `ffc40`) has to copy `arenas.bin` of the host map the way `stage_map` does for the campaign maps.
* **Review fixes (2026-10-26):** the open-frontier check (THE STACKS and INDEX VAULT got the barrier, three rooms a 30 wu reach), the shaft walk-round, the lip-to-far-side hole, no vehicles in INDEX VAULT, the FIREFIGHT RAM rows' header parser (`campaign_floor.firefight_arena_circles`), the floor trace's 90 % floor.

### 12.3 What M3 built (2026-10-26, host tested; the MISSIONS page and the hosting are not in this patch)

* **The chain table** `src/outpost_chain.h` (`opc_contract_t`, 27 rows): level, place, host map, bsp, side (COVENANT, FLOOD, QUARANTINE: her order, section 11), stars, disc, the ARENA pick (the four free-play pieces and the SIM contracts) or `FF_PICK_CONTRACT` (a file piece), what a first clear unlocks. The linear rule (`opc_open`: contract n opens when n - 1 is cleared; `opc_playable`: also on its own disc), `opc_next`, `opc_of_pick`. The host test checks every non-SIM row against the baked piece (the resident rows and the arenas files: map, bsp, pick, name, contract number), her sides, the stars (never more than one down from the neighbour) and the unlocks. The old 8 x 3 table (`outpost_missions.h`) is untouched until the page that uses it is rewritten (the OUTPOST menu is being reworked by another session).
* **QUARANTINE is a waves side (2026-10-27, section 11.1):** `opc_ff_side` maps it to `FF_SIDE_QUARANTINE` (the old third slot, value 2); the stand-in is gone.
* **The four SIM contracts** are the story's (M4): WAR GAMES 1 is MIDSHIP (pick 14), 2 ZANZIBAR (13), 3 LOCKOUT (12), 4 IVORY TOWER (15); WAR GAMES 1 and 2 on the b30 host, 3 and 4 on c40. A SIM contract's piece of the host belongs to the Halo 2 stand-in work.
* **Unlocks by contract** are the story's table (M4, [docs/archive/outpost/OUTPOST_STORY_M4.md](OUTPOST_STORY_M4.md) section 2): 19 people one a contract, the BASE at 5 (THE RUBBLE), the facility slot at 14 (WAR GAMES 2), CHIEF (SIM) at 27; the SIM contracts and 24 to 26 unlock nothing. One column of the table. The roster file still carries the old arena x side keys; the table here is the chain's.
* **Save:** `HALOPOST` body 400..538: the cleared mask (27 bits), the best score of each contract and the step it was made at (`ops_chain_clear`: a first clear is told once, the higher score keeps its step). A file with 272 or 400 bytes used reads with an empty chain; a hostile value is clamped. The old 24 bit mask stays where it is (her Q5: not carried).
* **A fatal fall respawns the player dead (her ruling 2026-10-26).** `firefight_kill_volumes` puts the player back on his last safe ground (`okz_place`, as the kill floor does) and kills him there, so a friend can revive him; with no safe ground, or on a no-go cell, he is dead for good. Only INDEX VAULT has a kill volume today.
* **Proposed defaults, easy to change** (she is asked when she boots; each is one column of `opc_contracts`): QUARANTINE's fixed mix and the guests are the `mix` and `guest` columns (section 11.1).
* **Hosting (M3 part 2):** `level_firefight_contract(controls, video, music, contract, level, record)` plays a contract on its own level with the chain's side, piece and step `ff_step_of(stars, level)`; the clear, the best score with its step, SUPPLY / EARNED and the unlock are written at the run's end (`ops_chain_clear`, `orun_award_unlock`); `ops_base_open` is also true once contract 5 (THE RUBBLE) is cleared. The calling surface for the menu is [docs/archive/outpost/OUTPOST_CHAIN_API.md](OUTPOST_CHAIN_API.md). `level.o` text + rodata +2.9 KB for it (the 27 row table about 2 KB).
* **Not in this patch:** the MISSIONS/STORY list and card and the HIGH SCORES words (the menu rework), the per-contract story ids and texts (M4), the carnage report's contract line.
