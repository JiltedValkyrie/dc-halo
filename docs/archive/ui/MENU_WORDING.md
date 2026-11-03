# Menu, help and note wording (Scholar + Gouache, 2026-11-03; her order via Lead). Parity confirms, Lead approves.

Rules (hers, Gouache, AGENTS): player words only; no map codes (A10, D20_START); level and enemy names as CE prints them; no spoilers; a note says WHAT never WHERE, one sentence, about 60 chars, 100 max; no model / tag / engine / pass names; numbers the player can match on screen (seconds, %, metres, on / off). Scholar lines below; Gouache adds flow pages in this same file. Column "today" = the string in src now; "proposed" = the line to ship.

## 1. EXPERIENCE page (first start, third question; menu_draw.c page_experience)

Her own texts (2026-11-02) are the "today" column; proposed keeps her voice (jokes stay) and cuts length so each fits the card at 480 lines without a scroll. Lead 11-03: wording is Scholar + Gouache's, no veto; Gouache has the voice call on this page (his word wins), Parity confirms, Lead approves.

| row | today | proposed | why |
|---|---|---|---|
| header question | WHAT KIND OF EXPERIENCE DO YOU WANT? | keep | plain, hers |
| PERFORMANCE | For players who prefer to have the smoothest possible gameplay at the expense of fancier graphical effects. | Smoothest play. Fewer effects, shorter view. | 44 chars; says the trade |
| BALANCED | The de facto balance between performance and fidelity. More aggressive dynamic performance calculations try to keep the framerate up when things get tense. | The middle road. Detail steps down on slow frames, so the frame rate holds. | "de facto" and "dynamic performance calculations" are engine talk; "on slow frames" is what DYNAMIC reacts to (Parity) |
| FIDELITY | Some gamers just want the best possible image quality while still having a playable game and this is the setting for graphics snobs who want to see what the Dreamcast is capable of. | Best picture that still plays. For the graphics snobs who want to see what the Dreamcast can do. | keeps her joke, half the length |
| XTREME | If you're crazy, turn everything up to 11 to see what the Dreamcast could really do... but we highly recommend 320x240 mode to get the most out of this mode. We are not responsible if your Dreamcast catches fire in 640x480. | Everything up to 11. Best at 320x240. Not responsible if your Dreamcast catches fire at 640x480. | 96 chars (Lead: <= 100); both jokes kept; one line in sections 1, 8, G1 (Scholar OK 11-03) |
| footer line | You can change or tweak your graphics settings at any time after. | You can change any video setting later. | "change or tweak" doubles |

## 2. LEVEL SELECT: level names (map.c maps[] titles, CE print order 01-10)

| # | CE level name | code (never shown) |
|---|---|---|
| 01 | THE PILLAR OF AUTUMN | a10 |
| 02 | HALO | a30 |
| 03 | THE TRUTH AND RECONCILIATION | a50 |
| 04 | THE SILENT CARTOGRAPHER | b30 |
| 05 | ASSAULT ON THE CONTROL ROOM | b40 |
| 06 | 343 GUILTY SPARK | c10 |
| 07 | THE LIBRARY | c20 |
| 08 | TWO BETRAYALS | c40 |
| 09 | KEYES | d20 |
| 10 | THE MAW | d40 |

The LEVEL card today lists the map ids upper-cased (A10 .. D40, menu_draw.c "mapids"): replace with the two-digit number "01" .. "10" or the title; never the code.

## 3. START POINT words: PARKED (her 11-03 order: the START POINT row is gone, wt-themes menu_draw.c:1914; menu.c keeps start_section 0). Kept for when the row returns.

When it returns: values = BSP name upper-cased today (menu_draw.c page_campaign; a10: campaign.c sections[]); show the words below instead, in PLAY order, not BSP order (b40 row 0 = BEGINNING, then INTERIOR 1 = b40_a1 ...; c40 walks backwards from its third area). "hidden" = no_start_mask, never listed. Order below = BSP order as the code lists it today.

| level | values in menu order |
|---|---|
| THE PILLAR OF AUTUMN | BEGINNING, BRIDGE, AIRLOCK, LIFEPOD, TUNNEL, LIFEBOAT (today "FINAL") |
| HALO | BEGINNING, SURVIVORS |
| THE TRUTH AND RECONCILIATION | BEGINNING, (hidden), HANGAR, SHIP BRIDGE |
| THE SILENT CARTOGRAPHER | BEGINNING, UNDERGROUND |
| ASSAULT ON THE CONTROL ROOM | BEGINNING, CANYON, CONTROL ROOM, INTERIOR 1, INTERIOR 2, INTERIOR 3, INTERIOR 4, INTERIOR 5, INTERIOR 6, INTERIOR 7, INTERIOR 8, INTERIOR 9, INTERIOR 10 |
| 343 GUILTY SPARK | BEGINNING, FACILITY 1, FACILITY 2, FACILITY 3, FACILITY 4, SWAMP RETURN |
| THE LIBRARY | FLOOR 1, FLOOR 2, FLOOR 3, FLOOR 4 |
| TWO BETRAYALS | BRIDGE VALLEY, CANYON, BEGINNING, INTERIOR 10, INTERIOR 9, INTERIOR 8, INTERIOR 7, INTERIOR 6, INTERIOR 5, INTERIOR 4, INTERIOR 3, INTERIOR 2, INTERIOR 1 (level is played from its third area backwards; true walk order 2, 12, 11, 10, 9, 8, 7, 6, 1, 5, 4, 3, 0 if Lead reorders) |
| KEYES | BEGINNING, (hidden), SHIP HOLD, HANGAR, BRIDGE |
| THE MAW | BEGINNING, SECTION 2, SECTION 3, SECTION 4, SECTION 5, SECTION 6, SECTION 7, SECTION 8, (hidden), (hidden) |

