#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "outpost_docs.h"
#include "campaign.h"
#include "map.h"

static uint64_t now;
static menu_sound_t tap(menu_t *m, unsigned key) {
    menu_update(m, 0, now += 20);
    return menu_update(m, key, now += 20);
}
/* IMPORT page helpers (Halo: DCE DEPARTURE, docs/archive/outpost/OUTPOST_SHARE_CODE.md): a valid code text with a chosen TAG, and a typist that picks each symbol's grid cell and presses A */
static void share_code(const char *tag, unsigned gender, unsigned swatch, unsigned tier, unsigned interests, char out[OPSH_TEXT_LEN]) {
    ops_share_t s; memset(&s, 0, sizeof(s));
    strncpy(s.tag, tag, OPS_TAG_LEN); s.gender = (uint8_t)gender; s.swatch = (uint8_t)swatch; s.tier = (uint8_t)tier; s.interests = (uint16_t)interests;
    assert(opsh_encode(&s, out) == OPSH_OK);
}
static void raw_code_of(const char *tag, char out[OPSH_TEXT_LEN]) {   /* a code with a good checksum for a TAG the encoder refuses (a banned word) */
    uint32_t v;
    assert(opsh_tag_pack(tag, &v) == 0);
    const uint64_t payload = ((uint64_t)v * 48u + 1u) * OPSH_INTEREST_SETS;
    opsh_text_from_word((payload << 12) | opsh_crc12(payload), out);
}
static void type_symbols(menu_t *m, const char *text) {   /* the dashes of a code are not typed */
    for (; *text; text++) {
        if (*text == '-') continue;
        const char *at = strchr(opsh_alphabet, *text);
        assert(at);
        m->imp_cell = (int)(at - opsh_alphabet);
        tap(m, INPUT_ACCEPT);
    }
}
static unsigned key_input(unsigned usage) {   /* one HID usage held down, as controls_dc_poll reads it */
    controls_input_t in;
    memset(&in, 0, sizeof(in));
    in.have_keyboard = 1;
    in.keys[usage >> 3] |= (uint8_t)(1u << (usage & 7));
    return menu_key_input(&in);
}

/* the cursor on a VIDEO / DEBUG row by id, whichever tab holds it */
static void vgo(menu_t *m, video_row_id_t id) {
    for (int tab = 0; tab < VIDEO_TABS_ALL; tab++)
        for (int r = 0; r < video_tab_row_count[tab]; r++)
            if (video_tab_rows[tab][r] == id) { m->page = tab >= VIDEO_TABS ? PAGE_DEBUG : PAGE_VIDEO; m->video_tab = tab; m->video_row = r; return; }
    assert(0);
}

/* the hub's row of an id */
static void sgo(menu_t *m, int id) {
    for (int r = 0; r < menu_settings_rows(m); r++)
        if (menu_settings_row_id(m, r) == id) { m->settings_row = r; return; }
    assert(0);
}

