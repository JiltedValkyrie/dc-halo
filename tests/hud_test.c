/* Host test for src/hud_layout.c, src/hud_sensor.c and src/hud_sound.c against the real a10 tags.pak (and hud_sprites.pak beside it).
 *   gcc -std=gnu17 -O2 -ffast-math -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/hud_test.c src/hud_layout.c src/hud_sensor.c
 *       src/hud_sound.c -lm -o build/hud_test
 *   build/hud_test [assets_build/a10/tags.pak]
 * Skips (exit 0) when tags.pak is missing; the sprite pak tests skip when hud_sprites.pak is missing. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hud_layout.h"
#include "hud_sensor.h"
#include "hud_sound.h"

#define PISTOL_WPHI 2152u
#define CYBORG_UNHI 1413u
#define FRAG_GRHI 3022u
#define COUNTER_DIGITS 3098u
#define HUD_RETICLES 1221u

static uint8_t *pak;
static uint32_t pak_count;
static char sprites_path[1024];
static int failures;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static const uint8_t *tag(void *user, uint32_t index, uint32_t *size) {
    (void)user;
    for (uint32_t i = 0; i < pak_count; i++) {
        const uint8_t *e = pak + 8 + i * 16;
        uint32_t t, off, sz;
        memcpy(&t, e, 4); memcpy(&off, e + 8, 4); memcpy(&sz, e + 12, 4);
        if (t == index) { if (size) *size = sz; return pak + off; }
    }
    return NULL;
}

static int frame_count(void *user, uint32_t bitmap, int sequence) { (void)user; (void)bitmap; (void)sequence; return 1; }

typedef struct { hud_draw_t d[256]; hud_placement_t pl[256]; int n; } log_t;
static void draw(void *user, const hud_draw_t *d) {
    log_t *l = user;
    if (l->n < 256) {   /* placements can point at the walker's stack copies: keep our own */
        l->d[l->n] = *d;
        if (d->placement) { l->pl[l->n] = *d->placement; l->d[l->n].placement = &l->pl[l->n]; }
        l->n++;
    }
}

static hud_sink_t make_sink(log_t *l) {
    hud_sink_t s = { l, tag, frame_count, draw, NULL };
    return s;
}

static hud_weapon_state_t pistol_state(int loaded, int total) {
    hud_weapon_state_t w;
    memset(&w, 0, sizeof(w));
    w.has_weapon = 1; w.magazine_count = 1; w.zoom_level = -1;
    w.mag[0].can_fire = 1; w.mag[0].rounds_loaded = loaded; w.mag[0].rounds_loaded_max = 12;
    w.mag[0].rounds_remaining = total; w.mag[0].rounds_remaining_max = 120;
    return w;
}

static void test_geometry(void) {
    int x, y;
    hud_calculate_point(HUD_ANCHOR_TOP_LEFT, 30, 40, &x, &y); CHECK(x == 30 && y == 40);
    hud_calculate_point(HUD_ANCHOR_TOP_RIGHT, 30, 40, &x, &y); CHECK(x == 610 && y == 40);
    hud_calculate_point(HUD_ANCHOR_BOTTOM_LEFT, 30, 40, &x, &y); CHECK(x == 30 && y == 440);
    hud_calculate_point(HUD_ANCHOR_BOTTOM_RIGHT, 30, 40, &x, &y); CHECK(x == 610 && y == 440);
    hud_calculate_point(HUD_ANCHOR_CENTER, -5, 7, &x, &y); CHECK(x == 315 && y == 247);
    float b[4];
    hud_bitmap_bounds(HUD_ANCHOR_CENTER, 20, 10, b); CHECK(b[0] == -10 && b[1] == -5 && b[2] == 10 && b[3] == 5);
    hud_bitmap_bounds(HUD_ANCHOR_BOTTOM_RIGHT, 20, 10, b); CHECK(b[0] == -20 && b[1] == -10 && b[2] == 0 && b[3] == 0);
}

/* HUD SIZE (hud_layout.h): 1.0 is OpenCE's placement to the pixel; 1.5 grows a corner offset from its corner (the inset stays), the centre never; 320x240 adds x1.25, capped at 150 % */
static void test_hud_size(void) {
    int x, y;
    CHECK(hud_size == 1.0f && hud_size_of(0, 0) == 1.0f && hud_size_of(1, 0) == 1.25f && hud_size_of(2, 0) == 1.5f);
    CHECK(hud_size_of(0, 1) == 1.25f && hud_size_of(1, 1) == 1.5f && hud_size_of(2, 1) == 1.5f && hud_size_of(9, 0) == 1.5f && hud_size_of(-1, 0) == 1.0f);
    hud_layout_set_inset(24, 18);
    hud_calculate_point(HUD_ANCHOR_BOTTOM_RIGHT, 30, 40, &x, &y); CHECK(x == 610 - 24 && y == 440 - 18);   /* 100 %: unscaled */
    hud_size = 1.5f;
    hud_calculate_point(HUD_ANCHOR_TOP_LEFT, 30, 40, &x, &y); CHECK(x == 24 + 45 && y == 18 + 60);
    hud_calculate_point(HUD_ANCHOR_BOTTOM_RIGHT, 30, 40, &x, &y); CHECK(x == 640 - 24 - 45 && y == 480 - 18 - 60);
    hud_calculate_point(HUD_ANCHOR_CENTER, -5, 7, &x, &y); CHECK(x == 315 && y == 247);   /* the crosshair's centre never grows */
    hud_placement_t pl; memset(&pl, 0, sizeof(pl)); pl.x = 10; pl.y = 10; pl.sx = 1.0f; pl.sy = 1.0f;
    hud_draw_t d; memset(&d, 0, sizeof(d)); d.corner = HUD_ANCHOR_TOP_LEFT; d.placement = &pl; d.scale = 1.0f;
    float qx[4], qy[4];
    hud_quad(&d, 20.0f, 8.0f, qx, qy); CHECK(qx[0] == 24.0f + 15.0f && qx[1] == qx[0] + 30.0f && qy[2] == qy[0] + 12.0f);   /* a corner sprite x1.5 */
    d.corner = HUD_ANCHOR_CENTER; d.has_point = 1; d.px = 320; d.py = 240;
    hud_quad(&d, 20.0f, 8.0f, qx, qy); CHECK(qx[1] - qx[0] == 20.0f);   /* a centre sprite: its own size */
    hud_size = 1.0f;
    d.corner = HUD_ANCHOR_TOP_LEFT; d.has_point = 0;
    hud_quad(&d, 20.0f, 8.0f, qx, qy); CHECK(qx[0] == 34.0f && qx[1] - qx[0] == 20.0f);   /* back to 100 %: OpenCE's */
    hud_layout_set_inset(0, 0);
}