Spoiler rule applied: no FLOOD before 343 GUILTY SPARK's reveal (its interiors are FACILITY), no WARTHOG RUN on THE MAW, no GRAVEMIND / KEYES body words, no CARTOGRAPHER room name. Level titles KEYES and THE MAW are CE's own and stay.

Parked note for the row: "Begin later in the level." (CE says level, not mission).

## 3b. LEVEL SELECT page notes (today = wt-themes src/menu_draw.c, 11-03)

| where | today | proposed | status |
|---|---|---|---|
| page note (:1887) | Pick a mission and difficulty. | Pick a level and difficulty. | CE says level; "mission" is Halo 2 / ODST |
| LEVEL card (:1948) | Choose any level. | keep | |
| LEVEL card, alpha (:1948, :1964) | ALPHA: map preview only. | Preview only: this level is unfinished. | APPROVED (Lead) |
| START card (:1964) | Begin the level with the options below. | keep | |
| main menu (:759) | Choose any level to play. | keep | |
| LEVEL card options | map ids upper-cased (A10 .. D40) | "01" .. "10" or the title | map-code rule; Lead ruled into Cortana's pass |

## 4. DIFFICULTY notes

Today's four are OpenCE's own strings (strings.xml difficulty_descriptions, menu_draw.c:1955): keep verbatim; Lead 11-03: the ONE exception to the 100-char max (105-118 chars), OpenCE canon wins. Names EASY / NORMAL / HEROIC / LEGENDARY as CE.

## 5. Enemy and faction names for any note or help line

CE print names only: Grunt, Jackal, Elite, Hunter, Flood (combat form, carrier form, infection form), Sentinel, Marine, Crewman, Covenant, UNSC, Monitor (343 Guilty Spark after its reveal), Cortana, Captain Keyes, Sergeant Johnson, Foehammer (Echo 419). Never: Sangheili, Unggoy, Kig-Yar, Mgalekgolo (Halo 2 and later words), "Spec Ops" as a noun in help (CE says "Elite").

## 6. HOST page, note under ADDRESS (net pages batch; facts: net_link_ip(), port 5150, NETPLAY.md:240-242)

| # | line | chars | note |
|---|---|---|---|
| A (pick) | Friends at home use this address. Others need your public address with port 5150 forwarded here. | 97 | two short sentences, no jargon |
| B | Works as shown on your home network; from outside, give your public address and forward port 5150. | 99 | one sentence |
| C | Same network: use it as shown. Elsewhere: your public address, port 5150 forwarded to this console. | 100 | tightest, colon style |

"Public address" = what the player's router shows / a site tells them; the console cannot know it (Lead). No NAT / UDP / LAN words. Gouache fits A (or B if one line reads better in the layout).

Parity 11-03 (BACK on A, accepted by Scholar): the PORT row is editable, so no fixed "5150" in the note; "forwarded" is mechanism (goes to GAME_GUIDE + CONTROLS); on modem / DreamPi the shown address is the PPP link's, not a home-network one. **SHIPS: A' = "Friends at home use this address. Others need your public address and the port shown."** (82 chars). A, B, C above withdrawn.

---

# Gouache sections G1-G8 (2026-11-03). Voice and fit. Scholar checks names; Parity checks facts.

Fit rule: card note one line at 640x480 (about 60 chars), two lines at most (100). "Next load." replaces "Applies on the next load." everywhere (same fact, 15 chars shorter). Numbers only where the player can match them on screen.

## G1. EXPERIENCE page: voice call (overrides section 1 where it differs)

| row | ship |
|---|---|
| header question | CUT. The header says EXPERIENCE; a question under it is a form. The four names are the question. |
| PERFORMANCE | Smoothest play. Fewer effects, shorter view. |
| BALANCED | The middle road. Detail steps down on slow frames, so the frame rate holds. |
| FIDELITY | Best picture that still plays. For graphics snobs who want to see what a Dreamcast can do. |
| XTREME | Everything up to 11. Best at 320x240. Not responsible if your Dreamcast catches fire at 640x480. |
| footer line | SETTINGS changes it later. (same pattern as the THEME and CONTROLS first-start pages) |

