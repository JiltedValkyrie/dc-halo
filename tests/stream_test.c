/* Host test, vehicles spec P-A5: the 250 spawns of a30 stream through GP_MAX_ACTORS 32.
 *   gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include -Dmemalign\(a,n\)=malloc\(n\)
 *       tests/stream_test.c src/campaign.c src/gameplay.c src/weapon.c src/collision.c -lm        then   stream_test assets_build/a30/campaign/a30.dccp
 * The residency rule is src/level.c populate_actors (the GP_MAX_ACTORS nearest live spawns of the loaded BSP to the camera are resident, the others are suspended into
 * gameplay's persistent records); the selection below mirrors it line for line (it is static in level.c, which no host test links). Everything it calls is the real
 * campaign.c and gameplay.c. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "campaign.h"
#include "gameplay.h"

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)

static campaign_t campaign;
static gameplay_t game;
static unsigned full_returns;   /* gameplay_spawn answered GP_SPAWN_FULL: must stay 0 */

typedef struct { float d2; uint16_t i; } cand_t;
static int cand_cmp(const void *a, const void *b) {
    const cand_t *x = a, *y = b;
    return x->d2 < y->d2 ? -1 : x->d2 > y->d2 ? 1 : (int)x->i - (int)y->i;
}

/* Returns the number of live spawns of the BSP (candidates before the cap). */
static unsigned populate(int bsp, const float cam[3], uint8_t *seen) {
    cand_t cand[CAMPAIGN_MAX_SPAWNS];
    unsigned count = 0;
    for (uint32_t i = 0; i < campaign.spawn_count; i++) {
        const campaign_spawn_t *s = &campaign.spawns[i];
        if ((int)s->bsp != bsp || !campaign_spawn_alive(&campaign, s->id)) continue;
        const float *pos = s->pos;
        for (unsigned k = 0; k < game.persistent_count; k++) if (game.persistent[k].id == s->id) { pos = game.persistent[k].pos; break; }
        for (int k = 0; k < GP_MAX_ACTORS; k++) if (game.actors[k].occupied && game.actors[k].id == s->id) { pos = game.actors[k].pos; break; }
        float dx = pos[0] - cam[0], dy = pos[1] - cam[1], dz = pos[2] - cam[2];
        cand[count++] = (cand_t){ dx * dx + dy * dy + dz * dz, (uint16_t)i };
    }
    unsigned live = count;
    qsort(cand, count, sizeof(cand[0]), cand_cmp);
    if (count > GP_MAX_ACTORS) count = GP_MAX_ACTORS;
    for (int k = 0; k < GP_MAX_ACTORS; k++) if (game.actors[k].occupied) {
        int keep = 0;
        for (unsigned j = 0; j < count; j++) if (game.actors[k].id == campaign.spawns[cand[j].i].id) keep = 1;
        if (!keep && (game.actors[k].state != GP_DEAD || gameplay_actor_death_done(&game.actors[k]))) gameplay_suspend_actor(&game, k);
    }
    for (unsigned j = 0; j < count; j++) {
        const campaign_spawn_t *s = &campaign.spawns[cand[j].i];
        int slot = gameplay_spawn(&game, s->id, (uint16_t)s->encounter, s->model_tag, (uint8_t)s->kind, (uint8_t)s->faction, s->pos, s->yaw);
        if (slot == GP_SPAWN_FULL) full_returns++;
        if (slot >= 0 && seen) seen[s->id] = 1;
    }
    return live;
}

static unsigned resident(void) {
    unsigned n = 0;
    for (int k = 0; k < GP_MAX_ACTORS; k++) n += game.actors[k].occupied != 0;
    return n;
}

static int resident_slot(uint32_t id) {
    for (int k = 0; k < GP_MAX_ACTORS; k++) if (game.actors[k].occupied && game.actors[k].id == id) return k;
    return -1;
}

static void place_all(int bsp, unsigned *total) {
    for (uint32_t i = 0; i < campaign.spawn_count; i++) {
        if ((int)campaign.spawns[i].bsp != bsp) continue;
        campaign.state.spawn_active[i >> 5] |= 1u << (i & 31);
        ++*total;
    }
}

