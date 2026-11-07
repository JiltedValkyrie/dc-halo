# MP mode spec: ODDBALL family (Oddball, Team Oddball; Reverse Tag, Accumulation, Juggernaut, Stalker as logic) (Parity, 2026-11-04, docs only, no code; tracker F15.mode6 + F15.mode14, with F15.mode9 / F15.mode10 pieces)

For: Junior (pure logic `src/mp_oddball.h` + host tests), Senior (ball object, wiring), Lead (gate). Source = OPENCE_SOURCE (config key), paths relative to `source/`. C = read in source today, H = hypothesis, ADAPT / DEPARTURE = port choice. Ticks 30/s. Shares the sound queue, nav goals, mode gate with King and CTF (same folder).
**v1 menu (Lead ruling 11-04): one row ODDBALL (plain Oddball; Team Oddball = the same row with the existing TEAMS row on).** The other four variants are the SAME code path with different variant numbers (section 2); Junior codes the whole logic (cheap), the menu offers them later.

## 1. The three ball types (C: `oddball_ball_type`, game_engine.h:124-133; game_engine_oddball.c:145-150, :348-381)
| type | name | ball | score | how a ball is gained |
|---|---|---|---|---|
| 0 normal | Oddball, Team Oddball | a WEAPON OBJECT (the matg ball) on the map, picked up by touch | TIME: +1 tick per tick per ball carried; `score_to_win` is MINUTES | touch it |
| 1 magic | Reverse Tag, Accumulation | NO object (a token, `create_the_ball` does nothing in transfer modes :594-619) | TIME as normal (`accumulate_score_by_time`: every type but terminator) | by KILLING (below) |
| 2 terminator | Juggernaut, Stalker | NO object | POINTS: `score_to_win` points, no time | by KILLING |
`oddball_ball_transfer_by_killing` = type 1 or 2 (:348-357). `accumulate_score_by_time` = type != 2 (:359-369). `terminator_scoring_rules` = type 2 (:371-381).

## 2. Variants (game_engine.c builders, C)
| Variant | builder | teams | type | balls | speed_with_ball | trait with / without | respawn | suicide | score_to_win | radar | motion sensor | generic_start_eq | vehicle_set |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Oddball | :6277-6312 | 0 | 0 | 1 | 0 | 0 / 0 | 150 | 150 | 2 (min) | nav point | 1 | 0 | none |
| Team Oddball | :6314-6349 | 1 | 0 | 1 | 0 | 0 / 0 | 300 | 150 | 2 (min) | nav point | 1 | 1 | none |
| Reverse Tag | :6351-6386 | 0 | 1 | 1 | 0 | 0 / 0 | 150 | 150 | 2 (min) | nav point | 0 | 0 | none |
| Accumulation | :6388-6422 | 0 | 1 | 16 | 0 | 0 / 0 | 150 | 150 | 5 (min) | none | 0 | 0 | none |
| Juggernaut | :6424-6458 | 0 | 2 | 1 | 0 | 2 / 0 | 150 | 150 | 10 (pts) | nav point | 1 | 0 | warthog |
| Stalker | :6460-6495 | 0 | 2 | 1 | 2 | 1 / 3 | 150 | 150 | 10 (pts) | motion tracker | 0 | 0 | warthog |
`random_start` 0 in all. `ball_spawn_delay` (TRUE in Oddball / Reverse Tag) is NEVER READ by game_engine_oddball.c (grep; the spawn timers are fixed, section 4): do not port it. `team_oddball` builder does not zero its struct (`struct game_variant result;` :6317, F15.mode14): the port zero-initialises it; the unset fields then read 0 (flags beyond the six set bits, descriptions).
All: health 1.0, lives 0, odd_man_out 0, respawn_time_growth 0, weapon_set normal, `result.flags = 1`.
**Speed with ball** (`speed_with_ball`, :761-772): value 1 = normal 1.0; 2 = faster 1.25; ANYTHING ELSE (0) = slow 0.75. So the variants with 0 in the table (Oddball, Team Oddball, Reverse Tag, Accumulation, Juggernaut) carry the ball at 0.75 x speed; Stalker at 1.25 x (C by the switch; the menu spinner shows value 0 as its second entry, ui_widget_event_handler_functions.c:5194-5207).
**Traits** (`oddball_test_trait` :1151-1166, 0 none, 1 invisible, 2 extra damage, 3 damage resistant): with ball = `trait_with_ball`, without = `trait_without_ball`; queried by `game_engine_test_trait` (consumers in units/damage code: H, not traced; port: invisible = camo, extra damage = x2 damage dealt?, resistant = x0.5 taken: values owed from OpenCE damage code, Parity checks before Senior wires Juggernaut / Stalker). Trait with ball != invisible: a carrier's active camo is depowered each tick (:758-759).
Menu options (ui_widget_event_handler_functions.c:5140-5250 init, `playlist_profile_initialize_oddball_rules`): trait with ball, trait without ball, speed with ball (slow / normal / faster), ball type, random start, ball spawn count 1-16, score to win **1, 2, 5, 10, 15** (minutes for types 0 / 1, points for type 2). The player needs for v1: GAME TYPE ODDBALL, SCORE = MINUTES 1/2/5/10/15, TEAMS.

