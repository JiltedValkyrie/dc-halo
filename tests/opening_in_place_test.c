/* F-D20-OPENING: argv[1] a compiled package: the probe's result off and on. With argv[2] "revert" (d20): the opening as the pump runs it, the save at the skip window's checkpoint, the scene, then the
 * revert: BSP 0, the first encounter's rows the same, no second placing, no second scene. */
#include <stdio.h>
#include <string.h>
#include "campaign.h"

static campaign_t c;
static campaign_snapshot_t snap;
#define ENC1_1 14u   /* d20's t0 ai_place: BSP 0 */

static int enc1_1_alive(void) {
    int n = 0;
    for (uint32_t i = 0; i < c.spawn_count; i++) n += c.spawns[i].encounter == ENC1_1 && campaign_spawn_alive(&c, i);
    return n;
}

int main(int argc, char **argv) {
    float p[3] = { 0, 0, 0 };
    if (argc < 2 || campaign_load(&c, argv[1]) < 0) { puts("load failed"); return 2; }
    campaign_start(&c, 1);
    const uint32_t bsp = c.state.bsp;
    int off = -1, on = -1;
    const uint32_t r_off = campaign_opening_bsp(&c, &off);
    c.opening_in_place = 1;
    const uint32_t r_on = campaign_opening_bsp(&c, &on);
    printf("start %u off %d %d on %d %d\n", (unsigned)bsp, (int)r_off, off, (int)r_on, on);
    if (c.state.bsp != bsp) return 3;   /* never the probe's state */
    if (argc < 3 || strcmp(argv[2], "revert")) return 0;
    int saved = 0, movie = 0, alive = 0;
    for (int t = 0; t < 120 && !movie; t++) {
        campaign_update(&c, 1.0f / 30.0f, p);
        for (const campaign_event_t *e; (e = campaign_event(&c)) != NULL;) {
            const int type = (int)e->type, aux = (int)e->aux;
            if (type == CAMP_MOVIE && e->arg == 0) { movie = 1; break; }
            campaign_ack(&c, e->id);
            if (type == CAMP_CHECKPOINT && !saved) { campaign_save(&c, &snap); saved = 1; alive = enc1_1_alive(); }
            (void)aux;
        }
    }
    if (!saved || !movie || alive <= 0) { printf("no window save (%d %d %d)\n", saved, movie, alive); return 4; }
    if (campaign_restore(&c, &snap) < 0) return 5;
    c.reverted = 1;
    if (c.state.bsp != 0 || enc1_1_alive() != alive) { printf("restore: bsp %u alive %d of %d\n", (unsigned)c.state.bsp, enc1_1_alive(), alive); return 6; }
    for (int t = 0; t < 60; t++) {
        campaign_update(&c, 1.0f / 30.0f, p);
        for (const campaign_event_t *e; (e = campaign_event(&c)) != NULL;) {
            if (e->type == CAMP_MOVIE && e->arg == 0) { puts("the intro again"); return 7; }
            if (e->type == CAMP_SPAWN && e->arg == ENC1_1) { puts("enc1_1 placed twice"); return 8; }
            campaign_ack(&c, e->id);
        }
    }
    if (enc1_1_alive() != alive) { printf("alive %d of %d\n", enc1_1_alive(), alive); return 9; }
    puts("revert ok");
    return 0;
}
