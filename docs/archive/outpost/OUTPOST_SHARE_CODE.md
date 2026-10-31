# OUTPOST share code (FRIEND ID): send your Spartan to a friend as a recruitable bot (plan; M1 and M2 coded, M3 not)

**Halo: DCE DEPARTURE, port-only extra, not OpenCE.** OpenCE has no Firefight, no roster, no recruits and no sharing, so there is nothing in OpenCE to trace and no OpenCE behaviour is changed. No Halo 2 address is used (the voice banks are the ones OUTPOST already uses, `docs/archive/outpost/OUTPOST.md` section 2). This plan sits on top of the OUTPOST pieces already in the tree (read at 72b3a8e, rechecked at 661f45a): `src/outpost_save.h` (HALOPOST), `src/outpost_profile.h`, `src/outpost_persona.h`, `src/outpost_bodies.h`, `src/outpost_names.h`, `src/outpost_affinity.h`, `src/outpost_team.h`.

## Status (2026-10-28)

What is in the tree (host tests use gcc, `-Wall -Wextra -Werror`; **not booted**, no image built; target validation of this format remains pending):

| milestone | what | state |
|---|---|---|
| M1a | `src/outpost_share.h`: the codec (alphabet, bits, CRC-12, TAG map, role, name, BIO) and the importer wrapper `opsh_import` | done |
| M1b | `src/outpost_save.h`: the 8 import slots at body 272..399, ids 21..28, sanitize, `ops_import_*`, the walk-in clamp fixed to 69 | done |
| M1c | PROFILE page: the FRIEND ID row directly under TAG, shown only after the profile is made (no row, no hint, no card text while creating); read only; `-` for a refused callsign | done |
| M2a | IMPORT page (`PAGE_OP_IMPORT`): the pad grid of the 64 symbols, the eighth symbol decodes at once, one refusal line, the confirm card, the full-squad send-home questions | done |
| M2b | ROSTER lists the imported friends (a row each, with the icon) and an IMPORT row; `src/outpost_import_icon.h` (11 quads) before each imported name on the list and the cards | done |
| M3a | seating an imported friend and the field path: ROSTER A seats it, `ot_apply` (eight name buffers, talk 2, swatch colour), the PLAYERS note, `level.c` (chat line, skill row, drive preference, kind), `main.c` voice, `firefight_chat.h` names | coded, host tested, `level.c` / `main.c` / `menu.c` / `menu_draw.c` compiled for SH-4 as objects; **not booted** |
| M3b | the body: a seeded marine (VOLUNTEER) or the Spartan in the friend's swatch (MARK V and MARK VI, MARK VI drawn as MARK V), no twin re-roll, the copy row through the VRAM guard | coded, host tested, SH-4 object compile; **not booted** (the look and the VRAM are unseen) |
| M3c (safe part) | a separate 8 entry per run trust tracker for imports and `oaf_commit` with `walkin = 1` (the TRUSTED cap, 69); no romance, no flirt | coded and host tested; **deferred**: CODEX PLAYER-MADE, the TALK page for a friend, the HUD icon before a friend's name, a friend's memory flags (one BIO line for BACKSTORY, FAMILY, WHY JOIN, FEARS) |

Decisions taken for the build (the user approved implementing the Friend ID; where this plan offered options, the recommended one was taken):
* The Friend ID is the share code of 2.1 and 2.2 (8 case-sensitive base64 symbols, 48 bits, CRC-12), **derived live from the profile**, nothing is stored. It changes when the callsign or the armour tier changes (the card says so).
* A **banned or reserved TAG** (`oc_allowed` in `src/outpost_callsigns.h`, hyphens dropped) is refused on import (`OPSH_E_BANNED`, a distinct enum for tests) with the **same player text as `CODE NOT RECOGNISED`**, so the page is not an oracle for the word list. The encoder makes no code for such a TAG (the row shows `-`). This replaces her Q3 line "no banned tags" below: it is superseded by the callsign rules that already refuse those names for a profile.
* The codec accepts an interest popcount of **0 to 3** (a created profile may have none: role RIFLEMAN, BIO line `LIKES NOTHING IN PARTICULAR.`).
* Imports do **not** count against the BARRACKS recruit cap (they have their own 8 slots).
* A tier 0 (VOLUNTEER) import is a seeded marine of its gender; a male MARK VI import is drawn as MARK V on the field (a Dreamcast resource departure: one alternate player model), its BIO still says MARK VI. (Both belong to M3.)
* No keyboard entry: `menu_update` has no character input. The pad grid only; the normaliser (`opsh_normalise`) exists and is tested. START is not a menu input: the eighth symbol decodes by itself, B deletes (B on an empty entry leaves), R clears.
* Walk-ins have **no runtime**; nothing here claims walk-in work. Imports use ids 21..28 (`OPS_ID_IMPORT0`), 29..36 stay reserved for walk-ins (`OPS_ID_WALKIN0`), `OPS_IDS` is 37.
* Math: no vector or matrix math anywhere in this feature, so no SH4ZAM function applies.

