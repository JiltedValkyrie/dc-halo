/* Host: built by tests/test_spawn_tables.py (with ai.c, gameplay.c and their sources).
 * The spawn tables sized at load (docs/archive/campaign/CAMPAIGN_RUNTIME.md "Spawn tables sized at load"): gameplay_t's record pool and ai_state_t's unit tables are heap blocks, copied only by
 * gameplay_copy / ai_state_copy. Per type: save (copy), mutate the live state, prove the copy did not move (no aliasing), restore, byte-compare; the sizing rules; the failure paths. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ai.h"
#include "campaign.h"
#include "gameplay.h"

/* tests/fail_alloc.h: this file implements the hook the sources call */
#undef malloc
#undef calloc
int fail_alloc_after = -1;
void *fail_alloc_malloc(size_t size) { if (fail_alloc_after == 0) return NULL; if (fail_alloc_after > 0) fail_alloc_after--; return malloc(size); }
void *fail_alloc_calloc(size_t count, size_t size) { if (fail_alloc_after == 0) return NULL; if (fail_alloc_after > 0) fail_alloc_after--; return calloc(count, size); }

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)

static void gameplay_tables(void) {
    static gameplay_t live, saved;
    const float at[3] = { 1, 2, 3 };
    gameplay_init(&live, 1, 5);
    CHECK(live.persistent && live.persistent_cap == GP_DEFAULT_PERSISTENT);   /* no pool yet: the default one (an Alpha map, a host test) */
    CHECK(gameplay_reserve(&live, 64) == 0 && live.persistent_cap == 64 && live.persistent_count == 0);
    gameplay_persistent_t *pool = live.persistent;
    CHECK(gameplay_reserve(&live, 64) == 0 && live.persistent == pool);       /* the same size again: the same pool, emptied */
    CHECK(gameplay_reserve(&live, GP_MAX_PERSISTENT + 32) == -1 && live.persistent == pool && live.persistent_cap == 64);   /* refused: the old pool stays */
    for (uint32_t id = 0; id < 5; id++) CHECK(gameplay_spawn(&live, id, 0, 7, GP_GRUNT, GP_COVENANT, at, 0.0f) >= 0);
    for (int k = 0; k < 3; k++) gameplay_suspend_actor(&live, k);   /* records with positions */
    CHECK(live.persistent_count == 5);
    CHECK(gameplay_copy(&saved, &live) == 0 && saved.persistent && saved.persistent != live.persistent && saved.persistent_cap == 64);
    CHECK(gameplay_same(&saved, &live));
    static gameplay_persistent_t before[64];
    memcpy(before, saved.persistent, sizeof(before));
    live.persistent[0].pos[0] = 99.0f; live.persistent[1].dead = 1;                /* mutate the live records ... */
    CHECK(gameplay_spawn(&live, 40, 0, 7, GP_GRUNT, GP_COVENANT, at, 0.0f) >= 0 && live.persistent_count == 6);   /* a new unit: a new record in the live pool only */
    live.rng ^= 0x1234u;
    CHECK(!memcmp(before, saved.persistent, sizeof(before)) && !gameplay_same(&saved, &live));   /* ... the copy did not move */
    gameplay_persistent_t *live_pool = live.persistent;
    CHECK(gameplay_copy(&live, &saved) == 0 && live.persistent == live_pool);          /* restore: same size, no allocation */
    CHECK(gameplay_same(&live, &saved) && !memcmp(live.persistent, before, sizeof(before)));
    /* a full pool refuses a new unit (the level's carrier / spawn_actor rule) */
    live.persistent_count = live.persistent_cap;
    for (unsigned k = 0; k < live.persistent_cap; k++) live.persistent[k].id = 1000u + k;
    gameplay_clear_actors(&live);
    CHECK(gameplay_spawn(&live, 50, 0, 7, GP_GRUNT, GP_COVENANT, at, 0.0f) == GP_SPAWN_FULL);
    /* a copy into a state with another pool size makes its own pool of the source's size */
    static gameplay_t other;
    gameplay_init(&other, 1, 6);
    CHECK(gameplay_copy(&other, &saved) == 0 && other.persistent_cap == 64 && other.persistent != saved.persistent && gameplay_same(&other, &saved));
    gameplay_release(&other);
    CHECK(!other.persistent && other.persistent_cap == 0 && other.persistent_count == 0);
    gameplay_release(&live); gameplay_release(&saved);
    gameplay_init(&live, 1, 7);
    CHECK(live.persistent_cap == GP_DEFAULT_PERSISTENT);   /* released: the next init makes the default pool again */
    gameplay_release(&live);
}