## 3. State (oddball_globals :217-226, C) and port RAM
`score_to_win`, `team_score[team]` (ticks or points), `individual_score[player]`, `ball_spawn_timer[16]`, `current_ball_owner[16]` (player or NONE). Per ball object: `owner_team_index` = the BALL INDEX (0..15) (:613), item `last_owned_time`, weapon flag bit `touched` (:136). Per player statistics: `time_with_the_ball`, `ball_carrier_kills`, `kills_as_ball_carrier`.
Port RAM: 4 + 8 x 4 x 2 + 16 x 4 x 2 = about 0.2 KB, + ball object state 16 x ~24 B = 0.4 KB when 16 balls (Accumulation), about 0.3 KB for v1 (1 ball). MP ELF only.

## 4. Load and ball spawn (oddball_engine_initialize_for_new_map :687-734, C)
1. `score_to_win = variant.score_to_win`; if `accumulate_score_by_time` (types 0, 1): `*= 1800` (ODDBALL_SCORE_TICKS_PER_UNIT = 60 s, :129). Terminator: points as is.
2. Warn (silent) when there is no ball spawn flag of team index 0 or 1 (`_netgame_flag_oddball_ball_spawn` = netgame type 2). All baked CE maps: see sec 8 table.
3. All `current_ball_owner = NONE`.
4. Type 0: `ball_spawn_timer[i] = 15 s x (i + 1)` cumulative (:716-720): ball 0 appears at tick 450, ball 1 at 900, ... Not read from `ball_spawn_delay`. Types 1, 2: timers 0 and `create_the_ball` is a no-op (no object).
5. Each tick `oddball_engine_update`: for each ball with `timer > 0`: `--timer == 0` -> play_ball sound (id 0) and `create_the_ball` (:925-939, host only).
6. `create_the_ball(i)`: the matg `ball` weapon (`get_ball_definition_index`, game_engine.c:5788-5806) placed at `find_position_for_ball(i)`, `owner_team_index = i`, automatic deactivation off.
7. `find_position_for_ball(i)` (:505-592): unless `random_start`, the ball spawn flag whose `team_index == i` (first in tag order); none: count ball-spawn flags and take the `random(0, count)`-th. No flag at all: the first player start. On the CE maps team ids 0 and 1 exist, so balls 0 and 1 use them and balls 2+ (Accumulation, 16) fall to the random branch.

