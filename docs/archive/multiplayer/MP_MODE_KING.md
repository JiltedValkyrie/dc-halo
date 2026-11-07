# MP mode spec: KING OF THE HILL + TEAM KING (Parity, 2026-11-04, docs only, no code; tracker F15.mode5, with F15.mode9 / F15.mode10 pieces)

For: Junior (pure logic in `src/mp_king.h` + host tests), Senior (wiring in level.c), Lead (review gate). Source = OPENCE_SOURCE (config key), paths below relative to `source/`. C = read in source today, H = hypothesis / not read, ADAPT / DEPARTURE = port choice. Ticks 30/s, 1 minute = 1800 ticks (`cseries/cseries.h:36`).

## 1. What King is (C)
One hill at a time. A team (free for all: a player; every FFA player has a team index = his slot) earns ONE tick of score per game tick in which at least one of its players is inside the hill. First to `score_to_win` MINUTES of hill time wins. Kills score nothing. Contested hill still scores for everyone inside (no gate).

## 2. Variants (game_engine.c builders, C)
| Variant | builder | teams | moving_hill | respawn_time | suicide_penalty | score_to_win (min) | generic_start_eq | other |
|---|---|---|---|---|---|---|---|---|
| King | :5984-6013 | 0 | 0 | 150 (5 s) | 150 | 2 | 0 | |
| Crazy King | :6015-6044 | 0 | 1 | 0 | 150 | 2 | 0 | |
| King Pro | :6497-6526 | 0 | 0 | 300 | 450 | 2 | 1 | |
| Team King | :6528-6557 | 1 | 1 | 300 | 150 | 2 | 0 | |
All four: flags motion_sensor 1, friendly_navpoints 1, infinite_grenades 0, no_shields 0, always_invisible 0; goal_radar = nav point; health 1.0; lives 0; odd_man_out 0; respawn_time_growth 0; weapon_set normal; vehicle_set warthog; `result.flags = 1`.
Menu spinner `score to win` for King: 1, 2, 5, 10, 15 minutes (ui_widget_event_handler_functions.c:3961-3969); moving hill on/off (:3950-3955). Port menu today offers Slayer kill counts only (F15.mode4 / mode12 own the menu).
Time limit (variant option): game_engine_should_end_game game_engine.c:5711-5725, already in `mp_tick`.

## 3. State (game_engine_king.h:37-56; C) and port RAM
`score[team]` (ticks), `score_tick[team]` (tick of the last point, once-per-tick guard), `on_the_hill[player]`, hill points (max 12 first flags of the id in tag order), `convex_hull[12]` 2D, `hill_center`, `hill_state`, `hill_controlled_count`, `hill_previous_controller`, `hill_top`, `hill_bottom`, `hill_id` (a netgame flag team_index / usage id, NOT an array index), `hill_timer`. Statics: `king_engine_hills[64]` (distinct hill ids in first-seen order, :186-189), `king_engine_num_hills`. Per player `time_on_hill` (game.h:79 is `short`: wraps at 32,767 ticks = 18 m 12 s; King ends at <= 15 min of team time, so no wrap in play; ADAPT: int32).
RAM port: 8 x (score 4 + score_tick 4 + time_on_hill 4) + on_the_hill bitmask + hills int16[64] 128 B + hull 12 x (3+2) floats 240 B + centre/top/bottom/state ~ 40 B = about 0.55 KB, in the match struct (heap, MP ELF only). VRAM 0, AICA see section 9.

