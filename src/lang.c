/* lang.h: the language in use and its baked table (tools/lang_strings.py bake). English needs neither: the hook stays NULL. */
#define LANG_C   /* lang.h: this file defines lang_level_find / lang_any_find */
#include "lang.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dce_mem.h"
#ifdef _arch_dreamcast
#include <kos.h>
#include <kos/mm.h>
#include <malloc.h>
#endif
#include "discio_route.h"   /* last: fopen / fread read the disc through discio, as font.c */

/* NULL hook = English: the text passes untouched */
const char *(*lang_hook)(const char *ctx, const char *en);
int lang_raw;
const char *lang_tr(const char *en) { return lang_hook && !lang_raw && en ? lang_hook(NULL, en) : en; }
const char *lang_trc(const char *ctx, const char *en) { return lang_hook && en ? lang_hook(ctx, en) : en; }
/* the menu's snprintf: the format and each %s argument in the language in use (a composed text's pieces: "< %s >", " (HOLD)"); English is vsnprintf */
int lang_snprintf(char *buf, size_t n, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int total = 0;
    if (!lang_hook || lang_raw) { total = vsnprintf(buf, n, fmt, ap); va_end(ap); return total; }
    for (fmt = lang_tr(fmt); *fmt;) {
        if (*fmt != '%' || fmt[1] == '%') {   /* a plain character, or %% */
            if ((size_t)total + 1 < n) buf[total] = *fmt;
            total++;
            fmt += *fmt == '%' ? 2 : 1;
            continue;
        }
        char spec[24];   /* one conversion, the ones the menu's formats use: s; d i u x X c (l: long); f; a * width or precision */
        size_t k = 0;
        int is_long = 0, r;
        spec[k++] = *fmt++;
        while (*fmt && !strchr("diuxXcsf", *fmt) && k < sizeof spec - 12) {
            if (*fmt == '*') { k += (size_t)snprintf(spec + k, sizeof spec - k, "%d", va_arg(ap, int)); fmt++; continue; }   /* the number in the spec */
            is_long |= *fmt == 'l';
            spec[k++] = *fmt++;
        }
        if (!*fmt) break;
        spec[k++] = *fmt;
        spec[k] = 0;
        const size_t room = (size_t)total < n ? n - (size_t)total : 0;
        char *at = buf + (n - room);
        const char conv = *fmt++;
        r = conv == 's' ? snprintf(at, room, spec, lang_tr(va_arg(ap, const char *))) : conv == 'f' ? snprintf(at, room, spec, va_arg(ap, double))
          : is_long ? snprintf(at, room, spec, va_arg(ap, long)) : snprintf(at, room, spec, va_arg(ap, int));
        if (r > 0) total += r;
    }
    va_end(ap);
    if (n) buf[(size_t)total < n ? (size_t)total : n - 1] = 0;
    return total;
}

typedef struct {
    const lang_key_t *keys;
    const char *blob, *blob_end;
    uint32_t count;
    void *owned;   /* read from the disc (freed on close); a caller's table (the host tests) is not */
    size_t owned_size;
} lang_slot_t;
static lang_slot_t lang_slots[LANG_BLOBS];
static int lang_now = LANG_EN;
unsigned lang_offered = 1u << LANG_EN;
uint8_t lang_subtitle_data;

/* #431 (her idea, Scholar's table 2026-12-04): the LANGUAGE row names every language in the language in use, in the codes of its own pak, so no pak needs another script's
 * letters (the old names were each in itself: EL came out as Latin bytes in the Greek pak). The row order never changes, so a player finds their own by its place.
 * Codes: Latin-1 (EN PT-BR FR IT DE), CP1251 (RU), CP1253 (EL), ja2 pairs (JA: tools/lang_strings.py JA_NAME_CHARS fixes the ids, 0x80 | id >> 7, 0x80 | id & 0x7F). */
