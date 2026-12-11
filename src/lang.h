/* The player-visible text by language (2026-11-13, issue #327: PT-BR first, then the full menu and subtitles). Design D (Lead 2026-11-13): the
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

typedef enum { LANG_EN, LANG_PT_BR, LANG_RU, LANG_FR, LANG_IT, LANG_DE, LANG_JA, LANG_EL, LANG_COUNT } lang_t;   /* HALOCFG byte 364 (SETTINGS_SIZE_LANG) holds this code: stable across builds, a new language takes the next one */
/* THE SWITCH (2026-11-17, boot: Greek and Japanese garbled on hardware): a bit per lang_t that is off for now. Every table, font, test and tool stays in the tree;
 * set to 0 and rebuild to bring them back (tools/lang_strings.py disabled_codes reads this line: the stage and verify_build_inputs follow it). */
#ifndef LANG_DISABLED_MASK
#define LANG_DISABLED_MASK ((1u << LANG_JA) | (1u << LANG_EL))
#endif
static inline int lang_included(int lang) { return lang >= 0 && lang < LANG_COUNT && !(LANG_DISABLED_MASK >> lang & 1u); }   /* a code this image has a table for; any other saved code reads English */

extern const char *(*lang_hook)(const char *ctx, const char *en);   /* NULL while English */
extern int lang_raw;                       /* > 0: the text reaching a sink is already in the language (a wrapped line, a cut "..." text): no lookup */
const char *lang_tr(const char *en);       /* the text in the language in use (English: en itself) */
const char *lang_trc(const char *ctx, const char *en);   /* the same with a context key: one English text, two meanings (the row's "ctx" in src/lang_en.json) */
int lang_snprintf(char *buf, size_t n, const char *fmt, ...) __attribute__((format(printf, 3, 4)));   /* the menu's snprintf: fmt and each %s argument through
                                           lang_tr (a composed text's pieces); the bake keeps a format's % conversions in order. English: vsnprintf */
#define LT(text) lang_tr(text)             /* a piece composed without lang_snprintf: strncat(b, LT(" (HOLD)"), room) */

/* D2 (Lead 2026-11-13): the level's text. Four tables a language: M the menu (above), H the HUD / prompts / controls / map names (with the level), T the
 * map's tag text (hmt, ustr: with the level, <map>/lang_<code>.bin), B the mode's: FIREFIGHT or OUTPOST (only in that mode; two files, each under the cap). hud.c's text sink and the LH / LB sites
 * look in H, T and B only (the HUD font draws what they hold; the menu table's letters are the Saira paks'). lang.c's two lookups are declared weak here
 * (no data in this header: mingw names an object's weak aliases after its first global), so a file that draws HUD text links without lang.c (the host
 * tests): absent, the text itself. English: the text itself, the code English runs is the code it ran. */
#ifndef LANG_C
__attribute__((weak))
#endif
const char *lang_level_find(const char *en);   /* H, T, B (the HUD's text sink, LH / LB) */
#ifndef LANG_C
__attribute__((weak))
#endif
const char *lang_any_find(const char *en);     /* every table loaded: controls.c's names show in the menu and in the HUD (LA) */
#ifdef LANG_C
static inline const char *lang_lh(const char *en) { return en ? lang_level_find(en) : en; }
static inline const char *lang_la(const char *en) { return en ? lang_any_find(en) : en; }
#else
static inline const char *lang_lh(const char *en) { return en && lang_level_find ? lang_level_find(en) : en; }
static inline const char *lang_la(const char *en) { return en && lang_any_find ? lang_any_find(en) : en; }
#endif
#define LH(text) lang_lh(text)   /* a level text of the H table (tools/lang_strings.py SITE_FILES reads the literal) */
#define LB(text) lang_lh(text)   /* the same, the mode's table (FIREFIGHT or OUTPOST) */
#define LA(text) lang_la(text)

#define LANG_MAGIC 0x544c4344u   /* "DCLT" */
typedef struct { uint32_t hash; uint16_t off; uint8_t flags; uint8_t pad; } lang_key_t;   /* the bake's index row, sorted by hash; flags: LANG_KEY_LEVEL */
#define LANG_KEY_LEVEL 1u   /* drawn in a level too (the pause, the HUD): the part a level keeps */
uint32_t lang_hash(const char *ctx, const char *en);   /* FNV-1a 32 of ctx, 0x1F, en (en alone without ctx): the bake's key */
enum { LANG_BLOB_M, LANG_BLOB_H, LANG_BLOB_T, LANG_BLOB_B, LANG_BLOBS };
int lang_use(const void *table, size_t size);   /* a baked table in memory: 0 and the hook on, -1 (and English) when it is not one */
int lang_use_blob(int blob, const void *table, size_t size);   /* the same for one of the four (lang_use: LANG_BLOB_M); NULL: that one off */
void lang_mission(int on);               /* 2026-11-16: no language change in a mission (VRAM / RAM: a language's HUD atlas and tables are sized at load; ja glyph pool): level.c sets it after a load (every mode), unload_assets clears it */
int lang_locked(void);                   /* 1 in a mission: lang_set refuses, the SETTINGS LANGUAGE row is hidden and ignored */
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
int lang_table_open_paused(void);        /* #522: the same inside a pause, against LANG_PAUSE_FLOOR (the game is frozen; the pause font pak was gated on the full floor first) */
void lang_table_close(void);             /* the table freed and English text; the language in use stays */
size_t lang_table_release(void);         /* menu_buffers owner: lang_table_close, the bytes it freed */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* A match load reads the menu table once and holds it out of its slot. lang_table_open puts it in
 * for the pause (no disc read), lang_table_close takes it out again. 0, or -1 refused (English in
 * the pause, never read in play). */
