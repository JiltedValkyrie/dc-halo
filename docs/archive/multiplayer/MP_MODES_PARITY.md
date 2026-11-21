# MP modes + settings parity: OpenCE game_engine*.c vs port (Parity, 2026-11-03, docs only, no code, no build)

Orders: MP_PHASE2.md sec 2. Source: OPENCE_SOURCE (config key), paths below relative to it. Port: `src/mp_engine.h`, `mp_level.h`, `mp_netgame.h`, `mp_hud.h`, `menu.h` (wt-mp tree).
Tags: C = read in source now. H = hypothesis / not read. Gap list already in MP_PARITY_GAPS.md (not repeated). Ticks: 30 / s (`TICKS_PER_SECOND`, mp_engine.h:31).
Costs: RAM only from struct sizes read; object / VRAM / AICA = owed (tag data, not in source).

## 0. Headline
- 11-03 (as first written): port = Slayer + Team Slayer only (mp_engine.h:1, `mp_variant_slayer` mp_engine.h:88-98, called by mp_match_begin mp_level.h:77-86; menu GAME TYPE toggled 2 types, menu.c:1407). C.
- 11-20 UPDATE: port offers 7 game types on the GAME TYPE row: SLAYER, TEAM SLAYER, CTF, KING, CRAZY KING, ODDBALL, RACE (src/mp_types.h:12-22, MP_TYPE_ART_READY 0x7F, since 11-04). Her 11-17 boots: each offered type started and played (docs/archive/multiplayer/MP_PERCENT.md). Modes proven vs coded: sec 5.
- Xbox retail ships 26 built-in variants over 5 engines (sec 1). Port offers 7 types (the preset of each), 2 of 26 at 11-03. C; 11-20 from mp_types.h.
- mpgame.bin already carries ALL netgame flag rows (hill, ball, race, ctf) for BG + HEH; Midship has 0 flags (sec 3.0). C (bake read 11-03).
- New corrections for MP_PARITY_GAPS: (a) vehicle respawn is a PC option, Xbox default = never (sec 2.3); (b) King contested hill still scores (sec 3.2); (c) `ball_spawn_delay` never read (sec 3.3); (d) port SCORE menu lacks 5 (sec 4.2).

## 1. Game type list

### 1.1 Engine enum and table
- `game/game_engine.h:33-46` enum game_engine_type: none 0, ctf 1, slayer 2, oddball 3, king 4, race 5, terminator 6, stub 7; usable = ctf..race (:44-45). C.
- `game/game_engine_list.c:33-43` game_engines[]: NULL, ctf, slayer, oddball, king, race, stub, NULL. Slot 6 (terminator id) holds stub_engine; slot 7 (stub id) NULL. C.
- `game/game_engine.c:7400` game_engine_variant_cleanup pins game_engine_index to 1..5: terminator / stub never run. C. `game_engine.c:7560-7565` initialize picks game_engines[cleaned index]. C.
- `game_engine_terminator.c`, `game_engine_bomb.c`, `game_engine_defend.c`: 5 lines each, "no symbols in this file". C. `game_engine_stub.c:130-190`: every callback empty. C.
- Port enum `mp_engine.h:38` MP_GT_* = scenario game type values (ctf 1 .. race 5, all 12/13/14 = `game_engine.c:635-640`). C.

### 1.2 Built-in variants (retail default playlist profiles)
- `saved games/playlist_profile.c:105` NUMBER_OF_DEFAULT_PLAYLIST_PROFILES = 26; table `:199-226`; written to disk first time `:541-615` (name from tag `ui\default_multiplayer_game_setting_names` by index `:549-551`, `:573-575`; flags |= index << 8 `:586`). C. Display names = tag strings, not in source: names below are builder names (H for exact text).
- `game_engine.c:7223-7264` game_engine_get_variant_by_name: 14 names (race, team_race, rally, slayer, team_slayer, elimination, stalker, team_oddball, accumulation, oddball, ctf, ironctf, king, team_king); caller `game/game.c:1022-1032` game_set_game_variant_from_name. C.
- Playlist: `game_engine.c:5682-5709` game_engine_playlist_next = map name (default `levels\test\carousel\carousel`) + player_ui variant only; no rotation. `:5542-5546` autogenerate globals unused. `:3732-3738` initialize = next(0,0,2). C. No built-in playlists in source. C.

All 26 builders (game_engine.c) set friendly navpoints ON, infinite grenades OFF, no shields OFF, flags word = 1. C. Columns: T teams; Win = score_to_win (unit by engine, sec 3); Resp / Sui / Grow = respawn_time / suicide_penalty / respawn_time_growth in s; L lives (0 = inf); OMO odd man out; HP health; W weapon set; V vehicle set; Rad goal_radar (trk motion tracker, nav nav point, none); MS = draw-in-motion-sensor bit; Inv = always invisible bit; Gen = generic starting equipment bit.

