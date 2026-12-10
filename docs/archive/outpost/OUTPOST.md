# OUTPOST: a base, a roster and a story around FIREFIGHT (design plan, no code yet)

**Halo: DCE DEPARTURE, not OpenCE.** OpenCE has no Firefight, no bots, no roster, no base. Everything here is an invented Dreamcast layer on top of the existing FIREFIGHT
(c5, docs/archive/firefight/FIREFIGHT.md), its allies (d2, `src/firefight_allies.h`), its chat (83, `src/firefight_chat.h`, `src/firefight_bots.h`) and its record file (HALOFIRE). It never reads or writes a campaign save and
changes no campaign behaviour. Status: **plan only; revision 5 (2026-10-25; rev 5: the main companions' bodies as her words decide them, the approved mesh budgets, the 90 / 10 name lists; rev 4 added the bodies of the main companions and the random recruits; rev 3 added her answers on armour bonuses, hand-cut bodies, Halo 2 voices for everyone and the simulation reward): voices and bodies for women from her own Halo 2 disc (a female marine exists there), romance flavour ON by default, all three enemy sides before it ships, a medium base, the strict-canon 2554 setting, earned armour, low near-tier bodies only.** Nothing in this file is coded.

Pitch (hers): Peace Walker's Outer Ops (a base you grow, soldiers you recruit and place by skill) + Firefight (the wave battle) + Spartan Ops (a story told in short
co-op missions after the campaign).

**Setting (strict canon, from the story bible <patches>/83_story_opening_draft.md, which holds the Halopedia sources):** 2554, after the war. The player is an adult volunteer of the Spartan programme (canon: the first class was
selected in January 2553). The site is the debris of Alpha Halo at Basis; the enemies are Covenant remnants, surviving Flood and (third side) the Forerunner sentinels. The Chief is missing in action in 2554. The OUTPOST is a provisional
detachment of Spartans and marines that holds one derelict platform at a time; each held site becomes a recruiting stop and a depot, so the roster grows map by map. Original text only; no canon person is a character.
**Revision 3 in one paragraph:** armour tiers give small capped bonuses (not cosmetic only); no cap on marine bots, instead hand-cut LOW bodies (male marine, female marine, female Spartan) with a triangle budget per body; every voice (male and female) is imported from Halo 2 at 11 kHz, no crispness required; the reward is the WAR GAMES-style simulation `CHIEF (SIM)`.
**Release gate:** the OUTPOST menu row stays hidden until every piece below is done and all three enemy sides work (her answer); the pieces are built and tested meanwhile behind one release switch.

## 0. Name

Decided by the lead: **OUTPOST** (menu row, docs, `outpost_*.h`, VMU file `HALOPOST`). FIREFIGHT stays the name of the wave battle: the missions you launch from the outpost.
Runner-ups kept in case she dislikes it: **FORWARD BASE** (plainer, says "base" at once) and **THE LONG WATCH** (moodier, fits a story told after the war).
The existing FIREFIGHT main row is not renamed until the OUTPOST hub exists (piece O1).

## 1. What exists today (read from the repo, 2026-10-25, HEAD 680603d)

| thing | where | facts the plan relies on |
|---|---|---|
| Wave battle | `firefight.h`, `firefight_waves.h`, level.c `level_firefight` | wave w = 2 + 2w units, ends when all are dead (12 s rest, resupply), player damage x0.40 at wave 1 to x1.0 from wave 9, 12 alive cap, wave 10 over = VICTORY (the win condition), ENDLESS after; arenas = rows of `ff_arenas[]` (PURGATORY row 0, TERMINUS row 1: R 14, half gravity, wave 10 MAYHEM, 16 alive cap); enemy side FLOOD or COVENANT; host map per disc (`ff_hosts[]`: FLOOD c40, d40, ffmaw; COVENANT c40, d40, b30, ffmaw). |
| Allies | `firefight_allies.h`, `_allies_drive.h`, `_revive.h`, `_players.h` | `FFA_BOTS` 3 slots (players 2 to 4), orders (follow, stance, vehicle), downed + revive, PLAYERS 1 to 4 in HALOFIRE flag bits 1-3. |
| The three bots | `firefight_bots.h` `ffb_people[3]` | REEF (Tamsin Ouko, F, 34, loves driving), KILN (Dov Reznik, M, 41, drives if nobody does), QUILL (Sorrel Aldana, F, 24, refuses, rides the gun); name, colour, `talk` 1-4, `drive_pref`, codex card text. Gender is not a field: it is in the backstory text. |
| Chat | `firefight_chat.h`, `_chat_data.h` | 49 situations x 3 bots x up to 8 variants = 1002 lines, <= 38 chars, about 35 KB rodata, 1.7 KB state; 21 rules (intent from normalised whole-word phrases, longest wins) set orders; log of 24 lines; no LLM. |
| Records | `firefight_record.h`, `firefight_vmu.c` | HALOFIRE "FFR2": 12 + 16 x 30 = 492 B payload + 128 B package header = 620 B = **2 VMU blocks**, fixed size, `vmufs_write` overwrite; HALOCFG v38 is 322 B; HALOSAV up to 30 blocks. |
| Vocals | `aivox.c`, `tools/assets/aivox.py`, `aivox_plan.json` | lean plan exports 15 vocalization slots per voice, 1 to 2 clips each; used by campaign actors, not by FIREFIGHT. |

## 2. Voice census (census 2 added for verification Halo 2 answer; nothing invented)

Sources: Halo CE: `assets_build/*/audio/audio_manifest.json` (class 19 "unit dialog", pak `aivox`) and OpenCE `units/dialogue_definitions.c`. Halo 2 (her own disc, read-only through the existing tools): `export/h2/maps/*.map` read with
`tools/assets/h2map.py` (`H2Map.tags`: group, name, size of every tag; `render_model`; the maps are the ones the Cortana build already requires), read 2026-10-25. Scratch scripts: `<scratch>\scrub53\h2voice*.py` (not in the repo).

### 2.1 Halo CE banks (the male voices already in the port)

| bank (`sound\dialog\...`) | snds (b30) | speaker | gender |
|---|---|---|---|
| `marines\aussie`, `bisenti`, `fitzgerald`, `mendoza` | 117 to 118 each | marine | male (CE casting; not listened to) |
| `sargeant\conditional`, `sarge2\conditional` | 119, 121 | sergeant | male |
| `crewman` (a30) | small | ship crew | male |
| `chief\deathquiet`, `deathviolent` | 1 + 1 | the Chief, hurt / death only | not usable (story only) |
| `cortana`, `pilot` | scripted dialogue only | Cortana, the pilot | female, **never used for the player or a bot** |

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
| `miranda`, `cortana`, the main character's bank, `sgt_johnson`, `specops_com` | named characters / special ops | 13 and others | | **never used** (named characters) |