/* HUD MARGIN (hud_layout_set_inset): corner anchors move in from the edges, CENTER does not, 0 is OpenCE's own placement */
static void test_inset(void) {
    int x, y;
    hud_layout_set_inset(24, 18);
    hud_calculate_point(HUD_ANCHOR_TOP_LEFT, 30, 40, &x, &y); CHECK(x == 54 && y == 58);
    hud_calculate_point(HUD_ANCHOR_TOP_RIGHT, 30, 40, &x, &y); CHECK(x == 610 - 24 && y == 58);
    hud_calculate_point(HUD_ANCHOR_BOTTOM_LEFT, 30, 40, &x, &y); CHECK(x == 54 && y == 440 - 18);
    hud_calculate_point(HUD_ANCHOR_BOTTOM_RIGHT, 30, 40, &x, &y); CHECK(x == 610 - 24 && y == 440 - 18);
    hud_calculate_point(HUD_ANCHOR_CENTER, -5, 7, &x, &y); CHECK(x == 315 && y == 247);
    hud_layout_set_inset(-5, -5);   /* negative clamps to 0 */
    hud_calculate_point(HUD_ANCHOR_TOP_LEFT, 30, 40, &x, &y); CHECK(x == 30 && y == 40);

    /* the damage arrows (hudg dmg_*) move in by the same amount */
    hud_state_t s;
    log_t l = { .n = 0 };
    hud_sink_t sink = make_sink(&l);
    uint32_t hudg_size = 0, hudg = HUD_NONE;
    for (uint32_t i = 0; i < pak_count && hudg == HUD_NONE; i++) {   /* the hud globals: the tag that holds the damage arrow bitmap */
        uint32_t t, sz;
        memcpy(&t, pak + 8 + i * 16, 4); memcpy(&sz, pak + 8 + i * 16 + 12, 4);
        if (sz >= sizeof(hud_globals_t)) {
            const hud_globals_t *g = (const hud_globals_t *)tag(NULL, t, &hudg_size);
            if (g && g->dmg_bitmap.index != HUD_NONE && g->dmg_top > 0 && g->dmg_left > 0) hudg = t;
        }
    }
    if (hudg == HUD_NONE) { printf("SKIP inset arrows: no hud globals tag\n"); return; }
    const hud_globals_t *g = (const hud_globals_t *)tag(NULL, hudg, &hudg_size);
    int top[2], left[2], bottom[2], right[2];
    for (int pass = 0; pass < 2; pass++) {
        hud_layout_set_inset(pass ? 24 : 0, pass ? 18 : 0);
        hud_state_init(&s);
        for (int d = 0; d < 4; d++) s.damage_start[d] = 100;
        l.n = 0;
        hud_damage_render(&s, &sink, hudg, 100);
        CHECK(l.n == 4);
        top[pass] = l.d[0].py; left[pass] = l.d[1].px; bottom[pass] = l.d[2].py; right[pass] = l.d[3].px;
    }
    CHECK(top[0] == g->dmg_top && left[0] == g->dmg_left && bottom[0] == HUD_HEIGHT - g->dmg_bottom && right[0] == HUD_WIDTH - g->dmg_right);
    CHECK(top[1] == top[0] + 18 && left[1] == left[0] + 24 && bottom[1] == bottom[0] - 18 && right[1] == right[0] - 24);
    hud_layout_set_inset(0, 0);   /* the inset is static: leave it as OpenCE places the HUD */
}

static void test_flash(void) {
    hud_color_t c;
    memset(&c, 0, sizeof(c));
    c.color = 0xff000000u; c.flash_color = 0xffffffffu; c.flash_period = 1.0f; c.flash_delay = 0.0f; c.number_of_flashes = 1; c.flash_length = 1.0f;
    CHECK(hud_flash_color(&c, 0, 100) == 0xffffffffu);            /* reference 0: the flash colour, as OpenCE */
    CHECK(hud_flash_color(&c, 100, 100) == 0xff000000u);          /* start of a flash: base colour */
    uint32_t mid = hud_flash_color(&c, 100, 115);                 /* half way through: flash colour (sqrt of cos curve peaks) */
    CHECK((mid & 255) > 240);
    CHECK(hud_color_alpha(0x002896ffu) == 0xff2896ffu && hud_color_alpha(0x3c2896ffu) == 0x3c2896ffu);
}

static void test_pistol(void) {
    hud_state_t s;
    log_t l = { .n = 0 };
    hud_sink_t sink = make_sink(&l);
    hud_state_init(&s);
    hud_weapon_state_t w = pistol_state(12, 48);
    hud_weapon_update(&s, &sink, PISTOL_WPHI, &w, 100);
    CHECK(s.render_flags & (1u << XH_AIM));
    hud_crosshairs_draw(&s, &sink, PISTOL_WPHI, &w, 100);
    /* pistol: aim reticle (hud_reticles seq 8, flashes) is drawn flat, at the centre */
    CHECK(l.n >= 1);
    int found = 0;
    for (int i = 0; i < l.n; i++) {
        const hud_draw_t *d = &l.d[i];
        if (d->bitmap == HUD_RETICLES && d->sequence == 8) { found = 1; CHECK(d->corner == HUD_ANCHOR_CENTER); CHECK(d->frame == 0); CHECK((d->argb & 0xffffff) == 0x2896ff); }
    }
    CHECK(found);

    /* target lock: red flash colour */
    l.n = 0;
    w.autoaim_level = 1.0f;
    hud_weapon_update(&s, &sink, PISTOL_WPHI, &w, 101);
    hud_crosshairs_draw(&s, &sink, PISTOL_WPHI, &w, 101);
    found = 0;
    for (int i = 0; i < l.n; i++)
        if (l.d[i].bitmap == HUD_RETICLES && l.d[i].sequence == 8) { found = 1; CHECK((l.d[i].argb & 0xffffff) == 0xff0000); }
    CHECK(found);

    /* ammo hud: statics, meter of rounds loaded, total-ammo digits */
    l.n = 0;
    w.autoaim_level = 0;
    hud_weapon_render(&s, &sink, PISTOL_WPHI, &w, 102, COUNTER_DIGITS);
    int meters = 0, digits = 0;
    for (int i = 0; i < l.n; i++) { meters += l.d[i].meter; digits += l.d[i].bitmap == 3099; }
    CHECK(meters == 1);
    CHECK(digits == 3);   /* 48 total, tag shows leading zeros: 048 */
    printf("pistol hud: %d draws, %d meters, %d digits\n", l.n, meters, digits);
    for (int i = 0; i < l.n; i++)
        printf("  bitmap %u seq %d frame %d corner %d meter %d alpha %d/%d argb %08x\n", l.d[i].bitmap, l.d[i].sequence, l.d[i].frame, l.d[i].corner,
               l.d[i].meter, l.d[i].alpha_lit, l.d[i].alpha_flash, l.d[i].argb);

    /* empty magazine and no reserve: the fired-with-no-ammo crosshair latches and expires after its flash duration */
    w = pistol_state(0, 0);
    w.primary_trigger = 1;
    hud_weapon_update(&s, &sink, PISTOL_WPHI, &w, 200);
    CHECK(s.crosshair[XH_FIRED_NO_AMMO] == 200);
}

static void test_no_weapon(void) {   /* the cryo tube: no weapon, ui\hud\empty (tag 3092) still draws without touching a missing magazine */
    hud_state_t s;
    log_t l = { .n = 0 };
    hud_sink_t sink = make_sink(&l);
    hud_state_init(&s);
    hud_weapon_state_t w;
    memset(&w, 0, sizeof(w));
    w.magazine_count = 1; w.zoom_level = -1;
    hud_weapon_update(&s, &sink, 3092u, &w, 5);
    hud_crosshairs_draw(&s, &sink, 3092u, &w, 5);
    hud_weapon_render(&s, &sink, 3092u, &w, 5, COUNTER_DIGITS);
    printf("empty weapon hud: %d draws\n", l.n);
    for (int i = 0; i < l.n; i++) CHECK(l.d[i].bitmap != HUD_RETICLES || l.d[i].sequence != 8);   /* no aim reticle without a weapon */
}

static void test_unit(void) {
    hud_state_t s;
    log_t l = { .n = 0 };
    hud_sink_t sink = make_sink(&l);
    hud_state_init(&s);
    hud_unit_state_t u = { .shield = 1.0f, .body = 1.0f };
    hud_unit_update(&s, &u, 10);
    hud_unit_render(&s, &sink, CYBORG_UNHI, &u, 10, 0);
    int meters = 0;
    for (int i = 0; i < l.n; i++) meters += l.d[i].meter;
    CHECK(meters == 2);   /* shield + health */
    printf("cyborg hud full: %d draws\n", l.n);
    for (int i = 0; i < l.n; i++)
        printf("  bitmap %u seq %d corner %d meter %d alpha %d/%d argb %08x min %08x max %08x\n", l.d[i].bitmap, l.d[i].sequence, l.d[i].corner,
               l.d[i].meter, l.d[i].alpha_lit, l.d[i].alpha_flash, l.d[i].argb, l.d[i].argb_min, l.d[i].argb_max);

    /* shield hit: the memory stays at the old value and fades over time */
    u.shield = 0.4f;
    hud_unit_update(&s, &u, 11);
    CHECK(s.last_shield == 1.0f && s.fade_time == 0.0f);
    hud_unit_update(&s, &u, 11 + 15);
    CHECK(s.last_shield == 0.4f);
}

