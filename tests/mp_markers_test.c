/* tests/mp_markers_test.c (F15.names): src/mp_markers.h, the teammate triangles, the allies' names and the crosshair's name (OpenCE interface/hud.c:904-1260,
 * game/game_engine.c:3023-3092, :8293-8352). Run by tests/test_mp_markers.py. With `fonts.pak outdir` it also writes the look shots (mp_markers_<n>.ppm, 640 x 480)
 * through menu_sink_frame.c, the menus' own text path; with `fonts.pak outdir dossier_fonts.pak` also shot 3, the names on Saira (F-MP-SAIRA, MPM_NAME_SAIRA_PX). Built with DCE_MULTIPLAYER=1. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "mp_markers.h"
#include "menu_sink_frame.h"
#include "font.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static int texts, tris;
static char said[16][24];
static int said_x[16], said_y[16];
static uint32_t said_c[16];
static float tri_h[16];
static void rect(void *u, int x, int y, int w, int h, uint32_t c) { (void)u; (void)x; (void)y; (void)w; (void)h; (void)c; }
static void text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t c, int p) {
    (void)u; (void)f; (void)p;
    if (texts < 16) { snprintf(said[texts], sizeof(said[0]), "%s", s); said_x[texts] = x; said_y[texts] = b; said_c[texts] = c; }
    texts++;
}
static int width(void *u, mw_font_t f, const char *s, int p) { (void)u; (void)f; return (int)strlen(s) * 8 * p / 100; }
static void tri(void *u, const float x[3], const float y[3], uint32_t c) { (void)u; (void)x; (void)c; if (tris < 16) tri_h[tris] = y[2] - y[0]; tris++; }
static int seen_all(void *u, int p) { (void)u; (void)p; return 1; }
static int seen_none(void *u, int p) { (void)u; (void)p; return 0; }
static int asked;
static int seen_count(void *u, int p) { (void)u; (void)p; asked++; return 1; }

static fft_view_t view(void) {   /* looking along +x from the origin, 4:3 (firefight_tags_test.c's) */
    fft_view_t v;
    memset(&v, 0, sizeof(v));
    v.right[1] = -1.0f; v.up[2] = 1.0f; v.fwd[0] = 1.0f;
    const float focal = 320.0f / 0.70020753821f;
    v.scr_cx = 320.0f; v.scr_cy = 240.0f; v.scr_sx = focal; v.scr_sy = focal;
    v.hud_scale = 1.0f; v.hud_scale_x = 1.0f; v.aspect = 1.0f;
    return v;
}

