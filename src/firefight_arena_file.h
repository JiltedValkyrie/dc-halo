/* OUTPOST M2: the contract pieces of the arena table as a file, not as resident rows (Halo: DCE port memory management; the pieces themselves are a Halo: DCE DEPARTURE with no OpenCE
 * counterpart, see firefight.h "BSP arenas").
 *
 * The 4 free-play pieces are rows of src/firefight_arenas.h (the ARENA row needs them without a disc read). The 19 Halo CE contract pieces of docs/archive/outpost/OUTPOST_MISSIONS.md were that
 * table's other rows: about 1.2 KB each plus the kill volume's cells, in the image's .rodata, which the SH-4 keeps in main RAM for the whole session. RAM is tight on the maps that host
 * them (docs/archive/campaign/RAM_DEGRADE_LADDER.md), so tools/assets/arena_bake.py writes them to tools/assets/outpost_arenas/<map>.bin, build_map.py stages that as <map>/arenas.bin, and a run
 * reads ONE piece into a heap block (ffaf_piece_t, level.c) on entry and frees it on exit. Nothing of a piece is resident between runs.
 *
 * Image (little endian), pure C, no KOS: tests/firefight_arena_file_test.c runs it on the host.
 *   header   "DFAR", u16 version (1 or 2), u16 count (<= FFAF_MAX_PIECES)
 *   index    count x 12 B (version 1) or 20 B (version 2): u8 contract (1..27), u8 0, u16 0, u32 record offset, u32 record length; version 2 adds u32 nav offset, u32 nav length
 *            (#410: the piece's walk graph, an 'MPN1' blob of src/mp_nav.h, 0 / 0 none); strictly ascending contract, records and graphs after the index and inside the file
 *   record   map[8] bsp[24] name[28] (NUL padded), u8 arena barrier near_dm up_dm start_count ring_count spawn_count vehicle_count drive_count contract nogo (0/1) seals,
 *            f32 centre[3] radius, then starts (x y z yaw), ring, spawns, vehicles (x y z yaw), drive (x y z) as many as the counts say, f32 each; with nogo: u8 boxes gw gh 0,
 *            i16 box[boxes][6], i16 gx gy gz0 gz1, the bits (ceil(gw * gh / 8) B), u8 has_holes 0/1 + 3 B 0, the holes (the same size) when has_holes; then `seals` (0 .. FF_SEALS_MAX;
 *            the byte was 0 padding before the sealers, so an older file reads as none) x 32 B: f32 centre[2] normal[2] half z0 z1, i16 portal, i16 door_row (firefight.h ff_seal_t)
 * Everything read is bounds checked and range checked: a short, odd or hostile file is refused (a negative return), never read past, and the piece is cleared first. */
#ifndef DCE_FIREFIGHT_ARENA_FILE_H
#define DCE_FIREFIGHT_ARENA_FILE_H

#include <math.h>
#include "asset_open.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "firefight.h"
#include "dce_mem.h"

#define FFAF_VERSION 2   /* #410: 2 adds the walk graph; 1 still reads (no graph: the portal route) */
#define FFAF_NAV_MAX (12u + 1024u * 16u + 16384u * 8u)   /* a graph is at most this long: MP_NAV_MAX nodes, 16 links a node */
#define FFAF_MAX_PIECES 32
#define FFAF_NOGO_BYTES 2048        /* the largest no-go grid: 16384 cells (128 x 128 wu) */
#define FFAF_CONTRACTS 27           /* docs/archive/outpost/OUTPOST_MISSIONS.md 2.1 */
#define FFAF_REC_MAX 8192           /* a record is at most this long: 88 B of fields, 4 x 4 + 20 x 3 + 24 x 3 + 6 x 4 + 12 x 3 floats (1.0 KB), the 56 B nogo head and two 2 KB grids, 24 x 32 B of sealers */
enum { FFAF_OK = 0, FFAF_E_OPEN = -1, FFAF_E_HEADER = -2, FFAF_E_NOT_FOUND = -3, FFAF_E_RECORD = -4, FFAF_E_MEM = -5 };

