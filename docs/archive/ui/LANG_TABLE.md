# F-LANG-TABLE: the player-visible text by language

Her order 2026-11-13 (via Lead; issue #327): language pick, PT-BR first, full menu localisation and subtitles. Design D (Lead 2026-11-13, replaces the
T(STR_id) table of phase 1 patches A / B): the English literals stay at their sites, the menu asks for the text where it draws it. English output is
byte for byte the old one; no PT text, no menu row, no HUD font change yet.

## How it works

- `src/lang.c` / `src/lang.h`: `lang_hook` is NULL while English; `lang_tr(en)` then hands `en` back. Another language: `lang_use(table, size)` checks a
  baked table and points the hook at a lookup: FNV-1a 32 of the English text (`lang_trc(ctx, en)`: of ctx, 0x1F, en) and a binary search of the sorted
  index. A text not in the table, an empty text, a text already in the table's blob, and a text drawn while `lang_raw` > 0 pass through.
- Where the menu asks (no call site holds an id):
  - the sinks: `menu_draw_page` and `menu_draw_load_error` draw through `mw_lang_sink(s)` (menu_widgets.c), which puts `lang_tr` in front of the sink's
    text and width. English: the sink itself.
  - wrapped and cut text: `wrap` / `mw_text_fit` translate the whole text once, then draw the lines and the "..." cut raw (`lang_raw`).
  - composed text: every `snprintf` of the menu files is `lang_snprintf` (same arguments): the format and each `%s` argument go through `lang_tr`.
    English: `vsnprintf`, the same bytes. Conversions it walks: `s`; `d i u x X c` (with `l`); `f`; a `*` width or precision (tests/test_lang.py
    pins the menu's formats to that set).
  - a piece joined some other way: `LT(text)` (`strncat(binding, LT(" (HOLD)"), room)`).
- `src/lang_en.json`: what a translator works from, keyed by the English text (`text`, `files`, `ctx` for one English text with two meanings, `fmt`
  for a format, `level` for the part a level keeps). `python tools/lang_strings.py extract` writes it from the literals of `FILES` (menu.c,
  menu_draw.c, menu_widgets.c; a run of adjacent pieces and string macros is one text); `extract --check` fails when it is stale. A text is three
  letters in a row, or one two-letter word alone (ON, OK, NO, LT, `< ON >`; RU review 2026-11-13: ON stayed English); `lang_trc("ctx", "text")`
  is its own row at any length (the lore entry state READ: `ctx` state; the A hint READ stays plain).
- A count is a whole phrase per number, never a glued "s" (Russian agrees by number: Parity 2026-11-13): `n == 1 ? "%u track" : "%u tracks"`
  (track, block, bot), each its own key; the score to win is a key per unit (`"%u kills"`, captures, laps, min) inside `"%s, %s, %s"`. A language
  with no agreement form writes the unit first (`"ТРЕКОВ: %u"`): one `%u`, the bake's format check holds.
- `python tools/lang_strings.py bake IN.json OUT [--lang L]`: a translation `{"lang"?, "strings": [{"text", "ctx"?, "tr"}]}` to the table
  `lang_use` reads ("DCLT", count, blob size, `{u32 hash, u16 offset, u8 flags, u8 pad}` sorted by hash, the texts). The texts are in the
  language's single-byte code page (`CODEPAGES`: pt-br Latin-1, ru CP1251; `--lang`, else the file's `lang`, else pt-br); a letter the page has
  not stops the build. Not UTF-8: Gouache's RU table is 68,930 B of text in UTF-8, past the cap, and 39,024 B in CP1251 (26,512 B left). The build stops on a hash collision among the
  English keys (give one a `ctx`), a text the English list has not, a language with no code page, a format whose `%` conversions differ, texts past 65,536 B in all (the bake
  line prints the margin left; `lang_use` refuses a bigger blob too).
- The table holds hashes, not the English: the runtime checks only the hash. A drawn text that is not an English key (a player name, a number, a
  text from a file outside `FILES`) and hashes to a key's hash gets that key's translation. The bake refuses a collision between English keys only;
  a 32-bit hash over 1,426 keys makes a stray hit about 1 in 3 million per such text (ESTIMATE).
