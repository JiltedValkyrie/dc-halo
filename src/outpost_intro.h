/* The OUTPOST opening (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no OUTPOST layer and no story after the campaign; docs/archive/outpost/OUTPOST.md, the story bible and its canon check in
 * <patches>/83_story_opening_draft.md). It plays right after the player creates their Spartan: scrolling text in the credits' own layout (the menu style column, the same fonts and
 * the same fade at the top and bottom, src/credits_draw.h constants) over a backdrop of flat quads, with her A ROOM WITH A DOOR as the music since 2026-10-27 (the DISCOGRAPHY's
 * /cd/dce_outpost_opening.dcm, no second copy; the Halo 2 theme, /cd/gallery_h2theme.dcm, where that file is missing). No disc file of its own; the story pictures (OPEN-1 .. OPEN-8, the reports' Cnn, END-1 .. END-8) come from
 * /cd/story_art.pak through the sink's art hook (src/outpost_story_art.h), and a page without one is the flat backdrop alone.
 * This header is portable (no KOS): the text table (outpost_intro_text.c), the placeholder fill, the timeline and the layout through a credits_sink_t (host tested by
 * tests/outpost_intro_test.c). outpost_intro_play.c (Dreamcast) draws it with PVR quads and plays the music. */
#ifndef DCE_OUTPOST_INTRO_H
#define DCE_OUTPOST_INTRO_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include <stdio.h>
#include <string.h>
#include "credits_draw.h"
#include "outpost_callsigns.h"   /* the pick lines: what she says about the callsign (oc_response) */
#include "lang.h"   /* O2: a line's template in the player's language before the fill */
#include "dce_mem.h"

enum { OI_BLANK, OI_HEADER, OI_TEXT };
typedef struct { uint8_t kind; const char *text; } oi_line_t;
extern const oi_line_t outpost_intro_lines[];
extern const unsigned outpost_intro_line_count;

/* A document the scroll shows: the opening, and the diaries and mission reports OUTPOST adds (docs/archive/outpost/OUTPOST.md; one per mission, unlocked by clearing it). The same layout draws them all;
 * the opening runs on its own timeline (below), the others in outpost_reader.h's free reader. unlock_bit: the bit of the 27 bit chain mask (contract n = bit n - 1) that opens it, OI_ALWAYS none. */
#define OI_ALWAYS 0xFFu
typedef struct oi_doc { const char *title; const oi_line_t *lines; unsigned count; uint8_t unlock_bit; } oi_doc_t;   /* tagged so level.h can name it without this header */
extern const oi_doc_t outpost_docs[];
extern const unsigned outpost_doc_count;   /* document 0 is the opening */
static inline int outpost_doc_unlocked(const oi_doc_t *d, uint32_t cleared_mask) { return d->unlock_bit == OI_ALWAYS || (d->unlock_bit < 27u && (cleared_mask >> d->unlock_bit & 1u)); }

/* ---- the timeline (seconds from the start). The theme is 347.14 s (44.1 kHz stereo); the text runs from OI_TEXT_IN to OI_TEXT_OUT, the music fades out over the last OI_FADE_S ---- */
#define OI_SONG_S 347.14f
#define OI_TEXT_IN 3.0f          /* the first line enters at the bottom of the band */
#define OI_TEXT_OUT 331.0f       /* the last line has left at the top */
#define OI_END 343.0f            /* the scene is over (the music has faded to nothing), 4 s before the song's end */
#define OI_FADE_IN_S 1.5f        /* the backdrop and the column fade in */
#define OI_BAND_TOP 60.0f        /* the credits' band (credits.h CREDITS_TOP / CREDITS_BOTTOM / CREDITS_PITCH): the same travel */
#define OI_BAND_BOTTOM 420.0f
#define OI_PITCH 21.5f
#define OI_MAX_SPEED 50.0f       /* the bound her credits roll keeps under (px/s) */
#define OI_TAG_MAX 4
/* The music: the Halo 2 theme (the reader's default since 2026-10-27, src/outpost_reader_music.h picks per page), on the title music's one stream (audio_player_open). The opening played it once (it is timed to the song); the free reader loops it for as long as the page is
 * open. Either loop pumps the stream every frame (audio_poll): the stream is only fed while somebody pumps it, and a page that does not leaves the AICA replaying the one buffer it holds. */