const char *lang_name(int lang) {
    static const char *const names[LANG_COUNT][LANG_COUNT] = {
        { "ENGLISH", "PORTUGUESE", "RUSSIAN", "FRENCH", "ITALIAN", "GERMAN", "JAPANESE", "GREEK" },   /* EN: ENGLISH PORTUGUESE RUSSIAN FRENCH ITALIAN GERMAN JAPANESE GREEK */
        { "INGL\xCAS", "PORTUGU\xCAS", "RUSSO", "FRANC\xCAS", "ITALIANO", "ALEM\xC3O", "JAPON\xCAS", "GREGO" },   /* PT: INGLÊS PORTUGUÊS RUSSO FRANCÊS ITALIANO ALEMÃO JAPONÊS GREGO */
        { "\xC0\xCD\xC3\xCB\xC8\xC9\xD1\xCA\xC8\xC9", "\xCF\xCE\xD0\xD2\xD3\xC3\xC0\xCB\xDC\xD1\xCA\xC8\xC9", "\xD0\xD3\xD1\xD1\xCA\xC8\xC9", "\xD4\xD0\xC0\xCD\xD6\xD3\xC7\xD1\xCA\xC8\xC9", "\xC8\xD2\xC0\xCB\xDC\xDF\xCD\xD1\xCA\xC8\xC9", "\xCD\xC5\xCC\xC5\xD6\xCA\xC8\xC9", "\xDF\xCF\xCE\xCD\xD1\xCA\xC8\xC9", "\xC3\xD0\xC5\xD7\xC5\xD1\xCA\xC8\xC9" },   /* RU: АНГЛИЙСКИЙ ПОРТУГАЛЬСКИЙ РУССКИЙ ФРАНЦУЗСКИЙ ИТАЛЬЯНСКИЙ НЕМЕЦКИЙ ЯПОНСКИЙ ГРЕЧЕСКИЙ */
        { "ANGLAIS", "PORTUGAIS", "RUSSE", "FRAN\xC7" "AIS", "ITALIEN", "ALLEMAND", "JAPONAIS", "GREC" },   /* FR: ANGLAIS PORTUGAIS RUSSE FRANÇAIS ITALIEN ALLEMAND JAPONAIS GREC */
        { "INGLESE", "PORTOGHESE", "RUSSO", "FRANCESE", "ITALIANO", "TEDESCO", "GIAPPONESE", "GRECO" },   /* IT: INGLESE PORTOGHESE RUSSO FRANCESE ITALIANO TEDESCO GIAPPONESE GRECO */
        { "ENGLISCH", "PORTUGIESISCH", "RUSSISCH", "FRANZ\xD6SISCH", "ITALIENISCH", "DEUTSCH", "JAPANISCH", "GRIECHISCH" },   /* DE: ENGLISCH PORTUGIESISCH RUSSISCH FRANZÖSISCH ITALIENISCH DEUTSCH JAPANISCH GRIECHISCH */
        { "\x80\x83\x80\x82", "\x80\x84\x80\x85\x80\x86\x80\x87\x80\x85\x80\x82", "\x80\x88\x80\x89\x80\x8A\x80\x82", "\x80\x8B\x80\x94\x80\x95\x80\x96\x80\x82", "\x80\x97\x80\x98\x80\x99\x80\x8A\x80\x82", "\x80\x9A\x80\x97\x80\x9B\x80\x82", "\x80\x80\x80\x81\x80\x82", "\x80\x9C\x80\x99\x80\x89\x80\x9D\x80\x82" },   /* JA: 英語 ポルトガル語 ロシア語 フランス語 イタリア語 ドイツ語 日本語 ギリシャ語 */
        { "\xC1\xC3\xC3\xCB\xC9\xCA\xC1", "\xD0\xCF\xD1\xD4\xCF\xC3\xC1\xCB\xC9\xCA\xC1", "\xD1\xD9\xD3\xC9\xCA\xC1", "\xC3\xC1\xCB\xCB\xC9\xCA\xC1", "\xC9\xD4\xC1\xCB\xC9\xCA\xC1", "\xC3\xC5\xD1\xCC\xC1\xCD\xC9\xCA\xC1", "\xC9\xC1\xD0\xD9\xCD\xC9\xCA\xC1", "\xC5\xCB\xCB\xC7\xCD\xC9\xCA\xC1" },   /* EL: ΑΓΓΛΙΚΑ ΠΟΡΤΟΓΑΛΙΚΑ ΡΩΣΙΚΑ ΓΑΛΛΙΚΑ ΙΤΑΛΙΚΑ ΓΕΡΜΑΝΙΚΑ ΙΑΠΩΝΙΚΑ ΕΛΛΗΝΙΚΑ */
    };
    return names[lang_now][lang_included(lang) ? lang : LANG_EN];
}

