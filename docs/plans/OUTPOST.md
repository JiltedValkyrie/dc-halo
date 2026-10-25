# OUTPOST: a base, a roster and a story around FIREFIGHT (design plan, no code yet)

**Halo: DCE DEPARTURE, not OpenCE.** OpenCE has no Firefight, no bots, no roster, no base. Everything here is an invented Dreamcast layer on top of the existing FIREFIGHT
(c5, docs/plans/FIREFIGHT.md), its allies (d2, `src/firefight_allies.h`), its chat (83, `src/firefight_chat.h`, `src/firefight_bots.h`) and its record file (HALOFIRE). It never reads or writes a campaign save and
changes no campaign behaviour. Status: **plan only, written 2026-10-25 for the lead and her review.** Nothing in this file is coded.

Pitch (hers): Peace Walker's Outer Ops (a base you grow, soldiers you recruit and place by skill) + Firefight (the wave battle) + Spartan Ops (a story told in short
co-op missions after the campaign). Set shortly after the Halo campaign's events; the Chief is away on another front.

## 0. Name

Decided by the lead: **OUTPOST** (menu row, docs, `outpost_*.h`, VMU file `HALOPOST`). FIREFIGHT stays the name of the wave battle: the missions you launch from the outpost.
Runner-ups kept in case she dislikes it: **FORWARD BASE** (plainer, says "base" at once) and **THE LONG WATCH** (moodier, fits a story told after the war).
The existing FIREFIGHT main row is not renamed until the OUTPOST hub exists (piece O1).

## 1. What exists today (read from the repo, 2026-10-25, HEAD 680603d)

| thing | where | facts the plan relies on |
|---|---|---|
| Wave battle | `firefight.h`, `firefight_waves.h`, level.c `level_firefight` | wave w = 6 + 3w units, 12 alive cap, wave 10 over = VICTORY (the win condition), ENDLESS after; arenas = rows of `ff_arenas[]` (PURGATORY row 0, TERMINUS row 1: R 14, half gravity, wave 10 MAYHEM, 16 alive cap); enemy side FLOOD or COVENANT; host map per disc (`ff_hosts[]`: FLOOD d40, ffmaw; COVENANT d40, b30, ffmaw). |
| Allies | `firefight_allies.h`, `_allies_drive.h`, `_revive.h`, `_players.h` | `FFA_BOTS` 3 slots (players 2 to 4), orders (follow, stance, vehicle), downed + revive, PLAYERS 1 to 4 in HALOFIRE flag bits 1-3. |
| The three bots | `firefight_bots.h` `ffb_people[3]` | REEF (Tamsin Ouko, F, 34, loves driving), KILN (Dov Reznik, M, 41, drives if nobody does), QUILL (Sorrel Aldana, F, 24, refuses, rides the gun); name, colour, `talk` 1-4, `drive_pref`, codex card text. Gender is not a field: it is in the backstory text. |
| Chat | `firefight_chat.h`, `_chat_data.h` | 49 situations x 3 bots x up to 8 variants = 1002 lines, <= 38 chars, about 35 KB rodata, 1.7 KB state; 21 rules (intent from normalised whole-word phrases, longest wins) set orders; log of 24 lines; no LLM. |
| Records | `firefight_record.h`, `firefight_vmu.c` | HALOFIRE "FFR2": 12 + 16 x 30 = 492 B payload + 128 B package header = 620 B = **2 VMU blocks**, fixed size, `vmufs_write` overwrite; HALOCFG v38 is 322 B; HALOSAV up to 30 blocks. |
| Vocals | `aivox.c`, `tools/assets/aivox.py`, `aivox_plan.json` | lean plan exports 15 vocalization slots per voice, 1 to 2 clips each; used by campaign actors, not by FIREFIGHT. |

## 2. Voice census (done first, as asked; nothing invented)

Source: `assets_build/*/audio/audio_manifest.json` (class 19 "unit dialog", pak `aivox`) and OpenCE `units/dialogue_definitions.c` (`dialogue_vocalization_type_name`), read 2026-10-25.

**Banks that exist** (b30 shown; a30 / a50 / b40 carry the same families; c10 to d40 carry no unit vocals, `d40` has no marine model either):