Her jokes stay (snobs, fire). "de facto", "dynamic performance calculations", "mode" x2, "change or tweak" go.

## G2. PAUSE (menu_draw.c:1583, :1718)

| row | today | ship |
|---|---|---|
| RESUME GAME | Back to the level. | keep |
| RESTART CHECKPOINT | Reload the last checkpoint. | keep |
| RESTART LEVEL | Start the level again from the beginning. | Start the level again. |
| MAIN MENU | Open the main menu: settings, video, controls. | Settings, video, controls. |
| DEBUG (test rows) | Frame rate and timing rows on the screen. | keep |
| QUIT TO TITLE | Leave the level and the campaign for the title. | Leave the campaign for the title. (the :1718 line already) |
| active: RESTART | Start again with the options below. | keep |
| right panel | SELECTED label + repeated row title | CUT both. Panel = note + OBJECTIVE. (layout, Cortana) |
| footer | A SELECT  B RESUME | keep |

## G3. SETTINGS tabs: VIDEO notes (menu_draw.c:295-501), AUDIO / CONSOLE (:1600-1605), CONTROLS (:1653), MAIN (:628-632)

Any VIDEO line that ships also lands in docs/GAME_GUIDE.md Video settings + docs/CONTROLS.md in the same change (AGENTS). Values and presets unchanged; words only.