- HALOCFG byte 364 (`SETTINGS_SIZE_LANG`, size 365, one VMU block): the `lang_t` code. A shorter save, or a code with no table, reads English.
  main.c calls `lang_set(menu.language)` after `settings_load`.

## Russian on the disc (H3, Lead 2026-11-13)

- `LANG_RU` = 2. `lang_probe` (boot) offers a language when `/cd/lang_<code>.bin` and its menu font are on the disc (opens, reads nothing).
- The table is in RAM only while a menu or pause page is up: `lang_set` / the title's font sync read it, `release_menu_buffers` frees it
  before every load ("language table" owner), the pause reads it again over its own fonts and frees it on close. A read needs the file +
  2,048 KB free (`LANG_RAM_FLOOR`); refused: English text, one line `LANG: lang_ru.bin not loaded (..)`, not asked again until the close.
  Pause fonts refused (the Halo fonts have no Cyrillic): no table, English text.
- The menu / pause pak follows the language (`lang_dossier_pak`): Russian `dossier_fonts_ru.pak` (by CP1251 byte), else `dossier_fonts.pak`.
  The title swaps it when LANGUAGE changes. LANGUAGE shows only off a level (`!campaign_active`, her order 2026-11-13): no switch in game.
- Names in themselves in both paks: Latin-1 0x80..0x85 hold Р У С К И Й (РУССКИЙ), CP1251 0x80 holds the Ê of PORTUGUÊS (`lang_name`).
- Exo 2 at 17 / 15 / 11 px beside Saira 17 / 14 / 11: x-height equal on all rows, cap equal at 14 / 11; at 17 px the hinted cap is 13 to 12.
- Cost: RU menu +49.6 KB (table), pak 39.2 KB (Latin 42.5); RU pause +49.6 + 39.2 KB; gameplay resident 0; VRAM 40 KB as Latin; disc +88 KB.

## SETTINGS rows (patch S, her go 2026-11-13; Lead call: hidden on an English-only disc)

- `lang_offered` (a bit per `lang_t` the disc has a table for, English always) and `lang_subtitle_data` (baked subtitles on the disc) decide the
  rows. LANGUAGE shows past English only; SUBTITLES shows past English or with subtitle data. Both first on the hub (`SROW_LANGUAGE`,
  `SROW_SUBTITLES`). With English only and no subtitles neither row exists: the menu is the English bytes (dump + pixels vs f4f48620).
- LANGUAGE: the offered languages, each named in itself (`lang_name`: ENGLISH, PORTUGUES with the circumflex), LEFT / RIGHT / A step and wrap,
  `lang_set` at once. Codes are stable: `LANG_PT_BR` = 1. A code without a loaded table reads English text.
- SUBTITLES: HALOCFG byte 365 (`SETTINGS_SIZE_SUBS`, size 366, VMU 128 + 366 = 494 B, one block): 0 follows the language (ON past English, OFF
  in English: Gouache), 1 OFF, 2 ON. Flipping it stores the pick. RESTORE ALL DEFAULTS sets 0 and keeps LANGUAGE. Nothing draws subtitles yet:
  the row stores the choice.
- Bytes 364 and 365 are packed outside `PVR_FX_SUBSET` (before S, byte 364 was packed only on the campaign SH4DER link, so an MP ELF save
  dropped the LANGUAGE to English); every ELF writes both.
- Proof: the English dump and PPM shots with the rows hidden equal f4f48620 and c79888f3; the source put-back proof is the hook patch's (D1),
  S adds menu code.
- Cost (sh-elf-gcc -O2 vs D1): campaign +0.9 KB (menu_draw +448, menu +216, lang +173, settings +92), MP +0.7 KB; VRAM / AICA 0; per frame 0.

## D2: a table per use (Lead 2026-11-13)

Four tables a language, each its own file and its own 65,536 B cap; English has none (0 resident, the literals stay).

