# Subtitles: reader and draw (F-SUBTITLES-DRAW, Senior, 2026-11-13, Refs #327)

Written for: Lead and Parity (review), sessions that touch dialogue.c, hud.c or the level overlay.

**DEPARTURE F-SUBTITLES (adds a reader and a draw OpenCE lacks).** OpenCE `sound/sound_definitions.h:91` keeps `subtitle_data` per sound permutation and nothing reads it; the Xbox game draws no subtitles. The line starts where OpenCE starts a dialogue permutation: `sound/game_sound.c:525 scripted_sound_new` (sound_impulse_start), whose `sound/sound_manager.c:1535 sound_set_definition_end` picks the permutation with `sound/sound_definitions.c:227 sound_definition_next_permutation`; the port's pick is `dialogue.c find_entry` (random, no repeat), and the hook sits after it in `dialogue_play_over`. (`ai_communication.c` is the gameplay query of who speaks, not playback.) Text: the map's DCSB blob ([SUBTITLE_BLOB.md](SUBTITLE_BLOB.md)). Look: Gouache, final (2026-11-13). Gameplay, sound and AI unchanged: the voice paths only hand over which permutation started or ended.

## Path

| Step | Where | What |
|---|---|---|
| Open | `src/level.c subtitles_level_open`, after the load, before the HEAP row | SUBTITLES reads ON (`menu_subtitles_on`), campaign or a cutscene (not MULTIPLAYER, not FIREFIGHT): `<map folder>/subtitles_<en, pt_br, ru>.bin`, then the font row when the text has a byte >= 0x80. Read path: `fopen` / `fseek` / `ftell` / `fread` of the whole file through discio (`subtitles.c` includes `discio_route.h` last, as `lang.c` does for `lang_table_open` and `font.c` for the paks) |
| Gates | `src/subtitles.c subtitles_open` | heap keeps 512 KB after the blob and after the row pak (`SUBS_RAM_FLOOR`; 2,048 KB until #392: d40 refused 24 of 27 loads); VRAM keeps `lazy_reserve` after the row; every DCSB check (size = header + speakers + entries + pool, version 1, language in use, zero field, pool ends in NUL, each offset < pool, speaker < count or 255, perm < 32, sorted). Any failure: no subtitles this level, one `SUBS:` line, never Cyrillic in the Latin font |
| Start | `src/dialogue.c dialogue_play_over` | on DIALOGUE_OK: `dialogue_line_hook(tag, perm, ms)`, perm = the entry's rank among the tag's entries (index order = pak offset, the DCSB perm), ms its length |
| End | `src/dialogue.c stop_channel` | a voice that stops, is replaced or plays out: `dialogue_line_hook(tag, perm, 0)`; the line goes only if it is that permutation's |
| Hold | `subtitles_tick` in the gameplay update | a blob hold (10 ms units) counts game time; the pause runs no update: the hold freezes. Hold 0: the clip's length, and the voice's end clears it |
| Draw | the overlay, after the cutscene letterbox and titles, before the debug rows | `subtitles_draw(cinema_mode or cinematic_on)`: no speaker name in a cutscene; nothing while paused (the pause branch draws instead) |
| Toggle in the pause | `resident_pause` exit | ON: open now (a refusal stays for the level); OFF: `render_drain`, close |
| Close | `unload_assets` (callers drained the PVR) | blob, rows and VRAM freed, hook NULL |

A missing line (no entry for the permutation) draws nothing; an older line that still plays keeps its own text. English with SUBTITLES OFF: the hook stays NULL, the code English runs is the code it ran.

## Look

Bottom centre, the last baseline at y 450, the block grows up, at most 2 lines (greedy word wrap, LF breaks, a longer text shows as timed pages of 2 lines: a page stops at a sentence end in its second line, else at one in its first line past 60 % of the width (a one-line page), else after a comma / semicolon / colon in the second half of its second line, else it fills; a last page under half a line takes the page before's second line, a second line of one word takes a word from the first, a number stays with the word after it, each page takes its share of the clip by bytes, the speaker's name on the first page only; Gouache 2026-11-15), width cap 400 px (x >= 120). ASCII from the HUD large font atlas at its own size (17 px ascent), bytes >= 0x80 from the row; text 0xFFF2EFE6, a 1 px shadow quad 0xA0000000 under each glyph; speaker in caps (the language's code page) in 0xFF8FB8D8, two spaces, then the line. Line pitch: the large font's 21 px.

## Font rows (`tools/assets/convert_fonts.py`, disc root)

| File | Glyphs | Atlas | VRAM while loaded | Disc |
|---|---|---|---|---|
| `subtitle_font_latin.pak` | the large font's own 101 glyphs >= 0x80 (Latin-1 accents), packed 2 (its nibbles, as the HUD atlas reads them) | 256 x 91 | 16 KB (256 x 128, 4 bpp) | 13,186 B |
| `subtitle_font_ru.pak` | Exo 2 SemiBold em 19: 66 letters + « » – — ° by CP1251 byte | 256 x 74 | 16 KB | 10,710 B |

Palette: hud.c bank 29 (entry n = white at alpha n * 17). After the upload RAM keeps 128 glyph rows (1,280 B); the pak is freed.

## Cost

| | Number |
|---|---|
| RAM, OFF or no blob | the code only: subtitles.o 6,012 B text (rodata in it) + 236 B bss, measured sh-elf-size; hud.c / dialogue.c additions ESTIMATE +0.4 KB |
| RAM, ON | the blob (3.2 to 11.7 KB a map, SUBTITLE_BLOB.md ESTIMATE) + 1,280 B rows when a row loads; the row pak (10.7 / 13.2 KB) only during the load |
| VRAM | 0 when the text is ASCII (English usually); 16 KB with a row (PT-BR, RU) |
| AICA | 0 |
| Per frame with a line | 2 lines x up to ~60 glyphs x 2 quads + the speaker: about 265 quads, 1,060 TR vertices, 2 headers (atlas, row); nothing without a line |

**KOS path:** `pvr_dr_target` / `pvr_dr_commit` store-queue direct render to the TR list (as hud.c text_draw), one `pvr_prim` header per texture; `pvr_txr_load_ex` PVR_TXRLOAD_4BPP (KOS twiddles) for the row, once per level.
**SH4ZAM:** no math beyond the HUD's own screen scale (adds and multiplies of the quad corners, as text_draw); the lookup is an integer binary search, no SH4ZAM equivalent.

## Boot checks (needs boot)

#397: a baked scene (THEATRE, a campaign cutscene) opens the map's blob after each scene BSP load and runs the hold in its own loop (`play_campaign_scene`); before, only the level load opened it. Boot: THEATRE with SUBTITLES ON, a `SUBS: N lines` row after the scene load.

Lines appear with the voice; a stop (a cutscene skip, a script's sound stop) clears them; the pause freezes a hold and shows no line; cutscenes show no speaker name; a10 HEAP after load still >= 2,048 KB with SUBTITLES ON; RU: `VRAM LEDGER: subtitle font 16 KB` and no UPFAIL.

Tests: `tests/test_subtitles.py` (host build of the reader on made-up blobs, every check above, the lookup against `subtitle_blob.lookup`, the wrap; the hook, level wiring and rows by source and bake).