int lang_step(int lang, int dir) {
    for (int i = 1; i <= LANG_COUNT; i++) {
        const int l = ((lang + dir * i) % LANG_COUNT + LANG_COUNT) % LANG_COUNT;
        if (lang_offered >> l & 1u) return l;
    }
    return LANG_EN;
}

uint32_t lang_hash(const char *ctx, const char *en) {
    uint32_t h = 2166136261u;
    if (ctx) {
        while (*ctx) { h ^= (uint8_t)*ctx++; h *= 16777619u; }
        h ^= 0x1Fu; h *= 16777619u;
    }
    while (*en) { h ^= (uint8_t)*en++; h *= 16777619u; }
    return h;
}

static int lang_in_any(const char *s) {   /* already a table's text (a translated piece passed on): never looked up again */
    for (int b = 0; b < LANG_BLOBS; b++)
        if (lang_slots[b].keys && s >= lang_slots[b].blob && s < lang_slots[b].blob_end) return 1;
    return 0;
}

static const char *slot_find(const lang_slot_t *t, uint32_t h) {
    uint32_t lo = 0, hi = t->count;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) >> 1;
        if (t->keys[mid].hash < h) lo = mid + 1; else hi = mid;
    }
    return lo < t->count && t->keys[lo].hash == h ? t->blob + t->keys[lo].off : NULL;
}

static const char *find_in(int first, const char *ctx, const char *en) {
    if (!en[0] || lang_in_any(en)) return en;   /* empty, or already this language's text */
    const uint32_t h = lang_hash(ctx, en);
    for (int b = first; b < LANG_BLOBS; b++) {
        const char *t = lang_slots[b].keys ? slot_find(&lang_slots[b], h) : NULL;
        if (t) return t;
    }
    return en;
}
static uint8_t lang_menu_mode, lang_menu_refused;   /* D2b: the mode table the menu read into B (LANG_MODE_OUTPOST), 0 none; the mode refused */
static const char *lang_find(const char *ctx, const char *en) {   /* the menu sinks: every table; on the OUTPOST pages its table first (O2: "QUIET" is OUTPOST's word there) */
    if (lang_menu_mode && en[0] && lang_slots[LANG_BLOB_B].keys && !lang_in_any(en)) {
        const char *t = slot_find(&lang_slots[LANG_BLOB_B], lang_hash(ctx, en));
        if (t) return t;
    }
    return find_in(LANG_BLOB_M, ctx, en);
}
static uint8_t lang_level_on, lang_any_on;   /* a level table / any table in memory */
const char *lang_level_find(const char *en) { return lang_level_on ? find_in(LANG_BLOB_H, NULL, en) : en; }   /* the HUD: H, T, B (the HUD font's letters) */
const char *lang_any_find(const char *en) { return lang_any_on ? find_in(LANG_BLOB_M, NULL, en) : en; }

static void lang_hooks(void) {
    int any = 0, level = 0;
    for (int b = 0; b < LANG_BLOBS; b++) {
        any |= lang_slots[b].keys != NULL;
        level |= b != LANG_BLOB_M && lang_slots[b].keys != NULL;
    }
    lang_hook = any ? lang_find : NULL;
    lang_level_on = (uint8_t)level;
    lang_any_on = (uint8_t)any;
}

