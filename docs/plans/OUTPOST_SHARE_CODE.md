# OUTPOST share code: send your Spartan to a friend as a recruitable bot (plan, no code yet)

**Halo: DCE DEPARTURE, port-only extra, not OpenCE.** OpenCE has no Firefight, no roster, no recruits and no sharing, so there is nothing in OpenCE to trace and no OpenCE behaviour is changed. No Halo 2 address is used (the voice banks are the ones OUTPOST already uses, `docs/plans/OUTPOST.md` section 2). This plan sits on top of the OUTPOST pieces already in the tree (HEAD 72b3a8e): `src/outpost_save.h` (HALOPOST), `src/outpost_profile.h`, `src/outpost_persona.h`, `src/outpost_bodies.h`, `src/outpost_names.h`, `src/outpost_affinity.h`, `src/outpost_team.h`.

Her words (2026-10-25, via the lead): each player makes their own OUTPOST character on the VMU (a separate save already). A player can **share** that character as a **code** that others type in to **import**, to recruit the bot and build **affinity**. A player-made bot reads differently from the built-in recruits: the player's TAG plus a suffix.

## Her answers (asked 2026-10-25)

| question | answer | consequence |
|---|---|---|
| How the bot's name looks | **`XK7-B`**: the sharer's 3 character TAG, a dash, `B` (B = bot) | display name is 5 characters; it is never typed into the save, it is built from the TAG |
| How many imported bots the importer keeps | **8** | 8 import slots in HALOPOST, apart from the 8 walk-in slots |
| Affinity of an imported bot | **starts neutral** (0, STRANGER) | the code carries no relationship; affinity is the importer's own |
| Sharing | **code only, never expires**; VMU-to-VMU copy is not in this plan | the same code always gives the same bot; no clock needed |

## 1. What a player character is today (read from the tree, 2026-10-25)

`ops_t` (`outpost_save.h`), the part that is the character, in HALOPOST body bytes 0..15:

| field | size | notes |
|---|---|---|
| TAG | 3 chars, A-Z 0-9 | the player's name everywhere in OUTPOST (`ops_tag_char_ok`); default `SPC` |
| gender | 1 (MALE / FEMALE) | voice and lines only |
| colour | 1 byte (0..255 hue; the body uses a baked recruit palette row, `ob_player_row`, 8 swatches) | **open check**: confirm which of the two the profile screen stores now |
| interests | u16 mask, at most 3 bits of 16 (`OPS_INTEREST_PICKS`) | the affinity overlap rule reads it (`outpost_affinity.h`) |
| backstory | 5 bytes, each 0..5 | HOME, JOB, SERVICE, WHY, LOSS picks |
| flags | ROMANCE FLAVOUR, INTRO SEEN, PROFILE DONE | personal switches |
| armour tier (progress) | 0 VOLUNTEER, 1 MARK V, 2 MARK VI | earned, in the progress block |

Everything else in the file is the player's **game** (contracts, supply, earned, base, team seats, the 21 roster rows, 8 walk-ins, flags): never shared.

What the VMU stores: one file `HALOPOST`, header 16 B (`HPST`, version u8 = 1, `used` u16 = 272, crc32, pad) + body, always 896 B (two blocks with the 128 B package header). Body 272 B used, **624 B of the file are zero and reserved**. `ops_unpack` accepts `used >= 272` ("a later version may append") and reads the part it knows; `ops_sanitize` clamps every field. The campaign save (HALOSAV), settings (HALOCFG, byte 321 full, 313/314 used) and the FIREFIGHT record (HALOFIRE) are separate files and **this feature touches none of them**.

## 2. The share code

### 2.1 Alphabet and shape

