/* Host test for src/anim.c PERF #2: the clip data read with typed loads (4 aligned) and with memcpy (not aligned) must give BIT-IDENTICAL orientations.
 *   gcc -std=gnu17 -Ithird_party/SH4DER-PVR/third_party/sh4zam/include -Isrc tests/anim_typed_loads_test.c src/anim.c third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm -o anim_typed_loads_test
 * Every graph (DCN2 blob) of the anims.pak files given on the command line is read twice: from a 4 aligned copy (the typed path) and from a copy 2 bytes off (the memcpy path, the
 * old code's reads); every clip is evaluated by anim_orient_base (several times, blends and the end), anim_orient_overlay (scales 1 and 0.6), anim_orient_overlay_continuous and
 * anim_orient_overlay_grid, and the output bytes are hashed. Prints "graphs G clips C hash H"; exit 1 when the two copies differ. With no pak given only a synthetic graph is checked.
 * Compiled against the pre-change anim.c the same driver gave the same hash (Senior, 2026-11-06, all real anims.pak files): the proof that the change moves no bit. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n + 16);
    if (fread(b, 1, *n, f) != *n) { free(b); b = NULL; }
    fclose(f);
    return b;
}

static uint64_t hash_of(uint64_t h, const void *p, size_t n) {
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ull; }
    return h;
}

static uint32_t rnd_state = 12345u;
static uint32_t rnd(void) { rnd_state = rnd_state * 1664525u + 1013904223u; return rnd_state >> 8; }

/* one graph through every reader; returns the hash of every output */
static uint64_t run_graph(const anim_set_t *set, unsigned long *clips) {
    uint64_t h = 1469598103934665603ull;
    const size_t bytes = (size_t)set->node_count * sizeof(anim_orient_t);
    anim_orient_t rest[ANIM_MAX_NODES], io[ANIM_MAX_NODES];
    anim_orient_base(set, -1, 0.0f, rest);
    rnd_state = 12345u;   /* the same draws for both copies */
    for (int a = 0; a < set->anim_count; a++) {
        uint16_t frames;
        memcpy(&frames, set->table + 48 * (size_t)a + 32, 2);
        (*clips)++;
        if (!anim_is_overlay(set, a)) {
            const float times[] = { 0.0f, 0.37f, 1.0f, 1.5f, frames * 0.5f, frames - 1.2f, frames - 1.0f, frames + 3.0f };
            for (unsigned k = 0; k < sizeof(times) / sizeof(times[0]); k++) {
                if (times[k] < 0.0f) continue;
                anim_orient_base(set, a, times[k], io);
                h = hash_of(h, io, bytes);
            }
            continue;
        }
        for (int f = 0; f < frames; f++)
            for (int s = 0; s < 2; s++) {
                memcpy(io, rest, bytes);
                anim_orient_overlay(set, a, f, s ? 0.6f : 1.0f, io);
                h = hash_of(h, io, bytes);
            }
        const float cont[] = { 0.0f, 0.5f, frames - 1.0f, frames - 0.4f, frames + 2.0f };
        for (unsigned k = 0; k < sizeof(cont) / sizeof(cont[0]); k++)
            for (int s = 0; s < 2; s++) {
                memcpy(io, rest, bytes);
                anim_orient_overlay_continuous(set, a, cont[k], s ? 0.6f : 1.0f, io);
                h = hash_of(h, io, bytes);
            }
        for (int k = 0; k < 6 && frames > 0; k++) {
            int16_t cell[4];
            for (int c = 0; c < 4; c++) cell[c] = (int16_t)(rnd() % frames);
            memcpy(io, rest, bytes);
            anim_orient_overlay_grid(set, a, cell, (rnd() & 255) / 255.0f, (rnd() & 255) / 255.0f, io);
            h = hash_of(h, io, bytes);
        }
    }
    return h;
}

/* the blob copied to an address `skew` bytes past a 8 aligned one */
static int read_graph(const uint8_t *blob, size_t size, unsigned skew, unsigned long *clips, uint64_t *h) {
    uint8_t *raw = malloc(size + 16);
    uint8_t *copy = raw + skew;   /* malloc returns 8 or 16 aligned: skew 0 is 4 aligned, skew 2 is not */
    memcpy(copy, blob, size);
    anim_set_t set;
    int bad = anim_set_init(&set, copy, size);
    if (!bad) *h = run_graph(&set, clips);
    free(raw);
    return bad;
}

