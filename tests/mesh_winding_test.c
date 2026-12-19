/* The mesh path leaves back faces to the tile accelerator's culling, so the winding the world
   file's strips have must match the facing rule both CPU paths use. Host test, plain C.

   For random triangles in view space (z > 0), the facing test of level.c (back_facing:
   a . (b x c) <= 0 is a back face) must equal the one of the KOSMOS Maths strip walk
   (ksma_strips_front_c: a . (b x c) > 0 is a front face), and both must match the sign of the
   triangle's area on the screen, where screen y = cy - y sy / z. An odd triangle of a strip
   (s[k], s[k+1], s[k+2]) is tested as (b, a, c), which is the winding the tile accelerator gives
   it when it flips every second triangle of a strip. */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define TRIES 200000
#define Z_MIN 0.2f
#define Z_MAX 50.0f
#define SPREAD 20.0f
#define SCREEN_SCALE 320.0f

typedef struct {
    float x;
    float y;
    float z;
} vec3_t;

static float frand(float lo, float hi) {
    return lo + (hi - lo) * ((float)rand() / (float)RAND_MAX);
}

static vec3_t random_point(void) {
    const vec3_t p = { frand(-SPREAD, SPREAD), frand(-SPREAD, SPREAD), frand(Z_MIN, Z_MAX) };
    return p;
}

static float triple(vec3_t a, vec3_t b, vec3_t c) {
    const float nx = b.y * c.z - b.z * c.y;
    const float ny = b.z * c.x - b.x * c.z;
    const float nz = b.x * c.y - b.y * c.x;
    return a.x * nx + a.y * ny + a.z * nz;
}

/* level.c back_facing: 1 for a back face. */
static int level_back(vec3_t a, vec3_t b, vec3_t c) {
    return triple(a, b, c) <= 0.0f;
}

/* A copy of the library's rule (ksma_strips_front_c in ksma_strips.h), not the header's own
   function: 1 for a front face. Check it against the header again when the pin moves. */
static int library_front(vec3_t a, vec3_t b, vec3_t c) {
    return triple(a, b, c) > 0.0f;
}

static void project(vec3_t p, float *x, float *y) {
    *x = SCREEN_SCALE * p.x / p.z;
    *y = -SCREEN_SCALE * p.y / p.z;
}

/* Twice the signed area on the screen, y down: positive is clockwise as the eye sees it. */
static float screen_area(vec3_t a, vec3_t b, vec3_t c) {
    float ax, ay, bx, by, cx, cy;
    project(a, &ax, &ay);
    project(b, &bx, &by);
    project(c, &cx, &cy);
    return (bx - ax) * (cy - ay) - (cx - ax) * (by - ay);
}

/* 1 when the triangle is not too thin for the signs to be trusted. */
static int usable(vec3_t a, vec3_t b, vec3_t c) {
    return fabsf(triple(a, b, c)) >= 1.0e-3f && fabsf(screen_area(a, b, c)) >= 1.0e-3f;
}

/* 1 when the facing of (a, b, c) and its screen area agree with the convention in front_positive:
   a front face has a positive screen area when front_positive is 1, a negative one when 0. */
static int agrees(vec3_t a, vec3_t b, vec3_t c, int front_positive) {
    const int front = library_front(a, b, c);
    const int positive = screen_area(a, b, c) > 0.0f;
    return front == (positive == front_positive);
}

/* The worked strip: screen points v0 (0,0), v1 (1,0), v2 (0,1), v3 (1,1), v4 (0,2), x right,
   y up, at depth 1. Every triangle, odd ones with the first two corners swapped, faces the eye;
   with x mirrored every one faces away. Returns the number of wrong answers. */
static int worked_strip(void) {
    const vec3_t v[5] = { { 0, 0, 1 }, { 1, 0, 1 }, { 0, 1, 1 }, { 1, 1, 1 }, { 0, 2, 1 } };
    int wrong = 0;

    for (int mirror = 0; mirror < 2; mirror++) {
        for (int k = 0; k + 2 < 5; k++) {
            vec3_t a = v[k];
            vec3_t b = v[k + 1];
            vec3_t c = v[k + 2];
            if (k & 1) {
                const vec3_t t = a;
                a = b;
                b = t;
            }
            if (mirror) {
                a.x = -a.x;
                b.x = -b.x;
                c.x = -c.x;
            }
            if (library_front(a, b, c) == mirror)
                wrong++;
        }
    }
    return wrong;
}

int main(void) {
    int bad_rule = 0;
    int bad_screen = 0;
    int bad_strip = 0;
    int front_positive = -1;
    const int bad_worked = worked_strip();

    srand(12345);
    for (int i = 0; i < TRIES; i++) {
        const vec3_t a = random_point();
        const vec3_t b = random_point();
        const vec3_t c = random_point();
        const vec3_t d = random_point();
        if (!usable(a, b, c))
            continue;
        if (level_back(a, b, c) == library_front(a, b, c))
            bad_rule++;
        if (front_positive < 0 && library_front(a, b, c))
            front_positive = screen_area(a, b, c) > 0.0f;
        if (front_positive < 0)
            continue;
        if (!agrees(a, b, c, front_positive))
            bad_screen++;
        /* The odd triangle of a strip, (b, c, d), is tested as (c, b, d). */
        if (usable(c, b, d) && !agrees(c, b, d, front_positive))
            bad_strip++;
    }
    /* A front face runs anticlockwise as the eye sees it (screen area < 0 with y down). */
    const int bad_sign = front_positive != 0;
    printf("mesh winding: rule mismatches %d, screen sign mismatches %d, strip mismatches %d,"
           " worked strip %d, front sign wrong %d\n",
           bad_rule, bad_screen, bad_strip, bad_worked, bad_sign);
    printf("mesh winding: a front face is %s on the screen\n",
           front_positive ? "clockwise (area > 0, y down)" : "anticlockwise (area < 0, y down)");
    return bad_rule || bad_screen || bad_strip || bad_worked || bad_sign ? 1 : 0;
}