## 4. Load (king_engine_initialize_for_new_map :399-453, C)
1. Zero globals; `num_hills = 0`.
2. Walk `scenario->netgame_flags` in tag order: every flag of type hill (netgame type 8 = `mp_netgame.h` FLAG row `type`, FLAG_TYPES export_netgame.py:37) adds its `team_index` (usage id) to `hills[]` once (first-seen order); more than 64 ids: error, stop (:428-434; maps have at most 14).
3. `hill_id = 0`, `hill_timer = 1800` (HILL_MOVE_TIME = TICKS_PER_MINUTE :115: 1800 ticks = 60 SECONDS, the hill moves once a minute; corrected 11-04), `hill_previous_controller = NONE`, `hill_state = uncontrolled`.
4. `find_hill()`; assert point_count != 0 (:445-449): a map needs hill id 0 with an area. All 12 baked CE maps have id 0 (checked 11-04 in mpgame.bin): BG 34 rows, HEH 4, Chiron 4, Chill Out 6, Derelict 8, BA 4, Longest 4, Rat Race 4, Damnation 6, Beaver 11, Prisoner 4, Sidewinder 4. Midship (H2) has 0 hill flags: King is NOT offered there (F15.mode11 DEPARTURE) unless Cortana authors flags.
5. Start hill is ALWAYS id 0 (also for moving hill), not a random one (C :440).

## 5. find_hill (:845-925, C)
- Points = the first 12 flags of type hill whose team_index == hill_id, tag order (`find_netgame_flags` game_engine.c:5603-5653, max 12). BG ids 0/1/7/9/12 have 34/21/15/19/29 rows: only the first 12 count (same on Xbox = parity).
- Exactly 1 point: a 2 x 2 wu square around it (+-1.0 in x,y, same z) (:882-896).
- 2D hull: `convex_hull2d` (math/geometry.c:711, gift wrap from the lowest-y point, counter-clockwise; 0 points when the points are collinear / one dimension, `points_dimension2d != 2`). Hull points keep their own z.
- `hill_bottom = min z - 0.1`, `hill_top = max z + 0.8`, `hill_center = (min+max)/2` per axis (:906-921). Count 0 (collinear): "failed to find hill" (:819, :801).
- Test inside: `player_inside_hill` (:927-957): unit `bounding_sphere_center` z within [bottom, top] AND `convex_hull2d_test_point(hull, (x,y), eps 0)` = for every edge i->i+1 `cross(edge, p - cur) >= -0` (geometry.c:883-912). C. H: `bounding_sphere_center` is the biped's sphere centre (about origin z + half height); the port feeds the player pill centre; Senior supplies it (a seated player: the unit stays the biped, its sphere moves with the seat: H, count him as inside when the vehicle is).
- The port's collision / nav units are the same wu as the flags (mp_netgame_flag_t pos is wu). C (export).

## 6. Per tick (game_engine.c:4928-4955 then :4843 update; C)
Order inside one tick: FOR each player in slot order `king_engine_player_update`; THEN `king_engine_update` once.
**A. king_engine_player_update (:455-526)** for player p:
1. `state_message = none`; `on_the_hill[p] = FALSE`.
2. If p has a unit AND `game_engine_can_score()` (postgame false, game_engine.c:5387) AND `player_inside_hill(p)`:
   - `on_the_hill[p] = TRUE`; `time_on_hill[p]++` (host only).
   - If `score_tick[team] < game_time`: `score[team]++`, `score_tick[team] = game_time` (so a team with 3 players inside still gets ONE per tick). Then in this order: (a) `score_to_win_ticks - score == 900` -> 30 s warning sound; (b) `== 1800` -> 60 s warning sound (a 1-minute game never plays it); (c) `score > 0 && score % 150 == 0 && score < score_to_win_ticks` -> countdown_timer_end sound (every 5 s of hill time); (d) `score >= score_to_win_ticks` -> `game_engine_end_game()`. `score_to_win_ticks = variant.score_to_win * 1800`.
   - state message "you are on the hill" to p (king_message_you_are_on_the_hill).
3. Warning sound ids: teams -> `team_index ? blue : red` variant of 60 s / 30 s, else the plain one (:484-511).
**B. king_engine_update (:780-824)**
1. If can_score AND `moving_hill` AND `--hill_timer == 0`: `hill_timer = 1800`; `hill_id = find_next_hill(hill_id)`; `find_hill()`; play hill_move sound. If the new hill has no area: repeat with the next id until one has points, each time hill_move sound, at most 64 tries or back at id 0 (port guard :795-808).
   `find_next_hill` (:1070-1090): `start = random_range(0, num_hills)`, then the first `hills[(start+i) % n]` that differs from the current id; none differs (single hill): same id. The timer only runs while can_score; a fixed hill (King, King Pro) never moves.
