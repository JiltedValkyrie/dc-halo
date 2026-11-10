/* Host test of src/gallery.h (DREAMCAST MAGIC, the extras model viewer): catalog, map pick, the pivot camera (orbit, pan clamp, focus / reset glide,
 * dolly stop and lens), the adaptive near plane, the reticle ray, the mip bias, backdrops, the HUD toggle and the video profile. Built by
 * tests/test_gallery.py with menu.c, controls.c and map.c. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "gallery.h"
#include "gallery_ui.h"
#include "gallery_ui.h"
#include "map.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

static float dist3(shz_vec3_t a, shz_vec3_t b) { shz_vec3_t d = shz_vec3_sub(a, b); return sqrtf(shz_vec3_dot(d, d)); }

/* A wall at x = +wall_x across y, z in [-1, 1], two triangles; the eye on the -x side looking +x. The reticle ray's hit is the surface distance. */
static float wall_surface(shz_vec3_t eye, shz_vec3_t dir, float wall_x) {
    const shz_vec3_t a = shz_vec3_init(wall_x, -1, -1), b = shz_vec3_init(wall_x, 1, -1), c = shz_vec3_init(wall_x, 1, 1), d = shz_vec3_init(wall_x, -1, 1);
    float t = gallery_ray_triangle(eye, dir, a, b, c);
    if (t < 0.0f) t = gallery_ray_triangle(eye, dir, a, c, d);
    return t;
}

