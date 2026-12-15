#include "subtitles.h"
#include "ja_glyphs.h"
#include "glyph_pool.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dce_mem.h"
#ifdef _arch_dreamcast
#include <kos.h>
#include <kos/mm.h>
#include <malloc.h>
#include "dialogue.h"
#include "font.h"
#include "hud.h"
#include "lang.h"
#include "twiddle4.h"
#include "vram_copy.h"
#include "discio_route.h"   /* last: fopen / fread read the disc through discio, as font.c */
#endif

#define HEAD 16u
#define ENTRY 8u

static unsigned rd16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* F-LANG-JA (#418): Japanese text is 2-byte characters (both bytes >= 0x80, tools/lang_strings.py encode_ja). While a pair width is set (subs_set_pair_advance, ja
 * only) a character is one pair, the wrap may break between any two characters, and a pair is never split; otherwise every byte is a character, the old code. */
static unsigned (*pair_advance)(unsigned char lead, unsigned char trail);
void subs_set_pair_advance(unsigned (*f)(unsigned char, unsigned char)) { pair_advance = f; }
static int is_pair(const char *p) { return pair_advance && (unsigned char)p[0] >= 0x80 && (unsigned char)p[1] >= 0x80; }
/* The fixed ja glyph ids (tools/lang_strings.py JA_NAME_CHARS): 12 、 13 。 14 ！ 15 ？ 16 」 17 ー 18 ・ 19 「. Kinsoku: no line starts with 12..18 and none ends with 19; a sentence ends at 13..15. */
static unsigned pair_id(const char *p) { return ((unsigned)((unsigned char)p[0] & 0x7Fu) << 7) | ((unsigned char)p[1] & 0x7Fu); }
static int ja_no_start(const char *p) { const unsigned id = pair_id(p); return id >= 12 && id <= 18; }
static int ja_no_end(const char *p) { return pair_id(p) == 19; }
static int ja_sentence_end(const char *p) { const unsigned id = pair_id(p); return id >= 13 && id <= 15; }
/* The advance of the character at p and its byte length (2 for a ja pair). */
static unsigned char_adv(const char *p, unsigned (*advance)(unsigned char), unsigned *len) {
    if (is_pair(p)) { *len = 2; return pair_advance((unsigned char)p[0], (unsigned char)p[1]); }
    *len = 1;
    return advance((unsigned char)*p);
}
/* The width of n bytes from p (n ends on a character boundary). */
static unsigned span_w(const char *p, unsigned n, unsigned (*advance)(unsigned char)) {
    unsigned w = 0, len;
    for (unsigned i = 0; i < n; i += len) w += char_adv(p + i, advance, &len);
    return w;
}

const char *subs_check(const uint8_t *blob, size_t size, int language, subs_blob_t *out) {
    if (!blob || size < HEAD || memcmp(blob, "DCSB", 4)) return "not a DCSB blob";
    if (blob[4] != 1) return "version is not 1";
    if (blob[5] != language) return "another language";
    const unsigned count = rd16(blob + 6), speakers = rd16(blob + 8);
    const uint32_t pool_size = rd32(blob + 12);
    if (rd16(blob + 10)) return "reserved field is not 0";
    if ((uint64_t)HEAD + 2u * speakers + (uint64_t)ENTRY * count + pool_size != size) return "size is not header + speakers + entries + pool";
    if (speakers >= SUBS_NO_SPEAKER) return "more than 254 speakers";
    const uint8_t *sp = blob + HEAD, *en = sp + 2u * speakers;
    const char *pool = (const char *)(en + ENTRY * count);
    if (pool_size && pool[pool_size - 1]) return "pool does not end in a NUL";   /* then every offset below pool_size has a NUL before the end */
    for (unsigned i = 0; i < speakers; i++)
        if (rd16(sp + 2 * i) >= pool_size) return "speaker offset past the pool";
    uint32_t last = 0;
    for (unsigned i = 0; i < count; i++) {
        const uint8_t *e = en + ENTRY * i;
        const uint32_t key = rd16(e) << 8 | e[2];
        if (e[2] >= SUBS_MAX_PERMS) return "permutation over 31";
        if (e[3] != SUBS_NO_SPEAKER && e[3] >= speakers) return "speaker index past the table";
        if (rd16(e + 4) >= pool_size) return "text offset past the pool";
        if (i && key <= last) return "entries not sorted by (clip, perm)";
        last = key;
    }
    uint8_t high = 0;
    for (uint32_t i = 0; i < pool_size && !high; i++) high = (uint8_t)pool[i] >= 0x80 && (uint8_t)pool[i] != SUBS_NBSP;   /* the non-breaking space needs no glyph: it alone never asks for the font row */
    *out = (subs_blob_t){ sp, en, pool, (uint16_t)count, (uint16_t)speakers, pool_size, high };
    return NULL;
}

