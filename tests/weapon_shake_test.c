/* Host test of src/weapon_shake.h (#173, F-WEAPON-SHAKE; tests/test_weapon_shake.py builds and runs it): the firing damage camera shake of each weapon
 * (OpenCE items/weapons.c:2874 -> effects/player_effects.c:595-620 and :893-1090). The table values are the tag values read with halotags.py. */
#include <math.h>
#include <stdio.h>
#define RF_SQRTF(x) sqrtf(x)
#define RF_COSF(a) cosf(a)
#include "weapon_shake.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int near_(float a, float b) { return fabsf(a - b) < 1e-5f; }

int main(void) {
    float t, r;
    /* table: the pistol (0.20 s, very late, 0.2 deg), the rifle (0.05 s, linear, 0.5 deg), the sniper (0.20 s, early, 0.025 wu), the shotgun (0.20 s, late,
     * 0.0325 wu), the rocket (1.00 s, linear, 0.03 wu, 2 deg); the plasma pistol, plasma rifle, needler and charged shot have none */
    CHECK(near_(ws_def[WS_CHARGED_ROW].seconds, 0.0f) && ws_def[2].seconds == 0.0f && ws_def[3].seconds == 0.0f && ws_def[7].seconds == 0.0f, "no-shake rows");
    CHECK(near_(ws_def[4].translation, 0.025f) && ws_def[4].falloff == RF_CURVE_EARLY, "sniper row");
    CHECK(near_(ws_def[5].translation, 0.0325f) && ws_def[5].falloff == RF_CURVE_LATE, "shotgun row");
    CHECK(near_(ws_def[6].seconds, 1.0f) && near_(ws_def[6].rotation, 0.0349066f), "rocket row");
    CHECK(ws_def[1].falloff == RF_CURVE_LINEAR && near_(ws_def[1].rotation, 0.0087266f), "rifle row");

    /* a shot: the first draw is at full scale (just started), then the falloff; 0 once the time is up */
    ws_shake_t s = { 0 };
    ws_fire(&s, 1, 100);   /* rifle: 0.05 s = 1.5 ticks -> time left (short) 1 */
    CHECK(s.valid && s.start == 100, "rifle starts");
    CHECK(ws_sample(&s, 100, &t, &r) && near_(r, ws_def[1].rotation) && near_(t, 0.0f), "first draw full scale");
    CHECK(!ws_sample(&s, 100, &t, &r) || r < ws_def[1].rotation, "second draw in the same tick is past the peak");
    CHECK(!ws_sample(&s, 101, &t, &r), "rifle shake over after its ticks");

    /* the pistol: 6 ticks, very late falloff: the scale at elapsed e is (1 - e/6)^4 (OpenCE transition, the draw after the first) */
    ws_shake_t p = { 0 };
    ws_fire(&p, 0, 0);
    CHECK(ws_sample(&p, 0, &t, &r) && near_(r, ws_def[0].rotation), "pistol first draw");
    CHECK(ws_sample(&p, 1, &t, &r) && fabsf(r - ws_def[0].rotation * powf(1.0f - 1.0f / 6.0f, 4.0f)) < 1e-6f, "pistol falloff tick 1");
    CHECK(ws_sample(&p, 5, &t, &r) && r > 0.0f && r < ws_def[0].rotation * 0.01f, "pistol almost done");
    CHECK(!ws_sample(&p, 6, &t, &r), "pistol done at 6 ticks");

    /* the sniper: translation only, early falloff (sqrt), 6 ticks */
    ws_shake_t n = { 0 };
    ws_fire(&n, 4, 10);
    CHECK(ws_sample(&n, 10, &t, &r) && near_(t, 0.025f) && r == 0.0f, "sniper translation first draw");
    CHECK(ws_sample(&n, 12, &t, &r) && fabsf(t - 0.025f * sqrtf(1.0f - 2.0f / 6.0f)) < 1e-5f, "sniper early falloff");

    /* a shot on a no-shake row never starts a shake; it does not cut a running one short either (time left < 0 duration is never true) */
    ws_shake_t z = { 0 };
    ws_fire(&z, 2, 0);
    CHECK(z.valid && !ws_sample(&z, 0, &t, &r) && t == 0.0f && r == 0.0f, "plasma pistol: no shake");
    ws_fire(&p, 2, 1);
    CHECK(p.start == 0 && p.valid, "a no-shake shot keeps the pistol's shake");

    /* replacement: a new shot replaces the running one only when the running one has less time left than the new one lasts */
    ws_shake_t q = { 0 };
    ws_fire(&q, 6, 0);   /* rocket: 30 ticks */
    ws_fire(&q, 1, 5);   /* rifle, 1.5 ticks: 25 ticks left on the rocket (not < 1.5): kept */
    CHECK(q.start == 0 && q.falloff == RF_CURVE_LINEAR && near_(q.rotation, ws_def[6].rotation), "rocket keeps over a rifle shot");
    ws_fire(&q, 1, 29);  /* 1 tick left (< 1.5): the rifle replaces it */
    CHECK(q.start == 29 && near_(q.rotation, ws_def[1].rotation), "a late shot replaces a nearly finished one");

    /* falloff curves are the OpenCE set: 0 at the end, 1 at the start */
    CHECK(near_(rf_curve(RF_CURVE_VERY_LATE, 0.5f), 0.0625f) && near_(rf_curve(RF_CURVE_EARLY, 0.25f), 0.5f), "curve values");

    /* a 30 tick rocket shot lasts 30 ticks: at tick 29 still on, at 30 off */
    ws_shake_t k = { 0 };
    ws_fire(&k, 6, 0);
    CHECK(ws_sample(&k, 29, &t, &r) && t > 0.0f, "rocket still on at tick 29");
    CHECK(!ws_sample(&k, 30, &t, &r), "rocket off at tick 30");

    /* #192: the clock goes back (a new map starts at tick 0, a revert rolls it back): the old shot ends, never a full shake until the tick catches up */
    ws_shake_t b = { 0 };
    ws_fire(&b, 6, 40000);   /* a rocket late in a10 */
    CHECK(!ws_sample(&b, 0, &t, &r) && t == 0.0f && r == 0.0f && !b.valid, "tick back: no shake, shot dropped");
    CHECK(!ws_sample(&b, 10, &t, &r), "and none after");
    ws_fire(&b, 6, 12);
    CHECK(b.valid && b.start == 12 && ws_sample(&b, 12, &t, &r) && t > 0.0f, "a new shot after it shakes as ever");

    if (!fails) printf("weapon_shake_test: ok\n");
    return fails ? 1 : 0;
}
