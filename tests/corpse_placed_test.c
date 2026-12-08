/* Host test (MAP_STARTS P5a): the placed-dead bodies of c10 (24 resident in swamp A) against the 15 actor slots of the real src/corpse.c.
 * gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/corpse_placed_test.c src/corpse.c -lm
 * The mirror of level.c placed_bodies_sync is the loop in sync(): each body is tried once (corpse_placed_try), a sync never evicts. The review found the first design
 * (corpse_add on every object event, c10's recycler makes about 224 in one tick) rotated which 15 bodies stood and pushed every kill's corpse out. */
#include <stdio.h>
#include <string.h>
#include "corpse.h"

static int failed;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); ++failed; } } while (0)
#define PLACED 24
#define PLACED_ID 0x20000000u

static corpse_pool_t pool;
static uint8_t attempted[PLACED];
static uint32_t frame = 100;

static corpse_spawn_t spawn_of(uint32_t id, int placed) {
    corpse_spawn_t s;
    memset(&s, 0, sizeof s);
    s.model_tag = 1000; s.actor_id = id; s.clip = 3; s.clip_frames = 30; s.pos[0] = (float)(id & 0xffff); s.placed = (uint8_t)placed;
    return s;
}

static void sync(void) {   /* placed_bodies_sync: every wanted body, nearest first (here index order), one try each */
    for (int i = 0; i < PLACED; i++) {
        corpse_spawn_t s = spawn_of(PLACED_ID | (uint32_t)i, 1);
        (void)corpse_placed_try(&pool, &attempted[i], &s, frame);
    }
}

static int count_placed(void) { int n = 0; for (int i = 0; i < CORPSE_ACTOR_SLOTS; i++) n += pool.c[i].used && pool.c[i].placed; return n; }
static int count_actor(void) { int n = 0; for (int i = 0; i < CORPSE_ACTOR_SLOTS; i++) n += pool.c[i].used && !pool.c[i].placed; return n; }
static int kill(uint32_t id) { corpse_spawn_t s = spawn_of(id, 0); frame += 20; return corpse_add(&pool, &s, frame); }

int main(void) {
    corpse_init(&pool);
    memset(attempted, 0, sizeof attempted);
    /* the BSP load: 24 bodies, only CORPSE_ACTOR_SLOTS - CORPSE_ACTOR_RESERVE stand, the nearest ones (index order here) */
    sync();
    CHECK(count_placed() == CORPSE_ACTOR_SLOTS - CORPSE_ACTOR_RESERVE);
    for (int i = 0; i < CORPSE_ACTOR_SLOTS - CORPSE_ACTOR_RESERVE; i++) CHECK(corpse_find_by_actor(&pool, PLACED_ID | (uint32_t)i) >= 0);
    CHECK(corpse_find_by_actor(&pool, PLACED_ID | (CORPSE_ACTOR_SLOTS - CORPSE_ACTOR_RESERVE)) < 0);
    /* the recycler's 224 object events in one tick: nothing changes */
    corpse_pool_t before = pool;
    for (int e = 0; e < 224; e++) sync();
    CHECK(memcmp(&before, &pool, sizeof pool) == 0);
    /* the first kills take the reserved free slots and evict nobody */
    for (uint32_t k = 0; k < CORPSE_ACTOR_RESERVE; k++) { CHECK(kill(1 + k) >= 0); sync(); }
    CHECK(count_actor() == CORPSE_ACTOR_RESERVE);
    CHECK(count_placed() == CORPSE_ACTOR_SLOTS - CORPSE_ACTOR_RESERVE);
    /* more kills: corpse.c evicts the oldest NON-placed body first; syncs in between never evict or re-add */
    for (uint32_t k = 0; k < 40; k++) {
        CHECK(kill(100 + k) >= 0);
        int actors = count_actor(), placed = count_placed();
        for (int e = 0; e < 224; e++) sync();
        CHECK(count_actor() == actors && count_placed() == placed);   /* a sync never changes the pool */
        CHECK(count_actor() >= CORPSE_ACTOR_RESERVE);                 /* kills keep their corpses */
        CHECK(corpse_find_by_actor(&pool, 100 + k) >= 0);              /* the newest kill stands */
    }
    CHECK(count_placed() == CORPSE_ACTOR_SLOTS - CORPSE_ACTOR_RESERVE);   /* the placed bodies stood through 46 kills (evicted last) */
    /* a destroyed body gets its try back, but its freed slot is below the reserve: it is not re-added */
    int slot = corpse_find_by_actor(&pool, PLACED_ID | 0);
    CHECK(slot >= 0);
    corpse_remove(&pool, slot); attempted[0] = 0;
    sync();
    CHECK(corpse_find_by_actor(&pool, PLACED_ID | 0) < 0);   /* one free slot is not beyond the reserve: the kills keep it */
    /* the pool emptied (BSP load / checkpoint restore) + attempted cleared: the same nine stand again */
    corpse_clear(&pool); memset(attempted, 0, sizeof attempted);
    sync();
    CHECK(count_placed() == CORPSE_ACTOR_SLOTS - CORPSE_ACTOR_RESERVE);
    /* corpse_add_placed refuses a non placed spawn and the player's; the same id twice keeps one body */
    corpse_spawn_t plain = spawn_of(7, 0);
    CHECK(corpse_add_placed(&pool, &plain, frame) < 0);
    corpse_spawn_t again = spawn_of(PLACED_ID | 0, 1);
    int s0 = corpse_find_by_actor(&pool, PLACED_ID | 0);
    CHECK(corpse_add_placed(&pool, &again, frame) == s0);
    printf(failed ? "corpse_placed_test: FAILED\n" : "corpse_placed_test: ok\n");
    return failed ? 1 : 0;
}