| bank (`sound\dialog\...`) | permutations / snds (b30) | speaker kind | gender |
|---|---|---|---|
| `marines\aussie` | 496 / 117 | marine | male |
| `marines\bisenti` | 497 / 118 | marine | male |
| `marines\fitzgerald` | 629 / 118 | marine | male |
| `marines\mendoza` | 579 / 118 | marine | male |
| `sargeant\conditional`, `sarge2\conditional` | 664 / 119, 873 / 121 | sergeant | male |
| `crewman` (a30 only) | small | ship crew | male |
| `chief\deathquiet`, `deathviolent` | 7 + 16 | the Chief (hurt / death only) | male, **not usable** (Master Chief is story-only) |
| `cortana\...`, `pilot\...` (the pilot) | scripted dialogue stream only (a30 to b40) | Cortana, the dropship pilot | female, but they are mission lines, not combat vocalizations |

Gender is read from the tag family names and the way Halo CE casts them (all marine banks male); **I did not listen to the clips**: she should confirm by ear before the gender gate is final.
**Result: Halo CE has NO female combat voice bank.** The only female voices in the data are two scripted-dialogue speakers.

**What the banks cover** (OpenCE vocalization types; the port exports 15 of them today, `aivox_plan.json`): idle (non-combat, combat, flee), pain (body minor / major, shield), scream (fear, pain),
death (quiet, violent, falling, agonizing, instant, flying), hurt-by-grenade, new / recent / old enemy sighted. The banks hold more that the port does not export: killed enemy (also per enemy kind
and per weapon), killing spree, friend died, grenade throwing / startle / sighted, damaged / hurt friend, alliance broken. **Not in any bank:** jump, "reloading", taunts, thanks, sorry,
revive call-outs. Those play NO voice (text only), as she ruled.

**Cost** (measured numbers of the campaign build, a30 notes in docs/AUDIO.md; lean plan 1 to 2 clips per slot): one marine voice 50 to 78 KB (aussie 50, fitzgerald 51, mendoza 78, sargeant 68), crewman 23 KB;
four male marine voices about 250 KB of AICA RAM; the per-BSP vocal cap is 416 KB (500 KB on a30). The disc cost is the same clips copied into the host's sfx folder: a few hundred KB.
**Not measured:** how much of the 1.77 to 1.84 MB AICA pool a FIREFIGHT run has free on d40, b30 and `ffmaw` (a run loads weapons, HUD, footsteps and the arena songs but one empty cluster). Piece O0 measures it
before anything is promised; expectation: 250 KB fits. A host that has no marine voices (d40, ffmaw) needs them added to `FIREFIGHT_HOST_FILES`.

**Gender rule, as she specified** (a gate in one function, `outpost_voice_for(gender, vocalization)`): a male character (player or bot) plays a male marine bank (a bot keeps one bank for good: the bank is a field of its roster row);
a female character plays **no** vocalization. With the roster below, **8 of 20 bots and a female player are silent in voice, fully present in text.** This is the honest consequence of "existing sounds only";
Question 1 asks whether she wants a different answer.

## 3. Features and designs

### 3.1 Roster, recruiting and the 20 bots (feature 1)

- **Slots stay 3**: `FFA_BOTS` is the number of bots in a match (PLAYERS 1 to 4), not the roster. The match slots become an indirection `slot -> roster id` (`outpost_roster.assigned[3]`); `ffb_people[]` grows into a table of 20
  (`outpost_roster.bin` on disc, below) and `ffa_t` keeps indexing by slot. REEF / KILN / QUILL keep their text, colours and lines.