| # | Builder (line) | Eng | T | Win | Resp | Sui | Grow | L | OMO | HP | W | V | Rad | MS | Inv | Gen | Engine options |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | slayer :6046 | slayer | 0 | 15 | 0 | 10 | 0 | 0 | 0 | 1.0 | normal | warthog | trk | 1 | 0 | 0 | - |
| 2 | slayer_pro :6559 | slayer | 0 | 25 | 0 | 15 | 0 | 0 | 0 | 1.0 | normal | warthog | trk | 1 | 0 | 1 | no death bonus, no kill penalty |
| 3 | elimination :6112 | slayer | 0 | 25 | 0 | 10 | 0 | 1 | 0 | 1.0 | normal | warthog | trk | 1 | 0 | 0 | - |
| 4 | phantoms :6145 | slayer | 0 | 10 | 5 | 5 | 0 | 0 | 0 | 1.0 | normal | warthog | nav | 0 | 1 | 0 | no death bonus, no kill penalty, kill in order |
| 5 | endurance :6178 | slayer | 0 | 10 | 0 | 10 | 10 | 5 | 1 | 1.0 | normal | warthog | trk | 1 | 0 | 0 | - |
| 6 | rockets :6211 | slayer | 0 | 25 | 0 | 10 | 0 | 0 | 0 | 1.0 | rockets | warthog | nav | 0 | 0 | 1 | - |
| 7 | snipers :6244 | slayer | 0 | 15 | 0 | 10 | 5 | 0 | 0 | 1.0 | sniping | warthog | nav | 0 | 0 | 1 | - |
| 8 | oddball :6277 | oddball | 0 | 2 | 5 | 5 | 0 | 0 | 0 | 1.0 | normal | none | nav | 1 | 0 | 0 | 1 ball, normal, spawn delay 1 |
| 9 | reverse_tag :6351 | oddball | 0 | 2 | 5 | 5 | 0 | 0 | 0 | 1.0 | normal | none | nav | 0 | 0 | 0 | 1 ball, magic, spawn delay 1 |
| 10 | accumulation :6388 | oddball | 0 | 5 | 5 | 5 | 0 | 0 | 0 | 1.0 | normal | none | none | 0 | 0 | 0 | 16 balls, magic |
| 11 | juggernaut :6424 | oddball | 0 | 10 | 5 | 5 | 0 | 0 | 0 | 1.0 | normal | warthog | nav | 1 | 0 | 0 | 1 ball, terminator, with ball extra damage |
| 12 | stalker :6460 | oddball | 0 | 10 | 5 | 5 | 0 | 0 | 0 | 1.0 | normal | warthog | trk | 0 | 0 | 0 | terminator, with ball invisible, without damage resistant, faster |
| 13 | king :5984 | king | 0 | 2 | 5 | 5 | 0 | 0 | 0 | 1.0 | normal | warthog | nav | 1 | 0 | 0 | fixed hill |
| 14 | king_pro :6497 | king | 0 | 2 | 10 | 15 | 0 | 0 | 0 | 1.0 | normal | warthog | nav | 1 | 0 | 1 | fixed hill |
| 15 | crazy_king :6015 | king | 0 | 2 | 0 | 5 | 0 | 0 | 0 | 1.0 | normal | warthog | nav | 1 | 0 | 0 | moving hill |
| 16 | race :6732 | race | 0 | 3 | 0 | 10 | 0 | 0 | 0 | 1.0 | normal | warthog | nav | 1 | 0 | 0 | normal, team min |
| 17 | rally :6764 | race | 0 | 15 | 0 | 10 | 0 | 0 | 0 | 1.0 | normal | warthog | nav | 1 | 0 | 0 | flag rally |
| 18 | ctf :6592 | ctf | 1 | 3 | 10 | 5 | 0 | 0 | 0 | 1.0 | normal | warthog | nav | 1 | 0 | 0 | - |
| 19 | invasion :6662 | ctf | 1 | 3 | 0 | 5 | 0 | 5 | 0 | 1.0 | normal | warthog | nav | 1 | 0 | 0 | assault |
| 20 | iron_ctf :6697 | ctf | 1 | 3 | 15 | 5 | 0 | 0 | 0 | 2.0 | normal | tank | nav | 1 | 0 | 0 | flag must reset |
| 21 | ctf_pro :6627 | ctf | 1 | 3 | 10 | 15 | 0 | 0 | 0 | 1.0 | normal | warthog | nav | 1 | 0 | 1 | flag at home to score |
| 22 | team_race :6796 | race | 1 | 3 | 0 | 10 | 0 | 0 | 0 | 1.0 | normal | warthog | nav | 1 | 0 | 0 | normal, team min |
| 23 | team_rally :6828 | race | 1 | 5 | 0 | 10 | 0 | 0 | 0 | 1.0 | normal | warthog | nav | 1 | 0 | 0 | rally, team min |
| 24 | team_oddball :6314 | oddball | 1 | 2 | 10 | 5 | 0 | 0 | 0 | 1.0 | normal | none | nav | 1 | 0 | 1 | 1 ball, normal, spawn delay 0 |
| 25 | team_king :6528 | king | 1 | 2 | 10 | 5 | 0 | 0 | 0 | 1.0 | normal | warthog | nav | 1 | 0 | 0 | moving hill |
| 26 | team_slayer :6079 | slayer | 1 | 50 | 10 | 10 | 0 | 0 | 0 | 1.0 | normal | warthog | trk | 1 | 0 | 0 | - |

