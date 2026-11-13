/* lang.h: the language in use and its baked table (tools/lang_strings.py bake). English needs neither: the hook stays NULL. */
#include "lang.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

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

const char *lang_name(int lang) {
    static const char *const names[LANG_COUNT] = { "ENGLISH", "PORTUGU\xCA" "S" };   /* each in itself, Latin-1 ("PORTUGUES" with the circumflex) */
    return names[lang_included(lang) ? lang : LANG_EN];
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

void lang_set(int lang) {
    lang_now = lang_included(lang) && lang != LANG_EN && (lang_offered >> lang & 1u) && lang_keys ? lang : LANG_EN;   /* phase 1: English is the only language; a code with no table reads English */
    if (lang_now == LANG_EN) lang_hook = NULL;
}

int lang_get(void) { return lang_now; }