| option | today | ship |
|---|---|---|
| QUALITY (in a game) | Sets every option but RESOLUTION and AGE. XTREME asks to save, then goes to the menu. | Sets every option but resolution and AGE. XTREME asks first. |
| QUALITY (menu) | Sets every option on every tab but AGE. Changing one reads CUSTOM. | Sets every tab at once, AGE aside. Change one and it reads CUSTOM. |
| SCREEN SHAPE | Your TV's shape. 16:10 or 16:9: stretch the picture on the TV to match. | Match your TV. Widescreen: set the TV to stretch. |
| SCREEN SHAPE (wide) | Your TV's shape. Set the TV to stretch to match. No 4:3 at 768x480. | Set the TV to stretch. No 4:3 at 768x480. |
| RESOLUTION (locked) | Locked in a running game. Quit to the title to change it. | keep |
| RESOLUTION (wide) | EXPERIMENTAL wider picture. May blank the screen. Applies on the next load. | Experimental wide picture. May blank the screen. Next load. |
| FIELD OF VIEW | Campaign view width, 40 to 90 degrees. Cutscenes unchanged. Presets: 60 or 70. | View width, 40 to 90 degrees. Cutscenes unchanged. |
| FRAME RATE 60 | Up to 60 frames a second. Camera and aim feel lighter. | keep |
| FRAME RATE 30 | Locks the picture to 30 frames a second: even, steady motion. | A steady 30 frames a second. |
| HUD MARGIN | Keeps the HUD off the screen edges. | keep |
| RESTORE DEFAULTS | Balanced quality, all video options. | Every video option back to Balanced. |
| DRAW DISTANCE | How far the world is drawn, as a share of full range. Fog hides the edge. | How far the world is drawn. Fog hides the edge. |
| DRAW DISTANCE DYNAMIC | Keeps 30 frames a second: 30 to 100%, 50% in a vehicle. Now 72%. | Holds 30 frames a second: 30 to 100%, 50% in a vehicle. Now 72%. |
| DETAIL DISTANCE | Fine surface detail on near walls, up to this many metres. | Fine surface detail on walls this close. |
| BUMP MAP | Real bump lighting on near walls, up to this many metres. | Bump lighting on walls this close. |
| OBJECT DISTANCE | Props, vehicles, doors and allies fade past this distance. Enemies stay hidden until they fight. | Props, vehicles and allies fade past this. Enemies show when they fight you. |
| FAR PROPS | Far trees and rocks stay to 152 m. OFF: they fade at the object distance. Applies on the next load. | Trees and rocks stay to 152 m. OFF: they fade with objects. Next load. |
| CUTSCENE DETAIL | Chief, Cortana, Johnson in cutscenes; some story scenes add more. MEDIUM+: Cortana glow, code rain. | The heroes in cutscenes. MEDIUM and up: Cortana glows. |
| OBJECT DETAIL: DYNAMIC | Medium models. When frames slow, far characters go simpler, then return. | Medium models. Far characters simplify when the frame slows. |
| OBJECT DETAIL: LOW | Simplest models; things past 37 m look flat. Applies on the next load. | Simplest models. Flat past 37 m. Next load. |
| OBJECT DETAIL: DYNAMIC (STRONG) | Simpler characters. Only 2 enemies at once get sharp models: aimed, then nearest. | Simpler characters. Two sharp at a time: aimed, then nearest. |
| OBJECT DETAIL: HIGH | Rounder models up close; Cortana glows. Applies on the next load. | Rounder models up close. Cortana glows. Next load. |
| OBJECT DETAIL: SUPER HIGH | Sharpest models up close; Cortana glows. Applies on the next load. | Sharpest models up close. Cortana glows. Next load. |
| OBJECT SHADOWS: blob | A soft round blob under the 16 nearest characters. | keep |
| OBJECT SHADOWS: OFF / ITALIAN | No shadows at all. / A soft round blob under the 16 nearest characters. | keep both |
| OBJECT SHADOWS: FAIRY | Foot cones to 61 m, up to 8 cones a character. SH4DOW-DC Copyright (c) 2026 Jilted Valkyrie | Foot cones to 61 m, up to 8 a character. (copyright line to CREDITS, Lead 11-03) |
| OBJECT SHADOWS: FOGGY HILL (LOW) | Soft limb shade in cutscenes; Fairy's cones in play. SH4DOW-DC Copyright (c) 2026 Jilted Valkyrie | Fairy's cones; in cutscenes characters softly shade their own bodies. |
| OBJECT SHADOWS: FOGGY HILL (HIGH) | Fairy's cones and the soft limb shade (4 nearest). SH4DOW-DC Copyright (c) 2026 Jilted Valkyrie | Fairy's cones; the 4 nearest shade their own bodies, in play too. |
| OBJECT SHADOWS: CALIBUR | Heroes near the camera cast dark, hard shadows, flat on the floor, in cutscenes. Applies on the next load. | PROVISIONAL (Lead 11-03: Senior may change what CALIBUR does, SoulCalibur method): Hard flat floor shadows: heroes in cutscenes, vehicles in play. Next load. Re-check after Senior reports. |
| OBJECT SHADOWS: WORLD SERIES | Soft blue-grey hero shadows in cutscenes. Applies on the next load. Used with permission by John Brooks. | Body-shaped blue-grey shadows. Next load. Used with permission by John Brooks. (78; Parity 11-03; same change updates GAME_GUIDE.md:131 and CONTROLS.md if it carries the old text) |
| ARMOUR DETAIL | Extra fine detail on the armour. OFF: plain. | Fine detail on the armour. OFF: plain. |
| AGE | The "Tomonobu Itagaki would be proud" option. | keep (hers) |
| REFLECTION DISTANCE | How far wall shine reaches, in metres (more when zoomed). | How far shine reaches. Further when zoomed. |
| PARTICLES (4 values) | Fewer / More / Many / Most sparks, smoke and scorch marks ... Rocket smoke trails 0.5 / 1 / 2 / 2.4 s. | Sparks, smoke and marks at once. Rocket trail 0.5 s. (then 1 s, 2 s, 2.4 s; the chips carry the count) |
| VEHICLE PARTICLES | Dust, spray, smoke and fire from vehicles, as a percent of full. Gameplay never changes. | Dust, spray, smoke and fire from vehicles. |
| FLASHLIGHT ON OBJECTS | Flashlight also lights characters and props. / Flashlight lights walls only. | keep both |
| FLASHLIGHT SENSITIVITY | When the flashlight and Warthog lights switch on alone. 100% original, higher sooner. Default 125%. | How dark it must be before lights come on by themselves. Higher: sooner. |
| ANTI-ALIASING 2X | Smooths upright edges, HUD included. Applies on the next load. | Smooths edges, HUD too. Next load. |
| ANTI-ALIASING off / wide | No edge smoothing. / Off at 768x480. | keep |
| WALL + GLASS SHINE (5) | No shine; glass is only tinted. / Chrome slides on metal walls and on glass. / Chrome tinted to each level's colour, on twice as many walls and all glass. / Real reflections on walls and glass in cutscenes; in play, tinted chrome. / Chrome on all glass only, no wall shine. | No shine; glass only tinted. / Chrome on metal walls and glass. / Tinted chrome on more walls and all glass. / Real reflections in cutscenes, tinted chrome in play. / Chrome on glass only. |
| VEHICLE SHINE (4) | No shine on vehicle bodies. / Chrome on the vehicle you ride. / Real reflections on your vehicle and nearby ones in cutscenes. In play: chrome on yours. / Real reflections on every vehicle in cutscenes. In play: chrome on yours. | keep / keep / Real reflections nearby in cutscenes; chrome on yours in play. / Real reflections on every vehicle in cutscenes; chrome on yours in play. |
| CHARACTER SHINE | Finer shine (4x), foes too. / Finest shine (16x), foes too. | keep |
| OBJECT LIGHTING (4) | One grey sun in every room. / Characters and props take the light and colour of the floor under them. / Also lights from alarms, fires, screens and energy swords, on characters and near walls. / Every lamp lights every wall in its reach, not just the nearest. | keep / Characters take the light and colour around them. / Alarms, fires, screens and swords light characters too. / Every lamp lights every wall it reaches. |
| GRASS / SNOW / test rows | as today | keep (test image rows never ship) |
| AUDIO: MUSIC | Menu and level music. | keep |
| AUDIO: MUSIC VOLUME | How loud the music plays, 0 to 100 percent. | How loud the music is. (Parity: no option name) |
| AUDIO: MENU SOUNDS | The cursor and button sounds. | keep |
| CONSOLE: DEBUG INFO | On-screen panel for testers: frame rate, timings, models in view. | Frame rate and timings on screen. |
| CONSOLE: VMU SCREENS | What each controller's VMU shows during a level. | What each VMU shows in a level. |
| CONSOLE: RUMBLE | Rumble strength. Default 75%; 100% is the full strength. | How hard the pad shakes. |
| SETTINGS: CONSOLE | Music, sounds, debug info, VMU screens and rumble strength. | Sound, debug info, VMU screens, rumble. |
| CONSOLE: CHIEF | Which Master Chief the campaign shows. Applies from the next level load. | Which Master Chief you play. Next level. |
| VMU page | VMU 1 is the first LCD found, port A first. Any screen on any VMU. | VMU 1 is the first found, port A first. Any screen on any VMU. |
| CONTROLS (6) | Stick + D-pad, or face buttons, dual stick, mouse. / Push up to look down. / Turn speed and mouse speed. / Change what each button does. / What each button does now. / All schemes and bindings. | keep all |
| CONTROLS: dual stick warn | Needs a 2nd stick; the D-pad looks without one. In menus the right stick scrolls. | Needs a second stick; without one the D-pad looks. |
| MAIN: CAMPAIGN | The story, from the start or where you left off. | keep |
| MAIN: LEVEL SELECT | Campaign: choose any level. | keep |
| MAIN: FIREFIGHT | Survive waves of the Flood or Covenant in a ruined arena. Play alone or with up to 3 teammates. | Waves of Flood or Covenant in an arena. Alone or with up to 3 bots. |
| MAIN: ONI DATABASE | Model viewer: heroes, enemies, vehicles, weapons. | keep |
| MAIN: DISCOGRAPHY | The music player. Play the albums back to back or one track at a time. | The music player. Albums, or one track at a time. |
| MAIN: SETTINGS | Audio, debug info, VMU screens. / Controls, video, audio and console. | Controls, video, audio and console. (one line, both places) |
| MAIN: VIDEO | Resolution, draw distance, detail. | keep |
| MAIN: CONTROLS | Dreamcast controller guide. | keep |
| MAIN: CREDITS | The people behind Halo. | keep |
| LEVEL SELECT (campaign row) | Pick a mission, difficulty and start point. / Resume your saved game where you left off. | Pick a level and difficulty. / keep (START POINT row parked, section 3) |
| XTREME confirm | XTREME recommends 320x240. The resolution changes when you reload. | keep |
| XTREME in game | XTREME uses 320x240. Saves, then goes to the main menu. RESUME loads it at 320x240. / XTREME applies at the current resolution. You stay in your game. | Saves, then goes to the main menu. RESUME plays at 320x240. / Stays at this resolution. You stay in your game. |
| 768 test | If you can read this, press UP then A. Otherwise do nothing: it goes back to 640x480 in 10 s. | keep |
| THEME ask: FEET FIRST | Amber bars on dark glass. | Dark glass, one amber line. |
| THEME ask: DOSSIER | Steel and white, thin lines. | keep |
| THEME ask / CONTROLS ask | WHICH THEME DO YOU WANT? / SETTINGS changes it later. / WHICH CONTROLS DO YOU HAVE? / CONTROLS in the menu changes it later. | keep (first start is the one place a question earns its line) |
| status line | Saved to VMU. / No VMU: settings not saved. | Show only the warning. "Saved to VMU." is silence. |

