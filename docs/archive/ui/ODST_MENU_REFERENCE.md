# Halo 3: ODST menu reference for our menus (Scholar, 2026-11-03; design request after "yellow AI picks everywhere"). Description only, no copied art.

Sources: play memory of ODST (Xbox 360, 2009) and MCC; Halopedia Main menu page (menu set in the UNSC Say My Name, a sleeping ODST in his drop pod, music "Overture"); Game UI Database tags for ODST (amber / orange among its colour tags); Nexus mod notes calling the classic ODST menu "too dark" and green-coded in MCC. Web has no design write-up of the ODST menu; what follows is what the screens do, in words.

## What ODST does

| element | ODST | note |
|---|---|---|
| backdrop | one live scene (pod interior, night, rain on glass, slow camera drift), desaturated blue-grey, very dark | the scene is the mood; UI floats on it, never a flat panel |
| selection ribbon | a thin, wide, translucent horizontal bar behind the selected row, light edge on top, soft fade below, NOT a solid block; colour cool white-grey with a faint warm tint, never saturated yellow | the row text turns brighter, not the bar louder |
| accent colour | muted amber-orange for headers, the Superintendent's advisory marks (orange / black diagonal hazard stripes, "ADVISORY" plates), VISR outlines (amber on friend, red on foe); sparse: one accent per screen | amber as a line or a word, not a fill |
| typography | one humanist sans (Halo 3's Conduit family), headers in caps with wide tracking, body in mixed case, three sizes only: header, row, note | no bold weights for emphasis, size and tracking do it |
| layout | left column list (6-8 rows max), right side a description panel with a small picture or map; wide empty margins, row pitch about 1.5 x text height | density low: one decision per screen |
| hierarchy | header small caps top-left, breadcrumb of where you are under it, list, then footer with button hints | nothing centred; everything left-aligned to one axis |
| motion | selection bar slides to the row in about 100 ms with a soft ease; screens cross-fade; the backdrop keeps drifting; no bouncing, no flashes | slow and heavy, like the game |
| sound | move = short low tick, confirm = two-note rising blip, back = single lower blip, all quiet; music under it (Overture, piano + strings) | cues are felt, not heard |
| city map / Superintendent feel | the pause map is a flat orthographic plan in amber line-art on near-black, pulses on the objective, grid lines faint, labels in small caps; the Superintendent "speaks" with signage icons (arrows, keep-left, hazard) rather than text | a map that looks like a wayfinding sign, not a radar |
| lobby (Firefight / co-op) | player plates stacked, each a thin dark plate with emblem, name, a one-word state; the chosen map and game type live in the right panel with a picture; countdown large | plates read in a glance from the sofa |

## 5-8 ideas for OUR menus (each with the reason)

1. **Ribbon = translucent bar, bright text.** Replace the flat yellow block by a dark translucent bar with a 1 px light top edge and a fade, and lift the selected text to full white; the amber lives in a 4 px left tick or the top edge only. Reason: the "AI picks" look is a saturated full-width fill; Halo (CE, H2, ODST) all select by lifting the text and framing it, never by painting it.
2. **One accent per screen.** Amber for the selected row's edge and the header underline, nothing else amber; status words use their own meaning colours (green ONLINE, red OFFLINE) and stay small. Reason: ODST reads calm because accent is scarce; our net sheet has amber on the ribbon, HOST tag, LEAVE bar and the ms dot at once.
3. **Three text sizes, caps for headers with tracking.** Header 14 px caps, rows 11 px caps (what we have), notes 9 px mixed case; stop bolding. Reason: hierarchy by size, not weight, survives 640x480 composite; bold at 11 px smears on a CRT.
4. **Left column list, right panel for the note and a picture.** Already our shape; make the right panel a fixed box and put the map preview (CE mp_map_grafix frame, Midship from the H2 shot) in it on MAP rows, the card note under it. Reason: ODST's right panel is where the eye rests; a picture earns the empty space.
5. **Cut rows, not padding.** Never more than 8 rows per list; move BOT SKILL and SCORE behind a "MATCH OPTIONS" row when the main list passes 8. Reason: ODST never scrolls a main list; scrolling lists are PC menus.
6. **Motion: slide the ribbon, cross-fade screens.** 4-6 frames of ease for the ribbon move, a 6-frame fade between screens, no instant jumps. Reason: cheapest thing that makes a menu feel finished; costs 0 KB, one lerp per frame.
7. **Sound: tick / rising blip / low blip.** Three tiny AICA samples under 2 KB each. Reason: every Halo menu has them; silence reads as unfinished.
8. **Backdrop keeps breathing.** Our title ring already drifts; keep it moving behind every menu screen, slightly dimmed (20 %) so text wins. Reason: ODST's menu is 80 % backdrop; a static dark panel is what makes ours look like a tool.

## Do NOT copy

- No ODST pictures, logos, Superintendent icons, hazard stripe plates, the Conduit font, the Overture music, or the pod scene: we own none of it. Describe, redraw in our own shapes.
- No green menu coding (MCC's ODST tab is green: it is MCC's colour, not ODST's).
- No VISR amber outlines in gameplay: that is a visual feature (no new visible look without ) and not CE.
- No breadcrumbs with their wording ("CAMPAIGN > MOMBASA STREETS"): ours stay HALO DREAMCAST EVOLVED > screen name as now.
- Not their lobby countdown or matchmaking rows: no matchmaking here.

## Ribbon spec for Cortana to draw (3 candidates, my order)

A. Dark bar (black 55 %), 1 px top edge amber 70 %, 3 px left tick amber, text white: ODST / H2 feel. B. Same without the top edge, amber tick only: CE feel (CE highlighted by a brighter text and a thin bracket). C. Amber gradient bar (amber 60 % -> 20 % left to right), text black: closest to what we have, still a fill. Rank for Halo feel: A, B, C.

## Exact look, as close as memory gives (hex values approximate, read off MCC / 360 captures by eye; no file of theirs read)

Screens (Xbox 360 ODST, 2009): MAIN MENU rows: CAMPAIGN, FIREFIGHT, HALO 3 MULTIPLAYER (the second disc), THEATER, SETTINGS (plus EXTRAS / CREDITS under it); a small player plate top-right (gamertag, emblem, rank). CAMPAIGN LOBBY: left list of missions (Prepare to Drop, Tayari Plaza, Uplift Reserve, Kizingo Boulevard, ONI Alpha Site, NMPD HQ, Kikowani Station, Data Hive, Coastal Highway) each with a small landscape picture to its left; right panel: difficulty row, scoring, skulls, network (co-op) row, then a big START MISSION bar at the bottom. FIREFIGHT LOBBY: same frame, left list of maps (Crater, Lost Platoon, Rally Point, Security Zone, Alpha Site, Windward, Chasm Ten, Last Exit, plus the two unlockables), right panel difficulty, scoring, lives. PAUSE / VISR MAP: full-screen orthographic city plan, amber lines on near-black, you as a chevron, objective pulse, nav beacons as small diamonds, a compass rose top-left, Superintendent advisory sign bottom-right.

| token | value (approx) | where |
|---|---|---|
| backdrop deep | #0A0E14 to #182230 gradient, with the live scene over it at low contrast | everywhere |
| body text | #E6EAEE | rows, notes |
| dim text | #8C96A2 | unselected rows, hints |
| selection bar | white at 12-15 % alpha over the backdrop, 1 px top edge #C9D1D9 at 60 %, bottom fade to 0 over about 6 px | selected row only |
| selected text | #FFFFFF, same size, no bold | selected row |
| amber accent | #E9A33B (header underline, left tick, difficulty icon tint) | one per screen |
| Superintendent orange | #F58220 with black #0C0C0C diagonals | advisory plates, map sign only |
| VISR amber | #FFC24D | map lines, friend outlines in game |
| hostile red | #D9352B | map foes, OFFLINE-type states |
| friend green | #4FCF6A | co-op plates, ONLINE-type states |
| header | caps, about 26 px at 720p (about 17 px at 480), tracking +0.10 em, #E6EAEE | top-left |
| breadcrumb | 12 px caps dim, under the header | top-left |
| row | 18 px caps at 720p (12 px at 480), pitch 1.6 x = about 29 px (19 px at 480) | list |
| note | 14 px mixed case (9-10 px at 480), line height 1.3 | right panel |
| margins | left column starts at 7 % of width, right panel at 52 %, 5 % top margin for the header, 6 % bottom for button hints | all |
| motion | ribbon slide about 100 ms ease-out; screen cross-fade about 150 ms; list items do not animate in; backdrop camera drift about 1 px/s | all |
| sound | move: tick about 60 ms, confirm: two-note rising blip about 180 ms, back: single low blip about 120 ms, all under the music | all |

How it behaves: D-pad up/down moves the bar, wrap at the ends; A confirms, B backs one screen; holding a direction auto-repeats after 300 ms at 8 per second; the right panel updates the instant the bar moves (no delay); START bars at the bottom are the only full-width solid fills, in dim white, and even they turn to the translucent bar when selected.

## Halo: Reach (2010) menus, same questions (Scholar, 2026-11-03; her "I bet they are similar to ODST's": partly)

Play memory of Reach (Xbox 360) and MCC; hex approximate, no file of theirs read.

| element | Reach | vs ODST |
|---|---|---|
| backdrop | one live scene: the planet Reach from orbit / Noble Team on a ridge / rain on a visor, cool steel-blue, slow drift, a faint horizontal scan band | same idea, cooler and lighter than ODST's near-black pod |
| main menu rows | CAMPAIGN, FIREFIGHT, MATCHMAKING, CUSTOM GAME, FORGE, THEATER, ARMORY, SETTINGS (plus the daily / weekly CHALLENGES plate and a news ticker on the right) | more rows (8-9); ODST had 5-6 |
| selection highlight | a wide, flat, light steel-grey bar (about #C8D2DC at 85 %) with the selected text in DARK (#1A2430) on it, square corners, a thin brighter 1 px line at the top; unselected rows are light grey text on the dark scene | the opposite of ODST: Reach paints the bar and darkens the text; ODST lifts the text and keeps the bar translucent |
| accent | cool: pale cyan-blue (#9FC7E8) for headers and lines, Noble Team orange (#E8762B) only on the Noble emblem and the "Reach" wordmark; status green (#6FCF7A) / red (#D94A3D) in lobbies | ODST amber vs Reach cyan; both one accent per screen |
| typography | same Halo 3 / ODST sans family, all caps for rows and headers, tracking wide, header about 24 px, rows 18 px, notes 13 px at 720p; NO bold | same as ODST |
| spacing | tighter than ODST: row pitch about 1.35 x text height (about 24 px at 720p, 16 px at 480), rows start at 6 % from the left, right panel at 50 % | the tightest list spacing of the Bungie Halos |
| campaign select | left list of missions (Noble Actual, Winter Contingency, ONI: Sword Base, Nightfall, Tip of the Spear, Long Night of Solace, Exodus, New Alexandria, The Package, The Pillar of Autumn, Lone Wolf), each with a landscape thumbnail; right panel: difficulty, scoring, skulls, network, then the START bar; the Rally Point A / B select is a sub-row | same frame as ODST, more rows, thumbnails larger |
| lobby / party | right column of player plates: emblem, gamertag, service tag, rank icon, Spartan or Elite silhouette tinted the player's colours; party leader has a small chevron; "READY" is not a toggle, the leader starts; the left column is the game settings list | plates busier than ODST's (colour silhouette + rank); the frame is the same |
| settings | two-column rows, label left, value right in light grey, the selected row's value in dark on the bar; nested screens for controller / video; a short note under the list (one sentence) | same as ODST and as ours |
| armory / dossier-like screens | the ARMORY is the one "file index" screen: a dense grid of parts on the left (helmet, shoulders, chest, wrist, visor...), the price and the rank lock on each, a 3D Spartan on the right; the SERVICE RECORD page is a dossier: a left list of pages (commendations, challenges, game history), the right a plate of stats in a tight two-column table, thin rules between rows, small caps labels, numbers right-aligned | this is the closest Bungie Halo to a dossier / index look |
| motion | screen change = a quick horizontal slide (about 120 ms) plus fade; the selection bar snaps (no slide) with a 1-frame flash; backdrop drifts; the Reach wordmark glints once on the main menu | ODST eases, Reach snaps |
| sound | move: short dry tick; confirm: two-tone blip with a low thud under it; back: single blip; menu music is the Reach overture (strings + the "Tip of the Spear" drum) | same family, Reach heavier |

Same as ODST: one live scene backdrop, left list + right panel, one sans in caps, three sizes, one accent per screen, button hints in a footer, no bold. Differs: Reach's highlight is a painted light bar with dark text (ODST translucent bar, white text); Reach is tighter (row pitch 1.35 vs 1.6); Reach's accent is cool cyan (ODST amber); Reach snaps where ODST eases; Reach plates carry colour silhouettes and ranks.

### For OUR menus, from Reach

1. **Tight pitch is Reach's, and she likes tight: use 1.35 x text height on list screens** (16 px at our 12 px rows), 1.6 x only on the main menu (5 rows, breathing room). Reason: Reach proves tight rows still read at 480 lines (it ran 1152x640 upscaled, near our budget).
2. **Service Record is the dossier model:** label small caps dim (#8C96A2), value right-aligned bright (#E6EAEE), a 1 px rule (#2A3340) between rows, no bar fill at all for non-selectable rows; the selected row = Reach's painted light bar with DARK text, because on a dense table a translucent bar is lost. Reason: a file index is a table; the Reach record page is the only Halo screen built as one.
3. **Numbers right-aligned to one column edge**, labels left, never centred. Reason: every Reach stat page does it; it is what makes a dossier read as a record.

### DOSSIER theme: which treatment

Her complaint: yellow on DOSSIER "looks awful"; she liked the tight spacing and the original DOSSIER mockup. A dossier / file index is paper and ink, not a glowing console: the amber ODST ribbon and our yellow fill both fight it. Prescription: Reach's Service Record treatment, cooled: (a) selection = a light bar (#C8D2DC at 80 %) with DARK text (#141A22), square corners, 1 px lighter top line; this is also the "highlighted line in a file" idiom; (b) accent = ONE ink colour, desaturated red-brown stamp (#9C2F2F) or cool slate (#7F97B0) for the header rule and the page tab, never yellow; (c) rows: label small caps dim, value right-aligned, hairline rules, Reach pitch 1.35; (d) Saira Semi Condensed stays (it is our dossier type); (e) no gradient, no glow, no translucency: paper is flat. The gradient amber ribbon maintainers asked for the OTHER themes (ODST-style, translucent + amber edge, my candidate A) stays off DOSSIER; DOSSIER gets the Reach bar. Two ribbons, one per theme family, each honest to its material.
