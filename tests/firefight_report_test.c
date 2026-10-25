/* tests/firefight_report_test <fonts.pak>: src/firefight_report.h (FIREFIGHT's CARNAGE REPORT): the counters, the derived values and the screen with the real fonts
 * (a recording sink): every text inside its panel, no "..." cut, the rows present, no texture (only rects and text). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "firefight_report.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

typedef struct { int x, y, w, h; uint32_t argb; } rect_t;
typedef struct { mw_font_t font; int x, base, pct, width; char text[96]; } text_t;
static rect_t rects[256]; static int rect_count;
static text_t texts[96]; static int text_count;
static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };
static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; if (rect_count < 256) rects[rect_count++] = (rect_t){ x, y, w, h, argb }; }
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void rec_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)u; (void)argb;
    if (text_count < 96) { text_t *t = &texts[text_count++]; t->font = f; t->x = x; t->base = b; t->pct = pct; t->width = rec_width(NULL, f, s, pct); snprintf(t->text, sizeof(t->text), "%s", s); }
}
static const mw_sink_t sink = { NULL, rec_rect, rec_text, rec_width, NULL };
static const text_t *find(const char *s) {
    for (int i = 0; i < text_count; i++) if (!strcmp(texts[i].text, s)) return &texts[i];
    return NULL;
}

static ffrep_t sample(void) {
    ffrep_t r;
    ffrep_reset(&r);
    r.kills = 4321; r.headshots = 1234; r.melee = 99; r.grenade = 77; r.airborne = 5; r.multikills = 321; r.best_chain = 12;
    r.shots_fired = 99999; r.shots_hit = 65432; r.damage_taken = 123456;
    r.shots[0] = 10; r.shots[1] = 900; r.shots[5] = 900; r.shots[7] = 3;
    r.kill_with[1] = 2000; r.kill_with[3] = 1500; r.kill_with[5] = 1; r.kill_with[7] = 800;
    ffrep_finish(&r, 1, 1, 255, 4000000000u, 65535, 1, 1, 9);
    return r;
}

int main(int argc, char **argv) {
    if (argc < 2 || font_load(argv[1]) != 0) { printf("usage: firefight_report_test fonts.pak\n"); return 2; }

    /* the counters */
    ffrep_t r;
    ffrep_reset(&r);
    CHECK(r.rank == -1 && r.kills == 0 && ffrep_accuracy(&r) == 0 && ffrep_favourite(&r) == -1);
    ffrep_on_kill(&r, FF_K_PLAIN | FF_K_HEADSHOT, 1, 1);
    ffrep_on_kill(&r, FF_K_PLAIN | FF_K_MELEE | FF_K_AIRBORNE, 4, 2);   /* a chain of two: one multikill */
    ffrep_on_kill(&r, FF_K_PLAIN | FF_K_GRENADE, 99, 3);                /* a kind that is no weapon of the table: no per-weapon kill */
    ffrep_on_kill(&r, 0, 1, 4);                                         /* not the player's kill: counts as a kill, nothing else */
    ffrep_on_kill(&r, FF_K_PLAIN, 1, 2);                                /* another chain reaching two */
    CHECK(r.kills == 5 && r.headshots == 1 && r.melee == 1 && r.grenade == 1 && r.airborne == 1 && r.multikills == 2 && r.best_chain == 3);
    CHECK(r.kill_with[1] == 2 && r.kill_with[4] == 1);
    for (int i = 0; i < 10; i++) ffrep_on_shot(&r, 1);
    ffrep_on_shot(&r, 99);
    for (int i = 0; i < 4; i++) ffrep_on_hit(&r);
    CHECK(r.shots_fired == 11 && r.shots[1] == 10 && r.shots_hit == 4 && ffrep_accuracy(&r) == 36 && ffrep_favourite(&r) == 1);
    for (int i = 0; i < 50; i++) ffrep_on_hit(&r);
    CHECK(ffrep_accuracy(&r) == 100);   /* a shotgun can hit more than once a shot: capped */
    ffrep_on_pool(&r, 200.0f, 199.4f);   /* 0.6 */
    CHECK(r.damage_taken == 0);
    ffrep_on_pool(&r, 199.4f, 198.6f);   /* 0.8: 1.4 in all */
    CHECK(r.damage_taken == 1);
    ffrep_on_pool(&r, 100.0f, 120.0f);   /* healing is not damage */
    CHECK(r.damage_taken == 1);
    ffrep_on_pool(&r, 120.0f, 20.0f);
    CHECK(r.damage_taken == 101);

    /* top weapons: most kills first, a tie to the later kind, never a weapon with no kill, at most three */
    ffrep_t t;
    ffrep_reset(&t);
    int top[3];
    CHECK(ffrep_top_weapons(&t, top) == 0);
    t.kill_with[2] = 5; t.kill_with[6] = 5; t.kill_with[0] = 7; t.kill_with[3] = 1;
    CHECK(ffrep_top_weapons(&t, top) == 3 && top[0] == 0 && top[1] == 6 && top[2] == 2);
    ffrep_reset(&t);
    t.kill_with[4] = 1;
    CHECK(ffrep_top_weapons(&t, top) == 1 && top[0] == 4);
    t.shots[3] = 5; t.shots[6] = 5;
    CHECK(ffrep_favourite(&t) == 6);

    char text[16];
    ffrep_time_text(0, text, sizeof(text)); CHECK(!strcmp(text, "0:00"));
    ffrep_time_text(65535, text, sizeof(text)); CHECK(!strcmp(text, "1092:15"));
    ffrep_time_text(125, text, sizeof(text)); CHECK(!strcmp(text, "2:05"));

    /* the screen: the worst case numbers, both outcomes, no run at all, a run without a weapon kill */
    const ffrep_t big = sample();
    ffrep_t empty;
    ffrep_reset(&empty);
    ffrep_t nokill = sample();
    memset(nokill.kill_with, 0, sizeof(nokill.kill_with));
    nokill.rank = -1;
    const ffrep_t *runs[3] = { &big, &empty, &nokill };
    for (int k = 0; k < 3; k++)
        for (int victory = 0; victory < 2; victory++) {
            rect_count = text_count = 0;
            ffrep_draw(&sink, runs[k], "PURGATORY", "COVENANT", victory);
            CHECK(text_count > 20 && rect_count > 5);
            for (int i = 0; i < text_count; i++) {
                const text_t *x = &texts[i];
                CHECK(strstr(x->text, "...") == NULL);
                if (x->base > 164 && x->base < 404) {   /* inside the cards */
                    CHECK(x->x >= FFREP_X && x->x + x->width <= FFREP_R + 4);
                    CHECK(x->base <= FFREP_BOTTOM - 6);
                }
                CHECK(x->base <= 460);
            }
            for (int i = 0; i < rect_count; i++) CHECK(rects[i].x >= 0 && rects[i].y >= 0 && rects[i].x + rects[i].w <= 640 && rects[i].y + rects[i].h <= 480);
            CHECK(find("CARNAGE REPORT") && find("WAVE") && find("TIME") && find("SCORE") && find("KILLS") && find("HEADSHOTS") && find("MELEE KILLS") && find("GRENADE KILLS")
                  && find("MULTIKILLS") && find("BEST CHAIN") && find("SHOTS FIRED") && find("SHOTS HIT") && find("ACCURACY") && find("DAMAGE TAKEN") && find("FAVOURITE"));
            CHECK(find(victory ? "RUN SUMMARY    PURGATORY    COVENANT    1H 0B    VICTORY" : "RUN SUMMARY    PURGATORY    COVENANT    1H 0B    GAME OVER"));
            CHECK(!find("NEW HIGH SCORE  #0") && (k == 0) == (find("NEW HIGH SCORE  #10") != NULL));
            if (k == 0) {
                CHECK(find("4000000000") && find("1092:15") && find("255 ENDLESS") && find("65 %") && find("123456"));
                CHECK(find("ASSAULT RIFLE") && find("SHOTGUN") && find("NEEDLER") && !find("PISTOL"));   /* the top three by kills; the shot-only pistol is not there */
            }
            if (k == 1) CHECK(find("NONE") && find("0:00") && !find("ASSAULT RIFLE"));
            if (k == 2) CHECK(find("SHOTGUN") && !find("ASSAULT RIFLE"));   /* kills of no weapon: the list is empty, the favourite stays */
        }
    /* the pause overlay's CARNAGE tab: no help strip, no scrim; the end of run screen keeps both */
    rect_count = text_count = 0;
    ffrep_draw(&sink, &big, "PURGATORY", "COVENANT", 0);
    CHECK(find("CONTINUE") != NULL && rects[0].w == 640 && rects[0].h == 480);
    rect_count = text_count = 0;
    ffrep_draw_ex(&sink, &big, "PURGATORY", "COVENANT", 0, FFREP_NO_STRIP);
    CHECK(find("CONTINUE") == NULL && find("CARNAGE REPORT") && find("FAVOURITE") && rects[0].w == 640);
    for (int i = 0; i < text_count; i++) CHECK(texts[i].base < 404 || texts[i].font == MW_FONT_HEADER);   /* nothing at the strip's rows (y 408 and below) */
    rect_count = text_count = 0;
    ffrep_draw_ex(&sink, &big, "PURGATORY", "COVENANT", 0, FFREP_NO_STRIP | FFREP_NO_SCRIM);
    CHECK(find("CONTINUE") == NULL && !(rects[0].w == 640 && rects[0].h == 480));
    if (failures) { printf("firefight_report_test: %d failures\n", failures); return 1; }
    printf("firefight_report_test: ok\n");
    return 0;
}