- **Start**: REEF only (she loves to drive: the rider of the first vehicle fights; the safest first partner, her `talk` 4 keeps the chat busy). Every first mission clear listed in section 4 unlocks one more bot; 19 more in all.
- **Skills** (one per bot, a table of 12 effects; each is a number in the AI, nothing new): DRIVER (drives with a smaller crash chance, refuses nothing), GUNNER (prefers turrets and the vehicle gun, +10 % turret aim), SNIPER (prefers the sniper
  rifle, holds back 12 wu), MEDIC (revive time -25 %, heads for downed allies first), SHOTGUN (prefers the shotgun, pushes close), RUNNER (flanks, melee when close, +10 % speed), ANCHOR (holds a point, calls out hidden enemies), SCOUT
  (spots: the first sighting call-out, enemies near the squad are highlighted in the chat), DEMO (rockets and grenades, +1 grenade), ENGINEER (ammo box refill when idle, the base's MOTOR POOL discount, section 3.6), RIFLEMAN (a plain balanced marksman), MARKSMAN (the pistol).
  Weapon preference = a `pref_weapon` kind (the existing 8 weapon kinds of `ffr`), driving = `drive_pref` (loves / if nobody / refuses) plus `drive_skill` 0 to 3.
- **Marines and ODST types**: slower (-10 % speed), health 0.8 of a Spartan's, a marine or armoured-marine body (`characters\marine`, `marine_armored`: 2,444 triangles, 185 KB before tiers, on b30 and a30 only today), male marine voices (section 2).
  Spartans use the Chief's body in a palette colour (the existing change-colour path). No new model, no new asset.
- **Roster screen**: LIST (20 rows: name, kind icon-less tag SP / MAR, skill word, a lock for the unrecruited), CARD (backstory, skill, weapon, driving, affinity tier), ASSIGN (put the highlighted bot in slot 1, 2 or 3), KICK (back to the pool, no loss), and
  RECRUIT (a recruited bot is one the player has unlocked and accepted: unlock = the mission clear, recruit = one A press and a 1 line scene, costs nothing in the tiny base, a SUPPLY cost with BARRACKS).
  "Manage" = assign, kick, view card. Barracks (3.6) caps how many may be recruited at once if she wants scarcity (default: no cap, all unlocked bots recruited).

### 3.2 Affinity (feature 2)

- One byte per bot, 0 to 100, tiers: **0 STRANGER, 1 ACQUAINTED (20), 2 TRUSTED (45), 3 CLOSE (70), 4 BONDED (90)**.
- **Gain** (all small, capped at +8 per run so it cannot be ground in one sitting): +1 per wave won together, +2 per revive either way, +1 per chat topic used once per run (max 3), x1.5 on every gain when the player's
  INTERESTS overlap the bot's by one or more, tag-team: a kill within 2 s of the player on the same target banks a TAG point (below).
- **Benefits** (each small, none above 10 %): T1 the bot uses the player's TAG in lines; T2 TAG-TEAM points count x1.25 in the score; T3 +5 % accuracy and the bot follows on TIGHT without being asked twice; T4 revive time -20 % when this bot revives
  (stacks with MEDIC to a floor of -40 %), deeper chat topics open; T5 BONDED: once a run, if the player is downed the bot reaches him first and the wave timer pauses 3 s ("last stand"). Chat lines gate on the tier (3.5).
- **Flirting, PG-13, optional**: a profile switch ROMANCE FLAVOUR (default OFF). When ON, a bot whose row has `flirt = 1` and whose `interested_in` mask includes the player's gender may use the flirt topic lines from tier CLOSE (text only: teasing, shy, a shared
  joke; nothing explicit, never an outcome that changes stats or the story). It is flavour in the line tables, one bit in the save, and a switch she can remove with no ripple.

### 3.3 Create your own Spartan (feature 3)

- Profile screen (first visit to the OUTPOST, editable any time in ROSTER > YOU): **COLOUR** slider 0 to 255 (a hue; the existing armour colour path takes primary and secondary from it: the match slot colours of the bots keep the palette's other 11 hues, the
  slider skips the nearest 8 hues of the chosen bots), **TAG** 3 characters A to Z / 0 to 9 (D-pad up/down changes a letter, right moves; the in-game chat and the carnage report show it instead of CHIEF), **GENDER** MALE / FEMALE (voice and lines only; the
  body is the Spartan body for both), **INTERESTS** pick up to 3 of 16 (a bit mask: VEHICLES, SNIPING, SHOTGUNS, ROCKETS, RUNNING, TURRETS, MUSIC, COOKING, MECHANICS, SEA, STARS, BOOKS, BOARD GAMES, DOGS, OLD WAR STORIES, QUIET; each bot has 3 to 4).
- Never the Master Chief: nothing in the profile selects a Chief model or his name; the CHIEF default label in chat is replaced by the TAG.
- Voice: section 2. Female profile = no vocalizations, male = a marine bank chosen by the TAG's checksum (stable).
- Stored in HALOPOST (3 B + 1 B colour + 2 B interests + flags). The player's name is the TAG only (no keyboard needed, no long text to translate).

### 3.4 Missions, story and unlocks (feature 5)

**A mission is a CONTRACT = an arena + an enemy side** the player picks (a Spartan Ops episode in Firefight clothes). The clear condition is the existing one: wave 10 victory (ENDLESS is optional score, not a clear).

**The arena list (8; a row of `ff_arenas[]` each, the same ~12 knobs, no new asset):**

