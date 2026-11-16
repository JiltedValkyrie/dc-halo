# FIREFIGHT: the wave arena mode for Halo: DCE

**DEPARTURE, not OpenCE.** OpenCE has no Firefight (it is a Halo 3: ODST mode). The user asked for it on 2026-10-24. The lead approved it as an extras mode on the MAIN MENU, placed after DREAMCAST MAGIC (docs/archive/ui/MENU_LAYOUT.md, "MAIN MENU order"). A FIREFIGHT run never reads or writes a campaign save and changes no campaign setting. Dreamcast only.

Related files:
- docs/archive/firefight/FIREFIGHT_BOTS.md: the bots' character bible (`src/firefight_bots.h` is the text).
- docs/archive/outpost/OUTPOST_MISSIONS.md: the OUTPOST contracts that reuse this mode.
- docs/plans/FEATURE_GAPS.md: the campaign tracker. It has no FIREFIGHT row (see Unclear, item 1).
- Session history: `git log -- docs/archive/firefight/FIREFIGHT.md`.

Status words are those of docs/plans/FEATURE_GAPS.md: DONE, CODED (in the tree, host tested, needs a boot), PARTLY, OPEN, DEPARTURE, PARKED. "Boot pending" means this file records no boot of that item. Her playtest reports are quoted in the sections they changed.

## 1. Status

| Feature | Status | Where in src | Tracker row |
|---|---|---|---|
| Arena, player, weapon ring, barrier, seed (piece A) | CODED; parts were playtested (reports quoted in sections 4 and 9) | `firefight.h`, `level.c` `level_firefight` | none |
| Waves, roster, units, drops, style and score, FIGHT page (piece B) | CODED; boot pending | `firefight_waves.h`, `firefight_mix.h`, `firefight_spawn.h` | none |
| Run record, HALOFIRE file, HIGH SCORES page (piece C) | CODED; host tested; boot pending | `firefight_record.h`, `firefight_vmu.c` | none |
| DIFFICULTY row (EASY / NORMAL / HEROIC / LEGENDARY) | CODED; host tested; not booted | `firefight_difficulty.h` | none |
| FRAME RATE row (30 / 60) and AUTO pacing at 60 | CODED; not booted | `menu.c` `video_firefight_profile`, `frame_pace.c`, `level.c` `ff_fps60` | none |
| START opens an overlay (no pause in a run) | CODED; boot pending | `firefight_overlay.h` | none |
| Third person camera, body, pose | CODED; boot pending | `firefight_tp.h`, `level.c` `ff_tp_active` | none |
| The Maw: FLOOD on disc 1 (`ffmaw`) | CODED; staged 2026-10-25 | `level.c` `ff_hosts`, `build_map.py` `FIREFIGHT_HOST_FILES` | none |
| TERMINUS arena: half gravity, wave 10 MAYHEM | CODED; boot pending | `firefight.h` `ff_arenas`, `level.c` `firefight_gravity` | none |
| Music per side and arena | CODED; boot pending | `discography.h` `discog_fight_tag`, `level.c` `firefight_music` | none |
| Ammo economy, floor picture | CODED; floor look unseen | `level.c` `firefight_pickup_amount`, `load_assets_firefight` | none |
| Props (P70): kinds, all-live, unstick, body gap, collision | CODED; pop-in second pass unverified | `firefight.h`, `level.c` `ff_unstick` | none |
| Real-level arenas on a BSP (69): BEACHHEAD (was LANDFALL, Lead 11-03), HIGH GROUND, ICEFALL, WHITEOUT | CODED; ON by default in code (see Unclear 2) | `firefight_arenas.h`, `tools/assets/arena_bake.py`, `level.c` `firefight_bsp_arena_*` | none |
| OUTPOST contract arena model and 19 piece files (M2) | CODED; M3 hosting not in this file | `firefight_arenas.h`, `firefight_arena_file.h`, `level.c` `level_firefight_contract_arena` | none |
| Sealed doorways, kill volumes, no-go steering | CODED | `firefight_nogo.h`, `ff_seal_t` in `firefight.h` | none |
| Cover posts | CODED; host tested | `firefight.h` `ff_cover_place` | none |
| OUTPOST prop profiles per arena | CODED; host tested | `outpost_props.h` | none |
| Chief bots: follow, shoot, tactics, cover, packs, downed and revive | CODED; boot pending | `firefight_allies.h`, `firefight_allies_drive.h`, `firefight_revive.h` | none |
| Chief bot armour colours (Blue, Red, White) | CODED; needs a bitmaps and models rebuild | `level.c` `FF_BOT_CC_ROW0`, `convert_bitmaps.py` | none |
| Carnage report after a run | CODED; not booted | `firefight_report.h` | none |
| Bigger bullets and tracers | CODED; not booted | `ff_bullets.h` | none |
| Pickups on the ground: models, floor glow, icons, names, beacons, sprites | CODED; not booted | `ff_pickup_tags.h`, `ff_beacon.h`, `ff_sprites.h`, `ff_loot.h` | none |
| Sound budget and footsteps | CODED; not booted | `level.c` `FF_RESPONSE_PERMS`, `FF_FOOT_PERMS`, `footstep.c`, `sfx.c` | none |
| Whole AI graphs (`anims_ff.pak`) | CODED; needs the `anims-ff` bake step | `level.c` `open_anims`, `build_map.py` | none |
| Vehicles (FFVEH): friendly Warthog, Covenant Ghost waves | CODED per its header; not described here (Unclear 7) | `firefight_vehicles.h` | none |
| Enemy encounter AI (cover, flanking) | OPEN: the enemies rush | none | none |
| MODE row and TEST DRIVE DUMMY (pieces D and F) | OPEN: no such row in the code | none | none |

## 2. How a run is built

- **Arena as a function** (`src/firefight.h`, portable, `tests/firefight_test.c`). The floor is the plane z = 0. The barrier is a cylinder (PURGATORY radius `FF_RADIUS` 18 wu). Props sit on 3 wu cells (`FF_CELL`). A cell's prop is a pure hash of (seed, cell, kinds), so a seed always makes the same arena and nothing is stored.
- **Collision.** `collision.c coll_set_analytic(1)` and `coll_set_extra(firefight_extra_trace)` make the function the whole world when no BSP is loaded. The player, actors (`actor_move`), projectiles, camera rays and pickups use the existing code.
- **Hosted as a campaign.** `level_view` runs the host map as a campaign with a package built in memory (`campaign.c campaign_synth`: one start point, 64 unit rows, one finished track). `load_assets` takes the `firefight_mode` branch (`load_assets_firefight`): one empty cluster carries the host's first sky. There is no material, chunk, portal, PVS, light grid or `.dcm` mover. Bitmaps, HUD, `weapons.bin`, models, cards and render buffers load the normal way.
- **Weapon ring.** `load_models` builds `.pl` rows (kind 4 weapon, kind 3 equipment) from the host pak index. `populate_pickups`, pickup residency, the swap prompt and drawing are the campaign's code.
- **One pass per run.** `level_firefight` (level.c) runs `campaign_synth`, `campaign_begin_state`, the loadout (pistol and 2 frag grenades; a departure from `players.c:1497 player_add_equipment`), the seed, the host's music through the campaign's dialogue music path, then `level_view("ff", ...)`. Leaving frees everything and puts the menu's map back. Death rules: section 8.
- **Draw.** `firefight_draw` draws the floor (section 4) and the barrier as 32 translucent additive triangles through `clip_emit`.
- **Budgets.** Floor 72 triangles; barrier 32; ring 20 slots (`FF_RING_ITEMS`); props about 4,500 drawn triangles (`FF_PROP_TRIS`); actors 12 live from a pool of 48 records (`FF_SPAWN_ROWS` 64). The campaign floors (`campaign_floor.py`) do not move.
- **Reused unchanged.** Player movement, weapons, HUD, pickups, the swap rule, grenades, melee and sounds are the campaign's code. OpenCE sources it keeps: `players.c:4362 player_examine_nearby_item`, `players.c:3869 player_handle_weapon_swap`, `units.c:7779` (a dropped weapon), and the `.pl` kinds 3 and 4 palettes (`convert_campaign.py OBJECT_TABLES`).

## 3. Arena rows

`ff_arenas[]` in `src/firefight.h` is one table. Each row has the barrier radius, the weapon ring and spawn radii, the prop mix, the floor and barrier tints, `gravity_scale`, and `mayhem`.

| Row | Barrier R | Ring | Spawn | Notes |
|---|---|---|---|---|
| PURGATORY (0) | 18 | (as before) | (as before) | white floor, the first arena |
| TERMINUS (1) | 14 | 4 | 11 | darker ruin: more pillars and walls, floor near black, half gravity, wave 10 MAYHEM |
| O6 rows (2-7) | per row | per row | per row | LANDFALL, SALT PAN, KESTREL YARD, VARGA RING, LOW CAIRN, DEAD LIGHT (section 4) |

