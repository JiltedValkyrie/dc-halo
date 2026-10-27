# OUTPOST share code: send your Spartan to a friend as a recruitable bot (plan, no code yet)

**Halo: DCE DEPARTURE, port-only extra, not OpenCE.** OpenCE has no Firefight, no roster, no recruits and no sharing, so there is nothing in OpenCE to trace and no OpenCE behaviour is changed. No Halo 2 address is used (the voice banks are the ones OUTPOST already uses, `docs/plans/OUTPOST.md` section 2). This plan sits on top of the OUTPOST pieces already in the tree (read at 72b3a8e, rechecked at 661f45a): `src/outpost_save.h` (HALOPOST), `src/outpost_profile.h`, `src/outpost_persona.h`, `src/outpost_bodies.h`, `src/outpost_names.h`, `src/outpost_affinity.h`, `src/outpost_team.h`.

Her words (2026-10-25, via the lead): each player makes their own OUTPOST character on the VMU (a separate save already). A player can **share** that character as a **code** that others type in to **import**, to recruit the bot and build **affinity**. A player-made bot reads differently from the built-in recruits: the player's TAG plus a suffix.

## Her answers (asked 2026-10-25)

| question | answer | consequence |
|---|---|---|
| How the bot's name looks | **`XK7-B`**: the sharer's 3 character TAG, a dash, `B` (B = bot) | the display name is built from the TAG, never stored as text |
| How many imported bots the importer keeps | **8** | 8 import slots in HALOPOST, apart from the 8 walk-in slots |
| Affinity of an imported bot | **starts neutral** (0, STRANGER) | the code carries no relationship; affinity is the importer's own |
| Sharing | **code only, never expires**; VMU-to-VMU copy is not in this plan | the same code always gives the same bot; no clock needed |
| Q1 romance | **"No romance with player bots."** | an imported bot never gets the flirt topic or a romance line, whatever its tier or the ROMANCE FLAVOUR switch; every other topic stays (3.1) |
| Q2 same TAG | **"Give players with the same tag 0-Z and increment, starting with nothing. 1st copy gets 0. Tenth same TAG gets 9, etc."** | the first import of a TAG has no counter (`XK7-B`); the next different codes with that TAG get `XK7-B0`, `XK7-B1` .. `XK7-B9`, `XK7-BA` .. `XK7-BZ` (3.5) |
| Q3 banned TAGs | **"No banned tags at all. Let players do whatever."** | no deny-list anywhere; only the length and A-Z 0-9 checks stay (those are format checks, not bans) |
| Q4 role | **from the interests** (the bot's job comes from the 3 interests the sharer picked; nobody picks it); the interest-to-role table of 3.2 **approved as proposed** | no role field in the code (2.2); the rule is in 3.2 |
| Q5 backstory | **"Just put what the player picked in their bio instead of a backstory."** | no backstory in the code; the bot's BIO is composed from the picks already in the code (3.3) |
| Icon | **"Designate a bot imported from a player with an icon that is a crude pixel art of a silhouette being human imported, or whatever."** | a small pixel icon beside every imported bot, nowhere else (section 5) |

## 1. What a player character is today (read from the tree, 2026-10-25)

`ops_t` (`outpost_save.h`), the part that is the character, in HALOPOST body bytes 0..15:

| field | size | notes |
|---|---|---|
| TAG | 3 chars, A-Z 0-9 | the player's name everywhere in OUTPOST (`ops_tag_char_ok`); default `SPC` |
| gender | 1 (MALE / FEMALE) | voice and lines only |
| colour | 1 byte, the 0..255 hue slider (`outpost_profile.h`) | the body the player wears is one of 8 swatches: `ob_player_swatch_nearest(opp_colour_argb(colour))` (`main.c`), drawn with `ob_player_row(swatch)` (Q6 answered by the tree) |
| interests | u16 mask, at most 3 bits of 16 (`OPS_INTEREST_PICKS`) | the affinity overlap rule reads it (`outpost_affinity.h`) |
| backstory | 5 bytes, each 0..5 | HOME, JOB, SERVICE, WHY, LOSS picks |
| flags | ROMANCE FLAVOUR, INTRO SEEN, PROFILE DONE | personal switches |
| armour tier (progress) | 0 VOLUNTEER, 1 MARK V, 2 MARK VI | from the story chain (`oa_tier_for(chain, tier)`: C05 MARK V, C15 MARK VI); the body shown is `oa_shown_tier(tier, mark_vi_available)` |

Everything else in the file is the player's **game** (contracts, supply, earned, base, team seats, the 21 roster rows, 8 walk-ins, flags): never shared.

What the VMU stores: one file `HALOPOST`, header 16 B (`HPST`, version u8 = 1, `used` u16 = 272, crc32, pad) + body, always 896 B (two blocks with the 128 B package header). Body 272 B used, **608 B of the file (896 - 16 - 272) are zero and reserved**. `ops_unpack` accepts `used >= 272` ("a later version may append") and reads the part it knows; `ops_sanitize` clamps every field. The campaign save (HALOSAV), settings (HALOCFG, byte 321 full, 313/314 used) and the FIREFIGHT record (HALOFIRE) are separate files and **this feature touches none of them**.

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
| 3 | colour | the swatch the sharer wears, 0..7: `ob_player_swatch_nearest(opp_colour_argb(colour))` at share time; the importer draws `ob_player_row(swatch)`, so the bot wears exactly the sharer's colour and never a companion's row |
| 2 | look tier | the tier `oa_tier_for(chain, tier)`: 0 VOLUNTEER, 1 MARK V, 2 MARK VI; 3 rejects. The importer draws `oa_shown_tier(tier, level_outpost_mark_vi_available())` with its own disc's availability |
| 16 | interests | the u16 mask; popcount must be 1..3, else reject (SHARE CODE is not offered until the player has picked at least one interest, 7) |
| 4 | reserved | must be 0 (a later version may use them) |
| 14 | check | CRC-14 over the first 46 bits, mixed with a fixed salt (so a code is not a valid check of another feature's data). **The check is always the last 14 bits, over the first 46, in every version.** |

= 42 payload bits + 4 reserved + 14 check = 60 = exactly 12 symbols. There is no role field (Q4: the role comes from the interests, 3.2) and no backstory (Q5).

**Decode order** (so a typo always gets the right message): (1) all 12 symbols present, else `CODE NOT COMPLETE`; (2) the CRC, else `CHECK FAILED: LOOK AGAIN AT THE CODE`; (3) version > 1 or a reserved bit set: `NEWER CODE: UPDATE THE GAME`; (4) version 0, TAG >= 46,656, tier 3 or a popcount outside 1..3: `CODE NOT RECOGNISED`; (5) the duplicate check of 3.5. Symbol 0 holds the version and the top TAG bit, so most first-character typos change the version; because the CRC comes first they read CHECK FAILED, never NEWER CODE.

### 2.3 What is left out, on purpose

No name beyond the TAG, no backstory (her Q5: the bio is built from the picks, 3.3), no ROMANCE switch (that is the importer's own, and romance never applies to a player bot, Q1), no flags, no contracts, no supply, no earned total, no affinity, no seeds, no save slot, no card id, no date. The one progress fact a code shows is the armour tier (a coarse level the sharer's body already shows). A code therefore carries **nothing about the player and almost nothing about the game**; it is a look plus 3 interests.

### 2.4 Checksum quality

CRC-14 (a standard polynomial, for example the DARC 0x0805) detects every single-symbol error and every burst up to 14 bits. That covers every one-character typo and every swap of two neighbouring symbols (a swap changes at most 10 neighbouring bits). A test runs all 12 x 31 = 372 single-symbol substitutions and all 11 adjacent swaps of unequal symbols. Any other random typo passes with probability 1 / 16,384. Because the pad grid offers only the 32 legal symbols, look-alike typos are mostly impossible.

## 3. Import

### 3.1 The bot the importer gets

A generic bot built like a **walk-in field recruit** (`OUTPOST.md` 8.2): same runtime path, same chat archetype tables, same cap on how many are fielded (`BARRACKS`). Differences:

| aspect | walk-in | imported player bot |
|---|---|---|
| source | seed rule `crc32(contract + save seed)` | the code |
| name | list of 65 original callsigns | **TAG-B** with the counter of 3.5 (`XK7-B`, `XK7-B0`, ...) |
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
XK7-B0
A SPARTAN SHARED BY A PLAYER.
WEARS MARK V ARMOUR.
LIKES VEHICLES, MUSIC AND DOGS.
ROLE: DRIVER.
```

* Line 1: the display name (with its counter).
* Line 2: fixed (FEMALE / MALE is not written; the voice and body show it).
* Line 3: the armour tier: `WEARS VOLUNTEER GEAR.`, `WEARS MARK V ARMOUR.` or `WEARS MARK VI ARMOUR.`
* Line 4: the interests, upper case: `LIKES X.`, `LIKES X AND Y.` or `LIKES X, Y AND Z.` When the line is longer than 38 characters it wraps, **only at a join** (after `, ` or before ` AND `), never inside a name. The worst case is 48 characters (`LIKES OLD WAR STORIES, BOARD GAMES AND MECHANICS.`), which becomes two lines.
* Line 5: the role of 3.2.

### 3.4 Where it is stored

HALOPOST **version stays 1**, no new file. The body appends after byte 271:

| offset | size | field |
|---|---|---|
| 272 | 8 x 16 B | import slot: `flags` u8 (bit 0 in use), `tag[3]`, `counter` u8 (0 = none, 1..36 = `0`..`Z`), `gender` u8, `swatch` u8 (0..7), `tier` u8 (earned tier 0..2), `interests` u16, `affinity` u8, `runs` u16, `topic flags` u16, pad 1 |

= 128 B, so `used` becomes 400 and the file stays 896 B (16 + 400 = 416 used, 480 still spare). The role and the bio are not stored: they are computed from the slot.

**Compatibility:** an older build reads `used >= 272` and ignores the tail. When it saves, it writes 272 again, which drops the imports. An old build is not a tester image of this feature; say so in the change notes. The crc already covers `used` bytes, so the check does not change.

### 3.5 The same TAG twice (Q2), duplicates and a full squad

* **Identity is the whole code**, not the TAG: two codes are the same bot only when every payload field is equal (TAG, gender, swatch, tier, interests).
* **The same code again:** rejected as a duplicate, "ALREADY IN YOUR SQUAD: XK7-B0". No new copy, nothing changes.
* **A new code whose TAG is already in a slot** (another player with that TAG, or the same player after remaking their character): a new bot with the next counter. The counter is the **lowest value not used by a slot with that TAG**, in the order none, `0` .. `9`, `A` .. `Z` (37 names per TAG, more than the 8 slots can ever hold). It is kept for as long as that bot exists. When a bot is sent home its counter becomes free again, but the others keep theirs.
  * Example: import XK7 (Alice) = `XK7-B`, then XK7 (Bob) = `XK7-B0`, then XK7 (Cara) = `XK7-B1`. Send `XK7-B0` home, import XK7 (Dev) = `XK7-B0`.
* **Display name** = TAG + `-B` + the counter character when it has one: 5 or 6 characters. The length fits the 8 character callsigns, but the A-Z callsign rule does not apply (digits and a dash), so any validator that checks a callsign's characters skips import names. The HUD and chat take a `const char *` name, so the game keeps **8 static name buffers, one per import slot**, filled when the slot changes, and points `ffa_slot_callsign` at them (never a temporary).
* **All 8 full:** the page lists them and asks which to send home. **Sending a bot home is only ever a confirm on the one the player picked** (their save, their bot; the game never removes one by itself). Nothing is overwritten without a confirm that names both bots.
* An import never touches the 21 named roster rows, the walk-ins, the team seats, progress or supply. It does not appear in a seat until the player assigns it (ROSTER > ASSIGN, as for any recruit).

### 3.6 Abuse limits

Every decoded field is clamped or the code is rejected (never trusted): version, reserved bits, TAG range, gender, tier <= 2, swatch 0..7 (always a player swatch row, never a companion's), interests popcount 1..3. The code carries no stat, so there is **no stat to inflate**: the bot's numbers come from its role's table (`outpost_caps.h` rules, +10 % overall cap). Affinity is always the importer's own. `ops_sanitize` clamps an import slot's affinity to `OAF_WALKIN_MAX` (69) on every load. Note: today's walk-in line in `ops_sanitize` clamps to 45 while `oaf_commit` caps at 69, so a walk-in at 46..69 is cut back on every load; S2 fixes that line too, both use the one constant. A hand-edited save slot is clamped the same way (counter <= 36, swatch <= 7, tier <= 2, and two slots with the same TAG and counter: the later one gets the lowest free counter). **No TAG is banned** (Q3): any 3 characters of A-Z and 0-9 are allowed.

## 4. Naming: `XK7-B`, `XK7-B0`

* **TAG** = the existing profile TAG: 3 characters, A-Z and 0-9, changed on ROSTER > YOU with the D-pad (`opp_tag_step`). Nothing new to type for the sharer.
* **Display name of an imported bot = TAG, a dash, `B`, then the counter of 3.5 when there is one**: `XK7-B` for the first, `XK7-B0` .. `XK7-BZ` for later ones of the same TAG. Built at display time from the slot's TAG and counter; never stored as text.
* **Where it shows** (every place also draws the imported icon of section 5, left of the name):
  * ROSTER list: `[icon] XK7-B0  SP  DRIVER  SHARED` (the `SHARED` word sits where the built-in bots show their unlock hint).
  * ROSTER card / CODEX card: the name and the BIO of 3.3. Same page layout as a walk-in's card.
  * Dialogue: the chat panel's name column and the `%B` token read `XK7-B0`. The icon is not drawn inside the 38 character chat lines. The parser accepts `XK7-B0`, `XK7B0` or `XK7` (the lowest counter of that TAG when several share it). Check that `ffc_normalise` copes with digits and a dash.
  * HUD / CARNAGE REPORT: the ally name tag and the report row read `XK7-B0` with the icon in front.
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

Reached from ROSTER. Pad: D-pad moves, A picks, B goes back; the letter grid has the 32 symbols. `[+]` below stands for the imported icon. A player with no interest picked sees `PICK AN INTEREST FIRST` on the SHARE CODE row instead of a code.

```
ROSTER > YOU                                  SHARE MY SPARTAN
 TAG  XK7                                      
 GENDER  FEMALE            ----->              Your code
 > SHARE CODE                                    7KQ2-M9XA-3TWD
                                               Others type this in ROSTER > IMPORT.
                                               They get a recruit called XK7-B
                                               (with a number if they have one).
                                               Its job comes from your interests: DRIVER.
                                               Your game and progress are not shared.
                                               [BACK]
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
Errors are one line under the code: `CODE NOT COMPLETE`, `CHECK FAILED: LOOK AGAIN AT THE CODE`, `NEWER CODE: UPDATE THE GAME`, `CODE NOT RECOGNISED`, `ALREADY IN YOUR SQUAD: XK7-B0`.

```
CONFIRM
 [+] XK7-B0  SP  FEMALE  DRIVER
 A SPARTAN SHARED BY A PLAYER.
 LIKES VEHICLES, MUSIC AND DOGS.
 Starts as a stranger.
 [A] ADD TO SQUAD   [B] CANCEL
```

```
SQUAD IS FULL (8 PLAYER-MADE BOTS)
 > [+] XK7-B   [+] XK7-B0   [+] NIM-B   ...
 Pick the one to send home, then confirm. [A] SEND HOME  [B] CANCEL
```

## 8. Tests

* `tests/outpost_share_test.c` (host):
  * Encode/decode round trip for random valid characters.
  * All 12 x 31 = 372 single-symbol substitutions of a sample code are detected, and every adjacent swap of unequal symbols.
  * The decode order of 2.2: every single-symbol typo in symbol 0 reports CHECK FAILED, never NEWER CODE.
  * Rejects: version (NEWER CODE above 1, NOT RECOGNISED at 0), reserved bits, TAG range, tier, popcount.
  * The swatch round trips and the importer's row is `ob_player_row(swatch)`, never a companion's row.
  * A fuzz of 100,000 random 60 bit words: nothing crashes, and the accepted ones round-trip after clamping.
  * The role rule: each interest votes once, ties go to the lowest bit, the same code gives the same role.
  * The BIO lines are at most 38 characters for every interest mask of popcount 1..3 (16 + 120 + 560 = 696), wrapping only at a join.
  * A profile with no interest gets no code (the SHARE row's message).
  * The icon pin of section 5.
* `tests/outpost_save_test.c`:
  * The 8 import slots round trip.
  * An old 272 byte file loads with empty slots, and a `used` 400 file reads through the 272 byte reader path.
  * The counter rule: the first of a TAG has none, then `0`, `1`, ...; a freed counter is reused lowest first while the others keep theirs.
  * Duplicates are rejected, and a hand-edited duplicate counter is repaired.
* `tests/outpost_chat_test.c`: an imported bot never gets the flirt topic or a romance line, at any tier with ROMANCE FLAVOUR on, and still gets the other topics. BACKSTORY, FAMILY, WHY JOIN and FEARS answer with the BIO line, never an archetype life line.
* `tests/outpost_save_test.c` also: an import slot's affinity clamps to 69, and a walk-in's too (the 45 line fixed).
* `tests/test_outpost_share.py`: pins the alphabet (32 unique symbols, none of I L O U), the code length (12), the doc/UI strings, and the AGENTS.md rule that no menu text names wu or counts of triangles. No TAG deny-list exists (Q3).
* `tests/outpost_team_test.c` (or the roster test): an imported bot can sit in a seat, is shown with its counter, and its affinity stops at TRUSTED.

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
* **Q7 (engine check, for whoever builds S3).** Where do walk-ins get their runtime id (`ffa_slot_id`, `OAF_BOTS`)? Imports reuse it; the arrays sized `OPS_ROSTER` (21) need an offset for 8 + 8 field slots.
* Confirmed with her: share by code only. A VMU-to-VMU copy of the same data can be added later without changing the code format.
