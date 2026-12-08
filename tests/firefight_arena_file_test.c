/* Host test of src/firefight_arena_file.h (OUTPOST M2): a contract piece read from the arenas file into one block and nothing resident: the round trip of a made-up record (with and without
 * the kill volume), the index rules (ascending contracts, records after the index and inside the file), and that every short, odd or hostile file is refused with the piece cleared.
 * gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/firefight_arena_file_test.c -lm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "firefight_arena_file.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

typedef struct { uint8_t b[FFAF_REC_MAX]; size_t n; } buf_t;
#define NOGO_AT 748   /* 88 B of fields + 4 x 16 + 20 x 12 + 24 x 12 + 2 x 16 + 3 x 12 B of points: where a record's kill volume head starts */
static void put(buf_t *o, const void *p, size_t n) { memcpy(o->b + o->n, p, n); o->n += n; }
static void put8(buf_t *o, unsigned v) { o->b[o->n++] = (uint8_t)v; }
static void put16(buf_t *o, int v) { o->b[o->n++] = (uint8_t)(v & 255); o->b[o->n++] = (uint8_t)((v >> 8) & 255); }
static void put32(buf_t *o, uint32_t v) { for (unsigned i = 0; i < 4; i++) o->b[o->n++] = (uint8_t)(v >> (8 * i)); }
static void putf(buf_t *o, float f) { uint32_t v; memcpy(&v, &f, 4); put32(o, v); }
static void putname(buf_t *o, const char *s, size_t size) { const size_t at = o->n; memset(o->b + at, 0, size); memcpy(o->b + at, s, strlen(s)); o->n += size; }

/* a record: 4 starts, 20 ring, 24 spawns, 2 vehicles, 3 drive; with the kill volume a 5 x 3 grid and holes */
static void record(buf_t *o, int contract, int nogo) {
    o->n = 0;
    putname(o, "c20", 8); putname(o, "c20_4", 24); putname(o, "INDEX VAULT", 28);
    put8(o, 0); put8(o, 1); put8(o, 100); put8(o, 30); put8(o, 4); put8(o, 20); put8(o, 24); put8(o, 2); put8(o, 3); put8(o, (unsigned)contract); put8(o, (unsigned)nogo); put8(o, 0);
    putf(o, 28.6f); putf(o, -7.1f); putf(o, 43.41f); putf(o, 27.5f);
    for (unsigned i = 0; i < 4; i++) { putf(o, (float)i); putf(o, 2.0f * (float)i); putf(o, 43.0f); putf(o, 0.5f * (float)i); }
    for (unsigned i = 0; i < 20; i++) { putf(o, 1.0f + (float)i); putf(o, 5.0f); putf(o, 43.0f); }
    for (unsigned i = 0; i < 24; i++) { putf(o, 100.0f + (float)i); putf(o, 6.0f); putf(o, 44.0f); }
    for (unsigned i = 0; i < 2; i++) { putf(o, 7.0f * (float)i); putf(o, 8.0f); putf(o, 43.0f); putf(o, 1.5f); }
    for (unsigned i = 0; i < 3; i++) { putf(o, 9.0f); putf(o, (float)i); putf(o, 43.0f); }
    if (nogo) {
        put8(o, 1); put8(o, 5); put8(o, 3); put8(o, 0);
        const int16_t box[6] = { -10, -20, 400, 30, 40, 450 };
        for (unsigned k = 0; k < 6; k++) put16(o, box[k]);
        put16(o, 100); put16(o, 200); put16(o, 395); put16(o, 465);
        const uint8_t bits[2] = { 0xff, 0x7f }, holes[2] = { 0x0e, 0x00 };   /* 15 cells = 2 bytes */
        put(o, bits, 2); put8(o, 1); put8(o, 0); put8(o, 0); put8(o, 0); put(o, holes, 2);
    }
}

/* a file of the records (contract, bytes) in the given order; index offsets as the bake writes them */
static void make_file(const char *path, const int *contracts, const buf_t *recs, unsigned count) {
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    if (!f) return;
    uint8_t head[8] = { 'D', 'F', 'A', 'R', 1, 0, (uint8_t)count, 0 };   /* version 1 (12 B entries, no walk graph): an old file still reads (#410) */
    fwrite(head, 1, 8, f);
    uint32_t off = 8 + 12 * count;
    for (unsigned i = 0; i < count; i++) {
        uint8_t e[12] = { (uint8_t)contracts[i], 0, 0, 0 };
        for (unsigned k = 0; k < 4; k++) { e[4 + k] = (uint8_t)(off >> (8 * k)); e[8 + k] = (uint8_t)(recs[i].n >> (8 * k)); }
        fwrite(e, 1, 12, f);
        off += (uint32_t)recs[i].n;
    }
    for (unsigned i = 0; i < count; i++) fwrite(recs[i].b, 1, recs[i].n, f);
    fclose(f);
}