int main(void) {
    /* catalog: every tab has entries, ENEMY's sub-tabs too, no entry without a map, no tab over GALLERY_TAB_MAX */
    uint16_t list[GALLERY_TAB_MAX];
    unsigned total = 0;
    for (unsigned t = 0; t < GALLERY_TABS; t++) {
        const unsigned subs = t == GALLERY_TAB_ENEMY ? GALLERY_SUBS : 1;
        for (unsigned s = 0; s < subs; s++) {
            unsigned n = gallery_tab_entries(t, s, list, GALLERY_TAB_MAX);
            CHECK(n > 0 && n < GALLERY_TAB_MAX, "tab %u sub %u: %u entries", t, s, n);
            total += n;
        }
    }
    CHECK(total == GALLERY_ENTRIES, "every entry in one tab: %u of %u", total, (unsigned)GALLERY_ENTRIES);
    unsigned cortanas = 0;
    for (unsigned i = 0; i < GALLERY_ENTRIES; i++) {
        const gallery_entry_t *e = &gallery_catalog[i];
        CHECK((e->maps || gallery_entry_pak_only(i)) && !(e->maps >> MAP_COUNT), "%s maps", e->label);   /* the Halo 2 egg and the female marines are on no map: built into gallery.pak */
        CHECK(!e->alt == !e->alt_maps, "%s alt", e->label);
        CHECK(e->tab == GALLERY_TAB_ENEMY || e->sub == 0, "%s sub", e->label);
        CHECK(strlen(e->label) < 24, "%s label width", e->label);
        if (strstr(e->tag, "cortana\\")) cortanas++;
    }
    {   /* the egg: the last HEROES row, one only, blank until revealed, then its own name; no other entry is blank */
        unsigned eggs = 0, last_hero = 0;
        for (unsigned i = 0; i < GALLERY_ENTRIES; i++) {
            if (gallery_entry_is_egg(i)) {
                eggs++;
                CHECK(gallery_catalog[i].tab == GALLERY_TAB_HEROES && !strcmp(gallery_entry_label(i, 0), "") && !strcmp(gallery_entry_label(i, 1), "MASTER CHIEF (HALO 2)"), "the egg's label");
            } else CHECK(!strcmp(gallery_entry_label(i, 0), gallery_catalog[i].label), "%s keeps its label", gallery_catalog[i].label);
            if (gallery_catalog[i].tab == GALLERY_TAB_HEROES) last_hero = i;
        }
        CHECK(eggs == 1 && gallery_entry_is_egg(last_hero), "one egg, the last of the HEROES list");
        CHECK(!gallery_entry_is_egg((unsigned)GALLERY_ENTRIES) && !gallery_entry_is_egg(0), "lookup bounds");
    }
    CHECK(cortanas == 1, "one Cortana entry (the Halo 2 model, user ruling 2026-10-22): %u", cortanas);

    /* map pick: the open map when it holds the model, else the first; alt only where the main tag is not */
    const gallery_entry_t chief = { 0, 0, "C", "a", NULL, 0x3ffu, 0 }, cortana = { 0, 0, "K", "a", "b", 0x201u, 0x090u };
    int alt = 9;
    CHECK(gallery_pick_map(&chief, 0x01fu, 3, &alt) == 3 && alt == 0, "open map kept");
    CHECK(gallery_pick_map(&chief, 0x01fu, -1, &alt) == 0, "first map");
    CHECK(gallery_pick_map(&chief, 0x3e0u, -1, &alt) == 5, "disc 2 first map");
    CHECK(gallery_pick_map(&cortana, 0x01fu, -1, &alt) == 0 && alt == 0, "disc 1 Cortana: a10");
    CHECK(gallery_pick_map(&cortana, 0x01fu, 4, &alt) == 4 && alt == 1, "b40 open: her other tag there");
    CHECK(gallery_pick_map(&cortana, 0x3e0u, -1, &alt) == 7 && alt == 1, "disc 2: c40 first");
    CHECK(gallery_pick_map(&cortana, 0x002u, -1, &alt) == -1, "not on this disc");

    /* the camera on a 2 x 2 x 2 box */
    const float lo[3] = { -1, -1, -1 }, hi[3] = { 1, 1, 1 };
    gallery_cam_t c;
    gallery_cam_reset(&c, lo, hi);
    CHECK(c.fov == GALLERY_FOV_WIDE && c.dist > c.radius && c.dist <= gallery_dist_max(&c), "opening view %f", c.dist);
    /* orbit 360 degrees about an off-centre pivot returns the same view: no drift */
    c.pivot[0] = 0.5f; c.pivot[1] = -0.3f; c.pivot[2] = 0.2f;
    const shz_vec3_t eye0 = gallery_eye(&c);
    const float rate_dt = GALLERY_ORBIT_RATE * 0.01f;
    const int steps = (int)(6.2831853f / rate_dt + 0.5f);
    for (int i = 0; i < steps; i++) gallery_cam_step(&c, 1.0f, 0, 0, 0, 0, -1.0f, 0.01f);
    CHECK(dist3(gallery_eye(&c), eye0) < 0.05f * c.dist && fabsf(c.pivot[0] - 0.5f) < 1e-6f, "360 orbit: same eye (%f off), pivot kept", dist3(gallery_eye(&c), eye0));
    /* the pivot clamp: the box grown by the margin, both ways */
    for (int i = 0; i < 400; i++) gallery_cam_step(&c, 0, 0, 1.0f, 1.0f, 0, -1.0f, 0.1f);
    for (int k = 0; k < 3; k++) CHECK(c.pivot[k] <= hi[k] + GALLERY_PIVOT_MARGIN * c.radius + 1e-4f && c.pivot[k] >= lo[k] - GALLERY_PIVOT_MARGIN * c.radius - 1e-4f, "pivot %d clamped %f", k, c.pivot[k]);
    for (int i = 0; i < 800; i++) gallery_cam_step(&c, 0, 0, -1.0f, -1.0f, 0, -1.0f, 0.1f);
    for (int k = 0; k < 3; k++) CHECK(c.pivot[k] >= lo[k] - GALLERY_PIVOT_MARGIN * c.radius - 1e-4f, "pivot %d clamped low %f", k, c.pivot[k]);
    /* pitch never over the pole */
    for (int i = 0; i < 400; i++) gallery_cam_step(&c, 0, 1.0f, 0, 0, 0, -1.0f, 0.1f);
    CHECK(c.pitch <= GALLERY_PITCH_MAX + 1e-6f, "pitch %f", c.pitch);

    /* the dolly toward a wall: it stops GALLERY_SURFACE_MIN from it, then the lens narrows to GALLERY_FOV_NARROW; zoom out widens it first */
    gallery_cam_reset(&c, lo, hi);
    c.yaw = 0.0f; c.pitch = 0.0f; c.dist = 3.0f;   /* looking +x at the pivot (0, 0, 0), the eye at x = -3 */
    const float wall_x = -0.5f;
    for (int i = 0; i < 2000; i++) {
        const float s = wall_surface(gallery_eye(&c), gallery_forward(&c), wall_x);
        gallery_cam_step(&c, 0, 0, 0, 0, 1, s, 0.02f);
        const float after = wall_surface(gallery_eye(&c), gallery_forward(&c), wall_x);
        CHECK(after >= GALLERY_SURFACE_MIN - 1e-4f, "never into the mesh: %f at step %d", after, i);
        if (after < GALLERY_SURFACE_MIN - 1e-4f) break;
        /* the near plane stays in front of the surface: a facing triangle crossing it is clipped, not dropped */
        CHECK(gallery_near_plane(after) < after, "near %f in front of %f", gallery_near_plane(after), after);
    }
    CHECK(fabsf(wall_surface(gallery_eye(&c), gallery_forward(&c), wall_x) - GALLERY_SURFACE_MIN) < 2e-3f, "stopped at the surface margin");
    CHECK(c.fov <= GALLERY_FOV_NARROW + 1e-5f, "then the lens: %f rad", c.fov);
    const float dist_close = c.dist;
    for (int i = 0; i < 400; i++) gallery_cam_step(&c, 0, 0, 0, 0, -1, wall_surface(gallery_eye(&c), gallery_forward(&c), wall_x), 0.02f);
    CHECK(c.fov == GALLERY_FOV_WIDE && c.dist > dist_close, "zoom out: the lens first, then the dolly");
    /* the zoom speed follows the surface: from far it moves a lot, near it moves little */
    gallery_cam_reset(&c, lo, hi);
    c.yaw = 0.0f; c.pitch = 0.0f; c.dist = 3.0f;
    float before = c.dist;
    gallery_cam_step(&c, 0, 0, 0, 0, 1, wall_surface(gallery_eye(&c), gallery_forward(&c), wall_x), 0.02f);
    const float far_step = before - c.dist;
    c.dist = 0.56f; before = c.dist;
    gallery_cam_step(&c, 0, 0, 0, 0, 1, wall_surface(gallery_eye(&c), gallery_forward(&c), wall_x), 0.02f);
    CHECK(far_step > 20.0f * (before - c.dist) && before > c.dist, "zoom speed by the surface: %f far, %f near", far_step, before - c.dist);

    /* focus: the pivot glides to the surface in GALLERY_GLIDE with the eye still; reset back to the centre */
    gallery_cam_reset(&c, lo, hi);
    c.yaw = 0.0f; c.pitch = 0.0f; c.dist = 3.0f;
    const shz_vec3_t e1 = gallery_eye(&c);
    const float hit = wall_surface(e1, gallery_forward(&c), wall_x);
    const shz_vec3_t p = shz_vec3_add(e1, shz_vec3_scale(gallery_forward(&c), hit));
    const float to[3] = { p.x, p.y, p.z };
    gallery_glide_to(&c, to);
    for (int i = 0; i < 20 && c.glide_t < GALLERY_GLIDE; i++) {
        gallery_cam_step(&c, 1.0f, 1.0f, 1.0f, 0, 1, hit, 0.02f);   /* input is ignored during a glide */
        CHECK(dist3(gallery_eye(&c), e1) < 1e-3f, "eye still during the glide (%d)", i);
    }
    CHECK(fabsf(c.pivot[0] - wall_x) < 1e-3f && fabsf(c.dist - hit) < 1e-3f, "focus landed on the surface");
    const float centre[3] = { 0.3f, 0.2f, 0.1f };
    gallery_glide_to(&c, centre);
    for (int i = 0; i < 20; i++) gallery_cam_step(&c, 0, 0, 0, 0, 0, -1.0f, 0.02f);
    CHECK(dist3(gallery_eye(&c), e1) < 1e-4f, "reset glide: the eye still (%f off)", dist3(gallery_eye(&c), e1));
    CHECK(dist3(shz_vec3_init(c.pivot[0], c.pivot[1], c.pivot[2]), shz_vec3_init(0.3f, 0.2f, 0.1f)) < 0.012f * c.dist, "reset glide: the pivot within the trig error of the target");

    /* the near plane table */
    CHECK(gallery_near_plane(-1.0f) == GALLERY_NEAR_MAX, "unknown: the game's near");
    CHECK(gallery_near_plane(10.0f) == GALLERY_NEAR_MAX, "far: the game's near");
    CHECK(gallery_near_plane(0.02f) == 0.01f, "0.02 wu: 0.01");
    CHECK(gallery_near_plane(0.001f) == GALLERY_NEAR_MIN, "floor");
    for (float d = 0.005f; d < 2.0f; d *= 1.3f) CHECK(gallery_near_plane(d) < d, "near %f < surface %f", gallery_near_plane(d), d);

    /* the ray: both faces, misses outside, behind the eye is no hit */
    const shz_vec3_t o = shz_vec3_init(-3, 0, 0), fx = shz_vec3_init(1, 0, 0);
    CHECK(fabsf(wall_surface(o, fx, 0.0f) - 3.0f) < 1e-5f, "wall hit at 3");
    CHECK(wall_surface(o, shz_vec3_init(-1, 0, 0), 0.0f) < 0.0f, "behind: miss");
    CHECK(wall_surface(shz_vec3_init(-3, 2, 0), fx, 0.0f) < 0.0f, "beside: miss");
    CHECK(fabsf(wall_surface(shz_vec3_init(3, 0, 0), shz_vec3_init(-1, 0, 0), 0.0f) - 3.0f) < 1e-5f, "back face hit too");

    /* mip bias: normal up close, never sharper than 0.75, inside the 4 bit field */
    CHECK(gallery_mip_bias(0.0f) == GALLERY_BIAS_NORMAL && gallery_mip_bias(0.5f) == 4, "near normal");
    for (float d = 0.0f; d < 100.0f; d += 0.25f) {
        unsigned b = gallery_mip_bias(d);
        CHECK(b >= 3 && b <= 4, "bias %u at %f", b, d);
    }
    CHECK(gallery_mode2_bias(0xFFFFFFFFu, 3) == 0xFFFFF3FFu && gallery_mode2_bias(0, 4) == 0x400u, "mode2 bits 11:8");

    /* backdrops: grey always, a missing one skipped both ways */
    CHECK(gallery_back_step(GALLERY_BACK_GREY, 1, 0) == GALLERY_BACK_BRICK_RED, "the gradients are always there");
    CHECK(gallery_back_step(GALLERY_BACK_STUDIO, 1, 1u << GALLERY_BACK_SKY) == GALLERY_BACK_SKY, "wraps past a missing space to the sky");
    CHECK(gallery_back_step(GALLERY_BACK_DARK_GREY, -1, 1u << GALLERY_BACK_SPACE) == GALLERY_BACK_SPACE, "back from the first gradient past a missing sky to the space");
    CHECK(gallery_back_step(GALLERY_BACK_SKY, 1, 3) == GALLERY_BACK_DARK_GREY, "SPACE, SKY, then DARK GREY the first gradient");
    CHECK(gallery_back_step(GALLERY_BACK_STUDIO, 1, 0) == GALLERY_BACK_DARK_GREY, "no space or sky: the gradients loop");
    for (int b = 0; b < GALLERY_BACKS; b++) CHECK(gallery_back_names[b] && gallery_back_names[b][0], "backdrop %d has a name", b);
    for (int b = GALLERY_FIRST_GRADIENT; b < GALLERY_BACKS; b++) {   /* each gradient: three colours, a horizon inside the screen, the endpoints exact */
        const gallery_gradient_t *g = gallery_back_gradient(b);
        CHECK(g && g->top && g->horizon && g->bottom && g->horizon_at > 0.3f && g->horizon_at < 0.8f, "gradient %d defined", b);
        CHECK(gallery_gradient_at(g, 0.0f) == g->top && gallery_gradient_at(g, g->horizon_at) == g->horizon && gallery_gradient_at(g, 1.0f) == g->bottom, "gradient %d endpoints", b);
        uint32_t last = gallery_gradient_at(g, 0.0f);   /* smooth: no channel jumps more than a few levels between 64 steps of the height */
        for (int i = 1; i <= 64; i++) {
            const uint32_t now = gallery_gradient_at(g, (float)i / 64.0f);
            for (int sh = 16; sh >= 0; sh -= 8) { const int d = (int)((now >> sh) & 255u) - (int)((last >> sh) & 255u); CHECK(d > -12 && d < 12, "gradient %d steps smoothly (%d)", b, d); }
            last = now;
        }
    }
    CHECK(gallery_back_gradient(GALLERY_BACK_SPACE) == NULL && gallery_back_gradient(GALLERY_BACK_SKY) == NULL, "space and sky are not gradients");
    CHECK(gallery_gradient_at(&gallery_gradients[GALLERY_BACK_GREY], 0.5f) == 0x565b60, "the old grey ramp's middle");
    /* KEY SWEEP (user 2026-10-24): the third LIGHTS value; the key swings wide about where it was put, still when off, never under the floor limit */
    {
        CHECK(GALLERY_LIGHTS_MODES == 3 && gallery_lights_step(GALLERY_LIGHTS_SUN, 1) == GALLERY_LIGHTS_KEY_SWEEP && gallery_lights_step(GALLERY_LIGHTS_KEY_SWEEP, 1) == GALLERY_LIGHTS_KEY_FILL &&
              gallery_lights_step(GALLERY_LIGHTS_KEY_FILL, -1) == GALLERY_LIGHTS_KEY_SWEEP, "LIGHTS: KEY + FILL, SUN, KEY SWEEP, round");
        CHECK(GALLERY_LIGHTS_USE_KEY(GALLERY_LIGHTS_KEY_FILL) && GALLERY_LIGHTS_USE_KEY(GALLERY_LIGHTS_KEY_SWEEP) && !GALLERY_LIGHTS_USE_KEY(GALLERY_LIGHTS_SUN), "the sweep is lit by the key and the fill");
        const gallery_key_t base = { 0.5f, 0.9f };
        const gallery_key_t off = gallery_key_swayed(&base, 0, 3.0f);
        CHECK(off.az == base.az && off.el == base.el, "sweep off: the key is where it was put");
        float az_lo = 9, az_hi = -9, el_lo = 9, el_hi = -9;
        for (float t = 0.0f; t < 40.0f; t += 0.05f) {
            const gallery_key_t k = gallery_key_swayed(&base, 1, t);
            CHECK(k.el >= GALLERY_KEY_EL_MIN - 1e-5f && k.el <= GALLERY_KEY_EL_MAX + 1e-5f, "the swept elevation stays above the floor (%f)", k.el);
            float d = k.az - base.az;
            while (d > 3.14159265f) d -= 6.2831853f;
            while (d < -3.14159265f) d += 6.2831853f;
            if (d < az_lo) az_lo = d;
            if (d > az_hi) az_hi = d;
            if (k.el < el_lo) el_lo = k.el;
            if (k.el > el_hi) el_hi = k.el;
        }
        CHECK(az_hi > 1.15f && az_lo < -1.15f, "the azimuth swings wide, about +-70 degrees (%f .. %f)", az_lo, az_hi);
        CHECK(el_hi - el_lo > 0.7f, "and the elevation swings too (%f .. %f)", el_lo, el_hi);
        const gallery_key_t a = gallery_key_swayed(&base, 1, 0.0f), b = gallery_key_swayed(&base, 1, 2.5f);
        CHECK(fabsf(a.az - b.az) > 0.1f, "it moves with time");
    }
    /* a sky per map: its slot, the stepping skips the maps without one */
    CHECK(gallery_back_sky_map(GALLERY_BACK_SKY + 9) == 9 && gallery_back_sky_map(GALLERY_BACK_SPACE) == -1 && gallery_back_sky_map(GALLERY_BACK_GREY) == -1, "sky slots");
    CHECK(gallery_back_step(GALLERY_BACK_SPACE, 1, (1u << GALLERY_BACK_SPACE) | (1u << (GALLERY_BACK_SKY + 1)) | (1u << (GALLERY_BACK_SKY + 9))) == GALLERY_BACK_SKY + 1, "space to a30's sky");
    CHECK(gallery_back_step(GALLERY_BACK_SKY + 1, 1, (1u << (GALLERY_BACK_SKY + 1)) | (1u << (GALLERY_BACK_SKY + 9))) == GALLERY_BACK_SKY + 9, "past the maps without a sky to d40's");
    /* the MATCHING floor: d40's tan kept, a black sky lifted to grey, a dark one lifted with its hue */
    {
        float out[3];
        const float tan[3] = { 140 / 255.0f, 125 / 255.0f, 115 / 255.0f }, black[3] = { 0, 0, 0 }, dark[3] = { 22 / 255.0f, 22 / 255.0f, 39 / 255.0f };
        gallery_floor_match(tan, out);
        CHECK(fabsf(out[0] - tan[0]) < 1e-6f && fabsf(out[2] - tan[2]) < 1e-6f, "tan kept");
        gallery_floor_match(black, out);
        CHECK(out[0] == GALLERY_FLOOR_MATCH_MIN && out[1] == GALLERY_FLOOR_MATCH_MIN && out[2] == GALLERY_FLOOR_MATCH_MIN, "black is grey");
        gallery_floor_match(dark, out);
        CHECK(fabsf(out[2] - GALLERY_FLOOR_MATCH_MIN) < 1e-5f && out[0] < out[2], "dark lifted, hue kept");
    }
    for (int f = 0; f < GALLERY_FLOORS; f++) CHECK(gallery_floor_names[f] && gallery_floor_names[f][0], "floor %d has a name", f);

    /* the texture rule: the largest picture of a tag wins, the hero512 twin is an alternative of index 0 only, a tie goes to the longer mip chain */
    {
        const gallery_tex_t pak[] = {
            { 7, 0, 8, 128, 0 },                                   /* 0: the chief's baked map */
            { 7, GALLERY_ALT_DATA_INDEX, 10, 512, 0 },             /* 1: its 512 px twin */
            { 7, 0x90, 9, 1024, 0 },                               /* 2: a derived picture of the tag (not an alternative) */
            { 8, 0, 1, 512, 128 },                                 /* 3: a rectangle */
            { 8, 0, 1, 256, 256 },                                 /* 4: the same pixel count (65536) and mips as 3: the first stays */
            { 9, 0, 1, 256, 0 }, { 9, 0, 6, 256, 0 },              /* 5, 6: a tie in size, the longer chain */
            { 10, 3, 4, 64, 0 }, { 10, GALLERY_ALT_DATA_INDEX, 7, 512, 0 },   /* 7, 8: index 3 is its own picture: the twin is not its alternative */
        };
        unsigned alts = 0;
        CHECK(gallery_best_texture(pak, 9, 7, 0, &alts) == 1 && alts == 2, "512 twin beats the baked map (%u candidates)", alts);
        CHECK(gallery_best_texture(pak, 9, 8, 0, &alts) == 3 && alts == 2, "equal pixels: the first");
        CHECK(gallery_best_texture(pak, 9, 9, 0, &alts) == 6 && alts == 2, "a tie: the longer mip chain");
        CHECK(gallery_best_texture(pak, 9, 10, 3, &alts) == 7 && alts == 1, "a numbered bitmap keeps its own index");
        CHECK(gallery_best_texture(pak, 9, 99, 0, &alts) == -1 && alts == 0, "no such tag");
        CHECK(gallery_best_texture(pak, 9, 7, 0x90, &alts) == 2, "a derived index selects itself");
    }

    /* the VMUs: the text on the first, the Halo screen on every other */
    CHECK(gallery_vmu_role(0) == GALLERY_VMU_TEXT && gallery_vmu_role(1) == GALLERY_VMU_LOGO && gallery_vmu_role(2) == GALLERY_VMU_LOGO && gallery_vmu_role(7) == GALLERY_VMU_LOGO,
          "vmu roles");

    /* TURN MODEL: the slide is bounded and eases home, held or not */
    {
        float slide[2] = { 5.0f, 0.0f };
        gallery_slide_limit(slide, 1.0f, 1, 0.016f);
        CHECK(fabsf(slide[0] - GALLERY_SLIDE_MAX) < 1e-5f && slide[1] == 0.0f, "slide limit while held (%f)", slide[0]);
        for (int i = 0; i < 20; i++) gallery_slide_limit(slide, 1.0f, 1, 0.016f);
        CHECK(fabsf(slide[0] - GALLERY_SLIDE_MAX) < 1e-5f, "held: stays");
        for (int i = 0; i < 200; i++) gallery_slide_limit(slide, 1.0f, 0, 0.016f);
        CHECK(slide[0] == 0.0f && slide[1] == 0.0f, "let go: back at the centre (%f)", slide[0]);
        float diag[2] = { 3.0f, 4.0f };
        gallery_slide_limit(diag, 2.0f, 1, 0.016f);
        CHECK(fabsf(sqrtf(diag[0] * diag[0] + diag[1] * diag[1]) - GALLERY_SLIDE_MAX * 2.0f) < 1e-4f && fabsf(diag[0] / diag[1] - 0.75f) < 1e-4f, "diagonal clamp keeps the direction");
    }

    /* the HUD panel: focus, tabs, dropdown, play / pause, reset, value rows */
    {
        gallery_ui_t ui;
        gallery_ui_reset(&ui);
        int rows[GUI_ROWS];
        CHECK(ui.visible && !ui.focus && ui.tab == GUI_TAB_PLAY, "starts visible, camera has the focus, on the PLAY tab");
        CHECK(gallery_ui_rows(&ui, 1, rows) == 5 && rows[0] == GUI_ROW_ANIM && rows[1] == GUI_ROW_PLAY && rows[2] == GUI_ROW_RESET && rows[3] == GUI_ROW_STEP && rows[4] == GUI_ROW_SPEED, "the PLAY tab's rows");
        gallery_ui_start(&ui);
        CHECK(ui.focus, "START focuses the panel");
        gallery_ui_start(&ui);
        CHECK(!ui.focus && ui.visible, "START again: the camera, the panel stays");
        gallery_ui_hud_toggle(&ui);
        CHECK(!ui.visible && !ui.focus, "the HUD toggle hides the whole panel");
        gallery_ui_start(&ui);
        CHECK(ui.visible && ui.focus, "START with the HUD hidden shows it first and focuses it");
        gallery_ui_hud_toggle(&ui);
        CHECK(!ui.visible && !ui.focus && !ui.dd_open, "hiding hands the focus back");

        gallery_ui_reset(&ui);
        ui.focus = 1;
        gallery_ui_event_t ev = gallery_ui_nav(&ui, INPUT_DOWN, 12, 1, 1);   /* PLAY */
        CHECK(ev.act == GUI_NONE && ui.row == 1, "down moves");
        ev = gallery_ui_nav(&ui, INPUT_ACCEPT, 12, 1, 1);
        CHECK(ev.act == GUI_TOGGLE_PLAY, "A on PLAY / PAUSE");
        ev = gallery_ui_nav(&ui, INPUT_DOWN, 12, 1, 1);
        CHECK(gallery_ui_nav(&ui, INPUT_ACCEPT, 12, 1, 1).act == GUI_RESET && ev.act == GUI_NONE, "A on RESET");
        gallery_ui_nav(&ui, INPUT_DOWN, 12, 1, 1);   /* STEP */
        CHECK(gallery_ui_nav(&ui, INPUT_RIGHT, 12, 1, 1).act == GUI_STEP, "right on STEP");
        ev = gallery_ui_nav(&ui, INPUT_LEFT, 12, 1, 1);
        CHECK(ev.act == GUI_STEP && ev.value == -1, "left on STEP steps back");
        gallery_ui_nav(&ui, INPUT_DOWN, 12, 1, 1);   /* SPEED */
        CHECK(gallery_ui_nav(&ui, INPUT_RIGHT, 12, 1, 1).act == GUI_SPEED, "right on SPEED");
        CHECK(gallery_ui_nav(&ui, INPUT_DOWN, 12, 1, 1).act == GUI_NONE && ui.row == 0, "down from the last row wraps to ANIMATION");
        CHECK(gallery_ui_nav(&ui, INPUT_UP, 12, 1, 1).act == GUI_NONE && ui.row == 4, "up from the top wraps to SPEED");
        CHECK(gallery_ui_nav(&ui, INPUT_BACK, 12, 1, 1).act == GUI_NONE && !ui.focus, "B gives the focus back");

        /* the dropdown: opens on the current entry, scrolls under the window, wraps, picks on A, closes on B */
        gallery_ui_reset(&ui);
        ui.focus = 1;
        CHECK(gallery_ui_nav(&ui, INPUT_ACCEPT, 1, 0, 1).act == GUI_NONE && !ui.dd_open, "a model with no animations: nothing to open");
        gallery_ui_nav(&ui, INPUT_ACCEPT, 20, 9, 1);
        CHECK(ui.dd_open && ui.dd_cursor == 9 && ui.dd_first <= 9 && ui.dd_first + GUI_DROPDOWN_ROWS > 9, "opens on the playing entry, in the window (%d, %d)", ui.dd_cursor, ui.dd_first);
        for (int i = 0; i < 30; i++) {
            gallery_ui_nav(&ui, INPUT_DOWN, 20, 9, 1);
            CHECK(ui.dd_cursor >= ui.dd_first && ui.dd_cursor < ui.dd_first + GUI_DROPDOWN_ROWS && ui.dd_first >= 0 && ui.dd_first + GUI_DROPDOWN_ROWS <= 20,
                  "window follows the cursor (%d, %d)", ui.dd_cursor, ui.dd_first);
        }
        CHECK(ui.dd_cursor == (9 + 30) % 20, "30 downs wrap the 20 entries");
        gallery_ui_nav(&ui, INPUT_UP, 20, 9, 1);
        CHECK(gallery_ui_dd_more_above(&ui) == (ui.dd_first > 0) && gallery_ui_dd_more_below(&ui, 20) == (ui.dd_first + GUI_DROPDOWN_ROWS < 20), "fade cues");
        ev = gallery_ui_nav(&ui, INPUT_ACCEPT, 20, 9, 1);
        CHECK(ev.act == GUI_PICK_ANIM && ev.value == ui.dd_cursor && !ui.dd_open, "A picks the entry and closes");
        gallery_ui_nav(&ui, INPUT_ACCEPT, 20, 9, 1);
        gallery_ui_nav(&ui, INPUT_BACK, 20, 9, 1);
        CHECK(!ui.dd_open && ui.focus, "B closes the dropdown only");
        gallery_ui_nav(&ui, INPUT_ACCEPT, 20, 9, 1);
        gallery_ui_start(&ui);
        CHECK(!ui.focus && !ui.dd_open, "START with the dropdown open closes it and gives the focus back");

        /* the tabs: L / R (INPUT_TAB_PREV / NEXT) switch, wrapping, the cursor back on the first row; the rows are the current tab's only */
        gallery_ui_reset(&ui);
        ui.focus = 1;
        ui.row = 3;
        CHECK(gallery_ui_nav(&ui, INPUT_TAB_NEXT, 5, 1, 1).act == GUI_NONE && ui.tab == GUI_TAB_VIEW && ui.row == 0, "R: the VIEW tab, the cursor on top");
        CHECK(gallery_ui_rows(&ui, 1, rows) == 4 && rows[0] == GUI_ROW_STICKS && rows[1] == GUI_ROW_BACKDROP && rows[2] == GUI_ROW_FLOOR && rows[3] == GUI_ROW_CAMERA, "VIEW: STICKS, BACKDROP, FLOOR, CAMERA");
        gallery_ui_nav(&ui, INPUT_TAB_PREV, 5, 1, 1);
        CHECK(ui.tab == GUI_TAB_PLAY, "L goes back");
        gallery_ui_nav(&ui, INPUT_TAB_PREV, 5, 1, 1);
        CHECK(ui.tab == GUI_TAB_MORE, "L from the first tab wraps to the last");
        gallery_ui_nav(&ui, INPUT_TAB_NEXT, 5, 1, 1);
        CHECK(ui.tab == GUI_TAB_PLAY, "R from the last wraps to the first");
        for (int t = 0; t < GUI_TABS; t++) {
            ui.tab = t;
            const int n = gallery_ui_rows(&ui, 2, rows);
            ui.has_bump = ui.has_detail = 1; ui.variants = 3;
            const int most = gallery_ui_rows(&ui, 2, rows);
            ui.has_bump = ui.has_detail = 0; ui.variants = 0;
            CHECK((n >= 1 || t == GUI_TAB_MODEL) && most >= 1 && most <= 5, "tab %d holds 1 to 5 rows (%d, %d): the panel stays short (MODEL has none on a plain model)", t, n, most);
        }
        {   /* a plain model has no MODEL tab: the strip and L / R leave it out, a panel standing on it falls back to PLAY */
            int tabs[GUI_TABS];
            gallery_ui_reset(&ui);
            ui.focus = 1;
            CHECK(gallery_ui_tabs(&ui, tabs) == 4 && tabs[0] == GUI_TAB_PLAY && tabs[2] == GUI_TAB_LIGHT && tabs[3] == GUI_TAB_MORE, "a plain model: PLAY, VIEW, LIGHT, MORE (no MODEL, no Cortana, sword or bridge tabs)");
            ui.tab = GUI_TAB_LIGHT;
            gallery_ui_nav(&ui, INPUT_TAB_NEXT, 5, 1, 1);
            CHECK(ui.tab == GUI_TAB_MORE, "R from LIGHT passes over MODEL");
            gallery_ui_nav(&ui, INPUT_TAB_PREV, 5, 1, 1);
            CHECK(ui.tab == GUI_TAB_LIGHT, "L from MORE passes over MODEL");
            ui.tab = GUI_TAB_MODEL; ui.row = 2;
            gallery_ui_nav(&ui, INPUT_DOWN, 5, 1, 1);
            CHECK(ui.tab == GUI_TAB_PLAY, "standing on MODEL when it goes: back to PLAY");
            ui.has_detail = 1;
            CHECK(gallery_ui_tabs(&ui, tabs) == 5 && tabs[3] == GUI_TAB_MODEL, "DETAIL brings the MODEL tab back");
            ui.has_detail = 0; ui.variants = 2;
            CHECK(gallery_ui_tabs(&ui, tabs) == 5, "two colours bring it back too");
            ui.variants = 0;
        }
        {   /* the glow sliders: Cortana's HALO / XYZ / INNER / HEAD / HXYZ, the sword's SWORD / TIP / TINT, the bridge's BRIDGE, each set only for its model */
            int tabs[GUI_TABS];
            gallery_ui_reset(&ui);
            ui.focus = 1;
            ui.has_cortana = 1;
            CHECK(gallery_ui_tabs(&ui, tabs) == 18 && tabs[3] == GUI_TAB_HALO && tabs[4] == GUI_TAB_HALO_XYZ && tabs[5] == GUI_TAB_INNER && tabs[6] == GUI_TAB_HEAD &&
                  tabs[7] == GUI_TAB_HEAD_XYZ && tabs[8] == GUI_TAB_HIPS && tabs[9] == GUI_TAB_HIPS_XYZ && tabs[10] == GUI_TAB_HAND && tabs[11] == GUI_TAB_HAND_XYZ &&
                  tabs[12] == GUI_TAB_SHADE && tabs[13] == GUI_TAB_BONE1 && tabs[15] == GUI_TAB_BONE3 && tabs[16] == GUI_TAB_FACE && tabs[17] == GUI_TAB_MORE,
                  "Cortana: PLAY, VIEW, LIGHT, HALO, XYZ, INNER, HEAD, HXYZ, HIPS, PXYZ, HAND, HAXYZ, SHADE, BONE1..3, FACE, MORE");
            ui.has_cortana = 0; ui.has_sword = 1;
            CHECK(gallery_ui_tabs(&ui, tabs) == 10 && tabs[3] == GUI_TAB_SWORD && tabs[4] == GUI_TAB_TIP && tabs[5] == GUI_TAB_TINT && tabs[6] == GUI_TAB_ROT &&
                  tabs[7] == GUI_TAB_TPOS && tabs[8] == GUI_TAB_OSC, "the sword: SWORD, TIP, TINT, ROT, TPOS, OSC");
            ui.has_sword = 0; ui.has_bridge = 1;
            CHECK(gallery_ui_tabs(&ui, tabs) == 6 && tabs[3] == GUI_TAB_BRIDGE && tabs[4] == GUI_TAB_PULSE, "the torpedo bridge: BRIDGE, PULSE");
            ui.has_bridge = 0; ui.has_holo = 1;
            CHECK(gallery_ui_tabs(&ui, tabs) == 6 && tabs[3] == GUI_TAB_HOLO && tabs[4] == GUI_TAB_READ && tabs[5] == GUI_TAB_MORE, "a holo display: HOLO, READ");
            ui.has_holo = 0; ui.has_lamps = 1;
            CHECK(gallery_ui_tabs(&ui, tabs) == 5 && tabs[3] == GUI_TAB_LAMPS && tabs[4] == GUI_TAB_MORE, "the tuning UI in the game (DEBUG INFO on): LAMPS");
            ui.has_lamps = 0; ui.has_cortana = 0; ui.has_chip = 1;
            CHECK(gallery_ui_tabs(&ui, tabs) == 6 && tabs[3] == GUI_TAB_CHIP && tabs[4] == GUI_TAB_CHIP_XYZ && tabs[5] == GUI_TAB_MORE,
                  "the chip: CHIP, CXYZ (and no Cortana tabs)");
            ui.has_chip = 0; ui.has_chief = 1;
            CHECK(gallery_ui_tabs(&ui, tabs) == 8 && tabs[3] == GUI_TAB_CH_LIGHT && tabs[4] == GUI_TAB_CH_L0 && tabs[5] == GUI_TAB_CH_ARM && tabs[6] == GUI_TAB_CH_FX && tabs[7] == GUI_TAB_MORE,
                  "the Chief: CHLIT, CHL0, CHARM, CHFX (and no Cortana tabs)");
            ui.has_chief = 0; ui.has_cortana = 1;
            CHECK(gallery_ui_tabs(&ui, tabs) == 18, "no chip, Cortana on: the Cortana tabs only");
            for (int t = 0; t < GUI_TABS; t++) {   /* short labels: the strip scrolls past the panel, but none is longer than SWORD */
                CHECK(strlen(gallery_ui_tab_names[t]) <= 6, "tab label %s is short", gallery_ui_tab_names[t]);
            }
            int total = 0;
            for (int t = GUI_TAB_HALO; t <= GUI_TAB_CHIP_XYZ; t++) {
                ui.tab = t;
                const int n = gallery_ui_rows(&ui, 1, rows);
                CHECK(n >= 1 && n <= 5, "tab %d: 1 to 5 sliders (%d)", t, n);
                for (int i = 0; i < n; i++) CHECK(rows[i] == GUI_ROW_HALO_FIRST + total + i, "the sliders in order");
                total += n;
            }
            CHECK(total == GALLERY_HALO_SLIDERS, "every slider on a tab (%d)", total);
            ui.tab = GUI_TAB_INNER; ui.row = 3;   /* LEVEL */
            gallery_ui_event_t ev = gallery_ui_nav(&ui, INPUT_RIGHT, 5, 1, 1);
            CHECK(ev.act == GUI_HALO && ev.value == 1 && ev.which == GH_LEVEL, "RIGHT on LEVEL steps it");
            ev = gallery_ui_nav(&ui, INPUT_ACCEPT, 5, 1, 1);
            CHECK(ev.act == GUI_HALO && ev.value == 0 && ev.which == GH_LEVEL, "A sets it back to its default");
            float v[GALLERY_HALO_SLIDERS];
            gallery_halo_defaults(v);
            CHECK(v[GH_BRIGHT] == 0.35f && v[GH_SIZE] == 0.030f && v[GH_HUE] == 230.0f && v[GH_TOP] == 0.0f && v[GH_FEATHER] == 0.6f && v[GH_DEPTH] == 0.0f,
                  "the chest: her final preset, DRAW TEST (depth tested)");
            CHECK(v[GH_HIPS + GH_SIZE] == 0.020f && v[GH_HIPS + GH_DEPTH] == 0.040f && v[GH_HIPS + GH_HUE] == 260.0f && v[GH_HIPS + GH_BRIGHT] == 0.30f, "the hips: her preset");
            CHECK(v[GH_TOP] == 0.0f && v[GH_HEAD + GH_TOP] == 0.0f && v[GH_HIPS + GH_TOP] == 0.0f && v[GH_HAND + GH_TOP] == 0.0f, "every halo: DRAW TEST");
            CHECK(GALLERY_SHADE_FADE_NEAR == 0.6f && GALLERY_SHADE_FADE_FAR == 1.0f, "SHADE fades from 0.6 to 1.0 wu");
            CHECK(v[GH_HAND + GH_SIZE] == 0.005f && v[GH_HAND + GH_BRIGHT] == 0.40f && v[GH_HAND + GH_HUE] == 240.0f && v[GH_HAND + GH_DEPTH] == 0.020f &&
                  v[GH_HAND + GH_X] == 0.0f && v[GH_HAND + GH_Z] == 0.0f, "the hands: her preset, on the hand");
            CHECK(v[GH_HEAD + GH_BRIGHT] == 0.60f && v[GH_HEAD + GH_SIZE] == 0.010f && v[GH_HEAD + GH_HUE] == 240.0f && v[GH_HEAD + GH_Z] == 0.030f, "the head: her preset");
            CHECK(v[GH_B_DECK] == 1.0f && v[GH_B_ENERGY] == 2.30f && v[GH_C_TINT] == 1.0f && v[GH_S_FEATHER] == 1.0f && v[GH_S_BRIGHT] == 0.30f && v[GH_C_FADE] == 0.135f,
                  "her tuned sword and bridge (gallery-7 readouts)");
            CHECK(v[GH_O_AMOUNT] == 0.20f && v[GH_O_PULSES] == 8.0f && v[GH_O_DETAIL] == 2.0f && v[GH_O_SPEED] == 2.30f && v[GH_R_ROLL] == 0.0f && v[GH_P_X] == 0.0f,
                  "OSC / ROT / TPOS: her tuned glow");
            CHECK(v[GH_B_AMOUNT] == 0.35f && v[GH_B_FLOW] == 0.0f && v[GH_B_TINT] == 1.0f && v[GH_B_PHASE] == 0.35f, "PULSE and TINT: her tuned deck");
            CHECK(GH_HL_BASE == GH_B_PHASE + 1 && GH_LP_FLARE_SIZE == GH_HL_READ_SP + 1 && GH_VH_ON == GH_LP_HALO_LV + 1 && GH_VT_ON == GH_VH_ON + 14 && GH_PJ_SOFT == GH_VT_ON + 11 && GH_JG_ON == GH_PJ_SOFT + 3 && GH_CH_ROOM == GH_JG_ON + 13 && GH_CHIP == GH_CH_ROOM + 14 && GALLERY_HALO_SLIDERS == GH_CHIP + 9 && GH_CHIP_X == GH_CHIP + GH_X, "the holo block follows the deck's, the CHIEF block the JET GLOW's, the chip's block the CHIEF's");
            CHECK(v[GH_CH_ROOM] == 0.0f && v[GH_CH_GAIN] == 1.6f && v[GH_CH_AMB] == 1.0f && v[GH_CH_L1] == 1.0f && v[GH_CH_L0R] == 1.0f && v[GH_CH_L0G] == 1.0f && v[GH_CH_L0B] == 1.0f &&
                  v[GH_CH_TR] == 1.0f && v[GH_CH_TG] == 1.0f && v[GH_CH_TB] == 1.0f && v[GH_CH_VISOR] == 1.0f && v[GH_CH_REFL] == 1.35f && v[GH_CH_WEAR] == 1.0f,
                  "CHIEF: every default is today's value (OBJ LIGHT GAIN 1.6 = level.c OBJ_LIGHT_GAIN), no room, wear on");
            CHECK(v[GH_CH_PTL] == 0.0f, "CHLIT POINT LIGHTS: off by default (a release is unchanged)");
            CHECK(v[GH_HL_BASE] == 1.0f && v[GH_HL_BAND] == 0.0f && v[GH_HL_READ] == 0.0f && v[GH_HL_GLOW] == 1.0f && v[GH_HL_BAND_LV] == 1.0f && v[GH_HL_READ_SP] == 1.0f, "HOLO: the face on at OpenCE's level, the added band and readout off");
            CHECK(v[GH_CHIP + GH_BRIGHT] == 0.40f && v[GH_CHIP + GH_SIZE] == 0.040f && v[GH_CHIP + GH_FEATHER] == 0.6f && v[GH_CHIP + GH_DEPTH] == 0.0f &&
                  v[GH_CHIP + GH_HUE] == 230.0f && v[GH_CHIP + GH_TOP] == 0.0f, "the chip: blue disc, DRAW TEST, the starting numbers");
            CHECK(v[GH_CHIP_X + 0] == 0.0f && v[GH_CHIP_X + 1] == 0.0f && v[GH_CHIP_X + 2] == 0.0f, "the chip's offset starts at the bounds centre");
            CHECK(gallery_halo_step(GH_CHIP + GH_SIZE, 0.600f, 1) == 0.600f && gallery_halo_step(GH_CHIP + GH_Z, 0.0f, -1) == -0.01f, "the chip's SIZE clamps, Z steps 0.01");
            CHECK(gallery_halo_step(GH_B_PHASE, 0.95f, 1) < 0.01f && gallery_halo_step(GH_R_ROLL, 0.0f, -1) == 345.0f, "PHASE and ROLL wrap");
            CHECK(gallery_halo_step(GH_TOP, 1.0f, 1) == 0.0f && gallery_halo_step(GH_TOP, 0.0f, -1) == 1.0f, "DRAW toggles");
            CHECK(v[GH_FACE] == 0.0f && gallery_halo_sliders[GH_FACE].kind == GS_FACE && gallery_halo_step(GH_FACE, 0.0f, 1) == 1.0f && gallery_halo_step(GH_FACE, 1.0f, 1) == 0.0f,
                  "FACE: FEATHER by default, toggles to ORIGINAL and back");
            CHECK(GALLERY_FACE_ORIGINAL_DATA_INDEX != GALLERY_ALT_DATA_INDEX, "the two face entries differ");
            CHECK(v[GH_SH_INT] == 0.90f && v[GH_SH_SOLID] == 0.25f && v[GH_SH_HUE] == 250.0f && v[GH_SH_SAT] == 1.0f && v[GH_SH_FEATHER] == 1.0f, "SHADE: her final look");
            for (int k = 0; k < SHG_COUNT; k++) CHECK(v[GH_SH_B0 + k] == 1.0f && gallery_halo_sliders[GH_SH_B0 + k].kind == GS_TOGGLE, "bone group %d on, a toggle", k);
            CHECK(gallery_halo_step(GH_SH_B0, 1.0f, 1) == 0.0f, "a bone group toggles");
            {
                float rgb[3];
                gallery_hsv_rgb(0.0f, 1.0f, rgb);
                CHECK(rgb[0] == 1.0f && rgb[1] == 0.0f && rgb[2] == 0.0f, "HSV: hue 0 at saturation 1 is red");
            }
            CHECK(gallery_halo_step(GH_BRIGHT, 2.0f, 1) == 2.0f && gallery_halo_step(GH_SIZE, 0.005f, -1) == 0.005f, "clamped to the range");
            CHECK(gallery_halo_step(GH_HUE, 350.0f, 1) == 0.0f && gallery_halo_step(GH_HUE, 0.0f, -1) == 350.0f, "HUE wraps");
            CHECK(fabsf(gallery_halo_step(GH_X, 0.0f, -1) + 0.005f) < 1e-6f && gallery_halo_step(GH_X, 0.1f, 0) == 0.0f, "a step, and the default");
            float rgb[3];
            gallery_hue_rgb(0.0f, rgb);
            CHECK(rgb[0] == 1.0f && fabsf(rgb[1] - 0.4f) < 1e-5f && fabsf(rgb[2] - 0.4f) < 1e-5f, "HUE 0: red at saturation 0.6");
            gallery_hue_rgb(240.0f, rgb);
            CHECK(fabsf(rgb[0] - 0.4f) < 1e-5f && fabsf(rgb[1] - 0.4f) < 1e-5f && rgb[2] == 1.0f, "HUE 240: blue");
            static const char *const want[GALLERY_HALO_LINES] = {
                "H b0.35 s0.030 f0.60 d0.000 h230 top0 | XYZ 0.000 0.000 0.000", "L 0.000 0.000 0.025 l0.15 r0.09",
                "HD b0.60 s0.010 f1.00 d0.015 h240 top0 | XYZ 0.000 0.000 0.030", "HP b0.30 s0.020 f1.00 d0.040 h260 top0 | XYZ 0.000 0.000 0.000",
                "HN b0.40 s0.005 f1.00 d0.020 h240 top0 | XYZ 0.000 0.000 0.000", "SH i0.90 h250 s1.00 f1.00 so0.25 fd0.6-1.0 | bones 111111111111 | face f",
                "S s1.00 b0.30 w1.10 l0.12 f1.00 | T s0.40 b1.20 fl0.70 | C fd0.135 h210 t1.00",
                "R r0 y0 p0 | TP 0.000 0.000 0.000 | O sp2.30 a0.20 pu8 d2 dp0.50", "B deck1.00 e2.30 h150 t1.00 ce1 | P sp1.20 a0.35 fl0.00 ph0.35",
                "CP b0.40 s0.040 f0.60 d0.000 h230 top0 | XYZ 0.000 0.000 0.000", "HL base1 band0 lv1.00 sp1.00 | read0 lv1.00 sp1.00 | glow1.00", "LP flare s1.00 l1.00 | car s1.00 l1.00 | halo l1.00",
                "HD on1 v3 s0.60 l1.30 a1.00 f0.90 rgb1.00,0.70,0.45 fd5.0-10.0 sh7 | spot1 l1.00", "TL on1 s0.60 l1.00 a1.00 f0.90 rgb1.00,0.00,0.00 fd4.5-50.0 sh6", "JT soft1.00 a1.00 | fade mode JETS ONLY",
                "JG glow on o0.85 c0.60 s1.00 L1.00", "JG shape soft0.50 tint 1.00,1.00,1.00", "JG look k1.00 g1.00 st0.00 sp1.00",
                "CH room0 g1.60 a1.00 l1 1.00 pl0 | l0 1.00,1.00,1.00 | tint 1.00,1.00,1.00 vis1.00 | refl1.35 wear1" };
            for (int k = 0; k < GALLERY_HALO_LINES; k++) {
                char line[160];
                const int len = gallery_halo_readout(v, k, line, sizeof(line));
                CHECK(!strcmp(line, want[k]) && len < 100, "readout line %d of the defaults (%s, %d chars)", k, line, len);
            }
            ui.has_cortana = 0; ui.tab = GUI_TAB_HALO_XYZ; ui.row = 0;
            gallery_ui_nav(&ui, INPUT_DOWN, 5, 1, 1);
            CHECK(ui.tab == GUI_TAB_PLAY, "standing on a Cortana tab when she goes: back to PLAY");
        }
        {   /* the default backdrop (her ask 2026-10-27): the gradient with the best contrast to the entry's primary colour */
            static const uint8_t white[3] = { 230, 230, 225 }, elite_blue[3] = { 70, 90, 140 }, dark[3] = { 25, 25, 28 };
            const int bw = gallery_contrast_back(white), bb = gallery_contrast_back(elite_blue), bd = gallery_contrast_back(dark);
            CHECK(bw >= GALLERY_FIRST_GRADIENT && bw < GALLERY_BACKS && bb >= GALLERY_FIRST_GRADIENT && bd >= GALLERY_FIRST_GRADIENT, "always a gradient");
            CHECK(bw != GALLERY_BACK_STUDIO && bw != GALLERY_BACK_GREY, "white weapons: not a light backdrop (%s)", gallery_back_names[bw]);
            CHECK(bb != GALLERY_BACK_DEEP_BLUE && bb != GALLERY_BACK_TEAL, "a blue Elite: not a blue backdrop (%s)", gallery_back_names[bb]);
            CHECK(bd != GALLERY_BACK_DARK_GREY, "a dark model: not on dark grey (%s)", gallery_back_names[bd]);
            CHECK(gallery_contrast_back(white) == bw, "deterministic");
            printf("backdrops: white %s, blue %s, dark %s\n", gallery_back_names[bw], gallery_back_names[bb], gallery_back_names[bd]);
        }
        ui.tab = GUI_TAB_PLAY; ui.row = 0;
        gallery_ui_nav(&ui, INPUT_ACCEPT, 5, 1, 1);   /* a model with animations: A on ANIMATION opens the dropdown; the tab keys do nothing meanwhile */
        CHECK(ui.dd_open, "the dropdown opens on the PLAY tab");
        gallery_ui_nav(&ui, INPUT_TAB_NEXT, 5, 1, 1);
        CHECK(ui.dd_open && ui.tab == GUI_TAB_PLAY, "an open dropdown keeps the tab");
        gallery_ui_nav(&ui, INPUT_BACK, 5, 1, 1);

        /* VIEW: STICKS toggles, BACKDROP and FLOOR adjust, CAMERA resets */
        ui.tab = GUI_TAB_VIEW; ui.row = 0;
        CHECK(!ui.sticks_model && gallery_ui_nav(&ui, INPUT_RIGHT, 5, 1, 1).act == GUI_STICKS && ui.sticks_model, "right on STICKS: MODEL");
        CHECK(gallery_ui_nav(&ui, INPUT_ACCEPT, 5, 1, 1).act == GUI_STICKS && !ui.sticks_model, "A toggles it back to CAMERA");
        gallery_ui_nav(&ui, INPUT_DOWN, 5, 1, 1);   /* BACKDROP */
        CHECK(gallery_ui_nav(&ui, INPUT_LEFT, 5, 1, 1).act == GUI_BACKDROP, "left on BACKDROP");
        gallery_ui_nav(&ui, INPUT_DOWN, 5, 1, 1);   /* FLOOR */
        CHECK(gallery_ui_nav(&ui, INPUT_ACCEPT, 5, 1, 1).act == GUI_FLOOR && gallery_ui_nav(&ui, INPUT_RIGHT, 5, 1, 1).act == GUI_FLOOR, "A and right on FLOOR");
        gallery_ui_nav(&ui, INPUT_DOWN, 5, 1, 1);   /* CAMERA */
        CHECK(gallery_ui_nav(&ui, INPUT_ACCEPT, 5, 1, 1).act == GUI_CAMERA, "A on RESET CAMERA");

        /* LIGHT: LIGHTS, KEY LIGHT (A grabs it); no SHADOW row (her ask 2026-10-26: the shadow is fixed) */
        ui.tab = GUI_TAB_LIGHT; ui.row = 0;
        CHECK(gallery_ui_rows(&ui, 1, rows) == 3 && rows[0] == GUI_ROW_LIGHTS && rows[1] == GUI_ROW_KEY && rows[2] == GUI_ROW_GLOW, "LIGHT: LIGHTS, KEY LIGHT, GLOW");
        {   /* GLOW (her ask 2026-10-26): left, right and A step NORMAL <-> MAX WHITE; the MAX WHITE numbers */
            gallery_ui_t g = ui;
            g.row = 2;
            CHECK(gallery_ui_nav(&g, INPUT_LEFT, 5, 1, 1).act == GUI_GLOW && gallery_ui_nav(&g, INPUT_RIGHT, 5, 1, 1).act == GUI_GLOW, "left and right on GLOW");
            ev = gallery_ui_nav(&g, INPUT_ACCEPT, 5, 1, 1);
            CHECK(ev.act == GUI_GLOW && ev.value == 1, "A on GLOW steps it");
            CHECK(gallery_glow_step(GALLERY_GLOW_NORMAL, 1) == GALLERY_GLOW_MAX_WHITE && gallery_glow_step(GALLERY_GLOW_MAX_WHITE, 1) == GALLERY_GLOW_NORMAL &&
                  gallery_glow_step(GALLERY_GLOW_NORMAL, -1) == GALLERY_GLOW_MAX_WHITE, "NORMAL and MAX WHITE alternate");
            CHECK(!strcmp(gallery_glow_names[GALLERY_GLOW_NORMAL], "NORMAL") && !strcmp(gallery_glow_names[GALLERY_GLOW_MAX_WHITE], "MAX WHITE"), "GLOW names");
            CHECK(GALLERY_GLOW_SWORD_RADIUS > 0.875f && GALLERY_GLOW_CORTANA_BODY > 0.62f && GALLERY_GLOW_CORTANA_BODY < 1.0f &&
                  GALLERY_GLOW_CORTANA_BODY + GALLERY_GLOW_CORTANA_CORE >= 1.0f, "MAX WHITE: a wider sword light, a brighter body that is not white, a saturated core");
        }
        CHECK(gallery_ui_nav(&ui, INPUT_LEFT, 5, 1, 1).act == GUI_LIGHTS && gallery_lights_step(GALLERY_LIGHTS_KEY_FILL, 1) == GALLERY_LIGHTS_SUN &&
              gallery_lights_step(GALLERY_LIGHTS_SUN, -1) == GALLERY_LIGHTS_KEY_FILL, "left on LIGHTS; KEY + FILL and SUN alternate");
        gallery_ui_nav(&ui, INPUT_DOWN, 5, 1, 1);   /* KEY LIGHT: A grabs it, B (or A) lets go; the D-Pad moves it meanwhile and nothing else answers */
        CHECK(!ui.key_grab, "the light is not grabbed until A");
        ev = gallery_ui_nav(&ui, INPUT_ACCEPT, 5, 1, 1);
        CHECK(ev.act == GUI_KEY_GRAB && ev.value == 1 && ui.key_grab, "A on KEY LIGHT grabs it");
        ev = gallery_ui_nav(&ui, INPUT_RIGHT, 5, 1, 1);
        CHECK(ev.act == GUI_KEY && ev.value == 1 && ui.key_grab, "grabbed: right = azimuth +1");
        ev = gallery_ui_nav(&ui, INPUT_LEFT, 5, 1, 1);
        CHECK(ev.act == GUI_KEY && ev.value == -1, "grabbed: left = azimuth -1");
        ev = gallery_ui_nav(&ui, INPUT_UP, 5, 1, 1);
        CHECK(ev.act == GUI_KEY_ELEV && ev.value == 1 && ui.row == 1, "grabbed: up raises the light and does not leave the row");
        ev = gallery_ui_nav(&ui, INPUT_DOWN, 5, 1, 1);
        CHECK(ev.act == GUI_KEY_ELEV && ev.value == -1 && ui.row == 1, "grabbed: down lowers it");
        ev = gallery_ui_nav(&ui, INPUT_TAB_NEXT, 5, 1, 1);
        CHECK(ev.act == GUI_NONE && ui.tab == GUI_TAB_LIGHT && ui.key_grab, "grabbed: the tab keys do not move the panel away");
        ev = gallery_ui_nav(&ui, INPUT_BACK, 5, 1, 1);
        CHECK(ev.act == GUI_KEY_GRAB && ev.value == 0 && !ui.key_grab && ui.focus, "B lets go and keeps the panel's focus");
        gallery_ui_nav(&ui, INPUT_ACCEPT, 5, 1, 1);
        ev = gallery_ui_nav(&ui, INPUT_ACCEPT, 5, 1, 1);
        CHECK(ev.act == GUI_KEY_GRAB && !ui.key_grab, "A lets go too");
        gallery_ui_nav(&ui, INPUT_ACCEPT, 5, 1, 1);
        gallery_ui_start(&ui);
        CHECK(!ui.key_grab && !ui.focus, "START (the focus leaves the panel) lets the light go");
        ui.focus = 1;
        gallery_ui_nav(&ui, INPUT_ACCEPT, 5, 1, 1);
        gallery_ui_hud_toggle(&ui);
        CHECK(!ui.key_grab, "hiding the HUD lets it go");
        gallery_ui_hud_toggle(&ui);
        ui.focus = 1;

        /* MODEL: BUMP and DETAIL only for the model that has them (the Halo 2 Chief), COLOUR with two or more variants; no AGE row (the saved setting alone) */
        ui.tab = GUI_TAB_MODEL; ui.row = 0;
        CHECK(gallery_ui_rows(&ui, 1, rows) == 0, "a plain model: nothing on MODEL");
        ui.variants = 1;
        CHECK(gallery_ui_rows(&ui, 1, rows) == 0, "one colour is no choice: no COLOUR row");
        ui.variants = 3;
        CHECK(gallery_ui_rows(&ui, 1, rows) == 1 && rows[0] == GUI_ROW_COLOUR, "COLOUR with variants");
        ui.row = 0;
        CHECK(gallery_ui_nav(&ui, INPUT_RIGHT, 5, 1, 1).act == GUI_COLOUR, "right on COLOUR");
        ev = gallery_ui_nav(&ui, INPUT_LEFT, 5, 1, 1);
        CHECK(ev.act == GUI_COLOUR && ev.value == -1, "left on COLOUR");
        ui.variants = 0;
        ui.has_bump = ui.has_detail = 1;
        CHECK(gallery_ui_rows(&ui, 1, rows) == 2 && rows[0] == GUI_ROW_BUMP && rows[1] == GUI_ROW_DETAIL, "BUMP and DETAIL");
        ui.row = 0;
        ev = gallery_ui_nav(&ui, INPUT_ACCEPT, 5, 1, 1);
        CHECK(ev.act == GUI_BUMP && ev.value == 1, "A on BUMP");
        CHECK(gallery_ui_nav(&ui, INPUT_LEFT, 5, 1, 1).act == GUI_BUMP, "left on BUMP");
        ui.row = 1;
        CHECK(gallery_ui_nav(&ui, INPUT_RIGHT, 5, 1, 1).act == GUI_DETAIL && gallery_ui_nav(&ui, INPUT_ACCEPT, 5, 1, 1).act == GUI_DETAIL, "left / right / A on DETAIL");
        ui.has_bump = ui.has_detail = 0;

        /* MORE: MUSIC only with a second track, HELP, MODELS */
        ui.tab = GUI_TAB_MORE; ui.row = 0;
        CHECK(gallery_ui_rows(&ui, 1, rows) == 2 && rows[0] == GUI_ROW_HELP && rows[1] == GUI_ROW_MODELS && gallery_ui_rows(&ui, 2, rows) == 3 && rows[0] == GUI_ROW_MUSIC, "MORE: HELP, MODELS; MUSIC with a second track");
        gallery_ui_nav(&ui, INPUT_ACCEPT, 5, 1, 1);
        CHECK(ui.help, "A on HELP opens the page");
        gallery_ui_nav(&ui, INPUT_BACK, 5, 1, 1);
        CHECK(!ui.help && ui.focus, "B closes the page, the panel keeps the focus");
        ui.row = 0;
        CHECK(gallery_ui_nav(&ui, INPUT_UP, 5, 1, 1).act == GUI_NONE && ui.row == 1, "up from the top wraps to MODELS");
        CHECK(gallery_ui_nav(&ui, INPUT_ACCEPT, 5, 1, 1).act == GUI_MODELS, "A on MODELS");
    }

    /* the tab strip: the selected tab is always shown, nothing runs past the width, the cues say what is hidden */
    {
        const float six[6] = { 56, 56, 48, 72, 64, 48 };   /* HEROES HUMANS ENEMY VEHICLES WEAPONS PROPS at 8 px a letter */
        const float wide[6] = { 90, 90, 90, 90, 90, 90 };   /* a 16:9 case with a wider font */
        for (int pass = 0; pass < 2; pass++) {
            const float *w = pass ? wide : six;
            for (float avail = 120.0f; avail <= 360.0f; avail += 8.0f)
                for (int sel = 0; sel < 6; sel++) {
                    int f, l, ml, mr;
                    gallery_tab_layout(w, 6, sel, avail, 14.0f, &f, &l, &ml, &mr);
                    float used = 0.0f;
                    for (int i = f; i <= l; i++) used += w[i] + (i > f ? 14.0f : 0.0f);
                    CHECK(f <= sel && sel <= l, "selected %d shown (%d..%d) at %f", sel, f, l, avail);
                    CHECK(used <= avail || f == l, "fits: %f of %f", used, avail);
                    CHECK(ml == (f > 0) && mr == (l < 5), "cues");
                }
        }
        int f, l, ml, mr;
        gallery_tab_layout(six, 6, 5, 268.0f, 14.0f, &f, &l, &ml, &mr);
        CHECK(f > 0 && l == 5 && ml && !mr, "the last tab pulls the strip right (%d..%d)", f, l);
        gallery_tab_layout(six, 6, 0, 268.0f, 14.0f, &f, &l, &ml, &mr);
        CHECK(f == 0 && ml == 0, "the first tab starts at 0");
        gallery_tab_layout(six, 6, 2, 1000.0f, 14.0f, &f, &l, &ml, &mr);
        CHECK(f == 0 && l == 5 && !ml && !mr, "everything fits: no cues");
    }

    /* the tab strip: the selected tab is always shown, nothing runs past the width, the cues say what is hidden */
    {
        const float six[6] = { 56, 56, 48, 72, 64, 48 };   /* HEROES HUMANS ENEMY VEHICLES WEAPONS PROPS at 8 px a letter */
        const float wide[6] = { 90, 90, 90, 90, 90, 90 };   /* a 16:9 case with a wider font */
        for (int pass = 0; pass < 2; pass++) {
            const float *w = pass ? wide : six;
            for (float avail = 120.0f; avail <= 360.0f; avail += 8.0f)
                for (int sel = 0; sel < 6; sel++) {
                    int f, l, ml, mr;
                    gallery_tab_layout(w, 6, sel, avail, 14.0f, &f, &l, &ml, &mr);
                    float used = 0.0f;
                    for (int i = f; i <= l; i++) used += w[i] + (i > f ? 14.0f : 0.0f);
                    CHECK(f <= sel && sel <= l, "selected %d shown (%d..%d) at %f", sel, f, l, avail);
                    CHECK(used <= avail || f == l, "fits: %f of %f", used, avail);
                    CHECK(ml == (f > 0) && mr == (l < 5), "cues");
                }
        }
        int f, l, ml, mr;
        gallery_tab_layout(six, 6, 5, 268.0f, 14.0f, &f, &l, &ml, &mr);
        CHECK(f > 0 && l == 5 && ml && !mr, "the last tab pulls the strip right (%d..%d)", f, l);
        gallery_tab_layout(six, 6, 0, 268.0f, 14.0f, &f, &l, &ml, &mr);
        CHECK(f == 0 && ml == 0, "the first tab starts at 0");
        gallery_tab_layout(six, 6, 2, 1000.0f, 14.0f, &f, &l, &ml, &mr);
        CHECK(f == 0 && l == 5 && !ml && !mr, "everything fits: no cues");
    }

    /* the HUD toggle: a VMU button or the action flips it, nothing keeps it */
    CHECK(gallery_hud_toggle(1, 0, 0) == 1 && gallery_hud_toggle(1, 0x10u, 0) == 0 && gallery_hud_toggle(0, 0x20u, 0) == 1 && gallery_hud_toggle(1, 0, 1) == 0,
          "hud toggle");

    /* the video profile: every knob at the top of its range, at or above every preset (Xtreme included), the player's TV kept */
    video_t player;
    memset(&player, 0, sizeof(player));
    video_apply_preset(&player, VIDEO_PRESET_PERFORMANCE);
    player.widescreen = 1; player.hud_margin = 1; player.age = 55; player.crt_filter = VIDEO_CRT_FLAT;
    video_t g;
    gallery_video_profile(&g, &player);
    CHECK(g.widescreen == 1 && g.hud_margin == 1 && g.crt_filter == VIDEO_CRT_FLAT, "the player's display kept (FILTER too, #155)");
    CHECK(g.res_index == VIDEO_RES_DEFAULT && video_res_width[g.res_index] == 640, "640x480");
    CHECK(g.anti_aliasing == VIDEO_AA_2X, "AA 2X");
    CHECK(g.draw_distance == VIDEO_DRAW_COUNT - 1 && video_draw_scale[g.draw_distance] == 1.0f, "draw 100%%");
    CHECK(g.detail_distance == VIDEO_DETAIL_DISTANCE_COUNT - 1, "detail furthest");
    CHECK(g.object_distance == VIDEO_OBJECT_DISTANCE_FAR && g.object_detail == VIDEO_OBJECT_XTREME, "objects FAR, XTREME");
    CHECK(g.object_lighting == VIDEO_LIGHTING_LIGHTS_FULL && g.object_shadows == VIDEO_SHADOW_FOGGY_HILL_HIGH, "lighting top (MAX), shadows FOGGY HILL (HIGH) (the viewer's fixed shadow)");
    CHECK(g.armour_detail == 1 && g.flash_objects == 1 && g.age == 55, "on / on / the player's AGE (CHEST MOTION), not forced to the top");
    { video_t none; gallery_video_profile(&none, NULL); CHECK(none.age == VIDEO_AGE_DEFAULT, "no player: AGE 35"); }
    CHECK(g.reflection_environment == VIDEO_REFL_FULL && g.reflection_vehicles == VIDEO_REFL_FULL && g.reflection_armour == VIDEO_REFL_FULL, "reflections FULL");
    CHECK(g.reflection_distance == VIDEO_REFLECTION_DISTANCE_COUNT - 1 && g.particles == VIDEO_PARTICLE_XTREME, "reach / particles top");
    for (int preset = 0; preset < VIDEO_PRESETS; preset++) {   /* no preset sets a knob higher (the wall row by its cost order) */
        video_t q;
        memset(&q, 0, sizeof(q));
        video_apply_preset(&q, preset);
        unsigned wq = 0, wg = 0;
        for (unsigned k = 0; k < VIDEO_WALL_COUNT; k++) { if (video_wall_order[k] == q.reflection_environment) wq = k; if (video_wall_order[k] == g.reflection_environment) wg = k; }
        unsigned sq = 0, sg = 0;   /* the shadow by its cost position (video_shadow_order), not its enum value */
        for (unsigned k = 0; k < VIDEO_SHADOW_MENU; k++) { if (video_shadow_order[k] == q.object_shadows) sq = k; if (video_shadow_order[k] == g.object_shadows) sg = k; }
        CHECK(g.res_index >= q.res_index && video_draw_percent(g.draw_distance) >= video_draw_percent(q.draw_distance) && video_object_tier(g.object_detail) >= video_object_tier(q.object_detail) && g.particles >= q.particles &&
              g.flash_objects >= q.flash_objects && g.detail_distance >= q.detail_distance && wg >= wq &&
              g.reflection_vehicles >= q.reflection_vehicles && g.reflection_armour >= q.reflection_armour && g.object_lighting >= q.object_lighting &&
              sg >= sq && g.reflection_distance >= q.reflection_distance && g.anti_aliasing >= q.anti_aliasing &&
              g.object_distance >= q.object_distance && g.armour_detail >= q.armour_detail, "preset %d sets a knob above the gallery", preset);
    }
    gallery_video_profile(&g, NULL);
    CHECK(g.widescreen == 0 && g.hud_margin == HUD_MARGIN_DEFAULT && g.crt_filter == VIDEO_CRT_OFF, "no player: defaults for the display");

    /* D-PAD TURN: the ramp, the cap, the snap stop, the reversal; at the locked 1/30 s frame and at 1/60 s */
    for (int fps = 30; fps <= 60; fps += 30) {
        const float dt = 1.0f / (float)fps;
        gallery_spin_t sp = { 0.0f, 0.0f };
        float turned = gallery_spin_step(&sp, 1, dt);
        CHECK(sp.vel > 0.50f && sp.vel < 0.70f, "first frame near 30 deg/s (%f, %d fps)", sp.vel, fps);
        CHECK(turned > 0.0f && turned < 0.03f, "the first frame turns a little");
        float prev = sp.vel;
        for (int i = 1; i < (int)(0.6f / dt); i++) { gallery_spin_step(&sp, 1, dt); CHECK(sp.vel >= prev, "speed only climbs while held"); prev = sp.vel; }
        CHECK(sp.vel > GALLERY_SPIN_MIN + 0.4f * (GALLERY_SPIN_MAX - GALLERY_SPIN_MIN) && sp.vel < GALLERY_SPIN_MIN + 0.6f * (GALLERY_SPIN_MAX - GALLERY_SPIN_MIN),
              "half way up at 0.6 s (%f)", sp.vel);
        for (int i = 0; i < (int)(1.5f / dt); i++) gallery_spin_step(&sp, 1, dt);
        CHECK(fabsf(sp.vel - GALLERY_SPIN_MAX) < 1e-4f, "the cap is 240 deg/s (%f)", sp.vel);
        float t = 0.0f;   /* release at the cap: zero within 0.09 s (+ one frame) */
        int frames = 0;
        while (sp.vel != 0.0f && frames < 20) { gallery_spin_step(&sp, 0, dt); t += dt; frames++; }
        CHECK(sp.vel == 0.0f && t <= GALLERY_SPIN_SNAP + dt + 1e-4f, "released: stopped in %f s (%d fps)", t, fps);
        CHECK(gallery_spin_step(&sp, 0, dt) == 0.0f, "stays stopped");
        gallery_spin_step(&sp, -1, dt);
        CHECK(sp.vel < -0.5f && sp.vel > -0.70f, "left is negative and slow at first (%f)", sp.vel);
        for (int i = 0; i < 40; i++) gallery_spin_step(&sp, -1, dt);
        const float fast = sp.vel;
        /* reversal while held: the old direction snaps to zero first (no sign flip in one frame), then the new one ramps from the bottom */
        int crossed_zero = 0, flipped = 0, n = 0;
        float last = sp.vel;
        while (n++ < 60) {
            gallery_spin_step(&sp, 1, dt);
            if (sp.vel == 0.0f) crossed_zero = 1;
            if (last < 0.0f && sp.vel > 0.0f) flipped = 1;
            last = sp.vel;
            if (sp.vel > 0.0f) break;
        }
        CHECK(fast < -1.0f && crossed_zero && !flipped && sp.vel > 0.0f && sp.vel < 0.70f, "reversal snaps through zero then ramps from the bottom (%f)", sp.vel);
        gallery_spin_t mid = { 2.0f, 0.5f };   /* released mid ramp: also a snap */
        frames = 0;
        while (mid.vel != 0.0f && frames < 20) { gallery_spin_step(&mid, 0, dt); frames++; }
        CHECK(mid.vel == 0.0f && frames * dt <= GALLERY_SPIN_SNAP + dt, "mid ramp release snaps (%d frames)", frames);
    }

    /* ANALOGUE TRIGGERS: dead zone, monotone, full at 255, the pad bit's on / off kept for a button trigger and a key, the same zoom at 30 and 60 fps */
    {
        float prev = 0.0f;
        for (unsigned t = 0; t <= 255; t++) {
            const float v = gallery_trigger_curve(t);
            CHECK(v >= prev && v >= 0.0f && v <= 1.0f, "curve monotone at %u (%f after %f)", t, v, prev);
            if (t <= GALLERY_TRIGGER_DEAD) CHECK(v == 0.0f, "dead zone at %u", t);
            prev = v;
        }
        CHECK(gallery_trigger_curve(255) == 1.0f && gallery_trigger_curve(24) > 0.0f && gallery_trigger_curve(24) < 0.01f, "full at 255, a hair above the dead zone");
        CHECK(gallery_trigger_curve(128) < 0.35f && gallery_trigger_curve(128) > 0.2f, "half a pull is about a quarter of the speed (%f)", gallery_trigger_curve(128));
        CHECK(gallery_trigger_amount(255, 1) == 1.0f && gallery_trigger_amount(0, 0) == 0.0f, "a button trigger (0 / 255)");
        CHECK(gallery_trigger_amount(-1, 1) == 1.0f && gallery_trigger_amount(-1, 0) == 0.0f, "no trigger bound, held by a key: a full pull");
        CHECK(gallery_trigger_amount(100, 1) == gallery_trigger_curve(100), "bound and past the pad bit: analogue");
        CHECK(gallery_trigger_amount(40, 0) == gallery_trigger_curve(40) && gallery_trigger_amount(40, 0) > 0.0f, "a light pull below the pad bit still zooms, slowly");
        float lo[3] = { -1, -1, 0 }, hi[3] = { 1, 1, 2 };
        float after[3][2];
        const float pulls[3] = { 0.2f, 0.5f, 1.0f };
        for (int p = 0; p < 3; p++)
            for (int k = 0; k < 2; k++) {
                const int fps = k ? 60 : 30;
                gallery_cam_t c;
                gallery_cam_reset(&c, lo, hi);
                c.glide_t = GALLERY_GLIDE;
                for (int i = 0; i < fps; i++) gallery_cam_step(&c, 0, 0, 0, 0, -pulls[p], -1.0f, 1.0f / (float)fps);   /* a second of zooming out */
                after[p][k] = c.dist;
            }
        for (int p = 0; p < 3; p++) CHECK(fabsf(after[p][0] - after[p][1]) < 0.02f * after[p][0], "zoom out at pull %.1f: %f at 30 fps, %f at 60", pulls[p], after[p][0], after[p][1]);
        CHECK(after[0][0] < after[1][0] && after[1][0] < after[2][0], "a harder pull zooms out faster (%f %f %f)", after[0][0], after[1][0], after[2][0]);
    }

    /* SHADOW: eight values in the menu's order (OFF, CHAO, FAIRY, ROCKFORT (LOW) / (HIGH), CALIBUR, WORLD SERIES, YOKOSUKA; CHAO / ROCKFORT the ITALIAN / FOGGY HILL identifiers); the viewer's shadow is fixed at FOGGY HILL (HIGH) (her ask 2026-10-26); each value asks for its passes with the floor, none without */
    {
        CHECK(GALLERY_SHADOWS == 8 && GALLERY_SHADOW_DEFAULT == 4 && video_shadow_order[GALLERY_SHADOW_DEFAULT] == VIDEO_SHADOW_FOGGY_HILL_HIGH, "the fixed shadow is FOGGY HILL (HIGH)");
        CHECK(video_shadow_order[0] == 0 && video_shadow_order[1] == VIDEO_SHADOW_ITALIAN && video_shadow_order[2] == VIDEO_SHADOW_FAIRY && video_shadow_order[3] == VIDEO_SHADOW_FOGGY_HILL && video_shadow_order[4] == VIDEO_SHADOW_FOGGY_HILL_HIGH && video_shadow_order[5] == VIDEO_SHADOW_CALIBUR && video_shadow_order[6] == VIDEO_SHADOW_WORLD_SERIES, "the viewer lists the menu's values");
        for (int pos = 0; pos < GALLERY_SHADOWS; pos++) {
            CHECK(gallery_shadow_passes(pos, 0) == 0, "%s: no floor, no shadow pass", gallery_shadow_names[pos]);
            const unsigned p = gallery_shadow_passes(pos, 1);
            if (pos == 0) CHECK(p == 0, "OFF draws nothing");
            else CHECK(p & GALLERY_SH_BLOB, "%s: the round shadows", gallery_shadow_names[pos]);
        }
        CHECK(gallery_shadow_passes(1, 1) == GALLERY_SH_BLOB, "ITALIAN: the blobs only, no soft limbs, no volumes (user 2026-10-23) (%u)", gallery_shadow_passes(1, 1));
        CHECK(gallery_shadow_passes(2, 1) & GALLERY_SH_FAIRY && !(gallery_shadow_passes(2, 1) & (GALLERY_SH_VOLUMES | GALLERY_SH_SOFT)), "FAIRY: the foot cones, no soft limbs, no volumes (user 2026-10-23)");
        CHECK(!(gallery_shadow_passes(3, 1) & GALLERY_SH_VOLUMES) && gallery_shadow_passes(3, 1) & (GALLERY_SH_SOFT | GALLERY_SH_FAIRY | GALLERY_SH_BLOB), "FOGGY HILL (LOW): the soft limbs, the foot cones (every character, 2026-10-24) and the blobs");
        CHECK(!(gallery_shadow_passes(4, 1) & GALLERY_SH_VOLUMES) && gallery_shadow_passes(4, 1) == gallery_shadow_passes(3, 1), "FOGGY HILL (HIGH): the same passes as LOW (the gameplay soft casters are not a viewer pass)");
        CHECK(video_shadow_fairy[video_shadow_order[2]] == 1 && video_shadow_fairy[video_shadow_order[3]] == 2 && video_shadow_fairy[video_shadow_order[4]] == 2, "FAIRY nothing past its range, FOGGY HILL the blob");
        CHECK(gallery_shadow_passes(5, 1) & GALLERY_SH_MESH && gallery_shadow_passes(5, 1) & GALLERY_SH_VOLUMES && !(gallery_shadow_passes(5, 1) & (GALLERY_SH_LIMBS | GALLERY_SH_TINT)) && gallery_shadow_passes(5, 1) & GALLERY_SH_FAIRY,
              "CALIBUR: the mesh volumes (no limb prisms, no tint, no range in the viewer), FAIRY's cones for what has no volume");
        CHECK(gallery_shadow_passes(6, 1) & GALLERY_SH_MESH && gallery_shadow_passes(6, 1) & GALLERY_SH_TINT, "WORLD SERIES: the mesh volumes with the two-volume tint");
        CHECK(gallery_shadow_passes(7, 1) & GALLERY_SH_MESH && gallery_shadow_passes(7, 1) & GALLERY_SH_VOLUMES && gallery_shadow_passes(7, 1) & GALLERY_SH_SOFT && gallery_shadow_passes(7, 1) & GALLERY_SH_FAIRY &&
              !(gallery_shadow_passes(7, 1) & (GALLERY_SH_LIMBS | GALLERY_SH_TINT)), "YOKOSUKA (2026-11-03): CALIBUR's mesh volumes and ROCKFORT (LOW)'s soft limbs, FAIRY's cones, no tint");
        for (int pos = 0; pos < GALLERY_SHADOWS; pos++)   /* the vehicles' volumes: CALIBUR, WORLD SERIES (user 2026-10-23) and YOKOSUKA */
            CHECK(!!(gallery_shadow_passes(pos, 1) & GALLERY_SH_VEHICLES) == (pos == 5 || pos == 6 || pos == 7), "%s: vehicle volumes", gallery_shadow_names[pos]);
        float d[3];
        gallery_shadow_dir(d);
        const float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        CHECK(fabsf(len - 1.0f) < 1e-3f && d[2] < -0.70f && d[2] > -0.72f, "the shadow vector leans at most 45 degrees from straight down (%f %f %f)", d[0], d[1], d[2]);
        const float key[3] = GALLERY_KEY_TO_LIGHT;
        CHECK(d[0] * key[0] + d[1] * key[1] < 0.0f, "and points away from the key light (the shadow falls opposite it)");
    }

    /* HELD WEAPONS (her ask 2026-10-26): the Chief holds the assault rifle, both Elites their energy sword, no other entry holds one; the model's maps narrow to the weapon's */
    {
        int cyborg = -1, elite = -1, specops = -1;
        for (unsigned i = 0; i < GALLERY_ENTRIES; i++) {
            if (!strcmp(gallery_catalog[i].tag, "characters\\cyborg\\cyborg")) cyborg = (int)i;
            if (!strcmp(gallery_catalog[i].tag, "characters\\elite\\elite")) elite = (int)i;
            if (!strcmp(gallery_catalog[i].tag, "characters\\elite\\elite_special\\elite_special")) specops = (int)i;
        }
        /* EVERY Elite entry holds the sword (her boot 2026-10-26: Spec Ops held nothing): each tag under characters\elite\ */
        unsigned elites = 0;
        for (unsigned i = 0; i < GALLERY_ENTRIES; i++) {
            if (strncmp(gallery_catalog[i].tag, "characters\\elite\\", 17)) continue;
            const gallery_held_t *h = gallery_entry_held(i);
            elites++;
            CHECK(h && !strcmp(h->weapon, "weapons\\energy sword\\energy sword") && !strcmp(h->marker, "right hand elite"), "%s holds the energy sword at right hand elite", gallery_catalog[i].label);
        }
        CHECK(elites == 2 && specops >= 0, "two Elite entries: ELITE and ELITE, SPEC OPS (%u)", elites);
        CHECK(specops >= 0 && gallery_held_maps((unsigned)specops, 0x39cu) == 0x09cu, "Spec Ops' maps cut to the sword's maps");
        CHECK(cyborg >= 0 && elite >= 0, "the Chief and the Elite are in the catalog");
        const gallery_held_t *chief = cyborg >= 0 ? gallery_entry_held((unsigned)cyborg) : NULL, *sword = elite >= 0 ? gallery_entry_held((unsigned)elite) : NULL;
        CHECK(chief && !strcmp(chief->weapon, "weapons\\assault rifle\\assault rifle") && !strcmp(chief->marker, "right hand"), "the Chief holds the assault rifle at his right hand");
        CHECK(sword && !strcmp(sword->weapon, "weapons\\energy sword\\energy sword") && !strcmp(sword->marker, "right hand elite"), "the Elite holds the energy sword at his right hand elite (node 21)");
        unsigned holders = 0;
        for (unsigned i = 0; i < GALLERY_ENTRIES; i++) holders += gallery_entry_held(i) != NULL;
        CHECK(holders == 3, "three entries hold a weapon: the Chief and both Elites (%u)", holders);
        CHECK(elite >= 0 && gallery_held_maps((unsigned)elite, 0x19fu) == 0x09cu, "the Elite's maps cut to the sword's maps");
        CHECK(gallery_held_maps(0, 0x3ffu) == 0x3ffu, "an entry with no weapon keeps its maps");
    }

    /* BUMP: the per triangle frame and the packed K1 K2 K3 Q (the BSP's bump_setup constants), the light in the triangle's own uv frame */
    {
        const float p0[3] = { 0, 0, 0 }, p1[3] = { 1, 0, 0 }, p2[3] = { 0, 1, 0 };   /* the triangle in the xy plane, normal +z */
        const float t0[2] = { 0, 0 }, t1[2] = { 1, 0 }, t2[2] = { 0, 1 };           /* u along +x, v along +y */
        uint32_t pk = 0;
        const float up[3] = { 0, 0, 1 };
        CHECK(gallery_bump_params(p0, p1, p2, t0, t1, t2, up, &pk), "a plain triangle");
        CHECK((pk >> 24) == 255u - (pk >> 16 & 255u) && (pk >> 16 & 255u) == (unsigned)(0.65f * 255.0f) && (pk >> 8 & 255u) == 0, "light along the normal: K2 0.65, no tilt (%08x)", pk);
        const float side[3] = { 1, 0, 0 };   /* grazing along the tangent: no K2, full K3, angle 0 */
        CHECK(gallery_bump_params(p0, p1, p2, t0, t1, t2, side, &pk), "grazing");
        CHECK((pk >> 16 & 255u) == 0 && (pk >> 8 & 255u) == (unsigned)(0.65f * 255.0f) && (pk & 255u) == 0, "light along +u: K3 full, Q 0 (%08x)", pk);
        const float side_v[3] = { 0, 1, 0 };   /* along +v (the bitangent): Q a quarter turn = 64 */
        CHECK(gallery_bump_params(p0, p1, p2, t0, t1, t2, side_v, &pk) && (pk & 255u) >= 62u && (pk & 255u) <= 66u, "light along +v: Q about 64 (%u)", pk & 255u);
        /* the model turns under a fixed light: rotate the triangle about its normal by a quarter turn; the light's angle in the frame moves by the same */
        const float r0[3] = { 0, 0, 0 }, r1[3] = { 0, 1, 0 }, r2[3] = { -1, 0, 0 };   /* x -> y, y -> -x */
        uint32_t turned = 0;
        CHECK(gallery_bump_params(r0, r1, r2, t0, t1, t2, side, &turned), "rotated triangle");
        CHECK((turned & 255u) >= 190u && (turned & 255u) <= 194u, "a quarter turn of the model moves Q by three quarters of a turn the other way: 192 (%u)", turned & 255u);
        /* mirrored uv flips the handedness (the bitangent), so Q changes sign */
        const float m2[2] = { 0, -1 };
        uint32_t mirrored = 0;
        CHECK(gallery_bump_params(p0, p1, p2, t0, t1, m2, side_v, &mirrored), "mirrored uv");
        CHECK((mirrored & 255u) >= 190u && (mirrored & 255u) <= 194u, "mirrored v: the bitangent flips (%u)", mirrored & 255u);
        /* degenerate: no uv area, no triangle area */
        CHECK(!gallery_bump_params(p0, p1, p2, t0, t0, t0, up, &pk), "no uv area");
        CHECK(!gallery_bump_params(p0, p0, p0, t0, t1, t2, up, &pk), "no area");
        /* a light behind the surface adds no K2 (saturated), and the flat texel stays at unity: K1 + K2 = 255 always */
        const float below[3] = { 0, 0, -1 };
        CHECK(gallery_bump_params(p0, p1, p2, t0, t1, t2, below, &pk) && (pk >> 16 & 255u) == 0 && (pk >> 24) == 255u, "light behind the surface: K2 0");
        for (int i = 0; i < 360; i += 15) {   /* K1 + K2 = 255 whatever the light */
            const float a = (float)i * 0.0174533f, l[3] = { cosf(a) * 0.6f, sinf(a) * 0.6f, 0.8f };
            CHECK(gallery_bump_params(p0, p1, p2, t0, t1, t2, l, &pk) && (pk >> 24) + (pk >> 16 & 255u) == 255u, "K1 + K2 = 255 at %d degrees", i);
        }
    }

    /* KEY LIGHT (user 2026-10-23): the default is the room's old key, the direction maths, the stick, the D-Pad steps, the clamp, the text, the HUD marker, and the
     * shadow vector that follows it */
    {
        const float old_key[3] = GALLERY_KEY_TO_LIGHT;
        const shz_vec3_t on = shz_vec3_normalize(shz_vec3_init(old_key[0], old_key[1], old_key[2]));
        gallery_key_t k = gallery_key_default();
        float d[3];
        gallery_key_dir(&k, d);
        CHECK(fabsf(d[0] - on.x) < 2e-3f && fabsf(d[1] - on.y) < 2e-3f && fabsf(d[2] - on.z) < 2e-3f, "the default key is the old fixed one (%f %f %f)", d[0], d[1], d[2]);
        CHECK(fabsf(shz_vec3_magnitude(shz_vec3_init(d[0], d[1], d[2])) - 1.0f) < 1e-4f, "a unit vector");
        char t[32];
        gallery_key_text(&k, t, sizeof(t));
        CHECK(!strcmp(t, "AZ 321  EL 45"), "the default reads AZ 321  EL 45 (%s)", t);
        /* the key's shadow vector equals the old fixed one for the default and keeps its lean limit for every key */
        float s_old[3], s_new[3];
        gallery_shadow_dir(s_old);
        gallery_shadow_dir_of(d, s_new);
        CHECK(fabsf(s_old[0] - s_new[0]) < 2e-3f && fabsf(s_old[1] - s_new[1]) < 2e-3f && fabsf(s_old[2] - s_new[2]) < 2e-3f, "the default key's shadow is unchanged");
        for (int az = 0; az < 360; az += 30)
            for (int el = 10; el <= 90; el += 10) {
                const float a = (float)az * 0.0174533f, e = (float)el * 0.0174533f;
                const float v[3] = { cosf(e) * cosf(a), cosf(e) * sinf(a), sinf(e) };
                float sd[3];
                gallery_shadow_dir_of(v, sd);
                const float len = sqrtf(sd[0] * sd[0] + sd[1] * sd[1] + sd[2] * sd[2]);
                CHECK(fabsf(len - 1.0f) < 1e-3f && sd[2] <= -0.7070f, "shadow vector at az %d el %d leans at most 45 degrees (%f)", az, el, sd[2]);
                if (el >= 45) CHECK(sd[0] * v[0] + sd[1] * v[1] + sd[2] * v[2] < -0.99f, "a key above 45 degrees: the shadow runs exactly away from it (az %d el %d)", az, el);
                CHECK(sd[0] * v[0] + sd[1] * v[1] < 1e-4f, "and away from it on the floor (az %d el %d)", az, el);
            }
        /* sticks: right grows the azimuth, up the elevation, dt scales, full deflection is GALLERY_KEY_RATE, the elevation is held between 10 degrees and the zenith, the azimuth wraps */
        gallery_key_t a = { 0.0f, 0.5f };
        gallery_key_stick(&a, 1.0f, 0.0f, 0.5f);
        CHECK(fabsf(a.az - GALLERY_KEY_RATE * 0.5f) < 1e-5f && a.el == 0.5f, "right at full deflection for half a second (%f)", a.az);
        gallery_key_stick(&a, 0.0f, -1.0f, 10.0f);
        CHECK(a.el == GALLERY_KEY_EL_MIN, "the elevation stops at the floor's 10 degrees (%f)", a.el);
        gallery_key_stick(&a, 0.0f, 1.0f, 10.0f);
        CHECK(a.el == GALLERY_KEY_EL_MAX, "and at the zenith (%f)", a.el);
        gallery_key_stick(&a, 3.0f, 0.0f, 0.1f);
        CHECK(fabsf((a.az - GALLERY_KEY_RATE * 0.5f) - GALLERY_KEY_RATE * 0.1f) < 1e-5f, "a stick past 1 counts as 1");
        a.az = 3.1f;
        gallery_key_stick(&a, 1.0f, 0.0f, 0.1f);
        CHECK(a.az < -3.0f && a.az >= -3.14159265f, "the azimuth wraps past pi (%f)", a.az);
        gallery_key_t b = gallery_key_default();
        gallery_key_step(&b, 1, 0);
        CHECK(fabsf(b.az - gallery_key_default().az - GALLERY_KEY_STEP) < 1e-5f, "a D-Pad step is 5 degrees");
        gallery_key_step(&b, 0, 100);
        CHECK(b.el == GALLERY_KEY_EL_MAX, "D-Pad up stops at the zenith");
        gallery_key_step(&b, 0, -100);
        CHECK(b.el == GALLERY_KEY_EL_MIN, "D-Pad down stops at 10 degrees");
        /* a full turn of stick comes back to the same direction (the wrap is seamless) */
        gallery_key_t c = gallery_key_default();
        for (int i = 0; i < 100; i++) gallery_key_stick(&c, 1.0f, 0.0f, 6.2831853f / GALLERY_KEY_RATE / 100.0f);
        CHECK(fabsf(c.az - gallery_key_default().az) < 1e-3f || fabsf(fabsf(c.az - gallery_key_default().az) - 6.2831853f) < 1e-3f, "a full turn returns (%f)", c.az);
        /* the HUD marker: camera at yaw 0 looks along +x (right = -y, up = +z); a key toward the camera (-x) is a dot, a key behind the model (+x) a ring; a key
         * on the camera's right is on the right of the disc; the zenith is the middle top (y = 1 at the horizon-less top? no: the middle, y = 1) */
        const float right[3] = { 0, -1, 0 }, up[3] = { 0, 0, 1 }, fwd[3] = { 1, 0, 0 };
        float mx, my;
        int toward;
        gallery_key_t m1 = { 3.14159265f, 0.0f };   /* -x, at the floor's level */
        gallery_key_marker(&m1, right, up, fwd, &mx, &my, &toward);
        CHECK(toward == 1 && fabsf(mx) < 1e-3f && fabsf(my) < 1e-3f, "toward the camera at the floor: the middle of the disc, a dot (%f %f %d)", mx, my, toward);
        gallery_key_t m2 = { 0.0f, 0.0f };   /* +x: behind the model */
        gallery_key_marker(&m2, right, up, fwd, &mx, &my, &toward);
        CHECK(toward == 0, "behind the model: a ring");
        gallery_key_t m3 = { -1.57079633f, 0.0f };   /* -y is the camera's right */
        gallery_key_marker(&m3, right, up, fwd, &mx, &my, &toward);
        CHECK(mx > 0.99f && fabsf(my) < 1e-3f, "-y is on the right of the disc (%f %f)", mx, my);
        gallery_key_t m4 = { 0.0f, 1.57079633f };
        gallery_key_marker(&m4, right, up, fwd, &mx, &my, &toward);
        CHECK(my > 0.99f && fabsf(mx) < 1e-3f, "the zenith is the top of the disc (%f %f)", mx, my);
        /* the stick maps to the screen: a key on the camera's side moves to the screen's right when the stick goes right, for any camera yaw */
        for (int yaw = 0; yaw < 360; yaw += 45) {
            const float yw = (float)yaw * 0.0174533f;
            const float r2[3] = { sinf(yw), -cosf(yw), 0 }, f2[3] = { cosf(yw), sinf(yw), 0 };
            gallery_key_t near_side = { yw + 3.14159265f, 0.6f };   /* straight toward the camera */
            gallery_key_marker(&near_side, r2, up, f2, &mx, &my, &toward);
            const float x0 = mx;
            gallery_key_stick(&near_side, 1.0f, 0.0f, 0.1f);
            gallery_key_marker(&near_side, r2, up, f2, &mx, &my, &toward);
            CHECK(toward == 1 && mx > x0 + 0.05f, "yaw %d: stick right moves a light on the camera's side to the right (%f -> %f)", yaw, x0, mx);
        }
    }

    /* DETAIL: MEDIUM is the default and Fidelity, HIGH is Xtreme (model_tier.h); the step toggles */
    {
        CHECK(GALLERY_DETAIL_DEFAULT == GALLERY_DETAIL_MEDIUM && gallery_detail_tier(GALLERY_DETAIL_MEDIUM) == MODEL_TIER_FIDELITY && gallery_detail_tier(GALLERY_DETAIL_HIGH) == MODEL_TIER_XTREME,
              "MEDIUM (default) draws Fidelity, HIGH Xtreme");
        CHECK(gallery_detail_step(GALLERY_DETAIL_MEDIUM) == GALLERY_DETAIL_HIGH && gallery_detail_step(GALLERY_DETAIL_HIGH) == GALLERY_DETAIL_MEDIUM, "the step toggles");
        /* the tier table of the Chief's DCMD: Balanced and Fidelity name geometry 1 (MEDIUM), Xtreme geometry 0 (HIGH) */
        uint8_t blob[96 + 32];
        memset(blob, 0, sizeof(blob));
        const uint32_t off = 96, count = (3u << 16) | 1u;
        memcpy(blob + 88, &off, 4);
        memcpy(blob + 92, &count, 4);
        const int16_t rows[3] = { 1, 1, 0 };
        memcpy(blob + 96 + 8, rows, sizeof(rows));
        const float far_pixels = 0.0f;
        memcpy(blob + 96, &far_pixels, 4);
        const model_tier_t t = model_tier_table(blob, sizeof(blob), 1);
        CHECK(t.rows != NULL && t.words == 3, "the tier table parses");
        CHECK(model_tier_geom(&t, 0, gallery_detail_tier(GALLERY_DETAIL_MEDIUM), 0, 2) == 1 && model_tier_geom(&t, 0, gallery_detail_tier(GALLERY_DETAIL_HIGH), 0, 2) == 0,
              "MEDIUM draws geometry 1, HIGH geometry 0");
    }

    /* the viewer's clip rules (her asks 2026-10-25): the pilot starts on the idle of his own graph, the female Spartans on the rifle run, Cortana hides her run and turn clips */
    {
        unsigned pilot = GALLERY_ENTRIES, spartan = GALLERY_ENTRIES, mark = GALLERY_ENTRIES, cortana = GALLERY_ENTRIES;
        for (unsigned i = 0; i < GALLERY_ENTRIES; i++) {
            const char *tag = gallery_catalog[i].tag;
            if (!strcmp(tag, "characters\\pilot\\pilot")) pilot = i;
            if (!strcmp(tag, "outpost\\bodies\\spartan_f_6")) spartan = i;
            if (!strcmp(tag, "outpost\\bodies\\mark_vi_f_7")) mark = i;
            if (!strcmp(tag, "characters\\cortana\\cortana")) cortana = i;
        }
        CHECK(pilot < GALLERY_ENTRIES && !strcmp(gallery_entry_clip(pilot), "idle"), "the pilot starts on the idle of his own graph");
        CHECK(spartan < GALLERY_ENTRIES && gallery_catalog[spartan].tab == GALLERY_TAB_HUMANS && gallery_entry_spartan(spartan) && gallery_entry_clip(spartan) == NULL, "the female Spartan: HUMANS, a Spartan (her stand idle)");
        CHECK(mark < GALLERY_ENTRIES && gallery_catalog[mark].tab == GALLERY_TAB_HUMANS && gallery_entry_spartan(mark) && gallery_entry_clip(mark) == NULL, "the female Mark VI: HUMANS, a Spartan (her stand idle)");
        CHECK(cortana < GALLERY_ENTRIES && !gallery_entry_spartan(cortana) && !gallery_entry_spartan(pilot), "Cortana and the pilot are no Spartans");
        for (unsigned i = 0; i < GALLERY_ENTRIES; i++)
            if (!strcmp(gallery_catalog[i].tag, "characters\\cyborg\\cyborg") || !strcmp(gallery_catalog[i].tag, "characters\\masterchief_h2\\masterchief_h2"))
                CHECK(gallery_entry_spartan(i) && gallery_entry_clip(i) == NULL, "%s: a Spartan, his stand idle", gallery_catalog[i].label);
        CHECK(gallery_entry_pak_only(spartan) && gallery_entry_pak_only(mark), "both are pak-only rows");
        CHECK(cortana < GALLERY_ENTRIES && gallery_entry_clip(cortana) == NULL, "Cortana names no start clip: her idle by the default rule");
        CHECK(!strcmp(gallery_entry_hidden_clip(cortana, 0), "STAND UNARMED MOVE-FRONT") && gallery_entry_hidden_clip(cortana, 2) && !gallery_entry_hidden_clip(cortana, 3), "Cortana hides her run and the two turns");
        CHECK(!gallery_entry_hidden_clip(pilot, 0) && !gallery_entry_hidden_clip(spartan, 0), "nobody else hides a clip");
    }

    if (failures) { printf("gallery_test: %d failures\n", failures); return 1; }
    printf("gallery_test: ok\n");
    return 0;
}