Notes (C unless marked):
- team_oddball builder `game_engine.c:7228` has NO `= { 0 }` (all 25 others do): name, pad, upper flag bits, game_engine_variant pad left from stack. Port: zero it (ADAPT, retail effect H).
- No builder sets human_readable_game_description; names come only from the disk write (`playlist_profile.c:626-631`).
- Port mp_engine.h:21 "Slayer uses neither [lives / odd man out]": true for #1 / #26 only; #3 elimination (lives 1) and #5 endurance (lives 5, OMO) need both.

## 2. Variant options

### 2.1 Fields (game_engine.h)
- game_variant 0x68 B (`:141-150`): description wchar[12], game_engine_index, universal_variant, engine union, flags word.
- universal_variant (`:66-86`): teams, flags (bits `:22-31`), goal_radar, odd_man_out, respawn_time_growth, respawn_time, suicide_penalty, lives, health (real), score_to_win, weapon_set, vehicle_set.
- engine union (`:88-139`): ctf {assault, reset_on_capture, flag_must_reset, flag_at_home_to_score, single_flag_time}; slayer {no_death_bonus, no_kill_penalty, kill_in_order}; king {moving_hill}; oddball {random_start, ball_spawn_delay, speed_with_ball, trait_with_ball, trait_without_ball, oddball_ball_type, ball_spawn_count}; race {race_type, team_scoring}.
- game_variant_options (`:217-239`, 0x1C B): PORT ONLY, "the PC version's gametype options that the Xbox's variant has not" (`:152-156`). Xbox play = `game_engine.c:4257-4275` game_variant_options_default: all 0 except friendly_fire ON, loadout category, AR / pistol, radar_players from MS bit, vehicle_set[2] = variant's.
- Enums (`game_engine.c:673-708`): weapon sets 0..10 Xbox (normal, pistols, assault rifles, plasma, sniping, no sniping, rockets, shotguns, short range, human, no grenades) + 11..13 PC (covenant, classic, heavy); goal_radar 0 tracker, 1 nav point, 2 none; vehicle sets 0 default, 1 none, 2 warthog, 3 ghost, 4 tank.

### 2.2 Option x use x port
Use cites game_engine.c unless named. Port = grep of wt-mp src 11-03.

| Option | Type / Xbox UI values (sec 4) | Where OpenCE uses it | Port |
|---|---|---|---|
| teams | bool | :7156 colour, :5251 indicators, :7000 win, slayer.c:523 HUD | PORTED mp_engine.h:52, :112 |
| score_to_win | long; slayer 5/10/15/25/50 | each engine (sec 3) | PORTED kills only; menu 10/15/25/50 (menu.h:627) = DEPARTURE (no 5) |
| respawn_time | ticks; 0/5/10/15 s | :4978 player_killed | PORTED mp_engine.h:57, :188 |
| respawn_time_growth | ticks; 0/5/10/15 s | :5031-5043 (cap x5, killer -1 step) | PORTED mp_engine.h:189-197, not in menu |
| suicide_penalty | ticks; 0/5/10/15 s | :4978 | PORTED mp_engine.h:198 |
| lives | 0/1/3/5 | :1106-1160 title "(n lives)", :5744-5758 out of lives, :9315 no spawn | NOT (only HUD strings mp_hud.h:68-70) |
| odd_man_out | bool | :5711-5742 last to die waits, :9319 | NOT |
| health | real 0.5/1/1.5/2/3/4 | :7694-7701 damage / PIN(0.25,4) | PORTED mp_level.h:41-45, :100; not in menu |
| flag bit0 draw in motion sensor | "other players on radar" | :5299-5318, :5320-5340 hud tracker | FIELD mp_engine.h:53 =1; HUD use H (level.c:21185 sets tracker = campaign_mode) |
| bit1 friendly navpoints | "friends on screen" | :5245-5254 (teams only) | FIELD mp_engine.h:54; no HUD reader found (grep) |
| bit2 infinite grenades | bool | :3609-3614, :3088 no grenade pickups, :9134 spawn full | NOT |
| bit3 no shields | bool | :5278-5287, :4195-4213 shield 0, :3059 no overshield | NOT |
| bit4 always invisible | "invisible players" | :4057-4071 camo powerup each tick, :3064 no camo pickup | NOT |
| bit5 generic starting equipment | generic / map | :9126 skip handle_custom_starting_equipment | NOT (S5 check, MP_PARITY_GAPS A1) |
| goal_radar | 3 values | :5768 objectives on tracker, :5795 nav points, :5331 tracker default | NOT (Slayer = tracker) |
| weapon_set | 11 Xbox | :7785-7930 remap_weapon, :3071 grenades, :9148 spawn grenades | NOT (normal implied) |
| vehicle_set | 5 | :7720-7783 remap_vehicle, :7310 predict, race.c:388 | NOT (no vehicles: F15.v) |
| slayer no_death_bonus / no_kill_penalty | bool | slayer.c:350-390, :599-615 | PORTED mp_engine.h:131-143, :305-306; not in menu |
| slayer kill_in_order | bool | slayer.c:405-466, :488-493, :617-664, game_engine.c:5464-5465 tracker | NOT (field kept 0, mp_engine.h:55) |
| PC time_limit | min, 0 none | :5578-5582 end, :1164-1179 title | FIELD mp_engine.h:58, :309, default 0 = Xbox |
| PC friendly_fire | 4 modes (h:157-164) | :7654-7691 | PORTED on/off only (mp_engine.h:60; level.c:38586), default ON = Xbox |
| PC friendly_fire_penalty | s | :5088-5098 | PORTED 0 (mp_engine.h:59, :199-201) = Xbox |
| PC vehicle_respawn_time | s, 0 never | :4722-4730 returns at 0 | n/a: Xbox default never (sec 2.3) |
| PC auto_team_balance | bool | :5055 | NOT, n/a (no join / quit) |
| PC radar_players | all / friends / none | :5306-5317 | NOT; default from bit0 = Xbox |
| PC vehicle_set[2] + counts | per team | :7617-7648, :7732-7760 | NOT |
| PC loadout / primary / secondary | category / custom | :7804, :9122 | NOT; default category = Xbox |
| PC no_map_weapons | bool | :8887 | NOT; default 0 = Xbox |

