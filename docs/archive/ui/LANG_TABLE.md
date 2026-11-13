# F-LANG-TABLE: the player-visible text table

Her order 2026-11-13 (via Lead; issue #327): language pick, PT-BR first, full menu localisation and subtitles. Phase 1 is the English table only: no PT text, no
menu row, no HUD font change, English output byte for byte the old one.

## What is there (phase 1)

- `src/lang.h` / `src/lang.c`: `str_id_t` (STR_<id>), `T(id)` (one load from `lang_table`), `lang_set` / `lang_get`, `lang_t` (LANG_EN only).
- `src/lang_en.json`: the list, in enum order. Each row: `id`, `c` (the C literal exactly as the source held it), `text` (what it reads, Latin-1),
  `file` (the source that uses it). `src/lang_en.inc` is GENERATED from it: `python tools/lang_strings.py gen`.
- HALOCFG byte 364 (`SETTINGS_SIZE_LANG`, size 364 -> 365, one VMU block still: 128 + 365 = 493 B): optional, no version step. It holds the stable
  `lang_t` code. A shorter save, or a code this image has no table for (`lang_included()`), reads English. RESTORE DEFAULTS and RESTORE ALL DEFAULTS do not touch it. main.c calls `lang_set(menu.language)`
  after `settings_load`. The FLASHLIGHT keys of a save are read when the save reaches `SETTINGS_SIZE_GRADE` (it was `SETTINGS_SIZE`, which grew past
  them: a 361-363 B save from an intermediate build read the default keys).

## Migrating a file (one patch per file or a few)

1. `python tools/lang_strings.py scan src/<file>.c`: candidates (literals with three letters, outside comments, #include and printf calls).
2. For each player-visible literal: a row in `src/lang_en.json` (`c` copied exactly, adjacent pieces too), the call site becomes `T(STR_<id>)`.
   A static table of literals becomes a table of `str_id_t` (or a `str_id_t` field) read through `T()` at the use: `restore` puts those back too
   (`STR_id` entry -> literal, `T(expr)` -> `expr`, `str_id_t` -> `const char *`), so the source proof covers tables. A table read in another file
   moves with that file's patch. `#include "lang.h"` goes with the other project includes (never inside an `#if`, never after `discio_route.h`).
   A row whose code sits inside an `#if` carries that condition as `"if"` (gen wraps it): the MP ELF's text stays out of the campaign table. The
   ids of a build are that build's; a later language's disc table is written per ELF from the same json.
3. `python tools/lang_strings.py gen`.
4. Proof: `python -m unittest tests.test_lang` (menu dump and pixels, table against literals) and
   `LANG_PROVE_BASE=<commit before the patch> python -m unittest tests.test_lang.SourceProofTests` (every migrated file put back equals that commit).
   A static table turned into ids does not restore textually: the menu dump / pixel tests carry that file.
5. Every host harness that compiles a migrated file links `src/lang.c` too.

## OpenCE (DEPARTURE)

OpenCE has no string table. A language is a whole map folder chosen by the Xbox language (cache/cache_files.c:559 `cache_files_map_directory`:
maps_de, maps_fr, maps_es, maps_it; no PT, no JP), whose tags (`unicode_string_list`, `hud_message_text`) carry the text. The engine's own menu text
is in those tags too. Sound tags carry `subtitle_data` (sound/sound_definitions.h:91), which no OpenCE code reads. Our menu text is C literals (our
menus are not OpenCE's), so the table is ours; the tag text (HUD messages, objectives, chapter titles) keeps its bake and needs a per-language bake.

## Cost (measured, sh-elf-gcc 15.2 -O2, phase 1 patch A)

lang.o 148 B; loading.c +127 B, disc_prompt.c -68 B, settings.c +32 B, main.c +16 B code and +4 B bss (menu_t's language byte): about +255 B RAM.
VRAM 0, AICA 0, per frame 0 (T is one load and an index).

Patch B (menu.c: VMU screen names and notes, the MULTIPLAYER failure pop-ups, the save-failed line, 34 rows): campaign ELF +65 B (lang.o +305, menu.o -240), MP ELF -120 B (lang.o +1232, menu.o -1352).
