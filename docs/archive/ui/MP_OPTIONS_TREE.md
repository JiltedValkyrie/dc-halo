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

- Parity DONE 11-04: MP_SETTINGS_INVENTORY.md (wt-modes docs/archive/multiplayer/) sections 1 and 3 carry spinner lists, defaults, applies-to; saved variants confirmed (playlist_profile.c:309 / :472 / :267 / :432). INDICATOR: Parity counts 3 rows, Scholar's ui.map shows 4 (OBJECTIVES + OBJECTIVES ON SCREEN); draw 4, Parity confirms the mapping at code time. DREAMCAST page: rows = Senior's list of DC-only options that act in an MP match (Parity's inventory is the Xbox set only). Gouache pre-rule: mirrors, not a pointer; MP defaults may differ from campaign (DYNAMIC ON in MP) and the page says so in the note of that row. VEHICLE SET on a map without vehicles and WEAPON SET while only NORMAL exists sit FAINT with their one value, never hidden (Parity says hidden; look rule: a fixed list never jumps, a faint row is honest).
- Scholar: yes on the shortened value words (PLASMA, ROCKETS, TRACKER / MARKERS, LOWEST / HIGHEST, BALLS, SCORE TO WIN for Oddball; DAMAGE RESISTANT stays full; all Scholar yes 11-04).
- Cortana: mock hub, PLAYER OPTIONS, ODDBALL (longest), both themes, in the panel, real size + 2x.

## Lead calls (2026-11-04)

Tree ACCEPTED. SAVE GAME TYPE: stored in the existing HALOCFG, no new VMU file; new block only if the config passes its current block count (then back to Lead); cap 8 named types, 8-char tag; Senior gives the byte count per type before code. Mocks (hub, PLAYERS, ODDBALL) after her morning yes on the panel frame.

## FINAL: MULTIPLAYER by type (her orders 2026-11-05, Lead rulings, Scholar + Parity co-signed; Senior wires from THIS section only; the night's iterations were removed 11-05 on Lead's order, mocks in <scratch>/cortana/mp_type/)

Rules that apply everywhere: panel frame as above; version on the FOOTER line right-aligned x 288 dim SMALL on every MP page (never in the header); faint row = cursor lands, bar half tone, A / LEFT / RIGHT do nothing, footer B BACK only; rows never hidden except the XBOX row below; no promise word in any player text (no coming / later / yet / soon / will / update); bare LOCAL nowhere on screen.

MULTIPLAYER (hub; MP ELF only; campaign MAIN row unchanged). Cursor FIND MATCH first visit, remembered; wrap; B = MAIN.
| row | value | note |
|---|---|---|
| FIND MATCH | | Matches on the internet, with Crossplay if you want it. |
| LOCAL (LAN) | | Consoles on the same network. |
| HEAD-TO-HEAD (IP) | | One other console, by its address. |
| hairline (gap pitch + 8) | | |
| CUSTOMISE | callsign | Your callsign and armour, as others see them. |
| GAME OPTIONS | DEFAULT / CUSTOM | Rules, players, items and indicators for matches you host. |

FIND MATCH (crumb MULTIPLAYER / FIND MATCH; B = hub on FIND MATCH)
| row | value | note |
|---|---|---|
| PC CROSSPLAY | OFF / ON, own saved bit, default OFF | No bots. Only maps PC players have. |
| JOIN | | Pick an open match from the list. (opens OPEN MATCHES; service unreachable = pop-up with the reason) |
| HOST | | Set up a match and open it to the internet. (SET UP MATCH, LISTING lit) |

LOCAL (LAN) (crumb MULTIPLAYER / LOCAL (LAN); B = hub on LOCAL (LAN))
| row | value | note |
|---|---|---|
| PC CROSSPLAY | OFF / ON, own saved bit, default OFF | No bots. Only maps PC players have. |
| JOIN | | b7 (no LAN FINDER client): opens JOIN BY ADDRESS, note "Type the other console's address." / with a client: Matches on your network show up on their own. (opens LAN MATCHES) |
| HOST | | crossplay OFF: Set up a match for your network. Alone, it is you and the bots. / crossplay ON: Set up a match for your network. (SET UP MATCH, LISTING faint) |
XBOX CROSSPLAY row: NOT in b7 (design kept below, ships only with a real attempt).

HEAD-TO-HEAD (IP) (crumb MULTIPLAYER / HEAD-TO-HEAD (IP); B = hub)
| row | value | note |
|---|---|---|
| friends 01..16, ADD FRIEND | address | FRIENDS_BRIEF.md (A joins, X edits; empty line "No friends saved.") |
| hairline | | |
| ADDRESS | 192.168.001.020 | The other console's address. |
| PORT | 05150 | Leave it unless your friend says otherwise. |
| JOIN | | Join that console's match. |
| HOST | | Set up a match and wait for one console. (SET UP MATCH, LISTING faint) |
JOIN BY ADDRESS (the LAN fallback page) = these ADDRESS / PORT / JOIN rows under the name JOIN BY ADDRESS, crumb LOCAL (LAN) / JOIN BY ADDRESS, same code.

SET UP MATCH (one page; crumb <type> / SET UP MATCH; B = the type page on HOST)
| row | value | note |
|---|---|---|
| GAME TYPE | SLAYER .. RACE | (G9) |
| MAP | spinner | with crossplay ON the spinner SKIPS maps the other side lacks (Halo 2 arenas); if such a map was already set when crossplay went ON: value faint, note "Not available during crossplay.", next LEFT / RIGHT leaves it, START does nothing on it, nothing moves by itself |
| PC CROSSPLAY | mirror of the type page's row (from FIND MATCH or LAN only) | same note as its page |
| BOTS | faint 0 when hosting from FIND MATCH ("No bots in open matches.") or PC CROSSPLAY ON ("No bots during crossplay."); live otherwise | 4 players in all. (today's note) |
| TEAM | faint when n/a | Pick your side. |
| SCORE | | Reach it and the match ends. |
| BOT SKILL | faint with BOTS | |
| LISTING | PUBLIC / PRIVATE, lit only from FIND MATCH | Public: anyone can find it. Private: by address only. |
| GAME OPTIONS | DEFAULT / CUSTOM | same page as the hub's |
| hairline | | |
| START | | Start the match. / Open the match and wait. (LAN, HEAD-TO-HEAD, FIND MATCH host) |
NETWORK row gone; HOST / JOIN rows under START gone. Saved bot count untouched; match start forces bots 0 with any remote non-DCE client. Lobby, STATUS, LEAVE, prompts unchanged.

List pages (LAN MATCHES, crumb LOCAL (LAN) / LAN MATCHES; OPEN MATCHES, crumb FIND MATCH / OPEN MATCHES): table in SMALL 11, NAME 76 (x 16) / MAP 96 (x 92) / MODE 70 (x 188) / slots right 288 ("2/8", header blank), heads NAME / MAP / MODE dim; row note "Hosted by <name>. Version 0.30." (player MP number; the join check compares NET_PROTO); different version = row faint, note "Different version. Cannot join.", footer B BACK; searching "Searching your network..." / "Searching the internet..." only while a real search runs; empty after a real search "No matches on your network." / "No open matches." / crossplay OFF "No open matches. Turn Crossplay on to see PC players."; footer A JOIN  B BACK. Lobby STATUS: "Open on your network." / "n players joined."; "Open to the internet." / "Private. Give friends your address." Mock names (KILN, QUILL, REEF) are OUTPOST squad names, mock only, never defaults.

Saved bits: 2 (FIND MATCH PC CROSSPLAY, LAN PC CROSSPLAY) in the MP settings block (HALOCFG, 41 B free; Senior picks). Never in the armour wire byte.

Docs word: LAN FINDER (F-MP-LAN-FINDER, PARTLY: shell + JOIN BY ADDRESS in b7, broadcast client = OpenCE's LAN search, port 5150). OpenCE parity: LOCAL (LAN) = OpenCE "LAN", HEAD-TO-HEAD (IP) = "Direct Link", FIND MATCH = Lamb's service.

XBOX CROSSPLAY, EXPERIMENTAL (design only, NOT in b7; ships only with a real best-effort attempt, Lead's word): row under PC CROSSPLAY on LOCAL (LAN) and mirrored on SET UP MATCH; label XBOX CROSSPLAY + tag EXPERIMENTAL (SMALL cap 8, mute, 8 px after the label, same baseline, no chip); value OFF / ON, own bit; note "Tries to play with Xbox consoles on your network."; join status "No Xbox answered." / "The Xbox refused." / "The Xbox did not finish joining."; host lobby "Waiting for an Xbox."; map rule as above ("Not available during crossplay."); BOTS faint 0 "Halo CE on Xbox has no bots." (Scholar: CONFIRMED, retail CE has no bot code). Mock v4_6_local_lan.

Her correction 11-05: the internet service code exists (the dev's pvp-modern), so FIND MATCH JOIN and HOST are LIVE rows with the real notes; the "Not in this build." shell for FIND MATCH is withdrawn. A service that cannot be reached = pop-up with the real reason (NO NETWORK / CANNOT JOIN). Parity keeps the honesty check on which rows have code. MP version in b7 is 0.30 (header "MP 0.30 b7").

Lobby waiting line (shot 13): crossplay OFF "Alone, it is you and the bots." / crossplay ON "Nobody has joined." (Lead 11-05: the bots line is false with bots locked). PC CROSSPLAY note on both pages = "No bots. Only maps PC players have." (what the switch does today, 35 chars).

## MULTIPLAYER failure pop-ups (her rule 11-05: every failure shows on screen with the plain reason; Gouache, Senior codes)

Look: the hop pop-up box as it exists (menu_draw_load_error style), in the panel look: box centred x 168..472, black 70 %, hairline top and bottom, title line cap 12 white, reason one or two lines cap 8 (~60 chars a line, wraps at the box), footer line "A CLOSE" mute SMALL left. A closes, back to the row you were on; B does the same. No icon, no colour, no sound beyond the menu tick. Both themes the same (DOSSIER ink / paper swap as every panel).

| when | title | reason |
|---|---|---|
| address not four numbers 0-255 | CANNOT JOIN | The address is not valid. Check all four numbers. |
| port 0 or above 65535 | CANNOT JOIN | The port must be between 1 and 65535. |
| no network link (join or host) | NO NETWORK | No network link. Check the cable and the adapter. |
| no answer from host | CANNOT JOIN | No answer from the host. |
| host refused | CANNOT JOIN | The host refused the join. |
| different version | CANNOT JOIN | Different version. Both sides need the same build. |
| host could not start | CANNOT HOST | The match could not start. Try again. |
| Xbox probe, nothing answered (EXPERIMENTAL row only) | CANNOT JOIN | No Xbox answered. |
| Xbox refused | CANNOT JOIN | The Xbox refused. |
| Xbox join failed at a step | CANNOT JOIN | The Xbox did not finish joining. |
| match lost mid-game (already exists as LOST LINK) | unchanged | unchanged |

XBOX CROSSPLAY row note (when the row ships): "EXPERIMENTAL. Tries to play with Xbox consoles on your network." (63 chars; the tag word is in the note too so a player who misses the label reads it).
Scholar co-sign 11-05: "host" / "sides" not "console" (a FIND MATCH host can be a PC); Xbox lines = networking's three. "The match could not start. Try again." stays unless Senior has a cause to name.

## LOCAL (LAN) CROSSPLAY as one row (Lead GO b7, Senior 11-05; supersedes the two-row PC / XBOX design)

| row | values | note per value |
|---|---|---|
| CROSSPLAY | NONE / PC / XBOX (saved 2 bits, default NONE) | NONE "Dreamcast consoles only. Bots and every map." / PC "No bots. Only maps PC players have." / XBOX "EXPERIMENTAL. Tries to join Xbox matches on your network." |
FIND MATCH keeps PC CROSSPLAY OFF / ON. No EXPERIMENTAL tag beside the label (the word lives in the XBOX note).
XBOX on LOCAL (LAN): JOIN runs the search on the page (1 every 2 s for 30 s, OpenCE rate): JOIN note "Looks for Xbox consoles on your network."; while searching "Searching your network..."; each answer a line "192.168.001.030 answered." (padded as the ADDRESS row); none after 30 s = pop-up "No Xbox answered."; A on an answer = pop-up "This build cannot join Xbox matches." (no join attempted; no XNet secure layer on DC, Parity). HOST with XBOX: FAINT, note "Xbox consoles cannot join a Dreamcast." ("Waiting for an Xbox." withdrawn.)
Pop-up extra causes (Senior's real link causes, words final): "The network gave no address. Check the router." / "No dial tone. Check the phone cable." / "The number did not answer." / "The dial-up connection failed." / "The port is in use." / "Not enough memory for the network." / "The network could not start." / "The connection dropped." / "The last connection is still closing. Try again." / CONNECTION LOST "The host stopped answering."
Pop-up look fix: the page behind dims (black 40 %) while the box is up; rows must not read through the box.
Lead 11-05 (Scholar fixes): XBOX note "EXPERIMENTAL. Tries to join Xbox matches on your network."; after-answer pop-up "Joining an Xbox match does not work."; answer address padded. "The Xbox did not finish joining." withdrawn.
Lead 11-05: after-answer pop-up "This build cannot join Xbox matches."; dial-up login line "The dial-up connection failed."
| FIND MATCH JOIN / HOST with no online match service in the build (MP_FAIL_FIND_SERVICE) | CANNOT JOIN / CANNOT HOST | This build has no online match service. |
Senior lines judged 11-05: hub FIND MATCH note stays "Matches on the internet, with Crossplay if you want it."; XBOX JOIN idle note "Looks for Xbox consoles and lists what answers."; several answers "2 Xbox consoles answered." + addresses listed; CROSSPLAY XBOX note = Lead's "EXPERIMENTAL. Searches your network for Xbox consoles."