int subs_find(const subs_blob_t *b, unsigned clip, unsigned perm, const char **text, const char **speaker, unsigned *hold_ms) {
    if (!b || !b->entries || clip > 0xFFFFu || perm >= SUBS_MAX_PERMS) return 0;
    const uint32_t key = clip << 8 | perm;
    unsigned lo = 0, hi = b->count;
    while (lo < hi) {   /* the blob's sort; no SH4ZAM equivalent: an integer search */
        const unsigned mid = lo + (hi - lo) / 2;
        const uint8_t *e = b->entries + ENTRY * mid;
        if ((uint32_t)(rd16(e) << 8 | e[2]) < key) lo = mid + 1; else hi = mid;
    }
    if (lo == b->count) return 0;
    const uint8_t *e = b->entries + ENTRY * lo;
    if ((uint32_t)(rd16(e) << 8 | e[2]) != key) return 0;
    *text = b->pool + rd16(e + 4);
    *speaker = e[3] == SUBS_NO_SPEAKER ? NULL : b->pool + rd16(b->speakers + 2u * e[3]);
    *hold_ms = rd16(e + 6) * 10u;
    return 1;
}

/* The wrap itself: up to SUBS_LINES lines from text, *rest the first byte not on them (the spaces and the one LF after the last line skipped). */
static unsigned wrap_from(const char *text, unsigned prefix_w, unsigned width, unsigned (*advance)(unsigned char), subs_line_t out[SUBS_LINES], const char **rest) {
    unsigned n = 0;
    const char *p = text;
    while (p && *p && n < SUBS_LINES) {
        const unsigned start_w = n ? 0 : prefix_w;
        const char *end = p, *fit = NULL;   /* fit: the end of the last word that fits */
        unsigned w = start_w, fit_w = start_w;
        for (;;) {
            const char *word = end;
            unsigned ww = w, len;
            if (is_pair(end)) {   /* ja: one character is a word: a line may break after it, but never before 、。！？」ー・ nor after 「 (they stay with their neighbour) */
                do { ww += char_adv(end, advance, &len); end += len; } while (is_pair(end) && (ja_no_start(end) || ja_no_end(end - 2)));
            }
            else while (*end && *end != ' ' && *end != '\n' && !is_pair(end)) ww += advance((unsigned char)*end++);
            if (fit && ww > width) { end = word; break; }   /* the word goes to the next line; a first word too long for a line stays (overflows) */
            fit = end; fit_w = w = ww;
            if (*end == ' ') { w += advance(' '); end++; }
            else if (!*end || *end == '\n' || !pair_advance) break;   /* a ja character or a run of letters follows with no space: the next token */
        }
        out[n++] = (subs_line_t){ p, (uint16_t)(fit - p), (uint16_t)fit_w };
        p = fit;
        while (*p == ' ') p++;
        if (*p == '\n') p++;
    }
    *rest = p;
    return n;
}

unsigned subs_wrap(const char *text, unsigned prefix_w, unsigned width, unsigned (*advance)(unsigned char), subs_line_t out[SUBS_LINES]) {
    const char *rest;
    return wrap_from(text, prefix_w, width, advance, out, &rest);
}

