/* S0 (JUMP plan 2026-11-09, host only, 0 bytes): can OpenCE's biped mover (src/bipmove.c through src/actor_mover.c) WALK from a walkable nav node up to a node the baked graph
 * calls an ISLAND (no walk link climbs to it)? tools/assets/mp_nav_climb.py writes the pairs and runs this.
 *
 *   gcc -std=gnu17 -O2 -Wall -Wextra -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include -Dmemalign(a,n)=malloc(n) tests/mp_nav_climb_probe.c src/ai.c src/ai_nav.c src/campaign.c src/gameplay.c src/weapon.c
 *       src/collision.c src/actor_mover.c src/bipmove.c src/objcoll.c -lm
 *   mp_nav_climb_probe <map .dcc> <map .dcm> <pairs.txt>        pairs.txt: one pair a line, "ax ay az bx by bz" (feet positions)
 * Per pair: the stateless mover probe (amove_probe_reach) walks the line a -> b in legs of at most 4 wu with the marine's biped row (the closest the .dcm of a CE multiplayer map
 * has to the cyborg: the mover reads the row of the kind when the variant has none); prints "OK|BLOCKED reach x.xx end x y z" and whether the end is within 0.6 wu of b. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actor_mover.h"
#include "collision.h"

int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "usage: %s <dcc> <dcm> <pairs.txt>\n", argv[0]); return 2; }
    if (coll_load(argv[1]) != 0) { fprintf(stderr, "coll_load failed\n"); return 2; }
    amove_set_enabled(1);
    if (amove_load(argv[2]) != 0) { fprintf(stderr, "amove_load failed\n"); return 2; }
    FILE *f = fopen(argv[3], "r");
    if (!f) return 2;
    float a[3], b[3];
    int n = 0, reached = 0;
    while (fscanf(f, "%f %f %f %f %f %f", &a[0], &a[1], &a[2], &b[0], &b[1], &b[2]) == 6) {
        amove_body_t who = { 1u, 0xFFFFFFFFu, GP_MARINE, 0, atan2f(b[1] - a[1], b[0] - a[0]) };
        float pos[3] = { a[0], a[1], a[2] };
        float total = hypotf(b[0] - a[0], b[1] - a[1]), done = 0.0f, last_reach = 1.0f;
        int blocked = 0;
        while (done < total - 0.01f && !blocked) {
            const float leg = fminf(4.0f, total - done), ux = (b[0] - a[0]) / total, uy = (b[1] - a[1]) / total;
            const float delta[3] = { ux * leg, uy * leg, 0.0f };
            float before[3] = { pos[0], pos[1], pos[2] };
            blocked = amove_probe_reach(&who, pos, delta, &last_reach);
            done += hypotf(pos[0] - before[0], pos[1] - before[1]);
            if (!blocked && last_reach < 0.97f) blocked = 1;
            if (hypotf(pos[0] - before[0], pos[1] - before[1]) < 0.01f) blocked = 1;
        }
        const float dx = pos[0] - b[0], dy = pos[1] - b[1], dz = pos[2] - b[2];
        const int ok = !blocked && hypotf(dx, dy) <= 0.6f && fabsf(dz) <= 0.5f;
        reached += ok;
        printf("%s %d reach %.2f end %.2f %.2f %.2f target %.2f %.2f %.2f\n", ok ? "CLIMB" : "NO", n, done / (total > 0.01f ? total : 1.0f), pos[0], pos[1], pos[2], b[0], b[1], b[2]);
        n++;
    }
    printf("pairs %d climbable %d\n", n, reached);
    fclose(f);
    amove_unload();
    return 0;
}
