/* The player-visible text by language (her order 2026-11-13, issue #327: PT-BR first, then the full menu and subtitles). Design D (Lead 2026-11-13): the
 * English literals stay at their sites, the code English runs is the code it ran; the menu's sinks (menu_widgets.c mw_lang_sink, wrap, fit) and LT() at a
 * composed text ask lang_tr(en). English: lang_hook is NULL and lang_tr hands the text back. Another language: lang.c points the hook at a lookup of a
 * baked table (tools/lang_strings.py bake: FNV-1a of the English text, sorted, the build fails on a collision), read from the disc.
 * DEPARTURE (F-LANG-TABLE): OpenCE has no string table; a language is a whole map folder per Xbox language (cache/cache_files.c:559
 * cache_files_map_directory: maps_de / fr / es / it) whose tags (unicode_string_list, hud_message_text) carry the text. The Dreamcast has one disc and
 * no PT folder in CE, so the table is ours; the tag text keeps its own bake. */
#ifndef DCE_LANG_H
#define DCE_LANG_H

#include <stddef.h>
#include <stdint.h>

typedef enum { LANG_EN, LANG_PT_BR, LANG_RU, LANG_COUNT } lang_t;   /* HALOCFG byte 364 (SETTINGS_SIZE_LANG) holds this code: stable across builds, a new language takes the next one */
static inline int lang_included(int lang) { return lang >= 0 && lang < LANG_COUNT; }   /* a code this image has a table for; any other saved code reads English */

extern const char *(*lang_hook)(const char *ctx, const char *en);   /* NULL while English */
extern int lang_raw;                       /* > 0: the text reaching a sink is already in the language (a wrapped line, a cut "..." text): no lookup */
const char *lang_tr(const char *en);       /* the text in the language in use (English: en itself) */
const char *lang_trc(const char *ctx, const char *en);   /* the same with a context key: one English text, two meanings (the row's "ctx" in src/lang_en.json) */
int lang_snprintf(char *buf, size_t n, const char *fmt, ...) __attribute__((format(printf, 3, 4)));   /* the menu's snprintf: fmt and each %s argument through
                                           lang_tr (a composed text's pieces); the bake keeps a format's % conversions in order. English: vsnprintf */
#define LT(text) lang_tr(text)             /* a piece composed without lang_snprintf: strncat(b, LT(" (HOLD)"), room) */

#define LANG_MAGIC 0x544c4344u   /* "DCLT" */
typedef struct { uint32_t hash; uint16_t off; uint8_t flags; uint8_t pad; } lang_key_t;   /* the bake's index row, sorted by hash; flags: LANG_KEY_LEVEL */
#define LANG_KEY_LEVEL 1u   /* drawn in a level too (the pause, the HUD): the part a level keeps */
uint32_t lang_hash(const char *ctx, const char *en);   /* FNV-1a 32 of ctx, 0x1F, en (en alone without ctx): the bake's key */
int lang_use(const void *table, size_t size);   /* a baked table in memory: 0 and the hook on, -1 (and English) when it is not one */
void lang_set(int lang);   /* LANG_EN, or an offered language (its table read now, lang_table_open); anything else: English */
int lang_get(void);
extern unsigned lang_offered;            /* a bit per lang_t this disc has a table for; English (bit 0) always. The SETTINGS LANGUAGE row shows past English only */
extern uint8_t lang_subtitle_data;       /* the disc carries baked subtitles: the SUBTITLES row shows */
const char *lang_name(int lang);         /* the language's name in itself (never looked up) */
int lang_step(int lang, int dir);        /* the next (dir 1) or previous (-1) offered language, wrapping */
/* H3: the disc side. A language is offered when its table (/cd/lang_<code>.bin, tools/assets/build_map.py bakes src/lang_<code>.json) and its menu font are on the
 * disc. The table is in memory only while a menu or pause page is up (never in gameplay: release_menu_buffers frees it before every load). */
void lang_probe(void);                   /* boot: lang_offered from the disc's files (opens them, reads nothing) */
int lang_table_open(void);               /* the language in use's table into memory and the hook on: 0, or -1 and English text (one serial line; asked again only
                                           after lang_table_close / lang_set). English: 0, nothing read */
void lang_table_close(void);             /* the table freed and English text; the language in use stays */
size_t lang_table_release(void);         /* menu_buffers owner: lang_table_close, the bytes it freed */
const char *lang_dossier_pak(void);      /* the menu / pause Saira pak of the language in use: Russian has its own (Cyrillic, CP1251 map) */

#endif
