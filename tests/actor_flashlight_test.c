/* src/actor_flashlight.h: the cone of the tag, the nearest four. */
#include <math.h>
#include <stdio.h>
#include "actor_flashlight.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

int main(void) {
    dynlight_frame_light_t l;
    const float pos[3] = { 1.0f, 2.0f, 3.0f };
    actor_flashlight_make(&l, pos, 0.6f, 0.0f);
    CHECK(fabsf(l.pos[2] - 3.42f) < 1e-4f && l.pos[0] == 1.0f && l.pos[1] == 2.0f);
    CHECK(fabsf(l.fwd[0] - 1.0f) < 1e-3f && fabsf(l.fwd[1]) < 1e-3f && l.fwd[2] == 0.0f);
    CHECK(l.radius == 3.0f && fabsf(l.inv_r2 - 1.0f / 9.0f) < 1e-6f);
    CHECK(fabsf(ACTOR_FLASHLIGHT_COS_FALLOFF * l.fscale + l.foffset - 1.0f) < 1e-4f);   /* full inside the falloff */
    CHECK(fabsf(ACTOR_FLASHLIGHT_COS_CUTOFF * l.fscale + l.foffset) < 1e-4f);           /* nothing at the cutoff */
    CHECK(l.gel == -1 && l.object == -1 && (l.flags & DYNLIGHT_F_PORT_HELD));
    float dist[ACTOR_FLASHLIGHTS_MAX];
    int n = 0;
    CHECK(actor_flashlight_slot(dist, &n, 9.0f) == 0 && actor_flashlight_slot(dist, &n, 4.0f) == 1 && actor_flashlight_slot(dist, &n, 16.0f) == 2 && actor_flashlight_slot(dist, &n, 1.0f) == 3 && n == 4);
    CHECK(actor_flashlight_slot(dist, &n, 25.0f) == -1 && n == 4);   /* farther than all four */
    CHECK(actor_flashlight_slot(dist, &n, 2.0f) == 2 && dist[2] == 2.0f && n == 4);   /* replaces the farthest (16) */
    puts(failures ? "actor flashlight: FAILED" : "actor flashlight: ok");
    return failures != 0;
}
