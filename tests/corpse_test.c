/* Host test for src/corpse.c: gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/sh4zam/include tests/corpse_test.c src/corpse.c -lm -o corpse_test */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "corpse.h"

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)
#define NEAR(a, b) (fabsf((a) - (b)) < 1.0e-3f)

_Static_assert(sizeof(corpse_t) == 48, "corpse_t has no hidden padding");
_Static_assert(sizeof(corpse_pool_t) == 16 * 48 + 4, "pool is a flat array plus a counter");

static corpse_spawn_t spawn(uint32_t id, uint32_t tag, int16_t clip, uint16_t frames, uint32_t start) {
    corpse_spawn_t s;
    memset(&s, 0, sizeof s);
    s.model_tag = tag; s.actor_id = id; s.clip = clip; s.clip_frames = frames; s.start_tick = start;
    s.pos[0] = (float)id; s.pos[1] = 2.0f; s.pos[2] = 0.5f; s.yaw = 0.0f;
    return s;
}

static int add_id(corpse_pool_t *p, uint32_t id, uint32_t frame) {
    corpse_spawn_t s = spawn(id, 1000, 7, 40, 0);
    return corpse_add(p, &s, frame);
}

/* motion callback: records every frame it is asked for, returns dx=0.1 forward, dy=0.02 left, dyaw=0 */
typedef struct { int calls, last_frame, in_order; uint32_t tag; } rec_t;
static int motion(void *user, uint32_t tag, int clip, int frame, float out[3]) {
    rec_t *r = user;
    (void)clip;
    if (frame != r->last_frame + 1) r->in_order = 0;
    r->last_frame = frame; r->calls++; r->tag = tag;
    out[0] = 0.1f; out[1] = 0.02f; out[2] = 0.0f;
    return 1;
}
static int turn(void *user, uint32_t tag, int clip, int frame, float out[3]) {
    (void)user; (void)tag; (void)clip; (void)frame;
    out[0] = 0.0f; out[1] = 0.0f; out[2] = 0.1f;
    return 1;
}
static int none(void *user, uint32_t tag, int clip, int frame, float out[3]) {
    (void)user; (void)tag; (void)clip; (void)frame; (void)out;
    return 0;
}

