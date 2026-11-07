/* tests/mp_body_test.c (F15.h, her b3 note 4): src/mp_body.h, a match bot's move clip and its weapon in hand. Run by tests/test_mp_engine.py MpBody.
 * OpenCE units/bipeds.c:3597-3625: the move state is the throttle in the unit's own frame (i forward, j left); |i| >= |j| picks front / back, else left / right. */
#include <stdio.h>
#include "mp_body.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

int main(void) {
    const float pi = 3.14159265f;
    const float yaws[] = { 0.0f, 0.7f, pi * 0.5f, -2.1f, pi };
    for (unsigned n = 0; n < sizeof(yaws) / sizeof(yaws[0]); n++) {
        const float y = yaws[n];
        const shz_sincos_t sc = shz_sincosf(y);
        const float fx = sc.cos, fy = sc.sin, lx = -sc.sin, ly = sc.cos;   /* facing, and the body's left */
        const float s = 0.1f;                                              /* one tick's step */
        CHECK(mp_body_move_dir(fx * s, fy * s, y) == GP_MOVE_FRONT);       /* walks where it looks */
        CHECK(mp_body_move_dir(-fx * s, -fy * s, y) == GP_MOVE_BACK);      /* backs off while aiming */
        CHECK(mp_body_move_dir(lx * s, ly * s, y) == GP_MOVE_FACE_RIGHT);  /* strafes left: the move-left clip (level.c move_dir_slot 1) */
        CHECK(mp_body_move_dir(-lx * s, -ly * s, y) == GP_MOVE_FACE_LEFT); /* strafes right: the move-right clip (move_dir_slot 2) */
        /* a diagonal: the larger component wins, a tie is front / back (bipeds.c: fabs(i) >= fabs(j)) */
        CHECK(mp_body_move_dir((fx * 0.8f + lx * 0.6f) * s, (fy * 0.8f + ly * 0.6f) * s, y) == GP_MOVE_FRONT);
        CHECK(mp_body_move_dir((fx * 0.3f - lx * 0.9f) * s, (fy * 0.3f - ly * 0.9f) * s, y) == GP_MOVE_FACE_LEFT);
        CHECK(mp_body_move_dir((-fx * 0.9f + lx * 0.3f) * s, (-fy * 0.9f + ly * 0.3f) * s, y) == GP_MOVE_BACK);
    }
    CHECK(mp_body_move_dir(0.0f, 0.0f, 1.0f) == GP_MOVE_FRONT);   /* no step: front (not played, a->moving is 0) */

    /* the weapon in hand: the gun's kind when the map has it, else unarmed as before */
    CHECK(mp_body_weapon(WPN_RIFLE, WPN_TYPES, 1) == WPN_RIFLE);
    CHECK(mp_body_weapon(WPN_PISTOL, WPN_TYPES, 1) == WPN_PISTOL);
    CHECK(mp_body_weapon(WPN_RIFLE, WPN_TYPES, 0) == GP_NO_WEAPON);
    CHECK(mp_body_weapon(WPN_TYPES, WPN_TYPES, 1) == GP_NO_WEAPON);

    printf("mp_body: %d failures\n", failures);
    return failures != 0;
}
