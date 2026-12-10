# MP_SETTINGS_INVENTORY: every custom-game setting of OpenCE (Parity, 2026-11-04, design rule via Lead)

Source: OPENCE_SOURCE. UI handlers `interface/ui_widget_event_handler_functions.c` (spinner index -> value; the Xbox editor writes a "playlist profile" = game_variant), `game/game_engine.h:65-169` (struct universal_variant, per-engine variants, game_variant_options), `game/game_engine.c:6152-7028` (the 26 retail builders = default values), `game/game_engine.c:4257` (options default). C = read in source. H = hypothesis. UI wording: the ui.map strings are NOT in the source tree, so labels below are my short names from the handler's own spinner names (the quotes in its error strings); wording is for Gouache + Scholar to write (H for exact Xbox text).
Spinner index order: where a handler maps index 0 to the "on" value the list reads ON, OFF (C by the mapping); the order of other lists = the case order listed.
Group = the editor screen: PLAYER (playlist_profile_change_player_options :5547), ITEM (:3590), INDICATOR (:3700), and one RULES screen per game type (CTF :3770, RACE :3860, KING :3935, SLAYER :3985, ODDBALL :5420). PC-only extras (game_variant_options, "port: the PC version's gametype options that the Xbox's variant has not", game_engine.h:139-169) are marked PC.

## 1. Fields every game type has (PLAYER / ITEM / INDICATOR screens)

| # | Field | CE group | Spinner list (index -> value) | Default (builders) | Applies | Port today (mp_variant_t) | State bytes | Engine reads it |
|---|---|---|---|---|---|---|---|---|
| 1 | Number of lives | PLAYER | 0 -> unlimited(0), 1 -> 1, 2 -> 3, 3 -> 5 (profile+0x38) | 0; Elimination 1; Endurance 5; Invasion 5 | all | MISSING | 1 | game_engine.c:1111-1161 remaining lives = lives - deaths; game_engine_player_is_out_of_lives (:2325, :2600) stops respawns; game over when a side is out (Elimination) |
| 2 | Maximum health | PLAYER | 0.5, 1.0, 1.5, 2.0, 3.0, 4.0 (float x) | 1.0; Iron CTF 2.0 | all | HAVE (health float) | 4 | unit max health at spawn; shields separate |
| 3 | Shields | PLAYER | 0 -> shields ON (clears no_shields bit 0x8), 1 -> OFF | on | all | MISSING | 1 bit | game_engine.c:3116, :5284 has_shield; HUD shield bar |
| 4 | Respawn time | PLAYER | 0, 150, 300, 450 ticks = 0 / 5 / 10 / 15 s (profile+0x30) | Slayer 0, Team Slayer 300, CTF 300, King 150/0/300, Oddball 150 | all | HAVE (respawn_time) | 4 | game_engine_should_spawn_player gate |
| 5 | Respawn time growth | PLAYER | 0, 150, 300, 450 ticks (profile+0x2C) | 0; Snipers 150; Endurance 300 | all | HAVE | 4 | added per death (consecutive) |
| 6 | Odd man out | PLAYER | 0 -> ON, 1 -> OFF | OFF; Endurance ON | all | MISSING | 1 | game_engine_player_is_odd_man_out :5717: a dead player without unit waits (spectates) while the game goes on |
| 7 | Invisible players | PLAYER | 0 -> ON (sets always_invisible bit 0x10), 1 -> OFF | OFF; Phantoms ON | all | MISSING | 1 bit | game_engine.c:3121, :4062 (camouflage on spawn) |
| 8 | Suicide penalty | PLAYER | 0, 150, 300, 450 ticks (profile+0x34) (row only shown when the screen has it, `if (list_item)`) | Slayer 300, King 150, Pro 450 | all | HAVE (suicide_penalty) | 4 | respawn delay added after a suicide |
| 9 | Infinite grenades | ITEM | 0 -> ON (flag 0x4), 1 -> OFF | OFF | all | MISSING | 1 bit | game_engine.c:3715 game_engine_infinite_grenades: no grenade count drop |
| 10 | Vehicle set | ITEM | 0 default, 1 none, 2 warthog, 3 ghost, 4 tank (profile+0x48; enum _game_engine_vehicles_*) | warthog (Oddball none) | all | MISSING | 1 | game_engine.c:7500, :7759 which map vehicles exist (race spawns by this set) |
| 11 | Weapon set | ITEM | 0 normal, 1 pistols, 2 assault rifles, 3 plasma weapons, 4 sniping, 5 no sniping, 6 rocket launchers, 7 shotguns, 8 short range, 9 human, 10 no grenades (profile+0x44; PC adds 11 covenant, 12 classic, 13 heavy) | normal; Rockets 6; Snipers 4 | all | MISSING | 1 | game_engine.c:3128, :7807, :9148 which item collection / weapon each map spot gives |
| 12 | Starting equipment | ITEM | 0 -> the map's (clears generic bit 0x20), 1 -> generic (pistol + AR + grenades by the engine) | map's; Pro / Rockets / Snipers / Team Oddball generic | all | MISSING | 1 bit | game_engine.c:9339 equipment at spawn |
| 13 | Radar display (goal radar) | INDICATOR | 0 motion tracker, 1 nav point, 2 none (profile+0x24) | Slayer: motion tracker; King/CTF/Oddball/Race: nav point; Accumulation none | all | PARTLY (motion_sensor) | 1 | game_engine.c:5462, :5768 (tracker shows), :5795 (nav points); mp_nav |
| 14 | Other players on radar | INDICATOR | 0 -> ON (bit 0x1 draw object in motion sensor), 1 -> OFF | ON (most); Phantoms/Rockets/Snipers/Juggernaut off | all | HAVE (motion_sensor) | 1 bit | motion sensor draws the unit blips |
| 15 | Friends on screen | INDICATOR | 0 -> ON (bit 0x2 allow friendly navpoints), 1 -> OFF | ON | team games | HAVE (friendly_navpoints) | 1 bit | game_engine.c:5439; HUD teammate markers |
| 16 | Teams | each RULES screen | 0 -> ON, 1 -> OFF (profile+0x1C) | per type | Slayer, King, Oddball, Race (CTF always teams) | HAVE (teams) | 1 | team_index of players, team score |
| 17 | Score to win | each RULES screen | per type, see section 3 (profile+0x40) | per type | all | HAVE (score_to_win) | 4 | ends the game |