int main(void) {
    corpse_pool_t p;

    /* init / clear / empty queries */
    corpse_init(&p);
    CHECK(corpse_count(&p) == 0 && corpse_count_actors(&p) == 0);
    CHECK(corpse_find_by_actor(&p, 5) == -1 && corpse_find_player(&p) == -1 && corpse_get(&p, 0) == NULL);
    CHECK(corpse_get(&p, -1) == NULL && corpse_get(&p, CORPSE_MAX) == NULL && corpse_get(NULL, 0) == NULL);

    /* add until full: free slots are taken in order, the actor ring is CORPSE_MAX-1 deep */
    for (uint32_t i = 0; i < CORPSE_ACTOR_SLOTS; i++) CHECK(add_id(&p, 100 + i, 0) == (int)i);
    CHECK(corpse_count(&p) == CORPSE_ACTOR_SLOTS && corpse_find_player(&p) == -1);
    CHECK(corpse_find_by_actor(&p, 100) == 0 && corpse_find_by_actor(&p, 114) == 14);

    /* nothing rendered: the oldest goes first, then the next oldest */
    CHECK(add_id(&p, 200, 50) == 0 && corpse_find_by_actor(&p, 100) == -1 && corpse_find_by_actor(&p, 200) == 0);
    CHECK(add_id(&p, 201, 50) == 1 && corpse_find_by_actor(&p, 101) == -1);
    CHECK(corpse_count(&p) == CORPSE_ACTOR_SLOTS);
    CHECK(add_id(&p, 202, 50) == 2);                       /* replaced slots are the newest, slot 3 is now the oldest */

    /* a rendered body survives: slot 3 is the oldest, mark it seen, the next victim is slot 4 */
    corpse_mark_visible(&p, 3, 100);
    CHECK(add_id(&p, 203, 101) == 4);
    CHECK(corpse_find_by_actor(&p, 103) == 3);
    corpse_mark_visible(&p, 5, 101);
    CHECK(add_id(&p, 204, 102) == 6);                      /* 3 and 5 are protected, 4 was just replaced (newer than 6) */
    /* the stamp goes stale: CORPSE_SEEN_FRAMES after the last render the body is fair game again */
    CHECK(add_id(&p, 205, 100 + CORPSE_SEEN_FRAMES - 1) == 7);     /* 3 (stamp 100) and 5 (stamp 101) still inside the window */
    CHECK(add_id(&p, 206, 100 + CORPSE_SEEN_FRAMES + 20) == 3);    /* window over for both: slot 3 is the oldest of all again */

    /* every body in sight: DC departure, the oldest actor body is evicted anyway */
    corpse_clear(&p);
    for (uint32_t i = 0; i < CORPSE_ACTOR_SLOTS; i++) { add_id(&p, 300 + i, 10); corpse_mark_visible(&p, (int)i, 10); }
    CHECK(add_id(&p, 400, 11) == 0 && corpse_find_by_actor(&p, 300) == -1);
    CHECK(add_id(&p, 401, 11) == 1);                       /* the new body in slot 0 is protected too, slot 1 is the oldest */

    /* the seen window: exactly CORPSE_SEEN_FRAMES frames after the stamp the body is no longer protected */
    corpse_clear(&p);
    for (uint32_t i = 0; i < CORPSE_ACTOR_SLOTS; i++) add_id(&p, 500 + i, 0);
    corpse_mark_visible(&p, 0, 40);
    CHECK(add_id(&p, 600, 40 + CORPSE_SEEN_FRAMES - 1) == 1);   /* still protected one frame before the window ends */
    corpse_mark_visible(&p, 0, 40);
    CHECK(add_id(&p, 601, 40 + CORPSE_SEEN_FRAMES) == 0);       /* window over: slot 0 is the oldest unseen again */

    /* player slot survives an actor storm and actor bodies never use it */
    corpse_clear(&p);
    {
        corpse_spawn_t ps = spawn(CORPSE_NO_ACTOR, 999, 3, 60, 0);
        ps.is_player = 1; ps.pos[0] = 42.0f;
        CHECK(add_id(&p, 1, 0) == 0);
        CHECK(corpse_add(&p, &ps, 0) == CORPSE_PLAYER_SLOT);
        CHECK(corpse_find_player(&p) == CORPSE_PLAYER_SLOT && corpse_count(&p) == 2 && corpse_count_actors(&p) == 1);
        for (uint32_t i = 0; i < 200; i++) {
            int s = add_id(&p, 1000 + i, i);
            CHECK(s >= 0 && s != CORPSE_PLAYER_SLOT);
            if (i % 3 == 0) corpse_mark_visible(&p, s, i);
        }
        const corpse_t *pc = corpse_get(&p, CORPSE_PLAYER_SLOT);
        CHECK(pc && pc->is_player && pc->model_tag == 999 && NEAR(pc->pos[0], 42.0f));
        CHECK(corpse_count_actors(&p) == CORPSE_ACTOR_SLOTS && corpse_find_by_actor(&p, CORPSE_NO_ACTOR) == -1);
        /* a new player body replaces the old one in the same slot */
        ps.pos[0] = 7.0f; ps.model_tag = 998;
        CHECK(corpse_add(&p, &ps, 500) == CORPSE_PLAYER_SLOT && corpse_count(&p) == CORPSE_MAX);
        pc = corpse_get(&p, CORPSE_PLAYER_SLOT);
        CHECK(pc->model_tag == 998 && NEAR(pc->pos[0], 7.0f) && pc->actor_id == CORPSE_NO_ACTOR);
        /* the player body goes only when its model goes, or on remove/clear */
        CHECK(corpse_remove_model(&p, 998) == 1 && corpse_find_player(&p) == -1 && corpse_count(&p) == CORPSE_ACTOR_SLOTS);
    }

    /* find_by_actor: a second add for the same id keeps one body (CAMP_SPAWN hand-over), refreshed in place */
    corpse_clear(&p);
    add_id(&p, 70, 0); add_id(&p, 71, 0); add_id(&p, 72, 0);
    {
        corpse_spawn_t s = spawn(71, 2000, 9, 25, 500);
        s.pos[0] = -3.0f;
        CHECK(corpse_add(&p, &s, 5) == 1 && corpse_count(&p) == 3);
        const corpse_t *c = corpse_get(&p, corpse_find_by_actor(&p, 71));
        CHECK(c && c->model_tag == 2000 && c->clip == 9 && c->clip_frames == 25 && c->start_tick == 500 && NEAR(c->pos[0], -3.0f));
        CHECK(c->seen && c->visible_stamp == 5 && c->next_frame == 0 && !c->done);   /* a new body counts as rendered when made */
        corpse_remove(&p, 1);
        CHECK(corpse_find_by_actor(&p, 71) == -1 && corpse_count(&p) == 2);
        CHECK(add_id(&p, 80, 0) == 1);                    /* the freed slot is the lowest free one */
    }

    /* remove_model: only that model's bodies */
    corpse_clear(&p);
    for (uint32_t i = 0; i < 6; i++) { corpse_spawn_t s = spawn(10 + i, i % 2 ? 11 : 22, 1, 10, 0); corpse_add(&p, &s, 0); }
    CHECK(corpse_remove_model(&p, 11) == 3 && corpse_count(&p) == 3 && corpse_remove_model(&p, 11) == 0);
    CHECK(corpse_find_by_actor(&p, 11) == -1 && corpse_find_by_actor(&p, 10) == 0);

    /* pose time: before the start 0, one frame per tick, last frame held forever, no clip -> 0 */
    {
        corpse_spawn_t s = spawn(1, 5, 4, 40, 100);
        corpse_pool_t t;
        corpse_init(&t);
        corpse_add(&t, &s, 0);
        const corpse_t *c = corpse_get(&t, 0);
        CHECK(NEAR(corpse_pose_time(c, 0), 0.0f) && NEAR(corpse_pose_time(c, 100), 0.0f));
        CHECK(NEAR(corpse_pose_time(c, 101), 1.0f) && NEAR(corpse_pose_time(c, 125), 25.0f));
        CHECK(NEAR(corpse_pose_time(c, 139), 39.0f) && NEAR(corpse_pose_time(c, 140), 39.0f));
        CHECK(NEAR(corpse_pose_time(c, 0xFFFFFFFFu), 39.0f));
        s = spawn(2, 5, -1, 40, 0);
        corpse_add(&t, &s, 0);
        CHECK(NEAR(corpse_pose_time(corpse_get(&t, 1), 1000), 0.0f) && corpse_get(&t, 1)->done);
        s = spawn(3, 5, 4, 0, 0);
        corpse_add(&t, &s, 0);
        CHECK(NEAR(corpse_pose_time(corpse_get(&t, 2), 1000), 0.0f) && corpse_get(&t, 2)->done);
        CHECK(NEAR(corpse_pose_time(NULL, 5), 0.0f));
    }

    /* root motion: one frame per tick, frame 0 included, each exactly once, stops at the clip end */
    {
        corpse_spawn_t s = spawn(1, 77, 4, 10, 100);
        rec_t r = {0, -1, 1, 0};
        corpse_pool_t t;
        s.pos[0] = 0.0f; s.pos[1] = 0.0f; s.yaw = 0.0f;
        corpse_init(&t);
        corpse_add(&t, &s, 0);
        CHECK(corpse_step(&t, 99, motion, &r) == 0 && r.calls == 0);          /* not started */
        CHECK(corpse_step(&t, 100, motion, &r) == 1 && r.calls == 1 && r.last_frame == 0);
        CHECK(corpse_step(&t, 100, motion, &r) == 0 && r.calls == 1);          /* same tick again: nothing new */
        for (uint32_t tick = 101; tick < 109; tick++) corpse_step(&t, tick, motion, &r);
        CHECK(r.calls == 9 && !corpse_get(&t, 0)->done);
        CHECK(corpse_step(&t, 109, motion, &r) == 1);
        CHECK(r.calls == 10 && r.in_order && r.last_frame == 9 && r.tag == 77 && corpse_get(&t, 0)->done);
        const corpse_t *c = corpse_get(&t, 0);
        CHECK(NEAR(c->pos[0], 1.0f) && NEAR(c->pos[1], 0.2f));                 /* 10 frames of (0.1, 0.02), yaw 0 */
        CHECK(corpse_step(&t, 5000, motion, &r) == 0 && r.calls == 10);        /* clip over: never moves again */
        CHECK(NEAR(corpse_get(&t, 0)->pos[0], 1.0f));

        /* a long stall consumes the whole clip in one call, in order */
        corpse_init(&t);
        corpse_add(&t, &s, 0);
        r = (rec_t){0, -1, 1, 0};
        CHECK(corpse_step(&t, 100000, motion, &r) == 1 && r.calls == 10 && r.in_order && corpse_get(&t, 0)->done);

        /* local frame follows the body's yaw: facing +y, forward is +y and left is -x */
        corpse_init(&t);
        s.yaw = 1.5707963f;
        corpse_add(&t, &s, 0);
        r = (rec_t){0, -1, 1, 0};
        corpse_step(&t, 100000, motion, &r);
        c = corpse_get(&t, 0);
        CHECK(NEAR(c->pos[0], -0.2f) && NEAR(c->pos[1], 1.0f) && NEAR(c->pos[2], 0.5f));

        /* dyaw accumulates: 10 frames of 0.1 rad */
        corpse_init(&t);
        s.yaw = 0.5f;
        corpse_add(&t, &s, 0);
        corpse_step(&t, 100000, turn, NULL);
        CHECK(NEAR(corpse_get(&t, 0)->yaw, 1.5f) && corpse_get(&t, 0)->done);

        /* no callback / no motion: bookkeeping still advances, position holds */
        corpse_init(&t);
        s.yaw = 0.0f;
        corpse_add(&t, &s, 0);
        CHECK(corpse_step(&t, 105, NULL, NULL) == 1 && corpse_get(&t, 0)->next_frame == 6 && !corpse_get(&t, 0)->done);
        CHECK(corpse_step(&t, 200, none, NULL) == 1 && corpse_get(&t, 0)->done);
        CHECK(NEAR(corpse_get(&t, 0)->pos[0], 0.0f) && NEAR(corpse_get(&t, 0)->pos[1], 0.0f));
        CHECK(corpse_step(NULL, 1, motion, &r) == 0);
    }

    /* clear empties everything and resets the ring */
    corpse_clear(&p);
    CHECK(corpse_count(&p) == 0 && p.next_seq == 0 && corpse_find_player(&p) == -1);
    CHECK(add_id(&p, 1, 0) == 0);

    /* bad input */
    {
        corpse_spawn_t s = spawn(1, 1, 1, 1, 0);
        corpse_clear(&p);
        CHECK(corpse_add(NULL, &s, 0) == -1 && corpse_add(&p, NULL, 0) == -1);
        s.pos[1] = NAN;
        CHECK(corpse_add(&p, &s, 0) == -1);
        s.pos[1] = 0.0f; s.yaw = INFINITY;
        CHECK(corpse_add(&p, &s, 0) == -1 && corpse_count(&p) == 0);
        corpse_mark_visible(&p, -1, 1); corpse_mark_visible(&p, CORPSE_MAX, 1); corpse_mark_visible(&p, 0, 1);   /* empty slot too */
        CHECK(!p.c[0].used && !p.c[0].seen);
        corpse_remove(&p, -3); corpse_remove(&p, 99); corpse_remove(NULL, 0);
        CHECK(corpse_remove_model(NULL, 1) == 0 && corpse_count(NULL) == 0 && corpse_count_actors(NULL) == 0);
    }

    /* determinism: the same call script gives a bit-identical pool */
    {
        corpse_pool_t a, b;
        corpse_pool_t *pools[2] = {&a, &b};
        for (int k = 0; k < 2; k++) {
            uint32_t rng = 12345u;
            corpse_init(pools[k]);
            for (uint32_t i = 0; i < 400; i++) {
                rng = rng * 1664525u + 1013904223u;
                corpse_spawn_t s = spawn(rng % 40u, 1000u + (rng >> 8) % 5u, (int16_t)((rng >> 12) % 6u) - 1, (uint16_t)(rng >> 16) % 70u, i);
                s.is_player = (rng >> 20) % 29u == 0;
                if (s.is_player) s.actor_id = CORPSE_NO_ACTOR;
                int slot = corpse_add(pools[k], &s, i);
                if ((rng >> 4) % 3u == 0) corpse_mark_visible(pools[k], slot, i);
                if ((rng >> 6) % 7u == 0) corpse_mark_visible(pools[k], (int)((rng >> 9) % CORPSE_MAX), i);
                corpse_step(pools[k], i, motion, &(rec_t){0, -1, 1, 0});
                if (i % 97 == 96) corpse_remove_model(pools[k], 1000u + (rng >> 8) % 5u);
            }
        }
        CHECK(memcmp(&a, &b, sizeof a) == 0);
        CHECK(corpse_count(&a) > 0);
    }

    /* placed-dead bodies (OpenCE units.c:4731 unit_place): rest frame MAX(0, frames - 4) from the first tick, no motion, evicted last */
    {
        corpse_pool_t p;
        rec_t r = {0, -1, 1, 0};
        corpse_init(&p);
        corpse_spawn_t s = spawn(0x20000001u, 2000, 3, 60, 500);   /* start_tick in the future: a placed body does not wait for it */
        s.placed = 1;
        int slot = corpse_add(&p, &s, 0);
        CHECK(slot == 0 && p.c[0].placed && p.c[0].done);
        CHECK(NEAR(corpse_pose_time(&p.c[0], 0), 56.0f) && NEAR(corpse_pose_time(&p.c[0], 100000), 56.0f));
        float before[3] = { p.c[0].pos[0], p.c[0].pos[1], p.c[0].pos[2] };
        CHECK(corpse_step(&p, 1000, motion, &r) == 0 && r.calls == 0 && memcmp(before, p.c[0].pos, sizeof before) == 0);
        corpse_spawn_t one = spawn(0x20000002u, 2000, 2, 1, 0);    /* a one frame pose (the pilot's death_pose): frame 0 */
        one.placed = 1;
        slot = corpse_add(&p, &one, 0);
        CHECK(NEAR(corpse_pose_time(&p.c[slot], 77), 0.0f));
        corpse_spawn_t four = spawn(0x20000003u, 2000, 2, 4, 0);   /* MAX(0, 4 - 4) */
        four.placed = 1;
        slot = corpse_add(&p, &four, 0);
        CHECK(NEAR(corpse_pose_time(&p.c[slot], 77), 0.0f));
        corpse_spawn_t five = spawn(0x20000004u, 2000, 2, 5, 0);
        five.placed = 1;
        slot = corpse_add(&p, &five, 0);
        CHECK(NEAR(corpse_pose_time(&p.c[slot], 77), 1.0f));
        corpse_spawn_t nopose = spawn(0x20000005u, 2000, -1, 0, 0);   /* no clip: the old rule, frame 0 */
        nopose.placed = 1;
        slot = corpse_add(&p, &nopose, 0);
        CHECK(NEAR(corpse_pose_time(&p.c[slot], 77), 0.0f));
        corpse_spawn_t player = spawn(0, 2001, 3, 60, 0);          /* the player's body is never a placed one */
        player.is_player = 1; player.placed = 1;
        slot = corpse_add(&p, &player, 0);
        CHECK(slot == CORPSE_PLAYER_SLOT && !p.c[slot].placed && !p.c[slot].done);
        corpse_clear(&p);

        /* eviction: placed bodies and two ordinary ones fill the pool; ordinary bodies go first, even recently rendered ones, then the oldest placed */
        for (uint32_t i = 0; i < CORPSE_ACTOR_SLOTS - 2; i++) { corpse_spawn_t q = spawn(0x20000000u | i, 2000, 3, 60, 0); q.placed = 1; CHECK(corpse_add(&p, &q, 0) == (int)i); }
        CHECK(add_id(&p, 1, 0) == CORPSE_ACTOR_SLOTS - 2 && add_id(&p, 2, 0) == CORPSE_ACTOR_SLOTS - 1);
        CHECK(corpse_count_actors(&p) == CORPSE_ACTOR_SLOTS);
        CHECK(add_id(&p, 3, 1) == CORPSE_ACTOR_SLOTS - 2);          /* both ordinary bodies are in sight: the oldest of them, not a placed one */
        CHECK(add_id(&p, 4, 2) == CORPSE_ACTOR_SLOTS - 1);
        CHECK(p.c[0].placed && corpse_find_by_actor(&p, 0x20000000u) == 0);
        corpse_remove(&p, CORPSE_ACTOR_SLOTS - 2); corpse_remove(&p, CORPSE_ACTOR_SLOTS - 1);
        for (uint32_t i = 0; i < 2; i++) { corpse_spawn_t q = spawn(0x20000100u | i, 2000, 3, 60, 0); q.placed = 1; corpse_add(&p, &q, 0); }
        CHECK(corpse_count_actors(&p) == CORPSE_ACTOR_SLOTS);
        CHECK(add_id(&p, 5, 3) == 0);                               /* nothing but placed bodies: the oldest placed body goes, the pool never overflows */
        CHECK(corpse_find_by_actor(&p, 0x20000000u) == -1 && corpse_find_by_actor(&p, 5) == 0);
        /* a placed body is replaced in place by the same id (a re-sync after a checkpoint restore) */
        corpse_spawn_t again = spawn(0x20000001u, 2000, 3, 60, 7);
        again.placed = 1;
        CHECK(corpse_add(&p, &again, 4) == 1 && p.c[1].start_tick == 7);
    }

    if (failed) { fprintf(stderr, "%d check(s) failed\n", failed); return 1; }
    printf("corpse_test ok\n");
    return 0;
}
