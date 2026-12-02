/* Host test of src/tex_dedup.h: cache hit, refcount and hand-over, distinct bytes stay distinct. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/tex_dedup.h"

typedef struct { int mem; tex_share_t sh; int pad; } row_t;   /* a texture row: mem stands for the VRAM block id */
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define R(i) (&rows[i].sh)
static row_t rows[6];
static int freed[16];

/* level.c's flow: an upload of row i with bytes b; a hit only when the hash AND the bytes match */
static const unsigned char *bytes_of[6];
static void upload(int i, const unsigned char *b, unsigned n, int *next_mem) {
    const uint32_t h = tex_dedup_hash(b, n);
    for (int o = -1; (o = tex_share_find(&rows[0].sh, sizeof(row_t), 6, o, (uint32_t)i, h)) >= 0;)
        if (rows[o].mem && !memcmp(bytes_of[o], b, n)) { tex_share_borrow(&rows[0].sh, sizeof(row_t), (uint32_t)i, (uint32_t)o); rows[i].mem = rows[o].mem; bytes_of[i] = b; return; }
    rows[i].mem = (*next_mem)++; rows[i].sh.hash = h; bytes_of[i] = b;
}
static void release(int i) {
    if (!rows[i].mem) return;
    if (tex_share_release(&rows[0].sh, sizeof(row_t), 6, (uint32_t)i)) freed[rows[i].mem]++;
    rows[i].mem = 0;
}

int main(void) {
    static unsigned char a[2048], b[2048], c[2048];
    for (int i = 0; i < 2048; i++) a[i] = b[i] = (unsigned char)(i * 7 + 3);
    memcpy(c, a, sizeof(c)); c[1500] ^= 1;   /* one bit apart */
    CHECK(tex_dedup_hash(a, 2048) == tex_dedup_hash(b, 2048));
    CHECK(tex_dedup_hash(a, 2048) != tex_dedup_hash(c, 2048));
    CHECK(tex_dedup_hash(a, 2047) != tex_dedup_hash(a, 2048));
    int mem = 1;
    upload(0, a, 2048, &mem);
    upload(1, b, 2048, &mem);   /* byte-identical: a hit */
    upload(2, c, 2048, &mem);   /* one bit apart: its own VRAM */
    upload(3, a, 2048, &mem);   /* a second borrower */
    CHECK(rows[1].mem == rows[0].mem && R(1)->owner == 1);
    CHECK(rows[3].mem == rows[0].mem && R(3)->owner == 1);
    CHECK(R(0)->refs == 2);
    CHECK(rows[2].mem != rows[0].mem && R(2)->owner == 0);
    /* a forced hash collision with different bytes never shares */
    rows[2].sh.hash = R(0)->hash;
    static unsigned char d[2048];
    memcpy(d, c, sizeof(d));
    upload(4, d, 2048, &mem);   /* d == c bytes, hash of c: no row with c's hash now (row 2 carries a's): its own VRAM */
    CHECK(R(4)->owner == 0 && rows[4].mem != rows[2].mem && rows[4].mem != rows[0].mem);
    upload(5, a, 2048, &mem);   /* rows 0 and 2 both carry a's hash: only row 0's bytes match */
    CHECK(R(5)->owner == 1 && R(0)->refs == 3);
    /* the owner goes first: no free, row 1 inherits, the rest follow it */
    const int shared = rows[0].mem;
    release(0);
    CHECK(freed[shared] == 0);
    CHECK(R(1)->owner == 0 && R(1)->refs == 2 && R(1)->hash == tex_dedup_hash(a, 2048));
    CHECK(R(3)->owner == 2 && R(5)->owner == 2);
    release(3); CHECK(R(1)->refs == 1 && freed[shared] == 0);
    release(5); CHECK(R(1)->refs == 0 && freed[shared] == 0);
    release(1); CHECK(freed[shared] == 1);   /* the last user frees it, once */
    release(2); release(4);
    for (int i = 0; i < 16; i++) CHECK(freed[i] <= 1);
    printf(fails ? "tex_dedup: %d FAIL\n" : "tex_dedup: OK\n", fails);
    return fails != 0;
}
