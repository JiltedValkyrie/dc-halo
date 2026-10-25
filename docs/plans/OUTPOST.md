# OUTPOST: a base, a roster and a story around FIREFIGHT (design plan, no code yet)

**Halo: DCE DEPARTURE, not OpenCE.** OpenCE has no Firefight, no bots, no roster, no base. Everything here is an invented Dreamcast layer on top of the existing FIREFIGHT
(c5, docs/plans/FIREFIGHT.md), its allies (d2, `src/firefight_allies.h`), its chat (83, `src/firefight_chat.h`, `src/firefight_bots.h`) and its record file (HALOFIRE). It never reads or writes a campaign save and
changes no campaign behaviour. Status: **plan only; revision 2 (2026-10-25) after her answers: voices and bodies for women from her own Halo 2 disc (a female marine exists there), romance flavour ON by default, all three enemy sides before it ships, a medium base, the strict-canon 2554 setting, earned armour, low near-tier bodies only.** Nothing in this file is coded.

Pitch (hers): Peace Walker's Outer Ops (a base you grow, soldiers you recruit and place by skill) + Firefight (the wave battle) + Spartan Ops (a story told in short
co-op missions after the campaign).

**Setting (strict canon, from the story bible D:/tmp/patches/83_story_opening_draft.md, which holds the Halopedia sources):** 2554, after the war. The player is an adult volunteer of the SPARTAN-IV program (canon: the first class was
selected in January 2553). The site is the debris of Alpha Halo at Basis; the enemies are Covenant remnants, surviving Flood and (third side) the Forerunner sentinels. The Chief is missing in action in 2554. The OUTPOST is a provisional
detachment of Spartans and marines that holds one derelict platform at a time; each held site becomes a recruiting stop and a depot, so the roster grows map by map. Original text only; no canon person is a character.
**Release gate:** the OUTPOST menu row stays hidden until every piece below is done and all three enemy sides work (her answer); the pieces are built and tested meanwhile behind one release switch.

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

## 2. Voice census (census 2 added for her Halo 2 answer; nothing invented)

Sources: Halo CE: `assets_build/*/audio/audio_manifest.json` (class 19 "unit dialog", pak `aivox`) and OpenCE `units/dialogue_definitions.c`. Halo 2 (her own disc, read-only through the existing tools): `export/h2/maps/*.map` read with
`tools/assets/h2map.py` (`H2Map.tags`: group, name, size of every tag; `render_model`; the maps are the ones the Cortana build already requires), read 2026-10-25. Scratch scripts: `J:\halo_scratch\scrub53\h2voice*.py` (not in the repo).

### 2.1 Halo CE banks (the male voices already in the port)

| bank (`sound\dialog\...`) | snds (b30) | speaker | gender |
|---|---|---|---|
| `marines\aussie`, `bisenti`, `fitzgerald`, `mendoza` | 117 to 118 each | marine | male (CE casting; not listened to) |
| `sargeant\conditional`, `sarge2\conditional` | 119, 121 | sergeant | male |
| `crewman` (a30) | small | ship crew | male |
| `chief\deathquiet`, `deathviolent` | 1 + 1 | the Chief, hurt / death only | not usable (story only) |
| `cortana`, `pilot` | scripted dialogue only | Cortana, the pilot | female, **never used for the player or a bot** (her rule) |

The CE banks are exported lean (15 vocalization slots, 1 to 2 clips each, 11025 Hz): idle, pain, scream, death (several), hurt by grenade, new / recent / old enemy. One voice 50 to 78 KB of AICA RAM (campaign numbers), four male
voices about 250 KB, per-BSP vocal cap 416 KB. **Result: CE has no female combat voice.**

### 2.2 Halo 2: a female marine exists (her guess was right)

The Halo 2 campaign has a **female marine**: the character `objects\characters\marine\ai\marine_female` uses the unit `marine_female` (a model `objects\characters\marine\marine_female\marine_female`, three named heads), and that unit's dialogue block (read from its
`hlmt` in `01b_spacestation.map`) points at two voice banks: **`sound\dialog\combat\marine_tough` (220 snd tags) and `marine_sassy` (188 snd tags)**. The male marine unit points at `marine_perez`, `marine_aussie`, `marine_timid`, `marine_cross` and the
sergeants `sgt_gruff`, `sgt_cautious` (and the named `sgt_johnson`). So by the game's own data: **two female banks, six male banks.** Not listened to: the gender is the model's, not heard; piece O5a has her confirm by ear (3 clips a bank).

