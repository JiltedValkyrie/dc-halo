/* Host unit tests for src/pc_water.c / src/pc_water.h (Halo CE PC water, waterfall,
 * stream, Gephyrophobia chasm planar fog, and Ice Fields Fresnel / specular sheen).
 * Verifies:
 *  1. Death Island sky sun direction (az 50, el 35), horizon fog RGB, and sea_z (1.66604).
 *  2. Death Island ocean params: lift_cm=0, sea_off=-0.09 -> effective sea_z=1.57604 sits
 *     strictly above underwater bed (<=1.5624) and strictly below 100% of waves (>=1.5830).
 *  3. Death Island RTT sky env filter rejects z=0 water simple and +-2.63 deg fog band
 *     while keeping sky dome, clouds, and ring.
 *  4. Death Island ocean_water_build_p + ocean_shore circular beach field produces finite
 *     verts with UV in [0,1] and calms waves near shoreline.
 *  5. Gephyrophobia retail planar fog constants (plane z=-20.4493, RGB 0.549/0.753/0.910,
 *     opaque_dist=20, opaque_depth=25) integrate cleanly with planarfog.h (p=0 above plane,
 *     p=1.0 deep in chasm).
 *  6. Timberland waterfall & stream scroll periods (-4s/-8s/-6s), 0.5 V phase offset on
 *     layer B, no double-scaling on baked DCBS UVs, bottom splash brighten, bounded ARGB.
 *  7. Ice Fields presets, sun direction (az -22, el 35), Schlick Fresnel monotonicity,
 *     Blinn-Phong specular peak alignment, backlit zeroing, and zero-vector safety. */
#include "pc_water.h"
#include "planarfog.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(const char *msg) {
    fprintf(stderr, "pc_water_test FAIL: %s\n", msg);
    return 1;
}

static int approx(float a, float b, float eps) {
    return fabsf(a - b) <= eps;
}