int main(void) {
    { /* Campaign lens presets and precise time-based hold repeat. */
        menu_t f; menu_init(&f);
        for (int p = 0; p < VIDEO_PRESETS_ACTIVE; p++) {
            video_apply_preset(&f.video, p);
            assert(f.video.campaign_fov == (p == VIDEO_PRESET_XTREME ? 70 : 60));
            assert(video_preset_of(&f.video) == p);
        }
        video_apply_preset(&f.video, VIDEO_PRESET_DEFAULT);
        f.page = PAGE_VIDEO; f.video_tab = VIDEO_TAB_CAMERA;   /* FIELD OF VIEW sits on CAMERA since #307 */
        for (int r = 0; r < video_tab_row_count[VIDEO_TAB_CAMERA]; r++)
            if (video_tab_rows[VIDEO_TAB_CAMERA][r] == VROW_CAMPAIGN_FOV) f.video_row = r;
        menu_update(&f, 0, 0);
        menu_update(&f, INPUT_RIGHT, 10); assert(f.video.campaign_fov == 61);
        menu_update(&f, INPUT_RIGHT, 409); assert(f.video.campaign_fov == 61);
        menu_update(&f, INPUT_RIGHT, 410); assert(f.video.campaign_fov == 62);
        menu_update(&f, INPUT_RIGHT, 549); assert(f.video.campaign_fov == 62);
        menu_update(&f, INPUT_RIGHT, 550); assert(f.video.campaign_fov == 63);
        menu_update(&f, INPUT_RIGHT, 5000); assert(f.video.campaign_fov == 64); /* no catch-up burst */
        menu_update(&f, 0, 5010);
        menu_update(&f, INPUT_RIGHT, 5020); assert(f.video.campaign_fov == 65); /* fresh tap */
        menu_update(&f, INPUT_LEFT, 5030); assert(f.video.campaign_fov == 64); /* reverse immediately */
        assert(video_preset_of(&f.video) == VIDEO_PRESET_CUSTOM);
        f.video.campaign_fov = VIDEO_FOV_MIN; menu_update(&f, 0, 5040);
        menu_update(&f, INPUT_LEFT, 5050); assert(f.video.campaign_fov == VIDEO_FOV_MIN);
        f.video.campaign_fov = VIDEO_FOV_MAX; menu_update(&f, 0, 5060);
        menu_update(&f, INPUT_RIGHT, 5070); assert(f.video.campaign_fov == VIDEO_FOV_MAX);
    }

    { /* DEBUG MODE code on the title: up up down down up up up up (the last UP unlocks; START afterwards enters the menu as usual). */
        menu_t c; menu_init(&c);
        menu_dev_image = 0;
        static const unsigned code[] = { INPUT_UP, INPUT_UP, INPUT_DOWN, INPUT_DOWN, INPUT_UP, INPUT_UP, INPUT_UP, INPUT_UP };
        for (int i = 0; i < 7; i++) assert(tap(&c, code[i]) == MENU_SILENT);
        assert(!menu_dev_image && c.page == PAGE_TITLE);
        assert(tap(&c, code[7]) == MENU_ACCEPT && menu_dev_image && c.page == PAGE_TITLE);   /* the last UP: the accept sound, still on the title */
        assert(tap(&c, INPUT_ACCEPT) == MENU_ACCEPT && c.page == PAGE_SCHEME_ASK);   /* START then goes on as usual */
        menu_dev_image = 0;
        /* a wrong press starts over; the first step counts again; another page never counts */
        menu_init(&c);
        tap(&c, INPUT_UP); tap(&c, INPUT_UP); tap(&c, INPUT_LEFT);
        for (int i = 2; i < 8; i++) tap(&c, code[i]);
        assert(!menu_dev_image);   /* UP UP LEFT then the last 6 steps: no unlock */
        menu_init(&c);
        tap(&c, INPUT_UP); tap(&c, INPUT_UP); tap(&c, INPUT_LEFT);
        for (int i = 0; i < 8; i++) tap(&c, code[i]);
        assert(menu_dev_image && c.page == PAGE_TITLE);   /* a wrong press, then the whole code: unlocks */
        menu_dev_image = 0;
        menu_init(&c);
        tap(&c, INPUT_UP); tap(&c, INPUT_UP); tap(&c, INPUT_DOWN); tap(&c, INPUT_UP);   /* the wrong UP is step 1 again */
        for (int i = 1; i < 8; i++) tap(&c, code[i]);
        assert(menu_dev_image);
        assert(menu_settings_rows(&c) == SETTINGS_ROWS + 1);   /* the DEBUG row is there */
        menu_dev_image = 0;
        menu_init(&c);
        for (int i = 0; i < 7; i++) tap(&c, code[i]);
        menu_update(&c, 0, now += 20);
        menu_update(&c, INPUT_UP | INPUT_LEFT, now += 20);   /* two buttons at once, not the code's last UP */
        assert(c.code_pos == 0 && !menu_dev_image);
        menu_init(&c); c.page = PAGE_MAIN;
        for (int i = 0; i < 8; i++) tap(&c, code[i]);
        assert(!menu_dev_image);
        menu_init(&c);
        for (int i = 0; i < 7; i++) tap(&c, code[i]);
        c.page = PAGE_MAIN; menu_update(&c, 0, now += 20); c.page = PAGE_TITLE;
        assert(c.code_pos == 0);
    }

    menu_t m;
    menu_init(&m);
    assert(m.page == PAGE_TITLE && m.music_volume == 8);
    /* The first start (user 2026-10-24): no MENU_FLAG_SCHEME_ASKED, so START asks which controls the player has; DUAL STICK says it needs a PantherDC or a USB4Maple adapter. */
    assert(!(m.unlocks & (int)MENU_FLAG_SCHEME_ASKED));
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_SCHEME_ASK && m.scheme_row == m.controls.scheme);
    tap(&m, INPUT_UP); tap(&m, INPUT_UP); tap(&m, INPUT_UP); tap(&m, INPUT_UP); tap(&m, INPUT_UP);
    assert(m.scheme_row == m.controls.scheme && m.page == PAGE_SCHEME_ASK);   /* five rows wrap (CLASSIC + MOUSE is the fifth) */
    assert(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_TITLE && !(m.unlocks & (int)MENU_FLAG_SCHEME_ASKED));   /* B: back, asked again */
    tap(&m, INPUT_ACCEPT);
    m.scheme_row = SCHEME_DUAL_STICK;
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_SCHEME_WARN && m.scheme_warn_choice == 1);   /* the warning, focus on CHOOSE ANOTHER */
    assert(m.controls.scheme != SCHEME_DUAL_STICK && !(m.unlocks & (int)MENU_FLAG_SCHEME_ASKED));   /* nothing kept yet */
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_SCHEME_ASK);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_SCHEME_WARN);
    tap(&m, INPUT_ACCEPT);   /* CHOOSE ANOTHER */
    assert(m.page == PAGE_SCHEME_ASK && !(m.unlocks & (int)MENU_FLAG_SCHEME_ASKED));
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_LEFT);     /* KEEP DUAL STICK */
    assert(m.scheme_warn_choice == 0);
    m.dirty = 0;
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_THEME_ASK && m.controls.scheme == SCHEME_DUAL_STICK && (m.unlocks & (int)MENU_FLAG_SCHEME_ASKED) && m.dirty);
    /* F-THEME-DOSSIER: the second question. The row previews, A takes it, B keeps the theme in use and goes back to CONTROLS; the title opens THEME directly */
    assert(!m.theme_asked && m.theme_row == 0 && m.theme == 0);
    assert(tap(&m, INPUT_DOWN) == MENU_MOVE && m.theme_row == 1 && m.theme == 0);
    assert(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_SCHEME_ASK && m.scheme_row == SCHEME_DUAL_STICK && m.theme == 0 && !m.theme_asked);
    assert(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_TITLE);
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_THEME_ASK && m.theme_row == 0);
    tap(&m, INPUT_DOWN);
    m.dirty = 0;
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_EXPERIENCE && m.theme == 1 && m.theme_asked && m.dirty);
    /* F-PRESETS-V43: the third question. Rows = VIDEO_PRESET_*, BALANCED highlighted; B goes back to THEME (the theme kept, its row on it); A takes the preset */
    assert(!m.experience_asked && m.experience_row == VIDEO_PRESET_DEFAULT);
    assert(tap(&m, INPUT_UP) == MENU_MOVE && m.experience_row == VIDEO_PRESET_PERFORMANCE);
    assert(tap(&m, INPUT_UP) == MENU_MOVE && m.experience_row == VIDEO_PRESET_FIDELITY);   /* wraps: three presets (her spec 2026-11-20: FIDELITY back; XTREME stays out, 2026-11-12) */
    assert(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_THEME_ASK && m.theme_row == 1 && !m.experience_asked);
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_EXPERIENCE && m.experience_row == VIDEO_PRESET_DEFAULT);
    m.dirty = 0;
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_FILTER_ASK && m.experience_asked && m.dirty && video_preset_of(&m.video) == VIDEO_PRESET_DEFAULT);
    /* #212: the last question, TV FILTER: OFF lit, UP / DOWN wrap, B = OFF and saves the answer */
    assert(m.filter_row == VIDEO_CRT_OFF && !m.filter_asked);
    assert(tap(&m, INPUT_DOWN) == MENU_MOVE && tap(&m, INPUT_DOWN) == MENU_MOVE && m.filter_row == VIDEO_CRT_TV);
    assert(tap(&m, INPUT_UP) == MENU_MOVE && tap(&m, INPUT_UP) == MENU_MOVE && tap(&m, INPUT_UP) == MENU_MOVE && m.filter_row == VIDEO_CRT_GRAMPA);   /* wraps */
    m.dirty = 0;
    assert(tap(&m, INPUT_BACK) == MENU_ACCEPT && m.page == PAGE_MAIN && m.filter_asked && m.dirty && m.video.crt_filter == VIDEO_CRT_OFF);
    m.theme = 0;
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_TITLE);
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MAIN);   /* asked once: the next START goes to the menu */
    menu_init(&m);
    tap(&m, INPUT_ACCEPT);
    m.scheme_row = SCHEME_KEY_MOUSE;
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_THEME_ASK && m.controls.scheme == SCHEME_KEY_MOUSE && (m.unlocks & (int)MENU_FLAG_SCHEME_ASKED));   /* any other scheme: no warning */
    menu_init(&m);
    m.unlocks |= (int)MENU_FLAG_SCHEME_ASKED; m.theme_asked = 1; m.experience_asked = 1;   /* a save from before #212: the TV FILTER card once, at the title */
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_FILTER_ASK && m.filter_row == VIDEO_CRT_OFF);
    tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN);
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MAIN && m.filter_asked && m.video.crt_filter == VIDEO_CRT_TV);
    {   /* #212: RESTORE DEFAULTS keeps the answer (FILTER goes OFF); the save bit: settings_test.c */
        menu_t b; menu_init(&b);
        b.filter_asked = 1; b.video.crt_filter = VIDEO_CRT_TV; b.page = PAGE_DEFAULTS_CONFIRM; b.defaults_choice = 1;
        assert(tap(&b, INPUT_ACCEPT) == MENU_ACCEPT && b.filter_asked && b.video.crt_filter == VIDEO_CRT_OFF);
    }
    m.page = PAGE_TITLE;
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MAIN);   /* answered: never again */
    menu_update(&m, INPUT_ACCEPT, now += 20);
    assert(m.page == PAGE_MAIN); /* Holding START must not activate Campaign. */
    tap(&m, INPUT_UP);
    assert(m.main_row == MAIN_ROWS - 1);
    tap(&m, INPUT_DOWN);
    assert(m.main_row == 0);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_CAMPAIGN);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_MAIN);
    m.main_row = menu_main_row_of(MAIN_SETTINGS);   /* the display order is menu.c menu_main_order: the tests name rows by id */
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_SETTINGS && m.main_row == menu_main_row_of(MAIN_SETTINGS));
    /* the hub (docs/archive/ui/SETTINGS_REARRANGE.md): CONTROLS, VIDEO, AUDIO, CONSOLE, RESTORE ALL DEFAULTS; no DEBUG row on a release image */
    assert(menu_settings_rows(&m) == SETTINGS_ROWS && menu_settings_row_id(&m, 0) == SROW_CONTROLS && menu_settings_row_id(&m, 1) == SROW_VIDEO && menu_settings_row_id(&m, 2) == SROW_AUDIO &&
           menu_settings_row_id(&m, 3) == SROW_CONSOLE && menu_settings_row_id(&m, 4) == SROW_THEME && menu_settings_row_id(&m, 5) == SROW_DEFAULTS);
    sgo(&m, SROW_THEME);
    m.dirty = 0;
    assert(tap(&m, INPUT_RIGHT) == MENU_ACCEPT && m.theme == 1 && m.dirty);
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.theme == 0);
    sgo(&m, SROW_AUDIO);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_AUDIO && m.audio_row == AROW_VOLUME && m.music_volume == 8);
    assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT);   /* a slider: only LEFT / RIGHT */
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_LEFT);
    assert(m.music_volume == 0 && !m.music_enabled);   /* OFF is the old MUSIC row */
    tap(&m, INPUT_RIGHT);
    assert(m.music_volume == 1 && m.music_enabled);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_RIGHT);
    assert(m.music_volume == 10);
    m.music_enabled = 0; m.music_volume = 5;   /* an old save, music off at 50 %: reads OFF, RIGHT starts at 10 % */
    tap(&m, INPUT_RIGHT);
    assert(m.music_enabled && m.music_volume == 1);
    assert(tap(&m, INPUT_DOWN) == MENU_MOVE && m.audio_row == AROW_SOUNDS);
    tap(&m, INPUT_ACCEPT);
    assert(!m.effects_enabled);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);   /* AUDIO's RESTORE DEFAULTS */
    assert(m.effects_enabled && m.music_enabled && m.music_volume == 8);
    tap(&m, INPUT_DOWN);
    assert(m.audio_row == AROW_VOLUME);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_SETTINGS);
    /* DEBUG: a dev image's hub row, tabs INFO .. TOOLS; DEBUG INFO in one place */
    menu_dev_image = 1;
    assert(menu_settings_rows(&m) == SETTINGS_ROWS + 1 && menu_settings_row_id(&m, SETTINGS_ROWS) == SROW_DEBUG);
    sgo(&m, SROW_DEBUG);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_DEBUG && m.video_tab == VIDEO_TAB_INFO && m.video_row == 0 && video_tab_rows[VIDEO_TAB_INFO][0] == VROW_DEBUG_INFO);
    tap(&m, INPUT_ACCEPT);
    assert(m.debug_info == 1 && m.dirty);   /* OFF -> SIMPLE */
    tap(&m, INPUT_RIGHT);
    assert(m.debug_info == 2);
    tap(&m, INPUT_RIGHT);
    assert(m.debug_info == 3);   /* ASSETS: the per model list */
    tap(&m, INPUT_RIGHT);
    assert(m.debug_info == DEBUG_INFO_FOGGY);   /* FOGGY: Foggy Hill tubes and times only */
    tap(&m, INPUT_RIGHT);
    assert(m.debug_info == DEBUG_INFO_KOS);   /* KOS: the SH-4 counter panel, the last value */
    tap(&m, INPUT_RIGHT);
    assert(m.debug_info == 0);
    tap(&m, INPUT_LEFT);
    assert(m.debug_info == DEBUG_INFO_KOS);
    assert(tap(&m, INPUT_TAB_PREV) == MENU_MOVE && m.video_tab == VIDEO_TAB_SKULLS);   /* wraps inside DEBUG's tabs: SKULLS is the last (GitHub #33) */
    assert(tap(&m, INPUT_TAB_NEXT) == MENU_MOVE && m.video_tab == VIDEO_TAB_INFO);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_SETTINGS);
    sgo(&m, SROW_VIDEO);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_VIDEO && m.video_tab == VIDEO_TAB_DISPLAY && m.video_row == 0);   /* VIDEO opens on its own tabs after DEBUG */
    assert(tap(&m, INPUT_TAB_PREV) == MENU_MOVE && m.video_tab == VIDEO_TABS - 1);
    tap(&m, INPUT_TAB_NEXT);
    tap(&m, INPUT_BACK);
    menu_sanitize(&m);
    assert(m.debug_info == DEBUG_INFO_KOS);   /* kept on a dev image */
    menu_dev_image = 0;
    assert(menu_settings_rows(&m) == SETTINGS_ROWS);
    menu_sanitize(&m);
    assert(m.debug_info == 0);   /* a release image: no row, so a saved panel goes */
    sgo(&m, SROW_CONSOLE);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_CONSOLE && m.console_row == COROW_VMU);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_VMU && m.vmu_row == 0);   /* VMU SCREENS: which screen each LCD shows in a level */
    /* F-VMU-LOADOUT (her 11-03): two VMUs, LEADERBOARD and CORTANA by default (user 11-05); the picker offers LOADOUT, CORTANA, FPS COUNTER on a release image */
    assert(VMU_SLOTS == 2 && VMU_ROWS == 3 && VMU_SCREEN_LOADOUT == 6 && VMU_SCREEN_LEADERBOARD == 7 && VMU_SCREEN_COUNT == 8);   /* ids append only (a nibble in HALOCFG) */
    assert(m.vmu_screen[0] == VMU_SCREEN_LEADERBOARD && m.vmu_screen[1] == VMU_SCREEN_CORTANA && m.vmu_spare == VMU_SPARE_DEFAULT);
    assert(!strcmp(vmu_screen_name(VMU_SCREEN_LOADOUT), "LOADOUT") && !strcmp(vmu_screen_name(VMU_SCREEN_FPS), "FPS COUNTER"));
    m.vmu_screen[0] = VMU_SCREEN_LOADOUT;   /* the picker walk below starts on LOADOUT; the default is pinned above */
    m.dirty = 0;
    tap(&m, INPUT_RIGHT);   /* VMU 1: LOADOUT -> CORTANA, the screen VMU 2 shows: any screen on any VMU, no swap */
    assert(m.vmu_screen[0] == VMU_SCREEN_CORTANA && m.vmu_screen[1] == VMU_SCREEN_CORTANA && m.dirty && m.vmu_spare == VMU_SPARE_CHOSEN);   /* a pick: never migrated (Parity 11-03) */
    tap(&m, INPUT_RIGHT);
    assert(m.vmu_screen[0] == VMU_SCREEN_FPS);
    tap(&m, INPUT_RIGHT);
    assert(m.vmu_screen[0] == VMU_SCREEN_LEADERBOARD);
    tap(&m, INPUT_RIGHT);   /* wraps: no HALO LOGO, no test screen on a release image */
    assert(m.vmu_screen[0] == VMU_SCREEN_LOADOUT);
    tap(&m, INPUT_LEFT);   /* and back the other way */
    assert(m.vmu_screen[0] == VMU_SCREEN_LEADERBOARD);
    tap(&m, INPUT_LEFT);
    assert(m.vmu_screen[0] == VMU_SCREEN_FPS);
    for (int i = 0; i < 4; i++) tap(&m, INPUT_ACCEPT);   /* A cycles too: a full circle, back where it began, VMU 2 untouched */
    assert(m.vmu_screen[0] == VMU_SCREEN_FPS && m.vmu_screen[1] == VMU_SCREEN_CORTANA);
    for (int s = 0; s < VMU_SCREEN_COUNT; s++)
        assert(vmu_screen_offered(s) == (s == VMU_SCREEN_LOADOUT || s == VMU_SCREEN_CORTANA || s == VMU_SCREEN_FPS || s == VMU_SCREEN_LEADERBOARD));
    menu_dev_image = 1;   /* the debug code: the test screens follow FPS COUNTER; still no HALO LOGO */
    tap(&m, INPUT_RIGHT);
    assert(m.vmu_screen[0] == VMU_SCREEN_LEADERBOARD);
    tap(&m, INPUT_RIGHT);
    assert(m.vmu_screen[0] == VMU_SCREEN_GEOMETRY);
    tap(&m, INPUT_RIGHT); tap(&m, INPUT_RIGHT);
    assert(m.vmu_screen[0] == VMU_SCREEN_FRAME);
    tap(&m, INPUT_RIGHT);
    assert(m.vmu_screen[0] == VMU_SCREEN_LOADOUT);
    tap(&m, INPUT_LEFT);
    assert(m.vmu_screen[0] == VMU_SCREEN_FRAME && vmu_screen_effective(m.vmu_screen, 0) == VMU_SCREEN_FRAME);
    menu_dev_image = 0;   /* debug off: the saved FRAME TIME stays saved, VMU 1 shows its default; RIGHT steps on from what shows */
    assert(m.vmu_screen[0] == VMU_SCREEN_FRAME && vmu_screen_effective(m.vmu_screen, 0) == VMU_SCREEN_LEADERBOARD);
    menu_sanitize(&m);
    assert(m.vmu_screen[0] == VMU_SCREEN_FRAME);
    tap(&m, INPUT_RIGHT);
    assert(m.vmu_screen[0] == VMU_SCREEN_LOADOUT);
    { int saved[VMU_SLOTS] = { VMU_SCREEN_LOGO, VMU_SCREEN_LOGO };   /* a saved HALO LOGO: each VMU's own default */
      assert(vmu_screen_effective(saved, 0) == VMU_SCREEN_LEADERBOARD && vmu_screen_effective(saved, 1) == VMU_SCREEN_CORTANA);
      assert(vmu_screen_effective(NULL, 0) == VMU_SCREEN_LEADERBOARD && vmu_screen_effective(NULL, 1) == VMU_SCREEN_CORTANA && vmu_screen_effective(saved, 2) == -1); }
    tap(&m, INPUT_DOWN); tap(&m, INPUT_RIGHT); tap(&m, INPUT_RIGHT); tap(&m, INPUT_RIGHT); tap(&m, INPUT_UP);   /* VMU 2 on to LOADOUT */
    assert(m.vmu_screen[1] == VMU_SCREEN_LOADOUT && m.vmu_row == 0);
    tap(&m, INPUT_UP);
    assert(m.vmu_row == VMU_SLOTS);   /* wraps to RESTORE DEFAULTS */
    tap(&m, INPUT_DOWN);
    assert(m.vmu_row == 0);   /* and down past it */
    tap(&m, INPUT_UP);
    m.vmu_spare = VMU_SPARE_DEFAULT;
    tap(&m, INPUT_ACCEPT);
    assert(m.vmu_screen[0] == VMU_SCREEN_LEADERBOARD && m.vmu_screen[1] == VMU_SCREEN_CORTANA && m.vmu_spare == VMU_SPARE_CHOSEN);   /* RESTORE DEFAULTS marks it too */
    m.vmu_screen[0] = m.vmu_screen[1] = 9;   /* a damaged save (or a newer build's id): each VMU's default */
    menu_sanitize(&m);
    assert(m.vmu_screen[0] == VMU_SCREEN_LEADERBOARD && m.vmu_screen[1] == VMU_SCREEN_CORTANA);
    { int s[VMU_SLOTS] = { VMU_SCREEN_CORTANA, VMU_SCREEN_FPS };   /* migration: only the four old defaults together */
      uint8_t spare = VMU_SPARE_DEFAULT;
      vmu_screens_migrate(s, &spare); assert(s[0] == VMU_SCREEN_LEADERBOARD && s[1] == VMU_SCREEN_CORTANA && spare == VMU_SPARE_CHOSEN);
      vmu_screens_migrate(s, &spare); assert(s[0] == VMU_SCREEN_LEADERBOARD && s[1] == VMU_SCREEN_CORTANA && spare == VMU_SPARE_CHOSEN);   /* idempotent */
      s[0] = VMU_SCREEN_CORTANA; s[1] = VMU_SCREEN_FPS;
      vmu_screens_migrate(s, &spare); assert(s[0] == VMU_SCREEN_CORTANA && s[1] == VMU_SCREEN_FPS);   /* once migrated, CORTANA, FPS is a choice */
      spare = VMU_SCREEN_FPS | VMU_SCREEN_GEOMETRY << 4;
      vmu_screens_migrate(s, &spare); assert(s[0] == VMU_SCREEN_CORTANA && s[1] == VMU_SCREEN_FPS && spare == (VMU_SCREEN_FPS | VMU_SCREEN_GEOMETRY << 4));   /* VMU 3 changed once: a choice, kept */
    }
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_CONSOLE && m.console_row == COROW_VMU);
    tap(&m, INPUT_RIGHT);
    assert(m.page == PAGE_CONSOLE);   /* not a value row */
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_SETTINGS);
    sgo(&m, SROW_CONTROLS);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_CONTROLS);
    m.controls_row = CROW_RUMBLE;   /* RUMBLE STRENGTH: LEFT / RIGHT step OFF, 25, 50, 75, 100, 125, 150 %, stopping at both ends */
    assert(m.rumble_strength == RUMBLE_STRENGTH_DEFAULT && menu_rumble_percent(m.rumble_strength) == 75);   /* default 75 % (2026-10-29) */
    tap(&m, INPUT_RIGHT); tap(&m, INPUT_RIGHT); tap(&m, INPUT_RIGHT);
    assert(m.rumble_strength == RUMBLE_STRENGTH_STEPS - 1 && menu_rumble_percent(m.rumble_strength) == 150 && m.dirty);
    for (int i = 0; i < RUMBLE_STRENGTH_STEPS + 2; i++) tap(&m, INPUT_LEFT);
    assert(m.rumble_strength == 0 && menu_rumble_percent(0) == 0);   /* OFF */
    tap(&m, INPUT_ACCEPT);
    assert(m.rumble_strength == 0);   /* A does not step it */
    m.controls_row = CROW_HEARTBEAT;   /* HEARTBEAT (F-RUMBLE-HEARTBEAT): ON by default, any of A / LEFT / RIGHT flips it, saved, RESTORE DEFAULTS sets it ON */
    assert(m.heartbeat == 1 && CROW_HEARTBEAT == CROW_RUMBLE + 1);
    m.dirty = 0; tap(&m, INPUT_ACCEPT); assert(m.heartbeat == 0 && m.dirty);
    tap(&m, INPUT_RIGHT); assert(m.heartbeat == 1);
    tap(&m, INPUT_LEFT); assert(m.heartbeat == 0);
    m.controls_row = CROW_DEFAULTS; tap(&m, INPUT_ACCEPT); assert(m.heartbeat == 1);
    m.controls_row = 0;
    tap(&m, INPUT_BACK);
    m.music_enabled = 0; m.effects_enabled = 0; m.vmu_screen[0] = VMU_SCREEN_FPS;
    m.video.particles = 0;
    m.controls.look_sens = 2;
    m.theme = 1; m.theme_asked = 1;
    sgo(&m, SROW_DEFAULTS);
    assert(tap(&m, INPUT_RIGHT) == MENU_SILENT);
    tap(&m, INPUT_ACCEPT);   /* RESTORE ALL DEFAULTS asks first: KEEP MY SETTINGS is the default row */
    assert(m.page == PAGE_DEFAULTS_CONFIRM && m.defaults_choice == 0);
    { int was = m.settings_row;
      tap(&m, INPUT_BACK); assert(m.page == PAGE_SETTINGS && m.settings_row == was);   /* B: nothing changes */
      tap(&m, INPUT_ACCEPT); tap(&m, INPUT_ACCEPT); assert(m.page == PAGE_SETTINGS && m.settings_row == was);   /* A on KEEP: nothing changes */
      m.settings_row = 0; tap(&m, INPUT_UP); assert(menu_settings_row_id(&m, m.settings_row) != SROW_DEFAULTS);   /* a wrap never lands on it */
      m.settings_row = was; }
    tap(&m, INPUT_ACCEPT); tap(&m, INPUT_DOWN); assert(m.defaults_choice == 1);
    tap(&m, INPUT_ACCEPT);   /* controls, video, audio and console; back on the hub, the cursor stays */
    assert(m.page == PAGE_SETTINGS && menu_settings_row_id(&m, m.settings_row) == SROW_DEFAULTS);
    assert(m.rumble_strength == RUMBLE_STRENGTH_DEFAULT && m.controls.look_sens == 5 && m.video.particles == VIDEO_PARTICLE_BALANCED);   /* a fresh menu is Balanced: 128 */
    assert(m.theme == 0 && m.theme_asked);   /* FEET FIRST; the asked bit stays */
    assert(m.effects_enabled && m.music_enabled && m.music_volume == 8 && m.debug_info == 0);
    assert(m.vmu_screen[0] == VMU_SCREEN_LEADERBOARD && m.vmu_screen[1] == VMU_SCREEN_CORTANA);   /* it covers the VMU screens */
    tap(&m, INPUT_BACK);
    const int base_row = menu_main_row_of(MAIN_SETTINGS);
    assert(m.page == PAGE_MAIN && m.main_row == base_row);
    tap(&m, INPUT_DOWN);
    uint64_t start = now;
    assert(m.main_row == (base_row + 1) % MAIN_ROWS);
    menu_update(&m, INPUT_DOWN, start + 399);
    assert(m.main_row == (base_row + 1) % MAIN_ROWS);
    menu_update(&m, INPUT_DOWN, start + 400);
    assert(m.main_row == (base_row + 2) % MAIN_ROWS);
    menu_update(&m, INPUT_DOWN, start + 539);
    assert(m.main_row == (base_row + 2) % MAIN_ROWS);
    menu_update(&m, INPUT_DOWN, start + 540);
    assert(m.main_row == (base_row + 3) % MAIN_ROWS);   /* CREDITS, the wrap to CAMPAIGN, then MULTIPLAYER (F15.exec: a live row) */
    assert(menu_main_id(&m, m.main_row) == MAIN_MULTIPLAYER);
    menu_update(&m, INPUT_DOWN, start + 680);
    assert(m.main_row == (base_row + 4) % MAIN_ROWS);
    now = start + 750;
    tap(&m, INPUT_UP | INPUT_DOWN);
    assert(m.main_row == (base_row + 4) % MAIN_ROWS);
    m.main_row = menu_main_row_of(MAIN_MULTIPLAYER);   /* F15.exec: A asks main.c for the hop to the MP ELF (launch 19, exec_hop.h) */
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 19 && m.page == PAGE_MAIN);
    m.launch_level = 0;
    m.main_row = menu_main_row_of(MAIN_EXTRAS);
    {   /* EXTRAS (her 11-04 night): ONI DATABASE, DISCOGRAPHY, THEATRE; B goes back to the main row */
        assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_EXTRAS && m.extras_row == EXTRAS_ONI);
        if (GALLERY_MODE) {   /* DREAMCAST MAGIC: A asks main.c for the gallery (launch 6); main.c comes back to EXTRAS */
            tap(&m, INPUT_ACCEPT);
            assert(m.launch_level == 6 && m.page == PAGE_EXTRAS);
            m.launch_level = 0;
        }
        tap(&m, INPUT_DOWN); assert(m.extras_row == EXTRAS_DISCOG);
        tap(&m, INPUT_DOWN); assert(m.extras_row == EXTRAS_THEATRE);
        m.played = 0;
        assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.page == PAGE_EXTRAS);   /* no scene seen: faint */
        m.played = 1u << 0;
        assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_RECORDINGS);
        tap(&m, INPUT_BACK); assert(m.page == PAGE_EXTRAS);
        m.played = 0;
        tap(&m, INPUT_DOWN); assert(m.extras_row == EXTRAS_ACHIEVE);   /* #23 */
        tap(&m, INPUT_DOWN); assert(m.extras_row == EXTRAS_SKULLS);   /* #33 */
        tap(&m, INPUT_DOWN); assert(m.extras_row == EXTRAS_ONI);   /* wraps */
        tap(&m, INPUT_UP); assert(m.extras_row == EXTRAS_SKULLS);
        tap(&m, INPUT_UP); assert(m.extras_row == EXTRAS_ACHIEVE);
        tap(&m, INPUT_UP); assert(m.extras_row == EXTRAS_THEATRE);
        tap(&m, INPUT_BACK);
        assert(m.page == PAGE_MAIN && m.main_row == menu_main_row_of(MAIN_EXTRAS));
        m.main_row = menu_main_row_of(MAIN_FIREFIGHT);
    }
    if (FIREFIGHT_MODE) {   /* FIREFIGHT: A opens its page (FIGHT, START); never over a campaign in progress; START asks main.c for the arena (launch 9) */
        m.ff_sides = 3u;   /* both sides on this disc */
        if (OUTPOST_RELEASE) {   /* the first visit asks for your Spartan; B leaves it for the hub and it is not asked again */
            tap(&m, INPUT_ACCEPT);
            assert(m.page == PAGE_OP_PROFILE && m.profile_row == PROFILE_TAG);
            tap(&m, INPUT_ACCEPT);   /* A on TAG: edit the first letter */
            assert(m.profile_edit && m.profile_pos == 0);
            tap(&m, INPUT_UP);
            assert(m.op.tag[0] == 'T' && m.op_dirty);   /* S -> T */
            tap(&m, INPUT_RIGHT);
            assert(m.profile_pos == 1);
            tap(&m, INPUT_LEFT); tap(&m, INPUT_LEFT);
            assert(m.profile_pos == 3);   /* wraps to the 4th cell */
            tap(&m, INPUT_LEFT);
            assert(m.profile_pos == 2);
            tap(&m, INPUT_DOWN);
            assert(m.op.tag[2] == 'B');   /* C -> B */
            tap(&m, INPUT_BACK);
            assert(!m.profile_edit && m.page == PAGE_OP_PROFILE);   /* B ends the edit, it does not leave */
            tap(&m, INPUT_DOWN);
            tap(&m, INPUT_RIGHT);
            assert(m.profile_row == PROFILE_COLOUR && m.op.colour == 164);
            tap(&m, INPUT_DOWN); tap(&m, INPUT_RIGHT);
            assert(m.op.gender == OPS_GENDER_FEMALE);
            tap(&m, INPUT_DOWN); tap(&m, INPUT_ACCEPT);
            assert(m.page == PAGE_OP_INTERESTS);
            tap(&m, INPUT_ACCEPT); tap(&m, INPUT_DOWN); tap(&m, INPUT_ACCEPT); tap(&m, INPUT_DOWN); tap(&m, INPUT_ACCEPT); tap(&m, INPUT_DOWN);
            assert(ops_interest_count(&m.op) == 3 && tap(&m, INPUT_ACCEPT) == MENU_SILENT && ops_interest_count(&m.op) == 3);   /* a fourth is refused */
            tap(&m, INPUT_BACK);
            assert(m.page == PAGE_OP_PROFILE);
            tap(&m, INPUT_DOWN); tap(&m, INPUT_RIGHT);
            assert(m.profile_row == PROFILE_FIELD0 && m.op.backstory[0] == 1);
            tap(&m, INPUT_LEFT); tap(&m, INPUT_LEFT);
            assert(m.op.backstory[0] == OPS_BACKSTORY_CHOICES - 1);   /* wraps */
            tap(&m, INPUT_UP); tap(&m, INPUT_UP); tap(&m, INPUT_UP); tap(&m, INPUT_UP);
            assert(m.profile_row == PROFILE_TAG);
            tap(&m, INPUT_UP);
            assert(m.profile_row == PROFILE_DONE);   /* wraps */
            tap(&m, INPUT_BACK);
            assert(m.page == PAGE_OUTPOST && (m.op.flags & OPS_F_PROFILE) && m.op_dirty);
            assert(m.launch_level == 12);   /* the first time out of PROFILE: the OUTPOST opening (main.c plays it and sets OPS_F_INTRO_SEEN) */
            m.launch_level = 0; m.op.flags |= OPS_F_INTRO_SEEN;
            tap(&m, INPUT_BACK);
            assert(m.page == PAGE_MAIN);
            m.page = PAGE_OP_PROFILE; tap(&m, INPUT_BACK);
            assert(m.page == PAGE_OUTPOST && m.launch_level == 0);   /* once only */
            m.page = PAGE_MAIN;
            {   /* the callsign rules: a banned one keeps DONE off and goes back to the last allowed one when the page is left */
                m.page = PAGE_OP_PROFILE; m.profile_edit = 0; m.profile_row = PROFILE_DONE;
                memcpy(m.profile_tag_ok, "TPB", 4); memcpy(m.op.tag, "ANAL", 5); m.op.flags &= (uint8_t)~OPS_F_CREATED;   /* tag_ok as the page seeds it on its first update */
                assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.page == PAGE_OP_PROFILE && !(m.op.flags & OPS_F_CREATED));   /* the OK button is off */
                tap(&m, INPUT_BACK);
                assert(m.page == PAGE_OUTPOST && !strcmp(m.op.tag, "TPB"));   /* left: the last allowed callsign */
                m.page = PAGE_OP_PROFILE; m.profile_row = PROFILE_DONE; m.profile_edit = 0;
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OUTPOST && (m.op.flags & OPS_F_CREATED) && m.op.char_id != 0);   /* a clean one: made, with its CHARACTER ID */
            }
            {   /* made: only the callsign and DONE change; the CHARACTER ID is shown, not changed */
                m.page = PAGE_OP_PROFILE; m.profile_edit = 0;
                const uint8_t colour = m.op.colour;
                const uint16_t id = m.op.char_id;
                m.profile_row = PROFILE_COLOUR; tap(&m, INPUT_RIGHT);
                assert(m.op.colour == colour);
                m.profile_row = PROFILE_RANDOM; tap(&m, INPUT_ACCEPT);
                assert(m.op.colour == colour && strcmp(m.op.tag, "TPB") == 0);   /* RANDOMISE is for a new profile only */
                m.profile_row = PROFILE_ID; tap(&m, INPUT_ACCEPT);
                assert(m.op.char_id == id);
            }
            {   /* FRIEND ID (docs/archive/outpost/OUTPOST_SHARE_CODE.md): under TAG, only once made, read only; the cursor steps over it while creating */
                m.page = PAGE_OP_PROFILE; m.profile_edit = 0; m.profile_row = PROFILE_TAG;
                assert(m.op.flags & OPS_F_CREATED);
                tap(&m, INPUT_DOWN);
                assert(m.profile_row == PROFILE_FRIEND);   /* made: the row exists, right under TAG */
                { const ops_t before = m.op; const int dirty = m.op_dirty;
                  assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && tap(&m, INPUT_LEFT) == MENU_SILENT && tap(&m, INPUT_RIGHT) == MENU_SILENT);
                  assert(m.profile_row == PROFILE_FRIEND && m.page == PAGE_OP_PROFILE && !m.profile_edit && !memcmp(&before, &m.op, sizeof(before)) && m.op_dirty == dirty); }
                tap(&m, INPUT_DOWN);
                assert(m.profile_row == PROFILE_COLOUR);
                tap(&m, INPUT_UP); tap(&m, INPUT_UP);
                assert(m.profile_row == PROFILE_TAG);
                tap(&m, INPUT_UP);
                assert(m.profile_row == PROFILE_DONE);   /* wraps over the row */
                m.profile_row = PROFILE_COLOUR; tap(&m, INPUT_UP);
                assert(m.profile_row == PROFILE_FRIEND);   /* UP from COLOUR lands on it too */
            }
            m.op.flags &= (uint8_t)~OPS_F_CREATED; m.op.char_id = 0;   /* a new profile again */
            {   /* creating: FRIEND ID is not reachable (the cursor steps over it, both ways, at any press) and a stale cursor on it goes to TAG; DONE then makes it appear */
                m.page = PAGE_OP_PROFILE; m.profile_edit = 0; m.profile_row = PROFILE_TAG;
                tap(&m, INPUT_DOWN);
                assert(m.profile_row == PROFILE_COLOUR);
                tap(&m, INPUT_UP);
                assert(m.profile_row == PROFILE_TAG);
                tap(&m, INPUT_UP);
                assert(m.profile_row == PROFILE_DONE);
                for (int i = 0; i < PROFILE_ROWS * 2; i++) { tap(&m, INPUT_DOWN); assert(m.profile_row != PROFILE_FRIEND); }
                for (int i = 0; i < PROFILE_ROWS * 2; i++) { tap(&m, INPUT_UP); assert(m.profile_row != PROFILE_FRIEND); }
                m.profile_row = PROFILE_FRIEND;   /* stale: a page opened with the row remembered */
                tap(&m, INPUT_RIGHT);
                assert(m.profile_row == PROFILE_TAG && !menu_profile_row_shown(&m, PROFILE_FRIEND));
                m.profile_row = PROFILE_DONE;
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && (m.op.flags & OPS_F_CREATED) && m.page == PAGE_OUTPOST);
                assert(menu_profile_row_shown(&m, PROFILE_FRIEND));   /* after DONE the row appears */
                m.page = PAGE_OP_PROFILE; m.profile_row = PROFILE_TAG;
                tap(&m, INPUT_DOWN);
                assert(m.profile_row == PROFILE_FRIEND);
            }
            m.op.flags &= (uint8_t)~OPS_F_CREATED; m.op.char_id = 0; m.page = PAGE_MAIN;   /* a new profile again */
        }
        tap(&m, INPUT_ACCEPT);
        if (OUTPOST_RELEASE) {   /* OUTPOST: the hub first; CODEX from it goes back to it, MISSIONS is the FIREFIGHT page */
            assert(m.page == PAGE_OUTPOST && m.op_row == OP_ROW_STORY && m.launch_level == 0);
            tap(&m, INPUT_DOWN);
            assert(m.op_row == OP_ROW_ROSTER);
            {   /* ROSTER: REEF is recruited in seat 1; A walks a recruited bot through seats 1, 2, 3 and out; an unlocked bot is recruited into the first empty seat; a locked one does nothing; BARRACKS caps the recruits */
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_ROSTER && m.rost_row == 0);
                assert(m.op.slot[0] == 0 && m.op.slot[1] == OPS_SLOT_NONE);
                tap(&m, INPUT_ACCEPT); assert(m.op.slot[0] == OPS_SLOT_NONE && m.op.slot[1] == 0 && m.op_dirty);
                tap(&m, INPUT_ACCEPT); assert(m.op.slot[1] == OPS_SLOT_NONE && m.op.slot[2] == 0);
                tap(&m, INPUT_ACCEPT); assert(m.op.slot[2] == OPS_SLOT_NONE && ops_slot_of(&m.op, 0) < 0 && m.op.bot[0].state == OPS_BOT_RECRUITED);   /* out of the team, still recruited */
                tap(&m, INPUT_ACCEPT); assert(m.op.slot[0] == 0);                                                                               /* in again: the first empty seat */
                tap(&m, INPUT_DOWN);
                assert(m.rost_row == 1 && tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.op.bot[1].state == OPS_BOT_LOCKED);   /* KILN is still locked */
                ops_bot_unlock(&m.op, 1);
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.op.bot[1].state == OPS_BOT_RECRUITED && m.op.slot[1] == 1);
                for (unsigned id = 2; id < 7; id++) { ops_bot_unlock(&m.op, id); ops_bot_recruit(&m.op, id); }   /* seven recruited: BARRACKS 0 keeps six */
                ops_bot_unlock(&m.op, 7);
                m.rost_row = 7;
                assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.op.bot[7].state == OPS_BOT_UNLOCKED);
                m.op.base[OPS_FAC_BARRACKS] = 1;
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.op.bot[7].state == OPS_BOT_RECRUITED);
                tap(&m, INPUT_UP);
                m.rost_row = 0; tap(&m, INPUT_UP); assert(m.rost_row == (int)menu_op_roster_rows(&m) - 1 && m.rost_row == OPS_ROSTER);   /* wraps, to the IMPORT row after the 21 people */
                {   /* imported friends (docs/archive/outpost/OUTPOST_SHARE_CODE.md): a row each, then IMPORT; A on a friend is silent for now; A on IMPORT opens the grid */
                    const ops_t keep = m.op;
                    char code[OPSH_TEXT_LEN], again[OPSH_TEXT_LEN];
                    ops_share_t s;
                    unsigned slot;
                    assert(menu_op_roster_rows(&m) == OPS_ROSTER + 1u);
                    m.rost_row = OPS_ROSTER - 1; tap(&m, INPUT_DOWN);
                    assert(m.rost_row == OPS_ROSTER);
                    memset(&s, 0, sizeof(s)); memcpy(s.tag, "XK7Q", 4); s.gender = 1; s.swatch = 2; s.tier = 1; s.interests = (uint16_t)OPX_I(OPX_I_VEHICLES);
                    assert(opsh_import(&m.op, &s, &slot) == OPSH_OK && slot == 0);
                    s.swatch = 3;
                    assert(opsh_import(&m.op, &s, &slot) == OPSH_OK && slot == 1);
                    assert(menu_op_roster_rows(&m) == OPS_ROSTER + 3u && menu_op_roster_import(&m, OPS_ROSTER + 1) == 1 && menu_op_roster_import(&m, OPS_ROSTER) == 0 && menu_op_roster_import(&m, OPS_ROSTER + 2) == -1 && menu_op_roster_import(&m, 3) == -1);
                    m.rost_row = 0; tap(&m, INPUT_UP);
                    assert(m.rost_row == OPS_ROSTER + 2);   /* wraps to the IMPORT row */
                    tap(&m, INPUT_DOWN);
                    assert(m.rost_row == 0);
                    m.rost_row = OPS_ROSTER;
                    /* A on a friend seats it like a recruited bot: the first empty seat (else seat 1), the next seat each press, and out after the last; the friend stays held (Friend ID M3a) */
                    { const unsigned id = OPS_ID_IMPORT0 + 0u; int steps = 0, prev = -1;
                      assert(ops_slot_of(&m.op, id) < 0);
                      for (; steps < 6; steps++) {
                          assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_ROSTER && m.op_dirty);
                          const int at = ops_slot_of(&m.op, id);
                          if (at < 0) break;
                          assert(at != prev && at >= 0 && at < OPS_SLOTS);
                          prev = at;
                          assert(menu_ff_bots_seated(&m, NULL) >= 1u);
                      }
                      assert(steps >= 1 && steps < 6 && ops_slot_of(&m.op, id) < 0 && (m.op.import[0].flags & 1u));   /* out of the team again, still held */
                      m.op_dirty = 0; }
                    /* L on a friend asks before sending it home; B changes nothing; the second A does */
                    assert(tap(&m, INPUT_TAB_PREV) == MENU_ACCEPT && m.page == PAGE_OP_IMPORT && m.imp_stage == IMP_SENDHOME && m.imp_slot == 0 && !m.imp_pending);
                    { const ops_t before = m.op;
                      tap(&m, INPUT_BACK);
                      assert(m.page == PAGE_OP_ROSTER && !memcmp(&before, &m.op, sizeof(before))); }
                    m.rost_row = OPS_ROSTER + 2;
                    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_IMPORT && m.imp_n == 0 && m.imp_stage == IMP_GRID && m.imp_err == 0);
                    /* the grid: the D-pad wraps over 8 x 8 cells, A types the symbol of the cell */
                    m.imp_cell = 0;
                    for (int i = 0; i < IMP_COLS; i++) tap(&m, INPUT_RIGHT);
                    assert(m.imp_cell == 0);
                    tap(&m, INPUT_LEFT); assert(m.imp_cell == IMP_COLS - 1);
                    tap(&m, INPUT_RIGHT); tap(&m, INPUT_UP); assert(m.imp_cell == IMP_CELLS - IMP_COLS);
                    tap(&m, INPUT_DOWN); assert(m.imp_cell == 0);
                    for (int k = 0; k < IMP_CELLS; k++) { m.imp_cell = k; assert(tap(&m, INPUT_ACCEPT) == MENU_MOVE && m.imp_code[m.imp_n - 1] == opsh_alphabet[k]); if (m.imp_n == OPSH_SYMBOLS - 1) { tap(&m, INPUT_TAB_NEXT); assert(m.imp_n == 0); } }
                    tap(&m, INPUT_TAB_NEXT);
                    assert(m.imp_n == 0 && m.imp_code[0] == 0);   /* R clears */
                    assert(tap(&m, INPUT_TAB_NEXT) == MENU_SILENT);
                    /* A good code: the eighth symbol opens the card; B keeps the code for editing. */
                    share_code("B7", 1, 4, 1, (uint16_t)(OPX_I(OPX_I_VEHICLES) | OPX_I(OPX_I_MUSIC)), code);
                    type_symbols(&m, code);
                    assert(m.imp_stage == IMP_CONFIRM && m.imp_n == OPSH_SYMBOLS && !strcmp(m.imp_decoded.tag, "B7") && m.imp_decoded.swatch == 4 && m.imp_err == 0);
                    assert(ops_import_count(&m.op) == 2);   /* nothing is kept before A */
                    tap(&m, INPUT_BACK);
                    assert(m.imp_stage == IMP_GRID && m.imp_n == OPSH_SYMBOLS);
                    tap(&m, INPUT_BACK);
                    assert(m.imp_n == OPSH_SYMBOLS - 1 && m.imp_err == 0);   /* B deletes the last symbol */
                    type_symbols(&m, code + strlen(code) - 1);
                    assert(m.imp_stage == IMP_CONFIRM);
                    m.op_dirty = 0;
                    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_ROSTER && m.op_dirty && ops_import_count(&m.op) == 3);   /* A keeps it */
                    assert(!strncmp(m.op.import[2].tag, "B7", 2) && m.rost_row == OPS_ROSTER + 2 && m.op.import[2].affinity == 0);
                    /* a wrong checksum: the refusal shows, the entry stays editable; the next key clears the refusal */
                    m.rost_row = (int)menu_op_roster_rows(&m) - 1;
                    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_IMPORT);
                    share_code("QX", 0, 1, 2, 0, again);
                    { char bad[OPSH_TEXT_LEN]; strcpy(bad, again); bad[strlen(bad) - 1] = bad[strlen(bad) - 1] == '0' ? '1' : '0';
                      type_symbols(&m, bad); }
                    assert(m.imp_stage == IMP_GRID && m.imp_n == OPSH_SYMBOLS && m.imp_err == OPSH_E_CHECK && ops_import_count(&m.op) == 3);
                    assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.imp_n == OPSH_SYMBOLS);   /* a full entry takes no ninth */
                    tap(&m, INPUT_BACK);
                    assert(m.imp_n == OPSH_SYMBOLS - 1 && m.imp_err == 0);
                    tap(&m, INPUT_TAB_NEXT);
                    assert(m.imp_n == 0);
                    /* a code whose TAG is a banned word has a good checksum: refused, and not told apart from a bad code */
                    raw_code_of("ANAL", code);
                    assert(opsh_decode(code, &s) == OPSH_E_BANNED);
                    type_symbols(&m, code);
                    assert(m.imp_stage == IMP_GRID && m.imp_err == OPSH_E_BANNED && ops_import_count(&m.op) == 3);
                    tap(&m, INPUT_TAB_NEXT);
                    raw_code_of("REEF", code);   /* a reserved name, too */
                    type_symbols(&m, code);
                    assert(m.imp_err == OPSH_E_BANNED && ops_import_count(&m.op) == 3);
                    tap(&m, INPUT_TAB_NEXT);
                    /* a code already kept: ALREADY IN YOUR SQUAD, naming it */
                    share_code("XK7Q", 1, 3, 1, (uint16_t)OPX_I(OPX_I_VEHICLES), again);
                    type_symbols(&m, again);
                    assert(m.imp_stage == IMP_GRID && m.imp_err == OPSH_E_DUPLICATE && m.imp_slot == 1 && ops_import_count(&m.op) == 3);
                    tap(&m, INPUT_TAB_NEXT);
                    /* the squad full: A on the card asks who goes home, then asks again; only the second A changes anything */
                    for (unsigned k = 3; k < OPS_IMPORTS; k++) { char c2[OPSH_TEXT_LEN]; share_code("ZZ", 0, k, 0, 0, c2); ops_share_t f; assert(opsh_decode(c2, &f) == OPSH_OK); assert(opsh_import(&m.op, &f, &slot) == OPSH_OK); }
                    assert(ops_import_count(&m.op) == OPS_IMPORTS);
                    share_code("NW9", 0, 5, 0, 0, code);
                    type_symbols(&m, code);
                    assert(m.imp_stage == IMP_CONFIRM);
                    tap(&m, INPUT_ACCEPT);
                    assert(m.imp_stage == IMP_FULL && ops_import_count(&m.op) == OPS_IMPORTS && m.imp_pending);
                    { const ops_t before = m.op;
                      tap(&m, INPUT_DOWN); assert(m.imp_row == 1);
                      tap(&m, INPUT_UP); tap(&m, INPUT_UP); assert(m.imp_row == OPS_IMPORTS - 1);   /* wraps */
                      tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN); assert(m.imp_row == 1);
                      tap(&m, INPUT_ACCEPT);
                      assert(m.imp_stage == IMP_SENDHOME && m.imp_slot == 1 && !memcmp(&before, &m.op, sizeof(before)));   /* the first A only asks */
                      tap(&m, INPUT_BACK);
                      assert(m.imp_stage == IMP_FULL && !memcmp(&before, &m.op, sizeof(before)));
                      tap(&m, INPUT_ACCEPT);
                      assert(m.imp_stage == IMP_SENDHOME && !memcmp(&before, &m.op, sizeof(before))); }
                    { char new_name[8]; menu_imp_new_name(&m, new_name); assert(!strcmp(new_name, "NW9-B")); }
                    m.op_dirty = 0;
                    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_ROSTER && m.op_dirty);
                    assert(ops_import_count(&m.op) == OPS_IMPORTS && !strncmp(m.op.import[1].tag, "NW9", 3) && m.op.import[1].flags == 1 && m.rost_row == OPS_ROSTER + 1);   /* the one sent home was slot 1; the new friend took it */
                    /* L on a friend sends it home on its own question, nothing else changes */
                    m.rost_row = OPS_ROSTER + 4;
                    tap(&m, INPUT_TAB_PREV);
                    assert(m.page == PAGE_OP_IMPORT && m.imp_stage == IMP_SENDHOME && m.imp_slot == 4);
                    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_ROSTER && ops_import_count(&m.op) == OPS_IMPORTS - 1u && !(m.op.import[4].flags & 1u));
                    m.op = keep;
                    m.page = PAGE_OP_ROSTER;
                }
                tap(&m, INPUT_BACK);
                assert(m.page == PAGE_OUTPOST && m.op_row == OP_ROW_ROSTER);
            }
            tap(&m, INPUT_DOWN);
            assert(m.op_row == OP_ROW_BASE);
            {   /* BASE: closed until KESTREL YARD is cleared; then A buys the next level with SUPPLY (an ENGINEER takes 10 % off the MOTOR POOL), LEFT / RIGHT pick the ARMOURY weapon, PRACTICE launches the range */
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_BASE && m.base_row == 0);
                m.op.supply = 1000;
                assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.base_msg == BASE_MSG_CLOSED && m.op.base[OPS_FAC_ARMOURY] == 0 && m.op.supply == 1000);   /* closed */
                ops_contract_clear(&m.op, 2, 0);   /* KESTREL YARD cleared */
                assert(ops_base_open(&m.op));
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.base_msg == BASE_MSG_BOUGHT && m.op.base[OPS_FAC_ARMOURY] == 1 && m.op.supply == 900 && m.op_dirty);
                m.op.supply = 50;
                assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.base_msg == BASE_MSG_SHORT && m.op.base[OPS_FAC_ARMOURY] == 1);   /* 250 for level 2 */
                m.op.supply = 1000;
                tap(&m, INPUT_ACCEPT);
                assert(m.op.base[OPS_FAC_ARMOURY] == 2 && m.op.supply == 750);
                assert(tap(&m, INPUT_RIGHT) == MENU_MOVE && m.op.armoury_pick == 1);   /* RIFLE -> PLASMA RIFLE */
                assert(tap(&m, INPUT_RIGHT) == MENU_MOVE && m.op.armoury_pick == 0);   /* two picks at level 2: wraps */
                tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN);
                assert(m.base_row == OPS_FAC_MOTOR_POOL && tap(&m, INPUT_LEFT) == MENU_SILENT);   /* no pick on this one */
                ops_bot_unlock(&m.op, 10); ops_bot_recruit(&m.op, 10);   /* TALLOW, ENGINEER */
                m.op.supply = 1000;
                tap(&m, INPUT_ACCEPT);
                assert(m.op.base[OPS_FAC_MOTOR_POOL] == 1 && m.op.supply == 910);   /* 90 % of 100 */
                m.base_row = OPS_FAC_MED_BAY;
                for (int i = 0; i < 3; i++) tap(&m, INPUT_ACCEPT);
                m.op.supply = 5000;
                for (int i = 0; i < 3; i++) tap(&m, INPUT_ACCEPT);
                assert(m.op.base[OPS_FAC_MED_BAY] == 3 && tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.base_msg == BASE_MSG_MAX);
                tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN);
                assert(m.base_row == BASE_ROW_PRACTICE && tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.base_msg == BASE_MSG_NOT_YET && m.launch_level == 0);
                m.op.base[OPS_FAC_RANGE] = 1;
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.launch_level == 10);
                m.launch_level = 0;
                tap(&m, INPUT_BACK);
                assert(m.page == PAGE_OUTPOST && m.op_row == OP_ROW_BASE);
            }
            tap(&m, INPUT_DOWN);
            assert(m.op_row == OP_ROW_FIREFIGHT);
            tap(&m, INPUT_DOWN);
            assert(m.op_row == OP_ROW_CODEX);
            tap(&m, INPUT_ACCEPT);
            assert(m.page == PAGE_OP_CODEX && m.cdx_row == 0 && m.cdx_tab == 0);
            tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN);
            assert(m.cdx_row == 2 && tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.page == PAGE_OP_CODEX);   /* locked, and no TALK engine linked here: nothing opens */
            tap(&m, INPUT_UP); tap(&m, INPUT_UP); tap(&m, INPUT_UP);
            assert(m.cdx_row == OPS_ROSTER - 1);   /* wraps */
            menu_codex_max_scroll = 5; m.cdx_scroll = 0;
            assert(tap(&m, INPUT_RIGHT) == MENU_MOVE && m.cdx_scroll == 1);
            tap(&m, INPUT_BACK);
            assert(m.page == PAGE_OUTPOST && m.op_row == OP_ROW_CODEX);
            {   /* TALK: B from the choices goes to the topics, from the topics to the CODEX */
                m.page = PAGE_OP_TALK; m.talk_stage = 1; m.talk_choice_n = 3; m.talk_sel = 2;
                assert(tap(&m, INPUT_DOWN) == MENU_MOVE && m.talk_sel == 0 && tap(&m, INPUT_ACCEPT) == MENU_SILENT);   /* wraps; no engine, no answer */
                tap(&m, INPUT_BACK);
                assert(m.page == PAGE_OP_TALK && m.talk_stage == 0);
                tap(&m, INPUT_BACK);
                assert(m.page == PAGE_OP_CODEX);
                m.page = PAGE_OUTPOST;
            }
            {   /* ARCHIVE (the CODEX's second tab): all 31 entries, the opening and the tie-in (played above) and the report of contract 7 (cleared above) open, the rest ??? */
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_CODEX && m.cdx_tab == 0);
                assert(tap(&m, INPUT_TAB_NEXT) == MENU_MOVE && m.cdx_tab == 1 && m.story_row == 0);
                ops_chain_clear(&m.op, 7, 1000, 3);   /* contract 7 cleared (the chain mask, M3/M4) */
                assert(od_open(&m.op, 0) && od_open(&m.op, 7) && od_open(&m.op, OD_TIE_IN) && !od_open(&m.op, 1) && !od_open(&m.op, OD_ENDING));
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.launch_level == 11 && m.story_doc == 0);   /* the opening, again */
                m.launch_level = 0;
                assert(tap(&m, INPUT_DOWN) == MENU_MOVE && m.story_row == 1 && tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.launch_level == 0);   /* a locked entry reads ??? and does not open */
                m.story_row = 7;
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.launch_level == 11 && m.story_doc == 7);   /* the report of contract 7 */
                m.launch_level = 0;
                m.story_row = OD_DOCS - 1;
                assert(tap(&m, INPUT_DOWN) == MENU_MOVE && m.story_row == 0);   /* wraps over the 31 */
                assert(tap(&m, INPUT_TAB_NEXT) == MENU_MOVE && m.cdx_tab == 0 && tap(&m, INPUT_TAB_PREV) == MENU_MOVE && m.cdx_tab == 1);   /* L / R: the two sections */
                tap(&m, INPUT_BACK);
                assert(m.page == PAGE_OUTPOST && m.op_row == OP_ROW_CODEX);
                m.page = PAGE_OP_REWARD; m.reward_next = PAGE_OP_ARMOUR_UP;   /* the reward page goes on to the next */
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_ARMOUR_UP);
                m.page = PAGE_OP_REWARD; m.reward_next = 0;
                tap(&m, INPUT_BACK);
                assert(m.page == PAGE_FIREFIGHT);
                {   static menu_t q;   /* its own menu: the checks below go on with `m` as it was */
                    /* #399 (her ask): a contract's START with an open team seat and someone for it asks ADD SQUAD / CONTINUE; the note after Contract 1's first clear */
                    menu_init(&q);
                    q.op.chain = 0x1u;   /* contract 1 cleared: contract 2 is open */
                    q.page = PAGE_OP_BRIEFING; q.brief_n = 2; q.brief_row = BRIEF_ROW_START; q.brief_from = PAGE_OP_CONTRACTS;
                    assert(tap(&q, INPUT_ACCEPT) == MENU_ACCEPT && q.launch_level == 13 && q.launch_contract == 2 && q.page == PAGE_OP_BRIEFING);   /* nobody to seat: no ask, the contract starts */
                    q.launch_level = 0; q.launch_contract = 0;
                    q.op.bot[2].state = OPS_BOT_UNLOCKED;   /* Contract 1 unlocked a person (BARRACKS level 0 still takes one) */
                    int open_seats = 0; for (unsigned k = 0; k < OPS_SLOTS; k++) open_seats += q.op.slot[k] == OPS_SLOT_NONE;   /* the first recruit sits in seat 1 from the start: the ask names the rest */
                    assert(open_seats >= 1);
                    assert(tap(&q, INPUT_ACCEPT) == MENU_ACCEPT && q.page == PAGE_OP_SQUAD_ASK && q.squad_open == open_seats && q.launch_level == 0 && q.squad_row == SQUAD_ROW_ADD);
                    assert(tap(&q, INPUT_DOWN) == MENU_MOVE && q.squad_row == SQUAD_ROW_CONTINUE);
                    assert(tap(&q, INPUT_ACCEPT) == MENU_ACCEPT && q.launch_level == 13 && q.launch_contract == 2);   /* CONTINUE launches as the START did */
                    q.launch_level = 0; q.launch_contract = 0; q.page = PAGE_OP_SQUAD_ASK; q.squad_row = SQUAD_ROW_ADD;
                    assert(tap(&q, INPUT_ACCEPT) == MENU_ACCEPT && q.page == PAGE_OP_ROSTER && q.rost_back == (int)PAGE_OP_BRIEFING && q.launch_level == 0);   /* ADD SQUAD opens the ROSTER */
                    tap(&q, INPUT_BACK);
                    assert(q.page == PAGE_OP_BRIEFING && q.rost_back == 0);   /* B there is back at the briefing, not the hub */
                    q.page = PAGE_OP_SQUAD_ASK; tap(&q, INPUT_BACK);
                    assert(q.page == PAGE_OP_BRIEFING && q.launch_level == 0);
                    for (unsigned k = 0; k < OPS_SLOTS; k++) q.op.slot[k] = 2;   /* every seat taken (any id: the team is full): no ask */
                    q.page = PAGE_OP_BRIEFING; q.brief_row = BRIEF_ROW_START;
                    assert(tap(&q, INPUT_ACCEPT) == MENU_ACCEPT && q.launch_level == 13 && q.page == PAGE_OP_BRIEFING);
                    memset(q.op.slot, OPS_SLOT_NONE, sizeof(q.op.slot)); q.launch_level = 0;
                    q.page = PAGE_OP_ROSTER_NOTE; q.note_next = PAGE_OP_CONTRACTS; q.squad_row = SQUAD_ROW_ADD;
                    assert(tap(&q, INPUT_ACCEPT) == MENU_ACCEPT && q.page == PAGE_OP_ROSTER && q.rost_back == (int)PAGE_OP_CONTRACTS && q.note_next == 0);   /* the note's OPEN ROSTER */
                    tap(&q, INPUT_BACK);
                    assert(q.page == PAGE_OP_CONTRACTS && q.rost_back == 0);   /* B on the ROSTER continues to the page that was next */
                    q.page = PAGE_OP_ROSTER_NOTE; q.note_next = PAGE_OP_ARMOUR_UP; q.squad_row = SQUAD_ROW_ADD;
                    assert(tap(&q, INPUT_DOWN) == MENU_MOVE && q.squad_row == SQUAD_ROW_CONTINUE);
                    assert(tap(&q, INPUT_ACCEPT) == MENU_ACCEPT && q.page == PAGE_OP_ARMOUR_UP && q.note_next == 0);   /* CONTINUE: on to ARMOUR UP */
                    q.page = PAGE_OP_ROSTER_NOTE; q.note_next = 0;
                    tap(&q, INPUT_BACK);
                    assert(q.page == PAGE_OP_CONTRACTS);   /* B is CONTINUE; nothing queued: the contract list */
                }
                m.page = PAGE_OUTPOST;
            }
            tap(&m, INPUT_DOWN);
            assert(m.op_row == OP_ROW_PROFILE);
            assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_PROFILE);
            tap(&m, INPUT_BACK);
            tap(&m, INPUT_DOWN);
            assert(m.op_row == OP_ROW_FIELDOPS);   /* the FIELD OPS (VMU) row, after PROFILE */
            assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_FIELDOPS);
            assert(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_OUTPOST);   /* B goes back to the hub */
            tap(&m, INPUT_DOWN);
            assert(m.op_row == OP_ROW_STORY);   /* wraps to main progression */
            assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_STORY);
            {   /* STORY (docs/archive/outpost/OUTPOST_CHAIN_API.md): CONTINUE -> the briefing of the next contract; CONTRACTS -> the list; START is launch 13 */
                const uint32_t chain0 = m.op.chain;
                m.con_present = OPC_ALL;
                assert(m.story_menu_row == 0 && m.launch_level == 0 && opc_next(m.op.chain) == 1);
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_BRIEFING && m.brief_n == 1 && m.brief_row == BRIEF_ROW_START && m.launch_level == 0);
                tap(&m, INPUT_UP);
                assert(m.brief_row == BRIEF_ROW_DIFFICULTY && ops_mission_difficulty(&m.op) == FF_DIFF_NORMAL);
                m.op_dirty = 0;
                assert(tap(&m, INPUT_RIGHT) == MENU_MOVE && ops_mission_difficulty(&m.op) == FF_DIFF_HEROIC && m.op_dirty);   /* DIFFICULTY is the only choice */
                assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.launch_level == 0);   /* A on DIFFICULTY does not launch */
                tap(&m, INPUT_LEFT); tap(&m, INPUT_LEFT); tap(&m, INPUT_LEFT);
                assert(ops_mission_difficulty(&m.op) == FF_DIFF_LEGENDARY);   /* wraps */
                ops_set_mission_difficulty(&m.op, FF_DIFF_NORMAL);
                tap(&m, INPUT_DOWN);
                assert(m.brief_row == BRIEF_ROW_START && tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.launch_level == 13 && m.launch_contract == 1);
                m.launch_level = 0;
                tap(&m, INPUT_BACK);
                assert(m.page == PAGE_OP_STORY);   /* B returns to where the briefing was opened from */
                tap(&m, INPUT_DOWN);
                assert(m.story_menu_row == 1 && tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_CONTRACTS && m.con_row == 0 && m.launch_level == 0);
                tap(&m, INPUT_DOWN);
                assert(m.con_row == 1 && tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.page == PAGE_OP_CONTRACTS && m.launch_level == 0);   /* contract 2 is locked: the card says why */
                tap(&m, INPUT_UP); tap(&m, INPUT_UP);
                assert(m.con_row == OPC_CONTRACTS - 1);   /* wraps */
                assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT);   /* contract 27: locked, and on disc 2 */
                m.con_row = 0;
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_BRIEFING && m.brief_n == 1 && m.brief_from == PAGE_OP_CONTRACTS);
                tap(&m, INPUT_BACK);
                assert(m.page == PAGE_OP_CONTRACTS);
                tap(&m, INPUT_BACK);
                assert(m.page == PAGE_OP_STORY);
                m.op.chain = (1u << OPC_DISC1_LAST) - 1u;   /* disc 1 done: the next contract is on disc 2 */
                m.story_menu_row = 0; m.con_present = (1u << OPC_DISC1_LAST) - 1u;   /* only disc 1's maps are in the drive */
                assert(opc_next(m.op.chain) == OPC_DISC1_LAST + 1u && tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_BRIEFING && m.brief_n == OPC_DISC1_LAST + 1);   /* open but on disc 2: the briefing opens */
                m.brief_row = BRIEF_ROW_START;
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.launch_level == 13 && m.launch_contract == OPC_DISC1_LAST + 1);   /* START: main.c asks for the disc (disc_prompt_ensure) */
                m.launch_level = 0;
                m.brief_n = OPC_DISC1_LAST + 2;   /* locked: the one before it is not cleared */
                assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.launch_level == 0);
                tap(&m, INPUT_BACK);
                m.op.chain = OPC_ALL;   /* all cleared: CONTINUE opens the list, nothing starts by itself */
                m.page = PAGE_OUTPOST; m.op_row = OP_ROW_STORY;
                assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_STORY && m.story_menu_row == 1);
                m.story_menu_row = 0;
                assert(opc_next(m.op.chain) == 0 && tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_OP_CONTRACTS && m.launch_level == 0);
                m.op.chain = chain0; m.con_present = OPC_ALL;
                m.page = PAGE_OP_CONTRACTS;
            }
            tap(&m, INPUT_BACK); tap(&m, INPUT_BACK);
            assert(m.page == PAGE_OUTPOST);
            tap(&m, INPUT_UP);
            assert(m.op_row == OP_ROW_FIELDOPS);   /* wraps to the last row, FIELD OPS (VMU) */
            m.op_row = OP_ROW_FIREFIGHT;
            assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT);
        }
        assert(m.page == PAGE_FIREFIGHT && m.ff_row == 0 && m.ff_side == 0 && m.launch_level == 0);
        m.ff_sides = 7u;   /* QUARANTINE on this disc too: offered with the switch, never without it */
        m.ff_side = 1;
        tap(&m, INPUT_RIGHT);
        assert(m.ff_side == (OUTPOST_RELEASE ? 2 : 0));
        m.ff_side = 0;
        m.ff_sides = 3u;
        tap(&m, INPUT_RIGHT);
        assert(m.ff_side == 1);   /* COVENANT */
        tap(&m, INPUT_RIGHT);
        assert(m.ff_side == 0);   /* wraps */
        m.ff_sides = 2u | 2u << MENU_FF_DISC_SHIFT;   /* F-FF-DISC-PROMPT: a disc 1, FLOOD on disc 2: a pick too (START asks for disc 2) */
        tap(&m, INPUT_RIGHT);
        assert(m.ff_side == 1);
        tap(&m, INPUT_LEFT);
        assert(m.ff_side == 0);
        tap(&m, INPUT_LEFT);
        assert(m.ff_side == 1);
        m.ff_sides = 2u;   /* a disc 1: COVENANT only, FLOOD nowhere to ask for */
        tap(&m, INPUT_RIGHT);
        assert(m.ff_side == 1);
        tap(&m, INPUT_LEFT);
        assert(m.ff_side == 1);   /* nothing else to pick */
        tap(&m, INPUT_DOWN);
        assert(m.ff_row == 1 && m.ff_arena == 0);   /* ARENA */
        tap(&m, INPUT_RIGHT);
        assert(m.ff_arena == 1);   /* TERMINUS */
        tap(&m, INPUT_RIGHT);
        assert(m.ff_arena == 0);   /* wraps */
        tap(&m, INPUT_LEFT);
        assert(m.ff_arena == 1);
        m.ff_arenas[1] = 0x0Fu;   /* the side's host (b30) offers the flat two and BEACHHEAD, HIGH GROUND (69, addendum 3 A) */
        tap(&m, INPUT_RIGHT);
        assert(m.ff_arena == 2);   /* BEACHHEAD */
        tap(&m, INPUT_RIGHT);
        assert(m.ff_arena == 3);   /* HIGH GROUND */
        tap(&m, INPUT_RIGHT);
        assert(m.ff_arena == 0);   /* wraps past the c40 arenas this host has not */
        tap(&m, INPUT_LEFT);
        assert(m.ff_arena == 3);
        m.ff_arenas[1] = 0x33u;   /* a c40 host: the flat two, ICEFALL, WHITEOUT */
        menu_ff_arena_fit(&m);
        assert(m.ff_arena == 0);   /* HIGH GROUND is not there: back to PURGATORY */
        tap(&m, INPUT_LEFT);
        assert(m.ff_arena == 5);   /* WHITEOUT */
        m.ff_arenas[1] = 0u;   /* unknown: the flat two, as before */
        menu_ff_arena_fit(&m);
        tap(&m, INPUT_RIGHT);
        assert(m.ff_arena == 1);
        assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.launch_level == 0);
        tap(&m, INPUT_DOWN);
        m.dirty = 0;   /* earlier steps changed settings; the rows below must not */
        assert(m.ff_row == MENU_FF_ROW_DIFF && MENU_FF_ROW_DIFF == 2 && ffd_level_from_flags(m.ff_table.flags) == FF_DIFF_NORMAL);   /* DIFFICULTY, right after ARENA: NORMAL by default */
        {
            const uint8_t others = (uint8_t)(m.ff_table.flags & 0x0Fu);   /* FRAME RATE and PLAYERS stay as they are */
            assert(tap(&m, INPUT_RIGHT) == MENU_MOVE && ffd_level_from_flags(m.ff_table.flags) == FF_DIFF_HEROIC);
            tap(&m, INPUT_RIGHT);
            assert(ffd_level_from_flags(m.ff_table.flags) == FF_DIFF_LEGENDARY);
            tap(&m, INPUT_RIGHT);
            assert(ffd_level_from_flags(m.ff_table.flags) == FF_DIFF_EASY);   /* wraps */
            tap(&m, INPUT_LEFT);
            assert(ffd_level_from_flags(m.ff_table.flags) == FF_DIFF_LEGENDARY);   /* and back */
            tap(&m, INPUT_LEFT); tap(&m, INPUT_LEFT);
            assert(ffd_level_from_flags(m.ff_table.flags) == FF_DIFF_NORMAL && (m.ff_table.flags & 0x0Fu) == others && (m.ff_table.flags & 0x70u) == 0x20u);   /* kept as level + 1 in bits 4-6 */
            assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.launch_level == 0 && !m.dirty);   /* kept in HALOFIRE, not a HALOCFG setting */
        }
        tap(&m, INPUT_DOWN);
        assert(m.ff_row == MENU_FF_ROW_FPS && !(m.ff_table.flags & FFR_FLAG_FPS30));   /* FRAME RATE: 60 by default */
        tap(&m, INPUT_RIGHT);
        assert(m.ff_table.flags & FFR_FLAG_FPS30);   /* 30 */
        tap(&m, INPUT_LEFT);
        assert(!(m.ff_table.flags & FFR_FLAG_FPS30));   /* 60 again */
        assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.launch_level == 0 && !m.dirty);   /* not a HALOCFG setting */
        tap(&m, INPUT_DOWN);
        assert(m.ff_row == MENU_FF_ROW_PLAYERS);   /* PLAYERS (its own test is firefight_players_test; this step keeps the walk down the page) */
        tap(&m, INPUT_DOWN);
        assert(m.ff_row == MENU_FF_ROW_START);   /* START */
        tap(&m, INPUT_DOWN);
        assert(m.ff_row == MENU_FF_ROW_SCORES);   /* HIGH SCORES */
        m.ff_table.count = 3;
        tap(&m, INPUT_ACCEPT);
        assert(m.page == PAGE_FF_SCORES && m.ff_score_row == 0);
        tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN);
        assert(m.ff_score_row == 2);
        tap(&m, INPUT_DOWN);
        assert(m.ff_score_row == 0);   /* wraps */
        tap(&m, INPUT_UP);
        assert(m.ff_score_row == 2);
        tap(&m, INPUT_BACK);
        assert(m.page == PAGE_FIREFIGHT && m.ff_row == MENU_FF_ROW_SCORES);
        if (!OUTPOST_RELEASE) {
            tap(&m, INPUT_DOWN);
            assert(m.ff_row == MENU_FF_ROW_CODEX);   /* CODEX: the three bots (src/firefight_bots.h) */
            assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_FF_CODEX && m.ff_codex_row == 0 && m.ff_codex_scroll == 0);
            assert(tap(&m, INPUT_LEFT) == MENU_SILENT && m.ff_codex_scroll == 0);   /* nothing to scroll back to */
            menu_codex_max_scroll = 5;   /* menu_draw.c sets the real limit each frame: the wrapped profile's lines past the window */
            assert(tap(&m, INPUT_RIGHT) == MENU_MOVE && m.ff_codex_scroll == 1);
            for (int i = 0; i < 9; i++) tap(&m, INPUT_RIGHT);
            assert(m.ff_codex_scroll == 5);   /* stops at the limit */
            tap(&m, INPUT_TAB_PREV);
            assert(m.ff_codex_scroll == 0);   /* L: a page back, to the top */
            tap(&m, INPUT_TAB_NEXT);
            assert(m.ff_codex_scroll == 5);
            tap(&m, INPUT_DOWN);
            assert(m.ff_codex_row == 1 && m.ff_codex_scroll == 0);   /* another bot starts at its top */
            tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN);
            assert(m.ff_codex_row == 0);   /* wraps over FFB_BOTS == 3 */
            tap(&m, INPUT_UP);
            assert(m.ff_codex_row == FFB_BOTS - 1);
            tap(&m, INPUT_BACK);
            assert(m.page == PAGE_FIREFIGHT && m.ff_row == MENU_FF_ROW_CODEX);
            tap(&m, INPUT_DOWN);
            assert(m.ff_row == 0);   /* FIGHT again */
        } else {
            tap(&m, INPUT_DOWN);
            assert(m.ff_row == 0);   /* release: HIGH SCORES wraps to FIGHT, bot cards live in CODEX -> PEOPLE */
        }
        for (int i = 0; i < MENU_FF_ROW_SCORES; i++) tap(&m, INPUT_DOWN);   /* down to HIGH SCORES (PLAYERS and DIFFICULTY are rows more than before) */
        assert(m.ff_row == MENU_FF_ROW_SCORES);
        tap(&m, INPUT_UP);
        assert(m.ff_row == MENU_FF_ROW_START);   /* START */
        m.ff_sides = 0u;   /* no host: START does nothing */
        assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.page == PAGE_FIREFIGHT && m.launch_level == 0);
        {   /* F-FF-DISC-PROMPT: FLOOD on disc 2 only: START goes ahead (main.c ff_disc_ready asks for the disc) */
            const int side = m.ff_side;
            m.ff_side = 0; m.ff_sides = 2u | 2u << MENU_FF_DISC_SHIFT;
            assert(!menu_ff_side_ok(&m, 0) && menu_ff_side_pickable(&m, 0) && menu_ff_side_disc(&m, 0) == 2);
            assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.launch_level == 9 && m.page == PAGE_MAIN);
            m.launch_level = 0; m.page = PAGE_FIREFIGHT; m.ff_row = MENU_FF_ROW_START; m.ff_side = side;
        }
        m.ff_sides = 2u;
        tap(&m, INPUT_ACCEPT);
        assert(m.launch_level == 9 && m.page == PAGE_MAIN);
        m.launch_level = 0;
        tap(&m, INPUT_ACCEPT);   /* the page again: B goes back to the main menu (through the hub with OUTPOST_RELEASE) */
        if (OUTPOST_RELEASE) { assert(m.page == PAGE_OUTPOST); m.op_row = OP_ROW_FIREFIGHT; tap(&m, INPUT_ACCEPT); }
        assert(m.page == PAGE_FIREFIGHT);
        tap(&m, INPUT_BACK);
        if (OUTPOST_RELEASE) { assert(m.page == PAGE_OUTPOST); tap(&m, INPUT_BACK); }
        assert(m.page == PAGE_MAIN && m.main_row == menu_main_row_of(MAIN_FIREFIGHT));
        m.main_row = menu_main_row_of(MAIN_EXTRAS);
    }
    if (DISCOGRAPHY_MODE) {   /* DISCOGRAPHY (under EXTRAS): the list, an album, the player; menu level only, never over a campaign in progress */
        assert(m.main_row == menu_main_row_of(MAIN_EXTRAS));
        tap(&m, INPUT_ACCEPT); tap(&m, INPUT_DOWN);   /* EXTRAS, DISCOGRAPHY */
        assert(m.page == PAGE_EXTRAS && m.extras_row == EXTRAS_DISCOG);
        memset(m.dg_present, 1, sizeof(m.dg_present));   /* main.c probes the disc: every track is on it here */
        assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_DISCOG && m.dg_view == DG_VIEW_LIST && m.launch_level == 0);
        tap(&m, INPUT_DOWN);
        assert(m.dg_row == 1);   /* the HALO album (row 0 is PLAY ALL) */
        tap(&m, INPUT_UP);
        assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.dg_view == DG_VIEW_PLAYER);   /* PLAY ALL */
        assert(m.dg_player.active && m.dg_player.scope == -1 && m.dg_player.flat == 0 && !m.dg_player.paused && m.dg_player.loop == DP_LOOP_OFF);
        assert(m.dg_button == DG_BUTTON_PAUSE);
        tap(&m, INPUT_ACCEPT);
        assert(m.dg_player.paused);   /* PLAY / PAUSE */
        tap(&m, INPUT_RIGHT);
        assert(m.dg_button == DG_BUTTON_NEXT);
        tap(&m, INPUT_ACCEPT);
        assert(m.dg_player.flat == 1 && m.dg_player.paused);   /* NEXT keeps the pause */
        tap(&m, INPUT_RIGHT);
        tap(&m, INPUT_ACCEPT);
        assert(m.dg_player.loop == DP_LOOP_ONE);
        tap(&m, INPUT_RIGHT);
        tap(&m, INPUT_ACCEPT);
        assert(m.dg_player.loop == DP_LOOP_ALL);   /* LOOP ALL replaces LOOP 1 */
        tap(&m, INPUT_RIGHT);
        assert(m.dg_button == DG_BUTTON_BACK);   /* wraps */
        tap(&m, INPUT_ACCEPT);
        assert(m.dg_player.flat == 0);   /* BACK: the track before */
        tap(&m, INPUT_BACK);
        assert(m.page == PAGE_DISCOG && m.dg_view == DG_VIEW_LIST && m.dg_player.active);   /* B from the player: the list, the music goes on */
        tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN);
        assert(m.dg_row == 2);
        tap(&m, INPUT_ACCEPT);
        assert(m.dg_view == DG_VIEW_ALBUM && m.dg_album == 1 && m.dg_row == 0);   /* DC EVOLVED (PLAY ALL, HALO, DC EVOLVED) */
        tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN);
        assert(m.dg_row == 2);
        tap(&m, INPUT_ACCEPT);
        assert(m.dg_view == DG_VIEW_PLAYER && m.dg_player.scope == 1 && m.dg_player.flat == DISCOG_T_WELD);
        tap(&m, INPUT_BACK);
        assert(m.dg_view == DG_VIEW_ALBUM);
        tap(&m, INPUT_BACK);
        assert(m.dg_view == DG_VIEW_LIST);
        tap(&m, INPUT_BACK);
        assert(m.page == PAGE_EXTRAS && !m.dg_player.active && m.extras_row == EXTRAS_DISCOG);   /* leaving the page stops the player */
        memset(m.dg_present, 0, sizeof(m.dg_present));
        m.dg_present[DISCOG_T_HOLD] = 1;   /* a disc with one track: PLAY ALL and the one album only */
        tap(&m, INPUT_ACCEPT);
        tap(&m, INPUT_DOWN);
        assert(m.dg_row == 1);
        tap(&m, INPUT_DOWN);
        assert(m.dg_row == 0);   /* two rows: PLAY ALL, OUTPOST */
        tap(&m, INPUT_BACK);
        tap(&m, INPUT_BACK);
        assert(m.page == PAGE_MAIN);
        m.main_row = MAIN_ROWS - 1;
        tap(&m, INPUT_DOWN);
        assert(m.main_row == 0);   /* the list wraps */
    }
    {   /* a campaign running (her ruling 2026-10-25): OUTPOST FIREFIGHT, DREAMCAST MAGIC and DISCOGRAPHY are not listed at all; CAMPAIGN (RESUME), SETTINGS, VIDEO, CONTROLS and CREDITS stay; from the title every row shows */
        const int modes = FIREFIGHT_MODE + 1;   /* OUTPOST FIREFIGHT and EXTRAS */
        menu_t h;
        menu_init(&h);
        h.page = PAGE_MAIN;
        assert(menu_main_rows(&h) == MAIN_ROWS && menu_main_shown_row_of(&h, MAIN_FIREFIGHT) == menu_main_row_of(MAIN_FIREFIGHT));
        for (int i = 0; i < MAIN_ROWS; i++) assert(menu_main_row_of(menu_main_id(&h, i)) == i && menu_main_id(&h, i) != MAIN_RECORDINGS && menu_main_id(&h, i) != MAIN_GALLERY && menu_main_id(&h, i) != MAIN_DISCOGRAPHY);   /* the three are EXTRAS' rows */
        h.main_row = menu_main_row_of(MAIN_SETTINGS);
        h.campaign_active = 1;
        assert(menu_main_rows(&h) == MAIN_ROWS - modes - 2);   /* the three modes, MULTIPLAYER and CREDITS (the real roll is the title's) */
        assert(menu_main_shown_row_of(&h, MAIN_MULTIPLAYER) == -1);
        assert(menu_main_id(&h, 0) == MAIN_CAMPAIGN && menu_main_id(&h, 1) == MAIN_SETTINGS);
        assert(menu_main_shown_row_of(&h, MAIN_FIREFIGHT) == -1 && menu_main_shown_row_of(&h, MAIN_EXTRAS) == -1 && menu_main_shown_row_of(&h, MAIN_CREDITS) == -1);
        assert(menu_main_id(&h, 99) == MAIN_CAMPAIGN && menu_main_id(&h, -1) == MAIN_CAMPAIGN);
        tap(&h, 0);
        assert(h.main_row == 1);   /* the cursor stayed on SETTINGS when the campaign started */
        tap(&h, INPUT_DOWN);
        assert(h.main_row == 0);   /* two rows: the list wraps after SETTINGS */
        tap(&h, INPUT_UP);
        assert(h.main_row == 1 && menu_main_id(&h, h.main_row) == MAIN_SETTINGS);
        h.main_row = 0;
        for (int row = 0; row < menu_main_rows(&h); row++) {   /* A on a shown row never reaches a hidden mode */
            h.page = PAGE_MAIN; h.main_row = row; h.launch_level = 0;
            tap(&h, INPUT_ACCEPT);
            assert(h.launch_level != 6 && h.launch_level != 9 && h.page != PAGE_FIREFIGHT && h.page != PAGE_DISCOG);
            h.launch_level = 0;
        }
        h.page = PAGE_MAIN; h.main_row = 1;   /* the campaign ends with the cursor on SETTINGS: it follows to its row of the full list */
        h.campaign_active = 0;
        tap(&h, 0);
        assert(menu_main_rows(&h) == MAIN_ROWS && h.main_row == menu_main_row_of(MAIN_SETTINGS));
        h.main_row = menu_main_row_of(MAIN_EXTRAS);   /* a campaign starts with the cursor on a mode that goes away: CAMPAIGN */
        h.campaign_active = 1;
        tap(&h, 0);
        assert(h.main_row == 0);
        h.campaign_active = 0;
        tap(&h, 0);
        assert(h.main_row == 0);
        h.campaign_active = 1; h.run_active = 1;   /* an OUTPOST / FIREFIGHT run: VIDEO is not listed (not greyed), VIDEO stays on the title's menu; DEBUG neither */
        menu_dev_image = 1;
        assert(menu_settings_rows(&h) == SETTINGS_ROWS - 1);
        for (int row = 0; row < menu_settings_rows(&h); row++) assert(menu_settings_row_id(&h, row) != SROW_VIDEO && menu_settings_row_id(&h, row) != SROW_DEBUG);
        h.page = PAGE_SETTINGS; h.settings_row = SETTINGS_ROWS - 1;   /* past the shorter list: clamped */
        tap(&h, 0);
        assert(h.settings_row == SETTINGS_ROWS - 2 && menu_settings_row_id(&h, h.settings_row) == SROW_DEFAULTS);
        h.video.particles = 0;
        tap(&h, INPUT_ACCEPT); assert(h.page == PAGE_DEFAULTS_CONFIRM); tap(&h, INPUT_DOWN); tap(&h, INPUT_ACCEPT);
        assert(h.video.particles == 0);   /* RESTORE ALL DEFAULTS leaves a run's video alone */
        tap(&h, INPUT_BACK);
        assert(h.page == PAGE_PAUSE);   /* the hub goes back to the pause list over a running game */
        menu_dev_image = 0;
        h.campaign_active = 0; h.run_active = 0;
        assert(menu_settings_rows(&h) == SETTINGS_ROWS);
    }
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_TITLE);
    tap(&m, INPUT_ACCEPT);
    m.main_row = menu_main_row_of(MAIN_SETTINGS);
    tap(&m, INPUT_ACCEPT);
    sgo(&m, SROW_CONTROLS);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_CONTROLS);
    assert(m.controls.scheme == SCHEME_FACE_MOVE && !m.controls.invert_y && m.controls.look_sens == 5);   /* SOUTHPAW is the default (user 2026-10-23) */
    tap(&m, INPUT_ACCEPT);
    assert(m.controls.scheme == SCHEME_DUAL_STICK);   /* A cycles the scheme */
    tap(&m, INPUT_LEFT);
    assert(m.controls.scheme == SCHEME_FACE_MOVE);
    tap(&m, INPUT_LEFT);
    assert(m.controls.scheme == SCHEME_CLASSIC);
    tap(&m, INPUT_LEFT);
    assert(m.controls.scheme == SCHEME_CLASSIC_MOUSE);   /* LEFT wraps (CLASSIC + MOUSE is the fifth) */
    m.controls_row = CROW_REMAP;   /* its layout is fixed: the save has no room for its map (settings.c), so REMAP stays shut */
    assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.page == PAGE_CONTROLS);
    m.controls_row = CROW_SCHEME;   /* FISHING ROD (EXP), the last row, always listed (Gouache): UP from the top lands on it; LEFT / RIGHT turn it ON / OFF with or without a rod */
    tap(&m, INPUT_UP);
    assert(m.controls_row == CROW_ROD && CROW_ROD == CONTROLS_ROWS - 1 && !m.controls.rod_on);
    tap(&m, INPUT_RIGHT);
    assert(m.controls.rod_on == 1);
    menu_rod_seen = 0;
    assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && !m.controls.rod_level);   /* A levels a rod: none here */
    menu_rod_seen = 1; menu_rod_g[0] = -2.6f; menu_rod_g[1] = 10.6f; menu_rod_g[2] = 0.2f;
    tap(&m, INPUT_ACCEPT);
    assert(m.controls.rod_level == 1 && m.controls.rod_rest[0] == -3 && m.controls.rod_rest[1] == 11 && m.controls.rod_rest[2] == 0 && m.controls.rod_on == 1);
    menu_rod_seen = 0;
    tap(&m, INPUT_LEFT);
    assert(!m.controls.rod_on);
    tap(&m, INPUT_DOWN);
    assert(m.controls_row == CROW_SCHEME);
    tap(&m, INPUT_RIGHT);
    tap(&m, INPUT_RIGHT);
    tap(&m, INPUT_RIGHT);
    assert(m.controls.scheme == SCHEME_DUAL_STICK);
    tap(&m, INPUT_DOWN);
    assert(m.controls_row == CROW_SECOND_STICK && m.controls.second_stick == STICK2_AUTO && controls_second_stick_mode == STICK2_AUTO);   /* #442: AUTO, ON, OFF, wrapping both ways; the mode applies at once */
    tap(&m, INPUT_RIGHT); assert(m.controls.second_stick == STICK2_ON && controls_second_stick_mode == STICK2_ON);
    tap(&m, INPUT_RIGHT); assert(m.controls.second_stick == STICK2_OFF && controls_second_stick_mode == STICK2_OFF);
    tap(&m, INPUT_RIGHT); assert(m.controls.second_stick == STICK2_AUTO && controls_second_stick_mode == STICK2_AUTO);
    tap(&m, INPUT_LEFT); assert(m.controls.second_stick == STICK2_OFF);
    tap(&m, INPUT_ACCEPT); assert(m.controls.second_stick == STICK2_AUTO);   /* A steps like the scheme row */
    tap(&m, INPUT_DOWN);
    assert(m.controls_row == CROW_LOOK_SPEED);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_RIGHT);
    assert(m.controls_row == CROW_LOOK_SPEED && m.controls.look_sens == 10);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_LEFT);
    assert(m.controls.look_sens == 1);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.controls_row == CROW_INVERT && m.controls.invert_y);
    tap(&m, INPUT_DOWN);
    assert(m.controls_row == CROW_RUMBLE);
    tap(&m, INPUT_DOWN);
    assert(m.controls_row == CROW_HEARTBEAT);   /* F-RUMBLE-HEARTBEAT: between RUMBLE STRENGTH and REMAP CONTROLS */
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_REMAP && m.controls_row == CROW_REMAP);
    /* remap: pick a row and slot, accept starts a capture, the device reader gives the input back */
    assert(m.remap_row == 0 && m.remap_slot == 0 && !m.remap_capture);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_RIGHT);
    assert(m.remap_row == 1 && m.remap_slot == 1);
    tap(&m, INPUT_ACCEPT);
    assert(m.remap_capture);
    m.dirty = 0;
    menu_remap_apply(&m, IN_KEY + KEY_SPACE);
    assert(!m.remap_capture && m.dirty && m.controls.maps[SCHEME_DUAL_STICK].slot[ACT_BACK][1].input == IN_KEY + KEY_SPACE);
    tap(&m, INPUT_ACCEPT);
    menu_remap_apply(&m, 0);   /* cancelled: nothing changes */
    assert(m.controls.maps[SCHEME_DUAL_STICK].slot[ACT_BACK][1].input == IN_KEY + KEY_SPACE);
    tap(&m, INPUT_ACCEPT);
    menu_remap_apply(&m, CONTROLS_CAPTURE_CLEAR);   /* START clears the slot */
    assert(m.controls.maps[SCHEME_DUAL_STICK].slot[ACT_BACK][1].input == 0);
    /* b12: START (INPUT_ACCEPT) is still held after the clear. The device reader's frame order (controls_dc_service_capture): settle, then update.
     * The held press must not open the capture again, nor BACK (ESC clears too) leave the page; once let go, the next press opens it as before. */
    menu_update(&m, 0, now += 20);   /* the clear frame itself: the capture hands the menu 0 */
    for (int i = 0; i < 4; i++) {
        menu_update(&m, menu_remap_settle(&m, INPUT_ACCEPT | (i & 1 ? INPUT_BACK : 0)), now += 20);
        assert(!m.remap_capture && m.page == PAGE_REMAP);
    }
    menu_update(&m, menu_remap_settle(&m, 0), now += 20);
    assert(!m.remap_settle);
    menu_update(&m, menu_remap_settle(&m, INPUT_ACCEPT), now += 20);
    assert(m.remap_capture);
    menu_remap_apply(&m, 0);
    menu_update(&m, menu_remap_settle(&m, 0), now += 20);
    for (int i = 0; i < REMAP_ROWS - 1; i++) tap(&m, INPUT_DOWN);
    assert(m.remap_row == 0);   /* wraps back to the top */
    tap(&m, INPUT_UP);
    assert(m.remap_row == ACT_COUNT);
    controls_bind(&m.controls.maps[SCHEME_DUAL_STICK], ACT_JUMP, 0, IN_PAD + PAD_DDOWN);
    tap(&m, INPUT_ACCEPT);   /* the last row restores this scheme */
    assert(m.controls.maps[SCHEME_DUAL_STICK].slot[ACT_JUMP][0].input == IN_PAD + PAD_A);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_CONTROLS && m.controls_row == CROW_REMAP);
    {   /* #516: SOUTHPAW's REMAP is a row per pad button with a TAP and a HOLD slot: A opens a slot's list, LEFT / RIGHT steps it, A keeps, B cancels, Y puts that slot back */
        controls_map_t *sp = &m.controls.maps[SCHEME_FACE_MOVE];
        m.controls.scheme = SCHEME_FACE_MOVE;
        controls_scheme_defaults(sp, SCHEME_FACE_MOVE);
        m.remap_slot = 1;   /* a stale slot from another page: the page opens on the TAP */
        tap(&m, INPUT_ACCEPT);
        assert(m.page == PAGE_REMAP && m.remap_row == 0 && m.remap_slot == 0 && !m.remap_pick && menu_remap_button_input(0) == IN_PAD + PAD_DUP);
        tap(&m, INPUT_RIGHT);
        assert(m.remap_slot == 1);
        tap(&m, INPUT_ACCEPT);
        assert(m.remap_pick);
        tap(&m, INPUT_BACK);
        assert(!m.remap_pick && m.page == PAGE_REMAP && controls_button_action(sp, IN_PAD + PAD_DUP, 1) == ACT_FLASHLIGHT);   /* B cancels the list, not the page */
        tap(&m, INPUT_ACCEPT);
        tap(&m, INPUT_RIGHT);   /* past the last action: NONE */
        m.dirty = 0;
        tap(&m, INPUT_ACCEPT);
        assert(!m.remap_pick && m.dirty && controls_button_action(sp, IN_PAD + PAD_DUP, 1) == -1 && controls_button_action(sp, IN_PAD + PAD_DUP, 0) == ACT_JUMP);
        tap(&m, INPUT_DEFAULT);   /* Y: this slot back, the tap untouched */
        assert(controls_button_action(sp, IN_PAD + PAD_DUP, 1) == ACT_FLASHLIGHT && controls_button_action(sp, IN_PAD + PAD_DUP, 0) == ACT_JUMP);
        tap(&m, INPUT_LEFT);
        assert(m.remap_slot == 0);
        for (int i = 0; i < PAD_DIGITALS; i++) tap(&m, INPUT_DOWN);   /* the first stick direction: no hold slot */
        assert(m.remap_row == PAD_DIGITALS && menu_remap_button_input(m.remap_row) == IN_PAD + PAD_LS_UP);
        tap(&m, INPUT_RIGHT);
        assert(m.remap_slot == 0);
        tap(&m, INPUT_BACK);
        assert(m.page == PAGE_CONTROLS);
        m.controls.scheme = SCHEME_DUAL_STICK;
    }
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_GUIDE);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_CONTROLS && m.controls_row == CROW_GUIDE);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.controls.scheme == SCHEME_FACE_MOVE && !m.controls.invert_y && m.controls.look_sens == 5);   /* RESTORE DEFAULTS: SOUTHPAW */
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_SETTINGS);
    sgo(&m, SROW_VIDEO);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_VIDEO);
    assert(!m.video.widescreen && m.video.res_index == VIDEO_RES_DEFAULT && video_res_width[m.video.res_index] == 640);
    assert(video_res_width[0] == 320);   /* the 320x240 video mode */
    /* the tabs (menu.h video_tab_rows): at most 6 rows, QUALITY only on DISPLAY, every option on exactly one tab */
    assert(m.video_tab == VIDEO_TAB_DISPLAY && video_tab_row_count[VIDEO_TAB_DISPLAY] == 8 && video_tab_row_count[VIDEO_TAB_CAMERA] == 1 && video_tab_rows[VIDEO_TAB_CAMERA][0] == VROW_CAMPAIGN_FOV);   /* DISPLAY 8 rows (FILTER on EFFECTS since 2026-11-13; ANTI-ALIASING gone 2026-12-05), CAMERA 1: FIELD OF VIEW alone (#307; BRIGHTNESS / CONTRAST #510 and VIGNETTE / GRAIN #511 gone) */
    assert(video_tab_row_count[VIDEO_TAB_DISTANCE] == 5 && video_tab_rows[VIDEO_TAB_DISTANCE][1] == VROW_OBJECT_DISTANCE && video_tab_rows[VIDEO_TAB_DISTANCE][2] == VROW_FAR_PROPS);
    /* FAR PROPS (user 2026-10-29): every preset ON, a new install ON, the row toggles and reads CUSTOM */
    for (int p = 0; p < VIDEO_PRESETS; p++) assert(video_presets[p].far_props == 1);
    assert(m.video.far_props == 1 && video_preset_of(&m.video) != VIDEO_PRESET_CUSTOM);
    { video_t t = m.video; t.far_props = 0; assert(video_preset_of(&t) == VIDEO_PRESET_CUSTOM); video_apply_preset(&t, VIDEO_PRESET_DEFAULT); assert(t.far_props == 1); }
    /* her spec 2026-11-12: OBJECTS = OBJECT DETAIL, CUTSCENE DETAIL, OBJECT SHADOWS, ARMOUR DETAIL, CHEST MOTION; OBJECT LIGHTING sits on LIGHTING (was SHINE), FLASHLIGHT ON OBJECTS has no row (ON everywhere), the three SHINE rows are gone */
    assert(video_tab_row_count[VIDEO_TAB_OBJECTS] == 6 && video_tab_rows[VIDEO_TAB_OBJECTS][5] == VROW_AGE && video_tab_rows[VIDEO_TAB_OBJECTS][2] == VROW_OBJECT_LIGHTING);   /* OBJECT LIGHTING: a row again (her order 2026-11-18, #437; no row 2026-11-12 (the LIGHTING tab is gone) */
    assert(video_tab_row_count[VIDEO_TAB_RENDER] == 11 && video_tab_rows[VIDEO_TAB_RENDER][2] == VROW_DEBUG_GRENADE_FLEE);   /* #122 GRENADE FLEE, the RENDER tab's third row; then the six flashlight rows and the two lamp rows (F-LIGHT-MODES) */
    {   /* F-FLASH-TUNE: DEBUG > RENDER rows 4..9 (BEAM, then the five values), a dev image only, LEFT / RIGHT step, A does nothing, never saved, never CUSTOM, a release image keeps the release look */
        menu_t t; menu_init(&t);
        const int dev = menu_dev_image;
        for (int r = 0; r < FLT_ROWS; r++) assert(video_tab_rows[VIDEO_TAB_RENDER][4 + r] == (video_row_id_t)(VROW_FLASH_CORE + r) && t.video.flash_tune[r] == 0);
        assert(FLT_ROWS == 7 && FLT_FLASH_ROWS == 5 && VROW_FLASH_POWER == VROW_FLASH_CORE + FLT_POWER && VROW_LAMP_FILL == VROW_FLASH_CORE + FLT_FILL && VROW_LAMP_SWEEP == VROW_FLASH_CORE + FLT_SWEEP &&
               video_tab_rows[VIDEO_TAB_RENDER][3] == VROW_FLASH_BEAM && video_tab_rows[VIDEO_TAB_RENDER][10] == VROW_LAMP_SWEEP && 11 <= VIDEO_TAB_MAX_ROWS);
        assert(flt_value(FLT_FILL, 0) == 25 && flt_value(FLT_SWEEP, 0) == 80 && flt_value(FLT_FILL, -9) == 0 && flt_value(FLT_SWEEP, -9) == 0);   /* the defaults; both rows reach 0 (off) */
        menu_dev_image = 0;
        vgo(&t, VROW_FLASH_EDGE);
        assert(tap(&t, INPUT_LEFT) == MENU_SILENT && t.video.flash_tune[FLT_EDGE] == 0);   /* a release image: the row does nothing */
        menu_dev_image = 1;
        const int preset = video_preset_of(&t.video);
        assert(tap(&t, INPUT_ACCEPT) == MENU_SILENT && t.video.flash_tune[FLT_EDGE] == 0);   /* A: nothing */
        (void)(tap(&t, INPUT_LEFT) != MENU_SILENT && t.video.flash_tune[FLT_EDGE] == -1 && flt_value(FLT_EDGE, t.video.flash_tune[FLT_EDGE]) == 20);   /* one step in from SPOT C's 22 (#295) */
        assert(!(menu_video_row_ends(&t, VROW_FLASH_EDGE) & (MENU_END_FIRST | MENU_END_LAST)));
        for (int k = 0; k < 20; k++) tap(&t, INPUT_LEFT);
        assert(flt_value(FLT_EDGE, t.video.flash_tune[FLT_EDGE]) == 16 && (menu_video_row_ends(&t, VROW_FLASH_EDGE) & MENU_END_FIRST) && tap(&t, INPUT_LEFT) == MENU_SILENT);
        for (int k = 0; k < 20; k++) tap(&t, INPUT_RIGHT);
        assert(flt_value(FLT_EDGE, t.video.flash_tune[FLT_EDGE]) == 60 && (menu_video_row_ends(&t, VROW_FLASH_EDGE) & MENU_END_LAST));
        assert(video_preset_of(&t.video) == preset);   /* not a QUALITY knob */
        vgo(&t, VROW_FLASH_BEAM);   /* the shapes: CUSTOM now; either way SPOT A, RIGHT SPOT C, RIGHT SPOT B (the end), LEFT three times XBOX (the end) */
        assert(flt_beam_of(t.video.flash_tune) == -1 && menu_video_row_ends(&t, VROW_FLASH_BEAM) == 0 && tap(&t, INPUT_ACCEPT) == MENU_SILENT);
        assert(tap(&t, INPUT_RIGHT) != MENU_SILENT && flt_beam_of(t.video.flash_tune) == FLT_BEAM_SPOT_A && flt_value(FLT_EDGE, t.video.flash_tune[FLT_EDGE]) == 30);   /* SPOT A: the look before #295, a choice now */
        assert(tap(&t, INPUT_RIGHT) != MENU_SILENT && flt_beam_of(t.video.flash_tune) == FLT_BEAM_SPOT_C && t.video.flash_tune[FLT_EDGE] == 0 && t.video.flash_tune[FLT_POWER] == 0);   /* SPOT C: the release look (#295), every row at its default */
        assert(tap(&t, INPUT_RIGHT) != MENU_SILENT && flt_beam_of(t.video.flash_tune) == FLT_BEAM_SPOT_B && (menu_video_row_ends(&t, VROW_FLASH_BEAM) & MENU_END_LAST) && tap(&t, INPUT_RIGHT) == MENU_SILENT);
        tap(&t, INPUT_LEFT); tap(&t, INPUT_LEFT); tap(&t, INPUT_LEFT);
        assert(flt_beam_of(t.video.flash_tune) == FLT_BEAM_XBOX && flt_value(FLT_EDGE, t.video.flash_tune[FLT_EDGE]) == 45 && (menu_video_row_ends(&t, VROW_FLASH_BEAM) & MENU_END_FIRST) && tap(&t, INPUT_LEFT) == MENU_SILENT);
        menu_dev_image = 0;
        menu_sanitize(&t);
        for (int r = 0; r < FLT_ROWS; r++) assert(t.video.flash_tune[r] == 0);   /* a release image: the release look */
        menu_dev_image = dev;
    }