PC extras (game_variant_options, 28 bytes in OpenCE; defaults :4148):

| # | Field | Values | Default | Port today | State | Engine reads |
|---|---|---|---|---|---|---|
| 18 | Time limit | minutes, 0 none | 0 | HAVE (time_limit_min) | 2 | game_engine.c:1169, :5578 ends the game, warning at the end |
| 19 | Friendly fire | 0 on, 1 off, 2 shields only, 3 explosives only | on | PARTLY (bool friendly_fire) | 1 | game_engine_friendly_damage :7654 |
| 20 | Friendly fire penalty (betrayal) | seconds added to a team killer's respawn | 0 | HAVE (betrayal_penalty) | 4 | :5097 |
| 21 | Vehicle respawn time | seconds, 0 never (Xbox) | 0 | MISSING (F15.v respawn question) | 2 | :4725 |
| 22 | Auto team balance | on/off | off | MISSING | 1 | :5055 teams joining |
| 23 | Radar players | 0 all, 1 friends, 2 none | by motion sensor bit | MISSING | 1 | :5308 |
| 24 | Vehicle set per team + counts per vehicle (Warthog, Ghost, Scorpion, Rocket Warthog, Banshee, Gun Turret), set 0xFE = PC placements, 0xFF custom | | set = variant's | MISSING | 2 + 8 | :7628-7759 |
| 25 | Loadout: category (weapon set) or custom primary + secondary (none, random, AR, pistol, shotgun, sniper, rocket, plasma pistol, plasma rifle, needler) | | category; AR + pistol | MISSING | 3 | spawn weapons |
| 26 | No map weapons (map spawns off; for loadout none melee only) | on/off | off | MISSING | 1 | item spawns skipped |

## 2. Map-level settings the menu sets (C, derived from rows 10-12, 21, 24-26)
Weapons on the map: the weapon set re-picks what each weapon spot gives (row 11) and PC "no map weapons" turns them all off (row 26; grenades and powerups stay). Vehicles: vehicle set (10) picks which vehicle objects exist (none = no map vehicles: Oddball default), respawn after N seconds (21). Equipment/powerups: start equipment (12). Time vs score: both end the game, whichever first (18 + 17). The map list itself (which maps offer which game type) is the map's start/flag data: Race needs race-track flags, King hill flags, CTF flag flags, Oddball ball spawns (measured 11-04: every CE multiplayer map has them; Midship has no hill flag).

## 3. Game type rules (RULES screens), values and defaults

