#ifndef OUTPOST_STORY_H
#define OUTPOST_STORY_H
/* OUTPOST's story texts as a packed file with a loader (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no OUTPOST layer; docs/archive/outpost/OUTPOST.md 3.4, the bible in
 * <patches>/83_story_opening_draft.md). Portable C (no KOS), host tested by tests/outpost_story_test.c. The text is the text files under tools/assets/outpost_story, packed by
 * tools/assets/outpost_story.py into outpost_story.bin (staged beside the FIREFIGHT hosts like outpost_roster.bin and outpost_lines.bin); nothing here is resident but the document the
 * reader shows (ost_doc_t, about 1.3 KB, the line pointers point into the loaded file).
 *
 *   documents  OST_DOC_OPENING 0, OST_DOC_REPORT(n) = n for contract n = 1..27 (a debrief and a diary page, opened by clearing that contract for the first time: bit n - 1 of the chain mask,
 *              outpost_chain.h), OST_DOC_TIE_IN 28 (THE CONTRACTS, read after the opening), OST_DOC_ENDING 29 (opened by contract 27), OST_DOC_BRIDGE 30 (the disc 2 bridge, opened by contract 14).
 *              The reader's read mask has one bit per document id (outpost_reader.h, documents 0..31).
 *   briefings  ost_brief(contract): 2 lines of 38 characters before START on the briefing page (the chain table's enemy line is the page's third).
 *   debriefs   ost_debrief(contract): 2 lines of 38 characters when the contract is first cleared.
 * A document is an oi_doc_t (outpost_intro.h): outpost_doc_draw, outpost_reader_init and outpost_reader_update take it as it is ({TAG} and {SIR} are filled when a line is drawn). */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "outpost_intro.h"
#include "dce_mem.h"

#define OST_FILE "outpost_story.bin"
#define OST_MAX_LINES 232
#define OST_K_DOC 0
#define OST_K_BRIEF 1
#define OST_K_DEBRIEF 2
#define OST_DOC_OPENING 0
#define OST_CONTRACTS 27
#define OST_DOC_REPORT(n) ((unsigned)(n))                  /* contract n = 1..27 */
#define OST_DOC_TIE_IN 28
#define OST_DOC_ENDING 29
#define OST_DOC_BRIDGE 30
#define OST_BRIDGE_BIT 13                                   /* contract 14 */
#define OST_ENDING_BIT 26                                   /* contract 27 */
#define OST_MAGIC "OST2"

typedef struct { const uint8_t *d; size_t n; unsigned entries, lines; size_t lines_off, pool; } ost_img_t;
typedef struct {
    oi_doc_t doc;                  /* title, lines, count, unlock_bit (the lowest bit of the mask, OI_ALWAYS when none) */
    oi_line_t line[OST_MAX_LINES];
    uint32_t unlock_mask;          /* any of these cleared-mask bits opens it; 0: always */
    uint8_t id;
} ost_doc_t;