#ifndef VROW_SHADER_LAST
#define VROW_SHADER_LAST VROW_TEXTURE_FILTER   /* a release image: the row before WEAPON SHAKE (the WATER RIPPLES row that was the last went 2026-12-02) */
#endif
    int seen[VROW_SHADER_LAST + 1] = { 0 };
    for (int t = 0; t < VIDEO_TABS_ALL; ++t) {
        assert(video_tab_row_count[t] >= 1 && video_tab_row_count[t] <= VIDEO_TAB_MAX_ROWS);
        if (t == VIDEO_TAB_DISPLAY) assert(video_tab_rows[t][0] == VROW_QUALITY);
        else assert(video_tab_rows[t][0] != VROW_QUALITY);
        for (int r = 0; r < video_tab_row_count[t]; ++r) if (video_tab_rows[t][r] <= VROW_SHADER_LAST) seen[video_tab_rows[t][r]]++;
    }
    assert(seen[VROW_QUALITY] == 1);
    for (int id = VROW_QUALITY + 1; id <= VROW_SHADER_LAST; ++id)   /* every option on exactly one tab, but the three SHINE rows (locked), FLASHLIGHT ON OBJECTS (always on) and ANTI-ALIASING (removed 2026-12-05) are on none (her spec 2026-11-12) */
        assert(seen[id] == (id == VROW_WALL_REFLECTIONS || id == VROW_VEHICLE_REFLECTIONS || id == VROW_ARMOUR_REFLECTIONS || id == VROW_FLASHLIGHT || id == VROW_ANTI_ALIASING ? 0 : 1));   /* OBJECT LIGHTING: a row again (#437) */
    assert(tap(&m, INPUT_TAB_PREV) == MENU_MOVE && m.video_tab == VIDEO_TABS - 1 && m.video_row == 0);   /* L wraps to the last tab */
    assert(tap(&m, INPUT_TAB_NEXT) == MENU_MOVE && m.video_tab == VIDEO_TAB_DISPLAY);                    /* R wraps back */
    tap(&m, INPUT_UP);
    assert(m.video_row == video_tab_row_count[VIDEO_TAB_DISPLAY] - 1);   /* UP wraps within the tab */
    tap(&m, INPUT_DOWN);
    assert(m.video_row == 0);
    tap(&m, INPUT_TAB_NEXT);
    assert(m.video_tab == VIDEO_TAB_CAMERA && m.video_row == 0 && video_tab_rows[VIDEO_TAB_CAMERA][0] == VROW_CAMPAIGN_FOV && video_tab_rows[VIDEO_TAB_CAMERA][1] != VROW_BRIGHTNESS && video_tab_rows[VIDEO_TAB_CAMERA][1] != VROW_CONTRAST);   /* #510: no BRIGHTNESS / CONTRAST */   /* CAMERA follows DISPLAY */
    tap(&m, INPUT_TAB_NEXT); tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN);
    assert(m.video_tab == VIDEO_TAB_DISTANCE && m.video_row == 2);
    tap(&m, INPUT_TAB_PREV);
    assert(m.video_tab == VIDEO_TAB_CAMERA && m.video_row == 0);   /* a tab starts at its top row */
    tap(&m, INPUT_TAB_PREV);
    assert(m.video_tab == VIDEO_TAB_DISPLAY && m.video_row == 0);
    /* QUALITY preset row: Balanced by default, LEFT/RIGHT step and stop at the ends, A wraps, any single change reads CUSTOM */
    assert(m.video_row == 0 && video_preset_of(&m.video) == 1 && m.video.anti_aliasing == VIDEO_AA_OFF);   /* ANTI-ALIASING 2X removed (2026-12-05): OFF on Balanced too */
    assert(tap(&m, INPUT_LEFT) == MENU_ACCEPT && video_preset_of(&m.video) == 0 && m.video.anti_aliasing == VIDEO_AA_OFF);   /* Performance: OFF (v25: cheapest first) */
    assert(m.video.res_index == VIDEO_RES_DEFAULT && m.video.draw_distance == VIDEO_DRAW_DYNAMIC_STRONG && m.video.object_detail == VIDEO_OBJECT_DYNAMIC && m.video.particles == 0 &&   /* #333 (her b6): DYNAMIC (STRONG) draw distance; OBJECT DETAIL DYNAMIC (her rule 2026-11-15: two values) */
           m.video.flash_objects && m.video.detail_distance == 3 && video_detail_distance[3] == 9.0f &&   /* #333: 27 m detail (3 wu since v25); LIGHT ON OBJECTS ON (v43) */
           m.video.reflection_environment == VIDEO_REFL_OFF && m.video.reflection_vehicles == VIDEO_REFL_OFF &&   /* no wall or vehicle chrome */
           m.video.reflection_armour == VIDEO_REFL_BASIC &&
           m.video.object_lighting == VIDEO_LIGHTING_LIGHTMAP && m.video.object_shadows == VIDEO_SHADOW_FAIRY &&   /* SIMPLE (#282; ROOM 2026-11-10, the fixed sun before), FAIRY (2026-10-24; FOGGY HILL v31; 16 + SOFT LIMBS in v29-30) */
           video_object_distance[m.video.object_distance] == 16.0f && !m.video.armour_detail);   /* no Chief detail map; OBJECT DISTANCE 16 wu (her decision 2026-10-27) */
    assert(tap(&m, INPUT_LEFT) == MENU_SILENT);
    tap(&m, INPUT_RIGHT);
    assert(video_preset_of(&m.video) == VIDEO_PRESET_DEFAULT && m.video.res_index == VIDEO_RES_DEFAULT && m.video.flash_objects &&
           m.video.reflection_environment == VIDEO_SHINE_LOCK_WALL && m.video.reflection_vehicles == VIDEO_SHINE_LOCK_VEHICLE && m.video.reflection_armour == VIDEO_SHINE_LOCK_ARMOUR &&   /* the locked SHINE (her spec 2026-11-12) */
           m.video.anti_aliasing == VIDEO_AA_OFF && m.video.armour_detail);
    assert(tap(&m, INPUT_RIGHT) == MENU_ACCEPT && video_preset_of(&m.video) == VIDEO_PRESET_FIDELITY);   /* v44 (her spec 2026-11-20): FIDELITY is a preset again above BALANCED; XTREME stays out */
    assert(tap(&m, INPUT_RIGHT) == MENU_SILENT);   /* FIDELITY is the last preset */
    {   /* TEXTURE FILTER (her pick 2026-11-27): every preset sets FAKE AF; OFF and BILINEAR read CUSTOM */
        video_t v = m.video;
        for (int p = 0; p < VIDEO_PRESETS_ACTIVE; p++) { v.texture_filter = VIDEO_TF_OFF; video_apply_preset(&v, p); assert(v.texture_filter == VIDEO_TF_FAKE_AF && video_preset_of(&v) == p); }
        v.texture_filter = VIDEO_TF_BILINEAR;
        assert(video_preset_of(&v) == VIDEO_PRESET_CUSTOM);
        v.texture_filter = VIDEO_TF_OFF;
        assert(video_preset_of(&v) == VIDEO_PRESET_CUSTOM);
    }
    {   /* F-BUMP-REMOVE: the bump byte (no menu row; read by the a10 monitors screen only, F82 frozen) never makes a preset read CUSTOM, and QUALITY writes the screen's old
         * per-preset distance: Performance off, Balanced 3 wu, Fidelity 9, Xtreme 24 */
        static const float screen_wu[VIDEO_PRESETS] = { 0.0f, 3.0f, 9.0f, 24.0f };
        video_t v = m.video;
        for (int p = 0; p < VIDEO_PRESETS_ACTIVE; p++) {
            video_apply_preset(&v, p);
            assert(video_bump_distance[v.bump_distance] == screen_wu[p]);
            for (int b = 0; b < VIDEO_BUMP_DISTANCE_COUNT; b++) { v.bump_distance = b; assert(video_preset_of(&v) == p); }
        }
    }
    tap(&m, INPUT_ACCEPT);   /* A wraps */
    assert(video_preset_of(&m.video) == 0);
    tap(&m, INPUT_RIGHT);
    assert(video_preset_of(&m.video) == 1 && m.video.res_index == VIDEO_RES_DEFAULT && m.video.draw_distance == VIDEO_DRAW_DEFAULT);
    m.video.particles = 0;
    assert(video_preset_of(&m.video) == VIDEO_PRESET_CUSTOM);   /* one changed option: CUSTOM */
    tap(&m, INPUT_LEFT);   /* from CUSTOM either way gives Balanced */
    assert(video_preset_of(&m.video) == 1);
    m.video.detail_distance = 0;
    tap(&m, INPUT_RIGHT);
    assert(video_preset_of(&m.video) == 1);
    m.video.widescreen = 0;
    tap(&m, INPUT_DOWN);   /* WIDESCREEN; the display options are not part of a preset */
    m.dirty = 0;
    tap(&m, INPUT_ACCEPT);
    assert(m.video.widescreen == VIDEO_SHAPE_1610 && m.dirty);   /* SCREEN SHAPE: A steps 4:3 -> 16:10 */
    tap(&m, INPUT_DOWN);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_RIGHT);
    assert(m.video.res_index == 1 && video_res_width[1] == 640);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.res_index == 0 && video_res_width[0] == 320);
    tap(&m, INPUT_DOWN);   /* FRAME RATE: 30 CAP by default, steps to UNCAPPED, stops at the ends, A cycles; never part of a preset */
    assert(video_tab_rows[VIDEO_TAB_DISPLAY][m.video_row] == VROW_FRAME_RATE && m.video.frame_rate == VIDEO_FPS_CAP30);
    m.dirty = 0;
    tap(&m, INPUT_RIGHT);
    assert(m.video.frame_rate == VIDEO_FPS_UNCAPPED && m.dirty);
    assert(tap(&m, INPUT_RIGHT) == MENU_SILENT && m.video.frame_rate == VIDEO_FPS_UNCAPPED);
    tap(&m, INPUT_ACCEPT);
    assert(m.video.frame_rate == VIDEO_FPS_CAP30);
    assert(tap(&m, INPUT_LEFT) == MENU_SILENT && m.video.frame_rate == VIDEO_FPS_CAP30);
    tap(&m, INPUT_RIGHT);
    { int keep = m.video.frame_rate; int p = video_preset_of(&m.video); (void)p; video_apply_preset(&m.video, VIDEO_PRESET_PERFORMANCE); assert(m.video.frame_rate == keep); video_apply_preset(&m.video, VIDEO_PRESET_DEFAULT); }
    m.video.frame_rate = VIDEO_FPS_CAP30;
    vgo(&m, VROW_HUD_MARGIN);
    assert(m.video.hud_margin == HUD_MARGIN_DEFAULT);
    tap(&m, INPUT_RIGHT);
    assert(m.video.hud_margin == HUD_MARGIN_MAX);
    tap(&m, INPUT_RIGHT);
    assert(m.video.hud_margin == HUD_MARGIN_MAX);
    for (int i = 0; i < 6; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.hud_margin == 0);
    /* HUD SIZE (her ask 2026-11-09, Gouache spec): DISPLAY row 7, under HUD MARGIN; 100 % default, 150 % the end, LEFT / RIGHT stop, not a preset's */
    vgo(&m, VROW_HUD_SIZE);
    assert(m.video.hud_size == 0);
    tap(&m, INPUT_RIGHT); tap(&m, INPUT_RIGHT); tap(&m, INPUT_RIGHT);
    assert(m.video.hud_size == HUD_SIZE_MAX);
    { int keep = m.video.hud_size; video_apply_preset(&m.video, VIDEO_PRESET_PERFORMANCE); assert(m.video.hud_size == keep); video_apply_preset(&m.video, VIDEO_PRESET_DEFAULT); }
    for (int i = 0; i < 4; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.hud_size == 0);
    /* FILTER (#155): EFFECTS' last row since her order 2026-11-13 (DISPLAY row 8 before). OFF / CRT (FLATSCREEN) / AERIALS (was DAD'S TV) / REC ROOM (#199, was GRAMPA'S TV): LEFT / RIGHT stop at the ends, A wraps (as HUD MARGIN) */
    assert(video_tab_rows[VIDEO_TAB_DISPLAY][4] == VROW_TEXTURE_FILTER && video_tab_rows[VIDEO_TAB_DISPLAY][5] == VROW_HUD_MARGIN && video_tab_rows[VIDEO_TAB_DISPLAY][6] == VROW_HUD_SIZE && video_tab_rows[VIDEO_TAB_DISPLAY][7] == VROW_DEFAULTS &&
           video_tab_row_count[VIDEO_TAB_DISPLAY] == 8 && video_tab_rows[VIDEO_TAB_EFFECTS][video_tab_row_count[VIDEO_TAB_EFFECTS] - 1] == VROW_FILTER);
    { menu_t f; menu_init(&f); assert(f.video.crt_filter == VIDEO_CRT_OFF && VIDEO_CRT_COUNT == 4); }   /* default OFF */
    vgo(&m, VROW_FILTER);
    assert(m.video.crt_filter == VIDEO_CRT_OFF);
    assert(tap(&m, INPUT_LEFT) == MENU_SILENT && m.video.crt_filter == VIDEO_CRT_OFF);   /* LEFT stops at the first value */
    tap(&m, INPUT_RIGHT); assert(m.video.crt_filter == VIDEO_CRT_FLAT);
    tap(&m, INPUT_RIGHT); assert(m.video.crt_filter == VIDEO_CRT_TV);
    tap(&m, INPUT_RIGHT); assert(m.video.crt_filter == VIDEO_CRT_GRAMPA);
    assert(tap(&m, INPUT_RIGHT) == MENU_SILENT && m.video.crt_filter == VIDEO_CRT_GRAMPA);   /* RIGHT stops at the last */
    assert(!m.filter_pop);   /* ... and its arrow closed the note card */
    tap(&m, INPUT_ACCEPT); assert(m.video.crt_filter == VIDEO_CRT_OFF);   /* A wraps */
    /* #199 b5 v2 the FILTER note card (Gouache's spec): once per landing on AERIALS / REC ROOM; A or B closes it (nothing else happens), an arrow closes it and works,
     * 4 s closes it, leaving the page closes it; OFF / FLATSCREEN open none */
    tap(&m, INPUT_RIGHT); assert(m.video.crt_filter == VIDEO_CRT_FLAT && !m.filter_pop);
    tap(&m, INPUT_RIGHT); assert(m.video.crt_filter == VIDEO_CRT_TV && m.filter_pop == VIDEO_CRT_TV);
    assert(tap(&m, INPUT_ACCEPT) == MENU_SILENT && !m.filter_pop && m.video.crt_filter == VIDEO_CRT_TV);   /* A: the card only */
    tap(&m, INPUT_RIGHT); assert(m.video.crt_filter == VIDEO_CRT_GRAMPA && m.filter_pop == VIDEO_CRT_GRAMPA);
    assert(tap(&m, INPUT_BACK) == MENU_SILENT && !m.filter_pop && m.page == PAGE_VIDEO);   /* B: the card only, the page stays */
    tap(&m, INPUT_LEFT); assert(m.video.crt_filter == VIDEO_CRT_TV && m.filter_pop == VIDEO_CRT_TV);   /* an arrow onto the other one: its own card */
    tap(&m, INPUT_LEFT); assert(m.video.crt_filter == VIDEO_CRT_FLAT && !m.filter_pop);   /* not on leaving */
    tap(&m, INPUT_RIGHT); assert(m.filter_pop == VIDEO_CRT_TV);
    menu_update(&m, 0, now += MENU_FILTER_POP_MS); assert(!m.filter_pop && m.video.crt_filter == VIDEO_CRT_TV);   /* gone by itself after 4 s */
    tap(&m, INPUT_DOWN); tap(&m, INPUT_UP); assert(!m.filter_pop);   /* no second show on the same stop */
    m.video.crt_filter = VIDEO_CRT_OFF;
    /* #199 b5 v2 (her order), RESOLUTION part: REC ROOM plays at 320x240; the stored values stay, the rows grey (nothing changes them). ANTI-ALIASING is never on (2X removed 2026-12-05), so AERIALS has nothing to grey */
    {
        menu_t g; menu_init(&g);
        assert(g.video.anti_aliasing == VIDEO_AA_OFF && g.video.res_index == VIDEO_RES_DEFAULT && !video_aa_on(&g.video) && video_res_effective(&g.video) == VIDEO_RES_DEFAULT);
        for (int f = VIDEO_CRT_OFF; f < VIDEO_CRT_COUNT; f++) {
            g.video.crt_filter = f;
            const int rec = f == VIDEO_CRT_GRAMPA;
            assert(!video_aa_on(&g.video) && video_res_locked(&g.video) == rec);
            assert(video_res_effective(&g.video) == (rec ? 0 : VIDEO_RES_DEFAULT) && g.video.res_index == VIDEO_RES_DEFAULT && g.video.anti_aliasing == VIDEO_AA_OFF);
        }
        g.video.crt_filter = VIDEO_CRT_OFF; assert(!video_aa_on(&g.video) && video_res_effective(&g.video) == VIDEO_RES_DEFAULT);   /* back: the player's own, nothing to restore */
        g.video.res_index = VIDEO_RES_WIDE; assert(!video_aa_on(&g.video));
        g.video.crt_filter = VIDEO_CRT_GRAMPA; assert(video_res_effective(&g.video) == 0);   /* REC ROOM wins over 768x480 */
    }
    m.video.crt_filter = VIDEO_CRT_TV;
    { video_t t = m.video; for (int p = 0; p < VIDEO_PRESETS_ACTIVE; p++) { video_apply_preset(&t, p); assert(t.crt_filter == VIDEO_CRT_TV && video_preset_of(&t) == p); } }   /* a preset leaves it alone, never CUSTOM */
    { video_t t = m.video; t.crt_filter = VIDEO_CRT_FLAT; assert(video_preset_of(&t) == video_preset_of(&m.video)); }
    m.video.crt_filter = VIDEO_CRT_OFF;
    vgo(&m, VROW_QUALITY);   /* FILTER sits on EFFECTS (her order 2026-11-13): back to DISPLAY */
    /* WORLD: draw distance, detail distance. Draw distance defaults to 40% (Balanced, HALOCFG v28), steps stop at the ends */
    assert(tap(&m, INPUT_TAB_NEXT) == MENU_MOVE && m.video_tab == VIDEO_TAB_CAMERA && m.video_row == 0);   /* CAMERA (#307) sits between DISPLAY and DISTANCE */
    assert(tap(&m, INPUT_TAB_NEXT) == MENU_MOVE && m.video_tab == VIDEO_TAB_DISTANCE && m.video_row == 0);
    assert(m.video.object_detail == VIDEO_OBJECT_DETAIL_DEFAULT && VIDEO_OBJECT_DETAIL_DEFAULT == VIDEO_OBJECT_DYNAMIC && m.video.particles == VIDEO_PARTICLE_BALANCED &&
           m.video.flash_objects && m.video.detail_distance == VIDEO_DETAIL_DISTANCE_DEFAULT &&
           m.video.reflection_environment == VIDEO_WALL_GLASS &&
           m.video.reflection_vehicles == VIDEO_REFL_BASIC && m.video.reflection_armour == VIDEO_SHINE_LOCK_ARMOUR &&
           m.video.reflection_distance == VIDEO_REFLECTION_BALANCED && video_reflection_distance[VIDEO_REFLECTION_BALANCED] == 7.2f &&
           m.video.object_lighting == VIDEO_LIGHTING_BALANCED && m.video.object_shadows == VIDEO_SHADOW_DEFAULT);
    assert(video_particle_cap[VIDEO_PARTICLE_DEFAULT] == 64 && video_detail_distance[VIDEO_DETAIL_DISTANCE_DEFAULT] == 16.0f);
    assert(video_shadow_cap[0] == 0 && video_shadow_cap[VIDEO_SHADOW_DEFAULT] == 32 && video_shadow_cap[2] == 8 && video_shadow_cap[VIDEO_SHADOW_WORLD_SERIES_HIGH] == 16);
    /* the round shadow is straight down on 4 / 8 / 16; "16 CAST" (Fidelity) and "16 VOLUME" (Xtreme) take OpenCE's shadow vector. Volumes: the heroes on
     * 16 CAST, every caster on 16 VOLUME (shadow_volume.h) */
    assert(video_shadow_cap[3] == 16 && !video_shadow_cast[3] && video_shadow_cast[VIDEO_SHADOW_COUNT - 1] && !video_shadow_cast[2]);
    /* user 2026-10-22 (HALOCFG v31): every preset FOGGY HILL (16 + LIGHT LIMBS; Performance had 16 + SOFT LIMBS in v29-30); the HEDGEHOG values stay selectable */
    assert(video_presets[0].object_shadows == VIDEO_SHADOW_FAIRY && video_presets[1].object_shadows == VIDEO_SHADOW_FOGGY_HILL &&   /* 2026-12-02 (SHADOW MAP removed): Performance FAIRY, Balanced ROCKFORT LOW again */
           video_presets[2].object_shadows == VIDEO_SHADOW_FOGGY_HILL_HIGH && video_presets[3].object_shadows == VIDEO_SHADOW_FOGGY_HILL_HIGH &&   /* Fidelity, Xtreme ROCKFORT HIGH again (SH4DOW MAP 2026-11-30 .. 12-01) */
           VIDEO_SHADOW_DEFAULT == VIDEO_SHADOW_FOGGY_HILL && VIDEO_SHADOW_VOLUME == 7);   /* WORLD SERIES (12) was appended after: no saved index moved */
    /* soft limbs, no modifier volumes: the Balanced preset's since v28 (user 2026-10-21) */
    assert(VIDEO_SHADOW_SOFT == 8 && video_shadow_soft[VIDEO_SHADOW_SOFT] == 1 && !video_shadow_volume[VIDEO_SHADOW_SOFT] &&
           video_shadow_cap[VIDEO_SHADOW_SOFT] == 16);
    /* user 2026-10-21: the soft self-shadow in cutscenes on every value but OFF (Performance); FULL LIMBS (2) and LIGHT LIMBS (3, the top value) are the
     * last two, appended (no saved index moved), 16 blobs, no hard volumes */
    for (int i = 0; i < VIDEO_SHADOW_COUNT; ++i) assert(!video_shadow_soft[i] == !(i == VIDEO_SHADOW_SOFT || i == VIDEO_SHADOW_SOFT_FULL || i == VIDEO_SHADOW_SOFT_LIGHT) && video_shadow_soft[i] <= 3);   /* SHADOW MAP (13, 16) and the retired 15 have no soft columns (b27 #486) */   /* 2026-11-27: SH4DOW MAP (13, and the retired 15) keeps ROCKFORT LOW's soft limbs in cutscenes: Balanced's cutscene look is unchanged until the cutscene depth map */   /* only FOGGY HILL (and the deprecated SOFT / FULL LIMBS that load as it) has the soft limbs (user 2026-10-23); was: ITALIAN (3, and the deprecated 4 / 8 blobs that map to it) and FAIRY have none (user 2026-10-23) */
    for (int p = 0; p < 4; ++p) assert(video_shadow_soft[video_presets[p].object_shadows] == (video_presets[p].object_shadows == VIDEO_SHADOW_FAIRY || video_presets[p].object_shadows == VIDEO_SHADOW_MAP ? 0 : 3));   /* Balanced FAIRY is plain cones, no soft shade (user 2026-10-23) */
    assert(VIDEO_SHADOW_SOFT_FULL == 9 && VIDEO_SHADOW_SOFT_LIGHT == 10 && VIDEO_SHADOW_FOGGY_HILL_HIGH == VIDEO_SHADOW_SOFT_FULL && VIDEO_SHADOW_FOGGY_HILL == VIDEO_SHADOW_SOFT_LIGHT &&
           video_shadow_soft[VIDEO_SHADOW_SOFT_FULL] == 3 && video_shadow_soft[VIDEO_SHADOW_SOFT_LIGHT] == 3 &&   /* 2026-10-24: 9 is FOGGY HILL (HIGH), LOW's light limbs */
           !video_shadow_volume[VIDEO_SHADOW_SOFT_FULL] && !video_shadow_volume[VIDEO_SHADOW_SOFT_LIGHT] &&
           video_shadow_cap[VIDEO_SHADOW_SOFT_FULL] == 32 && video_shadow_cap[VIDEO_SHADOW_SOFT_LIGHT] == 32 && video_shadow_cap[VIDEO_SHADOW_FAIRY] == 32 &&   /* every visible character, the safety cap */
           video_shadow_soft_actors[VIDEO_SHADOW_FOGGY_HILL_HIGH] == 4 && video_shadow_soft_actors[VIDEO_SHADOW_FOGGY_HILL] == 0 && video_shadow_kept[VIDEO_SHADOW_FOGGY_HILL_HIGH] == VIDEO_SHADOW_FOGGY_HILL_HIGH);
    for (int i = 0; i < VIDEO_SHADOW_COUNT; ++i) assert(!video_shadow_soft_actors[i] == (i != VIDEO_SHADOW_FOGGY_HILL_HIGH));   /* the nearest 4 in gameplay: HIGH only */
    /* user 2026-10-25: the menu offers CALIBUR (stored 13, the former CALIBUR (HIGH)) and WORLD SERIES (stored 12, the former COLOUR) only; CALIBUR (LOW) (7, and the HEDGEHOG 5 / 6) loads as CALIBUR,
     * WORLD SERIES (LOW) (11) and (HIGH) (14) as WORLD SERIES. No stored index moved. */
    assert(VIDEO_SHADOW_MAP == 13 && VIDEO_SHADOW_CALIBUR_LOW == 7 && VIDEO_SHADOW_WORLD_SERIES == 12 && VIDEO_SHADOW_WORLD_SERIES_LOW == 11 && VIDEO_SHADOW_WORLD_SERIES_HIGH == 14 &&
           VIDEO_SHADOW_YOKOSUKA == 15 && VIDEO_SHADOW_HIGH == 16 && VIDEO_SHADOW_HIGH == VIDEO_SHADOW_COUNT - 1);
    /* SHADOW MAP LOW (13) and HIGH (16) removed 2026-12-02 (her order, F-SHADOW-MAP-REMOVE): never offered, they (and 5 / 6 / 7 / 15, which loaded as 13) load as ROCKFORT LOW.
     * Their table rows stay as they were (never read: every reader goes through video_shadow_kept) */
    assert(VIDEO_SHADOW_MAP == 13 && VIDEO_SHADOW_MENU == 6 && video_shadow_order[VIDEO_SHADOW_MENU - 1] == VIDEO_SHADOW_WORLD_SERIES);
    for (int v = 13; v <= 16; v += v == 13 ? 2 : 1) {   /* 13, 15, 16 (SHADOW MAP HIGH mirrors 13) */
        assert(video_shadow_volume[v] == 0 && video_shadow_heroes[v] == 0 && video_shadow_cap[v] == 32 &&   /* every visible character, as FAIRY (the Balanced default keeps the cones for a crowd) */ video_shadow_cast[v] == 1 && video_shadow_soft[v] == 0 &&
               video_shadow_mesh[v] == 0 && video_shadow_vehicles[v] == 0 && video_shadow_seated[v] == 0 && video_shadow_fairy[v] == 1 && video_shadow_layers[v] == 1 &&
               video_shadow_soft_actors[v] == 0);
    }
    assert(video_shadow_kept[VIDEO_SHADOW_YOKOSUKA] == VIDEO_SHADOW_FOGGY_HILL && video_shadow_kept[VIDEO_SHADOW_MAP] == VIDEO_SHADOW_FOGGY_HILL && video_shadow_kept[VIDEO_SHADOW_HIGH] == VIDEO_SHADOW_FOGGY_HILL &&
           video_shadow_kept[VIDEO_SHADOW_HEDGEHOG_LOW] == VIDEO_SHADOW_FOGGY_HILL && video_shadow_kept[VIDEO_SHADOW_HEDGEHOG_MED] == VIDEO_SHADOW_FOGGY_HILL &&
           video_shadow_kept[VIDEO_SHADOW_CALIBUR_LOW] == VIDEO_SHADOW_FOGGY_HILL && VIDEO_SHADOW_DEFAULT == VIDEO_SHADOW_FOGGY_HILL && video_presets[VIDEO_PRESET_DEFAULT].object_shadows == VIDEO_SHADOW_FOGGY_HILL &&
           video_presets[VIDEO_PRESET_PERFORMANCE].object_shadows == VIDEO_SHADOW_FAIRY && video_presets[VIDEO_PRESET_FIDELITY].object_shadows == VIDEO_SHADOW_FOGGY_HILL_HIGH);
    for (int i = 0; i < VIDEO_SHADOW_COUNT; ++i) assert(video_shadow_kept[i] != VIDEO_SHADOW_MAP && video_shadow_kept[i] != VIDEO_SHADOW_HIGH);   /* no save can hold a removed value */
    assert(video_shadow_mesh[VIDEO_SHADOW_WORLD_SERIES] == 2 &&   /* two-volume receivers (the tint) */
           video_shadow_volume[VIDEO_SHADOW_WORLD_SERIES] == 2 && video_shadow_heroes[VIDEO_SHADOW_WORLD_SERIES] == 16 && video_shadow_cap[VIDEO_SHADOW_WORLD_SERIES] == 16 &&
           video_shadow_soft[VIDEO_SHADOW_WORLD_SERIES] == 0 && video_shadow_cast[VIDEO_SHADOW_WORLD_SERIES] == 1 &&
           video_shadow_fairy[VIDEO_SHADOW_WORLD_SERIES] == 1 && video_shadow_seated[VIDEO_SHADOW_WORLD_SERIES] == 1 && video_shadow_vehicles[VIDEO_SHADOW_WORLD_SERIES] == 1 &&   /* beyond the volume range: FAIRY's cones (user 2026-10-23) */
           video_shadow_kept[VIDEO_SHADOW_WORLD_SERIES_LOW] == VIDEO_SHADOW_WORLD_SERIES && video_shadow_kept[VIDEO_SHADOW_WORLD_SERIES_HIGH] == VIDEO_SHADOW_WORLD_SERIES &&
           video_shadow_kept[VIDEO_SHADOW_WORLD_SERIES] == VIDEO_SHADOW_WORLD_SERIES);
    for (int i = 0; i < VIDEO_SHADOW_COUNT; ++i) assert(video_shadow_mesh[i] == (i == VIDEO_SHADOW_WORLD_SERIES_LOW || i == VIDEO_SHADOW_WORLD_SERIES_HIGH ? 1 : i == VIDEO_SHADOW_WORLD_SERIES ? 2 : 0));   /* CALIBUR's mesh 3 (the deprecated 7's row too) was removed 2026-11-27: no mesh value but WORLD SERIES */
    /* user 2026-10-23: "give vehicles shadows too": the vehicle volumes are on 12, 13, 14 (the shown values 12 and 13) */
    for (int i = 0; i < VIDEO_SHADOW_COUNT; ++i)
        assert(video_shadow_vehicles[i] == (i == VIDEO_SHADOW_WORLD_SERIES_HIGH || i == VIDEO_SHADOW_WORLD_SERIES));
    /* her rule 6c (2026-10-23): the Chief in a vehicle's seat keeps his volume beside the vehicle's only where the vehicles have one */
    for (int i = 0; i < VIDEO_SHADOW_COUNT; ++i) assert(video_shadow_seated[i] == video_shadow_vehicles[i]);
    for (int p = 0; p < VIDEO_PRESETS; ++p) assert(video_presets[p].object_shadows != VIDEO_SHADOW_WORLD_SERIES);   /* opt-in only (ROCKFORT LOW is Balanced's again since 2026-12-02) */
    for (int i = 0; i < VIDEO_SHADOW_COUNT; ++i)   /* FAIRY 1: foot cones for the nearest 6, nothing past them; FOGGY HILL 2: the same cones, a blob for the rest (user 2026-10-22) */
        assert(video_shadow_fairy[i] == (i == VIDEO_SHADOW_FAIRY ? 1 : i == VIDEO_SHADOW_FOGGY_HILL || i == VIDEO_SHADOW_FOGGY_HILL_HIGH ? 2 : i == VIDEO_SHADOW_CALIBUR_LOW || i == VIDEO_SHADOW_MAP || i == VIDEO_SHADOW_WORLD_SERIES_LOW || i == VIDEO_SHADOW_WORLD_SERIES_HIGH || i == VIDEO_SHADOW_WORLD_SERIES || i == VIDEO_SHADOW_YOKOSUKA || i == VIDEO_SHADOW_HIGH ? 1 : 0));
    assert(video_shadow_soft[VIDEO_SHADOW_FAIRY] == 0 && video_shadow_soft[VIDEO_SHADOW_ITALIAN] == 0 && video_shadow_soft[VIDEO_SHADOW_FOGGY_HILL] == 3);   /* FAIRY: cones only; FOGGY HILL: the cones and the full soft limb self-shadow */
    assert(video_shadow_cast[VIDEO_SHADOW_CAST] && !video_shadow_volume[VIDEO_SHADOW_CAST] && video_shadow_volume[VIDEO_SHADOW_VOLUME] == 2 && !video_shadow_volume[3] &&
           video_shadow_cap[VIDEO_SHADOW_VOLUME] == 16);
    /* user 2026-10-21: 4 / 8 / 16 heroes, 4 and 8 VOLUME in cutscenes only, Balanced's round shadows straight down */
    assert(video_shadow_heroes[VIDEO_SHADOW_VOLUME_4] == 4 && video_shadow_heroes[VIDEO_SHADOW_VOLUME_8] == 8 && video_shadow_heroes[VIDEO_SHADOW_VOLUME] == 16 &&
           !video_shadow_seated[VIDEO_SHADOW_VOLUME_4] && !video_shadow_seated[VIDEO_SHADOW_VOLUME_8] && !video_shadow_seated[VIDEO_SHADOW_VOLUME] &&   /* cutscenes only */
           !video_shadow_cast[VIDEO_SHADOW_VOLUME_4] && video_shadow_cap[VIDEO_SHADOW_VOLUME_4] == 8 && video_shadow_volume[VIDEO_SHADOW_VOLUME_8] == 1);
    assert(m.video_row == 0 && m.video.draw_distance == VIDEO_DRAW_DEFAULT && VIDEO_DRAW_DEFAULT == VIDEO_DRAW_DYNAMIC);   /* Balanced DYNAMIC (user 2026-10-28; 90% before) */
    assert(tap(&m, INPUT_RIGHT) == MENU_ACCEPT && m.video.draw_distance == VIDEO_DRAW_DYNAMIC_STRONG);   /* v43: DYNAMIC (STRONG) is the last value */
    assert(tap(&m, INPUT_RIGHT) == MENU_SILENT && m.video.draw_distance == VIDEO_DRAW_DYNAMIC_STRONG);
    assert(tap(&m, INPUT_LEFT) == MENU_ACCEPT && m.video.draw_distance == VIDEO_DRAW_DYNAMIC);
    assert(tap(&m, INPUT_LEFT) == MENU_ACCEPT && video_draw_scale[m.video.draw_distance] == 1.0f);   /* 100% below it */
    assert(tap(&m, INPUT_LEFT) == MENU_ACCEPT && video_draw_scale[m.video.draw_distance] == 0.95f);   /* 5% steps */
    assert(tap(&m, INPUT_RIGHT) == MENU_ACCEPT && tap(&m, INPUT_RIGHT) == MENU_ACCEPT && m.video.draw_distance == VIDEO_DRAW_DYNAMIC);
    assert(video_draw_percent(VIDEO_DRAW_DYNAMIC) == 90 && video_draw_percent(VIDEO_DRAW_DYNAMIC_STRONG) == 90 && video_draw_percent(0) == 30 && video_draw_percent(VIDEO_DRAW_COUNT - 1) == 100);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.draw_distance == 0 && video_draw_scale[0] == 0.3f);   /* as low as 30% */
    vgo(&m, VROW_DETAIL_DISTANCE);
    for (int i = 0; i < 9; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.detail_distance == 0 && video_detail_distance[0] == 0.0f);   /* off */
    tap(&m, INPUT_RIGHT);
    assert(m.video.detail_distance == 1);
    vgo(&m, VROW_OBJECT_DISTANCE);   /* 12 16 24 36 55 FAR, defaults to 16 (Balanced, v37; 24 in v28-36), steps stop at the ends */
    assert(m.video.object_distance == VIDEO_OBJECT_DISTANCE_DEFAULT && video_object_distance[VIDEO_OBJECT_DISTANCE_DEFAULT] == 16.0f);
    assert(video_object_distance[0] == 12.0f && video_object_distance[1] == 16.0f && video_object_distance[2] == 24.0f &&
           video_object_distance[4] == 55.0f && video_object_distance[VIDEO_OBJECT_DISTANCE_FAR] == 0.0f);
    assert(tap(&m, INPUT_RIGHT) == MENU_ACCEPT && tap(&m, INPUT_RIGHT) == MENU_ACCEPT && tap(&m, INPUT_RIGHT) == MENU_ACCEPT && tap(&m, INPUT_RIGHT) == MENU_ACCEPT &&
           m.video.object_distance == VIDEO_OBJECT_DISTANCE_FAR);
    assert(tap(&m, INPUT_RIGHT) == MENU_SILENT && m.video.object_distance == VIDEO_OBJECT_DISTANCE_FAR);
    for (int i = 0; i < 9; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.object_distance == 0 && tap(&m, INPUT_LEFT) == MENU_SILENT);
    assert(video_preset_of(&m.video) == VIDEO_PRESET_CUSTOM);   /* a changed slider reads CUSTOM */
    m.video.object_distance = VIDEO_OBJECT_DISTANCE_DEFAULT;
    /* OBJECTS: object detail, object lighting, object shadows */
    m.video_tab = VIDEO_TAB_OBJECTS; m.video_row = 0;
    assert(m.video_tab == VIDEO_TAB_OBJECTS && m.video_row == 0);
    assert(m.video.object_detail == VIDEO_OBJECT_DYNAMIC);   /* HALOCFG v43: DYNAMIC (stored 5) is the first value and Balanced's */
    assert(tap(&m, INPUT_LEFT) == MENU_SILENT && m.video.object_detail == VIDEO_OBJECT_DYNAMIC);
    assert(tap(&m, INPUT_RIGHT) == MENU_ACCEPT && m.video.object_detail == VIDEO_OBJECT_PERFORMANCE);   /* LOW (stored 1): her rule 2026-11-15, the menu offers DYNAMIC and LOW only */
    assert(VIDEO_OBJECT_MENU == 2 && video_object_order[0] == VIDEO_OBJECT_DYNAMIC && video_object_order[VIDEO_OBJECT_MENU - 1] == VIDEO_OBJECT_PERFORMANCE);
    assert(tap(&m, INPUT_RIGHT) == MENU_SILENT);   /* LOW is the last value */
    tap(&m, INPUT_ACCEPT);   /* A cycles and wraps: DYNAMIC, LOW */
    assert(m.video.object_detail == VIDEO_OBJECT_DYNAMIC);
    tap(&m, INPUT_DOWN);   /* CUTSCENE DETAIL: independent from gameplay */
    assert(m.video_row == 1 && m.video.cutscene_detail == VIDEO_CUT_DEFAULT);
    tap(&m, INPUT_LEFT);
    assert(m.video.cutscene_detail == 0 && m.video.object_detail == VIDEO_OBJECT_DYNAMIC);
    tap(&m, INPUT_ACCEPT);
    assert(m.video.cutscene_detail == 1);
    {   /* the retired values read their nearest: FIXED SUN -> ROOM LIGHTS; LAMPS -> FULL; 2 is ROOM + WEAPONS (#437) */
        static const int stored[5] = { VIDEO_LIGHTING_SIMPLE, VIDEO_LIGHTING_LIGHTMAP, VIDEO_LIGHTING_LIGHTS, VIDEO_LIGHTING_LIGHTS_FULL, VIDEO_LIGHTING_LAMPS };
        static const int held[5] = { VIDEO_LIGHTING_LIGHTMAP, VIDEO_LIGHTING_LIGHTMAP, VIDEO_LIGHTING_WEAPONS, VIDEO_LIGHTING_LIGHTS_FULL, VIDEO_LIGHTING_LIGHTS_FULL };   /* #437: 2 is ROOM + WEAPONS again */
        for (int i = 0; i < 5; i++) { menu_t s = m; s.video.object_lighting = stored[i]; menu_sanitize(&s); assert(s.video.object_lighting == held[i]); }
    }
    {   /* #437 OBJECT LIGHTING, the OBJECTS tab's third row: ROOM LIGHTS, ROOM + WEAPONS, FULL LIGHTING in that order, steps stop at the ends; Performance sets 1, Balanced 2, no preset sets 3 */
        menu_t t = m; video_apply_preset(&t.video, VIDEO_PRESET_PERFORMANCE);
        assert(t.video.object_lighting == VIDEO_LIGHTING_LIGHTMAP && video_preset_rows[VIDEO_PRESET_DEFAULT].object_lighting == VIDEO_LIGHTING_WEAPONS);
        for (int p = 0; p < VIDEO_PRESETS; p++) assert(video_preset_rows[p].object_lighting != VIDEO_LIGHTING_LIGHTS_FULL);
        assert(VIDEO_LIGHTING_MENU == 3 && video_lighting_order[0] == VIDEO_LIGHTING_LIGHTMAP && video_lighting_order[1] == VIDEO_LIGHTING_WEAPONS && video_lighting_order[2] == VIDEO_LIGHTING_LIGHTS_FULL);
        vgo(&t, VROW_OBJECT_LIGHTING);
        assert(t.video_tab == VIDEO_TAB_OBJECTS && t.video_row == 2 && t.video.object_lighting == VIDEO_LIGHTING_LIGHTMAP);
        assert(tap(&t, INPUT_RIGHT) == MENU_ACCEPT && t.video.object_lighting == VIDEO_LIGHTING_WEAPONS);
        assert(tap(&t, INPUT_RIGHT) == MENU_ACCEPT && t.video.object_lighting == VIDEO_LIGHTING_LIGHTS_FULL);
        assert(tap(&t, INPUT_RIGHT) == MENU_SILENT && t.video.object_lighting == VIDEO_LIGHTING_LIGHTS_FULL);   /* FULL LIGHTING is the last value */
        assert(video_preset_of(&t.video) == VIDEO_PRESET_CUSTOM);   /* no preset holds it */
        assert(tap(&t, INPUT_LEFT) == MENU_ACCEPT && t.video.object_lighting == VIDEO_LIGHTING_WEAPONS);
        assert(tap(&t, INPUT_ACCEPT) == MENU_ACCEPT && t.video.object_lighting == VIDEO_LIGHTING_LIGHTS_FULL);   /* A cycles and wraps */
        assert(tap(&t, INPUT_ACCEPT) == MENU_ACCEPT && t.video.object_lighting == VIDEO_LIGHTING_LIGHTMAP);
    }
    vgo(&m, VROW_OBJECT_SHADOWS);   /* OBJECT SHADOWS */
    assert(m.video_tab == VIDEO_TAB_OBJECTS && m.video_row == 3);
    for (int i = 0; i < VIDEO_SHADOW_COUNT; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.object_shadows == 0 && video_shadow_cap[m.video.object_shadows] == 0);   /* off */
    {   /* user 2026-10-25: the menu offers OFF, ITALIAN, FAIRY, FOGGY HILL (LOW) / (HIGH), CALIBUR, WORLD SERIES in that order and stops at the ends;
         * the deprecated 4 / 8 blobs and 16 + SOFT / FULL LIMBS are never reached */
        static const int offered[VIDEO_SHADOW_MENU] = { 0, VIDEO_SHADOW_ITALIAN, VIDEO_SHADOW_FAIRY, VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_FOGGY_HILL_HIGH,
                                                        VIDEO_SHADOW_WORLD_SERIES };   /* YOKOSUKA retired 2026-11-27; SHADOW MAP LOW / HIGH removed 2026-12-02 */
        for (int i = 1; i < VIDEO_SHADOW_MENU; ++i) {
            tap(&m, INPUT_RIGHT);
            assert(m.video.object_shadows == offered[i] && video_shadow_order[i] == offered[i]);
        }
        assert(tap(&m, INPUT_RIGHT) == MENU_SILENT && m.video.object_shadows == VIDEO_SHADOW_WORLD_SERIES);
        for (int i = VIDEO_SHADOW_MENU - 2; i >= 0; --i) {
            tap(&m, INPUT_LEFT);
            assert(m.video.object_shadows == offered[i]);
        }
        for (int i = 0; i < VIDEO_SHADOW_COUNT; ++i) {
            int shown = 0;
            for (int k = 0; k < VIDEO_SHADOW_MENU; ++k) shown |= video_shadow_order[k] == i;
            assert(shown == (i != 1 && i != 2 && i != VIDEO_SHADOW_HEDGEHOG_LOW && i != VIDEO_SHADOW_HEDGEHOG_MED && i != VIDEO_SHADOW_SOFT && i != VIDEO_SHADOW_CALIBUR_LOW && i != VIDEO_SHADOW_WORLD_SERIES_LOW && i != VIDEO_SHADOW_WORLD_SERIES_HIGH && i != VIDEO_SHADOW_YOKOSUKA && i != VIDEO_SHADOW_MAP && i != VIDEO_SHADOW_HIGH) && (video_shadow_kept[i] == i) == shown);
        }
        m.video.object_shadows = VIDEO_SHADOW_SOFT;   /* a deprecated value steps from its replacement, FOGGY HILL (LOW) */
        tap(&m, INPUT_RIGHT);
        assert(m.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL_HIGH);   /* FOGGY HILL (LOW)'s next is (HIGH) (2026-10-24; CALIBUR before) */
        m.video.object_shadows = 2;   /* 8 blobs: from ITALIAN */
        tap(&m, INPUT_LEFT);
        assert(m.video.object_shadows == 0);
        for (int i = 0; i < 2; ++i) tap(&m, INPUT_RIGHT);
        assert(m.video.object_shadows == VIDEO_SHADOW_FAIRY);
        tap(&m, INPUT_LEFT);
        assert(m.video.object_shadows == VIDEO_SHADOW_ITALIAN);
    }
    tap(&m, INPUT_DOWN);   /* ARMOUR DETAIL: the Chief's detail map, on / off; Balanced on */
    assert(m.video_row == 4 && video_tab_row_count[VIDEO_TAB_OBJECTS] == 6 && m.video.armour_detail);
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && !m.video.armour_detail);
    tap(&m, INPUT_RIGHT);
    assert(m.video.armour_detail);
    vgo(&m, VROW_AGE);   /* CHEST MOTION: the AGE slider (v38), 0 = OFF .. 99, default 35 (her word 2026-11-10), no QUALITY preset sets it, the last row */
    assert(m.video_row == 5 && video_tab_row_count[VIDEO_TAB_OBJECTS] == 6 && video_tab_rows[VIDEO_TAB_OBJECTS][5] == VROW_AGE &&
           m.video.age == VIDEO_AGE_DEFAULT && VIDEO_AGE_DEFAULT == 35 && VIDEO_AGE_MAX == 99 && VIDEO_AGE_OFF == 0);
    {
        const int before = video_preset_of(&m.video);
        assert(tap(&m, INPUT_RIGHT) == MENU_ACCEPT && m.video.age == VIDEO_AGE_DEFAULT + 1);   /* a tap steps 1 */
        assert(tap(&m, INPUT_LEFT) == MENU_ACCEPT && m.video.age == VIDEO_AGE_DEFAULT && video_preset_of(&m.video) == before);   /* never reads CUSTOM */
        assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.video.age == VIDEO_AGE_OFF);   /* A toggles OFF ... */
        assert(tap(&m, INPUT_LEFT) == MENU_SILENT && m.video.age == 0);                   /* ... the left end stops */
        assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.video.age == VIDEO_AGE_DEFAULT); /* ... and back to 35 */
        assert(!menu_dbg_row_locked(VROW_TOOL_GOD) && !menu_dbg_row_locked(VROW_CMP_TREES) && !menu_dbg_row_locked(VROW_DEBUG_LADDER) && !menu_dbg_row_locked(VROW_TOOL_GIVE_SHIELD));   /* the campaign ELF locks no debug row (F-MP-DEBUG-OFF: the MP ELF does) */
        for (int p = 0; p < VIDEO_PRESETS_ACTIVE; p++) { video_t t = m.video; t.age = 77; video_apply_preset(&t, p); assert(t.age == 77); }   /* a preset leaves it alone */
        /* A held direction repeats one precise step after 400 ms, every 140 ms. */
        menu_update(&m, 0, now += 100);
        const int start = m.video.age;
        uint64_t t0 = now + 20;
        int steps = 0, last = start;
        for (uint64_t t = t0; t < t0 + 1600; t += 20) {
            menu_update(&m, INPUT_RIGHT, t);
            if (m.video.age != last) {
                const int d = m.video.age - last;
                assert(d == 1);
                last = m.video.age; steps++;
            }
        }
        now = t0 + 1700;
        menu_update(&m, 0, now);
        assert(steps >= 6 && m.video.age == start + steps);
        for (int i = 0; i < 40; i++) { menu_update(&m, INPUT_RIGHT, now += 400); menu_update(&m, 0, now += 20); }   /* taps to the top */
        for (uint64_t t = now + 20; t < now + 3000 && m.video.age < VIDEO_AGE_MAX; t += 20) menu_update(&m, INPUT_RIGHT, t);
        assert(m.video.age == VIDEO_AGE_MAX);
        now += 3100; menu_update(&m, 0, now);
        assert(tap(&m, INPUT_RIGHT) == MENU_SILENT && m.video.age == VIDEO_AGE_MAX);   /* the right end stops, never past 99 */
        m.video.age = 7; menu_sanitize(&m); assert(m.video.age == 7);
        m.video.age = 500; menu_sanitize(&m); assert(m.video.age == VIDEO_AGE_MAX);
        m.video.age = -2; menu_sanitize(&m); assert(m.video.age == 0);
        m.video.age = VIDEO_AGE_DEFAULT;
    }
    /* LIGHTING (was SHINE): OBJECT LIGHTING only; the three SHINE rows are gone (locked LOW / CHROME, YOURS / FINER) and FLASHLIGHT ON OBJECTS is ON everywhere (her spec 2026-11-12) */
    tap(&m, INPUT_TAB_NEXT);   /* OBJECTS -> EFFECTS: the LIGHTING tab is gone */
    assert(m.video_tab == VIDEO_TAB_EFFECTS);   /* OBJECT LIGHTING: no row since her decision 2026-11-12 (the LIGHTING tab is gone) */
    assert(m.video.reflection_environment == VIDEO_SHINE_LOCK_WALL && m.video.reflection_vehicles == VIDEO_SHINE_LOCK_VEHICLE && m.video.reflection_armour == VIDEO_SHINE_LOCK_ARMOUR);
    assert(video_wall_glass[VIDEO_WALL_GLASS] == 1 && video_wall_shine[VIDEO_WALL_GLASS] == VIDEO_REFL_OFF && video_wall_glass[VIDEO_REFL_OFF] == 0 && video_wall_glass[VIDEO_REFL_FULL] == 2);
    { menu_t s = m; s.video.reflection_environment = VIDEO_REFL_FULL; s.video.reflection_vehicles = VIDEO_REFL_FULL; s.video.reflection_armour = VIDEO_REFL_FULL; menu_sanitize(&s);
      assert(s.video.reflection_environment == VIDEO_SHINE_LOCK_WALL && s.video.reflection_vehicles == VIDEO_SHINE_LOCK_VEHICLE && s.video.reflection_armour == VIDEO_SHINE_LOCK_ARMOUR);   /* an old save's values read the locked ones */
      video_t perf = m.video; video_apply_preset(&perf, VIDEO_PRESET_PERFORMANCE); s = m; s.video = perf; menu_sanitize(&s);
      assert(s.video.reflection_environment == VIDEO_REFL_OFF && s.video.reflection_vehicles == VIDEO_REFL_OFF && s.video.reflection_armour == VIDEO_REFL_BASIC); }   /* Performance keeps its own */
    vgo(&m, VROW_REFLECTION_DISTANCE);
    assert(m.video_tab == VIDEO_TAB_DISTANCE && m.video_row == 4);   /* last on DISTANCE */
    tap(&m, INPUT_RIGHT);
    assert(video_reflection_distance[m.video.reflection_distance] == 12.0f);   /* from Balanced's 9 (her values 2026-11-10; 12 in v37, 24 in v28-36) */
    m.video_tab = VIDEO_TAB_OBJECTS; m.video_row = 0;
    m.dirty = 0;
    /* EFFECTS: particles, vehicle particles (WATER RIPPLES went 2026-12-02; then, by id: FLASHLIGHT ON OBJECTS on OBJECTS, SENSITIVITY on DEBUG > RENDER, ANTI-ALIASING on DISPLAY) */
    tap(&m, INPUT_TAB_NEXT);
    assert(m.video_tab == VIDEO_TAB_EFFECTS && m.video_row == 0);
    for (int i = 0; i < 5; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.particles == 0 && video_particle_cap[0] == 32);
    tap(&m, INPUT_DOWN);   /* VEHICLE PARTICLES (Halo: DCE DEPARTURE): 25 40 50 60 70 80 90 100 %; Balanced (this menu's preset) set 50 (70 before the settings diet) */
    assert(m.video_row == 1 && video_tab_rows[VIDEO_TAB_EFFECTS][1] == VROW_VEHICLE_PARTICLES && m.video.vehicle_particles == VIDEO_VEH_BALANCED && video_vehicle_particle_pct[m.video.vehicle_particles] == 50);
    m.dirty = 0;
    tap(&m, INPUT_LEFT);
    assert(video_vehicle_particle_pct[m.video.vehicle_particles] == 40 && m.dirty && video_preset_of(&m.video) == VIDEO_PRESET_CUSTOM);   /* the slider overrides: QUALITY reads CUSTOM */
    for (int i = 0; i < 6; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.vehicle_particles == 0 && video_vehicle_particle_pct[0] == 25);   /* stops at the lowest step */
    for (int i = 0; i < 9; ++i) tap(&m, INPUT_RIGHT);
    assert(m.video.vehicle_particles == VIDEO_VEHICLE_PARTICLE_COUNT - 1 && video_vehicle_particle_pct[7] == 100);   /* and at OpenCE's counts */
    assert(m.video.flash_objects);   /* FLASHLIGHT ON OBJECTS: no row, ON for every preset (her spec 2026-11-12) */
    /* ANTI-ALIASING 2X removed (2026-12-05): no row on any tab, and the value stays OFF through every filter (AERIALS has nothing to grey) */
    assert(m.video.anti_aliasing == VIDEO_AA_OFF && !video_aa_on(&m.video));
    m.video.crt_filter = VIDEO_CRT_GRAMPA;   /* REC ROOM: RESOLUTION greyed (below) */
    vgo(&m, VROW_RESOLUTION); m.dirty = 0;   /* ... and greys RESOLUTION */
    { const int res = m.video.res_index; assert(tap(&m, INPUT_LEFT) == MENU_SILENT && tap(&m, INPUT_RIGHT) == MENU_SILENT && m.video.res_index == res && !m.dirty); }
    m.video.crt_filter = VIDEO_CRT_OFF;
    /* her order 2026-11-23: in a running game the rows that need a load are locked (menu_pause_locked: no key does anything, the saved value stays), QUALITY and RESTORE DEFAULTS leave them as they are; v2: FILTER joins (REC ROOM needs a load), OBJECT SHADOWS stays live except across the volume bit, FAR PROPS / BUMP lock in the campaign only */
    {
        static const video_row_id_t held[] = { VROW_RESOLUTION, VROW_FILTER, VROW_FAR_PROPS
#if PVR_FX_SUBSET
                                              , VROW_NORMAL_MAPS   /* the EFFECTS row exists in the SH4DER subset only */
#endif
        };
        const video_t keep = m.video;
        assert(!menu_pause_locked(&m, VROW_RESOLUTION) && !menu_pause_locked(&m, VROW_FILTER));   /* on a title menu they act */
        m.campaign_active = 1;
        m.video.far_props = 0; m.video.crt_filter = VIDEO_CRT_GRAMPA;
#if PVR_FX_SUBSET
        m.video.fx_normal = 1;
#endif
   /* none of them what Performance sets */
        for (unsigned i = 0; i < sizeof held / sizeof held[0]; ++i) {
            assert(menu_pause_locked(&m, held[i]));
            vgo(&m, held[i]); m.dirty = 0;
            const video_t before = m.video;
            assert(tap(&m, INPUT_LEFT) == MENU_SILENT && tap(&m, INPUT_RIGHT) == MENU_SILENT && tap(&m, INPUT_ACCEPT) == MENU_SILENT && !m.dirty && !memcmp(&m.video, &before, sizeof before));
        }
        assert(!menu_pause_locked(&m, VROW_OBJECT_SHADOWS) && !menu_pause_locked(&m, VROW_QUALITY) && !menu_pause_locked(&m, VROW_FRAME_RATE));
        menu_match_fx_off = 1;   /* OUTPOST / FIREFIGHT: FAR PROPS and BUMP are not read there, so no lock */
        assert(!menu_pause_locked(&m, VROW_FAR_PROPS) && !menu_pause_locked(&m, VROW_NORMAL_MAPS) && menu_pause_locked(&m, VROW_RESOLUTION));
        menu_match_fx_off = 0;
        {   /* OBJECT SHADOWS: the type steps live, the volume bit (video_shadow_volume) waits for the main menu */
            int first_vol = -1, first_no = -1;
            for (int k = 0; k < VIDEO_SHADOW_MENU; ++k) { const int v = video_shadow_order[k]; if (video_shadow_volume[v] && first_vol < 0) first_vol = v; if (!video_shadow_volume[v] && first_no < 0 && k > 0) first_no = v; }
            assert(first_vol >= 0 && first_no >= 0);
            m.video.object_shadows = first_no;
            assert(!menu_shadow_blocked(&m, first_no) && menu_shadow_blocked(&m, first_vol) && !menu_shadow_blocked(&m, 0));
            vgo(&m, VROW_OBJECT_SHADOWS); m.dirty = 0;
            for (int k = 0; k < VIDEO_SHADOW_MENU; ++k) { tap(&m, INPUT_RIGHT); assert(!video_shadow_volume[video_shadow_kept[m.video.object_shadows]]); }   /* never across the bit */
            m.video.object_shadows = first_vol;
            for (int k = 0; k < VIDEO_SHADOW_MENU; ++k) { tap(&m, INPUT_LEFT); assert(video_shadow_volume[video_shadow_kept[m.video.object_shadows]]); }
            m.campaign_active = 0;
            m.video.object_shadows = first_no; for (int k = 0; k < VIDEO_SHADOW_MENU; ++k) tap(&m, INPUT_RIGHT);
            assert(video_shadow_volume[video_shadow_kept[m.video.object_shadows]]);   /* off a level it reaches them */
            m.campaign_active = 1;
        }
        vgo(&m, VROW_QUALITY);
        assert(video_preset_match(&m.video, VIDEO_MATCH_RUNNING(&m)) == video_preset_match(&m.video, VIDEO_MATCH_RUNNING(&m)));
        { const video_t before = m.video; const int q = video_preset_match(&before, VIDEO_MATCH_RUNNING(&m)); (void)q;
          tap(&m, INPUT_LEFT);
          assert(m.video.anti_aliasing == before.anti_aliasing && m.video.far_props == before.far_props && m.video.crt_filter == before.crt_filter && !menu_shadow_blocked(&m, m.video.object_shadows) && m.video.res_index == before.res_index);
#if PVR_FX_SUBSET
          assert(m.video.fx_normal == before.fx_normal);
#endif
        }
        m.campaign_active = 0;
        m.video = keep; m.dirty = 0;
    }
    /* QUALITY lives on DISPLAY: switch back to apply a preset to every option. */
    vgo(&m, VROW_VEHICLE_PARTICLES);
    assert(m.video_tab == VIDEO_TAB_EFFECTS && m.video_row == 1);   /* SHADERS tab gone; the WATER RIPPLES row that stood here went 2026-12-02 */
    { const int vp = m.video.vehicle_particles; assert(vp > 0 && tap(&m, INPUT_LEFT) == MENU_ACCEPT && m.video.vehicle_particles == vp - 1); }   /* one step down */
    assert(video_preset_of(&m.video) == VIDEO_PRESET_CUSTOM);
    tap(&m, INPUT_LEFT);
    /* WEAPON SHAKE (#197, from CONTROLS): EFFECTS' fourth row (BLOOM and GODRAYS follow with the SH4DER subset); ON / OFF on LEFT, RIGHT or A; menu_t's own saved byte, so QUALITY never moves */
    vgo(&m, VROW_WEAPON_SHAKE);
    assert(m.video_tab == VIDEO_TAB_EFFECTS && m.video_row == video_tab_row_count[VIDEO_TAB_EFFECTS] - 2 - (SHADERS_TEST ? 0 : PVR_FX_SUBSET ? 2 : 0) && m.weapon_shake == 1);   /* FILTER last */
    { const int q = video_preset_of(&m.video); tap(&m, INPUT_ACCEPT); assert(m.weapon_shake == 0 && video_preset_of(&m.video) == q); }
    tap(&m, INPUT_RIGHT); assert(m.weapon_shake == 1);
    tap(&m, INPUT_LEFT); assert(m.weapon_shake == 0);   /* left OFF: RESTORE DEFAULTS below sets it ON */
