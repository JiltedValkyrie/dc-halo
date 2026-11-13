/* Host test of src/atmofog.c (OpenCE atmospheric fog on the PVR fog table). Built by tests/test_depth_cues.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "atmofog.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)
#define NEAR(a, b, eps) (fabsf((a) - (b)) <= (eps))

int main(void) {
    /* the a10 sky tags (sky\space\space, sky\sky_x10\space_x10): outdoor opaque 0, indoor black, density 1, 1 to 120 wu */
    const atmofog_params_t a10_out[2] = { { { 0, 0, 0 }, 1.0f, 0.0f, 0.0f }, { { 0, 0, 0 }, 1.0f, 0.0f, 0.0f } };
    const atmofog_params_t a10_in[2] = { { { 0, 0, 0 }, 1.0f, 1.0f, 120.0f }, { { 0, 0, 0 }, 1.0f, 1.0f, 120.0f } };
    /* a30 skydusk: outdoor blue grey, density 0.5, 0 to 160; indoor purple, density 0.8, 1 to 120 */
    const atmofog_params_t a30_out[1] = { { { 0.3725f, 0.4039f, 0.5529f }, 0.5f, 0.0f, 160.0f } };
    const atmofog_params_t a30_in[1] = { { { 0.1961f, 0.1725f, 0.3294f }, 0.8f, 1.0f, 120.0f } };

    atmofog_params_t p;
    float d, s, m, table[ATMOFOG_TABLE], far;

    /* selection: a sky cluster uses its outdoor fog, a cluster without a sky sky 0's indoor fog, no skies no fog */
    CHECK(atmofog_select(1, 2, a10_out, a10_in, &p) && p.opaque == 0.0f, "a10 space cluster: outdoor, opaque 0");
    CHECK(!atmofog_resolve(&p, &d, &s, &m), "opaque 0 draws no fog");
    CHECK(atmofog_select(-1, 2, a10_out, a10_in, &p) && p.opaque == 120.0f && p.start == 1.0f, "a10 indoor: sky 0 indoor fog");
    CHECK(atmofog_select(5, 2, a10_out, a10_in, &p) && p.opaque == 120.0f, "sky index past the table: indoor");
    CHECK(!atmofog_select(-1, 0, a10_out, a10_in, &p) && p.opaque == 0.0f, "no skies: no fog");

    /* the linear term */
    atmofog_select(-1, 2, a10_out, a10_in, &p);
    CHECK(atmofog_density_at(&p, 0.5f) == 0.0f, "before start: clear");
    CHECK(NEAR(atmofog_density_at(&p, 60.5f), 0.5f, 1e-5f), "halfway: 0.5 (%g)", atmofog_density_at(&p, 60.5f));
    CHECK(atmofog_density_at(&p, 500.0f) == 1.0f, "past opaque: full");
    atmofog_select(0, 1, a30_out, a30_in, &p);
    CHECK(NEAR(atmofog_density_at(&p, 80.0f), 0.25f, 1e-5f), "a30 outdoor halfway: 0.5 x 0.5 (%g)", atmofog_density_at(&p, 80.0f));
    CHECK(NEAR(atmofog_density_at(&p, 1000.0f), 0.5f, 1e-6f), "a30 outdoor never past its maximum density");
    p.max_density = 0.0f;
    CHECK(atmofog_density_at(&p, 1000.0f) == 1.0f, "maximum density 0 reads as 1 (rasterizer_xbox.c:887)");
    p.max_density = 0.5f; p.start = 50.0f; p.opaque = 40.0f;
    CHECK(atmofog_resolve(&p, &d, &s, &m) && NEAR(m, 50.0001f, 1e-4f), "maximum distance never below start (%g)", m);

    /* the PVR table: entry 0 is the maximum distance, entry 128 1/256 of it; each entry is the linear term at its depth */
    CHECK(NEAR(atmofog_entry_depth(0, 120.0f), 120.0f, 1e-4f) && NEAR(atmofog_entry_depth(128, 256.0f), 1.0f, 1e-6f) &&
          NEAR(atmofog_entry_depth(16, 120.0f), 60.0f, 1e-4f), "entry depths");
    atmofog_select(-1, 2, a10_out, a10_in, &p);
    CHECK(atmofog_table(&p, table, &far) && far == 120.0f, "a10 indoor table, far depth 120");
    CHECK(table[0] == 1.0f && table[128] == 0.0f, "far entry full, near entry clear (%g %g)", table[0], table[128]);
    int monotonic = 1;
    for (int i = 1; i < ATMOFOG_TABLE; i++)
        if (table[i] > table[i - 1]) monotonic = 0;
    CHECK(monotonic, "density falls toward the eye");
    for (int i = 0; i < ATMOFOG_TABLE; i++) {
        float z = atmofog_entry_depth((unsigned)i, far);
        CHECK(NEAR(table[i], atmofog_density_at(&p, z), 1e-6f), "entry %d", i);
    }
    atmofog_select(1, 2, a10_out, a10_in, &p);
    float sentinel = table[5];
    CHECK(!atmofog_table(&p, table, &far) && table[5] == sentinel, "no fog: the table is left alone");

    /* draw distance clip (Dreamcast departure): a30 outdoor at 60% (clip 96) is opaque from 86.4 wu (90%), OpenCE's term before 57.6 wu */
    atmofog_select(0, 1, a30_out, a30_in, &p);
    CHECK(atmofog_table_clipped(&p, 96.0f, table, &far) && far == 160.0f, "a30 60%%: far depth stays the fog maximum (%g)", far);
    for (int i = 0; i < ATMOFOG_TABLE; i++) {
        float z = atmofog_entry_depth((unsigned)i, far);
        CHECK(NEAR(table[i], atmofog_density_clipped(&p, 96.0f, z), 1e-6f), "clipped entry %d", i);
        if (z <= 57.6f) CHECK(NEAR(table[i], atmofog_density_at(&p, z), 1e-6f), "before the ramp: OpenCE (entry %d)", i);
        if (z >= 86.4f) CHECK(table[i] == 1.0f, "from 90%% of the clip: opaque (entry %d %g)", i, table[i]);
    }
    CHECK(NEAR(atmofog_density_clipped(&p, 96.0f, 72.0f), 0.225f + 0.775f * 0.5f, 1e-5f), "halfway up the ramp");
    monotonic = 1;
    for (int i = 1; i < ATMOFOG_TABLE; i++)
        if (table[i] > table[i - 1]) monotonic = 0;
    CHECK(monotonic, "clipped density falls toward the eye");
    atmofog_select(-1, 2, a10_out, a10_in, &p);
    CHECK(atmofog_table_clipped(&p, 200.0f, table, &far) && far == 200.0f, "a clip past the fog maximum moves the far depth (%g)", far);
    float plain[ATMOFOG_TABLE], pfar;
    atmofog_select(0, 1, a30_out, a30_in, &p);
    atmofog_table(&p, plain, &pfar);
    atmofog_table_clipped(&p, 0.0f, table, &far);
    CHECK(far == pfar && !memcmp(plain, table, sizeof(plain)), "clip 0 is the OpenCE table");
    atmofog_select(1, 2, a10_out, a10_in, &p);
    CHECK(!atmofog_table_clipped(&p, 0.0f, table, &far), "no fog, no clip: no table");
    /* the real no-fog clusters (a10 sky 0 / 1, c20 sky 0, d40 sky 4) carry a black fog colour: level.c update_fog passes clip 0 for them
     * (fog_tinted), the ramp alone would fade rooms to black; the table below is for a tinted no-fog cluster */
    CHECK(p.color[0] == 0.0f && p.color[1] == 0.0f && p.color[2] == 0.0f, "a10 space cluster: no fog, black colour");
    /* no OpenCE fog but a clip (c20 outdoor, d40 sky 4): the ramp alone, so the cut is not a hard edge */
    CHECK(atmofog_table_clipped(&p, 96.0f, table, &far) && far == 96.0f, "no fog: the clip ramp alone (far %g)", far);
    for (unsigned i = 0; i < ATMOFOG_TABLE; i++) {
        float z = atmofog_entry_depth(i, far);
        CHECK(NEAR(table[i], atmofog_density_clipped(&p, 96.0f, z), 1e-6f), "no-fog ramp entry %d", i);
        if (z <= 57.6f) CHECK(table[i] == 0.0f, "no-fog ramp: clear before 60%% of the clip (entry %d)", i);
        if (z >= 86.4f) CHECK(table[i] == 1.0f, "no-fog ramp: solid from 90%% of the clip (entry %d)", i);
    }

    /* #312 the void scale: OpenCE's density where the clip ramp turns solid (90 % of the clip); c20's indoor fog (10 % blue, start 10, opaque 30) */
    atmofog_params_t c20_in = { { 0.06f, 0.07f, 0.53f }, 0.10f, 10.0f, 30.0f };
    CHECK(NEAR(atmofog_void_scale(&c20_in, 90.0f), 0.10f, 1e-6f), "c20 at 100%%: the fog's own 10%% (%g)", atmofog_void_scale(&c20_in, 90.0f));
    CHECK(NEAR(atmofog_void_scale(&c20_in, 27.0f), 0.10f * (24.3f - 10.0f) / 20.0f, 1e-6f), "c20 at 30%%: OpenCE's term at 24.3 wu");
    CHECK(atmofog_void_scale(&c20_in, 0.0f) == 1.0f, "no clip (cutscenes): the tag colour");
    atmofog_select(-1, 1, a30_out, a30_in, &p);
    CHECK(NEAR(atmofog_void_scale(&p, 160.0f), 0.8f, 1e-6f), "a30 indoors at 100%%: 0.8");
    atmofog_select(1, 2, a10_out, a10_in, &p);
    CHECK(atmofog_void_scale(&p, 96.0f) == 0.0f, "no OpenCE fog: the ramp fades to black");

    /* smoothing (scenario.c:1516-1549): a first frame or a jump of 15 wu or more takes the target whole; a short move steps toward it */
    atmofog_state_t st;
    memset(&st, 0, sizeof(st));
    float c0[3] = { 0, 0, 0 }, c1[3] = { 2, 0, 0 }, c2[3] = { 40, 0, 0 };
    atmofog_update(&st, &a30_out[0], c0);
    CHECK(st.valid && st.cur.opaque == 160.0f && st.cur.max_density == 0.5f, "first frame: whole");
    atmofog_update(&st, &a30_in[0], c0);
    CHECK(st.cur.opaque == 160.0f && st.cur.max_density == 0.5f, "a camera that does not move does not blend");
    atmofog_update(&st, &a30_in[0], c1);
    CHECK(NEAR(st.cur.opaque, 158.0f, 1e-4f) && NEAR(st.cur.start, 1.0f, 1e-6f), "start / opaque move by the distance (%g %g)", st.cur.start, st.cur.opaque);
    CHECK(NEAR(st.cur.max_density, 0.6f, 1e-5f) && NEAR(st.cur.color[0], 0.3725f - 0.1f, 1e-5f), "density / colour move by 0.05 x distance (%g)", st.cur.max_density);
    atmofog_update(&st, &a30_in[0], c2);
    CHECK(st.cur.opaque == 120.0f && st.cur.max_density == 0.8f, "a 38 wu jump: whole");
    atmofog_update(&st, &a10_out[0], c2);
    CHECK(st.cur.opaque == 0.0f, "an opaque 0 target is taken whole");

    if (failures) {
        printf("%d failures\n", failures);
        return 1;
    }
    puts("atmofog_test: ok");
    return 0;
}