static int failures;
static unsigned long graphs, clips_total;
static uint64_t total = 1469598103934665603ull;

static void check_graph(const char *name, const uint8_t *blob, size_t size) {
    unsigned long c0 = 0, c1 = 0;
    uint64_t a = 0, b = 0;
    if (read_graph(blob, size, 0, &c0, &a)) return;
    if (read_graph(blob, size, 2, &c1, &b)) { printf("FAIL: %s reads from 4 aligned but not from a skewed copy\n", name); failures++; return; }
    if (a != b || c0 != c1) { printf("FAIL: %s typed loads %016llx != memcpy loads %016llx\n", name, (unsigned long long)a, (unsigned long long)b); failures++; }
    graphs++; clips_total += c0;
    total = hash_of(total, &a, sizeof(a));
}

/* a small hand-made graph: 3 nodes, a base clip of 3 frames and an overlay of 2, with unaligned-looking values */
static void synthetic(void) {
    uint8_t blob[1024];
    memset(blob, 0, sizeof(blob));
    memcpy(blob, "DCN2", 4);
    uint16_t nodes = 3, clips = 2;
    memcpy(blob + 4, &nodes, 2); memcpy(blob + 6, &clips, 2);
    memset(blob + 8, 0xff, 56);                          /* slots: -1 */
    int16_t parents[3] = { -1, 0, 1 };
    memcpy(blob + 64, parents, 6);
    const size_t table = 64 + 8;
    uint32_t data = (uint32_t)(table + 2 * 48);
    for (int i = 0; i < 2; i++) {
        uint8_t *e = blob + table + 48 * i;
        uint16_t frames = i ? 2 : 3, type = (uint16_t)i;
        memcpy(e + 32, &frames, 2); memcpy(e + 38, &type, 2);
        uint32_t off = data + (uint32_t)i * 256;
        memcpy(e + 40, &off, 4);
    }
    for (int i = 0; i < 2; i++) {
        uint8_t *d = blob + data + 256 * i;
        d[0] = 3; d[1] = 2; d[2] = 1;                    /* node 0 both channels, node 1 translation, node 2 rotation */
        int16_t q[4] = { 1000, -2000, 3000, 30000 };
        float p[3] = { 1.5f, -2.25f, 3.125f };
        for (int n = 0; n < 3; n++) { memcpy(d + 4 + 20 * n, q, 8); memcpy(d + 4 + 20 * n + 8, p, 12); }
        uint8_t *f = d + 4 + 60;
        for (int fr = 0; fr < 3; fr++) {
            q[0] = (int16_t)(1000 * fr + 7); p[0] = 0.5f * (float)fr + 0.25f;
            memcpy(f, q, 8); f += 8; memcpy(f, p, 12); f += 12;   /* node 0 */
            memcpy(f, p, 12); f += 12;                            /* node 1 */
            memcpy(f, q, 8); f += 8;                              /* node 2 */
        }
    }
    check_graph("synthetic", blob, sizeof(blob));
}

int main(int argc, char **argv) {
    synthetic();
    for (int i = 1; i < argc; i++) {
        size_t n;
        uint8_t *pak = slurp(argv[i], &n);
        if (!pak) continue;
        uint32_t count;
        memcpy(&count, pak + 4, 4);
        for (uint32_t k = 0; k < count; k++) {
            uint32_t row[3];
            memcpy(row, pak + 8 + 12 * k, 12);
            if (!(row[0] & 0x80000000u) || row[1] + (size_t)row[2] > n || row[2] < 64 || memcmp(pak + row[1], "DCN2", 4)) continue;
            check_graph(argv[i], pak + row[1], row[2]);
        }
        free(pak);
    }
    if (failures) { printf("FAILED (%d)\n", failures); return 1; }
    printf("graphs %lu clips %lu hash %016llx\n", graphs, clips_total, (unsigned long long)total);
    return 0;
}
