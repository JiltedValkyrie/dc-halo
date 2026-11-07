/* Host test for src/autosave.c: gcc -std=c99 -O2 -Wall -Wextra -Werror -Isrc tests/autosave_test.c src/autosave.c -o autosave_test */
#include <stdio.h>
#include "autosave.h"

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)

/* Runs ticks until a result other than IDLE; returns the tick count it took (or -1 after `limit`), result in *out. */
static int run(autosave_t *a, int safe, int limit, int *out) {
    for (int t = 1; t <= limit; t++) {
        *out = autosave_tick(a, safe);
        if (*out != AUTOSAVE_IDLE) return t;
    }
    return -1;
}

int main(void) {
    autosave_t a;
    int result;

    /* safe world: a check on tick 1 and every 11th after it (the counter is post-decremented, main.c:2134); the fourth safe check saves */
    autosave_init(&a);
    autosave_request(&a, AUTOSAVE_SAFE);
    CHECK(a.saving);
    CHECK(run(&a, 1, 100, &result) == 34 && result == AUTOSAVE_BEGIN);   /* ticks 1, 12, 23, 34 */
    CHECK(!a.saving && autosave_tick(&a, 1) == AUTOSAVE_WRITE);          /* the write is the next tick */
    CHECK(autosave_tick(&a, 1) == AUTOSAVE_IDLE);

    /* an unsafe moment resets the run of safe checks */
    autosave_init(&a);
    autosave_request(&a, AUTOSAVE_SAFE);
    for (int t = 1; t <= 23; t++) autosave_tick(&a, 1);                  /* three safe checks */
    CHECK(a.intervals == 3);
    for (int t = 24; t <= 34; t++) autosave_tick(&a, 0);                 /* the check at tick 34 fails */
    CHECK(a.intervals == 0 && a.saving);

    /* gives up after 240 ticks with the time-out; no time-out keeps trying */
    autosave_init(&a);
    autosave_request(&a, AUTOSAVE_SAFE);
    for (int t = 1; t <= 240; t++) autosave_tick(&a, 0);
    CHECK(a.saving);
    autosave_tick(&a, 0);                                                /* tick 241 gives up */
    CHECK(!a.saving);
    autosave_init(&a);
    autosave_request(&a, AUTOSAVE_NO_TIMEOUT);
    CHECK(run(&a, 0, 1000, &result) == -1 && a.saving && !a.timeout);
    CHECK(run(&a, 1, 100, &result) > 0 && result == AUTOSAVE_BEGIN);

    /* a request while a timed one runs restarts it; one while a no-time-out one runs does not */
    autosave_init(&a);
    autosave_request(&a, AUTOSAVE_SAFE);
    for (int t = 0; t < 50; t++) autosave_tick(&a, 0);
    autosave_request(&a, AUTOSAVE_SAFE);
    CHECK(a.unable == 0);
    autosave_request(&a, AUTOSAVE_NO_TIMEOUT);
    for (int t = 0; t < 50; t++) autosave_tick(&a, 0);
    autosave_request(&a, AUTOSAVE_SAFE);
    CHECK(a.unable == 50 && !a.timeout);

    /* totally unsafe saves on the next tick, whatever the world is doing; cancel stops a request */
    autosave_init(&a);
    autosave_request(&a, AUTOSAVE_UNSAFE);
    CHECK(autosave_tick(&a, 0) == AUTOSAVE_BEGIN && autosave_tick(&a, 0) == AUTOSAVE_WRITE);
    autosave_request(&a, AUTOSAVE_SAFE);
    autosave_cancel(&a);
    CHECK(!a.saving && autosave_tick(&a, 1) == AUTOSAVE_IDLE);

    printf("autosave checks: %s\n", failed ? "FAILED" : "passed");
    return failed != 0;
}