#define OI_MUSIC_PATH "/cd/gallery_h2theme.dcm"
#define OI_INTRO_MUSIC_ONCE 1
#define OI_READER_MUSIC_ONCE 0
/* 2026-10-27: the opening plays her A ROOM WITH A DOOR (src/outpost_reader_music.h ORM_ROOM, /cd/dce_outpost_opening.dcm, 198 s), looped so it lasts the 343 s scene,
 * with the scene's fade at its end; the Halo 2 theme above (once, timed to it) only where that file is missing. The timeline stays the theme's. */
#define OI_INTRO_ROOM_ONCE 0
/* One frame of the music of either page. stream_ready: the title music's stream is alive (audio_music_ready); theme_playing: the Halo 2 theme took it (audio_player_open returned 0).
 * The stream is pumped whenever it is alive, whichever song is on it: gallery_h2theme.dcm is extracted from her Halo 2 disc and may be missing, and then audio_player_open fails with the page's own
 * song still on the stream; a loop that polled only for the theme would leave that song replaying the one second the AICA holds (the report this header's reader fix answers). The volume is the
 * scene's only while its own theme plays. */
static inline void oi_music_frame(int stream_ready, int theme_playing, int volume, void (*poll)(void), void (*set_volume)(int)) {
    if (stream_ready) poll();
    if (theme_playing) set_volume(volume);
}

/* ---- the player's words ({TAG} {SIR}): the TAG as ffc_set_player takes it (A-Z 0-9, upper case, 4 at most), sir / ma'am as the chat swaps it ---- */
static inline void outpost_intro_tag(const char *tag, char out[OI_TAG_MAX + 1]) {
    int n = 0;
    for (; tag && *tag && n < OI_TAG_MAX; tag++) {
        char ch = *tag;
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
        if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || (ch == '-' && (n == 1 || n == 2))) out[n++] = ch;
    }
    out[n] = 0;
}
/* a pick line ("answer | answer | answer | answer", one answer per callsign class, oc_response) gives the field k, trimmed; out always terminated */
static inline void oi_pick(const char *in, unsigned k, char *out, size_t cap) {
    unsigned f = 0;
    size_t n = 0;
    if (!cap) return;
    for (; *in; in++) {
        if (*in == '|') {
            if (f == k) break;   /* The selected field is complete. */
            f++;
            continue;
        }
        if (f == k && n + 1 < cap) out[n++] = *in;
    }
    size_t a = 0;
    while (a < n && out[a] == ' ') a++;
    if (a) {
        dce_memmove(out, out + a, n - a);
        n -= a;
    }
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
}
#define OI_PICK_MAX 96
/* Fill placeholders in document line i. An empty TAG reads "???".
 * cap includes the terminator; cap == 0 performs no output write. */
static inline void outpost_doc_line(const oi_doc_t *d, unsigned i, const char *tag, int female, char *out, size_t cap) {
    char t[OI_TAG_MAX + 1];
    outpost_intro_tag(tag, t);
    if (!t[0]) snprintf(t, sizeof(t), "???");
    const char *in = d && i < d->count ? LB(d->lines[i].text) : "";   /* O2: the template (pick fields, {TAG}, {SIR}) is the key: the filled line never is */
    char pick[OI_PICK_MAX];
    size_t n = 0;
    if (!cap) return;
    if (strchr(in, '|')) { oi_pick(in, (unsigned)oc_response(tag), pick, sizeof(pick)); in = pick; }   /* what she says about the callsign */
    while (*in && n + 1 < cap) {
        const char *with = NULL;
        size_t skip = 0;
        if (!strncmp(in, "{TAG}", 5)) { with = t; skip = 5; }
        else if (!strncmp(in, "{SIR}", 5)) { with = female ? LB("ma'am") : LB("sir"); skip = 5; }
        if (with) { while (*with && n + 1 < cap) out[n++] = *with++; in += skip; }
        else out[n++] = *in++;
    }
    out[n] = 0;
}
static inline void outpost_intro_line(unsigned i, const char *tag, int female, char *out, size_t cap) { outpost_doc_line(&outpost_docs[0], i, tag, female, out, cap); }

/* ---- the scroll: the credits' geometry. The distance a document travels from "the first line enters at the bottom of the band" to "the last line has left at the top" ---- */
static inline float outpost_doc_travel(const oi_doc_t *d) { return (float)(d->count ? d->count - 1u : 0u) * OI_PITCH + (OI_BAND_BOTTOM - (OI_BAND_TOP - OI_PITCH)); }
static inline float outpost_doc_line_y(unsigned i, float scroll) { return OI_BAND_BOTTOM + (float)i * OI_PITCH - scroll; }
/* READ (2026-11-15, the CODEX archive): a document counts as read once its LAST line has shown on screen, not once it has scrolled off. The scroll at which the last text line (a trailing blank
 * is no line) is fully drawn: its baseline (outpost_doc_draw: line_y + 16) at or above CREDITS_TEXT_BOTTOM - 24, where the bottom fade is over. A document that fits the band whole has a read_end under the reader's first scroll
 * (OI_READ_START): it is read the moment it opens. Always under outpost_doc_travel. */
