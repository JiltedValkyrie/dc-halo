# MULTIPLAYER port plan: Slayer + Team Slayer, bots, disc 3 (2026-11-02)

Her ask (2026-11-02): Multiplayer on disc 3. Maps, menus, BOTS (no split-screen yet). Bots ignore campaign AI distance cap. Slayer + Team Slayer first. Cap 7 bots, 8 players. Maps: BLOOD GULCH, Scholar pick, Halo 2 smallest (fun). Session dc-halo-multiplayer, branch feature/multiplayer.

Status: S1 + S2 + S3 CODED (host tested, not linked into the game yet). Tracker row F15. Map picks: [MP_DISC3_MAP_PICKS.md](MP_DISC3_MAP_PICKS.md) (Scholar). OpenCE paths below are relative to OPENCE_SOURCE (config/config.local).

**DEPARTURE**: Halo CE retail has NO bots. Bots = her ask, tracker row F15 (DEPARTURE + reason). Rules, scoring, spawn, respawn, items = OpenCE 1:1.

## 1. Maps (Lead ratified Scholar picks 2026-11-02)

| # | Map | Source | Slayer starts | Netgame items (slayer) | Vehicles | Raw sbsp | Note |
|---|---|---|---|---|---|---|---|
| 1 | BLOOD GULCH | CE `maps/bloodgulch.map` 21.5 MB | 16 (type "all except race and ctf") of 71 | 35: frag 8, plasma 8, shotgun 4, pistol 4, AR 2, plasma rifle 2, sniper 2, health 2, rocket 1, camo 1, overshield 1 | 8 placed (Warthog, scorpion_mp, ghost_mp); Scholar: 2 Warthog a side, no Scorpion/Ghost/Banshee | 1.24 MB | 2 teleport pairs |
| 2 | HANG 'EM HIGH | CE `maps/hangemhigh.map` 20.4 MB | 28 of 67 | 45: frag 16, plasma 8, shotgun 4, needler 3, AR 2, plasma rifle 2, pistol 2, health 2, sniper 1, rocket 1, camo 2 | 0 | 0.56 MB | data shows NO teleport flags (Scholar said 2: check) |
| 3 | MIDSHIP (H2) | H2 `maps/midship.map` 29.1 MB | 48 of 48 (every row game type 12 "all games", S4b decode) | 21: needler 4, plasma grenade 6, frag 3, BR 2 (-> pistol), plasma rifle 2, carbine 1 (-> plasma rifle), sword 1 (-> shotgun), shotgun 1, plasma pistol 1; no SMG / Brute Shot rows | 0 | dcb 0.64 MB, 11,080 tris | hosted in hangemhigh (`mp_maps.MP_H2_HOSTED`); no teleporters |

