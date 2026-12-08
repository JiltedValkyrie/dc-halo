/* The hard-block places of the step-up removal analysis, walked by an ACTOR on the old mover (coll_slide_height + coll_ground, level.c's move without the door panels; since K2 the
 * step-up redo is DELETED from it, so "old" is the plain slide the analysis called "redo off"), on OpenCE's biped mover (src/actor_mover.c) and by the PLAYER on that mover
 * (amove_player_step: 3 wu at 3 wu/s, 30 Hz, the frame model of the analysis). tests/data/hardblock_places.txt: places where a player walked 3 wu WITH the old redo and stopped
 * before half without it.
 *
 *   gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include "-Dmemalign(a,n)=malloc(n)" tests/hardblock_places_test.c src/actor_mover.c src/bipmove.c
 *       src/collision.c -lm
 *   hardblock_places_test <tests/data/hardblock_places.txt> <assets_build dir> [ticks=90] [step=0.0333]
 * Prints per map: places, those the old mover walks (>= 2.5 of 3 wu), those the new mover walks (>= 80% of what the old one made, or 2.5), and those it does not.
 * The actor walks 3 wu at 1 wu/s (a marine, 30 Hz) from the logged feet position along the logged heading, no AI, no steering. "Walked" = horizontal progress. */
#pragma GCC diagnostic ignored "-Wformat-truncation"   /* the place names are short; gcc assumes the whole places[] array for one field */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actor_mover.h"
#include "bipmove.h"
#include "collision.h"

typedef struct { char map[16], bsp[32]; float x, y, z, heading, pon, poff; char cls[24]; } place_t;