## 5. Per tick (game_engine.c:4928-4955, :8010-8110; C). Order: weapon objects (ball update), then per player, then `oddball_engine_update`.
**A. ball object `oddball_engine_weapon_update` (:831-873)** (type 0):
1. Nav goal `[owner_team_index]`: the ball position (`item_get_position_even_if_in_inventory`), name "ball_blue", visible to everyone EXCEPT the current carrier (`ignore_player_index = current_ball_owner[i]`, :843-850). (F15.mode9)
2. Untouched reset: `game_time - last_owned_time > 1200` (40 s, ODDBALL_UNTOUCHED_RESET_TICKS) AND lying on the map unparented: `oddball_show_reset(touched)`: if the `touched` bit is set message "ball was reset" to all; if `ball_spawn_count <= 2` play hill_move sound (id 30); then `reset_ball`: back to its spawn position (`game_engine_flag_reset`, game_engine.c:3785-3798), `touched = FALSE`. `last_owned_time` refreshes every tick while carried (items.c:965-969).
**B. per player `oddball_engine_player_update` (:736-829)**
1. State message cleared; (non-transfer) `update_ball_ownership` (:646-683): clear the player's `current_ball_owner` entries, then if his CURRENT weapon is a flag-weapon object, `current_ball_owner[ball owner_team_index] = player`. Transfer modes: owners change only in the kill hook.
2. `speed_multiplier = 1.0`; if `ball_count > 0`: camo depower (trait != invisible); speed by section 2.
3. If `can_score` and `accumulate_score_by_time` and `ball_count > 0`: for each ball carried: `oddball_add_time_with_ball` = state message you_have_the_ball_tick (type 0 only), `time_with_the_ball++`, `oddball_add_score` (below). (Two balls in one hand each add: Accumulation.)
4. Transfer modes with a ball: state message you_are_it.
5. If the current weapon is a flag-weapon: `individual_score > 0 && % 150 == 0 && < score_to_win` -> countdown_timer_end sound (id 42) every 5 s of own score; the weapon's rounds-loaded counter = `individual_score / 30` (the HUD ammo shows seconds held).
**C. `oddball_add_score(p)` (:440-484)**: `individual_score[p]++`, `team_score[team]++`; `score_to_win - team_score == 900` -> 30 s warning (teams: red 5 / blue 7, else 3); `== 1800` -> 60 s warning (teams: red 4 / blue 6, else 2); `team_score >= score_to_win` -> `game_engine_end_game`. (In terminator mode the "seconds" calls fire at 900 / 1800 POINTS: a quirk, parity; with score_to_win 10 they never match.)
**D. `oddball_engine_update` (:911-973)**: at `game_time == 60` (2 s, ODDBALL_START_ANNOUNCEMENT_TICKS) play oddball (id 19) or team_oddball (id 33). Ball timers (section 4.5). Transfer modes: for each ball, no owner: clear goal; owner with a unit: goal `[ball]` at the carrier's bounding-sphere centre, name "target_blue", visible to all but the carrier.