static inline float outpost_doc_read_end(const oi_doc_t *d) {
    unsigned last = d->count ? d->count - 1u : 0u;
    while (last > 0u && d->lines[last].kind == OI_BLANK) last--;
    const float e = outpost_doc_line_y(last, 0.0f) + 16.0f - ((float)CREDITS_TEXT_BOTTOM - 24.0f);
    return e < 0.0f ? 0.0f : e;
}
/* the opening's own timeline: the credits' formula over this scene's window */
static inline float outpost_intro_speed(void) { return outpost_doc_travel(&outpost_docs[0]) / (OI_TEXT_OUT - OI_TEXT_IN); }
static inline float outpost_intro_scroll(float t) { return outpost_intro_speed() * (t - OI_TEXT_IN); }
static inline float outpost_intro_line_y(unsigned i, float t) { return outpost_doc_line_y(i, outpost_intro_scroll(t)); }
static inline float oi_clamp(float v, float lo, float hi) { return shz_clampf(v, lo, hi); }
/* the opacity of the opening: in over OI_FADE_IN_S, out over the last 2 s of the text (the music fades alone, to OI_END) */
static inline float outpost_intro_alpha(float t) {
    return oi_clamp(t / OI_FADE_IN_S, 0.0f, 1.0f) * (1.0f - oi_clamp((t - (OI_TEXT_OUT - 2.0f)) / 2.0f, 0.0f, 1.0f));
}
/* the music's volume (0..255) at t: the base volume until OI_TEXT_OUT, then a linear fade to nothing at OI_END */
static inline int outpost_intro_volume(float t, int base) {
    const float k = 1.0f - oi_clamp((t - OI_TEXT_OUT) / (OI_END - OI_TEXT_OUT), 0.0f, 1.0f);
    return (int)((float)base * k + 0.5f);
}
static inline int outpost_intro_done(float t) { return t >= OI_END; }

