/* Host test for src/chest_light.h (F-CORTANA-CHEST-LIGHT): the chest point through the pose and the placement, the light's colour and breath, the chunk reach, and the
 * per vertex term the world pass (level.c chest_chunk) adds. Built by tests/test_chest_light.py with src/dynlight.c and src/objfunc.c. */
#include <assert.h>
#include <math.h>
#include <stdio.h>

#include "chest_light.h"

static int near_f(float a, float b, float tol) {
    if (fabsf(a - b) > tol) { printf("got %.6f, want %.6f +- %.6f\n", (double)a, (double)b, (double)tol); return 0; }
    return 1;
}

static void test_point(void) {
    const float core[3] = { -0.00642f, 0.0f, 0.13477f };
    const float ident[12] = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 };
    float out[3];
    chest_light_point(ident, NULL, core, out);                       /* not posed, placed at the origin: the bind centre */
    assert(near_f(out[0], core[0], 1e-6f) && near_f(out[1], 0.0f, 1e-6f) && near_f(out[2], core[2], 1e-6f));
    const float place[12] = { 0, 1, 0, -1, 0, 0, 0, 0, 1, 10.0f, 20.0f, 30.0f };   /* x -> y, y -> -x (a quarter turn about z), then (10, 20, 30) */
    chest_light_point(place, NULL, core, out);
    assert(near_f(out[0], 10.0f - 0.0f, 1e-6f) && near_f(out[1], 20.0f + core[0], 1e-6f) && near_f(out[2], 30.0f + core[2], 1e-6f));
    const float skin[12] = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0.5f, 0.0f, -0.25f };      /* the node moved 0.5 along x, 0.25 down: posed, the core goes with it */
    chest_light_point(ident, skin, core, out);
    assert(near_f(out[0], core[0] + 0.5f, 1e-6f) && near_f(out[2], core[2] - 0.25f, 1e-6f));
    chest_light_point(place, skin, core, out);                       /* the pose first, the placement second */
    assert(near_f(out[0], 10.0f - 0.0f, 1e-6f) && near_f(out[1], 20.0f + core[0] + 0.5f, 1e-6f) && near_f(out[2], 30.0f + core[2] - 0.25f, 1e-6f));
}

static void test_make(void) {
    const float at[3] = { 1.0f, 2.0f, 3.0f };
    dynlight_frame_light_t l;
    chest_light_make(&l, at, 0.0f);                                  /* breath out: tint x 0.5 x 0.8 */
    assert(near_f(l.colour[0], 0.35f * 0.4f, 1e-6f) && near_f(l.colour[1], 0.15f * 0.4f, 1e-6f) && near_f(l.colour[2], 1.0f * 0.4f, 1e-6f));
    assert(l.pos[0] == 1.0f && l.pos[1] == 2.0f && l.pos[2] == 3.0f);
    chest_light_make(&l, at, 1.0f);                                  /* breath in: tint x 0.5 */
    assert(near_f(l.colour[0], 0.175f, 1e-6f) && near_f(l.colour[1], 0.075f, 1e-6f) && near_f(l.colour[2], 0.5f, 1e-6f));
    dynlight_frame_light_t lo, hi;
    chest_light_make(&lo, at, -3.0f);
    chest_light_make(&hi, at, 7.0f);
    assert(lo.colour[2] == 0.4f && hi.colour[2] == 0.5f);            /* clamped: never off, never brighter than the tint x 0.5 */
    assert(l.colour[2] > l.colour[0] && l.colour[0] > l.colour[1]);  /* violet-blue: blue high, red middle, green low (Scholar: keep green low) */
    assert(l.radius == 1.25f && near_f(l.inv_r2, 1.0f / (1.25f * 1.25f), 1e-6f));
    assert(l.fscale == 0.0f && l.foffset == 1.0f && l.object == -1 && l.gel == -1);   /* omni, no gel, no placed light */
    assert((l.flags & DYNLIGHT_F_DYNAMIC) && (l.flags & DYNLIGHT_F_NO_SPECULAR) && (l.flags & DYNLIGHT_F_PORT_HELD));
    assert(near_f(l.brightness, 0.299f * 0.175f + 0.587f * 0.075f + 0.114f * 0.5f, 1e-6f));
}