### 2.3 Correction: vehicle respawn
`game_engine.c:4833-4841` game_engine_update_vehicle_respawn returns when vehicle_respawn_time <= 0; header `game_engine.h:254` "0: never (the Xbox game's)"; default options csmemset 0 (`:4152`). So Xbox play: game engine never respawns vehicles. C. MP_PARITY_GAPS A1 row "Vehicle respawn MISSING" = not owed for Xbox parity; only if Lead wants PC option (DEPARTURE). Other respawn path (object / scenario) not traced: H.

## 3. Per mode

### 3.0 Map data (needs vs mpgame.bin)
OpenCE map check `game_engine.c:8405-8504` game_engine_verify_current_map (errors silent, not fatal): ctf flag team 0 + 1, no duplicate, range 0..1 (:8195-8211); hill team 0 + 1 (:8213-8220); oddball spawn 0 + 1 (:8221-8228); race track 0 + 1, no duplicate (:8229-8240); >= 4 starts per engine type (:8242-8272); >= 1 equipment per type (:8274-8288). C.
Flag team_index = invader "usage id" (export_netgame.py:122; port mp_netgame.h:77-82). Exporter writes all 9 types (`FLAG_TYPES` export_netgame.py:37 = OpenCE scenario_definitions.h:47-59 order). C. Reader keeps every row (mp_netgame.h:46); names only CTF / teleport (:13). C.
Bake read 11-03 (disc3 mpgame.bin, this session, C):

| Map | ctf flag | oddball | race track | race vehicle | hill rows (ids) | teleport | Modes the data allows |
|---|---|---|---|---|---|---|---|
| Blood Gulch | 2 (0,1) | 9 (0-8) | 5 (0-4) | 16 (usage 1) | 155 (10 ids: 0,1,4,5,6,7,9,11,12,15) | 2+2 | all 5 |
| Hang 'Em High | 2 (0,1) | 5 (0-4) | 11 (0-10) | 0 | 74 (14 ids 0-13) | 0 | all 5; race on foot only |
| Midship (H2) | 0 | 0 | 0 | 0 | 0 | 0 | Slayer only (DEPARTURE unless flags authored) |

BG hill ids 0 (34 rows), 1 (21), 7 (15), 9 (19), 12 (29) exceed MAXIMUM_HILL_POINTS 12 (king.c:111): find_hill asks max 12 (king.c:858-866), find_netgame_flags keeps first 12 in tag order (game_engine.c:5648-5649). Same on Xbox = parity, no action. C.

### 3.1 Slayer / Team Slayer (port has)
- Score: enemy kill +1 killer (+team), team kill / betrayal -1 (slayer.c:468-504). Suicide: no score (killing_player = self is friendly? H; port treats as friendly, mp_engine.h:155). Win: slayer_player_update score_team >= score_to_win (slayer.c:666-672). Speed: :350-390.
- Kill in order (phantoms): only the target kill scores (:488-493); target random eligible enemy (:405-466); target nav point "target_blue" (:637-644); new target message (:459-462). NOT ported.
- Spawn: any team's start (slayer_test_flag only flag 1, slayer.c:277-290; default rate game_engine.c:3611-3623 checks test_flag(0)). Port same (mp_engine.h:390-397). C.
- HUD: score "place, kills of max" (slayer.c:554-583); start sound slayer 0x15 / team slayer 0x23 (slayer.c:246-255; port MP_SOUND_SLAYER 21 / TEAM 35 mp_hud.h:173). Tracker hidden unless MS bit: hud_draw_motion_sensor slayer w/o kill_in_order default FALSE (game_engine.c:5464-5465). C.