| H2 bank | belongs to | snd tags | gaps vs `marine_perez` (the fullest) | found in the extracted maps |
|---|---|---|---|---|
| `marine_tough` | female marine | 220 | 42 leaves | `01b_spacestation` only (not single_player_shared, 03a, shared) |
| `marine_sassy` | female marine | 188 | 74 | `01b_spacestation` only |
| `marine_perez` / `aussie` / `timid` / `cross` | male marine | 262 / 211 / 206 / 157 | 0 / 51 / 56 / 105 | `single_player_shared` (all campaign maps) |
| `sgt_gruff` / `sgt_cautious` | sergeant | 215 / 199 | 53 / 69 | `single_player_shared` |
| `miranda`, `cortana`, `masterchief`, `sgt_johnson`, `specops_com` | named characters / special ops | 13 and others | | **never used** (named characters, her rule) |

Every marine bank has the same 21 groups (`01_alert` ... `22_roar`). Leaves of `marine_tough`, what each covers: **pain** `20_cry\pain, pain_mdm, pain_mjr, pain_fall`; **death** `dth, dth_slnt, dth_mjr, dth_slw, dth_hdsht, dth_fall`, `fall`;
**surprise / panic** `21_yelp`; **enemy sighted / warning** `01_alert`, `02_danger` (incoming, vehicle, sniper, sword, stealth); **kill cheers** `07_exclaim\chr_kllfoe*` (also by enemy kind), lament for a dead ally; **taunts** `16_taunt` (9 leaves), `19_gloat` (8),
`15_curse`, `17_threaten`; **thanks / ok** `12_respond`; **vehicle** `14_vehicle` (enter as driver / gunner / passenger); **orders and group calls** `09_order`, `10_command`, `11_group`; **post-combat** `05_postcombat`; **melee / charge / dodge** `22_roar`.
**No group or leaf for jumping or "reloading"** (checked the leaf names of the fullest bank; the female banks are subsets of the same list). Halo 2's banks cover MORE than CE's lean slots (CE's had no taunt or cheer).
Format and size are **not yet read**: the tag index gives names and a 20 byte tag body, not the audio; the clips live in the sound gestalt (`ugh!`) and raw resources of the map, probably Xbox ADPCM (the IMA 64-sample block CE uses,
`convert_audio.py ima_wav`) but **unverified**. The size per voice is therefore an estimate: the CE lean plan (15 to 20 slots, 1 to 2 clips, 11025 Hz, ADPCM 4 bit, about 5.5 KB per second of clip) gives **50 to 80 KB per voice**,
two female voices about 130 KB; piece O5a measures it.

### 2.3 The rules (gender only; no equivalent = no voice)

- **Female** (the player or a bot) plays `marine_tough` or `marine_sassy` (a bot keeps one for good, the player's by the TAG checksum). **Male** plays a CE marine bank (aussie, bisenti, fitzgerald, mendoza, sargeant) or, optionally, an H2 male bank
  (an even match in loudness and style next to the female ones; her choice, Question D). Never a named-character bank, never Cortana, the pilot, the sergeant Johnson or `miranda`.
- The **action map** (one table, `outpost_voice.h`): a port event plays a clip only when the bank has the matching leaf, else NO voice. Events: hurt (pain, pain_mdm, pain_mjr), death (dth*), surprised (yelp), enemy sighted (alert), grenade / danger warning
  (`02_danger`), kill (`chr_kllfoe`), taunt (`tnt`), thanks (`thnk`), ok, enter vehicle (`entervcl_*`), ally down (`lmnt_deadally`). **Not mapped on purpose: jump and reload (no sound exists); the orders (the chat text speaks for the player).**
- **Import path** (build time, her Halo 2 disc, like the Cortana model): `HALO2_XISO` (already required by the README) -> `tools/audio/xiso.py extract ... maps/01b_spacestation.map` (already needed for Cortana) -> a new `tools/assets/h2snd.py` reads the `snd!` tag, the
  gestalt and the raw chunks through `h2map.H2Map.raw` -> `convert_audio.py ima_wav` + ffmpeg to 11025 Hz mono -> the port's AICA ADPCM (`wav2adpcm`) -> `aivox`-style clips under `voices/` and a `DCAV`-like table. The build asks for the extract command if the map is
  missing (the `h2map.require_maps` pattern); **no Halo 2 map = the female characters are silent (and wear the fallback body), nothing else changes.** The voices and the tables are staged beside `ffmaw`, `d40` and `b30` (`FIREFIGHT_HOST_FILES`).
- **AICA budget** (not measured): a FIREFIGHT run loads weapons, HUD, footsteps and the arena songs; the 1.77 to 1.84 MB pool has an unknown amount free. A match has at most 4 characters, so at most 4 voices are resident: worst case 2 female + 2 male
  about 260 KB. O0 measures the free RAM on d40, b30 and `ffmaw`; if tight, the lean plan drops to 1 clip per slot (about 35 KB a voice).

## 3. Features and designs

### 3.1 Roster, recruiting and the 20 bots (feature 1)

- **Slots stay 3**: `FFA_BOTS` is the number of bots in a match (PLAYERS 1 to 4), not the roster. The match slots become an indirection `slot -> roster id` (`outpost_roster.assigned[3]`); `ffb_people[]` grows into a table of 20
  (`outpost_roster.bin` on disc, below) and `ffa_t` keeps indexing by slot. REEF / KILN / QUILL keep their text, colours and lines.
- **Start**: REEF only (she loves to drive: the rider of the first vehicle fights; the safest first partner, her `talk` 4 keeps the chat busy). Every first mission clear listed in section 4 unlocks one more bot; 19 more in all.
- **Skills** (one per bot, a table of 12 effects; each is a number in the AI, nothing new): DRIVER (drives with a smaller crash chance, refuses nothing), GUNNER (prefers turrets and the vehicle gun, +10 % turret aim), SNIPER (prefers the sniper
  rifle, holds back 12 wu), MEDIC (revive time -25 %, heads for downed allies first), SHOTGUN (prefers the shotgun, pushes close), RUNNER (flanks, melee when close, +10 % speed), ANCHOR (holds a point, calls out hidden enemies), SCOUT
  (spots: the first sighting call-out, enemies near the squad are highlighted in the chat), DEMO (rockets and grenades, +1 grenade), ENGINEER (ammo box refill when idle, the base's MOTOR POOL discount, section 3.6), RIFLEMAN (a plain balanced marksman), MARKSMAN (the pistol).
  Weapon preference = a `pref_weapon` kind (the existing 8 weapon kinds of `ffr`), driving = `drive_pref` (loves / if nobody / refuses) plus `drive_skill` 0 to 3.
- **Marines and ODST types**: slower (-10 % speed), health 0.8 of a Spartan's, a marine body (section 3.8: LOW near tier only, retargeted to the Chief's rig), voices by gender (section 2). Spartans use the Chief's body in a palette colour (the existing change-colour path).
- **Roster screen**: LIST (20 rows: name, kind icon-less tag SP / MAR, skill word, a lock for the unrecruited), CARD (backstory, skill, weapon, driving, affinity tier), ASSIGN (put the highlighted bot in slot 1, 2 or 3), KICK (back to the pool, no loss), and
  RECRUIT (a recruited bot is one the player has unlocked and accepted: unlock = the mission clear, recruit = one A press and a 1 line scene, costs nothing in the tiny base, a SUPPLY cost with BARRACKS).
  "Manage" = assign, kick, view card. Barracks (3.6) caps how many may be recruited at once if she wants scarcity (default: no cap, all unlocked bots recruited).

### 3.2 Affinity (feature 2)

- One byte per bot, 0 to 100, tiers: **0 STRANGER, 1 ACQUAINTED (20), 2 TRUSTED (45), 3 CLOSE (70), 4 BONDED (90)**.
- **Gain** (all small, capped at +8 per run so it cannot be ground in one sitting): +1 per wave won together, +2 per revive either way, +1 per chat topic used once per run (max 3), x1.5 on every gain when the player's
  INTERESTS overlap the bot's by one or more, tag-team: a kill within 2 s of the player on the same target banks a TAG point (below).
- **Benefits** (each small, none above 10 %): T1 the bot uses the player's TAG in lines; T2 TAG-TEAM points count x1.25 in the score; T3 +5 % accuracy and the bot follows on TIGHT without being asked twice; T4 revive time -20 % when this bot revives
  (stacks with MEDIC to a floor of -40 %), deeper chat topics open; T5 BONDED: once a run, if the player is downed the bot reaches him first and the wave timer pauses 3 s ("last stand"). Chat lines gate on the tier (3.5).
- **Flirting, PG-13, optional**: a profile switch ROMANCE FLAVOUR (her answer: **default ON**, one A press turns it off in YOU). When ON, a bot whose row has `flirt = 1` and whose `interested_in` mask includes the player's gender may use the flirt topic lines from tier CLOSE (text only: teasing, shy, a shared
  joke; nothing explicit, never an outcome that changes stats or the story). It is flavour in the line tables, one bit in the save, and a switch she can remove with no ripple.

### 3.3 Create your own Spartan (feature 3)

- Profile screen (first visit to the OUTPOST, editable any time in ROSTER > YOU): **COLOUR** slider 0 to 255 (a hue; the existing armour colour path takes primary and secondary from it: the match slot colours of the bots keep the palette's other 11 hues, the
  slider skips the nearest 8 hues of the chosen bots), **TAG** 3 characters A to Z / 0 to 9 (D-pad up/down changes a letter, right moves; the in-game chat and the carnage report show it instead of CHIEF), **GENDER** MALE / FEMALE (voice and lines only; the
  body is the Spartan body for both), **INTERESTS** pick up to 3 of 16 (a bit mask: VEHICLES, SNIPING, SHOTGUNS, ROCKETS, RUNNING, TURRETS, MUSIC, COOKING, MECHANICS, SEA, STARS, BOOKS, BOARD GAMES, DOGS, OLD WAR STORIES, QUIET; each bot has 3 to 4).
- **Backstory, five one-byte choices** (from the story bible): HOMETOWN, CIVILIAN JOB, SERVICE BEFORE, WHY I JOINED, DEFINING LOSS (6 short options each, no named canon colony; Reach appears only as a survivor). They feed the bots' chat tokens
  `{HOME}` `{JOB}` `{LOSS}` and the interests picklist; 5 bytes in HALOPOST.
- Never the Master Chief: nothing in the profile selects a Chief model or his name. **The existing bot lines call the player "Chief"** (about every second line of the 1002; `firefight_bots.h`): in OUTPOST they must say the TAG. O4 adds one display-time
  substitution (whole word "Chief" / "CHIEF" -> the TAG, "boss" kept) in `firefight_chat.h`, so FIREFIGHT outside OUTPOST is unchanged, and a host test counts the lines so none slips through.
- Voice: section 2. Female profile = no vocalizations, male = a marine bank chosen by the TAG's checksum (stable).
- Stored in HALOPOST (3 B + 1 B colour + 2 B interests + 5 B backstory + flags). The player's name is the TAG only (no keyboard needed, no long text to translate).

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

**Sides**: FLOOD (host d40 or ffmaw), COVENANT (d40, b30, ffmaw), and **FORERUNNER** (the sentinels; their models exist on d40, c20, c40 only; needs a roster in `ff_roster_*`, flying actors, their beam; see risks). **All three sides must work before OUTPOST ships** (her answer): O10 is early in the order and gates the release; during development the hidden OUTPOST row can offer two.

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
| TERMINUS: any | the reward entry: a **combat simulation built from recorded engagements of the missing Chief** (canon-safe: he is MIA in 2554), roster id 21, not recruitable by any other route (details in the local notes) |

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

### 3.7 Earned armour (her rule: nobody starts as a Spartan in armour)

**Canon label (to print in the in-game help):** SPARTAN-IV volunteers wore GEN2 armour; this port shows Mark V and Mark VI looks as a labelled liberty.

| tier | name | body (third person, LOW near tier, section 3.8) | what it costs the hosts | EARNED needed |
|---|---|---|---|---|
| 0 | VOLUNTEER | a marine body: male = `marine_armored` (ODST-style helmet), female = the Halo 2 female marine | meshes only (3.8); the male one is on b30 / a30 today, d40 and `ffmaw` must carry it | 0 |
| 1 | MARK V | the Halo CE cyborg (the Chief's body) in the player's colour | already on every host | 150 |
| 2 | MARK VI | the second armour model: a build-time import from her own disc through the existing alt-body path (details only in the local notes) | already a gallery row (221,850 B blob), loaded on demand by the alt-body loader; resident only when worn | 900 |

Two upgrades are enough: a third tier would need a new model, and a cheap "trim" (visor tint, shoulder colour from the palette's secondary) adds no cost but little meaning. **Recommend 3 steps (volunteer, Mark V, Mark VI), no trims.**

- **Currency: one, SUPPLY.** A run earns SUPPLY (score / 100, +10 for a wave 10 clear, +2 per medal, +25 the first time a contract is cleared; tuned from real HALOFIRE scores). Two counters in HALOPOST: **BALANCE** (spent on the base) and **EARNED** (a lifetime total that never goes down).
  **Armour is unlocked by EARNED, never bought**, so it cannot compete with the base for the same points. The thresholds 150 and 900 are placeholders: about 4 to 5 runs for Mark V, about 20 for Mark VI, around the middle of the contract list.
- **What changes**: the look only (**recommended**: purely cosmetic; the bots' affinity and the base already add stats, and every extra bonus is a balance risk at wave 10). If she wants a stat, one: +5 % shield recharge speed at Mark VI, inside the 10 % cap.
- **Colour, TAG, gender** apply to every tier; the models are identical for male and female except tier 0 (male marine / female marine); nothing shows the Chief's olive or identity. First-person arms stay the CE arms tinted by the colour slider at every tier
  (a marine arm model does not exist: a known cosmetic gap at tier 0).
- **Presentation**: an ARMOUR UP page after the debrief when EARNED crosses a threshold: flat quads and text (the old and new name, the SERVICE bar, the colour chip), A to continue. The new body is seen in the next mission's third person view; the roster YOU card shows the tier name.
- **Interaction with the play-as-another-Chief setting** (SETTINGS > MASTER CHIEF, 9c): it swaps the player's own Chief body in the CAMPAIGN. Inside OUTPOST it is **ignored**: the body is chosen by the tier alone, so the OUTPOST player is never the Chief; the setting is neither read nor changed.
- **Save**: tier u8 + EARNED u32, 5 bytes. A missing import (no Halo 2 disc) caps the shown tier at Mark V with a note on the page; EARNED keeps counting.

### 3.8 Bodies and model tiers (her rule: every bot and the player use the LOW NEAR tier only)

**Rule:** bots (every roster member) and the player's body use the **lowest NEAR tier** of their model, whatever OBJECT DETAIL says; **never the far / super-far LOD** (the Halo 1 marine's far model has broken arms up close). A far LOD of a bot body is not used at all
(a safe switch distance would have to be measured on hardware; until then none). Triangles of the tiers the port builds today (b30 / a30 `models.json`, README):

| body | LOW near tier used | triangles | notes |
|---|---|---|---|
| Spartan bots and the Mark V player | the Chief's low | **653** (the far one is 313: not used) | on every host; the next tiers are 1,134 / 1,605 / 1,767 |
| male marine (`marine_armored`) | the port's performance tier | **2,444** (balanced 2,986, fidelity 3,354) | b30 / a30 only; 185 KB model. This is already the lowest near tier the port keeps; its far model is not shipped for bots |
| male marine (`marine`, unarmoured) | performance tier | **3,764** | a30 only; too heavy: not used |
| female marine (Halo 2, imported) | the H2 low-medium level (the 4th of six slots; slots 1 to 3 share one 564 triangle section: that is the far set, not used) | **1,143** (body, arms, head, legs) + helmet 100 + packs about 100: **about 1,350** | the H2 model `marine_female`, heads laura / lorraine / michelle; its high level is 1,774. **Not yet seen on screen: the choice of the 1,143 level is mine; she should look at it (O5a / O2b)** |
| Mark VI player (the second armour model) | the second armour model's lowest play tier | **819** | details in the local notes |

**Cost of 3 bots + the player, triangles per frame at LOW:** all Spartans and Mark V: 4 x 653 = **2,612**. Typical mixed squad (2 Spartans, 1 male marine, the player in Mark V): 653 x 3 + 2,444 = **4,403**. **Worst case** (3 male marine bots + a Mark V
player): 3 x 2,444 + 653 = **7,985**; with 3 female marines + the player 3 x 1,350 + 653 = **4,703**. For scale: the same frame draws up to 16 enemies (the FLOOD infection form and combat forms are a few hundred triangles each). **Recommend: at most 2 male marine bots per match** (worst case 5,541) and the female marine body
for female marines. The bodies are drawn through the existing actor path (`sync_actor_models`), no new draw code.

**Bodies are meshes on the Chief's rig.** Marines in a FIREFIGHT bot slot do not need their own animation graph: their meshes are retargeted ("bent") onto the cyborg's 19 node bind, the way the alt-body import does for the Halo 2 armour
(the alt-body tooling and loader: a hidden `gallery.pak` row bound to the Halo 1 skeleton). So the host needs only the mesh and its map, **not the marine's clips** (the marine anim graph per host is the expensive part and stays out).
**Cost on d40 / `ffmaw` (estimate, to be measured in O0):** `marine_armored` mesh 185 KB (its map extra, a few hundred KB VQ), the female marine about 60 to 90 KB plus a 256 px map (about 43 KB at 16 bit with mips, less VQ), so **about 0.3 to 0.5 MB of disc per host, one or two more resident models and maps in a run** (a few hundred KB of main RAM and VRAM). A model that is missing from a host leaves
that roster member in a Spartan body (a note on the card), never an error.

## 4. Data files and formats

| file | where | contents | size |
|---|---|---|---|
| **HALOPOST** (VMU) | VMU file, "HPST" magic, version byte, crc32, `vmu_pkg` like HALOFIRE, `vmufs_write` overwrite, no card = RAM for the session | header 16 B; profile (tag 3, gender, colour, interests u16, flags: romance, intro seen) 12 B; progress (24 bit contract mask + pad, best wave per arena 8 B, supply u32, medals u16, counters) 24 B; base (6 x 4 bit + pad) 4 B; roster 21 x 8 B = 168 B (`state` unlocked / recruited / slot, `affinity`, `runs` u16, `flags` u16, `last` u8 u8); global flags 8 B | **245 B payload** (profile now 17 B with the five backstory bytes, progress 29 B with the tier and EARNED); with the 128 B header 373 B = **1 block**; recommended **fixed 2 blocks (payload <= 896)** with the rest reserved, like HALOFIRE, so the format never has to grow (a version bump needs a migration). Separate from HALOCFG v38 and HALOFIRE; HALOSAV untouched. |
| `voices/` + `outpost_voice.bin` | disc, beside each host | the female (H2, imported) and male clips as AICA ADPCM, the action map | 4 voices about 260 KB (estimate) |
| `outpost_bodies.bin` + maps | `gallery.pak`-style rows beside each host | the marine meshes bent onto the Chief rig (low near tier only), their maps | about 0.3 to 0.5 MB per host (estimate) |
| `outpost_roster.bin` | disc, staged beside the host's tags | 20 + 1 reserved rows: callsign, full name, kind SP / MAR, gender, age, armour argb, skill, weapon pref, drive pref + skill, voice bank, interest mask, flirt, interested_in mask, talk, `unlock_source`; text pool for the codex card | 21 x 40 B + 8 KB text = about 9 KB |
| `outpost_lines.bin` | disc, loaded in pieces | line records + string pool + relationship table + topic and intent tables (3.5) | about 120 KB (estimate) |
| missions and unlock graph | code (`outpost_missions.h`: arena rows, the 24 contract unlocks, briefings) | tables only, host tested | 4 KB rodata |
| facilities | code (`outpost_base.h`) | six rows: cost, effect | 1 KB |
| voice bank gate | code + `aivox` blocks per host | `outpost_voice_for`, four male blocks in each host's sfx play group | 250 KB AICA at run time (measure) |

## 5. Pieces, in order (revision 2; days are my estimates; each piece is a patch the lead commits and builds)

**Gating (her answers):** everything is built behind one release switch (`OUTPOST_RELEASE`, off): the OUTPOST row stays hidden, FIREFIGHT's row keeps its name and page. The switch turns on only when **O10 (Forerunner) and every other piece are done**.
The Forerunner AI is moved up because its depth is unknown and it gates the release.

| # | piece | content | days | touches |
|---|---|---|---|---|
| O0 | measure | AICA free in a FIREFIGHT run on d40 / b30 / `ffmaw`; the marine meshes, maps and voices as host files; the resident cost of the second armour model | 1 | `build_map.py` `FIREFIGHT_HOST_FILES`, `sfx_areas.py` |
| **O1** | **hub + save** | the OUTPOST screen (MISSIONS = today's FIREFIGHT page, ROSTER, BASE, CODEX) behind the switch; `outpost_save.h`; HALOPOST read / write / migrate | 3 | `menu.c`, `menu_draw.c`, `menu.h`, `main.c`, new `outpost_save.h`, `firefight_vmu.c` (pattern) |
| **O10a** | **Forerunner spike** | one sentinel type in the arena (flying AI, beam, hit boxes, death); a go / no-go for the whole piece | 3 | `firefight_waves.h` roster, level.c spawn, `gameplay.c` |
| O2 | roster + recruiting | `outpost_roster.bin` (21 rows), the roster screen with locked silhouettes and unlock hints, slot indirection; REEF first | 4 | `firefight_bots.h`, `firefight_allies.h`, `menu.c` |
| O2b | bodies | marine meshes (CE and the H2 female marine) bent onto the Chief rig, LOW near tier, host files for d40 / `ffmaw`, the fallback Spartan body | 5 | `tools/assets` (alt-body tooling), `build_map.py`, level.c bot bodies |
| O3 | bot skills | skill / weapon / driving numbers into the AI | 4 | `firefight_allies.h`, `_allies_drive.h`, level.c |
| O6 | missions + story | 6 new arena rows, contracts, the clear event, the unlock graph, briefings and debriefs (2554 text) | 5 | `firefight.h` (`ff_arenas[]`), level.c, `menu.c`, `outpost_missions.h` |
| **First playable (internal, hidden row)** | O0, O1, O2 (REEF + 2 more), O3, O6 with 3 arenas on FLOOD and COVENANT, Spartan bodies only | | **about 20 days** | |
| O10b | Forerunner side, finished | the full sentinel roster, scaling per wave, MAYHEM on TERMINUS, balance | 3 | as O10a |
| O4 | your Spartan | profile screen, TAG into chat and carnage report (the "Chief" substitution), backstory bytes, colour path | 4 | `menu.c`, `firefight_chat.h`, `firefight_report.h`, level.c |
| O12 | earned armour | EARNED, the three tiers, the armour-up page, the body swap in third person, the campaign setting ignored | 4 | `outpost_save.h`, level.c (player body), `menu.c` |
| O5a | voice census 3 | decode 3 clips of each H2 bank (format, rate, size), by-ear gender check, the lean slot size; look at the female marine's level | 2 | scratch tools |
| O5b | voice import | `h2snd.py`, the ADPCM conversion, host files, the build step | 4 | `tools/assets`, `build_map.py`, `aivox.py` pattern |
| O5c | voice gate | `outpost_voice.h` (the action map, the gender rule), the AICA preload, silent when a bank is missing | 2 | `aivox.c` (a FIREFIGHT consumer), level.c |
| O7 | affinity | gains, tiers, benefits, the romance switch | 3 | `firefight_allies.h`, `firefight_report.h`, `outpost_save.h` |
| O8 | chat mode + lines | slot parser, picker, TALK page, memory flags, relationship table, the lines (writing 3 to 5 days on top) | 6 + 4 | `firefight_chat.h`, `_chat_data.h`, `firefight_bots.h`, `menu.c` |
| O9 | base (medium, no staffing) | BASE page, SUPPLY, six facilities | 4 | `outpost_base.h`, `firefight.h` loadout, `firefight_revive.h`, vehicle terminals |
| O11 | the reward | the TERMINUS clear grants roster id 21 (the simulation; local notes) | 1 | `outpost_roster.bin`, `outpost_save.h` |
| O13 | release | README OUTPOST paragraph with numbers, the switch on, the FIREFIGHT row renamed OUTPOST, tests | 2 | `README.md`, `menu.c`, `docs/MENU_LAYOUT.md` |
| | **total** | about **65 days** (46 in revision 1: +O10 split, +bodies 5, +armour 4, +the H2 voice pipeline 8, +backstory) | | |

Order rationale: O1 first (the hub and the save); O10a right after it because a no-go on sentinels changes the release; O2 / O3 / O6 give the first playable (about 20 days, Spartan bodies only: no marine mesh and no import needed yet); O2b, O4 and O12 follow because the bodies
and the tag shape every screen; O5 can run in parallel with O7 / O8 (data side); O9 after O7 (COMMS); O13 last.

## 6. Risks

1. **Silent women.** 8 of 20 bots and a female player have no voice (section 2). Text carries them; still a visible gap. Mitigation: Question 1.
2. **Marine bodies and voices are on b30 / a30 only** (`d40` and `ffmaw` have neither). Adding them to the hosts costs disc (185 KB per body before tiers, about 250 KB of voices) and VRAM/RAM in a run with 4 more actors: measure in O0; if tight, marines appear only on hosts that carry them (the COVENANT-on-b30 contracts) and the roster says so.
3. **Authoring volume** (about 2,500 lines of text): without it the chat feels thin. Mitigation: archetype-shared event lines, per bot only the topic lines.
4. **Balance**: 20 skills and affinity bonuses must not break wave 10 / TERMINUS; every bonus is capped at 10 % and a host test fixes the caps.
5. **Save format**: a fixed 2-block file now avoids a migration later; a mistake in HALOPOST costs the player's roster. crc32 + a read that falls back to an empty file (the HALOFIRE rule).
6. **FORERUNNER** needs new AI (flying actors, beams); it is the only piece with unknown depth. The plan works without it (two sides).
7. **RAM**: more bots in a run is not added; the match still has at most 3 bots, so the frame cost of today's PLAYERS 4 stays.
8. **Scope**: one lead-visible commit per piece; the hub (O1) can ship alone and gives her the screen to react to.

9. **The H2 voice and body pipeline is unproven**: format and size of the H2 clips are not read yet (O5a), the gestalt parser is new code, the female marine's mesh has to be bent onto the Chief rig and looked at (53 nodes to 19). If it fails, female characters keep a Spartan or CE-marine body and silence (the fallback); nothing else is lost.
10. **Marine meshes on d40 and `ffmaw`**: 0.3 to 0.5 MB disc and a few hundred KB resident per host (O0 measures); the male marine bot count is capped at 2.

## 7. Her decisions (revision 1 answers) and the remaining questions

**Decided by her (via the lead):** voices and bodies for women from her own Halo 2 disc; romance flavour ON by default (switch in YOU); all three enemy sides before OUTPOST ships; base MEDIUM, no staffing; start bot REEF; recruiting free; all 20 bots shown as locked
silhouettes with unlock hints; name OUTPOST; setting 2554, strict canon; armour is earned (section 3.7); bots and the player use the LOW near tier only (section 3.8).

**New questions (each with my recommended default):**
- **A. Armour**: volunteer, Mark V, Mark VI only (recommended) or add cosmetic trims? Cosmetic only (recommended) or one small stat at Mark VI?
- **B. Marines**: at most 2 male marine bots per match (recommended: 2,444 triangles each) and the female marine body for female marines, or no cap?
- **D. Male voices**: keep the CE marines (recommended, already built) or use the H2 male banks beside the H2 female ones (more even sound, +disc)?

### Revision 1 questions, kept for the record
 (each with my recommended default)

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
