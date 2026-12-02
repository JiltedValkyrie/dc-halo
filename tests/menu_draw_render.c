/* Host screenshot renderer for the menu pages: tests/menu_draw_render <fonts.pak> <logo.argb or -> <outdir> [now_ms]
 * Draws every page through menu_draw.c and menu_sink_frame.c (the same files the Dreamcast runs) onto the title backdrop and writes one
 * PPM per scenario; tools/menu_screens.py turns them into PNG sheets. Pure host code. */
#include "net/pubaddr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MENU_NET_IMPLEMENTATION
#include "font.h"
#include "menu.h"
#include "menu_draw.h"
#include "menu_sink_frame.h"
#if defined(MENU_LANG) && MENU_LANG   /* LANG_OFFER: a disc with PORTUGUES and subtitles (F-LANG-TABLE); built with src/lang.c */
#include "lang.h"
#endif
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#include "net/directory_browser.h"
#include "net/directory_setup.h"
static directory_browser_view_t browser_preview;
static directory_setup_view_t online_preview;
const struct directory_browser_view *menu_directory_view(void) { return &browser_preview; }
const struct directory_setup_view *menu_online_view(void) {return &online_preview;}
#endif

#define W 640
#define H 480

static uint16_t rgb(unsigned r, unsigned g, unsigned b) { return 0xf000 | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4); }

/* main.c background(), copied: gradient, stars, the tilted ring */
static void backdrop(uint16_t *px) {
    unsigned seed = 42;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) px[y * W + x] = rgb(3 + y / 80, 8 + y / 40, 18 + y / 18);
    for (int i = 0; i < 360; ++i) {
        seed = seed * 1664525u + 1013904223u; unsigned x = (seed >> 8) % W;
        seed = seed * 1664525u + 1013904223u; unsigned y = (seed >> 8) % H;
        px[y * W + x] = rgb(90, 130, 155);
    }
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        float dx = x - 445.0f, dy = y - 235.0f, u = dx * 0.91f + dy * 0.415f, v = -dx * 0.415f + dy * 0.91f;
        float r = u * u / (112.0f * 112.0f) + v * v / (268.0f * 268.0f);
        if (r > 0.83f && r < 1.0f) { unsigned light = 65 + (unsigned)((1.0f - r) * 600); px[y * W + x] = rgb(light / 2, light, light + 35); }
    }
}

/* the logo as scene.c draws it: its art 1:1 at (44, 44) on every page but the title (F-TITLE-LOCKUP: MW_TITLE_LOGO_W wide at MW_TITLE_LOGO_X, MW_TITLE_LOGO_Y) */
static int logo_art_w, logo_art_h;
static void draw_logo(uint16_t *px, const uint16_t *logo, int x0, int y0, int w, int h) {
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        uint16_t c = logo[(y * logo_art_h / h) * 512 + x * logo_art_w / w];
        unsigned a = (c >> 12) * 17;
        if (!a) continue;
        uint16_t *d = px + (y0 + y) * W + x0 + x;
        unsigned dr = ((*d >> 8) & 15) * 17, dg = ((*d >> 4) & 15) * 17, db = (*d & 15) * 17;
        unsigned r = (dr * (255 - a) + ((c >> 8) & 15) * 17 * a) / 255, g = (dg * (255 - a) + ((c >> 4) & 15) * 17 * a) / 255, b = (db * (255 - a) + (c & 15) * 17 * a) / 255;
        *d = rgb(r, g, b);
    }
}

/* a translucent rect over the opaque picture, as the PVR blends a flat quad */
static void blend_rect(uint16_t *px, int x0, int y0, int w, int h, unsigned a, unsigned r, unsigned g, unsigned b) {
    for (int y = y0; y < y0 + h && y < H; y++)
        for (int x = x0; x < x0 + w && x < W; x++) {
            uint16_t *d = px + y * W + x;
            const unsigned dr = ((*d >> 8) & 15) * 17, dg = ((*d >> 4) & 15) * 17, db = (*d & 15) * 17;
            *d = rgb((dr * (255 - a) + r * a) / 255, (dg * (255 - a) + g * a) / 255, (db * (255 - a) + b * a) / 255);
        }
}