/* #410 version 2: 20 B entries (+ nav offset, nav length); each record followed by its walk graph, 4-aligned (as arena_bake.py emit_files); nav[i] NULL: none */
static void make_file2(const char *path, const int *contracts, const buf_t *recs, const uint8_t *const *nav, const uint32_t *nav_len, unsigned count) {
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    if (!f) return;
    uint8_t head[8] = { 'D', 'F', 'A', 'R', 2, 0, (uint8_t)count, 0 };
    fwrite(head, 1, 8, f);
    uint32_t off = 8 + 20 * count;
    uint32_t rec_at[4], nav_at[4];
    for (unsigned i = 0; i < count; i++) {
        rec_at[i] = off; off += (uint32_t)recs[i].n;
        off += (4u - off % 4u) % 4u;
        nav_at[i] = nav[i] ? off : 0; off += nav[i] ? nav_len[i] : 0;
    }
    for (unsigned i = 0; i < count; i++) {
        uint8_t e[20] = { (uint8_t)contracts[i], 0, 0, 0 };
        const uint32_t v[4] = { rec_at[i], (uint32_t)recs[i].n, nav_at[i], nav[i] ? nav_len[i] : 0 };
        for (unsigned w = 0; w < 4; w++) for (unsigned k = 0; k < 4; k++) e[4 + 4 * w + k] = (uint8_t)(v[w] >> (8 * k));
        fwrite(e, 1, 20, f);
    }
    long at = 8 + 20 * (long)count;
    for (unsigned i = 0; i < count; i++) {
        fwrite(recs[i].b, 1, recs[i].n, f); at += (long)recs[i].n;
        while (at % 4) { fputc(0, f); at++; }
        if (nav[i]) { fwrite(nav[i], 1, nav_len[i], f); at += (long)nav_len[i]; }
    }
    fclose(f);
}

static const char *path(void) {
    static char p[300];
    const char *t = getenv("TEMP");
    if (!t) t = getenv("TMP");
    snprintf(p, sizeof(p), "%s/ffaf_test.bin", t ? t : ".");
    return p;
}

static ffaf_piece_t piece;
static int load(int contract) { return ffaf_load(path(), contract, &piece); }
static int cleared(void) { static const ffaf_piece_t zero; return !memcmp(&piece, &zero, sizeof(piece)); }