int lang_use_blob(int blob, const void *table, size_t size) {
    const uint32_t *w = table;
    if (blob < 0 || blob >= LANG_BLOBS) return -1;
    lang_slot_t *t = &lang_slots[blob];
    t->keys = NULL;
    lang_hooks();
    if (!table || size < 12 || w[0] != LANG_MAGIC) return -1;
    const uint32_t count = w[1], bytes = w[2];
    if (count > (size - 12) / sizeof(lang_key_t) || (size_t)12 + (size_t)count * sizeof(lang_key_t) + bytes != size || !bytes || bytes > 0x10000u || ((const char *)table)[size - 1]) return -1;
    const lang_key_t *keys = (const lang_key_t *)(w + 3);
    for (uint32_t i = 0; i < count; i++)
        if (keys[i].off >= bytes || (i && keys[i].hash <= keys[i - 1].hash)) return -1;   /* in the blob; sorted, no two alike (the bake refuses a collision) */
    t->keys = keys;
    t->count = count;
    t->blob = (const char *)(keys + count);
    t->blob_end = t->blob + bytes;
    lang_hooks();
    return 0;
}

int lang_use(const void *table, size_t size) { return lang_use_blob(LANG_BLOB_M, table, size); }

/* The disc side (H3). Codes in lang_t order; English has no file. */
static const char *const lang_files[LANG_COUNT] = { NULL, "/cd/lang_pt.bin", "/cd/lang_ru.bin", "/cd/lang_fr.bin", "/cd/lang_it.bin", "/cd/lang_de.bin", "/cd/lang_ja.bin", "/cd/lang_el.bin" };
static const char *const lang_codes[LANG_COUNT] = { "en", "pt", "ru", "fr", "it", "de", "ja", "el" };   /* the file names' code: lang_<code>_hud.bin, <map>/lang_<code>.bin, lang_<code>_ff.bin / _op.bin */
/* D2: a language whose letters the HUD font draws: only then the level reads H, T, B. O3: PT-BR and RU, when hud_init made their atlas (lang_hud_glyphs). */
#ifndef LANG_LEVEL_GLYPHS
#define LANG_LEVEL_GLYPHS { 0, 1, 1, 1, 1, 1, 1, 1 }   /* ja (6): the pool draws it once ja_level_glyphs_open made the file (lang_hud_glyphs); campaign only */
#endif
static const uint8_t lang_level_glyphs[LANG_COUNT] = LANG_LEVEL_GLYPHS;
static uint8_t lang_refused;   /* lang_table_open failed: not asked again until a close or a lang_set (one serial line per open) */
static uint8_t lang_hud_ok;   /* O3: hud.c's atlas holds the language's letters (lang_hud_glyphs from hud_init / hud_shutdown) */
void lang_hud_glyphs(int on) { lang_hud_ok = on != 0; }

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
unsigned char ram_floor_match;   /* ram_floor.h: 1 while a match runs (level.c) */
#endif

size_t lang_free_ram(void) {   /* = sys_free_ram (level.c), the LOADRAM rows' number; the host build has no guard */
#ifdef _arch_dreamcast
    struct mallinfo mi = mallinfo();
    uintptr_t heap_end = (uintptr_t)mm_sbrk(0);
    size_t heap_top = _arch_mem_top - THD_KERNEL_STACK_SIZE;
    return mi.fordblks + (heap_end < heap_top ? heap_top - heap_end : 0);
#else
    return (size_t)-1;
#endif
}

static int lang_on_disc(const char *path) {
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (f) fclose(f);
    return f != NULL;
}