Her words (2026-10-25, via the lead): each player makes their own OUTPOST character on the VMU (a separate save already). A player can **share** that character as a **code** that others type in to **import**, to recruit the bot and build **affinity**. A player-made bot reads differently from the built-in recruits: the player's TAG plus a suffix.

## Her answers (asked 2026-10-25)

| question | answer | consequence |
|---|---|---|
| How the bot's name looks | **`XK7Q-B`**: the sharer's TAG (one to four characters), a dash, `B` (B = bot) | the display name is built from the TAG, never stored as text |
| How many imported bots the importer keeps | **8** | 8 import slots in HALOPOST, apart from the 8 walk-in slots |
| Affinity of an imported bot | **starts neutral** (0, STRANGER) | the code carries no relationship; affinity is the importer's own |
| Sharing | **code only, never expires**; VMU-to-VMU copy is not in this plan | the same code always gives the same bot; no clock needed |
| Q1 romance | **"No romance with player bots."** | an imported bot never gets the flirt topic or a romance line, whatever its tier or the ROMANCE FLAVOUR switch; every other topic stays (3.1) |
| Q2 same TAG | **"Give players with the same tag 0-Z and increment, starting with nothing. 1st copy gets 0. Tenth same TAG gets 9, etc."** | the first import of a TAG has no counter (`XK7Q-B`); the next different codes with that TAG get `XK7Q-B0`, `XK7Q-B1` .. `XK7Q-B9`, `XK7Q-BA` .. `XK7Q-BZ` (3.5) |
| Q3 banned TAGs | **"No banned tags at all. Let players do whatever."** (2026-10-25) | **superseded (2026-10-28)**: a TAG the callsign rules refuse (a banned word inside, or a reserved whole callsign, hyphens dropped: `oc_allowed`) makes no code and is refused on import, with the text of an unknown code. Everything the callsign rules allow is allowed |
| Q4 role | **from the interests** (the bot's job comes from the 3 interests the sharer picked; nobody picks it); the interest-to-role table of 3.2 **approved as proposed** | no role field in the code (2.2); the rule is in 3.2 |
| Q5 backstory | **"Just put what the player picked in their bio instead of a backstory."** | no backstory in the code; the bot's BIO is composed from the picks already in the code (3.3) |
| Icon | **"Designate a bot imported from a player with an icon that is a crude pixel art of a silhouette being human imported, or whatever."** | a small pixel icon beside every imported bot, nowhere else (section 5) |

## 1. What a player character is today (read from the tree, 2026-10-25)

`ops_t` (`outpost_save.h`), the part that is the character, in HALOPOST body bytes 0..15:

| field | size | notes |
|---|---|---|
| TAG | 1 to 4 chars, A-Z 0-9, a hyphen in the 2nd or 3rd only, then blanks (a 0 ends it, never a space) | the player's name everywhere in OUTPOST (`ops_tag_char_ok`); default `SPC`; stored in profile bytes 0..2 and byte 15 (`outpost_save.h`) |
| gender | 1 (MALE / FEMALE) | voice and lines only |
| colour | 1 byte, the 0..255 hue slider (`outpost_profile.h`) | the body the player wears is one of 8 swatches: `ob_player_swatch_nearest(opp_colour_argb(colour))` (`main.c`), drawn with `ob_player_row(swatch)` (Q6 answered by the tree) |
| interests | u16 mask, at most 3 bits of 16 (`OPS_INTEREST_PICKS`) | the affinity overlap rule reads it (`outpost_affinity.h`) |
| backstory | 5 bytes, each 0..5 | HOME, JOB, SERVICE, WHY, LOSS picks |
| flags | ROMANCE FLAVOUR, INTRO SEEN, PROFILE DONE | personal switches |
| armour tier (progress) | 0 VOLUNTEER, 1 MARK V, 2 MARK VI | from the story chain (`oa_tier_for(chain, tier)`: C05 MARK V, C15 MARK VI); the body shown is `oa_shown_tier(tier, mark_vi_available)` |

Everything else in the file is the player's **game** (contracts, supply, earned, base, team seats, the 21 roster rows, 8 walk-ins, flags): never shared.

What the VMU stores: one file `HALOPOST`, header 16 B (`HPST`, version u8 = 1, `used` u16 = 539, crc32, pad) + body, always 896 B (two blocks with the 128 B package header). Body: the first version used 272 B; this build writes **539 B** (the MISSIONS chain at 400..538 is the M3 addition; 272..399 is the 128 B block the import slots fill). **341 B of the file (896 - 16 - 539) are zero and reserved**. `ops_unpack` accepts `used >= 272` ("a later version may append") and reads the part it knows; `ops_sanitize` clamps every field. The campaign save (HALOSAV), settings (HALOCFG, byte 321 full, 313/314 used) and the FIREFIGHT record (HALOFIRE) are separate files and **this feature touches none of them**.

## 2. The share code

### 2.1 Alphabet and shape

**Eight case-sensitive base64 symbols**, no padding or grouping: `ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/`.
The code `mw++s4x/` is a valid example for TAG XK7Q, female, swatch 3, tier 1, interests mask 0x2041.
Upper and lower case differ; O/0 and I/l/1 are separate symbols. No Crockford aliases or case folding.
The pad offers all 64 symbols in an 8 x 8 grid. Spaces and hyphens may separate symbols when calling the decoder;
they are never emitted or entered by the grid. `+` and `/` are data and must be preserved.

The user confirmed the 13-symbol prototype was never used: **no old-code decoder, selector or migration**.
The eighth symbol checks the code immediately. Existing HALOPOST import slots remain unchanged.

### 2.2 Mixed-radix layout (MSB first, 48 bits)

The first 36 bits hold a single integer:

`P = ((((tag_index * 2 + gender) * 8 + swatch) * 3 + tier) * 697 + interest_rank)`.

| field | range / encoding |
|---|---|
| TAG | Existing sparse index: `((c0 * 38 + c1) * 38 + c2) * 37 + c3`. A-Z = 0..25, digits = 26..35. Cells 1/2 add blank 36 and hyphen 37; cell 3 adds blank 36. First cell never blank/hyphen. Blank ends the string; later nonblank cells reject. Namespace 1,923,408; 1,824,876 structurally valid TAGs. |
| gender | 0 male, 1 female |
| swatch | 0..7, `ob_player_swatch_nearest(opp_colour_argb(colour))`; never a companion palette row |
| tier | 0..2, `oa_tier_for(chain, tier)`; display availability rules unchanged |
| interests | 697 masks with zero to three bits set among 16; rank by cardinality, then ascending numeric mask (colex). Empty = 0, singles = 1..16, pairs = 17..136, triples = 137..696. |

Sparse namespace size: `1,923,408 * 2 * 8 * 3 * 697 = 64,349,538,048`, below 2^36.
Payloads at or above that limit reject. Sparse TAG holes reject too. All current independent choices fit;
no seed, hash or derived substitute replaces a shared field. Interest rank ordering is frozen for this format.
Integer combinations/radix packing have no SH4ZAM equivalent; no floating-point math is used.

The final 12 bits hold a CRC over exactly those 36 payload bits, MSB first: polynomial `0x080F`
(`x^12 + x^11 + x^3 + x^2 + x + 1`), initial register `0x0B67`, no reflection, no final XOR.
Wire word: `(P << 12) | CRC12(P)`, emitted as eight 6-bit alphabet indices, most significant first.
No explicit version or reserved fields. Future incompatible encodings require a separately designed format;
this decoder does not pretend to recognize newer versions.

Decode order: invalid symbol or overlong input -> `CODE NOT RECOGNISED`; fewer than eight symbols ->
`CODE NOT COMPLETE`; checksum mismatch -> `CHECK FAILED: LOOK AGAIN AT THE CODE`; invalid namespace or TAG ->
`CODE NOT RECOGNISED`; refused callsign -> `OPSH_E_BANNED`, shown as the same unrecognized-code message;
then duplicate checking at import. Caller output changes only on success.

### 2.3 What is left out, on purpose

No backstory, romance setting, affinity, stats, save identity or other progress. The armour tier remains the only
shared progress fact. Role and BIO derive from the same stored interests as before. Names and duplicate identity
use the full decoded payload, not the code's spelling or a checksum.

### 2.4 Checksum quality and source scope

CRC-12 detects every nonzero burst up to 12 bits, covering every single-symbol substitution and every adjacent
swap of unequal base64 symbols. Other random corruption has approximately a 1/4,096 chance of passing the CRC;
this is typo detection, not authentication. Tests exhaust all 504 single-symbol edits per golden code, adjacent
swaps, and every nonzero 12-bit burst at every position in one complete 48-bit code.

OpenCE reference via `OPENCE_SOURCE`: `interface/ui_widget.c::widget_instance_process_one_event_recursive`
calls `event_handler_dispatch` for widget button events; `widget_instance_can_handle_events` excludes disabled
widgets. The port keeps its existing D-pad/accept/back event flow and guarded confirm steps. OpenCE has no
OUTPOST sharing codec or import grid; the eight-symbol format is an explicit change to this existing port-only
feature requested by the user. No gameplay or resource-lifecycle behavior changes.

## 3. Import

### 3.1 The bot the importer gets

A generic bot built like a **walk-in field recruit** (`docs/archive/outpost/OUTPOST.md` 8.2): same runtime path, same chat archetype tables, the same three seats. Imports do **not** count against the `BARRACKS` recruit cap (they have their own 8 slots). Differences:

| aspect | walk-in | imported player bot |
|---|---|---|
| source | seed rule `crc32(contract + save seed)` | the code |
| name | list of 65 original callsigns | **TAG-B** with the counter of 3.5 (`XK7Q-B`, `XK7Q-B0`, ...) |
| kind / gender / role | list entry / seed | Spartan (the sharer is a Spartan) / code / **from the interests** (3.2) |
| body | `ob_look(class, ob_seed(callsign))` | Spartan body of the code's gender, shown tier and swatch (the sharer's look, not seeded) |
| voice | by archetype | the sharer's gender bank chosen by `ops_tag_seed` (stable, as for the player) |
| affinity | starts 0, stops at TRUSTED (`OAF_WALKIN_MAX` 69) | **starts 0, stops at TRUSTED** (below) |
| romance | none (TRUSTED cap) | **never** (Q1): the flirt topic and romance lines are off for every imported bot, at any tier, whatever the ROMANCE FLAVOUR switch says |
| other talk | the archetype's lines | the role's archetype lines and every non-romance topic (GREETING, HOW ARE YOU, WHO ARE YOU, INTERESTS, LIKE X?, ADVICE, SKILL, YOU, THANKS, JOKE, MUSIC, GOODBYE, ...). The life topics BACKSTORY, FAMILY, WHY JOIN and FEARS (`outpost_chat.h` `OCT_T_*`) never get invented life lines: they answer with one what-only line from the BIO (3.3), e.g. `I'M A SPARTAN SHARED BY A PLAYER. ASK ME ABOUT VEHICLES.` |
| interests | none | the three the sharer picked, so the affinity overlap rule works as for a named bot |
| bio | the archetype's card | composed from the code (3.3) |
| icon | none | the imported icon (section 5) |