int main(void) {
    static buf_t r[3];
    record(&r[0], 5, 0);
    record(&r[1], 18, 1);
    record(&r[2], 27, 0);
    const int contracts[3] = { 5, 18, 27 };
    make_file(path(), contracts, r, 3);

    CHECK(load(5) == FFAF_OK);   /* no kill volume */
    const ff_bsp_arena_t *a = &piece.arena;
    CHECK(!strcmp(a->map, "c20") && !strcmp(a->bsp, "c20_4") && !strcmp(a->name, "INDEX VAULT") && a->map == piece.map);
    CHECK(a->arena == 0 && a->barrier == 1 && a->near_dm == 100 && a->up_dm == 30 && a->contract == 5 && a->pick == FF_PICK_CONTRACT && !ff_bsp_arena_free_play(a));
    CHECK(a->start_count == 4 && a->ring_count == 20 && a->spawn_count == 24 && a->vehicle_count == 2 && a->drive_count == 3);
    CHECK(a->centre[0] == 28.6f && a->centre[1] == -7.1f && a->centre[2] == 43.41f && a->radius == 27.5f);
    CHECK(a->starts[3][0] == 3.0f && a->starts[3][1] == 6.0f && a->starts[3][3] == 1.5f && a->ring[19][0] == 20.0f && a->spawns[23][0] == 123.0f);
    CHECK(a->vehicles[1][0] == 7.0f && a->vehicles[1][3] == 1.5f && a->drive[2][1] == 2.0f && a->nogo == NULL);

    CHECK(load(18) == FFAF_OK && piece.arena.nogo == &piece.nogo && piece.arena.contract == 18);   /* the kill volume is inside the block */
    const ff_nogo_t *n = piece.arena.nogo;
    CHECK(n->boxes == 1 && n->gw == 5 && n->gh == 3 && n->box[0][0] == -10 && n->box[0][5] == 450 && n->gx == 100 && n->gy == 200 && n->gz0 == 395 && n->gz1 == 465);
    CHECK(n->bits == piece.bits && n->holes == piece.holes && n->bits[0] == 0xff && n->bits[1] == 0x7f && n->holes[0] == 0x0e);
    CHECK(ff_nogo_cell(n, 10.5f, 20.5f) && ff_nogo_hole(n, 11.5f, 20.5f) && !ff_nogo_hole(n, 10.5f, 20.5f));
    CHECK(load(27) == FFAF_OK && piece.arena.nogo == NULL);

    CHECK(load(6) == FFAF_E_NOT_FOUND && cleared());
    CHECK(load(0) == FFAF_E_NOT_FOUND && load(28) == FFAF_E_NOT_FOUND && load(-1) == FFAF_E_NOT_FOUND);
    CHECK(ffaf_load("D:/no/such/arenas.bin", 5, &piece) == FFAF_E_OPEN && cleared());

    /* a record that is not what the index says, or that lies about itself */
    static buf_t bad;
    int rejected = 0, tried = 0;
    for (unsigned at = 0; at < r[1].n; at++) {   /* every truncation of the INDEX VAULT record */
        bad = r[1];
        bad.n = at;
        const int one[1] = { 18 };
        make_file(path(), one, &bad, 1);
        tried++;
        if (at > 0) rejected += load(18) != FFAF_OK && cleared();
        else rejected += load(18) == FFAF_E_HEADER && cleared();   /* a zero length record: the index is refused */
    }
    CHECK(rejected == tried);
    for (unsigned at = 0; at < 8; at++) {   /* a trailing byte is not a record either */
        bad = r[at & 1];
        bad.b[bad.n++] = 0;
        const int one[1] = { (at & 1) ? 18 : 5 };
        make_file(path(), one, &bad, 1);
        CHECK(load(one[0]) == FFAF_E_RECORD && cleared());
    }
    struct { unsigned off; uint8_t val; const char *what; } mut[] = {
        { 0, 0, "empty map name" }, { 3, 0xff, "name without a NUL" }, { 8 + 1, 1, "control char in the bsp name" }, { 60, 7, "arena out of range" }, { 61, 2, "barrier 2" },
        { 62, 0, "near 0" }, { 63, 0, "up 0" }, { 64, 0, "no starts" }, { 64, 5, "5 starts" }, { 65, 21, "21 ring" }, { 66, 25, "25 spawns" }, { 67, 7, "7 vehicles" },
        { 68, 13, "13 drive" }, { 69, 6, "record says contract 6, the index 5" }, { 70, 2, "nogo flag 2" },
    };
    for (unsigned i = 0; i < sizeof(mut) / sizeof(mut[0]); i++) {
        bad = r[0];
        bad.b[mut[i].off] = mut[i].val;
        if (i == 1) { memset(bad.b, 'x', 8); }   /* map name fills its 8 bytes: no NUL */
        const int one[1] = { 5 };
        make_file(path(), one, &bad, 1);
        if (load(5) != FFAF_E_RECORD || !cleared()) { printf("not refused: %s\n", mut[i].what); failures++; }
    }
    bad = r[0];   /* a NaN centre */
    { const uint32_t nan = 0x7fc00000u; memcpy(bad.b + 72, &nan, 4); }
    { const int one[1] = { 5 }; make_file(path(), one, &bad, 1); CHECK(load(5) == FFAF_E_RECORD && cleared()); }
    bad = r[0];   /* a zero radius */
    { const float z = 0.0f; memcpy(bad.b + 84, &z, 4); }
    { const int one[1] = { 5 }; make_file(path(), one, &bad, 1); CHECK(load(5) == FFAF_E_RECORD && cleared()); }
    bad = r[1];   /* the grid bigger than the block holds (gw 255 x gh 255 = 65025 cells > 16384) */
    bad.b[NOGO_AT + 1] = 255; bad.b[NOGO_AT + 2] = 255;
    { const int one[1] = { 18 }; make_file(path(), one, &bad, 1); CHECK(load(18) == FFAF_E_RECORD && cleared()); }
    bad = r[1];   /* two boxes more than the table has */
    bad.b[NOGO_AT] = FFNG_BOXES + 1;
    { const int one[1] = { 18 }; make_file(path(), one, &bad, 1); CHECK(load(18) == FFAF_E_RECORD && cleared()); }

    /* the index rules */
    {
        const int desc[2] = { 18, 5 }, dup[2] = { 5, 5 }, zero[1] = { 0 }, high[1] = { 28 }, ok[2] = { 5, 18 };
        buf_t two[2] = { r[0], r[1] };
        make_file(path(), desc, two, 2);
        CHECK(load(5) == FFAF_E_HEADER && cleared());   /* not ascending */
        make_file(path(), dup, two, 2);
        CHECK(load(5) == FFAF_E_HEADER && cleared());
        make_file(path(), zero, &r[0], 1);
        CHECK(load(5) == FFAF_E_HEADER && cleared());
        make_file(path(), high, &r[0], 1);
        CHECK(load(5) == FFAF_E_HEADER && cleared());
        make_file(path(), ok, two, 2);
        CHECK(load(5) == FFAF_OK && load(18) == FFAF_OK);
    }
    /* a record or the index pointing outside the file, over the largest record, or into the index itself */
    {
        const int one[1] = { 5 };
        make_file(path(), one, &r[0], 1);
        FILE *f = fopen(path(), "rb");
        static uint8_t file[FFAF_REC_MAX + 64];
        const size_t size = f ? fread(file, 1, sizeof(file), f) : 0;
        if (f) fclose(f);
        const uint32_t vals[][2] = { { 4, 0 }, { 4, 8 }, { 4, 19 }, { 4, 0xffffffffu }, { 8, 0 }, { 8, 0xffffffffu }, { 8, FFAF_REC_MAX + 1 }, { 8, (uint32_t)r[0].n + 1 } };
        for (unsigned i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
            static uint8_t m[sizeof(file)];
            memcpy(m, file, size);
            const unsigned at = 8 + vals[i][0];
            for (unsigned k = 0; k < 4; k++) m[at + k] = (uint8_t)(vals[i][1] >> (8 * k));
            f = fopen(path(), "wb");
            fwrite(m, 1, size, f);
            fclose(f);
            CHECK(load(5) != FFAF_OK && cleared());
        }
        for (unsigned h = 0; h < 8; h++) {   /* the header: magic, version, count */
            static uint8_t m[sizeof(file)];
            memcpy(m, file, size);
            m[h] ^= 0x55;
            f = fopen(path(), "wb");
            fwrite(m, 1, size, f);
            fclose(f);
            CHECK(load(5) != FFAF_OK && cleared());
        }
        for (unsigned cut = 0; cut < 8 + 12; cut++) {   /* cut inside the header or the index */
            f = fopen(path(), "wb");
            fwrite(file, 1, cut, f);
            fclose(f);
            CHECK(load(5) == FFAF_E_HEADER && cleared());
        }
    }
    {   /* #410 version 2: a piece with a walk graph and one without */
        static buf_t r2[2];
        record(&r2[0], 4, 0); record(&r2[1], 5, 1);
        static uint8_t g[44];   /* an 'MPN1' header and two nodes, no links (the bytes are mp_nav_parse's to judge) */
        memcpy(g, "MPN1", 4); g[4] = 1; g[6] = 2;
        const uint8_t *nav[2] = { g, NULL };
        const uint32_t nl[2] = { sizeof(g), 0 };
        const int cs[2] = { 4, 5 };
        make_file2(path(), cs, r2, nav, nl, 2);
        CHECK(load(4) == FFAF_OK && piece.nav_len == sizeof(g) && piece.nav_off % 4 == 0 && !strcmp(piece.name, "INDEX VAULT"));
        static uint8_t back[sizeof(g)];
        CHECK(ffaf_read_nav(path(), &piece, back) == FFAF_OK && !memcmp(back, g, sizeof(g)));
        CHECK(load(5) == FFAF_OK && piece.nav_len == 0 && piece.nav_off == 0 && piece.arena.nogo != NULL);
        CHECK(ffaf_read_nav(path(), &piece, back) == FFAF_E_NOT_FOUND);
        FILE *f = fopen(path(), "rb");
        static uint8_t file2[4 * FFAF_REC_MAX];
        const size_t size2 = fread(file2, 1, sizeof(file2), f);
        fclose(f);
        const struct { unsigned at; uint32_t v; } bad[] = {
            { 8 + 12, 3 },                    /* the graph's offset not 4-aligned */
            { 8 + 16, 0 },                    /* an offset with no length */
            { 8 + 16, 8 },                    /* shorter than its header */
            { 8 + 16, (uint32_t)size2 },      /* past the end of the file */
            { 8 + 12, 4 },                    /* inside the index */
        };
        for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
            static uint8_t m[sizeof(file2)];
            memcpy(m, file2, size2);
            for (unsigned k = 0; k < 4; k++) m[bad[i].at + k] = (uint8_t)(bad[i].v >> (8 * k));
            f = fopen(path(), "wb");
            fwrite(m, 1, size2, f);
            fclose(f);
            CHECK(load(4) == FFAF_E_HEADER && cleared());
        }
        f = fopen(path(), "wb");   /* a version 3 header: refused */
        file2[4] = 3;
        fwrite(file2, 1, size2, f);
        fclose(f);
        CHECK(load(4) == FFAF_E_HEADER && cleared());
    }
    remove(path());
    if (failures) return 1;
    printf("firefight_arena_file_test: ok\n");
    return 0;
}
