/* Host driver for src/planarfog.h (tests/test_planarfog.py feeds it). Usage: planarfog_test <file.dcf>, then lines on stdin:
 *   S designator cx cy cz a_start a_end a_max   -> planarfog_select: "mode pmax pe ae"
 *   D x y z view_depth                          -> planarfog_density: "p"
 *   C view_depth                                -> planarfog_colour: "r g b"
 *   V m0 .. m11                                 -> planarfog_view (a column major 3x4 world -> view): "ok"
 *   W x y z                                     -> planarfog_density_view at a view space point: "p" */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "planarfog.h"

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    FILE *fp = fopen(argv[1], "rb");
    if (!fp) return 3;
    static uint32_t buf[4096];
    size_t size = fread(buf, 1, sizeof(buf), fp);
    fclose(fp);
    planarfog_set_t s;
    int r = planarfog_parse(&s, (const uint8_t *)buf, size);
    printf("parse %d %u %u %u\n", r, (unsigned)s.plane_count, (unsigned)s.region_count, (unsigned)s.fog_count);
    planarfog_frame_t f;
    memset(&f, 0, sizeof(f));
    char line[256];
    while (fgets(line, sizeof(line), stdin)) {
        int d;
        float v[7];
        if (sscanf(line, "S %d %f %f %f %f %f %f", &d, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == 7) {
            int on = planarfog_select(&s, d, v, v[3], v[4], v[5], &f);
            printf("%d %d %.6g %.6g %.6g\n", on, f.mode, f.pmax, f.pe, f.ae);
        } else if (sscanf(line, "D %f %f %f %f", &v[0], &v[1], &v[2], &v[3]) == 4) {
            printf("%.6g\n", planarfog_density(&f, v[0], v[1], v[2], v[3]));
        } else if (line[0] == 'V') {
            float m[12];
            if (sscanf(line + 1, "%f %f %f %f %f %f %f %f %f %f %f %f", &m[0], &m[1], &m[2], &m[3], &m[4], &m[5], &m[6], &m[7], &m[8], &m[9], &m[10],
                       &m[11]) == 12) {
                planarfog_view(&f, m);
                printf("ok\n");
            } else printf("?\n");
        } else if (sscanf(line, "W %f %f %f", &v[0], &v[1], &v[2]) == 3) {
            printf("%.6g\n", planarfog_density_view(&f, v[0], v[1], v[2]));
        } else if (sscanf(line, "C %f", &v[0]) == 1) {
            float rgb[3];
            planarfog_colour(&f, v[0], rgb);
            printf("%.6g %.6g %.6g\n", rgb[0], rgb[1], rgb[2]);
        } else printf("?\n");
    }
    return 0;
}