**Affinity cap: TRUSTED (`OAF_WALKIN_MAX` 69), as for walk-ins.** Her answer only removes romance, and TRUSTED is still the sensible cap. The plan's T1..T5 are the five tiers in order (`outpost_affinity.h`). A player bot capped at TRUSTED gets T1 to T3: the TAG in its lines and TAG-TEAM x1.25 from ACQUAINTED, then +5 % accuracy and follow-on-TIGHT at TRUSTED. It never gets T4 (CLOSE: revive -10 %, the deep topics, flirt) or T5 (BONDED: the last stand). The deep topics need a written backstory, which a player bot does not have (Q5), and the named bots earn T4 / T5 through their story. So shared bots are worth recruiting without outranking the cast. If she later wants CLOSE and BONDED for player bots, the only change is the cap constant; the romance block stays.

The imported bot has the **sharer's TAG as a name only**; it never says anything about a real person (its lines are the archetype's, with `{NAME}` = the display name).

### 3.2 Role from the interests (Q4)

The role is the job the bot does in the squad. It sets the weapon it prefers, how it fights and which archetype lines it speaks: RIFLEMAN (all-round), GUNNER (heavy weapons and turrets), SNIPER (long range), MEDIC (revives faster), DRIVER (takes the Warthog wheel), RUNNER (fast, flanks). Nobody picks it: each of the 16 interests votes for one role, and the role with the most votes among the bot's picks wins. A tie goes to the role of the lowest interest bit, so the same code always gives the same role.