static void test_reach(void) {
    const float at[3] = { 0.0f, 0.0f, 0.0f }, lo[3] = { 1.0f, -1.0f, -1.0f }, hi[3] = { 3.0f, 1.0f, 1.0f };
    const float *l = at;
    assert(chest_light_reaches(l, lo, hi));                         /* the box starts 1.0 away: inside 1.25 */
    const float lo2[3] = { 1.3f, -1.0f, -1.0f }, hi2[3] = { 3.0f, 1.0f, 1.0f };
    assert(!chest_light_reaches(l, lo2, hi2));                      /* 1.3 away: out */
    assert(chest_light_reaches(l, (const float[3]){ 1.2f, -1.0f, -1.0f }, hi2));                  /* 1.2 away: in */
    assert(chest_light_reaches(l, (const float[3]){ -1.0f, -1.0f, -1.0f }, (const float[3]){ 1.0f, 1.0f, 1.0f }));   /* the light inside the box */
    assert(!chest_light_reaches(l, (const float[3]){ 0.9f, 0.9f, 0.9f }, hi2));                  /* the corner: sqrt(3 x 0.81) = 1.56 */
}

static void test_shade(void) {
    /* the world pass: dynlight_draw_world + dynlight_shade with this light (level.c chest_chunk), gain 1.6 x brightness 1 */
    dynlight_set_t none;
    memset(&none, 0, sizeof(none));
    dynlight_frame_light_t l;
    const float at[3] = { 0.0f, 0.0f, 0.0f };
    chest_light_make(&l, at, 1.0f);
    dynlight_draw_t d;
    memset(&d, 0, sizeof(d));
    dynlight_draw_world(&none, &l, 1.6f, &d.l[d.count++]);
    float rgb[3] = { 0.0f, 0.0f, 0.0f };
    dynlight_shade(&d, 0.625f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, rgb);   /* a wall 0.625 wu away facing her: (1 - 0.25) x N.L = 0.75 */
    assert(near_f(rgb[0], 0.175f * 1.6f * 0.75f, 1e-5f) && near_f(rgb[2], 0.5f * 1.6f * 0.75f, 1e-5f));
    float away[3] = { 0.0f, 0.0f, 0.0f };
    dynlight_shade(&d, 0.625f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, away);   /* facing away: nothing */
    assert(away[0] == 0.0f && away[1] == 0.0f && away[2] == 0.0f);
    float far[3] = { 0.0f, 0.0f, 0.0f };
    dynlight_shade(&d, 1.3f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, far);     /* past the radius: nothing */
    assert(far[0] == 0.0f && far[1] == 0.0f && far[2] == 0.0f);
}

static void test_wants(void) {
    const float at[3] = { 0.0f, 0.0f, 0.0f }, far_lo[3] = { 2.0f, -1.0f, -1.0f }, far_hi[3] = { 4.0f, 1.0f, 1.0f }, near_lo[3] = { 0.5f, -1.0f, -1.0f }, near_hi[3] = { 2.0f, 1.0f, 1.0f };
    assert(!chest_light_wants(800u, 10u, 0, at, far_lo, far_hi));    /* a box 2 wu away: out of the 1.25 wu sphere */
    assert(chest_light_wants(800u, 10u, 0, at, near_lo, near_hi));   /* box from 0.5 wu: reached */
    assert(!chest_light_wants(800u, 10u, 1, at, near_lo, near_hi));  /* a self-illuminated material (the a10 nav wall screens): never */
    assert(chest_light_wants(10u, 10u, 0, at, near_lo, near_hi));    /* the budget is whole chunks: exactly enough */
    assert(!chest_light_wants(9u, 10u, 0, at, near_lo, near_hi));    /* one vertex short: the whole chunk is skipped */
    assert(!chest_light_wants(0u, 10u, 0, at, near_lo, near_hi));
}

int main(void) {
    test_wants();
    test_point();
    test_make();
    test_reach();
    test_shade();
    printf("chest_light_test: ok\n");
    return 0;
}
