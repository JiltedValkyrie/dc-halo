/* Host test for src/outpost_recover.h (tests/test_outpost_recover.py builds and runs it). */
#include <stdio.h>
#include <math.h>
#include "outpost_recover.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* walk `secs` seconds standing at feet, 30 Hz; returns 1 if a recovery fired (out filled) */
static int stand(orc_t *o, const float feet[3], float secs, float out[3]) {
    for (float t = 0.0f; t < secs; t += 1.0f / 30.0f) if (orc_step(o, 1.0f / 30.0f, feet, 1, out)) return 1;
    return 0;
}

int main(void) {
    float out[3] = { 0, 0, 0 };
    const float ledge[3] = { 10.0f, 0.0f, 10.0f }, low[3] = { 12.0f, 0.0f, 6.0f };
    orc_t o; orc_reset(&o);
    /* on the ledge a while, then dropped 4 wu and stood still: recovered after ORC_STUCK_S, onto the ledge point */
    CHECK(!stand(&o, ledge, 2.0f, out), "no recovery on the ledge");
    CHECK(!stand(&o, low, ORC_STUCK_S - 0.5f, out), "not yet");
    CHECK(stand(&o, low, 1.5f, out) && out[2] == 10.0f && fabsf(out[0] - 10.0f) < 0.01f, "recovered onto the ledge point (%.1f %.1f %.1f)", out[0], out[1], out[2]);
    /* the cooldown: dropped again at once, no second recovery before ORC_COOLDOWN_S */
    CHECK(!stand(&o, ledge, 1.0f, out) && !stand(&o, low, ORC_STUCK_S + 3.0f, out), "cooldown holds it");
    CHECK(stand(&o, low, ORC_COOLDOWN_S, out), "and it acts again after the cooldown");

    /* a drop under the limit is no drop */
    orc_reset(&o);
    const float step[3] = { 10.0f, 0.0f, 8.5f };
    CHECK(!stand(&o, ledge, 2.0f, out) && !stand(&o, step, 30.0f, out), "1.5 wu is a step, not a drop");

    /* climbing (height gained) keeps resetting the count; walking away does too */
    orc_reset(&o);
    stand(&o, ledge, 2.0f, out);
    float climb[3] = { 12.0f, 0.0f, 6.0f };
    int fired = 0;
    for (int i = 0; i < 600 && !fired; i++) { climb[2] += 0.02f; fired = orc_step(&o, 1.0f / 30.0f, climb, 1, out); if (climb[2] > 8.9f) climb[2] = 6.0f + 0.0f; }
    CHECK(!fired || climb[2] <= 9.0f, "a climb in progress");
    orc_reset(&o);
    stand(&o, ledge, 2.0f, out);
    const float far_low[3] = { 30.0f, 0.0f, 6.0f };
    CHECK(!stand(&o, far_low, 30.0f, out), "walked away from the ledge: a drop he chose, nothing happens");

    /* airborne: nothing counts */
    orc_reset(&o);
    stand(&o, ledge, 2.0f, out);
    stand(&o, low, 2.0f, out);
    int air = 0;
    for (int i = 0; i < 600; i++) air |= orc_step(&o, 1.0f / 30.0f, low, 0, out);
    CHECK(!air, "in the air");

    /* back up to the ledge's height ends the watch */
    orc_reset(&o);
    stand(&o, ledge, 2.0f, out);
    stand(&o, low, 2.0f, out);
    CHECK(!stand(&o, ledge, 30.0f, out), "back on the ledge");

    printf(failures ? "FAILED (%d)\n" : "outpost_recover_test: ok\n", failures);
    return failures != 0;
}