| # | arena | idea (knobs only) | note |
|---|---|---|---|
| 1 | LANDFALL | small field (R 11), few crates, normal gravity | the first mission and the tutorial briefing |
| 2 | SALT PAN | wide (R 18), 6 props, long sight lines | snipers shine |
| 3 | KESTREL YARD | dense walls and crates, short lanes | REEF's old yard |
| 4 | VARGA RING | pillars ring, dark tint, narrow lanes | KILN's refinery |
| 5 | LOW CAIRN | rocks (b30 models), mid size | QUILL's mining town |
| 6 | DEAD LIGHT | night tint (floor and barrier near black), flashlight matters | the scary one |
| 7 | **PURGATORY** | the existing row 0 | second to last |
| 8 | **TERMINUS** | the existing row 1: half gravity, wave 10 MAYHEM | the final map |

**Sides**: FLOOD (host d40 or ffmaw), COVENANT (d40, b30, ffmaw), and **FORERUNNER** (the sentinels; their models exist on d40, c20, c40 only; needs a roster in `ff_roster_*`, flying actors, their beam; see risks). Until piece O10 lands the missions offer two sides.

**What "clear" means and the unlock graph.** 8 arenas x 3 sides = 24 contract slots, tracked by a 24 bit mask. A contract is open when the arena is open. Arena 1 is open at the start; clearing arena n on any side opens arena n+1; **TERMINUS opens
when arenas 1 to 7 have each been cleared on at least one side.** First clears unlock content:

| first clear of | unlocks |
|---|---|
| LANDFALL: FLOOD / COVENANT / FORERUNNER | KILN / TALLOW / SPUD |
| SALT PAN: F / C / FR | FLINT / MOTHBALL / SLOE |
| KESTREL YARD: F / C / FR | TORQUE / HOLLER / the BASE (3.6: the menu opens at the first clear here) |
| VARGA RING: F / C / FR | HASP / NAILS / BISCUIT |
| LOW CAIRN: F / C / FR | QUILL / PAPER / SALVE |
| DEAD LIGHT: F / C / FR | LANTERN / CINDER / JUNEBUG |
| PURGATORY: F / C / FR | BRIGAND / GANTRY / (a facility upgrade slot) |
| TERMINUS: any | the reward entry (see the local notes; roster id 21, not recruitable by any other route) |

19 bots unlock from the first clears in this table (KESTREL YARD's third slot opens the BASE and PURGATORY's third a facility upgrade, so those two arenas give 2 bots each, the others 3) and REEF is there at the start: 20 recruitable bots in all.
The TERMINUS clear grants one more, reserved entry (roster id 21, see the local notes), so the roster file has 21 rows. A host test lists every roster id with its single unlock source and fails if one is missing or doubled.
A player who clears only one side per arena gets 7 of the 19 unlocks: the rest need the other sides (replay value by design).

**Briefings** (short, original, shown as 3 lines on the CONTRACT page before START; all ASCII, 38 chars wide like the chat): a few samples.
1. LANDFALL: "OUTPOST CALLING. DROP ZONE IS HOT. HOLD THE FIELD FOR TEN WAVES."
2. KESTREL YARD: "OLD SHIPYARD, NEW ENEMY. REEF KNOWS WHERE EVERY BEAM IS."
3. DEAD LIGHT: "THE LAMPS ARE OUT. WATCH YOUR SIX AND YOUR BATTERY."
4. PURGATORY: "THEY KEEP COMING. SO DO WE. ONE MORE BEFORE THE END."
5. TERMINUS: "LAST LINE. LOW GRAVITY, HIGH NOISE. NOBODY LEAVES." (A debrief line follows each clear; the final one is in the local notes.)

### 3.5 Bio chat mode (feature 4)

CODEX > a bot > TALK. A menu-level page: the 5-line chat panel, a 40 character typed line (keyboard) or a **topic wheel** (pad: a list of up to 8 topics the bot can answer now). Rule/intent based, no LLM, built on 83's `ffc_normalise` / `ffc_rules` path.

