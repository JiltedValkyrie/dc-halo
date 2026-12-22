/* Dreamcast menu frontend; local-disc music is streamed by audio.c. */
#include <kos.h>
#include "crash_screen.h"
#include "serial_out.h"   /* F-SERIAL-OFF: the boot tier */
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "map.h"
#include "menu.h"
#include "profile.h"   /* #23 / #33: the permanent profile */
#include "version.h"
#include "audio.h"
#include "dce_mem.h"
#include "mp_player_name.h"   /* the first-run name pool */
#include <time.h>
#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
#include "dialogue.h"   /* DISCOGRAPHY: the fight copies (discog_host) */
#endif
#include "sfx.h"
#include "scene.h"
#include "crt_filter.h"   /* #155 VIDEO FILTER */
#include "pvr_fx.h"   /* #303: PVR_FX_LIVE (plain header) */
#include "hacc_bloom.h"
#include "film_grain.h"
#if PVR_FX_SUBSET
#include "sh4der_pvrx.h"
#endif

#include "stack_peak.h"   /* STACK PEAK row (PARITYTEST image only) */
#include "firefight_vmu.h"
#include "outpost_save.h"
#include "outpost_ach.h"   /* #51: oach_mask, the OUTPOST achievement rows */
#include "outpost_team.h"
#include "outpost_talk.h"
#include "outpost_docs.h"
#include "outpost_story.h"
#include "outpost_chain.h"
#include "outpost_files.h"
#include "outpost_codex.h"
#include "outpost_armour.h"
#include "outpost_missions.h"
#include "outpost_music.h"
#include "outpost_voice.h"
#include "outpost_profile.h"
#include "level.h"
#include "disc_prompt.h"
#include "gdrom_toc.h"
#include "exec_hop.h"   /* F15.exec: MAIN > MULTIPLAYER (campaign ELF) / CAMPAIGN, FIREFIGHT (MP ELF) hand over to the other binary (launch 19) */
#include "theatre.h"
#include "settings.h"
#include "font.h"
#include "hud.h"
#include "controls_dc.h"
#include "campaign.h"
#include "menu_draw.h"
#include "menu_sink_frame.h"
#include "menu_sink_hud.h"
#include "menu_cache.h"
#include "menu_timing_probe.h"
#include "vmu.h"   /* F-VMU-LOADOUT: vmu_logo_all at the title */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER   /* the MP ELF's -D (disc 3): MULTIPLAYER's launch (launch_level 17) */
#include "map_mp.h"
#include "level_mp.h"
#include "mp_bot.h"
#include "mp_colours.h"
_Static_assert(MENU_MP_BOTS_MAX == MP_LOCAL_PLAYERS - 1 && MENU_MP_SKILLS == MP_SKILL_COUNT && MENU_MP_ARMOURS == MP_PROFILE_COLOURS, "the MULTIPLAYER page's BOTS, BOT SKILL and ARMOUR rows (menu.h)");
#endif
#include "menu_icons.h"   /* the difficulty badge's icons, /cd/difficulty.argb */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER && DCE_OPENCE
#include "menu_native_arena.h"
#include "net/opence_lobby.h"
#endif
#include "discio.h"       /* ... read through the disc route (disc_fopen / disc_fread) */
#include "outpost_story_art.h"   /* OUTPOST story pictures: the BRIEFING page's, the reader's document */
#include "lang.h"
#include "vram_copy.h"     /* background copies stop before the PVR restarts */

KOS_INIT_FLAGS(INIT_DEFAULT);

/* The menu's screens in the PVR's 32 pixel tiles: 640 x 480, and the 768 x 480 wide test. */
#define SCREEN_TILES_X 20u
#define WIDE_TILES_X 24u
#define SCREEN_TILES_Y 15u

/* The release multiplayer program hands FIREFIGHT, OUTPOST and the campaign to the
   campaign program (menu.c, launch 19), so their launches are not built into it.
   The FIREFIGHT test build (DCE_MP_FF) keeps them. */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER && !(defined(DCE_MP_FF) && DCE_MP_FF)
#define MAIN_MP_ONLY 1
#define MODE_ONLY __attribute__((unused))   /* used only by the launches left out */
#else
#define MAIN_MP_ONLY 0
#define MODE_ONLY
#endif

#define W 640
#define H 480
static uint16_t *backdrop, *frame;
static menu_cache_t frame_cache;   /* what the frame in memory shows (draw_menu): invalid whenever the frame is made again */

#if MENU_TIMING_PROBE
menu_timing_probe_t menu_timing_probe;
static void menu_timing_report(unsigned page, int leaving) {
    if (!mtp_finish(&menu_timing_probe, page, leaving)) return;
    const uint64_t *u = menu_timing_probe.us;
    const uint64_t wall = u[MTP_CONTROLS] + u[MTP_LOGIC] + u[MTP_AUDIO] + u[MTP_UI] + u[MTP_SCENE];
    printf("MENU TIME %u/%u page=%u n=%u us/mean wall=%llu controls=%llu logic=%llu audio=%llu ui=%llu scene=%llu nested(wait=%llu upload=%llu prep=%llu submit=%llu)\n",
           menu_timing_probe.lines, MTP_LINE_LIMIT, page, MTP_WINDOW,
           (unsigned long long)(wall / MTP_WINDOW),
           (unsigned long long)(u[MTP_CONTROLS] / MTP_WINDOW),
           (unsigned long long)(u[MTP_LOGIC] / MTP_WINDOW),
           (unsigned long long)(u[MTP_AUDIO] / MTP_WINDOW),
           (unsigned long long)(u[MTP_UI] / MTP_WINDOW),
           (unsigned long long)(u[MTP_SCENE] / MTP_WINDOW),
           (unsigned long long)(u[MTP_WAIT] / MTP_WINDOW),
           (unsigned long long)(u[MTP_UPLOAD] / MTP_WINDOW),
           (unsigned long long)(u[MTP_PREPARE] / MTP_WINDOW),
           (unsigned long long)(u[MTP_SUBMIT] / MTP_WINDOW));
}
#define MTP_REPORT(page, leaving) menu_timing_report((page), (leaving))
#else
#define MTP_REPORT(page, leaving) ((void)0)
#endif

static int resident_menu;
static uint16_t rgb(unsigned r, unsigned g, unsigned b) {
    return 0xf000 | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4);
}

static void background(void) {
    unsigned seed = 42;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            backdrop[y * W + x] = rgb(3 + y / 80, 8 + y / 40, 18 + y / 18);
    for (int i = 0; i < 360; ++i) {
        seed = seed * 1664525u + 1013904223u;
        unsigned x = (seed >> 8) % W;
        seed = seed * 1664525u + 1013904223u;
        unsigned y = (seed >> 8) % H;
        backdrop[y * W + x] = rgb(90, 130, 155);
    }
    /* Tilted orbital ring, generated on title entry instead of shipping artwork. */
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            float dx = x - 445.0f, dy = y - 235.0f;
            float u = dx * 0.91f + dy * 0.415f;
            float v = -dx * 0.415f + dy * 0.91f;
            float r = u*u / (112.0f*112.0f) + v*v / (268.0f*268.0f);
            if (r > 0.83f && r < 1.0f) {
                unsigned light = 65 + (unsigned)((1.0f-r) * 600);
                backdrop[y*W+x] = rgb(light / 2, light, light + 35);
            }
        }
    }
}

/* Title-only CPU images: release both before gameplay instead of pinning
 * 1.17 MiB in BSS across every campaign BSP. OpenCE main_setup_connection
 * disposes the UI map before main_new_map; main_load_ui_scenario performs the
 * reverse transition for title return. */
static int title_buffers_init(void) {
    backdrop = memalign(32, W * H * sizeof(*backdrop));
    frame = memalign(32, W * H * sizeof(*frame));
    if (!backdrop || !frame) {
        free(backdrop); free(frame);
        backdrop = frame = NULL;
        return -1;
    }
    background();
    menu_cache_invalidate(&frame_cache);
    return 0;
}

static void title_buffers_shutdown(void) {
    free(backdrop); free(frame);
    backdrop = frame = NULL;
    menu_cache_invalidate(&frame_cache);
}

/* Halo's own UI fonts from /cd/fonts.pak; the Dreamcast BIOS font only if the pack is missing. */
static void draw_text(font_id_t font, int x, int y, const char *s, uint16_t color) {
    if (font_ready()) font_draw(font, FONT_ARGB4444, frame, W, W, H, x, y, color, s);
    else bfont_draw_str_ex(frame + y * W + x, W, color, 0, 16, false, s);
}
static void heading(int x, int y, const char *s, uint16_t color) { draw_text(FONT_INTERSTATE, x, y, s, color); }
#define GLYPH_W 96   /* "HALO" in the Halo title font, stretched 4x wide, 2-3x tall */
static void title(int compact) {
    if(resident_menu || scene_logo_ready()) return;
    static uint16_t glyphs[GLYPH_W * 24];
    static int loaded;
    if (!loaded) {
        if (font_ready()) font_draw(FONT_INTERSTATE, FONT_ARGB4444, glyphs, GLYPH_W, GLYPH_W, 24, 2, 0, rgb(210, 235, 250), "HALO");
        else bfont_draw_str_ex(glyphs, GLYPH_W, rgb(210, 235, 250), 0, 16, false, "HALO");
        loaded = 1;
    }
    int height = compact ? 2 : 3;
    int top = compact ? 40 : 88;
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < GLYPH_W; ++x)
            if (glyphs[y * GLYPH_W + x])
                for (int sy = 0; sy < height; ++sy)
                    for (int sx = 0; sx < 4; ++sx)
                        frame[(top + y*height + sy)*W + 64 + x*4 + sx] = glyphs[y*GLYPH_W+x];
    heading(64, compact ? 94 : 168, "DREAMCAST EVOLVED", rgb(160, 205, 235));
}

static int saved_ok;
static int level_paused;   /* the level was left with START: CAMPAIGN reads RESUME and continues from the same spot */   /* the last VMU save succeeded (or nothing to save yet and a card is present) */

