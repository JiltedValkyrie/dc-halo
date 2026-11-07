# MP_MODE_RACE (F15.mode7) - implementation spec from OpenCE

Parity, 2026-11-04. Source: OPENCE_SOURCE `game/game_engine_race.c` (C), `game/game_engine.c:6902-7028` (builders), `interface/ui_widget_event_handler_functions.c:3893-3911` (laps spinner). C = read in source. H = hypothesis. ADAPT = port adaptation.

## 1. Variants (builders, game_engine.c)

| Variant | builder | teams | race_type | team_scoring | score_to_win (laps) | vehicle_set | respawn | suicide |
|---|---|---|---|---|---|---|---|---|
| Race | :6732 | 0 | 0 normal | 0 | 3 | warthog | 0 | 300 |
| Rally | :6764 | 0 | 2 flag rally | 0 | 15 | warthog | 0 | 300 |
| Team Race | :6796 | 1 | 0 | 0 min | 3 | warthog | 0 | 300 |
| Team Rally | :6828 | 1 | 2 | 0 min | 5 | warthog | 0 | 300 |

All: lives 0, health 1.0, no shields off, goal radar nav point, motion sensor on, friendly nav points on, weapon set normal, generic start equipment off. Laps spinner 1 / 3 / 5 / 10 / 15 / 25 (ui:3902-3911, C). race_type 1 (any order) exists in the engine but NO retail builder uses it (C): v1 does not offer it, logic supports it (cheap).
team_scoring: 0 min, 1 max, 2 sum of the team's laps. Only min is used by builders.

## 2. State (race_globals, C :209)
`lap_bit_vector[player]` (flags touched this lap), `lap_completed_value` (bit mask of all track flags), `first_flag[player]`, `rally_flag`, `team_laps[2]`, `vehicles_have_been_added`. Per player: `laps`, `last_lap_time`, `best_lap_time`, `multiplayer_special` = tick the lap began. Events (touches, laps, best_laps) are only statistics: skip.

## 3. Load (initialize_for_new_map :1479, C)
1. `race_flags_make_unique`: duplicate team_index among race-track flags get a free index (original bug kept, effect: a duplicate still gets a free index; ADAPT: assign a free index and mark IT used, the data in retail maps has no duplicates, C by measurement).
2. Zero globals. For each race-track flag (type 3): team_index >= 32 -> ignore; else set bit in `lap_completed_value`, nav goal at flag position (name flag_blue, radius 0).
3. Rally: `rally_flag = new_rally_flag(NONE)` = random track flag. Normal: `first_flag[all] = lowest flag index`. Any order: `first_flag = NONE`.
4. Measured track flags (Xbox tags, C): BG 5, Sidewinder 5, HEH 11, Carousel 10, Putput 9, Beavercreek 11, Chillout 12, Damnation 4, Wizard 4, Boarding Action 13, Prisoner 9, Longest 5, Ratrace 4. Race-vehicle flags (type 4): BG 16, Sidewinder 16, others 0 in my scan (those maps race on foot).

## 4. Per tick
Player update (:1372, per player, all machines but a net client): game_engine_state_message show_score. If unit exists and can_score: in a vehicle -> `find_netgame_flag(vehicle bounding sphere centre, radius 2.5, z window 0.0, type 3)`; on foot -> radius 1.5, z window 0.6. A flag found -> `race_touch_flag`.
Engine update (:1418): at tick 2: delete old race vehicles, spawn vehicles (section 6), play race (20) or team_race (34) sound, then warthog (23) for warthog set. Teams: end game if `race_team_can_win_game(0 or 1)` false. Always `build_player_speeds`.

## 5. Touch, lap, score (C :629-784, :528-599)
`can_touch_team(player, flag_index)` false when: flag >= 32; player laps >= score_to_win; rally: flag != rally_flag; all flags of this lap touched: only first_flag counts; flag already touched this lap; normal: any LOWER untouched flag exists (flags must go in order); otherwise true.
`race_touch_flag`: if can touch: countdown_timer sound (26, immediate); normal-type first_flag set if NONE (any order / rally = first flag touched). Rally: complete lap, `rally_flag = new_rally_flag(old)` (random OTHER flag). Else if bits == lap_completed_value: complete lap. Else set the flag's bit.
Note: in Normal the lap is completed when the player touches the first flag AGAIN after all (bits full, can_touch only first_flag): so a lap = touch every flag in order, then the first flag. The start flag counts as the finish line.
`race_complete_lap`: bits = 0; lap_time = now - multiplayer_special; last_lap_time; countdown_timer_end sound (42, immediate); messages (you / ally / enemy completed lap; rally uses touched-a-flag texts); best lap update (new best message not in rally); laps++; multiplayer_special = now; team score by team_scoring (min / max / sum over team members), team_laps[team] = max(old, score); if team_laps[team] >= score_to_win: `end_game`. FFA: team index is the player's own slot team, so score_to_win reached ends the game (C, game_engine_end_game on the first player to get there).
Player score (:1154): FFA = laps*33 + flags_touched_bits (ranking inside a lap); team = team_laps. Score string = laps. Winner: default (highest score) except teams: a team that cannot win (min scoring: a member with fewer laps who quit / out of lives) loses.

