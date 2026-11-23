/* tests/outpost_intro_test <fonts.pak>: src/outpost_intro.h (the OUTPOST opening and its scroll) and src/outpost_reader.h (the free reader for the diaries and mission reports) with the
 * real fonts: every line fits the column after the placeholders, the timeline, the layout (a recording sink: only rects and text), the reader's auto / manual scroll, the first-read reward. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "firefight_chat.h"
#include "outpost_reader.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

typedef struct { int x, y, w, h; uint32_t argb; } rect_t;
typedef struct { mw_font_t font; int x, base, pct, width; uint32_t argb; char text[96]; } text_t;
static rect_t rects[400]; static int rect_count;
static text_t texts[200]; static int text_count;
static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };
static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; if (rect_count < 400) rects[rect_count++] = (rect_t){ x, y, w, h, argb }; }
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void rec_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)u;
    if (text_count < 200) { text_t *t = &texts[text_count++]; t->font = f; t->x = x; t->base = b; t->pct = pct; t->argb = argb; t->width = rec_width(NULL, f, s, pct); snprintf(t->text, sizeof(t->text), "%s", s); }
}
static void rec_picture(void *u, const credits_view_t *v) { (void)u; (void)v; failures++; printf("FAIL a picture was drawn\n"); }
static void rec_gradient(void *u, int x, int y, int w, int h, uint32_t l, uint32_t r) { (void)l; rec_rect(u, x, y, w, h, r); }
static void rec_text_sub(void *u, mw_font_t f, int x, float b, const char *s, uint32_t argb, int pct) { rec_text(u, f, x, (int)(b + 0.5f), s, argb, pct); }
static credits_sink_t sink = { { NULL, rec_rect, rec_text, rec_width, NULL, NULL, NULL, NULL }, rec_picture, rec_gradient, rec_text_sub, NULL };   /* art NULL: the page as it is without a story picture */

static int polls, volumes, last_volume;
static void stub_poll(void) { polls++; }
static void stub_volume(int v) { volumes++; last_volume = v; }

static oi_reader_in_t none(void) { oi_reader_in_t in; memset(&in, 0, sizeof(in)); return in; }