int lang_table_hold(void);
/* Match end: the held table freed, its bytes returned; lang_table_open reads the disc again. */
size_t lang_table_unhold(void);
#endif
const char *lang_dossier_pak(void);      /* the menu / pause Saira pak of the language in use: Russian has its own (Cyrillic, CP1251 map) */
enum { LANG_PAUSE_PAK_NONE, LANG_PAUSE_PAK_PAUSE, LANG_PAUSE_PAK_SETTINGS, LANG_PAUSE_PAK_CONTROLS, LANG_PAUSE_PAK_VIDEO, LANG_PAUSE_PAK_WIDE, LANG_PAUSE_PAKS };   /* the pause's page groups (level.c pause_pak_group) */
const char *lang_pause_pak(int group);   /* the pak the pause page group draws with: Japanese has a small one per group (ja_pause.pak, ja_settings.pak, ja_controls.pak, ja_video.pak, ja_wide.pak: tools/assets/ja_pause_paks.py) and none for a page outside them (English); the other languages: lang_dossier_pak */
int lang_dossier_changed(const char **loaded);   /* #431: 1 when the pak in use is not *loaded (a LANGUAGE switch to or from any language with its own pak); *loaded takes it */
enum { LANG_MODE_CAMPAIGN, LANG_MODE_FIREFIGHT, LANG_MODE_OUTPOST, LANG_MODE_MULTIPLAYER };   /* lang_level_open's mode: which B file (lang_<code>_ff.bin, lang_<code>_op.bin; a match lang_<code>_mp.bin, MULTIPLAYER ELF only) */
/* D2: the level's tables, read after the level's load (before the HEAP row): H, T (map_dir/lang_<code>.bin), B for a FIREFIGHT or OUTPOST mode. Each keeps
 * 2,048 KB free after it or is not read (English text, one serial line a level). Only for a language whose letters the HUD font draws (LANG_LEVEL_GLYPHS:
 * none yet, step 2 brings the accent atlas); English: nothing. Returns the tables read. */
int lang_level_open(const char *map_dir, int mode);   /* map_dir NULL: no map, no T (the OUTPOST opening and readers: H and O) */
void lang_level_close(void);             /* unload_assets: H, T, B freed, the level hook off */
void lang_hud_glyphs(int on);            /* O3: hud.c's atlas holds the language's letters (hud_init 1, a refused atlas or hud_shutdown 0): lang_level_open reads only then */
size_t lang_free_ram(void);              /* the heap's free bytes (level.c sys_free_ram's number); the host build: no guard */
#include "ram_floor.h"
#define LANG_RAM_FLOOR RAM_FLOOR   /* the gameplay floor (ram_floor.h): a table never takes the heap below it */
#define LANG_PAUSE_FLOOR (LANG_RAM_FLOOR - 128u * 1024u)   /* #522: a pause's table (at most 64 KB) after the pause font pak (at most 48 KB, gated on LANG_RAM_FLOOR + 64 KB): never refused for the few KB the pak took */
/* D2b: the OUTPOST table is the menu's (OUTPOST draws on menu pages): LANG_MODE_OUTPOST reads /cd/lang_<code>_op.bin beside the menu table (only with it,
 * 2,048 KB free after it, never over a level's B: the pause of a FIREFIGHT level keeps its own), any other mode frees it. Refused: English text, one
 * serial line, not asked again until the pages close. lang_table_close / lang_table_release free it too. Returns 0, or -1 refused. */
int lang_menu_mode_open(int mode);
/* #344: the OUTPOST story translated (/cd/lang_<code>_story.bin, tools/assets/outpost_story.py story_bytes_lang; the same image as outpost_story.bin), the whole file in a
 * malloc'ed buffer the caller frees, 2,048 KB kept free after it. NULL (silent): English in use, no menu table open (its font draws the letters), not on the disc, RAM short;
 * the caller reads outpost_story.bin. lang_level_text: a scene after hud_init draws the language's letters (lang_level_open's rule): the reader takes the translation only then. */
void *lang_story_load(size_t *size);
int lang_level_text(void);

#endif
