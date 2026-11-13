/* The player-visible text by language (her order 2026-11-13: PT-BR first, then the full menu and subtitles). Phase 1: English only, compiled in, byte for
 * byte the old literals: src/lang_en.json is the list (id, text, file), tools/lang_strings.py writes src/lang_en.inc from it, and a migrated call site reads
 * T(STR_<id>) where it held the literal. A later language is a table of the same ids read from the disc; a missing one shows English.
 * DEPARTURE (F-LANG-TABLE): OpenCE has no string table; a language is a whole map folder per Xbox language (cache/cache_files.c:559
 * cache_files_map_directory: maps_de / fr / es / it) whose tags (unicode_string_list, hud_message_text) carry the text. The Dreamcast has one disc and
 * no PT folder in CE, so the table is ours; the tag text keeps its own bake. */
#ifndef DCE_LANG_H
#define DCE_LANG_H

typedef enum {
#define STR(id, text) STR_##id,
#include "lang_en.inc"
#undef STR
    STR_COUNT
} str_id_t;

typedef enum { LANG_EN, LANG_COUNT } lang_t;   /* HALOCFG byte 364 (SETTINGS_SIZE_LANG) holds this code: stable across builds, a new language takes the next one */
static inline int lang_included(int lang) { return lang >= 0 && lang < LANG_COUNT; }   /* a code this image has a table for; any other saved code reads English */

extern const char *const *lang_table;   /* the language in use: lang_en until lang_set picks another */
extern const char *const lang_en[STR_COUNT];
static inline const char *T(str_id_t id) { return lang_table[id]; }
void lang_set(int lang);   /* LANG_EN or a loaded language; anything else: English */
int lang_get(void);

#endif