/* The two meter draws (shield, health) of a unit render, in OpenCE's order. */
typedef struct { hud_draw_t shield, health; int meters; } meters_t;
static meters_t render_meters(const hud_unit_state_t *u, hud_state_t *s, int32_t now) {
    log_t l = { .n = 0 };
    hud_sink_t sink = make_sink(&l);
    meters_t m;
    memset(&m, 0, sizeof(m));
    hud_unit_render(s, &sink, CYBORG_UNHI, u, now, 0);
    for (int i = 0; i < l.n; i++)
        if (l.d[i].meter) { if (m.meters == 0) m.shield = l.d[i]; else if (m.meters == 1) m.health = l.d[i]; m.meters++; }
    return m;
}

/* The fill thresholds the sink draws pips by (hud_draw_meter's min_alpha / max_alpha): partial fill and the shield-hit ghost. */
static void test_meter_fill(void) {
    hud_state_t s;
    hud_state_init(&s);
    hud_unit_state_t u = { .shield = 1.0f, .body = 1.0f };
    hud_unit_update(&s, &u, 10);
    meters_t full = render_meters(&u, &s, 10);
    CHECK(full.meters == 2);
    CHECK(full.shield.alpha_lit == full.shield.alpha_flash);   /* nothing to ghost at full shield */
    CHECK(full.shield.alpha_lit > 0 && full.health.alpha_lit > 0);

    hud_state_init(&s);   /* half health, half shield: both thresholds sit strictly between empty and full */
    u.shield = 0.5f; u.body = 0.5f;
    hud_unit_update(&s, &u, 10);
    meters_t half = render_meters(&u, &s, 10);
    CHECK(half.health.alpha_lit > 0 && half.health.alpha_lit < full.health.alpha_lit);
    CHECK(half.shield.alpha_lit > 0 && half.shield.alpha_lit < full.shield.alpha_lit);
    CHECK(half.health.alpha_lit == half.health.alpha_flash);
    u.body = 0.25f;
    CHECK(render_meters(&u, &s, 10).health.alpha_lit < half.health.alpha_lit);   /* monotonic in the value */

    /* shield hit: the memory holds the old value for 15 ticks, the band between the two thresholds is the flash ghost */
    hud_state_init(&s);
    u.shield = 1.0f; u.body = 1.0f;
    hud_unit_update(&s, &u, 10);
    u.shield = 0.4f;
    hud_unit_update(&s, &u, 11);
    meters_t hit = render_meters(&u, &s, 11);
    CHECK(hit.shield.alpha_lit < full.shield.alpha_lit);
    CHECK(hit.shield.alpha_flash > hit.shield.alpha_lit);
    CHECK(hit.shield.alpha_flash == full.shield.alpha_flash);          /* the ghost reaches back to the remembered full shield */
    CHECK((hit.shield.argb_flash & 0xffffff) != 0);                     /* and is drawn in a visible colour (hud_draw.c:1921) */
    hud_unit_update(&s, &u, 11 + 15);   /* the memory catches up: no ghost left */
    meters_t after = render_meters(&u, &s, 26);
    CHECK(after.shield.alpha_flash == after.shield.alpha_lit);
}

/* shield 0.6 * value_scale 198 = 118.8: fast_ftol rounds to 119, a truncating cast would give 118 (hud_unit.c:1026-1033) */
static void test_meter_rounding(void) {
    hud_state_t s;
    hud_state_init(&s);
    hud_unit_state_t u = { .shield = 0.6f, .body = 1.0f };
    hud_unit_update(&s, &u, 10);
    meters_t a = render_meters(&u, &s, 10);
    u.shield = 119.0f / 198.0f;   /* exactly 119 after scaling */
    meters_t b = render_meters(&u, &s, 10);
    u.shield = 118.0f / 198.0f;
    meters_t c = render_meters(&u, &s, 10);
    CHECK(b.shield.alpha_lit != c.shield.alpha_lit);   /* the lattice is fine enough to tell 118 from 119 */
    CHECK(a.shield.alpha_lit == b.shield.alpha_lit);   /* 118.8 -> 119, not 118 */
}

static int count_bitmaps(const log_t *l, uint32_t bitmap) {
    int n = 0;
    for (int i = 0; i < l->n; i++) n += l->d[i].bitmap == bitmap;
    return n;
}

/* the a10 tutorial's script flags (scripted_hud_show_* / scripted_hud_blink_*): a hidden panel is not drawn at all, a blinking one
 * draws with the flash colour, the others are not touched */
static void test_script_flags(void) {
    hud_state_t s;
    log_t l = { .n = 0 };
    hud_sink_t sink = make_sink(&l);
    hud_state_init(&s);
    hud_unit_state_t u = { .shield = 1.0f, .body = 1.0f };
    hud_unit_update(&s, &u, 10);
    hud_unit_render(&s, &sink, CYBORG_UNHI, &u, 10, 1);
    int all = l.n, meters_all = 0;
    for (int i = 0; i < l.n; i++) meters_all += l.d[i].meter;
    CHECK(all == 6 && meters_all == 2);   /* shield and health (bar + panel each), the tracker's two panels */
    l.n = 0; u.hide_health = 1;
    hud_unit_render(&s, &sink, CYBORG_UNHI, &u, 10, 1);
    CHECK(l.n == all - 2);                /* health meter and its background gone, nothing else */
    l.n = 0; u.hide_shield = 1;
    hud_unit_render(&s, &sink, CYBORG_UNHI, &u, 10, 1);
    CHECK(l.n == all - 4);
    l.n = 0; u.hide_motion = 1;
    hud_unit_render(&s, &sink, CYBORG_UNHI, &u, 10, 1);
    CHECK(l.n == 0 && count_bitmaps(&l, 1415) == 0);   /* the cyborg HUD has no unit background of its own: nothing left */
    /* blinking: the colour moves off the base colour at a flash phase */
    memset(&u, 0, sizeof(u));
    u.shield = 1.0f; u.body = 1.0f;
    u.blink_health = 1;
    l.n = 0;
    hud_unit_render(&s, &sink, CYBORG_UNHI, &u, 10 + 5, 0);
    CHECK(s.health_flash == 15);          /* the flash clock starts the tick the blink does */
    uint32_t blink_bg = 0;
    for (int i = 0; i < l.n; i++) if (l.d[i].bitmap == 1414 && l.d[i].sequence == 2) blink_bg = l.d[i].argb;
    u.blink_health = 0;
    l.n = 0;
    hud_unit_render(&s, &sink, CYBORG_UNHI, &u, 10 + 20, 0);
    CHECK(s.health_flash == -1);
    uint32_t steady_bg = 0;
    for (int i = 0; i < l.n; i++) if (l.d[i].bitmap == 1414 && l.d[i].sequence == 2) steady_bg = l.d[i].argb;
    CHECK(blink_bg != 0 && steady_bg == 0xdcaad5ffu);
}

static void test_grenade(void) {
    hud_state_t s;
    log_t l = { .n = 0 };
    hud_sink_t sink = make_sink(&l);
    hud_state_init(&s);
    hud_grenade_render(&s, &sink, FRAG_GRHI, 2, 10, COUNTER_DIGITS);
    printf("grenade hud: %d draws\n", l.n);
    CHECK(l.n >= 1);
}

/* build/hud_test --dump pistol|rifle|none: one draw per line for tools to composite a frame preview */
static void dump_draw(const hud_draw_t *d) {
    printf("D %u %d %d %d %d %d %.3f %.3f %.3f %08x %d %d %d %08x %08x %08x %d %d %d\n", d->bitmap, d->sequence, d->frame, d->corner,
           d->placement ? d->placement->x : 0, d->placement ? d->placement->y : 0, d->placement ? d->placement->sx : 1, d->placement ? d->placement->sy : 1,
           d->scale, d->argb, d->meter, d->alpha_lit, d->alpha_flash, d->argb_min, d->argb_max, d->argb_flash, d->has_point, d->px, d->py);
}