| role | interests that vote for it |
|---|---|
| DRIVER | VEHICLES, MECHANICS |
| SNIPER | SNIPING, STARS, QUIET |
| GUNNER | SHOTGUNS, ROCKETS, TURRETS |
| RUNNER | RUNNING, MUSIC |
| MEDIC | COOKING, DOGS, BOOKS |
| RIFLEMAN | SEA, BOARD GAMES, OLD WAR STORIES |

**She approved this table as proposed** (2026-10-25, via the lead). A host test pins it: every interest votes exactly once.

### 3.3 The BIO (Q5)

The ROSTER card and the CODEX show a BIO built from the code's picks only. The wording says what the bot is; nothing is invented about the sharer. Lines of at most 38 characters:

```
XK7Q-B0
A SPARTAN SHARED BY A PLAYER.
WEARS MARK V ARMOUR.
LIKES VEHICLES, MUSIC AND DOGS.
ROLE: DRIVER.
```

* Line 1: the display name (with its counter).
* Line 2: fixed (FEMALE / MALE is not written; the voice and body show it).
* Line 3: the armour tier: `WEARS VOLUNTEER GEAR.`, `WEARS MARK V ARMOUR.` or `WEARS MARK VI ARMOUR.`
* Line 4: the interests, upper case: `LIKES X.`, `LIKES X AND Y.` or `LIKES X, Y AND Z.` When the line is longer than 38 characters it wraps, **only at a join** (after `, ` or before ` AND `), never inside a name. The interests are listed by ascending interest number, so the worst case is 49 characters (`LIKES MECHANICS, BOARD GAMES AND OLD WAR STORIES.`), which becomes two lines (28 + 20). A player with no interest reads `LIKES NOTHING IN PARTICULAR.`
* Line 5: the role of 3.2.

### 3.4 Where it is stored

HALOPOST **version stays 1**, no new file. The body appends after byte 271:

| offset | size | field |
|---|---|---|
| 272 | 8 x 16 B | import slot: `flags` u8 (bit 0 in use), `tag[4]`, `counter` u8 (0 = none, 1..36 = `0`..`Z`), `gender` u8, `swatch` u8 (0..7), `tier` u8 (earned tier 0..2), `interests` u16, `affinity` u8, `runs` u16, `topic flags` u16 (16 B exactly, no pad: the 4th TAG character takes the byte the pad would have had) |

= 128 B at 272..399, the block `outpost_save.h` already reserves (`OPS_CHAIN_OFF` 400). The share code does not change `used`: this build writes 539 (section 1), the file stays 896 B and 341 B stay spare. The role and the bio are not stored: they are computed from the slot.