static int test_deathisland(void) {
    ocean_sky_t sky;
    ocean_params_t p;
    ocean_shore_t shore;
    static uint8_t shore_buf[OCEAN_SHORE_MAX_SIDE * OCEAN_SHORE_MAX_SIDE];
    static ocean_vertex_t grid[OCEAN_MAX_VERTS];
    float sea_off = 99.0f;
    int lift_cm = 99;
    float len, az, el, eff_sea;
    unsigned cols = 0, rows = 0, nv, i;

    ocean_sky_deathisland(&sky);
    len = sqrtf(sky.sun[0] * sky.sun[0] + sky.sun[1] * sky.sun[1] + sky.sun[2] * sky.sun[2]);
    if (!approx(len, 1.0f, 1e-4f)) return fail("DI sun vector not unit");
    el = asinf(sky.sun[2]) * 180.0f / 3.14159265f;
    az = atan2f(sky.sun[1], sky.sun[0]) * 180.0f / 3.14159265f;
    if (!approx(el, 35.0f, 0.05f) || !approx(az, 50.0f, 0.05f))
        return fail("DI sun az/el mismatch");
    if (!approx(sky.horizon[0], 0.46f, 0.01f) ||
        !approx(sky.horizon[1], 0.58f, 0.01f) ||
        !approx(sky.horizon[2], 0.80f, 0.01f))
        return fail("DI horizon coastal blue color mismatch");
    if (!approx(sky.sea_z, PC_WATER_DEATHISLAND_SEA_Z, 1e-5f))
        return fail("DI sea_z mismatch");

    ocean_params_default(&p);
    pc_deathisland_ocean_params(&p, &sea_off, &lift_cm);
    if (lift_cm != 0) return fail("DI lift_cm must be 0 (not 60)");
    if (!approx(sea_off, -0.09f, 1e-5f)) return fail("DI sea_off must be -0.09");
    eff_sea = sky.sea_z + sea_off + (float)lift_cm * (0.01f / OCEAN_WU_M);
    if (!(eff_sea > PC_WATER_DI_UNDERWATER_Z_MAX + 0.01f &&
          eff_sea < PC_WATER_DI_WAVES_Z_MIN - 0.005f))
        return fail("DI effective sea_z does not sit cleanly between underwater bed and waves");
    if (p.calm_strength > 0.12f || p.horizon_lift < 3.5f)
        return fail("DI shore calm or horizon lift out of expected range");

    /* RTT sky env part filter: reject z=0 water simple and +-2.63 deg fog band, keep dome. */
    {
        const float water_simple[3 * 8] = {
            1200.0f, 0.0f, 0.0f, 0, 0, 1, 1, 1,
            0.0f, 1200.0f, 0.0f, 0, 0, 1, 1, 1,
            -1200.0f, 0.0f, 0.0f, 0, 0, 1, 1, 1,
        };
        const float fog_band[2 * 8] = {
            100.0f, 0.0f, -4.59f, 0, 0, 1, 1, 1,
            100.0f, 0.0f,  4.59f, 0, 0, 1, 1, 1,
        };
        const float sky_dome[2 * 8] = {
            100.0f, 0.0f,  0.0f, 0, 0, 1, 1, 1,
            0.0f,   0.0f, 100.0f, 0, 0, 1, 1, 1,
        };
        if (pc_deathisland_env_part_keep(water_simple, 8u, 3u) != 0)
            return fail("DI env filter failed to reject z=0 water simple");
        if (pc_deathisland_env_part_keep(fog_band, 8u, 2u) != 0)
            return fail("DI env filter failed to reject +-2.63 deg fog band");
        if (pc_deathisland_env_part_keep(sky_dome, 8u, 2u) != 1)
            return fail("DI env filter wrongly rejected sky dome");
        if (pc_deathisland_env_part_keep(NULL, 8u, 0u) != 0)
            return fail("DI env filter NULL/zero guard failed");
    }

    /* Shore distance field built from Death Island waves bounds only (not distant water). */
    {
        const float lo[2] = { PC_WATER_DI_SHORE_MIN_X, PC_WATER_DI_SHORE_MIN_Y };
        const float hi[2] = { PC_WATER_DI_SHORE_MAX_X, PC_WATER_DI_SHORE_MAX_Y };
        const float a[2] = { -10.0f, -75.0f }, b[2] = { 10.0f, -75.0f }, c[2] = { 0.0f, -65.0f };
        ocean_view_t view;

        if (!ocean_shore_begin(&shore, shore_buf, lo, hi))
            return fail("ocean_shore_begin failed on DI waves AABB");
        ocean_shore_mark(&shore, a, b, c);
        ocean_shore_finish(&shore);
        p.shore = &shore;

        /* Verify shore distance is ~0 on beach and rises well offshore. */
        if (ocean_shore_m(&shore, 0.0f, -72.0f) > 2.5f)
            return fail("DI shore distance not ~0 at beach triangle");
        if (ocean_shore_m(&shore, 0.0f, 80.0f) < 30.0f)
            return fail("DI shore distance did not rise offshore");

        sky.sea_z = eff_sea;
        view.eye[0] = 0.0f; view.eye[1] = -70.0f; view.eye[2] = 6.5f;
        view.right[0] = 1.0f; view.right[1] = 0.0f;
        view.pitch_down = 0.12f;
        view.tan_half_fov_x = 0.70020753821f;
        view.time = 4.25f;
        nv = ocean_water_build_p(&sky, &view, &p, grid, &cols, &rows);
        if (nv == 0u || nv > OCEAN_MAX_VERTS)
            return fail("DI ocean_water_build_p returned invalid vertex count");
        for (i = 0u; i < nv; ++i) {
            if (!isfinite(grid[i].x) || !isfinite(grid[i].y) || !isfinite(grid[i].z))
                return fail("DI ocean vertex non-finite");
            if (grid[i].u < 0.0f || grid[i].u > 1.0f || grid[i].v < 0.0f || grid[i].v > 1.0f)
                return fail("DI ocean vertex UV out of [0,1]");
        }
    }
    return 0;
}