/* the player on OpenCE's mover, the port's velocity model: `speed` wu/s at 30 Hz for `ticks` frames, started on the floor (settled onto it first, like the analysis' walks) */
static float walk_player(const float start[3], float hx, float hy, float speed, int ticks) {
    float feet[3] = { start[0], start[1], start[2] + COLL_RADIUS + 0.02f }, fall = 0.0f, dt = 1.0f / 30.0f;
    int grounded = 0;
    amove_player_in_t in = { { 0.0f, 0.0f }, { hx, hy }, dt, 0.0f, 0.0f, 1, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
    amove_player_out_t out;
    amove_reset_all();
    for (int k = 0; k < 12 && !grounded; k++) {
        in.fall_speed = fall; in.airborne = !grounded;
        if (amove_player_step(&in, feet, &out)) return 0.0f;
        fall = out.fall_speed; grounded = out.grounded;
    }
    float s0[3] = { feet[0], feet[1], feet[2] };
    for (int t = 0; t < ticks; t++) {
        in.delta[0] = hx * speed * dt; in.delta[1] = hy * speed * dt;
        in.fall_speed = fall; in.airborne = !grounded;
        amove_player_step(&in, feet, &out);
        fall = out.fall_speed; grounded = out.grounded;
    }
    return hypotf(feet[0] - s0[0], feet[1] - s0[1]);
}
static float walk_old(const float start[3], float hx, float hy, float step, int ticks, float *end_z) {
    float pos[3] = { start[0], start[1], start[2] };
    for (int t = 0; t < ticks; t++) {
        float delta[3] = { hx * step, hy * step, 0.0f };
        pos[2] += COLL_RADIUS;
        coll_slide_height(pos, delta, COLL_HEAD);
        coll_ground(pos, 0.4f);
        pos[2] -= COLL_RADIUS;
    }
    *end_z = pos[2];
    return hypotf(pos[0] - start[0], pos[1] - start[1]);
}
static float walk_new(const float start[3], float hx, float hy, float step, int ticks, float *end_z, int kind) {
    float pos[3] = { start[0], start[1], start[2] };
    amove_body_t who = { 1, GP_INVALID_ID, (uint8_t)kind, 0, atan2f(hy, hx) };
    amove_reset_all();
    for (int t = 0; t < ticks; t++) {
        float delta[3] = { hx * step, hy * step, 0.0f };
        amove_step(0, &who, (uint32_t)t + 1, pos, delta);
    }
    *end_z = pos[2];
    return hypotf(pos[0] - start[0], pos[1] - start[1]);
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: hardblock_places_test places.txt assets_build [ticks] [step]\n"); return 2; }
    int ticks = argc > 3 ? atoi(argv[3]) : 90;
    float step = argc > 4 ? (float)atof(argv[4]) : 1.0f / 30.0f;
    FILE *f = fopen(argv[1], "r");
    if (!f) { fprintf(stderr, "places file\n"); return 2; }
    static place_t places[4096];
    int n = 0;
    char line[512];
    while (n < 4096 && fgets(line, sizeof line, f)) {
        if (line[0] == '#') continue;
        place_t *p = &places[n];
        if (sscanf(line, "%15s %31s %f %f %f %f %23s %f %f", p->map, p->bsp, &p->x, &p->y, &p->z, &p->heading, p->cls, &p->pon, &p->poff) == 9) n++;
    }
    fclose(f);
    char cur[64] = "";
    static bipmove_bsp_t legal_bsp;   /* a second copy of the BSP's features: is the start an OpenCE-legal rest (the 0.18 wu sphere inside no feature)? */
    int legal_loaded = 0;
    int legal_places = 0, legal_old_stuck = 0, legal_new_stuck = 0, legal_new_worse = 0, legal_old_walks = 0, legal_new_walks = 0, legal_pl_walks = 0, legal_pl_stuck = 0;
    int pl_walks = 0, pl_stuck = 0;
    struct { char name[24]; int places, old_stuck, new_stuck, new_worse; } cls[12];
    int classes = 0;
    struct { char map[16]; int places, old_walks, new_walks, new_better, new_worse, new_stuck, old_stuck; double old_prog, new_prog; } tot[16];
    int maps = 0;
    int all_places = 0, skipped = 0;
    for (int i = 0; i < n; i++) {
        const place_t *p = &places[i];
        if (!(p->pon >= 2.5f && p->poff < 1.5f)) { skipped++; continue; }   /* the definition of a hard block */
        char key[64], dcc[1024], dcm[1024];
        snprintf(key, sizeof key, "%s/%s", p->map, p->bsp);
        if (strcmp(key, cur)) {
            snprintf(dcc, sizeof dcc, "%s/%s/bsp/%s.dcc", argv[2], p->map, p->bsp);
            snprintf(dcm, sizeof dcm, "%s/%s/bsp/%s.dcm", argv[2], p->map, p->bsp);
            if (coll_load(dcc) != 0) { fprintf(stderr, "cannot load %s\n", dcc); return 2; }
            amove_set_enabled(1);
            if (amove_load(dcm) != 0) { fprintf(stderr, "cannot load %s\n", dcm); return 2; }
            snprintf(cur, sizeof cur, "%s", key);
            if (legal_loaded) bipmove_free(&legal_bsp);
            legal_loaded = bipmove_load_files(&legal_bsp, dcc, dcm) == 0;
        }
        int m = 0;
        while (m < maps && strcmp(tot[m].map, p->map)) m++;
        if (m == maps) { memset(&tot[m], 0, sizeof tot[m]); snprintf(tot[m].map, sizeof tot[m].map, "%s", p->map); maps++; }
        float rad = p->heading * 0.017453292519943295f, hx = cosf(rad), hy = sinf(rad), start[3] = { p->x, p->y, p->z }, zo, zn;
        float po = walk_old(start, hx, hy, step, ticks, &zo), pn = walk_new(start, hx, hy, step, ticks, &zn, GP_MARINE);
        float want = step * (float)ticks;
        float pp = walk_player(start, hx, hy, 3.0f, 30);   /* the analysis' player: 3 wu at 3 wu/s in 30 frames */
        pl_walks += pp >= 2.5f; pl_stuck += pp < 1.5f;
        bipmove_hit_t inside;
        float base[3] = { start[0], start[1], start[2] + 0.18f };
        int legal = legal_loaded && !bipmove_test_point(&legal_bsp, base, 0.0f, 0.18f, 0.0f, &inside);   /* the marine row's radius */
        if (legal) {
            legal_places++; legal_old_stuck += po < 0.5f * want; legal_new_stuck += pn < 0.5f * want; legal_new_worse += pn < po - 0.2f * want;
            legal_old_walks += po >= 0.83f * want; legal_new_walks += pn >= 0.83f * want;
            legal_pl_walks += pp >= 2.5f; legal_pl_stuck += pp < 1.5f;
        }
        tot[m].places++; all_places++;
        tot[m].old_walks += po >= 0.83f * want;
        tot[m].new_walks += pn >= 0.83f * want;
        tot[m].old_stuck += po < 0.5f * want;
        tot[m].new_stuck += pn < 0.5f * want;
        tot[m].new_better += pn > po + 0.05f * want;
        tot[m].new_worse += pn < po - 0.2f * want;
        int c = 0;
        while (c < classes && strcmp(cls[c].name, p->cls)) c++;
        if (c == classes && classes < 12) { memset(&cls[c], 0, sizeof cls[c]); snprintf(cls[c].name, sizeof cls[c].name, "%s", p->cls); classes++; }
        if (c < classes) { cls[c].places++; cls[c].old_stuck += po < 0.5f * want; cls[c].new_stuck += pn < 0.5f * want; cls[c].new_worse += pn < po - 0.2f * want; }
        tot[m].old_prog += po / want;
        tot[m].new_prog += pn / want;
    }
    int T[7] = { 0 };
    double op = 0, np = 0;
    for (int m = 0; m < maps; m++) {
        printf("map %s places %d old_walks %d new_walks %d old_stuck %d new_stuck %d new_better %d new_much_worse %d mean_progress old %.3f new %.3f\n", tot[m].map, tot[m].places,
               tot[m].old_walks, tot[m].new_walks, tot[m].old_stuck, tot[m].new_stuck, tot[m].new_better, tot[m].new_worse, tot[m].old_prog / tot[m].places, tot[m].new_prog / tot[m].places);
        T[0] += tot[m].places; T[1] += tot[m].old_walks; T[2] += tot[m].new_walks; T[3] += tot[m].old_stuck; T[4] += tot[m].new_stuck; T[5] += tot[m].new_better; T[6] += tot[m].new_worse;
        op += tot[m].old_prog; np += tot[m].new_prog;
    }
    for (int c = 0; c < classes; c++) printf("class %s places %d old_stuck %d new_stuck %d new_much_worse %d\n", cls[c].name, cls[c].places, cls[c].old_stuck, cls[c].new_stuck, cls[c].new_worse);
    printf("legal_rest places %d (the start sphere is inside no feature) old_walks %d new_walks %d old_stuck %d new_stuck %d new_much_worse %d\n", legal_places, legal_old_walks, legal_new_walks,
           legal_old_stuck, legal_new_stuck, legal_new_worse);
    printf("player places %d walks_2.5wu %d stuck_under_half %d legal_walks %d legal_stuck %d legal %d\n", all_places, pl_walks, pl_stuck, legal_pl_walks, legal_pl_stuck, legal_places);
    printf("all places %d (skipped %d not hard blocks) old_walks %d new_walks %d old_stuck %d new_stuck %d new_better %d new_much_worse %d mean_progress old %.3f new %.3f\n", all_places, skipped,
           T[1], T[2], T[3], T[4], T[5], T[6], all_places ? op / all_places : 0.0, all_places ? np / all_places : 0.0);
    return 0;
}
