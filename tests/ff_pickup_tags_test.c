/* tests/ff_pickup_tags_test: src/ff_pickup_tags.h (FIREFIGHT's readable pickups: icon, name, legend). Every GP_PICKUP_* kind has an icon and a name, every icon's rectangles sit on the 24 x 16
 * grid, the shapes of different things differ, the label fades in between 5 and 8 wu, the choice keeps the nearest 8 in front of the camera, and the drawing goes through a recording sink. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ff_pickup_tags.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

typedef struct { int x, y, w, h; uint32_t argb; } rect_t;
typedef struct { int x, base; uint32_t argb; char text[64]; } text_t;
static rect_t rects[256]; static int rect_count;
static text_t texts[64]; static int text_count;
static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; if (rect_count < 256) rects[rect_count++] = (rect_t){ x, y, w, h, argb }; }
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; (void)f; return (int)strlen(s) * 8 * pct / 100; }
static void rec_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)u; (void)f; (void)pct;
    if (text_count < 64) { text_t *t = &texts[text_count++]; t->x = x; t->base = b; t->argb = argb; snprintf(t->text, sizeof(t->text), "%s", s); }
}
static const mw_sink_t sink = { NULL, rec_rect, rec_text, rec_width, NULL, NULL, NULL, NULL };
static void clear(void) { rect_count = 0; text_count = 0; }

static fft_view_t view(void) {   /* the origin looking along +x, y left, z up, 4:3 */
    fft_view_t v;
    memset(&v, 0, sizeof(v));
    v.right[1] = -1.0f; v.up[2] = 1.0f; v.fwd[0] = 1.0f;
    const float focal = 320.0f / 0.70020753821f;
    v.scr_cx = 320.0f; v.scr_cy = 240.0f; v.scr_sx = focal; v.scr_sy = focal;
    v.hud_scale = 1.0f; v.hud_scale_x = 1.0f; v.hud_off = 0.0f; v.aspect = 1.0f;
    return v;
}