void lang_probe(void) {
    lang_offered = 1u << LANG_EN;
    for (int l = LANG_EN + 1; l < LANG_COUNT; l++) {
        /* left out of the image (LANG_DISABLED_MASK): never offered */
        if (!lang_included(l))
            continue;
        const int now = lang_now;
        lang_now = l;   /* lang_dossier_pak of that language */
        if (lang_on_disc(lang_files[l]) && lang_on_disc(lang_dossier_pak())) lang_offered |= 1u << l;
        lang_now = now;
    }
    /* F-SUBTITLES: the disc has baked lines when the first map has a blob in any language (src/level.c subtitles_level_open reads each map's own) */
    lang_subtitle_data = (uint8_t)(lang_on_disc("/cd/a10/subtitles_en.bin") || lang_on_disc("/cd/a10/subtitles_pt_br.bin") || lang_on_disc("/cd/a10/subtitles_ru.bin") || lang_on_disc("/cd/a10/subtitles_fr.bin") || lang_on_disc("/cd/a10/subtitles_it.bin") || lang_on_disc("/cd/a10/subtitles_de.bin") || (lang_included(LANG_JA) && lang_on_disc("/cd/a10/subtitles_ja.bin")) || (lang_included(LANG_EL) && lang_on_disc("/cd/a10/subtitles_el.bin")));
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* A match's menu table (M), read at its load and held to its end. It sits in its slot only while
 * the pause is up, so the HUD's words in play stay as without it. held_on: a match asked for it,
 * so its pause never reads the disc (a refused table stays English there). */
static void *lang_held;
static size_t lang_held_size;
static uint8_t lang_held_on;
#endif

static void slot_close(int blob) {
    lang_slot_t *t = &lang_slots[blob];
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (t->owned != lang_held)
#endif
    free(t->owned);
    dce_memset(t, 0, sizeof *t);
    lang_hooks();
}

static void lang_menu_mode_close(void) {
    if (lang_menu_mode) slot_close(LANG_BLOB_B);
    lang_menu_mode = lang_menu_refused = 0;
}

void lang_table_close(void) {
    lang_menu_mode_close();
    slot_close(LANG_BLOB_M);
    lang_refused = 0;
}

size_t lang_table_release(void) {
    size_t bytes = lang_slots[LANG_BLOB_M].owned_size;
    if (lang_menu_mode)
        bytes += lang_slots[LANG_BLOB_B].owned_size;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (lang_slots[LANG_BLOB_M].owned == lang_held)
        bytes -= lang_held_size;   /* counted once, by the unhold below */
#endif
    lang_table_close();
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    bytes += lang_table_unhold();
#endif
    return bytes;
}

/* One table from the disc into its slot, past the 2 MB floor. 0 read; 1 not on the disc (silent: a language may have no H / T / B); -1 refused (*why). */
static int slot_read_floor(int blob, const char *path, const char **why, size_t floor) {
    FILE *f = fopen(path, "rb");
    long size = -1;
    void *data = NULL;
    *why = "missing";
    if (!f) return 1;
    if (!fseek(f, 0, SEEK_END)) size = ftell(f);
    if (size > 12 && size <= 12 + 8 * 0x2000 + 0x10000) {   /* a table: header, keys, at most a 64 KB blob */
        *why = "RAM short";
        if (lang_free_ram() >= (size_t)size + floor && !fseek(f, 0, SEEK_SET) && (data = malloc((size_t)size))) {
            *why = "bad table";
            if (fread(data, 1, (size_t)size, f) != (size_t)size || lang_use_blob(blob, data, (size_t)size)) { free(data); data = NULL; }
        }
    }
    fclose(f);
    if (!data) return -1;
    lang_slots[blob].owned = data;
    lang_slots[blob].owned_size = (size_t)size;
    return 0;
}

static int slot_read(int blob, const char *path, const char **why) { return slot_read_floor(blob, path, why, LANG_RAM_FLOOR); }

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* A match's pause: the held copy goes in the M slot, no disc. 0, or -1 when none was held. */
static int held_to_slot(void) {
    if (!lang_held)
        return -1;
    if (lang_use_blob(LANG_BLOB_M, lang_held, lang_held_size))
        return -1;
    lang_slots[LANG_BLOB_M].owned = lang_held;
    lang_slots[LANG_BLOB_M].owned_size = lang_held_size;
    return 0;
}
#endif

static int table_open_floor(size_t floor) {
    if (lang_now == LANG_EN) return 0;
    if (lang_slots[LANG_BLOB_M].owned) return 0;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (lang_held_on) return held_to_slot();
#endif
    if (lang_refused) return -1;
    const char *path = lang_files[lang_now], *why;
    if (slot_read_floor(LANG_BLOB_M, path, &why, floor)) {
        lang_refused = 1;
        printf("LANG: %s not loaded (%s, RAM %lu KB free): English text\n", path + 4, why, (unsigned long)(lang_free_ram() / 1024));
        return -1;
    }
    return 0;
}

int lang_table_open(void) { return table_open_floor(LANG_RAM_FLOOR); }
int lang_table_open_paused(void) { return table_open_floor(LANG_PAUSE_FLOOR); }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
int lang_table_hold(void) {
    lang_table_unhold();
    /* The one read, at the match load; a refusal prints its row once, here. */
    const int r = table_open_floor(LANG_RAM_FLOOR);
    lang_slot_t *t = &lang_slots[LANG_BLOB_M];
    lang_held = t->owned;
    lang_held_size = t->owned_size;
    lang_held_on = 1;
    if (lang_held)
        slot_close(LANG_BLOB_M);   /* out of the slot; slot_close keeps the held bytes */
    return r;
}

size_t lang_table_unhold(void) {
    const size_t bytes = lang_held_size;
    if (lang_held && lang_slots[LANG_BLOB_M].owned == lang_held)
        slot_close(LANG_BLOB_M);
    free(lang_held);
    lang_held = NULL;
    lang_held_size = 0;
    lang_held_on = 0;
    return bytes;
}
#endif

int lang_menu_mode_open(int mode) {
    if (mode != LANG_MODE_OUTPOST) { if (lang_menu_mode || lang_menu_refused) lang_menu_mode_close(); return 0; }
    if (lang_menu_mode == mode) return 0;
    if (lang_menu_refused == mode) return -1;
    if (lang_now == LANG_EN || !lang_slots[LANG_BLOB_M].owned || lang_slots[LANG_BLOB_B].keys) return 0;   /* English; no menu table; a level's B */
    char path[40];
    const char *why;
    snprintf(path, sizeof path, "/cd/lang_%s_op.bin", lang_codes[lang_now]);
    const int r = slot_read(LANG_BLOB_B, path, &why);
    if (r < 0) {
        lang_menu_refused = (uint8_t)mode;
        printf("LANG: %s not loaded (%s, RAM %lu KB free): English OUTPOST text\n", path + 4, why, (unsigned long)(lang_free_ram() / 1024));
        return -1;
    }
    if (r == 0) lang_menu_mode = (uint8_t)mode;
    else lang_menu_refused = (uint8_t)mode;   /* not on the disc (no OUTPOST row translated yet): silent, not asked again */
    return 0;
}

void *lang_story_load(size_t *size) {
    if (lang_now == LANG_EN || !lang_slots[LANG_BLOB_M].owned) return NULL;
    char path[40];
    snprintf(path, sizeof path, "/cd/lang_%s_story.bin", lang_codes[lang_now]);
    FILE *f = fopen(path, "rb");
    long n = -1;
    void *data = NULL;
    if (!f) return NULL;
    if (!fseek(f, 0, SEEK_END)) n = ftell(f);
    if (n > 12 && n <= 256 * 1024 && lang_free_ram() >= (size_t)n + LANG_RAM_FLOOR && !fseek(f, 0, SEEK_SET) && (data = malloc((size_t)n)) && fread(data, 1, (size_t)n, f) != (size_t)n) { free(data); data = NULL; }
    fclose(f);
    if (data && size) *size = (size_t)n;
    return data;
}

int lang_level_text(void) { return lang_now != LANG_EN && lang_level_glyphs[lang_now] && lang_hud_ok; }

int lang_level_open(const char *map_dir, int mode) {
    lang_level_close();
    if (lang_now == LANG_EN || !lang_level_glyphs[lang_now] || !lang_hud_ok) return 0;   /* O3: refused atlas = English text, hud.c said so in its line */
    char path[3][64];
    snprintf(path[0], sizeof path[0], "/cd/lang_%s_hud.bin", lang_codes[lang_now]);
    snprintf(path[1], sizeof path[1], "%s/lang_%s.bin", map_dir ? map_dir : "/cd", lang_codes[lang_now]);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    snprintf(path[2], sizeof path[2], "/cd/lang_%s_%s.bin", lang_codes[lang_now], mode == LANG_MODE_OUTPOST ? "op" : mode == LANG_MODE_MULTIPLAYER ? "mp" : "ff");   /* a match: its own words in B */
#else
    snprintf(path[2], sizeof path[2], "/cd/lang_%s_%s.bin", lang_codes[lang_now], mode == LANG_MODE_OUTPOST ? "op" : "ff");
#endif
    const int blob[3] = { LANG_BLOB_H, LANG_BLOB_T, LANG_BLOB_B };
    int read = 0;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    for (int i = 0; i < (mode == LANG_MODE_FIREFIGHT || mode == LANG_MODE_OUTPOST || mode == LANG_MODE_MULTIPLAYER ? 3 : 2); i++) {
#else
    for (int i = 0; i < (mode == LANG_MODE_FIREFIGHT || mode == LANG_MODE_OUTPOST ? 3 : 2); i++) {
#endif
        if (i == 1 && !map_dir) continue;   /* O2: no map (the OUTPOST opening, a reader): no T */
        const char *why;
        const int r = slot_read(blob[i], path[i], &why);
        if (r < 0) {   /* one line a level: the first refusal stops the rest (English text, never a crash) */
            printf("LANG: %s not loaded (%s, RAM %lu KB free): English text this level\n", path[i], why, (unsigned long)(lang_free_ram() / 1024));
            lang_level_close();
            return 0;
        }
        read += r == 0;
    }
    return read;
}

void lang_level_close(void) {
    for (int b = LANG_BLOB_H; b < LANG_BLOBS; b++) slot_close(b);
    lang_menu_mode = lang_menu_refused = 0;   /* a menu OUTPOST table in B went with them */
}

const char *lang_dossier_pak(void) { return lang_now == LANG_RU ? "/cd/dossier_fonts_ru.pak" : lang_now == LANG_JA ? "/cd/dossier_fonts_ja.pak" : lang_now == LANG_EL ? "/cd/dossier_fonts_el.pak" : "/cd/dossier_fonts.pak"; }

const char *lang_pause_pak(int group) {
    static const char *const ja[LANG_PAUSE_PAKS] = { NULL, "/cd/ja_pause.pak", "/cd/ja_settings.pak", "/cd/ja_controls.pak", "/cd/ja_video.pak", "/cd/ja_wide.pak" };
    if (lang_now != LANG_JA) return lang_dossier_pak();
    return group > 0 && group < LANG_PAUSE_PAKS ? ja[group] : NULL;
}

int lang_dossier_changed(const char **loaded) {
    const char *pak = lang_dossier_pak();
    const int changed = !*loaded || strcmp(*loaded, pak) != 0;
    *loaded = pak;
    return changed;
}

static uint8_t lang_mission_on;
void lang_mission(int on) { lang_mission_on = on != 0; }
int lang_locked(void) { return lang_mission_on; }

void lang_set(int lang) {
    if (lang_mission_on) return;   /* a mission keeps the language it loaded with: every path (menu, debug, a saved byte) ends here */
    const int was = lang_now;
    lang_now = lang_included(lang) && lang != LANG_EN && (lang_offered >> lang & 1u) ? lang : LANG_EN;   /* a code with no table on the disc reads English */
    if (lang_now != was || lang_now == LANG_EN) { lang_table_close(); lang_level_close(); }
    lang_table_open();   /* English: nothing */
}

int lang_get(void) { return lang_now; }
