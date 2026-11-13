# PT-BR language pick, localisation and subtitles: research (Scholar, no code)

Written for: Lead and the sessions that will build the language pick. Research only; no file was changed except this note.

## 1. Spoken lines per map and cutscene

Counts are ESTIMATES from built and documented data, not a line-by-line transcript.

Scripted print text in the cutscene docs (docs/cutscenes/*.md, rows `(print "...")`, the in-script dialogue text; OpenCE shows nothing on screen for them, so they are the one transcript-shaped source we have):

| Map | Scene | Print lines |
|---|---|---|
| a10 | x20 | 5 |
| a10 | x30 | 2 |
| a50 | extraction | 10 |
| a50 | rescue | 10 |
| b30 | extraction_exit | 5 |
| b30 | map | 1 |
| b40 | extraction | 21 |
| c10 | extraction | 5 |
| c10 | x50 | 66 |
| c20 | extraction | 5 |
| c20 | insertion | 1 |
| c40 | extraction | 9 |
| c40 | insertion | 44 |
| d20 | captain | 5 |
| d40 | x70 | 1 |
| d40 | x70_legendary | 2 |
| **Total in docs** | | **192** |

Scenes with no print text but with voice impulses: a10 x10, a10 x20_handover, a30 bridge, d20 insertion (3 impulses), d40 insertion (6), d40 bridge (none listed). The print list is not complete for voice: a voice line with no print has no transcript in our data.

Sound impulse starts per map (built `assets_build/<map>/campaign/events.json`, all sound impulses, speech and foley mixed):
a10 197, a30 67, a50 29, b30 11, b40 24, c10 72, c20 37, c40 69, d20 36, d40 98.

Dialogue index entries (built `assets_build/<map>/audio/dialogue_index.bin`, DCDL v4 header; entries are indexed dialogue / cutscene sounds, not exactly spoken lines): a30 187, a50 220, b30 141, b40 187, c10 143, c20 82, c40 158, d20 128, d40 196. Shared `assets_build/audio/dialogue_index.bin`: 265. No a10 entry found in this pass.

AI voice (`assets_build/<map>/aivox/clips.dat`, bytes, not counted): a10 495,520; a50 550,048; c10 318,185; d40 222,592; c40 180,146; d20 155,506; b40 302,210; a30 348,456; b30 244,307; c20 32,688.

## 2. HUD, objective and hint strings

- OpenCE: `text/text_group.c` `unicode_string_list_get_string(tag_index, string_index)` reads `ustr` tags (wide strings per tag, indexed by string). Our `tools/assets/halotags.py` and `export_tags.py` map `ustr` already (`UnicodeStringList`).
- No extracted HUD / objective / hint text file is in the repo or `assets_build`. The strings sit in the player's own disc tags and are not counted yet. Count pending a tag dump from the player's own copy (no MCC).
- Objective text the port already shows comes from the HUD code (`src/hud_game.c`, `src/hud_layout.c`, `src/hud_messaging.c`); the strings are not separated from code yet, so a count is open.

## 3. Languages OpenCE knows

- `text/international_strings.h`: `_german, _french, _spanish, _italian, _english, _japanese`. No Portuguese.
- Language codes: roman, japanese, simple / traditional Chinese, Korean (wansung, johab). No Brazilian Portuguese code.
- So PT-BR is a new language slot for us, not an OpenCE language.

## 4. MCC (Steam, Japanese, her copy)

- OpenCE source: no MCC or subtitle code found (`grep` for mcc / subtitle hits only on unrelated words). Its `ustr` path is the Xbox disc path.
- Whether MCC carries per-language subtitle or dialogue text, which languages, and in what format: NOT in OpenCE or our docs. Unknown here. Her own in-game language list is the answer; I did not open her install (per the order).
- Shape of the answer, if any: a build-time reader of the PLAYER'S OWN install is the only legal form we would accept (see 5).

## 5. How our pipeline takes player inputs today

- `config/config.local` keys: `HALO_XISO` (original Xbox Halo CE disc: XISO or extracted folder) and `HALO2_XISO`. Setup writes them; the build reads them (`launcher.py build`, `tools/audio/xiso.py extract`, `tools/assets/h2_maps.py`). The player supplies both.
- `docs/BUILD.md` states: "MCC installed assets are not build input." So an MCC reader would be a NEW input key and a change to that rule. That is a Lead / user decision, not a Scholar call.

## 6. Legal and credit

- We write our own PT-BR text. We do not copy Microsoft's official localised text, from MCC or any other place.
- Brazilian reviewers: credit by handle in the credits roll (`docs/cutscenes/credits.md` is the existing list), only with each reviewer's yes. No credit for work they did not sign off.
- Keep MCC strings out of the repo and out of the disc.

## Open items for Lead

- Count the ustr / HUD strings from the player's own disc (tag dump), not from MCC.
- Decide whether MCC is an allowed input at all (changes BUILD.md).
- Her MCC language list: she checks in-game; we do not open the install.