## 6. Pick up, drop, transfer
- **Type 0 pickup** (`oddball_weapon_pickup` :875-909; flag-weapon rules as CTF sec 7, `weapon_is_flag` = weapon def flags bit 3, items/weapons.c:738-745): a player ALREADY holding a flag-weapon cannot take another (`!unit_has_weapon_with_flag(unit, must_be_readied)`); otherwise `touched = TRUE` and he carries it. There is NO allow_pick_up hook (oddball NULL :1354) and no pickup message in normal mode (the messages 30-32 exist only inside the transfer branch, which never runs since no object exists: dead code). Autopick is forced only for CTF flags (game_engine.c:6023-6031), so the ball is picked up by the normal autopick rules (`unit_should_autopick_weapon`: players.c:3807-3834: weapon count 0, or fewer than 2 and approved) or the swap button: H, a carrier of two guns and no free slot must swap; port: autopick as the engine, but Senior decides the DC pad rule.
- **Drop**: death of the carrier drops the ball item (units.c:2839-2851 as the CTF flag); `oddball_weapon_drop` is a no-op. The dropped ball lies where it fell; after 40 s untouched it resets home.
- **Transfer (types 1, 2) `oddball_engine_player_killed_player` (:1041-1134)** on every death, only when `killing_player != NONE && !friendly_fire`:
  - dead player had a ball: killer `ball_carrier_kills++`; terminator: `oddball_add_score(killer)` (if can_score).
  - else killer has a ball: `kills_as_ball_carrier++`; terminator: `oddball_add_score(killer)`.
  - else if some ball is available (timer 0 and no owner) (`ball_available`): `oddball_add_score(killer)` (every transfer type; in type 1 this is +1 tick).
  - if the killer has a unit: `capture_index` = the first available ball, but the DEAD player's ball wins the search (loop breaks on it): the killer receives it (`current_ball_owner[capture_index] = killer`) with messages you/ally/enemy is it (killer: none in transfer mode? the first message argument is `NONE` when `oddball_ball_transfer_by_killing()`, so the killer gets no popup, allies "ally is it", enemies "enemy is it <name>").
  - afterwards every ball owned by the dead player is cleared (:1126-1131), so a suicide or friendly kill leaves the ball free for the next non-friendly kill.
  Net effect: Juggernaut / Stalker: a point for killing the juggernaut or for a kill made as juggernaut, and the ball moves to whoever killed him. Accumulation / Reverse Tag: the first kill of the match hands the killer a ball (+1 tick), each kill of a carrier passes it; up to 16 balls at once in Accumulation.
- `can_delete_item` is FALSE for flag-weapons (the purge never removes the ball), as the CTF flag.

