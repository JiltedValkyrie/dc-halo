/* Host test of src/gallery.h (DREAMCAST MAGIC, the extras model viewer): catalog, map pick, camera limits, mip bias, backdrops. Built by tests/test_gallery.py. */
#include <stdio.h>
#include <string.h>

#include "gallery.h"
#include "map.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

int main(void) {
    /* catalog: every tab has entries, ENEMY's sub-tabs too, no entry without a map, no tab over GALLERY_TAB_MAX */
    uint16_t list[GALLERY_TAB_MAX];
    for (unsigned t = 0; t < GALLERY_TABS; t++) {
        const unsigned subs = t == GALLERY_TAB_ENEMY ? GALLERY_SUBS : 1;
        for (unsigned s = 0; s < subs; s++) {
            unsigned n = gallery_tab_entries(t, s, list, GALLERY_TAB_MAX);
            CHECK(n > 0 && n < GALLERY_TAB_MAX, "tab %u sub %u: %u entries", t, s, n);
        }
    }
    unsigned total = 0;
    for (unsigned t = 0; t < GALLERY_TABS; t++)
        total += gallery_tab_entries(t, t == GALLERY_TAB_ENEMY ? 0 : 0, list, GALLERY_TAB_MAX);
    total += gallery_tab_entries(GALLERY_TAB_ENEMY, GALLERY_SUB_FLOOD, list, GALLERY_TAB_MAX) + gallery_tab_entries(GALLERY_TAB_ENEMY, GALLERY_SUB_FORERUNNER, list, GALLERY_TAB_MAX);
    CHECK(total == GALLERY_ENTRIES, "every entry in one tab: %u of %u", total, (unsigned)GALLERY_ENTRIES);
    for (unsigned i = 0; i < GALLERY_ENTRIES; i++) {
        const gallery_entry_t *e = &gallery_catalog[i];
        CHECK(e->maps && !(e->maps >> MAP_COUNT), "%s maps", e->label);
        CHECK(!e->alt == !e->alt_maps, "%s alt", e->label);
        CHECK(e->tab == GALLERY_TAB_ENEMY || e->sub == 0, "%s sub", e->label);
        CHECK(strlen(e->label) < 24, "%s label width", e->label);
    }
    /* Cortana: only the Halo 2 package, under both of her tags; no other Cortana entry (user ruling 2026-10-22) */
    unsigned cortanas = 0;
    for (unsigned i = 0; i < GALLERY_ENTRIES; i++)
        if (strstr(gallery_catalog[i].tag, "cortana\\")) cortanas++;
    CHECK(cortanas == 1, "one Cortana entry: %u", cortanas);

    /* map pick: the open map when it holds the model, else the first; alt only when the main tag is not on the disc */
    const gallery_entry_t chief = { 0, 0, "C", "a", NULL, 0x3ffu, 0 }, cortana = { 0, 0, "K", "a", "b", 0x201u, 0x090u };
    int alt = 9;
    CHECK(gallery_pick_map(&chief, 0x01fu, 3, &alt) == 3 && alt == 0, "open map kept");
    CHECK(gallery_pick_map(&chief, 0x01fu, -1, &alt) == 0, "first map");
    CHECK(gallery_pick_map(&chief, 0x3e0u, -1, &alt) == 5, "disc 2 first map");
    CHECK(gallery_pick_map(&cortana, 0x01fu, -1, &alt) == 0 && alt == 0, "disc 1 Cortana: a10");
    CHECK(gallery_pick_map(&cortana, 0x01fu, 4, &alt) == 4 && alt == 1, "b40 open: her other tag there");
    CHECK(gallery_pick_map(&cortana, 0x3e0u, -1, &alt) == 7 && alt == 1, "disc 2: c40 before d40 (bit order)");
    CHECK(gallery_pick_map(&cortana, 0x002u, -1, &alt) == -1, "not on this disc");

    /* camera: zoom limits, pan clamp, pitch never over the pole */
    gallery_cam_t c;
    gallery_cam_reset(&c, 1.0f, 0.7f);
    CHECK(c.dist >= gallery_dist_min(&c) && c.dist <= gallery_dist_max(&c), "opening distance %f", c.dist);
    for (int i = 0; i < 200; i++) gallery_cam_step(&c, 0, 0, 0, 0, 1, 0.1f, 0.7f, 0.7f);
    CHECK(c.dist == gallery_dist_min(&c), "zoom in stops at %f", c.dist);
    for (int i = 0; i < 400; i++) gallery_cam_step(&c, 0, 0, 0, 0, -1, 0.1f, 0.7f, 0.7f);
    CHECK(c.dist == gallery_dist_max(&c), "zoom out stops at %f", c.dist);
    for (int i = 0; i < 400; i++) gallery_cam_step(&c, 0, 1, 1, -1, 0, 0.1f, 0.7f, 0.5f);
    CHECK(c.pitch <= GALLERY_PITCH_MAX, "pitch %f", c.pitch);
    CHECK(c.pan_x <= GALLERY_PAN_KEEP * 0.7f * c.dist + 1e-4f && c.pan_y >= -GALLERY_PAN_KEEP * 0.5f * c.dist - 1e-4f, "pan clamped %f %f", c.pan_x, c.pan_y);
    gallery_cam_step(&c, 0, 0, 0, 0, 1, 0.1f, 0.7f, 0.5f);   /* zooming in keeps the centre on screen: the clamp follows the distance */
    CHECK(c.pan_x <= GALLERY_PAN_KEEP * 0.7f * c.dist + 1e-4f, "pan clamped after zoom");
    gallery_cam_t tiny;
    gallery_cam_reset(&tiny, 0.05f, 0.7f);   /* a grenade: the near limit is the margin, not a fraction of nothing */
    CHECK(gallery_dist_min(&tiny) == GALLERY_NEAR_MIN, "tiny near limit");

    /* mip bias: normal up close, never sharper than 0.75, inside the 4 bit field; the header patch touches bits 11:8 only */
    CHECK(gallery_mip_bias(0.0f) == GALLERY_BIAS_NORMAL && gallery_mip_bias(0.5f) == 4, "near normal");
    for (float d = 0.0f; d < 100.0f; d += 0.25f) {
        unsigned b = gallery_mip_bias(d);
        CHECK(b >= 3 && b <= 4, "bias %u at %f", b, d);
    }
    CHECK(gallery_mode2_bias(0xFFFFFFFFu, 3) == 0xFFFFF3FFu && gallery_mode2_bias(0, 4) == 0x400u, "mode2 bits 11:8");

    /* backdrops: grey always, a missing one skipped both ways */
    CHECK(gallery_back_step(GALLERY_BACK_GREY, 1, 0) == GALLERY_BACK_GREY, "grey only");
    CHECK(gallery_back_step(GALLERY_BACK_GREY, 1, 1u << GALLERY_BACK_SKY) == GALLERY_BACK_SKY, "skip space");
    CHECK(gallery_back_step(GALLERY_BACK_GREY, -1, 1u << GALLERY_BACK_SPACE) == GALLERY_BACK_SPACE, "back to space");
    CHECK(gallery_back_step(GALLERY_BACK_SPACE, 0, 1u << GALLERY_BACK_SPACE) == GALLERY_BACK_SPACE, "stay");

    if (failures) { printf("gallery_test: %d failures\n", failures); return 1; }
    printf("gallery_test: ok\n");
    return 0;
}