static int test_gephyrophobia_planar_fog(void) {
    planarfog_plane_t plane;
    uint32_t region = 0u;
    planarfog_fog_t fog;
    planarfog_set_t set;
    planarfog_frame_t frame;
    const float cam[3] = { 0.0f, 0.0f, 2.0f };
    float p_above, p_shallow, p_deep, rgb[3];

    /* Build exact retail Gephyrophobia fog_plane[0] + fog[0]. */
    plane.n[0] = 0.0f; plane.n[1] = 0.0f; plane.n[2] = 1.0f;
    plane.d = PC_WATER_GEPHY_FOG_PLANE_Z;
    plane.region = 0u;
    fog.colour[0] = PC_WATER_GEPHY_FOG_R;
    fog.colour[1] = PC_WATER_GEPHY_FOG_G;
    fog.colour[2] = PC_WATER_GEPHY_FOG_B;
    fog.max_density = PC_WATER_GEPHY_FOG_MAX_DENSITY;
    fog.opaque_distance = PC_WATER_GEPHY_FOG_OPAQUE_DIST;
    fog.opaque_depth = PC_WATER_GEPHY_FOG_OPAQUE_DEPTH;
    fog.flags = 0u;
    fog.pad = 0u;
    memset(&set, 0, sizeof(set));
    set.plane_count = 1u; set.region_count = 1u; set.fog_count = 1u;
    set.planes = &plane; set.region_fog = &region; set.fogs = &fog;

    /* Retail cluster fog designator = 0x8000 (bit 15 set -> plane index 0). */
    if (!planarfog_select(&set, -32768, cam, 0.0f, 90.0f, 0.1f, &frame))
        return fail("Gephyrophobia planarfog_select returned 0");
    if (frame.mode != PLANARFOG_PLANE)
        return fail("Gephyrophobia fog should be PLANARFOG_PLANE");

    p_above = planarfog_density(&frame, 0.0f, 10.0f, -10.0f, 15.0f);
    p_shallow = planarfog_density(&frame, 0.0f, 10.0f, -28.0f, 32.0f);
    p_deep = planarfog_density(&frame, 0.0f, 10.0f, -60.0f, 65.0f);
    if (p_above > 1e-4f) return fail("Gephyrophobia fog must be 0 above z=-20.4493");
    if (!(p_shallow > 0.10f && p_shallow < 0.85f))
        return fail("Gephyrophobia shallow chasm fog density out of range");
    if (p_deep < 0.99f) return fail("Gephyrophobia deep chasm fog must saturate to 1.0");

    planarfog_colour(&frame, 40.0f, rgb);
    if (!(rgb[2] > rgb[1] && rgb[1] > rgb[0] && rgb[2] > 0.80f))
        return fail("Gephyrophobia fog colour is not glowing icy-blue");
    return 0;
}

static int test_timberland_flow(void) {
    pc_waterfall_frame_t wf0, wf1;
    pc_stream_frame_t st0, st1;
    float du0, dv0, du1, dv1;
    float rgb_bot[3], rgb_top[3];
    uint32_t argb_bot = 0, argb_top = 0, argb_b = 0;
    const float pos_bot[3] = { 13.5f, 50.8f, PC_WATER_TIMB_WF_Z_MIN };
    const float pos_top[3] = { 15.0f, 65.0f, PC_WATER_TIMB_WF_Z_MAX };
    const uint32_t baked_mid = 0xc0b0b8c0u;

    pc_timberland_waterfall_eval(0.0f, &wf0);
    pc_timberland_waterfall_eval(1.0f, &wf1);

    /* Fast layer scrolls -0.25/s -> fract(-0.25) = 0.75;
     * slow layer scrolls -0.125/s -> fract(-0.125) = 0.875. */
    pc_waterfall_baked_uv_offset(&wf1, 0, &du0, &dv0);
    pc_waterfall_baked_uv_offset(&wf1, 1, &du1, &dv1);
    if (!approx(du0, 0.0f, 1e-5f) || !approx(du1, 0.0f, 1e-5f))
        return fail("Timberland waterfall U scroll must be 0");
    if (!approx(dv0, 0.75f, 1e-4f))
        return fail("Timberland waterfall layer A dv at t=1s must be 0.75 (-0.25/s)");
    if (!approx(dv1, 0.375f, 1e-4f))
        return fail("Timberland waterfall layer B dv at t=1s must be fract(0.875 + 0.5) = 0.375");

    /* Bottom splash zone must brighten gently relative to upper crest;
     * layer B alpha < layer A. */
    pc_waterfall_baked_tint(&wf0, 0, pos_bot, baked_mid, 1.0f, rgb_bot, &argb_bot);
    pc_waterfall_baked_tint(&wf0, 0, pos_top, baked_mid, 1.0f, rgb_top, &argb_top);
    pc_waterfall_baked_tint(&wf0, 1, pos_bot, baked_mid, 1.0f, NULL, &argb_b);
    if (!(rgb_bot[2] > rgb_top[2] + 0.04f))
        return fail("Timberland waterfall bottom splash boost missing");
    if (!((argb_b >> 24) < (argb_bot >> 24) && (argb_b >> 24) > 120u))
        return fail("Timberland waterfall layer B alpha scaling unexpected");

    /* Legacy unscaled vertex scroll helper must still wrap cleanly. */
    {
        float u = 0, v = 0;
        uint32_t col = 0;
        pc_waterfall_vertex_scroll(&wf1, 0, pos_bot, 0.5f, 0.25f, 0.8f, &u, &v, &col);
        if (!approx(u, 0.5f, 1e-4f) || !approx(v, 0.25f * 2.0f + 0.5f + 0.75f, 1e-3f))
            return fail("pc_waterfall_vertex_scroll UV mismatch");
    }

    /* Stream: -6.0 s period -> -1/6 repeats/s. */
    pc_timberland_stream_eval(0.0f, &st0);
    pc_timberland_stream_eval(1.5f, &st1);
    pc_stream_baked_uv_offset(&st1, &du0, &dv0);
    if (!approx(du0, 0.0f, 1e-5f) || !approx(dv0, 0.75f, 1e-4f))
        return fail("Timberland stream dv at t=1.5s must be fract(-0.25) = 0.75");
    pc_stream_baked_tint(&st1, pos_bot, baked_mid, 1.0f, rgb_bot, &argb_bot);
    if ((argb_bot >> 24) == 0u || (argb_bot >> 24) > (baked_mid >> 24))
        return fail("Timberland stream baked tint must remain softly translucent");
    return 0;
}