**Parser** (extends `firefight_chat_data.h`, same longest-phrase rule): an intent can carry slots: `SLOT_BOT` (a callsign or first name: the 20 names), `SLOT_INTEREST` (a word of the 16), `SLOT_MISSION` (an arena name), `SLOT_WEAPON`. Topics (28): GREETING, HOW ARE YOU, WHO ARE YOU, BACKSTORY, FAMILY, WHY JOIN, FAVOURITE WEAPON, DRIVING, FEARS, INTERESTS (ask), LIKE X? (interest slot), ABOUT <BOT> (relationship), THE PLATOON,
LAST MISSION, MAP HISTORY, ADVICE, SKILL, YOU (the player: the bot says what it knows: TAG, gender, a favourite interest), THANKS, SORRY, JOKE, MUSIC, COMPLIMENT, FLIRT (gated), GOODBYE, HELP, UNKNOWN, SMALL TALK, ORDERS-IN-CHAT (the old 21 rules still work in a mission).

**Memory** (what the bot "knows"; all of it is data the game already has): the player profile (TAG, gender, interests), affinity tier, the cleared-contract mask, the last mission (arena, side, result: 1 byte + 1 byte), the global flag word (64 bits: first revive, first loss, first TERMINUS attempt, a bot downed, ...), and per bot 16 flags
(topics already said, a favourite told, a secret shared). The bots' views of each other: a **relationship table** 20 x 20 of 4-bit codes (NEUTRAL, FRIEND, RIVAL, MENTOR, KIN-LIKE, PARTNER, ESTRANGED, ...), symmetric, 200 bytes ROM; two lines per relation per bot.

**Line table record** (`outpost_lines.bin`, below): `{bot u8, topic u8, tier_min u8, flags u8 (needs_flag bit, flirt, gender-of-player mask), flag_id u8, text u16 offset}`; the picker filters by topic, `tier_min <= tier`, flags, then takes the **highest tier_min** (the deepest line the player has earned),
variants rotated, never the same line twice in a row for a bot and topic (the existing rule). Lines <= 38 chars, ASCII, the player's TAG substituted for `%T`, a callsign for `%B`.

**Budget (ESTIMATES, to be measured):**
ROM / disc: topic lines 20 bots x 28 topics x 2.2 lines x 36 B = 44 KB; shared event lines by 6 personality types (not per bot) 6 x 49 situations x 6 variants x 36 B = 64 KB; relationship text 190 pairs / types ~ 6 KB; index 4 KB: **about 120 KB in `outpost_lines.bin` on the disc, never resident whole.**
RAM: a mission loads the 3 assigned bots' event lines (about 30 KB, less than 83's 35 KB for 3 bots); the chat page loads one bot's topic block (about 3 KB) and frees it. Code about 1.4 KLOC (parser slots 300, picker 400, page 500, tests 200).
VMU: the chat adds 16 flag bits per bot (320 bits = 40 B) and the 64 bit global word to HALOPOST (below). Authoring is the real cost: ~2,500 lines to write (3 to 5 days of writing, and a lines-bible test like `test_firefight_bots.py`).

### 3.6 Base building (feature 6)

**Currency: SUPPLY**, earned per run (score / 100 rounded, plus 10 for a wave 10 clear, plus 2 per medal the carnage report awards; the formula is tuned from real run scores in HALOFIRE before it ships). No timers, no real-time clock, no shop screens with art: a list of facilities, a level 0 to N, a cost, an effect.

