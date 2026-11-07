# MP CARNAGE SPEC (F15.e) -- copy OpenCE carnage report + scoreboard

Agent-only. Author Parity, 2026-11-04. Order: Lead, her word "Copy how OpenCE does its carnage report." Full-screen layout only (her ruling, no compact panel).
Source = OPENCE_SOURCE (config key). All path below relative to it. Tag: **C** confirmed (file:line read), **H** hypothesis (tag data not in source / not traced), **ADAPT** port choice.

## 1. Two screens, one data (C)

| Screen | OpenCE | When | Layout |
|---|---|---|---|
| IN-GAME SCOREBOARD | `game/game_engine.c:2056 game_engine_rasterize_scoreboard` (called :2531 from :2508 `rasterize_in_game_score`, from :3990-4027 `game_engine_post_rasterize_in_game`) | BACK held (:4008-4019), OR whole `postgame_delay` 7 s (:4010) | full screen, centred, text 0.75 scale (:1736 SCOREBOARD_SCALE) |
| POSTGAME CARNAGE REPORT | `game/game_engine.c:2724 game_engine_post_rasterize_post_game` (via :4310-4331 and :4355-4376) | `postgame_state` rasterize_delay + rasterize (after the 7 s) | absolute 640x480 coords, bitmap behind |

C: the 6-row top-left block (:2508-2648, tab stops 80/125/200 narrow, 130/195/315 wide, :1413-1418) is the **Xbox original** in-game score, used only when `local_player_count() > 1`. The full-screen scoreboard (:1471-2506) is a `port:` addition of OpenCE for one view. DC = one human, so DC copies :2037 (her ruling = full screen). Both are OpenCE.
Other: "Hold BACK for score" = string 100, `_game_engine_message_press_back_for_score`, shown in the HUD state line while `game_time < 15 s` (:9241-9249; format :8735-8745). Port already swaps in the score line (mp_hud.h:22).

## 2. Timeline of a match end (C)

1. `game_engine_end_game` (:5680-5692): state `postgame_delay`, `postgame_timer = 7.0`, game-over sound, `ui_widgets_close_all()` (pause menu shut).
2. 7 s: HUD gone to scoreboard at once (fade rule below), title row = OUTCOME (strings 55-59, :1181-1265). Last 2 s: sound class gains down (:4860-4868).
3. timer <= 0 (:4870-4877): `postgame_progress = 0`, state `rasterize_delay`, `postgame_timer = 5.0`, every player unit killed (:4887).
4. rasterize_delay 5 s (:5215-5220): report drawn, prompt alpha = progress = 0 (invisible). Then state `rasterize`.
5. rasterize (:5222-5238): `postgame_progress` rises to 1 over 1 s (prompt fades in). Wait for button: A (button 0/12) = host `network_game_server_reset_to_pregame`; B (1/13) = `network_game_abort`. No timeout. Postgame menu widget over it (`interface/ui_widget.c:4737-4786 network_game_reset_to_pregame_ui`, `render_ui_widgets_postgame` :7213).
6. `game_engine_switch_to_postgame` (:5648): no server -> straight to state `rasterize` (skips 7 s + 5 s). Only network paths call it (:4911 and client manager). **H**: local match uses end_game (:4855).
Fade of the scoreboard (:4007-4024): 2.0 per second in and out (0.5 s), alpha = `linear_to_non_linear_alpha` (curve **H**).

## 3. Postgame report layout, 640x480 (C, :2671-2964)

Bitmap: hud globals `carnage_report_bitmap` (`interface/hud_definitions.h:147`) full 640x480 (:2716-2730). Art = tag data, not in source. **H** content (title art, frames). **ADAPT**: flat quads + menu text, no VRAM (port today).
Font: `hud_globals->messaging.single_player_font` (:2696). Row y = `row * 18` (`drawline` :2650-2669, line 18, spacing 8). Colours (:4112-4130 `get_postgame_hilite_colors`):
- winner_color 0.459 0.729 1.0 (light blue) = ALL normal text.
- normal_color 1.0 1.0 0.0 (yellow) = place text of a LOCAL player (:2833-2835).
- hilite_color 0.98 0.96 0.96 (near white, :3171-3180) = best of a column.