- **TERMINUS details** (DEPARTURE). Prop mix 55 / 120 / 200 of 255 (crate, pillar, wall, the rest slab); prop tint 0.55; floor slate 0.22 / 0.26 / 0.34; barrier 1.0 / 0.35 / 0.45. Same cost as PURGATORY: 72 floor and 32 barrier triangles, about 17 props against 31.
- **Half gravity** (T2, DEPARTURE). OpenCE has one gravity, `global_gravity = 0.0035651792` wu/tick^2 (`physics/physics.c:287`). The port keeps it as the default of five file-static scales (1.0). An arena sets them from `gravity_scale`: `bipmove_set_gravity_scale` (the mover of the player and every actor), `gameplay_set_gravity_scale` (projectiles and grenades; `projectiles.c:878, 1863, 1911` use `air_gravity_scale`), `fx_set_gravity_scale` (particles, `point_physics.c:162`), `vehicle_set_gravity_scale` (`physics.c:784, 1680`), and the fallback mover's 3.2. A 1.4 wu/s jump peaks at 0.31 wu at g 3.2 and 0.61 wu at 1.6; time in the air 0.87 s against 1.75 s.
- **Wave 10 MAYHEM** (T3, TERMINUS only, DEPARTURE). From wave 10 on: 48 units (36 + 12), spawn interval x 0.5, bursts of 3, live cap 16 (12 in every other wave). Each order has a wish from a hash: 22 % giant, 15 % carrier, 20 % big, 20 % small, 23 % ordinary. A giant is the side's weakest unit at placement scale 5.0 (Flood infection) or 2.4 (Covenant grunt), with health x4 and walk speed x0.35; at most 4 alive. A carrier takes the Flood carrier row (at most 4 alive; none on the Covenant). Big is x1.3 and small x0.7. A wish over its cap becomes an ordinary unit. Scoring is unchanged. Known limits (boot check): a giant's walk clip plays at normal rate while it moves at 0.35 (it skates); its footsteps and shadow follow the scale unchecked; the mover still uses the kind's pill, so a giant can clip a prop.
- **Music** (decided 2026-10-27, her ruling). `discog_fight_tag(side, terminus, wave)`: COVENANT "HOLD THE DOOR", FLOOD "THE WELD GIVES WAY", QUARANTINE the two in turn (one gapless playlist row). TERMINUS adds "No God Amongst Men" from wave 8 (endless keeps it). Every arena and the SHOOTING RANGE use the same rule. The songs sit once per disc in `/cd/ffmusic` (`tools/assets/outpost_music.py`, mono 32000 Hz ADPCM). Loops are gapless (`dialogue.c` LOOP_GAPLESS and LOOP_PLAYLIST). A wave start asks again; the same song is never restarted. Until the arena copies are on the disc, the host map's own music plays (`dialogue_music_start`). Serial line: `FIREFIGHT music: wave N, wanted tag ..., the arena copy | the host map's loop | silence`.

### 3a. Real-level arenas on a BSP (69, DEPARTURE, default ON)

Her 2nd playtest (2026-10-25): "I still see primitives all over the place ... Build a world with bridges and ramps". An arena can be a piece of the host map's real BSP, loaded by the campaign's own `load_assets`. That brings the lightmaps, PVS, the level's collision, the `.dcm` mover and the light grid. The analytic plane keeps two jobs: the barrier round the centre, and the props. `coll_trace` sweeps the BSP first, then `firefight_extra_trace` (collision.c).

Census (`tools/assets/arena_census.py`) picked one outdoor spot per host that the Warthog can use:

| Arena | Map / BSP | Spot | Centre (x, y) | Radius |
|---|---|---|---|---|
| PURGATORY (BEACHHEAD) | b30a | landing beach under the Forerunner pylons | (-61.75, -13.75) | 22 |
| TERMINUS (HIGH GROUND) | b30a | plateau with structure and slopes | (28.75, -15.75) | 22 |
| PURGATORY (ICEFALL) | c40_a | canyon | (46.84, -42.34) | 22 |
| TERMINUS (WHITEOUT) | c40_a | snow bowl | (162.84, -114.84) | 22 |

d40 has no outdoor ground (ship interiors, escape lane, backdrop).

- **The bake** (`tools/assets/arena_bake.py` writes `src/firefight_arenas.h`, `ff_bsp_arena_t`, one row per host and arena). A start spot must be standable (floor within 3 wu, flat to 0.3 wu over 0.8 wu, 0.75 wu body room high and 0.4 wu round), inside radius minus 1.5, and joined to the start on foot (1 wu cells, steps of 0.6 wu, two floors a cell, so a ramped deck counts). It picks 4 starts nearest the centre, the 20 ring spots, 24 spawn spots at least 10 wu from the start (out of sight where possible), 6 vehicle spots and 12 drive positions.
- **The run.** The player starts on `starts[0]`, the bots on starts 1-3. `firefight_bsp_arena_before_models` sets analytic off and loads the arena's headers, `vehicles.bin`, objcoll and objfeat. `firefight_bsp_arena_after_models` places the props and the hook. The director's circle point becomes the nearest baked spawn spot 10 wu from the player. `firefight_bsp_ground` is a point trace down the BSP; a prop needs a walkable floor (normal z >= 0.8) flat to 0.35 wu under its footprint. No floor disc; the barrier is a band from 3 wu under the eye to 3 wu over it.
- **Not done:** the level's own `.pl` scenery (rocks, trees: A1b); enemy nav on the BSP (`ai_nav_path`: A2); the disc-1 Flood copy on a BSP (ffc40); the RAM rows (A4). Vehicles: see Unclear 7.
- **Rule.** The plane is kept as the fallback. `FIREFIGHT_BSP_ARENA` (level.c:1064, Makefile) is 1 in code; see Unclear 2.

### 3b. OUTPOST contract arenas (M2 model, 2026-10-25)

Her words: "Keep rooms. let there be multiple rooms for some maps. Arena can be a variety of sizes. Arena is mostly useful for open maps where we want to contain players. If a map is really small already, no need to contain." For INDEX VAULT: "Fall = death, like the campaign". Plan: docs/archive/outpost/OUTPOST_MISSIONS.md section 12.

Each row of `firefight_arenas.h` is an arena model:

| Field | Meaning | Free-play four |
|---|---|---|
| `barrier` | 1: barrier on `radius`. 0: no barrier and no band; the rooms' walls contain the fight, and `radius` is only the reach | 1 |
| floor source (bake) | `raster` (render census floors) or `coll` (the collision BSP's own floors: b30b, c40_a3, d20_control, d40e) | raster |
| play area (bake) | barrier on: the largest joined piece in the circle. Barrier off: a flood fill from the start, at most 700 cells, within the reach (26 or 30 wu) | as before |
| `near_dm` | spawn minimum in decimetres (`firefight_spawn_spot` scales `ffsp_pick` by `near_dm / 100`) | 100 |
| ring (bake) | 5 x near / 10 wu, at least 2 | 5 wu |
| `up_dm` | where the floor trace starts (over the centre or the nearest spot) | 250 |
| `nogo` | kill volumes and the no-go cells over them (`firefight_nogo.h`) | NULL |
| `contract`, `pick` | the OUTPOST contract; `FF_PICK_CONTRACT` 255 | 9, 10, 20, 21; picks 2..5 |

- **The 19 contract pieces** are files (`tools/assets/outpost_arenas/<map>.bin`, staged as `<map>/arenas.bin`, `firefight_arena_file.h`). A run reads one into a heap block at entry and frees it at exit (`level_firefight_contract_arena` and `_free`). RAM holds none of them between runs. Eight are rooms (barrier off): MESS HALL, LIFEBOAT BAY, SHUTTLE BAY, SECURITY CENTRE, THE GENERATOR, SHUTTLE BAY FLOODED, THE CONTROL DECK, ENGINE ROOM. THE STACKS and INDEX VAULT run past the reach, so their barrier stands on a 27.5 wu circle. The other nine keep the barrier on the old circle.
- **Walk graph** (#410, her report 2026-11-15: on THE CLIFFSIDE the squad ran at the wall under her, not up the ramps; DEPARTURE). The unit route was the BSP cluster / portal graph (`ai_nav_path`), which says "go straight" inside one cluster, so a ramp or a path round a cliff on open ground was invisible. OpenCE walks the sbsp pathfinding surfaces (`ai/path.c` `path_state_traverse`, `build_path_edges_for_surface`; `ai/path_structure_bsp.c`), which the port never exported. Now `arenas.bin` v2 carries each piece's own walk graph after its record (`arena_bake.py piece_nav`: the MULTIPLAYER bot bake `mp_nav_bake.py` flooded inside the piece's circle from its starts, ring and spawns; walk links up ramps, one-way drops, no link through a sealer or onto a no-go cell; at most 400 nodes, the finest step that fits). The squad (`ffa_route_goal` -> `firefight_route`) and the wave units (`firefight_routes_tick`) take its A* route (`firefight_nav.h` over `mp_nav.h`), thinned to the turns, and `ai_chase_steer` (stuck rule, sidestep) walks between waypoints. Graph, A* work arrays and the wave routes live on the heap with the piece and are freed at exit. A version 1 file, or a piece without a graph, keeps the portal route.
- **Rooms at run time.** No barrier: `ff_barrier_trace` returns 1 and no band is drawn. Props and cover posts of a rooms piece stand only within 3 wu (`FF_ROOM_PROP_WU`) of a baked spot (`ff_bsp_near_spot`). Spawns, the hunt and the spawn rotation use the baked spots. A piece with no Warthog ground gets no vehicle spot. ENGINE ROOM's floor trace is the cell's own floor for 86 % of cells; the rest may sit one deck off (accepted, `share_min` 0.85).
- **Sealed doorways** (SEALS, her request 2026-10-27: "add the bolthead sealed doors or the simple energy shield style perimeter the open area waves have to block the door off"; DEPARTURE, no OpenCE counterpart). Every render portal with an area cluster on one side only, upright, at most 5 x 5.5 wu, inside the barrier, is sealed (`arena_bake.py find_seals`). A sealer (`ff_seal_t`, 32 bytes) is the portal's rectangle plus 0.05 wu. It is solid both ways (bodies, bullets, grenades, sight lines, vehicles, the mover), shut for unit routes (`ai_portal_blocked`), and drawn as the barrier's glow within 24 wu of the eye. Counts: MESS HALL 9, LIFEBOAT BAY 8, CRASH SITE 1 (plus a hand-placed dock shield), THE CLIFFSIDE 2, SHUTTLE BAY 4, SECURITY CENTRE 4, THE GENERATOR 4, SHUTTLE BAY FLOODED 4, THE CONTROL DECK 2, ENGINE ROOM 9. The free-play four and the Halo 2 war games have none. A row's `doors` field can use the level's own closed door instead (at most 2 a piece, 650 triangles each); none is asked for today.
- **Falls (INDEX VAULT).** OpenCE kills a fall in `units/bipeds.c biped_falling_damage` (the port's `actor_fall_kills`, unchanged), and in the level script (c20 `fall_killerz` tests `fall_killer1..5`). A FIREFIGHT run has no script, so the bake takes the kill volumes of every small script that damages players in volumes, and `firefight_kill_volumes` kills the player in one (open box, `campaign_contains`). No wall is added. No-go cells (holes: 844 cells in INDEX VAULT, 1039 with the lip) keep bots off the shaft (`ffa_find_cover`, the tactics, `ffa_nogo_walk`, `ff_nogo_steer`, `ff_nogo_blocks`). A body that falls in is dead for good. The PLAYER (her ruling 2026-10-26: "a fatal fall respawns the player dead, to be revived") is put back on his last safe ground and downed there; with none on record, or on a no-go cell, the run ends as a death.
- **Barrier fix** found by the M2 walk test: a body on the barrier could round the crossing root just under 0 and step through (CRASH SITE, 0.12 wu). `ff_barrier_trace` stops it at the wall on contract pieces only. Giving the free-play four the same fix is the lead's call.
- **RAM.** Resident table: 12 free-play rows of 880 bytes = 10,560 bytes. The contract pieces are files (a first design held them in `.rodata`: +17,675 bytes, dropped). The file reader costs about 2.1 KB of code, and a run holds a 5.4 KB heap block. `level.o` text plus rodata grew 6,543 bytes (777,092 to 783,635).

### 3c. Cover posts (69, her playtest item 20: "need more cover points")

`ff_cover_place` (run first in `ff_props_place`) builds 8 short walls. Each wall is 2 or 3 props of one cover kind (section 4), laid along the tangent, with the end props 0.35 wu further out. Walls stand at 0.45-0.75 of the radius. The scatter thins from 100/256 to `FF_SCATTER_SHARE` 80/256 cells to pay for them. Posts take at most 60 % of `FF_PROP_TRIS` (`FF_COVER_TRIS_SHARE`) and the props of a post touch (`FF_COVER_GAP` 0).

| Arena (d40 kinds, 500 seeds) | Props | Of them cover | Most props |
|---|---|---|---|
| PURGATORY | 40.8 | 17.3 | 56 |
| TERMINUS | 28.6 | 16.9 | 39 |

Test: every middle prop of a 3-prop wall hides a body 0.6 wu behind it from the centre (3637 of 3637).

### 3d. OUTPOST arena prop profiles (70, DEPARTURE, FIREFIGHT only)

`src/outpost_props.h`: the six OUTPOST arenas change only the mix of the existing prop path. No new model or asset. A profile sets the scatter share (of 256 cells; FIREFIGHT 80), the cover post count (up to 12; FIREFIGHT 8) and a weight multiple per class (CRATE, WALL, PILLAR, ROCK, NATURE, TECH, read from the model name at load). A host without the profile's classes keeps its own weights. Props per arena over 40 seeds: LANDFALL 22-25, SALT PAN 7-9, KESTREL YARD 54, VARGA RING 36-47, LOW CAIRN 32-39, DEAD LIGHT 31-37. Tests: `tests/outpost_props_test.c`, `tests/test_outpost_props.py`.

## 4. Floor, props and collision

### Floor picture (her playtest, 2026-10-25: "the floor must not be white")
`load_assets_firefight` looks the floor bitmap up by name in the host's bitmaps.pak, uploads it once, and compiles an opaque textured header with no culling (`ff_floor_header`). d40 "levels\d40\bitmaps\lt steel" (128x128), then "d40_terrain". b30 "levels\b30\bitmaps\metal plate floor" (256x256), then "metal flat generic". UV = world x, y / `FF_FLOOR_TILE` 3 wu. The vertex colour is the arena's floor tint (PURGATORY white; TERMINUS slate). VRAM about 43 KB (128x128) or 171 KB (256x256) with mips. Serial: `FIREFIGHT floor: NAME (WxH, fmt), VRAM A KB free before, B KB after`. The picture was chosen unseen: the look is a boot check. No bitmap or no VRAM: the flat colour as before.

### Ammo (her playtest, 2026-10-25: "ammo was really scarce")
`firefight_pickup_amount` (used only in FIREFIGHT). Weapon reserve = the weapon's total maximum (weapons.bin: pistol 12/60/120, AR 60/240/600, shotgun 12/24/60, rocket 2/4/8, needler 20/80/80; batteries 0). Ammo box = half the total maximum: pistol 60, AR 300, shotgun 30, rocket 4, needler 40 (the campaign: AR box 240, weapon 180). The ring has an outer ring of 8 ammo boxes (`FF_RING_OUTER`, 1.6 wu out) for each gun with a magazine; `firefight_rearm_ring` refills it each wave. Drops: `loaded` = full magazine, `reserve` = half the total maximum, battery fresh. Loadout: pistol topped to 12 + 108, assault rifle at 60 + 540. DEPARTURE.

### Props (P70; DEPARTURE, FIREFIGHT only)
Every prop is a real model of the host map, solid, in several kinds. Plan: `<patches>/70_props_plan.md`.
- **Kinds** (`firefight_load_prop_models`; weight = share of a cell's pick; triangles from models.json). d40 (also `ffmaw`): `h_barricade_small` 30 / 216 tris, `h_barricade_small_visor` 14 / 252, `h_barricade_large` 22 / 356, `h_barricade_large_gap` 10 / 372, `h oxy tank` 14 / 335, `h computer bank` 10 / 124, `h computer bank burnt` 6 / 124, `h gun rack` 8 / 198, `c_field_generator` 4 / 1004 (heavy). b30: `c_storage` 22 / 208, `tree_leafy_fallentrunk_short` 12 / 96, `fallentrunk` 8 / 104, `tree_leafy_stump` 10 / 104, `stump_crouch` 10 / 120, `boulder` 14 / 31, `boulder_crouch` 10 / 84, `boulder_doublewide` 8 / 98, `c_uplink` 4 / 993 (heavy), `c_field_generator` 3 / 1004 (heavy).
- A model that is not in the pak, has no collision tag in `campaign/objcoll.pak` (`objcoll_find_model`), or is bigger than 3.2 wu is left out with a serial line `FIREFIGHT prop: ...`. Up to 16 kinds (`FF_KINDS_MAX`).
- **Wrecks removed** (her 2nd playtest, item 9: "can walk through the flipped over warthogs ... Dont use those as cover. Too many polygons"). No vehicle model is a prop.
- **Cover flag.** `ff_kind_is_cover`: at most 380 triangles (`FF_COVER_TRIS`), 0.5 to 1.3 wu high, not heavy, not a vehicle. Barricades, crates, stumps and small boulders qualify.
- **Placement.** The cell hash picks a kind by weight (about 39 % of cells) and a free yaw. Props are placed once at load, row by row. A prop that overlaps an earlier one, or a third heavy one (`FF_HEAVY_MAX` 2), is dropped. None stands within `FF_CLEAR_R` 3 wu of the start, 1 wu of a ring item, or with its footprint past the barrier less a metre. Measured over 300 seeds at the P70 placement (figures as recorded then; the cover-post counts are in 3c): PURGATORY 31 props on average (most 41), TERMINUS 17 (most 25).
- **All props live** (b2, her report 2026-10-26 on v0.3.8 build 2: "props pop in"). The live set (nearest first, inside 3000 triangles and 28 placements, re-chosen every 1 wu of camera travel) is gone. Every placed prop is drawn and solid for the whole run. The cost is held at placement: the arena's drawn triangles (`ff_kind_t.tris`, measured at load by `ff_drawn_shape`) stay under `FF_PROP_TRIS` 4500. Cover posts take at most 60 %, then scatter props go, the one with the highest thinning hash first. `FF_PROPS_ALL` 128 placement slots per run. Measured with real kinds over 300 seeds (`tests/firefight_props_live_test.c`): b30 PURGATORY 30.8 props on average (most 42), c40 PURGATORY 37.3 (most 49), never over 4500 drawn triangles. Worst before: 8,570 (b30 PURGATORY), 14,674 (b30 KESTREL YARD), 11,056 (c40 KESTREL YARD).
- **Pop-in, second pass** (her report 2026-10-27 on b4: "the canisters and props and everything still POP IN"). The ring's pickups were cut hard at `MODEL_FAR` (40 wu) and dropped when the object share ran out. Now `level.c object_reach_rule` gives them `FF_PROP_REACH` 200 like the props, and a placement is dropped only when the list is truly full. OPEN: not reproducible without a boot. VERBOSE PROPS `none` counts prop drops only.
- **Body gap** (b2: "stuck in props"). No two props are closer than `FF_PROP_GAP` 0.5 wu (2 x `FF_BODY_R` 0.2 + 0.1). A footprint's corner stays that far from the barrier. The props of one cover post touch.
- **Collision.** A body (radius 0.1 wu or more: player, actors, grenades, vehicles, camera) meets the prop's octagon turned by its yaw (`ff_kind_shape`, `ff_oct_sweep`, `ff_prop_trace`). The octagon is measured from the drawn mesh's extent (45-degree steps) and grown by the body radius only; its corners stand at most 8 % of the grown radius out. Heights come from the prop's own floor (`ff_prop_t.fz`). A body that touches a face and moves into it is stopped. A ray (a bullet, a sight line, radius under 0.1) meets the OpenCE collision tag of the model (`objcoll_trace`, `physics/collision_models.c`), so the barricade's gap lets a bullet through. The tags are instances of `objcoll.c` added once at load (`firefight_props_collide`) at the same transform as the drawn model.
- **Why the octagon and not the tags for bodies.** DEPARTURE: OpenCE's body mover (`collision_move_pill`, `physics/collisions.c`, with the tag's features) is not available in a BSP-less arena. The fallback mover (`coll_slide_height`) creeps through a tag it has stopped a hair inside of: 40 of 792 head-on walks (5 %; big barricades, stumps and boulders 10 %) went into the prop with tags, none with boxes (`tests/firefight_props_collide_test.c`, real `objcoll.pak` of d40 and b30). With a BSP arena, the OpenCE mover reads the tags exactly (section 3a).
- **Unstick** (b2 rewrite; her reports: "stuck between props" (b2, 2026-10-26) and "stuck in a prop" (2nd playtest, addendum 3 D)). `ff_unstick` looks at every live prop that holds the body (`ff_prop_holds`) and takes the shortest of a fixed set of ways out (face normals both ways, 16 compass directions) to a point no prop holds and that stays inside the barrier. The length drops each tick, so the body never turns back. Tests: 1,542 bodies inside two overlapping props, every one out in at most 6 ticks (`tests/firefight_props_live_test.c`); a prop that appears under a body frees it in at most 7 ticks (4 shapes, 3 yaws, 81 spots each). OpenCE's put-out is `units/bipeds.c biped_fix_position` (a fixed offset table) used by `game/players.c` 2074-2124. On a BSP arena `firefight_unstick` is skipped while the OpenCE mover runs (`amove_on()`). VERBOSE: PROPS row `unstick N`; 10 ticks in a row print `FF UNSTICK player N ticks at (...)`.
- **Cost.** Disc: `objcoll.pak` 18,896 B and `objfeat.pak` 16,660 B in `ffmaw`. RAM: the pak (19 / 37 KB) and about 30 instances of 100 B. VRAM: one set of textures per kind.
- **Boot checks.** Walk into every kind from every side; jump onto a barricade; shoot through the gap barricade; watch for a prop appearing or vanishing near you; VERBOSE PROPS.

## 5. Waves, director, roster and loot (piece B)

- **Director** (`ff_dir_step`, a pure state machine, `firefight_waves.h`). 30 s (`FF_PRE_WAVE_S`) before wave 1. Wave w makes 2 + 2w units. A burst every max(1.0, 4.25 - 0.3w) s; two a burst from wave 6. At most 12 alive (`FF_LIVE_CAP`); the cap holds the queue, nothing is lost. A wave ends when all its units are made and dead (`FF_CLEAR_LIVE` 0), or 150 s after it began (a safety cap; unmade units carry into the next wave). 12 s of rest after a cleared wave, with the ring resupplied (`firefight_wave_end`). Spawn spots lie on a 14 wu circle at least 10 wu from the player, facing him.
- **Damage scale** for the player's damage taken, waves 1 to 9: 0.40, 0.50, 0.60, 0.70, 0.80, 0.85, 0.90, 0.95, then 1.0 (`gameplay_set_player_damage_scale`).
- **Waves 1-2**: units are not told where the player is; they find him by sight. After wave 10 and the rest dead: VICTORY. ENDLESS goes on from wave 11 and repeats the last roster.
- **Roster** (`ff_roster_flood`, `ff_roster_covenant`, by tag name, weakest to strongest). `firefight_resolve` keeps an entry only when the host's tag index and models.pak have it. Counts: d40 gives the Flood 17 units and the Covenant 5. b30 gives the Covenant 8 and no Flood. c40 gives the Flood 17 of 17 and the Covenant 9 of 13. A Hunter is heavy: two alive at most.
- **Mix** (`firefight_mix.h`, 77_ff_wavemix). Each wave is composed from kind tiers (cost, first wave, cap, heavy) and weapon tiers, within a threat budget of 8 + 6w. A too-strong variant weapon is replaced with one the kind's graph and the host have (`ff_mix_apply_weapons`). The director's roster pick (newest weighted) is only the fallback.
- **Units are campaign rows.** The in-memory package has 64 unit rows. A spawn retargets the oldest dead row (`campaign_synth_unit`), and `populate_actors` makes the actor, so the campaign's own fight, death, ping, body and drop code runs. A carrier and an infection form add 24 runtime rows (`campaign_dynamic_enable`). No `ai.bin`: units do what `gameplay.c` does.
- **Drops.** Enemy drops are procedural pickups (the variant's weapon, a share of its magazine). At most 8 lie (`FF_DROPS_MAX`); taken ones are forgotten (`firefight_drops_trim`). The ring's taken items are restored at each wave start (`firefight_rearm_ring`), which is the health, ammo and grenade resupply.
- **Score** (`ff_wave_kill`, `ff_wave_close`, `ff_wave_score`; the user's formula). Wave score = wave x kills + health at the end (0..100, the mean of health and shield percent) x style x 0.14. The run is the sum. Style per kill: headshot 3, melee 2, grenade 2 (HYPOTHESIS: the grenade explosion of the player that is not a rocket), airborne 2, a weapon taken from an enemy +1, multikill +1 for each kill after the first within 3 s, no damage in the wave +10 (`hit_serial`). Roadkill 4 is in the table but cannot score (no vehicle here). Test: her example scores 176.
- **FIGHT page** (`PAGE_FIREFIGHT`). FIGHT picks FLOOD or COVENANT (and QUARANTINE in the code; Unclear 6). START is launch 9 with the side.

### Difficulty (88, M1 of OUTPOST_MISSIONS, 2026-10-25; DEPARTURE)
The page row DIFFICULTY sits after ARENA (`MENU_FF_ROW_DIFF` 2). EASY, NORMAL, HEROIC, LEGENDARY; default NORMAL. Kept in the HALOFIRE flags, bits 4-6. One table of seven steps (`ffd_steps`, `firefight_difficulty.h`). Step 3 is exactly today's tuning (her answer: "NORMAL is exactly today's tuning"). Free play: step = 3 + offset (EASY -1, NORMAL 0, HEROIC +1, LEGENDARY +2), so 2..5. A contract run plays step 3 and records NORMAL until M3 gives it `ff_step_of(stars, level)`, so the row cannot move a contract's supply, earnings or clear before the MISSIONS page explains it.
- A step moves: units a wave (`ff_wave_units_at`), the composer's plan (`ffm_compose_at`), the threat budget, the burst gap (`ff_wave_interval_at`), the damage share (`ff_wave_damage_scale_at`: in [0.25, 1.0]; HEROIC and LEGENDARY add nothing from wave 9), the director's reach, the live cap (`ff_dir_live_cap`), the enemies' body and shield (`firefight_difficulty_shape`, paid on the first tick a unit is resident), and the score (`ff_step_score`). Known difference: a unit made again from its row after a suspension has the variant's health.
- The armour tier, the base and affinity never change the step. MAYHEM's 12 extra units are not scaled.
- Tests: `tests/firefight_mix_test.c` (step 3's plans byte for byte; HEROIC's wave 5 can bring stealth elites). `tests/firefight_waves_test.c` (waves -2..30 bit for bit).

### The FIGHT run's test numbers (`tests/firefight_waves_test.c`)
A perfect run's timeline reaches victory at about 258 s. A standing player's waves last about 40 s. The 12 cap holds.

## 6. Chief bots (allies)

OpenCE has no Firefight, no downed state and no bots. Source: `src/firefight_allies.h`, `firefight_allies_drive.h`, `firefight_revive.h`, hooks `firefight_allies_frame` and `firefight_tick` in level.c. Bots are original characters (docs/archive/firefight/FIREFIGHT_BOTS.md).

- **PLAYERS** (HALOFIRE flags, default 2 = you and REEF): 1 alone; 2 adds REEF (Blue); 3 adds KILN (Red); 4 adds QUILL (White). A host that cannot stand a bot in runs with fewer, and says so on the serial line.
- **A bot** is a marine-class actor from the last three package rows (faction human, so sight, aim, weapon, health and death are the campaign's). It is not drawn as that actor: `firefight_bot_bodies` places the `player_body` model (the Chief, lean graph) at the actor, idle or moving. Bots are not enemies: not in the live count, the director, the kill ledger or the drops.
- **Follow, shoot, revive** (`ffa_frame`). A bot walks to the player when farther than its order's distance (loose 8, normal 6, tight 3, far 14 wu, from 83's chat orders). Otherwise it stands and shoots (GP_AI_HOLD). It goes to a downed player when no enemy is within 4 wu of the body, and crouches in the circle (GP_DCROUCH_HELD). No friendly fire either way.
- **Tactics** (`ffa_bot_tactics`, 2026-10-25; DEPARTURE; the movement borrows the campaign actor's timers: `ai/action_fight.c:84-93` firing position, `:198-260` combat position; `ai/action_flee.c:124,154` for the hurt flee; the numbers are HYPOTHESES). With an enemy within 30 wu and the bot within its leash (follow distance + 12 wu; COVER +4; PUSH +30): it walks to 10 wu from the nearest enemy (backs off inside 4 wu), then sidesteps 2.5 wu and crouches 1.5-3.5 s, shooting all the while. Below 40 % health + shield with an enemy within 20 wu it falls back 2 wu behind the player and shoots crouched until 65 %.
- **Cover and routes** (B3, `ffa_find_cover`, `ffa_route_goal`; DEPARTURE; leaving cover follows `ai/action_uncover.c`, timings HYPOTHESES). The COVER stance walks to a spot 3 or 5 wu away, in its leash and walkable, that the nearest enemy cannot see (at most 32 traces). It crouches there 1.5-3.5 s, steps back and shoots. Routes come from `ffa_route_fn` (waypoints through portals, set by the arena piece).
- **Packs** (B4, DEPARTURE; OpenCE actors take no packs). A bot below 75 % (health + shield) with no enemy within 15 wu walks to the nearest health pack (if its health is short) or shield pack (if its shield is) within 12 wu, and takes what it needs at 0.7 wu (`gameplay_actor_take_pickup`). Ammo and weapons are not taken by bots.
- **Downed.** When the player dies with a bot alive, the run goes on for 30 s (the dead camera and body are the downed look; the waves keep coming; the countdown shows). A friend inside the 1.4 wu circle and crouched for 5 s revives: half health, half shield, 2 s invulnerable. Progress falls back over 10 s with nobody there. The countdown pauses while a friend is crouched in the ring (her playtest 2). The 30 s running out, or nobody standing, ends the run as a death. A bot that dies is downed the same way; the player revives it by crouching in the circle. The circle is `ffv_build` (an orange-white pulsing ring, flat additive triangles, no texture). Sound: `sound\sfx\ui\shield_charge` (hud_unit.c:454-489, hud_sounds.c:55), once louder when done.
- **Alternate body** (2026-10-25). With SETTINGS > MASTER CHIEF on, the cyborg row is replaced for the whole map. A bot wearing the Chief's own body (KILN) therefore got no colour copy. `ff_bodies_load` now gives such a bot the map's own Halo 1 cyborg row as its own model. The bots say "Spartan" where a line says "Chief" until a TAG exists (`ffc_t.spartan`).
- **Colours** (2026-10-25). REEF Blue, KILN Red, QUILL White. The armour base map is baked once more per colour from the untinted map (`convert_bitmaps.py apply_tint`, `CHIEF_BOT_COLOURS`), as copies at data indices 0xC0 + 45..47, on the maps FIREFIGHT hosts (b30, d40, ffmaw, d20). `cc_colour_prepare` gives a bot its copy row (`FF_BOT_CC_ROW0` 45). The copies obey the VRAM guard. NEEDS a rebuild of bitmaps.pak and models.pak for b30 and d40 (`convert_bitmaps.py`, `convert_models.py`, then the stage). Until then the bots are olive.
- **Detail** (her rules 2026-10-25). A Chief bot is always Halo's low near mesh at any OBJECT DETAIL (`model_tier_rider`). The far mesh is allowed for a bot, and for an enemy, only past `MODEL_TIER_FAR_MIN_WU` 12.2 wu. Every bot is held near inside that minimum (`near_guard` in `draw_models`).
- **Weapons in hand** (2026-10-26, fixed in 6a864ce). Bots, marines and enemies draw their weapon through the campaign's card or mesh path (`draw_held_cards`); the untextured streak is the far fallback only. A body without a `right hand` marker borrows the Chief rig's (`model_hand_lazy`; DEPARTURE for the port, OpenCE `units.c unit_ready_desired_weapon`). Boot check: VERBOSE HELD row.
- **Not done.** No crouch or death pose for bots. Vehicles: section 3a and Unclear 7.
- **Boot checks.** A Blue Chief appears 2 wu from the player and follows; it shoots; die with it alive and see DOWN 30, the circle, REEF walking in, crouching, reviving; a downed REEF and the CROUCH BY REEF prompt; the 30 s end; PLAYERS 1 (`FIREFIGHT_BOTS` 0) as before; with 3 or 4 players KILN is red and QUILL white.

## 7. Player: third person, pose and START

### Third person (TP2a, 2026-10-25; DEPARTURE)
Her playtest 2 (item 77_tp_camera): "extreme camera lag". The code is `src/firefight_tp.h` (spring, convergence, turn machine, move slot; `tests/firefight_tp_test.c`). The `level.c` gate is `ff_tp_active` (`FIREFIGHT_THIRD_PERSON` 1, level.c:942; campaign and first person are unchanged).
- **Camera** (`FF_TP_*`, one block in `firefight_tp.h`). Explore: 0.55 wu behind the eye, 0.20 right, 0.10 up (code comment: "close over the shoulder, as Mass Effect 2"). Aim (a zoom level on, ZOOM action): 0.35 back, 0.17 right, 0.06 up. Zoomed, the camera sits on the weapon's firing socket, 0.10 behind. Blend 0.15 s between modes and between shoulders.
- **Pivot.** Only the pivot (the eye) trails: a critically damped spring of 0.20 s (`FF_TP_LAG`), at most 0.45 wu (`FF_TP_LAG_MAX`). The shoulder offset is rigid in the aim frame, so a turn moves the view at once. The yaw and pitch never lag.
- **Sphere** 0.10 wu (`FF_TP_RADIUS`) pulls the camera in at once. The shoulder swaps when its side is blocked within half the offset (`FF_TP_SWAP_BLOCK`).
- **Aim.** `ff_tp_aim` traces the camera ray (world plus `gameplay_ray_actors`) to a point P and fires from the eye toward it (`fftp_converge`). A shot that bends more than 25 degrees (`FF_TP_BEND_COS`) from the eye ray fires along the eye's forward. `aim_find_c` runs on the camera ray (the red reticle). Shots, melee and grenades use the converged direction. First person and the campaign keep the eye ray.
- **Body** (`firefight_player_body`, gated by `ff_tp_active`, no frame of lag). Weapon class stance clips; directional moves by the stick; turn left or right on a standing turn faster than 1.2 rad/s (falls back to the walk clip); one-shot melee (`stand <class> <label> melee`, cosmetic, OpenCE `bipeds.c:4366`); throw (`stand rifle throw-grenade`). The grenade leaves at the one throw, at T + 7 (OpenCE `units.c:10366-10371`, `src/grenade_throw.h`); the old own T + 8 timer is gone. The campaign and first person follow the same key frame since 77_grenade_keyframe. Muzzle flash and tracer start 0.30 below and 0.16 right of the eye.
- **Data** (TP2b). `tools/assets/convert_anims.py firefight_body_extra` bakes the Chief's clips the lean graph leaves out (melee for the map's weapon labels; stand turns) into `assets_build/<map>/ffbody.bin` ('DCFB' | antr | DCN2) for d40, b30 and ffmaw (`FIREFIGHT_BODY_MAPS`). `level.c ff_body_merge` appends it at load (`anim.c anim_set_append`; `tests/anim_append_test.c`). The campaign never reads it. Sizes: ffbody.bin 92.7 KB on d40 and ffmaw, 89.3 KB on b30. Rebuild: `convert_anims.py --map d40` and `--map b30`, then restage d40, b30 and disc 1's ffmaw.
- **Why the old body failed.** It never read the crouch. A move needed the eye to move 0.02 wu in a tick and the stick past a 0.2 dead zone (a slow strafe is neither). It never read the air.

### Pose (03, 2026-10-25; `fftp_pose`; her first playtest)
OpenCE: `bipeds.c biped_update_turning / moving / airborne / landing` (:4329-4346) each set `state_desired` in that order, so an airborne body is airborne whatever the throttle, and a landing beats both. `biped_update_moving` (:3601-3634) picks the move state from the throttle alone: no walk clip and no speed switch, so a gentle push plays the same clip as a hard one. `units.c unit_animation_set_state` (:10225-10620) takes the clip from the base seat (crouch or stand) and the weapon class slot. A jump is `biped_jump`; a landing is `biped_start_landing` (`:893`).
- Pose rules: crouch seat while `gameplay.player.crouched`. The stick alone moves (dead zone 0.05). A standing turn steps. Airborne after 4 ticks off the floor (a ramp edge is not a jump) shows the class's airborne clip; no clip means the idle, never the run. A landing (`footstep_player_landing`, from footstep.c's OpenCE landing) plays the land clip as a one-shot from the touchdown. A melee or throw still replaces the pose to its end.
- Clips baked (ffbody): stand idle, move x4, airborne per class; crouch idle; stand turns; crouch move x4 of rifle and pistol (+30.6 KB, 8 clips); landings of rifle and pistol, stand and crouch (+30.7 KB, 6 clips; `FFBODY_LAND_CLASSES`).
- Stand-ins (not baked): crouch moves of the missile class and the unarmed column (the crouch idle holds the low pose); crouch turns (the stand turn); landings of missile and unarmed; crouch airborne (the stand's); aim-move (no aim pose in third person).
- Chief bots keep their own selection (`firefight_bot_bodies`).

### START overlay (77, 2026-10-25)
START no longer runs `resident_pause` in FIREFIGHT. `firefight_overlay_start` toggles `ff_overlay` (`src/firefight_overlay.h`). OpenCE's solo pause stops the game (`ui_widget.c:3856-3869`, `game_time.c:393-398`). Its multiplayer pause pauses nothing (`ui_widget.c:3805-3806`, `8268-8293`), and the menu's player gets zeroed input (`player_control.c:611-626`, `655-659`). FIREFIGHT follows the multiplayer rule: the user said replication later can never stop the other players.
- While open: `memset(&co, 0, ...)` after `controls_eval`; `firefight_tick` gets no A or B; everything else runs (no `pause_active`, no silenced sound, no settings save). SETTINGS applies the pause menu's pages, then `video_apply_options`, `shadow_proxy_sync`, `dialogue_set_volumes`; the dirty flag is saved by main.c on the main menu. QUIT RUN is `paused = 6`, recorded as the old QUIT.
- Hooks for the tabs: `ff_overlay_allies`, `ff_overlay_chat`, `ff_overlay_report`; NULL or 0 until those land. Test: `tests/firefight_overlay_test.c`.
- **Boot checks.** START mid-wave; enemies keep coming and hitting you; the music and HUD clock go on; no stall opening or closing; SETTINGS changes apply and save only on the main menu; QUIT RUN records the run.

## 8. Menu, run record and frame rate

### Page rows
FIGHT, ARENA, DIFFICULTY, FRAME RATE, PLAYERS, START, HIGH SCORES, and CODEX (`MENU_FF_ROWS` 8 in a non-release build; 7 in the release build, see Unclear 4). `MENU_FF_ARENAS` 16 = `FF_PICKS` (see Unclear 3). The arena list shows PURGATORY and TERMINUS on every host, then the host's real-level arenas and the OUTPOST flat arenas whose BSP or data is on the disc (`level_firefight_arenas`, one bit each per side).

### Death and the run's end
A death with no bot alive ends the run: GAME OVER for 2.5 s, then the carnage report. A death with a bot alive goes to the downed state (section 6). VICTORY (wave 10 clear with the rest dead) then B (FINISH) records the run and shows the report. A or B (Enter, Esc) after half a second leaves the run and returns to the FIREFIGHT page. A death no longer starts a fresh run by itself (the campaign's death clock is skipped: `if(!firefight_mode && death_timer_expired(...))`).

### Run record (piece C; `src/firefight_record.h`, `src/firefight_vmu.c`; `tests/firefight_record_test.c`)
- **Table.** The best 16 runs by score (`FFR_MAX`; `ffr_insert`: a tie ranks below the older run; wave 0 is never kept; the worst falls off). An entry is 30 bytes: score u32, wave, side, won, endless, seconds u16, kills u16, shots per weapon kind u16 x 8, humans u8, bots u8. The favourite weapon is the kind with the most shots (`ffr_favourite`, a tie goes to the later kind). Score is the wave-sum formula of section 5. Names and the seed are not recorded (no keyboard: the list is by rank).
- **File HALOFIRE.** "FFR2", count, flags, pad, crc32 of the entries, then the entries. 12 + 16 x 30 = 492 bytes, little endian field by field, wrapped in a `vmu_pkg` like HALOCFG (`vmufs_write`). With the 128-byte package header: 620 bytes, two blocks on the card, always. A wrong magic, size or checksum reads as an empty table; the next write replaces it (FFR1 files, the old ten-run format, read as empty; nothing had shipped). No card: the table lives in RAM for the session and the page says so. HALOCFG (v38) and HALOSAV are untouched.
- **When a run is recorded** (`firefight_record_run`): at death, at B on the victory screen, or when the pause menu quits in a wave (the wave in progress counts with the health he has). main.c compares the table before and after `level_firefight` and writes the file when it changed. The table is loaded at start (`menu.ff_table`).
- **Difficulty in the record** (M1, 2026-10-25, no version step). Entry byte 6: bit 0 won, bits 1-7 the contract (0 = free play). Byte 7: bit 0 endless, bits 1-3 step + 1, bits 4-6 level + 1 (`ffr_entry_step`, `ffr_entry_level`). A NORMAL free-play row is byte for byte an old row. The FILE flags byte keeps the page's DIFFICULTY in bits 4-6 as level + 1, beside FRAME RATE (bit 0, `FFR_FLAG_FPS30`) and PLAYERS (bits 1-3). The list shows the first letter (E N H L). KNOWN downgrade gap: an older build (which reads bytes 6 and 7 whole) shows every other new row as endless, and a contract row as won.

### FRAME RATE 30 / 60 (77, 2026-10-25; DEPARTURE)
OpenCE ticks at 30 (`TICKS_PER_SECOND`, `main.c:2078`) and throttles to a vblank interval of 2 (`main.c:2550-2556`, wait `main.c:2790-2825`). It has no 60 mode.
- **60** (default, and when there is no HALOFIRE file or it is bad): `video_firefight_profile` (menu.c, pure) gives the saved set, `video_apply_preset(PERFORMANCE)`, and `frame_rate` UNCAPPED (`frame_pace_interval` 1: a present every vblank). Widescreen, HUD margin and AGE stay as saved.
- **30**: the saved set as is.
- **In memory only.** `pause_menu` is main.c's menu. The pause VIDEO page edits `pause_menu->video`; resume applies it and saves when dirty. `level_firefight` packs HALOCFG's bytes (`settings_pack`), puts the profile in `pause_menu->video` (`ff_profile_held`: resume skips `settings_save`), runs, puts the saved set back, and packs again. A change to music, controls or debug info made in the pause menu sets dirty, and main.c saves it on the main menu with the saved video. Test: `tests/firefight_fps_test.c`.
- **Remembered** in HALOFIRE byte 5 (`FFR_FLAG_FPS30` set = 30). main.c writes the file when the table or that byte changed.
- **Time.** Game logic and AI step in fixed 30 Hz ticks (`gameplay_update`, `GP_MAX_STEPS`). At 60, one frame in two has no tick (actors and physics stay 30 Hz, no interpolation). Camera, aim, view model, particles and HUD follow the frame. The director's clocks and the HUD clock are real seconds.
- **AUTO pacing at 60** (2026-10-27, her request: "a slog when it goes between 30-60"; DEPARTURE on top of the 60 mode; `src/frame_pace.c frame_pace_auto_step`; PERF_NOTES.md). Three frames in a 30-frame window longer than one vblank lock the run to 30. It returns to 60 after 60 frames in a row (2 s) with work under 12 ms, and a drop within 120 frames of a return doubles that hold (cap 16 s). Wired only in FIREFIGHT at 60 (`level.c render_world`). Serial: `FRAME PACE 60 -> 30 lock`, and `30 -> 60`.
- **Cost** (estimate; nothing measured on the console). 16.7 ms a frame. Expected: waves 1-3 (6 alive or fewer) near 60; waves 4-9 (12 alive) 30-60; wave 10 MAYHEM (16 alive) 30 or under. The DEBUG INFO line reads `FF 60  58 fps  17.2 ms  busy 15.1  worst 41  alive 9/12  tris 8123`.
- **Boot checks.** The row (60 first; LEFT and RIGHT); a 60 run looks like Performance (no AA, 50 % draw); the debug line per wave (1, 5, 10 on both arenas); pause VIDEO changes during a run then QUIT: the main menu VIDEO pages show the saved set, also after a power cycle; the choice survives a power cycle (HALOFIRE); a MAYHEM wave locks and holds, not flipping every second.
- **Known limit.** QUALITY XTREME at 320x240 in the pause menu during a 60 run asks for the save-and-quit as in the campaign; `menu_save_failed` then restores `video_before`.

## 9. Host map per disc

One host's tables are all there is: its models.pak, weapons.bin, tag index and sky. Census of built paks (first-person guns): d40 has pistol, assault rifle, plasma pistol, plasma rifle, needler, shotgun, rocket launcher, and no sniper. b30 has pistol, assault rifle, plasma pistol, plasma rifle, needler, rocket launcher, and no shotgun or sniper. c40 and d20 have all eight.

- **Default.** Disc 2 hosts on c40 (Two Betrayals' sky and music, Flood and Covenant; the lead's pick 2026-10-25; d40 is the next entry). Disc 1 hosts Covenant on b30 and Flood on `ffmaw`.
- **The table** (`level.c ff_hosts[]`, per side, the first host the disc has wins): FLOOD c40, d40, c40 (folder ffc40), d40 (folder ffmaw). COVENANT c40, d40, b30, d40 (ffmaw). QUARANTINE c40, d40, c40 (ffc40), d40 (ffmaw). See Unclear 6.
- **The Maw on disc 1** (77, 2026-10-25). `ffmaw` is a FIREFIGHT-only copy of d40's runtime files (`build_map.py` `FIREFIGHT_HOST_FILES` / `stage_firefight_host`; `stage_discs.py` for disc 1). It holds tags (sbsp stripped), models, bitmaps, weapons, anims, impostors, shadow proxies, HUD sprites, shields, sfx, the dialogue index and the arena songs. It never holds bsp/, campaign/, the vehicle files, the dialogue or cutscene streams. About 41 MB, 51 MB with the arena songs. It is not a map id, so the CAMPAIGN list, the disc prompt and DREAMCAST MAGIC never see it. `map_select_folder` (map.c) points `map_root()` at `/cd/ffmaw`; `level_set_map(entry_map)` restores the menu's map on the way out.
- **Gallery.** The Flood models of DREAMCAST MAGIC are still disc 2 only.
- **Other hosts.** A weapon the host lacks is not offered. A sniper for b30 or d40 would be a cross-map import of its tags from c40 or d20 (sniper 243 KB, shotgun 181 KB, plus projectile tables, sounds and hands graph), a tool of the `build_gallery.py` kind. `make EXTRA_CFLAGS=-DFIREFIGHT_ALL_WEAPONS=1` hosts disc 2 on d20 instead (all eight weapons, Keyes' sky).

## 10. Presentation and cost

### Bullets (53, 2026-10-25; DEPARTURE, FIREFIGHT and OUTPOST only)
Her playtest: "make bullet sizes bigger so they are easier to see". On the Dreamcast's 640x480 picture a plasma bolt (0.028 wu wide) or a needle is one or two pixels, and an actor's plain bullet was not drawn at all (render class 0). All numbers are in `src/ff_bullets.h`.
- Every flying streak (plasma bolts, rockets, needles, the Scorpion shell, the Wraith mortar) is 2.5 times wider and 2 times longer (a tank shell's tail 1.8 wu), with a thin white core (0.35 of the width, additive) and a minimum half width of 2.2 pixels (campaign 0.6).
- An actor's plain bullet is drawn: orange-red when the shooter is hostile, yellow when a friend's.
- Every hitscan shot draws a tracer (player, bots, vehicle guns): 2.4 wu long (campaign 1.2), 0.035 wu wide (campaign 0.012), 0.12 s (0.07). Enemy vehicle tracers are orange-red; the player's and allies' yellow.
- Vertex budget: the core is drawn only while more than 400 vertices are left (`FFB_CORE_VERTS`). The tracer pool (24) and projectile pool (64) cap the streaks at (24 + 64) x 2 quads = 704 vertices of the 30000 list.
- Not changed: muzzle flash, impact effects, sounds, hit points and speed, the campaign.
- Boot checks: pistol and shotgun tracers; plasma pistol (a fat blue-green bolt with a white core); rocket launcher; enemy lines at 20 wu; a wave 10 frame with 16 shooters keeps its rate.

### Pickups on the ground (53, 2026-10-25; supersedes the earlier pickup and beacon sections for what is drawn on the ground)
Her boot feedback: real models and cards on the floor, a colour under each, and the floating icons and names kept but only close up.
- **Models are the campaign's.** Ring items (static kind 3 and 4 placements) and drops are drawn by the campaign's own loops (`draw_models`, `draw_held_cards`' dropped-weapon loop). Held weapons use the same path (section 6).
- **Floor glow** (`draw_floor_glow`, `src/ff_beacon.h` FFL_FLOOR_*): one flat square 0.72 wu wide, 0.02 wu above the floor, under every pickup, in its kind's colour (health green, shield blue, grenades orange, weapons white, ammo yellow), level 0.6. 4 vertices a glow, at most 32 a frame, drawn only while more than 300 vertices are left.
- **Light shafts stay up** (her ruling: "leave the spires up"). Shaft, pulsing base glow and rising spark: 12 vertices a beacon, at most `FFL_MAX` 12 (144 vertices). Worst case with the glows: 144 + 128 = 272 vertices.
- **Icons and names.** `FFP_FLOATING_TAGS` 1 (`src/ff_pickup_tags.h`; 0 hides them). When the player's feet are within `FFP_ICON_REACH` 3.0 wu (about 9 m) of a pickup, the icon and the name fade in over the last half wu (full at 2.5, gone at 3.0). The tag sits just above the real item's model (`ffp_item_top`, clamped 0.08 to 1.2 wu, plus 16 px), so the name never sits on the model. At most 8 tags; normally 1 to 3 (under 300 vertices).
- **Icons** (earlier version, still the shapes): a plate 28 x 20 px with a border in the item's colour and a shape on a 24 x 16 grid: red cross (health), shield (overshield), grenade, bullets, long round, shells, rocket, battery, needle crystals; a weapon shows its silhouette. Names are one or two capitals words (HEALTH, OVERSHIELD, FRAG GRENADES, ASSAULT RIFLE, PISTOL AMMO ...). The pause overlay's ITEMS tab draws every icon with the legend: `GREEN HEALTH  BLUE SHIELD  ORANGE GRENADES  WHITE WEAPONS  YELLOW AMMO`.
- **Flecks.** The small yellow flecks are bullet impact sparks (`fx.c fx_impact_ex`, OpenCE's "sparks impact"). In a run they are 60 % of the size and redder (1.0 / 0.55 / 0.22; `fx_set_spark_scale(FFP_SPARK_SCALE)`).
- **Assets** (checked on each host's data, 2026-10-25). Every item the ring and drops use has its model in the host's pak. c40: all 8 weapons. d40 (and ffmaw): 7 weapons, no sniper and no pistol ammo. b30: 6 weapons, no sniper, no shotgun, no plasma grenade. A type a host lacks is not offered. A dropped weapon whose model is missing draws as a flat default sprite (`ff_draw_missing_sprites`).

### Loot and held weapons as sprites (53, 2026-10-25; DEPARTURE, FIREFIGHT and OUTPOST only)
Her playtest 2, item 12: "all the weapon and ammo drops etc should be sprites, including being wielded by players/bots/enemies; too heavy littered all over the place". The ring's full meshes were heavy, and held weapon atlases took a few hundred KB of VRAM each.
- Every loose pickup is one flat untextured streak (its model's length and height, 1.35 x so a 30 cm box is found), coloured by kind: human guns dark steel, plasma blue, needler pink, ammo olive, frag green, plasma grenade blue, health white with a red band. Eight vertices. The list is the ring's untaken records (within 3 wu they become real pickups) and the drops (`ff_loot_collect`).
- A weapon in a hand is the same streak from the grip along the weapon's forward axis, 60 wu reach. Held weapon atlases are not made resident in FIREFIGHT (`load_cards`, `ff_held_weapon_model`); the VRAM goes to the world.
- The campaign's `capture_held`, `draw_held_cards`, `draw_weapon_mesh` and their tests are unchanged.
- Boot checks: the ring's items read as small flat shapes in their colours; a marine, grunt and bot each hold a visible gun; a dead enemy's weapon lies as a streak; the VERBOSE vertex count at wave 10 is lower than build 513's.

### Sound budget (53, 2026-10-25; DEPARTURE, FIREFIGHT only)
A FIREFIGHT run preloads every weapon, projectile, material, grenade, melee, HUD and footstep sound of its host. AICA holds 1,769,472 bytes of them (1856 KB pool, 64 KB margin, 64 KB for the music streams). The real preload on each host's data overflows by 592 KB on c40, 418 KB on d40 and 183 KB on b30.
- `sfx_preload_n(tag, n)` (`src/sfx.c`) keeps the first n playable permutations of a tag. FIREFIGHT keeps 2 (`FF_RESPONSE_PERMS`) of each material response sound. Every other sound keeps all of its permutations.
- Result (KB): c40 responses 667,873 to 293,672 bytes; melee hits 32 to 152 KB (all); HUD sounds 0 to 121 KB (all). d40: responses 667,873 to 293,672; melee 147 to 152 KB; HUD 69 to 121 KB. b30: responses 614,913 to 289,224; HUD 121 KB. Free AICA after the engine loops: c40 95 KB, d40 296 KB, b30 113 KB.
- Vehicle engine loops (25 KB on c40 and b30, 10.6 KB on d40) are loaded first.
- Cap 3 would leave c40 only 10 KB; cap 1 leaves 210 KB; 2 is the first value that brings the melee and HUD sounds fully back on c40 and d40.
- Boot check: the serial `FIREFIGHT vehicle sound` line, the HUD sounds (shield, heartbeat) and a melee hit on c40 and d40.

### Footsteps (53, same day; DEPARTURE, FIREFIGHT only)
Lead's follow-up: "walking in silence is bad for play". Every FIREFIGHT floor reads one material for the footstep probe: stone (material 2, `WPN_MAT_STONE`), and water (material 28) only where the host's `.dcw` water is loaded. `footstep_preload_surfaces(mask, permutations)` (`src/footstep.c`) makes only the listed materials' sounds resident, 2 permutations each (`FF_FOOT_PERMS`). Before, the block held every material and did not fit on c40 or d40 (342 and 355 KB, all or nothing).
- c40: stone, 2 permutations = 47,274 bytes (5 sounds); free AICA after loops 95 KB to 48 KB. d40: 47,274 bytes; free 296 KB to 249 KB. b30: stone 30,592 bytes (3 sounds); stone plus water 105,674 bytes (11 sounds); free 113 KB to 305 KB (stone) or 230 KB (with water).
- Walking on stone keeps its walk, run, shuffle, jump and land sounds. 3 permutations would cost c40 71 KB.
- Boot check: walk on c40 and d40 and hear steps; the serial line `FIREFIGHT footsteps: N sounds, B B (...)`; on b30's beach, walk into water and hear the splash steps. Read the LOADTIME rows on the first boot (loading is now 5 to 11 sounds, 2 reads each).

### Whole AI graphs (6f, 2026-10-27)
`convert_anims.py actor_keep` trims the campaign's AI graphs. FIREFIGHT gives any bot any weapon and the vehicle seats, so the hosts (b30, c40, d40) bake a whole copy: `build_map.py` step `anims-ff` writes `assets_build/<host>/anims_ff.pak` (`--no-actor-trim`). The campaign `anims.pak` stays trimmed (`--actor-trim-ff`). `stage_map` copies both. `level.c open_anims` opens `anims_ff.pak` in FIREFIGHT and falls back to `anims.pak` when it is missing. OUTPOST contracts on a10, a30, a50, b40, c10, c20 and d20 also bake it (`ANIMS_FF_MAPS`).

### Carnage report (2026-10-24; DEPARTURE)
**OpenCE (read).** `source/game/game_engine.c:2724 game_engine_post_rasterize_post_game` is the multiplayer postgame screen. It stretches the hud globals' `carnage_report_bitmap` (`source/interface/hud_definitions.h:147`) over 640 x 480. Text uses the HUD font, tab stops 50, 125, 250, 350, 410, 500 (:2689-2694), and the winner and local-player colours of `get_postgame_hilite_colors` (:4112). Rows are ranked players with place, name, score, kills, assists and deaths (:2824-2904). OpenCE has no single-player report.

**This port.** `src/firefight_report.h` draws the same idea with flat quads and the menu text, with no bitmap (zero texture KB). Counters: headshots, melee, grenade and airborne kills, multikills and best chain (`ffrep_on_kill`), SHOTS HIT (from `GP_EVENT_ACTOR_HURT` with the player as source, plus the killing blow; HYPOTHESIS: one hit per damaged actor, so ACCURACY is capped at 100 %), DAMAGE TAKEN (from the drops of (health + shield) / 2 each tick), and the run's rank.
- **Boot checks:** the report after a death and after a finish; the numbers against the HUD (kills, score); SHOTS HIT and ACCURACY with the pistol, rifle and shotgun; DAMAGE TAKEN after a known hit; the NEW HIGH SCORE marker; A and B leaving to the FIREFIGHT page; the pause menu QUIT unchanged.

## 11. Open items

- **Boot everything CODED** above. No boot is recorded in this file for the record, the difficulty row, the frame rate row, START, third person, TERMINUS, music, props after the b4 pass, bullets, pickups, sounds, footsteps, the carnage report or the bots' new pieces.
- **Pop-in, second pass** (section 4): not reproducible without a boot.
- **Floor picture** (section 4): the picture is chosen by name and unseen.
- **Bot colours** (section 6): rebuild bitmaps.pak and models.pak for b30 and d40 (`convert_bitmaps.py`, `convert_models.py`, the stage). Until then the bots are olive.
- **Enemy encounter AI**: enemies still rush the player; no cover, retreat or flank (OPEN).
- **MAYHEM known limits** (section 3): giant walk-rate skating, giant footsteps and shadows, mover pill vs prop.
- **Shield flash** on touching the barrier (only the glow today).
- **Viewer's own Maw song** (`gallery_long.dcm`): not used, since it is the title stream and cannot run beside the campaign's sound. The host map's loop plays instead.
- **Footsteps on 3 permutations** and an 8 kHz pass on the responses: not done (not asked for).
- **Pieces D and F**: the MODE row (old piece D) and TEST DRIVE DUMMY (old piece F) are not in the code (OPEN).
- **BSP arenas**: the level's own scenery (A1b), enemy nav on the BSP (A2), disc-1 Flood copy on a BSP (ffc40), RAM rows (A4).
- **Contract pieces** (section 3b): hosting is M3 (docs/archive/outpost/OUTPOST_MISSIONS.md); not checked here.
- **Carnage**: ACCURACY uses a HYPOTHESIS (one hit per damaged actor).
- **Frame rate 60**: cost is an estimate; nothing measured on the console.
- **Not done in B**: ENDLESS repeats the last roster after wave 10.

## 12. Decisions (dated)

- 2026-10-24: the user asked for FIREFIGHT. The lead approved it as a MAIN MENU extras row. The menu does not touch campaign saves or settings.
- 2026-10-24: the carnage report follows OpenCE's postgame layout, drawn without its bitmap.
- 2026-10-25: ammo, floor, ring and loadout changed after the first boot ("ammo was really scarce"; "the floor must not be white").
- 2026-10-25: START is an overlay, not a pause (the multiplayer rule).
- 2026-10-25: NORMAL is exactly today's tuning (step 3).
- 2026-10-25: the Maw on disc 1 (`ffmaw`); disc 1 Covenant on b30 (the lead's pick, 8 units against the Maw's 5).
- 2026-10-25: FRAME RATE row, default 60 (PERFORMANCE preset, uncapped frame rate; 77, plan c5_firefight_60fps.md).
- 2026-10-26: a fatal fall respawns the player dead, to be revived (her ruling).
- 2026-10-26: "props pop in" means every prop is live for the whole run.
- 2026-10-27: music per side; TERMINUS adds "No God Amongst Men" from wave 8 (her ruling). Svet Sinteze and AnniH8tion are gone.
- 2026-10-27: sealed doorways instead of cutting the level open (her request).
- 2026-10-27: AUTO pacing at 60 (her request).
- 2026-10-28: trees and rocks in OUTPOST and FIREFIGHT are XFAR cross-quads from the first metre (user ruling; PERF_NOTES.md).

## 13. History (short)

- Pieces A (arena), B (waves) and C (record): coded and host tested; the old file gives no dates for A to C. The carnage report: 2026-10-24.
- 2026-10-25: first and second playtests. Changes: TP2 third person, pose, START overlay, the Maw on disc 1, FRAME RATE, DIFFICULTY, TERMINUS, BSP arenas (69), cover posts, props (70), bullets (53), pickups and sounds.
- 2026-10-26 and 2026-10-27: unstick rewrite, all-live props, pop-in pass, sealed doorways, contract arenas, music, AUTO pacing.
- Superseded values, removed from this file: third person "1.5 wu back, 0.3 wu up" (FF_CAM); the 0.12 s camera lag and 0.6 wu clamp (now 0.20 s and 0.45 wu); MENU_FF_ROWS 5 (now 8 or 7); "boot pending: the whole hosted path" (later playtests ran the arena); "the death starts a fresh run" (now the downed rule); the own T+8 grenade timer; the live-set prop rule.

## 14. Tests

Host tests (all paths exist): `tests/firefight_test.c`, `tests/firefight_props_collide_test.c`, `tests/firefight_props_live_test.c`, `tests/firefight_waves_test.c`, `tests/firefight_mix_test.c`, `tests/firefight_record_test.c`, `tests/firefight_fps_test.c`, `tests/firefight_tp_test.c`, `tests/firefight_overlay_test.c`, `tests/firefight_arena_test.c`, `tests/firefight_cover_test.c`, `tests/firefight_vehicles_test.c`, `tests/firefight_allies_test.c`, `tests/firefight_allies_drive_test.c`, `tests/anim_append_test.c`, `tests/campaign_synth_test.c`, `tests/menu_test.c`, `tests/menu_draw_test.c`, `tests/ff_bullets_test.c`, `tests/ff_beacon_test.c`, `tests/ff_pickup_tags_test.c`, `tests/ff_sprites_test.c`, `tests/outpost_props_test.c`, `tests/bipmove_test.c`, `tests/fx_test.c`. Python: `tests/test_firefight.py`, `tests/test_firefight_arena.py`, `tests/test_firefight_tp_pose.py`, `tests/test_firefight_props.py`, `tests/test_outpost_props.py`, `tests/test_ff_bullets.py`, `tests/test_ff_pickup_tags.py`.

## Unclear

Each item is a conflict or gap found in this pass. Code was used as the authority where a number differs. None of it was resolved by guess.

1. **No tracker row.** `docs/plans/FEATURE_GAPS.md` has no FIREFIGHT row, although AGENTS.md says every change must update the tracker. Status in section 1 comes from this file, the code and git only. Evidence: grep for FIREFIGHT in FEATURE_GAPS.md gives one reuse note (line 353).
2. **BSP arena default.** The old file said "default 0". Code: `src/level.c:1063-1064` (`#ifndef FIREFIGHT_BSP_ARENA` / `#define ... 1`) and `Makefile:96` (default since the 2026-10-25 arena image boot). Code used: default 1.
3. **Arena count.** The old file said `MENU_FF_ARENAS` 6 = `FF_PICKS`. Code: `src/menu.h:99` `MENU_FF_ARENAS 16`; `src/firefight.h:144` `FF_PICKS 16`. Code used.
4. **CODEX row in release.** `src/menu.h:101` `MENU_FF_ROWS (OUTPOST_RELEASE ? 7 : 8)`; `src/outpost.h:7` `#define OUTPOST_RELEASE 1`. So the release build has no CODEX row (`MENU_FF_ROW_CODEX` 7 is non-release only). Unclear if intended for the release page.
5. **Third person.** The old file described `chase_camera_frame` with `FF_CAM_BACK` 1.5 wu and `FF_CAM_UP` 0.3 wu. Neither symbol is in src. The live camera is `src/firefight_tp.h` lines 24-37 (`FF_TP_BACK` 0.55, `FF_TP_RIGHT` 0.20, `FF_TP_UP` 0.10, `FF_TP_LAG` 0.20 s, `FF_TP_LAG_MAX` 0.45). The code comment says the lag was 0.12 s before. I did not read `chase_camera_frame` to confirm how it calls FF_TP.
6. **Hosts and sides.** The old host table (FLOOD d40 / ffmaw; COVENANT d40, b30, ffmaw) differs from `src/level.c:34817-34819`, which now lists c40 first on every side and adds a QUARANTINE side. The FIGHT page text in this file names only FLOOD and COVENANT. The QUARANTINE side is described only in OUTPOST docs and code comments.
7. **Vehicles (FFVEH).** `src/firefight_vehicles.h` has a 2026-10-25 decision (a friendly Warthog respawns at a break; a Covenant Ghost on waves 4 and 8, or 9 more grunts where the host has no Ghost; none on wave 10). The old file has no section for it and its BSP section says "vehicles not yet". I did not verify `level.c` `firefight_vehicle_*` or whether a boot ran it.
8. **README.** Old text points to a "README FIREFIGHT section" (CARNAGE REPORT, the ITEMS legend). `README.md` has no FIREFIGHT mention today, consistent with the README consolidation (memory note). The detail may now live in the menus or docs/GAME_GUIDE.md; not checked.
9. **Bot weapons.** The old "Not done" list says "no weapon in the bots' hands". A later section (commit 6a864ce, her b2 boot) says weapons are drawn now. I kept the later text and listed a boot check.
10. **Which build was booted.** The file says "boot pending" for pieces A and B, but quotes her playtests (2026-10-25 first playtest; v0.3.8 build 2 on 2026-10-26; b4 on 2026-10-27). The file does not say which pieces were in which build, so the status table does not claim a boot pass for any row.
11. **Bot colour bake.** The file says the copies need a bitmaps.pak and models.pak rebuild for b30 and d40. Whether that rebuild happened is not recorded.
12. **Contract pieces.** Files exist in `tools/assets/outpost_arenas/` (a10, a30, a50 and more). Whether M3 hosts them in a playable run is not recorded here (`level_firefight_contract_arena` exists at `src/level.c:2195`).
13. **OpenCE citations.** Every citation from the earlier file is kept. They were not re-read against the OpenCE checkout in the rewrite, so they are unverified here.
14. **Sealed doorway counts and sizes, RAM and sound numbers** are kept from the earlier file. They are measurements or replays from 2026-10-25 to 27 at older commits and are not re-measured here.