## G4. FIREFIGHT (menu_draw.c:655-678, :734, :788-794, :938)

| row | today | ship |
|---|---|---|
| FIGHT: FLOOD | Flood infection, combat forms and carriers. Their guns drop for you. Hosted on both discs. | Infection, combat and carrier forms. Their guns drop for you. |
| FIGHT: COVENANT | Grunts, jackals, elites and hunters; their guns drop for you. The host map differs by disc. | Grunts, Jackals, Elites and Hunters. Their guns drop for you. |
| FIGHT: QUARANTINE | Covenant, Flood and rare Forerunner sentinels together. Sentinels are worth three times the points. | Covenant, Flood and the odd Sentinel. Sentinels pay three times. |
| FIGHT not on disc | value "NOT ON THIS DISC" | value = the fight name, dim; note "Not on this disc." (layout, Cortana) |
| ARENA (16 lines, :663-678) | as today | Scholar's; one line each, barrier distance stays. Over 60 chars today: 1, 3, 4, 5, 6, 10, 12, 13, 14, 15, 16. "Barrier 67 m out." can become a value: ARENA  PURGATORY  67 m |
| DIFFICULTY | How hard the waves are. NORMAL is standard; easier earns fewer points, harder more. Points x1.00. / Harder waves pay more: score x1.00 at this setting. Place, enemy and objective never change. | Harder waves pay more. Points x1.00. (one line, both places) |
| START | Clear each wave to end it, rest and take the loot, then the next comes. 10 waves, then endless. | Clear a wave, rest, take the loot. 10 waves, then endless. |
| START (no map) | This disc has no map to host that side. | Not on this disc. |
| ROSTER | Who fights beside you: the three bots, their armour colours, names and backstories. | Who fights beside you: the three bots. |
| HIGH SCORES | Your best sixteen runs: score, players, wave, difficulty (E N H L), time and favourite weapon. | Your best sixteen runs. |
| HIGH SCORES (none) | No runs yet. Survive a wave to be on the list. | keep |
| PLAYERS alone | alone. A death ends the run. | keep |
| status | Saved to VMU. / No VMU: scores not saved. | warning only, as G3 |