/* PAGES (#397 follow-up; Gouache's rules 2026-11-15). No SH4ZAM equivalent: byte scans and integer widths. */
static int word_gap(char c) { return c == ' ' || c == '\n'; }
/* The cut one word earlier: from `cut` (the end of a word) to the end of the word before it; `lo` when there is none. */
static const char *word_back(const char *lo, const char *cut) {
    while (cut > lo && !word_gap(cut[-1])) cut--;
    while (cut > lo && word_gap(cut[-1])) cut--;
    return cut;
}
/* The text from `cut` on is one short line: under half the width and no LF (it would be a last page that flashes by). */
static int short_tail(const char *cut, unsigned width, unsigned (*advance)(unsigned char)) {
    unsigned w = 0;
    while (*cut == ' ') cut++;
    if (!*cut) return 0;
    for (unsigned len; *cut; cut += len) {
        if (*cut == '\n') return 0;
        w += char_adv(cut, advance, &len);
        if (w * 2u >= width) return 0;
    }
    return 1;
}
/* A second line of one word takes the first line's last word, when that line has three or more, the break was the wrap's (no LF) and the two words fit the width. */
static void lone_word(subs_line_t out[SUBS_LINES], unsigned n, unsigned prefix_w, unsigned width, unsigned (*advance)(unsigned char)) {
    if (n != SUBS_LINES) return;
    for (unsigned i = 0; i < out[1].n; i++)
        if (out[1].s[i] == ' ') return;
    const char *const e0 = out[0].s + out[0].n, *ws = e0;
    unsigned gaps = 0;
    for (const char *q = out[0].s; q < e0; q++) gaps += *q == ' ' && q[1] != ' ';
    for (const char *q = e0; q < out[1].s; q++)
        if (*q == '\n') return;
    if (gaps < 2) return;
    while (ws > out[0].s && ws[-1] != ' ') ws--;
    const char *e = ws;
    while (e > out[0].s && e[-1] == ' ') e--;
    unsigned w0 = prefix_w, w1 = 0;
    const unsigned n1 = (unsigned)(out[1].s + out[1].n - ws);
    w1 = span_w(ws, n1, advance);
    if (w1 > width) return;   /* the two words would run past the box: the line stays as the wrap made it */
    out[1].n = (uint16_t)n1;
    out[1].s = ws;
    out[0].n = (uint16_t)(e - out[0].s);
    w0 += span_w(out[0].s, out[0].n, advance);
    out[0].w = (uint16_t)w0;
    out[1].w = (uint16_t)w1;
}
/* A sentence ends at q: . ! or ? (a closing quote or bracket may follow it) and then a gap. */
static int sentence_end(const char *lo, const char *q) {
    if (q <= lo || !word_gap(*q)) return 0;
    char c = q[-1];
    if ((c == '"' || c == '\'' || c == ')') && q - 1 > lo) c = q[-2];
    return c == '.' || c == '!' || c == '?';
}

static unsigned page_cut(const char *text, unsigned prefix_w, unsigned width, unsigned (*advance)(unsigned char), subs_line_t out[SUBS_LINES], const char **next) {
    const char *rest = text;
    unsigned n = wrap_from(text, prefix_w, width, advance, out, &rest);
    *next = rest;
    if (!n || !rest || !*rest) return n;   /* the text ends on this page */
    const char *const first = out[0].s, *const end = out[n - 1].s + out[n - 1].n;
    const char *floor = first;             /* a cut never leaves the page without its first word */
    while (*floor && !word_gap(*floor)) floor++;
    const char *cut = end;
    if (n == SUBS_LINES) {                 /* where the page stops, in Gouache's order (2026-11-15, v2) */
        const char *const l0 = out[0].s + out[0].n, *found = NULL;
        if (pair_advance)   /* ja: the last 。！？ of the second line (not at its very end): the page stops after it */
            for (const char *q = out[1].s; q < end;) {
                if (is_pair(q)) { if (ja_sentence_end(q) && q + 2 < end) found = q + 2; q += 2; } else q++;
            }
        for (const char *q = end - 1; q > out[1].s && !found; q--)   /* 1: a sentence end in the second line */
            if (sentence_end(first, q)) found = q;
        if (!found) {                      /* 2: a sentence end in the first line past SUBS_SENTENCE_PCT of the width: a one-line page */
            unsigned w = prefix_w;
            const char *prev = NULL;   /* ja: the character before q */
            for (const char *q = first; q <= l0; q++) {
                if (w * 100u >= width * SUBS_SENTENCE_PCT && (sentence_end(first, q) || (prev && ja_sentence_end(prev) && q < l0))) found = q;
                prev = is_pair(q) ? q : NULL;
                if (q < l0) { unsigned len; w += char_adv(q, advance, &len); q += len - 1; }
            }
        }
        if (!found) {                      /* 3: a comma, semicolon or colon in the second half of the second line */
            unsigned w = 0;
            for (const char *q = out[1].s; q < end; q++) {
                if (w * 2u >= width && q > out[1].s && word_gap(*q) && (q[-1] == ',' || q[-1] == ';' || q[-1] == ':')) found = q;
                { unsigned len; w += char_adv(q, advance, &len); q += len - 1; }
            }
        }
        if (found) cut = found;            /* 4: else the page fills */
    }
    if (n == SUBS_LINES && cut > out[0].s + out[0].n && short_tail(cut, width, advance)) cut = out[0].s + out[0].n;   /* v3: a last page under half a line: this page gives up its second line to it */
    if (cut > floor && cut[-1] >= '0' && cut[-1] <= '9') cut = word_back(floor, cut);   /* a number stays with the word after it (its unit) */
    if (cut == end) return n;
    if (cut <= out[0].s + out[0].n) n = 1;
    subs_line_t *l = &out[n - 1];
    unsigned w = n == 1 ? prefix_w : 0;
    l->n = (uint16_t)(cut - l->s);
    w += span_w(l->s, l->n, advance);
    l->w = (uint16_t)w;
    while (word_gap(*cut)) cut++;
    *next = cut;
    return n;
}