### 3.2 King of the Hill / Team King
- Hill: netgame flags type hill, same team_index = one hill; convex hull 2D of first 12 points, 1 point -> 2x2 wu square (king.c:845-925); inside = bounding sphere centre z in [min-0.1, max+0.8] and in hull (:927-957). Hill ids collected at load (:399-438), start hill id 0 (:440). C.
- Moving hill: every 60 s (HILL_MOVE_TIME :115) random other id, sound hill move (:780-809). Fixed hill (king, king pro) = id 0 whole game. C.
- Score: per tick, each team (FFA: player slot) with a player inside +1 tick, once per tick (:466-481); player time_on_hill +1 (:473). Win: score >= score_to_win x TICKS_PER_MINUTE (:482, :518-519). C.
- Contested: NO scoring gate. hill_state (contested / controlled / uncontrolled) only drives sounds (:959-1068: contested sound when hill was held > 10 s :989-990, controlled sound at 10 s held :1064-1065). C. (Halo memory "contested = nobody scores" is not OpenCE: H, Scholar check retail.)
- Sounds: king 0x24 / team king 0x20 start (:362-371); 60 / 30 s left, red / blue variants (:484-511); tick every 5 s held (:512-517); hill move 0x1E; contested 0x27; controlled 0x28 (:122-136). C.
- HUD: state message "you are on the hill" (:521); score = time string (:373-397); nav point "crown_blue" at hill centre for players NOT on it (:771-778, :811-816); hill boundary drawn as dynamic quads 0.8 wu tall, globals hill_shader, u tiled per wu (:238-321). C.
- Spawn: king table test_flag + starting_location_rating NULL (:1122, :1127; slot order game_engine.h:299-372) -> any start (NULL test_flag reads FALSE: H, game_engine_test_flag body not read); no engine rating. C. Starts must match type king (game_engine.c:7725-7728).
- Kills: king_engine_player_killed_player empty (:331-338): kills score nothing. C.

### 3.3 Oddball family (oddball, team oddball, reverse tag, accumulation, juggernaut, stalker)
- Ball = weapon object from globals multiplayer_information.ball (game_engine.c:5782-5796); owner_team_index = ball index (oddball.c:613). C.
- Ball types (:145-150): normal 0 = pick up, score by time; magic 1 = passed by killing ("it"), score by time; terminator 2 = passed by killing, score = kills (:348-381). C.
- Spawn: normal balls created after 15 s each, cumulative (ball 2 at 30 s ...) (:711-721, :127); kill-transfer types: no object, ball_spawn_timer 0 (:722-731). `ball_spawn_delay` set by builders only, never read (grep game/ + interface/). C.
- Position: flag type oddball, team_index = ball index unless random_start; else random oddball flag (:505-592). C.
- Reset: ball untouched 40 s on the map -> back to spawn, message "ball reset" if touched, sound hill move if <= 2 balls (:127-131, :623-644, :854-870). C.
- Score (time): per tick per ball held +1 individual + team (:775-783, :440-446); win team score >= score_to_win x 1800 ticks (minutes) (:699-701, :480-481). Kill-transfer types (magic, terminator): terminator carrier kill or kill as carrier +1 (:1062-1073); any kill +1 while a ball is free (:1075-1078); killer takes the free / dead carrier's ball (:1080-1122). C.
- Carrier: speed 0.75 slow / 1.0 normal / 1.25 faster (:755-772); camo depowered unless trait invisible (:758-759); ball ammo counter = seconds held (:810-824). Traits (:159-165, :1151-1166): invisible (game_engine.c:4163-4168), extra damage x1.5, damage resistant x0.5 (game_engine.c:7916-7927). C.
- Sounds: oddball 0x13 / team oddball 0x21 at 2 s (:917-923); play ball 0 on spawn (:935); 1 min / 30 s to win, red / blue variants (:448-478); tick every 5 s (:815-821). C.
- HUD: messages you / ally / enemy has the ball, you are it ... (:167-179); score = time or count (:990-1039); nav "ball_blue" on each ball (:843-850), "target_blue" on carrier in kill-transfer types (:941-969). C.
- Spawn rule: oddball_test_flag only flag 1 (:1136-1149) -> any start. C.

