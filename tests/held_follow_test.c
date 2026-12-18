/* Host test for src/held_follow.h, the list of a body's held weapons that waits for the
 * body's translucent pass.
 * Run by tests/test_mp_engine.py (class HeldFollow). Prints "held_follow: 0 failures" when
 * every check passes. */
#include <stdio.h>
#include "held_follow.h"

static int failures;
#define CHECK(c) \
    do { \
        if (!(c)) { \
            failures++; \
            printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); \
        } \
    } while (0)

int main(void) {
    held_follow_t f;
    uint32_t i;
    f.count = 0;

    /* a body with no opaque triangle waits: its weapons are held_cards[3 .. 5) */
    CHECK(held_follow_add(&f, 7u, 3u, 5u) == 1);
    CHECK(f.count == 1);

    /* a second body draws translucent triangles: it leaves the list, its entry is not kept */
    CHECK(held_follow_add(&f, 9u, 5u, 6u) == 1);
    CHECK(f.count == 2);
    held_follow_drew(&f, 9u);
    CHECK(f.count == 1);
    CHECK(f.entry[0].placement == 7u && f.entry[0].from == 3u && f.entry[0].to == 5u);

    /* a body that is not on the list changes nothing */
    held_follow_drew(&f, 42u);
    CHECK(f.count == 1);

    /* removing a middle entry keeps the others */
    CHECK(held_follow_add(&f, 11u, 6u, 8u) == 1);
    CHECK(held_follow_add(&f, 13u, 8u, 9u) == 1);
    held_follow_drew(&f, 11u);
    CHECK(f.count == 2);
    CHECK(f.entry[0].placement == 7u && f.entry[1].placement == 13u && f.entry[1].to == 9u);

    /* a full list refuses: the caller hides those weapons at once */
    f.count = 0;
    for (i = 0; i < HELD_FOLLOW_MAX; i++)
        CHECK(held_follow_add(&f, 100u + i, 0u, 1u) == 1);
    CHECK(f.count == HELD_FOLLOW_MAX);
    CHECK(held_follow_add(&f, 999u, 0u, 1u) == 0);
    CHECK(f.count == HELD_FOLLOW_MAX);

    printf("held_follow: %d failures\n", failures);
    return failures ? 1 : 0;
}