static void ai_tables(void) {
    static ai_state_t live, saved;
    static campaign_spawn_t rows[40];
    campaign_t c = { 0 };
    ai_data_t d = { 0 };
    c.spawns = rows; c.spawn_count = 40;
    for (uint32_t i = 0; i < 40; i++) { rows[i].id = i; rows[i].encounter = i % 3; rows[i].squad = i % 2; }
    CHECK(ai_reset(&live, &c, &d) == 0 && live.rows == 64 && live.unit && live.service == (uint8_t *)(live.unit + 64));   /* 40 rows rounded up to 32 */
    CHECK(live.unit[39].encounter == 0 && live.unit[38].encounter == 2 && live.unit[39].squad == 1);
    ai_unit_t *block = live.unit;
    CHECK(ai_reset(&live, &c, &d) == 0 && live.unit == block);   /* the same rows: the same block */
    live.unit[3].flags = 0x55; live.service[3] = 9; live.tick = 77;
    CHECK(ai_state_copy(&saved, &live) == 0 && saved.unit != live.unit && saved.rows == 64);
    static ai_unit_t before[64];
    static uint8_t before_service[64];
    memcpy(before, saved.unit, sizeof(before)); memcpy(before_service, saved.service, sizeof(before_service));
    live.unit[3].flags = 0; live.unit[10].state = 4; live.service[3] = 1; live.tick = 78;    /* mutate the live tables ... */
    CHECK(!memcmp(before, saved.unit, sizeof(before)) && !memcmp(before_service, saved.service, 64) && saved.tick == 77);   /* ... the copy did not move */
    CHECK(ai_state_copy(&live, &saved) == 0 && live.unit == block);                         /* restore: same size, no allocation */
    CHECK(!memcmp(live.unit, before, sizeof(before)) && !memcmp(live.service, before_service, 64) && live.tick == 77 && live.unit[3].flags == 0x55);
    /* every index guard follows the rows, not CAMPAIGN_MAX_SPAWNS */
    CHECK(!ai_unit_held(&live, 64) && !ai_member(&live, 64, 0));
    /* a bigger campaign: a new block; the copy follows the source's rows */
    c.spawn_count = 0; static campaign_spawn_t big[700]; c.spawns = big; c.spawn_count = 700;
    for (uint32_t i = 0; i < 700; i++) big[i].id = i;
    CHECK(ai_reset(&live, &c, &d) == 0 && live.rows == 704);
    CHECK(ai_state_copy(&saved, &live) == 0 && saved.rows == 704 && saved.unit != live.unit);
    ai_state_release(&live); ai_state_release(&saved);
    CHECK(!live.unit && !live.service && live.rows == 0);
}

/* The failure paths: no memory -> -1 and the destination exactly as it was (gameplay_copy, ai_state_copy, gameplay_reserve); ai_reset -> -1 and an empty state (rows 0) the
 * caller fails the load on. And the runtime alias guard: a destination that shares the source's block (a raw `=`) gets its own block, the source's is not freed. */
static void failure_paths(void) {
    static gameplay_t live, dst, raw;
    gameplay_init(&live, 1, 3);
    CHECK(gameplay_reserve(&live, 64) == 0);
    live.rng = 1234;
    fail_alloc_after = 0;
    CHECK(gameplay_copy(&dst, &live) == -1 && !dst.persistent && dst.persistent_cap == 0 && dst.rng == 0);   /* a fresh destination stays empty */
    CHECK(gameplay_reserve(&live, 128) == -1 && live.persistent_cap == 64 && live.persistent);              /* the old pool stays */
    fail_alloc_after = -1;
    CHECK(gameplay_reserve(&dst, 32) == 0);
    gameplay_persistent_t *dst_pool = dst.persistent;
    fail_alloc_after = 0;
    CHECK(gameplay_copy(&dst, &live) == -1 && dst.persistent == dst_pool && dst.persistent_cap == 32);       /* another size: the new pool fails, the old one stays */
    fail_alloc_after = -1;
    memcpy(&raw, &live, sizeof(raw));                                                                         /* a shallow alias, as a raw `=` would make */
    CHECK(gameplay_copy(&raw, &live) == 0 && raw.persistent != live.persistent && gameplay_same(&raw, &live)); /* the guard: its own pool, live's not freed */
    live.persistent[0].id = 77;
    CHECK(raw.persistent[0].id != 77);
    gameplay_release(&live); gameplay_release(&dst); gameplay_release(&raw);

    static ai_state_t s, d, alias;
    static campaign_spawn_t rows[40];
    campaign_t c = { 0 };
    ai_data_t data = { 0 };
    c.spawns = rows; c.spawn_count = 40;
    CHECK(ai_reset(&s, &c, &data) == 0 && s.rows == 64);
    s.tick = 9;
    fail_alloc_after = 0;
    CHECK(ai_state_copy(&d, &s) == -1 && !d.unit && d.rows == 0 && d.tick == 0);
    c.spawn_count = 100;
    CHECK(ai_reset(&s, &c, &data) == -1 && !s.unit && !s.service && s.rows == 0);   /* another size and no memory: an empty state, the caller fails the load */
    fail_alloc_after = -1;
    CHECK(ai_reset(&s, &c, &data) == 0 && s.rows == 128);
    memcpy(&alias, &s, sizeof(alias));
    CHECK(ai_state_copy(&alias, &s) == 0 && alias.unit != s.unit && alias.rows == 128);
    ai_state_release(&s); ai_state_release(&d); ai_state_release(&alias);
}