/* the CPU frame (ARGB4444, its own alpha) over the picture */
static void overlay(uint16_t *px, const uint16_t *ui) {
    for (int i = 0; i < W * H; i++) {
        const unsigned a = (ui[i] >> 12) * 17;
        if (!a) continue;
        const unsigned dr = ((px[i] >> 8) & 15) * 17, dg = ((px[i] >> 4) & 15) * 17, db = (px[i] & 15) * 17;
        px[i] = rgb((dr * (255 - a) + ((ui[i] >> 8) & 15) * 17 * a) / 255, (dg * (255 - a) + ((ui[i] >> 4) & 15) * 17 * a) / 255, (db * (255 - a) + (ui[i] & 15) * 17 * a) / 255);
    }
}

static const char *section_name(unsigned s) {
    static const char *const names[] = { "BEGINNING", "LIFEPOD", "CRYO", "BRIDGE", "ESCAPE", "FINAL" };
    return s < 6 ? names[s] : "?";
}

static void save_ppm(const char *dir, const char *name, const uint16_t *px) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", path); exit(1); }
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) { unsigned c = px[i]; fputc(((c >> 8) & 15) * 17, f); fputc(((c >> 4) & 15) * 17, f); fputc((c & 15) * 17, f); }
    fclose(f);
}

/* scene.c draw_wash, on this 4444 picture */
static void wash(uint16_t *px, int mode) {
    const unsigned r = (mw_wash_theme->wash_rgb >> 16) & 255, g = (mw_wash_theme->wash_rgb >> 8) & 255, b = mw_wash_theme->wash_rgb & 255;
    if (mode == MW_WASH_OFF) return;
    if (mode == MW_WASH_ALL) blend_rect(px, 0, 0, W, H, MW_WASH_FULL, r, g, b);
    else {
        for (int x = 0; x < mw_wash_theme->wash_end_x; x++) blend_rect(px, x, 0, 1, H, x < mw_wash_theme->wash_hold_x ? mw_wash_theme->wash_peak : mw_wash_theme->wash_peak * (unsigned)(mw_wash_theme->wash_end_x - x) / (mw_wash_theme->wash_end_x - mw_wash_theme->wash_hold_x), r, g, b);
        for (int y = 0; y < H; y++) blend_rect(px, 340 + 150 - y * 300 / H, y, 60, 1, mw_wash_theme->band_alpha, (MW_BAND_RGB >> 16) & 255, (MW_BAND_RGB >> 8) & 255, MW_BAND_RGB & 255);
    }
    for (int y = 0; y < MW_VIGNETTE_H; y++) {
        const unsigned a = mw_wash_theme->vignette * (unsigned)(MW_VIGNETTE_H - y) / MW_VIGNETTE_H;
        blend_rect(px, 0, y, W, 1, a, r, g, b);
        blend_rect(px, 0, H - 1 - y, W, 1, a, r, g, b);
    }
}