unsigned subs_page(const char *text, unsigned prefix_w, unsigned width, unsigned (*advance)(unsigned char), subs_line_t out[SUBS_LINES], const char **next) {
    const unsigned n = page_cut(text, prefix_w, width, advance, out, next);
    lone_word(out, n, prefix_w, width, advance);
    return n;
}

uint32_t subs_page_turn(uint32_t left_ms, size_t page_bytes, size_t rest_bytes) {
    if (!rest_bytes || page_bytes >= rest_bytes) return 0;   /* the last page holds to the end */
    return left_ms - (uint32_t)((uint64_t)left_ms * page_bytes / rest_bytes);
}

#ifdef _arch_dreamcast
/* The look (Gouache, final 2026-11-13): bottom centre, the last baseline at y 450, the block grows up; the HUD large font at its own size (k 1), the
 * bytes >= 0x80 from the language's row; text ~#F2EFE6 with a 1 px dark shadow (a second quad), no plate; the speaker in caps, HUD blue, two spaces
 * before the line, never in a cutscene. */
#define SUBS_BASELINE 450.0f
#define SUBS_TEXT 0xfff2efe6u
#define SUBS_SHADOW 0xa0000000u
#define SUBS_SPEAKER 0xff8fb8d8u   /* menu_widgets.h MW_TICK: CE HUD blue (Gouache) */
#define SUBS_PAL_BANK 29           /* hud.c HUD_PAL_BANK: entry n white at alpha n * 17, the row's linear coverage (convert_fonts.py packed 2) */
#define ROW_FIRST 0x80u
#define ROW_ATLAS_W 256u      /* the row atlas's width in texels: the pak's rows, the texture */
#define ROW_COPY_ALIGN 32u    /* the PVR DMA's source alignment */

typedef struct { uint16_t x, y; uint8_t w, h; int8_t ox, oy; uint8_t advance, pad; } row_glyph_t;   /* font.h font_glyph_t, the pak's 10 B row */

static uint8_t *blob;
static size_t blob_bytes;
static subs_blob_t subs;
static int language;
static row_glyph_t *row;           /* 128 glyphs, bytes 0x80..0xFF; advance 0 + w 0: none */
static uint8_t row_has[128];
static pvr_ptr_t row_tex;
static uint32_t row_vram;
static unsigned row_tex_h;
static pvr_poly_hdr_t row_header;
static int own_ja;                  /* subtitles.c opened the ja glyph file (ja_glyphs.c: the pool and the file are shared with the HUD text): it closes it */
static struct { uint32_t tag, left, turn; const char *text, *speaker, *page; uint8_t perm, on, timed; } line;   /* PAGES: page the one shown (NULL: not started), turn the hold left at which it ends (timed: set) */

