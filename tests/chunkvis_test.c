/* Host driver for src/chunkvis.c (tests/test_chunkvis.py). argv[1] = a .vis file, argv[2] = the BSP's chunk count; commands on stdin, one result line each:
 *   E x y z      chunkvis_cell at the eye -> "cell <index of the bit set in the file>" or "none"
 *   D x y z c    the cell's bit for chunk c -> "1" / "0", "none" with no cell */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "chunkvis.h"

int main(int argc, char **argv) {
    chunkvis_t v;
    if (argc < 3) return 2;
    int r = chunkvis_load(&v, argv[1], (uint32_t)atoi(argv[2]));
    printf("load %d %u %u %u\n", r, (unsigned)v.cell_count, (unsigned)v.nx, (unsigned)v.ny);
    if (r < 0) return 0;
    char line[256];
    while (fgets(line, sizeof(line), stdin)) {
        float e[3];
        unsigned c;
        if (sscanf(line, "E %f %f %f", &e[0], &e[1], &e[2]) == 3) {
            const uint32_t *cell = chunkvis_cell(&v, e);
            if (cell) printf("cell %ld\n", (long)((cell - v.bits) / v.words));
            else printf("none\n");
        } else if (sscanf(line, "D %f %f %f %u", &e[0], &e[1], &e[2], &c) == 4) {
            const uint32_t *cell = chunkvis_cell(&v, e);
            if (cell) printf("%d\n", chunkvis_drawn(cell, c));
            else printf("none\n");
        } else printf("?\n");
    }
    chunkvis_free(&v);
    return 0;
}
