/* The OUTPOST opening on the Dreamcast (src/outpost_intro.h): the credits roll's own drawing path (untextured PVR quads, the HUD font through menu_hud_sink, the frame pacing and the
 * smoothed clock of credits_play.c) with this scene's text and timeline, and the music through the DISCOGRAPHY player's one stream (audio.c audio_player_*: the title music's
 * stream is taken and given back; no second stream is started): her A ROOM WITH A DOOR for the opening, each reader page its song (src/outpost_reader_music.h). Halo: DCE DEPARTURE, not OpenCE. The picture setup (video, hud_init) is the caller's: level.c
 * level_outpost_intro, a copy of level_credits. */
#include <kos.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "audio.h"
#include "controls_dc.h"
#include "credits_clock.h"
#include "frame_pace.h"
#include "hud.h"
#include "ja_glyphs.h"   /* F-LANG-JA: the pool's line per frame (ja_glyphs_frame) */
#include "menu_sink_hud.h"
#include "outpost_intro.h"
#include "outpost_reader.h"
#include "outpost_reader_music.h"
#include "outpost_story_art.h"
#include "dce_mem.h"

static pvr_poly_hdr_t flat;
static void quad4(const float x[4], const float y[4], const uint32_t c[4], float z) {   /* corners 0 1 2 3 = top left, top right, bottom left, bottom right */
    pvr_prim(&flat, sizeof(flat));
    pvr_vertex_t v;
    dce_memset(&v, 0, sizeof(v));
    for (int i = 0; i < 4; i++) {
        v.flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v.x = x[i] * hud_scale_x + hud_off; v.y = y[i] * hud_scale; v.z = z; v.argb = c[i];
        pvr_prim(&v, sizeof(v));
    }
}
/* Flat quads sit next to HUD text, which hud_text squeezes about the screen centre in a widescreen shape and offsets in 768 x 480: they get the same transform (credits_squeeze_x). */
static void oi_rect(float x, float y, float w, float h, uint32_t argb) {
    float left, right;
    credits_squeeze_x(x, x + w, hud_get_aspect(), hud_scale_x > 0.0f ? hud_off / hud_scale_x : 0.0f, &left, &right);
    const float px[4] = { left, right, left, right }, py[4] = { y, y, y + h, y + h };
    const uint32_t c[4] = { argb, argb, argb, argb };
    quad4(px, py, c, 1400.0f);
}
static void oi_picture(void *user, const credits_view_t *v) { (void)user; (void)v; }   /* the credits' carousel: not on these pages */
static void oi_art(void *user, float alpha) { (void)user; osa_page_draw(alpha); }   /* the page's story picture (outpost_story_art.h), when the pack has one */
static void oi_text_sub(void *user, mw_font_t font, int x, float baseline, const char *s, uint32_t argb, int pct) {
    (void)user;
    menu_hud_text_f(font, x, baseline, s, argb, pct);
}
static void oi_gradient(void *user, int x, int y, int w, int h, uint32_t colour_left, uint32_t colour_right) {
    (void)user;
    float left, right;
    credits_squeeze_x((float)x, (float)(x + w), hud_get_aspect(), 0.0f, &left, &right);
    const float px[4] = { left, right, left, right }, py[4] = { (float)y, (float)y, (float)(y + h), (float)(y + h) };
    const uint32_t c[4] = { colour_left, colour_right, colour_left, colour_right };
    quad4(px, py, c, 1400.0f);
}

int outpost_intro_play(const char tag[5], int female, int music_volume) {
    pvr_poly_cxt_t ctx;
    pvr_poly_cxt_col(&ctx, PVR_LIST_TR_POLY);
    ctx.gen.culling = PVR_CULLING_NONE;
    ctx.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    ctx.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&flat, &ctx);
    menu_hud_t hud_state;
    credits_sink_t sink;
    menu_hud_sink(&sink.base, &hud_state, oi_rect);
    sink.picture = oi_picture;
    sink.gradient = oi_gradient;
    sink.text_sub = oi_text_sub;
    sink.art = oi_art;
    osa_page_open(OSA_DOC_OPENING, &outpost_docs[0], outpost_intro_scroll(0.0f));   /* OPEN-1 .. OPEN-8 by section; read before the clock starts */
    /* the music: the one stream of the menu level (audio.c). 2026-10-27: A ROOM WITH A DOOR, looped (the song is 198 s, the scene 343 s: OI_INTRO_ROOM_ONCE), the
     * scene's fade-out at its end; a disc without it: the Halo 2 theme the timeline was made for, once. music = a song took the stream; when none did (no stream, neither file
     * on the disc) the page's own song keeps playing and the loop still pumps it (oi_music_frame) */
    int music = audio_music_ready() && (audio_player_open(orm_path(orm_song(0)), OI_INTRO_ROOM_ONCE, 0) == 0 || audio_player_open(OI_MUSIC_PATH, OI_INTRO_MUSIC_ONCE, 0) == 0);
    const uint64_t start = timer_ms_gettime64();
    credits_clock_t clock;
    credits_clock_start(&clock);
    uint32_t vbl_previous = frame_pace_count();
    controls_input_t now_in, before_in;
    dce_memset(&before_in, 0, sizeof(before_in));
    controls_dc_poll(&before_in, 1.0f / 60.0f);   /* a button already held when the scene starts is no press */
    int skipped = 0;
    float t = 0.0f;
    while (!outpost_intro_done(t)) {
        const float wall = (float)(timer_ms_gettime64() - start) * 0.001f;
        const uint32_t vbl_now = frame_pace_count();
        const float t_before = t;
        t = credits_clock_step(&clock, wall, vbl_now - vbl_previous);
        osa_page_frame(outpost_intro_scroll(t), t - t_before);
        vbl_previous = vbl_now;
        dce_memset(&now_in, 0, sizeof(now_in));
        controls_dc_poll(&now_in, 1.0f / 60.0f);
        oi_reader_in_t in;
        outpost_reader_input(&now_in, &before_in, &in);
        before_in = now_in;
        if (in.close) skipped = 1;   /* START, B or Esc */
        if (skipped) break;
        oi_music_frame(audio_music_ready(), music, outpost_intro_volume(t, music_volume), audio_poll, audio_music_set_volume);
        pvr_wait_ready(); pvr_scene_begin(); ja_glyphs_frame(); pvr_list_begin(PVR_LIST_TR_POLY);   /* F-LANG-JA: the pool's line per frame */
        outpost_intro_draw(&sink, t, tag, female);
        pvr_list_finish();
        frame_pace_wait(1);
        pvr_scene_finish();
    }
    if (music) { audio_player_close(); audio_music_set_volume(music_volume); }   /* the title music again, at the menu's volume */
    pvr_wait_ready();
    osa_page_close();
    printf("OUTPOST intro: %s at %.1f s of %.1f\n", skipped ? "skipped" : "played", (double)t, (double)OI_END);
    return !skipped;
}