static size_t free_ram(void) {   /* = sys_free_ram (level.c) and lang.c lang_free_ram: the LOADRAM rows' number */
    struct mallinfo mi = mallinfo();
    uintptr_t heap_end = (uintptr_t)mm_sbrk(0);
    size_t heap_top = _arch_mem_top - THD_KERNEL_STACK_SIZE;
    return mi.fordblks + (heap_end < heap_top ? heap_top - heap_end : 0);
}

static long file_size(const char *path) {
    FILE *f = fopen(path, "rb");
    long size = -1;
    if (f) { if (!fseek(f, 0, SEEK_END)) size = ftell(f); fclose(f); }
    return size;
}

static uint8_t *read_file(const char *path, size_t size) {
    FILE *f = fopen(path, "rb");
    uint8_t *data = f ? malloc(size) : NULL;
    if (data && fread(data, 1, size, f) != size) { free(data); data = NULL; }
    if (f) fclose(f);
    return data;
}

static unsigned row_advance(unsigned char c) { return row && row_has[c - ROW_FIRST] ? row[c - ROW_FIRST].advance : hud_large_advance(' '); }
static unsigned advance(unsigned char c) { return c == SUBS_NBSP ? hud_large_advance(' ') : c >= ROW_FIRST ? row_advance(c) : hud_large_advance(c); }   /* 0xA0: a space's width in every language (the Latin row's own 0xA0 is 3 px, the RU row has none) */

/* The twiddled row atlas copied by PVR DMA into a new VRAM block, and its header made.
   NULL when done, else why not (the block is freed and row_tex is NULL). */
static const char *row_upload(const uint8_t *pixels, uint32_t bytes, unsigned th) {
    row_tex = pvr_mem_malloc(bytes);
    if (!row_tex)
        return "VRAM";
    if (vram_copy(row_tex, pixels, bytes) != VRAM_COPY_DONE) {
        pvr_mem_free(row_tex);
        row_tex = NULL;
        return "VRAM copy";
    }
    pvr_poly_cxt_t ctx;
    const uint32_t format = PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(SUBS_PAL_BANK)
                            | PVR_TXRFMT_TWIDDLED;
    pvr_poly_cxt_txr(&ctx, PVR_LIST_TR_POLY, format, ROW_ATLAS_W, th, row_tex,
                     PVR_FILTER_BILINEAR);
    ctx.gen.culling = PVR_CULLING_NONE;
    ctx.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    ctx.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&row_header, &ctx);
    row_vram = bytes;
    row_tex_h = th;
    return NULL;
}

/* The row: DCFT, one font (convert_fonts.py subtitle_row): the bytes >= 0x80 only, packed 2
   (4 bit linear, low nibble first). Its atlas is twiddled from the pak into a RAM buffer and
   copied to VRAM; only the 128 glyph rows stay in RAM. */
static const char *row_load(const uint8_t *pak, size_t size, uint32_t vram_reserve) {
    if (size < 20 || memcmp(pak, "DCFT", 4) || rd32(pak + 4) != 1 || rd32(pak + 8) != 0) return "not a one-row DCFT pak";
    const uint32_t off = rd32(pak + 12), len = rd32(pak + 16);
    if (off > size || len > size - off || len < 16 + 512) return "row past the pak";
    const uint8_t *f = pak + off;
    const unsigned count = rd16(f + 6), w = rd16(f + 8), h = rd16(f + 10), packed = rd16(f + 14);
    const size_t glyph_end = 16 + 512 + 10u * count, atlas = (size_t)(w + 1) / 2 * h;
    if (w != 256 || !h || h > 256 || packed != 2 || glyph_end > len || atlas > len - glyph_end) return "row is not a 256 px packed-2 atlas";
    unsigned th = 8;
    while (th < h) th *= 2;
    const uint32_t bytes = 128u * th;
    if (pvr_mem_available() < bytes + vram_reserve) return "VRAM under the reserve";
    row = calloc(128, sizeof(row_glyph_t));
    uint8_t *pixels = memalign(ROW_COPY_ALIGN, bytes);   /* twiddled texels (twiddle4.h) */
    if (!row || !pixels) { free(pixels); return "RAM"; }
    for (unsigned c = ROW_FIRST; c < 256; c++) {
        const unsigned g = rd16(f + 16 + 2 * c);
        if (g == 0xFFFFu) continue;
        const uint8_t *p = f + 16 + 512 + 10u * g;
        if (g >= count || rd16(p) + p[4] > w || rd16(p + 2) + p[5] > h) { free(pixels); return "glyph past the atlas"; }
        row[c - ROW_FIRST] = (row_glyph_t){ (uint16_t)rd16(p), (uint16_t)rd16(p + 2), p[4], p[5], (int8_t)p[6], (int8_t)p[7], p[8], 0 };
        row_has[c - ROW_FIRST] = 1;
    }
    twiddle4_pack(pixels, bytes, f + glyph_end, ROW_ATLAS_W, h, th);
    const char *why = row_upload(pixels, bytes, th);
    vram_free(pixels);
    return why;
}

