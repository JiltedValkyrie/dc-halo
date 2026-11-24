/* tests/profile_pages_test <fonts.pak>: the ACHIEVEMENTS and SKULLS pages (GitHub #23 / #33, Gouache's final look) on the real menu and draw code. The rows are the SHIPPED set only (Bandanna, Mythic, Boom, Famine),
 * an unfound skull shows ? and the cursor skips it, a found one flips ON / OFF, any skull ON says "Skulls on, achievements off.", leaving the SKULLS page arms ONE write and the SAVING corner shows for it, and
 * nothing is earned while a skull is ON (profile_may_earn; retail MCC, Lead 2026-11-06) except a find. */
#include <stdio.h>
#include <string.h>
#include "font.h"
#include "menu.h"
#include "menu_draw.h"
#include "profile.h"

static void dump_shown(void);
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "profile_pages check failed at line %d: %s\n", __LINE__, #c); dump_shown(); return 2; } } while (0)

static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };
typedef struct { char text[200]; } shown_t;
static shown_t shown[256];
static int shown_n;
static void s_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; (void)x; (void)y; (void)w; (void)h; (void)argb; }
static int s_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void s_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)u; (void)f; (void)x; (void)b; (void)argb; (void)pct;
    if (shown_n < 256) snprintf(shown[shown_n++].text, sizeof(shown[0].text), "%s", s);
}
static const char *section_name(unsigned s) { return s ? "FINAL" : "BEGINNING"; }
static void draw(const menu_t *m, uint64_t now) {
    mw_sink_t sink = { NULL, s_rect, s_text, s_width, NULL, NULL, NULL, NULL };
    menu_draw_info_t info = { 1, 0, 0, 1, 1, 0, now, "v0.55 b1", "", section_name, 0 };
    shown_n = 0;
    menu_draw_page(&sink, m, &info);
}
static void dump_shown(void) { for (int i = 0; i < shown_n; i++) fprintf(stderr, "  [%s]\n", shown[i].text); }
static int press(menu_t *m, uint32_t input, uint64_t now) { menu_update(m, 0, now - 1); return menu_update(m, input, now); }   /* release first: a held button is no new press */
static int exact(const char *text) {
    int n = 0;
    for (int i = 0; i < shown_n; i++) if (!strcmp(shown[i].text, text)) n++;
    return n;
}
static int count(const char *needle) {
    int n = 0;
    for (int i = 0; i < shown_n; i++) if (strstr(shown[i].text, needle)) n++;
    return n;
}