/* The list + card pages (menu_draw.c) draw through a sink: the CPU frame (title menu, menu_sink_frame.c), the HUD quads (resident pause menu,
 * menu_sink_hud.c, over the world through level_menu_rect) or, when fonts.pak is missing, the BIOS font on the frame. */
static void bios_text(void *user, mw_font_t font, int x, int baseline, const char *s, uint32_t argb, int pct) {
    (void)user; (void)font; (void)pct;
    int top = baseline - 12;
    if (top >= 0 && top < H - 24 && x >= 0 && x < W - 12) bfont_draw_str_ex(frame + top * W + x, W, menu_argb4444(argb | 0xff000000u), 0, 16, false, s);
}
static int bios_width(void *user, mw_font_t font, const char *s, int pct) {
    (void)user; (void)font; (void)pct;
    return (int)strlen(s) * 12;
}

/* Halo CE's four difficulty icons (menu_icons.h, tools/extract-menu-graphics.py): 9 KB of main RAM for the whole session, blitted into the title menu's CPU frame
 * (no VRAM). Missing or not the expected size: the OUTPOST and FIREFIGHT cards draw the small squares instead. */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER && DCE_OPENCE
/* Pixels and native connection never coexist. The 12-byte DIF1 header is
 * transient now: 8960+4 generation +4 menu_net pointer <= old8972B blob.
 * Generation lives outside the resettable loan. High bit means loan active. */
static union { opence_lobby_t native; uint16_t pixels[MENU_NATIVE_LOAN_BYTES / 2u]; } native_arena;
static uint32_t native_arena_generation;
_Static_assert(sizeof native_arena == MENU_NATIVE_LOAN_BYTES, "icon loan size");
_Static_assert(_Alignof(native_arena) >= _Alignof(uint32_t), "native loan alignment");
static void difficulty_icons_load(void) {
    if (native_arena_generation & 0x80000000u) return;
    uint8_t header[MENU_ICONS_HEAD];
    menu_frame_set_icons(NULL); menu_draw_set_icon_hook(NULL);
    FILE *f = disc_fopen("/cd/difficulty.argb", "rb");
    if (!f) { printf("MENU: difficulty.argb missing, the difficulty badge is squares\n"); return; }
    long size = -1;
    if (!fseek(f, 0, SEEK_END)) size = ftell(f);
    const int valid = size == (long)MENU_ICONS_BYTES && !fseek(f, 0, SEEK_SET) &&
        disc_fread(header, 1, sizeof header, f) == sizeof header &&
        !menu_icons_header(header, (size_t)size) &&
        disc_fread(native_arena.pixels, 1, sizeof native_arena.pixels, f) == sizeof native_arena.pixels;
    fclose(f);
    if (!valid) { printf("MENU: difficulty.argb invalid, the difficulty badge is squares\n"); return; }
    const menu_icons_t icons = { native_arena.pixels };
    menu_frame_set_icons(&icons); menu_draw_set_icon_hook(menu_frame_icon);
}
void *menu_native_arena_acquire(size_t bytes, uint32_t *generation) {
    if (!generation || !bytes || bytes > sizeof native_arena ||
        (native_arena_generation & 0x80000000u) || native_arena_generation == 0x7fffffffu) return NULL;
    *generation = ++native_arena_generation;
    native_arena_generation |= 0x80000000u;
    menu_frame_set_icons(NULL); menu_draw_set_icon_hook(NULL);
    return &native_arena.native;
}
void menu_native_arena_release(void *arena) {
    if (arena != &native_arena.native || !(native_arena_generation & 0x80000000u)) return;
    native_arena_generation &= 0x7fffffffu;
    difficulty_icons_load(); /* exactly once after all users were joined */
    menu_cache_invalidate(&frame_cache);
}
#else
static void difficulty_icons_load(void) {
    static uint16_t blob[MENU_ICONS_BYTES / 2u];   /* 2 byte aligned for the ARGB4444 texels */
    FILE *f = disc_fopen("/cd/difficulty.argb", "rb");
    if (!f) { printf("MENU: difficulty.argb missing, the difficulty badge is squares\n"); return; }
    long size = -1;
    if (!fseek(f, 0, SEEK_END)) size = ftell(f);   /* another size is another layout: refused whole */
    const size_t got = size == (long)sizeof(blob) && !fseek(f, 0, SEEK_SET) ? disc_fread(blob, 1, sizeof(blob), f) : 0;
    fclose(f);
    menu_icons_t icons;
    if (menu_icons_parse((const uint8_t *)blob, got, &icons)) { printf("MENU: difficulty.argb is not %ux%u x %u icons, the difficulty badge is squares\n", MENU_ICON_W, MENU_ICON_H, (unsigned)MENU_ICONS); return; }
    menu_frame_set_icons(&icons);
    menu_draw_set_icon_hook(menu_frame_icon);
}
#endif

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* The map marks before a match map's name (menu_marks.h): 2,060 B of main RAM for the session,
 * blitted into the title menu's CPU frame (no VRAM). A missing or wrong file: names, no marks. */
static uint16_t map_marks_blob[MAP_MARKS_BYTES / 2u];   /* 2 byte aligned for the texels */

static size_t map_marks_read(void) {
    FILE *f = disc_fopen("/cd/map_marks.argb", "rb");
    if (!f) {
        printf("MENU: map_marks.argb missing, no map marks\n");
        return 0;
    }
    long size = -1;
    if (!fseek(f, 0, SEEK_END))
        size = ftell(f);
    size_t got = 0;
    if (size == (long)sizeof(map_marks_blob) && !fseek(f, 0, SEEK_SET))
        got = disc_fread(map_marks_blob, 1, sizeof(map_marks_blob), f);
    fclose(f);
    if (!got)
        printf("MENU: map_marks.argb is %ld B, not %u B, no map marks\n", size,
               (unsigned)sizeof(map_marks_blob));
    return got;
}

static void map_marks_load(void) {
    const size_t got = map_marks_read();
    if (!got)
        return;
    const uint16_t *sheet;
    if (map_marks_parse(map_marks_blob, got, &sheet)) {
        printf("MENU: map_marks.argb is not a %ux%u sheet, no map marks\n",
               MAP_MARKS_W, MAP_MARKS_H);
        return;
    }
    menu_frame_set_marks(sheet);
    menu_draw_set_mark_hook(menu_frame_mark);
}
#endif

/* The title menu's frame is a 640 x 480 CPU picture the scene uploads and draws over the 3D scene. It is redrawn only when what it shows changed (menu_cache.h: the
 * loop used to redraw it, about 280,000 translucent pixels and a few hundred glyphs, every iteration: 15 frames a second on the SH4), and an unchanged frame is not
 * uploaded again (scene_hold_ui). The selected row's glow is the scene's own quad under the frame (scene_set_glow), so it pulses without a redraw. The resident (pause)
 * menu is HUD quads drawn every frame, no frame. */
static menu_frame_t glow_state = { NULL, W, H, 0, 0, 0, 0, 0 };

/* F-DOSSIER-SAIRA: dossier_fonts.pak (Saira Medium) while the title menu is up, both themes. A missing pak is the Halo fonts, asked once. */
static void dossier_fonts_free(void) { font_dossier_free(); mw_dossier_loaded = 0; }
static void dossier_fonts_sync(const menu_t *m) {
    (void)m;
    static int refused;
    static const char *loaded_pak;
    const int want = MW_DOSSIER_SAIRA;   /* UI-11: both themes (Gouache 2026-11-04) */
    if (!want) { dossier_fonts_free(); refused = 0; return; }
    /* H3 / #431: the pak of the language in use; LANGUAGE (title only) swaps it at once, whichever two languages (it tracked only Russian: EN -> EL / JA kept the Latin pak) */
    if (lang_dossier_changed(&loaded_pak) && (mw_dossier_loaded || refused)) { dossier_fonts_free(); refused = 0; }
    if (mw_dossier_loaded || refused) return;
    if (font_dossier_load(lang_dossier_pak())) { refused = 1; printf("MENU: %s not loaded, the Halo fonts\n", lang_dossier_pak() + 4); lang_table_close(); }   /* the Halo fonts have no Cyrillic: English text */
    else { mw_dossier_loaded = 1; lang_table_open(); }   /* after a level: the table comes back with the pak */
}

#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
static int dg_fight_on;   /* discog_host: the dialogue streams play a fight copy, the menu stream is released (the footer must not say the music is unavailable) */
#define DG_MUSIC_READY() (audio_music_ready() || dg_fight_on)
#else
#define DG_MUSIC_READY() audio_music_ready()
#endif
static void draw_menu(const menu_t *m, int controller, uint64_t now) {
    menu_draw_info_t info = { controller, resident_menu, level_paused, saved_ok, DG_MUSIC_READY(), !m->music_enabled || !m->music_volume, now,
                              halo_version_string(), level_save_message(), campaign_section_name, 0 };
    mw_sink_t sink;
    menu_hud_t hud;
    {   /* the names on the chips and hints follow the device last used, from the next frame: a change redraws the cached frame */
        static int keys_drawn = -1;
        const int keys = controls_dc_keys_in_use();
        if (keys != keys_drawn) { keys_drawn = keys; menu_cache_invalidate(&frame_cache); }
        menu_draw_set_keys(keys);
    }
    if (resident_menu) {
        menu_hud_sink_grad(&sink, &hud, level_menu_rect, level_menu_grad);   /* World remains behind the resident menu. */
        menu_draw_page(&sink, m, &info);
        return;
    }
    dossier_fonts_sync(m);
    lang_menu_mode_open(m->page >= PAGE_OUTPOST && m->page <= PAGE_OP_FIELDOPS ? LANG_MODE_OUTPOST : LANG_MODE_CAMPAIGN);   /* D2b: OUTPOST's text with its pages */
    if (!menu_cache_changed(&frame_cache, m, &info)) { scene_hold_ui(); return; }   /* the frame in memory is what this page looks like */
    /* SH4ZAM (shz_mem.h): frame and backdrop are memalign(32) buffers of 600 KB, a multiple of 32 */
    if (scene_ready()) shz_memset8(frame,0,W * H * sizeof(*frame));
    else shz_memcpy32(frame,backdrop,W * H * sizeof(*frame));
    menu_frame_t surface = { frame, W, H, 0, 0, 0, 0, 0 };
    menu_frame_sink(&sink, &surface);
    if (!font_ready()) { sink.text = bios_text; sink.width = bios_width; }
    if (m->page == PAGE_TITLE) title(0);   /* the BIOS font logo, only when the scene has no logo art */
    info.on_scene = scene_ready();
    menu_draw_page(&sink, m, &info);
    glow_state = surface;
}

