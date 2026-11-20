/* Layout bounds of the list + card pages with the real fonts: tests/menu_draw_test <fonts.pak>
 * Every page, with the longest strings the menus can show (all ten level titles, every control scheme, long help), is drawn into a recording
 * sink. Nothing may leave the 640x480 surface or the action safe area, list text stays in the list column, card text in the card, and nothing
 * but the help strip's own text lands between the card and the strip. */
#include <stdio.h>
#include <string.h>
#include "font.h"
#include "map.h"
#include "menu.h"
#include "menu_draw.h"
#include "outpost_chat.h"
#include "outpost_docs.h"

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "menu_draw check failed at line %d (page %d, row %d, text \"%s\"): %s\n", __LINE__, g_page, g_row, g_text, #condition); \
        return 2; \
    } \
} while (0)

static int g_page, g_row, g_fail, g_card;   /* g_card: the page has a list column and a card */
static char g_text[96] = "";
static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };

static int rect_count, text_count, hub_rows, slab_seen;
/* OUTPOST Friend ID: what a page drew of the imported-friend icon (11 rects: a 16 x 16 border, the plate, 9 shape rects) and of the FRIEND ID words */
static int icons_list, icons_card, icon_open, icon_bad, icon_x, icon_y, shifted_texts, friend_words, code_seen, recognised;
static char shifted_text[40][12], want_code[OPSH_TEXT_LEN];
static const char *const hub_order[OP_ROWS] = { "STORY", "ROSTER", "BASE", "FIREFIGHT", "CODEX", "PROFILE", "FIELD OPS (VMU)" };
static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) {
    (void)u;
    rect_count++;
    if (x == MD_LIST_X - 14 && w == 3 && argb == MW_TICK) { slab_seen = 1; if (y + h > 440) g_fail = 1; }   /* the selected row's tick (FEET FIRST pass 1, was the slab): in view, above the footer */
    if (w == 304 && h == 18 && y + h <= 440) slab_seen = 1;   /* UI-11: the panel's selected row is a full-width bar (PANEL_PAGE_W x PANEL_BAR_H), no tick */
    if (argb == 0xff60c8ffu && w == 16 && h == 16 && !icon_open) { icon_open = 10; icon_x = x; icon_y = y; if (x < MD_CARD_X - 10 && y > 140) icons_list++; else icons_card++;   /* UI-11: the panel's header-right icon (y < 140) is the card's */ }   /* the icon's border opens its 10 rects */
    else if (icon_open > 0) { icon_open--; if (x < icon_x || y < icon_y || x + w > icon_x + 16 || y + h > icon_y + 16) icon_bad = 1; }
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > 640 || y + h > 480) { snprintf(g_text, sizeof(g_text), "rect %d,%d %dx%d", x, y, w, h); g_fail = 1; }
}
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void rec_text(void *u, mw_font_t f, int x, int baseline, const char *s, uint32_t argb, int pct) {
    (void)u; (void)argb;
    text_count++;
    if (strstr(s, "FRIEND") || strstr(s, "CODE")) friend_words++;
    if (want_code[0] && !strcmp(s, want_code)) code_seen++;
    if (!strcmp(s, "CODE NOT RECOGNISED")) recognised++;
    if ((x == MD_LIST_X + 4 + 20 || x == 16 + 20) && baseline > 120 && baseline < 440 && shifted_texts < 40) snprintf(shifted_text[shifted_texts++], sizeof(shifted_text[0]), "%.11s", s);   /* a list label moved right by the icon */
    if (g_page == PAGE_OUTPOST && x < MD_CARD_X - 10 && baseline > 120 && baseline < 440 && hub_rows < OP_ROWS && !strcmp(s, hub_order[hub_rows])) hub_rows++;
    if (g_fail) return;   /* keep the first offender in g_text */
    const int w = rec_width(NULL, f, s, pct);
    snprintf(g_text, sizeof(g_text), "%.90s", s);
    if (x < 0 || x + w > 608 || baseline < 8 || baseline > 466) { g_fail = 1; return; }   /* the right safe edge: 608 (a 5 % margin) */
    if (baseline > 440 && baseline < 444) { g_fail = 1; return; }                          /* between the list and the footer: nothing */
    const int level = g_page == PAGE_CAMPAIGN || g_page == PAGE_CAMPAIGN_START, card_x = level ? MD_LEVEL_CARD_X : MD_CARD_X, list_r = MD_LIST_X + (level ? MD_LEVEL_LIST_W : MD_LIST_W);   /* LEVEL SELECT: the wide list */
    if (g_card && baseline < 428 && baseline > 120 && x < card_x - 10 && x + w > list_r + 4 && !(f == MW_FONT_SMALL && baseline > 400)) {
        g_fail = 1; return;                                                                  /* list text must stop before the card */
    }
    if (g_card && baseline < 428 && baseline > 120 && x >= card_x - 10 && x + w > MD_CARD_R + 4) g_fail = 1;   /* card text must stop at the card's edge (chevrons aside) */
}
static const mw_sink_t sink = { NULL, rec_rect, rec_text, rec_width, NULL, NULL, NULL, NULL };