Rows, top to bottom:
1. Team game only (`global_variant.universal_variant.teams`): rows 4 and 5 (y 72, 90), tab stops 50/200: "Red Team" at x 50, team score at x 200. Strings 65/66 `"\tRed Team\t%s"`, `"\tBlue Team\t%s"`. Score text = `game_engine->format_team_name` (it is the *team score string*: slayer_get_team_score_string `game_engine_slayer.c:316`). Winner first (:2742, :2754-2758). Tie: `did_team_win` returns NONE (-1, nonzero) so red first (:7012-7013). Colour winner_color (NOT team colour).
2. Header row 7 (y 126). Tab stops 50/125/250/350/410/500: Place (str 67), Name (68), score name (gametype), Kills (69), Assists (70), Deaths (71). Colour winner_color.
3. Player rows 8..19 (y 144 + 18 n), max 12 (`select_players_to_display(..., 12)` :2824; if more players than 12, local players pulled in at the bottom, :1627-1671). Columns at stops: place text x 50, name x 125, score x 250, kills x 350, assists x 410, deaths x 500.
   - Place = `get_place_string` (:1036-1053): str 36 + (place & 0x7F) = "1st".."16th"; past 16 spelled (port: `place_ordinal_string` :1001). **NO tie marker in the row** (tie shown only in the scoreboard title). 
   - Name: player name; in team game red 0.8 0.4 0.4 / blue 0.4 0.4 0.8 (:2848-2857), else winner_color.
   - Score: `format_player_score` (per gametype, section 5). Kills `statistics.kills[0]`, Assists `assists[0]`, Deaths `deaths`.
   - Column best -> hilite: `postgame_statistic_get_rating(...) == 0` (:2864-2904, def :6860-6885): rating counts distinct scores above the player, so ALL tied-best get hilite. Deaths inverted (lower is best, :1482). Score uses the rank score (clamped -1000, :8755).
4. Prompt at y 410 (:2915-2960): host: x 380, str 72 `"\t%b-button =quit    %a-button =pick game"`; client/local: x 520, str 73 `"\t%b-button =quit"`. Colour winner_color, alpha = `postgame_progress` (fade 1 s after the 5 s). Icons via `draw_string_and_hack_in_icons`.
Extent: x 50 .. ~530 (Deaths col), y 72 .. 368, prompt 410. Inside the 40 px TV safe margin except the client prompt (x 520 + text may pass 600, **H** width).

## 4. In-game scoreboard layout, full screen (C, :1713-2506)

Laid out in virtual space `width = screen / 0.75 = 853`, drawn scaled 0.75 about the title's top-left. Font `hud_get_font_index()` (:1197, single-player HUD font), `line_height = leading + descending + ascending` of the font. (H: value; font tag.)
- Column (virtual): place 55 + name 150 + score 95 + ping 40 = 340; gap 40 (:1718-1723). Real px at 0.75: 41 / 112 / 71 / 30 = 255; two columns + gap = 540. Ping column = network only (DC: none; the width still counts for centring, :2171).
- Rows per column: `(480 - 6*lh) / 0.75 / lh - 2 - 2 - extra` (:2111). lh 16 gives 28 rows, so 8 players never scroll. Scroll, footer "1-8 of 12", wheel, vote kick, pointer menu (:2074-2502) = PC/network only. **Skip on DC.**
- Team columns when `has_teams && scoreboard_team_columns() (default TRUE, :1850) && width >= 2*340+40` (:2124). Red = column 0 left, blue = column 1 right (:2128). Players keep global rank order; place text is the GLOBAL place (:2347). Free for all: one list, a second column only when rows run out (:2142).
- Centred vertically on `2 + shown_rows` lines, never nearer the top than 4 lines (:2174-2182).
- Panel behind: `display.scoreboard_background` default rgba 16/16/16/150, half a line of padding (:1747-1787, :2184-2202). **H** whether default config is on.
- Rows (y = top + row*lh):
  - row 0 TITLE (`game_engine_generate_title_string` :1089-1396), grey 0.7. Free for all: "In %s place with %s %s" (64) / "Tied for %s place with %s %s" (63); team: "Red leads Blue %s to %s %s" (60) / blue (61) / "Teams tied at %s %s" (62); secondary = lives (52-54) and ", %s left" for a time limit while active (:1163-1179); outcome 55-59 in postgame_delay.
  - row 1 HEADING: tab `\tPlace\tName\t<score name>\t<Ping>` (str 67, 68, gametype), grey 0.5; in team columns the team colour +0.25 (:2283-2297).
  - rows 2.. players: `\t<place>\t<name>\t<score or Dead/Quit>\t<ping>`. Colour: team game `team_colors` red 0.6 0.3 0.3 / blue 0.3 0.3 0.6 (:2250-2257), else `hud_get_text_color` (HUD tag `state_color`, **H** value). The viewer's own row **brightened +0.4** per channel (:1813-1818, :2417). Status: out of lives str 138 "Dead", quit str 139 "Quit" in place of the score (:2325-2328; not used by Slayer without lives).
  - Score columns here: ONLY place, name, score. **No kills / assists / deaths in the scoreboard** (they are in the postgame report only). C.

