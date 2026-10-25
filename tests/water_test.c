/* Host driver for src/water.h (tests/test_water.py feeds it). Usage: water_test <file.dcw>, then lines on stdin:
 *   R designator x y z   -> water_region_at: the region, -1 none
 *   U designator x y z   -> water_underwater: 0 / 1
 *   M designator x0 y0 z0 x1 y1 z1 -> water_media (and the pre-test): "0" or "t nx ny nz material" */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "water.h"

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    FILE *fp = fopen(argv[1], "rb");
    if (!fp) return 3;
    static uint32_t buf[4096];
    size_t size = fread(buf, 1, sizeof(buf), fp);
    fclose(fp);
    water_set_t s;
    int r = water_parse(&s, (const uint8_t *)buf, size);
    printf("parse %d %u %u\n", r, (unsigned)s.plane_count, (unsigned)s.region_count);
    char line[256];
    while (fgets(line, sizeof(line), stdin)) {
        int d;
        float p[3], q[3];
        if (sscanf(line, "R %d %f %f %f", &d, &p[0], &p[1], &p[2]) == 4) printf("%d\n", water_region_at(&s, d, p));
        else if (sscanf(line, "U %d %f %f %f", &d, &p[0], &p[1], &p[2]) == 4) printf("%d\n", water_underwater(&s, d, p));
        else if (sscanf(line, "M %d %f %f %f %f %f %f", &d, &p[0], &p[1], &p[2], &q[0], &q[1], &q[2]) == 7) {
            float t, n[3];
            int material;
            const int may = water_segment_may_cross(&s, p, q);
            if (water_media(&s, d, p, q, &t, n, &material)) printf("%.4f %g %g %g %d%s\n", t, n[0], n[1], n[2], material, may ? "" : " NOPRETEST");
            else printf("0\n");
        } else printf("?\n");
    }
    return 0;
}