| table | holds | file | in memory | English keys / bytes |
|---|---|---|---|---|
| M | menu and pause pages (menu.c, menu_draw.c, menu_widgets.c; controls.c and map.c names too) | `lang_<code>.bin` | only while a page is up | 1,380 / 33,778 B |
| H | HUD, prompts, control names, level toasts, map names (hud_game.c, controls.c, controls_ui.h, map.c, musicstream.c, credits headers, level.c sites) | `lang_<code>_hud.bin` | with the level | 215 / 2,755 B |
| T | the map's tag text (levels\\<map>\\ hmt, custom object names, the map's help screen) | `<map>/lang_<code>.bin` | with the level | 222 / 9,219 B, a map 136 - 2,440 B |
| F | FIREFIGHT (firefight*.h, ff_*.h, level.c LB sites) | `lang_<code>_ff.bin` | a FIREFIGHT level only | 1,274 / 26,677 B |
| O | OUTPOST (outpost_*.h / .c, level.c LB sites) | `lang_<code>_op.bin` | OUTPOST only | 792 / 30,818 B |

- B split in two: OUTPOST and FIREFIGHT as one table were 56,043 B English, a translation (x1.15) past the cap; one mode at a time, one file read.
- Sites: hud.c's text sink and both width calls look up `LH(text)` (H, T, F / O: the HUD font's letters, never M's). A format of a level file goes
  through the table before the numbers: `LH` / `LB` / `LA` (LA every table loaded: controls.c's names show in the menu and the HUD). A whole text
  that was the format (`snprintf(b, n, "TEXT")`) is `snprintf(b, n, "%s", LB("TEXT"))`: a translation is never read as a format.
- `lang_level_find` / `lang_any_find` (lang.c) are declared weak in lang.h, no data in the header: a host test without lang.c reads English; mingw
  names an object's weak aliases after its first global, so a header global broke the link (`.weak.ffa_slot_id.lang_level_hook` twice) and a COFF weak
  definition in several objects read a wrong address at -O2.
- level.c: `lang_level_open(map_root(), mode)` after the load beside the subtitles, before the HEAP row (each table keeps 2,048 KB free or is not
  read: English, one line a level); `lang_level_close()` in unload_assets. Off until step 2 (`LANG_LEVEL_GLYPHS { 0, 0, 0 }`: the HUD atlas is ASCII
  and the n tilde only): nothing is read in a level yet. MP: never.
- OUTPOST draws on menu pages (main.c, menu.c, menu_draw.c), not in a level: O goes with the menu table (D2b). main.c draw_menu asks
  `lang_menu_mode_open(LANG_MODE_OUTPOST)` while a page from PAGE_OUTPOST to PAGE_OP_FIELDOPS is up, any other page frees it; it is read into slot B
  only beside the menu table, never over a level's own B (the FIREFIGHT pause), with the 2,048 KB floor; refused: English, one line
  ("LANG: lang_<code>_op.bin not loaded (..): English OUTPOST text"), not asked again until the pages close; not on the disc: silent.
  lang_table_release (before every load) counts and frees it with M.
- T (tools/lang_tags.py -> src/tag_text_en.json, from the built maps' tags.pak + tagindex.bin; `--check` compares): the keys are the strings the runtime
  looks up. A hud message's text piece, a line each (draw_runs hands the sink one line; a piece around a button icon is its own key, the translator sees
  "kind": "run"); the pause objective whole (hud_game_message_text: LH after objective_lines); the help screen as its template (hud_help.c
  hud_help_template: the tokens kept as written, the Banshee sentence already this port's; LH between template and expand; a translation keeps the same
  %name tokens, the bake refuses one that does not; each token's words through LA); an item line before its count (hud_game_item: LH before the %d
  split, one %d kept); a custom object name, a pickup's weapon after "Picked up ", an icon text. ui\\ tags are the same text in every map: H (+120 rows,
  2,368 B English); levels\\<map>\\ and the map's help: T, baked per map by stage_map (stage_lang_map), no file while a translation has none of the
  map's rows. The tag authors' placeholders ("<something should go here>", "<need a string>") are no rows. Still under the level gate (nothing read).
- English-only by design: the VMU hint (controls_hint_text: the VMU font has no accents, vmu_bio_hint_text reads "HOLD "), the HUD's read-failure
  line (a LANG DEV region). The pause SAVE result line takes its warning colour from `pause_save_failed`, not from the English "not saved".