#if PVR_FX_SUBSET
    /* her spec 2026-11-20: GODRAYS ON turns DIFFRACTION on; GODRAYS OFF greys it and sets it OFF (the value follows GODRAYS) */
    { video_apply_preset(&m.video, VIDEO_PRESET_DEFAULT); assert(m.video.fx_rays_on == 0 && m.video.fx_diffraction == 0);
      vgo(&m, VROW_GODRAYS_ON); tap(&m, INPUT_ACCEPT); assert(m.video.fx_rays_on == 1 && m.video.fx_diffraction == 1);
      vgo(&m, VROW_DIFFRACTION); tap(&m, INPUT_ACCEPT); assert(m.video.fx_diffraction == 0 && m.video.fx_rays_on == 1);   /* the player may turn it off */
      vgo(&m, VROW_GODRAYS_ON); tap(&m, INPUT_ACCEPT); assert(m.video.fx_rays_on == 0 && m.video.fx_diffraction == 0);
      vgo(&m, VROW_DIFFRACTION); tap(&m, INPUT_ACCEPT); assert(m.video.fx_diffraction == 0);   /* greyed with GODRAYS off: no change */
      vgo(&m, VROW_GODRAYS_ON); tap(&m, INPUT_ACCEPT); assert(m.video.fx_rays_on == 1 && m.video.fx_diffraction == 1); }
