# MULTIPLAYER options tree in the ODST panel (Gouache 2026-11-04; her order: every Xbox CE custom-game setting + DC extras, no network code). Agent-only. CE strings: Scholar's <scratch>/scholar/MP_OPTIONS_CE_STRINGS_2026-11-04.md (ui.map ustr); spinner lists + DC extras: Parity's MP_SETTINGS_INVENTORY.md; Cortana mocks; Senior codes.

## Frame (fixed)

Panel x 0..304, y 112..464, Saira Medium 17 / 14 / 11, pitch 20. Page name line (breadcrumb "GAME OPTIONS  /  PLAYERS", second word mute), hairline, list, hairline, note (2 lines, ~60 chars, what not where), footer line. 14 rows fit; a page NEVER scrolls (Halo 3 opens pages); over 12 rows a group splits. Section hairlines inside a page (gap pitch + 8). RESTORE DEFAULTS last row of every options page under a hairline; its note "A restores this page. B keeps it." Label x 16, value right at x 288 with chevrons, player units; a row that does not apply sits faint, never hidden; CE's own spinner steps.

## Tree (CE's own groups; CE has no "team options": TEAM PLAY lives on each mode page, CTF always teams)

MULTIPLAYER top page: SUPERSEDED by the by-type hub (FINAL section at the end). GAME OPTIONS value DEFAULT / CUSTOM, note "Rules, players, items and indicators for this match."