- The list (tools/lang_strings.py): `blob` per row (M if absent); whole files (`BLOB_FILES`, `BLOB_GLOBS`, minus `BLOB_SKIP` names / callsigns);
  level.c only at `LH` / `LB` sites and lines marked `/* LANG H */` / `/* LANG B */`; credits only the `H()` headers; `/* LANG DEV BEGIN */` ..
  `/* LANG DEV END */` regions (DEBUG, COMPARE, TOOLS, SH4DER / LENS, START POINT, VMU dev screens, the test-image rows) are in no table;
  not text in a level table: a path, a file name, a tag identifier, an alphabet. A header's text macro joins a run in any file ("by John"
  MW_HARD_SPACE_S "Brooks." is one key; was two fragments that never matched); a literal after another macro is a tag path's piece. `restore`
  drops the marks, the wrappers and the `"%s", LB(...)` form: the English view of every hooked file is the tip's but for the open / close lines.
- The translator's order: M and H first, F and O last; the rows still to do per table: `python tools/lang_strings.py blobs` and the rows absent
  from `src/lang_<code>.json` (2026-11-13: PT and RU M 107, H 85, F 1,221, O 647, by first table). The dev / fragment rows left both tables
  (169, plus the two shadow-note fragments joined).
- O2 (the translator's OUTPOST questions, Parity 2026-11-13): one English text with two meanings in two tables ("QUIET" the log level in M and the
  OUTPOST voice in O; "CLOSE" the menu button in M and the affinity tier in O) takes a row with `"blob": "O"` in `src/lang_<code>.json`: that table's
  own text, it wins over the plain row in O and is in no other table; the bake refuses a `blob` that is not one letter of the text's tables. On the
  OUTPOST pages (`lang_menu_mode` set) the menu lookup asks O before M; the OUTPOST scenes (LB) read H, T, B as before, so O's own row wins there too.
- The OUTPOST opening and its readers (level_outpost_intro / _reader / _reader_doc) run with the menu tables released: each opens H and O for the
  scene (`lang_level_open(NULL, LANG_MODE_OUTPOST)`: no map, no T) and closes them before hud_shutdown; under the level gate like a level.
- The opening's lines are looked up as templates (LB before the fill: `{TAG}`, `{SIR}` and the four pick fields stay in the key); a pick line is one
  row whose four fields are split by " | " (the extractor keeps spaced pipes as text; a bare `|` is still a code); `{SIR}` reads LB("sir") /
  LB("ma'am"); the chat's `%I` word is the roster word through LB, lower-cased with the code page's capitals (oct_lower: Latin-1 0xC0-0xDE but 0xD7,
  CP1251 0xC0-0xDF and 0xA8).

## Tests (tests/test_lang.py)

- json = sources; every key a literal (or run, or `lang_trc` site) of each file it names; no two keys share a hash; bake refusals; the code page
  (CP1251 bytes, Cyrillic in a Latin-1 table refused, the cap); the context rows; two-letter words in, two-letter formats out; every menu
  `snprintf` is `lang_snprintf`; the formats' conversions; restore round trip; byte 364.
- tests/lang_test.c: English passes untouched (pointer, snprintf bytes); a table answers by hash and ctx; its own and raw text pass; a bad table
  (magic, size, order) leaves English; `lang_snprintf` through the table, cut like snprintf.
- tests/menu_overlap_test.c with `-DMENU_LANG=1` and `LANG_TABLE=<table>`: through a table that maps every text to itself, the menu's every rect,
  text and glow (campaign, MP, MP OpenCE: 507,209 / 1,291,317 / 1,320,885 texts) are the English bytes, and no drawn text the table holds skipped the
  lookup (MISS: 0).
- `LANG_PROVE_BASE=<commit before the hooks>` (per patch): that commit's own src draws the same dump and the same PPM shots (both themes), and the
  hooked files put back (`lang_strings.py restore`: `lang_snprintf` -> `snprintf`, `LT(x)` -> `x`, the include) equal its files but for the two sink
  lines and the two `strncat` lines.

## Coverage (pseudo-locale, 2026-11-13)

A table that marks every word: of 1,426 keys the host harness draws 769. Drawn text still English: 489, nearly all text from files outside `FILES`
(controls.c button names, outpost / firefight bios and contracts, map and track names, level.c rows). Next: add those files to `FILES` (the sinks
already translate whole texts from any file); the disc prompt, loading screen and HUD draw outside the menu sinks and need their own hook.

## Cost (measured, sh-elf-gcc -O2, against staging c79888f3)