static void walk_bsp(int bsp, unsigned expect_units) {
    static uint8_t seen[CAMPAIGN_MAX_SPAWNS];
    unsigned total = 0, steps = 0, max_resident = 0, short_of_cap = 0;
    memset(seen, 0, sizeof(seen));
    gameplay_init(&game, 1, 1);
    place_all(bsp, &total);
    CHECK(total == expect_units);
    CHECK(total > GP_MAX_ACTORS);   /* it is a real overflow: more live units than slots */
    /* the camera visits every unit's start: the whole BSP streams through the 32 slots */
    for (uint32_t i = 0; i < campaign.spawn_count; i++) {
        const campaign_spawn_t *s = &campaign.spawns[i];
        if ((int)s->bsp != bsp) continue;
        unsigned live = populate(bsp, s->pos, seen);
        unsigned want = live < GP_MAX_ACTORS ? live : GP_MAX_ACTORS;
        unsigned have = resident();
        CHECK(live == total);
        CHECK(have == want);
        if (have > max_resident) max_resident = have;
        if (have < GP_MAX_ACTORS) short_of_cap++;
        /* the residents are the nearest: no suspended unit is closer than the farthest resident */
        float far_in = 0.0f, near_out = 1.0e30f;
        for (uint32_t j = 0; j < campaign.spawn_count; j++) {
            const campaign_spawn_t *t = &campaign.spawns[j];
            if ((int)t->bsp != bsp) continue;
            const float *pos = t->pos;
            int is_in = 0;
            for (unsigned k = 0; k < game.persistent_count; k++) if (game.persistent[k].id == t->id) pos = game.persistent[k].pos;
            for (int k = 0; k < GP_MAX_ACTORS; k++) if (game.actors[k].occupied && game.actors[k].id == t->id) { pos = game.actors[k].pos; is_in = 1; }
            float d2 = (pos[0] - s->pos[0]) * (pos[0] - s->pos[0]) + (pos[1] - s->pos[1]) * (pos[1] - s->pos[1]) + (pos[2] - s->pos[2]) * (pos[2] - s->pos[2]);
            if (is_in) { if (d2 > far_in) far_in = d2; } else if (d2 < near_out) near_out = d2;
        }
        CHECK(far_in <= near_out + 1e-3f);
        CHECK(resident_slot(s->id) >= 0);   /* the unit under the camera is resident */
        ++steps;
    }
    unsigned ever = 0;
    for (uint32_t i = 0; i < campaign.spawn_count; i++) ever += seen[i];
    CHECK(ever == total);               /* every unit of the BSP was resident at some point */
    CHECK(max_resident == GP_MAX_ACTORS);
    CHECK(short_of_cap == 0);
    CHECK(full_returns == 0);           /* neither the slots nor the persistent records ran out */
    CHECK(game.persistent_count <= GP_MAX_PERSISTENT);
    printf("bsp %d: %u live units through %d slots in %u camera steps, %u persistent records\n", bsp, total, GP_MAX_ACTORS, steps, (unsigned)game.persistent_count);
}

/* A unit that was hurt keeps its health through suspend and respawn; a killed one drops out of the candidates and frees its slot for the next. */
static void state_survives_the_stream(int bsp) {
    uint32_t first = CAMPAIGN_NONE, last = CAMPAIGN_NONE;
    gameplay_init(&game, 1, 1);
    for (uint32_t i = 0; i < campaign.spawn_count; i++) if ((int)campaign.spawns[i].bsp == bsp) {
        campaign.state.spawn_active[i >> 5] |= 1u << (i & 31);
        if (first == CAMPAIGN_NONE) first = i;
        last = i;
    }
    CHECK(first != CAMPAIGN_NONE && first != last);
    float near_first[3], near_last[3];
    memcpy(near_first, campaign.spawns[first].pos, 12);
    memcpy(near_last, campaign.spawns[last].pos, 12);
    populate(bsp, near_first, NULL);
    int slot = resident_slot(first);
    CHECK(slot >= 0);
    if (slot >= 0) game.actors[slot].health = 7.0f;
    populate(bsp, near_last, NULL);   /* the camera moves across the BSP: the first unit is far from the last one */
    CHECK(resident_slot(last) >= 0);
    populate(bsp, near_first, NULL);  /* ... and back: the first unit comes back with its health */
    slot = resident_slot(first);
    CHECK(slot >= 0 && game.actors[slot].health == 7.0f);
    /* the dead are not candidates: kill all but five, and exactly five stay resident */
    unsigned alive = 0;
    for (uint32_t i = 0; i < campaign.spawn_count; i++)
        if ((int)campaign.spawns[i].bsp == bsp && campaign_spawn_alive(&campaign, i) && ++alive > 5) campaign_set_dead(&campaign, i);
    populate(bsp, near_first, NULL);
    unsigned living_resident = 0;
    for (int k = 0; k < GP_MAX_ACTORS; k++) if (game.actors[k].occupied && campaign_spawn_alive(&campaign, game.actors[k].id)) living_resident++;
    CHECK(living_resident == 5);
    printf("bsp %d: health kept across a suspend, the dead leave the candidates (5 live residents)\n", bsp);
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: stream_test a30.dccp\n"); return 2; }
    CHECK(campaign_load(&campaign, argv[1]) == 0);
    if (failed) return 1;
    CHECK(campaign.spawn_count == 230 && campaign.spawn_count <= CAMPAIGN_MAX_SPAWNS);
    CHECK(GP_MAX_ACTORS == 32 && GP_MAX_PERSISTENT >= CAMPAIGN_MAX_SPAWNS);
    campaign_start(&campaign, 1);
    walk_bsp(0, 93);   /* 92 encounter units and the named gunner of work item E (OPENCE_ZERO_COUNT: 15 fewer than the compiler's old len(locations) rule) */
    campaign_start(&campaign, 1);
    walk_bsp(1, 137);   /* river_wave/wave_1_elite_2 places 2 actors on impossible at its 1 location (encounters.c:2205): one row more than before */
    campaign_start(&campaign, 1);
    state_survives_the_stream(1);
    campaign_free(&campaign);
    printf("stream checks: %s\n", failed ? "FAILED" : "passed");
    return failed != 0;
}