/* One loaded piece. The arena's strings and nogo point INTO this block, so it is never copied: allocate it, ffaf_load into it, free it. */
typedef struct {
    ff_bsp_arena_t arena;
    ff_nogo_t nogo;
    char map[8], bsp[24], name[28];
    uint8_t bits[FFAF_NOGO_BYTES], holes[FFAF_NOGO_BYTES];
    ff_seal_t seal[FF_SEALS_MAX];   /* SEALS: the doorways shut (arena.seal points here) */
    uint32_t nav_off, nav_len;      /* #410: the walk graph in the file (ffaf_read_nav), 0 / 0 none */
} ffaf_piece_t;

/* The reader is called a few hundred times by ffaf_parse: kept out of line, so the SH-4 build does not paste it at every call (level.o was 2.7 KB larger with it inlined; a piece loads once a run). */
#define FFAF_COLD __attribute__((noinline))
typedef struct { const uint8_t *p; size_t left; int bad; } ffaf_cur_t;
static inline uint32_t ffaf_u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
FFAF_COLD static const uint8_t *ffaf_take(ffaf_cur_t *c, size_t n) {
    if (c->bad || n > c->left) { c->bad = 1; return NULL; }
    const uint8_t *r = c->p;
    c->p += n; c->left -= n;
    return r;
}
FFAF_COLD static float ffaf_f32(ffaf_cur_t *c) {
    const uint8_t *p = ffaf_take(c, 4);
    if (!p) return 0.0f;
    const uint32_t v = ffaf_u32(p);
    float f;
    dce_memcpy(&f, &v, 4);
    if ((v & 0x7f800000u) == 0x7f800000u) c->bad = 1;   /* NaN or Inf: the exponent bits, not isfinite (the game builds with -ffast-math, which may fold that to 1) */
    return f;
}
FFAF_COLD static uint8_t ffaf_u8(ffaf_cur_t *c) { const uint8_t *p = ffaf_take(c, 1); return p ? p[0] : 0; }
FFAF_COLD static int16_t ffaf_i16(ffaf_cur_t *c) { const uint8_t *p = ffaf_take(c, 2); return p ? (int16_t)((unsigned)p[0] | (unsigned)p[1] << 8) : 0; }
FFAF_COLD static void ffaf_floats(ffaf_cur_t *c, float *dst, unsigned n) { for (unsigned i = 0; i < n; i++) dst[i] = ffaf_f32(c); }   /* n floats in a row (the point arrays are [count][3 or 4]) */
/* A NUL padded name field of n bytes into dst (n bytes): it must hold a NUL, and printable ASCII before it. */
static inline void ffaf_name(ffaf_cur_t *c, char *dst, size_t n) {
    const uint8_t *p = ffaf_take(c, n);
    if (!p) { dst[0] = 0; return; }
    dce_memcpy(dst, p, n);
    size_t len = 0;
    while (len < n && dst[len]) len++;
    if (len == n || len == 0) c->bad = 1;
    for (size_t i = 0; i < len; i++) if ((unsigned char)dst[i] < 0x20 || (unsigned char)dst[i] > 0x7e) c->bad = 1;
}