static void line_hook(uint32_t tag, unsigned perm, uint32_t ms) {
    if (!ms) {   /* a voice ended (stopped, replaced, played out): its line goes */
        if (line.on && line.tag == tag && line.perm == perm) line.on = 0;
        return;
    }
    const char *text, *speaker;
    unsigned hold;
    if (!subs_find(&subs, tag, perm, &text, &speaker, &hold)) return;   /* no line for it: nothing drawn, an older line still playing keeps its own */
    line.tag = tag; line.perm = (uint8_t)perm; line.text = text; line.speaker = speaker;
    line.left = hold ? hold : ms;
    line.page = NULL; line.timed = 0;
    line.on = 1;
}

void subtitles_close(void) {
    dialogue_line_hook = NULL;
    line.on = 0;
    if (row_tex) pvr_mem_free(row_tex);
    row_tex = NULL; row_vram = 0;
    free(row); row = NULL;
    subs_set_pair_advance(NULL);
    if (own_ja) { ja_glyphs_close(); own_ja = 0; }
    dce_memset(row_has, 0, sizeof(row_has));
    free(blob); blob = NULL; blob_bytes = 0;
    dce_memset(&subs, 0, sizeof(subs));
}

int subtitles_ready(void) { return blob != NULL; }
size_t subtitles_ram(void) { return blob ? blob_bytes + (row ? 128 * sizeof(row_glyph_t) : 0) + (own_ja ? ja_glyphs_ram() : 0) : 0; }

int subtitles_open(const char *blob_path, const char *font_path, int lang, size_t ram_floor, uint32_t vram_reserve) {
    subtitles_close();
    const char *why = NULL;
    const long size = file_size(blob_path);
    if (size < 0) { printf("SUBS: %s not on the disc: no subtitles this level\n", blob_path); return -1; }   /* a map with no lines */
    if (size > 0x30000) why = "blob over 192 KB";
    else if (free_ram() < (size_t)size + ram_floor) why = "RAM: the heap would go under its floor";
    else if (!(blob = read_file(blob_path, (size_t)size))) why = "read failed";
    else why = subs_check(blob, (size_t)size, lang, &subs);
    if (!why && subs.high && lang == LANG_JA) {   /* ja: the level's glyph file and the pool (ja_glyphs.c, shared with the HUD text; the level opens it first when ja HUD text is on) */
        if (!ja_glyphs_ready()) { why = ja_glyphs_open(font_path, ram_floor, vram_reserve); own_ja = why == NULL; }
        if (!why) subs_set_pair_advance(ja_pair_advance);
        printf("VRAM LEDGER: subtitle glyph pool %u KB%s, %lu KB free (reserve %lu KB)\n", (unsigned)(GLYPH_POOL_BYTES / 1024u), why ? " NOT loaded" : "", (unsigned long)(pvr_mem_available() / 1024), (unsigned long)(vram_reserve / 1024));
    } else if (!why && subs.high) {   /* letters past ASCII: the language's row, or no subtitles at all (never '?' in their place) */
        const long fsize = file_size(font_path);
        uint8_t *pak = NULL;
        if (fsize <= 0 || fsize > 0x10000) why = "font row not on the disc";
        else if (free_ram() < (size_t)fsize + ram_floor) why = "RAM: the heap would go under its floor (font row)";
        else if (!(pak = read_file(font_path, (size_t)fsize))) why = "font row read failed";
        else why = row_load(pak, (size_t)fsize, vram_reserve);
        free(pak);
        printf("VRAM LEDGER: subtitle font %lu KB%s, %lu KB free (reserve %lu KB)\n", (unsigned long)(row_vram / 1024), why ? " NOT loaded" : "",
               (unsigned long)(pvr_mem_available() / 1024), (unsigned long)(vram_reserve / 1024));
    }
    if (why) {
        printf("SUBS: %s: %s: no subtitles this level\n", blob_path, why);
        subtitles_close();
        return -1;
    }
    language = lang;
    blob_bytes = (size_t)size;
    dialogue_line_hook = line_hook;
    printf("SUBS: %u lines, %lu B RAM, font row %lu KB VRAM%s\n", (unsigned)subs.count, (unsigned long)subtitles_ram(), (unsigned long)((ja_glyphs_ready() ? GLYPH_POOL_BYTES : row_vram) / 1024), ja_glyphs_ready() ? " (ja pool)" : "");
    return 0;
}