GAME OPTIONS hub (6 rows + RESTORE; DREAMCAST page KEPT, Lead 11-04 on her words "all the settings, all of them"), value per row DEFAULT / CUSTOM:
| row | opens | note (cut from CE's line) |
|---|---|---|
| <MODE> (SLAYER / CTF / KING / ODDBALL / RACE, the chosen type) | the mode page | The rules of this game type. |
| PLAYERS | PLAYER OPTIONS | Lives, health, shields and respawn. |
| ITEMS | ITEM OPTIONS | Weapons, vehicles and grenades on the map. |
| INDICATORS | INDICATOR OPTIONS | What the tracker and the screen show you. |
| DREAMCAST | our rows that act inside a match (Senior lists them from menu.c: DYNAMIC detail ON by default in MP, FAR PROPS, object distance, effects level, whatever else acts in a match); MIRRORS of the OPTIONS rows, one stored value, two places, never a pointer row (a pointer breaks "all of them here") | Dreamcast settings that act in a match. |
| SAVE GAME TYPE | the TAG editor, saves a named variant to the VMU (CE Xbox saves named gametypes; Lead: block budget, HALOCFG or own file) | Keep these settings under a name. |
| RESTORE DEFAULTS | | A restores every page. B keeps them. |

PLAYER OPTIONS (8 rows + RESTORE):
| row | values (CE) | note |
|---|---|---|
| LIVES | INFINITE / 1 / 3 / 5 | How many times you come back. |
| HEALTH | 50% / 100% / 150% / 200% / 300% / 400% | Health and shields you start with. |
| SHIELDS | ON / OFF | Off: everyone dies a lot faster. |
| RESPAWN TIME | INSTANT / 5 / 10 / 15 S | The wait after you die. |
| RESPAWN GROWTH | NONE / 5 / 10 / 15 S | Each death adds this to the wait. A kill takes it off. |
| ODD MAN OUT | ON / OFF | Last one dead waits for the next death. |
| INVISIBLE PLAYERS | ON / OFF | Everyone invisible, all the time. |
| SUICIDE PENALTY | NONE / 5 / 10 / 15 S | Extra wait after you kill yourself. |

ITEM OPTIONS (4 rows + RESTORE):
| row | values | note |
|---|---|---|
| INFINITE GRENADES | ON / OFF | Grenades never run out. Four players or fewer. |
| WEAPON SET | NORMAL / PISTOLS / RIFLES / PLASMA / SNIPER / NO SNIPING / ROCKETS / SHOTGUNS / SHORT RANGE / HUMAN | What replaces the weapons on the map. |
| VEHICLE SET | ALL / NONE / WARTHOG / GHOST / SCORPION | Which vehicles the map gets. |
| VEHICLE RESPAWN | NEVER / 30 S / 60 S / 90 S | Left or flipped vehicles return to where they started. (#203, Gouache 11-09; PC vehicle_respawn_time, LIVE) |
| STARTING EQUIPMENT | CUSTOM / GENERIC | The map's own starting weapons, or the same everywhere. |
(value words shortened from CE where the row would not fit: PLASMA WEAPONS -> PLASMA, ROCKET LAUNCHERS -> ROCKETS; Scholar yes needed)

INDICATOR OPTIONS (4 rows + RESTORE):
| row | values | note |
|---|---|---|
| OBJECTIVES | TRACKER / MARKERS / NONE | Flags, hills and balls on the tracker, on screen, or not at all. |
| OBJECTIVES ON SCREEN | ON / OFF | Markers over the objectives. |
| PLAYERS ON TRACKER | ON / OFF | Moving players show on your tracker. |
| FRIEND MARKERS | ON / OFF | Triangles over your teammates. |

Mode pages (name = the game type; TEAM PLAY last before RESTORE; CTF has none):
- SLAYER: DEATH BONUS ON / OFF "Run a little faster each time you die."; KILL PENALTY ON / OFF "Run a little slower each kill you make."; KILL IN ORDER ON / OFF "Only your marked target counts."; KILLS TO WIN 5 / 10 / 15 / 25 / 50 / 75 / 100 / 150 / 200 / 250 / 500 (Parity list, 11 values; 75-500 are DC extras, no note calls them Halo; defaults 15 FFA / 50 team; = the top page SCORE, one value; "500 KILLS" fits); TEAM PLAY.
- CTF: ASSAULT ON / OFF "Carry your own flag into their base to score."; SINGLE FLAG OFF / 1 / 2 / 3 / 5 / 10 MIN "One flag; sides swap attack and defence on the clock."; FLAG MUST RESET ON / OFF "The flag goes home by itself, not by touch."; FLAG AT HOME TO SCORE ON / OFF "No score while your own flag is out."; CAPTURES TO WIN 1 / 3 / 5 / 10 / 15 (= SCORE).
- KING: MOVING HILL ON / OFF "The hill jumps to a new spot every minute." (= CRAZY KING on the top page, one value, Parity: 60 s); SCORE TO WIN 1 / 2 / 5 / 10 / 15 MIN (= SCORE); TEAM PLAY.
- ODDBALL: WITH BALL NONE / INVISIBLE / EXTRA DAMAGE / DAMAGE RESISTANT (fits at 288: 139 px, Cortana) "Your edge while you hold the ball."; WITHOUT BALL same "Everyone else's edge while you hold it."; SPEED WITH BALL NORMAL / SLOW / FAST "How fast the carrier runs."; BALL TYPE NORMAL / REVERSE TAG / JUGGERNAUT "Hold the ball, be It, or be the Juggernaut."; RANDOM START ON / OFF "The ball appears somewhere new."; BALLS 1..16 "How many balls are in play."; SCORE TO WIN 1 / 2 / 5 / 10 / 15 MIN, or KILLS under JUGGERNAUT (= SCORE; CE's own King label, Scholar: one honest name for time or kills); TEAM PLAY. 8 rows + RESTORE: the longest page, fits.
- RACE: TEAM SCORING LOWEST / HIGHEST / SUM "How a team's score is counted."; RACE TYPE NORMAL / ANY ORDER / RALLY "Flags in order, any order, or one flag at a time."; LAPS TO WIN 1 / 3 / 5 / 10 / 15 / 25 (= SCORE); TEAM PLAY.

Top-page mirrors: SCORE on the top page IS the mode's "... TO WIN" row; TEAM on the top page IS TEAM PLAY + side; GAME TYPE KING / CRAZY KING IS MOVING HILL. One stored value each, two places to change it, never two values.

## Cursor and back

A on a hub row opens the page on row 1; B returns to the row you left; B on the hub returns to MULTIPLAYER on GAME OPTIONS. START only on the top page. Changes apply at once. SAVE GAME TYPE: the TAG editor (8 chars as FRIENDS), status line "Saved as NAME." / empty name refused with "A name first."; CE's prompts shortened to our note voice; Lead rules the VMU block.

## Open

- Parity DONE 11-04: MP_SETTINGS_INVENTORY.md (wt-modes docs/archive/multiplayer/) sections 1 and 3 carry spinner lists, defaults, applies-to; saved variants confirmed (playlist_profile.c:316 / :472 / :267 / :432). INDICATOR: Parity counts 3 rows, Scholar's ui.map shows 4 (OBJECTIVES + OBJECTIVES ON SCREEN); draw 4, Parity confirms the mapping at code time. DREAMCAST page: rows = Senior's list of DC-only options that act in an MP match (Parity's inventory is the Xbox set only). Gouache pre-rule: mirrors, not a pointer; MP defaults may differ from campaign (DYNAMIC ON in MP) and the page says so in the note of that row. VEHICLE SET on a map without vehicles and WEAPON SET while only NORMAL exists sit FAINT with their one value, never hidden (Parity says hidden; look rule: a fixed list never jumps, a faint row is honest).
- Scholar: yes on the shortened value words (PLASMA, ROCKETS, TRACKER / MARKERS, LOWEST / HIGHEST, BALLS, SCORE TO WIN for Oddball; DAMAGE RESISTANT stays full; all Scholar yes 11-04).
- Cortana: mock hub, PLAYER OPTIONS, ODDBALL (longest), both themes, in the panel, real size + 2x.

## Lead calls (2026-11-04)

Tree ACCEPTED. SAVE GAME TYPE: stored in the existing HALOCFG, no new VMU file; new block only if the config passes its current block count (then back to Lead); cap 8 named types, 8-char tag; Senior gives the byte count per type before code. Mocks (hub, PLAYERS, ODDBALL) after her morning yes on the panel frame.

## FINAL: MULTIPLAYER by type (shipped strings, checked against src/menu_draw.c, src/menu.c, src/net/menu_net.c at 2a8f924b, 2026-11-05; Senior reads THIS section only; mocks in <scratch>/cortana/mp_type/)

Rules everywhere: panel frame as above; version on the FOOTER line right-aligned x 288, mute SMALL, every MP page, never in the header (a link indicator owns the header right, then the page name draws alone); faint row = cursor lands, bar half tone, A / LEFT / RIGHT do nothing, footer B BACK only (TEAM in a type without teams: faint, cursor skips, old rule); no promise word in any player text; bare LOCAL nowhere on screen.

MULTIPLAYER hub (MP ELF only; cursor OFFLINE (BOTS) first visit, remembered; wrap; B = MAIN)
| row | value | note |
|---|---|---|
| OFFLINE (BOTS) | | You against bots on this console. No network. |
| FIND MATCH | | Play people online. |
| LOCAL (LAN) | | Consoles on the same network. |
| HEAD-TO-HEAD (IP) | | One other console, by its address. |
| hairline | | |
| CUSTOMISE | callsign | Your callsign and armour, as others see them. |
| GAME OPTIONS | DEFAULT / CUSTOM | Rules, players, items and indicators for matches you host. |

OFFLINE (BOTS) (Gouache 11-05, her order via Lead): crumb OFFLINE (BOTS) / SET UP MATCH, no link indicator. Rows GAME TYPE, MAP, BOTS (live, 1 to 7, default 3), TEAM (team types), SCORE, BOT SKILL, GAME OPTIONS | START. CROSSPLAY row hidden (not faint, no mirror); no LISTING rows. START note "Start the match."; the match starts at once: no lobby, no link, no address lookup. A link kept from LOCAL (LAN) / HEAD-TO-HEAD (IP) closes first (mp_start_wait), then the match. B returns to the hub on its own row.

FIND MATCH (crumb MULTIPLAYER / FIND MATCH)
| row | value | note |
|---|---|---|
| PC CROSSPLAY | only in an MP_OPENCE image, hidden otherwise (her call 11-05) | |
| JOIN | | Pick an open match from the list. |
| HOST | | Set up a match and open it to the internet. |
No online match service in this build: JOIN / HOST raise the pop-up "This build has no online match service." (CANNOT JOIN / CANNOT HOST).

LOCAL (LAN) (crumb MULTIPLAYER / LOCAL (LAN))
| row | value | note |
|---|---|---|
| CROSSPLAY | NONE / PC / XBOX (saved) | NONE "Dreamcast consoles only. Bots and every map." / PC "No bots. Only maps PC players have." / XBOX "EXPERIMENTAL. Searches your network for Xbox consoles." |
| JOIN | | NONE / PC: "Type the other console's address." (opens the ADDRESS / PORT rows; no LAN search client). XBOX: idle "Looks for Xbox consoles and lists what answers."; running "Searching your network..."; one answer "192.168.001.030 answered."; several "2 Xbox consoles answered." + up to 4 addresses listed; none "No Xbox answered." |
| HOST | XBOX: faint | NONE "Set up a match for your network. Alone, it is you and the bots." / PC "Set up a match for your network." / XBOX "This build cannot host for Xbox consoles." |

HEAD-TO-HEAD (IP): friends list (FRIENDS_BRIEF.md; empty "No friends saved."), hairline, ADDRESS "The other console's address.", PORT "Leave it unless your friend says otherwise.", JOIN, HOST; no crossplay row.

SET UP MATCH (crumb <type> / SET UP MATCH; B = the type page on HOST)
| row | value | note |
|---|---|---|
| GAME TYPE | | type notes (G9) |
| MAP | spinner skips maps the other side lacks while crossplay is on | map note (+ " Some weapons swapped for their closest match." on a Halo 2 arena); a map already set when crossplay went on: value faint, note "Not available during crossplay." |
| CROSSPLAY | LOCAL (LAN) only, mirror of the type page's NONE / PC / XBOX | same notes |
| BOTS | faint 0 while locked | locked: FIND "No bots in open matches." / LAN "No bots during crossplay."; 0 "No bots: you alone on the map."; n "n players in all." / "n players in all, split across both teams." |
| TEAM | faint when the type has no teams | Pick your side. |
| SCORE | | Reach it and the match ends. |
| BOT SKILL | faint with BOTS | |
| GAME OPTIONS | DEFAULT / CUSTOM | |
| hairline, START | faint while a greyed map is set | |
Lobby START alone: bots live "Alone, it is you and the bots." / bots locked "Nobody has joined."

Failure pop-ups (box centred, title CANNOT JOIN / CANNOT HOST / NO NETWORK / CONNECTION LOST, reason, A CLOSE; page dimmed behind): "The address is not valid. Check all four numbers." / "The port must be between 1 and 65535." / "No network link. Check the cable and the adapter." / "The network gave no address. Check the router." / "No dial tone. Check the phone cable." / "The number did not answer." / "The dial-up connection failed." / "The port is in use." / "Not enough memory for the network." / "The network could not start." / "The connection dropped." / "The last connection is still closing. Try again." / "No answer from the host." / "The host refused the join." / "Your disc does not match the host. Both need the same build.", "This disc's game data does not match the host.", "A player's disc did not match yours. They were not let in." / "The host stopped answering." / "No Xbox answered." / "The Xbox refused." / "This build cannot join Xbox matches." / "This build has no online match service."

Saved: FIND MATCH PC CROSSPLAY bit, LAN CROSSPLAY value, in the MP settings block. Docs word LAN FINDER (F-MP-LAN-FINDER, PARTLY: no broadcast client; OpenCE "LAN" = broadcast 5150). OpenCE parity: LOCAL (LAN) = "LAN", HEAD-TO-HEAD (IP) = "Direct Link", FIND MATCH = the dev's service. Bots: OpenCE has no bot feature in MP (Scholar, full grep), so the locked notes are facts.

## HOST page ADDRESS row, public address (Lead order via networking 11-05; NAT-PMP from the own router; a private 192.168.x.x address is never printed)

One row ADDRESS, value right-aligned in the JOIN digit form (203.000.113.007), port is fixed and lives in the note; the old "---" placeholder is gone. Value is MUTE when it is not an address.
| case | value | note |
|---|---|---|
| 1 asking the router | ... (mute) | Asking the router for your address. |
| 2 public address, port 5150 opened | 203.000.113.007 | Friends type this address. Port 05150 is open. |
| 3 public address, router refused the port | 203.000.113.007 | The router did not open port 05150. Open it by hand, then share this address. |
| 4 router's outside address is private / carrier-shared | NONE (mute) | Your provider shares one address between homes. Others cannot reach this console. |
| 5 no answer from the router (no NAT-PMP, modem line) | NONE (mute) | The router did not answer. Look up your address there and open port 05150. |
| 6 no network link | NONE (mute) | No network link. Check the cable and the adapter. |
Cases 4-6 leave the row faint-looking (mute value) but the cursor lands so the note reads. No pop-up for these; the row itself is the message. "Port 05150 is open." prints only when the router confirmed the mapping, never on a guess (Scholar). Scholar PASS 11-05.

## OFFLINE (BOTS) hub row (her order via Lead 11-05; Gouache final)

Hub order: OFFLINE (BOTS), FIND MATCH, LOCAL (LAN), HEAD-TO-HEAD (IP) | hairline | CUSTOMISE, GAME OPTIONS. Cursor on OFFLINE (BOTS) first visit. Note "You against bots on this console. No network." SET UP MATCH crumb OFFLINE (BOTS) / SET UP MATCH: GAME TYPE, MAP, BOTS (live, default 3), TEAM, SCORE, BOT SKILL, GAME OPTIONS | START "Start the match."; CROSSPLAY row hidden, no LISTING; START begins the match at once, no lobby, no dial. (This section belongs in the feature/multiplayer copy too; Lead ports it.)