int main(int argc, char **argv) {
    if (argc < 2 || font_load(argv[1]) != 0) { printf("usage: outpost_intro_test fonts.pak\n"); return 2; }

    /* the table: kinds, the placeholders, the column */
    CHECK(outpost_doc_count >= 1 && outpost_docs[0].lines == outpost_intro_lines && outpost_docs[0].count == outpost_intro_line_count && !strcmp(outpost_docs[0].title, "OUTPOST") && outpost_docs[0].unlock_bit == OI_ALWAYS);
    CHECK(outpost_intro_line_count > 100 && !strcmp(outpost_intro_lines[0].text, "OUTPOST") && outpost_intro_lines[0].kind == OI_HEADER && !strcmp(outpost_intro_lines[outpost_intro_line_count - 1].text, "OUTPOST"));
    int tag_lines = 0, sir_lines = 0, widest = 0, headings = 0;
    static const char *const tags[] = { "WWWW", "iii", "a1z", "", "MMMMM" };
    for (unsigned d = 0; d < outpost_doc_count; d++)
        for (unsigned i = 0; i < outpost_docs[d].count; i++) {
            const oi_line_t *l = &outpost_docs[d].lines[i];
            CHECK(l->kind <= OI_TEXT && (l->kind != OI_BLANK || !l->text[0]));
            if (strstr(l->text, "{TAG}")) tag_lines++;
            if (strstr(l->text, "{SIR}")) sir_lines++;
            if (l->kind == OI_HEADER) headings++;
            for (int f = 0; f < 2; f++)
                for (unsigned k = 0; k < sizeof(tags) / sizeof(tags[0]); k++) {
                    char out[96];
                    outpost_doc_line(&outpost_docs[d], i, tags[k], f, out, sizeof(out));
                    CHECK(!strchr(out, '{') && !strchr(out, '}'));
                    for (const char *c = out; *c; c++) CHECK((unsigned char)*c >= 0x20 && (unsigned char)*c < 0x7f);
                    if (l->kind == OI_TEXT) {
                        const int w = rec_width(NULL, MW_FONT_SMALL, out, 100);
                        if (w > widest) widest = w;
                        CHECK(strlen(out) <= 34 && w <= CREDITS_COLUMN_W);
                    } else if (l->kind == OI_HEADER) {
                        const int pct = outpost_intro_heading_pct(&sink.base, out);
                        CHECK(pct >= 70 && rec_width(NULL, MW_FONT_ITEM, out, pct) <= CREDITS_COLUMN_W);
                    }
                }
        }
    printf("  %u lines, %d headings, widest text line %d px of %d\n", outpost_intro_line_count, headings, widest, CREDITS_COLUMN_W);
    CHECK(tag_lines >= 2 && sir_lines >= 1);
    {   /* the fill: the TAG as the chat takes it, sir / ma'am as the chat swaps it */
        char out[64];
        for (unsigned k = 0; k < sizeof(tags) / sizeof(tags[0]); k++) {
            ffc_t c;
            ffc_init(&c, 1, 3);
            ffc_set_player(&c, tags[k], 0);
            char mine[OI_TAG_MAX + 1];
            outpost_intro_tag(tags[k], mine);
            CHECK(!strcmp(mine, c.tag));
        }
        unsigned sir = 0, tag = 0;
        for (unsigned i = 0; i < outpost_intro_line_count; i++) { if (strstr(outpost_intro_lines[i].text, "{SIR}")) sir = i; if (strstr(outpost_intro_lines[i].text, "{TAG}")) tag = i; }
        outpost_intro_line(sir, "abc", 0, out, sizeof(out)); CHECK(strstr(out, "sir") && !strstr(out, "ma'am"));
        outpost_intro_line(sir, "abc", 1, out, sizeof(out)); CHECK(strstr(out, "ma'am") && !strstr(out, "sir"));
        outpost_intro_line(tag, "a1z!!", 1, out, sizeof(out)); CHECK(strstr(out, "A1Z") != NULL);
        outpost_intro_line(tag, NULL, 1, out, sizeof(out)); CHECK(strstr(out, "???") != NULL);
        outpost_intro_line(tag, "abc", 1, out, 6); CHECK(strlen(out) == 5);   /* a short buffer is cut, never overrun */
        outpost_intro_line(outpost_intro_line_count + 5, "abc", 0, out, sizeof(out)); CHECK(!out[0]);
    }
    {   /* her pick lines: one answer per callsign class (oc_response), the answer trimmed, no bar left in the text */
        unsigned pick = 0;
        for (unsigned i = 0; i < outpost_intro_line_count; i++) if (strstr(outpost_intro_lines[i].text, "Are you serious?")) { pick = i; break; }
        char out[64];
        outpost_intro_line(pick, "WWWW", 0, out, sizeof(out)); CHECK(strstr(out, "WWWW. Fine.") != NULL && !strchr(out, '|'));   /* neutral */
        outpost_intro_line(pick, "HALO", 0, out, sizeof(out)); CHECK(strstr(out, "WWWW") == NULL && strstr(out, "HALO. Impressive!") != NULL);   /* impressive */
        outpost_intro_line(pick, "CUM1", 0, out, sizeof(out)); CHECK(strstr(out, "CUM1. Are you serious?") != NULL);   /* inappropriate */
        outpost_intro_line(pick, "ANAL", 0, out, sizeof(out)); CHECK(strstr(out, "I don't know how you got") != NULL);   /* banned */
        outpost_intro_line(pick, "KILN", 0, out, sizeof(out)); CHECK(strstr(out, "I don't know how you got") != NULL);   /* reserved: the banned answers */
        outpost_intro_line(pick + 1, "ANAL", 0, out, sizeof(out)); CHECK(strstr(out, "that callsign") != NULL);
        outpost_intro_line(pick + 3, "ANAL", 0, out, sizeof(out)); CHECK(strstr(out, "on you... LOSR.") != NULL);
        outpost_intro_line(pick + 2, "WWWW", 0, out, sizeof(out)); CHECK(out[0] == 0);   /* an empty neutral answer */
    }

    /* the timeline: under the credits' bound, the first line enters at the bottom at the start, the last has left at the top at the end, the music ends before the song */
    const float speed = outpost_intro_speed();
    printf("  speed %.2f px/s (bound %.0f)\n", (double)speed, (double)OI_MAX_SPEED);
    CHECK(speed > 1.0f && speed < OI_MAX_SPEED);
    CHECK(fabsf(outpost_intro_line_y(0, OI_TEXT_IN) - OI_BAND_BOTTOM) < 0.01f);
    CHECK(fabsf(outpost_intro_line_y(outpost_intro_line_count - 1, OI_TEXT_OUT) - (OI_BAND_TOP - OI_PITCH)) < 0.05f);
    for (unsigned i = 1; i < outpost_intro_line_count; i++) CHECK(outpost_intro_line_y(i, 100.0f) > outpost_intro_line_y(i - 1, 100.0f));
    CHECK(OI_TEXT_IN < OI_TEXT_OUT && OI_TEXT_OUT < OI_END && OI_END <= OI_SONG_S - 3.0f && OI_SONG_S > 347.0f && OI_SONG_S < 347.5f);
    CHECK(outpost_intro_alpha(0.0f) == 0.0f && outpost_intro_alpha(OI_FADE_IN_S) == 1.0f && outpost_intro_alpha(100.0f) == 1.0f && outpost_intro_alpha(OI_TEXT_OUT) == 0.0f);
    CHECK(outpost_intro_volume(0.0f, 200) == 200 && outpost_intro_volume(OI_TEXT_OUT, 200) == 200 && outpost_intro_volume(OI_END, 200) == 0 && outpost_intro_volume((OI_TEXT_OUT + OI_END) * 0.5f, 200) == 100);
    CHECK(!outpost_intro_done(OI_END - 0.1f) && outpost_intro_done(OI_END) && outpost_intro_volume(OI_END + 5.0f, 255) == 0);

    /* the layout through the sink: only rects and text (no picture), every text of the column inside the column, nothing off the 640 x 480 menu space, at every second of the scene */
    int saw_title = 0, saw_strip = 0;
    for (float t = 0.0f; t <= OI_END; t += 0.5f) {
        rect_count = text_count = 0;
        outpost_intro_draw(&sink, t, "ABC", 1);
        for (int i = 0; i < rect_count; i++) CHECK(rects[i].x >= 0 && rects[i].y >= 0 && rects[i].x + rects[i].w <= 640 && rects[i].y + rects[i].h <= 480);
        for (int i = 0; i < text_count; i++) {
            const text_t *x = &texts[i];
            CHECK(strstr(x->text, "...") == NULL);
            if (!strcmp(x->text, "OUTPOST") && x->font == MW_FONT_HEADER) saw_title = 1;
            if (x->base > 400 && x->base < 470 && outpost_intro_alpha(t) > 0.5f) saw_strip = 1;
            if (x->base > CREDITS_TEXT_TOP - 30 && x->base < CREDITS_TEXT_BOTTOM + 30 && x->font != MW_FONT_HEADER) CHECK(x->x == CREDITS_COLUMN_X && x->x + x->width <= CREDITS_COLUMN_X + CREDITS_COLUMN_W);
        }
        if (t > OI_TEXT_IN + 20.0f && t < OI_TEXT_OUT - 20.0f) { int lines = 0; for (int i = 0; i < text_count; i++) if (texts[i].font != MW_FONT_HEADER && texts[i].base > CREDITS_TEXT_TOP && texts[i].base < CREDITS_TEXT_BOTTOM) lines++; CHECK(lines > 3); }
    }
    CHECK(saw_title && saw_strip);
    rect_count = text_count = 0;   /* a late time: the scrolling text is gone, the scene faded out */
    outpost_intro_draw(&sink, OI_END, "ABC", 0);
    for (int i = 0; i < text_count; i++) CHECK(texts[i].font == MW_FONT_HEADER || texts[i].argb >> 24 == 0);

    /* the free reader: auto on by default, a manual scroll pauses it, the button toggles it, both ends stop it, the end latches, B closes */
    {
        const oi_doc_t *d = &outpost_docs[0];
        oi_reader_t r;
        outpost_reader_init(&r, d);
        CHECK(r.auto_on && r.y == OI_READ_START && !r.finished && !r.closed && r.travel == outpost_doc_travel(d));
        oi_reader_in_t in = none();
        outpost_reader_update(&r, OI_READ_HOLD_S - 0.5f, &in);
        CHECK(r.y == OI_READ_START && r.auto_on);   /* tester report b8: the text rests at the top for OI_READ_HOLD_S first */
        outpost_reader_update(&r, 0.5f, &in);
        CHECK(r.y == OI_READ_START && r.hold <= 0.0f);
        outpost_reader_update(&r, 1.0f, &in);
        CHECK(fabsf(r.y - (OI_READ_START + OI_READ_SPEED)) < 0.001f && r.auto_on);
        in.move = 1.0f;   /* scroll down by hand: the auto-scroll pauses */
        outpost_reader_update(&r, 0.1f, &in);
        CHECK(!r.auto_on && fabsf(r.y - (OI_READ_START + OI_READ_SPEED + OI_MANUAL_SPEED * 0.1f)) < 0.01f);
        const float held = r.y;
        in = none();
        outpost_reader_update(&r, 1.0f, &in);
        CHECK(r.y == held && !r.auto_on);   /* paused: it stays */
        in = none(); in.move = -1.0f;   /* up by hand */
        outpost_reader_update(&r, 0.1f, &in);
        CHECK(fabsf(r.y - (held - OI_MANUAL_SPEED * 0.1f)) < 0.01f);
        in = none(); in.move = -1.0f;
        outpost_reader_update(&r, 10.0f, &in);
        CHECK(r.y == OI_READ_START && !r.finished);   /* the top stops it: the first line at the top of the band, never above */
        in = none(); in.toggle = 1;   /* play again */
        outpost_reader_update(&r, 1.0f, &in);
        CHECK(r.auto_on && fabsf(r.y - (OI_READ_START + OI_READ_SPEED)) < 0.001f);
        in = none(); in.toggle = 1;
        outpost_reader_update(&r, 1.0f, &in);
        CHECK(!r.auto_on);   /* pause */
        in = none(); in.move = 1.0f;
        for (int i = 0; i < 4000 && !r.finished; i++) outpost_reader_update(&r, 0.05f, &in);
        CHECK(r.finished && r.y >= r.read_end && r.y < r.travel && !r.auto_on);   /* by hand: finished the moment the last line has shown (her rule), before the text has left the top */
        in = none(); in.move = 1.0f;
        for (int i = 0; i < 4000 && r.y < r.travel; i++) outpost_reader_update(&r, 0.05f, &in);
        outpost_reader_update(&r, 1.0f, &in);
        CHECK(r.y == r.travel && r.finished);   /* and the end still stops the text */
        in = none(); in.move = -1.0f;
        outpost_reader_update(&r, 0.5f, &in);
        CHECK(r.finished && r.y < r.travel);   /* finished stays set when scrolling back */
        in = none(); in.close = 1;
        CHECK(outpost_reader_update(&r, 0.0f, &in) == 0 && r.closed);
        /* auto-scroll alone reads the whole thing in travel / speed seconds */
        outpost_reader_init(&r, d);
        in = none();
        float seconds = 0.0f;
        while (!r.finished && seconds < 2000.0f) { outpost_reader_update(&r, 0.1f, &in); seconds += 0.1f; }
        CHECK(r.finished && fabsf(seconds - OI_READ_HOLD_S - (r.read_end - OI_READ_START) / OI_READ_SPEED) < 0.5f && r.auto_on);   /* the last line shown, not the last line gone */
        for (unsigned id = 0; id < outpost_doc_count; id++) {   /* her rule 2026-11-15: READ once the LAST line has shown on screen */
            const oi_doc_t *e = &outpost_docs[id];
            unsigned last = e->count ? e->count - 1u : 0u;
            while (last > 0u && e->lines[last].kind == OI_BLANK) last--;
            const float end = outpost_doc_read_end(e);
            CHECK(end < outpost_doc_travel(e));                                          /* before the text has left */
            if (end > 0.0f) {
                CHECK(outpost_doc_line_y(last, end) + 16.0f <= (float)CREDITS_TEXT_BOTTOM - 24.0f + 0.01f);          /* the last text line is fully drawn here ... */
                CHECK(outpost_doc_line_y(last, end - 1.0f) + 16.0f > (float)CREDITS_TEXT_BOTTOM - 24.0f);           /* ... and not a pixel before */
            }
            oi_reader_t q;
            outpost_reader_init(&q, e);
            CHECK(q.read_end == end && (q.finished == 0));                               /* the first frame decides it: init alone latches nothing */
            in = none();
            outpost_reader_update(&q, 0.0f, &in);
            CHECK(q.finished == (OI_READ_START >= end));                                  /* a document that fits the band is read when it opens */
        }
        /* her boot report: the reader opened on a title and stars with an empty body. The first frame of every document must show text, and the page must not rest on text-free frames. */
        for (unsigned id = 0; id < outpost_doc_count; id++) {
            const oi_doc_t *e = &outpost_docs[id];
            const mw_hint_t first_hints[2] = { { MW_BTN_A, "PAUSE" }, { MW_BTN_B, "BACK" } };
            outpost_reader_init(&r, e);
            rect_count = text_count = 0;
            outpost_doc_draw(&sink, e, r.y, 1.0f, 0.0f, "ABC", 0, first_hints, 2);
            int body = 0;
            for (int i = 0; i < text_count; i++) body += texts[i].font != MW_FONT_HEADER && texts[i].base > CREDITS_TEXT_TOP && texts[i].base < CREDITS_TEXT_BOTTOM && (texts[i].argb >> 24) > 200;
            CHECK(body >= 3);   /* the first frame: at least three lines inside the band, nearly opaque */
            /* the old start (y 0): nothing in the band yet: this is what she saw */
            rect_count = text_count = 0;
            outpost_doc_draw(&sink, e, 0.0f, 1.0f, 0.0f, "ABC", 0, first_hints, 2);
            int old_body = 0;
            for (int i = 0; i < text_count; i++) old_body += texts[i].font != MW_FONT_HEADER && (texts[i].argb >> 24) > 0 && texts[i].base > CREDITS_TEXT_TOP && texts[i].base < CREDITS_TEXT_BOTTOM && strcmp(texts[i].text, "PAUSE") && strcmp(texts[i].text, "BACK");
            CHECK(old_body == 0);
        }
        CHECK(OI_READ_START > 0.0f && OI_READ_START < OI_BAND_BOTTOM);
        /* the reader draws the same layout at its scroll, with its own strip (PAUSE or PLAY, BACK) */
        const mw_hint_t hints[2] = { { MW_BTN_A, "PAUSE" }, { MW_BTN_B, "BACK" } };
        rect_count = text_count = 0;
        outpost_doc_draw(&sink, d, r.travel * 0.5f, 1.0f, 12.0f, "ABC", 0, hints, 2);
        int pause = 0, back = 0, lines = 0;
        for (int i = 0; i < text_count; i++) { pause |= !strcmp(texts[i].text, "PAUSE"); back |= !strcmp(texts[i].text, "BACK"); lines += texts[i].font != MW_FONT_HEADER && texts[i].base < 400; }
        CHECK(pause && back && lines > 3);
    }

    /* the music of either page: the stream is pumped every frame it is alive, with the theme or without it (the file missing, audio_player_open failed); only a playing theme gets the scene's volume */
    {
        polls = volumes = 0;
        oi_music_frame(1, 1, 200, stub_poll, stub_volume);   /* the theme plays */
        CHECK(polls == 1 && volumes == 1 && last_volume == 200);
        polls = volumes = 0;
        for (int frame = 0; frame < 60; frame++) oi_music_frame(1, 0, 200, stub_poll, stub_volume);   /* the theme did not open: the page's song keeps playing, and is pumped */
        CHECK(polls == 60 && volumes == 0);
        polls = volumes = 0;
        for (int frame = 0; frame < 60; frame++) oi_music_frame(0, 0, 200, stub_poll, stub_volume);   /* no stream at all (audio_music_ready 0): nothing to pump */
        CHECK(polls == 0 && volumes == 0);
    }

    /* the first-read reward: once per document, only for a finished read; the unlock bit of a mission */
    {
        uint32_t mask = 0;
        CHECK(outpost_reader_reward(&mask, 0, 0) == 0 && mask == 0);
        CHECK(outpost_reader_reward(&mask, 0, 1) == OI_READ_POINTS && mask == 1u);
        CHECK(outpost_reader_reward(&mask, 0, 1) == 0 && mask == 1u);   /* never twice */
        CHECK(outpost_reader_reward(&mask, 99, 1) == 0 && outpost_reader_reward(NULL, 0, 1) == 0);
        const oi_doc_t locked = { "REPORT", outpost_intro_lines, 3, 5 };
        CHECK(!outpost_doc_unlocked(&locked, 0) && !outpost_doc_unlocked(&locked, 1u << 4) && outpost_doc_unlocked(&locked, 1u << 5) && outpost_doc_unlocked(&locked, 0xffffffu));
        CHECK(outpost_doc_unlocked(&outpost_docs[0], 0));
        const oi_doc_t bad = { "X", outpost_intro_lines, 3, 30 };
        CHECK(!outpost_doc_unlocked(&bad, 0xffffffffu));   /* a bit past the 24 slots never opens */
    }

    /* the input mapping: the arrows, the D-pad, the stick, A / Space, B / START / Esc; a button held across frames is one press */
    {
        controls_input_t a, b;
        memset(&a, 0, sizeof(a)); memset(&b, 0, sizeof(b));
        oi_reader_in_t in;
        outpost_reader_input(&a, &b, &in); CHECK(in.move == 0.0f && !in.toggle && !in.close);
        a.pad = 1u << PAD_DDOWN; outpost_reader_input(&a, &b, &in); CHECK(in.move == 1.0f);
        a.pad = 1u << PAD_DUP; outpost_reader_input(&a, &b, &in); CHECK(in.move == -1.0f);
        memset(&a, 0, sizeof(a)); a.ly = -128; outpost_reader_input(&a, &b, &in); CHECK(in.move <= -0.99f);   /* the stick: up is negative */
        a.ly = 127; outpost_reader_input(&a, &b, &in); CHECK(in.move >= 0.99f);
        a.ly = 20; outpost_reader_input(&a, &b, &in); CHECK(in.move == 0.0f);   /* inside the menus' dead zone (48 of 127): nothing */
        a.ly = 48; outpost_reader_input(&a, &b, &in); CHECK(in.move == 0.0f);
        a.ly = 49; outpost_reader_input(&a, &b, &in); CHECK(in.move > 0.0f && in.move < 0.02f);   /* past it the speed grows from 0, no jump */
        a.ly = 88; outpost_reader_input(&a, &b, &in); CHECK(fabsf(in.move - 40.0f / 79.0f) < 1e-5f);   /* proportional: half way between the dead zone and full */
        a.ly = -88; outpost_reader_input(&a, &b, &in); CHECK(fabsf(in.move + 40.0f / 79.0f) < 1e-5f);
        CHECK(OI_STICK_DEAD_RAW == 48 && OI_READ_SPEED == 15.0f && OI_MANUAL_SPEED == 150.0f);   /* 12 px/s * 1.25 = 15; the dead zone is menu.c MENU_STICK_DEAD */
        /* the right stick: only on a pad that has a second stick, measured from where it rests; the larger deflection of the two wins */
        memset(&a, 0, sizeof(a)); a.ry = 127; outpost_reader_input(&a, &b, &in); CHECK(in.move == 0.0f);   /* a one-stick pad: its ry is nothing */
        a.second_stick = 1; outpost_reader_input(&a, &b, &in); CHECK(in.move >= 0.99f);
        a.ry = -128; outpost_reader_input(&a, &b, &in); CHECK(in.move <= -0.99f);
        a.ry = 10; a.ry_rest = 10; outpost_reader_input(&a, &b, &in); CHECK(in.move == 0.0f);   /* at rest */
        a.ry = 127; a.ry_rest = 127; outpost_reader_input(&a, &b, &in); CHECK(in.move == 0.0f);   /* an axis that rests at an edge never scrolls (menu_pad_input's rule) */
        a.ry = 100; a.ry_rest = 0; a.ly = -128; outpost_reader_input(&a, &b, &in); CHECK(in.move <= -0.99f);   /* both: the larger wins */
        a.ly = 0; a.ry = 108; outpost_reader_input(&a, &b, &in); CHECK(fabsf(in.move - 60.0f / 79.0f) < 1e-5f);
        a.pad = 1u << PAD_DUP; outpost_reader_input(&a, &b, &in); CHECK(in.move == -1.0f);   /* the D-pad is full speed, on every scheme */
        /* hold = repeat: the same held direction moves every frame at a fixed speed, and the auto-scroll stays off until A */
        {
            oi_reader_t rr; oi_reader_in_t held = { 1.0f, 0, 0 }, none = { 0, 0, 0 }, press = { 0, 1, 0 };
            outpost_reader_init(&rr, &outpost_docs[0]);
            for (int i = 0; i < 30; i++) outpost_reader_update(&rr, 1.0f / 60.0f, &held);
            CHECK(!rr.auto_on && fabsf(rr.y - (OI_READ_START + OI_MANUAL_SPEED * 0.5f)) < 0.01f);
            outpost_reader_update(&rr, 1.0f, &none); CHECK(fabsf(rr.y - (OI_READ_START + OI_MANUAL_SPEED * 0.5f)) < 0.01f);   /* released: it stays paused */
            outpost_reader_update(&rr, 0.0f, &press); CHECK(rr.auto_on);
            const float y0 = rr.y; outpost_reader_update(&rr, 2.0f, &none); CHECK(fabsf(rr.y - (y0 + 2.0f * OI_READ_SPEED)) < 0.001f);
        }
        memset(&a, 0, sizeof(a)); a.keys[0x52 >> 3] |= (uint8_t)(1u << (0x52 & 7)); outpost_reader_input(&a, &b, &in); CHECK(in.move == -1.0f);
        memset(&a, 0, sizeof(a)); a.keys[0x51 >> 3] |= (uint8_t)(1u << (0x51 & 7)); outpost_reader_input(&a, &b, &in); CHECK(in.move == 1.0f);
        memset(&a, 0, sizeof(a)); a.pad = 1u << PAD_A; outpost_reader_input(&a, &b, &in); CHECK(in.toggle && !in.close);
        b = a; outpost_reader_input(&a, &b, &in); CHECK(!in.toggle);   /* held: no second press */
        memset(&a, 0, sizeof(a)); memset(&b, 0, sizeof(b)); a.keys[0x2c >> 3] |= (uint8_t)(1u << (0x2c & 7)); outpost_reader_input(&a, &b, &in); CHECK(in.toggle);
        memset(&a, 0, sizeof(a)); a.pad = 1u << PAD_B; outpost_reader_input(&a, &b, &in); CHECK(in.close && !in.toggle);
        memset(&a, 0, sizeof(a)); a.start = 1; outpost_reader_input(&a, &b, &in); CHECK(in.close);
        memset(&a, 0, sizeof(a)); a.keys[0x29 >> 3] |= (uint8_t)(1u << (0x29 & 7)); outpost_reader_input(&a, &b, &in); CHECK(in.close);
    }

    if (failures) { printf("outpost_intro_test: %d failures\n", failures); return 1; }
    printf("outpost_intro_test: ok\n");
    return 0;
}