int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "usage: menu_draw_render fonts.pak logo.argb|- outdir [now_ms]\n"); return 2; }
    if (font_load(argv[1]) != 0) { fprintf(stderr, "fonts.pak not loaded\n"); return 1; }
    if (getenv("DOSSIER_PAK") && font_dossier_load(getenv("DOSSIER_PAK"))) { fprintf(stderr, "dossier_fonts.pak not loaded\n"); return 1; }   /* F-DOSSIER-SAIRA, with THEME */
    mw_dossier_loaded = font_dossier_ready();
    {   /* the difficulty icons beside fonts.pak (assets_build/menu/difficulty.argb, tools/extract-menu-graphics.py), as main.c loads them; missing: the squares */
        static uint16_t icons_blob[MENU_ICONS_BYTES / 2u];
        char path[512];
        const char *slash = strrchr(argv[1], '/'), *back = strrchr(argv[1], '\\');
        if (back && (!slash || back > slash)) slash = back;
        snprintf(path, sizeof(path), "%.*sdifficulty.argb", slash ? (int)(slash - argv[1] + 1) : 0, argv[1]);
        FILE *f = fopen(path, "rb");
        if (f) {
            const size_t got = fread(icons_blob, 1, sizeof(icons_blob), f);
            menu_icons_t icons;
            if (fgetc(f) == EOF && !menu_icons_parse((const uint8_t *)icons_blob, got, &icons)) { menu_frame_set_icons(&icons); menu_draw_set_icon_hook(menu_frame_icon); }
            fclose(f);
        }
    }
    uint16_t *logo = NULL;
    if (strcmp(argv[2], "-")) {
        /* 'DCLG' (extract-menu-graphics.py bake_logo), PAL4 512x64: a row of twiddled 64 squares */
        static uint16_t h[6], pal[16];
        static uint8_t texels[512 * 64 / 2];
        char magic[4];
        logo = malloc(512 * 64 * 2);
        FILE *f = fopen(argv[2], "rb");
        if (!f || fread(magic, 1, 4, f) != 4 || memcmp(magic, "DCLG", 4) || fread(h, 2, 6, f) != 6 || h[0] != 512 || h[1] != 64 || h[4] != 1 || h[5] > 16
            || fread(pal, 2, h[5], f) != h[5] || fread(texels, 1, sizeof(texels), f) != sizeof(texels)) { fprintf(stderr, "logo not read\n"); return 1; }
        fclose(f);
        logo_art_w = h[2]; logo_art_h = h[3];
        for (int y = 0; y < 64; y++) for (int x = 0; x < 512; x++) {
            unsigned i = (unsigned)(x / 64) * 64 * 64;
            for (int bit = 0; bit < 6; bit++) i |= (unsigned)(((y >> bit) & 1) << (2 * bit)) | (unsigned)(((x % 64 >> bit) & 1) << (2 * bit + 1));
            logo[y * 512 + x] = pal[(texels[i / 2] >> (i & 1 ? 4 : 0)) & 15];
        }
    }
    uint64_t now = argc > 4 ? strtoull(argv[4], NULL, 10) : 400;
    static uint16_t frame[W * H], back[W * H], out[W * H];
    backdrop(back);
    mw_sink_t sink;
    menu_frame_t shown = { frame, W, H, 0, 0, 0, 0, 0 };
    menu_frame_sink(&sink, &shown);
    menu_draw_info_t info = { 1, 0, 0, 1, 1, 0, now, "v0.5.5 Build 8 (host-preview)", "", section_name, 0 };
    static menu_t m;
    char name[64];
    static const char help[] = "RESTORE THE POWER\nFind the three power cells and carry them to the lift.\n\nPress X to use a device.\nPress Y to switch weapons.\nHold the left trigger to zoom the rifle.\nThe motion tracker shows moving things near you.\nShields recharge when you are not hit.\nHealth packs heal the Chief.\nGrenades: L throws, B switches.\nMelee with the right trigger up close.\nA checkpoint saves your place.\nFind cover and breathe.";
    #if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    const int first = 24, count = 51; /* focused multiplayer previews */
#else
    const int first = 0, count = 24;
