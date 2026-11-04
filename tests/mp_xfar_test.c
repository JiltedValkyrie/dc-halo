/* tests/mp_xfar_test.c (F15.f, her b3 items 8 + 11): src/mp_xfar.h, the pixel line a match player switches to the XFAR Spartan at. Run by tests/test_mp_engine.py MpXfar.
 * The measure is model_tier_far's (model_tier.h; OpenCE render_frustum_sphere_diameter_in_pixels): focal * 2 * radius * scale / |depth|, depth clamped to 0.1. */
#include <stdio.h>
#include "mp_xfar.h"
#include "model_tier.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

int main(void) {
    const float focal = 320.0f / 0.70020753821f;   /* level.c: the default focal, tan(35 degrees) horizontal half fov (457 px) */
    const float r = 0.42f;                         /* the cyborg's tier radius (its far switch: 50 px at 7.7 wu) */
    /* 24 px: about 16.0 wu at the default focal */
    CHECK(!mp_xfar_small(focal, r, 1.0f, 15.9f, MP_XFAR_PIXELS));
    CHECK(mp_xfar_small(focal, r, 1.0f, 16.1f, MP_XFAR_PIXELS));
    CHECK(mp_xfar_small(focal, r, 1.0f, -16.1f, MP_XFAR_PIXELS));   /* behind the eye: the absolute depth */
    CHECK(!mp_xfar_small(focal, r, 1.0f, 0.0f, MP_XFAR_PIXELS));    /* at the eye: clamped to 0.1, never small */
    /* the 16 px alternative (her pick after the look): about 24.0 wu */
    CHECK(!mp_xfar_small(focal, r, 1.0f, 23.9f, 16.0f));
    CHECK(mp_xfar_small(focal, r, 1.0f, 24.1f, 16.0f));
    /* a 2x zoom doubles focal: the full body back out to about 32 wu */
    CHECK(!mp_xfar_small(focal * 2.0f, r, 1.0f, 31.9f, MP_XFAR_PIXELS));
    CHECK(mp_xfar_small(focal * 2.0f, r, 1.0f, 32.1f, MP_XFAR_PIXELS));
    /* the line sits past the far switch: the near mesh, then super low, then the XFAR Spartan */
    const model_tier_t t = { .rows = (const uint8_t *)"x", .far_pixels = 50.0f, .radius = r };
    for (float d = 1.0f; d < 200.0f; d += 0.5f)
        if (mp_xfar_small(focal, r, 1.0f, d, MP_XFAR_PIXELS)) CHECK(model_tier_far(&t, focal, 1.0f, d, 0));
    CHECK(MP_XFAR_PIXELS == 24.0f);
    printf("mp_xfar: %d failures\n", failures);
    return failures != 0;
}
