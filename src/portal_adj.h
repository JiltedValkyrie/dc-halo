/* Portal adjacency for the portal walk (PERF_PLAN phase 5): per cluster, the portals that touch it, in ascending portal order, so a visit
 * to a cluster loops its own few portals instead of scanning every portal of the BSP. Portable (host tested by tests/portal_adj_test.c).
 * `portals` is an array of records whose first two fields are int16 front and back cluster (DCBS portal, 28 bytes: bsp_portal in level.c);
 * a portal with a front or back outside 0..cluster_count-1 is listed under the cluster that is valid, and a portal with front == back
 * is listed once. start has cluster_count + 1 entries; items has room for 2 * portal_count. Returns the number of items. */
#ifndef PORTAL_ADJ_H
#define PORTAL_ADJ_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

static inline uint32_t portal_adj_build(const void *portals, size_t stride, uint32_t portal_count, uint32_t cluster_count,
                                        uint32_t *start, uint16_t *items) {
    dce_memset(start, 0, (cluster_count + 1) * sizeof(uint32_t));
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {   /* counts -> starts */
            uint32_t total = 0;
            for (uint32_t c = 0; c < cluster_count; c++) { uint32_t n = start[c]; start[c] = total; total += n; }
            start[cluster_count] = total;
        }
        uint32_t fill[256];   /* next free slot per cluster; clusters are at most 256 (level.c visible[256]) */
        if (pass == 1) for (uint32_t c = 0; c < cluster_count && c < 256; c++) fill[c] = start[c];
        for (uint32_t p = 0; p < portal_count; p++) {
            const int16_t *fb = (const int16_t *)((const uint8_t *)portals + (size_t)p * stride);
            int ends[2] = { fb[0], fb[1] };
            for (int e = 0; e < 2; e++) {
                int c = ends[e];
                if (c < 0 || (uint32_t)c >= cluster_count || (e == 1 && ends[1] == ends[0])) continue;
                if (pass == 0) start[c]++;
                else items[fill[c]++] = (uint16_t)p;
            }
        }
    }
    return start[cluster_count];
}

#endif
