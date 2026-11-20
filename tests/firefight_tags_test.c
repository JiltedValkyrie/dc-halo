/* tests/firefight_tags_test <fonts.pak>: src/firefight_tags.h (the name tags and the typing dots over the allies' heads): the projection into the HUD's layout space for 4:3 and a wide
 * mode, the visibility rule (behind, near, far, off screen), the distance fade and the downed dim, the cap of 7, the dot phase, the drawing through a recording sink, and the chat's
 * "about to type" state (firefight_chat.h ffc_bot_typing / ffc_player_typing: starts when a line is queued, stops in the tick that shows or drops it). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "font.h"
#include "firefight_chat.h"
#include "firefight_tags.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

typedef struct { int x, y, w, h; uint32_t argb; } rect_t;
typedef struct { int x, base; uint32_t argb; char text[32]; int width; } text_t;
static rect_t rects[64]; static int rect_count;
static text_t texts[64]; static int text_count;
static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; if (rect_count < 64) rects[rect_count++] = (rect_t){ x, y, w, h, argb }; }
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; (void)f; return font_width_scaled(FONT_SMALL, s, pct); }
static void rec_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)u; (void)f; (void)pct;
    if (text_count < 64) { text_t *t = &texts[text_count++]; t->x = x; t->base = b; t->argb = argb; t->width = font_width_scaled(FONT_SMALL, s, 100); snprintf(t->text, sizeof(t->text), "%s", s); }
}
static const mw_sink_t sink = { NULL, rec_rect, rec_text, rec_width, NULL, NULL, NULL, NULL };

/* a view at the origin looking along +x with y left and z up, 4:3 (focal 457 = 320 / tan 35 deg) or a wide 768 x 480 shape (the 3D view squeezed to 0.75 about the centre, the HUD offset 64 px) */
static fft_view_t view(int wide) {
    fft_view_t v;
    memset(&v, 0, sizeof(v));
    v.right[1] = -1.0f; v.up[2] = 1.0f; v.fwd[0] = 1.0f;
    const float focal = 320.0f / 0.70020753821f;
    v.scr_sy = focal;
    v.hud_scale = 1.0f;
    if (!wide) { v.scr_cx = 320.0f; v.scr_cy = 240.0f; v.scr_sx = focal; v.hud_scale_x = 1.0f; v.hud_off = 0.0f; v.aspect = 1.0f; }
    else { v.scr_cx = 384.0f; v.scr_cy = 240.0f; v.scr_sx = focal * 0.75f; v.hud_scale_x = 1.0f; v.hud_off = 64.0f; v.aspect = 0.75f; }
    return v;
}
static float hud_to_screen_x(const fft_view_t *v, float layout_x) { return (320.0f + (layout_x - 320.0f) * v->aspect) * v->hud_scale_x + v->hud_off; }