static void draw_resident_menu(const menu_t *m,int controller,uint64_t now) {
    resident_menu=1;
    draw_menu(m,controller,now);
    resident_menu=0;
}

/* EXPERIMENTAL 768x480 WIDE live test (menu.h menu_wide_test_step; 2026-10-22): the display goes to DM_768x480 and the test page is drawn there, the
 * 640x480 layout centred 64 pixels in. ACCEPT CHANGES is LEFT then A, CANCEL has the focus; A on CANCEL, B and 10 s without a decision all go back, and only the
 * pad is read, so it works on a blank screen. Both ways end in the 640x480 menu mode with scene_shutdown / title_buffers_shutdown done: the caller makes the title
 * scene again (main(), as after level_gallery). Nothing is saved here. Returns 1 when accepted. */
static int wide_live_test(menu_t *m) {
    scene_shutdown();
    title_buffers_shutdown();
    vram_dma_off();
#if PVR_FX_SUBSET
    hacc_bloom_suspend();   /* the replay leaves the render-done chain first */
    sh4der_pvrx_wait_hook(0);
#endif
    pvr_shutdown();
    vid_set_mode(DM_768x480, PM_RGB565);
    pvr_init_defaults();
#if PVR_FX_SUBSET
    sh4der_pvrx_wait_hook(1);
#endif
    vram_dma_on();
    crt_filter_forget();   /* #155: the PVR's textures went */
#if PVR_FX_SUBSET
    sh4der_fx_forget();   /* #303 */
    hacc_bloom_forget(WIDE_TILES_X, SCREEN_TILES_Y);
    film_grain_forget();
#endif
    printf("WIDE TEST: DM_768x480, %u tiles (24 x 15), %lu KB texture RAM free after init (the menu's PVR defaults; a level's own set-up logs its own)\n", 24u * 15u,
           (unsigned long)(pvr_mem_available() / 1024));
    int result = 0;
    if (title_buffers_init() < 0 || scene_init() < 0) printf("WIDE TEST: the title scene did not load at 768x480\n");
    else {
        scene_set_frame_offset(64.0f);
        menu_wide_test_begin(m, timer_ms_gettime64());
        const float xsq = video_xsq(VIDEO_RES_WIDE, m->video.widescreen < VIDEO_SHAPE_1610 ? VIDEO_SHAPE_1610 : m->video.widescreen);
        for (;;) {
            int have_input = 0;
            unsigned input = controls_dc_menu_input(&have_input);
            uint64_t now = timer_ms_gettime64();
            int r = menu_wide_test_step(m, input, now);
            if (r >= 0) { result = r; break; }
            audio_update(m, MENU_SILENT);   /* the music stream keeps filling */
            draw_menu(m, have_input, now);
            scene_set_glow(glow_state.glow_on, glow_state.glow_x, glow_state.glow_y, glow_state.glow_w, glow_state.glow_h);
            scene_set_wash(menu_page_wash(m));
            crt_filter_set(m->video.crt_filter);   /* #155 */
            scene_render(frame, m->page==PAGE_TITLE ? 0 : m->page==PAGE_MAIN || menu_draw_logo_shown() ? 1 : 2, now, xsq);
        }
        pvr_wait_ready();
    }
    printf("WIDE TEST: %s\n", result ? "ACCEPTED (LEFT, A)" : "cancelled (A on CANCEL, B or the 10 s timeout): 640x480 and the previous value");
    scene_set_frame_offset(0.0f);
    scene_shutdown();
    title_buffers_shutdown();
    vram_dma_off();
#if PVR_FX_SUBSET
    hacc_bloom_suspend();   /* the replay leaves the render-done chain first */
    sh4der_pvrx_wait_hook(0);
#endif
    pvr_shutdown();
    vid_set_mode(DM_640x480, PM_RGB565);
    pvr_init_defaults();
#if PVR_FX_SUBSET
    sh4der_pvrx_wait_hook(1);
#endif
    vram_dma_on();
    crt_filter_forget();   /* #155 */
#if PVR_FX_SUBSET
    sh4der_fx_forget();   /* #303 */
    hacc_bloom_forget(SCREEN_TILES_X, SCREEN_TILES_Y);
    film_grain_forget();
#endif
    return result;
}

#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
/* DISCOGRAPHY (src/discog_player.h; menu level only): applies the player's state to the audio stream and reports the clock back. The page opening probes which tracks are on
 * this disc; leaving the page closes the player, which brings the title music back. A file that will not open drops out of the lists.
 * The fight copies (CD-R discs only, PLAY_MODE gdrom: DCE_DISC_GATE, the switch of the disc pop-up; 2026-12-04: the CD-R discs drop the stream files of HOLD THE DOOR, THE WELD GIVES WAY and No God Amongst Men, about 74 MiB off disc 2): a track
 * whose stream file is missing but whose loop row (campaign_tag) is in FIREFIGHT's index, /cd/ffmusic (discs 1 and 2, tools/stage_discs.py ROOT_DIRS), plays that copy (mono
 * 32 kHz ADPCM) on the dialogue streams, as a FIREFIGHT run does (level.c firefight_music): the menu stream and its buffers are released while it plays (audio_music_release; the
 * menu sounds stay) and audio_init brings the title music back. The copy has no seek: its length is one pass of the loop (the index's entry); LOOP 1 runs the gapless loop and
 * the clock starts again at 0:00 each pass; otherwise the host stops it after one pass and reports the end; PAUSE stops it and PLAY starts it again from 0:00. DEPARTURE, not OpenCE. */
_Static_assert(DISCOG_UNLOCK_H2_CHIEF == MENU_UNLOCK_H2_CHIEF, "the discography's unlock bit is the menu's");
#define DG_FIGHT_DIR "/cd/ffmusic"   /* level.c FF_MUSIC_DIR */
static uint32_t dg_fight_mask, dg_fight_tag, dg_fight_pos;   /* the tracks that play their fight copy; the playing copy's loop tag; the clock */
static uint32_t dg_fight_t0;   /* the wall clock (ms, low 32 bits) of the current pass's start */
static int dg_fight_paused;
/* The title music again on the menu stream (from its beginning, as audio_player_close). */
static void dg_fight_end(void) {
    if (!dg_fight_on) return;
    dialogue_shutdown();
    dg_fight_on = 0;
    audio_shutdown();   /* the menu sounds audio_music_release kept: audio_init loads them again */
    audio_init();
}
/* The copy of loop row `tag` from 0:00, or held at 0:00 when paused. 0 ok, -1 not played (the title music is back). */
static int dg_fight_open(const menu_t *m, uint32_t tag, int paused) {
    if (!dg_fight_on) {
        audio_music_release();
        if (dialogue_init(DG_FIGHT_DIR) != DIALOGUE_OK) { printf("DISCOGRAPHY: %s did not open, error %d\n", DG_FIGHT_DIR, dialogue_last_error()); dialogue_shutdown(); audio_shutdown(); audio_init(); return -1; }
        dg_fight_on = 1;
    }
    dialogue_set_volumes(255, audio_music_menu_volume(m));
    dialogue_music_kill();
    dg_fight_tag = tag;
    dg_fight_pos = 0;
    dg_fight_paused = paused;
    if (!paused && dialogue_music_start(tag, 255) != DIALOGUE_OK) { dg_fight_end(); return -1; }
    dg_fight_t0 = (uint32_t)timer_ms_gettime64();
    return 0;
}
/* The page opening: which tracks this disc has, and where each plays from (discog_source). */
static void dg_probe(menu_t *m) {
    uint8_t index[512];   /* the fight index, on the stack for this frame: 248 B on a disc with the three songs (rows past 512 B would not be found) */
    size_t index_bytes = 0;
    int index_read = 0, copies = 0;
    dg_fight_mask = 0;
    for (int f = 0; f < discog_total(); f++) {
        uint32_t length = 0;
        const int listed = audio_music_ready() && discog_unlocked(f, m->unlocks);
        const int stream_ok = listed && audio_player_probe(discog_track(f)->path, &length) == 0;
        if (listed && !stream_ok && discog_campaign_tag(f) && !index_read) { index_read = 1; index_bytes = dialogue_index_read(DG_FIGHT_DIR, index, sizeof(index)); }   /* no stream file: FIREFIGHT's index, once */
        const int source = listed ? discog_source(stream_ok, length, discog_campaign_tag(f), index, index_bytes, &length) : DISCOG_SRC_NONE;
        m->dg_present[f] = source != DISCOG_SRC_NONE;
        if (source == DISCOG_SRC_FIGHT) { dg_fight_mask |= 1u << f; copies++; }
        m->dg_length_ms[f] = length;
    }
    if (index_read) printf("DISCOGRAPHY: %d tracks play their fight copy (%s, index %u B)\n", copies, DG_FIGHT_DIR, (unsigned)index_bytes);   /* once a page opening */
}
/* A track that will not play drops out of the lists; the next one plays, else the player stops. */
static void dg_drop(menu_t *m, discog_player_t *p) {
    m->dg_present[p->flat] = 0;
    if (discog_next(p, m->dg_present) < 0) discog_stop(p);
}
static void discog_host(menu_t *m) {
    static uint32_t host_serial;
    static int host_open, probed;
    discog_player_t *p = &m->dg_player;
    if (m->page != PAGE_DISCOG) probed = 0;
    else if (!probed) {
        probed = 1;
        discog_player_init(p);
        host_serial = p->serial;
        dg_probe(m);
    }
    if (m->page != PAGE_DISCOG || !p->active) {
        if (dg_fight_on) dg_fight_end();
        else if (host_open) audio_player_close();
        host_open = 0;
        return;
    }
    if (p->serial != host_serial) {
        host_serial = p->serial;
        const discog_track_t *t = discog_track(p->flat);
        const int fight = t && (dg_fight_mask >> p->flat & 1u);
        if (!fight) dg_fight_end();
        if (!t || (fight ? dg_fight_open(m, t->campaign_tag, p->paused) : audio_player_open(t->path, !discog_looping_one(p), p->paused))) { dg_drop(m, p); return; }
        host_open = !fight;
    }
    uint32_t pos, len;
    int ended = 0;
    if (dg_fight_on) {
        const uint32_t now = (uint32_t)timer_ms_gettime64();
        len = m->dg_length_ms[p->flat];
        if (p->paused != dg_fight_paused) {   /* no seek in the copy: PAUSE stops it, PLAY starts it again from 0:00 */
            dg_fight_paused = p->paused;
            dg_fight_pos = 0;
            dg_fight_t0 = now;
            if (dg_fight_paused) dialogue_music_kill();
            else if (dialogue_music_start(dg_fight_tag, 255) != DIALOGUE_OK) { dg_fight_end(); dg_drop(m, p); return; }
        }
        dialogue_poll();
        if (!dg_fight_paused) {
            while (discog_looping_one(p) && len && now - dg_fight_t0 >= len) dg_fight_t0 += len;   /* LOOP 1: the gapless loop's next pass, the clock from 0:00 */
            dg_fight_pos = now - dg_fight_t0;
            if (!discog_looping_one(p) && len && dg_fight_pos >= len) { dialogue_music_kill(); dg_fight_pos = len; ended = 1; }
        }
        pos = dg_fight_pos;
    } else {
        audio_player_set_once(!discog_looping_one(p));
        audio_player_pause(p->paused);
        pos = audio_player_time_ms();
        len = audio_player_length_ms();
        ended = audio_player_ended();
    }
    discog_player_tick(p, m->dg_present, pos, len, ended);
}