## G5. OUTPOST hub notes (menu_draw.c:805-811; keyed by the real hub rows STORY, ROSTER, BASE, FIREFIGHT, CODEX, PROFILE, FIELD OPS (VMU), Lead 11-03). Deeper pages (profile, roster, base, codex) = pass 2, Scholar leads, same rules.

| row | today | ship |
|---|---|---|
| STORY (hub row) | Continue the story or review its contracts. Each contract sets the location, enemy and objective. | The story, contract by contract. |
| ROSTER | Your squad and who is unlocked. A first clear brings a new one. | Your squad. Each first clear brings someone new. |
| BASE | Spend SUPPLY on the armoury, barracks, motor pool, med bay, comms, range. Opens at contract 5. | Spend SUPPLY on the base. Opens at contract 5. |
| FIREFIGHT (hub row) | Custom run: arena, enemies and difficulty. Ten waves, then endless. Story not affected. | Your own run: arena, enemy, difficulty. Story untouched. |
| CODEX | PEOPLE: squad cards and conversations. ARCHIVE: unlocked documents to read again. | Squad cards, talks and the documents you have found. |
| PROFILE | Your Spartan: tag, armour colour, background and likes. Your squad uses them when it talks. | Your Spartan: callsign, colour, background, likes. |
| FIELD OPS (VMU) (hub row) | Your Spartan's training on a VMU card: skill levels and the SUPPLY it earned. | Training on a VMU card: skills and SUPPLY earned. |
| ALL CONTRACTS | All 27 contracts in order; each opens when the one before is cleared. Only the difficulty is yours. | 27 contracts in order. Each clear opens the next. |
| CODEX hint | Read a report to the end: NEW clears and SUPPLY comes in. | Read to the end: NEW clears, 25 SUPPLY. (the number prints from OD_READ_POINTS, never hard-coded; Lead) |

## G6. NET pages (feature/networking; strings read off ff_pass1_net_sheet; owner dc-halo-networking). Section 6 (Scholar) covers the ADDRESS note.

| row | today | ship |
|---|---|---|
| START | Play against bots on this console. | keep |
| HOST (two variants) | Let one player join over the network. / Let another console join this game. | Another console joins this game. (one line) |
| JOIN | Join a game hosted on another console. | A game hosted on another console. |
| HOST page: START | Opens when a player joins. / Begin the match with that player. | keep both |
| HOST STATUS values | CONNECTING... / WAITING FOR A PLAYER / PLAYER JOINED (BBA, 34 ms) / DIALLING, ABOUT 30 s / CONNECTION LOST, WAITING 10 s | CONNECTING / WAITING FOR A PLAYER / PLAYER JOINED / DIALLING, ABOUT 30 s / CONNECTION LOST (ms and link type in the indicator only, once) |
| JOIN: address | The host console's address. | keep |
| JOIN: joining | Waiting for the host to answer. | keep |
| JOIN: no answer | Try again, or check the address. + NO ANSWER | keep; NO ANSWER in warn red |
| JOIN: offline | Connection lost. JOIN to try again. | keep |
| JOIN: joined | The host starts the match. / STATUS: JOINED, WAITING FOR HOST, SLAYER, BLOOD GULCH, 15 kills | keep / STATUS: JOINED, WAITING FOR THE HOST; the game line (SLAYER, BLOOD GULCH, 15 kills) under the panel note |
| HOST: lost | Waiting for a new player. + CONNECTION LOST | keep |
| LEAVE: STAY CONNECTED | Back to the multiplayer screen. | keep |
| LEAVE: DISCONNECT | Ends the game for the other player too. | keep (honest; the destructive row never lit, pass 2) |
| PLAYERS notes | Two players. No bots in a network game. / Up to 8 players over the network. | keep the first; the "Up to 8" line and the FUTURE (LAN) row are OUT (Parity: NET_MAX_PLAYERS = 2) |
| indicator words | ONLINE / CONNECTION LOST / LEAVING / CONNECTING / OFFLINE | keep; waiting words paper, failure red |
| footer (address edit) | UP/DOWN DIGIT  LEFT/RIGHT MOVE  B BACK | UP/DOWN CHANGE  LEFT/RIGHT NEXT  B BACK |

## G7. Loading screen (src/loading.c loading_show(stage, asset); 57 call sites in level.c)