int main(int argc, char **argv) {
    if (argc < 2 || font_load(argv[1]) != 0) { printf("usage: firefight_tags_test fonts.pak\n"); return 2; }

    /* the projection: straight ahead is the centre; left of the view is left on the screen, up is up; behind and too near are refused */
    for (int wide = 0; wide < 2; wide++) {
        const fft_view_t v = view(wide);
        fft_point_t p;
        const float ahead[3] = { 10.0f, 0.0f, 0.0f };
        CHECK(fft_project(&v, ahead, &p) && fabsf(p.x - 320.0f) < 0.01f && fabsf(p.y - 240.0f) < 0.01f && fabsf(p.distance - 10.0f) < 0.001f && fabsf(p.depth - 10.0f) < 0.001f);
        const float left[3] = { 10.0f, 2.0f, 0.0f }, high[3] = { 10.0f, 0.0f, 1.0f };
        CHECK(fft_project(&v, left, &p) && p.x < 320.0f);
        CHECK(fft_project(&v, high, &p) && p.y < 240.0f);
        const float behind[3] = { -3.0f, 0.0f, 0.0f }, near[3] = { 0.2f, 0.0f, 0.0f };
        CHECK(!fft_project(&v, behind, &p) && !fft_project(&v, near, &p));
        /* the layout position goes back through hud.c's transform onto the PVR pixel the 3D view puts the point on, in both shapes */
        for (int i = 0; i < 12; i++) {
            const float w[3] = { 3.0f + (float)i * 2.1f, (float)(i % 5) * 0.9f - 1.8f, (float)(i % 3) * 0.7f - 0.5f };
            CHECK(fft_project(&v, w, &p));
            const float sx = v.scr_cx + (-w[1]) / w[0] * v.scr_sx, sy = v.scr_cy - w[2] / w[0] * v.scr_sy;
            CHECK(fabsf(hud_to_screen_x(&v, p.x) - sx) < 0.05f && fabsf(p.y * v.hud_scale - sy) < 0.05f);
        }
    }

    /* the fade, the downed dim, the heads */
    CHECK(fft_fade(0.0f) == 1.0f && fft_fade(FFT_FADE_FROM) == 1.0f && fabsf(fft_fade(24.0f) - 0.5f) < 1e-5f && fft_fade(FFT_FAR) == 0.0f && fft_fade(99.0f) == 0.0f);
    CHECK(fft_head_height(FFT_BODY_MARINE) < fft_head_height(FFT_BODY_SPARTAN) && fft_head_height(FFT_BODY_MARINE) > 0.5f);

    /* the dots: 1, 2, 3 lit in turn, 0.25 s each, cycling every 0.75 s; never 0 while typing */
    CHECK(fft_dots(0.0f) == 1 && fft_dots(0.24f) == 1 && fft_dots(0.25f) == 2 && fft_dots(0.49f) == 2 && fft_dots(0.5f) == 3 && fft_dots(0.74f) == 3 && fft_dots(0.75f) == 1 && fft_dots(1.5f) == 1 && fft_dots(-1.0f) == 1);
    for (float t = 0.0f; t < 20.0f; t += 0.013f) { const int d = fft_dots(t); CHECK(d >= 1 && d <= 3); }

    /* the collection: the visibility rule, the cap, the order */
    {
        const fft_view_t v = view(0);
        fft_ally_t a[12];
        memset(a, 0, sizeof(a));
        for (int i = 0; i < 12; i++) { a[i].name = "TAG"; a[i].argb = 0xffffffffu; a[i].feet[0] = 4.0f + (float)i * 2.0f; a[i].feet[1] = 0.0f; a[i].feet[2] = -0.88f; }   /* head at the eye level, ahead, 4 to 26 wu */
        fft_tag_t out[FFT_MAX_TAGS];
        int n = fft_collect(&v, a, 1, 0.0f, out);
        CHECK(n == 1 && out[0].ally == 0 && out[0].dots == 0 && out[0].alpha == 1.0f && fabsf(out[0].x - 320.0f) < 0.1f && fabsf(out[0].y - 240.0f) < 0.1f);
        a[0].typing = 1;
        n = fft_collect(&v, a, 1, 0.3f, out);
        CHECK(n == 1 && out[0].dots == 2);   /* typing: the dots follow the clock */
        a[0].typing = 0;
        n = fft_collect(&v, a, 1, 0.3f, out);
        CHECK(n == 1 && out[0].dots == 0);   /* stopped: the very next collection has none */
        a[0].downed = 1;
        n = fft_collect(&v, a, 1, 0.0f, out);
        CHECK(n == 1 && fabsf(out[0].alpha - FFT_DOWNED_DIM) < 1e-5f);   /* downed: dim, kept */
        a[0].downed = 0;
        n = fft_collect(&v, a, 12, 0.0f, out);
        CHECK(n == FFT_MAX_TAGS);   /* 12 given, the cap */
        for (int i = 0; i < n; i++) CHECK(out[i].ally == i);   /* the nearest seven, nearest first */
        for (int i = 1; i < n; i++) CHECK(out[i].distance >= out[i - 1].distance);
        /* nearest wins when the later ones are nearer */
        for (int i = 0; i < 12; i++) a[i].feet[0] = 30.0f - 2.0f * (float)i;   /* index 0 is the farthest now (30 wu = beyond FFT_FAR: out), 11 the nearest */
        n = fft_collect(&v, a, 12, 0.0f, out);
        CHECK(n == FFT_MAX_TAGS && out[0].ally == 11 && out[6].ally == 5);
        /* out: beyond FFT_FAR, behind, off the side, off the top */
        fft_ally_t b[4];
        memset(b, 0, sizeof(b));
        for (int i = 0; i < 4; i++) { b[i].name = "X"; b[i].argb = 0xffffffffu; b[i].feet[2] = -0.88f; }
        b[0].feet[0] = 31.0f;                         /* too far */
        b[1].feet[0] = -5.0f;                         /* behind */
        b[2].feet[0] = 5.0f; b[2].feet[1] = 6.0f;     /* far to the left: off the screen */
        b[3].feet[0] = 5.0f; b[3].feet[2] = 5.0f;     /* far above */
        CHECK(fft_collect(&v, b, 4, 0.0f, out) == 0);
        CHECK(fft_collect(&v, b, 0, 0.0f, out) == 0);
        /* a marine's tag sits lower than a Spartan's at the same feet */
        fft_ally_t m[2];
        memset(m, 0, sizeof(m));
        for (int i = 0; i < 2; i++) { m[i].name = "X"; m[i].argb = 0xffffffffu; m[i].feet[0] = 8.0f; m[i].feet[2] = -1.0f; m[i].body = i ? FFT_BODY_SPARTAN : FFT_BODY_MARINE; }
        CHECK(fft_collect(&v, m, 2, 0.0f, out) == 2);
        float yy[2] = { 0, 0 };
        for (int i = 0; i < 2; i++) yy[out[i].ally] = out[i].y;
        CHECK(yy[0] > yy[1]);   /* the marine's tag is lower on the screen (a larger y) */
        /* wide: the same ally is on the screen too, and its centre is where the wide mapping puts it */
        const fft_view_t w = view(1);
        n = fft_collect(&w, &a[11], 1, 0.0f, out);
        CHECK(n == 1 && fabsf(hud_to_screen_x(&w, out[0].x) - 384.0f) < 0.1f);
    }

    /* the drawing: the shadow first, then the name in the ally's colour centred on the anchor, the dots above it (the lit ones brighter), nothing for no tags */
    {
        fft_ally_t a = { "REEF", 0xff4f8cffu, { 0 }, FFT_BODY_MARINE, 0, 1 };
        fft_tag_t t = { 0, 320.0f, 200.0f, 1.0f, 2, 8.0f };
        rect_count = text_count = 0;
        fft_draw(&sink, &a, &t, 1);
        CHECK(text_count == 2 && !strcmp(texts[0].text, "REEF") && !strcmp(texts[1].text, "REEF"));
        CHECK(texts[0].argb == fft_argb(0xff000000u, 0.75f) && texts[0].x == texts[1].x + 1 && texts[0].base == texts[1].base + 1);   /* the shadow is 1 px down and right, black */
        CHECK(texts[1].argb == 0xff4f8cffu);
        CHECK(abs((texts[1].x + texts[1].width / 2) - 320) <= 1);   /* centred */
        CHECK(rect_count == 6);   /* 3 dots, each with its shadow */
        int lit = 0, faint = 0;
        for (int i = 0; i < rect_count; i++) {
            CHECK(rects[i].w == FFT_DOT_SIZE && rects[i].y < texts[1].base - 8);   /* above the name */
            if ((rects[i].argb & 0x00ffffffu) == 0x004f8cffu) { if (rects[i].argb >> 24 == 0xff) lit++; else faint++; }
        }
        CHECK(lit == 2 && faint == 1);   /* two dots lit of three */
        t.dots = 0;
        rect_count = text_count = 0;
        fft_draw(&sink, &a, &t, 1);
        CHECK(text_count == 2 && rect_count == 0);   /* not typing: the name alone */
        t.alpha = 0.45f;
        rect_count = text_count = 0;
        fft_draw(&sink, &a, &t, 1);
        CHECK((texts[1].argb >> 24) == (uint32_t)(0.45f * 255.0f + 0.5f));   /* the dim */
        rect_count = text_count = 0;
        fft_draw(&sink, &a, &t, 0);
        CHECK(text_count == 0 && rect_count == 0);
    }

    /* the chat's state: a queued line is "about to type" until the tick that shows it; several at once; a dropped one; the player's open line */
    {
        static ffc_t c;
        ffc_init(&c, 3, 3);
        CHECK(!ffc_bot_typing(&c, 0) && !ffc_bot_typing(&c, 1) && !ffc_player_typing(&c));
        ffc_queue(&c, 0, FFC_S_WAVE_START, 0.4f);
        ffc_queue(&c, 2, FFC_S_KILL, 0.9f);
        CHECK(ffc_bot_typing(&c, 0) && !ffc_bot_typing(&c, 1) && ffc_bot_typing(&c, 2));   /* two queued at once */
        ffc_tick(&c, 0.3f);
        CHECK(ffc_bot_typing(&c, 0) && ffc_bot_typing(&c, 2) && ffc_log_count(&c) == 0);   /* still typing, nothing shown */
        ffc_tick(&c, 0.15f);   /* bot 0's 0.4 s are over: its line is shown and the dots are gone in the same tick */
        CHECK(!ffc_bot_typing(&c, 0) && ffc_bot_typing(&c, 2) && ffc_log_count(&c) == 1);
        ffc_set_bot_down(&c, 2, 1);   /* bot 2 goes down before its line: dropped at its turn, the dots end with it */
        ffc_tick(&c, 1.0f);
        CHECK(!ffc_bot_typing(&c, 2) && ffc_log_count(&c) == 1);
        c.typing = 1;
        CHECK(ffc_player_typing(&c));
        c.typing = 0;   /* sent or cancelled */
        CHECK(!ffc_player_typing(&c));
        CHECK(!ffc_bot_typing(&c, -1) && !ffc_bot_typing(&c, 7));
    }

    if (failures) { printf("firefight_tags_test: %d failures\n", failures); return 1; }
    printf("firefight_tags_test: ok\n");
    return 0;
}