2. Goal / nav point: if point_count > 0: `game_engine_set_goal_position(0, hill_center, 0, "crown_blue", NONE, NONE, NONE)` = goal 0, nav name "crown_blue", z + 0.63, visible to every player for whom `goal_matches_player` (king: `!on_the_hill[p]`, :771-778; player_can_see_goal hook, game_engine.c:3449). Drawn only when `goal_radar == nav point` (all four variants) by `game_engine_render_nav_points` (game_engine.c:5959-6001). (F15.mode9)
3. `king_calculate_hill_state()` (:959-1068):
   - Teams: count red (team 0) and blue (team 1) players with `on_the_hill`. Both: state contested; if `controlled_count > 300` (HILL_CONTROL_TIME 10 s) play hill_contested sound; `controlled_count = 0`. Neither: uncontrolled, count 0. One side: if state already controlled_<that side> then `controlled_count++` else 0; state = controlled_<side>.
   - Free for all: count players on the hill. More than 1: contested (same contested sound rule), count 0, previous controller NONE. Exactly 1: if state == controlled AND the same controller as last tick then `controlled_count++` else count 0 and previous = him; state = controlled. None: previous NONE, uncontrolled, count 0.
   - At the end: `controlled_count == 300` (exactly) -> hill_controlled sound (:1064-1065). So one controlled sound per uninterrupted 10 s hold.
   The hill state is ONLY for sounds (and the nav point colour is the same regardless): it does not gate scoring. C.

## 7. Kills, spawn, end (C)
- `king_engine_player_killed_player` / `damaged_player` / `prespawn_player_update`: empty (:323-344). The generic part of game_engine_player_killed (stats, respawn timer, kill messages) still runs. **Port: `mp_player_killed` (mp_engine.h:149-215) mixes both: the Slayer part (`mp_speed_for_score` and `team_score += 1`) must be skipped in King.** Smallest change: `mp_variant_t` gets `uint8_t mode` (0 slayer, 1 king, ...) and the "slayer_engine_player_killed_player" block runs only when `mode == 0`; `mp_tick` untouched if `v.score_to_win` holds TICKS (minutes x 1800) and `team_score[]` mirrors the king score (see section 8). Shared header: Lead/Senior decides, listed under "missing".
- Spawn: king hooks `starting_location_rating` / `test_flag` NULL (:1122, :1127) = generic `game_engine_get_starting_location_rating` (game_engine.c:7706-7719) with `match_game_type(KING, ...)`: port `mp_match_load_starts(m, ng, MP_GT_KING)` + `mp_pick_start` as Slayer. Start counts matching KING on the baked maps equal their Slayer counts (BG 16, HEH 28, Chiron 27, ...), so no new start data.
- Win/lose: `game_engine_end_game` -> postgame; leader = highest `score[]` (ticks), shown as m:ss. Ties: same as Slayer path (`mp_leader`).
- Late joiner: `king_engine_player_added` zeroes `on_the_hill`, FFA `score`, `score_tick` of the slot (:346-360); port: at match begin only.

## 8. HUD (C text ids; H string text)
- Scoreboard / score line: time string `ticks_to_unicode_time_string` (game_engine.c: total_seconds = ticks/30; minutes = s/60; format `"%s:%s"` with minutes `""->" "` when 0, seconds zero padded 2 digits: " :05", "1:05"). Individual column = `time_on_hill`; team/FFA place score = `score[team]` (king_get_score :609-619). Header string id `_string_time` = 0x9E (158) (:138-144, :749-769).
- State message on the hill: `king_message_you_are_on_the_hill` -> string 0x9B (155) `_string_place_score_seconds` formatted ("sd": place name, score in seconds = `score[team] / 30`) (:540-565). The enemy / ally messages 0x1E/0x1F (strings 0x9C/0x9D) are NEVER set by king.c (grep: only you_are_on_the_hill is used): dead code, do not port.
- Port: `mp_hud.h` string table covers ids 36..100 only (MP_HUD_TEXT_LAST). Strings 155..158 (0x9B-0x9E) and their text are NOT in it (H: wording from the CE `ui\multiplayer_game_text` ustr in her ISO via halotags; Scholar / Junior extract, not guessed). `mp_hud_score_line` prints an integer: King needs the time format above.
- Mirror for the shared code: `g->team_score[team] = score[team]` (ticks) and `g->p[i].score = time_on_hill[i]`, `v.score_to_win = minutes * 1800`, so `mp_leader`, `mp_place`, `mp_hud_did_player_win`, `mp_tick`'s end check work unchanged.

