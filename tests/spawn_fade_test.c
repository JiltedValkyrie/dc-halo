/* F-ENEMY-FADE-IN: the pure rule of src/spawn_fade.h. */
#include <stdio.h>
#include <string.h>
#include "spawn_fade.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static int near_f(float a, float b) { return a - b < 1e-4f && b - a < 1e-4f; }

int main(void) {
    const float dt = 1.0f / 30.0f;
    sfade_t s;
    memset(&s, 0, sizeof(s));
    /* a new hostile after the level settled: 0, then up in SFADE_S, then held at 1 */
    CHECK(sfade_step(&s, 7, 1, SFADE_SETTLE_TICKS, dt) == 0.0f);
    float prev = 0.0f;
    int ticks = 0;
    while (s.alpha < 1.0f && ticks < 100) {
        const float a = sfade_step(&s, 7, 1, SFADE_SETTLE_TICKS, dt);
        CHECK(a >= prev);
        prev = a; ticks++;
    }
    CHECK(ticks == 15);                                              /* 0.5 s at 30 Hz */
    CHECK(sfade_step(&s, 7, 1, SFADE_SETTLE_TICKS, dt) == 1.0f);     /* held */
    /* the level's own population (a load, a restored checkpoint, a new game): drawn from the first tick */
    memset(&s, 0, sizeof(s));
    CHECK(sfade_step(&s, 3, 1, 0, dt) == 1.0f);
    CHECK(sfade_step(&s, 4, 1, SFADE_SETTLE_TICKS - 1, dt) == 1.0f);
    sfade_t t; memset(&t, 0, sizeof(t));
    CHECK(sfade_step(&t, 4, 1, SFADE_SETTLE_TICKS, dt) == 0.0f);     /* the settle boundary: the first tick that fades */
    /* a slot reused by another actor restarts */
    CHECK(sfade_step(&t, 4, 1, SFADE_SETTLE_TICKS, dt) > 0.0f);
    CHECK(sfade_step(&t, 9, 1, SFADE_SETTLE_TICKS, dt) == 0.0f);
    /* an actor that does not qualify (an ally, a rider, a cutscene, FIREFIGHT) is held at 1 and valid: it never fades when it starts to qualify */
    memset(&s, 0, sizeof(s));
    CHECK(sfade_step(&s, 5, 0, SFADE_SETTLE_TICKS, dt) == 1.0f && s.valid && s.id == 5);
    CHECK(sfade_step(&s, 5, 1, SFADE_SETTLE_TICKS, dt) == 1.0f);     /* a cutscene ends: no fade */
    /* a vacated slot (valid 0, level.c sets it) fades the next actor */
    s.valid = 0;
    CHECK(sfade_step(&s, 6, 1, SFADE_SETTLE_TICKS, dt) == 0.0f);
    /* the ramp is the veil's length */
    CHECK(near_f(SFADE_S, 0.5f));
    if (fails) { printf("%d FAILED\n", fails); return 1; }
    puts("spawn_fade_test OK");
    return 0;
}