**Compatibility:** an older build reads `used >= 272` and ignores the tail. When it saves, it writes its own `used` length, which drops the imports. An old build is not a tester image of this feature; say so in the change notes. The crc already covers `used` bytes, so the check does not change.

### 3.5 The same TAG twice (Q2), duplicates and a full squad

* **Identity is the whole code**, not the TAG: two codes are the same bot only when every payload field is equal (TAG, gender, swatch, tier, interests).
* **The same code again:** rejected as a duplicate, "ALREADY IN YOUR SQUAD: XK7Q-B0". No new copy, nothing changes.
* **A new code whose TAG is already in a slot** (another player with that TAG, or the same player after remaking their character): a new bot with the next counter. The counter is the **lowest value not used by a slot with that TAG**, in the order none, `0` .. `9`, `A` .. `Z` (37 names per TAG, more than the 8 slots can ever hold). It is kept for as long as that bot exists. When a bot is sent home its counter becomes free again, but the others keep theirs.
  * Example: import XK7Q (Alice) = `XK7Q-B`, then XK7Q (Bob) = `XK7Q-B0`, then XK7Q (Cara) = `XK7Q-B1`. Send `XK7Q-B0` home, import XK7Q (Dev) = `XK7Q-B0`.
* **Display name** = TAG + `-B` + the counter character when it has one: 6 or 7 characters. The length fits the 8 character callsigns, but the A-Z callsign rule does not apply (digits and a dash), so any validator that checks a callsign's characters skips import names. The HUD and chat take a `const char *` name, so the game keeps **8 static name buffers, one per import slot**, filled when the slot changes, and points `ffa_slot_callsign` at them (never a temporary).
* **All 8 full:** the page lists them and asks which to send home. **Sending a bot home is only ever a confirm on the one the player picked** (their save, their bot; the game never removes one by itself). Nothing is overwritten without a confirm that names both bots.
* An import never touches the 21 named roster rows, the walk-ins, the team seats, progress or supply. It does not appear in a seat until the player assigns it (ROSTER, A on the friend: the same seat walk as for any recruit).

### 3.5a The friend in the field (M3a, M3b, safe part of M3c; Halo: DCE DEPARTURE, no OpenCE counterpart, no vector math so SH4ZAM does not apply)

Seating and flying an imported bot, as coded (host tested by `tests/outpost_import_team_test.c`, pinned by `tests/test_outpost_import_team.py`; `level.c`, `main.c`, `menu.c`, `menu_draw.c` compiled for SH-4 as objects only; **nothing booted**):