| size | facilities | levels | effects | code (est) | VMU | days |
|---|---|---|---|---|---|---|
| **TINY** | ARMOURY, BARRACKS, MED BAY | 1 (a switch) | start with the pistol + AR + 1 grenade more; roster cap 3 -> all; revive time -15 % | 250 lines | 1 B | 1.5 |
| **MEDIUM (recommended)** | ARMOURY, BARRACKS, MOTOR POOL, MED BAY, COMMS, SHOOTING RANGE | 0 to 3 each (cost 100 / 250 / 500 supply, 850 total) | ARMOURY: start with a chosen weapon at 1/2/3 = pistol+, SMG-class, shotgun/rocket; BARRACKS: roster size 6 / 10 / 15 / 20 (and a bot's skill shows on its card); MOTOR POOL: vehicle terminals appear in the arena (needs the vehicle path), 1/2/3 = one vehicle, two, +turret; MED BAY: revive -15 / -30 / -45 %; COMMS: affinity gain x1.1 / 1.2 / 1.3 and new chat topics; SHOOTING RANGE: a practice page (no score) with target dummies (TEST DRIVE DUMMY, plan F) | 700 lines | 3 B (6 x 4 bit) + supply u32 | 4 |
| **BIG** | the medium set plus STAFFING (a roster bot assigned to a facility gives its skill bonus), upkeep per mission, a "base under attack" generated contract, facility build time counted in missions | 0 to 5 | as above, staffed | 1,800 lines | 12 B | 10 |

Cap: SUPPLY is stored as u32 (cap 99,999 shown). Recommendation: **MEDIUM without staffing** at first (4 days), the staffing hook added later only if she wants a longer game.

## 4. Data files and formats

| file | where | contents | size |
|---|---|---|---|
| **HALOPOST** (VMU) | VMU file, "HPST" magic, version byte, crc32, `vmu_pkg` like HALOFIRE, `vmufs_write` overwrite, no card = RAM for the session | header 16 B; profile (tag 3, gender, colour, interests u16, flags: romance, intro seen) 12 B; progress (24 bit contract mask + pad, best wave per arena 8 B, supply u32, medals u16, counters) 24 B; base (6 x 4 bit + pad) 4 B; roster 21 x 8 B = 168 B (`state` unlocked / recruited / slot, `affinity`, `runs` u16, `flags` u16, `last` u8 u8); global flags 8 B | **235 B payload**; with the 128 B header 363 B = **1 block**; recommended **fixed 2 blocks (payload <= 896)** with the rest reserved, like HALOFIRE, so the format never has to grow (a version bump needs a migration). Separate from HALOCFG v38 and HALOFIRE; HALOSAV untouched. |
| `outpost_roster.bin` | disc, staged beside the host's tags | 20 + 1 reserved rows: callsign, full name, kind SP / MAR, gender, age, armour argb, skill, weapon pref, drive pref + skill, voice bank, interest mask, flirt, interested_in mask, talk, `unlock_source`; text pool for the codex card | 21 x 40 B + 8 KB text = about 9 KB |
| `outpost_lines.bin` | disc, loaded in pieces | line records + string pool + relationship table + topic and intent tables (3.5) | about 120 KB (estimate) |
| missions and unlock graph | code (`outpost_missions.h`: arena rows, the 24 contract unlocks, briefings) | tables only, host tested | 4 KB rodata |
| facilities | code (`outpost_base.h`) | six rows: cost, effect | 1 KB |
| voice bank gate | code + `aivox` blocks per host | `outpost_voice_for`, four male blocks in each host's sfx play group | 250 KB AICA at run time (measure) |

## 5. Pieces, in order (days are my estimates; each piece is a patch the lead commits and builds)

| # | piece | content | days | touches |
|---|---|---|---|---|
| O0 | measure | AICA free in a FIREFIGHT run on d40 / b30 / ffmaw; the marine voices and bodies as host files | 1 | `build_map.py` `FIREFIGHT_HOST_FILES`, `sfx_areas.py` |
| **O1** | **hub + save** | the OUTPOST row's screen with MISSIONS (= today's FIREFIGHT page), ROSTER, BASE, CODEX; `outpost_save.h` + HALOPOST read/write/migrate; main menu keeps FIREFIGHT's row until the hub works | 3 | `menu.c`, `menu_draw.c`, `menu.h`, `main.c`, new `outpost_save.h`, `firefight_vmu.c` (pattern) |
| O2 | roster + recruiting | `outpost_roster.bin` (20 rows), the roster screen, slot indirection, unlock plumbing; REEF / KILN / QUILL keep their text | 4 | `firefight_bots.h` (table), `firefight_allies.h` (slot -> roster id), `menu.c` |
| O3 | bot skills | skill / weapon / driving numbers into the AI | 4 | `firefight_allies.h`, `_allies_drive.h`, level.c (bot loadout) |
| O4 | your Spartan | profile screen, TAG into chat and carnage report, colour path | 3 | `menu.c`, `firefight_chat.h`, `firefight_report.h`, level.c armour colour |
| O5 | voices by gender | the gate, host files, measure | 3 | `aivox.c` (a FIREFIGHT consumer), `aivox.py` / `aivox_plan.json`, `build_map.py` |
| O6 | missions + story | 6 new arena rows, contracts, clear = victory event, the unlock graph, briefings and debriefs | 5 | `firefight.h` (`ff_arenas[]`), level.c, `menu.c`, new `outpost_missions.h` |
| O7 | affinity | gains, tiers, benefits in the AI and score | 3 | `firefight_allies.h`, `firefight_report.h`, `outpost_save.h` |
| O8 | chat mode + lines | slot parser, picker, TALK page, memory flags, relationship table, the lines (writing 3-5 days on top) | 6 + 4 | `firefight_chat.h`, `_chat_data.h`, `firefight_bots.h`, `menu.c` |
| O9 | base (medium) | the BASE page, supply, six facilities with their effects | 4 | `outpost_base.h`, `firefight.h` loadout, `firefight_revive.h`, vehicle terminals |
| O10 | FORERUNNER side | sentinel roster, flying AI in the arena, their beam; host d40 only | 5 | `firefight_waves.h` rosters, level.c spawn, `gameplay.c` |
| O11 | the reward | the TERMINUS clear grants roster id 21 (local notes) | 1 | `outpost_roster.bin`, `outpost_save.h` |
| | **total** | about **46 days**; a first playable (O1, O2, O3 for 3 bots, O6 with 3 arenas) in about 15 | | |