static inline unsigned ost_u16(const uint8_t *p) { return (unsigned)p[0] | (unsigned)p[1] << 8; }
static inline uint32_t ost_u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
/* -> 1 when the file is well formed: magic, sizes, entries sorted by (kind, id), every line range and text offset inside the file */
static inline int ost_open(ost_img_t *im, const void *data, size_t n) {
    const uint8_t *d = (const uint8_t *)data;
    dce_memset(im, 0, sizeof(*im));
    if (!d || n < 12 || memcmp(d, OST_MAGIC, 4) || d[n - 1]) return 0;   /* the pool ends in a NUL: a file cut mid-string cannot make a text run past the buffer */
    const unsigned entries = ost_u16(d + 4), lines = ost_u16(d + 6);
    const size_t pool = ost_u32(d + 8), lines_off = 12 + 16 * (size_t)entries;
    if (pool != lines_off + 4 * (size_t)lines || pool >= n) return 0;
    for (unsigned i = 0; i < entries; i++) {
        const uint8_t *e = d + 12 + 16 * (size_t)i;
        if (ost_u16(e + 2) + (size_t)ost_u16(e + 4) > lines || ost_u32(e + 12) >= n - pool) return 0;   /* pool < n: no size_t wrap on the 32 bit SH-4 */
        if (i && ((unsigned)e[0] << 8 | e[1]) <= ((unsigned)e[-16] << 8 | e[-15])) return 0;
    }
    for (unsigned i = 0; i < lines; i++) {
        const uint8_t *l = d + lines_off + 4 * (size_t)i;
        if (l[0] > OI_TEXT || pool + ((size_t)l[1] | (size_t)l[2] << 8 | (size_t)l[3] << 16) >= n) return 0;
    }
    im->d = d; im->n = n; im->entries = entries; im->lines = lines; im->lines_off = lines_off; im->pool = pool;
    return 1;
}
static inline int ost_find(const ost_img_t *im, unsigned kind, unsigned id) {
    for (unsigned i = 0; i < im->entries; i++) {   /* at most 85 entries: a scan is the binary search */
        const uint8_t *e = im->d + 12 + 16 * (size_t)i;
        if (e[0] == kind && e[1] == id) return (int)i;
    }
    return -1;
}
static inline const char *ost_text(const ost_img_t *im, const uint8_t *l) { return (const char *)(im->d + im->pool + ((size_t)l[1] | (size_t)l[2] << 8 | (size_t)l[3] << 16)); }
/* Fills `out` with document id; 0 when it is not in the file or longer than OST_MAX_LINES. */
static inline int ost_load_doc(const ost_img_t *im, unsigned id, ost_doc_t *out) {
    const int k = ost_find(im, OST_K_DOC, id);
    if (k < 0) return 0;
    const uint8_t *e = im->d + 12 + 16 * (size_t)k;
    const unsigned first = ost_u16(e + 2), count = ost_u16(e + 4);
    if (count > OST_MAX_LINES) return 0;
    out->id = (uint8_t)id;
    out->unlock_mask = ost_u32(e + 8);
    out->doc.title = (const char *)(im->d + im->pool + ost_u32(e + 12));
    out->doc.lines = out->line;
    out->doc.count = count;
    out->doc.unlock_bit = OI_ALWAYS;
    for (unsigned b = 0; b < OST_CONTRACTS && out->unlock_mask; b++) if (out->unlock_mask >> b & 1u) { out->doc.unlock_bit = (uint8_t)b; break; }
    for (unsigned i = 0; i < count; i++) {
        const uint8_t *l = im->d + im->lines_off + 4 * (size_t)(first + i);
        out->line[i].kind = l[0];
        out->line[i].text = ost_text(im, l);
    }
    return 1;
}
/* is the document open for this cleared mask (27 bits: contract n = bit n - 1)? */
static inline int ost_doc_unlocked(const ost_doc_t *d, uint32_t cleared) { return d->unlock_mask == 0 || (d->unlock_mask & cleared) != 0; }
/* the short texts: -> the number of lines (3 / 2), 0 when missing; out[] points into the file */
static inline int ost_short(const ost_img_t *im, unsigned kind, unsigned id, const char *out[3]) {
    const int k = ost_find(im, kind, id);
    if (k < 0) return 0;
    const uint8_t *e = im->d + 12 + 16 * (size_t)k;
    const unsigned first = ost_u16(e + 2), count = ost_u16(e + 4);
    for (unsigned i = 0; i < count && i < 3; i++) out[i] = ost_text(im, im->d + im->lines_off + 4 * (size_t)(first + i));
    return (int)(count < 3 ? count : 3);
}
static inline int ost_brief(const ost_img_t *im, unsigned contract, const char *out[3]) { return contract >= 1u && contract <= OST_CONTRACTS ? ost_short(im, OST_K_BRIEF, contract, out) : 0; }
static inline int ost_debrief(const ost_img_t *im, unsigned contract, const char *out[3]) { return contract >= 1u && contract <= OST_CONTRACTS ? ost_short(im, OST_K_DEBRIEF, contract, out) : 0; }

/* The first clear of a contract: the document ids that open, given the chain mask before and after (the contract's report, and the ending / the bridge when it is contract 27 / 14). -> how many ids
 * written (0..2). */
static inline int ost_opened_by(uint32_t before, uint32_t after, unsigned out[2]) {
    int n = 0;
    const uint32_t fresh = after & ~before & ((1u << OST_CONTRACTS) - 1u);
    for (unsigned b = 0; b < OST_CONTRACTS && !n; b++) if (fresh >> b & 1u) out[n++] = 1u + b;
    if ((fresh >> OST_BRIDGE_BIT & 1u) && n < 2) out[n++] = OST_DOC_BRIDGE;   /* never past out[2]: a mask with several fresh bits (a migrated or debug one) cannot overrun it */
    if ((fresh >> OST_ENDING_BIT & 1u) && n < 2) out[n++] = OST_DOC_ENDING;
    return n;
}
#endif