## 5. Per gametype columns and sort (C)

Sort = `sort_statistic_buffer_ranking` (:3128-3154): rank score desc, then kills desc, deaths ASC, assists desc. Rank score = `adjust_score_for_ranking(get_player_score)` (:8755-8780): score clamped >= -1000, +1000, bit 0x40000000 if deaths < lives limit, 0x20000000 if not quit. Place = index, a tie (rank compare == 0) sets bit 31 on both and shares the index (:1574-1588). Port `mp_rank_compare/place` = same (mp_hud.h:262-283).
Score column text and header (`format_player_score` / `format_score_name`; engine fields at game_engine.h:328-332):
| Gametype | Player score text | Header | Cite |
|---|---|---|---|
| Slayer | `individual_score` "%d" | str 154 "Score" (0x9A) | slayer.c:292-314 |
| CTF | `flag_scores` "%d" | str 154 "Score" | ctf.c:425-437, :851 |
| King | `time_on_hill` ticks as m:ss | str 158 "Time" (0x9E) | king.c:373-385, :749 |
| Oddball | score "%d" if `terminator_scoring_rules()` else ticks as m:ss | 154 Score / 158 Time | oddball.c:990-1025 |
| Race | `laps` "%d" | str 25 (laps, **H** text: below 36, tag string) or 178 "Flags" for flag rally | race.c:1179-1212 |
Port ships Slayer / Team Slayer (this branch). Others when their engine lands: same table.
NOT in either screen (C, grep): **betrayals, suicides, medals, accuracy, kill streak**. `statistics.suicides` bumps deaths only (game_statistics.c:128-131). The port keeps suicides/betrayals fields (mp_engine.h:70) for respawn penalty, not display.
Kills semantics (C, game_statistics.c:184-203): `kills[0]` counts ENEMY kills only; a team-mate kill goes to `friendly_fire_kills`. **H/check (Senior)**: port `p->kills` must not count betrayals.
Assists (C, game_statistics.c:205-222): `assist_damage = 0.4 * best_attacker.damage_inflicted`; every attacker with `damage > assist_damage` (or the killer attacker), not the credited player, enemy of the dead -> `assists[0]++`. Attackers recorded within 180 ticks (`recent_kill_time`, :139,:156), best attacker by damage. Port already keeps `mp_attacker_t {player, damage, tick}` (mp_engine.h:224) -> assists CAN be built; closes the F15.e assists DEPARTURE.

## 6. Data the port holds (mp_game_t, mp_engine.h:51-83)

| Spec field | Port source | Status |
|---|---|---|
| place, tie | `mp_rank_place` (mp_hud.h:273) | OK |
| name | `mp_hud_name(g, i)` | OK |
| score | `p[i].score` (individual_score) | OK |
| kills / deaths | `p[i].kills`, `.deaths` (uint16) | OK (kill semantics check) |
| assists | none | GAP: build from attackers |
| team score | `team_score[0/1]` | OK |
| teams flag, win | `v.teams`, `mp_hud_did_player_win` (mp_hud.h:287) | OK |
| title / outcome | `mp_hud_score_line` (mp_hud.h:303) | OK, lacks lives + time-left secondary (no limit offered) |
| time limit left | `v.time_limit_min` | not offered; skip |
| local viewer | slot 0 | OK |

## 7. What the port draws now (src/mp_carnage.h:40-96) vs spec