static void dump(const char *which) {
    hud_state_t s;
    log_t l = { .n = 0 };
    hud_sink_t sink = make_sink(&l);
    hud_state_init(&s);
    hud_weapon_state_t w = pistol_state(12, 48);
    uint32_t wphi = !strcmp(which, "rifle") ? 1212u : PISTOL_WPHI;
    if (!strcmp(which, "rifle")) { w.mag[0].rounds_loaded = 60; w.mag[0].rounds_loaded_max = 60; w.mag[0].rounds_remaining = 240; }
    hud_unit_state_t u = { .shield = 0.8f, .body = 1.0f };
    hud_weapon_update(&s, &sink, wphi, &w, 100);
    hud_unit_update(&s, &u, 100);
    hud_crosshairs_draw(&s, &sink, wphi, &w, 100);
    hud_weapon_render(&s, &sink, wphi, &w, 100, COUNTER_DIGITS);
    hud_grenade_render(&s, &sink, FRAG_GRHI, 2, 100, COUNTER_DIGITS);
    hud_unit_render(&s, &sink, CYBORG_UNHI, &u, 100, 1);
    for (int i = 0; i < l.n; i++) dump_draw(&l.d[i]);
}

static void test_sensor(void) {
    hud_sensor_t sensor;
    log_t l = { .n = 0 };
    hud_sink_t sink = make_sink(&l);
    hud_sensor_unit_t units[3];
    memset(units, 0, sizeof(units));
    units[0] = (hud_sensor_unit_t){ 1, { 10, 0, 0 }, 1, 1, 0, 0 };     /* ahead (yaw 0 faces +x) */
    units[1] = (hud_sensor_unit_t){ 1, { 0, -10, 0 }, 1, 1, 0, 0 };    /* to the right: right_axis = (sin yaw, -cos yaw) */
    units[2] = (hud_sensor_unit_t){ 1, { 30, 0, 0 }, 1, 1, 0, 0 };     /* out of the 20 wu range */
    hud_sensor_in_t in = { { 0, 0, 0 }, 0.0f, 20.0f, 32.0f, 0.0002f, units, 3 };
    hud_sensor_reset(&sensor);
    hud_sensor_tick(&sensor, 15, &in);   /* a scan tick */
    hud_sensor_draw(&sensor, &in, &sink, 3100, 41, 439, 15);
    CHECK(l.n == 2);   /* the far unit has no blip */
    const hud_draw_t *ahead = &l.d[0], *right = &l.d[1];
    CHECK(ahead->px == 41 && ahead->py < 439 - 20);          /* forward is up the panel, on its axis */
    CHECK(right->px > 41 + 20 && right->py == 439);          /* the right is the panel's right: x is flipped (-1/32), as the Xbox */
    /* distance 10 of range 20: 20 * 0.5^0.7 = 12.3 -> 12.3 * (32/20) px = 19.7 px, then 42/32 */
    CHECK(ahead->py == 439 - (int)(19.7f * 42.0f / 32.0f));
    CHECK(ahead->diameter >= 4.0f && ahead->corner == HUD_ANCHOR_CENTER && ahead->has_point);
    CHECK((ahead->argb & 0xffffff) == 0xff0000);               /* an enemy blip is red; a friend yellow (1,1,0), the player's own unit orange (1,0.5,0) */
    {   hud_sensor_t own; hud_sensor_unit_t u = { 1, { 3, 0, 0 }, 1, 0, 0, 1 };
        hud_sensor_in_t oin = { { 0, 0, 0 }, 0.0f, 20.0f, 32.0f, 0.0002f, &u, 1 };
        l.n = 0; hud_sensor_reset(&own); hud_sensor_tick(&own, 15, &oin); hud_sensor_draw(&own, &oin, &sink, 3100, 41, 439, 15);
        CHECK(l.n == 1 && (l.d[0].argb & 0xffffff) == 0xff7f00);
        u.self = 0; l.n = 0; hud_sensor_reset(&own); hud_sensor_tick(&own, 15, &oin); hud_sensor_draw(&own, &oin, &sink, 3100, 41, 439, 15);
        CHECK(l.n == 1 && (l.d[0].argb & 0xffffff) == 0xffff00);   /* a friend */
        l.n = 2; }
    /* a tick later (no scan until tick 30) the blips ripple: older slots draw at growing size, fading */
    l.n = 0;
    hud_sensor_tick(&sensor, 16, &in);
    hud_sensor_draw(&sensor, &in, &sink, 3100, 41, 439, 16);
    CHECK(l.n == 4);
    CHECK(l.d[2].diameter > l.d[0].diameter);
    CHECK((l.d[0].argb & 0xff0000) > (l.d[2].argb & 0xff0000));   /* the newest is the brightest */
    /* a unit that stops moving drops out */
    units[0].moving = 0;
    l.n = 0;
    hud_sensor_tick(&sensor, 17, &in);
    hud_sensor_draw(&sensor, &in, &sink, 3100, 41, 439, 17);
    CHECK(l.n == 5);   /* the old ripples of both, the new slot only the right unit's */
}

/* ---- hud_sprites.pak: the C parser against the exporter's layout, and the pip selection per meter ---- */
static uint8_t *sprite_pak;
static uint32_t sprite_pak_size;
static hud_sprites_t spr;