## 9. Sounds (game_engine_multiplayer_sounds.c:35-82, 0-based ids = matg multiplayer_information[0].sounds index; C) and AICA
Note: Scholar's MP_ANNOUNCER.md numbers are 1-based (+1 against these).
| id | enum | when | queueable (:131-) |
|---|---|---|---|
| 2 | one_minute_to_win | FFA 60 s left | yes |
| 3 | 30_seconds_to_win | FFA 30 s left | yes |
| 4 / 5 | red_team_minute / 30_seconds_to_win | team 0 | yes |
| 6 / 7 | blue_team_minute / 30_seconds_to_win | team 1 | yes |
| 30 | hill_move | moving hill moved (Crazy King, Team King) | NO (immediate) |
| 32 | team_king_of_the_hill | start, Team King (king.c:362-371) | yes |
| 36 | king_of_the_hill | start, King / Crazy King / King Pro | yes |
| 39 | hill_contested | contested after > 10 s held | yes |
| 40 | hill_controlled | held exactly 10 s | yes |
| 42 | countdown_timer_end | every 5 s of hill time (score % 150 == 0) | NO |
| 1 | game_over | end (shared with Slayer) | yes |
`hill_occupied` (41) is not used by king.c (grep). Port today: `mp_level_sounds_load` (level.c:38691) makes only countdown_for_respawn + player_respawn resident; the announcer's spoken lines are 'not resident, heard from S8'. **Announcer budget (Lead call 11-04, REVISED: the ACTIVE mode's MUST set resident per match at 11 kHz, no streaming; sizes read by Scholar from the Xbox bloodgulch.map, MP_ANNOUNCER.md rows 82-96):** KING (FFA) MUST = 36, 40, 39, 30, 42, 1 = 78 KB (42 and 1 are in the Slayer set already); my call adds the FFA warnings 2 + 3 (13.1 + 15.2 = 28 KB) = 106 KB -> headroom after: BG 388 - 106 = 282 KB, HEH 308 - 106 = 202 KB (>= 64 KB margin kept). TEAM KING MUST = 32 instead of 36 (+16 KB) = 94 KB -> BG 294 / HEH 214; team warnings 4-7 (99 KB) are NOT loaded in v1 (first to drop; with them HEH would fall to 115 KB, still >= 64 but not worth it): the 60 s / 30 s calls are then silent, logged once per match ('MULTIPLAYER sound N not played'). 41 hill_occupied: never (no call site). hill_move (30) in that set is the 32,758 B sfx/ui clip already in the staged BG + HEH sfx manifests (preload row, not a new bake); 42 = 1,408 B.

## 10. What the port has / is missing
Has: netgame flags incl. hill rows exported and on the stage (mp_netgame.h flag type 8 `usage` = hill id, row kept: mp_netgame.h:46), the matg sound table reader, the sound queue (`mp_sound_queue_*`, mp_hud.h:176-215), Slayer engine, spawn rating, scoreboard, bots with item goals.
Missing (the work):
1. **mp_king.h** (Junior, pure): variant builders (4 above), hills list + find_hill + hull + inside test, per-player update, hill timer / move, hill state + sound ids, time string, events out (`sound[]` list per tick, `hill_moved`, `ended`). Inputs by argument: netgame view, `mp_game_t*`, player positions (x,y,z of the sphere centre) + alive flags, an RNG callback like `mp_pick_start`. No printf, no malloc.
2. Shared edits (Lead gate): `mp_variant_t.mode` + the Slayer block gate in `mp_player_killed`; a `mp_match_begin` that takes the mode (it hard-codes `mp_variant_slayer` today, mp_level.h:107-113).
3. level.c wiring (Senior): call order A then B each tick; sounds through `mp_level_sound`; `mp_match_load_starts(.., MP_GT_KING)`; the menu GAME TYPE rows; score line time format; bots.
4. Nav point + hill boundary (F15.mode9): crown nav icon at the centre for players not on the hill; boundary quads 0.8 wu tall along the hull edges with the matg `hill_shader` (u tiled per wu, :238-321; shader texture cost H, unmeasured: VRAM owed, Cortana). DC cheap alternative = translucent quads, same geometry; decision Gouache / Cortana.
5. Bots (DEPARTURE, no bots in OpenCE; Senior): a bot goal "the hill": nearest nav node to `hill_center` inside the hull, hold the hill while enemies are in view, leave only for a low-health item; contest when another player is inside; re-plan when `hill_id` changes. Uses mp_bot goal_node as the item goals do.