int main(void) {
    /* every kind the game makes has an icon and a name; nothing else does */
    for (unsigned k = 0; k < GP_PICKUP_KINDS; k++) {
        const int known = k == GP_PICKUP_HEALTH || k == GP_PICKUP_SHIELD || (k >= GP_PICKUP_GRENADE && k < GP_PICKUP_WEAPON) ||
                          (k >= GP_PICKUP_WEAPON && k < GP_PICKUP_WEAPON + WPN_TYPES) || (k >= GP_PICKUP_AMMO && k < GP_PICKUP_AMMO + WPN_TYPES) || k == GP_PICKUP_SUPPLY;
        CHECK((ffp_icon(k) >= 0) == known);
        CHECK((ffp_label(k) != NULL) == known);
        if (known) {
            CHECK(strlen(ffp_label(k)) <= 16);
            int words = 1;
            for (const char *c = ffp_label(k); *c; c++) { words += *c == ' '; CHECK(*c == ' ' || (*c >= 'A' && *c <= 'Z')); }
            CHECK(words <= 2);   /* one or two words, capitals */
        }
    }
    CHECK(ffp_icon(GP_PICKUP_KINDS + 5) < 0 && ffp_label(GP_PICKUP_KINDS + 5) == NULL);

    /* the names she asked for, and the ammo of a weapon says which */
    CHECK(!strcmp(ffp_label(GP_PICKUP_HEALTH), "HEALTH") && !strcmp(ffp_label(GP_PICKUP_AMMO + WPN_RIFLE), "AR AMMO") && !strcmp(ffp_label(GP_PICKUP_AMMO + WPN_ROCKET), "ROCKETS"));
    CHECK(!strcmp(ffp_label(GP_PICKUP_WEAPON + WPN_SHOTGUN), "SHOTGUN") && !strcmp(ffp_label(GP_PICKUP_GRENADE), "FRAG GRENADES") && !strcmp(ffp_label(GP_PICKUP_GRENADE + 1), "PLASMA GRENADES"));
    CHECK(strcmp(ffp_label(GP_PICKUP_WEAPON + WPN_RIFLE), ffp_label(GP_PICKUP_AMMO + WPN_RIFLE)) != 0);   /* a weapon and its ammo are told apart */

    /* every shape sits on the grid, has a body, and the shapes differ (a weapon is not an ammo box is not a grenade) */
    for (int i = 0; i < FFP_ICONS; i++) {
        const ffp_shape_t sh = ffp_shape(i);
        CHECK(sh.r != NULL && sh.n >= 3 && sh.n <= 8);
        int body = 0;
        for (unsigned j = 0; j < sh.n; j++) {
            const ffp_rect_t *r = &sh.r[j];
            CHECK(r->w >= 1 && r->h >= 1 && r->c <= 2 && r->x + r->w <= FFP_GRID_W && r->y + r->h <= FFP_GRID_H);
            body += r->c == 0;
        }
        CHECK(body >= 1);
        for (int j = i + 1; j < FFP_ICONS; j++) {
            const ffp_shape_t o = ffp_shape(j);
            const int same_shape = o.r == sh.r;   /* frag and plasma share the grenade's outline and differ in colour only */
            uint32_t a[3], b[3];
            ffp_palette(i, a); ffp_palette(j, b);
            CHECK(same_shape ? memcmp(a, b, sizeof(a)) != 0 : 1);
            CHECK(same_shape || o.n != sh.n || memcmp(o.r, sh.r, sh.n * sizeof(ffp_rect_t)) != 0);
        }
    }
    CHECK(ffp_shape(-1).r == NULL && ffp_shape(FFP_ICONS).r == NULL);
    uint32_t pal[3];
    ffp_palette(FFP_I_WEAPON + WPN_PLASMA_RIFLE, pal);
    CHECK(pal[0] == ffs_weapon_rgb(WPN_PLASMA_RIFLE));   /* a weapon in its own colour */
    for (int i = 0; i < FFP_ICONS; i++) { ffp_palette(i, pal); CHECK((pal[0] >> 24) == 0xff && (pal[1] >> 24) == 0xff && (pal[2] >> 24) == 0xff); }

    /* the beam colours the legend names are the beacon's */
    CHECK(ffl_rgb(GP_PICKUP_HEALTH) == 0xff40ff60u && ffl_rgb(GP_PICKUP_SHIELD) == 0xff50a0ffu && ffl_rgb(GP_PICKUP_GRENADE) == 0xffffa040u);
    CHECK(ffl_rgb(GP_PICKUP_WEAPON + WPN_RIFLE) == 0xffd0f0ffu && ffl_rgb(GP_PICKUP_AMMO + WPN_RIFLE) == 0xffffe060u);
    char text[160];
    ffp_legend_text(text, sizeof(text));
    CHECK(!strcmp(text, "GREEN HEALTH  BLUE SHIELD  ORANGE GRENADES  WHITE WEAPONS  YELLOW AMMO"));
    for (int i = 0; i < 5; i++) {   /* each legend colour word is the dominant channel of its beam */
        const uint32_t c = ffl_rgb(ffp_legend[i].kind);
        const unsigned r = c >> 16 & 255u, g = c >> 8 & 255u, b = c & 255u;
        if (!strcmp(ffp_legend[i].word, "GREEN")) CHECK(g > r && g > b);
        else if (!strcmp(ffp_legend[i].word, "BLUE")) CHECK(b > r && b > g);
        else if (!strcmp(ffp_legend[i].word, "ORANGE")) CHECK(r > g && g > b + 40);
        else if (!strcmp(ffp_legend[i].word, "WHITE")) CHECK(r > 190 && g > 190 && b > 190);
        else if (!strcmp(ffp_legend[i].word, "YELLOW")) CHECK(r > 200 && g > 200 && b < 140);
    }

    /* the distance rules (her amendment: icon and name only within 3 wu of the pickup, fading in over the last half wu) */
    CHECK(FFP_ICON_REACH == 3.0f && FFP_LABEL_REACH == FFP_ICON_REACH && FFP_LABEL_FADE == 2.5f);
    CHECK(ffp_scale(0.0f) == 1.0f && ffp_scale(2.9f) == 1.0f);
    CHECK(ffp_label_alpha(0.0f) == 1.0f && ffp_label_alpha(2.0f) == 1.0f && ffp_label_alpha(FFP_LABEL_FADE) == 1.0f && ffp_label_alpha(FFP_LABEL_REACH) == 0.0f && ffp_label_alpha(20.0f) == 0.0f);
    CHECK(fabsf(ffp_label_alpha(2.75f) - 0.5f) < 1e-4f);   /* halfway through the last half wu */
    CHECK(ffp_plate_alpha(2.0f) == 1.0f && ffp_plate_alpha(FFP_ICON_REACH) == 0.0f && fabsf(ffp_plate_alpha(2.75f) - 0.5f) < 1e-4f);   /* the icon fades in with the name, no popping */
    for (float d = 0.05f; d < 3.0f; d += 0.05f) CHECK(ffp_label_alpha(d) >= ffp_label_alpha(d + 0.05f) - 1e-6f);   /* never brightens with distance */

    /* the choice: the reach (on the floor plan), behind the camera, off screen, the cap, nearest first */
    const fft_view_t v = view();
    float pos[24][3];
    uint16_t kinds[24];
    ffp_tag_t out[FFP_MAX];
    int n = 0;
    pos[n][0] = 2.0f; pos[n][1] = 0.0f; pos[n][2] = 0.0f; kinds[n++] = GP_PICKUP_HEALTH;                    /* ahead, 2 wu: shown */
    pos[n][0] = 4.0f; pos[n][1] = 0.0f; pos[n][2] = 0.0f; kinds[n++] = GP_PICKUP_HEALTH;                    /* past 3 wu: nothing */
    pos[n][0] = -2.0f; pos[n][1] = 0.0f; pos[n][2] = 0.0f; kinds[n++] = GP_PICKUP_HEALTH;                   /* behind */
    pos[n][0] = 3.0f; pos[n][1] = 0.0f; pos[n][2] = 0.0f; kinds[n++] = GP_PICKUP_HEALTH;                    /* exactly 3 wu: faded out */
    pos[n][0] = 1.0f; pos[n][1] = 2.8f; pos[n][2] = 0.0f; kinds[n++] = GP_PICKUP_HEALTH;                    /* inside 3 wu but far off to the side: off screen */
    pos[n][0] = 1.5f; pos[n][1] = 0.0f; pos[n][2] = 0.0f; kinds[n++] = GP_PICKUP_KINDS + 3;                  /* an unknown kind */
    CHECK(ffp_collect(&v, NULL, pos, NULL, kinds, n, out) == 1 && out[0].kind == GP_PICKUP_HEALTH && fabsf(out[0].distance - 2.0f) < 1e-4f && out[0].label_alpha == 1.0f && out[0].plate_alpha == 1.0f);
    CHECK(fabsf(out[0].x - 320.0f) < 1.0f && out[0].y < 240.0f && fabsf(out[0].y - (240.0f - 0.55f / 2.0f * 457.0f)) < 1.0f);   /* the plate is anchored over the pickup (0.55 wu above it without a top) */
    {   /* the fade-in as the player walks up: 2.6 and 2.9 wu away are partly there, not popping */
        ffp_tag_t o[FFP_MAX];
        float edge[2][3] = { { 2.6f, 0.0f, 0.0f }, { 2.9f, 0.0f, 0.0f } };
        uint16_t k2[2] = { GP_PICKUP_AMMO, GP_PICKUP_AMMO };
        CHECK(ffp_collect(&v, NULL, edge, NULL, k2, 2, o) == 2 && o[0].label_alpha > 0.7f && o[0].label_alpha < 0.9f && o[1].label_alpha > 0.0f && o[1].label_alpha < 0.3f);   /* fading in, not popping */
    }
    {   /* the player's own position (third person: the camera is behind him): the distance is his, not the camera's */
        float ahead[1][3] = { { 2.0f, 0.0f, 0.0f } };
        uint16_t k1[1] = { GP_PICKUP_AMMO };
        float body_far[2] = { -2.0f, 0.0f }, body_near[2] = { 0.5f, 0.0f };   /* the camera (origin) is 2 wu from it; the player is 4 wu (out) or 1.5 wu (in) from it */
        ffp_tag_t o[FFP_MAX];
        CHECK(ffp_collect(&v, body_far, ahead, NULL, k1, 1, o) == 0);
        CHECK(ffp_collect(&v, body_near, ahead, NULL, k1, 1, o) == 1 && fabsf(o[0].distance - 1.5f) < 1e-4f);
    }
    {   /* walking up to an item that is low on the screen: the tag stays on the bottom edge instead of vanishing just before the pickup */
        float low[1][3] = { { 0.6f, 0.0f, -2.0f } };   /* 0.6 wu ahead and far below the eye: the item is under the screen's bottom */
        uint16_t k1[1] = { GP_PICKUP_AMMO };
        float top[1] = { 0.10f };
        ffp_tag_t o[FFP_MAX];
        CHECK(ffp_collect(&v, NULL, low, top, k1, 1, o) == 1 && o[0].y == (float)FFP_BOTTOM_PX && o[0].y + 12.0f < 480.0f);
        CHECK(ffp_collect(&v, NULL, low, NULL, k1, 1, o) == 0);   /* the old anchor still drops what is off the screen */
    }
    n = 0;
    for (int i = 0; i < 12; i++) { pos[n][0] = 1.2f + 0.14f * (float)i; pos[n][1] = (float)(i % 3 - 1) * 0.3f; pos[n][2] = 0.0f; kinds[n++] = (uint16_t)(GP_PICKUP_WEAPON + i % WPN_TYPES); }
    const int got = ffp_collect(&v, NULL, pos, NULL, kinds, n, out);
    CHECK(got == FFP_MAX);
    for (int i = 1; i < got; i++) CHECK(out[i - 1].distance <= out[i].distance);
    CHECK(out[got - 1].distance < 1.2f + 0.14f * 8.0f);   /* the eight nearest of twelve */
    for (int i = 11; i >= 0; i--) { pos[11 - i][0] = 1.2f + 0.14f * (float)i; pos[11 - i][1] = (float)(i % 3 - 1) * 0.3f; pos[11 - i][2] = 0.0f; kinds[11 - i] = GP_PICKUP_AMMO; }   /* reversed order: the same eight */
    CHECK(ffp_collect(&v, NULL, pos, NULL, kinds, 12, out) == FFP_MAX && out[FFP_MAX - 1].distance < 1.2f + 0.14f * 8.0f);
    CHECK(ffp_collect(&v, NULL, pos, NULL, kinds, 0, out) == 0);

    /* anchored on the real item: the tag starts at the item's own top, lifted FFP_CLEAR_PX over it so the name ends above the model */
    CHECK(ffp_item_top(FFP_TOP_UNKNOWN) == FFP_TOP_DEFAULT && ffp_item_top(0.0f) == FFP_TOP_MIN && ffp_item_top(0.30f) == 0.30f && ffp_item_top(9.0f) == FFP_TOP_MAX);
    {   /* NaN, infinities and real negative bounds: NaN is "not known", a negative bound is a flat item, never the default and never NaN out */
        /* built with the game's MATHFLAGS (-ffast-math, which implies -ffinite-math-only): the NaN and the infinities are made from their bits, never by 0 / 0 */
        uint32_t nb = 0x7fc00000u, nnb = 0xffc00000u, ib = 0x7f800000u, nib = 0xff800000u;
        float nan, nnan, inf, ninf;
        memcpy(&nan, &nb, 4); memcpy(&nnan, &nnb, 4); memcpy(&inf, &ib, 4); memcpy(&ninf, &nib, 4);
        CHECK(ffp_item_top(nan) == FFP_TOP_DEFAULT);
        CHECK(ffp_item_top(nnan) == FFP_TOP_DEFAULT);
        CHECK(ffp_item_top(inf) == FFP_TOP_MAX && ffp_item_top(ninf) == FFP_TOP_MIN);
        CHECK(ffp_item_top(-0.3f) == FFP_TOP_MIN && ffp_item_top(-5.0f) == FFP_TOP_MIN && ffp_item_top(-0.9999f) == FFP_TOP_MIN);   /* only exactly FFP_TOP_UNKNOWN means no model */
        CHECK(FFP_TOP_UNKNOWN < 0.0f && FFP_TOP_DEFAULT >= FFP_TOP_MIN && FFP_TOP_DEFAULT <= FFP_TOP_MAX);
        for (float h = -3.0f; h < 3.0f; h += 0.01f) { const float t = ffp_item_top(h); uint32_t tb; memcpy(&tb, &t, 4); CHECK((tb & 0x7f800000u) != 0x7f800000u && t >= FFP_TOP_MIN && t <= FFP_TOP_MAX); }
    }
    {
        float one[1][3] = { { 2.0f, 0.0f, 0.0f } };
        uint16_t k1[1] = { GP_PICKUP_WEAPON + WPN_ROCKET };
        float tall[1] = { 0.60f }, flat[1] = { 0.10f };
        ffp_tag_t a[FFP_MAX], b[FFP_MAX], c[FFP_MAX];
        CHECK(ffp_collect(&v, NULL, one, NULL, k1, 1, a) == 1 && ffp_collect(&v, NULL, one, flat, k1, 1, b) == 1 && ffp_collect(&v, NULL, one, tall, k1, 1, c) == 1);
        CHECK(c[0].y < b[0].y);   /* a taller item carries its tag higher */
        /* the model's top on the screen (the item's own height, no lift): the name's baseline is above it, its glyphs end 2 px above it */
        fft_point_t top_px;
        const float top3[3] = { 2.0f, 0.0f, 0.10f };
        CHECK(fft_project(&v, top3, &top_px));
        CHECK(b[0].y + 12.0f <= top_px.y - 2.0f + 0.01f);
        CHECK(fabsf(b[0].x - a[0].x) < 0.01f && b[0].kind == a[0].kind && b[0].scale == a[0].scale && b[0].plate_alpha == a[0].plate_alpha && b[0].label_alpha == a[0].label_alpha && b[0].distance == a[0].distance);
    }

    /* drawing: a pickup within reach has its plate (border, plate, shape) and its name; mid-fade the colours are fainter; every rectangle is at least 1 px */
    clear();
    ffp_tag_t t = { 320.0f, 200.0f, 2.0f, 1.0f, 1.0f, 1.0f, GP_PICKUP_AMMO + WPN_SHOTGUN };
    ffp_draw(&sink, &t, 1);
    CHECK(rect_count >= 2 + 6 && text_count == 2 && !strcmp(texts[1].text, "SHELLS") && texts[1].argb == fft_argb(ffl_rgb(t.kind), 1.0f));   /* the name in the beam's colour over its shadow */
    CHECK(rects[0].argb == fft_argb(ffl_rgb(t.kind), 1.0f) && rects[0].w == 28 && rects[0].h == 20);   /* the border is the beam's colour, the plate 28 x 20 at scale 1 */
    CHECK(rects[0].y + rects[0].h == 200 && texts[1].base > 200);   /* the bottom edge on the anchor, the name below it */
    CHECK(texts[0].argb >> 24 == 0xbf || (texts[0].argb >> 24) > 0x80);   /* the shadow */
    for (int i = 0; i < rect_count; i++) CHECK(rects[i].w >= 1 && rects[i].h >= 1);
    clear();
    t.distance = 2.75f; t.scale = ffp_scale(2.75f); t.plate_alpha = ffp_plate_alpha(2.75f); t.label_alpha = ffp_label_alpha(2.75f);
    ffp_draw(&sink, &t, 1);
    CHECK(text_count == 2 && rect_count >= 8 && (rects[0].argb >> 24) < 0xff && (rects[0].argb >> 24) > 0x60 && (texts[1].argb >> 24) < 0xff && (texts[1].argb >> 24) > 0x60);   /* half there: half the alpha, still drawn */
    clear();
    t.plate_alpha = 0.0f; t.label_alpha = 0.0f;
    ffp_draw(&sink, &t, 1);
    CHECK(text_count == 0);   /* a name with no strength is not written */
    clear();
    ffp_draw(&sink, out, 0);
    CHECK(rect_count == 0 && text_count == 0);
    /* the farthest drawn first: with two tags, the second in the array (the farther) is drawn before the first */
    clear();
    ffp_tag_t two[2] = { { 200.0f, 200.0f, 1.0f, 1.0f, 1.0f, 1.0f, GP_PICKUP_HEALTH }, { 400.0f, 200.0f, 2.5f, 1.0f, 1.0f, 1.0f, GP_PICKUP_SHIELD } };
    ffp_draw(&sink, two, 2);
    CHECK(rects[0].x > 300);   /* the far one's border first */

    /* the legend: five words in beam colours, each followed by its meaning, centred in the span */
    clear();
    ffp_legend_draw(&sink, 40, 440, 560, 0xffa0a0a0u);
    CHECK(text_count == 10 && !strcmp(texts[0].text, "GREEN") && texts[0].argb == 0xff40ff60u && !strcmp(texts[1].text, "HEALTH") && texts[1].argb == 0xffa0a0a0u);
    CHECK(!strcmp(texts[8].text, "YELLOW") && texts[8].argb == 0xffffe060u && !strcmp(texts[9].text, "AMMO"));
    CHECK(texts[0].x >= 40 && texts[9].x + 4 * 8 <= 600);   /* inside the span */
    for (int i = 1; i < text_count; i++) CHECK(texts[i].x > texts[i - 1].x);

    /* the overlay's ITEMS tab: five colour rows with 1 + 1 + 2 + 8 + 6 icons, a caption and the legend; every icon plate (border + plate + shape) is inside the card (x 40..600, y 90..406) */
    clear();
    ffp_items_tab_draw(&sink, 40, 90, 0xffa0a0a0u);
    int plates = 0;
    for (int i = 0; i < rect_count; i++) {
        plates += rects[i].w == 28 && rects[i].h == 20;
        CHECK(rects[i].x >= 40 && rects[i].x + rects[i].w <= 600 && rects[i].y >= 90 && rects[i].y + rects[i].h <= 406);
    }
    CHECK(plates == 1 + 1 + 2 + 8 + 6);
    CHECK(text_count == 5 * 2 + 2 + 10);   /* each row's word and meaning, the two caption lines, the legend's five pairs */
    for (int i = 0; i < text_count; i++) CHECK(texts[i].x >= 40 && texts[i].x + (int)strlen(texts[i].text) * 8 <= 600);   /* no line runs off the card (8 px a letter, wider than the font) */
    CHECK(!strcmp(texts[0].text, "GREEN") && texts[0].argb == 0xff40ff60u && !strcmp(texts[1].text, "HEALTH"));
    for (int i = 0; i < text_count; i++) CHECK(texts[i].base > 90 && texts[i].base < 406);
    for (int i = 0; i < 5; i++) {   /* every row's icons are what its colour word says: the border of every plate in the row is that beam colour */
        CHECK(ffl_rgb(ffp_item_rows[i].kinds[0]) == ffl_rgb(ffp_legend[ffp_item_rows[i].legend].kind));
        for (int k = 1; k < ffp_item_rows[i].count; k++) CHECK(ffl_rgb(ffp_item_rows[i].kinds[k]) == ffl_rgb(ffp_item_rows[i].kinds[0]));
    }

    if (failures) { printf("ff_pickup_tags_test: %d failures\n", failures); return 1; }
    printf("ff_pickup_tags_test: ok\n");
    return 0;
}
