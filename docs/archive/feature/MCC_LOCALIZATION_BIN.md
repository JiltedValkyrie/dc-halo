# MCC Halo CE localization tables (`<XX>_Halo1.bin`): reverse notes (Junior, 2026-11-13)

Written for: Parity (review) and the team. Research spike, read-only on the player's own MCC install (Steam build_tag 2025.08.16.178512.1). **Legal line:** nothing leaves the player's MCC install. A player's own build may read the files locally; any strings it bakes stay in that player's own image on their own machine. No MCC text is committed to the repo, shipped, or sent to testers (this note quotes none). ISOs stay the map source. Scratch notes and the throwaway readers stay outside the tree.

## Where

`<MCC>\Data\UI\Localization\<XX>_Halo1.bin`, one file per language, 150-215 KB: CS (Chinese simplified, partial), CT (Chinese traditional), DE, EN, FR, IT, JP (Japanese), KO, PB (Portuguese-BR), PR (Portuguese-PT), SP (Spanish), SU (Spanish Latin). The same folder has `CS_Global`, `CS_Halo2` ... for the other games and `localized_string_overrides.xml` (MCC shell UI only, no Halo CE text).

## Format (verified on EN, PB, JP, DE, FR, IT, KO, CT, PR, SP, SU; little endian)

| offset | size | meaning |
|---|---|---|
| 0x00 | u32 | magic `0x90CE6B7A` |
| 0x04, 0x08 | u32, u32 | file size - 16, twice |
| 0x28 | u32 | a per-file value (a hash or checksum of the body: not needed to read) |
| 0x40 | u32 + 32 B | the magic again, then the table name, e.g. `PB_Halo1`, zero padded |
| 0x68 | u32 | differs per file (about the string bytes used) |
| 0x70 | u32 | 8 in every file (a version) |
| 0x78 | u32 | KEY TABLE bytes = 4 x count |
| 0x7C | u32 | STRING BLOB bytes |
| 0x80 | count x u32 | the keys, **sorted ascending** |
| 0x80 + key bytes | blob | `count` strings, **UTF-8, NUL terminated, in key order** (string i belongs to key i), then zero padding to the end |

No scrambling, no compression, no offset table: the earlier "obfuscated" guess was wrong (the body is text; a naive scan for ASCII runs just looks like noise at the key table).

## Counts

3,400 keys in 9 of the 12 files (EN 3,401, PR 3,399, CS 2,743: a partial table). 3,398 of PB's keys are in EN, 3,400 of JP's: **the keys are language independent** string ids. 51-67 strings per file are empty. All files decode as UTF-8 without an error. About 2,770 JP strings contain kana or kanji; about 1,740 PB strings carry Portuguese accents (the ISO has none of either language).

## Key derivation

NOT found: crc32, fnv1, fnv1a, djb2, sdbm, jenkins and crc32 of the english text or of `<tag path>`, `<path>:<n>`, `<path>_<n>` (23,000 candidate names, case and slash variants) hit none. So a baked string cannot be looked up by its tag path and index.

## What the text is

* UI, HUD, menu and help strings (the Halo CE `ustr` / hud message sets).
* **Dialogue / subtitle lines**: 1,306 strings in EN carry a speaker prefix (`<id>&id<NAME>` + U+E900 + the line). These do not exist in the Xbox ISO at all (Halo CE on Xbox has no subtitles). PB and JP carry the translated lines of the same keys WITHOUT the speaker prefix. So subtitles in every language are available from MCC only.
* Markup seen: `{PARAM}` (27 EN strings), embedded line breaks (184), U+E900 as the speaker separator.

## Mapping to our baked string ids

Our baked strings come from the Xbox `ustr` / `hmt ` tags (UTF-16 in the map). There is no shared id, so the only join is by the **english text**: our string, normalised (speaker prefix cut, `|n` to a newline, white space folded), looked up in EN's table to get the key, then the key in PB / JP for the translation. Measured against the ten campaign maps' `ustr` strings (the `hmt ` HUD message text was not parsed): 1,210 of 2,162 rows match exactly (about 56 %), the UI map 146 of 858. The misses are the debug and placeholder lines and the strings MCC reworded (e.g. the a10 player help text). **Ambiguity:** 322 normalised english texts own two or more keys (short common words), so a text join cannot pick the right translation for them; they need a context rule (same tag order) or stay english. Tag-to-key by order of appearance was not tried.

## Minimum text-only plan (nothing built)

1. Optional `MCC_PATH` row in the launcher setup; skipped silently when absent (tests skip too).
2. A reader of the table above (about 30 lines of Python) into `{key: text}` per language.
3. A text-bake step: our normalised english text to key to the language's text; unmatched stay english; the record lists matched / ambiguous / missed counts.
4. Fingerprint the table files used in the bake record (a text image depends on the player's MCC build) and name such images in BUILDS.
5. Fonts: Japanese uses the Dreamcast BIOS font (Senior), PB needs the accented Latin glyphs of our own font (not checked here).

## Not checked

The `hmt ` HUD messages, the terminal subtitles (`halo1\terminals\*.xml`, TTML, English), whether CS is simply an older table, what the 0x28 and 0x68 words are, and the resource map `loc.map` (type 3, 176 tags: fonts and the same kind of string lists) which also holds text. Nothing was run on the player's files beyond reading.