## 7. HUD, messages, sounds (C ids; H string text)
- Score string: time `m:ss` (ticks -> game_engine.c ticks_to_unicode_time_string, format `" :05"` / `"1:05"`) for types 0 / 1; integer for type 2 (`terminator_scoring_rules` :996-1002, :1027-1039); header string 0x9E (158, "time") or 0x9A (154, "score") (:1004-1025). Rasterize_score test flag (kill messages with score) = terminator only (:1136-1149).
- State message strings (`ui\multiplayer_game_text`): 0x9F (159) you are it, 0xA0 ally is it, 0xA1 (161) enemy is it (name), 0xA2 you have the ball, 0xA3 ally has the ball, 0xA4 enemy has the ball (name), 0xA5 / 0xA6 ally / enemy has the ball score (name, seconds), 0x9B (155) place score (place, seconds) for `you_have_the_ball_tick` (:1268-1317; `score = team_score / 30` seconds). The ally / enemy `_tick` messages are never set (grep): dead code. The mp_hud.h table stops at id 100: ids 154-166 are NOT in it (H: text from the CE ISO ustr, Scholar / Junior extract).
- Sounds (0-based, game_engine_multiplayer_sounds.c:35-82; Scholar's MP_ANNOUNCER.md is 1-based, +1): 0 play_ball (ball spawns, :935), 19 oddball / 33 team_oddball (start at 2 s), 30 hill_move (ball reset, balls <= 2), 42 countdown_timer_end (each 5 s of own score), 1 game_over, 2 / 3 FFA minute / 30 s, 4 / 5 red, 6 / 7 blue. Queueable: all except 30 and 42.
- **Announcer resident set (Lead call 11-04, active mode only, 11 kHz, Scholar's sizes MP_ANNOUNCER.md rows 88-91):** ODDBALL MUST = 19, 0, 42, 1 = 41 KB (42 and 1 shared with the Slayer set; 42 is the 1,408 B sfx/ui clip already staged); + 33 team_oddball for Team Oddball (+16 KB) = 57 KB; optional 30 hill_move (the 32,758 B sfx/ui clip, staged) and 2 / 3 (13.1 + 15.2 KB) as in King. My call for v1: MUST + 30 + 2 + 3 = 41 + 32 + 28 = about 101 KB (Team Oddball +16 = 117): headroom after BG 388 - 101 = 287 / HEH 207 KB (Team: 271 / 191), all >= 64 KB margin. Team warnings 4-7 (99 KB): not loaded.

## 8. Map data (mpgame.bin scan 11-04, C)
Netgame ball spawn flags (type 2), by usage id; starts as Slayer (no ball-specific start rule; `starting_location_rating` NULL, `test_flag(0)` FALSE, :1355-1360 so any start of the ODDBALL game type is used: `mp_match_load_starts(.., MP_GT_ODDBALL)`).
Per map the ball spawn rows exist on every baked CE map (BG 9 rows ids 0-8, HEH 5 ids 0-4, ...: the earlier MP_MODES_PARITY.md sec 3.0 table); ids 0 and 1 are present everywhere (verify: Junior's loader logs "ball spawn 0/1 missing" once). Midship (H2): no flags, Oddball not offered (F15.mode11).

## 9. Port: has / missing
Has: ball spawn flag rows exported (mp_netgame.h flag type 2, `usage`), `mp_player_t.speed` (player speed multiplier), camo state, sound queue, teams.
Missing:
1. **mp_oddball.h** (Junior, pure): variant builders (6, zero-init), `mp_oddball_t`, load (score_to_win units), the per-tick A-D of section 5, pickup / drop / reset / transfer functions the level calls, events out (sounds, messages with subject, ended, carrier speed per player, trait per player), `ticks -> m:ss` helper shared with King (put it in one header). Inputs by argument: netgame view, `mp_game_t*`, player alive + carried ball count, positions where needed. No printf / malloc.
2. Shared edits (Junior does these first per Lead): `mp_variant_t.mode` + gate in `mp_player_killed` (the Slayer score and speed block), `mp_match_begin(mode)`. Oddball does not need `team_bound` (spawns are generic).
3. Ball OBJECT (Senior + bake, Lead gate): see section 10.
4. level.c wiring (Senior): pickup/drop events from the player's weapon state, speed multiplier into the walk speed (`mp_player_t.speed` is Slayer's; Oddball sets it from the table), camo depower, the ball-carrier HUD (seconds held), nav icons ("ball_blue" at the ball for non-carriers; "target_blue" at the carrier for the others), kill hook.
5. Bots (DEPARTURE; Senior): non-carrier -> go to the ball (type 0) / hunt the carrier (types 1, 2: kill target); carrier type 0 -> keep away from enemies (flee node far from nearest enemy), do not shoot at 0.75 speed unless cornered; teams: protect the carrier.
6. Trait effects (invisible / extra damage / resistant): Parity traces the OpenCE consumers before Senior wires Juggernaut / Stalker (not v1).

## 10. Ball object bake need (MEASURED from the Xbox bloodgulch.map tags, 11-04; DC numbers are ESTIMATES, H)
Tags: matg `multiplayer_information[0].ball` = `weapons\ball\ball` (weap), `.flag` = `weapons\flag\flag`. NEITHER is in the baked MP tag index today (BG has only `scenery\flag_base`). Per object, the WORLD model only (the first-person models are not needed: ADAPT, the carrier sees a HUD seconds counter, no view model):
| object | world model (LOD tris/verts: high / med / low) | textures used by the world model (Xbox, with mips) | DC estimate |
|---|---|---|---|
| ball | `weapons\ball\ball` mode: 2 LODs, 1308 tris / 637 verts and 712 / 358; 1 region, 1 node | gameball diffuse 512x512 dxt1 170.7 KB; multipurpose 256x256 dxt1 42.7 KB; detail 128x128 dxt1 10.7 KB (shader `weapons\ball\shaders\bone`, soso) | model RAM about 16 KB at the 712-tri LOD as is (358 verts x 32 B + 2136 indices x 2 B), about 5 KB if decimated to about 200 tris (Cortana); texture VRAM about 44 KB (diffuse at 128x128 RGB565 + mips; multipurpose / detail dropped) |
| flag | `weapons\flag\flag` mode: 3 LODs, 1915 / 1009, 1352 / 682, 796 / 404 tris / verts; 1 region, 1 node; plus a cloth physics (`pphy flag cloth`) | pole: `flag` 256x256 dxt1 42.7 KB + `flag multipurpose` 256x256 dxt1 42.7 KB (soso x3); cloth: `flags_blue` and `flag_red` 256x128 dxt3 42.7 KB each (sotr x2); cubemap mirror 64x64 dxt1 2.7 KB | model RAM about 18 KB at the 796-tri LOD as is (404 verts), about 6 KB decimated to about 250 tris; texture VRAM about 44 KB (pole at 128x128 RGB565) + 2 x 22 KB (cloth 128x64 ARGB4444) = about 88 KB, or about 66 KB with one cloth + tint; cloth ADAPT: static or a vertex wave, no physics |
| hill (King) | no model: the boundary quads use the matg `hill_shader` = `scenery\hilltop\shaders\hilltop` (sotr) | `hilltop` 256x256 dxt3 87.4 KB; `holo readout` 64x64 dxt1 2.8 KB | VRAM about 11 KB as a tileable 64x64 ARGB4444 (u tiled per wu), up to 44 KB at 128x128 |
AICA: 0 (the ball / flag animation sounds are not needed). Disc: the objects ship as one small pak per mode (`mp_ball.pak` / `mp_flag.pak`, the active mode's only: loaded per match) of about 60-110 KB each compressed (H); no change to the existing per-map paks. **Only the ACTIVE mode's object is loaded per match**: Oddball VRAM + about 44 KB, RAM + 5-16 KB; CTF VRAM + 66-88 KB, RAM + 6-18 KB; King (boundary only) VRAM + 11-44 KB. The MP VRAM ledger / free line per map (gate: free >= 448 KB, UPFAIL 0) must be read at the batched MP bake: owed by Lead's measurement; these rows are what to subtract.

## 11. Host tests Junior writes (tests/mp_oddball_test.c)
1. Score units: types 0 / 1 minutes x 1800 ticks, type 2 points; variant table values (sec 2); team_oddball zero-init.
2. Ball spawn timers 450 / 900 / ... and the play_ball event; types 1 / 2 never create an object.
3. Time with the ball: +1 per tick per ball; two balls +2; team score shared; warnings at 900 / 1800 left (and never in terminator mode with score_to_win 10).
4. Speed table: speed value 0 -> 0.75, 1 -> 1.0, 2 -> 1.25; camo depower unless trait invisible.
5. 5-second sound at own score % 150 == 0 and < score_to_win; end at >= score_to_win.
6. Untouched reset after > 1200 ticks only for a free ball; message only if touched; reset sound only if balls <= 2.
7. Pickup: a carrier cannot take a second; touched bit set.
8. Transfer: kill of the carrier by an enemy passes the ball to the killer, +1 point in terminator; killer-with-ball kill +1; a kill with a free ball available gives +1 and the ball; friendly kill / suicide clears the ball and passes nothing; Accumulation 16 balls hand out one per kill.
9. End of game stops scoring.

## 12. Cost line
RAM: about 0.3 KB heap (1 ball) to 0.6 KB (16), + ball object 5-16 KB model (decimated vs as-is); code est. < 4 KB text (H). VRAM: logic 0, ball texture about 44 KB (this mode only). AICA: announcer set resident per match 101 KB (Oddball) / 117 KB (Team): headroom after BG 287 / 271, HEH 207 / 191 KB. Bake: the ball model + 3 textures (Lead's gate, no bake window opened by this doc). Hitch: per tick 8 players x up to 16 balls loops = negligible; no per-tick printf (one load row `MP oddball: type T, balls N, spawn flags F`, one row per ball spawn / reset / transfer).

## 13. Open / H list
H1 trait consumers (damage / camo) and values. H2 strings 154-166 text. H3 DC pickup rule for the ball (autopick vs swap). H4 whether `reset_ball` keeps facing. H5 DC texture / model sizes (estimates, section 10). H6 bots (port's own).
