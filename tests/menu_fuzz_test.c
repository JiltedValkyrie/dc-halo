/* Menu fuzz (Junior, QA): seeded button mash through menu_update on the real menu.c, no crash, every cursor in range, and B always finds the way out.
 * Not a gameplay test: it holds the menu state machine to its own bounds (menu.h row counts) and to "a player can always back out". A failing seed prints
 * its number and the page trail so the run replays. Options: argv[1] seeds (default 200), argv[2] presses per seed (default 600). */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "campaign.h"
#include "map.h"

/* The menus branch (F-MENU-REDO 3b) has other pages and rows: build it with -DMENU_FUZZ_3B -DMENU_LAST_PAGE=<its last page enum> */
#ifndef MENU_LAST_PAGE
#define MENU_LAST_PAGE PAGE_OP_FIELDOPS
#endif
#ifdef MENU_FUZZ_3B
#define FUZZ_VIDEO_TABS (menu_dev_image ? VIDEO_TABS_ALL : VIDEO_TABS)
#else
#define FUZZ_VIDEO_TABS video_tab_count()
#endif

static uint64_t now_ms;
static uint32_t rng;
static unsigned next_rand(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

static int trail[64], trail_n;
static unsigned long visits[64];   /* presses that ended on each page (coverage) */
static void note(const menu_t *m) {
    if ((unsigned)m->page < 64) visits[m->page]++;
    if (trail_n == 0 || trail[(trail_n - 1) & 63] != (int)m->page) trail[trail_n++ & 63] = (int)m->page;
}

static int check(const menu_t *m, const char **why) {
    if ((int)m->page < PAGE_TITLE || (int)m->page > MENU_LAST_PAGE) { *why = "page out of range"; return 0; }
    if (m->main_row < 0 || m->main_row >= menu_main_rows(m)) { *why = "main_row out of range"; return 0; }
    if (m->settings_row < 0 || m->settings_row >= menu_settings_rows(m)) { *why = "settings_row out of range"; return 0; }
    if (m->video_tab < 0 || m->video_tab >= FUZZ_VIDEO_TABS) { *why = "video_tab out of range"; return 0; }
    if (m->video_row < 0 || m->video_row >= video_tab_row_count[m->video_tab]) { *why = "video_row out of range"; return 0; }
#ifdef MENU_FUZZ_3B
    if (m->audio_row < 0 || m->audio_row >= AUDIO_ROWS) { *why = "audio_row out of range"; return 0; }
    if (m->console_row < 0 || m->console_row >= CONSOLE_ROWS) { *why = "console_row out of range"; return 0; }
    if (m->defaults_choice < 0 || m->defaults_choice > 1) { *why = "defaults_choice out of range"; return 0; }
#endif
    if (m->pause_row < 0 || m->pause_row >= PAUSE_ROWS) { *why = "pause_row out of range"; return 0; }
    if (m->op_row < 0 || m->op_row >= OP_ROWS) { *why = "op_row out of range"; return 0; }
    if (m->ff_row < 0 || m->ff_row >= MENU_FF_ROWS) { *why = "ff_row out of range"; return 0; }
    if (m->base_row < 0 || m->base_row >= BASE_ROWS) { *why = "base_row out of range"; return 0; }
    if (m->profile_row < 0 || m->profile_row >= PROFILE_ROWS) { *why = "profile_row out of range"; return 0; }
    return 1;
}

/* one press as the pad delivers it: released, then held for a frame */
static menu_sound_t press(menu_t *m, unsigned keys) {
    menu_update(m, 0, now_ms += 20);
    menu_sound_t s = menu_update(m, keys, now_ms += 20);
    m->launch_level = 0;    /* main.c consumes the launch request */
    m->remap_capture = 0;   /* main.c / level.c would end the wait for a binding */
    return s;
}

static int run_seed(unsigned seed, int presses, int config) {
    menu_t m;
    const char *why = "";
    rng = seed * 2654435761u + 12345u;
    if (!rng) rng = 1;
    trail_n = 0;
    now_ms = 1000;
    menu_init(&m);
    m.campaign_active = config & 1;
    m.unlocks = (config & 2) ? ~0 : 0;
    menu_dev_image = (config & 4) != 0;
    menu_sanitize(&m);
    for (int i = 0; i < presses; i++) {
        static const unsigned pool[] = { INPUT_UP, INPUT_DOWN, INPUT_LEFT, INPUT_RIGHT, INPUT_ACCEPT, INPUT_BACK, INPUT_TAB_PREV, INPUT_TAB_NEXT,
                                         INPUT_ACCEPT, INPUT_BACK, INPUT_UP | INPUT_ACCEPT, INPUT_LEFT | INPUT_DOWN };
        press(&m, pool[next_rand() % (sizeof(pool) / sizeof(pool[0]))]);
        note(&m);
        if (!check(&m, &why)) {
            printf("menu_fuzz FAIL seed %u config %d press %d: %s (page %d)\n  trail:", seed, config, i, why, (int)m.page);
            for (int k = trail_n > 16 ? trail_n - 16 : 0; k < trail_n; k++) printf(" %d", trail[k & 63]);
            printf("\n");
            return 0;
        }
    }
    /* the way out: B (never the other buttons) reaches the title or the main menu, or starts a level, inside 80 presses */
    for (int i = 0; i < 80; i++) {
        if (m.page == PAGE_TITLE || m.page == PAGE_MAIN) return 1;
        menu_update(&m, 0, now_ms += 20);
        menu_update(&m, INPUT_BACK, now_ms += 20);
        const int left = m.launch_level;
        m.launch_level = 0;
        m.remap_capture = 0;
        if (left) return 1;
        note(&m);
    }
    printf("menu_fuzz FAIL seed %u config %d: B does not leave page %d in 80 presses\n  trail:", seed, config, (int)m.page);
    for (int k = trail_n > 16 ? trail_n - 16 : 0; k < trail_n; k++) printf(" %d", trail[k & 63]);
    printf("\n");
    return 0;
}

int main(int argc, char **argv) {
    const int seeds = argc > 1 ? atoi(argv[1]) : 200;
    const int presses = argc > 2 ? atoi(argv[2]) : 600;
    int bad = 0, runs = 0;
    for (int config = 0; config < 8; config++)
        for (int s = 1; s <= seeds; s++) {
            runs++;
            if (!run_seed((unsigned)s, presses, config)) { bad++; if (bad >= 8) goto done; }
        }
done:
    {
        int pages = 0;
        for (int p = PAGE_TITLE; p <= MENU_LAST_PAGE; p++) pages += visits[p] != 0;
        printf("menu_fuzz: %d of %d pages visited\n", pages, MENU_LAST_PAGE + 1);
        if (pages < 14) bad++;   /* a fuzz that never leaves the top is not testing the menu */
    }
    printf("menu_fuzz: %d runs, %d failures\n", runs, bad);
    return bad ? 1 : 0;
}
