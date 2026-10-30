/* Host test (dc-halo-vehicles, 2026-10-30): src/corpse.c corpse_collect, hs garbage_collect_now (a body that is not placed dead, not the player's and not seen goes). */
#include <stdio.h>
#include <string.h>
#include "../src/corpse.h"

static int failed;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failed = 1; } } while (0)

int main(void) {
    corpse_pool_t p;
    corpse_init(&p);
    corpse_spawn_t s;
    memset(&s, 0, sizeof s);
    s.model_tag = 7; s.actor_id = 1; s.clip = -1;
    const int unseen = corpse_add(&p, &s, 100);
    s.actor_id = 2;
    const int seen = corpse_add(&p, &s, 100);
    s.actor_id = 3; s.placed = 1;
    const int placed = corpse_add_placed(&p, &s, 100);
    s.placed = 0; s.is_player = 1; s.actor_id = CORPSE_NO_ACTOR;
    const int player = corpse_add(&p, &s, 100);
    CHECK(unseen >= 0 && seen >= 0 && placed >= 0 && player >= 0);
    corpse_mark_visible(&p, seen, 1000);
    CHECK(corpse_count(&p) == 4);
    const int n = corpse_collect(&p, 1004);   /* 4 frames after the sighting: still "rendered recently" (CORPSE_SEEN_FRAMES) */
    CHECK(n == 1 && !corpse_get(&p, unseen) && corpse_get(&p, seen) && corpse_get(&p, placed) && corpse_get(&p, player));
    CHECK(corpse_collect(&p, 1000 + CORPSE_SEEN_FRAMES + 5) == 1 && !corpse_get(&p, seen));   /* seen long ago: it goes; the placed body and the player's stay */
    CHECK(corpse_count(&p) == 2 && corpse_collect(&p, 5000) == 0);
    CHECK(corpse_collect(NULL, 0) == 0);
    printf("corpse collect: %s\n", failed ? "FAILED" : "passed");
    return failed;
}