#endif
    /* #311: PERFORMANCE draws no post-processing layer and no live light: EYE ADAPT, BLOOM, GODRAYS OFF, OBJECT LIGHTING SIMPLE (the lightmap); BALANCED keeps FULL lights and bloom / godrays.
     * VIGNETTE and GRAIN are gone (#511): a stray value in either one changes no preset */
    { video_t p = m.video;
#if PVR_FX_SUBSET
      p.fx_vig = p.fx_grain = 1;
#endif
      video_apply_preset(&p, VIDEO_PRESET_PERFORMANCE);
      assert(p.eye_adapt == 0 && p.object_lighting == VIDEO_LIGHTING_LIGHTMAP && p.object_lighting != VIDEO_LIGHTING_LIGHTS_FULL && video_preset_of(&p) == VIDEO_PRESET_PERFORMANCE);
#if PVR_FX_SUBSET
      assert(p.fx_bloom_on == 0 && p.fx_rays_on == 0 && video_preset_of(&p) == VIDEO_PRESET_PERFORMANCE);   /* the stray VIGNETTE and GRAIN: still PERFORMANCE */
      p.fx_bloom_on = 1; assert(video_preset_of(&p) == VIDEO_PRESET_CUSTOM);
      video_apply_preset(&p, VIDEO_PRESET_DEFAULT); p.fx_vig = 1; assert(video_preset_of(&p) == VIDEO_PRESET_DEFAULT && p.fx_bloom_on == 0 && p.fx_rays_on == 0);   /* BALANCED: the lens rows stay the player's; #333 BLOOM / GODRAYS OFF */
#endif
    }
    /* #510 (her order 2026-12-05): BRIGHTNESS / CONTRAST removed: no row on any tab, always 0 / 0 (neutral); menu_sanitize clears a stray value */
    for (int tb = 0; tb < VIDEO_TABS_ALL; tb++) for (int r = 0; r < VIDEO_TAB_MAX_ROWS; r++) assert(video_tab_rows[tb][r] != VROW_BRIGHTNESS && video_tab_rows[tb][r] != VROW_CONTRAST);
    /* the same for the other removed picture options: ANTI-ALIASING (2X removed 2026-12-05) and VIGNETTE and GRAIN (#511) */
    for (int tb = 0; tb < VIDEO_TABS_ALL; tb++) for (int r = 0; r < VIDEO_TAB_MAX_ROWS; r++) assert(video_tab_rows[tb][r] != VROW_ANTI_ALIASING && video_tab_rows[tb][r] != VROW_FX_VIG && video_tab_rows[tb][r] != VROW_FX_GRAIN);
    assert(m.video.grade_brightness == 0 && m.video.grade_contrast == 0);