/* ---- the look shots: a flat sky and ground, a dark body per player, the markers over them ---- */
static uint16_t frame[640 * 480];
static void fill(int x0, int y0, int x1, int y1, uint16_t c) {
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < 480; y++) for (int x = x0 < 0 ? 0 : x0; x < x1 && x < 640; x++) frame[y * 640 + x] = c;
}
static void host_tri(void *u, const float x[3], const float y[3], uint32_t argb) {   /* the PVR's flat triangle, alpha blended into the ARGB4444 frame */
    (void)u;
    const float minx = fminf(x[0], fminf(x[1], x[2])), maxx = fmaxf(x[0], fmaxf(x[1], x[2])), miny = fminf(y[0], fminf(y[1], y[2])), maxy = fmaxf(y[0], fmaxf(y[1], y[2]));
    const uint16_t c = menu_argb4444(argb);
    for (int py = (int)miny; py <= (int)maxy; py++)
        for (int px = (int)minx; px <= (int)maxx; px++) {
            const float sx = (float)px + 0.5f, sy = (float)py + 0.5f;
            float e[3];
            for (int k = 0; k < 3; k++) { const int j = (k + 1) % 3; e[k] = (x[j] - x[k]) * (sy - y[k]) - (y[j] - y[k]) * (sx - x[k]); }
            if (!((e[0] >= 0 && e[1] >= 0 && e[2] >= 0) || (e[0] <= 0 && e[1] <= 0 && e[2] <= 0)) || px < 0 || px >= 640 || py < 0 || py >= 480) continue;
            frame[py * 640 + px] = c | 0xf000u;
        }
}
static void shot(const char *dir, int n, const mpm_player_t *p, int count, const mpm_target_t *t) {
    mw_sink_t s;
    menu_frame_t f = { frame, 640, 480, 0, 0, 0, 0, 0 };
    menu_frame_sink(&s, &f);
    fill(0, 0, 640, 240, 0xf8acu); fill(0, 240, 640, 480, 0xf564u);   /* sky, grass */
    const fft_view_t v = view();
    for (int i = 1; i < count; i++) {   /* a body: 0.7 wu tall, 0.3 wide */
        fft_point_t a, b;
        const float top[3] = { p[i].feet[0], p[i].feet[1], p[i].feet[2] + MPM_HEAD }, foot[3] = { p[i].feet[0], p[i].feet[1], p[i].feet[2] };
        if (!fft_project(&v, top, &a) || !fft_project(&v, foot, &b)) continue;
        const float hw = 0.15f * (b.y - a.y) / 0.7f;
        fill((int)(a.x - hw), (int)a.y, (int)(a.x + hw), (int)b.y, p[i].team ? 0xf336u : 0xf733u);
    }
    static const uint32_t teams[2] = { 0xffcc6666u, 0xff6666ccu };   /* MP_CARNAGE_RED / BLUE, level.c's */
    mpm_draw(&s, host_tri, NULL, &v, p, count, 0, 1, 1, teams, 0xffb4c8dcu, 0.0f, NULL, NULL);
    if (t) mpm_draw_target(&s, t, p, count);
    char path[512];
    snprintf(path, sizeof(path), "%s/mp_markers_%d.ppm", dir, n);
    FILE *o = fopen(path, "wb");
    if (!o) { failures++; return; }
    fprintf(o, "P6\n640 480\n255\n");
    for (int i = 0; i < 640 * 480; i++) {
        const uint16_t c = frame[i];
        const unsigned char rgb[3] = { (unsigned char)(((c >> 8) & 15) * 17), (unsigned char)(((c >> 4) & 15) * 17), (unsigned char)((c & 15) * 17) };
        fwrite(rgb, 1, 3, o);
    }
    fclose(o);
}

