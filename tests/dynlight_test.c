/* Host driver for src/dynlight.c (tests/test_dynlight.py). argv[1] = a .dyl file; commands on stdin, one result line each:
 *   B obj placement present                   bind an object row
 *   P light px py pz fx fy fz ux uy uz        the light's creation pose (placed, cluster -1)
 *   I obj a b c d                             the object's incoming a..d
 *   U ticks                                   dynlight_update_functions -> "ok"
 *   F cx cy cz seconds                        dynlight_frame (all clusters) -> "count" then per light "object r g b radius fscale foffset gel"
 *   K cx cy cz radius owner                   dynlight_pick -> "count i0 i1"
 *   S px py pz nx ny nz                       dynlight_shade with every frame light (world, gain 1) -> "r g b"
 *   G gel x y z                               dynlight_gel_sample -> "r g b"
 *   L tag                                     dynlight_shader_lit -> 0 / 1
 *   C                                         the flare count
 *   E i                                       dynlight_flare_eval -> "1 x y z fx fy fz r g b alpha scale" or "0"
 *   W i depth scale cosine                    dynlight_flare_brightness(dynlight_flare_cone(cosine)) -> value
 *   X tag seconds                             dynlight_self_illum + dynlight_si_colour -> "r g b scale" (-1 none) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dynlight.h"

int main(int argc, char **argv) {
    dynlight_set_t s;
    if (argc < 2) return 2;
    int r = dynlight_load(&s, argv[1]);
    printf("load %d %u %u %u %u %u %u\n", r, (unsigned)s.object_count, (unsigned)s.light_count, (unsigned)s.fn_count, (unsigned)s.gel_count,
           (unsigned)s.lit_shader_count, (unsigned)s.cc_count);
    if (r < 0) return 0;
    dynlight_frame_t f;
    memset(&f, 0, sizeof(f));
    char line[512];
    while (fgets(line, sizeof(line), stdin)) {
        unsigned a, b, c;
        float v[10];
        if (sscanf(line, "B %u %u %u", &a, &b, &c) == 3) {
            s.placement[a] = (int16_t)b;
            s.present[a] = (uint8_t)c;
            printf("ok\n");
        } else if (sscanf(line, "P %u %f %f %f %f %f %f %f %f %f", &a, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8]) == 10) {
            memcpy(s.pose[a], v, sizeof(float) * 9);
            s.placed[a] = 1;
            printf("ok\n");
        } else if (sscanf(line, "I %u %f %f %f %f", &a, &v[0], &v[1], &v[2], &v[3]) == 5) {
            memcpy(s.incoming[a], v, sizeof(float) * 4);
            printf("ok\n");
        } else if (sscanf(line, "U %u", &a) == 1) {
            dynlight_update_functions(&s, a);
            printf("ok\n");
        } else if (sscanf(line, "F %f %f %f %f", &v[0], &v[1], &v[2], &v[3]) == 4) {
            dynlight_frame(&s, &f, v, v[3], NULL, NULL);
            printf("%d", f.count);
            for (int k = 0; k < f.count; k++)
                printf(" | %d %.6g %.6g %.6g %.6g %.6g %.6g %d", f.l[k].object, f.l[k].colour[0], f.l[k].colour[1], f.l[k].colour[2], f.l[k].radius,
                       f.l[k].fscale, f.l[k].foffset, f.l[k].gel);
            printf("\n");
        } else if (sscanf(line, "K %f %f %f %f %u", &v[0], &v[1], &v[2], &v[3], &a) == 5) {
            int idx[DYNLIGHT_PER_OBJECT] = { -1, -1 };
            int n = dynlight_pick(&f, &s, v, v[3], (int)a, idx);
            printf("%d %d %d\n", n, idx[0], idx[1]);
        } else if (sscanf(line, "M %f %f %f %f %u %u", &v[0], &v[1], &v[2], &v[3], &a, &b) == 6) {   /* #299: dynlight_pick_for with an object class */
            int idx[DYNLIGHT_PER_OBJECT] = { -1, -1 };
            int n = dynlight_pick_for(&f, &s, v, v[3], (int)a, b, idx);
            printf("%d %d %d\n", n, idx[0], idx[1]);
        } else if (sscanf(line, "R %f %f %f %f %u %u", &v[0], &v[1], &v[2], &v[3], &a, &b) == 6) {   /* dynlight_reach_for: up to 3, brightest first */
            int idx[3] = { -1, -1, -1 };
            float inten[3] = { 0, 0, 0 };
            int n = dynlight_reach_for(f.l, f.count, &s, v, v[3], (int)a, b, idx, inten, 3);
            printf("%d %d %d %d\n", n, idx[0], idx[1], idx[2]);
        } else if (sscanf(line, "A %u %u", &a, &b) == 2) {   /* dynlight_light_affects(flags, class) */
            printf("%d\n", dynlight_light_affects(a, b));
        } else if (sscanf(line, "S %f %f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == 6) {
            dynlight_draw_t d;
            d.count = 0;
            for (int k = 0; k < f.count; k++) dynlight_draw_world(&s, &f.l[k], 1.0f, &d.l[d.count++]);
            float rgb[3] = { 0, 0, 0 };
            dynlight_shade(&d, v[0], v[1], v[2], v[3], v[4], v[5], rgb);
            printf("%.6g %.6g %.6g\n", rgb[0], rgb[1], rgb[2]);
        } else if (sscanf(line, "G %u %f %f %f", &a, &v[0], &v[1], &v[2]) == 4) {
            float rgb[3];
            dynlight_gel_sample(s.gels + (size_t)a * DYNLIGHT_GEL_BYTES, v[0], v[1], v[2], rgb);
            printf("%.6g %.6g %.6g\n", rgb[0], rgb[1], rgb[2]);
        } else if (sscanf(line, "X %u %f", &a, &v[0]) == 2) {
            const dynlight_si_t *si = dynlight_self_illum(&s, a);
            float rgb[3] = { -1, -1, -1 };
            if (si) dynlight_si_colour(si, v[0], rgb);
            printf("%.6g %.6g %.6g %.6g\n", rgb[0], rgb[1], rgb[2], si ? si->scale : -1.0f);
        } else if (sscanf(line, "A %u", &a) == 1) {   /* the lamp glow bake's light: switched fully on */
            dynlight_frame_light_t l;
            if (dynlight_full(&s, a, &l)) printf("1 %.6g %.6g %.6g %.6g\n", l.colour[0], l.colour[1], l.colour[2], l.radius);
            else printf("0\n");
        } else if (line[0] == 'C') {
            printf("%u\n", (unsigned)s.flare_count);
        } else if (sscanf(line, "E %u", &a) == 1) {
            dynlight_flare_frame_t fr;
            if (dynlight_flare_eval(&s, a, &fr))
                printf("1 %.6g %.6g %.6g %.6g %.6g %.6g %.6g %.6g %.6g %.6g %.6g\n", fr.pos[0], fr.pos[1], fr.pos[2], fr.fwd[0], fr.fwd[1], fr.fwd[2], fr.rgb[0], fr.rgb[1],
                       fr.rgb[2], fr.alpha, fr.scale);
            else printf("0\n");
        } else if (sscanf(line, "W %u %f %f %f", &a, &v[0], &v[1], &v[2]) == 4) {
            printf("%.6g\n", dynlight_flare_brightness(&s.flares[a], v[0], v[1], dynlight_flare_cone(&s.flares[a], v[2])));
        } else if (sscanf(line, "L %u", &a) == 1) {
            printf("%d\n", dynlight_shader_lit(&s, a));
        } else printf("?\n");
    }
    dynlight_free(&s);
    return 0;
}