### 3.4 Race family (race, rally, team race, team rally)
- Track: flags type race track, team_index = order 0..31 (MAXIMUM_RACE_FLAGS :123); duplicates renumbered at load (:414-457); lap_completed_value = bit per flag (:1493-1523); nav "flag_blue" on every flag (:1513-1520). C.
- Touch: on foot within 1.5 wu, height 0.6; in vehicle 2.5 wu (:1390-1409). C.
- race_type (:130-136): normal = in index order from lowest (:660-681, :1529-1533); any order = any untouched, then the first touched again ends lap (:652-659, :682-685); flag rally = one random flag, each touch = 1 lap, new random flag (:648-651, :690-730, :760-764). C.
- Score: laps; team_scoring min / max / sum over the team's players (:138-144, :562-591); win team_laps >= score_to_win (:593-596); team min: a member short of laps and out of lives / quit ends the game (:793-818, :1466-1472). Best lap message (:546-557). C.
- Catch-up: 1 lap behind speed 1.1, 2+ 1.2 (rally: laps / 3) (:820-853). C.
- Vehicles: at tick 2 delete old, spawn at race vehicle flags nearest each player, max 8 (:124, :1310-1370, :1418-1431); kind by vehicle_set: default = warthog, scorpion, then ghosts to 6; warthog 4; ghost 8; tank 4; none 0 (:364-412). Announces race / team race + vehicle names (:1438-1462). C.
- Sounds: race 0x14, team race 0x22, warthog 0x17, ghost 0x18, scorpion 0x19, countdown timer 0x1A per touch (:748), timer end 0x2A per lap (:606). C.
- Kills: race player_killed_player at :864 (body not read: H nothing scores). Spawn rating: race table entries not read (H any start).
- Needs F15.v vehicles on BG (HEH has 0 race vehicle flags = on foot). C (data).

### 3.5 Capture the Flag (ctf, invasion, iron ctf, ctf pro)
- Teams forced ON (game_engine.c:7420; error if not, ctf.c:459-462). Flag = globals multiplayer_information.flag weapon (game_engine.c:5766-5780); one per team at ctf flag (team_index) rows (ctf.c:471-520, :1146-1188). C.
- Capture: carrier of enemy flag within 1.0 wu of own flag point (:608); with flag_at_home_to_score (and not single flag) own flag must be unhandled (:612-619) else failure sound every 4 s (:142, :628, :1306-1318). Score team +1, player flag_scores +1 (:1199-1228). Win any team >= score_to_win (:823-831). C.
- Own flag: cannot pick up own unhandled flag (:401-423); touching own handled flag returns it (+flag_returns) unless flag_must_reset (:759-781); untouched 17 s on map -> auto return (:143, :684-707). Enemy pick: flag_grabs, "team has the flag" warning (:784-800); repeat warning every 20 s (:141, :1390-1408). C.
- Assault (invasion): flag slots swapped: attack the other base (:483-484); no grab warning (:788). Single flag (single_flag_time > 0): one random flag, sides swap when timer ends and flag not carried, messages defense / attack (:501-513, :656-681, :1190-1197). C.
- Carrier: camo depowered (:576-577). Nav: "flag_blue" on each flag for the other team (:713-721), "default" on the capture point for the carrier (:722-738). C.
- Spawn: ctf_test_flag(0) TRUE = own team's starts only (:1133-1142 + game_engine.c:3618-3623); assault rating favours starts near enemy flag after 1 s (:1100-1131); start nearer enemy flag than own marked bad team 3 at load (:524-565). C.
- Sounds: capture the flag 0x16 start (:392-399); red / blue has the flag, returned, score 0x8-0xD; flag failure 0x1C; red / blue team ctf 0x25 / 0x26 (single flag) (:154-166). C.
- Kills: ctf_engine_player_killed_player :363 (body not read: H nothing scores; flag drop is item code, H).

### 3.6 Shared
- Announcer table 44 ids, queue 5, first delay 2 s (`game_engine_multiplayer_sounds.c:35-88`). C. Port MP_SOUND_COUNT 44 (mp_hud.h:174). C.
- Goal slots `global_goal` (game_engine.c:923) feed nav points (:5791-5833) and tracker objectives (:5760-5789). Port MP HUD has no nav point code (grep mp_hud.h "nav" 0 hits); campaign nav point renderer exists (level.c:21110-21252) = reuse candidate. C.
- Predict at load: flag / ball weapon only for ctf / oddball, vehicles by set (game_engine.c:7494-7533). C.

## 4. Setup UI

### 4.1 Game data (lobby text / bitmaps), interface/ui_widget_game_data_input_functions.c
- multiplayer_game_set_text_box_for_map_name :2409-2498: 13 retail maps by name (beavercreek, sidewinder, damnation, ratrace, prisoner, hangemhigh, chillout, carousel, boardingaction, bloodgulch, wizard, putput, longest), else 13 unknown. Bitmap same order :2683-2772. C.
- multiplayer_game_set_text_box_for_game_ruleset :2500-2580: CTF / assault / single flag ctf / single flag assault; slayer; oddball / reverse tag (type 1) / juggernaut (type 2); king; race / rally (type 2). C. Bitmap per engine :2774-2814.
- multiplayer_game_set_text_box_for_teams_noteams :2582-2602; teams_no_teams_mp_game_bitmap_update :2995-3010. C.
- multiplayer_game_set_text_box_for_score_limit :2604-2633 (number); _score_limit_type :2635-2681: captures (ctf), frags (slayer, juggernaut), minutes (oddball, king), laps (race). C.
- multiplayer_game_set_text_box_for_number_of_players :2816-2847; multiplayer_edit_profile_set_ruleset_textbox_string_index :2849-2895. C.
- Variant list: mutliplayer_settings_select_list_update_displayed_items :3235 (3-wide spinner, descriptions tag `ui\shell\strings\game_variant_descriptions`), game_options_menu_update_text_desc :2273-2344, _pic_desc :2346-2407. C.