#else
/* DISCOGRAPHY (src/discog_player.h; menu level only): applies the player's state to the audio stream and reports the clock back. The page opening probes which tracks are on
 * this disc; leaving the page closes the player, which brings the title music back. A file that will not open drops out of the lists. */
_Static_assert(DISCOG_UNLOCK_H2_CHIEF == MENU_UNLOCK_H2_CHIEF, "the discography's unlock bit is the menu's");
static void discog_host(menu_t *m) {
    static uint32_t host_serial;
    static int host_open, probed;
    discog_player_t *p = &m->dg_player;
    if (m->page != PAGE_DISCOG) {
        probed = 0;
        if (host_open) { audio_player_close(); host_open = 0; }
        return;
    }
    if (!probed) {
        probed = 1;
        discog_player_init(p);
        host_serial = p->serial;
        for (int f = 0; f < discog_total(); f++) {
            uint32_t length = 0;
            m->dg_present[f] = audio_music_ready() && discog_unlocked(f, m->unlocks) && audio_player_probe(discog_track(f)->path, &length) == 0;
            m->dg_length_ms[f] = length;
        }
    }
    if (!p->active) {
        if (host_open) { audio_player_close(); host_open = 0; }
        return;
    }
    if (p->serial != host_serial) {
        host_serial = p->serial;
        const discog_track_t *t = discog_track(p->flat);
        if (!t || audio_player_open(t->path, !discog_looping_one(p), p->paused)) {
            m->dg_present[p->flat] = 0;
            if (discog_next(p, m->dg_present) < 0) discog_stop(p);
            return;
        }
        host_open = 1;
    }
    audio_player_set_once(!discog_looping_one(p));
    audio_player_pause(p->paused);
    discog_player_tick(p, m->dg_present, audio_player_time_ms(), audio_player_length_ms(), audio_player_ended());
}

#endif

/* OUTPOST music (53, outpost_music.h): the track of the page on screen, chosen when the page changes (a short CD read at menu level; the same track is not restarted). om_last -1: ask again (audio_init restarts the title theme). */
static int om_last = -1;
static int om_of_page(const menu_t *m) {
    if (!OUTPOST_RELEASE) return OM_NONE;
    switch (m->page) {
        case PAGE_OUTPOST: return OM_HUB;
        case PAGE_FIREFIGHT: case PAGE_FF_SCORES: case PAGE_OP_STORY: case PAGE_OP_CONTRACTS: return OM_MISSIONS;
        case PAGE_OP_BRIEFING: return OM_CONTRACT;   /* the briefing is read over the title theme (outpost_music.h) */
        case PAGE_OP_ROSTER: case PAGE_OP_IMPORT: return OM_ROSTER;
        case PAGE_OP_BASE: return OM_BASE;
        case PAGE_OP_CODEX: return OM_CODEX;
        case PAGE_OP_TALK: return OM_TALK;
        case PAGE_OP_REWARD: return OM_REWARD;
        case PAGE_OP_ROSTER_NOTE: return OM_ROSTER;   /* #399: the roster prompts keep the ROSTER's theme */
        case PAGE_OP_SQUAD_ASK: return OM_CONTRACT;   /* the ask is read over the briefing's theme */
        case PAGE_OP_FIELDOPS: return OM_HUB;   /* the FIELD OPS report stays on the hub's theme */
        case PAGE_OP_PROFILE: case PAGE_OP_INTERESTS: return OM_PROFILE;
        case PAGE_FF_CODEX: return m->op_codex_hub ? OM_CODEX : OM_MISSIONS;
        case PAGE_OP_ARMOUR_UP: return OM_ARMOUR_UP;
        default: return OM_NONE;
    }
}
/* The player and the team for the next OUTPOST run (03: the body, the swatch; 53: the voices; 69: the base). Every run sets them: the cast is kept across loads. */
MODE_ONLY static void outpost_run_setup(const ops_t *o) {
    const int female = o->gender == OPS_GENDER_FEMALE, vi = level_outpost_mark_vi_available();
    level_set_outpost_player(1, oa_shown_tier(oa_tier_for(o->chain, o->tier), vi), female, o->tag, (int)ob_player_swatch_nearest(opp_colour_argb(o->colour)));
    uint8_t cast[OV_CAST];
    cast[0] = (uint8_t)ov_pick((unsigned)female, ops_tag_seed(o));
    for (unsigned k = 0; k < 3; k++) {
        cast[k + 1] = OV_NONE;
        if (ffa_slot_id[k] < 0) continue;
        const int imp = ot_slot_import((int)k);
        if (imp >= 0) {   /* a friend's imported bot (the Friend ID): the voice of its gender picked by its TAG, never opr_rows[id] (an import id is past the roster) */
            char tag[OPS_TAG_LEN + 1];
            const unsigned tl = oib_tag(&o->import[imp], tag);
            cast[k + 1] = (uint8_t)ov_pick((unsigned)oib_female(&o->import[imp]), ob_crc32(tag, tl, 0));
            continue;
        }
        if (ot_slot_roster((int)k) < 0) continue;
        const opr_row_t *r = &opr_rows[ot_slot_roster((int)k)];
        const int v = ot_voice_of(r);
        cast[k + 1] = (uint8_t)(v >= 0 ? v : (int)ov_pick(opr_is_female(r), ob_crc32(r->callsign, strlen(r->callsign), 0)));
    }
    ov_set_cast(cast);
    level_outpost_base(o->base, o->armoury_pick);
}

/* Custom FIREFIGHT exposes free-play picks only. M3 owns STORY contracts;
 * sharing a physical location never gives a custom run contract identity. */
static void ff_arenas_refresh(menu_t *m) {
    for (int s = 0; s < MENU_FF_SIDES; s++)
        m->ff_arenas[s] = level_firefight_arenas(s) & MENU_FF_FREEPLAY_MASK;
    menu_ff_arena_fit(m);
}

/* STORY (OUTPOST): the contracts whose map is on the disc in the drive (bit n - 1; menu.con_present). A map is there when its map.bin can be stat'ed, as disc_prompt.c asks. */
static uint32_t contracts_present(void) {
    uint32_t mask = 0;
    const char *seen[OPC_CONTRACTS];
    int seen_ok[OPC_CONTRACTS], seen_n = 0;
    for (unsigned n = 1; n <= OPC_CONTRACTS; n++) {
        const char *map = opc_contracts[n - 1u].map;
        int k = 0;
        while (k < seen_n && strcmp(seen[k], map)) k++;
        if (k == seen_n) {   /* one stat a map */
            char path[48];
            struct stat st;
            snprintf(path, sizeof(path), "/cd/%s/map.bin", map);
            seen[seen_n] = map; seen_ok[seen_n] = stat(path, &st) == 0; seen_n++;
        }
        if (seen_ok[k]) mask |= 1u << (n - 1u);
    }
    return mask;
}
/* START on a contract whose map is not on this disc: the INSERT DISC prompt (disc_prompt.c, as the campaign path), then the mask is read again. 0: B, nothing starts. */
MODE_ONLY static int contract_disc_ready(menu_t *m) {
    const unsigned n = (unsigned)m->launch_contract;
    const opc_contract_t *c = opc_get(n);
    if (!c || (m->con_present >> (n - 1u) & 1u)) return 1;
    for (unsigned i = 0; i < MAP_COUNT; i++) {
        const map_info_t *mi = map_info(i);
        if (mi && !strcmp(mi->id, c->map)) {
            const int ok = disc_prompt_ensure(i);
            m->con_present = contracts_present();
            return ok;
        }
    }
    return 1;   /* an unknown map: level_firefight_contract refuses it with its own message */
}
/* F-FF-DISC-PROMPT: START on a FIGHT this disc cannot host (the card's "On disc n: START asks for it."): the INSERT DISC prompt for the side's host map, as a contract,
 * then the sides and arenas are read again. 0: B, or the disc in the drive still cannot host it; nothing starts. OpenCE has no discs: ADAPT. */
