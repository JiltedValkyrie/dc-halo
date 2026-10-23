/* Host test of src/shadow_proxy.h (the shadow proxy rows of shadow_proxy.pak). Built by tests/test_shadow_proxy.py; argv[1] (optional): a DCSP pak written by
 * tools/assets/shadow_proxy.py, argv[2]: a model tag in it, argv[3]: that row's vertex count, argv[4]: its triangle count. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shadow_proxy.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

/* A row of nv vertices (a ring on the floor, node = i % nodes) and nt triangles over them. */
static uint32_t make_row(uint8_t *out, unsigned nv, unsigned nt, unsigned nodes) {
    uint16_t h[2] = { (uint16_t)nv, (uint16_t)nt };
    memcpy(out, h, 4);
    uint8_t *p = out + 4;
    for (unsigned i = 0; i < nv; i++, p += SHADOW_PROXY_VERTEX_BYTES) {
        float v[3] = { (float)i * 0.01f, (float)(i * 2) * 0.01f, 0.5f };
        memset(p, 0, SHADOW_PROXY_VERTEX_BYTES);
        memcpy(p, v, 12);
        p[12] = (uint8_t)(i % nodes);
    }
    for (unsigned t = 0; t < nt; t++, p += SHADOW_PROXY_TRIANGLE_BYTES) {
        uint16_t tri[4] = { (uint16_t)(t % nv), (uint16_t)((t + 1) % nv), (uint16_t)((t + 2) % nv), 0 };
        memcpy(p, tri, 8);
    }
    return (uint32_t)(p - out);
}

int main(int argc, char **argv) {
    static uint8_t row[4 + SHADOW_PROXY_MAX_VERTS * 16 + SHADOW_PROXY_MAX_TRIS * 8 + 64];
    shadow_proxy_t pr;
    uint32_t size = make_row(row, 78, 152, 15);
    CHECK(size == 4 + 78 * 16 + 152 * 8, "row size %u", size);
    CHECK(shadow_proxy_parse(row, size, 20, &pr) && pr.nv == 78 && pr.nt == 152, "the crewman sized row parses");
    float pos[3];
    unsigned node, idx[3];
    shadow_proxy_vertex(&pr, 5, pos, &node);
    CHECK(fabsf(pos[0] - 0.05f) < 1e-6f && fabsf(pos[1] - 0.10f) < 1e-6f && fabsf(pos[2] - 0.5f) < 1e-6f && node == 5, "vertex 5: %f %f %f node %u", pos[0], pos[1], pos[2], node);
    shadow_proxy_triangle(&pr, 3, idx);
    CHECK(idx[0] == 3 && idx[1] == 4 && idx[2] == 5, "triangle 3: %u %u %u", idx[0], idx[1], idx[2]);
    CHECK(shadow_proxy_parse(row, size, 15, &pr), "node 14 of 15 nodes is in range");
    CHECK(!shadow_proxy_parse(row, size, 14, &pr) && pr.nv == 0, "a node past the model's node count is refused and the result zeroed");
    CHECK(!shadow_proxy_parse(row, size - 1, 20, &pr), "a truncated row is refused");
    CHECK(!shadow_proxy_parse(NULL, 0, 20, &pr) && !shadow_proxy_parse(row, 3, 20, &pr), "no row, a short header");
    {   /* limits and bad content */
        uint8_t big[4 + 161 * 16 + 8 + 8];
        uint32_t s = make_row(big, 161, 1, 15);
        CHECK(!shadow_proxy_parse(big, s, 20, &pr), "161 vertices is over the limit");
        uint8_t bad[4 + 4 * 16 + 8];
        s = make_row(bad, 4, 1, 4);
        uint16_t tri[4] = { 0, 1, 4, 0 };   /* index 4 of 4 vertices */
        memcpy(bad + 4 + 4 * 16, tri, 8);
        CHECK(!shadow_proxy_parse(bad, s, 20, &pr), "a triangle index past the vertices is refused");
        s = make_row(bad, 4, 1, 4);
        const float nan = NAN;
        memcpy(bad + 4, &nan, 4);
        CHECK(!shadow_proxy_parse(bad, s, 20, &pr), "a NaN vertex is refused");
        s = make_row(bad, 4, 0, 4);
        CHECK(!shadow_proxy_parse(bad, s, 20, &pr), "no triangles is no proxy");
    }
    {   /* the pak */
        uint8_t pak[512];
        memset(pak, 0, sizeof(pak));
        memcpy(pak, "DCSP", 4);
        uint32_t head[2] = { 1, 2 };
        memcpy(pak + 4, head, 8);
        uint32_t rows[6] = { 402, 64, 40, 1386, 128, 24 };   /* tag, offset, size */
        memcpy(pak + 12, rows, 24);
        const uint8_t *found;
        uint32_t fsize;
        CHECK(shadow_proxy_pak_find(pak, sizeof(pak), 402, &found, &fsize) && found == pak + 64 && fsize == 40, "tag 402");
        CHECK(shadow_proxy_pak_find(pak, sizeof(pak), 1386, &found, &fsize) && found == pak + 128 && fsize == 24, "tag 1386");
        CHECK(!shadow_proxy_pak_find(pak, sizeof(pak), 7, &found, &fsize), "no row for tag 7");
        CHECK(!shadow_proxy_pak_find(pak, 100, 402, &found, &fsize) || fsize <= 100, "a short pak gives no row past its end");
        CHECK(!shadow_proxy_pak_find(pak, 63, 402, &found, &fsize), "a row past the end of the pak is refused");
        pak[0] = 'X';
        CHECK(!shadow_proxy_pak_find(pak, sizeof(pak), 402, &found, &fsize), "wrong magic");
        pak[0] = 'D'; pak[4] = 2;
        CHECK(!shadow_proxy_pak_find(pak, sizeof(pak), 402, &found, &fsize), "wrong version");
        CHECK(!shadow_proxy_pak_find(NULL, 0, 1, &found, &fsize), "no pak");
    }
    if (argc >= 5) {   /* a pak written by the tool */
        FILE *f = fopen(argv[1], "rb");
        CHECK(f != NULL, "the pak %s", argv[1]);
        if (f) {
            static uint8_t buf[1 << 18];
            const size_t n = fread(buf, 1, sizeof(buf), f);
            fclose(f);
            const uint8_t *found;
            uint32_t fsize;
            const uint32_t tag = (uint32_t)atoi(argv[2]);
            CHECK(shadow_proxy_pak_find(buf, (uint32_t)n, tag, &found, &fsize), "tag %u in the tool's pak", tag);
            if (found && shadow_proxy_pak_find(buf, (uint32_t)n, tag, &found, &fsize)) {
                CHECK(shadow_proxy_parse(found, fsize, 64, &pr) && pr.nv == (unsigned)atoi(argv[3]) && pr.nt == (unsigned)atoi(argv[4]), "the tool's row parses: %u vertices %u triangles", pr.nv, pr.nt);
                int sorted = 1;
                unsigned last = 0;
                for (unsigned i = 0; i < pr.nv; i++) {
                    shadow_proxy_vertex(&pr, i, pos, &node);
                    if (node < last) sorted = 0;
                    last = node;
                }
                CHECK(sorted, "the tool sorts the vertices by node (one matrix load a node)");
            }
        }
    }
    if (failures) return 1;
    printf("shadow_proxy_test: ok\n");
    return 0;
}