Probe: scratch script over her ISO with `tools/assets/halotags.py` (2026-11-02). Fallback map 2: DERELICT (`carousel`, 27 slayer starts, 0 vehicles, 4 teleport pairs).
H2 smallest check: by file size Beaver Creek 27.6 MB, Ascension 28.4, Midship 29.1; by BSP only the four converted maps are measured (Midship 11,080 tris smallest of them). Scholar + Lead: MIDSHIP. Open: tri count of Beaver Creek / Ascension (not converted).
Midship swap (Scholar): BR -> pistol, SMG -> AR, Carbine -> plasma rifle, Sword -> shotgun, Brute Shot -> rocket launcher, grenades 1:1, start AR + pistol. Hand placement fallback: [MIDSHIP_LAYOUT.md](MIDSHIP_LAYOUT.md) (Scholar, callout table, 16 respawn points, confidence per row); the decoded H2 netgame block beats it when S4b lands. S4b (2026-11-03): all 48 start rows are game type 12 "all games", so all 48 serve Slayer (Scholar's 16 = his respawn-point callouts); the data's 21 equipment rows replace his table (no SMG / Brute Shot rows on her disc). Equipment +0x0E = spawn time s (0 = collection default): 90 / 60 / 30 / 15, sword 15 (Scholar MED-HIGH 2026-11-03, his 120 s withdrawn). MIDSHIP_LAYOUT.md SUPERSEDED by the decoded rows. HALO2_DECOMP dce-notes `h2_mp_netgame.md`.
Scholar corrections 2026-11-02 (MP_DISC3_MAP_PICKS.md): Hang 'Em High has NO teleporters (scenario data; his earlier "2" withdrawn); Slayer 15 / Team Slayer 50 (OpenCE builder; his 25 withdrawn).

## 2. OpenCE multiplayer per layer (what port needs)

| Layer | OpenCE source | Rule |
|---|---|---|
| Game type table | `game/game_engine.h` `game_engine_type`, `struct game_variant` (0x68), `universal_variant`, `slayer_variant` | slayer = engine 2; teams flag picks Team Slayer |
| Variant defaults | `game/game_engine.c:6214 build_game_variant_slayer`, `:6079 build_game_variant_team_slayer`, `:4148 game_variant_options_default` | Slayer: score 15, respawn 0, suicide 300 ticks, motion sensor on, vehicles warthog. Team: score 50, respawn 300 ticks. Options: friendly fire on, time limit 0, loadout category AR+pistol |
| Score | `game/game_engine_slayer.c slayer_engine_player_killed_player`, `slayer_engine_adjust_score` | enemy kill +1 (player + team); betrayal or suicide -1; kill with no killer (fall) 0 |
| Speed bonus | `game_engine_slayer.c update_speed_for_score`, `slayer_player_update` | killer -0.02 (clamp 0.9..), dead +0.1 (to 1.5) unless no_kill_penalty / no_death_bonus (both FALSE default: ON) |
| Win | `game_engine_slayer.c slayer_player_update` | team score >= score_to_win -> `game_engine_end_game` |
| Kill credit | `game/game_statistics.c:100-230`, `objects/damage.c:1112-1149` | best attacker within 180 ticks; friendly = same team; suicide = friendly |
| Respawn timer | `game/game_engine.c:5089 game_engine_player_killed` | timer = penalty + respawn_time (+ suicide_penalty if not enemy kill), min 90 ticks (3 s); growth unused in Slayer |
| Spawn gate | `game_engine.c:9514 game_engine_should_spawn_player` | countdown sounds at 90/60/30, spawn tick only when `game_time % 32 == player % 32` |
| Spawn pick | `game/players.c:1279 find_best_starting_location_index`; `game_engine.c:7670 get_distance_rating_for_spawn`, `:7524 get_starting_location_rating`, `:3472 get_friendly_bonus`, `:3510 default_starting_location_rate_function`, `:3569 match_game_type` | rating x sqrt(random); enemy < 2 wu = 0, 2-5 wu ramps; anyone < 0.25 wu = 0; team bonus 1-6 wu friends; near vehicle = 0 |
| Teams | `game_engine.c:7609 game_engine_player_added` | team: alternate red / blue; FFA: team = player slot |
| Unit | `players.c:1363 player_spawn` (unit pick :1442-1448) | MP unit = globals multiplayer_information unit (`characters\cyborg_mp\cyborg_mp`) |
| Equipment | `game_engine.c:9286 game_engine_postspawn_player_update`, `handle_custom_starting_equipment` | scenario starting equipment by game type (BG slayer: plasma pistol row flags 1 = all except ctf; check), grenades = globals max, 5+ players: 2 frag 2 plasma max |
| Item respawn | `game_engine.c:9045 game_engine_update_item_spawn`, `:3037 game_engine_remap_equipment` | each netgame equipment row: period spawn_time s or item collection's or 30 s; spawn when `game_time % period == 0`; 5+ players: grenade pickup kept 45 % |
| Teleporters | `game_engine.c:4502 game_engine_update_teleporter` | netgame flags teleport from / to (BG 2 pairs) |
| Vehicles | `game_engine.c:4833 game_engine_update_vehicle_respawn`, `:7617 vehicle_placement_allowed` | variant vehicle set; respawn time option 0 = never (Xbox) |
| HUD score | `game_engine.c:2561 game_engine_rasterize_in_game_score`, `:2037 rasterize_scoreboard`, `:3846 rasterize_message` | in-game score corner, BACK scoreboard, state messages (respawn N, killed by) |
| Kill feed / messages | `game_engine.c:5089` message ids, `game_show_score_extended`, `multiplayer_message` | killed by X, double/triple kill, sprees |
| Announcer | `game/game_engine_multiplayer_sounds.c`, ids `game_engine.c:642` | slayer / team slayer, game over, multi kills, respawn countdown |
| Motion sensor | `game_engine.c:5430 draw_object_in_motion_sensor` | enemies shown (slayer flag) |
| Postgame | `game_engine.c:2724 game_engine_post_rasterize_post_game` | carnage report (port has `firefight_report.h`) |
| Pause | `interface/ui_widget.c:3805-3806`, `game/player_control.c:611-626` | MP pause pauses nothing (FIREFIGHT overlay already does this) |

## 3. What port already has (reuse)

| Have | Where | Use in MP |
|---|---|---|
| Hosted run, in-memory package | `level.c level_firefight`, `campaign.c campaign_synth` (64 unit rows) | MP run = same hosting, own `level_multiplayer` |
| Real BSP load, collision, `.dcm` mover | `load_assets` normal path, BSP arena path | MP map loads like campaign BSP |
| Halo 2 BSP pipeline | `convert_h2bsp.py`, `stage_h2_arena.py`, `level.c h2_arena_textures_prepare` | Midship into host `bsp/` |
| Bots as actors + Chief body | `firefight_allies.h`, `level.c firefight_bot_bodies`, colour rows `FF_BOT_CC_ROW0` | bot body + colour |
| Bot tactics, cover, packs | `firefight_allies_drive.h` | base of MP bot brain |
| Bot Warthog driving | `firefight_hog.h` | phase later |
| Pickups, swap rule | `populate_pickups`, `.pl` kind 3/4 | netgame items; respawn NEW |
| START overlay no pause | `firefight_overlay.h` | as is |
| Carnage report | `firefight_report.h` | postgame |
| Disc prompt | `disc_swap.h`, `disc_prompt.c` | extend to disc 3 folders |
| Menu page pattern | `menu.c` PAGE_FIREFIGHT rows, launch 9; `menu_draw.c page_firefight` | PAGE_MP, launch 15 |
| Fixed graphics pattern | `menu.c video_firefight_profile` (in memory, no save) | MP fixed profile |

## 4. Gap list

| Gap | Why | Slice |
|---|---|---|
| G1 game engine state machine (Slayer, Team, score, win, respawn timer, spawn gate, speed bonus) | none in port | S1 |
| G2 spawn pick from scenario starts (rating) | campaign uses `__start_` only | S1 (logic), S4 (data) |
| G3 item respawn timer per netgame row | campaign never respawns | S1 (timer), S6 (wire) |
| G4 8 teams hostility (FFA) | `gameplay.h` factions: 7 slots, bots friend to player | S2 hook, NULL in campaign |
| G5 kill credit actor -> actor (bot kills bot) | FIREFIGHT credits player only | S2 |
| G6 player death -> respawn (no checkpoint revert, no downed) | campaign reverts, FIREFIGHT downs | S5 |
| G7 bot brain with no distance cap, nav on terrain | `FFA_SIGHT_WU` 30, sight 18 wu, dormancy outside PVS, portal nav useless outdoors | S3 |
| G8 MP map bake (no campaign, cyborg_mp alias, netgame data file, nav graph) | build_map is campaign only | S4 |
| G9 disc 3 staging + prompt | two discs only | S4/S7 |
| G10 menus | no MP page on this branch (feature/menus has greyed row: merge conflict) | S7 (CODED 2026-11-03) |
| G11 HUD score, scoreboard, kill feed, respawn count | none | S8 |
| G12 announcer sounds (AICA) | not loaded | S8 |
| G13 Midship scnr netgame data (starts game types, equipment) | H2 scnr block not decoded | S4b (dce-notes same day) |
| G14 fixed graphics profile | Lead call 2026-11-02 | S5 |
| G15 vehicles (BG Warthogs, respawn) | FIREFIGHT ring only | S9 |

## 5. Bot design (DEPARTURE: no OpenCE bots)

- **Body**: bot = `gameplay_actor_t` slot (pool 32, no new struct). Unit stats = `cyborg_mp` (same health / shield as player, OpenCE MP unit). Drawn by `firefight_bot_bodies` path with `cyborg_mp` alias. Up to 7.
- **Actor data**: Blood Gulch has no character actv (only vehicle gunner / pilot rows). Bake copies marine_armored actv values (aim, burst, perception) from b30 into MP `weapons.bin` variant row (data first, cross-map, PC side). No hand numbers.
- **Teams**: hook `gameplay_hostile_fn` (NULL = campaign, byte-identical). MP: hostile = mp team differs (FFA: slot). Player too.
- **No distance cap** (her rule). Campaign gates a match bypasses, exact:
  | Gate | File | How MP skips it |
  |---|---|---|
  | `AI_AWAKE_RANGE` 50 wu, set by `gameplay_set_awake_range(...)` | `src/level.c:13949`, `:13965` | S5 adds `&& !mp_mode` to that condition: range 0 = off |
  | `tick_dormancy` (PVS `world->coarse_vis` + awake range) | `src/gameplay.c:4101` | bots spawn with `GP_AI_FORCE_ACTIVE` (existing script flag, `:4102`, `:4108`): always awake |
  | flat 18 wu `sense()` reach while `perception_on` is 0 | `src/gameplay.c:857`, `:1495` | bots never use `sense()`: `mp_bot_sense` (eyes + radar) decides |
  | `GP_SENSE_BUDGET` 4 sense visits a tick | `src/gameplay.c:23` | not used: own ray budget (below) |
  | `FFA_SIGHT_WU` / `FFA_ENGAGE_WU` 30 | `src/firefight_allies_drive.h:11`, `src/firefight_allies.h` | FIREFIGHT brain not used in MP |
  | `world_coarse_vis` PVS cull of AI | `src/level.c:24353` | only via `tick_dormancy` (above) |
  Sight = field of view + clear ray, ANY distance. Fire = held weapon range (sniper whole map); out of range = hunt. Radar = OpenCE motion sensor rule: fire / grenade throw, or `|v|^2 >= motion_sensor_velocity_sensitivity`, within `motion_sensor_range`, height ignored in MP (`interface/motion_sensor.c:1011 should_draw_object`, `:436`; values hud globals, bake). Radar alone never fires. Pin: `tests/test_mp_engine.py MpBotSource.test_no_distance_cap`.
- **Sense budget**: sight rays shared by all bots each tick (caller refills `*rays`, 8 in MP); a bot spends rays on its current target first. Est 8 x 0.05 ms = 0.4 ms (HYPOTHESIS, PHYSDIAG boot row).
- **Brain** (pure header `mp_bot.h`, host tested): SPAWN -> ROAM (goal: item by value / distance, else wander node) -> ENGAGE (hunt out of range, strafe in range, back off < 4 wu, grenade 6-18 wu) -> RETREAT (health pack, else node away from threat; fires back) -> DEAD. Timers from `ai/action_fight.c` as FIREFIGHT.
- **Skill table** (Scholar, Lead accepted 2026-11-03, ALL HYPOTHESIS, tune on her boot vs 7 bots; default NORMAL; chest aim every skill, no head bias):
  | Skill | React ticks (s) | Aim error rad | Aim redraw ticks | FOV half | Retreat / resume | Strafe hold s |
  |---|---|---|---|---|---|---|
  | Easy | 24 (0.8) | 0.14 | 15 | 60 | 50 / 80 % | 1.5-3.5 |
  | Normal | 15 (0.5) | 0.08 | 10 | 70 | 40 / 65 % | 1.5-3.5 |
  | Heroic | 10 (0.33) | 0.05 | 8 | 80 | 30 / 55 % | 1.0-2.5 |
  | Legendary | 7 (0.23) | 0.035 | 6 | 90 | 25 / 50 % (presses) | 0.8-2.0 |
  Aim redraw tick jittered by bot index.
- **Active camouflage** (Parity condition 1, decided): EYES never see an enemy with camouflage > 0.5 (OpenCE `ai/actor_perception.c:4066` prop->active_camouflage, `:4183` invisible when prop->enemy). RADAR still shows it moving / firing (`interface/motion_sensor.c:1037`: in a game engine camouflage does not hide a blip). Pinned in tests/mp_bot_test.c.
- **Route budget** (Senior review): one A* a tick for the match (`mp_bots_plan_one`, turning start), one a second per bot (`MP_BOT_PLAN_TICKS` 30), 256 closed nodes cap (`MP_BOT_PLAN_EXPAND`; cut search walks to node nearest goal, plans again). Failed plan keeps old route, retries after 1 s, then gives goal up (item skipped until a plan succeeds). Goal node cached (nearest only when goal moves). `mp_nav_nearest` weights height x3. Ray budget start moves by budget each tick (`mp_bots_think`): 7 bots, 2 rays, all served in 4 ticks.
- **Nav**: baked waypoint graph per map (`mpnav.bin`, PC side from collision floors, grid code of `arena_bake.py`), A* <= 512 nodes, jump + teleporter edges. Portal nav (`ai_nav.c`) for interiors fallback.
- **Vehicles**: first cut bots on foot (Scholar). Warthogs player-usable on BG. Bot driving later (S9, `firefight_hog.h`).

## 6. Cost (estimates; boot rows prove)

### RAM

| Item | KB | Where |
|---|---|---|
| MP engine state (8 players, scores, timers, kill feed 4 rows) | 1.5 | heap, MP run only |
| Bot brains 7 x 184 B (`mp_bot_t`, measured) | 1.3 | heap, MP run only |
| A* work arrays (`mp_nav_work_t`, indexed heap, one a match) | 7.5 | heap, MP run only; + 1 KB stack in `mp_bot_plan` |
| Netgame rows (starts 32 x 20 B, items 48 x 24 B, teleporters) | 2 | heap, from `mpgame.bin` |
| Nav graph (mpnav.bin) | <= 41 worst, est 20-35 per map | heap, MP run only (S4a format) |
| Code text (engine, bots, HUD, menu) | +18-25 resident | ALL modes: needs offset (blocker B1) |
| bss | <= 0.5 | pointers only |

Map end-load free (HYPOTHESIS): BG sbsp 1.24 MB vs b30a 6.6 MB, no dialogue, no scripts, 1 biped. b30 ends about 2118 KB free; BG expect >= 4 MB, HEH more. Gate 2 MB, UPFAIL 0. LOADRAM row owed.

### VRAM

| Item | KB |
|---|---|
| Map textures | ledger at load (BG 368 bitm incl HUD/fx; HEH 329) |
| Team colour armour copies red + blue | about 2 x 22 = 44 (HYPOTHESIS, FIREFIGHT copy size) |
| FFA 8 colours | 8 copies about 176: too much. Plan: FFA uses 4 copy rows (FIREFIGHT has 3) + name tag colour; Lead call |
| Gate | VRAM LEDGER >= 448 KB free |

### AICA

Announcer subset 10 clips (slayer, team slayer, game over, double, triple, killtacular, spree, countdown, respawn, flag-free) ADPCM about 150 KB (HYPOTHESIS). Ambient per map first (her rule). Gate: SFX block NOT loaded = 0.

### Disc 3 (CD-R 800 MB, 3 % free)

| Folder | MB est | Note |
|---|---|---|
| bloodgulch | 18-25 | no dialogue / cutscene audio |
| hangemhigh | 14-20 | + `bsp/midship.*` 1.15 + 0.2 tex |
| root menu files | as disc 1/2 (minus one-disc songs) | menu runs after match with disc 3 in |
| total | about 60-80 | room for all 13 CE MP maps later |

Single image (emulator / GDemu) holds disc 3 folders too, never prompts.

### CPU, fixed graphics profile (Lead call 2026-11-02)

MP = ONE fixed profile, not saved, not user-changed: Balanced values EXCEPT other players' and bots' models + arms LOW, map weapons and others' weapons LOW; own arms + weapon Balanced. No VIDEO page in MP (note "Graphics: fixed for fairness"). Output / resolution / widescreen / brightness stay player's. Enter: constant struct through `video_apply_options`; leave: restore. HALOCFG stays 334 B, nothing to VMU.
Est saving vs Balanced, 8 characters in view (HYPOTHESIS): Chief low near 653 tris; LOW tier on 7 others + held weapon cards instead of meshes: about 2-4k tris, 1.5-3 ms a frame; RAM 0 (same paks), VRAM 0. Boot row: DEBUG INFO ms with 7 bots in view.

## 7. Phases (slices, host first)

| Slice | What | Files (new / touched) | Test |
|---|---|---|---|
| S0 | this plan, tracker F15, INDEX MP-03 | docs | - |
| S1 | `mp_engine.h` pure: variants (OpenCE builders), score, win, respawn timer, spawn gate, speed bonus, spawn rating, item respawn timer | new `src/mp_engine.h`, `tests/mp_engine_test.c`, `tests/test_mp_engine.py` | host C |
| S2 | teams hostility hook + kill credit hook in gameplay | `gameplay.c/.h` (hook NULL in campaign) | gameplay_test + a10 golden identical |
| S3 | `mp_bot.h` brain pure + nav A* over graph | new `src/mp_bot.h`, `src/mp_nav.h`, tests | host C |
| S4 | MP map bake: build_map MP set, `mpgame.bin` (starts, items, flags), `mpnav.bin`, cyborg_mp alias, actv copy; S4b Midship scnr decode (dce-notes) | `tools/assets/export_netgame.py` new, build_map, `stage_discs.py` disc 3 | python tests on her ISO |
| S5 | `level_multiplayer`: hosting, respawn, loadout, fixed graphics profile | `level.c`, `main.c` | source pins + boot |
| S6 | item respawn wiring, teleporters | `level.c` | host + boot |
| S7 | menus: MULTIPLAYER row, PAGE_MP (GAME TYPE, MAP, BOTS 0-7, TEAM, SCORE, BOT SKILL, START), disc 3 prompt, launch 17 (15 is PLAY SCENE) | `menu.c/.h`, `menu_draw.c`, `disc_prompt.c`, `map.c` MP table | menu_test, menu_draw_test, test_menu_order |
| S8 | HUD score, scoreboard, kill feed, respawn count, announcer | `hud_game.c`, new `mp_hud.h` | host + boot |
| S9 | BG Warthogs (2 a side), vehicle respawn, bot riders | `level.c`, `firefight_hog.h` | boot |

Each slice: tests, memory numbers, Senior (code), Parity (OpenCE cite), Junior (tests) review via Lead.

## 8. Blockers / Lead calls

| ID | Item |
|---|---|
| B1 | resident code text +18-25 KB in campaign too: offset needed (resident memory rule). Measure per slice; Lead picks offset. RESOLVED by option A (MP code in the MP ELF only, campaign text identical); v1 = disc 3 boots the MP ELF, exec proof PARKED (section 12) |
| B2 | feature/menus has greyed MULTIPLAYER row + themes FEET FIRST / DOSSIER, not on this branch: menu slice waits for merge or rebases on it |
| B3 | CLOSED: Slayer 15 / Team 50 (OpenCE builder game_engine.c:6233; Lead call; Scholar withdrew 25). Menu offers 10 / 15 / 25 / 50 |
| B4 | FFA colours: 8 armour copies too much VRAM; proposal 4 rows + tags |
| B5 | CLOSED: Hang 'Em High has no teleporters (ISO data + Scholar 11-02). Teleporter code (S6) serves Blood Gulch (2 pairs) and the fallback DERELICT |
| B6 | CLOSED 2026-11-03 (S4b): Midship starts + equipment decoded (`export_netgame_h2.py`); +0x0E = spawn time s (Scholar MED-HIGH: sword 15 s stands) |
| B7 | RULED 2026-11-03 Lead (shape per Senior): bots fire like a player (weapon tag trigger rate, damage 1.0) with the skill table's aim error / react time; no actv row, no marine_armored copy (its 0.6 damage, 13 wu range, burst pattern dropped). S5b `fire_as_actor(weapon tag, trigger, origin, dir, owner slot)` in gameplay.c reuses ONLY the trigger's projectile spawn, NOT the player singleton weapon path (view model, HUD, recoil, camera, listener); per-bot rounds / reserve / reload in `src/mp_bot_gun.h` (CODED, host test); the match multiplier is gameplay_mp_t.damage_scale, applied once. Bots carry rifle class / pistol / rocket / shotgun first; heat, charge and sniper refused. No OpenCE source (bots = DEPARTURE) |
| Note A | Lead 2026-11-03: build the MP maps (bloodgulch, hangemhigh + Midship) only AFTER the release image, and never into the release `assets_build/`: a separate MP output tree, staged as disc 3 |

## 9. Unclear

- Map end-load numbers all HYPOTHESIS until LOADRAM rows.
- Motion sensor range 25 wu for bot radar: read globals tag value at bake.
- BG starting equipment (ISO 2026-11-03): ctf row = AR + pistol; "all except ctf" row = plasma pistol, flags 1. HEH: "all except race and ctf" = pistol, flags 1. Check the flags enum (OpenCE handle_custom_starting_equipment) before S5b gives the loadout.

## 10. Done slices (as built)

| Slice | Files | SH-4 text | RAM | Tests |
|---|---|---|---|---|
| S1 `mp_engine.h` (variants, score, speed, win, respawn timer, spawn gate, spawn rating, item period, grenades, kill credit ledger) | `src/mp_engine.h`, `tests/mp_engine_test.c`, `tests/test_mp_engine.py` | 3,512 B -O2 / 2,700 B -Os when linked; 0 today (no caller) | 0 bss; per match on heap: game 0.4 KB + 8 ledgers x 52 B | mp_engine 0 failures, strict + DC math flags |
| S2 match hook (`gameplay_mp_set`: hostility by team, damage hook for credit) | `src/gameplay.c/.h`, `tests/gameplay_test.c multiplayer_teams` | real SH-4 -O2 gameplay.o 85,165 -> 83,793 B (net -1,372). Grown +136: mp_hostile 60, hostile +28, gameplay_factions_hostile +28, gameplay_mp_set 12, gameplay_init +8. Shrunk -1,510: callers now call hostile() out of line. Always-inline variant 86,821 B (rejected) | bss 15,464 -> 15,468 (+4, one pointer), gameplay_t 45,048 B unchanged | gameplay_test ok with a10 / c40 / b30 weapons.bin; pin: NULL hook = campaign friend_mask rule, all 16 x 16 pairs, 64 random allegiance tables, before + after a match |
| S3 nav + bot brain (`mp_nav.h` A* over baked waypoints, indexed heap + decrease-key, expansion cap; `mp_bot.h` SPAWN / ROAM / ENGAGE / RETREAT / DEAD, eyes + radar, camo rule, skill table, route + ray budget) | `src/mp_nav.h`, `src/mp_bot.h`, `tests/mp_nav_test.c`, `tests/mp_bot_test.c`, `tests/test_mp_engine.py` | mp_nav 1,512 B -O2; mp_bot incl. nav 6,036 B -O2; MP ELF only (B1 A), campaign 0 | 0 bss; heap per match 7 x 184 B + 7.5 KB work | mp_nav 0 failures (incl. Senior's dense fuzz 300 x 512 nodes vs Dijkstra, both modes), mp_bot 0 failures, strict + DC math flags; source pins |
| S2 fixes (Senior review) | `src/gameplay.c/.h` | gameplay.o now 83,893 B (base 85,165: net -1,272); bss +4 | 0 | match: no difficulty enemy-damage scale (OpenCE objects/damage.c:1520 game-engine branch), `damage_scale` = game_engine_get_damage_multiplier (game_engine.c:7907); `gameplay_mp_get` for level assert; gameplay_test ok |
| S1 nits | `src/mp_engine.h` | 3,556 B -O2 | 0 | friendly bonus base 0 at 6 wu guarded (pow(0, 0.6) = 0, shz_powf never sees 0; host test, SH-4 fsrra path not run on host); `mp_credit_kill` range check |
| S4a map data tools (no bake run: Lead hold) | `tools/assets/export_netgame.py` (mpgame.bin v1: starts, netgame flags, equipment, item collections, item paths; teleporter pairs = OpenCE first target of same team index, game_engine.c:4537-4564 / :5469), `src/mp_netgame.h` reader, `tools/assets/mp_nav_bake.py` (mpnav.bin v1: flood fill from starts over collision.bin with arena_bake floor / standable / ray, WALK <= 0.6 wu step, one-way DROP <= 3 wu, TELEPORT per pair, grid step grows 2 -> 12 wu until <= 512 nodes), `mp_nav_parse` in `src/mp_nav.h`; tests `tests/test_export_netgame.py`, `tests/test_mp_nav_bake.py`, `tests/mp_netgame_test.c`, `tests/mp_navbin_test.c` | readers 889 B -O2 (MP ELF only) | per map heap: mpgame.bin BG about 20 + 71 x 28 + 35 x 32 + flags + collections, est 4-6 KB; mpnav.bin <= 12 + 512 x 16 + links x 8 (8-neighbour: <= 41 KB worst, est 20-35 KB; replaces the 8-24 KB guess) | export 6 OK (+1 skip: real maps need MP_ISO_TESTS=1 + invader defs), nav bake 3 OK (synthetic yard: wall gap, teleporter onto a block, drop off it; C reader routes) |
| S4 integration (no bake run: Lead hold) | `tools/assets/mp_maps.py` (MP set: bloodgulch, hangemhigh -> disc 3; own dict, never in MAPS / BUILDABLE / map.c), `build_map.py` (steps: `netgame` after map-info, `mp-nav` after collision; `--map` takes MP names; `stage_map` copies mpgame.bin + mpnav.bin; `--stage --disc 3`), `mp_nav_bake.py --map <name>` (the one BSP's .dcc + mpgame.bin -> mpnav.bin; not one BSP = error), `tools/stage_discs.py` (disc3 only when an MP map.bin is staged: MP folders + root files of `root_on_disc(name, 3)`, no ffmusic; `stage_exec_image` for MP.BIN / HALO.BIN with the 32 B check, called once the Makefile builds them, S7); test `tests/test_mp_disc3.py` | PC only | 0 campaign; disc 3 = 2 maps + shared root (sizes after bake) | 10 OK (synthetic folders: step order, campaign maps no MP steps, map_paths, disc3 plan = stage, no disc3 without MP map, refuse existing, exec image check) |
| S4 deferred to S5 (why) | body alias: matg player unit body already in weapons.bin (export_weapons bodies.add(players[0]["unit"])), bot bodies look up `mp_maps.BODY_PATHS` (cyborg_mp path HYPOTHESIS: bake prints matg unit path); bot fire row: MP scenario has no character actor palette, so copy b30 `marine_armored` firing / perception VALUES into MP variant row (tag indices map-local), needs export_weapons row layout, lands with level reader | - | - | - |
| S4b Midship + Slayer starts (no bake run) | `tools/assets/export_netgame_h2.py` (H2 scnr +0x100 starts 0x34, +0x118 flags 0x20, +0x120 equipment 0x90, itmc perms; Scholar swap H2_TO_CE onto HEH's CE tags, all 9 present in hangemhigh.map; teleporter type refused until decoded), `export_netgame.match_game_type` / `slayer_start` (game_engine.c:3670), `mp_maps.MP_H2_HOSTED` midship -> hangemhigh, build_map steps `netgame-midship` + `mp-nav-midship` (`mp_nav_bake --map hangemhigh --arena midship`), stage_map copies `mpgame_midship.bin` / `mpnav_midship.bin`; tests `tests/test_export_netgame_h2.py`, `tests/test_mp_disc3.py` | PC only | mpgame_midship.bin 2,628 B (heap, MP run) | Slayer starts: BG 16 / 71, HEH 28 / 67, Midship 48 / 48 (ISO + her H2 disc); 8 OK (synthetic scnr, refusals, swap, filter, her Midship, body alias) |
| S5a match glue + switches (no level_multiplayer body yet) | `src/mp_level.h` (match: variant, teams -> gameplay_mp_t.team by faction, damage hook -> unit_record_damage rows, kill -> mp_credit_kill + mp_player_killed, actor <-> player map, Slayer start list), `src/mp_video.h` (fixed profile: Balanced quality, 30 CAP, own resolution / shape / HUD / AGE kept), `src/level.c` (`DCE_MULTIPLAYER` guard: `mp_mode` constant 0 in the campaign ELF; `AI_AWAKE_RANGE` off with `!mp_mode`; `mp_hook_attach` right after campaign_begin_state's gameplay_init + the hook check), `tools/assets/export_weapons.py` `mp_player_body` (matg multiplayer unit cyborg_mp body, multiplayer scenarios only); tests `tests/mp_level_test.c`, `tests/test_mp_engine.py LevelMatchWiring`, `tests/test_export_netgame_h2.py BodyAlias` | campaign level.o .text BYTE-IDENTICAL to base (SH-4 -O2, line-matched, sha256 equal; 1,056,398 B); MP build (`-DDCE_MULTIPLAYER=1`) +16 B text | campaign 0; MP: mp_match_t on heap (about 2.6 KB: 64 starts x 28 + game + 8 ledgers), bss +8 B (mp_mode, mp_live); MP weapons.bin + 1 body row (512 B) | mp_level 0 failures strict + DC math; MP engine set 16 OK |
| S5 B7 trigger (2026-11-03) | `src/mp_bot_gun.h`: gun classes (rifle > pistol > rocket > shotgun; heat / charge / two-zoom sniper refused), per-bot trigger (rate as a fractional tick, semi press / let go, reload on empty from the reserve). gameplay.h holds the one `DCE_MULTIPLAYER 0` default (-Wundef clean, level.c + gameplay.c) | 12 B a bot trigger (84 B for 7) + 20 B a gun row, MP ELF only; campaign 0 (level.o .text 917,800 B sha identical to base; gameplay.o identical) | tests/mp_bot_gun_test.c strict + DC math, test_mp_engine pins | - |
| S7a map table (2026-11-03) | `src/map_mp.h` + `src/map.c` MP rows under `#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER`: ids MAP_MP_FIRST (= MAP_COUNT) + 0..2 through map_info / map_select; bloodgulch, hangemhigh (own folders), midship in /cd/hangemhigh (mpgame_midship.bin, mpnav_midship.bin), disc 3, one BSP, no dialogue / cinematics. OpenCE knows the CE maps by scenario name (interface/ui_widget_game_data_input_functions.c:2456 / :2476). map.h untouched: an added include or lines in a header the campaign's level.c reads moved one function's instruction order (dyn_chunk, header line map), so the MP declarations live in map_mp.h. Senior B7 notes in mp_bot_gun.h: shotgun reload = shells missing x per-shell ticks (`per_round`), pellets = projectiles per shot for 1 round, sustained trigger rate (AR: its maximum), a swap (`mp_bot_trigger_arm`) drops a reload, rocket magazine 2 / about 3 s | campaign 0 (map.o .text 1,596 B, .rodata / .data sha = base; level.o 917,800 B sha = base; gameplay.o = base); MP ELF map.o +292 B text, +396 B rodata | tests/map_mp_test.c (-DDCE_MULTIPLAYER=1 -Wundef), test_maps match rows = mp_maps set, mp_bot_gun_test shotgun / rocket / swap | - |
| S5b part 1 (2026-11-03) | `mp_match_respawns` (mp_level.h: players.c:4928-4942 should_spawn -> player_spawn -> find_best_starting_location_index :1427, failed spawn = respawn_timer 1, a spawn seen by the next rating the same tick); `src/mp_bot_fill.h` gun row from weapons.bin (rof_final sustained, LATCHED = semi: items/weapon_definitions.h:52, items/weapons.c:1984; reload = reload-empty animation - 1, shotgun per shell); `mp_fire_as_actor` in level.c (MP ELF only): weapon_shot_directions on a scratch weapon_t, then gameplay_hitscan_def / gameplay_fire_projectile_from with the bot's actor slot as owner, the player's world impact, no player singleton state | campaign 0 (level.o 917,800 B sha 0ED62383 = base, gameplay.o 2020ED19, map.o EFE07C45); MP level.o text unchanged until the tick calls it (unused static dropped); a scratch weapon_t on the stack per shot | mp_level_test respawns, mp_bot_gun_test fill rows | - |
| S5b bot actor as data (2026-11-03, Lead ruling A1) | `export_weapons.mp_bot_rows` inside the mp_body gate: one synthetic variant + aifire + appear + pick + percep row, tag 0 (sorts first = index 0; the loader wants ascending tags), body cyborg_mp, 75 / 75, GP_MARINE, ai_trigger NONE, no defense / berserk, tag references NONE (0 is a real tag index). Runtime (S5b body, owed): spawn GP_HUMAN (gameplay_spawn takes campaign factions only), set the match faction, then gameplay_set_actor_variant(slot, 0); the match runs at normal (other difficulty rows scale actor vitality). Friendly fire: gameplay_t.friendly_fire 0 = a team mate's round does no damage (pinned), 1 = it does (pinned); OpenCE's default variant options have it ON (game/game_engine.c:4262, :7680): Lead ruling 2026-11-03: ON (the variant's friendly_fire 1 -> gameplay_t.friendly_damage), betrayal penalty ported, default 0 | bloodgulch weapons.bin 22,678 -> 23,122 B, hangemhigh 17,962 -> 18,406 B (+444 B each, disc 3 only); a30 weapons.bin byte-identical (solo); campaign code 0 | tests/mp_bot_actor_test.c on built BG / HEH weapons.bin (loader takes tag 0, LINKED, 75 / 75 at normal, enemy hit shield first, team mate on / off), test_mp_disc3 MpBotRows | - |
| S5b level body (2026-11-03, CODED, needs MP bake + boot) | level.c last block (MP ELF only): `level_multiplayer(controls, video, mp_index, teams, bots, skill, score)` (src/level_mp.h) hosts a match as level_firefight hosts a run: map_select via level_set_map_folder(MAP_MP_FIRST + i), mpgame.bin parse + Slayer starts, mpnav.bin (none: the bots steer straight), campaign_synth with one row a bot (place 0 makes the cyborg model resident), campaign_begin_state(1) (normal), human loadout AR + pistol + frags (HYPOTHESIS the CE default set), level_view of the one BSP. `mp_level_tick` once a frame, each new game tick: deaths (the human's dead flag, a bot's actor gone or GP_DEAD; the kill's blow = the last hit's attacker kept by the damage hook) -> mp_match_died; respawns mp_match_respawns (players.c:4928-4942): the human teleported (CAMP_TELEPORT's camera move) full + loadout, a bot's row placed (campaign_synth_unit place 1 + populate_actors, the FIREFIGHT bot's path; populate keeps row actors only) then faction GP_MP_FACTION0 + p - 1, gameplay_set_actor_variant(slot, 0), full, GP_AI_BRAINDEAD, mp_match_bind; brains mp_bots_think (4 rays a tick, HYPOTHESIS) + one A* a tick; bodies: target -2 / last_seen 0 every tick, turn 0.2 rad a tick (HYPOTHESIS), walk actor_move_slot at the tag forward speed (pm_desired) x the player's speed multiplier, fire mp_bot_trigger -> mp_fire_as_actor along the facing; then mp_tick. Radar from the hud globals (hud_game_motion_sensor, last in hud_game.c, MP only). Match end: one line, 5 s, status 6. level_view sites: the death revert gate gets `!mp_mode`, the tick after firefight_tick, the human's shot stamp in fire_player_shot: all `mp_mode` tests (the constant 0 in the campaign). Friendly fire: the variant's (ON, Lead ruling 2026-11-03; mp_engine.h betrayal penalty game_engine.c:5207-5217, default 0). One serial row a match: 'MP bot variant linked' / 'NOT linked' (mp_bot_row_linked, Senior note 4). Senior PASS 2026-11-03. Owed: netgame items, bot grenades, countdown sound + score HUD (S7), the bots' held gun and walk clip (the cyborg as an actor: MP bake rows, Note A) | MP ELF: level.o text+rodata +21,876 B, bss +32 B; hud_game.o +104 B; heap per match: the run struct about 12.5 KB (host measure, SH-4 less: 7.5 KB of it the A* work arrays) + mpgame.bin (est 4-6 KB) + mpnav.bin (bake owed); freed at the match end. Campaign: level.o 917,800 B 0ED62383D6478921, gameplay.o 79,876 B 2020ED191F87B971, map.o 1,596 B EFE07C45B81463B5, hud_game.o 22,644 B D49575550C74AD8F, .rodata / .data / .bss equal | test_mp_engine LevelMatchWiring (level_view sites fold, bot actor per ruling, MP_BOT_VARIANT_TAG = export_weapons', entry headers MP only); SH-4 -Wall -Wextra -Wundef clean, no new warning | MP bake (Note A) + boot |
| S6 HUD (2026-11-03, Lead order; CODED, needs MP bake + boot) | `src/mp_hud.h` (pure, host `tests/mp_hud_test.c`): OpenCE words (text/text_group.c fallback 36-100, compared to OPENCE_SOURCE by test_mp_engine MpHudSource), kill feed text + sound (game_engine.c:5224-5327, :8356 with_score), state line (:9188), score line (generate_title_string, ranking :3127), sound queue (game_engine_multiplayer_sounds.c). `hud_game.c` MP only: `hud_game_print` (hud_print_message), `hud_game_mp_state` drawn under no action prompt (hud.c:597). `level.c` MP block: matg sounds read at load (+0x164 / +0x5C), countdown + respawn preloaded and played, queue each tick, kill feed to the human. DEPARTURES: names Player / Bot N (HYPOTHESIS), score line in place of 'Hold BACK for score', no assists (SUPERSEDED: F15.e keeps assists, mp_record_assists; the Assists column stays, Lead 11-05), queue length = first permutation | `src/mp_hud.h`, `src/hud_game.c`, `src/level.c`, `src/level_mp.h`, `tools/assets/sfx_areas.py` (mp_hud_sound_tags: matg MP sounds 29 / 31 pinned, MP scenarios only, bake line KB / ms) | MP ELF +7.6 KB, heap +228 B, AICA estimate about 2 KB (measured at MP bake); campaign 0 (SH-4 identical) | announcer heard in S8 (dialogue stream); scoreboard not in v1 |
| S7 menus + launch (2026-11-03, CODED, needs MP bake + boot) | MP ELF only (`#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER`): main row MULTIPLAYER live (F-MP-GREY skip and faint draw stay in the campaign ELF), A -> `PAGE_MP` (menu.h `#define PAGE_MP ((menu_page_t)(PAGE_DEBUG + 1))`: the enum line is pinned, the campaign enum unchanged). Rows GAME TYPE (SLAYER / TEAM SLAYER; a new type takes its SCORE: 15 / 50, mp_variant_slayer), MAP (map_mp rows, CE titles), BOTS 0-7, TEAM (RED / BLUE; cursor skips it in SLAYER, drawn faint), SCORE 10 / 15 / 25 / 50, BOT SKILL EASY..LEGENDARY, START -> launch_level 17 -> main.c `disc_prompt_ensure(MAP_MP_FIRST + map)` then `level_multiplayer(..., type, team, bots, skill, menu_mp_score)`, error pop-up, back to PAGE_MP. menu_t + 28 B (7 ints, session only, HALOCFG unchanged 334 B). disc_prompt.c present(): a match map = `/cd/<folder>/<netgame>` (MIDSHIP in hangemhigh). MAP card: a hosted H2 arena (folder != id) adds "Some weapons swapped for their closest match." (no disc number: WHAT not WHERE, Cortana). Card double chevron fix on MP + FIREFIGHT after b1 boot approved (Lead) OpenCE: network setup interface/ui_widget_game_data_input_functions.c:2409 (map name), :2995 (teams); offline + bots = F15 DEPARTURE. Defaults 3 bots / NORMAL = HYPOTHESIS (her call). NOT coded: the arch_exec hop (campaign ELF row -> MP.BIN, MP ELF CAMPAIGN -> HALO.BIN, section 12): it changes the campaign ELF (menu.o / main.o), Lead call | MP ELF: menu.o +236 B text, menu_draw.o +1,948 B text+rodata, main.o +136 B, disc_prompt.o +80 B, bss +28 B; campaign menu.o 24,116 / menu_draw.o 51,944 / main.o 4,820 / disc_prompt.o 936 / controls_dc.o 1,452 / level.o 917,800: every section byte-identical (SH-4) | tests/mp_menu_test.c (test_mp_engine.test_mp_menu_page), tests/menu_overlap_test.c MP states (test_menu_overlap.test_no_overlap_multiplayer: 14,316 states, 0 problems), test_menu_order / test_menu_fuzz / test_outpost_share unchanged pins | MP bake (Note A) + boot |
| netgame items (2026-11-03, CODED, needs MP bake + boot) | `src/mp_items.h` (pure): Slayer spots = netgame equipment rows matching the game type (match_game_type), period = row spawn time, else collection's, else 30 s (game_engine.c:9068-9089, mp_engine.h mp_item_period), refill when game_time % period == 0 (start too), random_item weighted roll (:8802, seed_random_range random_math.c:202). level.c (MP ELF only): load_models adds one .pl row per spot after the map's own (mp_item_rows: kind 4 weapon / 3 equipment, the rolled object's model, no facing as the Xbox :8896-8899), so populate_pickups, residency, swap and drawing are the campaign's; mp_items_tick each game tick of a running match: a taken spot comes back (taken record dropped), a 2+ permutation collection rolls again, a grenade with 5+ players stays only on game_engine_remap_equipment's roll (:3037, :3093-3101). Paths -> object tags by name at load (tag index). export_weapons.py `mp_item_objects`: a multiplayer scenario's netgame objects join the weapons.bin items (CE MP palettes are empty; BG +11 items +176 B, HEH +12); solo weapons.bin byte for byte (a30 sha 81ce7d6e = built). ADAPTATIONS: an item still lying keeps its place, a partly used one its rounds (OpenCE: a fresh one replaces it each period); a resident pickup whose spot empties stays until the residency drops it; match seed, not the global one; bots do not pick up (bot DEPARTURE); 64 spots max (HEH 45 rows). Serial once a load: 'MULTIPLAYER items: N Slayer spots, K on the floor, U with no item or model on this map, D past 64 dropped', then 'N of M spots placed' on the first tick | MP ELF level.o +2,724 B text+rodata, bss 0; heap: match struct 12.7 -> 13.6 KB (+904 B), placements +164 B a spot (BG <= 35, HEH <= 45 rows: <= 7.4 KB + side arrays), 3 KB row buffer at load only; VRAM 0 (the item models are already in the MP map's models.pak: convert_models takes every mode tag); AICA 0 (pickup sounds as campaign); campaign level.o every section byte-identical (SH-4) | tests/mp_items_test.c (test_mp_engine.test_netgame_items, strict + DC math), LevelMatchWiring.test_netgame_items_wiring, MpItemObjects (retail ISO: BG objects, a30 none; skips without invader defs / HALO_XISO) | MP bake (weapons step) + boot: serial rows, items on the floor, taken weapon back after its period, grenade cut with 5+ players |
| S5 still owed (why) | announcer audible S8; bot grenades; arch_exec hop (post-boot) | - | - | - |
| exec image tool | `tools/mp_exec_image.py`, `tests/test_mp_exec_image.py` | PC only | 0 | objcopy-binary layout, base + entry 0x8C010000 asserted, 32 B pad; real ELF (11-01): 2,126,944 B = 1,039 sectors |

Damage hook mapping (Senior): victim / attacker -1 = the human = player slot 0; actor slot -> that bot's player index (level's table). Vehicle-rider damage through `vehicle_cause_damage` not credited (S9). The level calls `gameplay_mp_set` after every `gameplay_init` of a match and asserts `gameplay_mp_get() != NULL` before the first tick (debug).

`gameplay_mp_set(NULL)` sites: (1) `gameplay_init` sets `mp_match = NULL` (every level start: `campaign_begin_state`, level.c), so a stale hook never outlives a level; (2) S5 `level_multiplayer` calls `gameplay_mp_set(NULL)` at match end (before the postgame) and in its unload path, before freeing the team table it points at; (3) revert / restore: MP has no checkpoints (OpenCE: no game save in a game engine); the campaign snapshot never holds `mp_match`, and it is NULL outside a match, so a campaign revert sees campaign relations.

ADAPTATIONS (not DEPARTURE; bots stay only DEPARTURE):
1. `shz_powf` in the friendly bonus is within about 4 % of OpenCE's pow (game_engine.c:3529 game_engine_get_friendly_bonus, pow at :3495; rating then x sqrt(random)). SH4ZAM first; spawn pick may differ only when two starts rate within 4 %.
2. Kill credit ranks RAW damage (hook amount after attacker and difficulty scales, before shield / body split) where OpenCE records applied shield + body damage (units.c:6385 unit_record_damage). Attackers by object index (no player: falling, vehicle, world) are not recorded (OpenCE's object-index match not traced to a caller).
3. Bot nav graph is our bake (`mp_nav_bake.py`: flood fill over collision BSP, WALK / one-way DROP / TELEPORT links), not OpenCE data: CE MP maps carry no AI graph for bots. Part of the bot DEPARTURE, labelled ADAPTATION per Lead. S4b filters starts by match game type (OpenCE game_engine.c:3670 match_game_type) before the spawn rating.

## 11. B1 residency options (Lead asked before S3)

KOS here has `arch_exec` (kernel/arch/dreamcast/include/arch/exec.h) and no loadable-library loader.

| Option | Campaign resident text | Cost | Note |
|---|---|---|---|
| A. MP build is its own ELF: disc 3 `1ST_READ.BIN` built with MP code; disc 1/2 binary has MULTIPLAYER row + INSERT DISC 3 + `arch_exec` of disc 3's binary | about +0.5-1 KB (row, prompt, exec stub) | one more build target (`make MP=1`), ~1.6 MB read at menu time | recommended; disc 3 boots straight into same menu; CAMPAIGN from disc 3 asks disc 1 and execs its binary |
| B. One ELF, MP files at -Os | +18-25 KB -> about +14-19 KB | none | still needs an offset |
| C. Overlay loader | 0 + loader 4-6 KB | port a loader (KOS has none) | most work |
| D. Offsets found so far | -1,380 B (S2) | - | covers part of B |

## 12. B1 option A: arch_exec proof (Lead ask before S3) -- PARKED for v1 (Lead 2026-11-03)

**v1 boot route (Lead ruling 2026-11-03): no arch_exec hop in v1.** Disc 3's `1ST_READ.BIN` IS the MP ELF (built with `-DDCE_MULTIPLAYER=1`): disc 3 boots
straight to the title, MAIN > MULTIPLAYER is live there (S7: PAGE_MP, launch 17, level_multiplayer). Discs 1 and 2 boot the campaign ELF, whose MULTIPLAYER row
stays greyed (F-MP-GREY); the player reaches multiplayer by booting disc 3. The MP ELF's CAMPAIGN row is kept as is: it runs the campaign in the MP ELF with the
INSERT DISC prompt (the campaign code is the same source; disc 3 holds no campaign maps). Why: the campaign ELF's menu.o / main.o stay byte-identical until the b1
release image is boot-approved. The hop below (`MP.BIN` / `HALO.BIN`, Parity's PARITYTEST switch and test) is a post-boot change: tracker F15 keeps it owed.
Disc 3 staging then needs `1ST_READ.BIN` from the MP ELF (stage_discs.py disc3; `MP.BIN` / `HALO.BIN` not staged in v1).

Source read: KOS `kernel/arch/dreamcast/kernel/exec.c` (`arch_exec` = `arch_exec_at(image, len, 0xAC010000)`), `execasm.s` (trampoline), `init.c:328 arch_shutdown`, `thread/thread.c:1066` (kernel thread stack).

What `arch_exec(buf, len)` does, in order (CONFIRMED from source):
1. IRQs off; `dcache_wback_range(buf, len)`.
2. Copies the trampoline (14 words) into a buffer on the CURRENT thread's stack, fills src = buf, dst = 0xAC010000 (P2, uncached), count = len / 4, the boot stack pointer.
3. `arch_shutdown()`: dtors, WDT off, UBC off, `arch_auto_shutdown` (init.c:231): `snd_shutdown`, `hardware_shutdown` (maple, G2, cdrom), IRQ off, `timer_shutdown`, `pvr_shutdown`, fs shutdowns (iso9660, vmu, romdisk ...). Our own threads (music stream, loaders) must be stopped first: the menu exit already does that before a level.
4. Restores the boot SR / VBR / FPSCR, jumps to the trampoline: cache off + invalidated (CCR 0x808), forward word copy src -> 0x8C010000, r15 = boot stack, `jmp` to 0xAC010000. New binary runs its own KOS init from zero (cdrom, PVR, sound, heap).

RAM overlap (why it is safe):
| Region | Address | Overlap with copy 0x8C010000 .. +len? |
|---|---|---|
| copy destination | 0x8C010000 .. +about 1.6 MB | - |
| source buffer `buf` | heap, above current binary's .bss end (> 0x8C010000 + about 1.6 MB + bss) | may overlap only if new binary is larger than old text + data + bss. Forward word copy with dst < src is overlap-safe (each word read before any lower write reaches it) |
| trampoline buffer | kernel thread stack, `_arch_mem_top - THD_KERNEL_STACK_SIZE` = just under 0x8D000000 | no (16 MB top vs about 1.7 MB end). RULE: call from the main (kernel) thread only, never a worker (its stack is heap, could sit in the copy range) |
| trampoline code itself | runs from that stack buffer, cache off | no |
| boot stack restored | `_arch_old_stack` (top of RAM) | no |

What is loaded:
- Disc 3 holds `1ST_READ.BIN` (scrambled by mkdcdisc for the boot ROM) AND `MP.BIN` = plain image of the MP ELF (`tools/mp_exec_image.py`: objcopy-binary layout, asserts base + entry 0x8C010000 = KOS shlelf.xc LOAD_OFFSET, zero pad to a multiple of 32 so length / 4 drops nothing; the stager calls `check_image` on every staged copy). The scrambled one cannot be exec'd without a 2 MB descramble buffer, so a plain copy is staged. Disc 1 holds `HALO.BIN` (plain campaign binary) for the way back.
- MEASURED 2026-11-03 (current ELF of 11-01, PT_LOAD span): 2,126,924 B -> image 2,126,944 B = 1,039 sectors (not 1.6 MB). Disc 1 (`stage_discs.py --sizes`, main tree stage, read only): 342,310 sectors = 15.5 % free; + HALO.BIN 1,039 -> 343,349 = 15.2 % free, under the 392,850 release limit (49,501 sectors spare). Disc 3: + MP.BIN about 1,040-1,050 sectors (MP ELF a few KB larger). Single image: 641,464 sectors, no limit. NOTE: the same report shows disc 2 at 424,434 sectors, OVER the CD-R limit, on the stage as it stood mid release bake; not MP's (MP adds nothing to disc 2), flagged to Lead.
- Read: `fs_open("/cd/MP.BIN")`, `memalign(32, size)` buffer (2.03 MB), one read, close, `arch_exec`. Before exec (Parity condition 2): stop EVERY thread of ours (music stream, loaders, sfx), wait PVR render done (`pvr_wait_ready` / scene finished), finish VMU writes (autosave idle) and close every CD stream; from the main (kernel) thread only. Log once `MP EXEC: <n> B, heap free <m> KB` before the jump. Failure (malloc, short read, size % 32 != 0): the existing "Not enough memory" screen, back to menu, no exec. Heap at that point = level-start heap (HYPOTHESIS several MB; the row proves it).
- Nothing carries across exec (fresh KOS). Settings come from the VMU HALOCFG as on any boot (334 B, no new bytes). Disc 3 binary boots to same title / menu.

Disc swap path (release CD-R): MULTIPLAYER row -> `disc_swap_ensure` with present = `stat("/cd/MP.BIN")` (same INSERT DISC screen, same lid / B-cancel logic as campaign maps, `disc_prompt.c`) -> `iso_reset` -> read -> exec. Back: CAMPAIGN from disc 3 -> INSERT DISC 1 -> `/cd/HALO.BIN` -> exec.

Single image (emulator / GDemu, `disc_single_image()` = 1): one image holds all three discs' folders + `MP.BIN` + `HALO.BIN` at root. MULTIPLAYER row: no prompt (single-image rule), straight read + exec of `/cd/MP.BIN`; CAMPAIGN from the MP binary: exec `/cd/HALO.BIN`. Same code path as the real disc minus the prompt, so GDemu / Flycast single image test the exec too. 1ST_READ of single image = campaign build.

PARITYTEST switch (Parity condition 3): a PARITYTEST-only build flag `MP_EXEC_FORCE_SWAP=1` makes the exec path treat the disc as swapped (present = `stat("/cd/MP.BIN")` / `stat("/cd/HALO.BIN")` true, no prompt) so the two-disc exec path runs on a single image; release builds compile it out (source pin owed with S7). Parity runs the single-image round trip (campaign -> MP -> campaign) TWICE.

Parity test (PARITYTEST image, Lead builds; Flycast sparingly, no config left):
1. Release-style disc 1 + disc 3 CDI pair: boot disc 1, MULTIPLAYER, prompt shows; Flycast "Swap disc" to disc 3; A. Serial: `HEAPFRAG menu buffers: ...` then `EXEC HOP: /cd/MP.BIN <n> B` once, then the MP binary's boot banner. Menu up, pad works, music plays (sound re-init proof), VMU settings read.
2. From disc 3 CAMPAIGN -> INSERT DISC 1 -> swap -> campaign banner, a10 loads.
3. B at the prompt: back to menu, no exec, music back.
4. Single image: MULTIPLAYER -> no prompt -> MP banner; CAMPAIGN -> campaign banner.
5. Real hardware (her, later): same 1-3 on CD-R; GDemu single image 4.
Boot numbers owed (Parity condition 4): nav graph bytes per map in RAM (serial `MP NAV: <map> <nodes> nodes <links> links <bytes> B`), A* ms with 8 players (7 bots) worst frame, actor slots used vs GP_MAX_ACTORS 32, UPFAIL 0, Blood Gulch end-load heap >= 2 MB.
Unknowns (HYPOTHESIS until boot): `arch_auto_shutdown` leaves the GD drive in a state the new KOS `cdrom_init` accepts (KOS dcload / menu loaders rely on this); heap free at menu exec time.

### 12.1 MULTIPLAYER live on the main image: arch_exec cost and gates (2026-11-03, her ask; DOCS ONLY, no code yet)

Her ask: MAIN > MULTIPLAYER selectable on the main image (campaign `1ST_READ.BIN`), not only by booting disc 3. Route = the hop above: the campaign ELF reads the
plain MP image and `arch_exec`s it. The campaign ELF never links MP code (it stays `-DDCE_MULTIPLAYER=0`); it only gains the row, the read and the jump.
OpenCE has no hop (one Xbox binary, main_menu -> network_game): the hop is a Dreamcast ADAPTATION (RAM: one ELF with MP costs +18-25 KB resident, sec 11 B),
same row, same setup page after the jump. Tracker row owed with the code (DEPARTURE: binary hop + about 3-5 s black between menus, see Time).

Measured 2026-11-03 (sh-elf-size / readelf / nm on ELFs on disk; read only):
| ELF | Built | text | data | bss | PT_LOAD span | plain image (32 pad) | sectors |
|---|---|---|---|---|---|---|---|
| MP (`out/halo-dce-mp.elf`, the b3 PARITYTEST) | 11-03 | 2,144,608 | 15,488 | 1,770,612 | 2,167,436 B | 2,167,456 B (2,116.7 KB) | 1,059 |
| campaign (menus lane `out/halo-dce.elf`) | 11-02 | 2,105,440 | 15,484 | 1,771,060 | 2,128,552 B | 2,128,576 B (2,078.7 KB) | 1,040 |
The old 2.03 MB figure (ELF of 11-01) is stale: MP.BIN is 2.12 MB now and grows with each MP slice (F15.y +2,632 B, F15.c +836 B in level.o since). Gates
below use the MP.BIN size AT THE BUILD, not a fixed number.

RAM overlap with today's numbers (CONFIRMED by arithmetic): copy range 0x8C010000 .. 0x8C2212A0 (MP image); campaign .bss ends 0x8C3C80F4, the heap (source
buffer) is above it: 1.65 MB gap, no overlap at all (the forward-copy rule above is not even needed today). Trampoline on the kernel stack near 0x8D000000: no.

Cost table, campaign ELF (the main image's `1ST_READ.BIN`):
| Item | Bytes | Status |
|---|---|---|
| KOS `exec.o` + `execasm.o` (`arch_exec`, `arch_exec_at`, trampoline template) | 292 + 60 = 352 B text | MEASURED (sh-elf-size on the members of KOS `libkallisti.a`); not in the campaign ELF today (nm: 0 `_arch_exec`); `arch_shutdown`, `memcpy`, icache sync already linked |
| our stub: `stat` / `fs_open` / `memalign(32)` / one `fs_read` / close / size and pad check / one serial row / free + "Not enough memory" on failure / `arch_exec` | about 300-500 B text | HYPOTHESIS (every callee already linked; compile owed) |
| menu: row live (drop F-MP-GREY cursor skip menu.c:1481 and faint draw menu_draw.c:707), launch id for the hop in main.c | about -150 .. +100 B | HYPOTHESIS (the grey code goes, a launch case comes) |
| disc prompt (`disc_swap_ensure`, `disc_prompt.c`) | 0 B | reused as is |
| .data / .bss | 0 B | no new static; the buffer is heap, freed on failure, gone with the jump on success |
| **total resident text** | **about +0.5-0.9 KB** | gate 3 below: <= +1 KB |
Campaign heap at every map end load: minus the same 0.5-0.9 KB (text). VRAM 0, AICA 0 (nothing resident; `pvr_shutdown` / `snd_shutdown` at the jump, the MP ELF
inits both from zero). VMU 0 bytes (HALOCFG 334 B read again on the MP boot).

Cost at the row (transient, not resident): one heap block of MP.BIN size (2,116.7 KB today), only between A on the row and the jump. Heap at the menu MEASURED:
b12 free 7,224 / 7,384 KB at every menu (docs/archive/build/RESOURCE_AUDIT_b12.md); worst `largest` measured 3,576 KB (G1, the fragmented menu after the a10
tunnel reload, PERF_NOTES `HEAPFRAG menu buffers: free 11452 KB, largest 3576 KB`). So even the worst measured menu has 1,459 KB over today's image. HYPOTHESIS
until the row prints it for the b-image that ships.

Disc cost:
| Image | Adds | Note |
|---|---|---|
| main single image (emulator / GDemu) | `MP.BIN` 1,059 sectors (2.07 MB) + `HALO.BIN` 1,040 sectors (2.03 MB) for the way back | no size limit |
| CD-R release disc 1 | `HALO.BIN` 1,040 sectors | 49,501 sectors spare measured (sec 12) |
| CD-R release disc 3 | `MP.BIN` 1,059 sectors next to its own `1ST_READ.BIN` (scrambled copy cannot be exec'd) | disc 3 total vs 392,850 limit: stager check owed |
| disc 2 | 0 | already over the limit mid release bake (sec 12 note), not MP's |

Way back (CAMPAIGN on the MP ELF's main menu): **R1 chosen, her ok 2026-11-03, Lead call** (exec HALO.BIN back, +2.03 MB disc, campaign memory untouched). R2 dropped. The two options as weighed:
| Option | Cost | Risk |
|---|---|---|
| R1 (recommended): exec `HALO.BIN` (same stub, MP ELF has it too) | +2.03 MB disc; one more hop (about 3-5 s) | campaign always runs in the campaign ELF: every campaign heap / UPFAIL gate already measured stays true |
| R2: run the campaign in the MP ELF (v1 ruling for disc 3) | 0 disc | MP ELF has +38,884 B span over the campaign (table above, two trees, so about): every map end-load heap about 38 KB lower; a50 / c40 end-load 2 MB gates would need re-measuring in the MP ELF. Not recommended for the main image |

Time (HYPOTHESIS, the row measures): read 2.07 MB (GD-ROM about 1-2 s, CD-R slower), KOS shutdown + new boot + title assets about 2-3 s. Black screen
between; the existing INSERT DISC / loading screen covers the read on the CD-R set, single image shows a "Loading" frame before the read (existing screen).

Gates for Lead / Parity (all four must hold on a PARITYTEST image before the main image ships the live row):
1. **Heap at the row**: CODED 2026-11-04 as the `HEAPFRAG menu buffers: free <m> KB, largest <l> KB` row that `release_menu_buffers()` prints in main.c's shutdown just before the hop (no second probe: gate 3 bytes), then `EXEC HOP: /cd/MP.BIN <n> B` (not `MP EXEC:`: gate 2 forbids `MP ` strings in the campaign ELF); PASS if `largest >= MP.BIN + 128 KB`
   (2,245 KB today). Read only after `release_menu_buffers()` (frees the 64 KB fill buffer + credits) and the title music stream stop. Under it: the existing
   "Not enough memory" screen, back to the menu, no exec (never a half read). Rows: see the CODED note above.
2. **No mp_ symbol in the campaign ELF**: stager check `sh-elf-nm <campaign ELF>` lines matching ` _mp_` = 0 AND `strings` lines starting `MP ` = 0.
   MEASURED today: campaign ELFs (menus lane 11-02, b3 lane 11-02) 0 and 0; MP ELF 29 and 3 (so the check sees them). `_arch_exec` = 1 expected in both ELFs
   after the change.
3. **Campaign resident text <= +1 KB**: `sh-elf-size` text of the campaign ELF vs the BUILDS row before the change, same tree otherwise; .data and .bss
   delta 0. Over 1 KB: BACK.
4. **GD state after `arch_auto_shutdown` = P0 on the boot sheet.** Source read (KOS `hardware/cdrom.c`): `cdrom_shutdown` (:822) only removes the vblank
   handler and the G1 DMA IRQ hooks; it does not reset or stop the drive. The new binary's `cdrom_init` (:764) sees the G1 bus protection already passed
   (skips the 2 MB BIOS re-read), calls `syscall_gdrom_init` (`hardware/syscalls.c:158`) and `cdrom_reinit` (:326). CONFIRMED: no KOS step leaves the
   drive locked. HYPOTHESIS: a CD read or CDDA command still in flight at the jump is abandoned mid transfer, so the stub runs only with every stream
   closed and the drive idle (music stream stopped, no loader thread; `cdrom_get_status` not busy). Boot sheet P0: real GD-ROM drive, GDemu, Flycast; three
   round trips each (campaign -> MP -> campaign), then a10 loads and a Blood Gulch match starts; serial both boot banners, no `Texture upload failed`, UPFAIL 0.
Also on the sheet (not gates): settings changed in OPTIONS before the hop survive (HALOCFG written first if dirty, else HYPOTHESIS they are lost), pad and
VMU found after the hop, music plays (AICA re-init proof).

Not changed by this: OpenCE gameplay (the MP ELF is the same code as disc 3), FIREFIGHT / OUTPOST / campaign rows, a10 F78/F82 (no level.c change in the
campaign ELF: level.o stays byte-identical; menu.o / main.o change).

## 13. Disc 3 PARITYTEST boot prep (2026-11-03, Lead ask; after the release image, Note A)

What a Disc 3 PARITYTEST image needs, in order. Times and CPU are ESTIMATES (no MP map was ever baked; the BUILD.md numbers are campaign maps): measure on the run.

| # | Step | Command / owner | Output | Estimate |
|---|---|---|---|---|
| 1 | Clean tree on feature/multiplayer, release image done (Note A), main tree not baking | Lead | - | - |
| 2 | MP map bake, both CE maps AT ONCE (Numba build Python, all cores; never with another bake) | `build_map.py --map bloodgulch` + `--map hangemhigh` (MP steps: netgame after map-info, mp-nav after collision; Midship's netgame-midship / mp-nav-midship last in hangemhigh) | assets_build/<map>/ incl. mpgame.bin, mpnav.bin, weapons.bin (+ netgame items, mp_item_objects), models.pak, sfx (MP HUD pins 29 / 31) | 25-40 min wall, CPU 100 % all cores (impostors 3-4 min a map, chunk-vis about 4 min on an outdoor BSP, rest minutes) |
| 3 | MIDSHIP arena BSP staged into hangemhigh's bsp/ | `build_map.py --map hangemhigh` (stage_mp_hosted calls stage_h2_arena; first run `convert_h2bsp.py` for midship, lockout and cyclotron into assets_build/h2/<name>) | bsp/midship + mpgame_midship.bin, mpnav_midship.bin | 2-5 min |
| 4 | Check the bake rows before staging | Parity | 'MP HUD sound row 29 / 31' KB / ms lines, export_netgame_h2 item count, mp_nav_bake node counts (<= 512) | 5 min |
| 5 | Stage disc 3 | `tools/stage_discs.py` (disc3 = MP folders + root files of root_on_disc(name, 3)) | DEST/disc3 | < 2 min, disk only |
| 5b | One real self-check of the staged disc 3, before the image | Parity: `python tools/verify_build_inputs.py assets_build/discs/disc3 --cdi <the -PARITYTEST name>` (mp-disc runs it too, but read its rows first). Its checks were written for discs 1-2: MAPS / DISC_OF hold no MP map, so the stale-stage check (2) skips the MP folders; read what it says about the root (gallery, devmode, story_art) and note what it does not cover for an MP folder (tracker row if a check is owed) | pass / fail rows | < 1 min |
| 6 | MP ELF build: every TU with `-DDCE_MULTIPLAYER=1`, own object dir (level, gameplay, map, hud_game, menu, menu_draw, main, disc_prompt differ) | `make mp-elf` (mk/mp.mk, CODED 2026-11-03, dry-run tested: build/mp/, the campaign's command line per object + `-DDCE_MULTIPLAYER=1`, COLD_OBJS -Os list derived, SERIAL_VERBOSE 1; the Makefile's one change is its last line `-include mk/mp.mk`) | out/halo-dce-mp.elf -> disc3 1ST_READ.BIN (v1 boot route, section 12) | 3-6 min (level.c the long one); build/mp/ about the size of build/ |
| 7 | PARITYTEST CDI from disc3 | Lead: `make mp-disc` (MP_DISC_ASSETS default assets_build/discs/disc3; MP_CDI_OUT default `halo-dce-v<M.m.p>-b<N>-PARITYTEST.cdi`, refuses any other name or an existing file; devmode, verify_build_inputs, scrub, mkdcdisc -n "HALO DCE MP" -s HALODCE001), never to testers | one CDI | 2-5 min |
| 8 | Flycast boot, sparingly, no config left | Parity | serial log | 20-30 min play |

Shell: run `make mp-elf` / `make mp-disc` (and `make mp-clean`: the MP objects, .d files, MP serial stamp and MP ELF only, never a CDI) from an MSYS2 shell (tools/build-game.ps1) or from Windows Python / PowerShell, never from Git Bash: two msys runtimes, MSYS2's make started from Git Bash loses its arguments and environment (2026-11-03).
Before step 2: the Lead merges feature/release-0.5.5 into feature/multiplayer after the b1 release image (clean tree), so the MP ELF carries Tier 1/2 and the b1 data.
First MP bake (2026-11-03): Blood Gulch 105 s. Hang 'Em High stopped at build_map's player body check: 'body rig map (DCAR) key 0x498 not in anims.pak'. convert_anims pairs a model with its graph only through the biped palette / BIPEDS / actor palette; Blood Gulch's biped palette names the cyborg (151 -> 160), Hang 'Em High's is empty, so model 1176 had the graph but no rig map (the human's body and the bots, actor_body = cyborg_mp). Fix (Lead call: Option B, convert_anims.py untouched because it is a gallery input, GALLERY_SOURCES): `tools/assets/mp_anims.py`, the MP maps' anims step, runs convert_anims.main with `mp_player_unit_pairs` added to its first pairing pass; it pairs the matg `multiplayer information` unit's model with its graph for a MULTIPLAYER scenario only (OpenCE game/players.c:1448-1454 player_spawn: game_engine_running -> multiplayer_information[0].unit, else player_information.player_unit), setdefault, the palette's pair wins; a solo scenario returns {} and the campaign maps run convert_anims.py as before (anims.pak of BG and HEH byte-identical to the first in-tool fix; tests/test_mp_disc3.py MpPlayerUnitPairs + MpPlayerUnitPairsRetail: a10 / a30 / c10 {}, BG {151: 160} already in its palette, HEH {1176: 1185}). Same bake: MIDSHIP's plasma pistol row had no weapons.bin item (hangemhigh's netgame names none): export_weapons.mp_hosted_item_tags adds the CE swap targets (export_netgame_h2.H2_TO_CE) a host map's tags hold (HEH weapons.bin +16 B, 13 items); stage_map left midship.h2bm off the disc and level.c loaded a Halo 2 arena's textures in FIREFIGHT only: build_map.stage_mp_hosted stages it as stage_h2_arenas does (and raises on a missing / failed stage), h2_arena_textures_prepare also runs in a match (MP ELF only). Item cost measured (F15): RAM 331 / 356 / 137 KB, VRAM 501 / 533 / 264 KB gross (BG / HEH / MIDSHIP).

Boot checks for Parity (serial rows each once a load / match):
- Menu: disc 3 title, MULTIPLAYER live, rows wrap, TEAM skipped in SLAYER, START loads, B back (S7).
- `MULTIPLAYER <map>: Slayer|Team Slayer ..., N bots skill S, score K, M Slayer starts, nav B, match B, RAM free KB, VRAM free KB`; end-load heap >= 2 MB (review gate), UPFAIL 0, VRAM free over reserve.
- `MP bot variant linked` (not 'NOT linked ... rebake'); `MULTIPLAYER sounds: ... resident`; 3-2-1 countdown + respawn sound; kill lines and 'Rejoin in N' (S6).
- `MULTIPLAYER items: N Slayer spots, K on the floor, 0 with no item or model, 0 past 64 dropped` and `K of K spots placed`; a taken weapon back after its period; with 5+ players some grenade spots empty (remap roll).
- Midship: swapped weapons on the floor (CE stand-ins), its Slayer spot count non-zero (HYPOTHESIS: Halo 2 game type values match CE's in export_netgame_h2).
- 7 bots x 4 rays on Midship: worst frame under the Hitch cap 40 ms (Junior measures), A* ms, actor slots vs 32.

## 14. Build content profiles: CAMPAIGN + OUTPOST, MULTIPLAYER, or BOTH (her ask 2026-11-03; PLAN, no code)

Her ask: the builder / launcher lets a person build (a) Campaign + Outpost only, (b) Multiplayer only (disc 3, no campaign / outpost), (c) both, sharing
assets. Why: emulator / GDemu people who skip one half should not store it; GD-ROM people burn only the discs they want. The menu rows stay: a row whose
content is not built shows a warning (multi-disc: change disc; single image: not on this image). No gameplay change, OpenCE untouched (build + menu only).
Sizes in MB as `stage_discs.py --sizes` prints them (MiB, mkdcdisc sector model). Status of every number is in its row.

### 14.1 What exists now (read 2026-11-03)
| Piece | Does now | Profile gap |
|---|---|---|
| launcher/launcher.py | one key PLAY_MODE (emulator / gdemu / gdrom, `MODES` :110). `build_steps` (:1098): Cortana prep, menu audio, menu graphics, build-game.ps1; gdrom adds `stage_discs.py` + `make disc` for disc 1 and 2 only. `built_images` (:1156): one numbered image, or halo-dce-disc1/2.cdi. `build_problem` (:1064) needs a10/map.bin for gdrom, refuses old disc folders / images (never deletes) | no content key; never builds MP maps, disc 3 or the MP ELF |
| tools/build-game.ps1 | with `disc` in MakeArgs always runs `build_map.py --all` (campaign maps but a10) + a10 bake / restage, gallery.pak, `make disc` | campaign always; no MP path |
| tools/assets/build_map.py | `--all` = BUILDABLE (campaign only, :120); MP maps only by `--map <name>`; `--stage --disc 3` stages MP folders; a10's stage (stage_alpha_maps) = campaign maps + credits + story art | MP bake is manual |
| tools/stage_discs.py | splits assets_build/disc into disc1 / disc2, and disc3 when an MP map.bin is staged (`release_discs` :144); disc 3 gets every root file but the one-disc songs, no ffmusic/. `stage_exec_image` (:154) ready for MP.BIN / HALO.BIN, not called yet | no profile; disc 3 carries OUTPOST's two songs (71.7 MB) and story_art.pak (2.8 MB) it never needs |
| mk/mp.mk | `mp-elf` (out/halo-dce-mp.elf), `mp-disc` (disc 3 CDI, name MUST end -PARITYTEST, refuses an existing file), `mp-clean` | no player MP image target |
| src/disc_prompt.c :82-93 | SINGLE-IMAGE RULE: single image = all 10 campaign maps present ("no marker file, no compile flag") | an MP-only single image has no campaign map: it would read as release disc 3 and ask INSERT DISC 1 on a GDemu (wrong: her text says "not on this image") |
| Makefile :170, mk/mp.mk :74 | mkdcdisc with default data-track padding (pads to 74 min = 333,000 sectors) | MP-only image padded: the b3 PARITYTEST disc 3 is a 740 MB CDI for 168.6 MB of data |

### 14.2 Sizes per profile (MB)
MEASURED: main stage (assets_build/disc, 11-03 release bake, no MP): single 1,212.5 MB data, 1,252.9 MB disc (CDI file b1 1,447 MB); disc 1 668.6, disc 2
829.0 (OVER the CD-R limit, not MP's, flagged before). MP stage (this worktree, 2 maps): bloodgulch 18 MB, hangemhigh 18 MB (Midship / Lockout / Cyclotron
inside), disc 3 root 133.4 MB of which OUTPOST songs 71.7 MB + story_art 2.8 MB. MP.BIN 2.07 MB, HALO.BIN 2.03 MB (sec 12.1).
HYPOTHESIS: 13 CE match maps at about 18 MB each = about 234 MB (range 150-330; each bake prints its own).

| Profile | Single image (emulator / GDemu) | GD-ROM (CD-R) | Saved vs BOTH |
|---|---|---|---|
| (a) CAMPAIGN + OUTPOST | today's image: 1,252.9 MB (+0 MB; no MP.BIN) | disc 1 + disc 2 (668.6 + 829.0) (+ HALO.BIN 2.03 on disc 1, see 14.4) | single about 238 MB (MP maps + MP.BIN + HALO.BIN); GD-ROM one CD-R not burned (disc 3) |
| (b) MULTIPLAYER | about 295 MB data (root 58.9 trimmed + 234 maps + 2.1 1ST_READ); 654 MB disc / about 740 MB CDI with today's padding, about 300 MB with mkdcdisc `--no-padding` | disc 3 only, padded to 654 MB on the CD-R (padding kept: real drive speed) | single about 1,195 MB (no padding) or about 835 MB (padded); GD-ROM two CD-Rs not burned |
| (c) BOTH | about 1,491 MB disc (1,252.9 + 234 + MP.BIN 2.07 + HALO.BIN 2.03) | discs 1, 2, 3 | - |
Bake time saved (HYPOTHESIS, the bake prints its own): (a) skips 13 MP map bakes (Blood Gulch 105 s measured; all 13 about 25-40 min wall); (b) skips
`--all` + a10 (the long part of a build, hours).

### 14.3 Shared asset set (built once, every profile)
Menu boot files: fonts.pak, dossier_fonts.pak, *.pcm sounds, music.dat (24 MB title music), scene.bin, logo.argb, logo_title.argb, difficulty.argb,
devmode.bin. Extras that are rows on both ELFs' main menu: gallery.pak + gallery_shadow_proxy.pak + gallery_h2sky.bin (DREAMCAST MAGIC), DISCOGRAPHY songs
(dce_*.dcm, gallery_*.dcm; one-disc split unchanged on GD-ROM). Inputs both need: HALO_XISO and HALO2_XISO (MP: Midship / Lockout / Cyclotron and the female
death voice come from Halo 2). Campaign-only: a10..d40, FIREFIGHT hosts + ffmusic/, story_art.pak, OUTPOST songs, credits.dcm + credits_art.pak (made from the
credits map, a campaign map). MP-only: the 13 MP folders, MP ELF. On (b) the CREDITS roll plays silent over its drawn backdrop (stage_credits' existing
fallback) unless the row is hidden: Lead call. Cortana prep step (h2_cortana.py --prepare-map): campaign Cortana; (b) skips it (HYPOTHESIS: no MP reader, check owed).

### 14.4 The arch_exec hop per profile (sec 12.1 R1)
| Profile | 1ST_READ.BIN | MP.BIN | HALO.BIN | MULTIPLAYER row | CAMPAIGN / OUTPOST / FIREFIGHT rows |
|---|---|---|---|---|---|
| (a) single | campaign ELF | no | no | `stat("/cd/MP.BIN")` fails -> "MULTIPLAYER is not on this image" | live |
| (b) single | MP ELF | no | no | live (setup page) | no HALO.BIN / maps -> "CAMPAIGN is not on this image" (same for OUTPOST, FIREFIGHT, THEATRE) |
| (c) single | campaign ELF | yes | yes | exec MP.BIN, no prompt | live; from the MP ELF exec HALO.BIN |
| GD-ROM disc 1 / 2 | campaign ELF | - | disc 1 | INSERT DISC 3 (existing prompt, B back), then exec /cd/MP.BIN | live |
| GD-ROM disc 3 | MP ELF | yes (for the hop from disc 1) | - | live | INSERT DISC 1, then exec /cd/HALO.BIN |
Recommend: GD-ROM discs are the SAME in every profile (HALO.BIN on disc 1 and MP.BIN on disc 3 always, 2 MB each): a person who burns (a) today and (b)
later gets a working three-disc set; nothing is re-burned. Single images differ per profile.
Until F15.exec lands (code + PARITYTEST + her boot), (c) single = campaign image with the MP row warning + a separate MP image; and (b) ships only after
her MP boot approval (mp-disc stays -PARITYTEST until then).

### 14.5 Single-image rule (the one engine change, both ELFs, small)
Now: single = all 10 campaign maps present. (b) breaks it (no campaign map, yet one image). Options:
| Option | Cost | Note |
|---|---|---|
| S1 (recommended): stager writes one root marker `image.bin` (16 B: magic, content bits campaign / mp, single 1 / release 0); `disc_single_image` = marker says single, else the old presence rule | about +100 B text each ELF (HYPOTHESIS), 1 sector disc, RAM 0 | old images (no marker) behave as now; release discs carry `single 0` |
| S2: read the ISO volume label (mkdcdisc -n) from the PVD | about +300 B, a raw sector read at boot | more code, label is free text |
| S3: MP ELF only: single = all MP maps AND a10 missing ... | 0 B | cannot tell (b) from a lone release disc 3: wrong prompt on one of them |
Campaign ELF campaign level.o identical under S1 (disc_prompt.o / main.o change only); a10 F78/F82 untouched.

### 14.6 Menu warning (player text: what, not where)
Single image: "%s is not on this image" (the gallery's existing note, level.c:35994): "MULTIPLAYER is not on this image" (32 chars), "CAMPAIGN is not on this
image". Multi-disc: the existing INSERT DISC N screen (disc_prompt.c), B back to the menu, no new text. The row stays selectable and drawn normal (F-MP-GREY
grey look goes when the row is live on the campaign ELF: her F-MP-GREY row changes, her say). Cortana + Parity review the look (menu rule).

### 14.7 PLAY_MODE interplay
New launcher key `BUILD_CONTENT` = campaign | multiplayer | both, orthogonal to PLAY_MODE (3 x 3). Default campaign (today's build, MP not released) until her
MP approval, then both (Lead call). CD-R cuts stay gdrom-only (docs/BUILD.md); MP adds no cut. Padding: emulator / gdemu single images get mkdcdisc
`--no-padding` only for (b) (a and c are past 74 min, unpadded today, byte-identical); HYPOTHESIS GDemu load speed does not care (SD card, no seek), her check.
Stage record: content kept in a PC-only record next to the stage (assets_build/stage_content.json, never on the disc), so a switch is seen: a switch that
would leave other-profile files in a staged folder refuses with "move <folder> to the Recycle Bin, then build again" (the launcher's existing gdrom
pattern, launcher.py:1082-1085); per-profile stage folders (assets_build/disc = a/c, assets_build/disc_mp = b) so (a) <-> (b) never collide.
Image names: launcher builds `halo-dce-v<M.m.p>-b<N>.cdi` (a), `...-b<N>-mp<0.NN>.cdi` (b), `...-b<N>-full-mp<0.NN>.cdi` (c); GD-ROM halo-dce-disc1/2/3.cdi. VERSIONING.md
change = Lead. Launcher checklist: "What to build" step with the size per choice in MB, burn step says how many CD-Rs (2, 1 or 3).

### 14.8 Work list (when Lead / her say go; lanes)
1. launcher.py: BUILD_CONTENT key, setup question, checklist step, build_steps / built_images / build_problem per (mode x content) (MP lane).
2. build-game.ps1: `-Content` switch: campaign bake only for a / c, MP maps (`build_map.py --map` x 13, at once, Numba) for b / c (MP lane; Lead approves).
3. build_map.py: `--mp-all` (all MP_MAPS), stage to the profile folder (MP lane).
4. stage_discs.py: content argument; disc 3 root without OUTPOST songs / story_art (74.5 MB) = Lead call (her songs in DISCOGRAPHY on disc 3?); MP.BIN /
   HALO.BIN staged with stage_exec_image; marker image.bin (MP lane).
5. mk/mp.mk: player MP image target (non-PARITYTEST name) after her MP approval; `--no-padding` for (b) single (MP lane, Lead).
6. disc_prompt.c S1 marker + menu warning (Senior / MP, Parity review); F15.exec hop (sec 12.1) for (c).
Tests: test_launcher (9 mode x content combos: steps, image names, problems; default campaign = today's steps byte for byte), test_stage_discs (plan per
profile: (a) no disc 3 / MP.BIN, (b) disc3 root set, (c) MP.BIN + HALO.BIN; refuse a mixed stage), test_disc_swap + disc_swap_test.c (marker: single /
release / missing = old rule), test_mp_makefile (make disc / all unchanged), menu warning length <= 60 and no disc number on a single image, verify_build_inputs
(the marker matches the staged content), test_no_local_paths.
