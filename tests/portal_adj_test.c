/* Host test for src/portal_adj.h: a walk over the adjacency lists reaches the same clusters, in the same order, as scanning every portal. */
#include <stdio.h>
#include <stdlib.h>
#include "portal_adj.h"

typedef struct { int16_t front, back; uint32_t first_vert, vert_count; float centroid[3]; uint32_t pad; } portal_t;   /* DCBS portal record */

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static uint32_t lcg = 777;
static uint32_t rnd(uint32_t n) { lcg = lcg * 1664525u + 1013904223u; return (lcg >> 8) % n; }

int main(void) {
    for (int round = 0; round < 50; round++) {
        uint32_t clusters = 2 + rnd(255), portals = rnd(400);
        portal_t *p = calloc(portals ? portals : 1, sizeof(*p));
        for (uint32_t i = 0; i < portals; i++) {
            p[i].front = (int16_t)(rnd(clusters + 3) - 2);   /* includes -1, -2 and out of range ends */
            p[i].back = rnd(8) ? (int16_t)rnd(clusters) : p[i].front;   /* some portals join a cluster to itself */
        }
        uint32_t start[257];
        uint16_t *items = malloc((2 * portals + 1) * sizeof(uint16_t));
        uint32_t total = portal_adj_build(p, sizeof(portal_t), portals, clusters, start, items);
        CHECK(total == start[clusters]);
        for (uint32_t c = 0; c < clusters; c++) {
            /* the brute scan of level.c: portals touching c in ascending order */
            uint32_t k = start[c];
            for (uint32_t i = 0; i < portals; i++) {
                int touches = p[i].front == (int)c || p[i].back == (int)c;
                if (!touches) continue;
                CHECK(k < start[c + 1] && items[k] == i);
                k++;
            }
            CHECK(k == start[c + 1]);
        }
        free(p);
        free(items);
    }
    printf(failures ? "FAILED\n" : "portal_adj_test: ok\n");
    return failures != 0;
}