Order rationale: O1 first (everything hangs on the hub and the save), O2 then O3 (a roster is useless until bots differ), O5 can run in parallel (data side), O6 before O7 / O8 (affinity and chat need missions to remember), O9 after O7 (the base wants affinity's COMMS), O10 last (it is the one that needs new AI).

## 6. Risks

1. **Silent women.** 8 of 20 bots and a female player have no voice (section 2). Text carries them; still a visible gap. Mitigation: Question 1.
2. **Marine bodies and voices are on b30 / a30 only** (`d40` and `ffmaw` have neither). Adding them to the hosts costs disc (185 KB per body before tiers, about 250 KB of voices) and VRAM/RAM in a run with 4 more actors: measure in O0; if tight, marines appear only on hosts that carry them (the COVENANT-on-b30 contracts) and the roster says so.
3. **Authoring volume** (about 2,500 lines of text): without it the chat feels thin. Mitigation: archetype-shared event lines, per bot only the topic lines.
4. **Balance**: 20 skills and affinity bonuses must not break wave 10 / TERMINUS; every bonus is capped at 10 % and a host test fixes the caps.
5. **Save format**: a fixed 2-block file now avoids a migration later; a mistake in HALOPOST costs the player's roster. crc32 + a read that falls back to an empty file (the HALOFIRE rule).
6. **FORERUNNER** needs new AI (flying actors, beams); it is the only piece with unknown depth. The plan works without it (two sides).
7. **RAM**: more bots in a run is not added; the match still has at most 3 bots, so the frame cost of today's PLAYERS 4 stays.
8. **Scope**: one lead-visible commit per piece; the hub (O1) can ship alone and gives her the screen to react to.

## 7. Questions for her (each with my recommended default)

1. **Voices for women.** Halo CE has no female combat voices. Keep "no voice, text only" for female characters (recommended), or allow voices from her own Halo 2 disc (a build-time import like the Cortana model; a larger departure)?
2. **Start bot**: REEF (recommended: loves to drive, talks first) or KILN or QUILL?
3. **Romance flavour**: default OFF (recommended) with the switch in YOU, or ON?
4. **Enemy sides at first**: ship with FLOOD and COVENANT and add FORERUNNER later (recommended), or hold the whole OUTPOST until the sentinels work?
5. **Base size**: MEDIUM without staffing (recommended), TINY first and grow, or BIG?
6. **Recruit cost**: recruiting free (recommended) or paid in SUPPLY once the base exists?
7. **How many bots at the start of the roster screen**: show all 20 as locked silhouettes with their unlock hint (recommended) or only the unlocked ones?
8. **Name check**: OUTPOST (the lead's choice) with FORWARD BASE and THE LONG WATCH as runner-ups: fine?

## 8. The 20 recruitable bots (original callsigns; 12 Spartans + 8 marine / ODST types)

Armour colours of Spartans come from the palette (REEF blue, KILN red, QUILL white stay). Gender decides voice and lines only. `drive`: L = loves, N = if nobody, R = refuses. Unlock = the table in 3.4 (REEF at start).

| # | callsign | kind | gender | skill | weapon | drive | style in one line | unlock |
|---|---|---|---|---|---|---|---|---|
| 1 | REEF | Spartan | F | ANCHOR | AR | L | holds a point, calls the flank, hums | start |
| 2 | KILN | Spartan | M | GUNNER | shotgun | N | short bursts, takes orders literally, prefers the turret | LANDFALL / flood |
| 3 | QUILL | Spartan | F | SCOUT | SMG-class | R | scribe, stays close, rides the gun | LOW CAIRN / flood |
| 4 | FLINT | Spartan | M | SNIPER | sniper | R | patient, far, one shot one call-out | SALT PAN / flood |
| 5 | SALVE | Spartan | F | MEDIC | pistol | N | heads for the downed first, calm | LOW CAIRN / forerunner |
| 6 | TORQUE | Spartan | M | DRIVER | AR | L | best driver, takes the wheel and a crash is "a bump" | KESTREL YARD / flood |
| 7 | SLOE | Spartan | F | RUNNER | shotgun | N | flanks and melees, never stands still | SALT PAN / forerunner |
| 8 | HASP | Spartan | M | SHOTGUN | shotgun | N | breaches close, cheerful, bad at waiting | VARGA RING / flood |
| 9 | LANTERN | Spartan | F | SCOUT | AR | R | spots and marks, quiet, afraid of the dark and says so | DEAD LIGHT / flood |
| 10 | BRIGAND | Spartan | M | DEMO | rocket | N | grenades first, laughs at his own plans | PURGATORY / flood |
| 11 | TALLOW | Spartan | F | ENGINEER | AR | L | refills ammo, fixes the motor pool, talks to machines | LANDFALL / covenant |
| 12 | GANTRY | Spartan | M | GUNNER | rocket | N | turret man, loud, loyal | PURGATORY / covenant |
| 13 | BISCUIT | marine | M | MARKSMAN | pistol | N | the squad cook, brings snacks to every briefing | VARGA RING / forerunner |
| 14 | HOLLER | marine | M | GUNNER | AR | N | turret and noise, shouts every call-out | KESTREL YARD / covenant |
| 15 | SPUD | marine | M | DRIVER | AR | L | green driver, huge enthusiasm | LANDFALL / forerunner |
| 16 | MOTHBALL | marine | M | SNIPER | sniper | R | old, slow, careful, keeps a pocket photo | SALT PAN / covenant |
| 17 | NAILS | marine (armoured) | M | SHOTGUN | shotgun | N | ODST type, does not retreat | VARGA RING / covenant |
| 18 | PAPER | marine | M | MEDIC | pistol | N | a medic who writes everything down | LOW CAIRN / covenant |
| 19 | JUNEBUG | marine | F | RUNNER | SMG-class | N | small, fast, likes the flares | DEAD LIGHT / forerunner |
| 20 | CINDER | marine (armoured) | F | DEMO | rocket | N | ODST type, grins before every launch | DEAD LIGHT / covenant |

Spartans 12 (6 F / 6 M), marines 8 (2 F / 6 M): 8 women, 12 men. The 19 unlocks are the rows of 3.4. REEF's, KILN's and QUILL's text stays in `firefight_bots.h`; the other 17 get new bible text in `docs/plans/FIREFIGHT_BOTS.md` (original names and stories only, no canon person).

## 9. What the existing code keeps

83's chat parser and bot bible stay and grow, d2's allies and revive stay (the slot indirection is the only change), c5 / 77's FIREFIGHT page becomes OUTPOST > MISSIONS, the discography is untouched (OUTPOST screens play the title track like the other menus). README
and in-game text follow the AGENTS.md rule when a piece ships: the README "FIREFIGHT" section gains an OUTPOST paragraph with numbers a player can match to the menu; no menu video option changes, so the Video settings tables are not touched.

## Sources (design references; the Dreamcast design is original)

- [Peace Walker, Wikipedia](https://en.wikipedia.org/wiki/Metal_Gear_Solid:_Peace_Walker); [Peace Walker: Mother Base, StrategyWiki](https://strategywiki.org/wiki/Metal_Gear_Solid:_Peace_Walker/Mother_Base); [Giant Bomb](https://www.giantbomb.com/games/3030-26817/): Fulton recovery, soldiers with skills, departments, base growth between missions. These are wiki-level sources; I did not confirm Outer-Ops-specific details.
- [Halopedia, Spartan Ops](https://www.halopedia.org/Spartan_Ops); [GamesBeat, "50 missions spanning 12 hours"](https://gamesbeat.com/halo-4-spartan-ops-content-detailed/): episodes of five short missions, solo or up to four players, set after the campaign.
- [Halopedia, Firefight (Halo 3: ODST)](https://www.halopedia.org/Firefight_(Halo_3:_ODST)): waves, rounds and sets; sources disagree on skull and life details, which this plan does not copy.