int main(int argc, char **argv) {
    const mw_sink_t sink = { NULL, rect, text, width, NULL, NULL, NULL, NULL };
    const fft_view_t v = view();
    static const uint32_t teams[2] = { 0xffd94c4cu, 0xff4c7fd9u };

    /* the depth crop (hud.c:940-948): whole at the near plane, half and a bit (0.5375) from about 9.5 wu out */
    CHECK(fabsf(mpm_tri_keep(MPM_Z_NEAR) - 1.0f) < 1e-4f);
    CHECK(fabsf(mpm_tri_keep(5.0f) - (1.0f - (5.0f - MPM_Z_NEAR) * 100.0f / (MPM_Z_FAR - MPM_Z_NEAR) * 0.5f)) < 1e-3f);
    CHECK(fabsf(mpm_tri_keep(40.0f) - 0.5375f) < 1e-4f);
    /* the allies' names (hud.c:1191): whole to 15 wu, 0.4 from 51 */
    CHECK(mpm_name_alpha(10.0f) == 1.0f && fabsf(mpm_name_alpha(45.0f) - 0.5f) < 1e-4f && mpm_name_alpha(100.0f) == 0.4f);

    /* the hold (game_engine.c:8538-8547): a new target waits for the old to count down; the alpha (hold/10)^1.9 / 2 */
    mpm_target_t t;
    mpm_target_reset(&t);
    mpm_target_tick(&t, 3);
    CHECK(t.shown == 3 && t.count == 0 && mpm_target_alpha(&t) == 0.0f);
    for (int i = 0; i < 20; i++) mpm_target_tick(&t, 3);
    CHECK(t.count == MPM_TARGET_HOLD && fabsf(mpm_target_alpha(&t) - 0.5f) < 1e-3f);
    t.count = 5;
    CHECK(fabsf(mpm_target_alpha(&t) - powf(0.5f, 1.9f) * 0.5f) < 1e-3f);
    t.count = MPM_TARGET_HOLD;
    for (int i = 0; i < 14; i++) mpm_target_tick(&t, 5);
    CHECK(t.shown == 3 && t.count == 1);   /* still the old name, fading */
    mpm_target_tick(&t, 5);
    CHECK(t.shown == 5 && t.count == 0);
    mpm_target_tick(&t, MPM_NONE);
    CHECK(t.shown == MPM_NONE);

    /* the cone (game_engine.c:3036-3087): living, not the viewer, within 7.5 degrees, nearer than 20 wu, seen; any team */
    mpm_player_t p[5] = {
        { "Me", { 0, 0, 0 }, 0, 1, 0 }, { "Zealot", { 10, 0.5f, -0.6f }, 0, 1, 0 }, { "Ranger", { 10, 3, -0.6f }, 1, 1, 0 }, { "Ultra", { 25, 0, -0.6f }, 1, 1, 0 }, { "Kilo", { 8, -0.3f, -0.6f }, 1, 0, 0 } };
    const float eye[3] = { 0, 0, 0 }, fwd[3] = { 1, 0, 0 };
    CHECK(mpm_cone_pick(eye, fwd, p, 5, 0, seen_all, NULL) == 1);     /* Ranger 17 degrees off, Ultra 25 wu, Kilo dead */
    CHECK(mpm_cone_pick(eye, fwd, p, 5, 0, seen_none, NULL) == MPM_NONE);
    CHECK(mpm_cone_pick(eye, fwd, p, 5, 1, seen_all, NULL) == MPM_NONE);   /* the viewer never names himself */
    p[2].feet[1] = 0.6f;
    CHECK(mpm_cone_pick(eye, fwd, p, 5, 0, seen_all, NULL) == 2);     /* two in the cone: the last, as OpenCE's loop leaves it */
    p[2].feet[1] = 3.0f;
    const float back[3] = { -1, 0, 0 };
    CHECK(mpm_cone_pick(eye, back, p, 5, 0, seen_all, NULL) == MPM_NONE);

    /* the frame: a triangle and a name over each living teammate only */
    texts = tris = 0;
    CHECK(mpm_draw(&sink, tri, NULL, &v, p, 5, 0, 1, 1, teams, 0xffb4c8dcu, 0.0f, NULL, NULL) == 1 && tris == 1 && texts == 1 && !strcmp(said[0], "Zealot"));
    CHECK(said_y[0] < 240 && fabsf(tri_h[0] - MPM_TRI_H * mpm_tri_keep(10.0f)) < 1e-3f);
    texts = tris = 0;
    CHECK(mpm_draw(&sink, tri, NULL, &v, p, 5, 0, 0, 1, teams, 0xffb4c8dcu, 0.0f, NULL, NULL) == 1 && tris == 0);   /* friendly navpoints off: the name only */
    texts = tris = 0;
    CHECK(mpm_draw(&sink, tri, NULL, &v, p, 5, 0, 1, 0, teams, 0xffb4c8dcu, 0.0f, NULL, NULL) == 0 && tris == 1 && texts == 0);   /* radar off: the triangle only */
    texts = tris = 0;
    CHECK(mpm_draw(&sink, tri, NULL, &v, p, 5, 2, 1, 1, teams, 0xffb4c8dcu, 0.0f, NULL, NULL) == 1 && !strcmp(said[0], "Ultra"));   /* the blue viewer: his teammate (Kilo is dead) */
    p[1].feet[0] = -10.0f;
    texts = tris = 0;
    CHECK(mpm_draw(&sink, tri, NULL, &v, p, 5, 0, 1, 1, teams, 0xffb4c8dcu, 0.0f, NULL, NULL) == 0 && tris == 0);   /* behind the camera */
    p[1].feet[0] = 10.0f;
    /* the names as OpenCE (her order 11-05, hud.c:1227-1260): an enemy's name in red, only within the motion sensor's range, uncamouflaged and in sight, whole to four fifths
     * of the range (:1151-1157, :1194); an ally's needs no range or sight; the radar off: none; friends only: allies */
    CHECK(mpm_enemy_alpha(10.0f, 25.0f) == 1.0f && fabsf(mpm_enemy_alpha(22.5f, 25.0f) - 0.5f) < 1e-4f && mpm_enemy_alpha(25.0f, 25.0f) == 0.0f);
    texts = tris = 0;
    CHECK(mpm_draw(&sink, tri, NULL, &v, p, 5, 0, 1, MPM_NAMES_ALL, teams, 0xffb4c8dcu, 20.0f, seen_all, NULL) == 2 && tris == 1);   /* Zealot (ally) and Ranger; Ultra 25 wu out, Kilo dead */
    CHECK(!strcmp(said[0], "Zealot") && !strcmp(said[1], "Ranger") && said_c[1] == (0xff000000u | MPM_ENEMY_RGB));   /* red, whole at 10.4 of 20 wu */
    texts = 0;
    CHECK(mpm_draw(&sink, tri, NULL, &v, p, 5, 0, 1, MPM_NAMES_ALL, teams, 0xffb4c8dcu, 20.0f, seen_none, NULL) == 1 && !strcmp(said[0], "Zealot"));   /* out of sight: the enemy's goes, the ally's stays */
    p[2].camo = 1; texts = 0;
    CHECK(mpm_draw(&sink, tri, NULL, &v, p, 5, 0, 1, MPM_NAMES_ALL, teams, 0xffb4c8dcu, 20.0f, seen_all, NULL) == 1);   /* camouflaged: no name */
    p[2].camo = 0.5f; texts = 0;
    CHECK(mpm_draw(&sink, tri, NULL, &v, p, 5, 0, 1, MPM_NAMES_ALL, teams, 0xffb4c8dcu, 20.0f, seen_all, NULL) == 2);   /* camo 0.5 is not above it (hud.c:1158): named */
    p[2].camo = 0.51f; texts = 0;
    CHECK(mpm_draw(&sink, tri, NULL, &v, p, 5, 0, 1, MPM_NAMES_ALL, teams, 0xffb4c8dcu, 20.0f, seen_all, NULL) == 1);   /* a shot's ding below 0.5 shows it, 0.51 hides it */
    asked = 0; texts = 0;
    CHECK(mpm_draw(&sink, tri, NULL, &v, p, 5, 0, 1, MPM_NAMES_ALL, teams, 0xffb4c8dcu, 20.0f, seen_count, NULL) == 1 && asked == 0);   /* range and camo cut first: sight is asked of neither Ultra (25 wu) nor Ranger (camo) */
    p[2].camo = 0; asked = 0; texts = 0;
    CHECK(mpm_draw(&sink, tri, NULL, &v, p, 5, 0, 1, MPM_NAMES_ALL, teams, 0xffb4c8dcu, 20.0f, seen_count, NULL) == 2 && asked == 1);   /* only the one enemy that passed both is asked */
    texts = 0;
    CHECK(mpm_draw(&sink, tri, NULL, &v, p, 5, 0, 1, MPM_NAMES_FRIENDS, teams, 0xffb4c8dcu, 20.0f, seen_all, NULL) == 1 && !strcmp(said[0], "Zealot"));   /* friends only */
    texts = tris = 0;
    CHECK(mpm_draw(&sink, tri, NULL, &v, p, 5, 0, 1, MPM_NAMES_NONE, teams, 0xffb4c8dcu, 20.0f, seen_all, NULL) == 0 && tris == 1 && texts == 0);   /* the radar off: no names */
    {   /* free for all: each player his own team (game_engine.c:7636-7648): no triangle, every name an enemy's, by the same rules */
        mpm_player_t f[5];
        memcpy(f, p, sizeof f);
        for (int i = 0; i < 5; i++) f[i].team = (int8_t)i;
        texts = tris = 0;
        CHECK(mpm_draw(&sink, tri, NULL, &v, f, 5, 0, 1, MPM_NAMES_ALL, teams, 0xffb4c8dcu, 20.0f, seen_all, NULL) == 2 && tris == 0);
        CHECK(said_c[0] == (0xff000000u | MPM_ENEMY_RGB) && said_c[1] == (0xff000000u | MPM_ENEMY_RGB));
        texts = 0;
        CHECK(mpm_draw(&sink, tri, NULL, &v, f, 5, 0, 1, MPM_NAMES_ALL, teams, 0xffb4c8dcu, 20.0f, seen_none, NULL) == 0 && texts == 0);   /* behind a wall: nothing */
    }
    /* the crosshair's name: 11 characters at most, centred, light blue at its alpha */
    mpm_player_t longp[2] = { { "Me", { 0, 0, 0 }, 0, 1, 0 }, { "ABCDEFGHIJKLMNOP", { 5, 0, 0 }, 1, 1, 0 } };
    t.shown = 1; t.count = 15; texts = 0;
    mpm_draw_target(&sink, &t, longp, 2);
    CHECK(texts == 1 && !strcmp(said[0], "ABCDEFGHIJK") && said_x[0] == 320 - 44 && said_y[0] == MPM_TARGET_BASE && said_c[0] == fft_argb(MPM_TARGET_ARGB, 0.5f));

    /* F-MP-SAIRA: the names' face: the Halo SMALL font unless the match holds the pak and the names are drawing (Saira 14 px = the ITEM face at 84 %, drawn 1:1) */
    int pct = 0;
    mw_dossier_loaded = 0; mw_mp_saira = 1;
    CHECK(mpm_name_font(&pct) == MW_FONT_SMALL && pct == 100);   /* the pak refused (VRAM gate): the Halo font */
    mw_dossier_loaded = 1; mw_mp_saira = 0;
    CHECK(mpm_name_font(&pct) == MW_FONT_SMALL && pct == 100);   /* the pak held, other HUD text (top-left help): the Halo font */
    mw_mp_saira = 1;
    CHECK(mpm_name_font(&pct) == (MPM_NAME_SAIRA_PX == 14 ? MW_FONT_ITEM : MW_FONT_SMALL) && pct == (MPM_NAME_SAIRA_PX == 14 ? 84 : 100));
    CHECK(mw_dossier_pct(MW_FONT_ITEM, 84) == 100);   /* 14 px at its nominal size */
    mw_dossier_loaded = 0; mw_mp_saira = 0;

    if (argc >= 3) {   /* the look shots */
        if (font_load(argv[1]) != 0) { printf("no fonts.pak\n"); return 2; }
        mpm_player_t a[6] = { { "Me", { 0, 0, 0 }, 0, 1, 0 }, { "Zealot", { 4, 0.8f, -0.62f }, 0, 1, 0 }, { "Bravo", { 12, -2.5f, -0.62f }, 0, 1, 0 }, { "Echo", { 30, 4, -0.62f }, 0, 1, 0 },
                              { "Ranger", { 9, 2.2f, -0.62f }, 1, 1, 0 }, { "Tango", { 20, -5, -0.62f }, 1, 1, 0 } };
        mpm_target_t tg = { 4, 15 };
        shot(argv[2], 1, a, 6, &tg);   /* team game: three teammates near / mid / far, the crosshair on an enemy */
        a[1].team = 1; a[2].team = 1; a[3].team = 1;
        shot(argv[2], 2, a, 6, NULL);   /* no teammate: nothing over anyone */
        if (argc >= 4) {   /* shot 3: shot 1 on Saira */
            if (font_dossier_load(argv[3]) != 0) { printf("no dossier_fonts.pak\n"); return 2; }
            a[1].team = 0; a[2].team = 0; a[3].team = 0;
            mw_dossier_loaded = 1; mw_mp_saira = 1;
            shot(argv[2], 3, a, 6, &tg);
            mw_dossier_loaded = 0; mw_mp_saira = 0;
        }
    }
    printf("mp_markers: %d failures\n", failures);
    return failures != 0;
}