int main(int argc, char **argv) {
    if (argc < 2 || font_load(argv[1]) != 0) { fprintf(stderr, "usage: profile_pages_test fonts.pak\n"); return 2; }
    static menu_t m;
    menu_init(&m);
    memset(&profile, 0, sizeof(profile));
    profile.newest_slot = PRF_NO_FILE;
    uint64_t now = 1000;

    /* the shipped set: no egg (none has its behaviour yet), 10 missions + Finish + 4 difficulties + 7 skulls (Spoils joined 2026-11-24) + Headhunter + Time Paradox + It's Thinking + Two Heads are Better than One = 26 rows, 480 points */
    CHECK(PRF_SKULL_SHIPPED == 0x7Fu && profile_skull_rows() == 7 && profile_shown_count() == 26 && PRF_EGG_SHIPPED == 0u);
    CHECK(profile_ach_at(0) == (int)PRF_A_MISSION0 && profile_ach_at(23) == (int)PRF_A_PARADOX && profile_ach_at(24) == (int)PRF_A_THINKING && profile_ach_at(25) == (int)PRF_A_TWOHEADS && profile_ach_at(26) == -1);   /* original table numbering: the mission rows start at bit 5 */
    { unsigned points = 0; for (unsigned r = 0; r < profile_shown_count(); r++) points += profile_ach_points((unsigned)profile_ach_at(r)); CHECK(points == 480u); }
    CHECK(profile_skull_at(0) == 0 && profile_skull_at(1) == 1 && profile_skull_at(2) == 2 && profile_skull_at(3) == 3 && profile_skull_at(4) == 4 && profile_skull_at(5) == 5 && profile_skull_at(6) == 6 && profile_skull_at(7) == -1);
    CHECK(!strcmp(profile_skull_name(0), "Bandanna") && !strcmp(profile_skull_name(2), "Spoils") && !strcmp(profile_skull_name(3), "Mythic") && !strcmp(profile_skull_name(4), "Boom") && !strcmp(profile_skull_name(5), "Famine") && !strcmp(profile_skull_name(1), "Grunt Birthday Party") && !strcmp(profile_skull_name(6), "Pi\xf1" "ata"));

    /* EXTRAS opens both pages */
    m.page = PAGE_EXTRAS; m.extras_row = EXTRAS_ACHIEVE;
    CHECK(press(&m, INPUT_ACCEPT, now += 20) == MENU_ACCEPT && m.page == PAGE_ACHIEVEMENTS);
    draw(&m, now);
    CHECK(count("ACHIEVEMENTS") >= 1 && count("0 OF 26") == 1 && count("DONE") == 0 && exact("Megg") == 0 && exact("Pillar of Autumn") == 0 && count("???") >= 1 && count("Escape the Pillar of Autumn.") == 1);   /* #49: a locked row is ??? and its note says what it asks */
    profile.p.ach = (1u << PRF_A_EGG0) | (1u << PRF_A_MISSION0) | (1u << (PRF_A_MISSION0 + 1));
    draw(&m, now);
    CHECK(count("2 OF 26") == 1 && count("DONE") == 2 && exact("Pillar of Autumn") == 1 && exact("Halo") == 1);   /* an egg bit in the file is kept but is no row and no count */
    {   /* walk the cursor down the whole list: the page scrolls, every shipped row is drawn once (all seven skulls, Spoils since 2026-11-24) */
        int bandanna = 0, mythic = 0, boom = 0, famine = 0, headhunter = 0, thinking = 0, spoils = 0, pinata = 0, grunt = 0, paradox = 0, twoheads = 0;
        const uint32_t kept = profile.p.ach;
        profile.p.ach = PRF_SHOWN_MASK;   /* every row earned: the names show (a locked row is ???) */
        for (int i = 0; i < 26; i++) {
            draw(&m, now);
            for (int k = 0; k < shown_n; k++) {
                const char *t = shown[k].text;
                bandanna |= !strcmp(t, "Bandanna"); mythic |= !strcmp(t, "Mythic"); boom |= !strcmp(t, "Boom"); famine |= !strcmp(t, "Famine");
                headhunter |= !strcmp(t, "Headhunter"); thinking |= !strcmp(t, "It's Thinking"); twoheads |= !strcmp(t, "Two Heads are Better than One"); paradox |= !strcmp(t, "Time Paradox");
                spoils |= !strcmp(t, "Spoils"); pinata |= strstr(t, "ata") && strstr(t, "Pi\xf1"); grunt |= !strcmp(t, "Grunt Birthday Party");
            }
            press(&m, INPUT_DOWN, now += 400);
        }
        CHECK(bandanna && mythic && boom && famine && headhunter && thinking && spoils && pinata && grunt && paradox && twoheads);
        profile.p.ach = kept;
    }
    for (int i = 0; i < 30; i++) press(&m, INPUT_DOWN, now += 400);   /* wraps and never leaves the page */
    CHECK(m.page == PAGE_ACHIEVEMENTS && m.ach_row < 25);
    CHECK(press(&m, INPUT_BACK, now += 400) == MENU_BACK && m.page == PAGE_EXTRAS);

    /* SKULLS: nothing found: ? x7, no ON / OFF, no note, A does nothing */
    m.extras_row = EXTRAS_SKULLS;
    CHECK(press(&m, INPUT_ACCEPT, now += 400) == MENU_ACCEPT && m.page == PAGE_SKULLS);
    draw(&m, now);
    CHECK(count("SKULLS") >= 1 && count("0 OF 7") == 1 && count("?") == 7 && count("ON") == 0 && count("OFF") == 0 && count("achievements off") == 0);
    CHECK(press(&m, INPUT_ACCEPT, now += 400) == MENU_SILENT && profile.p.skulls_selected == 0 && !profile.select_dirty);

    /* Bandanna and Boom found: the cursor rests on Bandanna, DOWN skips the unfound Grunt Birthday Party, Spoils and Mythic to Boom, A flips it */
    profile.p.skulls_found = (1u << 0) | (1u << 4);
    m.page = PAGE_EXTRAS; m.extras_row = EXTRAS_SKULLS;
    press(&m, INPUT_ACCEPT, now += 400);
    CHECK(m.page == PAGE_SKULLS && m.skull_row == 0);
    draw(&m, now);
    CHECK(count("Bandanna") == 1 && count("Boom") == 1 && count("Mythic") == 0 && count("Famine") == 0 && count("Grunt Birthday") == 0 && count("?") == 5 && count("OFF") == 2 && count("2 OF 7") == 1);
    CHECK(profile_may_earn());
    press(&m, INPUT_DOWN, now += 400);
    CHECK(m.skull_row == 4);   /* Boom */
    CHECK(press(&m, INPUT_ACCEPT, now += 400) == MENU_ACCEPT && profile.p.skulls_selected == (1u << 4) && !profile.select_dirty && !profile.dirty && !profile.write_pending);   /* #119: session only, nothing to write */
    draw(&m, now);
    CHECK(count("achievements off") == 1 && count("ON") >= 1);
    CHECK(!profile_may_earn());   /* a skull is ON: no achievement is earned */
    {   /* ... and the earning calls refuse, a find still works */
        prf_state_t before = profile;
        CHECK(prf_unlock(&profile, profile_may_earn(), PRF_A_EGG0 + 1) == 0 && profile.p.ach == before.p.ach);
        CHECK(prf_finish(&profile, profile_may_earn(), 2) == 0 && profile.p.wins[2] == 0);
        CHECK(prf_find(&profile, 1, 5) == 1 && (profile.p.skulls_found >> 5 & 1u) && (profile.p.ach >> (PRF_A_SKULL0 + 5) & 1u));
        profile.p.ach = before.p.ach; profile.p.skulls_found = before.p.skulls_found; profile.write_pending = 0; profile.toast_n = 0; profile.dirty = 0;
    }
    CHECK(press(&m, INPUT_ACCEPT, now += 400) == MENU_ACCEPT && profile.p.skulls_selected == 0);   /* off again */
    press(&m, INPUT_ACCEPT, now += 400);
    CHECK(profile.p.skulls_selected == (1u << 4));

    {   /* #119: a cosmetic skull (Grunt Birthday Party) never stops an achievement and shows no "achievements off"; a gameplay skull still does */
        const uint32_t found = profile.p.skulls_found, sel = profile.p.skulls_selected;
        profile.p.skulls_found |= 1u << 1; profile.p.skulls_selected = 1u << 1;
        CHECK(profile_may_earn());
        draw(&m, now);
        CHECK(count("achievements off") == 0);
        profile.p.skulls_selected = (1u << 1) | (1u << 4);
        CHECK(!profile_may_earn());
        draw(&m, now);
        CHECK(count("achievements off") == 1);
        profile.p.skulls_found = found; profile.p.skulls_selected = sel;
    }
    /* #119: leaving the page writes nothing (the selection is session only): no SAVING corner, the page closes at once */
    CHECK(press(&m, INPUT_BACK, now += 400) == MENU_BACK && m.page == PAGE_EXTRAS && !profile.write_pending && !profile.saving_drawn);
    draw(&m, now);
    CHECK(count("SAVING") == 0);
    {   /* #473 HEAD START: the last row of the page, faint with no value until Headhunter is earned (the cursor skips it), then ON / OFF, session only (never packed or written) */
        const prf_t kept = profile.p;
        profile.head_start = 0;
        profile.p.skulls_selected = 0;   /* an earlier step left Boom ON */
        profile.p.ach &= ~(1u << PRF_A_HEADHUNTER);
        profile.p.skulls_found = PRF_SKULL_SHIPPED;
        m.page = PAGE_SKULLS; m.skull_row = 6;   /* the last skull row */
        draw(&m, now);
        CHECK(count("HEAD START") == 1 && count("Begin each campaign level") == 0 && !profile_head_start_unlocked() && !profile_head_start_on());
        CHECK(press(&m, INPUT_DOWN, now += 400) == MENU_MOVE && m.skull_row == 0);   /* locked: the cursor wraps past it */
        m.skull_row = 7;   /* even if it got there */
        CHECK(press(&m, INPUT_ACCEPT, now += 400) == MENU_SILENT && !profile.head_start);
        profile.head_start = 1;
        CHECK(!profile_head_start_on());   /* a stale ON without Headhunter does nothing */
        profile.head_start = 0;
        profile.p.ach |= 1u << PRF_A_HEADHUNTER;
        m.skull_row = 6;
        CHECK(press(&m, INPUT_DOWN, now += 400) == MENU_MOVE && m.skull_row == 7);
        draw(&m, now);
        CHECK(count("HEAD START") == 1);
        CHECK(count("Begin each campaign level holding the") == 1 && count("Boom skull.") == 1);   /* the note wraps at the card width */
        CHECK(profile_head_start_unlocked() && !profile_head_start_on());
        CHECK(press(&m, INPUT_ACCEPT, now += 400) == MENU_ACCEPT && profile.head_start == 1 && profile_head_start_on());
        CHECK(!profile.select_dirty && !profile.dirty && !profile.write_pending && profile.p.skulls_selected == 0u && profile_may_earn());   /* session only; no skull selected, achievements stay on */
        CHECK(press(&m, INPUT_RIGHT, now += 400) == MENU_ACCEPT && profile.head_start == 0);
        CHECK(press(&m, INPUT_LEFT, now += 400) == MENU_ACCEPT && profile.head_start == 1);
        CHECK(press(&m, INPUT_DOWN, now += 400) == MENU_MOVE && m.skull_row == 0);   /* wraps to the first skull */
        CHECK(press(&m, INPUT_UP, now += 400) == MENU_MOVE && m.skull_row == 7);
        profile.head_start = 0;
        profile.p = kept;
        press(&m, INPUT_BACK, now += 400);
    }
    {   /* a locked profile (a DEBUG row was used) still turns a skull OFF from the page */
        profile.debug_cheating = 1;
        m.page = PAGE_SKULLS; m.skull_row = 4;
        CHECK(press(&m, INPUT_ACCEPT, now += 400) == MENU_ACCEPT && profile.p.skulls_selected == 0);
        CHECK(press(&m, INPUT_ACCEPT, now += 400) == MENU_ACCEPT && profile.p.skulls_selected == 0);   /* ... never ON */
        profile.debug_cheating = 0;
    }

    puts("profile_pages: ok");
    return 0;
}