### 4.2 Variant editor (Xbox), interface/ui_widget_event_handler_functions.c (profile byte offsets = game_variant layout, game_engine.h:150-157)
| Screen (init fn, line) | Rows -> field (values) |
|---|---|
| player options :5279 | lives 0x38 (inf/1/3/5 :5299-5304); max health 0x3C (50/100/150/200/300/400 % :5314-5322, write :5582-5587); shields bit3 (:5332); respawn time 0x30 (0/5/10/15 s :5345-5350); respawn growth 0x2C (0/5/10/15 s :5360); odd man out 0x28 (:5370); invisible players bit4 (:5383); suicide penalty 0x34 (0/5/10/15 s :5396-5405) |
| item options :4614 | infinite grenades bit2 (:4630-4646); vehicle set 0x48 (5 :4649-4662); weapon set 0x44 (11 :4665-4684); starting equipment bit5 (:4687-4697) |
| indicator options :4556 | radar display = goal_radar 0x24 (tracker / nav / none :4570-4581); other players on radar bit0 (:4584-4594); friends on screen bit1 (:4597-4607) |
| slayer rules :4910 | death bonus 0x4C; kill in order 0x4E; kill penalty 0x4D; kills to win 5/10/15/25/50 (:4967-4973; 75-500 = port PC extra :4974-4980); teams 0x1C |
| ctf rules :5003 | assault 0x4C; single flag 0x50 (off/1/2/3/5/10 min :5035-5042); flag must reset 0x4E; flag at home to score 0x4F; captures to win 1/3/5/10/15 (:5078-5084) |
| koth rules :5092 | moving hill 0x4C; score to win 1/2/5/10/15 min (:5124-5130); teams |
| oddball rules :5151 | trait with ball 0x54 (none/invis/extra dmg/resist); trait without 0x58; speed with ball 0x50 (normal/slow/faster order :5200-5204); ball type 0x5C (normal/reverse tag/juggernaut); random start 0x4C; ball count 0x60 (1-16 :5241-5244); score to win 1/2/5/10/15; teams |
| racing rules :4833 | team scoring 0x50 (min/max/sum); race type 0x4C (normal/any order/rally); laps 1/3/5/10/15/25 (:4880-4887); teams |
Change handlers mirror: playlist_profile_change_* :3599 item, :3696 indicator, :3767 ctf, :3858 racing, :3931 koth, :3989 slayer, :5413 oddball, :5545 player. C.
Port menu (menu.h:619-627, 11-03): GAME TYPE (2). 11-20: GAME TYPE offers 7 (mp_types.h). Rest of the row list: MAP, BOTS, TEAM, SCORE 10/15/25/50, BOT SKILL, START. Missing vs Xbox: every screen above but kills to win; SCORE lacks 5 (DEPARTURE or fix). Rows are DC pad list, not Xbox widget tags (ADAPT, as menu.h:617-619 says).
`networking/network_game_preferences.c`: 5 lines, empty. C.

## 5. Mode x port status x cost
RAM = engine state only, from structs read, 8 players. Objects / VRAM / AICA = owed (tag sizes). Each new mode also needs the menu rows (sec 4.2) and HUD text rows (multiplayer_game_text strings, port mp_hud.h table).

| Mode (variants) | Port | Needs (beyond Slayer) | RAM state | VRAM | AICA (new sound ids) |
|---|---|---|---|---|---|
| Slayer (1) | PORTED | - | in mp_game_t | 0 | 0 |
| Team Slayer (26) | PORTED | - | in mp_game_t | 0 | 0 |
| Slayer variants (2-7) | NOT | lives, OMO, no shields, invisible, weapon set, generic eq, goal radar, kill in order + nav | +~0.1 KB (H) | 0 (nav icons: hud globals, owed) | 0 |
| King / Team King (13-15, 25) | NOT at 11-03; 11-20 KING and CRAZY KING offered, played 11-17; King Pro and Team King not offered | hill hull + test, quads with hill_shader, crown nav, state message | king_globals ~0.5 KB (H: 12 pts x 12 B + hull 12 x 8 B + 8 x score / tick / on-hill) + hills[64] 128 B (king.c:112) | hill_shader bitmap owed | 12 ids (0x2-0x7, 0x1E, 0x20, 0x24, 0x27, 0x28, 0x2A), size owed |
| Oddball family (8-12, 24) | NOT at 11-03; 11-20 ODDBALL offered, played 11-17; other variants not offered | ball weapon object (globals), pickup, reset, traits, carrier speed, nav | oddball_globals ~0.2 KB (oddball.c:217-226: 4 + 2 x 8 x 4 + 16 x 8 B) | ball model + bitmap owed | +3 ids (0x0, 0x13, 0x21; rest shared with King) |
| Race family (16, 17, 22, 23) | NOT at 11-03; 11-20 RACE offered (normal race only) | track bits, touch test, catch-up speed, race vehicles | race_globals ~0.12 KB (race.c:209-219, 8 players) | vehicle models = F15.v | 7 ids (0x14, 0x17-0x1A, 0x22, 0x2A) |
| CTF (18-21) | NOT at 11-03; 11-20 CTF offered, played 11-17; Invasion, Iron CTF, CTF Pro not offered | flag weapon object, team starts, carrier rules, return timers, nav | ctf_globals < 0.1 KB (ctf.c:216-222, 2 teams) | flag model + bitmap owed | 10 ids (0x8-0xD, 0x16, 0x1C, 0x25, 0x26) |
| Terminator / stub / bomb / defend | n/a | unused retail (sec 1.1) | 0 | 0 | 0 |