| | campaign ELF | MP ELF |
|---|---|---|
| lang.o (hook, lang_tr, lang_snprintf 0.7 KB, table lookup and check 0.5 KB) | 1,321 B (+876) | 1,321 B (-51) |
| menu_widgets.o (sink proxy, wrap / fit entries) | +476 B | +476 B |
| menu_draw.o (lang_snprintf calls replace inlined snprintf) | -424 B | -264 B |
| menu.o, disc_prompt.o, loading.o (phase 1 sites back to literals) | +181 B | +1,293 B |
| bss / data | +28 B | +28 B |
| total resident | +1.1 KB | +1.5 KB |

VRAM 0, AICA 0. English per frame: no lookup (NULL hook; one load and branch per text in wrap / fit).

Another language (ESTIMATE until a PT table exists, PT text 1.25x English): the full table 57 KB (front end); the part a level keeps (the pause and
what SETTINGS opens: 232 keys) 7.7 KB English, about 9 KB PT. Lookups: 95 per frame mean, 355 worst (OUTPOST CODEX), 146 worst in the pause; host
21 ns each; SH-4 about 2 us each (hash 7 instructions a byte, 11 search steps), so about 0.7 ms a frame worst, 0.3 ms in the pause.

## OpenCE (DEPARTURE)

OpenCE has no string table. A language is a whole map folder chosen by the Xbox language (cache/cache_files.c:559 `cache_files_map_directory`:
maps_de, maps_fr, maps_es, maps_it; no PT, no JP), whose tags (`unicode_string_list`, `hud_message_text`) carry the text. The engine's own menu text
is in those tags too. Sound tags carry `subtitle_data` (sound/sound_definitions.h:91), which no OpenCE code reads. Our menu text is C literals (our
menus are not OpenCE's), so the table is ours; the tag text (HUD messages, objectives, chapter titles) keeps its bake and needs a per-language bake.

## FIREFIGHT chat and codex (F2, Lead go 2026-11-13)

- A bot line is looked up when it enters the log (ffc_push: LB), then the OUTPOST swaps run on the translation: the TAG for the player's Chief
  (a translation's article is no clue, PT "O Chief caiu" is the player; when the English line names the legend, "the Chief" / "Master Chief", its
  translation is left alone), the language's "sir" word for a female player (ffc_sir_words: EN sir / ma'am, PT senhor / senhora; a language with no
  row swaps nothing). The log keeps 0xA0-0xFF (the code page's letters), never a control byte.
- The wheel's echo line is the wedge's words in the player's language, lower case in the code page (ffc_lower).
- The codex cards (OUTPOST CODEX, FIREFIGHT bots) and the OUTPOST talk log: codex_wrap looks the whole field up and wraps the translation; its lines are
  pieces (drawn raw), a field title is a key of its own.
- Typed chat keywords stay English (Lead call 2026-11-13: the input scheme; a word list per language is a later feature).

## HUD letters (O3, Lead VRAM yes, Gouache look 2026-11-13)

- English keeps Halo's 256 x 128 HUD atlas (ASCII + ñ), byte for byte. PT-BR and RU make a 256 x 256 atlas at hud_init (16 x 21 cells, baseline
  17: Halo's LARGE Latin-1 capitals reach 17 px): ASCII + Halo's own Latin-1 0xA0-0xFF (PT-BR), or ASCII + Exo 2 Cyrillic from `/cd/hud_fonts_ru.pak`
  (RU: А-я, Ё ё, « », the em dash; LARGE Exo 700 em 17, SMALL 600 em 13, caps 12 / 10 px to Halo's 13 / 10, track 0; a LARGE letter wider than
  a cell takes two; 1 px between a Cyrillic letter and Halo's punctuation after it). Digits, Latin and the other marks stay Halo's.
- The level's tables are read only when that atlas was made (`lang_hud_glyphs`): a refused atlas (VRAM under 64 KB + 96 KB reserve, heap under
  64 KB + 2,048 KB, no RU pak) leaves English text and one serial line. The OUTPOST scenes open their tables after hud_init.
- VRAM: +32 KB for PT / RU (64 KB for the two atlases, English 32 KB); RU with the subtitle row +48 KB over English. The VRAM LEDGER row
  "hud language atlas" gives the free VRAM after it.