Today the player reads "Loading actor texture" + "weapons\pistol\fp\bitmaps\pistol". Ship: the level title (CE name, section 2), or LOADING on a fresh boot, one bar, nothing else. Stage and asset strings stay on the serial log (useful there). DRAW ONLY: loading_show args and current_stage untouched, LOADRAM serial rows read them (Parity). Cutscene load: the level title too, never the scene name (spoiler).

## G8. Credits additions from G3

SH4DOW-DC (c) 2026 Jilted Valkyrie moves from the OBJECT SHADOWS note to CREDITS (Lead 11-03: may move). John Brooks: his sentence STAYS in the WORLD SERIES shadow note (his ask, her standing instruction 10-22) AND his name goes in CREDITS.

## Parity batch verdict 11-03: PASS with 5 BACKs, all applied above (MUSIC VOLUME, PLAYERS 8 line out, DYNAMIC % spacing, BALANCED / XTREME one line, shadow rows superseded). CALIBUR provisional. Earlier open questions (answered):

- G3 FLASHLIGHT SENSITIVITY: does "Higher: sooner" match the value direction? (today's note: "higher sooner").
- G3 OBJECT DISTANCE: "Enemies show when they fight you" = today's "stay hidden until they fight" (GAME_GUIDE: hidden until they fight you). Confirm.
- G4 QUARANTINE "pay three times" = "worth three times the points". Confirm.
- G5 CODEX 25 SUPPLY from :1260. Confirm.
- G7 loading_show stage text drives anything else (VMU, timing)? If only the screen, draw-only change.

## 7. FIREFIGHT ARENA notes, one line each (Scholar; today = wt-themes menu_draw.c:826-843). Barrier distance leaves the note and becomes the row value: ARENA  PURGATORY  55 m (Gouache / Cortana layout).

| # | arena | barrier | ship (chars) |
|---|---|---|---|
| 0 | PURGATORY | 55 m | A flat floor under the host level's sky. (41) |
| 1 | TERMINUS | 43 m | A darker flat ruin, half gravity. Wave 10 goes wild. (51) |
| 2 | LANDFALL | 67 m | A beach under Forerunner pylons, stairs and decks. (50) |
| 3 | HIGH GROUND | 67 m | Plateau and shore slopes by a Forerunner wall. Wave 10 goes wild. (62) |
| 4 | ICEFALL | 67 m | A snow canyon of cliffs and rock terraces. (42) |
| 5 | WHITEOUT | 67 m | An open snow bowl and a Forerunner door. Wave 10 goes wild. (58) |
| 6 | LANDFALL (dup, see note) | 40 m | A small field under the drop zone. (34) |
| 7 | SALT PAN | 55 m | A wide dry flat, long sight lines, little cover. (48) |
| 8 | KESTREL YARD | 46 m | An old shipyard of walls and crates in short lanes. (51) |
| 9 | VARGA RING | 49 m | A dead refinery of rust pillars and narrow lanes. (49) |
| 10 | LOW CAIRN | 49 m | A rock field by the old dig site. (33) |
| 11 | DEAD LIGHT | 49 m | A night arena, near black. Bring the flashlight. (48) |
| 12 | LOCKOUT | 67 m | Stairs, decks and narrow lanes under snow. (42) |
| 13 | ZANZIBAR | 67 m | A sunlit beach: seawall, big wheel, gate and crane. (51) |
| 14 | MIDSHIP | 67 m | A small Covenant hall around a raised centre. (45; = the MP map note, one line for one place) |
| 15 | IVORY TOWER | 67 m | A park of concrete blocks, a pool and glass. (44) |

"host map" -> "host level" (CE word). Flag (not mine to fix): arenas 2 and 6 both read LANDFALL (firefight.h ff_pick_names duplicate, Gouache flagged); 6 needs its own name before ship, e.g. DROP ZONE, Lead's call across firefight.h / firefight_arenas.h / tests.

## 8. Scholar canon check of Gouache G1-G8 (11-03)

| line | verdict |
|---|---|
| G1 XTREME | Final, 96: "Everything up to 11. Best at 320x240. Not responsible if your Dreamcast catches fire at 640x480." (same line in sections 1 and G1). |
| G1 BALANCED "when a fight gets busy" | Parity / Lead ruled "on slow frames" (what DYNAMIC reacts to): "The middle road. Detail steps down on slow frames, so the frame rate holds." |
| G1 header question CUT, footer "SETTINGS changes it later." | Gouache's voice call, fine by me. |
| G3 CUTSCENE DETAIL "The heroes in cutscenes." | OK; "heroes" is how CE's own credits speak of them, no name needed. |
| G3 OBJECT DISTANCE "Enemies show when they fight you." | OK; CE has no such rule (port departure, already in GAME_GUIDE), wording honest. |
| G3 OBJECT LIGHTING "...and swords light characters too." | "energy swords" in CE; "swords" alone fine in a note (only sword in the game). |
| G3 MAIN: FIREFIGHT "Waves of Flood or Covenant in an arena. Alone or with up to 3 bots." | OK; "bots" is our word for the allies (ROSTER says bots too), consistent. |
| G4 FIGHT: FLOOD "Infection, combat and carrier forms." | OK, CE's three form names. |
| G4 FIGHT: COVENANT "Grunts, Jackals, Elites and Hunters." | OK, CE print names, capitalised as CE's HUD does. |
| G4 QUARANTINE "Covenant, Flood and the odd Sentinel. Sentinels pay three times." | OK; "Forerunner" dropped is fine (Sentinel is enough in CE); "pay" = points (Parity confirms the x3). |
| G4 START "Clear a wave, rest, take the loot. 10 waves, then endless." | OK. |
| G5 OUTPOST hub (CONTRACTS, ROSTER, BASE, CUSTOM RUN, CODEX, PROFILE, TRAINING, ALL CONTRACTS, CODEX hint) | OK, no CE name touched; "callsign" matches OUTPOST.md TAG = callsign; "SUPPLY" is the mode's own word, keep caps as the mode prints it. |
| G6 NET: "DIALLING, ABOUT 30 s" | OK (UK spelling, her voice: DIALLING); JOIN game line "SLAYER, BLOOD GULCH, 15 kills" = OpenCE Slayer default 15, right. |
| G7 loading: level title only, never a scene name | OK, spoiler-safe; a fresh boot "LOADING". |
| G8 credits | Lore no objection; her yes on her own line (Lead). |

Lead ruling 11-03 (arena names): pick 6 keeps LANDFALL (Outpost place); pick 2, the b30 beach arena, becomes **BEACHHEAD**. Section 7 row 2 reads BEACHHEAD, same note. Text-only; Parity lists the sites, Cortana's pass or Senior edits. Shadow note (G3 OBJECT SHADOWS soft): "Real shadows under the heroes in cutscenes." + the John Brooks sentence (her correction: WORLD SERIES = shadow volumes, never "soft").

## 9. VMU save lines (campaign file name HALOSAV, savegame.h:27) (her order 11-03: port 1, %d free blocks = one constant, 35 today, 36 with the friend list; facts Parity verifies: first memory card the console lists, maple_enum_type(0, MEMCARD); max blocks checkpoint 30, settings 1, FIREFIGHT 2, OUTPOST 2)

| where (Gouache places) | line | chars |
|---|---|---|
| one-time line at first start, or CAMPAIGN page when no card | Put a VMU with %d free blocks in port 1 to save. | 48 at 2 digits |
| no card at all (today: "No VMU: scores not saved" / "No VMU: settings not saved") | No VMU in port 1: nothing is saved. | 34 |
| card found but not enough room (SAVE_VMU_FULL) | VMU in port 1 is full: %d free blocks needed. | 44 at 2 digits |
| campaign save failed (XTREME prompt, quit) | Not saved: the VMU in port 1 needs %d free blocks. | 47 at 2 digits (the campaign file's own maximum, SAVE_MAX_BLOCKS) |
| FIREFIGHT / OUTPOST page status (replaces the two "No VMU: ... not saved") | Not saved: no VMU in port 1. | 27 |

Numbers: never hard-coded in the strings (Lead 11-03): %d fed from ONE constant = the sum of every file's maximum (30 + 1 + 2 + 2 + HALOFRND 1 = 36, networking 11-03: 456 B, no icon), the campaign line from SAVE_MAX_BLOCKS; the GAME_GUIDE "Saving" table shows the same sum. "port 1" = the console's left port, slot 1 (Parity confirms it is the first card enumerated; if a card in port 2 slot 1 would be found first when port 1 is empty, the line still tells the player the right thing to do). Docs done: GAME_GUIDE.md "Saving (VMU)" section (before ONI DATABASE), CONTROLS.md one sentence after the checkpoint paragraph. README untouched (what the project is only).

## 9b. VMU lines: placement (Gouache, 11-03; lines are Scholar's section 9, facts Parity's)

All five are status lines, not notes: card foot, warn colour (FEET FIRST warn, DOSSIER #E0786C), one line, shown only when true (the "Saved to VMU." silence rule). First start: the "Put a VMU with %d free blocks in port 1 to save." line sits at the card foot of the CONTROLS ask page (the first page a player reads) and nowhere else; the other first-start pages stay quiet. CAMPAIGN no card / full: card foot of the CAMPAIGN row on the main menu and of START on LEVEL SELECT. Save failed: the pause / XTREME confirm status line (replaces "The game could not be saved."). FIREFIGHT / OUTPOST: their status line as today. Voice: fine as written, "port 1" everywhere, never "slot A". No icon, no blinking.


Parity 11-03: campaign save states are NONE / FULL / ERROR (level.c:24180-24182); add the ERROR (write failed) line, Lead's words: "Not saved: the VMU in port 1 failed." (37). FIREFIGHT / OUTPOST / settings return only 0 / -1 today, so their "full" wording needs Parity's small code (a-d to Lead) first; until then they show the "no VMU" line only.
