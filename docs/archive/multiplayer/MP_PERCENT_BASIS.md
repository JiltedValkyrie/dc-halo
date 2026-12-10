# MP build percent basis (Scholar, rewritten 2026-11-20; scratch copy, Lead commits after b14)

Rule (2026-11-05): MP % = average of Scholar and Parity, rounded down, never lower. Count ONLY booted and proven. CODED-not-booted = 0.
Last Scholar figure before this rewrite: 30 (2026-11-10). Parity 2026-11-17: 76. This rewrite: 76. Lead call 2026-11-20: MP stays 76, no step until boot-tested b14.
Basis for the 11-17 boots: hardware boot words as logged in docs/archive/multiplayer/MP_PERCENT.md (row 2026-11-17), plus Parity's row counts. hardware boot notes themselves are not in the repo.

| # | Milestone (= 100 % of a finished MP) | Weight | State after the 11-17 boots | Scholar pts | Parity pts (11-17) | Open / unproven |
|---|---|---|---|---|---|---|
| 1 | Maps on disc: 13 Xbox CE maps + MIDSHIP, LOCKOUT, IVORY TOWER, ZANZIBAR (17 rows, map.c:35-53) | 15 | every map played ; Zanzibar row in the list | 14 | 14 | one map or row unproven; Zanzibar counted as a row (Lead call 11-20: keep) |
| 2 | Game types + rules: Slayer core 6, Team Slayer 2, universal options 3, other built-ins 7, variant editor 2 | 20 | 7 types offered and played (mp_types.h, ART_READY 0x7F); universal options and variant editor not built | 17 | 17 | universal options (lives, OMO, no shields, ...), variant editor, score 5 (F15.mode4) |
| 3 | Bots: spawn + fight 4, nav graph 3, personalities 3, chat lines 2, grenades / avoid / hearing / aim 3 | 15 | bots play in every mode testing ran | 11 | 11 | personalities and chat only partly proven |
| 4 | Spartan colours, Red / Blue teams, name, Male / Female body + female voice | 6 | teams seen; colours, female body + voice, name ending not proven | 3 | 3 | colours, female body + voice, (F)/(M) name ending, DC mark (F-XP-NAME-ENDING) |
| 5 | Pickups + vehicles per map (weapon spots, powerups, respawn, BG 2-hog Slayer set) | 8 | pickups played; vehicles OFF proven; vehicles ON (crossplay) unproven | 7 | 7 | vehicles ON in crossplay |
| 6 | Announcer + MP sounds + death voices | 5 | some announcer lines heard | 3 | 3 | full announcer set, death voices, female voice |
| 7 | Scoring, HUD, carnage report, postgame screen | 7 | all played | 7 | 7 | none |
| 8 | MP menus: MAP, GAME TYPE, SCORE, PLAYERS, customise, video profile, hidden rows | 8 | menus played; SCORE lacks 5; variant editor not built | 7 | 7 | variant editor; SCORE 5 (F15.mode4) |
| 9 | Split-screen (2-4 pads) | 4 | not built | 0 | 0 | all |
| 10 | MULTIPLAYER on the main image (arch_exec hop) + build profiles | 4 | shipped image partly proven | 2 | 2 | full shipped-image proof |
| 11 | Network play: LAN / Direct Link / Chupathingy list, join, crossplay | 8 | host + join online proven (11-17); live list and 16 players CODED in b14 | 5 | 5 | modem, crossplay-ON host, 8-player, drop-in / XPFAIL, live list on b14 |
| | TOTAL | 100 | | 76 | 76 | |

Scholar MP % = 76 (rows sum 14+17+11+3+7+3+7+7+0+2+5 = 76). Parity 76. Average 76, rounded down, never lower: MP 0.76.

## What can move at the next step (not counted yet)
Nothing moves until boot-tested b14. Pieces in b14 that are CODED only, counted 0:
- Row 4: (F)/(M) name ending + DC mark (up to +1).
- Row 11: live Chupathingy list on hardware boot (up to +1).
- Row 11 or 3: 16-player game, experimental note shown (up to +1).
- Not weighted: MP fanfare (achievement toast), MP ocean on Damnation and Zanzibar (visual), CHIRON TL-34 spelling (menu fix after b14, Senior).
Expected next step if all three pass: about 79. Only Lead sets the number.

## Notes
- Row 1 counts 17 map rows. Basis before 11-20 said 16 (no Zanzibar). Lead 11-20: Zanzibar stays a row.
- Row 2 names: GAME TYPE shows SLAYER, TEAM SLAYER, CTF, KING, CRAZY KING, ODDBALL, RACE. CTF short form stays (Lead 11-20).
- Replaces the 11-03 table (sum 15). Written to scratch; Lead commits after b14.
- Sources: docs/archive/multiplayer/MP_PERCENT.md (log), src/map.c:35-53 (maps), src/mp_types.h:12-22 (types), src/menu_draw.c:1413 (main note) (Scholar's 11-20 check and play-test notes stay in her scratch folder).