#if PVR_FX_SUBSET
    assert(m.video.fx_vig == 0 && m.video.fx_grain == 0);   /* VIGNETTE and GRAIN removed: always 0 */
#endif
    { menu_t s = m; s.video.grade_brightness = 4; s.video.grade_contrast = -3; menu_sanitize(&s); assert(s.video.grade_brightness == 0 && s.video.grade_contrast == 0); }
    m.video.grade_brightness = 3;   /* RESTORE DEFAULTS (below) gives 0 / 0 back */
    vgo(&m, VROW_WEAPON_SHAKE);   /* back to EFFECTS, the last tab */
    tap(&m, INPUT_TAB_NEXT);
    assert(m.video_tab == VIDEO_TAB_DISPLAY && m.video_row == 0 && video_preset_of(&m.video) == VIDEO_PRESET_CUSTOM);   /* EFFECTS is the last tab */
    tap(&m, INPUT_RIGHT);   /* from CUSTOM: Balanced */
    assert(video_preset_of(&m.video) == 1 && m.video.particles == VIDEO_PARTICLE_BALANCED && m.video.flash_objects &&
           m.video.reflection_armour == VIDEO_SHINE_LOCK_ARMOUR && m.video.object_shadows == VIDEO_SHADOW_DEFAULT);
    assert(m.video.anti_aliasing == VIDEO_AA_OFF);   /* the preset keeps it OFF (2X removed 2026-12-05) */
    /* DISPLAY again; RESTORE DEFAULTS restores every tab's options (and the display ones), the last row of DISPLAY */
    m.video.particles = 0; m.video.reflection_vehicles = VIDEO_REFL_BASIC; m.video.draw_distance = 2;
    assert(m.video_tab == VIDEO_TAB_DISPLAY && m.video_row == 0);
    for (int i = 0; i < 7; ++i) tap(&m, INPUT_DOWN);
    assert(m.video_row == 7 && video_tab_rows[VIDEO_TAB_DISPLAY][m.video_row] == VROW_DEFAULTS);
    assert(tap(&m, INPUT_RIGHT) == MENU_SILENT);   /* an action row: only A */
    m.video.crt_filter = VIDEO_CRT_TV;   /* FILTER is a video option too: RESTORE DEFAULTS sets it OFF */
    assert(m.weapon_shake == 0);   /* WEAPON SHAKE (#197): EFFECTS row, RESTORE DEFAULTS sets it ON */
    tap(&m, INPUT_ACCEPT);
    assert(!m.video.widescreen && m.video.res_index == VIDEO_RES_DEFAULT && m.video.hud_margin == HUD_MARGIN_DEFAULT && m.video.hud_size == 0 && m.video.crt_filter == VIDEO_CRT_OFF && m.weapon_shake == 1);
    assert(m.video.grade_brightness == 0 && m.video.grade_contrast == 0);   /* #510: RESTORE DEFAULTS gives neutral */
    assert(m.video.anti_aliasing == VIDEO_AA_OFF);   /* Balanced's: OFF (2X removed 2026-12-05) */
    assert(m.video.draw_distance == VIDEO_DRAW_DEFAULT && m.video.object_detail == VIDEO_OBJECT_DETAIL_DEFAULT &&
           m.video.particles == VIDEO_PARTICLE_BALANCED && m.video.flash_objects &&
           m.video.detail_distance == VIDEO_DETAIL_DISTANCE_DEFAULT &&
           m.video.reflection_environment == VIDEO_WALL_GLASS && m.video.reflection_vehicles == VIDEO_REFL_BASIC &&   /* v25: GLASS ONLY */
           m.video.reflection_armour == VIDEO_SHINE_LOCK_ARMOUR && m.video.reflection_distance == VIDEO_REFLECTION_BALANCED &&
           m.video.object_lighting == VIDEO_LIGHTING_BALANCED && m.video.object_shadows == VIDEO_SHADOW_DEFAULT);
    m.video.crt_filter = 99; menu_sanitize(&m); assert(m.video.crt_filter == VIDEO_CRT_COUNT - 1); m.video.crt_filter = VIDEO_CRT_OFF;   /* the sanitizer clamps FILTER */
    m.video.res_index = 99;
    m.video.hud_margin = 99;
    m.video.draw_distance = -4; m.video.object_detail = 9; m.video.particles = 9; m.video.flash_objects = 5;
    m.video.detail_distance = 99; m.video.bump_distance = 99; m.video.reflection_distance = 99;
    m.video.reflection_environment = 7; m.video.reflection_vehicles = 7; m.video.reflection_armour = -2;
    m.video.object_lighting = 9; m.video.object_shadows = -3; m.video.anti_aliasing = 9;
    menu_sanitize(&m);
    assert(m.video.res_index == VIDEO_RES_WIDE && m.video.anti_aliasing == VIDEO_AA_OFF);   /* 99 clamps to the last resolution, 768x480 (no anti-aliasing there either) */
    m.video.res_index = VIDEO_RES_DEFAULT; m.video.anti_aliasing = 9;
    menu_sanitize(&m);
    assert(m.video.anti_aliasing == VIDEO_AA_OFF);   /* a stored value of any kind reads OFF: no 2X (removed 2026-12-05) */
    m.video.res_index = VIDEO_RES_COUNT - 1;
    assert(m.video.object_lighting == VIDEO_LIGHTING_LIGHTS_FULL && m.video.object_shadows == 0);   /* 9 clamps to the last stored value, LAMPS, which reads FULL (#282) */
    assert(m.video.res_index == VIDEO_RES_COUNT - 1 && m.video.hud_margin == HUD_MARGIN_MAX);
    assert(m.video.draw_distance == 0 && m.video.object_detail == VIDEO_OBJECT_DETAIL_LEVELS - 1 &&   /* the stored range (menu_sanitize clamps; settings_unpack retires the values, video_object_sanitize) */
           m.video.particles == VIDEO_PARTICLE_COUNT - 1 && m.video.flash_objects == 1 &&
           m.video.detail_distance == VIDEO_DETAIL_DISTANCE_COUNT - 1 && m.video.bump_distance == VIDEO_BUMP_DISTANCE_COUNT - 1 &&
           m.video.reflection_distance == VIDEO_REFLECTION_DISTANCE_COUNT - 1 &&
           m.video.reflection_environment == VIDEO_SHINE_LOCK_WALL && m.video.reflection_vehicles == VIDEO_SHINE_LOCK_VEHICLE && m.video.reflection_armour == VIDEO_SHINE_LOCK_ARMOUR);   /* the SHINE values read the locked ones (her spec 2026-11-12) */
    tap(&m, INPUT_TAB_NEXT);   /* a tab the page is left from: B goes to the main menu, the tab is remembered */
    assert(m.video_tab == VIDEO_TAB_CAMERA);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_SETTINGS);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_MAIN);
    assert(tap(&m, INPUT_TAB_NEXT) == MENU_SILENT && tap(&m, INPUT_TAB_PREV) == MENU_SILENT && m.page == PAGE_MAIN);   /* the triggers mean nothing here */
    m.main_row = menu_main_row_of(MAIN_CREDITS);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_MAIN && m.launch_level == 7);   /* CREDITS runs the roll (main.c level_credits) ... */
    m.launch_level = 0;
    menu_init(&m);
    m.unlocks |= (int)MENU_FLAG_SCHEME_ASKED; m.theme_asked = 1; m.experience_asked = 1; m.filter_asked = 1;   /* a save that has answered the first start's questions */
    assert(m.difficulty == 1 && !m.campaign_active);
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_CAMPAIGN && !m.launch_level);
    /* idle rows: START, LEVEL, DIFFICULTY (her 2026-11-03 order: START POINT is gone; start_section stays 0) */
    tap(&m, INPUT_DOWN);
    assert(m.campaign_row == 1 && m.level == 0);             /* level select: OpenCE map order, a10 first */
    tap(&m, INPUT_RIGHT);
    assert(m.level == 1 && m.start_section == 0);            /* a30 */
    tap(&m, INPUT_LEFT); tap(&m, INPUT_LEFT);
    assert(m.level == MAP_COUNT - 1);                        /* wraps to d40 */
    tap(&m, INPUT_RIGHT);
    assert(m.level == 0);
    tap(&m, INPUT_ACCEPT);
    assert(!m.launch_level && m.page == PAGE_CAMPAIGN);      /* the level row never launches */
    tap(&m, INPUT_DOWN);
    for (int i = 0; i < 8; i++) tap(&m, INPUT_RIGHT);
    assert(m.difficulty == 3 && !m.dirty);
    tap(&m, INPUT_ACCEPT);
    assert(!m.launch_level && m.page == PAGE_CAMPAIGN); /* Difficulty row never launches. */
    for (int i = 0; i < 8; i++) tap(&m, INPUT_LEFT);
    assert(m.difficulty == 0);
    tap(&m, INPUT_DOWN);
    assert(m.campaign_row == 0 && m.start_section == 0);   /* DIFFICULTY's next row wraps to START: three idle rows */
    tap(&m, INPUT_RIGHT); tap(&m, INPUT_LEFT);
    assert(m.campaign_row == 0 && m.start_section == 0);   /* nothing on START takes a value */
    m.level = 0;
    m.start_section = 0;
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 1 && m.page == PAGE_MAIN);
    m.launch_level = 0;
    {   /* F-DEBUG-START-POINTS: a dev image has START POINT under DIFFICULTY (a10 sections, a map's BSP starts); a new level drops it; idle and in a game */
        menu_t d = m;
        menu_dev_image = 1;
        d.page = PAGE_CAMPAIGN; d.campaign_row = 0; d.level = 0; d.start_section = 0;
        tap(&d, INPUT_DOWN); tap(&d, INPUT_DOWN); tap(&d, INPUT_DOWN);
        assert(d.campaign_row == 3);
        tap(&d, INPUT_RIGHT); tap(&d, INPUT_RIGHT);
        assert(d.start_section == 2);
        tap(&d, INPUT_LEFT); tap(&d, INPUT_LEFT); tap(&d, INPUT_LEFT);
        assert(d.start_section == (int)map_start_count(0) - 1);   /* wraps */
        tap(&d, INPUT_ACCEPT);
        assert(!d.launch_level && d.page == PAGE_CAMPAIGN);    /* the row never launches */
        tap(&d, INPUT_DOWN);
        assert(d.campaign_row == 0 && d.start_section == (int)map_start_count(0) - 1);   /* four idle rows */
        tap(&d, INPUT_DOWN); tap(&d, INPUT_RIGHT);
        assert(d.level == 1 && d.start_section == 0);           /* the next map's start points */
        d.campaign_active = 1; d.campaign_row = 0;
        for (int i = 0; i < 6; i++) tap(&d, INPUT_DOWN);
        assert(d.campaign_row == 6);
        tap(&d, INPUT_ACCEPT);
        assert(d.launch_level == 4);                            /* ABANDON under START POINT */
        menu_dev_image = 0;
        d.page = PAGE_CAMPAIGN; d.campaign_row = 0; d.campaign_active = 0; d.start_section = 3; d.launch_level = 0;
        tap(&d, INPUT_DOWN);
        assert(d.start_section == 0);                           /* a release image: always the beginning */
    }
    m.campaign_active = 1;
    /* a game in progress: RESUME, RESTART CHECKPOINT, NEW CAMPAIGN, LEVEL, DIFFICULTY, ABANDON */
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 2); /* Resume preserves active state. */
    m.launch_level = 0;
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 3); /* Explicit checkpoint restart. */
    m.launch_level = 0;
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 1); /* Explicit new campaign. */
    m.launch_level = 0;
    tap(&m, INPUT_ACCEPT);
    for (int i = 0; i < 3; i++) tap(&m, INPUT_DOWN);   /* past level and difficulty */
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 4); /* Explicit abandon. */
    m.launch_level = 0;
    m.campaign_active = 0;
    tap(&m, INPUT_ACCEPT);
    menu_update(&m, 0, now += 20);
    assert(m.campaign_row == 0); /* A stale paused row cannot launch wrong command. */
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_MAIN && !m.launch_level);
    menu_init(&m);
    m.campaign_active=1;m.page=PAGE_PAUSE;
    assert(!m.debug_info);
    assert(PAUSE_ROWS==6 && PAUSE_ROW_SAVE_QUIT==PAUSE_ROWS-1 && PAUSE_ROW_SAVE==PAUSE_ROW_SAVE_QUIT-1 && PAUSE_ROW_SETTINGS==PAUSE_ROW_SAVE-1);   /* #123 order, #135 no MAIN MENU row */
    tap(&m,INPUT_UP);assert(m.pause_row==PAUSE_ROW_SAVE_QUIT);   /* SAVE AND QUIT is the last row (#135) */
    tap(&m,INPUT_LEFT);assert(m.page==PAGE_PAUSE && !m.launch_level);   /* no value row on the list */
    tap(&m,INPUT_UP);assert(m.pause_row==PAUSE_ROW_SAVE);
    tap(&m,INPUT_UP);assert(m.pause_row==PAUSE_ROW_SETTINGS);
    tap(&m,INPUT_ACCEPT);assert(m.page==PAGE_SETTINGS);
    tap(&m,INPUT_BACK);assert(m.page==PAGE_PAUSE);
    tap(&m,INPUT_BACK);assert(m.launch_level==2);
    m.launch_level=0;m.pause_row=1;
    tap(&m,INPUT_ACCEPT);assert(m.pause_confirm==2 && !m.pause_confirm_yes && !m.launch_level);   /* #215: the card first, NO lit */
    assert(tap(&m,INPUT_DOWN)==MENU_SILENT && m.pause_row==1);   /* the list does not move under the card */
    assert(tap(&m,INPUT_ACCEPT)==MENU_BACK && !m.pause_confirm && !m.launch_level && m.page==PAGE_PAUSE);   /* A on NO: back, nothing restarted (the accident path) */
    tap(&m,INPUT_ACCEPT);tap(&m,INPUT_RIGHT);assert(m.pause_confirm_yes);
    tap(&m,INPUT_ACCEPT);assert(m.launch_level==3);
    m.launch_level=0;m.pause_row=PAUSE_ROW_RESTART_LEVEL;
    tap(&m,INPUT_ACCEPT);assert(m.pause_confirm==PAUSE_ROW_RESTART_LEVEL+1 && !m.pause_confirm_yes);
    tap(&m,INPUT_RIGHT);assert(tap(&m,INPUT_BACK)==MENU_BACK && !m.launch_level && m.page==PAGE_PAUSE && !m.pause_confirm);   /* B is NO even on YES, never RESUME */
    tap(&m,INPUT_ACCEPT);tap(&m,INPUT_LEFT);tap(&m,INPUT_ACCEPT);assert(m.launch_level==14);   /* RESTART LEVEL */
    m.launch_level=0;m.pause_row=PAUSE_ROW_SAVE;   /* #79: SAVE asks level.c for the write (SAVING first, then the VMU), no launch, a second press while it waits is silent */
    tap(&m,INPUT_ACCEPT);assert(m.pause_save==1 && !m.launch_level && m.page==PAGE_PAUSE);
    m.pause_save_result[0]='x';tap(&m,INPUT_ACCEPT);assert(m.pause_save==1 && m.pause_save_result[0]=='x');
    m.pause_save=0;
    m.launch_level=0;m.pause_row=PAUSE_ROW_SAVE_QUIT;
    tap(&m,INPUT_ACCEPT);assert(m.pause_confirm==PAUSE_ROW_SAVE_QUIT+1 && !m.launch_level);
    tap(&m,INPUT_RIGHT);tap(&m,INPUT_ACCEPT);assert(m.launch_level==4);   /* SAVE AND QUIT */
    m.launch_level=0;m.pause_row=0;
    tap(&m,INPUT_ACCEPT);assert(m.launch_level==2);
    /* a campaign save on the VMU (her 2026-10-29 ruling): CAMPAIGN opens on CONTINUE / LEVEL SELECT first, not the flat list */
    menu_init(&m);
    m.unlocks |= (int)MENU_FLAG_SCHEME_ASKED; m.theme_asked = 1; m.experience_asked = 1; m.filter_asked = 1;
    m.save_present=1;m.save_map=0;m.save_difficulty=2;
    tap(&m,INPUT_ACCEPT);tap(&m,INPUT_ACCEPT);
    assert(m.page==PAGE_CAMPAIGN_START && m.campaign_row==0 && !m.launch_level);   /* CONTINUE is the default row */
    tap(&m,INPUT_DOWN);assert(m.campaign_row==1);                                  /* LEVEL SELECT */
    tap(&m,INPUT_DOWN);assert(m.campaign_row==0);                                  /* two rows: wraps back to CONTINUE */
    tap(&m,INPUT_BACK);assert(m.page==PAGE_MAIN);                                  /* B from CONTINUE/LEVEL SELECT: the main menu */
    tap(&m,INPUT_ACCEPT);assert(m.page==PAGE_CAMPAIGN_START && m.campaign_row==0);
    tap(&m,INPUT_DOWN);tap(&m,INPUT_ACCEPT);
    assert(m.page==PAGE_CAMPAIGN && m.campaign_row==0 && !m.launch_level);         /* LEVEL SELECT: today's level/difficulty/start point list */
    tap(&m,INPUT_BACK);assert(m.page==PAGE_CAMPAIGN_START && m.campaign_row==0);   /* B from the level list: back to CONTINUE/LEVEL SELECT, not the main menu */
    tap(&m,INPUT_DOWN);tap(&m,INPUT_ACCEPT);assert(m.page==PAGE_CAMPAIGN);
    tap(&m,INPUT_DOWN);
    assert(m.campaign_row==1);                                /* LEVEL */
    tap(&m,INPUT_RIGHT);assert(m.level==1);
    tap(&m,INPUT_LEFT);
    tap(&m,INPUT_DOWN);
    assert(m.campaign_row==2);                                /* DIFFICULTY, the last of three: CONTINUE no longer lives on this page */
    tap(&m,INPUT_DOWN);
    assert(m.campaign_row==0);                                /* DIFFICULTY, then wraps to START: three rows, no START POINT */
    tap(&m,INPUT_ACCEPT);assert(m.launch_level==1);           /* START still begins a new campaign (CONTINUE's launch_level 5 is tested on PAGE_CAMPAIGN_START below) */
    m.launch_level=0;
    menu_init(&m);
    m.unlocks |= (int)MENU_FLAG_SCHEME_ASKED; m.theme_asked = 1; m.experience_asked = 1; m.filter_asked = 1;
    m.save_present=1;m.save_map=0;m.save_difficulty=2;
    tap(&m,INPUT_ACCEPT);tap(&m,INPUT_ACCEPT);
    assert(m.page==PAGE_CAMPAIGN_START && m.campaign_row==0);
    tap(&m,INPUT_ACCEPT);assert(m.launch_level==5 && m.page==PAGE_MAIN);          /* CONTINUE: load the VMU save */
    m.launch_level=0;
    menu_init(&m);
    m.unlocks |= (int)MENU_FLAG_SCHEME_ASKED; m.theme_asked = 1; m.experience_asked = 1; m.filter_asked = 1;
    tap(&m,INPUT_ACCEPT);tap(&m,INPUT_ACCEPT);
    assert(m.page==PAGE_CAMPAIGN);                            /* no save: straight to the level list, no extra click */
    tap(&m,INPUT_UP);assert(m.campaign_row==2);               /* three rows: START, LEVEL, DIFFICULTY */
    /* A running game (pause menu, campaign_active): the RESOLUTION row does nothing, presets and RESTORE DEFAULTS leave it alone (the user, 2026-10-22); her 2026-11-23: a preset also leaves ANTI-ALIASING, FAR PROPS, OBJECT SHADOWS and BUMP (menu_pause_locked), the match is the one a running game sees (2) */
    menu_init(&m); m.page = PAGE_VIDEO; m.campaign_active = 1;
    m.video.res_index = 0; m.video_row = 2; m.dirty = 0;
    assert(video_tab_rows[0][2] == VROW_RESOLUTION);
    assert(tap(&m, INPUT_RIGHT) == MENU_SILENT && tap(&m, INPUT_LEFT) == MENU_SILENT && tap(&m, INPUT_ACCEPT) == MENU_SILENT);
    assert(m.video.res_index == 0 && !m.dirty && m.page == PAGE_VIDEO && !m.launch_level);
    m.video.res_index = 1;
    assert(tap(&m, INPUT_RIGHT) == MENU_SILENT && tap(&m, INPUT_LEFT) == MENU_SILENT && m.video.res_index == 1);
    m.video.res_index = 0; m.video_row = 0;   /* QUALITY: Balanced at 320x240 still reads BALANCED, the preset keeps 320x240 */
    video_apply_preset(&m.video, VIDEO_PRESET_DEFAULT); m.video.res_index = 0;
    assert(video_preset_match(&m.video, 2) == VIDEO_PRESET_DEFAULT && video_preset_match(&m.video, 0) == VIDEO_PRESET_CUSTOM);
    tap(&m, INPUT_LEFT);
    assert(video_preset_match(&m.video, 2) == VIDEO_PRESET_PERFORMANCE && m.video.res_index == 0 && m.page == PAGE_VIDEO);
    tap(&m, INPUT_RIGHT);
    assert(video_preset_match(&m.video, 2) == VIDEO_PRESET_DEFAULT && m.video.res_index == 0);   /* FIDELITY and XTREME are gone (her spec 2026-11-12): BALANCED is the last preset */
    m.video.res_index = 1; m.video_row = 7;   /* RESTORE DEFAULTS keeps the running game's resolution */
    assert(video_tab_rows[0][7] == VROW_DEFAULTS);
    tap(&m, INPUT_ACCEPT);
    assert(video_preset_match(&m.video, 2) == VIDEO_PRESET_DEFAULT && m.video.res_index == 1 && m.page == PAGE_VIDEO);
    m.video.res_index = 0; tap(&m, INPUT_ACCEPT);
    assert(m.video.res_index == 0);
    /* the main menu with no game in memory keeps every route as before */
    menu_init(&m); m.page = PAGE_VIDEO; m.video_row = 2; m.video.res_index = 0;
    tap(&m, INPUT_RIGHT);
    assert(m.video.res_index == 1);
    /* SCREEN SHAPE x RESOLUTION: xsq = (frame W/H) / (TV W/H) */
    {
        static const float want[VIDEO_RES_COUNT][VIDEO_SHAPE_COUNT] = { { 1.0f, 5.0f / 6.0f, 0.75f }, { 1.0f, 5.0f / 6.0f, 0.75f }, { 1.2f, 1.0f, 0.9f } };
        for (int r = 0; r < VIDEO_RES_COUNT; r++)
            for (int s = 0; s < VIDEO_SHAPE_COUNT; s++) {
                const float got = video_xsq(r, s);
                assert(got > want[r][s] - 1e-6f && got < want[r][s] + 1e-6f);
            }
        assert(video_xsq(1, 2) == 0.75f && video_xsq(2, 2) == 0.9f && video_xsq(2, 1) == 1.0f);   /* exact: the old 0.75; the new 0.9 and 1.0 */
        assert(video_res_height[0] == 240 && video_res_height[1] == 480 && video_res_height[2] == 480 && video_res_width[VIDEO_RES_WIDE] == 768);
    }
    /* 768x480 WIDE: a test first, the value only on ACCEPT; 2X anti-aliasing forced off and greyed; the shape loses 4:3 */
    {
        menu_init(&m); m.page = PAGE_VIDEO; m.video_row = 2; m.video.anti_aliasing = VIDEO_AA_OFF;   /* DISPLAY row 2: RESOLUTION (ANTI-ALIASING is OFF, 2X removed 2026-12-05) */
        tap(&m, INPUT_RIGHT);
        assert(m.wide_test == 1 && m.video.res_index == 1 && m.video.anti_aliasing == VIDEO_AA_OFF && !m.dirty);   /* ... then the test is asked for, nothing set */
        menu_wide_result(&m, 0);   /* cancelled / timed out */
        assert(!m.wide_test && m.video.res_index == 1 && m.video.anti_aliasing == VIDEO_AA_OFF && !m.dirty);
        m.video.widescreen = VIDEO_SHAPE_43;
        m.wide_test = 1;
        menu_wide_result(&m, 1);
        assert(!m.wide_test && m.video.res_index == VIDEO_RES_WIDE && m.video.anti_aliasing == VIDEO_AA_OFF && m.video.widescreen == VIDEO_SHAPE_1610 && m.dirty);
        tap(&m, INPUT_RIGHT);
        assert(m.video.res_index == VIDEO_RES_WIDE && !m.wide_test);   /* the end of the list */
        /* RESOLUTION (row 2) is at its end, and A does nothing on it; SCREEN SHAPE (row 1) offers 16:10 and 16:9 only. ANTI-ALIASING is gone and stays OFF */
        assert(tap(&m, INPUT_RIGHT) == MENU_SILENT && tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.video.anti_aliasing == VIDEO_AA_OFF);
        m.video_tab = VIDEO_TAB_DISPLAY; m.video_row = 1;
        tap(&m, INPUT_LEFT);
        assert(m.video.widescreen == VIDEO_SHAPE_1610);
        tap(&m, INPUT_RIGHT);
        assert(m.video.widescreen == VIDEO_SHAPE_169);
        assert(tap(&m, INPUT_RIGHT) == MENU_SILENT && m.video.widescreen == VIDEO_SHAPE_169);
        tap(&m, INPUT_ACCEPT);   /* A wraps: 16:9 -> 16:10 (never 4:3) */
        assert(m.video.widescreen == VIDEO_SHAPE_1610);
        /* QUALITY keeps 768x480 and its rules, and still reads its preset (RIGHT from Balanced is FIDELITY since v44; its 2X anti-aliasing is the one difference) */
        m.video_row = 0;
        tap(&m, INPUT_RIGHT);
        assert(m.video.res_index == VIDEO_RES_WIDE && m.video.anti_aliasing == VIDEO_AA_OFF && video_preset_of(&m.video) == VIDEO_PRESET_FIDELITY && m.page == PAGE_VIDEO);
        /* a running game never reaches the test (RESOLUTION is dead there) */
        menu_init(&m); m.page = PAGE_VIDEO; m.video_row = 2; m.campaign_active = 1;
        tap(&m, INPUT_RIGHT);
        assert(!m.wide_test && m.video.res_index == VIDEO_RES_DEFAULT);
        /* stepping back to 640x480 is an ordinary change */
        menu_init(&m); m.page = PAGE_VIDEO; m.video_row = 2; m.video.res_index = VIDEO_RES_WIDE; m.video.anti_aliasing = VIDEO_AA_OFF; m.video.widescreen = VIDEO_SHAPE_169;
        tap(&m, INPUT_LEFT);
        assert(m.video.res_index == 1 && m.video.widescreen == VIDEO_SHAPE_169 && !m.wide_test);
        /* the live test screen: focus on CANCEL; ACCEPT is LEFT then A; A on CANCEL, B and the 10 s timeout cancel; a button held in is not a press */
        uint64_t t = 100000;
        menu_init(&m);
        menu_wide_test_begin(&m, t);
        assert(m.page == PAGE_WIDE_TEST && m.wide_choice == 1);
        assert(menu_wide_test_step(&m, INPUT_ACCEPT, t += 16) == -1);   /* A still held from the menu */
        assert(menu_wide_test_step(&m, 0, t += 16) == -1);
        assert(menu_wide_test_step(&m, INPUT_ACCEPT, t += 16) == 0);    /* A on CANCEL */
        menu_wide_test_begin(&m, t);
        assert(menu_wide_test_step(&m, 0, t += 16) == -1 && menu_wide_test_step(&m, INPUT_LEFT, t += 16) == -1 && m.wide_choice == 0);
        assert(menu_wide_test_step(&m, 0, t += 16) == -1);
        assert(menu_wide_test_step(&m, INPUT_ACCEPT, t += 16) == 1);    /* LEFT, A */
        menu_wide_test_begin(&m, t);
        assert(menu_wide_test_step(&m, 0, t += 16) == -1 && menu_wide_test_step(&m, INPUT_LEFT, t += 16) == -1);
        assert(menu_wide_test_step(&m, INPUT_RIGHT, t += 16) == -1 && m.wide_choice == 1);   /* RIGHT goes back to CANCEL */
        assert(menu_wide_test_step(&m, 0, t += 16) == -1 && menu_wide_test_step(&m, INPUT_ACCEPT, t += 16) == 0);
        menu_wide_test_begin(&m, t);   /* the two buttons are stacked: UP is ACCEPT CHANGES, DOWN is CANCEL */
        assert(menu_wide_test_step(&m, 0, t += 16) == -1 && menu_wide_test_step(&m, INPUT_UP, t += 16) == -1 && m.wide_choice == 0);
        assert(menu_wide_test_step(&m, 0, t += 16) == -1 && menu_wide_test_step(&m, INPUT_DOWN, t += 16) == -1 && m.wide_choice == 1);
        assert(menu_wide_test_step(&m, 0, t += 16) == -1 && menu_wide_test_step(&m, INPUT_UP, t += 16) == -1);
        assert(menu_wide_test_step(&m, 0, t += 16) == -1 && menu_wide_test_step(&m, INPUT_ACCEPT, t += 16) == 1);   /* UP, A */
        menu_wide_test_begin(&m, t);
        assert(menu_wide_test_step(&m, 0, t += 16) == -1 && menu_wide_test_step(&m, INPUT_BACK, t += 16) == 0);   /* B */
        menu_wide_test_begin(&m, t);
        assert(menu_wide_test_step(&m, INPUT_LEFT, t += 16) == -1);
        assert(menu_wide_test_step(&m, 0, t + WIDE_TEST_MS - 20) == -1);
        assert(menu_wide_test_step(&m, 0, t + WIDE_TEST_MS) == 0);   /* 10 s without a decision */
        assert(menu_wide_test_step(&m, 0, t + WIDE_TEST_MS + 5000) == 0);
    }
    /* Long modal help remains reachable; scroll stops at both edges, A/B still resume. */
    menu_init(&m); m.page = PAGE_HELP;
    strcpy(m.help,"one\ntwo\nthree\nfour\nfive\nsix\nseven\neight\nnine\nten\neleven\ntwelve");
    assert(menu_help_lines(m.help) == 12);
    assert(tap(&m,INPUT_UP) == MENU_SILENT && !m.help_scroll);
    for (int i=0;i<20;i++) tap(&m,INPUT_DOWN);
    assert(m.help_scroll == 2 && !m.launch_level);
    tap(&m,INPUT_UP); assert(m.help_scroll == 1);
    tap(&m,INPUT_BACK); assert(m.launch_level == 2);
    char line[MENU_HELP_COLUMNS+1], unbroken[130];
    memset(unbroken,'W',129); unbroken[129]=0;
    const char *rest=menu_help_line(unbroken,line);
    assert(strlen(line)==MENU_HELP_COLUMNS && rest==unbroken+MENU_HELP_COLUMNS);
    assert(menu_help_lines(unbroken)==3);
    rest=menu_help_line("first\n\nlast",line); assert(!strcmp(line,"first"));
    rest=menu_help_line(rest,line); assert(!line[0] && !strcmp(rest,"last"));
    /* SETTINGS > MASTER CHIEF (HALO 1 / HALO 2): no row until the Halo 2 Chief was found in DREAMCAST MAGIC (MENU_UNLOCK_H2_CHIEF); then before RESTORE
     * DEFAULTS. Any key flips it; RESTORE DEFAULTS sets HALO 1 and keeps the find; a save that names HALO 2 without the find reads HALO 1. */
    {
        menu_t c;
        menu_init(&c);
        c.unlocks = (int)MENU_FLAG_SCHEME_ASKED; c.theme_asked = 1; c.experience_asked = 1; c.filter_asked = 1;
        tap(&c, INPUT_ACCEPT); c.main_row = menu_main_row_of(MAIN_SETTINGS); tap(&c, INPUT_ACCEPT);
        assert(c.page == PAGE_SETTINGS && menu_settings_rows(&c) == SETTINGS_ROWS);
        tap(&c, INPUT_UP);
        assert(c.settings_row == SETTINGS_ROWS - 2);   /* a wrap skips RESTORE ALL DEFAULTS */
        c.settings_row = SETTINGS_ROWS - 1;
        assert(menu_settings_row_id(&c, c.settings_row) == SROW_DEFAULTS);   /* locked: no row */
        c.unlocks |= (int)MENU_UNLOCK_H2_CHIEF;   /* found */
        assert(menu_settings_rows(&c) == SETTINGS_ROWS + 1 && menu_settings_row_id(&c, SETTINGS_ROWS - 1) == SROW_CHIEF &&
               menu_settings_row_id(&c, SETTINGS_ROWS) == SROW_DEFAULTS);
        c.dirty = 0;
        assert(tap(&c, INPUT_RIGHT) == MENU_ACCEPT && (c.unlocks & (int)MENU_FLAG_ALT_CHIEF) && c.dirty);   /* HALO 2 */
        tap(&c, INPUT_ACCEPT);
        assert(!(c.unlocks & (int)MENU_FLAG_ALT_CHIEF));   /* HALO 1 */
        tap(&c, INPUT_LEFT);
        tap(&c, INPUT_DOWN);
        assert(menu_settings_row_id(&c, c.settings_row) == SROW_DEFAULTS);
        tap(&c, INPUT_ACCEPT); tap(&c, INPUT_DOWN); tap(&c, INPUT_ACCEPT);   /* RESTORE DEFAULTS, past the confirm */
        assert(!(c.unlocks & (int)MENU_FLAG_ALT_CHIEF) && (c.unlocks & (int)MENU_UNLOCK_H2_CHIEF) && (c.unlocks & (int)MENU_FLAG_SCHEME_ASKED));
        tap(&c, INPUT_DOWN);
        assert(menu_settings_rows(&c) == SETTINGS_ROWS + 1 && c.settings_row == 0);   /* the longer list wraps */
        c.unlocks = (int)MENU_FLAG_ALT_CHIEF; c.settings_row = SETTINGS_ROWS;   /* HALO 2 without the find (a damaged save) */
        menu_sanitize(&c);
        assert(!(c.unlocks & (int)MENU_FLAG_ALT_CHIEF) && c.settings_row == SETTINGS_ROWS - 1);
    }
    {   /* the second stick's rest starts again for another pad, other capability bits, or an absent poll between (KOS keeps one device pointer per slot across an unplug) */
        controls_stick2_t st;
        memset(&st, 0, sizeof(st));
        int8_t rrx, rry;
        const int dev_a = 0, dev_b = 0;
        assert(controls_stick2_poll(&st, &dev_a, 1u, 0, -128, &rrx, &rry) == 0 && rry == -128);   /* a plain pad parking the axis at the edge: rest -128 */
        assert(controls_stick2_poll(&st, &dev_a, 1u, 0, -128, &rrx, &rry) == 0 && rry == -128);
        assert(controls_stick2_poll(&st, &dev_a, 1u, 0, -60, &rrx, &rry) == 1);   /* moved 68: seen, and it stays */
        assert(controls_stick2_poll(&st, &dev_a, 1u, 0, -128, &rrx, &rry) == 1 && rry == -128);
        controls_stick2_absent(&st);   /* unplugged, the same pointer after the replug: forgotten */
        assert(controls_stick2_poll(&st, &dev_a, 1u, 0, 0, &rrx, &rry) == 0 && rry == 0);   /* a stick resting centred this time: its own rest */
        assert(controls_stick2_poll(&st, &dev_a, 1u, 0, 10, &rrx, &rry) == 0 && rry == 0);
        assert(controls_stick2_poll(&st, &dev_a, 1u, 0, 100, &rrx, &rry) == 1);
        assert(controls_stick2_poll(&st, &dev_a, 3u, 0, 100, &rrx, &rry) == 0 && rry == 100);   /* other capability bits (a second stick appeared): fresh */
        assert(controls_stick2_poll(&st, &dev_b + 0, 3u, 0, 100, &rrx, &rry) == 0);   /* same pointer, same bits, no gap: unchanged */
        static int other;
        assert(controls_stick2_poll(&st, &other, 3u, 0, -128, &rrx, &rry) == 0 && rry == -128);   /* another device: fresh */
    }
    {   /* the keyboard's keys (menu_key_input, controls_dc.c): Q / PgUp and E / PgDn are the tabs, Escape and Backspace leave a menu, Enter and Space accept; other keys do nothing */
        assert(key_input(0x28) == INPUT_ACCEPT && key_input(0x2c) == INPUT_ACCEPT);   /* Enter, Space */
        assert(key_input(0x29) == INPUT_BACK && key_input(0x2a) == INPUT_BACK);      /* Escape, Backspace */
        assert(key_input(0x14) == INPUT_TAB_PREV && key_input(0x4b) == INPUT_TAB_PREV);   /* Q, PgUp */
        assert(key_input(0x08) == INPUT_TAB_NEXT && key_input(0x4e) == INPUT_TAB_NEXT);   /* E, PgDn */
        assert(key_input(0x52) == INPUT_UP && key_input(0x51) == INPUT_DOWN);
        assert(key_input(0x50) == INPUT_LEFT && key_input(0x4f) == INPUT_RIGHT);
        assert(key_input(0x04) == 0);   /* A is not a menu key */
        controls_input_t none;
        memset(&none, 0, sizeof(none));
        none.have_keyboard = 1;
        assert(menu_key_input(&none) == 0);   /* keyboard attached, nothing held */
    }
    {   /* the right stick scrolls the menus on a pad with a second stick (menu_pad_input); a one-stick pad is unchanged */
        controls_input_t in;
        memset(&in, 0, sizeof(in));
        in.have_pad = 1;
        in.ry = -100;   /* a plain pad: no second stick, whatever the axis says (an emulator may park it at an edge) */
        assert(menu_pad_input(&in) == 0);
        in.second_stick = 1;
        in.ry_rest = 0;
        assert(menu_pad_input(&in) == INPUT_UP);
        in.ry = 100;
        assert(menu_pad_input(&in) == INPUT_DOWN);
        in.ry = 48; assert(menu_pad_input(&in) == 0);      /* the dead zone: the left stick's 48 of 127 */
        in.ry = -48; assert(menu_pad_input(&in) == 0);
        in.ry = 49; assert(menu_pad_input(&in) == INPUT_DOWN);
        in.ry = 0; in.rx = 127; assert(menu_pad_input(&in) == 0);   /* right stick left / right does nothing */
        in.rx = 0; in.ry_rest = -128; in.ry = -128; assert(menu_pad_input(&in) == 0);   /* an axis resting at the edge never scrolls */
        in.ry = -100; assert(menu_pad_input(&in) == 0);   /* 28 from where it rests: inside the dead zone */
        in.ry = -128 + 60; assert(menu_pad_input(&in) == INPUT_DOWN);
        in.ry_rest = 0; in.ry = 100; in.pad = 1u << PAD_DDOWN;   /* D-pad and stick together: one DOWN bit */
        assert(menu_pad_input(&in) == INPUT_DOWN);
        in.pad = 0; in.ly = -100; in.ry = 100; assert(menu_pad_input(&in) == (INPUT_UP | INPUT_DOWN));   /* opposite directions cancel in menu_update */
        in.ly = 0; in.ry = 0; in.pad = (1u << PAD_A) | (1u << PAD_L); assert(menu_pad_input(&in) == (INPUT_ACCEPT | INPUT_TAB_PREV));
        menu_t m;   /* no double fire: the stick and the D-pad down at once move one row, with the one repeat clock */
        menu_init(&m);
        m.page = PAGE_SETTINGS;
        m.settings_row = 0;
        uint64_t t = 1000;
        in.pad = 1u << PAD_DDOWN; in.ry = 100; in.ly = 0;
        assert(menu_update(&m, menu_pad_input(&in), t) == MENU_MOVE && m.settings_row == 1);
        assert(menu_update(&m, menu_pad_input(&in), t += 16) == MENU_SILENT && m.settings_row == 1);   /* held: no second step before the repeat delay */
        in.pad = 0; assert(menu_update(&m, menu_pad_input(&in), t += 16) == MENU_SILENT && m.settings_row == 1);   /* the stick alone keeps the same hold */
        assert(menu_update(&m, menu_pad_input(&in), t += 400) == MENU_MOVE && m.settings_row == 2);   /* the repeat */
        in.ry = 0; menu_update(&m, menu_pad_input(&in), t += 16);
        in.ry = -100; assert(menu_update(&m, menu_pad_input(&in), t += 16) == MENU_MOVE && m.settings_row == 1);   /* up with the right stick */
    }
    /* Every possible host pick mask: legacy contract rooms never leak into
     * custom selection, including a stale contract-only saved choice. */
    menu_init(&m);
    m.page = PAGE_FIREFIGHT; m.ff_row = 1; m.ff_side = 0;
    for (unsigned mask = 0; mask <= 0xFFFFu; mask++) {
        m.ff_arenas[0] = mask;
        const unsigned offered = menu_ff_arena_mask(&m);
        assert(offered && !(offered & ~MENU_FF_FREEPLAY_MASK));
        m.ff_arena = 8;   /* legacy KESTREL YARD */
        menu_ff_arena_fit(&m);
        assert(offered >> m.ff_arena & 1u);
    }
    { /* #159: menu_video_row_ends / menu_row_ends agree with the LEFT / RIGHT handler on every VIDEO and DEBUG row: an end is where that key changes nothing,
       * a wrapping or flipping row has no end. Driven from each end and one step in. */
        const int dev_was = menu_dev_image;
        menu_dev_image = 1;
        menu_debug_clusters = 5; menu_debug_pick = 2;
        int checked = 0;
        for (int tab = 0; tab < VIDEO_TABS_ALL; tab++)
            for (int r = 0; r < video_tab_row_count[tab]; r++) {
                const int id = video_tab_rows[tab][r];
                if (id == VROW_QUALITY || id == VROW_RESOLUTION || id == VROW_DEFAULTS || id == VROW_TOOL_NEXT || id == VROW_TOOL_GIVE_SHIELD || id == VROW_TOOL_GIVE_CAMO) continue;   /* XTREME asks first and RIGHT at 640 starts the 768 test (no value change yet): below; A-only actions */
                menu_t e; menu_init(&e);
                e.page = tab < VIDEO_TABS ? PAGE_VIDEO : PAGE_DEBUG; e.video_tab = tab; e.video_row = r;
                for (int side = 0; side < 2; side++) {
                    const unsigned key = side ? INPUT_RIGHT : INPUT_LEFT, end = side ? MENU_END_LAST : MENU_END_FIRST;
                    int stuck = 0;
                    for (int k = 0; k < 120 && !stuck; k++) {   /* walk to that end (a wrapping row never gets stuck) */
                        menu_t before = e;
                        const int pick = menu_debug_pick, scene = menu_theatre_pick, cs = menu_carve_start, ce = menu_carve_end, ec = menu_enemy_cap, ef = menu_enemy_fade, ah = menu_ai_move_hz;   /* #293: the CARVE rows keep theirs outside menu_t too; #265 the two enemy rows */
                        const unsigned was = menu_video_row_ends(&e, id);   /* before the press (TELEPORT and THEATRE keep their pick outside menu_t) */
                        tap(&e, key);
                        stuck = !memcmp(&before.video, &e.video, sizeof(e.video)) && before.debug_info == e.debug_info && before.weapon_shake == e.weapon_shake && pick == menu_debug_pick && scene == menu_theatre_pick && cs == menu_carve_start && ce == menu_carve_end && ec == menu_enemy_cap && ef == menu_enemy_fade && ah == menu_ai_move_hz;
                        if (!stuck) assert(!(was & end));   /* it moved: it was not at that end */
                    }
                    assert(!stuck || (menu_video_row_ends(&e, id) & end));   /* stuck: the end is shown */
                }
                checked++;
            }
        assert(checked > 30);
        menu_t e; menu_init(&e);
        video_apply_preset(&e.video, VIDEO_PRESET_PERFORMANCE); assert(menu_video_row_ends(&e, VROW_QUALITY) == MENU_END_FIRST);
        video_apply_preset(&e.video, VIDEO_PRESET_FIDELITY); assert(menu_video_row_ends(&e, VROW_QUALITY) == MENU_END_LAST);   /* three presets: FIDELITY is the last */
        e.video.particles = (e.video.particles + 1) % VIDEO_PARTICLE_COUNT;
        assert(video_preset_match(&e.video, 0) == VIDEO_PRESET_CUSTOM && menu_video_row_ends(&e, VROW_QUALITY) == 0);   /* CUSTOM: either way gives Balanced */
        e.video.res_index = 0; assert(menu_video_row_ends(&e, VROW_RESOLUTION) == MENU_END_FIRST);
        e.video.res_index = VIDEO_RES_COUNT - 1; assert(menu_video_row_ends(&e, VROW_RESOLUTION) == MENU_END_LAST);
        menu_init(&e);
        e.page = PAGE_CONTROLS; e.controls_row = CROW_LOOK_SPEED; e.controls.look_sens = 1;
        assert(menu_row_ends(&e, PAGE_CONTROLS, CROW_LOOK_SPEED) == MENU_END_FIRST);
        e.controls.look_sens = 10; assert(menu_row_ends(&e, PAGE_CONTROLS, CROW_LOOK_SPEED) == MENU_END_LAST);
        e.rumble_strength = 0; assert(menu_row_ends(&e, PAGE_CONTROLS, CROW_RUMBLE) == MENU_END_FIRST);
        e.rumble_strength = RUMBLE_STRENGTH_STEPS - 1; assert(menu_row_ends(&e, PAGE_CONTROLS, CROW_RUMBLE) == MENU_END_LAST);
        assert(menu_row_ends(&e, PAGE_CONTROLS, CROW_SCHEME) == 0);   /* wraps */
        e.music_enabled = 0; assert(menu_row_ends(&e, PAGE_AUDIO, AROW_VOLUME) == MENU_END_FIRST);
        e.music_enabled = 1; e.music_volume = 10; assert(menu_row_ends(&e, PAGE_AUDIO, AROW_VOLUME) == MENU_END_LAST);
        e.difficulty = 0; assert(menu_row_ends(&e, PAGE_CAMPAIGN, 0) == MENU_END_FIRST);
        e.difficulty = 3; assert(menu_row_ends(&e, PAGE_CAMPAIGN, 0) == MENU_END_LAST);
        e.difficulty = 1; assert(menu_row_ends(&e, PAGE_CAMPAIGN, 0) == 0);
        menu_dev_image = dev_was;
        menu_debug_clusters = 0; menu_debug_pick = 0;
    }
    puts("Menu navigation, repeat, volume bounds, toggles and reset: PASS");
}