static int load_sprite_pak(void) {
    FILE *f = fopen(sprites_path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    sprite_pak = malloc((size_t)n);
    if (!sprite_pak || fread(sprite_pak, 1, (size_t)n, f) != (size_t)n) { printf("FAIL read %s\n", sprites_path); failures++; fclose(f); return 0; }
    fclose(f);
    sprite_pak_size = (uint32_t)n;
    return 1;
}

static const hud_spr_meter_t *meter_of(const hud_draw_t *d) {   /* bitmap tag, sequence -> sprite -> meter table (hud_game.c sprite_index) */
    for (uint32_t i = 0; i < spr.sheet_count; i++) {
        if (spr.sheets[i].tag != d->bitmap || (uint32_t)d->sequence >= spr.sheets[i].seq_count) continue;
        const hud_spr_seq_t *q = &spr.seqs[spr.sheets[i].first_seq + (uint32_t)d->sequence];
        for (uint32_t k = 0; k < spr.meter_count; k++) if (q->count && spr.meters[k].sprite == q->first) return &spr.meters[k];
    }
    return NULL;
}

static uint32_t lit_count(const hud_spr_meter_t *mt, const hud_draw_t *d, uint32_t counts[3]) {   /* pips per band, the sink's own selection */
    hud_meter_band_t b[3];
    int n = hud_meter_bands(d, b);
    uint32_t total = 0, first;
    counts[0] = counts[1] = counts[2] = 0;
    for (int i = 0; i < n; i++) {
        counts[b[i].kind] = hud_pip_range(&spr.pips[mt->first], mt->count, b[i].above, b[i].up_to, &first);
        total += counts[b[i].kind];
    }
    return total;
}

/* Screen area (0..1 of the sprite) of the pips a draw lights: counts alone mislead, a dense stripe pattern holds many thin pips per area */
static float lit_area(const hud_spr_meter_t *mt, const hud_draw_t *d, float *flash_area) {
    hud_meter_band_t b[3];
    int n = hud_meter_bands(d, b);
    float lit = 0, flash = 0;
    for (int i = 0; i < n; i++) {
        uint32_t first, count = hud_pip_range(&spr.pips[mt->first], mt->count, b[i].above, b[i].up_to, &first);
        for (uint32_t k = 0; k < count; k++) {
            const hud_pip_t *p = &spr.pips[mt->first + first + k];
            float a = ((p->xr0 - p->xl0) + (p->xr1 - p->xl1)) * 0.5f * (p->y1 - p->y0);
            if (b[i].kind == HUD_BAND_LIT) lit += a; else if (b[i].kind == HUD_BAND_FLASH) flash += a;
        }
    }
    if (flash_area) *flash_area = flash;
    return lit;
}

static void test_pip_range(void) {
    hud_pip_t p[6];
    memset(p, 0, sizeof(p));
    const uint16_t alpha[6] = { 10, 20, 20, 30, 200, 255 };
    for (int i = 0; i < 6; i++) p[i].alpha = alpha[i];
    uint32_t first, n;
    n = hud_pip_range(p, 6, 0, 255, &first); CHECK(first == 0 && n == 6);
    n = hud_pip_range(p, 6, 0, 20, &first); CHECK(first == 0 && n == 3);      /* (0, 20]: both pips of 20 */
    n = hud_pip_range(p, 6, 20, 30, &first); CHECK(first == 3 && n == 1);     /* (20, 30] */
    n = hud_pip_range(p, 6, 30, 255, &first); CHECK(first == 4 && n == 2);
    n = hud_pip_range(p, 6, 255, 255, &first); CHECK(n == 0);
    n = hud_pip_range(p, 6, 0, 9, &first); CHECK(n == 0);
    n = hud_pip_range(p, 0, 0, 255, &first); CHECK(n == 0);

    hud_draw_t d;                                   /* the sink's split: lit, then the flash band, then the background; each pip once */
    memset(&d, 0, sizeof(d));
    hud_meter_band_t b[3];
    d.alpha_lit = 100; d.alpha_flash = 100; d.argb_flash = 0xff0000; d.argb_empty = 0xff000000u;   /* black background, keeps dst: no-op */
    CHECK(hud_meter_bands(&d, b) == 1 && b[0].kind == HUD_BAND_LIT && b[0].above == 0 && b[0].up_to == 100);
    d.alpha_flash = 180;
    CHECK(hud_meter_bands(&d, b) == 2 && b[1].kind == HUD_BAND_FLASH && b[1].above == 100 && b[1].up_to == 180);
    d.argb_flash = 0;   /* stage 3 lights every texel below max_alpha, flash colour or not */
    CHECK(hud_meter_bands(&d, b) == 2);
    d.argb_empty = 0x00112233u;
    CHECK(hud_meter_bands(&d, b) == 3 && b[2].kind == HUD_BAND_EMPTY && b[2].above == 180 && b[2].up_to == 256);
    d.argb_empty = 0x80000000u;   /* a black background that dims the destination still draws */
    CHECK(hud_meter_bands(&d, b) == 3);
    d.alpha_lit = -4;   /* a negative threshold lights nothing */
    CHECK(hud_meter_bands(&d, b) >= 1 && b[0].up_to == 0);

    /* pip colours: the combiner at the pip's intensity (alpha - 1) */
    memset(&d, 0, sizeof(d));
    d.meter_fade = 0.75f; d.meter_intensity = 1.0f;
    d.alpha_lit = d.alpha_flash = 242;   /* a10 rifle, 60 rounds: am 4, ab 2 */
    d.argb_min = (242u << 24) | 0x002896ffu; d.argb_max = 0x002896ffu; d.argb_flash = 242u << 24; d.argb_empty = 0xff00254au;
    CHECK(hud_meter_pip_argb(&d, 241, 255) == 0xbf2896ffu);   /* lit: tag colour, alpha fade (dst * 0.75) */
    CHECK(hud_meter_pip_argb(&d, 5, 255) == 0xbf2896ffu);     /* min = max: no gradient, every round the same colour */
    CHECK(hud_meter_pip_argb(&d, 245, 255) == 0xff00254au);   /* empty: background colour, dst kept */
    CHECK(hud_meter_pip_argb(&d, 241, 0) == 0xbf000000u);     /* coverage scales rgb only */
    d.meter_intensity = 0.5f;                                 /* opacity 0.5 halves the source */
    CHECK((hud_meter_pip_argb(&d, 241, 255) & 255) == 128);
    memset(&d, 0, sizeof(d));
    d.meter_fade = 1.0f; d.meter_intensity = 1.0f; d.argb_empty = 0xff000000u;
    d.alpha_lit = d.alpha_flash = 255; d.argb_max = 0x0000ffu;   /* gradient by intensity, not position */
    CHECK((hud_meter_pip_argb(&d, 52, 255) & 255) == 51);
    d.argb_max = 0; d.alpha_lit = 128; d.alpha_flash = 200; d.argb_flash = (200u << 24) | 0xff0000u;
    CHECK(((hud_meter_pip_argb(&d, 129, 255) >> 16) & 255) == 255);   /* at the lit threshold: full flash */
    uint32_t glow = (hud_meter_pip_argb(&d, 113, 255) >> 16) & 255;      /* 16 levels below: half */
    CHECK(glow > 120 && glow < 135);
    CHECK(((hud_meter_pip_argb(&d, 97, 255) >> 16) & 255) == 0);       /* 32 below: none */
}

/* One round fired turns off exactly one bullet: the lit pips of an n-round magazine cover n distinct thresholds, and the lit colour does
 * not change with the count (the meter must not fade as it empties). */
static void test_ammo_rounds(uint32_t wphi, int capacity) {
    uint32_t lit_colour = 0;
    for (int n = capacity; n >= 0; n--) {
        hud_state_t s;
        log_t l = { .n = 0 };
        hud_sink_t sink = make_sink(&l);
        hud_state_init(&s);
        hud_weapon_state_t w = pistol_state(n, 48);
        w.mag[0].rounds_loaded_max = capacity;
        hud_weapon_update(&s, &sink, wphi, &w, 100);
        l.n = 0;
        hud_weapon_render(&s, &sink, wphi, &w, 100, COUNTER_DIGITS);
        const hud_draw_t *d = NULL;
        for (int i = 0; i < l.n && !d; i++) if (l.d[i].meter) d = &l.d[i];
        CHECK(d != NULL);
        if (!d) return;
        const hud_spr_meter_t *mt = meter_of(d);
        CHECK(mt != NULL);
        if (!mt) return;
        uint32_t first, count = hud_pip_range(&spr.pips[mt->first], mt->count, 0, d->alpha_flash, &first);
        int distinct = 0, last = -1;
        for (uint32_t k = 0; k < count; k++) {
            const hud_pip_t *p = &spr.pips[mt->first + first + k];
            if (p->alpha != last) { distinct++; last = p->alpha; }
            uint32_t c = hud_meter_pip_argb(d, p->alpha, 255);
            if (!lit_colour) lit_colour = c;
            CHECK(c == lit_colour);
        }
        if (distinct != n) printf("FAIL weapon %u: %d rounds light %d thresholds\n", wphi, n, distinct);
        CHECK(distinct == n);
    }
}

static void test_sprite_pak(void) {
    if (!load_sprite_pak()) { printf("SKIP sprite pak tests: %s missing\n", sprites_path); return; }
    CHECK(hud_sprites_parse(sprite_pak, sprite_pak_size, &spr) == 0);   /* magic and exact size: 28-byte sprite / pip, 12-byte meter records */
    CHECK(spr.meter_count > 0 && spr.pip_count > spr.meter_count);
    hud_sprites_t scratch;
    CHECK(hud_sprites_parse(sprite_pak, sprite_pak_size - 4, &scratch) < 0);   /* a truncated file is refused */
    uint8_t *bad = malloc(sprite_pak_size);
    memcpy(bad, sprite_pak, sprite_pak_size);
    bad[0] = 'X';
    CHECK(hud_sprites_parse(bad, sprite_pak_size, &scratch) < 0);
    free(bad);
    for (uint32_t i = 0; i < spr.meter_count; i++) {   /* every table ascends and stays in the sprite, no empty meter */
        const hud_spr_meter_t *m = &spr.meters[i];
        CHECK(m->count > 0 && m->sprite < spr.sprite_count);
        for (uint32_t k = 1; k < m->count; k++) CHECK(spr.pips[m->first + k - 1].alpha <= spr.pips[m->first + k].alpha);
        CHECK(m->count <= 1200);   /* the TA budget (docs/archive/feature/HUD.md): one strip per pip, the densest a10 meter has 1122 */
    }

    /* half health lights about half of the health meter's pips, and full health all of them that a threshold can reach */
    hud_state_t s;
    hud_state_init(&s);
    hud_unit_state_t u = { .shield = 1.0f, .body = 1.0f };
    hud_unit_update(&s, &u, 10);
    meters_t full = render_meters(&u, &s, 10);
    const hud_spr_meter_t *hm = meter_of(&full.health), *sm = meter_of(&full.shield);
    CHECK(hm && sm);
    if (!hm || !sm) return;
    uint32_t counts[3], full_lit = lit_count(hm, &full.health, counts);
    uint32_t sfull = lit_count(sm, &full.shield, counts);
    CHECK(full_lit > 0 && sfull > 0);
    hud_state_init(&s);
    u.body = 0.5f; u.shield = 0.5f;
    hud_unit_update(&s, &u, 10);
    meters_t half = render_meters(&u, &s, 10);
    uint32_t half_lit = lit_count(hm, &half.health, counts);
    CHECK(half_lit > 0 && half_lit < full_lit);
    CHECK(counts[HUD_BAND_FLASH] == 0);
    float flash_area, health_full = lit_area(hm, &full.health, NULL), health_half = lit_area(hm, &half.health, &flash_area);
    CHECK(health_half > health_full * 0.25f && health_half < health_full * 0.75f);   /* half health: about half the lit area, not empty or full */
    CHECK(flash_area == 0.0f);
    uint32_t shalf = lit_count(sm, &half.shield, counts);
    CHECK(shalf > 0 && shalf < sfull);
    /* (the a10 shield sprite's texel alphas only span 126..192, so its fill is not linear in area: docs/archive/feature/HUD.md item 2) */
    float shield_full = lit_area(sm, &full.shield, NULL), shield_half = lit_area(sm, &half.shield, NULL);
    CHECK(shield_half > 0.0f && shield_half < shield_full);
    /* the shield-hit ghost: pips between the new and the remembered value are in the flash band, none are drawn twice */
    hud_state_init(&s);
    u.shield = 1.0f; u.body = 1.0f;
    hud_unit_update(&s, &u, 10);
    u.shield = 0.4f;
    hud_unit_update(&s, &u, 11);
    meters_t hit = render_meters(&u, &s, 11);
    uint32_t drawn = lit_count(sm, &hit.shield, counts);
    CHECK(counts[HUD_BAND_LIT] > 0 && counts[HUD_BAND_FLASH] > 0 && counts[HUD_BAND_LIT] < sfull);
    CHECK(drawn <= sm->count);
    float ghost, lit = lit_area(sm, &hit.shield, &ghost);
    CHECK(lit > 0.0f && ghost > 0.0f && lit < shield_full);
    printf("pips: health %u of %u (full %u, half %u), shield %u (full %u, half %u), ghost lit %u + flash %u + empty %u\n", hm->count, spr.pip_count,
           full_lit, half_lit, sm->count, sfull, shalf, counts[0], counts[1], counts[2]);
    test_ammo_rounds(1212u, 60);
    test_ammo_rounds(PISTOL_WPHI, 12);
}

/* ---- warning sounds: the flag word and the per-flag player (hud_sound.c) ---- */
typedef struct { int plays[HUD_SOUND_COUNT], stops, next_chan, last_stopped; uint32_t last_tag; int last_volume; uint32_t ms; } snd_log_t;
static int snd_play(void *user, uint32_t tag, int volume) {
    snd_log_t *l = user;
    for (int i = 0; i < HUD_SOUND_COUNT; i++) if (hud_sound_tags[i] == tag) l->plays[i]++;
    l->last_tag = tag; l->last_volume = volume;
    return l->next_chan++;
}
static void snd_stop(void *user, int chan) { snd_log_t *l = user; l->stops++; l->last_stopped = chan; }
static uint32_t snd_ms(void *user, uint32_t tag) { (void)tag; return ((snd_log_t *)user)->ms; }

static hud_sound_in_t alive(float shield, float health) {
    return (hud_sound_in_t){ .visible = 1, .shield = shield, .health = health, .last_shield = shield };
}

static void test_sound_flags(void) {
    CHECK(hud_sound_tags[0] == 1418 && hud_sound_tags[1] == 1416 && hud_sound_tags[2] == 1420 && hud_sound_tags[3] == 1422 && hud_sound_tags[4] == 1424);
    hud_sound_in_t in = alive(1.0f, 1.0f);
    CHECK(hud_sound_flags(&in) == 0);
    in.shield_charging = 1; in.shield = 0.5f; in.last_shield = 0.5f;
    CHECK(hud_sound_flags(&in) == 1u);
    in.shield_charging = 0; in.shield = 0.2f; in.last_shield = 0.2f;
    CHECK(hud_sound_flags(&in) == 4u);                              /* low: 0 < shield < 0.25 */
    in.shield = 0.0f; in.last_shield = 0.0f;
    CHECK(hud_sound_flags(&in) == 8u);                              /* empty, not also low */
    in.shield = 1.0f; in.last_shield = 1.0f; in.health = 0.2f;
    CHECK(hud_sound_flags(&in) == 16u);
    in = alive(0.4f, 1.0f); in.last_shield = 1.0f;                  /* hit: the held memory above the shield */
    CHECK(hud_sound_flags(&in) == 2u);
    in.last_shield = -1.0f;                                         /* no memory yet: no shield flags (hud_unit.c:454) */
    CHECK(hud_sound_flags(&in) == 0);

    in = alive(0.0f, 0.1f); in.shield_charging = 1; in.last_shield = 1.0f;   /* everything at once, then each gate */
    CHECK(hud_sound_flags(&in) == (1u | 2u | 8u | 16u));
    in.dead = 1; CHECK(hud_sound_flags(&in) == 0); in.dead = 0;
    in.visible = 0; CHECK(hud_sound_flags(&in) == 0); in.visible = 1;
    in.hide_all = 1; CHECK(hud_sound_flags(&in) == 0); in.hide_all = 0;
    in.hide_shield = 1; CHECK(hud_sound_flags(&in) == 16u); in.hide_shield = 0;   /* a hidden shield panel keeps its sounds quiet, health's stay */
    in.hide_health = 1; CHECK(hud_sound_flags(&in) == (1u | 2u | 8u)); in.hide_health = 0;
}

static void test_sound_player(void) {
    snd_log_t l;
    memset(&l, 0, sizeof(l));
    l.ms = 1000;   /* a 1 s clip: re-trigger after 30 + 1 ticks */
    hud_sound_io_t io = { &l, snd_play, snd_stop, snd_ms };
    hud_sound_t s;
    hud_sound_reset(&s);

    /* shield_hit is an impulse: once per rising edge, however long its flag stays set */
    hud_sound_update(&s, &io, 2u, 100);
    hud_sound_update(&s, &io, 2u, 101);
    hud_sound_update(&s, &io, 2u, 300);
    CHECK(l.plays[1] == 1 && l.last_volume == HUD_SND_VOL_HIT && l.stops == 0);
    hud_sound_update(&s, &io, 0u, 301);
    CHECK(l.stops == 0);                                            /* an impulse finishes: nothing stops when its flag clears */
    hud_sound_update(&s, &io, 2u, 310);                             /* second edge, the first clip is long over: nothing to stop */
    CHECK(l.plays[1] == 2 && l.stops == 0);
    hud_sound_update(&s, &io, 0u, 311);
    hud_sound_update(&s, &io, 2u, 320);                             /* third edge while the second clip still plays: it is replaced */
    CHECK(l.plays[1] == 3 && l.stops == 1 && l.last_stopped == 1);  /* hud_sounds.c:93-97 sound_stop_impulse */

    /* a loop starts with its flag, re-triggers every clip length + 1 tick and stops on its channel when the flag clears */
    memset(&l, 0, sizeof(l)); l.ms = 1000; l.next_chan = 5;
    hud_sound_reset(&s);
    hud_sound_update(&s, &io, 4u, 1000);
    CHECK(l.plays[2] == 1 && l.last_volume == HUD_SND_VOL_LOOP);
    hud_sound_update(&s, &io, 4u, 1030);                            /* clip still running (ends at 1031) */
    CHECK(l.plays[2] == 1);
    hud_sound_update(&s, &io, 4u, 1031);
    CHECK(l.plays[2] == 2);
    hud_sound_update(&s, &io, 0u, 1040);                            /* flag clear mid clip: stopped, on the second clip's channel */
    CHECK(l.stops == 1 && l.last_stopped == 6);
    hud_sound_update(&s, &io, 0u, 1050);
    CHECK(l.stops == 1);                                            /* nothing left to stop */
    hud_sound_update(&s, &io, 4u, 1060);
    CHECK(l.plays[2] == 3);                                         /* flag set again: starts at once */
    hud_sound_update(&s, &io, 0u, 1200);                            /* clip ended at 1091: its channel may be reused, do not stop it */
    CHECK(l.stops == 1);

    /* the heartbeat plays at its own volume; the loops of different flags are independent */
    hud_sound_update(&s, &io, 16u | 8u, 1300);
    CHECK(l.plays[3] == 1 && l.plays[4] == 1 && l.last_volume == HUD_SND_VOL_HEART);
    hud_sound_update(&s, &io, 8u, 1301);
    CHECK(l.stops == 2);                                            /* only the heartbeat's flag cleared */

    /* silence / reset: every running loop stops once, never an impulse */
    hud_sound_update(&s, &io, 2u | 4u | 1u, 1400);
    int before = l.stops;
    hud_sound_stop_loops(&s, &io);
    CHECK(l.stops == before + 2);                                   /* shield_charge and shield_low; shield_hit's clip is left */
    hud_sound_stop_loops(&s, &io);
    CHECK(l.stops == before + 2);
    hud_sound_reset(&s);
    hud_sound_stop_loops(&s, &io);
    CHECK(l.stops == before + 2);                                   /* a fresh state has nothing to stop */

    /* a failed play (channel -1) never stops anything */
    memset(&l, 0, sizeof(l)); l.next_chan = -1; l.ms = 1000;
    hud_sound_reset(&s);
    hud_sound_update(&s, &io, 8u, 10);
    l.next_chan = -1;
    hud_sound_update(&s, &io, 0u, 11);
    CHECK(l.stops == 0);

    /* a state that was never reset (zeroed) is safe too: channel 0 is not stopped by mistake */
    memset(&l, 0, sizeof(l)); l.ms = 1000;
    memset(&s, 0, sizeof(s));
    hud_sound_update(&s, &io, 0u, 5);
    hud_sound_stop_loops(&s, &io);
    CHECK(l.stops == 0);
}

/* Nav points (hud_nav_points.c): placement against OpenCE's formulas, then the draws from the real hudg arrows. */
static void test_nav(void) {
    hud_layout_set_inset(0, 0);
    hud_nav_view_t view;
    memset(&view, 0, sizeof(view));
    view.forward[0] = 1; view.right[1] = -1; view.up[2] = 1; view.focal = 320.0f / 0.70020753821f;
    const float hr = 300, vr = 220;
    hud_nav_place_t at;
    hud_nav_point_t p = { { 20, 0, 0 }, 1, 0 };
    hud_nav_place(&view, &p, hr, vr, 0, &at);
    CHECK(at.type == HUD_WAYPOINT_ON_SCREEN && fabsf(at.x - 320) < 0.01f && fabsf(at.y - 240) < 0.01f && at.scale == 0.5f && fabsf(at.distance - 20) < 1e-3f);
    p.pos[0] = 5; p.pos[1] = -1;   /* right of the view: x grows */
    hud_nav_place(&view, &p, hr, vr, 0, &at);
    CHECK(at.type == HUD_WAYPOINT_ON_SCREEN && at.x > 320 && fabsf(at.scale - (powf(1.0f - at.distance / 15.0f, 0.7f) + 0.5f)) < 1.0f / 32.0f);   /* shz_powf in hud_layout.c: <= 1 px on the 32 px arrow (test_hud_nav_powf.py), not 1e-4 */
    p.occluded = 1;
    hud_nav_place(&view, &p, hr, vr, 0, &at);
    CHECK(at.type == HUD_WAYPOINT_OCCLUDED);
    p.occluded = 0;
    p.pos[0] = -10; p.pos[1] = 0; p.pos[2] = 0;   /* straight behind: the bottom of the ellipse */
    hud_nav_place(&view, &p, hr, vr, 0, &at);
    CHECK(at.type == HUD_WAYPOINT_OFF_SCREEN && fabsf(at.x - 320) < 0.01f && fabsf(at.y - (240 + vr)) < 0.01f && fabsf(at.theta) < 1e-3f);
    p.pos[0] = 1; p.pos[1] = 0; p.pos[2] = 10;   /* far above the frame: top of the ellipse, arrow turned half way round */
    hud_nav_place(&view, &p, hr, vr, 0, &at);
    CHECK(at.type == HUD_WAYPOINT_OFF_SCREEN && fabsf(at.x - 320) < 0.01f && fabsf(at.y - (240 - vr)) < 0.01f && fabsf(fabsf(at.theta) - 3.14159265f) < 1e-3f);
    hud_nav_place(&view, &p, hr, vr, 1, &at);
    CHECK(at.theta == 0.0f);   /* dont_rotate_offscreen */
    p.pos[0] = 10; p.pos[1] = -100; p.pos[2] = 0;   /* off to the right: on the ellipse's right edge, projected outside the window */
    hud_nav_place(&view, &p, hr, vr, 0, &at);
    CHECK(at.type == HUD_WAYPOINT_OFF_SCREEN && fabsf(at.x - (320 + hr)) < 1.0f);

    uint32_t size = 0, hudg = HUD_NONE;
    for (uint32_t i = 0; i < pak_count && hudg == HUD_NONE; i++) {
        uint32_t t, class_code;
        memcpy(&t, pak + 8 + i * 16, 4); memcpy(&class_code, pak + 8 + i * 16 + 4, 4);
        if (class_code == 0x68756467u) hudg = t;   /* class bytes are stored reversed: 'hudg' */
    }
    if (hudg == HUD_NONE) { printf("SKIP nav draw: no hud globals tag\n"); return; }
    const hud_globals_t *g = (const hud_globals_t *)tag(NULL, hudg, &size);
    printf("nav: arrow bitmap tag %u, %d arrows, offsets t%.0f b%.0f l%.0f r%.0f\n", g->waypoint.arrow_bitmap.index, g->waypoint.arrows.count,
           g->waypoint.top, g->waypoint.bottom, g->waypoint.left, g->waypoint.right);
    CHECK(g->waypoint.arrow_bitmap.index != HUD_NONE && g->waypoint.arrows.count >= 2);
    const hud_waypoint_arrow_t *arrow = hud_block_at(tag(NULL, hudg, &size), &g->waypoint.arrows, sizeof(hud_waypoint_arrow_t), 1);
    CHECK(arrow != NULL);
    if (!arrow) return;
    printf("nav: arrow 1 '%s' sequences %d %d %d opacity %.2f fade %.2f flags %u\n", arrow->name, arrow->sequence[0], arrow->sequence[1],
           arrow->sequence[2], arrow->opacity, arrow->fade, arrow->flags);
    log_t l = { .n = 0 };
    hud_sink_t sink = make_sink(&l);
    hud_nav_point_t ahead = { { 20, 0, 0 }, 1, 0 };
    hud_nav_render(&sink, hudg, COUNTER_DIGITS, &view, &ahead, 1);
    CHECK(l.n == 1 + 6);   /* arrow, then 3 digits + point + 1 decimal + m */
    CHECK(l.n >= 1 && l.d[0].bitmap == g->waypoint.arrow_bitmap.index && l.d[0].sequence == arrow->sequence[HUD_WAYPOINT_ON_SCREEN] &&
          l.d[0].corner == HUD_ANCHOR_CENTER && l.d[0].px == 320 && l.d[0].py == 240);
    l.n = 0;
    hud_nav_point_t behind = { { -10, 0, 0 }, 1, 0 };
    hud_nav_render(&sink, hudg, COUNTER_DIGITS, &view, &behind, 1);
    CHECK(l.n == 1 && l.d[0].sequence == arrow->sequence[HUD_WAYPOINT_OFF_SCREEN]);   /* no distance readout off screen */
    l.n = 0;
    hud_nav_point_t hidden = { { 20, 0, 0 }, 1, 1 };
    hud_nav_render(&sink, hudg, COUNTER_DIGITS, &view, &hidden, 1);
    CHECK(l.n == 7 && l.d[0].sequence == arrow->sequence[HUD_WAYPOINT_OCCLUDED]);
    l.n = 0;
    hud_nav_point_t bad = { { 20, 0, 0 }, 99, 0 };
    hud_nav_render(&sink, hudg, COUNTER_DIGITS, &view, &bad, 1);
    CHECK(l.n == 0);   /* an arrow index past the block draws nothing */
}

/* The scripted HUD timer (hud_messaging.c hud_render_timer :837-944): mm ss hh, two digits each with leading zeros, in the hudg timer colour, the time-up colour once out. */
static void test_timer(void) {
    uint32_t size = 0, hudg = HUD_NONE;
    for (uint32_t i = 0; i < pak_count && hudg == HUD_NONE; i++) {
        uint32_t t, class_code;
        memcpy(&t, pak + 8 + i * 16, 4); memcpy(&class_code, pak + 8 + i * 16 + 4, 4);
        if (class_code == 0x68756467u) hudg = t;   /* 'hudg' */
    }
    if (hudg == HUD_NONE) { printf("SKIP timer: no hud globals tag\n"); return; }
    const hud_globals_t *g = (const hud_globals_t *)tag(NULL, hudg, &size);
    hud_color_t color, up;
    memcpy(&color, g->timer, sizeof(color)); memcpy(&up, g->timer + sizeof(color), sizeof(up));
    log_t l = { .n = 0 };
    hud_sink_t sink = make_sink(&l);
    const int ticks = 30 * (3 * 60 + 25) + 15;   /* 3:25.50 */
    hud_timer_render(&sink, hudg, COUNTER_DIGITS, ticks, 0, 0, HUD_ANCHOR_TOP_LEFT, 0, 0, 0, 100);
    CHECK(l.n == 6);
    int frames[6];
    for (int i = 0; i < 6 && i < l.n; i++) frames[i] = l.d[i].frame;
    CHECK(l.n == 6 && frames[0] == 3 && frames[1] == 0 && frames[2] == 5 && frames[3] == 2 && frames[4] == 0 && frames[5] == 5);   /* 03, 25, 50: last digit first */
    CHECK(l.n == 6 && l.d[0].argb == color.color && l.d[0].scale == 2.0f && l.d[0].px < l.d[2].px && l.d[2].px < l.d[4].px);   /* left to right, scale 2 */
    l.n = 0;
    hud_timer_render(&sink, hudg, COUNTER_DIGITS, 0, 0, 1, HUD_ANCHOR_TOP_RIGHT, 0, 0, 0, 100);
    CHECK(l.n == 6 && l.d[0].frame == 0 && l.d[5].frame == 0 && l.d[0].argb == up.color && l.d[0].px < l.d[2].px);   /* 00:00.00 in the time-up colour; a right corner measures from the right edge, still mm ss hh left to right */
    l.n = 0;
    hud_timer_render(&sink, hudg, HUD_NONE, ticks, 0, 0, HUD_ANCHOR_TOP_LEFT, 0, 0, 0, 100);
    CHECK(l.n == 0);   /* no digits tag: nothing */
    printf("timer: colour %08x, time up %08x\n", color.color, up.color);
}

static void test_plasma_battery(void) {
    const uint32_t weapons[] = {2547,2778}; /* a10 rifle/pistol -> master plasma */
    for(unsigned k=0;k<2;k++) for(int empty=0;empty<2;empty++) {
        hud_state_t s;hud_state_init(&s);
        log_t l={.n=0};hud_sink_t sink=make_sink(&l);
        hud_weapon_state_t w={.has_weapon=1,.zoom_level=-1,.age=empty?1.0f:0.25f,.heat=0.9f,.overheated=1};
        hud_weapon_render(&s,&sink,weapons[k],&w,100,COUNTER_DIGITS);
        int digits[3]={-1,-1,-1},n=0,meters=0;
        for(int i=0;i<l.n;i++) {
            if(l.d[i].bitmap==3099 && n<3) digits[n++]=l.d[i].frame;
            if(l.d[i].meter && l.d[i].alpha_lit>0) meters++;
        }
        CHECK(n==3);CHECK(digits[0]==(empty?0:5));CHECK(digits[1]==(empty?0:7));CHECK(digits[2]==0);
        CHECK(meters>0);
    }
}

static void test_item_name(void) {   /* the swap prompt's weapon name (her b1 report: "Hold [X] to swap for Picked up a plasma pistol") */
    static const uint16_t pickup[] = {'P','i','c','k','e','d',' ','u','p',' ','a',' ','n','e','e','d','l','e','r'};
    static const uint16_t plain[] = {'n','e','e','d','l','e','r'};
    static const uint16_t bare[] = {'P','i','c','k','e','d',' ','u','p',' '};
    CHECK(hud_item_name_skip(pickup, 19) == 10);
    CHECK(hud_item_name_skip(plain, 7) == 0);
    CHECK(hud_item_name_skip(bare, 10) == 0);   /* nothing after the prefix: shown whole */
    CHECK(hud_item_name_skip(pickup, 5) == 0);
    CHECK(hud_item_name_skip(NULL, 0) == 0);
}

int main(int argc, char **argv) {
    const char *path = "assets_build/a10/tags.pak";
    const char *dump_mode = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--dump") && i + 1 < argc) dump_mode = argv[++i];
        else path = argv[i];
    }
    FILE *f = fopen(path, "rb");
    if (!f) { printf("SKIP hud_test: %s missing\n", path); return 0; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    pak = malloc((size_t)n);
    if (!pak || fread(pak, 1, (size_t)n, f) != (size_t)n || memcmp(pak, "DCTG", 4)) { printf("FAIL bad pak\n"); return 1; }
    fclose(f);
    memcpy(&pak_count, pak + 4, 4);
    {   /* hud_sprites.pak sits beside tags.pak */
        size_t len = strlen(path);
        const char *name = "tags.pak";
        size_t nl = strlen(name);
        if (len >= nl && !strcmp(path + len - nl, name) && len - nl + 16 < sizeof(sprites_path)) {
            memcpy(sprites_path, path, len - nl);
            strcpy(sprites_path + len - nl, "hud_sprites.pak");
        } else {
            strcpy(sprites_path, "assets_build/a10/hud_sprites.pak");
        }
    }
    if (dump_mode) { dump(dump_mode); return 0; }
    test_item_name();
    test_geometry();
    test_inset();
    test_hud_size();
    test_flash();
    test_pistol();
    test_timer();
    test_plasma_battery();
    test_no_weapon();
    test_unit();
    test_meter_fill();
    test_meter_rounding();
    test_pip_range();
    test_sprite_pak();
    test_sound_flags();
    test_sound_player();
    test_grenade();
    test_script_flags();
    test_sensor();
    test_nav();
    printf(failures ? "hud_test: %d FAILED\n" : "hud_test: ok\n", failures);
    return failures ? 1 : 0;
}
