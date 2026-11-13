/* lang.h: the language in use and its baked table (tools/lang_strings.py bake). English needs neither: the hook stays NULL. */
#include "lang.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

static const lang_key_t *lang_keys;
static const char *lang_blob, *lang_blob_end;
static uint32_t lang_count;
static int lang_now = LANG_EN;
unsigned lang_offered = 1u << LANG_EN;
uint8_t lang_subtitle_data;

const char *lang_name(int lang) {   /* each in itself, in the codes of the pak in use (tools/assets/convert_fonts.py LATIN_NAME_GLYPHS, RU_NAME_GLYPHS) */
    static const char *const latin[LANG_COUNT] = { "ENGLISH", "PORTUGU\xCA" "S", "\x80\x81\x82\x82\x83\x84\x85" };   /* Latin-1; РУССКИЙ in 0x80..0x85 */
    static const char *const cyrillic[LANG_COUNT] = { "ENGLISH", "PORTUGU\x80" "S", "\xD0\xD3\xD1\xD1\xCA\xC8\xC9" };   /* CP1251; the Ê in 0x80 */
    return (lang_now == LANG_RU ? cyrillic : latin)[lang_included(lang) ? lang : LANG_EN];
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

static const char *lang_find(const char *ctx, const char *en) {
    if (!en[0] || (en >= lang_blob && en < lang_blob_end)) return en;   /* empty, or already this language's text */
    const uint32_t h = lang_hash(ctx, en);
    uint32_t lo = 0, hi = lang_count;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) >> 1;
        if (lang_keys[mid].hash < h) lo = mid + 1; else hi = mid;
    }
    return lo < lang_count && lang_keys[lo].hash == h ? lang_blob + lang_keys[lo].off : en;
}

int lang_use(const void *table, size_t size) {
    const uint32_t *w = table;
    lang_hook = NULL;
    lang_keys = NULL;
    if (!table || size < 12 || w[0] != LANG_MAGIC) return -1;
    const uint32_t count = w[1], blob = w[2];
    if ((size_t)12 + (size_t)count * sizeof(lang_key_t) + blob != size || !blob || blob > 0x10000u || ((const char *)table)[size - 1]) return -1;
    const lang_key_t *keys = (const lang_key_t *)(w + 3);
    for (uint32_t i = 0; i < count; i++)
        if (keys[i].off >= blob || (i && keys[i].hash <= keys[i - 1].hash)) return -1;   /* in the blob; sorted, no two alike (the bake refuses a collision) */
    lang_keys = keys;
    lang_count = count;
    lang_blob = (const char *)(keys + count);
    lang_blob_end = lang_blob + blob;
    lang_hook = lang_find;
    return 0;
}

/* The disc side (H3). Codes in lang_t order; English has no file. */
static const char *const lang_files[LANG_COUNT] = { NULL, "/cd/lang_pt.bin", "/cd/lang_ru.bin" };
static void *lang_owned;   /* the table lang_table_open read; lang_use may also point at a caller's (the host tests) */
static size_t lang_owned_size;
static uint8_t lang_refused;   /* lang_table_open failed: not asked again until a close or a lang_set (one serial line per open) */
#define LANG_RAM_FLOOR (2048u * 1024u)   /* the gameplay rule: a map keeps 2 MB free; a table never takes it below (as menu_sink_hud.c DOSSIER_RAM_FLOOR) */

static size_t lang_free_ram(void) {   /* = sys_free_ram (level.c), the LOADRAM rows' number; the host build has no guard */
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
        const int now = lang_now;
        lang_now = l;   /* lang_dossier_pak of that language */
        if (lang_on_disc(lang_files[l]) && lang_on_disc(lang_dossier_pak())) lang_offered |= 1u << l;
        lang_now = now;
    }
    /* F-SUBTITLES: the disc has baked lines when the first map has a blob in any language (src/level.c subtitles_level_open reads each map's own) */
    lang_subtitle_data = (uint8_t)(lang_on_disc("/cd/a10/subtitles_en.bin") || lang_on_disc("/cd/a10/subtitles_pt_br.bin") || lang_on_disc("/cd/a10/subtitles_ru.bin"));
}

void lang_table_close(void) {
    lang_hook = NULL;
    lang_keys = NULL;
    free(lang_owned);
    lang_owned = NULL;
    lang_owned_size = 0;
    lang_refused = 0;
}

size_t lang_table_release(void) {
    const size_t bytes = lang_owned_size;
    lang_table_close();
    return bytes;
}

int lang_table_open(void) {
    if (lang_now == LANG_EN) return 0;
    if (lang_owned) return 0;
    if (lang_refused) return -1;
    const char *path = lang_files[lang_now];
    FILE *f = fopen(path, "rb");
    long size = -1;
    const char *why = "missing";
    void *data = NULL;
    if (f && !fseek(f, 0, SEEK_END)) size = ftell(f);
    if (f && size > 12 && size <= 12 + 8 * 0x2000 + 0x10000) {   /* a table: header, keys, at most a 64 KB blob */
        why = "RAM short";
        if (lang_free_ram() >= (size_t)size + LANG_RAM_FLOOR && !fseek(f, 0, SEEK_SET) && (data = malloc((size_t)size))) {
            why = "bad table";
            if (fread(data, 1, (size_t)size, f) != (size_t)size || lang_use(data, (size_t)size)) { free(data); data = NULL; }
        }
    }
    if (f) fclose(f);
    if (!data) {
        lang_hook = NULL;
        lang_refused = 1;
        printf("LANG: %s not loaded (%s, RAM %lu KB free): English text\n", path + 4, why, (unsigned long)(lang_free_ram() / 1024));
        return -1;
    }
    lang_owned = data;
    lang_owned_size = (size_t)size;
    return 0;
}

const char *lang_dossier_pak(void) { return lang_now == LANG_RU ? "/cd/dossier_fonts_ru.pak" : "/cd/dossier_fonts.pak"; }

void lang_set(int lang) {
    const int was = lang_now;
    lang_now = lang_included(lang) && lang != LANG_EN && (lang_offered >> lang & 1u) ? lang : LANG_EN;   /* a code with no table on the disc reads English */
    if (lang_now != was || lang_now == LANG_EN) lang_table_close();
    lang_table_open();   /* English: nothing */
}

int lang_get(void) { return lang_now; }