Gate per mode (unchanged): no resident growth without offset, end-load heap >= 2 MB BG / HEH / Midship, UPFAIL 0, VRAM free >= reserve, MP ELF only (campaign ELF byte-identical).
Bots: every new mode needs bot goals (hill, ball, flags, track) = DEPARTURE work (bots are already DEPARTURE, F15). Not costed here.

## 6. Proposed tracker rows (text for FEATURE_GAPS.md; F15.m is MIDSHIP, so suffix numbers)
- F15.mode1 | MP modes + settings parity doc vs game_engine*.c | DONE 11-03 doc, LIVING | MP_MODES_PARITY.md | parity
- F15.mode2 | MP universal options missing: lives, odd man out, no shields, infinite grenades, always invisible, weapon set, goal radar, generic starting eq | OPEN | game_engine.h:22-31, :66-86; game_engine.c:5912-5926, :5711-5742, :5278-5287, :3609, :4057, :7785, :5768, :9126
- F15.mode3 | MP Slayer built-in variants 2-7 (Slayer Pro, Elimination, Phantoms, Endurance, Rockets, Snipers) | OPEN, needs F15.mode2 (+ F15.mode9 for Phantoms) | game_engine.c:6280-6443, :6559; playlist_profile.c:206-233
- F15.mode4 | MP SCORE menu 10/15/25/50 vs Xbox kills to win 5/10/15/25/50 | OPEN (add 5) or DEPARTURE (reason) | ui_widget_event_handler_functions.c:4967-4973; menu.h:627
- F15.mode5 | MP King of the Hill + Team King (King, King Pro, Crazy King, Team King) | PARTLY 11-20: King and Crazy King offered; King Pro and Team King OPEN | game_engine_king.c:454-1335; game_engine.c:6152-6212, :6497-6557
- F15.mode6 | MP Oddball family (Oddball, Reverse Tag, Accumulation, Juggernaut, Stalker, Team Oddball) | PARTLY 11-20: Oddball offered; the other variants OPEN | game_engine_oddball.c:337-1166; game_engine.c:6445-6665
- F15.mode7 | MP Race family (Race, Rally, Team Race, Team Rally) | PARTLY 11-20: Race offered; Rally, Team Race, Team Rally OPEN; needs F15.v (BG vehicles) | game_engine_race.c:364-1541; game_engine.c:6902-7028
- F15.mode8 | MP Capture the Flag (CTF, Invasion, Iron CTF, CTF Pro) | PARTLY 11-20: CTF offered; Invasion, Iron CTF, CTF Pro OPEN | game_engine_ctf.c:441-1287; game_engine.c:6762-6900
- F15.mode9 | MP goal nav points + objective tracker (crown, ball, flag, target) + King hill boundary quads | OPEN | game_engine.c:5928-6001; king.c:238-321
- F15.mode10 | MP per-mode announcer samples (King 12, Oddball +3, Race 7, CTF 10 ids) | OPEN, AICA KB owed from bake | game_engine_multiplayer_sounds.c:35-82
- F15.mode11 | Midship has 0 netgame flags: Slayer / Team Slayer only | DEPARTURE (data: H2 map, no CE flags) unless Cortana authors flags | mpgame_midship.bin read 11-03; game_engine.c:8405-8504
- F15.mode12 | MP variant editor screens (player / item / indicator / per-mode rules) as DC menu rows | OPEN, ADAPT (pad list) | ui_widget_event_handler_functions.c:4556-5405
- F15.mode13 | Correction to F15.v: game-engine vehicle respawn is PC option, Xbox default never | DONE note; F15.v respawn part = DEPARTURE only if wanted | game_engine.c:4833-4841; game_engine.h:254
- F15.mode14 | team_oddball builder not zero-initialised in OpenCE: port must zero | OPEN (with F15.mode6), ADAPT | game_engine.c:6482-6519
