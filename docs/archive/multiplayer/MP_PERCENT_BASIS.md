# MP build percent basis (Scholar draft, 2026-11-03; read-only research, no code)

Separate from campaign % (v0.5.5 = 55 stays campaign only). Rule: average of the two with Parity (her order 2026-11-05; was the lower). Count ONLY booted and proven; CODED-not-booted = 0. Only MP boot so far: her b3 PARITYTEST play 2026-11-03 (docs/archive/multiplayer/MP_USER_NOTES_1.md). Tracker: FEATURE_GAPS F15 + sub-rows (feature/multiplayer).

| # | Milestone (= 100 % of a finished MP) | Weight | State today | Proven pts | Source |
|---|---|---|---|---|---|
| 1 | Maps on disc: Disc 3 picks BLOOD GULCH, HANG 'EM HIGH, MIDSHIP (3) + 10 more CE match maps + LOCKOUT, IVORY TOWER (16 rows) | 15 | BG + HEH booted b3 (lightmap blotches, F15 item 3); MIDSHIP failed to load (F15.m CODED); 13 others CODED list, no bake | 2 | MP_DISC3_MAP_PICKS.md, MP_MAP_INVENTORY.md, F15.n, F15.m |
| 2 | Game types + rules: Slayer core loop 6, Team Slayer 2, universal options 3, other 24 built-ins 7, variant editor 2 | 20 | Slayer FFA played b3 (kills counted, match ran) with bugs (pause stopped match, no rifle switch back: F15.p, F15.w CODED); Team Slayer ran but no teams seen; rest OPEN | 4 | MP_XBOX_VARIANTS.md, MP_MODES_PARITY.md, F15.mode2-14 |
| 3 | Bots: spawn + fight 4, nav graph (ramps, floors) 3, personalities 3, chat lines 2, grenades / avoid / hearing / aim 3 | 15 | bots spawned and shot in b3 but held no weapon, stuck below floors; all fixes CODED 11-03, nav rebake owed | 2 | MP_BOT_PERSONALITIES.md, MP_BOT_CHAT.md, MP_BOT_NAMES.md, F15.r/.i/.nav/.gren/.avoid/.hear/.aim/.h |
| 4 | Spartan colours, Red / Blue teams, name, Male / Female body + female voice | 6 | b3: nobody red or blue; colours, female body CODED (bake owed) | 0 | MP_SPARTAN_COLOURS.md, F15.c, F-MP-SPARTAN-FEMALE, F-MP-HUMAN-GENDER |
| 5 | Pickups + vehicles per map (weapon spots, powerups, respawn; BG 2 hog Slayer set) | 8 | HEH rockets found b3, weapon spots present; vehicles never spawned (F15.v CODED, bake owed); drops OPEN (F15.b) | 2 | MP_PICKUPS_CE.md, F15.v, F15.mode13, F15.b |
| 6 | Announcer + MP sounds + death voices (male full, female) | 5 | nothing heard b3; F15.y CODED, F15.mode10 OPEN, AICA owed | 0 | MP_ANNOUNCER.md, F15.y, F15.aica |
| 7 | Scoring, HUD, carnage report, postgame screen | 7 | score on HUD worked b3; carnage report CODED (F15.e), not booted | 2 | F15.e, MP_PORT_PLAN.md |
| 8 | MP menus: MAP, GAME TYPE, SCORE, PLAYERS, customise, MP video profile, hidden no-effect rows | 8 | b3 menu set map, type, bots and started a match; SCORE lacks 5 (mode4); video profile + hide rows CODED (F15.d) | 3 | F15.d, F15.mode4, F15.mode12, MENU_WORDING.md |
| 9 | Split-screen (2-4 pads) | 4 | not planned yet (her 11-02 "no split-screen yet"); OpenCE MAXIMUM_LOCAL_PLAYERS 4 | 0 | F15 census sec, MP_PORT_PLAN.md |
| 10 | MULTIPLAYER live on main image (arch_exec hop) + build profiles campaign / mp / both | 4 | F15.exec PLAN only; F15.content CODED, no image | 0 | F15.exec, F15.content, BUILDS.md |
| 11 | Network play (LAN / Direct Link; OWNER = the human network dev, not us; we stop at codecs + NET_START_HERE + PC demo) | 8 | codecs CODED, localhost PC demo; nothing on hardware | 0 | NET_START_HERE.md, NET_PROTOCOL.md, NETPLAY.md, MP-06/07 |
| | TOTAL | 100 | | 15 | |

Scholar MP % today: 15. Reason: one PARITYTEST boot (b3) proves only BG + HEH load, a Slayer FFA match runs to a score with bots that spawn and shoot, and the menu starts it; every 11-03 fix is CODED not booted, so 0.
Not weighted: typed chat (F15.t DEPARTURE proposal), Midship netgame flags (F15.mode11 DEPARTURE), both inside rows 2 / 1 if ever landed.