static const char *section_name(unsigned s) { return s == 0 ? "BEGINNING" : "THE LONGEST SECTION NAME"; }

static int draw(const menu_t *m, int controller) {
    menu_draw_info_t info = { controller, 0, 0, 1, 1, 0, 1234, "0.3.7  b430  25f0f40-dirty", "SAVED TO VMU A1", section_name, 0 };
    g_card = m->page != PAGE_TITLE && m->page != PAGE_HELP && m->page != PAGE_GUIDE;
    g_fail = 0; g_text[0] = 0; rect_count = text_count = hub_rows = slab_seen = 0;
    icons_list = icons_card = icon_open = icon_bad = shifted_texts = friend_words = code_seen = recognised = 0;
    if (!menu_draw_page(&sink, m, &info)) return -1;
    if (g_fail) return 1;
    if (m->page == PAGE_OUTPOST && hub_rows != OP_ROWS) return 3;
    if ((m->page == PAGE_OP_CONTRACTS || m->page == PAGE_OP_STORY) && !slab_seen) return 4;   /* the longest lists, windowed at pitch 40 */
    if ((m->page != PAGE_TITLE && rect_count < 1) || text_count < 2) return 2;
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: menu_draw_test fonts.pak\n"); return 2; }
    if (font_load(argv[1]) != 0) { fprintf(stderr, "fonts.pak not loaded\n"); return 1; }
    /* Case-sensitive IDs require 64 visibly distinct symbols, including I/l/1
     * and O/0. Exercise the actual fonts and renderer, not just alphabet strings. */
    static uint16_t glyphs[64][32 * 32];
    for (int id = FONT_INTERSTATE; id <= FONT_SMALL; id++) {
        memset(glyphs, 0, sizeof(glyphs));
        for (int i = 0; i < 64; i++) {
            const char symbol[2] = { opsh_alphabet[i], 0 };
            font_draw((font_id_t)id, FONT_RGB565, glyphs[i], 32, 32, 32, 4, 4, 0xffff, symbol);
            int ink = 0;
            for (int pixel = 0; pixel < 32 * 32; pixel++) ink |= glyphs[i][pixel];
            CHECK(ink);
            for (int j = 0; j < i; j++) CHECK(memcmp(glyphs[i], glyphs[j], sizeof(glyphs[i])) != 0);
        }
    }
    static menu_t m;
    static ost_img_t story;   /* the real briefing texts, when the staged file is there (argv[2] or assets_build/disc/b30): the longest line must fit the card too */
    {
        const char *path = argc > 2 ? argv[2] : "assets_build/disc/b30/outpost_story.bin";
        FILE *f = fopen(path, "rb");
        static uint8_t buf[1 << 17];
        const size_t n = f ? fread(buf, 1, sizeof(buf), f) : 0;
        if (f) fclose(f);
        if (!n || !ost_open(&story, buf, n)) memset(&story, 0, sizeof(story));
    }

    /* every page, every row of the page */
    static const struct { menu_page_t page; int rows; } pages[] = {
        { PAGE_TITLE, 1 }, { PAGE_MAIN, MAIN_ROWS }, { PAGE_SETTINGS, SETTINGS_ROWS }, { PAGE_CONTROLS, CONTROLS_ROWS }, { PAGE_AUDIO, AUDIO_ROWS }, { PAGE_CONSOLE, CONSOLE_ROWS }, { PAGE_VMU, VMU_ROWS },
        { PAGE_PAUSE, PAUSE_ROWS }, { PAGE_CAMPAIGN, 6 }, { PAGE_VIDEO_CONFIRM, 1 }, { PAGE_HELP, 1 }, { PAGE_GUIDE, 1 }, { PAGE_THEME_ASK, 2 }, { PAGE_SCHEME_ASK, CONTROLS_SCHEMES }, { PAGE_SCHEME_WARN, 2 }, { PAGE_FIREFIGHT, MENU_FF_ROWS }, { PAGE_DISCOG, DISCOG_TRACKS }, { PAGE_FF_CODEX, FFB_BOTS }, { PAGE_FF_SCORES, 10 }, { PAGE_OUTPOST, OP_ROWS }, { PAGE_OP_STORY, 2 }, { PAGE_OP_CONTRACTS, OPC_CONTRACTS }, { PAGE_OP_BRIEFING, BRIEF_ROWS }, { PAGE_OP_PROFILE, PROFILE_ROWS }, { PAGE_OP_INTERESTS, OPS_INTEREST_BITS }, { PAGE_OP_ROSTER, OPS_ROSTER }, { PAGE_OP_ARMOUR_UP, 3 }, { PAGE_OP_BASE, BASE_ROWS }, { PAGE_OP_CODEX, OD_DOCS }, { PAGE_OP_TALK, 4 }, { PAGE_OP_REWARD, 1 }, { PAGE_OP_FIELDOPS, 1 },
    };
    for (unsigned p = 0; p < sizeof(pages) / sizeof(pages[0]); p++)
        for (int row = 0; row < pages[p].rows; row++)
            for (int variant = 0; variant < 4; variant++) {
                menu_init(&m);
                m.page = pages[p].page;
                g_page = (int)m.page; g_row = row;
                m.main_row = m.settings_row = m.controls_row = m.audio_row = m.console_row = m.pause_row = m.campaign_row = m.vmu_row = row;
                m.debug_info = row & 3;
                m.ff_score_row = row; m.ff_saved = variant & 1;
                m.ff_table.count = (uint8_t)(variant == 0 ? 0 : variant == 1 ? 1 : 10);
                for (int q = 0; q < 10; q++) { m.ff_table.e[q].score = 999999u - (unsigned)q; m.ff_table.e[q].wave = 255; m.ff_table.e[q].won = 1; m.ff_table.e[q].endless = 1; m.ff_table.e[q].side = (uint8_t)((q & 1) | (q & 2) << 3); m.ff_table.e[q].seconds = 65535; m.ff_table.e[q].kills = 65535; m.ff_table.e[q].shots[q % 8] = 9; }
                m.ff_row = row % MENU_FF_ROWS; m.ff_table.flags = (uint8_t)(variant >> 1 & 1); m.ff_arena = variant & 1; m.ff_side = variant & 1; m.ff_sides = (unsigned)(variant & 3);   /* FIREFIGHT's page: both rows, both sides, the discs that host one, both or none */
                m.ff_arenas[0] = 0x33u; m.ff_arenas[1] = 0x0Fu;   /* the ARENA card with four chips: c40's ICEFALL, WHITEOUT; b30's BEACHHEAD, HIGH GROUND (the longest name) */
                if (variant & 2) m.ff_arena = (variant & 1) ? 3 : 5;
                for (int q = 0; q < 10; q++) m.ff_table.e[q].side = (uint8_t)((m.ff_table.e[q].side & 15u) | (unsigned)(q % MENU_FF_ARENAS) << 4);   /* every arena's name in a HIGH SCORES note */
                for (int q = 0; q < 10; q++) ffr_entry_set_difficulty(&m.ff_table.e[q], (unsigned)(q % FF_STEPS), (unsigned)((q + variant) % FF_DIFFS), q & 1 ? 127u : 0u);   /* DIFFICULTY: every word, the widest contract number */
                m.ff_table.flags = (uint8_t)ffd_flags_with_level(m.ff_table.flags, (unsigned)((row + variant) % FF_DIFFS));   /* the DIFFICULTY card at every level */
                m.story_row = row * 5 % OD_DOCS; m.cdx_tab = variant & 1; m.op.global_hi = variant & 1 ? 0xFFFFFFFFu : 0u; m.op.flags = (uint8_t)(m.op.flags | (variant & 2 ? OPS_F_INTRO_SEEN : 0));
                m.cdx_row = row; m.cdx_scroll = variant * 5;
                m.con_row = row % OPC_CONTRACTS; m.brief_n = 1 + (row * 7 + variant) % OPC_CONTRACTS; m.brief_row = row & 1; m.con_present = variant & 1 ? 0x3FFFu : OPC_ALL;   /* STORY: every contract's card and briefing, on either disc */
                m.story = story.d ? &story : NULL;
                m.op.chain = variant == 3 ? OPC_ALL : variant == 2 ? 0x3FFFu : variant == 1 ? 0x15u : 0u;
                for (int q = 0; q < OPC_CONTRACTS; q++) { m.op.chain_best[q] = variant == 0 ? 0u : 99999999u - (uint32_t)q; m.op.chain_step[q] = (uint8_t)((q + variant) % FF_STEPS); }
                ops_set_mission_difficulty(&m.op, (unsigned)((row + variant) % FF_DIFFS));
                m.talk_id = row; m.talk_stage = variant & 1; m.talk_sel = row; m.talk_choice_kind = 1 + variant % 3;
                m.talk_topic_n = 20; m.talk_choice_n = 16;
                for (int q = 0; q < 24; q++) { m.talk_topics[q] = (uint8_t)(OCT_T_GREETING + q % 28); m.talk_choice[q] = (uint8_t)(q % 8); }
                m.talk_log_n = MENU_TALK_LOG;
                for (int q = 0; q < MENU_TALK_LOG; q++) { m.talk_who[q] = (uint8_t)(q % 3); snprintf(m.talk_log[q], sizeof(m.talk_log[q]), "%s", q & 1 ? "I was a hull rigger before the war and I still check every weld twice." : "How are you holding up out here?"); }
                m.base_row = row; m.base_msg = variant % 6; m.op.supply = (uint32_t)(variant * 33333); m.op.contracts = variant >= 1 ? 0xFFFFFFu : 0u;
                for (int q = 0; q < OPS_FACILITIES; q++) m.op.base[q] = (uint8_t)((q + variant) % 4);
                m.op.armoury_pick = (uint8_t)(variant % 4);
                m.rost_row = row; m.au_old = row % 2; m.au_new = row % 2 + 1; m.op.earned = (uint32_t)(row * 400);
                for (int q = 0; q < OPS_ROSTER; q++) { m.op.bot[q].state = (uint8_t)((q + variant) % 3); m.op.bot[q].affinity = (uint8_t)(q * 5); }
                m.op_row = row; m.story_menu_row = row & 1; m.profile_row = row; m.int_row = row; m.profile_edit = variant & 1; m.profile_pos = variant % OPS_TAG_LEN;   /* OUTPOST: the hub, your Spartan (the tag being edited), the interests */
                strcpy(m.op.tag, variant == 3 ? "WWWW" : "A0Z9"); m.op.colour = (uint8_t)(variant * 85); m.op.gender = (uint8_t)(variant & 1); m.op.flags = (uint8_t)(variant & 1 ? OPS_F_ROMANCE : 0);
                m.op.interests = (uint16_t)(variant == 0 ? 0 : variant == 1 ? 0x8001 : 0xE000); m.op.contracts = variant == 3 ? 0xFFFFFFu : 0;
                for (int q = 0; q < OPS_BACKSTORY; q++) m.op.backstory[q] = (uint8_t)((q + variant + row) % OPS_BACKSTORY_CHOICES);
                m.ff_codex_row = row; m.ff_codex_scroll = variant * 7;   /* the CODEX: every bot, scrolled to the top and down the profile */
                m.dg_view = variant % 3; m.dg_row = row; m.dg_album = row & 1; m.dg_button = row % DG_BUTTONS;   /* DISCOGRAPHY: the list, an album, the player on every track */
                memset(m.dg_present, 1, sizeof(m.dg_present));
                for (int q = 0; q < DISCOG_TRACKS; q++) m.dg_length_ms[q] = 59000u + 61000u * (unsigned)q;
                m.dg_player.active = 1; m.dg_player.flat = row % DISCOG_TRACKS; m.dg_player.paused = variant & 1; m.dg_player.loop = variant % 3;
                m.dg_player.pos_ms = 3599000u; m.dg_player.len_ms = 3599000u;
                m.music_volume = 10;
                m.controls.scheme = variant;
                m.campaign_active = variant & 1;
                m.save_present = variant >> 1;
                m.save_map = 4; m.save_won = variant & 1; m.save_difficulty = 3;
                m.difficulty = 3;
                m.video_confirm_choice = row & 1;
                snprintf(m.objective, sizeof(m.objective), "Return to the bridge, find Captain Keyes, then meet the marines at the hangar now.");
                snprintf(m.help, sizeof(m.help), "RESTORE THE POWER\nFind the three power cells and carry them to the lift, then ride it to the top of the shaft and wait for the doors.\n\nPress X to use a device.\nHold the left trigger to zoom the rifle.\nThe motion tracker shows moving things near you.\nShields recharge when you are not hit.\nHealth packs heal the Chief.\nGrenades: L throws, B switches.\nMelee with the right trigger up close.\nA checkpoint saves your place.\nFind cover and breathe.\nOne more line.\nAnd one more.");
                m.help_scroll = row;
                for (int level = 0; level < MAP_COUNT; level++) {
                    m.level = level;
                    m.start_section = 0;
                    int r = draw(&m, 1);
                    CHECK(r == 0);
                    if (level == 0 && variant == 0) CHECK(draw(&m, 0) == 0);   /* no pad: the strip says so */
                }
            }
    for (int row = 0; row < SETTINGS_ROWS + 1; row++) {   /* SETTINGS with the extra row offered (test only): the full list draws */
        menu_init(&m);
        m.page = PAGE_SETTINGS; m.unlocks |= (int)MENU_UNLOCK_H2_CHIEF; m.unlocks |= (row & 1) ? (int)MENU_FLAG_ALT_CHIEF : 0; m.settings_row = row;
        g_page = (int)m.page; g_row = row;
        CHECK(menu_settings_rows(&m) == SETTINGS_ROWS + 1);
        CHECK(draw(&m, 1) == 0);
    }
    /* VIDEO: every row of every tab at every preset (the value words and notes change with the preset) */
    for (int preset = 0; preset <= VIDEO_PRESETS; preset++)
        for (int tab = 0; tab < VIDEO_TABS; tab++)
            for (int row = 0; row < video_tab_row_count[tab]; row++) {
                menu_init(&m);
                m.page = PAGE_VIDEO;
                if (preset < VIDEO_PRESETS) video_apply_preset(&m.video, preset);
                else { video_apply_preset(&m.video, 3); m.video.object_shadows = VIDEO_SHADOW_COUNT - 1; m.video.reflection_environment = 4; m.video.reflection_armour = 3; }
                m.video_tab = tab; m.video_row = row;
                g_page = PAGE_VIDEO; g_row = tab * 10 + row;
                CHECK(draw(&m, 1) == 0);
            }
    /* REMAP: every action, both slots, capture on and off, every scheme */
    for (int scheme = 0; scheme < CONTROLS_SCHEMES; scheme++)
        for (int row = 0; row < REMAP_ROWS; row++)
            for (int flag = 0; flag < 4; flag++) {
                menu_init(&m);
                m.page = PAGE_REMAP;
                m.controls.scheme = scheme; m.remap_row = row; m.remap_slot = flag & 1; m.remap_capture = flag >> 1;
                g_page = PAGE_REMAP; g_row = row;
                CHECK(draw(&m, 1) == 0);
            }

    /* OUTPOST Friend ID (a Halo: DCE DEPARTURE, docs/archive/outpost/OUTPOST_SHARE_CODE.md): PROFILE with and without the FRIEND ID row */
    static const char *const tags[] = { "A0Z9", "WWWW", "ANAL", "A--9", "Q", "R-Z" };
    for (int made = 0; made < 2; made++)
        for (unsigned t = 0; t < sizeof(tags) / sizeof(tags[0]); t++)
            for (int row = 0; row < PROFILE_ROWS; row++)
                for (int edit = 0; edit < 2; edit++) {
                    menu_init(&m);
                    m.page = PAGE_OP_PROFILE; m.profile_row = row; m.profile_edit = edit; m.profile_pos = row % OPS_TAG_LEN;
                    memset(m.op.tag, 0, sizeof(m.op.tag)); strcpy(m.op.tag, tags[t]);
                    m.op.flags = (uint8_t)(made ? OPS_F_CREATED : 0); m.op.char_id = made ? 0xABCDu : 0; m.op.colour = (uint8_t)(t * 40); m.op.gender = (uint8_t)(t & 1);
                    m.op.interests = (uint16_t)(t == 0 ? 0 : t == 1 ? 0x4100 : 0xE000);
                    m.op.chain = t == 3 ? OPC_ALL : 0;
                    want_code[0] = 0;
                    const int ok = made && opsh_encode_ops(&m.op, want_code) == OPSH_OK;
                    if (!ok) want_code[0] = 0;
                    g_page = PAGE_OP_PROFILE; g_row = row;
                    CHECK(draw(&m, 1) == 0);
                    CHECK(!icon_bad && icons_list == 0 && icons_card == 0);
                    if (!made) CHECK(friend_words == 0);   /* creating: no FRIEND ID, no word of it, even with the hidden row selected */
                    else if (row == PROFILE_FRIEND) { CHECK(friend_words >= 1);   /* UI-11: the panel has no card: the label and the code on the row (the note says "code" in lower case) */ if (ok) CHECK(code_seen >= 1); }   /* its card (a long value leaves the selected row); the code is the profile's own */
                    else if (ok && row != PROFILE_FRIEND) CHECK(code_seen <= 1);                                      /* the list row shows it, a card of another row does not */
                }
    want_code[0] = 0;
    /* ROSTER with 0 and 8 imported friends: the icon is drawn before each imported name and nowhere else */
    for (int friends = 0; friends <= OPS_IMPORTS; friends += OPS_IMPORTS) {
        menu_init(&m);
        m.page = PAGE_OP_ROSTER;
        for (int q = 0; q < OPS_ROSTER; q++) { m.op.bot[q].state = (uint8_t)(q % 3); m.op.bot[q].affinity = (uint8_t)(q * 5); }
        for (int q = 0; q < friends; q++) {
            ops_share_t s; unsigned slot;
            memset(&s, 0, sizeof(s)); memcpy(s.tag, q < 4 ? "XK7Q" : "WWWW", 4); s.gender = (uint8_t)(q & 1); s.swatch = (uint8_t)q; s.tier = (uint8_t)(q % 3); s.interests = (uint16_t)(0x4100u << (q % 2));
            CHECK(opsh_import(&m.op, &s, &slot) == OPSH_OK);
        }
        CHECK(menu_op_roster_rows(&m) == (unsigned)(OPS_ROSTER + friends + 1));
        for (int row = 0; row < (int)menu_op_roster_rows(&m); row++) {
            m.rost_row = row;
            g_page = PAGE_OP_ROSTER; g_row = row;
            CHECK(draw(&m, 1) == 0);
            const int is_friend = menu_op_roster_import(&m, row) >= 0;
            CHECK(!icon_bad && icons_list == shifted_texts && icons_list <= friends);   /* one icon for every label moved right, none for a named bot, a companion, CHIEF (SIM) or IMPORT */
            CHECK(icons_card == (is_friend ? 1 : 0));
            if (friends == OPS_IMPORTS && is_friend) {   /* the selected friend is always on screen: its label sits right of its icon */
                char name[8]; int found = 0;
                ops_import_name(&m.op.import[menu_op_roster_import(&m, row)], name);
                for (int k = 0; k < shifted_texts; k++) if (!strcmp(shifted_text[k], name)) found = 1;
                CHECK(found);
            }
            for (int k = 0; k < shifted_texts; k++) { int known = 0; for (int i = 0; i < OPS_IMPORTS; i++) { char name[8]; ops_import_name(&m.op.import[i], name); if ((m.op.import[i].flags & 1u) && !strcmp(shifted_text[k], name)) known = 1; } CHECK(known); }
        }
    }
    /* IMPORT: the grid with every cursor, every typed length and every refusal; the card; the full squad; the last question */
    for (int err = 0; err <= OPSH_E_DUPLICATE; err++)
        for (int n = 0; n <= OPSH_SYMBOLS; n += 4)
            for (int cell = 0; cell < IMP_CELLS; cell++) {
                menu_init(&m);
                m.page = PAGE_OP_IMPORT; m.imp_stage = IMP_GRID; m.imp_err = err; m.imp_n = n; m.imp_cell = cell; m.imp_slot = 0;
                for (int q = 0; q < n; q++) m.imp_code[q] = opsh_alphabet[(q * 7 + cell) % 64];
                memcpy(m.op.import[0].tag, "XK7Q", 4); m.op.import[0].flags = 1; m.op.import[0].counter = 36;
                g_page = PAGE_OP_IMPORT; g_row = cell;
                CHECK(draw(&m, 1) == 0 && icons_list == 0 && icons_card == 0 && !icon_bad);
                CHECK(recognised == (err == OPSH_E_BAD || err == OPSH_E_BANNED ? 1 : 0));   /* a banned or reserved TAG reads as an unknown code: one text for both */
            }
    for (int tier = 0; tier < 3; tier++)
        for (int pick = 0; pick < 4; pick++) {
            menu_init(&m);
            m.page = PAGE_OP_IMPORT; m.imp_stage = IMP_CONFIRM; m.imp_n = OPSH_SYMBOLS;
            memcpy(m.imp_code, "Aa0+/zZ9", OPSH_SYMBOLS + 1);
            memcpy(m.imp_decoded.tag, tier == 0 ? "WWWW" : "W-W", 4); m.imp_decoded.gender = (uint8_t)(pick & 1); m.imp_decoded.tier = (uint8_t)tier;
            m.imp_decoded.interests = (uint16_t)(pick == 0 ? 0 : pick == 1 ? OPX_I(OPX_I_MECHANICS) | OPX_I(OPX_I_BOARD_GAMES) | OPX_I(OPX_I_OLD_WAR_STORIES) : pick == 2 ? OPX_I(OPX_I_SEA) : OPX_I(OPX_I_VEHICLES) | OPX_I(OPX_I_QUIET));
            memcpy(m.op.import[0].tag, "WWWW", 4); m.op.import[0].flags = 1; m.op.import[0].counter = 36;
            g_page = PAGE_OP_IMPORT; g_row = tier * 4 + pick;
            CHECK(draw(&m, 1) == 0 && icons_card == 1 && icons_list == 0 && !icon_bad);
        }
    for (int stage = IMP_FULL; stage <= IMP_SENDHOME; stage++)
        for (int pending = 0; pending < 2; pending++)
            for (int row = 0; row < OPS_IMPORTS; row++) {
                menu_init(&m);
                m.page = PAGE_OP_IMPORT; m.imp_stage = stage; m.imp_pending = pending || stage == IMP_FULL; m.imp_row = row; m.imp_slot = row;
                memcpy(m.imp_decoded.tag, "WWWW", 4); m.imp_decoded.interests = 0x4100;
                for (int q = 0; q < OPS_IMPORTS; q++) { memcpy(m.op.import[q].tag, "WWWW", 4); m.op.import[q].flags = 1; m.op.import[q].counter = (uint8_t)(q ? 36 - q : 0); m.op.import[q].interests = (uint16_t)(1u << q); }
                g_page = PAGE_OP_IMPORT; g_row = row;
                CHECK(draw(&m, 1) == 0 && !icon_bad && icons_list == shifted_texts && icons_list == OPS_IMPORTS);
            }

    puts("menu_draw_test: ok");
    return 0;
}
