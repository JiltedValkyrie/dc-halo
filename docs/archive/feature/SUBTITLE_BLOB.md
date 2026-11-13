# DCSB: the baked subtitle blob (prototype format, Junior, 2026-11-13, revised the same day)

Written for: Senior (the draw note reads this), Parity (review). Text only, nothing from MCC in the repository: the bake that fills a blob lives in the sister repo and works from the player's own install; this repository holds the format and a writer / reader tested with made-up text.

**DEPARTURE (adds a reader OpenCE lacks).** OpenCE: `sound_definitions.h:91` `subtitle_data` is a field of the sound tag only, there is no reader of it in OpenCE (the Xbox game has no subtitles). The port adds one: a lookup of a text by the dialogue permutation that starts, drawn on screen. Gameplay, sound and AI are untouched; the lookup runs when a dialogue permutation starts (dialogue.c), never per frame.

## What it is

One blob per map and per language, `assets_build/<map>/subtitles_<code>.bin` (code en, pt_br, ru; a baked file, never committed). It answers: *the dialogue permutation with this tag index and this order just started, what do I print, who says it?* `src/dialogue.c` plays a dialogue sound by its u16 tag index and then picks one of its (up to 32) permutations at random, so the key is (tag, permutation).

```
header 16 B : 'DCSB' | u8 version (1) | u8 language (src/lang.h lang_t: 0 EN, 1 PT_BR, 2 RU) | u16 count | u16 speakers | u16 0 | u32 pool_size
speakers    : speakers x u16, the offset of each speaker's name in the pool
entries     : count x 8 B, SORTED by (clip, perm), one per clip permutation:
              u16 clip   the dialogue sound's tag index in that map (the same u16 as dialogue_index.bin)
              u8  perm   the permutation's order among that tag's entries of dialogue_index.bin (0..31)
              u8  speaker index into the speaker table, 255 none
              u16 text   offset of the line in the pool
              u16 hold   display time in 10 ms; 0 = the permutation's own length (the usual case)
pool        : NUL terminated strings in the language's single byte code page (Latin-1 for EN and PT_BR, CP1251 for RU), speaker names first;
              every text offset below 65,536; a line break is one LF in the text
```

Little endian. `perm` is a RANK by PAK OFFSET, not the tag's own permutation index: `build_dialogue.py build_index` sorts the entries by (tag, pak offset) and `src/dialogue.c` picks `entries[first + pick]` in that order, so the rank is the position in that sort; a permutation the converter skipped (no data, another compression) has no entry, so the ranks are dense. `subtitle_blob.perm_order` computes it from each row's dialog pak `offset` (the audio manifest of the same build); the permutation's index in the tag is never the key.

`tools/assets/subtitle_blob.py`: `pack` / `unpack` / `lookup` (the reference of the game's bsearch, a tool: it does not check what the C reader must) / `select_ties` / `perm_order` / `file_name`. Characters the code page lacks are folded (curly quotes, dashes, the ellipsis, full width letters; U+E900, MCC's speaker separator, is dropped); anything else stops the bake with the character named. `unpack` raises `SubtitleError` for a damaged blob, a code page error included.

C side, for the draw note:

```c
typedef struct { char magic[4]; uint8_t version, language; uint16_t count, speakers, zero; uint32_t pool_size; } dcsb_header_t;   /* 16 B */
typedef struct { uint16_t clip; uint8_t perm, speaker; uint16_t text, hold; } dcsb_entry_t;                                      /* 8 B */
/* entries = (dcsb_entry_t *)(blob + 16 + 2 * speakers); pool = (char *)(entries + count); bsearch on (clip << 8 | perm); text = pool + e->text */
```

**The C reader must check** (the Python `lookup` does not): `size == 16 + 2 * speakers + 8 * count + pool_size` (count against the blob size), `version == 1`, `zero == 0`, `language` the one in use, every text offset (and speaker offset) `< pool_size` with a NUL before `pool_size`, `speaker < speakers or == 255`, `perm < 32`, the entries sorted. A blob that fails any check is not used (no subtitles, one log line). The draw patch names its read path (disc read of the baked file with `discio` `fread`, one map and one language at a time).

## Which lines go in

`select_ties` (Scholar's rules, 2026-11-13): a row of class `tie` with score at least 90 and at least 3 words, or a clip a human approved; never a clip classed `excluded`. `ambiguous`, `unsure`, `noline` (a scream, beep, growl, "You", or a clip under 3 words that did not match well) and `missing` rows stay out until a human approved them. The tie CSV (scratch) has the columns `clip, tag, perm, key, score, speaker, class, words, approved`; a bake keeps only hashes and clip names from it, never the text.

## Sizes (ESTIMATE: from the 2026-11-13 speech-to-text tie run, rows `select_ties` keeps, one entry per (tag, perm), speaker names kept, Latin-1)

| map | lines | EN KB | PT_BR KB |
|---|---|---|---|
| a10 (with x10, x20, x30) | 150 | 10.5 | 11.7 |
| a30 | 117 | 9.1 | 10.1 |
| a50 | 116 | 9.6 | 10.5 |
| b30 | 69 | 5.6 | 5.9 |
| b40 | 89 | 7.0 | 7.4 |
| c10 (with x50) | 54 | 3.4 | 3.7 |
| c20 | 33 | 3.7 | 3.9 |
| c40 | 63 | 6.3 | 6.6 |
| d20 | 33 | 3.2 | 3.6 |
| d40 (with x70) | 80 | 6.8 | 7.1 |
| all | 804 | 65.2 | 70.6 |

One map and one language is resident at a time: 3.2 to 11.7 KB RAM (the blob read whole, then bsearch in place). Disc: the table per language the player picks (a bake carries one language, or both at 136 KB). VRAM 0, AICA 0. Russian: none of the install's twelve tables (CS CT DE EN FR IT JP KO PB PR SP SU) is Russian (none counted); Japanese later (the BIOS font), a new language id then.

## Not in this format

Timing (the permutation's length is the display time unless `hold` says otherwise), the speaker's colour, the font, the draw. The tie of a line to a permutation is the speech-to-text match of the bake (scratch, never shipped).