32 symbols, Crockford base32: `0123456789ABCDEFGHJKMNPQRSTVWXYZ` (no **I, L, O, U**). On the code-entry grid only these 32 are offered, so a look-alike cannot be typed at all. A keyboard (if one is plugged in) may type `O` `I` `L`: they are read as `0` `1` `1` (Crockford's rule), lower case is read as upper case, dashes and spaces are ignored.

**12 symbols shown in three groups of four: `7KQ2-M9XA-3TWD`** (60 bits). Short enough to read aloud or post on a forum line.

### 2.2 Bit layout (MSB first, 60 bits)

| bits | field | encoding / notes |
|---|---|---|
| 4 | **version** (the nibble) | 1 today; any other value is rejected with "NEWER CODE" (not "BAD CODE") |
| 16 | TAG | `(c0 * 36 + c1) * 36 + c2`, each char index A-Z = 0..25, 0-9 = 26..35 (46,656 < 65,536); a value >= 46,656 rejects |
| 1 | gender | MALE / FEMALE |
| 4 | colour | one of 16 hue steps (`colour >> 4`); the importer draws the nearest baked recruit palette row (`OB_RECRUIT_ROW0 + index`). **Open check** with 9c: the 8 player swatches (`ob_player_swatch`) fit in 3 bits if the profile now stores a swatch |
| 2 | look tier | 0 VOLUNTEER, 1 MARK V, 2 MARK VI (the body the sharer wears); 3 rejects |
| 16 | interests | the u16 mask; popcount must be 1..3, else reject |
| 3 | role | one of the six walk-in archetypes (RIFLEMAN, GUNNER, SNIPER, MEDIC, DRIVER, RUNNER), **picked by the sharer on the SHARE page**; 6 and 7 reject |
| 14 | check | CRC-14 over the first 46 bits, mixed with a fixed salt (so a code is not a valid check of another feature's data) |

= 46 payload bits + 14 check = 60 = exactly 12 symbols.

### 2.3 What is left out, on purpose

No name beyond the TAG, no backstory (the five picks are story text and not needed; the bot uses its role's archetype lines), no ROMANCE switch (that is the importer's own), no flags, no contracts, no supply, no earned, no progress, no affinity, no seeds, no save slot, no card id, no date. A code therefore carries **nothing about the player or the game**; it is a costume plus 3 interests and a role.

### 2.4 Checksum quality

CRC-14 (a standard polynomial, for example the DARC 0x0805) detects every single-symbol error and every burst up to 14 bits, which covers every one-character typo and every swap of two neighbouring symbols with a test over all 60 x 31 single substitutions and all 11 adjacent swaps. Any other random typo passes with probability 1 / 16,384. Because the pad grid offers only the 32 legal symbols, "look-alike" typos are mostly impossible.

## 3. Import

### 3.1 The bot the importer gets

A generic bot built exactly like a **walk-in field recruit** (`OUTPOST.md` 8.2): same runtime path, same chat archetype tables, same body seed rule, same cap on how many are fielded (`BARRACKS`). Differences:

| aspect | walk-in | imported player bot |
|---|---|---|
| source | seed rule `crc32(contract + save seed)` | the code |
| name | list of 65 original callsigns | **TAG-B** (`XK7-B`) |
| kind / gender / role | list entry / seed | Spartan (the sharer is a Spartan) / code / code |
| body | `ob_look(class, ob_seed(callsign))` | Spartan body of the code's gender, tier and colour (the sharer's look, not seeded) |
| voice | by archetype | the sharer's gender bank chosen by `ops_tag_seed` (stable, as for the player) |
| affinity | starts 0, stops at TRUSTED (`OAF_WALKIN_MAX` 69) | **starts 0, stops at TRUSTED** (her answer is neutral start; the cap is recommended to match walk-ins: no deep topics, no flirt for a stranger's costume; ask her, question Q1 below) |
| interests | none | the three the sharer picked, so the affinity overlap rule works as for a named bot |

The imported bot has the **sharer's TAG as a name only**; it never says anything about a real person (its lines are the archetype's, with `{NAME}` = `XK7-B`).

### 3.2 Where it is stored

HALOPOST **version stays 1**, no new file. The body appends after byte 271:

| offset | size | field |
|---|---|---|
| 272 | 8 x 16 B | import slot: `flags` u8 (bit 0 in use), `tag[3]`, `gender` u8, `colour` u8, `tier` u8, `role` u8, `interests` u16, `affinity` u8, `runs` u16, `topic flags` u16 (pad as needed) |

= 128 B, so `used` becomes 400 and the file stays 896 B (16 + 400 = 416 used, 480 still spare). **Compatibility:** an older build reads `used >= 272`, ignores the tail and, when it saves, writes 272 again, which drops the imports (an old build is not a tester image of this feature; say so in the change notes). The crc already covers `used` bytes, so no change to the check.

Rules:
* A slot is keyed by its TAG. Importing a code whose TAG is already in a slot: if the whole code is the same, say "ALREADY IN YOUR SQUAD"; if the look/role/interests differ (the sharer remade their character), show **REPLACE** with old and new side by side; **affinity and chat memory of the slot are kept** on a replace (it is the same person remade). Never silent.
* All 8 full: the page lists them and asks which to drop. **Dropping is only ever a confirm on the one the player picked** (their save, their bot; the game never deletes one by itself). Nothing is overwritten without a confirm that names both bots.
* An import never touches the 21 named roster rows, the walk-ins, the team seats, progress or supply. It does not appear in a seat until the player assigns it (ROSTER > ASSIGN, as for any recruit).

### 3.3 Abuse limits

Every decoded field is clamped or the code is rejected (never trusted): version, TAG range, gender, tier <= 2, role <= 5, colour step to a baked palette row, interests popcount 1..3. The code carries no stat, so there is **no stat to inflate**: the bot's numbers come from its role's table (`outpost_caps.h` rules, +10 % overall cap). Affinity is always the importer's own, clamped by `ops_sanitize` on every load and by the cap above. A hand-edited save slot is clamped the same way. A TAG deny-list (a small table of words, applied at SHARE and at IMPORT, the bot is then shown as `???-B`) is a recommended safety net; she decides the list (Q3).

## 4. Naming: `XK7-B`

* **TAG** = the existing profile TAG: 3 characters, A-Z and 0-9, changed on ROSTER > YOU with the D-pad (`opp_tag_step`). Nothing new to type for the sharer.
* **Display name of an imported bot = TAG, a dash, `B`** = `XK7-B` (5 chars; her choice). Built at display time from the slot's TAG; never stored as text.
* Same TAG on two different players is possible (46,656 values; 36^3). Two imports with the same TAG are the same slot (see 3.2); the replace prompt covers a remade character, and a different player with the same TAG is treated the same (they share one slot). Accepted, noted to her as Q2.
* **Where it shows:**
  * ROSTER list: `XK7-B   SP  RIFLEMAN  FRIEND` (the `FRIEND` word sits where the built-in bots show their unlock hint); a trailing `B` always means player-made.
  * ROSTER card / CODEX card: "Made by a player. TAG XK7. Role RIFLEMAN. Likes VEHICLES, MUSIC." No backstory text (there is none). Same page layout as a walk-in's card.
  * Dialogue: the chat panel's name column and the `%B` token read `XK7-B`. The parser also accepts the typed `XK7` or `XK7-B` or `XK7B` for the bot (check `ffc_normalise` copes with a digit and a dash).
  * HUD / CARNAGE REPORT: the ally name tag and the report row read `XK7-B` (5 chars, fits the 8 letter field `firefight_allies.h` uses today).
  * The CODEX groups the player-made bots under their own heading `PLAYER-MADE`.

## 5. Save-size budget

* New bytes: 128 in HALOPOST (8 x 16). The file is already 896 B (two blocks); **no extra block, no new file, no version step**, byte 321 of HALOCFG untouched, bytes 313/314 untouched.
* Code size in the build: the codec is about 150 lines of portable C in a new `src/outpost_share.h` (host tested).
* No disc data. Voices and bodies are those already staged.

## 6. Screens (ASCII, menu words: what it does, no metres/wu, no counts of triangles)

Reached from ROSTER. Pad: D-pad moves, A picks, B goes back; the letter grid has the 32 symbols.

```
ROSTER > YOU                                  SHARE MY SPARTAN
 TAG  XK7                                      
 GENDER  FEMALE            ----->              Your code
 ROLE TO SHARE  RIFLEMAN                         7KQ2-M9XA-3TWD
 > SHARE CODE                                  Others type this in ROSTER > IMPORT.
                                               They get a recruit called XK7-B.
                                               Your game and progress are not shared.
                                               [ROLE]  RIFLEMAN   [BACK]
```

```
ROSTER > IMPORT                    TYPE A CODE
                                    7KQ2-M9X_ - - -
                                    0 1 2 3 4 5 6 7
                                    8 9 A B C D E F
                                    G H J K M N P Q
                                    R S T V W X Y Z
                                    [A] ENTER  [B] DELETE  [START] DONE
```
Errors are one line under the code: `CODE NOT COMPLETE`, `CHECK FAILED: LOOK AGAIN AT THE CODE`, `NEWER CODE: UPDATE THE GAME`, `CODE NOT RECOGNISED`.

```
CONFIRM                                       REPLACE?
 XK7-B  SP  FEMALE  RIFLEMAN                  You have XK7-B already (GUNNER).
 Likes: VEHICLES  MUSIC                       Replace with the new look and role?
 Starts as a stranger.                        Trust and chat memory are kept.
 [A] ADD TO SQUAD   [B] CANCEL                [A] REPLACE   [B] KEEP OLD
```

```
SQUAD IS FULL (8 PLAYER-MADE BOTS)
 > XK7-B   NIM-B   DOC-B   ...
 Pick the one to send home, then confirm. [A] SEND HOME  [B] CANCEL
```

## 7. Tests

* `tests/outpost_share_test.c` (host): encode/decode round trip for random valid characters; every single-symbol substitution of a sample code is detected; every adjacent swap of unequal symbols; version, TAG range, tier, role and popcount rejects; a fuzz of 100,000 random 60 bit words: nothing crashes, accepted ones round-trip after clamping.
* `tests/outpost_save_test.c`: the 8 import slots round trip, an old 272 byte file loads with empty slots, `used` 400 file read by the 272 byte reader path, a hand-edited slot is clamped, the key rule (same TAG, same slot), replace keeps affinity and flags.
* `tests/test_outpost_share.py`: pins the alphabet (32 unique symbols, none of I L O U), the code length (12) and the doc/UI strings; AGENTS.md rule that no menu text names wu or counts of triangles.
* `tests/outpost_team_test.c` (or the roster test): an imported bot can sit in a seat, is shown `XK7-B`, affinity stops at the cap.

## 8. Phases and effort

| phase | work | days (estimate) |
|---|---|---|
| S1 | `src/outpost_share.h` codec + tests (2.1 to 2.4) | 1.5 |
| S2 | HALOPOST tail (8 slots), pack/unpack/sanitize, API (`ops_import_*`), save tests | 1 |
| S3 | runtime: imported bot through the walk-in field-recruit path (name `XK7-B`, body, voice, role, interests, affinity cap), codex/roster card, chat name | 2 (depends on the walk-in wiring: today `ops_walkin_t` exists in the save but nothing reads it yet, so S3 waits for it or builds the shared field-recruit path first) |
| S4 | screens: SHARE page, IMPORT page, confirm/replace/full flows (pad grid, keyboard if present) | 2 |
| S5 | README / CONTROLS.md wording, docs, host tests, dev image check | 0.5 |
| total | | **about 7 days** |

## 9. Open questions for her

* **Q1.** Cap: an imported bot stops at TRUSTED like a walk-in (recommended: no deep topics or flirt with a costume), or may reach BONDED like a named bot?
* **Q2.** Two different players with the same 3 character TAG share one slot (same name `XK7-B`). Acceptable, or does the importer get a number (`XK7-B2`)?
* **Q3.** A deny-list of TAGs: she decides the words. Without it the only filter is the 36^3 alphabet.
* **Q4.** Should the sharer choose the ROLE (recommended: 6 choices), or should it come from their interests?
* **Q5.** Can a player-made bot carry the sharer's backstory (5 picks, 15 more bits: code grows to 15 symbols)? Recommended: no.
* **Q6 (engine check, not hers).** Which one does the profile store now, the 0..255 hue or the 8 swatches? Decides 4 vs 3 colour bits.
* **Q7 (engine check).** Where do walk-ins get their runtime id (`ffa_slot_id`, `OAF_BOTS`)? Imports reuse it; the arrays sized `OPS_ROSTER` (21) need an offset for 8 + 8 field slots.
* **Q8.** Confirmed with her: share by code only. A VMU-to-VMU copy of the same data can be added later without changing the code format.