## 11. Host tests Junior writes (tests/mp_king_test.c, same style as mp_engine tests)
1. one point -> 2 x 2 square; 3 / 4 points -> hull; collinear -> no hill; inside test on the edge counts (cross >= 0); z window [min-0.1, max+0.8].
2. >12 rows of one id: only the first 12 used.
3. Two players of one team inside: +1 per tick not +2; two teams inside: each +1.
4. 30 s / 60 s / 5 s sound ticks at the exact score values (score_to_win 2 min: 60 s warning at 1800, 30 s at 2700, tick at 150 multiples, none at the end value); 1-minute game: no 60 s warning.
5. End: score >= minutes x 1800 sets `ended`; no scoring after `over` (can_score).
6. Hill move: timer 1800 ticks, only when moving_hill, first move picks an id != current from the first-seen list, single hill stays, hill without area is skipped (guard 64).
7. Hill state machine: teams (red/blue/contested/controlled count), FFA (same controller counts), `controlled_count` 300 -> exactly one controlled sound; contested sound only if count > 300.
8. Variant tables equal section 2 (respawn 150 / 0 / 300 / 300, suicide 150 / 150 / 450 / 150, minutes 2).
9. Kills in King change no score (with the mode gate).

## 12. Cost line (for Lead's gate)
RAM: about 0.55 KB heap (MP ELF only) + code (est. < 3 KB text, H); campaign ELF byte-identical (all behind the MP build). VRAM: 0 for the logic; boundary quads owed (section 10.4). AICA: 0 logic; the mode's announcer set resident per match: King 106 KB (BG headroom after 282 / HEH 202), Team King 94 KB (BG 294 / HEH 214), including hill_move + countdown_timer_end (staged already). Bake: none for the logic (hill flags and starts already in mpgame.bin); the boundary shader or the spoken announcer clips would need a bake. Hitch: 12 flag + hull per move, 8 players x hull test per tick = negligible; no per-tick printf (one load row "MP king: hills N, start hill 0 (P points)" and one row per hill move).

## 13. Open / H list
H1 `bounding_sphere_center` offset for the inside z test. H2 strings 155-158 text. H3 whether a seated player counts (unit stays the biped). H4 `hill_shader` texture size. H5 spoken-line durations from the CE ISO. H6 bot hill rule (port's own).

## 14. Lead rulings 11-04 and the hill boundary bake need (MEASURED)
- v1 menu = KING (row value KING, with the moving hill toggle; Team King = KING + TEAMS on). Score = minutes 1 / 2 / 5 / 10 / 15 (OpenCE default 2).
- Hill boundary: the matg `hill_shader` is `scenery\hilltop\shaders\hilltop` (sotr): `hilltop` 256x256 dxt3 87.4 KB Xbox (+ `holo readout` 64x64 dxt1 2.8 KB). DC ESTIMATE (H): VRAM about 11 KB as a tileable 64x64 ARGB4444 (u tiled per wu, king.c:301-317), up to 44 KB at 128x128; RAM 4 quads per edge, <= 12 edges: well under 2 KB dynamic vertices; AICA 0. Cortana / Gouache choose the look; per-mode, loaded only for King.