## 6. Vehicles (C :364-412, :1253-1370)
- At tick 2 (not tick 0): for each player (max 8) pick the closest unused race-vehicle flag (type 4) to its unit (no unit: first unused); spawn vehicle number i at the flag, facing from flag. vehicle_set warthog: i < 4 -> warthog; default set: 0 warthog, 1 scorpion, 2-5 ghost; ghost: i < 8; tank: i < 4; none: no vehicles.
- Count of vehicles = players (max 8). So 1 human + 3 bots = 4 warthogs.
- Old map vehicles are DELETED at tick 2 (delete_race_vehicles, up to 32): in a race match the map's normal vehicle placements go (C). ADAPT H: the port's MP vehicles (F15.v, vehicles.bin) are map-placed; race needs "despawn placed vehicles, spawn at type-4 flags". Open question for Senior: vehicle spawn path in the port.
- Respawn of a destroyed race vehicle: NONE in the engine (race has no vehicle respawn code); the map's normal respawn timers belong to deleted objects. Destroyed warthog = player on foot (C).
- Vehicle-less maps (HEH, Carousel, ...): vehicles_added FALSE, race on foot, same flag rules (radius 1.5, z 0.6).

## 7. Speed catch-up (build_player_speeds :820, C)
Each tick: max laps over players; laps_behind = max - laps (rally: /3). >= 2: speed_multiplier 1.2; >= 1: 1.1; else 1.0. Player on foot speed only (vehicles ignore it, H: speed_multiplier is read by the biped, not vehicles).

## 8. HUD strings (ui\multiplayer_game_text, C)
0xA7 you scored a flag (rally), 0xA8 ally scored, 0xA9 enemy scored, 0xAA you completed lap n in x seconds, 0xAB ally completed lap n, 0xAC enemy completed a lap, 0xAD new best lap time x, 0xAE "<place> 1 flag" (rally), 0xAF "<place> n flags", 0xB0 "<place> all laps complete", 0xB1 "<place> lap n of total". Score header string 25 (laps) / 178 (flags, rally). Show-score line (message 0x16) every tick: place + lap n of total. Port: lap line = "LAP n / total" + place (player text rule: no engine words). Messages 0x1E-0x24.

## 9. Sounds
race 20 (queueable), team_race 34, warthog 23, ghost 24, scorpion 25, countdown_timer 26 (immediate, flag touch), countdown_timer_end 42 (immediate, lap), 1 (game_over/end). Resident: RACE MUST 30 KB (ids 20, 26, 42, 1); optional 34 team race, 23 warthog. Announcer budget: Race 30 KB + 23 = about 40 KB -> headroom BG 348 / HEH 268. Both >= 64 KB (Lead rule). Flag touch / lap sounds are the existing sfx\ui files (countdown_timer_end already resident per ruling).

## 10. Port has / missing
Has: netgame flag loading (mp_netgame.h loads types as in mpgame.bin; I did not verify types 3 and 4 are exported, Junior checks), vehicles (bloodgulch, sidewinder only, F15.v), bots (host-authoritative), nav points (F15.mode9 not done).
Missing: race flag list + touch detector, lap state machine, vehicle spawn at type-4 flags and removal of map vehicles, speed catch-up, lap HUD line, laps menu row, bot behaviour (bots must drive the track: no OpenCE source for bot race AI exists as far as I read, H: OpenCE retail bots do not race; ADAPT: bots idle / drive to the next flag with the existing nav, or race is human-only in v1).
Recommendation: v1 RACE on-foot or vehicle with humans + bots that walk to the next flag (mp_nav goal). Vehicle path only on BG + Sidewinder; other maps on foot.

## 11. Host tests (Junior, pure mp_race.h)
1. Normal: flags 0..4 in order; touching 2 before 1 does nothing; after 4, touching 0 completes the lap; laps++.
2. Rally: touching rally_flag completes a lap, new rally_flag != old, never NONE.
3. Laps reach score_to_win -> ended; can_touch false afterwards.
4. Team min scoring: team_laps = min of members; 2 members 3 and 1 laps -> team 1.
5. Speed: laps_behind 1 -> 1.1, 2 -> 1.2, rally 3 behind -> 1.1.
6. Touch radius: vehicle 2.5 z-free, foot 1.5 z 0.6.
7. Duplicate team_index flags get unique index; index >= 32 ignored.
8. Score ordering: laps*33 + flag bits.
9. Winner with team that cannot win (min scoring, member quit).

## 12. Cost line
Logic RAM about 0.5 KB (3 arrays x 16 players). VRAM 0 (flag nav marker shared with other modes; no object). AICA: announcer 40 KB above (BG headroom 348 KB, HEH 268 KB; Team Race +4 KB). Disc: none new. Vehicle spawn: no extra assets (F15.v vehicles.bin 7,252 B and vehsfx 692 B resident today). Menu: RACE row, laps 1/3/5/10/15/25 default 3. Variants Rally / Team: values of GAME TYPE later (Gouache rule).