* **Id space.** An import is id 21..28 (`OPS_ID_IMPORT0 + slot`, `FFA_ID_IMPORT0` in `firefight_slots.h`, pinned equal by a `_Static_assert` in `outpost_team.h`); 29..36 stay reserved for walk-ins and no walk-in runtime exists. An import id is never a roster row: `ot_slot_roster(slot)` answers the roster row of a match slot or -1, `ot_slot_import(slot)` the import slot or -1, and every reader that indexed `opr_rows[ffa_slot_id[..]]` (`level.c` drive preference, trust id, chat line, `main.c` voice cast) goes through them.
* **Seats.** ROSTER A on a friend walks the seats like a recruited bot (`ops_slot_assign` accepts an in-use import). `ot_apply` fills the slot tables: the built name from one of eight static buffers (valid after a second `ot_apply`), `ffa_slot_id` 21..28, talk 2, no full name, the swatch's colour (a marine takes its body's colour at the squad prepare). `menu_ff_bots_seated` counts imports and the PLAYERS note names them from the save.
* **Role.** From the interests (`opsh_role`): the roster skill (`outpost_import_bot.h oib_skill`, `ffs_row_from_roster` with the skill's own weapon, no drive skill override), driving (DRIVER LOVES, every other role IF NOBODY ELSE), a marine when the tier is VOLUNTEER.
* **Body (M3b).** `ff_squad_prepare` runs `ob_squad_slots` and then overwrites an import's slot with `oib_slot`: VOLUNTEER = a seeded marine of its gender (the seed of its built name, no copy row, white); MARK V and MARK VI = `OB_SPARTAN_M` / `OB_SPARTAN_F` in the friend's swatch (`ob_player_row`, its recruit-palette colour). **Departure (Dreamcast resource limit):** MARK VI is drawn as MARK V for both genders: the male Mark VI is the single alternate player model and the female Mark VI cut is a separate resident row; a bot cannot have either without a third model and its maps in VRAM. The BIO still says MARK VI. Remaining difference: a MARK VI friend looks like MARK V. No twin re-roll: two friends in one swatch look alike on purpose. The copy row still goes through `ob_rows_mask` and the VRAM guard (`ff_cc_rows`).
* **Chat.** `firefight_chat_line` calls `oct_event_line_import(.., voice = opx_archetype_voice[role], affinity)`: bot -1, so no record is read as the bot's own and no roster-sized array is indexed; the shared voice-bank lines only, the walk-in fact set, the trust tier capped at TRUSTED, `flirt_ok` always 0 (no romance, no flirt line at any tier). Typed names (`firefight_chat.h ffc_names_make`): dash-free forms, so `xk7q`, `xk7q b0`, `xk7q-b0` and `xk7qb0` address the import; a TAG of one or two characters is a short nickname (needs a comma or colon after it). Two friends sharing a TAG: the bare TAG names the lowest counter (none, then 0..9, A..Z), `xk7q b0` names XK7Q-B0.
* **Voice cast.** `outpost_run_setup` picks the spoken voice with `ov_pick(female, crc32(TAG))` for an import.
* **Trust (M3c, the safe part).** Its own tracker `ff_oaf_imp` (an `oaf_run_t` indexed by import slot 0..7; the 21 sized roster tracker and the chat memory are untouched), `oaf_commit(.., walkin = 1)` and the COMMS gain, never past TRUSTED (69), an older byte over the cap is kept. The byte lives in the import slot.
* **Deferred, on purpose:** CODEX PLAYER-MADE, the TALK page for a friend (it indexes `opr_rows` by id), the HUD ally tag and CARNAGE REPORT icon before the name, and the friend's chat memory flags (BACKSTORY, FAMILY, WHY JOIN, FEARS answered with one BIO line). A friend's in-run lines use the voice banks at the friend's trust tier; the TALK wheel does not list friends yet.
* **Not verified here:** the look of the bodies, the held weapon and the seat fit of an imported bot, the VRAM with eight swatch rows in play, the SH-4 link and any boot.

### 3.6 Abuse limits

Every decoded field is clamped or the code is rejected (never trusted): payload namespace, TAG range, gender, tier <= 2, swatch 0..7 (always a player swatch row, never a companion's), interests popcount 0..3, and a TAG the callsign rules refuse. The code carries no stat, so there is **no stat to inflate**: the bot's numbers come from its role's table (`outpost_caps.h` rules, +10 % overall cap). Affinity is always the importer's own. `ops_sanitize` clamps an import slot's affinity to `OAF_WALKIN_MAX` (69) on every load. Note: today's walk-in line in `ops_sanitize` clamps to 45 while `oaf_commit` caps at 69, so a walk-in at 46..69 is cut back on every load; S2 fixes that line too, both use the one constant. A hand-edited save slot is clamped the same way (counter <= 36, swatch <= 7, tier <= 2, and two slots with the same TAG and counter: the later one gets the lowest free counter). **A banned or reserved TAG is refused** (Q3 superseded, see the status block): `ops_sanitize` clears an import slot whose TAG `oc_allowed` refuses (a hand edited save), and the decoder and encoder refuse it too. Every other TAG the profile allows (one to four characters, A-Z 0-9, a hyphen in the second or third place) is allowed. A hyphen cannot hide a banned word: hyphens are dropped before the lists are read.

## 4. Naming: `XK7Q-B`, `XK7Q-B0`

* **TAG** = the existing profile TAG: one to four characters, A-Z and 0-9, a hyphen in the second or third place (a blank after the first ends it), changed on the PROFILE page with the D-pad. Nothing new to type for the sharer.
* **Display name of an imported bot = TAG, a dash, `B`, then the counter of 3.5 when there is one**: `XK7Q-B` for the first, `XK7Q-B0` .. `XK7Q-BZ` for later ones of the same TAG. Built at display time from the slot's TAG and counter; never stored as text.
* **Where it shows** (every place also draws the imported icon of section 5, left of the name):
  * ROSTER list: `[icon] XK7Q-B0  SP  DRIVER  SHARED` (the `SHARED` word sits where the built-in bots show their unlock hint).
  * ROSTER card / CODEX card: the name and the BIO of 3.3. Same page layout as a walk-in's card.
  * Dialogue: the chat panel's name column and the `%B` token read `XK7Q-B0`. The icon is not drawn inside the 38 character chat lines. The parser accepts `XK7Q-B0`, `XK7QB0` or `XK7Q` (the lowest counter of that TAG when several share it). Check that `ffc_normalise` copes with digits and a dash.
  * HUD / CARNAGE REPORT: the ally name tag and the report row read `XK7Q-B0` with the icon in front.
  * The CODEX groups the player-made bots under their own heading `PLAYER-MADE`.
  * The FIREFIGHT PLAYERS row's note already names the seated recruits (adb4f98: `menu_ff_bots_seated` in `menu.h`, `players_note` in `menu_draw.c` from `opr_rows[id].callsign`). Today it counts only ids below `OPS_ROSTER`, so a seated imported bot would be missed. S3 extends `menu_ff_bots_seated` and the note to the import-slot ids (the id offset of Q7). The note names the bot with its built name, and the icon is drawn before it. The note is plain text today, so this needs its own small draw path (text runs with the icon between them).

## 5. The imported icon

Her words: "Designate a bot imported from a player with an icon that is a crude pixel art of a silhouette being human imported, or whatever." **Only imported player bots show it.** Built-in recruits, the three companions, walk-ins and CHIEF (SIM) never do.

**The art:** hand-pixelled on a 10 x 10 grid: a head-and-shoulders silhouette with a small mark at its right. Preview (scaled x16, on the pickup plate style): `<scratch>/outpost_import_icon_preview_v2.png`. It is made by `<scratch>/outpostshare_answers/icon_preview.py` from the same rect list the game will draw. No auto-convert, no texture. `<scratch>/outpost_import_icon_preview.png` (v1) is superseded.

```
..###.....
.#####..>.
.#####.>>>     # silhouette (colour 1)
.#####..>.     > the "imported" mark (colour 2): a small plus, the usual "added person" sign
..###.....
...#......
.#####....
#######...
#######...
#######...
```

**How it is drawn:** as rects through the menu sink, the way the FIREFIGHT pickup tags draw their icons (`src/ff_pickup_tags.h`): `ffp_rect_t {x, y, w, h, c}` and `FFP_SHAPE` hold the shape, and `ffp_draw_icon` draws a border quad, a plate quad, then the shape's rects.
* The shape is **9 rects**: top of the head, head, chin, neck, shoulders, chest, and three for the plus.
* With the border and the plate that is **11 untextured quads**: no texture upload and no VRAM.
* A new `src/outpost_import_icon.h` holds the rect list and `opi_draw(sink, x, y, scale, alpha)`. It copies the pattern of `ffp_draw_icon`; it cannot call that function, which is fixed to the 24 x 16 pickup grid and a pickup kind's beam colour.
* It is called from `menu_draw.c` (ROSTER list and card, CODEX, recruit/import confirm, the FIREFIGHT PLAYERS note of 4) and from the HUD path that draws ally name tags and the CARNAGE REPORT rows (the same sink).

**Size:** 16 x 16 at scale 1 in the menu: the 10 x 10 grid, a 2 px dark pad (`FFP_PLATE_PAD`, as the pickup tags) and a 1 px border, exactly as the preview. The HUD name tag uses the tag's own scale.

**Colours:** the silhouette is off-white `0xffe8eef4`; the mark and the border are the menu accent blue `0xff60c8ff`, matching the preview; the plate is the pickup plate's dark `0xff0a1018` at 82 %.

**Test pin:** `tests/outpost_share_test.c` (or the roster test) draws a ROSTER list and the FIREFIGHT PLAYERS note through a counting sink. Each imported bot draws exactly the icon's 11 quads before its name. A named bot, a companion, a walk-in and CHIEF (SIM) draw none. `tests/test_outpost_share.py` pins the rect list to the preview script's list, so the art cannot drift from what she approved.

## 6. Save-size budget

* New bytes: 128 in HALOPOST (8 x 16). The file is already 896 B (two blocks); **no extra block, no new file, no version step**, byte 321 of HALOCFG untouched, bytes 313/314 untouched.
* Code size in the build: the codec is about 150 lines of portable C in a new `src/outpost_share.h` (host tested); the icon is a 9 entry table.
* No disc data. Voices and bodies are those already staged.

## 7. Screens (ASCII, menu words: what it does, no metres/wu, no counts of triangles)

Pad: D-pad moves, A picks, B goes back; the letter grid has the 64 symbols. `[+]` below stands for the imported icon. There is **no SHARE page**: the sharer's code is the **FRIEND ID** row of the PROFILE page, under TAG, shown only after the profile is made (nothing about it is visible while creating). It is two lines (the label, the code under it) and read only:

```
PROFILE                                       FRIEND ID
 TAG  XK7Q                                      mw++s4x/
 > FRIEND ID                  ----->          Your code. A friend types it in ROSTER, IMPORT
   mw++s4x/                            and gets a recruit called XK7Q-B (with a number
 COLOUR ...                                   if they already have one). Its job comes from
                                              your interests. Your game and progress are not
                                              shared. It changes if you change your callsign
                                              or earn new armour.
```

A refused callsign (banned or reserved, a hand edited save) shows `-` for the code, and the card says there is no code while the callsign is not allowed.

```
ROSTER > IMPORT                    FRIEND ID  (typed so far: 4 OF 8)
                                    mw++____
                                    A B C D E F G H
                                    I J K L M N O P
                                    Q R S T U V W X
                                    Y Z a b c d e f
                                    g h i j k l m n
                                    o p q r s t u v
                                    w x y z 0 1 2 3
                                    4 5 6 7 8 9 + /
                                    [A] TYPE  [B] DELETE  [R] CLEAR   (the eighth symbol checks the code)
```
The ROSTER list shows the 21 people, then one row per imported friend (the icon before the name, `IN RESERVE`), then an `IMPORT` row. L on a friend asks to send it home. Errors are one line under the grid and go at the next key: `CODE NOT COMPLETE`, `CHECK FAILED: LOOK AGAIN AT THE CODE`, `CODE NOT RECOGNISED`, `ALREADY IN YOUR SQUAD: XK7Q-B0`.

```
CONFIRM
 [+] XK7Q-B0  SP  FEMALE  DRIVER
 A SPARTAN SHARED BY A PLAYER.
 LIKES VEHICLES, MUSIC AND DOGS.
 Starts as a stranger.
 [A] ADD TO SQUAD   [B] CANCEL
```

```
SQUAD IS FULL (8 PLAYER-MADE BOTS)
 > [+] XK7Q-B   [+] XK7Q-B0   [+] NIM-B   ...
 Pick the one to send home, then confirm. [A] SEND HOME  [B] CANCEL
```

## 8. Tests

* `tests/outpost_share_test.c` (host):
  * Ten independent golden vectors, including the exact payload endpoints and preserving case, digits, `+` and `/`.
  * Exhaustive sparse TAG round trips and all 697 interest ranks.
  * Every interest set x gender x swatch x tier, plus 100,000 random valid profiles.
  * All 8 x 63 single-symbol substitutions, adjacent unequal-symbol swaps, all <=12-bit bursts.
  * Bad length, forbidden symbols, invalid namespaces, sparse holes and refused callsigns.
  * Random 48-bit inputs; failures leave caller output unchanged, successes re-encode canonically.
  * Existing swatch, tier, role, name, BIO and import-identity checks remain.
* `tests/outpost_save_test.c`:
  * The 8 import slots round trip.
  * An old 272 byte file loads with empty slots, and a `used` 400 file reads through the 272 byte reader path.
  * The counter rule: the first of a TAG has none, then `0`, `1`, ...; a freed counter is reused lowest first while the others keep theirs.
  * Duplicates are rejected, and a hand-edited duplicate counter is repaired.
* `tests/outpost_chat_test.c`: an imported bot never gets the flirt topic or a romance line, at any tier with ROMANCE FLAVOUR on, and still gets the other topics. BACKSTORY, FAMILY, WHY JOIN and FEARS answer with the BIO line, never an archetype life line.
* `tests/outpost_save_test.c` also: an import slot's affinity clamps to 69, and a walk-in's too (the 45 line fixed).
* `tests/test_outpost_share.py`: pins the alphabet (64 unique case-sensitive symbols), the code length (8), the doc/UI strings, the icon's rect table against the ASCII block of section 5, and the AGENTS.md rule that no menu text names wu or counts of triangles. Q3 is superseded: the refusal of banned and reserved TAGs is pinned, and so is the absence of the old line.
* `tests/outpost_team_test.c` (or the roster test): an imported bot can sit in a seat, is shown with its counter, and its affinity stops at TRUSTED.

### Eight-symbol implementation review (2026-10-28)

Two independent reviewers checked codec/integrity and UI/docs. Findings fixed: remaining appearance arithmetic
uses 32-bit values after removing the interest rank; payload endpoint golden vectors added; grid overlap tests
cover every entry length 0..8; stale prototype comment corrected. Both reviewers signed off after fixes.

Final focused verification: **77 tests passed**, no skips, with host C compiled using `-Wall -Wextra -Werror`.
Suites cover share codec, controls/menu/settings, fonts, bounds/overlap, OUTPOST save/chat/talk/roster/armour/intro,
and local-path checks. The font regression renders all 64 symbols and checks that every pair differs in each
of the three menu fonts. `git diff --check` passed. No image made or emulator booted; target validation pending.
This does not claim a full repository-suite pass; the unrelated existing callsign JSON/generated-header mismatch
was left untouched. Starting files preserved under `build/short-id-baseline/`.

## 9. Phases and effort

| phase | work | days (estimate) |
|---|---|---|
| S1 | `src/outpost_share.h` codec + tests (2.1 to 2.4), the role rule (3.2), the BIO composer (3.3) | 1.5 |
| S2 | HALOPOST tail (8 slots, counter), pack/unpack/sanitize (and the walk-in clamp fix), API (`ops_import_*`, duplicate and counter rules), save tests | 1 |
| S3 | runtime: imported bot through the walk-in field-recruit path (name with counter in static buffers, body, voice, role, interests, TRUSTED cap, no romance, the BIO answer for life topics), codex/roster card, chat name, the PLAYERS note's seated count | 2 (depends on the walk-in wiring: today `ops_walkin_t` exists in the save but nothing reads it yet, so S3 waits for it or builds the shared field-recruit path first) |
| S4 | screens: SHARE page, IMPORT page, confirm/full flows (pad grid, keyboard if present), the imported icon (section 5) | 2 |
| S5 | README / CONTROLS.md wording, docs, host tests, dev image check | 0.5 |
| total | | **about 7 days** |

## 10. Open questions

Q1 to Q5 are answered (table at the top).

* **Q6 (answered by the tree).** The profile stores the 0..255 hue; the body wears one of 8 swatches (`ob_player_swatch_nearest`). The code carries the 3 bit swatch (2.2).
* **Q4 role table: approved** as proposed in 3.2.
* **Q7 (answered, id offsets).** Imports use ids 21..28 (`OPS_ID_IMPORT0`, below `OCT_VOICE_BASE` 32 of `outpost_chat.h`), ids 29..36 stay reserved for walk-ins (`OPS_ID_WALKIN0`), `OPS_IDS` 37. The arrays sized `OPS_ROSTER` (21) (`OAF_BOTS`, the chat memory, `opx_people`) are not widened: M3 routes an imported friend through `bot = -1` plus a voice, never by its id, and keeps its trackers apart.
* Confirmed with her: share by code only. A VMU-to-VMU copy of the same data can be added later without changing the code format.