/* The free reader (outpost_reader.h) for document `doc`: auto-scroll on from the first line, a manual scroll pauses it, A / Space toggles it, B / START / Esc leaves. Returns 1 when the player
 * read to the end. The video setup is the caller's. The backdrop and the stars run on the wall clock. The music is the document's song (outpost_reader_music.h: the Halo 2 theme by default),
 * looped (THE LONG WATCH once), on the title stream (a reader that did not pump the stream, as this one did not before, left the menu's song replaying the one second the AICA held). */
int outpost_reader_play(unsigned doc, const char tag[5], int female, int music_volume) {
    if (doc >= outpost_doc_count) return 0;
    osa_select_doc(doc);
    return outpost_reader_play_doc(&outpost_docs[doc], tag, female, music_volume);
}
/* The same page for any oi_doc_t, such as a report or the ending loaded from outpost_story.bin (src/outpost_story.h ost_load_doc): the document must stay valid until the call returns. */
int outpost_reader_play_doc(const oi_doc_t *d, const char tag[5], int female, int music_volume) {
    if (!d) return 0;
    pvr_poly_cxt_t ctx;
    pvr_poly_cxt_col(&ctx, PVR_LIST_TR_POLY);
    ctx.gen.culling = PVR_CULLING_NONE;
    ctx.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    ctx.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&flat, &ctx);
    menu_hud_t hud_state;
    credits_sink_t sink;
    menu_hud_sink(&sink.base, &hud_state, oi_rect);
    sink.picture = oi_picture;
    sink.gradient = oi_gradient;
    sink.text_sub = oi_text_sub;
    sink.art = oi_art;
    oi_reader_t r;
    outpost_reader_init(&r, d);
    const unsigned doc = osa_take_doc();   /* the document main.c selected (osa_select_doc), ~0u none */
    osa_page_open(doc, d, r.y);   /* its picture(s), or none */
    /* its song; one this disc lacks: the Halo 2 theme; 0 when neither opened: the page's own song keeps playing, pumped like the theme */
    const int song = orm_song(doc);
    const int wanted = audio_music_ready() && audio_player_open(orm_path(song), orm_once(song), 0) == 0;
    int music = wanted || (audio_music_ready() && song != ORM_H2THEME && audio_player_open(OI_MUSIC_PATH, OI_READER_MUSIC_ONCE, 0) == 0);
    printf("OUTPOST reader: document %u plays %s\n", doc, wanted ? orm_path(song) : music ? "the Halo 2 theme (its song is not on this disc)" : "the page's own song");
    if (music) audio_music_set_volume(music_volume);
    const uint64_t start = timer_ms_gettime64();
    uint64_t last = start;
    controls_input_t now_in, before_in;
    dce_memset(&before_in, 0, sizeof(before_in));
    controls_dc_poll(&before_in, 1.0f / 60.0f);
    float fade = 0.0f;
    for (;;) {
        const uint64_t now = timer_ms_gettime64();
        const float dt = (float)(now - last) * 0.001f > 0.1f ? 0.1f : (float)(now - last) * 0.001f;
        last = now;
        dce_memset(&now_in, 0, sizeof(now_in));
        controls_dc_poll(&now_in, 1.0f / 60.0f);
        oi_reader_in_t in;
        outpost_reader_input(&now_in, &before_in, &in);
        before_in = now_in;
        if (!outpost_reader_update(&r, dt, &in)) break;
        osa_page_frame(r.y, dt);
        oi_music_frame(audio_music_ready(), music, music_volume, audio_poll, audio_music_set_volume);   /* the one pump of the stream per frame, as the opening's loop does */
        fade = fade + dt * 2.0f > 1.0f ? 1.0f : fade + dt * 2.0f;
        mw_hint_t hints[3] = { { MW_BTN_UPDOWN, "SCROLL" }, { MW_BTN_A, r.auto_on ? "PAUSE" : "PLAY" }, { MW_BTN_B, "BACK" } };
        pvr_wait_ready(); pvr_scene_begin(); ja_glyphs_frame(); pvr_list_begin(PVR_LIST_TR_POLY);   /* F-LANG-JA: the pool's line per frame */
        outpost_doc_draw(&sink, d, r.y, fade, (float)(now - start) * 0.001f, tag, female, hints, 3);
        pvr_list_finish();
        frame_pace_wait(1);
        pvr_scene_finish();
    }
    if (music) { audio_player_close(); audio_music_set_volume(music_volume); }   /* the title music again, at the menu's volume */
    pvr_wait_ready();
    osa_page_close();
    return r.finished;
}