MODE_ONLY static int ff_disc_ready(menu_t *m) {
    if (menu_ff_side_ok(m, m->ff_side)) return 1;
    const int map = level_firefight_side_map(m->ff_side);
    const int ok = map >= 0 && disc_prompt_ensure((unsigned)map);
    m->ff_sides = level_firefight_sides();
    ff_arenas_refresh(m);
    return ok && menu_ff_side_ok(m, m->ff_side);
}
#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
/* DISC GATE (GD-ROM images only: Makefile DISC_GATE from PLAY_MODE gdrom; emulator, GDemu and build images compile none of it). Her design 2026-12-04: a start that needs
 * the other disc shows one pop-up over the menu ("The selected content is on Disc N. Please insert it now.", menu_disc_popup), the menu keeps drawing, nothing goes on
 * until the file reads (disc_gate_run: lid, iso_reset, stat), B leaves. It runs BEFORE the menu is shut down for the start; the start's own INSERT DISC check then
 * finds the disc at once. The swap's iso_reset breaks the title music stream (music.dat): started again after. OpenCE has no discs: ADAPT. */
static int gate_shown;   /* the pop-up was shown: the swap may have run iso_reset under the open music.dat */
static void gate_show(void *u, unsigned disc) { gate_shown = 1; menu_disc_popup((menu_t *)u, disc); }
__attribute__((cold)) static int gate_frame(void *u) {   /* cold: a rare wait, built for size (draw_menu is called, not copied in) */
    menu_t *m = u;
    int have = 0;
    /* B only: A does not close it. Once closed the menu waits, with no page change. */
    const unsigned pad = controls_dc_menu_input(&have) & INPUT_BACK;
    const unsigned input = m->load_error[0] ? pad : 0u;
    const uint64_t now = timer_ms_gettime64();
    const menu_sound_t sound = menu_update(m, input, now);
    if (!disc_look_busy())   /* a running look holds the drive: the music read would wait */
        audio_update(m, sound);
    const int closed = !m->load_error[0];   /* B closed the pop-up */
    draw_menu(m, have, now);
    scene_render(frame, m->page == PAGE_TITLE ? 0 : m->page == PAGE_MAIN || menu_draw_logo_shown() ? 1 : 2, now, video_xsq(VIDEO_RES_DEFAULT, m->video.widescreen));
    return closed;
}
__attribute__((cold)) static int disc_gate_menu(menu_t *m, const char *path, unsigned disc, unsigned map) {
    const disc_gate_ui_t ui = { m, gate_show, gate_frame };
    gate_shown = 0;
    const int ok = disc_gate_run(path, disc, map, &ui);
    m->load_error[0] = 0;
    m->previous = ~0u;   /* the B that closed it is not a press on the page */
    if (gate_shown) { audio_shutdown(); audio_init(); om_last = -1; }   /* Parity: iso_reset breaks the open music.dat but leaves audio.c `ready` 1: restart it whenever the pop-up showed */
    return ok;
}
/* A network JOIN (menu.c mp_browser_join): every match map is on disc 3 with MP.BIN (tools/stage_discs.py, mp-disc), so that file says the disc is in. */
static int disc_gate_join(menu_t *m) { return disc_gate_menu(m, "/cd/MP.BIN", 3u, 0u); }
/* The start `action` (menu.launch_level) that needs a disc: 1 the level select, 9 a FIREFIGHT fight, 13 an OUTPOST contract, 17 an offline match, 19 the hop. 0: B. */
__attribute__((cold)) static int disc_gate_launch(menu_t *m, int action) {
    switch (action) {
    case 1: return disc_gate_menu(m, NULL, 0u, (unsigned)m->level);
    case 9: {
        if (menu_ff_side_ok(m, m->ff_side)) return 1;
        const int map = level_firefight_side_map(m->ff_side);
        return map < 0 || disc_gate_menu(m, NULL, 0u, (unsigned)map);
    }
    case 13: {
        const unsigned n = (unsigned)m->launch_contract;
        const opc_contract_t *c = opc_get(n);
        if (!c || (m->con_present >> (n - 1u) & 1u)) return 1;
        for (unsigned i = 0; i < MAP_COUNT; i++) { const map_info_t *mi = map_info(i); if (mi && !strcmp(mi->id, c->map)) return disc_gate_menu(m, NULL, 0u, i); }
        return 1;
    }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    case 17: return disc_gate_menu(m, NULL, 0u, MAP_MP_FIRST + (unsigned)m->mp_map);
#endif
    case 15: return disc_gate_menu(m, NULL, 0u, theatre_scenes[menu_theatre_pick].map);   /* DEBUG > TOOLS > PLAY SCENE */
    case 16: {   /* RECORDINGS: the roll (no map) needs no disc */
        const recording_t *row = &recordings[menu_recording_id(m, m->rec_row)];
        return row->map == RECORDING_NO_MAP || disc_gate_menu(m, NULL, 0u, row->map);
    }
    case 19: { const char *path; unsigned disc; return !exec_hop_gate(&path, &disc) || disc_gate_menu(m, path, disc, 0u); }
    }
    return 1;
}
#endif
/* outpost_story.bin (54 KB) is resident only while STORY, CONTRACTS or the BRIEFING is on screen: the briefing lines are read from it. story_release before any level starts.
 * #344: in another language its translation (lang_story_load, the same image and size) stands in, English when the disc has none. */
static void *story_data;
static ost_img_t story_img;
static int story_tried;
static void story_release(menu_t *m) {
    m->story = NULL;
    free(story_data);
    story_data = NULL;
    story_tried = 0;
}
static void story_sync(menu_t *m) {
    const int want = OUTPOST_RELEASE && (m->page == PAGE_OP_STORY || m->page == PAGE_OP_CONTRACTS || m->page == PAGE_OP_BRIEFING);
    if (!want) { if (story_data || story_tried) story_release(m); return; }
    if (story_tried) return;
    size_t n = 0;
    story_tried = 1;
    m->con_present = contracts_present();   /* the disc may have been swapped since the last visit */
    story_data = lang_story_load(&n);   /* #344 */
    if (!story_data || !ost_open(&story_img, story_data, n)) { free(story_data); story_data = outpost_file_load(OST_FILE, &n); }
    if (story_data && ost_open(&story_img, story_data, n)) m->story = &story_img;
    else { free(story_data); story_data = NULL; }   /* not on this disc: the briefing shows the chain table's lines only */
}