#endif
    for (int n = first; n < count; n++) {
        menu_init(&m);
        m.theme = m.theme_row = getenv("THEME") != NULL;   /* the DOSSIER shots */
        m.controls.look_sens = 5;
        info.level_paused = 0;
        const char *label = "main";
        switch (n) {
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
            case 42: case 43: case 44: case 45: case 46: case 47: case 48: case 49:
                memset(&online_preview,0,sizeof online_preview);memset(&browser_preview,0,sizeof browser_preview);
                m.page=n==48?PAGE_MP:PAGE_MP_BROWSER;m.mp_kind=MP_KIND_FIND;m.mp_row=n==48?MP_ROW_START:0;
                online_preview.state=n==42?DSET_CHECKING:n==43?DSET_NO_CARD:n==44||n==48?DSET_NEEDS_TRANSFER:n==45?DSET_CLOCK:n==46?DSET_FULL:n==49?DSET_RENEW:DSET_CORRUPT;
                online_preview.unit=1;online_preview.needed=2;
                label=n==42?"online_checking":n==43?"online_no_vmu":n==44?"online_unavailable":n==45?"online_clock":n==46?"online_full":n==47?"online_corrupt":n==49?"online_renew":"online_host";
                break;
            case 24: m.page = PAGE_MP_HUB; m.mp_hub_row = MP_HUB_ONLINE; label = "mp_hub"; break;
            case 25: m.page = PAGE_MP_CUSTOM; m.mp_custom_row = MP_CUSTOM_SEX; label = "mp_customise"; break;
            case 26: m.page = PAGE_MP_OPT; label = "mp_options"; break;
            case 27: m.page = PAGE_MP_KIND; m.mp_kind = MP_KIND_FIND; m.mp_kind_row = MP_KIND_XPLAY; label = "mp_find_off"; break;
            case 28: m.page = PAGE_MP_KIND; m.mp_kind = MP_KIND_FIND; m.mp_kind_row = MP_KIND_JOIN; label = "mp_find_join"; break;
            case 29: m.page = PAGE_MP_KIND; m.mp_kind = MP_KIND_FIND; m.mp_kind_row = MP_KIND_HOST; label = "mp_find_host"; break;
            case 30: m.page = PAGE_MP_KIND; m.mp_kind = MP_KIND_LAN; m.mp_kind_row = MP_KIND_XPLAY; label = "mp_lan"; break;
            case 31: m.page = PAGE_MP; m.mp_kind = MP_KIND_LAN; m.mp_row = MP_ROW_START; m.mp_type = MP_TYPE_CTF; m.mp_score = menu_mp_score_default(MP_TYPE_CTF); label = "mp_setup_lan_ctf"; break;
            case 32: m.page = PAGE_MP; m.mp_kind = MP_KIND_FIND; m.mp_row = MP_ROW_START; label = "mp_setup_find"; break;
            case 33: m.page = PAGE_MP_JOIN; m.mp_kind = MP_KIND_H2H; label = "mp_join_h2h"; break;
            case 34: m.page = PAGE_MP_HOST; m.mp_kind = MP_KIND_H2H; m.mp_net.pub_state = PA_OPEN; m.mp_net.pub_ip = 0xC6336401u + 0x01000000u; m.mp_net.status = NET_PLAY_WAITING; label = "mp_host_public"; break;
            case 35: m.page = PAGE_MP_HOST; m.mp_kind = MP_KIND_FIND; m.mp_net.status = NET_PLAY_WAITING; label = "mp_host_listed"; break;
            case 36: case 37: case 38: case 39: case 40: case 41: case 50:
                memset(&browser_preview,0,sizeof browser_preview);
                m.page=PAGE_MP_BROWSER;m.mp_kind=MP_KIND_FIND;
                browser_preview.state=n==50?DB_STALE:n==36?DB_LOADING:n==37?DB_EMPTY:n==38?DB_ERROR:DB_READY;
                browser_preview.error=DB_ERR_VERIFY;
                label=n==50?"browser_stale":n==36?"browser_loading":n==37?"browser_empty":n==38?"browser_error":n==39?"browser_rows":n==40?"browser_full":"browser_scroll";
                if(n>=39) {
                    browser_preview.count=16;m.mp_row=n==50?0:n==41?17:n==40?3:2;
                    for(unsigned i=0;i<16;i++) {
                        directory_browser_row_t *r=&browser_preview.rows[i];
                        snprintf(r->name,sizeof r->name,"Test match %u",i+1);
                        strcpy(r->map,"Blood Gulch");strcpy(r->mode,"Slayer");
                        r->players=i==1?2:1;r->capacity=2;r->joinable=i!=1;r->protocol=DB_PROTOCOL_DCE;
                    }
                }
                break;
#endif
            case 0: m.page = PAGE_TITLE; label = "title"; break;
            case 23: m.page = PAGE_THEME_ASK; label = "theme_ask"; break;
            case 1: m.page = PAGE_MAIN; m.main_row = 5; label = "main"; break;
            case 2: m.page = PAGE_CAMPAIGN; m.campaign_row = 2 + 1; m.save_present = 1; m.save_map = 3; m.level = 2; m.difficulty = 1; label = "level"; break;
            case 3: m.page = PAGE_CAMPAIGN; m.campaign_active = 1; m.campaign_row = 3; m.level = 8; label = "level_active"; break;
            case 4: m.page = PAGE_SETTINGS; m.settings_row = 3; m.debug_info = 2; label = "settings"; break;
            case 5: m.page = PAGE_VMU; m.vmu_row = 1; label = "vmu"; break;
            case 6: m.page = PAGE_CONTROLS; m.controls_row = 0; label = "controls"; break;
            case 7: m.page = PAGE_PAUSE; m.pause_row = 0; strcpy(m.objective, "Get to the bridge. Find Captain Keyes. Cortana is waiting for you."); label = "pause"; break;
            case 8: m.page = PAGE_PAUSE; m.pause_row = 0; m.debug_info = 1; strcpy(m.objective, "Get to the bridge."); label = "pause_debug"; break;
            case 9: m.page = PAGE_VIDEO_CONFIRM; label = "confirm"; break;
            case 10: m.page = PAGE_HELP; snprintf(m.help, sizeof(m.help), "%s", help); m.help_scroll = 2; label = "help"; break;
            case 11: m.page = PAGE_GUIDE; label = "guide"; break;
            case 12: m.page = PAGE_FIREFIGHT; label = "outpost_firefight"; break;
            case 13: m.page = PAGE_MAIN; m.main_row = 0; info.level_paused = 1; info.controller = 0; label = "main_nopad"; break;
            case 14: m.page = PAGE_CAMPAIGN; m.campaign_row = 1; label = "level_start"; break;
            case 15: case 16: case 17: case 18: case 19:   /* VIDEO: one scenario per tab */
                m.page = PAGE_VIDEO; video_apply_preset(&m.video, 1); m.video_tab = n - 15; m.video_row = n == 16 ? 1 : 0; if (getenv("VIDEO_ROW")) m.video_row = atoi(getenv("VIDEO_ROW"));   /* a preview of one row (the NORMAL MAPS note for Gouache) */
                if (getenv("OBJECT_SHADOWS")) m.video.object_shadows = atoi(getenv("OBJECT_SHADOWS"));   /* ... and one OBJECT SHADOWS value (the ROCKFORT notes, Gouache 2026-12-01) */
                label = n == 15 ? "video_display" : n == 16 ? "video_world" : n == 17 ? "video_objects" : n == 18 ? "video_reflections" : "video_effects"; break;
            case 20: m.page = PAGE_REMAP; m.remap_row = 9; label = "remap"; break;
            case 21: m.page = PAGE_REMAP; m.remap_row = 3; m.remap_slot = 1; m.remap_capture = 1; label = "remap_capture"; break;
            default: m.page = PAGE_REMAP; m.remap_row = ACT_COUNT; label = "remap_restore"; break;
        }
        /* the pipeline of the console: the 3D scene (the backdrop here), the selected row's glow quad, the CPU frame over them (alpha), the logo quad on top */
        memset(frame, 0, sizeof(frame));
        info.controller = n != 13;
        shown.glow_on = 0;
        info.on_scene = 1;
#if defined(MENU_LANG) && MENU_LANG
        if (getenv("LANG_OFFER")) { lang_offered = 1u << LANG_EN | 1u << LANG_PT_BR; lang_subtitle_data = 1; if (m.page == PAGE_SETTINGS) m.settings_row = 0; }
#endif
        if (!menu_draw_page(&sink, &m, &info)) { fprintf(stderr, "page %d not drawn\n", n); return 1; }
        memcpy(out, back, sizeof(out));
        wash(out, menu_page_wash(&m));
        if (shown.glow_on) {   /* scene.c: the scrim colour, then the glow, both under the frame (which was cleared there) */
            blend_rect(out, shown.glow_x, shown.glow_y, shown.glow_w, shown.glow_h, MW_SCRIM >> 24, (MW_SCRIM >> 16) & 255, (MW_SCRIM >> 8) & 255, MW_SCRIM & 255);
            blend_rect(out, shown.glow_x, shown.glow_y, shown.glow_w, shown.glow_h, (unsigned)mw_glow_alpha(now), (MW_ACCENT_RGB >> 16) & 255, (MW_ACCENT_RGB >> 8) & 255, MW_ACCENT_RGB & 255);
        }
        overlay(out, frame);
        if (logo) {
            if (m.page == PAGE_TITLE) draw_logo(out, logo, MW_TITLE_LOGO_X, MW_TITLE_LOGO_Y, MW_TITLE_LOGO_W, MW_TITLE_LOGO_W * logo_art_h / logo_art_w);
            else if (m.page == PAGE_MAIN) draw_logo(out, logo, 44, 44, logo_art_w, logo_art_h);
        }
        snprintf(name, sizeof(name), "%02d_%s", n, label);
        save_ppm(argv[3], name, out);
    }
    puts("menu_draw_render: ok");
    return 0;
}
