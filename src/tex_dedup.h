/* Upload once (her order 2026-12-02): a picture whose uploaded bytes are byte-identical to one already in VRAM (the same blob under two tags) borrows that VRAM copy.
 * Header-only, no KOS: the host test (tests/tex_dedup_test.c) runs these exactly. level.c keeps one tex_share_t in each texture row (in the row's padding: RAM 0),
 * hashes the bytes it read for an upload, asks tex_share_find for an owner with that hash and confirms byte for byte (memcmp) before it borrows: a hash alone never shares.
 * A row is an OWNER (owner 0: its own VRAM; refs = rows borrowing it) or a BORROWER (owner = the owner's index + 1). Freeing an owner while rows borrow it hands the VRAM to
 * the first borrower (tex_share_release): nothing is freed early, nothing leaks. */
#ifndef TEX_DEDUP_H
#define TEX_DEDUP_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t hash;    /* an owner's bytes (tex_dedup_hash), 0: unknown, never matched */
    int16_t owner;    /* 0: its own VRAM; k + 1: borrows row k's (rows under 32767: the caller checks) */
    uint16_t refs;    /* an owner: the rows borrowing it */
} tex_share_t;

/* base: &rows[0].sh (the first row's share field), stride: the row size */
#define TEX_SHARE_AT(base, stride, i) ((tex_share_t *)((uint8_t *)(base) + (size_t)(i) * (stride)))

/* FNV-1a over 32-bit words (the upload buffer is memalign(32): aligned word reads), then the tail bytes. Never 0. No SH4ZAM equivalent: an integer hash. */
static inline uint32_t tex_dedup_hash(const void *p, uint32_t bytes) {
    const uint32_t *w = (const uint32_t *)p;
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < bytes / 4u; i++) { h ^= w[i]; h *= 16777619u; }
    const uint8_t *b = (const uint8_t *)p + (bytes & ~3u);
    for (uint32_t i = 0; i < (bytes & 3u); i++) { h ^= b[i]; h *= 16777619u; }
    return h ? h : 1u;
}

/* The next owner candidate after row `from` (start at -1) with this hash, or -1. The caller checks the format, size and bytes. */
static inline int tex_share_find(const void *base, size_t stride, uint32_t n, int from, uint32_t self, uint32_t hash) {
    for (uint32_t k = (uint32_t)(from + 1); k < n; k++) {
        const tex_share_t *s = TEX_SHARE_AT(base, stride, k);
        if (k != self && !s->owner && s->hash == hash) return (int)k;
    }
    return -1;
}

/* Row i borrows owner o's VRAM. */
static inline void tex_share_borrow(void *base, size_t stride, uint32_t i, uint32_t o) {
    TEX_SHARE_AT(base, stride, i)->owner = (int16_t)(o + 1u);
    TEX_SHARE_AT(base, stride, i)->hash = 0;
    TEX_SHARE_AT(base, stride, o)->refs++;
}

/* Row i lets its VRAM go. Returns 1 when the caller frees it (row i owned it alone); 0: a borrower, or an owner whose VRAM the first borrower now owns. The row's share is cleared. */
static inline int tex_share_release(void *base, size_t stride, uint32_t n, uint32_t i) {
    tex_share_t *t = TEX_SHARE_AT(base, stride, i);
    int free_it = 0;
    if (t->owner) {
        tex_share_t *o = TEX_SHARE_AT(base, stride, (uint32_t)(t->owner - 1));
        if (o->refs) o->refs--;
    } else if (t->refs) {
        uint32_t heir = UINT32_MAX;
        for (uint32_t k = 0; k < n; k++) {
            tex_share_t *b = TEX_SHARE_AT(base, stride, k);
            if (k == i || b->owner != (int32_t)i + 1) continue;
            if (heir == UINT32_MAX) { heir = k; b->owner = 0; b->refs = (uint16_t)(t->refs - 1u); b->hash = t->hash; }
            else b->owner = (int16_t)(heir + 1u);
        }
        free_it = heir == UINT32_MAX;   /* refs with no borrower found: free, never leak */
    } else free_it = 1;
    t->hash = 0; t->owner = 0; t->refs = 0;
    return free_it;
}
#endif
