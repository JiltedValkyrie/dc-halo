/* Host test of src/anim.c anim_set_append (TP2b: FIREFIGHT's extra clips of the Chief's graph). gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/anim_append_test.c src/anim.c -lm */
#include <stdio.h>
#include <string.h>
#include "anim.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

/* A DCN2 of `nodes` nodes (parents -1, 0, 1, ...) and `n` clips named names[i], each with `len[i]` bytes of data filled with fill[i]; next[i] the chained clip. Returns its size. */
static size_t make(uint8_t *out, int nodes, int n, const char *const *names, const int *len, const uint8_t *fill, const int16_t *next) {
    memset(out, 0, 4096);
    memcpy(out, "DCN2", 4);
    const uint16_t nn = (uint16_t)nodes, an = (uint16_t)n;
    memcpy(out + 4, &nn, 2); memcpy(out + 6, &an, 2);
    for (int s = 0; s < ANIM_SLOTS; s++) { const int16_t v = (int16_t)(s == 0 ? 0 : -1); memcpy(out + 8 + 2 * s, &v, 2); }
    for (int i = 0; i < nodes; i++) { const int16_t p = (int16_t)(i - 1); memcpy(out + 64 + 2 * i, &p, 2); }
    const size_t table = 64 + (((size_t)nodes * 2 + 3) & ~(size_t)3);
    size_t at = table + 48 * (size_t)n;
    for (int i = 0; i < n; i++) {
        uint8_t *e = out + table + 48 * (size_t)i;
        strncpy((char *)e, names[i], 31);
        const uint16_t frames = 5; memcpy(e + 32, &frames, 2);
        memcpy(e + 36, &next[i], 2);
        at = (at + 3) & ~(size_t)3;
        const uint32_t off = (uint32_t)at; memcpy(e + 40, &off, 4);
        memset(out + at, fill[i], (size_t)len[i]);
        at += (size_t)len[i];
    }
    return at;
}

int main(void) {
    static uint8_t base[4096], extra[4096], out[8192], bad[4096];
    const char *const bn[2] = { "stand rifle idle", "stand rifle move-front" };
    const int bl[2] = { 10, 7 };
    const uint8_t bf[2] = { 0x11, 0x22 };
    const int16_t bx[2] = { -1, 0 };
    const size_t bs = make(base, 3, 2, bn, bl, bf, bx);
    const char *const en[2] = { "stand rifle ar melee", "stand rifle turn-left" };
    const int el[2] = { 9, 6 };
    const uint8_t ef[2] = { 0x33, 0x44 };
    const int16_t ex[2] = { 1, -1 };   /* the melee chains to the turn (index 1 of the extra) */
    const size_t es = make(extra, 3, 2, en, el, ef, ex);
    const size_t total = anim_set_append_size(base, bs, extra, es);
    CHECK(total > bs && total < bs + es + 16 + 2 * 48);
    CHECK(anim_set_append(base, bs, extra, es, out, total) == 0);
    anim_set_t s;
    CHECK(anim_set_init(&s, out, total) == 0 && s.anim_count == 4 && s.node_count == 3);
    CHECK(anim_find(&s, "stand rifle idle") == 0 && anim_find(&s, "stand rifle move-front") == 1);   /* the base keeps its indices */
    CHECK(anim_find(&s, "stand rifle ar melee") == 2 && anim_find(&s, "stand rifle turn-left") == 3);
    CHECK(anim_slot(&s, 0) == 0);
    for (int i = 0; i < 4; i++) {   /* every clip's data where its offset says, 4 aligned */
        uint32_t off; memcpy(&off, s.table + 48 * i + 40, 4);
        const uint8_t want = i < 2 ? bf[i] : ef[i - 2];
        const int len = i < 2 ? bl[i] : el[i - 2];
        CHECK(off % 4 == 0 && off + (uint32_t)len <= total);
        int same = 1;
        for (int k = 0; k < len; k++) same &= out[off + (uint32_t)k] == want;
        CHECK(same);
    }
    int16_t nx;
    memcpy(&nx, s.table + 48 * 2 + 36, 2); CHECK(nx == 3);    /* the extra's next: rebased */
    memcpy(&nx, s.table + 48 * 3 + 36, 2); CHECK(nx == -1);
    memcpy(&nx, s.table + 48 * 1 + 36, 2); CHECK(nx == 0);    /* the base's: kept */
    CHECK(anim_set_append(base, bs, extra, es, out, total - 1) == -1);   /* too small */
    const size_t other = make(bad, 4, 2, en, el, ef, ex);   /* another node count */
    CHECK(anim_set_append_size(base, bs, bad, other) == 0);
    memcpy(bad, extra, es);
    { const int16_t p = 0; memcpy(bad + 64 + 2 * 2, &p, 2); }   /* another tree (node 2's parent) */
    CHECK(anim_set_append_size(base, bs, bad, es) == 0);
    printf(failures ? "anim_append_test: %d FAILED\n" : "anim_append_test: ok\n", failures);
    return failures != 0;
}