static int dev_image_at_boot;   /* menu_dev_image as the image's probe left it (level_dev_image_probe): only a LATER change is the title code's */
#if STACK_PEAK_ROW
/* STACK PEAK (src/stack_peak.h): paint the main thread's stack below this call's own frame; a separate noinline function, so the address taken is under every live local of main() */
static __attribute__((noinline)) void stack_peak_start(void) {
    const kthread_t *t = thd_get_current();
    volatile uint32_t here = 0;
    if (!t || !t->stack || !t->stack_size) return;
    const irq_mask_t irq = irq_disable();   /* an interrupt frame deeper than the margin must not land in the region while it is painted (Parity 11-12); main() is early, nothing is running yet */
    stack_peak_paint(t->stack, t->stack_size, (uintptr_t)&here);
    irq_restore(irq);
}
#endif
int main(int argc, char **argv) {
    (void)argc; (void)argv;
    serial_out_set(SERIAL_BOOT);   /* F-SERIAL-OFF: a tester image boots at ERRORS (SERIAL_BOOT 1), PARITYTEST / dev OFF (0), a Flycast run FULL (2); only KOS's own banner went before this */
    crash_screen_init();   /* #439: a CPU exception or an 8 s hang (no page flip) draws its registers and the last crumb on screen (crash_screen.h) */
#if STACK_PEAK_ROW
    stack_peak_start();   /* PARITYTEST image only; the row is printed with HEAP after load (level.c) */
#endif
    pvr_init_defaults();
#if PVR_FX_SUBSET
    sh4der_pvrx_wait_hook(1);
#endif
    vram_dma_on();   /* after pvr_init: the copy table and the texture pool bounds */
    sfx_aica_reclaim();   /* R2: +60 KB AICA (KOS reserve 0x21004-0x2FFFF): before ANY sound loads, so the pool is whole; prints "AICA pool N KB" */
    menu_t menu;
    {   /* a dev image (6f's build writes /cd/devmode.bin 'DEVM'; promote_image.py patches the release copy to 'RELS'): the DEBUG tab and '-dev' in the version */
        menu_dev_image = level_dev_image_probe();
        dev_image_at_boot = menu_dev_image;   /* #23: a dev image is a dev image from the start; DEBUG MODE turned on later by the title code is a cheat */
        halo_version_set_dev(menu_dev_image);
    }
    menu_init(&menu);
    level_set_pause_menu(&menu,draw_resident_menu);
    settings_load(&menu);   /* saved VMU settings, if any; the intro already honours the widescreen option */
    lang_probe();   /* H3: the languages this disc carries (table + menu font) */
    lang_set(menu.language);   /* F-LANG-TABLE: the saved language; one the disc lacks reads English */
    menu.save_present = level_save_peek((unsigned *)&menu.save_map, (unsigned *)&menu.save_difficulty, &menu.save_won);
    menu.ff_saved = firefight_vmu_load(&menu.ff_table) == 0;   /* HIGH SCORES: the best sixteen, if the card has them; the FRAME RATE choice (flags) with them */
    profile_boot();   /* #23 / #33: HALOPROF / HALOPRF2, the achievements and skulls of this card (profile_save.h); no card or no file keeps the defaults */
    const int outpost_read = outpost_load() == 0;   /* HALOPOST (OUTPOST, src/outpost_save.h): the roster, base and progress, or a new file; no card keeps the session in RAM */
    if (outpost_read) outpost_train_scan(&menu.train_report);   /* FIELD OPS (VMU): the auto-check of the VMU cards' FIELDCHR training (outpost_train.h); only on a save that was read, so a default profile is never merged or written over an unreadable file */
    menu.train_new = menu.train_report.merged > 0;   /* the FIELD OPS report opens on the next OUTPOST visit */
    if (menu.train_report.merged) outpost_store();   /* a merge is written now, at the quiet start (a card with no room keeps the RAM copy) */
    menu.op = outpost;   /* the menu edits its own copy; it is written back below */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    /* First run: one random colour row and, with no saved name, one random name from the pool.
     * Both are written to the VMU, so they are never rolled again. */
    if (!(menu.mp_armour & MENU_MP_ARMOUR_BITS)) {
        const uint32_t roll = (uint32_t)time(NULL) ^ (uint32_t)timer_us_gettime64();
        const unsigned keep = menu.mp_armour & ~MENU_MP_ARMOUR_BITS;
        menu.mp_armour = (uint8_t)(keep | (1u + roll % MENU_MP_ARMOURS));
        if (!menu.mp_name[0])
            mp_name_pick(menu.mp_name, roll / MENU_MP_ARMOURS);
        menu.dirty = 1;
    }
#endif
    /* the FRAME RATE choice the card holds: a changed choice is written with the table */
    MODE_ONLY uint8_t ff_flags_card = menu.ff_table.flags;
#if !MAIN_MP_ONLY   /* FIREFIGHT and OUTPOST menu refreshes */
    menu.ff_sides = level_firefight_sides();   /* FIREFIGHT's FIGHT row: the sides this disc can host (the host map must be on it) */
    ff_arenas_refresh(&menu);   /* ... and its ARENA row: the flat two and the host's real-level arenas, the missions that are open */
    menu.con_present = contracts_present();
#endif
    menu.single_image = (uint8_t)disc_single_image();   /* SINGLE-IMAGE RULE (disc_prompt.c): all maps here -> no prompt, no disc numbers; prints the "Disc swap:" row once */
    if (gdrom_mounted())
        menu.single_image = 1;   /* one GD-ROM holds the whole campaign: no disc numbers */
    saved_ok = maple_enum_type(0, MAPLE_FUNC_MEMCARD) != NULL;
    bfont_set_encoding(BFONT_CODE_ISO8859_1);
    font_load("/cd/fonts.pak");   /* optional: without it the BIOS font is used */
    difficulty_icons_load();      /* optional: without it the difficulty badge is squares */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    map_marks_load();             /* optional: without it the match maps' names have no mark */
#endif
#if HALO_GALLERY_ONLY   /* the gallery test image (make gallery, docs/BUILD.md): no title, no menu; DREAMCAST MAGIC from boot, entered again whenever it is left (B on the model list) */
    audio_init();   /* the title music, as the menu's DREAMCAST MAGIC row keeps it playing */
    menu.controls.scheme = SCHEME_DUAL_STICK;   /* her gallery image's default control scheme (she is its only user; it has no menu to change it): the game's default (menu.c) is unchanged */
    menu.controls.invert_y = 1;   /* and INVERT Y on: the viewer's camera reads it for the right stick's up / down (level_gallery); the game's default (menu.c, off) is unchanged */
    level_gallery_dev = 1;   /* the tuning tabs and readouts exist only in this image */
    for (;;) level_gallery(&menu.controls, &menu.video, &menu.unlocks);
#endif
    if (title_buffers_init()<0) { printf("Title image buffers unavailable\n"); return 1; }
    if (scene_init()<0) { title_buffers_shutdown(); return 1; }
    audio_init();
#ifdef MP_VEH_PROOF   /* proof image only: straight into an offline Blood Gulch match, no input */
    scene_shutdown();
    title_buffers_shutdown();
    { unsigned bg=0; while(map_mp(MAP_MP_FIRST+bg) && strcmp(map_mp(MAP_MP_FIRST+bg)->info.id,"bloodgulch")) bg++; level_multiplayer(&menu.controls,&menu.video,bg,0,0,1,MP_SKILL_NORMAL,15,0,-1); }
    printf("VEHPROOF left: %s\n",level_campaign_error());
    return 0;
#endif
#ifdef HALO_AUTOSTART_LEVEL   /* test builds: make EXTRA_CFLAGS=-DHALO_AUTOSTART_LEVEL=\"a10a\" boots straight into the viewer */
    scene_shutdown();
    title_buffers_shutdown();
    level_view(HALO_AUTOSTART_LEVEL, &menu.controls, &menu.video, 0);
    if (title_buffers_init() < 0 || scene_init() < 0) {
        title_buffers_shutdown();
        printf("Title UI texture unavailable after viewer\n");
        return 1;
    }
#endif
    {   /* F15.exec: started by the other binary's hop: the page of the chosen row (A on it), no PRESS START (exec_hop.h) */
        const int hop_row = menu_main_row_of(hop_rec_take((volatile uint32_t *)HOP_REC_ADDR));   /* -1: none, a cold boot */
        if (hop_row >= 0) { menu.page = PAGE_MAIN; menu.main_row = hop_row; menu_update(&menu, INPUT_ACCEPT, 0); }
    }
#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
    menu_disc_gate = disc_gate_join;   /* the browser's JOIN asks through it (menu.c mp_browser_join) */
#endif
    for (;;) {
        MTP_BEGIN(menu.page);
        int have_input = 0;
        unsigned input = controls_dc_menu_input(&have_input);
        controls_dc_service_capture(&menu, &input);
        if (!prf_leave_ok(&profile)) input = 0;   /* a profile write is armed: no page change or button until it ran (the write is the frame after the SAVING corner, below) */
        MTP_OUTER(MTP_CONTROLS);
        uint64_t now = timer_ms_gettime64();
        menu_sound_t event = menu_update(&menu, input, now);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        {   /* the keyboard types into the Customise name; the queue is emptied every frame */
            char typed[8];
            const int n_typed = controls_dc_typed(typed, (int)sizeof(typed));
            for (int i = 0; i < n_typed; i++)
                menu_type(&menu, typed[i]);
        }
#endif
        { static uint64_t vmu_logo_ms; if (now >= vmu_logo_ms) { vmu_logo_ms = now + 500; vmu_logo_all(); } }   /* F-VMU-LOADOUT: the Halo logo on every VMU at the title and menus (a VMU plugged in later gets it too); a write only where it is not up */
        if (menu_dev_image) halo_version_set_dev(1);   /* the title's unlock code (menu.c) turned it on: "Debug Mode" beside the build */
        if (menu_dev_image && !dev_image_at_boot) prf_cheat(&profile);   /* #23: the title code unlocked the DEBUG tab on a release image: nothing is earned or found this session */
        MTP_OUTER(MTP_LOGIC);
        audio_update(&menu, event);
        MTP_OUTER(MTP_AUDIO);
        story_sync(&menu);
        /* the contract's picture under the BRIEFING page (Cnn of story_art.pak), freed on any
           other page; none in the release multiplayer program */
        if (osa_menu_want) {
            const int briefing = OUTPOST_RELEASE && menu.page == PAGE_OP_BRIEFING;
            unsigned contract = 0u;
            if (briefing)
                contract = (unsigned)menu.brief_n;
            osa_menu_want(contract);
        }
        { const int om = om_of_page(&menu); if (om != om_last) { om_last = om; audio_music_select(outpost_music_track(om)); } }   /* OUTPOST: the page's song (53) */
        discog_host(&menu);
        /* Writing the VMU stalls for a moment: wait until the player leaves the editing pages (or starts the level). */
        if (menu.dirty && (menu.page == PAGE_TITLE || menu.page == PAGE_MAIN || menu.page == PAGE_CAMPAIGN)) {
            saved_ok = settings_save(&menu) == 0;
            menu.dirty = 0;
        }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        const int mp_editing = menu.page == PAGE_MP_CUSTOM;   /* UI-09: CUSTOMISE edits the OUTPOST callsign and gender too */
#else
        const int mp_editing = 0;
#endif
        if (menu.op_dirty && !mp_editing && menu.page != PAGE_OP_PROFILE && menu.page != PAGE_OP_INTERESTS && menu.page != PAGE_OP_ROSTER && menu.page != PAGE_OP_IMPORT && menu.page != PAGE_OP_BASE && menu.page != PAGE_OP_CODEX && menu.page != PAGE_OP_TALK && menu.page != PAGE_OP_BRIEFING) {   /* OUTPOST: your Spartan changed; written once the player has left the editing pages (a VMU write stalls) */
            outpost = menu.op;
            profile_outpost_award(oach_mask(&outpost), 1);   /* #51: a base level, a recruit, a trust word the menu changed: the OUTPOST rows, OUTPOST-only */
            outpost_store();
            menu.op_dirty = 0;
        }
        if (menu.wide_test) {   /* RESOLUTION stepped to 768x480 WIDE: the live test, then the title scene again whatever it chose */
            MTP_DISCARD();
            pvr_wait_ready();
            const int accepted = wide_live_test(&menu);
            menu_wide_result(&menu, accepted);
            menu.page = PAGE_VIDEO;
            if (title_buffers_init() < 0 || scene_init() < 0) {
                title_buffers_shutdown();
                printf("Title UI texture unavailable after the 768x480 test\n");
                return 1;
            }
            if (!audio_music_ready()) { audio_shutdown(); audio_init(); om_last = -1; }
            continue;
        }
        MTP_OUTER(MTP_LOGIC);
        draw_menu(&menu, have_input, now);
        scene_set_glow(glow_state.glow_on, glow_state.glow_x, glow_state.glow_y, glow_state.glow_w, glow_state.glow_h);
        scene_set_wash(menu_page_wash(&menu));
        MTP_OUTER(MTP_UI);
        crt_filter_set(menu.video.crt_filter);   /* #155: a change on the DISPLAY page shows at once */
        scene_render(frame,menu.page==PAGE_TITLE ? 0 : menu.page==PAGE_MAIN || menu_draw_logo_shown() ? 1 : 2,now,video_xsq(VIDEO_RES_DEFAULT,menu.video.widescreen));   /* the menus always run at 640x480 */
        profile_frame();   /* an armed profile write, the frame after its SAVING corner was submitted (menu_draw_saving) */
        profile_flush();   /* a write whose corner no page drew (it can only be armed by a page change) never holds the menu: it runs now */
        MTP_OUTER(MTP_SCENE);
        MTP_REPORT(menu.page, menu.launch_level);
#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
        if (menu.launch_level && !disc_gate_launch(&menu, menu.launch_level)) { menu.launch_level = 0; continue; }   /* DISC GATE: B on the pop-up, the page as it was */
#endif
        if (menu.launch_level) {
            int action=menu.launch_level;menu.launch_level=0;
            pvr_wait_ready();
            vram_load_begin();   /* a level or scene starts: before its first disc read */
            /* the viewer, and the OUTPOST opening preview (below, campaign program only),
               play on the title music's stream */
            const int god = menu.video.debug_bits & MENU_DBG_GOD;
            const int outpost_preview = !MAIN_MP_ONLY && action==7 && menu.debug_info && god;
            const int keep_audio = action==6 || action==11 || action==12 || outpost_preview;
            story_release(&menu);   /* the briefing's file is not kept through a run */
            scene_shutdown();
            if(!keep_audio) audio_shutdown();   /* DREAMCAST MAGIC keeps the title music looping through its loads (level_gallery feeds it) */
            title_buffers_shutdown();
            dossier_fonts_free();   /* F-DOSSIER-SAIRA: gameplay resident 0 */
            release_menu_buffers();   /* F1-F4: the hard release as the menu goes (the viewer's stream keeps its fill buffer); its HEAP row is the free RAM the level starts from. Every level entry calls it again, idempotent */
            level_set_debug_info(menu.debug_info);
            if(action==6) {   /* DREAMCAST MAGIC (src/gallery.h): its own mode, back to the main menu; no save, no setting changes */
                const int unlocks_before=menu.unlocks;
                level_gallery(&menu.controls,&menu.video,&menu.unlocks);
                if(menu.unlocks!=unlocks_before) menu.dirty=1;   /* found the Halo 2 Chief: saved to HALOCFG on the main menu, as any setting */
                menu.page=PAGE_EXTRAS;
#if !MAIN_MP_ONLY
            } else if(action==9 && !ff_disc_ready(&menu)) {   /* F-FF-DISC-PROMPT: B on INSERT DISC: back to the FIREFIGHT page */
                menu.page=PAGE_FIREFIGHT;
            } else if(action==9) {   /* FIREFIGHT (src/firefight.h, DEPARTURE not OpenCE): the arena, back to the main menu; no campaign save, no setting changes (FRAME RATE 60's video set is in memory only, level_firefight) */
                const unsigned tier_before = oa_tier_for(menu.op.chain, menu.op.tier);   /* the armour tier the run starts from (ARMOUR UP; the story chain decides it) */
                const int sim_before = menu.op.bot[OPS_ROSTER_REWARD].state != OPS_BOT_LOCKED;   /* the reward was there already */
                {   /* the record: the table the run may enter, written to HALOFIRE when it changed */
                ffr_table_t before=menu.ff_table;
                outpost = menu.op;   /* the run reads and may change the save */
                if (OUTPOST_RELEASE && outpost_talk_new_run) outpost_talk_new_run();   /* the trust the TALK page can earn counts from this run on */
                if (OUTPOST_RELEASE) { ot_apply(&outpost); outpost_run_setup(&outpost); }   /* the team that flies (the seats of the ROSTER page), its voices, the player's body, the base */
                level_firefight(&menu.controls,&menu.video,menu.music_enabled?menu.music_volume*255/10:0,menu.ff_side,menu.ff_arena,&menu.ff_table);
                menu.op = outpost;
                if (OUTPOST_RELEASE) menu.op_dirty = 1;   /* custom-run SUPPLY / EARNED / trust still persist without a contract */
                ot_clear();
                ff_arenas_refresh(&menu);   /* the ARENA row as the host offers it */
                if(level_campaign_error()[0]) menu_show_load_error(&menu,level_campaign_error());   /* FIREFIGHT could not start (no tag index, no unit, no map.bin): the same pop-up */
                if(memcmp(&before,&menu.ff_table,sizeof(before)) || menu.ff_table.flags!=ff_flags_card) { menu.ff_saved=firefight_vmu_save(&menu.ff_table)==0; ff_flags_card=menu.ff_table.flags; }
                }
                menu.page=PAGE_FIREFIGHT;   /* after the CARNAGE REPORT (or a pause menu QUIT): the FIREFIGHT page, as the lead asked */
                {   /* OUTPOST: the story chain raised the tier -> the ARMOUR UP page first (the shown tier falls back to MARK V when the alternate body is not on the disc) */
                    menu.op.tier=(uint8_t)oa_tier_for(menu.op.chain,menu.op.tier);
                    const int up=OUTPOST_RELEASE ? oa_armour_up(tier_before,menu.op.tier,level_outpost_mark_vi_available()) : -1;
                    if(up>=0) { menu.au_old=(int)oa_shown_tier(tier_before,level_outpost_mark_vi_available()); menu.au_new=up; menu.page=PAGE_OP_ARMOUR_UP; }
                }
                if(OUTPOST_RELEASE && !sim_before && menu.op.bot[OPS_ROSTER_REWARD].state!=OPS_BOT_LOCKED) {   /* TERMINUS cleared the first time: the simulator comes online (O11) */
                    menu.reward_next=menu.page==PAGE_OP_ARMOUR_UP ? (int)PAGE_OP_ARMOUR_UP : (int)PAGE_FIREFIGHT;
                    menu.page=PAGE_OP_REWARD;
                }
            } else if(action==13 && !contract_disc_ready(&menu)) {   /* B on INSERT DISC: back to the briefing */
                menu.page=PAGE_OP_BRIEFING;
            } else if(action==13) {   /* OUTPOST CONTRACT (outpost_chain.h, docs/archive/outpost/OUTPOST_CHAIN_API.md): a chain contract on its own level, its clear written to the chain; back to the contract list */
                const unsigned tier_before = oa_tier_for(menu.op.chain, menu.op.tier);   /* the contract clear that crosses C05 / C15 raises it (ARMOUR UP) */
                const int sim_before = menu.op.bot[OPS_ROSTER_REWARD].state != OPS_BOT_LOCKED;
                const int cleared_before = menu.launch_contract>=1 && menu.launch_contract<=OPC_CONTRACTS && ops_chain_done(&menu.op,(unsigned)menu.launch_contract);
                ffr_table_t before=menu.ff_table;
                outpost = menu.op;   /* the run reads and may change the save */
                if (OUTPOST_RELEASE && outpost_talk_new_run) outpost_talk_new_run();
                if (OUTPOST_RELEASE) { ot_apply(&outpost); outpost_run_setup(&outpost); }
                level_firefight_contract(&menu.controls,&menu.video,menu.music_enabled?menu.music_volume*255/10:0,(unsigned)menu.launch_contract,ops_mission_difficulty(&outpost),&menu.ff_table);
                menu.op = outpost;
                if (OUTPOST_RELEASE) menu.op_dirty = 1;
                ot_clear();
                if(level_campaign_error()[0]) menu_show_load_error(&menu,level_campaign_error());   /* locked, not on this disc, no piece, no unit of the side */
                if(memcmp(&before,&menu.ff_table,sizeof(before)) || menu.ff_table.flags!=ff_flags_card) { menu.ff_saved=firefight_vmu_save(&menu.ff_table)==0; ff_flags_card=menu.ff_table.flags; }
                menu.page=PAGE_OP_CONTRACTS;   /* after the CARNAGE REPORT: the contract list, on the contract just played */
                menu.con_row=menu.launch_contract>=1 && menu.launch_contract<=OPC_CONTRACTS ? menu.launch_contract-1 : 0;
                {
                    menu.op.tier=(uint8_t)oa_tier_for(menu.op.chain,menu.op.tier);
                    const int up=OUTPOST_RELEASE ? oa_armour_up(tier_before,menu.op.tier,level_outpost_mark_vi_available()) : -1;
                    if(up>=0) { menu.au_old=(int)oa_shown_tier(tier_before,level_outpost_mark_vi_available()); menu.au_new=up; menu.au_next=(int)PAGE_OP_CONTRACTS; menu.page=PAGE_OP_ARMOUR_UP; }
                }
                if(OUTPOST_RELEASE && !sim_before && menu.op.bot[OPS_ROSTER_REWARD].state!=OPS_BOT_LOCKED) {   /* contract 27: CHIEF (SIM) comes online */
                    menu.reward_next=menu.page==PAGE_OP_ARMOUR_UP ? (int)PAGE_OP_ARMOUR_UP : (int)PAGE_OP_CONTRACTS;
                    menu.page=PAGE_OP_REWARD;
                }
                if(OUTPOST_RELEASE && !cleared_before && menu.launch_contract==1 && ops_chain_done(&menu.op,1u)) {   /* #399: Contract 1 cleared the first time: the roster can add team members now, said once before the pages that follow */
                    menu.note_next=(int)menu.page;menu.squad_row=SQUAD_ROW_ADD;
                    menu.page=PAGE_OP_ROSTER_NOTE;
                }
                {   /* the first clear's story report plays next (launch 11, once the title is back), then the pages just chosen */
                    const unsigned report=OUTPOST_RELEASE ? od_autoplay(&menu.op,(unsigned)menu.launch_contract,cleared_before) : 0u;
                    if(report) { menu.story_doc=(int)report; menu.story_back=(int)menu.page; menu.launch_level=11; }
                }
            } else if(action==11) {   /* OUTPOST STORY (outpost_story.h, outpost_reader.h): a document of 83's story file in the reader, on the title music's stream; read to the end the first time pays SUPPLY and EARNED */
                size_t story_n=0;
                void *story_data=outpost_file_load(OST_FILE,&story_n);
                static ost_img_t story_img;
                static ost_doc_t story_doc;
                size_t tr_n=0;
                void *tr_data=lang_story_load(&tr_n);   /* #344: the document translated beside it; the reader takes it only when the HUD atlas draws its letters */
                ost_img_t tr_img;
                ost_doc_t *tr_doc=tr_data ? malloc(sizeof(*tr_doc)) : NULL;   /* ~1.9 KB, only while the reader runs */
                level_outpost_reader_tr(tr_doc && ost_open(&tr_img,tr_data,tr_n) && ost_load_doc(&tr_img,(unsigned)menu.story_doc,tr_doc) ? &tr_doc->doc : NULL);
                if(tr_data) printf("OUTPOST STORY RAM: document %d, English %lu B, translated %lu B + %lu B, %lu KB free\n",menu.story_doc,(unsigned long)story_n,(unsigned long)tr_n,(unsigned long)sizeof(*tr_doc),(unsigned long)(lang_free_ram()/1024));   /* #344: the reader's peak (both files), once a reader */
                if(story_data && ost_open(&story_img,story_data,story_n) && ost_load_doc(&story_img,(unsigned)menu.story_doc,&story_doc)) {
                    osa_select_doc((unsigned)menu.story_doc);   /* the reader's picture(s): OPEN-n, Cnn or END-n (outpost_story_art.h) */
                    const int finished=level_outpost_reader_doc(&menu.video,&story_doc.doc,oc_label(menu.op.tag),menu.op.gender==OPS_GENDER_FEMALE,menu.music_enabled?menu.music_volume*255/10:0);
                    om_last=-1;   /* the reader gave the stream back at the title theme: the page asks for its song again */
                    if(od_finish_read(&menu.op,(unsigned)menu.story_doc,finished)) menu.op_dirty=1;   /* closed early: still NEW (Lead 11-02, reverses tester report b8) */
                } else printf("OUTPOST STORY: document %d is not on this disc\n",menu.story_doc);
                level_outpost_reader_tr(NULL);
                free(tr_doc);
                free(tr_data);
                free(story_data);
                if(menu.story_back) { menu.page=(menu_page_t)menu.story_back; menu.story_back=0; }   /* the auto-play: on to the contract list, ARMOUR UP or the reward */
                else if(menu.page!=PAGE_OP_ARMOUR_UP) menu.page=PAGE_OP_CODEX;   /* back to the CODEX's ARCHIVE section */
            } else if(action==12) {   /* OUTPOST opening: after PROFILE was made, once (the tag and gender are hers) */
                const int opening_done=level_outpost_intro(&menu.video,menu.music_enabled?menu.music_volume*255/10:0,oc_label(menu.op.tag),menu.op.gender==OPS_GENDER_FEMALE);
                om_last=-1;   /* same: the stream is back at the title theme */
                menu.op.flags|=OPS_F_INTRO_SEEN;
                od_finish_read(&menu.op,0,opening_done);   /* watched to the end; skipped, it stays NEW in the CODEX */
                menu.op_dirty=1;
                menu.page=PAGE_OUTPOST;
            } else if(action==10) {   /* OUTPOST SHOOTING RANGE (69, outpost_base.h): a practice run on the flat arena, solo, no waves, no score; back to the BASE page */
                outpost = menu.op;
                ot_clear();
                ffa_team_cap_set(0);   /* alone */
                outpost_run_setup(&outpost);
                level_outpost_range(&menu.controls,&menu.video,menu.music_enabled?menu.music_volume*255/10:0,menu.ff_side,&menu.ff_table);
                if(level_campaign_error()[0]) menu_show_load_error(&menu,level_campaign_error());   /* the range is a level_firefight run: the same pop-up when it could not start */
                ot_clear();
                menu.page=PAGE_OP_BASE;
#endif
            } else if(action==15) {   /* DEBUG > TOOLS > PLAY SCENE (F-THEATRE): one baked scene, no game left in memory, no save; back to the row */
                const theatre_scene_t *scene=&theatre_scenes[menu_theatre_pick];
                level_set_alt_chief(menu.unlocks);
                if(disc_prompt_ensure(scene->map)) {
                    level_set_map(scene->map);
                    level_theatre(scene->scene,(unsigned)menu.difficulty,&menu.controls,&menu.video,menu.music_enabled?menu.music_volume*255/10:0);
                    if(level_campaign_error()[0]) menu_show_load_error(&menu,level_campaign_error());
                }
                menu.page=PAGE_DEBUG;
            } else if(action==16) {   /* RECORDINGS (F-THEATRE, slice 2): a scene seen, or the roll; no game in memory (the row is hidden over one), no save; back to the list */
                const recording_t *row=&recordings[menu_recording_id(&menu,menu.rec_row)];
                const int music=menu.music_enabled?menu.music_volume*255/10:0;
                if(row->map==RECORDING_NO_MAP) level_credits(&menu.video,music);
                else {
                    level_set_alt_chief(menu.unlocks);
                    if(disc_prompt_ensure(row->map)) {
                        level_set_map(row->map);
                        level_theatre(row->scene,(unsigned)menu.difficulty,&menu.controls,&menu.video,music);
                        if(level_campaign_error()[0]) menu_show_load_error(&menu,level_campaign_error());
                    }
                }
                menu.page=PAGE_RECORDINGS;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
            } else if(action==17) {   /* MULTIPLAYER (F15, level_mp.h; DEPARTURE: offline, bots): INSERT DISC 3 when the match map is not on this disc, then the match; back to its page */
                if(disc_prompt_ensure(MAP_MP_FIRST+(unsigned)menu.mp_map)) {
                    level_set_alt_chief(0);   /* #h2-arms: no Halo 2 Chief body in a match, even if an earlier launch in this program left the flag set */
                    level_set_alt_arms(menu.unlocks);   /* SETTINGS > MASTER CHIEF: the arms only in a match (level.c arms_rule); after the line above, which clears them too */
                    level_multiplayer(&menu.controls,&menu.video,(unsigned)menu.mp_map,menu.mp_type,menu.mp_team,(unsigned)(menu_mp_offline(&menu)?menu.mp_bots:menu_mp_net_bots(&menu)),menu.mp_skill,menu_mp_score(menu.mp_type,menu.mp_score),
                                      menu_mp_female(&menu),menu_mp_armour(&menu));   /* UI-09 CUSTOMISE: SEX (its own; not set: the OUTPOST profile's), the ARMOUR row (seeded at boot) */
                    if(level_campaign_error()[0]) menu_show_load_error(&menu,level_campaign_error());   /* the match could not start (no netgame, no RAM): the same pop-up */
                }
                menu.page=level_mp_quit()?PAGE_MAIN:PAGE_MP;   /* F15.e: B on the report quits to the main menu, A picks the next game */
            } else if(action==20) {   /* the current network LOAD ticket owns map/rules; data was checked before READY. The rest of the session returns to the hub, where B asks before the link closes. */
                level_multiplayer_online(&menu.controls,&menu.video,menu_mp_female(&menu),menu_mp_armour(&menu));
                (void)level_mp_quit();
                if(level_campaign_error()[0]) menu_show_load_error(&menu,level_campaign_error());
                { const int room=menu_net_room?menu_net_room():0; menu.page=room==1?PAGE_MP_HOST:room==2?PAGE_MP_JOIN:PAGE_MP_HUB; }   /* F-MP-REMATCH: back in the room */
                /* no room left: the online list, fetched again */
                if (menu.page == PAGE_MP_HUB && menu.mp_kind == MP_KIND_FIND
                    && menu_mp_crossplay_on(&menu))
                    menu_mp_open_list(&menu);
#endif
            } else if(action==19) {   /* F15.exec: the other half's binary (exec_hop.h): INSERT DISC 3 / 1 on a release disc, at once on the single image of both; returns only when nothing started */
                const char *hop_err=exec_hop(menu_main_id(&menu,menu.main_row));
                if(hop_err) { menu_show_load_error(&menu,hop_err); menu.load_error_back=1; }   /* not on this disc, no RAM, a read error: the pop-up, B BACK */
                menu.page=PAGE_MAIN;
            } else if(action==7) {   /* CREDITS (src/credits.h): the roll with its music at the music setting, then the main menu */
#if !MAIN_MP_ONLY   /* the DEBUG OUTPOST opening: a scene of the campaign program only */
                if(keep_audio) { level_outpost_intro(&menu.video,menu.music_enabled?menu.music_volume*255/10:0,"DBG0",menu.debug_info==2); om_last=-1; }   /* DEBUG INFO on and god mode on: the OUTPOST opening instead (no creation screen exists yet; male, VERBOSE: female) */
                else level_credits(&menu.video,menu.music_enabled?menu.music_volume*255/10:0);
#else
                level_credits(&menu.video,menu.music_enabled?menu.music_volume*255/10:0);
#endif
                menu.page=PAGE_MAIN;
#if !MAIN_MP_ONLY
            } else {
            level_set_alt_chief(menu.unlocks);   /* SETTINGS > MASTER CHIEF */
            if(action==1 && !disc_prompt_ensure((unsigned)menu.level)) {   /* a map on the other disc: INSERT DISC N first, before a running game is dropped; B: the menu as it was */
                menu.page=PAGE_CAMPAIGN;
            } else {
            if(action==1) level_set_map((unsigned)menu.level);   /* resume / checkpoint keep the running map; continue takes the save's */
            level_set_start_section(menu.start_section);
            level_campaign(action,(unsigned)menu.difficulty,&menu.controls,&menu.video,
                           menu.music_enabled?menu.music_volume*255/10:0);
            level_paused=level_campaign_active();menu.campaign_active=level_paused;menu.campaign_row=0;
            if(!level_paused) (void)disc_fs_heal("after level");   /* #461: the title's music and fonts open next (audio_init below); a quit left /cd unread on b17 boot. Not with a level left resident (the pause menu): its streams are open, iso_reset would break them */
            if(level_campaign_error()[0]) menu_show_load_error(&menu,level_campaign_error());   /* a failed load: the pop-up with the whole text and OK (the serial log line stays in level.c) */
            menu.save_present = level_save_peek((unsigned *)&menu.save_map, (unsigned *)&menu.save_difficulty, &menu.save_won);   /* a quit or a win wrote one */
            menu.page=level_paused?PAGE_PAUSE:PAGE_TITLE;menu.pause_row=0;
            }
            }
#else
            } else {   /* no campaign in this program: back to the main menu */
                menu.page=PAGE_MAIN;
            }
#endif
#if !MAIN_MP_ONLY   /* FIREFIGHT and OUTPOST menu refreshes */
            menu.ff_sides = level_firefight_sides();   /* the disc may have been swapped by the level just left */
            menu.con_present = contracts_present();
            ff_arenas_refresh(&menu);
#endif
            menu.previous=~0u;menu.direction=0; /* Release START/B before a new menu action. */
            /* The title overlay needs its VRAM texture before scene_render(). */
            if (title_buffers_init() < 0 || scene_init() < 0) {
                title_buffers_shutdown();
                printf("Title UI texture unavailable after campaign\n");
                return 1;
            }
            if(!keep_audio) { audio_init(); om_last = -1; }   /* ... and it was never stopped (OUTPOST: the page asks for its song again) */
            else if(!audio_music_ready()) { audio_shutdown(); audio_init(); om_last = -1; }   /* unless the stream died in the viewer (a read error): start it again */
            vram_load_release();   /* back in the menu: its copies are over */
        }
    }
}