static int test_icefields_sheen(void) {
    pc_ice_params_t ground, patches, caves;
    float sun[3], len, az, el;
    const float n_up[3] = { 0.0f, 0.0f, 1.0f };
    const float v_perp[3] = { 0.0f, 0.0f, 1.0f };
    const float v_graz[3] = { 0.99f, 0.0f, 0.141f };
    const float v_spec[3] = {
        -0.75950455f, 0.30685975f, 0.57357644f
    }; /* mirrors sun about +Z -> H == +Z */
    const float zero[3] = { 0.0f, 0.0f, 0.0f };
    const float n_down[3] = { 0.0f, 0.0f, -1.0f };
    pc_ice_sheen_t s_perp, s_graz, s_spec, s_zero;
    float gr = 0, gg = 0, gb = 0, gr_back = 0, gg_back = 0, gb_back = 0;

    pc_ice_params_get(PC_ICE_GROUND, &ground);
    pc_ice_params_get(PC_ICE_PATCHES, &patches);
    pc_ice_params_get(PC_ICE_CAVES, &caves);
    if (!approx(ground.perp_brightness, 0.50f, 1e-4f) ||
        !approx(ground.para_brightness, 0.60f, 1e-4f))
        return fail("Ice Fields ground_ice brightness mismatch");
    if (!approx(patches.perp_brightness, 0.30f, 1e-4f) ||
        !approx(patches.para_brightness, 0.30f, 1e-4f))
        return fail("Ice Fields ground_ice_patches brightness mismatch");
    if (!approx(caves.perp_brightness, 0.50f, 1e-4f) ||
        !approx(caves.para_brightness, 0.70f, 1e-4f))
        return fail("Ice Fields ice_caves brightness mismatch");

    pc_ice_sun_dir(sun);
    len = sqrtf(sun[0] * sun[0] + sun[1] * sun[1] + sun[2] * sun[2]);
    el = asinf(sun[2]) * 180.0f / 3.14159265f;
    az = atan2f(sun[1], sun[0]) * 180.0f / 3.14159265f;
    if (!approx(len, 1.0f, 1e-4f) || !approx(az, -22.0f, 0.05f) || !approx(el, 35.0f, 0.05f))
        return fail("Ice Fields sun dir mismatch");

    pc_ice_fresnel_sheen(&ground, n_up, v_perp, sun, &s_perp);
    pc_ice_fresnel_sheen(&ground, n_up, v_graz, sun, &s_graz);
    pc_ice_fresnel_sheen(&ground, n_up, v_spec, sun, &s_spec);
    pc_ice_fresnel_sheen(&ground, zero, zero, zero, &s_zero);

    if (!(s_graz.fresnel > s_perp.fresnel + 0.35f))
        return fail("Ice Fresnel did not rise strongly at grazing angle");
    if (!(s_spec.specular > 0.38f && s_spec.specular > s_perp.specular * 5.0f))
        return fail("Ice Blinn-Phong sun specular peak missing when H == N");
    if (!isfinite(s_zero.fresnel) || !isfinite(s_zero.specular))
        return fail("Ice Fresnel NaN on zero vectors");

    pc_ice_spec_glint(&ground, n_up, v_spec, sun, 1.0f, &gr, &gg, &gb);
    pc_ice_spec_glint(&ground, n_down, v_perp, sun, 1.0f, &gr_back, &gg_back, &gb_back);
    if (!(gr > 0.30f && gg > 0.30f && gb > 0.30f))
        return fail("pc_ice_spec_glint peak too weak");
    if (gr_back > 0.05f || gg_back > 0.05f || gb_back > 0.05f)
        return fail("pc_ice_spec_glint must not fire specular on backlit surfaces");
    return 0;
}

int main(void) {
    if (test_deathisland()) return 1;
    if (test_gephyrophobia_planar_fog()) return 1;
    if (test_timberland_flow()) return 1;
    if (test_icefields_sheen()) return 1;
    puts("pc_water_test: ok");
    return 0;
}