void subtitles_tick(uint32_t ms) {
    if (!line.on) return;
    line.left = line.left > ms ? line.left - ms : 0;
    if (!line.left) line.on = 0;
}

static unsigned char upper(unsigned char c) {   /* the speaker's caps, in the language's code page */
    if (c >= 'a' && c <= 'z') return (unsigned char)(c - 32);
    if (language == LANG_RU) return c >= 0xE0 ? (unsigned char)(c - 32) : c == 0xB8 ? 0xA8 : c;   /* CP1251: а..я, ё */
    return c >= 0xE0 && c != 0xF7 && c != 0xFF ? (unsigned char)(c - 32) : c;                    /* Latin-1: à..þ, not ÷ ÿ */
}

/* One glyph quad straight into the store queues (pvr_dr_target / pvr_dr_commit, as hud.c text_draw): x, y, w, h in 640x480 px, squeezed about the centre. */
static float squeeze;
static void quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t argb, float z) {
    const float sx = (320.0f + (x - 320.0f) * squeeze) * hud_scale_x + hud_off, sy = y * hud_scale;
    const float sx2 = sx + w * squeeze * hud_scale_x, sy2 = sy + h * hud_scale;
    pvr_vertex_t *d = pvr_dr_target();
    d->flags = PVR_CMD_VERTEX; d->x = sx; d->y = sy; d->z = z; d->u = u0; d->v = v0; d->argb = argb; d->oargb = 0;
    pvr_dr_commit(d);
    d = pvr_dr_target();
    d->flags = PVR_CMD_VERTEX; d->x = sx2; d->y = sy; d->z = z; d->u = u1; d->v = v0; d->argb = argb; d->oargb = 0;
    pvr_dr_commit(d);
    d = pvr_dr_target();
    d->flags = PVR_CMD_VERTEX; d->x = sx; d->y = sy2; d->z = z; d->u = u0; d->v = v1; d->argb = argb; d->oargb = 0;
    pvr_dr_commit(d);
    d = pvr_dr_target();
    d->flags = PVR_CMD_VERTEX_EOL; d->x = sx2; d->y = sy2; d->z = z; d->u = u1; d->v = v1; d->argb = argb; d->oargb = 0;
    pvr_dr_commit(d);
}