/* Parses one record (len bytes) of `contract` into out; FFAF_OK, or FFAF_E_RECORD with out cleared. */
static inline int ffaf_parse(const uint8_t *rec, size_t len, int contract, ffaf_piece_t *out) {
    dce_memset(out, 0, sizeof(*out));
    ffaf_cur_t c = { rec, len, 0 };
    ff_bsp_arena_t *a = &out->arena;
    ffaf_name(&c, out->map, sizeof(out->map));
    ffaf_name(&c, out->bsp, sizeof(out->bsp));
    ffaf_name(&c, out->name, sizeof(out->name));
    a->arena = ffaf_u8(&c); a->barrier = ffaf_u8(&c); a->near_dm = ffaf_u8(&c); a->up_dm = ffaf_u8(&c);
    a->start_count = ffaf_u8(&c); a->ring_count = ffaf_u8(&c); a->spawn_count = ffaf_u8(&c); a->vehicle_count = ffaf_u8(&c); a->drive_count = ffaf_u8(&c);
    a->contract = ffaf_u8(&c);
    const unsigned has_nogo = ffaf_u8(&c);
    const unsigned seals = ffaf_u8(&c);
    ffaf_floats(&c, a->centre, 3);
    a->radius = ffaf_f32(&c);
    if (c.bad || a->arena > FF_ARENA_TERMINUS || a->barrier > 1 || a->near_dm == 0 || a->up_dm == 0 || has_nogo > 1 || a->contract != contract ||
        a->start_count == 0 || a->start_count > FFAR_STARTS || a->ring_count > FF_RING_ITEMS || a->spawn_count > FFAR_SPAWNS || a->vehicle_count > FFAR_VEHICLES ||
        a->drive_count > FFAR_DRIVE || a->radius <= 0.0f || seals > FF_SEALS_MAX) goto bad;
    ffaf_floats(&c, &a->starts[0][0], a->start_count * 4u);
    ffaf_floats(&c, &a->ring[0][0], a->ring_count * 3u);
    ffaf_floats(&c, &a->spawns[0][0], a->spawn_count * 3u);
    ffaf_floats(&c, &a->vehicles[0][0], a->vehicle_count * 4u);
    ffaf_floats(&c, &a->drive[0][0], a->drive_count * 3u);
    if (has_nogo) {
        ff_nogo_t *n = &out->nogo;
        n->boxes = ffaf_u8(&c); n->gw = ffaf_u8(&c); n->gh = ffaf_u8(&c); (void)ffaf_u8(&c);
        if (c.bad || n->boxes > FFNG_BOXES || n->gw == 0 || n->gh == 0 || (size_t)n->gw * n->gh > FFAF_NOGO_BYTES * 8u) goto bad;
        for (unsigned b = 0; b < n->boxes; b++) for (unsigned k = 0; k < 6; k++) n->box[b][k] = ffaf_i16(&c);
        n->gx = ffaf_i16(&c); n->gy = ffaf_i16(&c); n->gz0 = ffaf_i16(&c); n->gz1 = ffaf_i16(&c);
        const size_t bytes = ((size_t)n->gw * n->gh + 7u) / 8u;
        const uint8_t *bits = ffaf_take(&c, bytes);
        const unsigned has_holes = ffaf_u8(&c);
        (void)ffaf_take(&c, 3);
        if (!bits || has_holes > 1) goto bad;
        dce_memcpy(out->bits, bits, bytes);
        n->bits = out->bits;
        if (has_holes) {
            const uint8_t *holes = ffaf_take(&c, bytes);
            if (!holes) goto bad;
            dce_memcpy(out->holes, holes, bytes);
            n->holes = out->holes;
        }
        a->nogo = n;
    }
    for (unsigned i = 0; i < seals; i++) {   /* SEALS: after the kill volume */
        ff_seal_t *q = &out->seal[i];
        ffaf_floats(&c, q->c, 2); ffaf_floats(&c, q->n, 2);
        q->half = ffaf_f32(&c); q->z0 = ffaf_f32(&c); q->z1 = ffaf_f32(&c);
        q->portal = ffaf_i16(&c); q->door_row = ffaf_i16(&c);
        if (c.bad || q->half <= 0.0f || q->z1 <= q->z0 || q->portal < 0 || q->door_row < -1) goto bad;
    }
    if (c.bad || c.left != 0) goto bad;
    a->seal_count = (uint8_t)seals;
    a->seal = seals ? out->seal : NULL;
    a->map = out->map; a->bsp = out->bsp; a->name = out->name;
    a->pick = FF_PICK_CONTRACT;
    return FFAF_OK;
bad:
    dce_memset(out, 0, sizeof(*out));
    return FFAF_E_RECORD;
}