Every marine bank has the same 21 groups (`01_alert` ... `22_roar`). Leaves of `marine_tough`, what each covers: **pain** `20_cry\pain, pain_mdm, pain_mjr, pain_fall`; **death** `dth, dth_slnt, dth_mjr, dth_slw, dth_hdsht, dth_fall`, `fall`;
**surprise / panic** `21_yelp`; **enemy sighted / warning** `01_alert`, `02_danger` (incoming, vehicle, sniper, sword, stealth); **kill cheers** `07_exclaim\chr_kllfoe*` (also by enemy kind), lament for a dead ally; **taunts** `16_taunt` (9 leaves), `19_gloat` (8),
`15_curse`, `17_threaten`; **thanks / ok** `12_respond`; **vehicle** `14_vehicle` (enter as driver / gunner / passenger); **orders and group calls** `09_order`, `10_command`, `11_group`; **post-combat** `05_postcombat`; **melee / charge / dodge** `22_roar`.
**No group or leaf for jumping or "reloading"** (checked the leaf names of the fullest bank; the female banks are subsets of the same list). Halo 2's banks cover MORE than CE's lean slots (CE's had no taunt or cheer).
**Format and size, read 2026-10-25 (O5a, `tools/assets/h2snd.py --census`; CONFIRMED on all 8 banks, recorded in the Halo 2 notes clone `docs/dce_notes/h2_voices_and_marines.md` section 8):** every combat dialogue leaf is **32000 Hz, mono, Xbox ADPCM** (the
`snd!` body: rate index 2, encoding 0, compression 1; the 36 byte IMA block of 64 samples that Halo CE uses, so `convert_audio.py ima_wav` decodes it). A leaf has 1 to 14 permutations of 0.15 to 4 s (pain 0.3 to 1.3 s, death 0.3 to 2.8 s, yelp 1.1 to 4.2 s, sighted 0.6 to 3.4 s).
Per voice at 8000 Hz AICA ADPCM (the shortest clips, 11 events): **38 to 54 KB the full block, 6.7 to 8 KB the trimmed one** (hurt, death, surprise, sighted); at 11025 Hz 52 to 77 KB and 9 to 11 KB. By-ear gender is not checked by a machine: `h2snd.py --census --listen DIR` writes the sampled WAVs for verification ears.

### 2.3 The rules (gender only; no equivalent = no voice) (revision 3: Halo 2 for everyone)

- **Every OUTPOST voice comes from Halo 2** (her answer): **female** = `marine_tough`, `marine_sassy`; **male** = `marine_perez`, `marine_aussie`, `marine_timid`, `marine_cross` and the sergeants `sgt_gruff`, `sgt_cautious` (older male bots). The CE banks stay in the campaign and are
  not used by OUTPOST. A bot keeps one bank for good (a field of its roster row), the player's is chosen by the TAG checksum within the gender. **Never** a named-character bank: `miranda`, `cortana`, the main character's bank, `sgt_johnson`, `specops_com` (named characters).
  8 banks for 20 bots: banks repeat, which is fine at 11 kHz (a bot is told apart by name, colour and lines). `marine_cross` has the most gaps (105 leaves missing against the fullest): it is the last choice.
- **11 kHz is enough** (her answer): the lean plan stays at 11025 Hz ADPCM (the rate CE's vocals use); I propose **1 clip per slot, the shortest** and an optional 8 kHz pass if O0 shows less room than expected. Cost per voice (estimate): **35 to 60 KB**, so a match's 4 voices **140 to 240 KB** of AICA RAM (rev 2 had 50 to 80 KB).
  **Rate, decided by the numbers (O5b, 2026-10-25): 8000 Hz on every host.** The free AICA RAM after the engine loops and the footsteps is c40 47,842 B, d40 / `ffmaw` 248,889 B, b30 305,039 B (stone) or 229,957 B (the beach arena's water footsteps); with the 16 KB guard margin a four voice cast at 11025 Hz left 23 of the 70 possible casts with a silent fourth voice on b30's beach arena, at 8000 Hz **all 70 casts load all four full voices on d40 / `ffmaw` and on both b30 cases**, and c40 carries four trimmed voices (about 28 KB). `h2snd.py --rate 11025` raises a host if maintainers wants the crisper clip.
- The **action map** (one table, `outpost_voice.h`): a port event plays a clip only when the bank has the matching leaf, else NO voice. Events: hurt (pain, pain_mdm, pain_mjr), death (dth*), surprised (yelp), enemy sighted (alert), grenade / danger warning
  (`02_danger`), kill (`chr_kllfoe`), taunt (`tnt`), thanks (`thnk`), ok, enter vehicle (`entervcl_*`), ally down (`lmnt_deadally`). **Not mapped on purpose: jump and reload (no sound exists); the orders (the chat text speaks for the player).**
- **Import path** (build time, her Halo 2 disc, like the Cortana model): `HALO2_XISO` (already required by the README) -> `tools/audio/xiso.py extract ... maps/01b_spacestation.map` (the female banks; already needed for Cortana) and `single_player_shared.map` (the male banks; the H2 Chief and the
  Cortana model already read it) -> a new `tools/assets/h2snd.py` reads the `snd!` tag, the gestalt and the raw chunks through `h2map.H2Map.raw` -> `convert_audio.py ima_wav` + ffmpeg to 11025 Hz mono -> the port's AICA ADPCM (`wav2adpcm`) -> `aivox`-style clips under `voices/` and a
  `DCAV`-like table. The build asks for the extract command if a map is missing (the `h2map.require_maps` pattern); **no Halo 2 map = OUTPOST characters are silent, nothing else changes.** Staged beside `ffmaw`, `d40` and `b30` (`FIREFIGHT_HOST_FILES`).
- **AICA budget** (not yet measured for a FIREFIGHT run; the O0 read-only numbers are in section 10): a match has at most 4 characters, so at most 4 voices are resident.

- **The voices give way to the vehicle (rev 7, lead 2026-10-25; the 1:1 rule: gameplay is never traded for a voice).** 9c's FFVEH4 shows FIREFIGHT loads **no voices yet on d40** and keeps about **243 KB of AICA headroom** until the OUTPOST voices land; the Warthog's engine loop is 10,584 B of it. The O0 worst case was 253,519 B free on d40 / `ffmaw`: **253,519 - 245,760 (four voices at 240 KB) - 10,584 (the Warthog loop) = -2,825 B**: short by about 3 KB, and only in the worst case (every weapon permutation resident, four 60 KB voices).
  Therefore: **O5b imports the d40 / `ffmaw` voices at 8 kHz** (the `sfx_quality.json` class-rate step, so a voice is about 35 to 45 KB instead of 60 KB: four voices about 140 to 180 KB, which fits with 60 KB or more to spare; b30 keeps 11 kHz, it has 363 KB free), and **O5c preloads the voices AFTER the vehicle sound** (`vehl`, `vehfoot`, `vehdirt` blocks first, weapons before them as today), so a voice that does not fit is dropped and never the engine loop or the tyre sounds.
  **Which voices drop first (the order the guard walks, last dropped first):** (1) the bots' voices from the highest match slot down (slot 3, then 2, then 1: the bot that talks least is the one that goes quiet), (2) inside a voice the groups of least use first: taunt, gloat, curse, thanks / ok, vehicle-enter, kill cheers; the groups kept longest are pain, death, surprise (yelp) and enemy sighted; (3) the player's own voice is the last to be touched (its pain and death are how a player knows he is hurt). A voice with only its pain / death / yelp / alert groups is about 12 to 15 KB at 8 kHz.
  **The budget guard (specified, no code until a consumer exists):** at the end of the FIREFIGHT load, before each voice block, `free = sfx_budget_bytes() - sfx_resident_bytes()`; the block loads only when its size plus a 16 KB margin fits `free`, else the next smaller form of that voice (the groups trimmed in the order above, one block per form) is tried, else the voice stays silent with a serial line `OUTPOST voices: N of M loaded, X KB free` and a VERBOSE row. A voice block is whole or absent (an `sfx_preload_block` that does not fit fails whole), so the forms are separate blocks chosen at export time (O5b writes a full and a trimmed block per voice). Host test (O5c): with the budget set to the O0 worst case minus the Warthog loop, every vehicle sound is resident and the voices that do not fit are the ones the order names.

## 3. Features and designs

### 3.1 Roster, recruiting and the 20 bots (feature 1)

- **Slots stay 3**: `FFA_BOTS` is the number of bots in a match (PLAYERS 1 to 4), not the roster. The match slots become an indirection `slot -> roster id` (`outpost_roster.assigned[3]`); `ffb_people[]` grows into a table of 20
  (`outpost_roster.bin` on disc, below) and `ffa_t` keeps indexing by slot. REEF / KILN / QUILL keep their text, colours and lines.
- **Start**: REEF only (she loves to drive: the rider of the first vehicle fights; the safest first partner, her `talk` 4 keeps the chat busy). Every first mission clear listed in section 4 unlocks one more bot; 19 more in all.
- **Skills** (one per bot, a table of 12 effects; each is a number in the AI, nothing new): DRIVER (drives with a smaller crash chance, refuses nothing), GUNNER (prefers turrets and the vehicle gun, +10 % turret aim), SNIPER (prefers the sniper
  rifle, holds back 12 wu), MEDIC (revive time -25 %, heads for downed allies first), SHOTGUN (prefers the shotgun, pushes close), RUNNER (flanks, melee when close, +10 % speed), ANCHOR (holds a point, calls out hidden enemies), SCOUT
  (spots: the first sighting call-out, enemies near the squad are highlighted in the chat), DEMO (rockets and grenades, +1 grenade), ENGINEER (ammo box refill when idle, the base's MOTOR POOL discount, section 3.6), RIFLEMAN (a plain balanced marksman), MARKSMAN (the pistol).
  Weapon preference = a `pref_weapon` kind (the existing 8 weapon kinds of `ffr`), driving = `drive_pref` (loves / if nobody / refuses) plus `drive_skill` 0 to 3.
- **Marines and ODST types**: slower (-10 % speed), health 0.8 of a Spartan's, a hand-cut LOW marine body (section 3.8, no cap on how many marines a match has), voices by gender (section 2). Spartans use the Chief's body in a palette colour (the existing change-colour path).
- **Roster screen**: LIST (20 rows: name, kind icon-less tag SP / MAR, skill word, a lock for the unrecruited), CARD (backstory, skill, weapon, driving, affinity tier), ASSIGN (put the highlighted bot in slot 1, 2 or 3), KICK (back to the pool, no loss), and
  RECRUIT (a recruited bot is one the player has unlocked and accepted: unlock = the mission clear, recruit = one A press and a 1 line scene, costs nothing in the tiny base, a SUPPLY cost with BARRACKS).
  "Manage" = assign, kick, view card. Barracks (3.6) caps how many may be recruited at once if maintainers wants scarcity (default: no cap, all unlocked bots recruited).

### 3.2 Affinity (feature 2)

- One byte per bot, 0 to 100, tiers: **0 STRANGER, 1 ACQUAINTED (20), 2 TRUSTED (45), 3 CLOSE (70), 4 BONDED (90)**.
- **Gain** (all small, capped at +8 per run so it cannot be ground in one sitting): +1 per wave won together, +2 per revive either way, +1 per chat topic used once per run (max 3), x1.5 on every gain when the player's
  INTERESTS overlap the bot's by one or more, tag-team: a kill within 2 s of the player on the same target banks a TAG point (below).
- **Benefits** (each small, none above 10 %): T1 the bot uses the player's TAG in lines; T2 TAG-TEAM points count x1.25 in the score; T3 +5 % accuracy and the bot follows on TIGHT without being asked twice; T4 revive time -20 % when this bot revives
  (stacks with MEDIC to a floor of -40 %), deeper chat topics open; T5 BONDED: once a run, if the player is downed the bot reaches him first and the wave timer pauses 3 s ("last stand"). Chat lines gate on the tier (3.5).
- **Flirting, PG-13, optional**: a profile switch ROMANCE FLAVOUR (her answer: **default ON**, one A press turns it off in YOU). When ON, a bot whose row has `flirt = 1` and whose `interested_in` mask includes the player's gender may use the flirt topic lines from tier CLOSE (text only: teasing, shy, a shared
  joke; nothing explicit, never an outcome that changes stats or the story). It is flavour in the line tables, one bit in the save, and a switch one can remove with no ripple.

### 3.3 Create your own Spartan (feature 3)

- Profile screen (first visit to the OUTPOST, editable any time in ROSTER > YOU): **COLOUR** slider 0 to 255 (a hue; the existing armour colour path takes primary and secondary from it: the match slot colours of the bots keep the palette's other 11 hues, the
  slider skips the nearest 8 hues of the chosen bots), **TAG** 1 to 4 characters A to Z / 0 to 9 (a hyphen is allowed in the 2nd or 3rd place only), or a blank after the first (the blank ends the callsign there; it is never stored as a space; D-pad up/down changes a cell, right moves; the in-game chat and the carnage report show it instead of CHIEF), **GENDER** MALE / FEMALE (voice and lines only; the
  body is the Spartan body for both), **INTERESTS** pick up to 3 of 16 (a bit mask: VEHICLES, SNIPING, SHOTGUNS, ROCKETS, RUNNING, TURRETS, MUSIC, COOKING, MECHANICS, SEA, STARS, BOOKS, BOARD GAMES, DOGS, OLD WAR STORIES, QUIET; each bot has 3 to 4).
- **Backstory, five one-byte choices** (from the story bible): HOMETOWN, CIVILIAN JOB, SERVICE BEFORE, WHY I JOINED, DEFINING LOSS (6 short options each, no named canon colony; Reach appears only as a survivor). They feed the bots' chat tokens
  `{HOME}` `{JOB}` `{LOSS}` and the interests picklist; 5 bytes in HALOPOST.
- Never the Master Chief: nothing in the profile selects a Chief model or his name. **The existing bot lines call the player "Chief"** (about every second line of the 1002; `firefight_bots.h`): in OUTPOST they must say the TAG. O4 adds one display-time
  substitution (whole word "Chief" / "CHIEF" -> the TAG, "boss" kept) in `firefight_chat.h`, so FIREFIGHT outside OUTPOST is unchanged, and a host test counts the lines so none slips through.
- Voice: section 2. Female profile = no vocalizations, male = a marine bank chosen by the TAG's checksum (stable). The checksum covers the callsign's characters up to the blank, so a 3 character save keeps its bank and head.
- Stored in HALOPOST (TAG: bytes 0..2 + byte 15, the last byte of the 16 B profile, 0 where the callsign ends; 1 B colour + 2 B interests + 5 B backstory + flags). The player's name is the TAG only (no keyboard needed, no long text to translate).

### 3.4 Missions, story and unlocks (feature 5)

**SUPERSEDED where it conflicts (2026-10-26).** The arena table, the unlock table and the briefings below are the old model of 8 arenas x 3 sides, kept for history. The game runs the chain of 27 contracts: see [docs/archive/outpost/OUTPOST_MISSIONS.md](OUTPOST_MISSIONS.md) section 2 and [docs/archive/outpost/OUTPOST_STORY_M4.md](OUTPOST_STORY_M4.md) section 2 for the place of each contract and who joins where; CHIEF (SIM) comes with contract 27, THE LAST RUN, not with TERMINUS. The flat rooms (SALT PAN, KESTREL YARD, VARGA RING, LOW CAIRN, DEAD LIGHT) are no longer contract places; PURGATORY and TERMINUS stay as FIREFIGHT arenas.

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

**Sides**: FLOOD (host c40, d40 or ffmaw), COVENANT (c40, d40, b30, ffmaw), and **FORERUNNER** (the sentinels; their models exist on d40, c20, c40 only; needs a roster in `ff_roster_*`, flying actors, their beam; see risks). **All three sides must work before OUTPOST ships** (her answer): O10 is early in the order and gates the release; during development the hidden OUTPOST row can offer two.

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
| TERMINUS: any | the reward entry `CHIEF (SIM)`: a **WAR GAMES-style combat simulation built from recorded engagements of the missing Chief** (83's option A: the platform's crew-training simulator core, brought back online by the survey AI once TERMINUS, the site's last hold, is cleared; War Games and recorded-scan environments are canon, the simulation of him is the story's labelled liberty), roster id 21, not recruitable by any other route (details in the local notes) |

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

**SUPPLY TERMINAL** (2026-10-27; built, `src/ff_terminal.h`): SUPPLY is also spent inside a run. Every FIREFIGHT run and contract starts with the pistol, the assault rifle and 2 frag grenades (ARMOURY: level 1 a frag grenade more, levels 2 and 3 the second weapon pick); no weapon lies on the ring any more. A terminal at the ring's centre (the a10 cryo bay computer bank, `levels\a10\devices\h computer bank`, copied into every host map by `tools/assets/ff_terminal_model.py`, 80 % opaque, never solid) sells weapons (5 to 60) and the run's own vehicle types (Warthog 40, Ghost 50) from the BALANCE: the saved SUPPLY plus the run's crates. On foot within 1 wu, at any time; between waves it pauses the game and a marker shows over it, during a wave it does not pause. Purchases last for the run.

Cap: SUPPLY is stored as u32 (cap 99,999 shown). Recommendation: **MEDIUM without staffing** at first (4 days), the staffing hook added later only if maintainers wants a longer game.

### 3.7 Earned armour (nobody starts as a Spartan in armour)

**Canon label (printed in docs/GAME_GUIDE.md, OUTPOST):** MARK V and MARK VI are the Chief's armour looks, shown on the volunteers here as a labelled liberty. (The earlier note named GEN2 armour for the SPARTAN volunteers; that was not verified against a source, so the label does not claim it.)

| tier | name | body (third person, LOW near tier, section 3.8) | bonuses (revision 3: small and capped) | UNLOCKED BY |
|---|---|---|---|---|
| 0 | VOLUNTEER | a hand-cut LOW marine body (male or female, section 3.8) | none | the start |
| 1 | MARK V | the hand-cut female Spartan body for a female player, the Halo CE cyborg (the Chief's body) for a male player; the player's colour | shield recharge delay -5 %, movement +2 % | C05 (THE RUBBLE) first cleared |
| 2 | MARK VI | the second armour model (a build-time import from her own disc through the alt-body path; details only in the local notes; the female player's one is a hand cut, section 3.8) | shield recharge delay -10 %, movement +3 %, melee damage +5 % (these replace tier 1's, they do not add) | C15 (THE SWAMP, the first contract of disc 2) first cleared |

Two upgrades are enough: a third tier would need another model; a cheap "trim" (visor tint, shoulder colour from the palette's secondary) adds no cost but little meaning. **Recommend 3 steps (volunteer, Mark V, Mark VI), no trims.**

- **Capped bonuses, pinned by a host test.** The rule: **no stat may gain more than +10 % over its base value from all OUTPOST sources together** (armour + base facilities + the player's own affinity perks; the bots' affinity perks count the same way for each bot). Stats that can move: shield recharge delay, movement speed,
  melee damage, revive time, accuracy. One table (`outpost_caps.h`: stat, base, the sources and their amounts, the clamp) and a host test (`tests/outpost_caps_test.c`) that sums every source at its maximum and fails if any stat is over 10 %; a second test pins today's FIREFIGHT numbers when OUTPOST is off (nothing changes outside OUTPOST).
  **Labelled departure:** OpenCE's shield, speed and melee are tag values; OUTPOST scales them by these small factors in OUTPOST runs only. Balance risk: TERMINUS wave 10 MAYHEM is the hardest fight in the port; the bonuses are small, still tune them after a boot (the caps stay).
- **Currency: one, SUPPLY.** A run earns SUPPLY (score / 100, +10 for a wave 10 clear, +2 per medal, +25 the first time a contract is cleared; tuned from real HALOFIRE scores). Two counters in HALOPOST: **BALANCE** (spent on the base) and **EARNED** (a lifetime total that never goes down).
  **Armour is unlocked by STORY PROGRESS, never bought** (2026-10-27: MARK V at C05, MARK VI at C15), so it cannot compete with the base for the same points. The tier is derived from the MISSIONS chain mask (`outpost_armour.h oa_tier_for`): MARK VI if C15 is cleared, else MARK V if C05 is, else VOLUNTEER, so it cannot get out of sync. EARNED keeps counting for the SUPPLY display and the base, but gates nothing. Free-play FIREFIGHT with an OUTPOST profile wears the same tier; it never clears a contract, so it never raises it.
- **Colour, TAG, gender** apply to every tier; nothing shows the Chief's olive or identity. First-person arms stay the CE arms tinted by the colour slider at every tier (a marine arm model does not exist: a known cosmetic gap at tier 0).
- **Presentation**: an ARMOUR UP page after the debrief of the contract clear that raises the tier (the first clear of C05 or C15): flat quads and text (the old and new name, the SERVICE bar (the chain contracts cleared toward the next tier's contract), the colour chip, the bonuses gained), A to continue. The new body is seen in the next mission's third person view; the roster YOU card shows the tier name and its bonuses.
- **Interaction with the play-as-another-Chief setting** (SETTINGS > MASTER CHIEF, 9c): it swaps the player's own Chief body in the CAMPAIGN. Inside OUTPOST it is **ignored**: the body is chosen by the tier alone, so the OUTPOST player is never the Chief; the setting is neither read nor changed.
- **Save**: tier u8 + EARNED u32, 5 bytes. The tier byte is written as the chain's tier and is read back as a floor: an older save whose stored tier came from the old EARNED rule (150 / 900) keeps it (never demoted); otherwise the chain decides. A missing import (no Halo 2 disc) caps the shown tier at Mark V (its bonuses stay); EARNED keeps counting.

### 3.8 Bodies and model tiers (LOW near tier only; hand-cut bodies by 9c; no limit on marine bots)

**Rule (unchanged):** bots (every roster member) and the player's body use the **lowest NEAR tier** of their model, whatever OBJECT DETAIL says; **never the far / super-far LOD** (the Halo 1 marine's far model has broken arms up close); a far LOD of a bot body is not used at all.

**Revision 3: instead of capping the marine bots, the marine and female bodies are HAND CUTS by 9c** (LOW, reviewed on hardware by eye in the open Blender session, one body at a time, the sealed-cut rules of the Chief cuts), with a **triangle budget per body**. What exists today, for comparison
(b30 / a30 `models.json`, README, the H2 model read with `h2map.render_model`):

| body | what exists today (LOW near) | proposed hand-cut budget |
|---|---|---|
| Spartan, male, Mark V (the CE cyborg) | **653** (far 313 not used) | **653**, stays (already low) |
| Spartan, **female**, Mark V (new) | none | **644 (approved mesh)**; feminine proportions, a Halo 4-style chest plate; a 19-node CE rig or the 33 H2 body bones, below |
| Spartan, Mark VI (second armour model) | **819** (existing lowest play tier) | stays; the **female** Mark VI is a hand cut **<= 900** (one more cut; Question F) |
| marine, **male** | `marine_armored` **2,444** (the port's lowest; `marine` 3,764) | **558 (approved low mesh)**, the ODST-style helmet kept |
| marine, **female** | the H2 `marine_female`: LOW near level 1,143 + helmet 100 + packs about 100, **about 1,350** (high 1,774; slots 1 to 3 share a 564 set that is the far set, not used) | **846 (the approved cut, her "yes 846 is good")**, all three heads about that; the first cuts were 1,347 / 1,399 / 1,443 |

**Cost of 3 bots + the player (triangles per frame at LOW), with the APPROVED meshes (rev 5: the budgets follow the meshes 9c cut and maintainers approved, not the plan numbers):** male Spartan 653, female Spartan 644, male marine 558, female marine **846** (the final cut; the first one was up to 1,450). **Worst case 4 x 846 = 3,384** (a squad of four female marines; the Chief's low body is 653, so the heaviest single body is the female marine), the all-Spartan case about 2,600, a typical mix about 2,600 to 3,200; today's worst (3 male marine_armored + Chief) is 7,985. The host test `tests/outpost_bodies_test.py` pins each body at its approved count and the worst sum at 3,384. The female Mark VI (<= 900) stays a class in the plan for a later piece. For scale: the same frame draws up to 16 enemies at a few hundred triangles each.
(9c adjusts the cuts to what the by-eye review accepts; the host test pins the sum of the four LOW bodies, `tests/outpost_bodies_test.py`). For scale: the same frame draws up to 16 enemies at a few hundred triangles each.

**The female Spartan body and the skeleton question (her "retarget to the Halo 2 female skeleton if the bones match").** Checked by name (`h2map.render_model`): the Halo 2 female marine's skeleton has **53 nodes** (`pelvis`, `l_thigh`, `spine`, `spine1`, `neck`, `head`, clavicles, upper arms, forearms, hands, 6 finger bones a hand, and
**20 more**: `physics_control`, eyes, `jaw`, the `f_*` face bones). Its **33 body and hand bones carry exactly the names and order of the 33 node skeleton the existing Halo 2 alt-body import already retargets onto the Halo 1 rig** (CE / H2 name aliases only; details in the local notes). So **yes, the bones match**: a female Spartan hand-cut skinned to
the 33 body bones goes through the same retarget; the 20 face / physics bones are dropped (the Spartan has a visor, the marines' faces are mesh only). The port has **no Halo 2 animation graph**, so the animation stays the Chief's (the 19-node rig) in every case: the H2 skeleton is a modelling target (proportions, weights), not an animation source.
**Recommend:** 9c models on the H2 skeleton (it has the hips and shoulders a feminine body needs) and the build retargets to the Chief rig. First step of O2b: a name-by-name bone table (H2 33 -> CE 19) checked by a host test.

**Costs on the hosts (estimate, O0 measures):** a hand-cut body is a few hundred to about 1,100 triangles: **30 to 60 KB each** plus a map (128 or 256 px, VQ, 15 to 45 KB), so the four LOW bodies about **0.2 to 0.4 MB of disc per host**, and in a run at most four resident bodies (the Chief's is already there) = a few hundred KB of main RAM and VRAM.
The main companions' fixed looks, the seed rule and the walk-in recruits are section 8. A body missing from a host leaves that roster member in a Spartan body (a note on the card), never an error. The marines do not need their own animations: their meshes are bound to the Chief rig (the alt-body method), so no marine animation graph is added to d40 or `ffmaw`.

### 3.9 The grunt body of a refused callsign (Halo: DCE DEPARTURE, not OpenCE)

**Departure statement.** OpenCE has no Firefight, no OUTPOST, no player callsign and no player grunt: this has no OpenCE counterpart. The only OpenCE facts used are the grunt's own tag data (its `characters\grunt\grunt` model, nodes and geometry as stored in the Halo 1 map) and that a model is drawn at scale 1 in its own coordinates, so "real size" below means that tag's own height.

**The rule (2026-10-28, final).** When the player's callsign is refused (`oc_class(tag) >= OC_BANNED` in `src/outpost_callsigns.h`: a banned word inside it, or a reserved name as a whole, **LOSR itself included**, since it is reserved; hyphens dropped and case ignored, so `F-AG` and `anal` count), the player's third person body is a **Covenant grunt** instead of the tier's body: whatever the tier, the gender, or the campaign MASTER CHIEF setting. It is a body override only. The decision lives in one pure function, `oa_body` (`src/outpost_armour.h`, `oa_body_t.grunt`), which reads the tag and never writes it: **the saved callsign is never rewritten** (a byte edited save gets the same grunt on every load, and re-saving keeps the bytes). Everything else about the player is unchanged: the callsign other characters hear is still the beauty label LOSR (`oc_label`), the armour bonuses, the collision capsule, the camera and the hit volume.
Nothing in it is a joke at anyone's expense: the marker is the pink grunt and the LOSR label, nothing more.

| piece | decision |
|---|---|
| mesh | the grunt's **super low (far) geometry only**, permutation `base00` (342 triangles, 440 vertices; no methane tank shell). It is the far mesh at every range because it is the row's only geometry: no change to the LOD code (`level.c` `draw_regions` takes `geom[lod]`, falling back to the other one) |
| rig | the cyborg's 19 node table and the Chief's graph, like every other body row (`tools/assets/outpost_bodies.py grunt()`): the grunt has 17 nodes with the cyborg's names, indices and parents (no hands), so its vertices only reference nodes 0..16 and `stretch_bend` skips a forearm whose child hand it lacks |
| colour | one fixed neon pink, `GRUNT_PINK_ARGB = 0xFFFF10F0` (`outpost_bodies.py`), baked into its three maps (`pink_bake`: the map's own light and dark kept between 60 and 100 percent of the pink, alpha untouched). No player swatch, no change colour copy (`oa_takes_colour` is 0). A change colour multiply cannot lighten and leaves the unmasked skin as it was, so the existing `apply_cc_copy` path is not used |
| row | gallery.pak row 8, catalog `0xFE08`, hidden, flags `4 | ROW_BODY`, three maps, 14 KB model + 70 KB maps (gallery.pak 4.40 MB with all rows; `outpost_bodies.py` prints the stats). `OB_GRUNT` is not in `ob_class_first`, so no seed and no squad slot can draw it; only `oa_body` |
| size | a **placement scale about the feet** (`placement_t.scale`, the field MAYHEM small units already use), `OB_GRUNT_SCALE_PM` = **756 per mille** (`ob_body_scale`). Measured by `outpost_bodies.py`: the grunt's own super low height divided by the height of the same mesh after the bend onto the Chief's bone lengths (uniform 1.4086 first). The sole is shifted to z = 0 at bake (0.018 tag units; every other body's sole is at -0.001) so the scale about `pos` keeps the feet on the ground. `level.c`: `outpost_pl_scale`, `player_drawn_scale()` (same condition as the model, so a body row that failed to load falls back to the Chief at scale 1), used at the three player body placements: on foot, seated in a vehicle, and the corpse. The fourth player placement (the hidden first person shadow stand-in) is not drawn and is untouched |
| what it is not | **not** stretched to the Chief's size or height; **not** given poses of its own |

**Proportion limits (known, not verified by eye).** The Chief's clips carry the Chief's bone lengths, so the grunt mesh is bent onto them (`stretch_bend`, as the marines and the female Spartan are): it has the grunt's silhouette at the grunt's height but **Chief-like proportions** (in tag units the grunt's calf is 0.094 against the cyborg's 0.172, its neck 0.184 against 0.086, its clavicle 0.184 against 0.064): the legs are stretched by about 1.45 times and the neck and shoulders compressed to about 0.37 times, then the whole is scaled by 0.756. The faithful alternative (retargeting each clip's translations per node) touches five pose call sites in the hot path and was not taken. It has no hands (its forearms end where the cyborg's wrists are), no poses or animations for vehicles or the like: whatever the Chief rig drives is enough, and nothing needs the missing nodes, so nothing can crash on them (the model has the cyborg's 19 node table). The user knows and accepts this ("shouldn't have cheated"); only the pose (arms, legs, spine) of a Chief clip is shown.

**Open, not verified here.** The look in game; the held weapon, which is drawn at the grunt's scale 0.756 (the muzzle origin and the tracer scale with it); the seated fit (the rider is scaled about the seat marker's origin); the far mesh seen at 2 to 3 world units behind the camera in third person (the maintainer's own earlier rule is that a far body breaks up close; she accepted the far mesh as the grunt's here, and enemy grunts already draw their super low at every range). The collision capsule, camera eye and hit volume stay Chief sized, so the grunt (0.756 of the Chief's height) is smaller than its hitbox.

**Tests.** `tests/outpost_armour_test.c` (LOSR, ANAL, NCST, FAGG, FAG, NIGR, RAPE, PEDO, SPIC, REEF, KILN, HASP, F-AG, lower case, both genders, tiers 0 1 2 and a garbage tier, a clean control set that never gets the grunt, the tag bytes unchanged, an unterminated `char[4]`, and `oc_label` agreeing with the body rule over 676 tags), `tests/outpost_bodies_test.c`, `tests/outpost_grunt_test.c` (a byte edited save: the tag survives `ops_unpack` and a second `ops_pack`), `tests/test_outpost_bodies.py` (header and tool agree, pink, hand-less skeleton, the built row), `tests/test_outpost_player_body.py` (the scale at all three placements). **Cost:** the player's grunt row adds 3 texture entries (the budget limit is 64) and the 342 triangles replace the player's tier body, so the per frame triangle budget of 3.8 does not grow. The README stays silent (it holds no feature detail), and no video setting changes.

## 4. Data files and formats

| file | where | contents | size |
|---|---|---|---|
| **HALOPOST** (VMU) | VMU file, "HPST" magic, version byte, crc32, `vmu_pkg` like HALOFIRE, `vmufs_write` overwrite, no card = RAM for the session | header 16 B; profile (tag 4: bytes 0..2 and byte 15, gender, colour, interests u16, flags, backstory 5 B, armoury pick, mission difficulty) 16 B; progress (24 bit contract mask + pad, best wave per arena 8 B, supply u32, medals u16, counters) 24 B; base (6 x 4 bit + pad) 4 B; roster 21 x 8 B = 168 B (`state` unlocked / recruited / slot, `affinity`, `runs` u16, `flags` u16, `last` u8 u8); global flags 8 B | **277 B payload** (profile 17 B with the five backstory bytes, progress 29 B with the tier and EARNED, the 8 walk-in slots 32 B, see 8.2); with the 128 B header 405 B = **1 block**; recommended **fixed 2 blocks (payload <= 896)** with the rest reserved, like HALOFIRE, so the format never has to grow (a version bump needs a migration). Separate from HALOCFG v38 and HALOFIRE; HALOSAV untouched. |
| `voices/` + `outpost_voice.bin` | disc, beside each host | the female (H2, imported) and male clips as AICA ADPCM, the action map | 4 voices about 140 to 240 KB of AICA RAM (11 kHz, 1 clip a slot; estimate) |
| `outpost_bodies.bin` + maps | `gallery.pak`-style rows beside each host | the hand-cut LOW bodies (male marine, female marine, female Spartan Mark V and VI) bound to the Chief rig, their maps | about 0.2 to 0.4 MB per host (estimate) |
| `tools/assets/outpost_names.json` | repo data, read by the body seed rule and the name picker | 65 recruit names, 50 male / 15 female lists (8.3) | 7 KB source, about 1.4 KB as a C table |
| `outpost_caps.h` | code | the stat caps and their sources (3.7) | 1 KB |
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
| O2b | bodies (**asset piece, 9c models**) | the hand cuts: male marine (3 heads), female marine (3 heads: laura, lorraine, michelle), female Spartan Mark V (and female Mark VI), the male Spartan stays the Chief's low body: 9c in the open Blender session, her review by eye; 9c's `src/outpost_bodies.h` holds the seed rule (8.1); my part: the bone table, the retarget to the Chief rig, `outpost_names.json` and its host test, host files for d40 / `ffmaw`, the fallback Spartan body, the triangle test | 5 code + 9c's modelling (about 2 to 3 days a body, **9c's estimate to ask**) | `tools/assets` (alt-body tooling), `build_map.py`, level.c bot bodies |
| O3 | bot skills | skill / weapon / driving numbers into the AI | 4 | `firefight_allies.h`, `_allies_drive.h`, level.c |
| O6 | missions + story | 6 new arena rows, contracts, the clear event, the unlock graph, briefings and debriefs (2554 text) | 5 | `firefight.h` (`ff_arenas[]`), level.c, `menu.c`, `outpost_missions.h` |
| **First playable (internal, hidden row)** | O0, O1, O2 (REEF + 2 more), O3, O6 with 3 arenas on FLOOD and COVENANT, Spartan bodies only | | **about 20 days** | |
| O10b | Forerunner side, finished | the full sentinel roster, scaling per wave, MAYHEM on TERMINUS, balance | 3 | as O10a |
| O4 | your Spartan | profile screen, TAG into chat and carnage report (the "Chief" substitution), backstory bytes, colour path | 4 | `menu.c`, `firefight_chat.h`, `firefight_report.h`, level.c |
| O12 | earned armour | the three tiers (story progress: C05, C15), the capped bonuses (`outpost_caps.h` + its host test), the armour-up page, the body swap in third person, the campaign setting ignored | 5 | `outpost_save.h`, level.c (player body), `menu.c` |
| O5a | voice census 3 | decode 3 clips of each of the 8 H2 banks (format, rate, size), by-ear gender check, the 11 kHz / 1 clip a slot size | 2 | scratch tools |
| | (O5a / b / c status, 2026-10-25) | **coded and host tested, not booted, not heard:** `tools/assets/h2snd.py` (census, export), build step `outpost-voices` before `sfx` on c40 / d40 / b30, `src/outpost_voice.{h,c}`, the `level.c` hooks (docs/archive/audio/AUDIO.md "OUTPOST voices"). Open: the cast (`ov_set_cast`) is set by d2's roster / profile code; the by-ear gender check is hers. | | |
| O5b | voice import | `h2snd.py`, the ADPCM conversion at 11 kHz (b30) and 8 kHz (d40 / `ffmaw`: the `sfx_quality.json` class-rate step), 8 banks, a full and a trimmed block per voice, host files, the build step | 5 | `tools/assets`, `build_map.py`, `aivox.py` pattern |
| O5c | voice gate | `outpost_voice.h` (the action map, the gender rule), the AICA preload AFTER the vehicle sound with the budget guard (section 2.3 rule: the voices give way, never the engine loop), silent when a bank is missing | 2 | `aivox.c` (a FIREFIGHT consumer), level.c |
| O7 | affinity | gains, tiers, benefits, the romance switch | 3 | `firefight_allies.h`, `firefight_report.h`, `outpost_save.h` |
| O8 | chat mode + lines | slot parser, picker, TALK page, memory flags, relationship table, the lines (writing 3 to 5 days on top) | 6 + 4 | `firefight_chat.h`, `_chat_data.h`, `firefight_bots.h`, `menu.c` |
| O9 | base (medium, no staffing) | BASE page, SUPPLY, six facilities | 4 | `outpost_base.h`, `firefight.h` loadout, `firefight_revive.h`, vehicle terminals |
| O11 | the reward | the TERMINUS clear grants roster id 21 (the simulation; local notes) | 1 | `outpost_roster.bin`, `outpost_save.h` |
| O13 | release | README OUTPOST paragraph with numbers, the switch on, the FIREFIGHT row renamed OUTPOST, tests | 2 | `README.md`, `menu.c`, `docs/archive/ui/MENU_LAYOUT.md` |
| | **total** | about **67 days of code** (46 in revision 1) **plus 9c's hand cuts** (4 bodies, her review) that run in parallel from O2b; the first playable does not wait for them | | |

The first playable (about 20 days) uses Spartan bodies only, so it does not wait for 9c's cuts; the marine and female bodies, the Mark V female body and the voices arrive with O2b / O12 / O5.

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
10. **Hand cuts are someone else's time** (9c): four bodies reviewed by eye; if one is late the roster uses the Spartan body for it. No count cap on marines now, so the triangle budget per body (the approved meshes: 558 to 846) is the safety.
11. **Capped bonuses touch balance**: the 10 % cap per stat is pinned by a host test; the values are placeholders until a boot.

## 7. Her decisions (revisions 1 to 3) and the remaining questions

**Decided on hardware (via the lead):** voices and bodies for women from her own Halo 2 disc; romance flavour ON by default (switch in YOU); all three enemy sides before OUTPOST ships; base MEDIUM, no staffing; start bot REEF; recruiting free; all 20 bots shown as locked
silhouettes with unlock hints; name OUTPOST; setting 2554, strict canon; earned armour; bots and the player at the LOW near tier only; **rev 3: A armour = small capped bonuses (<= 10 % per stat, host-tested); B no marine count cap, 9c hand-cuts LOW male and female marines and a female Spartan; D Halo 2 voices for everyone, 11 kHz is enough; the reward is the WAR GAMES simulation `CHIEF (SIM)`.**

**Rev 4 and 5 (via the lead): the main companions are DCE canon with a fixed look each (REEF female marine Lorraine blue and a marine sergeant seconded to the detachment, KILN male Spartan red, QUILL female Spartan white: the own words decided); the other recruits and the walk-ins get random names and bodies by a seed of the callsign, walk-ins 90 % male / 10 % female (section 8); the body budgets follow the approved meshes (3.8).**

**Remaining questions (each with my recommended default):**
- **G. (closed)** QUILL stays a Spartan with the female Spartan body; REEF becomes the marine sergeant (section 8). Open only for 83: the bible and story edits listed in the REEF note.
- **E. Female Spartan skeleton**: 9c models on the Halo 2 skeleton (its 33 body bones match the skeleton the existing alt-body import uses) and the build retargets to the Chief rig (recommended), or model directly on the Chief rig?
- **F. Female Mark VI**: a second hand cut (<= 900 triangles) of the second armour model for a female player (recommended), or the same Mark VI body for both genders (cheaper, the one shape)?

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

## 8. The 20 named bots, their bodies and the random recruits (revision 4)

**Three kinds of people.** (1) The **three main companions** REEF, KILN and QUILL are DCE canon (`firefight_bots.h`): each has a **different, fixed body** (8.1): **REEF a female marine (head Lorraine, blue), KILN a male Spartan (red), QUILL a female Spartan (white)** (her words on 10-24: "make QUILL a female Spartan"). (2) The **17 other named bots** keep their role (skill, weapon, drive, unlock, gender, kind) from the table below;
their body is drawn by the **stable seed rule** (8.1). (3) **Random recruits** met along the way beyond the 20 (8.2) have a random name and body from the same seed rule. The roster file holds 21 rows (20 + the reserved reward entry); recruits are generated, not rows.

Armour colours of Spartans come from the palette (REEF blue, KILN red, QUILL white are the main companions' and are never given to anyone else). Gender decides voice and lines only. `drive`: L = loves, N = if nobody, R = refuses. Unlock = the table in 3.4 (REEF at start). The unlock column below is the old arena model: superseded by docs/archive/outpost/OUTPOST_STORY_M4.md section 2 (the contract where each person joins), which the codex cards and the TALK lines now follow.

| # | callsign | kind | gender | body | skill | weapon | drive | style in one line | unlock |
|---|---|---|---|---|---|---|---|---|---|
| 1 | REEF | marine (a sergeant seconded to the Spartan detachment) | F | **female marine, head Lorraine, blue (fixed)** | ANCHOR | AR | L | holds a point, calls the flank, hums | start |
| 2 | KILN | Spartan | M | **male Spartan (the Chief's low body), red (fixed)** | GUNNER | shotgun | N | short bursts, takes orders literally, prefers the turret | LANDFALL / flood |
| 3 | QUILL | Spartan | F | **female Spartan, white (fixed)** | SCOUT | SMG-class | R | scribe, stays close, rides the gun | LOW CAIRN / flood |
| 4 | FLINT | Spartan | M | seeded (male Spartan) | SNIPER | sniper | R | patient, far, one shot one call-out | SALT PAN / flood |
| 5 | SALVE | Spartan | F | seeded (female Spartan) | MEDIC | pistol | N | heads for the downed first, calm | LOW CAIRN / forerunner |
| 6 | TORQUE | Spartan | M | seeded (male Spartan) | DRIVER | AR | L | best driver, a crash is "a bump" | KESTREL YARD / flood |
| 7 | SLOE | Spartan | F | seeded (female Spartan) | RUNNER | shotgun | N | flanks and melees, never stands still | SALT PAN / forerunner |
| 8 | HASP | Spartan | M | seeded (male Spartan) | SHOTGUN | shotgun | N | breaches close, cheerful, bad at waiting | VARGA RING / flood |
| 9 | LANTERN | Spartan | F | seeded (female Spartan) | SCOUT | AR | R | spots and marks, quiet, afraid of the dark and says so | DEAD LIGHT / flood |
| 10 | BRIGAND | Spartan | M | seeded (male Spartan) | DEMO | rocket | N | grenades first, laughs at his own plans | PURGATORY / flood |
| 11 | TALLOW | Spartan | F | seeded (female Spartan) | ENGINEER | AR | L | refills ammo, fixes the motor pool, talks to machines | LANDFALL / covenant |
| 12 | GANTRY | Spartan | M | seeded (male Spartan) | GUNNER | rocket | N | turret man, loud, loyal | PURGATORY / covenant |
| 13 | BISCUIT | marine | M | seeded (male marine) | MARKSMAN | pistol | N | the squad cook, brings snacks to every briefing | VARGA RING / forerunner |
| 14 | HOLLER | marine | M | seeded (male marine) | GUNNER | AR | N | turret and noise, shouts every call-out | KESTREL YARD / covenant |
| 15 | SPUD | marine | M | seeded (male marine) | DRIVER | AR | L | green driver, huge enthusiasm | LANDFALL / forerunner |
| 16 | MOTHBALL | marine | M | seeded (male marine) | SNIPER | sniper | R | old, slow, careful, keeps a pocket photo | SALT PAN / covenant |
| 17 | NAILS | marine (armoured) | M | seeded (male marine) | SHOTGUN | shotgun | N | ODST type, does not retreat | VARGA RING / covenant |
| 18 | PAPER | marine | M | seeded (male marine) | MEDIC | pistol | N | a medic who writes everything down | LOW CAIRN / covenant |
| 19 | JUNEBUG | marine | F | seeded (female marine) | RUNNER | SMG-class | N | small, fast, likes the flares | DEAD LIGHT / forerunner |
| 20 | CINDER | marine (armoured) | F | seeded (female marine) | DEMO | rocket | N | ODST type, grins before every launch | DEAD LIGHT / covenant |

Spartans 11 (5 F: QUILL, SALVE, SLOE, LANTERN, TALLOW; 6 M), marines 9 (3 F: REEF, JUNEBUG, CINDER; 6 M): 8 women, 12 men. The 19 unlocks are the rows of 3.4. **The main companions keep the stats the FIREFIGHT bots have today** (d2 allies): the kind decides the body and the codex text, not the numbers; the marine rule (speed -10 %, health 0.8) applies to the other marines and the walk-ins.

**Note on REEF (decided: her words win).** maintainers said QUILL is a female Spartan (10-24), so **QUILL stays a Spartan with the female Spartan body (white)**, KILN the male Spartan (red), and **REEF takes the female marine body (head Lorraine, blue via the marine's colour-change / tint copy)**.
A marine body on "Sergeant Ouko" fits her rank, but **the bible says maintainers have been a Spartan for a year, so she must change**: REEF is **a marine sergeant seconded to the Spartan detachment, not a Spartan** (the Spartan programme recruited adults from the other branches, so a marine NCO working beside them is plausible; no claim that the tester is a Spartan).
**What changes in the text (to hand to 83, who owns the bible and the story draft; I changed nothing outside this plan):**
- `src/firefight_bots.h` `ffb_people[0].backstory` (line 54 at HEAD): "then three in the fleet and one as a Spartan" -> "then four in the fleet, the last as a marine sergeant seconded to the Spartan detachment"; the rest of the backstory is unchanged (the yard closing, "recruited adult, not raised for this", the hummed sea songs, the Chief). Her rank line "Sergeant grade. Anchor" stays.
- The one chat line that says it: `ffb_say` `FFC_S_R_WHO` variant 3, "Reef. Yard rat. Spartan now." -> "Reef. Yard rat. Sergeant now." (the only REEF line with the word; the other 1,000 do not mention Spartan about her: checked with grep).
- `docs/archive/firefight/FIREFIGHT_BOTS.md` line 4 ("They are the new Spartans") -> "KILN and QUILL are new Spartans; REEF is a marine sergeant seconded to their detachment" and line 24 (the REEF paragraph, same clause as the backstory); the pin `tests/test_firefight_bots.py` checks names, ages and colours, not this wording, so it passes unchanged (to be run by 83).
- 83's story draft: liberty 3 and liberty 7 (the year 2554 was justified by "Reef has been a Spartan for a year"): the year stays, the reason becomes "the detachment is a year old"; "Reef is the anchor" (the Spartans' anchor) becomes "the marine anchor beside them"; her roster kind reads MAR.
- Codex card for REEF (`ffb_people[0].rank_role` etc.): unchanged. In OUTPOST the tester is the first teammate (83's bible): a marine sergeant welcoming a new Spartan volunteer, which reads better than a Spartan welcoming a Spartan.
**Marine tint for blue:** the female marine's body has no armour palette, so blue is a **tint copy of the marine's maps** (the change-colour mask path the marines already use); 9c needs BLUE on the Lorraine head's body (instead of white, the earlier swap) and a check that blue is cheap on it; if not, the nearest blue the tint allows.


### 8.1 Bodies and the stable seed (with 9c; the code is 9c's `src/outpost_bodies.h`)

The body classes follow **kind and gender** (a marine bot never wears Spartan armour, a Spartan never a marine's): five shapes, three of them with a choice of head.

| class | shape (the hand cuts, section 3.8) | heads | colour |
|---|---|---|---|
| Spartan, male | the Chief's low body (653) | none | palette |
| Spartan, female | the female Spartan (644 approved) | none | palette |
| marine, male | the male marine (558 approved low) | 3 male heads (9c picks from the CE marine faces) | the marine's uniform tint, variant by seed |
| marine, female | the female marine (846 approved; all three heads about that) | 3 female heads: laura, lorraine, michelle (the Halo 2 marine's own) | uniform tint variant |

**Seed rule (stable across runs):** `seed = crc32(callsign in upper ASCII)`. **Head** = `(seed >> 16) % heads` (marine classes). **Colour** = `palette[(seed >> 8) % N]` with the three main companions' colours (blue, red, white) removed from the palette, so no recruit ever shows a main companion's colour;
a seeded body therefore never reproduces a main companion's exact look (REEF female marine Lorraine blue, KILN male Spartan red, QUILL female Spartan white). **Two recruits in one match** that draw the same colour in the same class re-roll with `seed = crc32(seed bytes + 1)` until they differ, so a squad never has twins.
**Her first idea, "the body is drawn from the whole pool", is filtered by kind and gender** (otherwise a marine would come out as a Spartan and the voice, the stats and the story would disagree); inside the class the draw is as above. The **random part** is thus the head and the colour, plus, for recruits (8.2), the name, gender, kind and skill.
Same callsign = same body every run, because the seed is the name.

### 8.2 Random recruits beyond the 20 (walk-ins)

Each contract cleared for the first time can bring **one walk-in recruit** to the outpost.: **about 90 % male and 10 % female**. A stable pick `seed = crc32(contract id + the save's seed byte)`: **gender first** (`seed % 10 == 0` = female, else male), **then a name from that gender's own list** (below: 50 male, 15 female; `(seed >> 8) % list length`, a name already in the roster is skipped); kind (Spartan or marine) follows the name's list entry.
The body is drawn afterwards from `crc32(callsign)` (8.1), so the same recruit always looks the same. A walk-in is a **generic bot**: a name, a body (8.1), a kind and gender (from the list), a skill and weapon from the
six archetypes (RIFLEMAN, GUNNER, SNIPER, MEDIC, DRIVER, RUNNER by `seed % 6`), the archetype's chat lines with `{NAME}` filled in, affinity capped at TRUSTED (tier 2: no deep topics, no flirt), no unlock graph role. They fill the roster beyond the 20 up to **8 field recruit slots** (a kicked walk-in can be replaced); BARRACKS level sets how many are kept.
Cost: HALOPOST gains 8 x 4 bytes (name index u8, archetype u8, affinity u8, flags u8): payload 245 -> **277 B**, still one block with the 128 B header (405 B of 512; the fixed 2 block file stays the recommendation); no new disc data except the names (below) and no authored text beyond the archetype tables that O8 writes anyway.

### 8.3 The name list (data, owned here; 9c's seed rule reads it)

`tools/assets/outpost_names.json` (added by this patch, **data only**): **65 original callsigns, 50 male and 15 female lists** (the 90 / 10 rule), each with a full name, gender and kind (Spartan class or marine class), none of the 20 roster callsigns, no canon person, all A-Z, at most 8 letters (they fit the chat panel's 38 characters with the name in front):

| gender / kind | count | callsigns |
|---|---|---|
| male, Spartan | 22 | ASHLAR, BOLLARD, BOWLINE, CLEAT, COTTER, DOWEL, DRAYMAN, FERRULE, FLUME, GIMBAL, GROMMET, HALYARD, INGOT, JOIST, KEDGE, LATHE, MALLET, PINION, RIVET, STAVE, TRESTLE, WEDGE |
| male, marine | 28 | APPLES, BAGEL, BEANS, CABOOSE, CRUMPET, DONUT, DOZER, EGGS, FIGGY, FUDGE, GRITS, GUMBO, HAMMOCK, HASH, INKY, JUMBO, KIPPER, LEDGER, MUFFIN, NOODLE, OATS, PRETZEL, QUARTER, RADISH, SPROUT, TOAST, WAFFLES, ZIPPER |
| female, Spartan | 7 | BRACKEN, DAPPLE, GLEAN, HEATH, LARKSPUR, NETTLE, THISTLE |
| female, marine | 8 | BUTTONS, CLOVER, DUSTY, FIDDLE, GINGER, JUBILEE, MARBLE, POPPY |

The list sizes follow the 90 / 10 rule (50 : 15); inside a gender the kind is by the name's entry (male 22 Spartan : 28 marine, female 7 : 8). The full names are in the JSON (e.g. ASHLAR is Ewan Pryce, BRACKEN Imara Soto, BEANS Walt Kimura, BUTTONS Luz Armitage).
A host test (`tests/test_outpost_names.py`, in O2b) checks: 65 entries (50 male, 15 female), callsigns unique and A-Z, none equal to a roster callsign, full names unique, the four class counts, that over the 10 pick values exactly one gives female, and that the seed rule never returns a main companion's colour.

## 9. What the existing code keeps

83's chat parser and bot bible stay and grow, d2's allies and revive stay (the slot indirection is the only change), c5 / 77's FIREFIGHT page becomes OUTPOST > MISSIONS, the discography is untouched (OUTPOST screens play the title track like the other menus). README
and in-game text follow the AGENTS.md rule when a piece ships: the README "FIREFIGHT" section gains an OUTPOST paragraph with numbers a player can match to the menu; no menu video option changes, so the Video settings tables are not touched.

**OUTPOST menu music (her "use whatever music you need to", 2026-10-25; coded, host tested, not heard).** Only tracks the disc already carries, on the title music's one stream (`src/audio.c` `tracks[]`: TITLE THEME and the viewer's songs UNDER COVER OF NIGHT, PILLAR OF AUTUMN OPENING, THE MAW: LONG ENCOUNTER, ENDING): nothing is
composed, imported or invented, no new disc file, no new RAM. `src/outpost_music.h` is one table, a row per OUTPOST page: the hub, MISSIONS, CONTRACT, DEBRIEF and BASE keep the title theme (the game's own voice, and the briefing is read over it); the people pages (ROSTER, CARD, PROFILE, TALK, CODEX) play UNDER COVER OF NIGHT; ARMOUR UP plays PILLAR OF AUTUMN OPENING;
the CHIEF (SIM) reward plays ENDING; outside OUTPOST the title theme. d2's menu code calls `audio_music_select(outpost_music_track(page))` where the page changes (`OM_NONE` when it leaves OUTPOST); the same track on the next page is not restarted, a real switch is a short CD read at menu level (no stop, no restart of the stream, like the viewer's cycle),
and a track the disc lacks (or the hidden HALO 2 THEME) falls back to the title theme (`music_track_pick`). The discography player keeps the stream when it is open (the select returns -1). Retune a page by changing one row; `tests/test_outpost_music.py` pins the table against the track list. The arena songs inside a run are the discography, untouched.

## 10. O0, the read-only measurements (2026-10-25; static, from the repo and `assets_build`; nothing was booted)

**How a FIREFIGHT run loads sound** (`level_firefight` -> `level_view("ff", ...)`, `sfx_init`, `sfx_enter_area("ff")`, `dialogue_init(NULL)` for the arena songs): the sfx index is loaded, the area name `ff` matches **no area** of any host's index, so **no area-bound block loads**
(footsteps, ambience, vehicle loops and the campaign's unit vocals are all area blocks); the run holds the explicit preloads only (every weapon's fire / empty / reload sounds, the projectile and grenade sounds, the HUD sounds) plus the dialogue streams' 64 KB reserve.
A play block built with `bsps: None` (area mask ALL) counts as "in the area" (`sfx_block_in_area`), so **the OUTPOST voice blocks must be `bsps: None` and preloaded explicitly by the FIREFIGHT path** (they are not picked up the way the footsteps block is in the campaign).

**Budget** (`sfx_budget_bytes`): pool 1,856 KB - dialogue reserve 64 KB - margin 64 KB = **1,728 KB = 1,769,472 B** on every host.

**What the run keeps resident, upper bound** (sum of every port-encoded permutation of every weapon-class tag in the host's `sfx_index.bin`, matched by sound name; the real set is smaller: the port loads only the weapons, projectiles and grenades FIREFIGHT uses and caps permutations):

| host | weapon-class tags | all their permutations | free of the 1,769,472 B budget, worst case |
|---|---|---|---|
| b30 | 68 | 1,406,071 B | **at least 363,401 B** |
| d40 (and `ffmaw`, a copy of its sfx) | 78 | 1,515,953 B | **at least 253,519 B** |

So even in the worst case the four voices (140 to 240 KB, section 2.3) fit on b30, and fit on d40 / `ffmaw` only barely (253 KB free against up to 240 KB): **the real resident number is the VERBOSE audio row of one boot (`audio=sfx_resident_bytes()+dialogue_aica_reserved_bytes()`, level.c) on each host; I cannot read it without running.** Until then the plan keeps the 1 clip per slot,
the shortest-clip lean plan, and an optional 8 kHz pass for d40 / `ffmaw`. (Other numbers measured: all port clips of b30 10.7 MB / d40 14.0 MB, mostly footsteps and impulses that FIREFIGHT does not load.)

**Update (FFVEH4, 9c, 2026-10-25):** FIREFIGHT loads no voices yet on d40 and the Warthog's loop (10,584 B) is now resident: the headroom is about 243 KB (the 253,519 B worst case minus the loop). The voice rule that follows from it is in section 2.3 (8 kHz on d40 / `ffmaw`, voices after the vehicle sound, the drop order and the load-time guard).

**Correction (9c FFVSND, 2026-10-25, her 2nd playtest, build 513: the Warthog drove silent):** the "at least 253,519 B free" above was an estimate, and it was wrong. A host replay of the run's real preload list
(level_view's `if (sfx_up)` block, the real `sfx.c` with the AICA faked, each host's own `weapons.bin` / `sfx_index.bin` / `map.bin`, 64 KB stream reserve) gives these numbers. Every permutation of every tag is loaded. The material responses are 667,873 B of it on c40 and d40.

| host | player weapons | AI variants, projectiles, charge, vehicle weapons, responses, grenades | melee hits | HUD sounds | free before the vehicle sound |
|---|---|---|---|---|---|
| c40 (and `ffc40`) | 721,593 B | 1,014,638 B | 32,051 B of 147,417 (cut off) | 0 of about 69 KB (cut off) | 1,190 B |
| d40 (and `ffmaw`) | 535,114 B | 1,014,638 B | 147,417 B | 69,429 B | 2,874 B |
| b30 | 485,526 B | 961,678 B | 147,417 B | 121,164 B | 39,919 B (+ `wpncharge` 13,768 B) |

- The footsteps block (all areas: c40 342,487 B, d40 355,063 B, b30 222,614 B) never fits in a FIREFIGHT run. The level prints "footsteps: the sound block does not fit".
- The vehicle loops (Warthog 10,584 B, Ghost 14,568 B) came last, so they had no room on c40 and d40.
- The fix: in FIREFIGHT the loops now load **first**, before every other preload. The engine loop is gameplay and never gives way. Their impulse one-shots load after the weapons, best effort.
- On c40 the about 24 KB the loops take now come out of the tail: the melee hit sounds, which were already cut off.
- On d40 the tail loses about 7.7 KB of the HUD sounds.
- The voices (section 2.3) have **no** AICA room on any FIREFIGHT host until the run's sound set is trimmed: for example permutations of the large response tags, or an 8 kHz pass. That is 53's call.

**Marine model costs** (`assets_build/b30/models.json`; a30 has the same): `marine_armored` **185,344 B**, 2,444 triangles at its lowest kept tier (balanced 2,986, fidelity 3,354), 20 nodes, **26 bitmaps** (helmet, arms, legs, torso and their multipurpose maps, nine faces, hats; the texture bytes
are not measured here: they sit in the host's `bitmaps.pak`); `marine` (unarmoured, a30) 144,912 B, 3,764 triangles. Neither is on d40 or `ffmaw`. The Chief (`cyborg`) is 246,234 B with tiers 653 / 1,134 / 1,605 / 1,767 and is on every host. These are the numbers the hand cuts (section 3.8) replace: a hand-cut body of at most 1,100 triangles is
about 30 to 60 KB of mesh, so the four LOW bodies are well under the 185 KB of one `marine_armored`.

## Sources (design references; the Dreamcast design is original)

- [Peace Walker, Wikipedia](https://en.wikipedia.org/wiki/Metal_Gear_Solid:_Peace_Walker); [Peace Walker: Mother Base, StrategyWiki](https://strategywiki.org/wiki/Metal_Gear_Solid:_Peace_Walker/Mother_Base); [Giant Bomb](https://www.giantbomb.com/games/3030-26817/): Fulton recovery, soldiers with skills, departments, base growth between missions. These are wiki-level sources; I did not confirm Outer-Ops-specific details.
- [Halopedia, Spartan Ops](https://www.halopedia.org/Spartan_Ops); [GamesBeat, "50 missions spanning 12 hours"](https://gamesbeat.com/halo-4-spartan-ops-content-detailed/): episodes of five short missions, solo or up to four players, set after the campaign.
- [Halopedia, Firefight (Halo 3: ODST)](https://www.halopedia.org/Firefight_(Halo_3:_ODST)): waves, rounds and sets; sources disagree on skull and life details, which this plan does not copy.
