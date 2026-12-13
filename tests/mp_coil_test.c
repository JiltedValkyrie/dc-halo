/* src/mp_coil.h on the host: a coil's body is used up once, a ray meets its box from outside only, the blast measures to the
 * box. Run by tests/test_mp_damage_wire.py. */
#include <stdio.h>
#include "mp_coil.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static const float POS[3] = { 10.0f, 0.0f, 2.0f };
static const float TURN[9] = { 0.0f, -1.0f, 0.0f,  1.0f, 0.0f, 0.0f,  0.0f, 0.0f, 1.0f };   /* 90 degrees about z */
static const float LO[3] = { -0.5f, -0.25f, 0.0f };
static const float HI[3] = { 0.5f, 0.25f, 1.0f };

static int near(float a, float b) {
    return shz_fabsf(a - b) < 1.0e-4f;
}

/* Used up once: the second blast on a used-up coil does nothing, nor does one after it blew up. */
static void body_once(void) {
    mp_coil_t c = { 1.0f, 0, 0, 0, 0, { 0, 0 } };
    CHECK(!mp_coil_damage(&c, 0.5f));
    CHECK(!mp_coil_damage(&c, 0.0f));
    CHECK(mp_coil_damage(&c, 0.75f) && c.health == 0.0f);
    CHECK(!mp_coil_damage(&c, 1.0f));
    mp_coil_t d = { 1.0f, 0, 0, 0, 1, { 0, 0 } };
    CHECK(!mp_coil_damage(&d, 2.0f));
}

/* The box turned 90 degrees: its long side lies along world y. */
static void ray_and_reach(void) {
    const float from[3] = { 10.0f, -3.0f, 2.5f };
    const float north[3] = { 0.0f, 1.0f, 0.0f };
    float d = 0.0f;
    float n[3];
    CHECK(mp_coil_ray(POS, TURN, LO, HI, from, north, 10.0f, 0.0f, &d, n) && near(d, 2.5f));
    CHECK(near(n[0], 0.0f) && near(n[1], -1.0f) && near(n[2], 0.0f));
    CHECK(mp_coil_ray(POS, TURN, LO, HI, from, north, 10.0f, 0.01f, &d, n) && near(d, 2.49f));
    CHECK(!mp_coil_ray(POS, TURN, LO, HI, from, north, 2.0f, 0.0f, &d, n));   /* short of it */
    const float east[3] = { 1.0f, 0.0f, 0.0f };
    const float beside[3] = { 9.0f, -0.4f, 2.5f };
    CHECK(mp_coil_ray(POS, TURN, LO, HI, beside, east, 10.0f, 0.0f, &d, n) && near(d, 0.75f));
    const float inside[3] = { 10.0f, 0.0f, 2.5f };
    CHECK(!mp_coil_ray(POS, TURN, LO, HI, inside, north, 10.0f, 0.0f, &d, n));
    const float above[3] = { 10.0f, 0.0f, 5.0f };
    CHECK(near(mp_coil_distance(POS, TURN, LO, HI, above), 2.0f));
    CHECK(near(mp_coil_distance(POS, TURN, LO, HI, inside), 0.0f));
    const float side[3] = { 12.0f, 0.0f, 2.5f };
    CHECK(near(mp_coil_distance(POS, TURN, LO, HI, side), 1.75f));
}

int main(void) {
    body_once();
    ray_and_reach();
    if (failures)
        return 1;
    printf("PASS coil: body once, ray, reach\n");
    return 0;
}