/* Reads contract's piece from the arenas file at path into out (one heap block of the caller's, never copied). FFAF_OK, or the reason as a negative FFAF_E_*; out is cleared on failure. The
 * record is read into a temporary block that is freed before this returns. */
static inline int ffaf_load(const char *path, int contract, ffaf_piece_t *out) {
    dce_memset(out, 0, sizeof(*out));
    FILE *f = sh4der_asset_fopen(path, "rb");
    if (!f) return FFAF_E_OPEN;
    uint8_t head[8], index[FFAF_MAX_PIECES * 20];
    int rc = FFAF_E_HEADER;
    const unsigned version = fread(head, 1, sizeof(head), f) == sizeof(head) && !memcmp(head, "DFAR", 4) ? (unsigned)(head[4] | head[5] << 8) : 0u;
    if (version != 1u && version != FFAF_VERSION) goto done;
    const unsigned count = (unsigned)(head[6] | head[7] << 8), entry = version == 1u ? 12u : 20u;
    if (count == 0 || count > FFAF_MAX_PIECES || fread(index, entry, count, f) != count) goto done;
    if (fseek(f, 0, SEEK_END) != 0) goto done;
    const long size_l = ftell(f);
    if (size_l < 0) goto done;
    const uint32_t size = (uint32_t)size_l, first = 8u + entry * count;
    uint32_t off = 0, len = 0, nav_off = 0, nav_len = 0;
    int found = 0, last = 0;
    for (unsigned i = 0; i < count; i++) {
        const uint8_t *e = index + entry * i;
        const uint32_t o = ffaf_u32(e + 4), l = ffaf_u32(e + 8), no = entry == 20u ? ffaf_u32(e + 12) : 0u, nl = entry == 20u ? ffaf_u32(e + 16) : 0u;
        if (e[0] < 1 || e[0] > FFAF_CONTRACTS || e[0] <= last || e[1] || e[2] || e[3] || o < first || l == 0 || l > FFAF_REC_MAX || o > size || l > size - o) goto done;
        if ((no == 0) != (nl == 0) || (nl && (no < first || nl < 12u || nl > FFAF_NAV_MAX || no > size || nl > size - no || (no & 3u)))) goto done;   /* a graph: inside the file, 4-aligned */
        last = e[0];
        if (e[0] == contract) { found = 1; off = o; len = l; nav_off = no; nav_len = nl; }
    }
    if (!found) { rc = FFAF_E_NOT_FOUND; goto done; }
    uint8_t *rec = (uint8_t *)malloc(len);
    if (!rec) { rc = FFAF_E_MEM; goto done; }
    rc = fseek(f, (long)off, SEEK_SET) == 0 && fread(rec, 1, len, f) == len ? ffaf_parse(rec, len, contract, out) : FFAF_E_RECORD;
    free(rec);
    if (rc == FFAF_OK) { out->nav_off = nav_off; out->nav_len = nav_len; }
done:
    fclose(f);
    return rc;
}

/* #410: the piece's walk graph (piece->nav_len bytes) into buf (the caller's block, 4-aligned, at least that long). FFAF_OK, or FFAF_E_OPEN / FFAF_E_RECORD; the bytes are parsed by mp_nav_parse. */
static inline int ffaf_read_nav(const char *path, const ffaf_piece_t *piece, void *buf) {
    if (!piece->nav_len) return FFAF_E_NOT_FOUND;
    FILE *f = sh4der_asset_fopen(path, "rb");
    if (!f) return FFAF_E_OPEN;
    const int rc = fseek(f, (long)piece->nav_off, SEEK_SET) == 0 && fread(buf, 1, piece->nav_len, f) == piece->nav_len ? FFAF_OK : FFAF_E_RECORD;
    fclose(f);
    return rc;
}

#endif