/* A run of bytes from pen x on the baseline: pass 0 draws its ASCII glyphs (the HUD atlas), pass 1 its row glyphs; each glyph its shadow, then itself. */
static float run(int pass, const char *s, unsigned n, float x, float base, uint32_t argb, int caps) {
    const float z = 2000.0f + hud_lift;
    for (unsigned i = 0; i < n; i++) {
        if (ja_glyphs_ready() && i + 1 < n && ja_is_pair(s + i)) {   /* a ja character: a pool slot, pass 1 */
            const unsigned id = ja_glyph_id((unsigned char)s[i], (unsigned char)s[i + 1]);
            const void *header;
            const jg_entry_t *e = pass == 1 ? ja_glyph_use(id, &header) : NULL;
            if (e) {
                pvr_prim(header, sizeof(pvr_poly_hdr_t));
                const float gx = x + e->ox, gy = base - e->oy;
                quad(gx + 1.0f, gy + 1.0f, JG_CELL, JG_CELL, 0.0f, 0.0f, 1.0f, 1.0f, SUBS_SHADOW, z - 1.0f);
                quad(gx, gy, JG_CELL, JG_CELL, 0.0f, 0.0f, 1.0f, 1.0f, argb, z);
            }
            x += ja_pair_advance((unsigned char)s[i], (unsigned char)s[i + 1]);
            i++;
            continue;
        }
        const unsigned char c = caps ? upper((unsigned char)s[i]) : (unsigned char)s[i];
        if (pass == 0 && c > ' ' && c < ROW_FIRST) {
            hud_glyph_t g;
            if (hud_large_glyph(c, &g)) {
                quad(x + g.dx + 1.0f, base + g.dy + 1.0f, g.w, g.h, g.u0, g.v0, g.u1, g.v1, SUBS_SHADOW, z - 1.0f);
                quad(x + g.dx, base + g.dy, g.w, g.h, g.u0, g.v0, g.u1, g.v1, argb, z);
            }
        } else if (pass == 1 && c >= ROW_FIRST && row_has[c - ROW_FIRST] && row[c - ROW_FIRST].w) {
            const row_glyph_t *g = &row[c - ROW_FIRST];
            const float u0 = g->x / 256.0f, v0 = g->y / (float)row_tex_h, u1 = (g->x + g->w) / 256.0f, v1 = (g->y + g->h) / (float)row_tex_h;
            const float gx = x - g->ox, gy = base - g->oy;
            quad(gx + 1.0f, gy + 1.0f, g->w, g->h, u0, v0, u1, v1, SUBS_SHADOW, z - 1.0f);
            quad(gx, gy, g->w, g->h, u0, v0, u1, v1, argb, z);
        }
        x += advance(c);
    }
    return x;
}

void subtitles_draw(int cutscene) {
    if (!line.on || !blob) return;
    const void *hud_header = hud_large_header();   /* also writes the bank 29 entries the row samples (hud.c pal_sync) */
    if (!hud_header) return;
    const char *speaker = cutscene ? NULL : line.speaker;
    unsigned prefix = 0, speaker_n = speaker ? (unsigned)strlen(speaker) : 0;
    for (unsigned i = 0; i < speaker_n; i++) {
        if (ja_glyphs_ready() && i + 1 < speaker_n && ja_is_pair(speaker + i)) { prefix += ja_pair_advance((unsigned char)speaker[i], (unsigned char)speaker[i + 1]); i++; }   /* a ja pair */
        else prefix += advance(upper((unsigned char)speaker[i]));
    }
    if (speaker_n) prefix += 2 * advance(' ');
    subs_line_t lines[SUBS_LINES];
    unsigned n;
    for (;;) {   /* PAGES: the page of this moment; a page whose time is over hands on to the next (a long frame may pass more than one) */
        if (!line.page) line.page = line.text;
        const int head = line.page == line.text;   /* the speaker's name: the first page only (Gouache) */
        const char *next;
        n = subs_page(line.page, head ? prefix : 0, SUBS_WIDTH, advance, lines, &next);
        if (!line.timed) { line.turn = subs_page_turn(line.left, (size_t)(next - line.page), strlen(line.page)); line.timed = 1; }
        if (!n || !*next || line.left > line.turn) { if (!head) speaker_n = 0; break; }
        line.page = next; line.timed = 0;
    }
    if (!n) return;
    const float height = (float)font_line_height(FONT_LARGE);
    squeeze = hud_get_aspect();
    for (int pass = 0; pass < (row_tex || ja_glyphs_ready() ? 2 : 1); pass++) {
        if (!pass || !ja_glyphs_ready()) pvr_prim(pass ? (const void *)&row_header : hud_header, sizeof(pvr_poly_hdr_t));   /* ja: each glyph brings its slot's header */
        for (unsigned i = 0; i < n; i++) {
            const float base = SUBS_BASELINE - height * (float)(n - 1 - i);
            float x = 320.0f - lines[i].w * 0.5f;
            if (!i && speaker_n) x = run(pass, speaker, speaker_n, x, base, SUBS_SPEAKER, 1) + 2 * advance(' ');
            run(pass, lines[i].s, lines[i].n, x, base, SUBS_TEXT, 0);
        }
    }
}
#endif