/* ---- the layout: the credits' column (scrim, header, bar, the text at a fractional baseline, a help strip) over flat stars; pure: through the sink ---- */
static inline uint32_t oi_fade(uint32_t argb, float a) {
    const float k = oi_clamp(a, 0.0f, 1.0f) * (float)(argb >> 24);
    return (uint32_t)(k + 0.5f) << 24 | (argb & 0x00ffffffu);
}
static inline void oi_put(const credits_sink_t *sink, mw_font_t font, int x, float baseline, const char *s, uint32_t argb, int pct) {
    if (sink->text_sub) sink->text_sub(sink->base.user, font, x, baseline, s, argb, pct);
    else sink->base.text(sink->base.user, font, x, (int)(baseline + 0.5f), s, argb, pct);
}
/* the heading's size: LARGE at the item scale, narrowed to the column */
static inline int outpost_intro_heading_pct(const mw_sink_t *s, const char *text) {
    int pct = MW_ITEM_SCALE;
    const int w = s->width(s->user, MW_FONT_ITEM, text, pct);
    if (w > CREDITS_COLUMN_W) pct = pct * CREDITS_COLUMN_W / w;
    return pct;
}
/* A fixed field of dim stars on a dark blue ground, drifting slowly up the screen (t: seconds, the backdrop's own clock). */
static inline void outpost_intro_backdrop(const credits_sink_t *sink, float t, float alpha) {
    const mw_sink_t *s = &sink->base;
    s->rect(s->user, 0, 0, 640, 480, oi_fade(0xff05090eu, alpha));
    uint32_t seed = 0x2545f491u;
    for (int i = 0; i < 110; i++) {
        seed = seed * 1664525u + 1013904223u; const int x = (int)(seed >> 22) * 636 / 1024;
        seed = seed * 1664525u + 1013904223u; const float y0 = (float)(seed >> 23) * 480.0f / 512.0f;
        seed = seed * 1664525u + 1013904223u; const float b = 0.2f + (float)(seed >> 24) / 400.0f, speed = 1.5f + (float)(seed >> 28) * 0.3f;
        float y = y0 - speed * t;
        y -= 480.0f * (float)(int)(y / 480.0f);
        if (y < 0.0f) y += 480.0f;
        s->rect(s->user, x, (int)(y * 0.99f), 1 + (i & 1), 1 + (i & 1), oi_fade(0xffdfe6ffu, alpha * b));
    }
}
/* One frame of a document: scroll = how far it has moved up (px), alpha = the scene's opacity, t = the backdrop's clock, hints = the strip (count 0: none). */
static inline void outpost_doc_draw(const credits_sink_t *sink, const oi_doc_t *d, float scroll, float alpha, float t, const char *tag, int female, const mw_hint_t *hints, int hint_count) {
    const mw_sink_t *s = &sink->base;
    outpost_intro_backdrop(sink, t, alpha);
    if (sink->art) sink->art(s->user, alpha);   /* OUTPOST story pictures (outpost_story_art.h): over the stars, under the column's scrim; none = the stars as before */
    s->rect(s->user, 0, 0, CREDITS_COLUMN_SOLID, 480, oi_fade(MW_SCRIM, alpha));
    if (sink->gradient) sink->gradient(s->user, CREDITS_COLUMN_SOLID, 0, 120, 480, oi_fade(MW_SCRIM, alpha), oi_fade(MW_SCRIM, 0.0f));
    s->text(s->user, MW_FONT_HEADER, CREDITS_COLUMN_X, 70, d->title, oi_fade(MW_HEAD, alpha), MW_HEADER_SCALE);
    if (sink->gradient) sink->gradient(s->user, CREDITS_COLUMN_X, 80, CREDITS_BAR_W, 3, oi_fade(MW_ACCENT, alpha), oi_fade(MW_ACCENT, 0.0f));
    char line[64];
    for (unsigned i = 0; i < d->count; i++) {
        const oi_line_t *l = &d->lines[i];
        const float base = outpost_doc_line_y(i, scroll) + 16.0f;
        if (l->kind == OI_BLANK || base < CREDITS_TEXT_TOP - 24 || base > CREDITS_TEXT_BOTTOM + 24) continue;
        const float k = oi_clamp((base - CREDITS_TEXT_TOP) / 24.0f, 0.0f, 1.0f) * oi_clamp(((float)CREDITS_TEXT_BOTTOM - base) / 24.0f, 0.0f, 1.0f);
        if (k <= 0.0f) continue;
        outpost_doc_line(d, i, tag, female, line, sizeof(line));
        if (l->kind == OI_HEADER) oi_put(sink, MW_FONT_ITEM, CREDITS_COLUMN_X, base, line, oi_fade(MW_HEAD, alpha * k), outpost_intro_heading_pct(s, line));
        else oi_put(sink, MW_FONT_SMALL, CREDITS_COLUMN_X, base, line, oi_fade(MW_BODY, alpha * k), 100);
    }
    if (hint_count > 0 && alpha > 0.5f) mw_help_strip(s, hints, hint_count, CREDITS_COLUMN_X, 610, 432, 408, 640);
}
static inline void outpost_intro_draw(const credits_sink_t *sink, float t, const char *tag, int female) {
    static const mw_hint_t skip[2] = { { MW_BTN_START, "" }, { MW_BTN_B, "SKIP" } };   /* START / B (and Esc on the keyboard): SKIP */
    outpost_doc_draw(sink, &outpost_docs[0], outpost_intro_scroll(t), outpost_intro_alpha(t), t, tag, female, skip, 2);
}

/* Dreamcast (outpost_intro_play.c): plays the opening for a Spartan with this TAG (4 characters, A-Z / 0-9) and gender; music_volume 0..255 (the music setting, 0 off). START, B or Esc
 * leaves at once. Returns 1 when the scene ran to its end, 0 when it was skipped. The caller owns the video setup (level.c level_outpost_intro). */
int outpost_intro_play(const char tag[5], int female, int music_volume);
/* The free reader for a diary or a mission report (outpost_reader.h): returns 1 when the player read to the end (the caller then gives the first-read points), 0 when they left early. */
int outpost_reader_play(unsigned doc, const char tag[5], int female, int music_volume);
/* The same for a document that is not in outpost_docs[] (outpost_story.h loads the reports and the ending from outpost_story.bin into an ost_doc_t whose .doc is such a document).
 * music_volume 0..255 (the music setting, 0 off): the document's song (outpost_reader_music.h; the Halo 2 theme by default) plays while the page is open, then the title music again. */
int outpost_reader_play_doc(const oi_doc_t *d, const char tag[5], int female, int music_volume);

#endif