| Type | Row | Spinner list | Default by variant |
|---|---|---|---|
| SLAYER (:3985) | death bonus | 0 ON, 1 OFF (no_death_bonus inverted) | on; Phantoms/Slayer Pro off |
|  | kill in order | 0 ON, 1 OFF | off; Phantoms on |
|  | kill penalty | 0 ON, 1 OFF (no_kill_penalty inverted) | on; Phantoms/Pro off |
|  | kills to win | 5, 10, 15, 25, 50, 75, 100, 150, 200, 250, 500 | Slayer 15, Team 50, Elimination 25, Phantoms 10, Endurance 10, Rockets 25, Snipers 15, Pro 25 |
|  | teams | ON/OFF | Team Slayer ON |
| KING (:3935) | moving hill | 0 ON, 1 OFF | off; Crazy King, Team King ON (moves every 1800 ticks = 60 s) |
|  | score to win | minutes 1, 2, 5, 10, 15 | 2 |
|  | teams | ON/OFF | Team King ON |
| ODDBALL (:5420) | trait with ball | 0 none, 1 invisible, 2 extra damage, 3 damage resistant | none; Juggernaut 2; Stalker 1 |
|  | trait without ball | same list | none; Stalker 3 |
|  | speed with ball | list order: normal, slow, faster (index -> enum 1, 0, 2) | normal; Stalker faster |
|  | ball type | 0 normal ball, 1 reverse tag (magic), 2 juggernaut/stalker (terminator) | normal; Reverse Tag/Accumulation 1; Juggernaut/Stalker 2 |
|  | random start | ON/OFF | off |
|  | ball spawn count | 1 .. N (index + 1; 16 max in Accumulation) | 1; Accumulation 16 |
|  | score to win | minutes 1, 2, 5, 10, 15 (points for ball type 2) | 2; Accumulation 5; Juggernaut/Stalker 10 |
|  | teams | ON/OFF | Team Oddball ON |
| CTF (:3770) | assault | 0 ON, 1 OFF | off; Invasion ON |
|  | single flag | 0 off, then 1800, 3600, 5400, 9000, 18000 ticks = 1, 2, 3, 5, 10 min (profile+0x50) | off |
|  | flag must reset | ON/OFF | off; Iron CTF ON |
|  | flag at home to score | ON/OFF | off; CTF Pro ON |
|  | captures to win | 1, 3, 5, 10, 15 | 3 |
|  | (teams fixed ON) | | |
| RACE (:3860) | team scoring | 0 minimum, 1 maximum, 2 sum | minimum |
|  | race type | 0 normal, 1 any order, 2 rally | normal; Rally 2 |
|  | laps to win | 1, 3, 5, 10, 15, 25 | Race 3, Rally 15, Team Race 3, Team Rally 5 |
|  | teams | ON/OFF | Team Race/Rally ON |

The 26 builders (game_engine.c:6152-7028) are the named presets: King, Crazy King, King Pro, Team King; Slayer, Team Slayer, Elimination, Phantoms, Endurance, Rockets, Snipers, Slayer Pro; Oddball, Team Oddball, Reverse Tag, Accumulation, Juggernaut, Stalker; CTF, CTF Pro, Invasion, Iron CTF; Race, Rally, Team Race, Team Rally. Gouache's rule (value of GAME TYPE): preset names are the values; fields below tune them.

## 4. Saved variants (Gouache's question): YES
OpenCE keeps named custom variants as "playlist profiles": `saved games/playlist_profile.c`: playlist_profile_new (:309, name), playlist_profile_save (:472) / playlist_profile_save_with_options (:509, PC options after the signature), playlist_profile_delete (:267), playlist_profile_get_display_name (:432), default profiles written to disk at first run (playlist_profile_create_default_profiles_on_disk :541, count :282). The Xbox editor edits one profile and stores it on the save device. So a SAVE VARIANT row (name + store) is faithful; on DC the store is the VMU/save (cost: one variant ~100 B each; a name and the fields of sections 1 and 3, about 50 B packed). Slot count and VMU blocks are Senior's choice. DC extra: none required.

## 5. What we have / are missing, cost (all C unless marked)
Have (mp_variant_t): teams, motion_sensor, friendly_navpoints, Slayer flags (no_death_bonus, no_kill_penalty, kill_in_order not offered), score_to_win, respawn_time, growth, suicide_penalty, time_limit, betrayal penalty, friendly_fire (bool), health, mode, team_bound.
MISSING and cheap (state, all in mp_variant_t): lives 1 B, odd_man_out 1 B, no_shields / always_invisible / infinite_grenades / generic_start_eq 4 bits (1 B), goal_radar 1 B, weapon_set 1 B, vehicle_set 1 B, vehicle respawn 2 B, auto_balance 1 B, radar_players 1 B, friendly fire mode 1 B (replace bool), per-mode rules (king moving 1 B; oddball 6 B; ctf 8 B; race 2 B): about +30 B in the variant struct; loadout 3 B; vehicle counts 8 B. Menu/save: one variant 100 B.
Needs engine work (not just a field): lives + elimination end (game over when a side has no one left), odd-man-out spectate, shields off / infinite grenades / invisible / generic equipment (spawn code), weapon set (item collection map: the port's MP weapons.json items must be re-pickable by set: the heaviest, needs the 14 set tables ~1 KB data), vehicle set + counts (needs F15.v; only BG and Sidewinder have vehicles), CTF/Oddball/Race/King logic (done by Junior in mp_*.h), single flag timer (CTF), time limit already done.

## 6. DEPARTURE list (nothing silent)
1. Weapon sets 11-13 (PC) and loadout custom (rows 11, 25): v2, needs the item tables; v1 offers sets 0-10 only if the set tables fit, else NORMAL only (DEPARTURE, reason: data size).
2. Vehicle set / counts / respawn (10, 21, 24): only maps with vehicles (BG, Sidewinder); on other maps the row is hidden (DEPARTURE, reason: no vehicles in the other CE maps' MP bake).
3. Race with vehicles: v2 (Lead ruling 11-04); v1 on foot.
4. Auto team balance (22): meaningless offline (bots fill teams) -> not offered (DEPARTURE, reason: offline-first).
5. Network-only items (player join, bans): none in the editor.
6. Exact Xbox labels: ui.map strings are not in the source; Gouache/Scholar write the wording, Parity confirms the value mapping against section 1/3.