/* AI_OP_TELEPORT (free actors, campaign_maps FREE_ACTORS): object_teleport of a named biped puts its row, its resident actor and its record exactly on the flag; a row that is not
 * alive (hs_object_teleport of NONE) and another unit are not moved. */
static void teleport_free_actor(void) {
    static gameplay_t g;
    static ai_state_t s;
    static campaign_spawn_t rows[3];
    static campaign_point_t points[2] = { { "a", { 1, 2, 3 }, 0.5f, 0, 0 }, { "flag", { 40, 50, 6 }, 1.25f, 0, 0 } };
    campaign_t c = { 0 };
    ai_data_t d = { 0 };
    c.spawns = rows; c.spawn_count = 3; c.points = points; c.point_count = 2;
    for (uint32_t i = 0; i < 3; i++) { rows[i].id = i; rows[i].encounter = 7; rows[i].pos[0] = (float)i; rows[i].flags = (10u + i + 1u) << CAMPAIGN_SPAWN_NAMED_SHIFT; }
    c.state.spawn_active[0] = 0x3u;                                   /* rows 0 and 1 alive, row 2 never made */
    CHECK(ai_reset(&s, &c, &d) == 0);
    gameplay_init(&g, 1, 9);
    const float at[3] = { 0, 0, 0 };
    CHECK(gameplay_spawn(&g, 0, 7, 1, GP_SENTINEL_K, GP_SENTINEL, at, 0.0f) >= 0);
    gameplay_suspend_actor(&g, 0);                                    /* a record for row 0 */
    CHECK(gameplay_spawn(&g, 1, 7, 1, GP_SENTINEL_K, GP_SENTINEL, at, 0.0f) >= 0);   /* row 1 resident */
    ai_teleport(&s, &c, &g, CAMP_AI_NAMED | 11u, 1);                  /* row 1 (object name 11) */
    CHECK(rows[1].pos[0] == 40.0f && rows[1].pos[1] == 50.0f && rows[1].pos[2] == 6.0f && rows[1].yaw == 1.25f);
    int slot = -1;
    for (int k = 0; k < GP_MAX_ACTORS; k++) if (g.actors[k].occupied && g.actors[k].id == 1) slot = k;
    CHECK(slot >= 0 && g.actors[slot].pos[0] == 40.0f && g.actors[slot].yaw == 1.25f);
    CHECK(rows[0].pos[0] == 0.0f);                                    /* another unit stays */
    ai_teleport(&s, &c, &g, CAMP_AI_NAMED | 10u, 1);                  /* row 0: not resident, its record moves */
    CHECK(rows[0].pos[0] == 40.0f && g.persistent[0].id == 0 && g.persistent[0].pos[1] == 50.0f);
    ai_teleport(&s, &c, &g, CAMP_AI_NAMED | 12u, 1);                  /* row 2 does not exist: not moved */
    CHECK(rows[2].pos[0] == 2.0f);
    ai_teleport(&s, &c, &g, CAMP_AI_NAMED | 11u, 2);                  /* a flag beyond the points: nothing */
    CHECK(rows[1].pos[0] == 40.0f);
    ai_state_release(&s); gameplay_release(&g);
}

int main(void) {
    teleport_free_actor();
    gameplay_tables();
    ai_tables();
    failure_paths();
    printf("spawn tables checks: %s\n", failed ? "FAILED" : "passed");
    return failed ? 1 : 0;
}