Port = ONE screen (menu-style, card + scrim, header "CARNAGE REPORT", accent bar), shown (a) from the pause menu row CARNAGE REPORT (menu.h:691, level.c:22996-23018), (b) at end_ticks >= 210 (7 s) for 300 ticks then auto-leaves (level.c:38356-38357, :23724). Columns PLACE NAME SCORE KILLS DEATHS right-aligned at 76/140/410/480/556, pitch 22, 8 rows max.

## 8. Gap list (DC fit, 640x480, menu fonts)

| # | Gap | Spec | Verdict |
|---|---|---|---|
| G1 | tie marker "=" after place | OpenCE has none in rows (:2838, :2347) | remove, or ADAPT-keep (Gouache) |
| G2 | no ASSISTS column | col 4, stop 410; rank tie-break uses it | BUILD assists from attackers; also fix `mp_rank_compare` last tie-break (mp_hud.h:268 comment) |
| G3 | column order / stops | Place 50, Name 125, Score 250, Kills 350, Assists 410, Deaths 500 | follow order; stops ADAPT to menu margin (X 60 / R 580); fits at 640 wide with small font (cap 10 px, pitch 18-22) |
| G4 | header line "SLAYER  map  GAME OVER" | OpenCE has no gametype/map line on either screen; art in the bitmap (H) | ADAPT: keep one quiet line (Gouache), mark not OpenCE |
| G5 | best-of-column colour accent amber | hilite 0.98 0.96 0.96 vs other text light blue 0.459 0.729 1.0 | ADAPT to theme; rule (ties all lit, deaths lowest) already same |
| G6 | local player = faint bar | OpenCE: place text yellow (postgame, :2833) / row +0.4 bright (scoreboard) | ADAPT ok; bar keeps |
| G7 | team rows coloured red/blue | OpenCE winner colour on team rows; names coloured | ADAPT ok |
| G8 | report leaves by itself +10 s | waits for A / B, prompt after 5 s + fades 1 s | BUILD: stay until A / B; A = next (MULTIPLAYER page), B = quit; prompt at bottom, left aligned (client text at x 520 clips the safe area) |
| G9 | 7 s outcome = HUD score line only | OpenCE opens the full scoreboard then, title = outcome (:4010, :1181) | BUILD: scoreboard with outcome title for the 7 s |
| G10 | no in-game scoreboard | hold BACK, 0.5 s fade, 3 columns (place/name/score), team columns | BUILD (full screen, her ruling). Pause row CARNAGE REPORT stays as the stand-in (ADAPT: DC has no BACK) |
| G11 | "Hold BACK for score" replaced by score line | string 100 first 15 s | name the DC button; Senior reads pad map (free button in MP). **Not read by me** |
| G12 | team scoreboard in columns | red left, blue right, global place shown | BUILD with G10 |
| G13 | no fade | 0.5 s in / out; prompt 1 s | BUILD (alpha on quads and text) |
| G14 | kills semantics | enemy kills only | Senior: check betray path |
| G15 | players max | OpenCE 12 / 16; port 8 | fine, no scroll, no footer |

Departures to log (tracker DEPARTURE row each): flat quads for `carnage_report_bitmap` (exists, F15.e); no ping / vote / pointer menu / scroll (PC-network features); DC button for BACK; A / B actions; ADAPT colours and the title line.

## 9. Cost (H until Senior's link map)

Draw = flat quads + existing menu text: VRAM 0, AICA 0, disc 0 (as today). RAM: statics only (8-row arrays on stack, rank sort 8 entries); estimate under 2 KB code, resident data 0 (**H**, Senior measures in the b-image size line). Assists adds one `uint16_t` per player to mp_player_t (16 B) if built. No offset needed; gameplay map end-load heap unaffected (MP report is not on the campaign path).

## 10. Open decisions for Lead

1. Which screen the pause row opens: in-game scoreboard (title live, 3 columns) or postgame table. Spec recommends scoreboard (OpenCE shows it mid-game; the postgame layout is the match end only).
2. The DC button that stands for BACK (hold) -- Senior reads CONTROLS / input map.
3. Report waits for A / B (OpenCE) vs timeout (port now). Spec recommends wait (C).
4. Keep gametype + map line (G4)? Gouache.
