/* tests/firefight_report_test <fonts.pak>: src/firefight_report.h (FIREFIGHT's CARNAGE REPORT): the counters, the derived values and the screen with the real fonts
 * (a recording sink): every text inside its panel, no "..." cut, the rows present, no texture (only rects and text). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "firefight_report.h"
#include "outpost_persona.h"   /* opx_people[]: every OUTPOST callsign the players table can show */

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

typedef struct { int x, y, w, h; uint32_t argb; } rect_t;
typedef struct { mw_font_t font; int x, base, pct, width; char text[96]; uint32_t argb; } text_t;
static rect_t rects[256]; static int rect_count;
static text_t texts[160]; static int text_count;
static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };
static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; if (rect_count < 256) rects[rect_count++] = (rect_t){ x, y, w, h, argb }; }
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void rec_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)u;
    if (text_count < 160) { text_t *t = &texts[text_count++]; t->font = f; t->x = x; t->base = b; t->pct = pct; t->argb = argb; t->width = rec_width(NULL, f, s, pct); snprintf(t->text, sizeof(t->text), "%s", s); }
}
static const mw_sink_t sink = { NULL, rec_rect, rec_text, rec_width, NULL, NULL, NULL, NULL };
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
                  && find("MULTIKILLS") && find("BEST CHAIN") && find("ACCURACY") && find("DAMAGE TAKEN") && find("TOP WEAPON") && find("FAVOURITE"));
            CHECK(find(victory ? "RUN SUMMARY    PURGATORY    COVENANT    1H 0B    VICTORY" : "RUN SUMMARY    PURGATORY    COVENANT    1H 0B    GAME OVER"));
            CHECK(!find("NEW HIGH SCORE  #0") && (k == 0) == (find("NEW HIGH SCORE  #10") != NULL));
            if (k == 0) {
                CHECK(find("4000000000") && find("1092:15") && find("255 ENDLESS") && find("65 %") && find("123456"));
                CHECK(find(ffr_weapon_names[1]) && find(ffr_weapon_names[5]) && find("PISTOL") == NULL);   /* the top weapon by kills (1) and the favourite by shots (5, the later of the tie) */
            }
            if (k == 1) CHECK(find("NONE") && find("0:00") && !find(ffr_weapon_names[1]));
            if (k == 2) CHECK(find("NONE") && find(ffr_weapon_names[5]));   /* kills of no weapon: no top weapon, the favourite stays */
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
    /* the players table: the human + 3 bots, ranked by kills, the bots' kills taken off the human's */
    ffrep_t team = sample();
    team.bots = 3; team.humans = 1; team.kills = 95;
    for (int i = 0; i < 20; i++) ffrep_on_bot_kill(&team, 0);
    for (int i = 0; i < 50; i++) ffrep_on_bot_kill(&team, 1);
    for (int i = 0; i < 5; i++) ffrep_on_bot_kill(&team, 2);
    ffrep_on_down(&team, 0); ffrep_on_down(&team, 3); ffrep_on_down(&team, 3); ffrep_on_down(&team, 9);
    ffrep_player_t pl[1 + FFB_BOTS];
    CHECK(ffrep_players(&team, pl) == 4);
    CHECK(pl[0].who == 2 && pl[0].kills == 50 && pl[1].who == 0 && pl[1].kills == 20 && pl[2].who == 1 && pl[2].kills == 20 && pl[3].who == 3 && pl[3].kills == 5);
    CHECK(pl[1].has_score && !pl[0].has_score && pl[1].downs == 1 && pl[3].downs == 2);
    CHECK(team.downs[0] == 1 && team.downs[3] == 2);   /* who 9 is no player */
    ffrep_t solo = sample();
    CHECK(ffrep_players(&solo, pl) == 1 && pl[0].kills == solo.kills);

    /* the chat box: every canned line fits; part full, over full (the oldest fall off the top, the newest at the bottom) */
    static ffc_t chat;
    ffc_init(&chat, 7, 3);
    rect_count = text_count = 0;
    ffrep_draw_full(&sink, &team, "PURGATORY", "COVENANT", 0, FFREP_NO_STRIP | FFREP_NO_SCRIM, &chat);
    CHECK(find("CHAT LOG") && find("PLAYER") && find("DOWNS") && find("CHIEF") && find("REEF") && find("KILN") && find("QUILL"));
    int widest = 0, lines = 0;
    for (int b = 0; b < FFB_BOTS; b++)
        for (int sit = 0; sit < FFC_S_COUNT; sit++)
            for (int v = 0; v < FFB_VARIANTS; v++) {
                const char *line = ffb_say[b][sit][v];
                if (!line || !line[0]) continue;
                char head[16];
                snprintf(head, sizeof(head), "%s:", ffb_people[b].name);
                const int w = rec_width(NULL, MW_FONT_SMALL, head, 100) + 6 + rec_width(NULL, MW_FONT_SMALL, line, 100);
                if (w > widest) widest = w;
                lines++;
            }
    CHECK(lines == 1002 && widest > 0 && widest <= FFREP_CHAT_W - 16);
    char name[24];
    for (int i = 0; i < 30; i++) {
        snprintf(name, sizeof(name), "LINE NUMBER %02d", i);
        ffc_push(&chat, i % 4, name);
        rect_count = text_count = 0;
        ffrep_draw_full(&sink, &team, "PURGATORY", "COVENANT", 0, FFREP_NO_STRIP | FFREP_NO_SCRIM, &chat);
        const int shown = i + 1 < FFREP_CHAT_LINES ? i + 1 : FFREP_CHAT_LINES;
        int found = 0, prev_base = -1, last_base = 0;
        for (int k = 0; k < text_count; k++) {
            if (strncmp(texts[k].text, "LINE NUMBER ", 12)) continue;
            found++;
            CHECK(texts[k].base > prev_base);   /* top to bottom in arrival order */
            prev_base = last_base = texts[k].base;
            CHECK(texts[k].x >= FFREP_CHAT_X && texts[k].x + texts[k].width <= FFREP_CHAT_X + FFREP_CHAT_W && texts[k].base <= FFREP_BOTTOM - 4);
        }
        CHECK(found == shown);
        char newest[24], oldest[24];
        snprintf(newest, sizeof(newest), "LINE NUMBER %02d", i);
        snprintf(oldest, sizeof(oldest), "LINE NUMBER %02d", i + 1 > FFREP_CHAT_LINES ? i + 1 - FFREP_CHAT_LINES : 0);
        CHECK(find(newest) && find(oldest) && find(newest)->base == last_base);
        if (i >= FFREP_CHAT_LINES) { snprintf(oldest, sizeof(oldest), "LINE NUMBER %02d", i - FFREP_CHAT_LINES); CHECK(find(oldest) == NULL); }
    }
    {   /* the name carries the speaker's colour; a long typed line shrinks into the box */
        static ffc_t c2;
        ffc_init(&c2, 1, 3);
        ffc_push(&c2, 1, "A");
        ffc_push(&c2, 0, "THIS IS A VERY LONG LINE THE PLAYER TYPED ON THE KEYBOARD AND IT GOES ON AND ON AND ON");
        rect_count = text_count = 0;
        ffrep_draw_full(&sink, &team, "PURGATORY", "COVENANT", 0, FFREP_NO_STRIP | FFREP_NO_SCRIM, &c2);
        int coloured = 0;
        for (int k = 0; k < text_count; k++) {
            if (!strcmp(texts[k].text, "REEF:") && texts[k].argb == ffb_people[0].argb) coloured = 1;
            if (!strncmp(texts[k].text, "THIS IS A VERY", 14)) CHECK(texts[k].x + texts[k].width <= FFREP_CHAT_X + FFREP_CHAT_W);
        }
        CHECK(coloured);
        /* OUTPOST: the player's TAG replaces CHIEF in the players table and the chat box */
        ffc_set_player(&c2, "XYZ", 0);
        rect_count = text_count = 0;
        ffrep_draw_full(&sink, &team, "PURGATORY", "COVENANT", 0, FFREP_NO_STRIP | FFREP_NO_SCRIM, &c2);
        CHECK(find("XYZ") != NULL && find("XYZ:") != NULL && find("CHIEF") == NULL && find("CHIEF:") == NULL);
        rect_count = text_count = 0;
        ffrep_draw_full(&sink, &team, "PURGATORY", "COVENANT", 0, FFREP_NO_STRIP | FFREP_NO_SCRIM, NULL);
        CHECK(find("CHIEF") != NULL);   /* no chat: the campaign name */
    }
    /* 4 players and a full box, with and without the strip (4:3 and 768 x 480 share the 640 x 480 menu space): inside the cards, nothing at the strip's rows when it is off */
    for (int strip = 0; strip < 2; strip++) {
        rect_count = text_count = 0;
        ffrep_draw_full(&sink, &team, "PURGATORY", "COVENANT", 1, strip ? 0 : FFREP_NO_STRIP, &chat);
        for (int k = 0; k < text_count; k++) {
            CHECK(strstr(texts[k].text, "...") == NULL);
            if (texts[k].base > 164 && texts[k].base < 404) CHECK(texts[k].x >= FFREP_X && texts[k].x + texts[k].width <= FFREP_R + 4);
            if (!strip && texts[k].font != MW_FONT_HEADER) CHECK(texts[k].base < 404);
        }
        for (int k = 0; k < rect_count; k++) CHECK(rects[k].x + rects[k].w <= 640 && rects[k].y + rects[k].h <= 480);
    }
    /* The players table name column (firefight_report.h: mw_text_fit width 62, floor 70 %): every name it can show fits without "..." in the Halo fonts. The column shows the CALLSIGN
     * (ffc_who_name_c: REEF, KILN, QUILL, an OUTPOST companion's callsign, the player's TAG of 4 at most, SPARTAN), never the full name ("Sorrel Aldana" is 91 px, 63 at 70 %: chat only).
     * Longest callsign today MOTHBALL: 76 px at 100 %, 62 px at 81 % (Saira 60 px unshrunk). */
    {
        const char *extra[] = { "CHIEF", "SPARTAN", "YOU", "WWWW", "0000", "MMMM" };
        for (unsigned i = 0; i < OPX_BOTS + sizeof(extra) / sizeof(extra[0]); i++) {
            const char *name = i < OPX_BOTS ? opx_people[i].callsign : extra[i - OPX_BOTS];
            text_count = 0;
            mw_text_fit(&sink, MW_FONT_SMALL, 64, 200, name, MW_WHITE, 62, 100, 70, 0);
            CHECK(text_count == 1 && strstr(texts[0].text, "...") == NULL && texts[0].width <= 62);
        }
        for (int who = 1; who <= 3; who++) {
            text_count = 0;
            mw_text_fit(&sink, MW_FONT_SMALL, 64, 200, ffc_who_name(who), MW_WHITE, 62, 100, 70, 0);
            CHECK(text_count == 1 && strstr(texts[0].text, "...") == NULL && texts[0].width <= 62);
        }
    }
    if (failures) { printf("firefight_report_test: %d failures\n", failures); return 1; }
    printf("firefight_report_test: ok\n");
    return 0;
}
