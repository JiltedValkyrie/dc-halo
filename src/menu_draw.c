#include "menu_draw.h"
#include "lang.h"
#include "profile.h"   /* #23 ACHIEVEMENTS / #33 SKULLS pages and the SAVING corner */
#include "dce_mem.h"
/* The words (Gouache, final copy 2026-11-06; Scholar's names, Parity fact checked): one copy for the list, the toast and the tests. Rows in profile_save.h order (the bit number). Points: mission 10, egg 10,
 * skull 10, difficulty 10 / 20 / 40 / 60 (Easy .. Legendary), Finish the Fight 20, Headhunter 30, It's Thinking 100, Two Heads are Better than One 10. */
typedef struct { const char *name, *note; uint8_t points; } prf_text_t;
static const prf_text_t prf_text[PRF_ACH_COUNT] = {
    { "Megg", "Find the Megg.", 10 }, { "Madrigal D\xe9" "but", "Hear the song.", 10 }, { "No Smoking", "Find the pipe.", 10 }, { "Dry Throat", "Meet the thirsty Grunt.", 10 }, { "T-Rex", "Find the T-Rex.", 10 },
    { "Pillar of Autumn", "Escape the Pillar of Autumn.", 10 }, { "Halo", "Set foot on the ring.", 10 }, { "Truth and Reconciliation", "Rescue Captain Keyes.", 10 },
    { "The Silent Cartographer", "Find the map room.", 10 }, { "Assault on the Control Room", "Reach the control room.", 10 }, { "343 Guilty Spark", "Meet the Monitor.", 10 },
    { "The Library", "Take the Index.", 10 }, { "Two Betrayals", "Destroy the pulse generators.", 10 }, { "Keyes", "Find the Captain.", 10 }, { "The Maw", "Destroy the Pillar of Autumn.", 10 },
    { "Finish the Fight", "Finish the campaign on any difficulty.", 20 }, { "Fresh Out of Cryo", "Finish the campaign on Easy.", 10 }, { "Birth of a Spartan", "Finish the campaign on Normal.", 20 },
    { "Believe in a Hero", "Finish the campaign on Heroic.", 40 }, { "Living Legend", "Finish the campaign on Legendary.", 60 },
    { "Bandanna", "Find the Bandanna skull.", 10 }, { "Grunt Birthday Party", "Find the Grunt Birthday Party skull.", 10 }, { "Spoils", "Find the Spoils skull.", 10 }, { "Mythic", "Find the Mythic skull.", 10 },
    { "Boom", "Find the Boom skull.", 10 }, { "Famine", "Find the Famine skull.", 10 }, { "Pi\xf1" "ata", "Find the Pi\xf1" "ata skull.", 10 },
    { "Headhunter", "Find every skull.", 30 }, { "Time Paradox", "Find the corrupt file in the ONI Database.", 20 }, { "It's Thinking", "Unlock every other campaign achievement.", 100 },
    { "Two Heads are Better than One", "Pick up a skull while holding one.", 10 },   /* #473: the name is Gouache's (2026-11-23); the note and the 10 points are Senior's proposal until Gouache words them */
};
/* #51 the OUTPOST and MULTIPLAYER rows (Gouache's final copy 2026-11-07), by ach2 row: OP01..OP11 (370 points), MP01..MP11 (190 points) */
static const prf_text_t prf_text2[PRF_ACH2_COUNT] = {
    { "Suit Up", "Earn your first armour.", 20 }, { "Second Skin", "Earn your second armour.", 30 }, { "The Long Watch", "Clear every contract.", 60 },
    { "Hold the Door", "Win a firefight on Legendary.", 20 }, { "The Weld Holds", "Win every firefight on Legendary.", 60 }, { "A Room with a Door", "Open your first base.", 10 },
    { "Load Bearing", "Fully upgrade a base.", 30 }, { "Forward Outpost", "Fully upgrade every base.", 60 }, { "Millionaire", "Earn a million supply.", 40 },
    { "Got to Know You", "Reach full trust with a teammate.", 20 }, { "Crush Crush", "Grow close to a teammate with romance on.", 20 },
    { "Lock and Load", "Win a match.", 10 }, { "Slayer", "Win a Slayer match.", 10 }, { "Capture the Flag", "Win a Capture the Flag match.", 10 },
    { "King of the Hill", "Win a King of the Hill match.", 10 }, { "Oddball", "Win an Oddball match.", 10 }, { "Race", "Win a Race.", 10 },
    { "Killtacular", "Kill four enemies in quick succession.", 20 }, { "Running Riot", "Kill ten enemies without dying.", 20 },
    { "Full House", "Win a match of every game type.", 30 }, { "Grand Tour", "Win a match on every map.", 40 },
    { "How Did We Get Here?", "Play a match on a Halo 2 map.", 20 },
};
const char *profile_ach2_name(unsigned row) { return row < PRF_ACH2_COUNT ? prf_text2[row].name : ""; }
const char *profile_ach2_note(unsigned row) { return row < PRF_ACH2_COUNT ? prf_text2[row].note : ""; }
unsigned profile_ach2_points(unsigned row) { return row < PRF_ACH2_COUNT ? prf_text2[row].points : 0u; }
const char *profile_ach_name(unsigned bit) { return bit < PRF_ACH_COUNT ? prf_text[bit].name : ""; }
const char *profile_ach_note(unsigned bit) { return bit < PRF_ACH_COUNT ? prf_text[bit].note : ""; }
unsigned profile_ach_points(unsigned bit) { return bit < PRF_ACH_COUNT ? prf_text[bit].points : 0u; }
/* the skulls: the name (the achievement row's) */
const char *profile_skull_name(unsigned skull) { return skull < PRF_SKULLS ? prf_text[PRF_A_SKULL0 + skull].name : ""; }

#include "menu_xp_lobby.h"
#include "theatre.h"
#include "serial_tier.h"   /* SERIAL LOG: the image's default */
#include "serial_out.h"   /* F-SERIAL-OFF: OFF / ERRORS / FULL / FLOOD */
#include "bbalog.h"   /* DEBUG NET LOG (a PARITYTEST image only) */
#include "pvr_fx.h"   /* #303: the SH4DER rows' level names, PVR_FX_LIVE (plain header) */
#if PVR_FX_LIVE   /* LANG DEV BEGIN */
#define PVR_FX_TAB_NAMES "SH4DER", "LENS", "NORMAL",
#else
#define PVR_FX_TAB_NAMES
#endif   /* LANG DEV END */
#if SERIAL_VERBOSE
extern int menu_debug_control_first, menu_debug_control_count;   /* level.c (START_POINT_TOOLS): TELEPORT TO CLUSTER's control picks */
#endif
#include "firefight_chat.h"   /* BUTTON GUIDE: the FIREFIGHT chat wheel line (ffc_wheel_hint_text) */
#include "firefight_players.h"   /* PLAYERS: ffa_players_from_flags */
#include "outpost_profile.h"    /* OUTPOST: your Spartan's picklists and colour */
#include "outpost_roster_data.h"   /* the ROSTER page */
#include "outpost_codex.h"         /* ... and the cards it reads */
#include "outpost_affinity.h"
#include "outpost_armour.h"          /* the ARMOUR UP page: tiers, the SERVICE bar */
#include "outpost_caps.h"            /* ... and the bonuses it lists */
#include "outpost_missions.h"        /* the ARENA row's contract briefings */
#include "outpost_base.h"            /* the BASE page */
#include "outpost_chat.h"            /* the TALK page's topic words */
#include "outpost_docs.h"            /* the ARCHIVE */
#include "outpost_chain.h"           /* the STORY pages: the 27 contracts */
#include "outpost_import_icon.h"      /* ROSTER and IMPORT: the icon of an imported friend (Halo: DCE DEPARTURE, outpost_share.h) */
#include "menu_icons.h"             /* the difficulty badge: Halo CE's difficulty icons */
#include "map.h"
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#include "map_mp.h"   /* MULTIPLAYER: the match maps (MP ELF only) */
#include "net/opence_players.h"   /* OPENCE_XP_TESTED_PLAYERS: past it a crossplay game is EXPERIMENTAL (the list row, the JOIN page); MP ELF only (F-NET-LEAK) */
#include "net/directory_browser.h"
#include "net/directory_setup.h"
#include "net/pubaddr.h"   /* HOST: the ADDRESS row's states (F-MP-PUBADDR) */
#include "mp_colours.h"   /* CUSTOMISE: the 18 armour shades */
#include "net_roster.h"   /* a plate's colour byte */
_Static_assert(NET_COLOUR_ROWS == MP_PROFILE_COLOURS, "the wire row is the armour row");
#include "menu_mp_opt.h"   /* GAME OPTIONS (UI-12) */
#include "menu_marks.h"   /* the map marks before a match map's name */
#endif
#include "font.h"                   /* font_tabular_digits */
#include "version.h"                /* F-MP-VERSION: the short line's numbers (HALO_VERSION_SHOWN) */
#include <stdio.h>
#include <string.h>

/* Layout (menu pixels, 640x480): the header sits under the logo (scene.c draws it at 200x80 from (40, 8) on every page but the title); the list
 * column is 232 wide, the card takes the rest down to the help strip. */
#define LIST_X md_list_x
#define LIST_W md_list_w   /* the theme's (DOSSIER v2: the list to x 315, the card 260 wide), set per page by begin(); MD_LIST_W, MD_CARD_X, MD_CARD_R are FEET FIRST's */
#define CARD_X md_card_x
#define CARD_R md_card_r
#define CARD_W (CARD_R - CARD_X)
#define CARD_BOTTOM 440
static int md_list_w = MD_LIST_W, md_card_x = MD_CARD_X, md_card_r = MD_CARD_R, md_list_x = MD_LIST_X;

/* UI-11 menu-compact (Gouache 2026-11-04, MENU_LAYOUT.md "Compact pass REDONE"): the panel. Black 55 %, hairline top and bottom, anchored left and low; everything readable is
 * inside it, right of it is art only. MAIN: x 0..240, bottom 464, as tall as its rows (her morning call 11-05: no empty foot; 6 rows: y 300..464). A page: x 0..304, y 112..464, name cap 12, hairline, rows 20 px from 150, hairline at 400,
 * the note (2 lines), the hints as the last line. The card column, tabs, chips and footer strip are gone on these pages. */
enum { PANEL_OFF, PANEL_PAGE, PANEL_MAIN };
#define PANEL_PAGE_W 304
#define PANEL_MAIN_W 240
#define PANEL_BOT 464
#define PANEL_TEXT_X 16
#define PANEL_VALUE_R 288
#define PANEL_BAR_H 18
#define PANEL_PITCH 20
#define PANEL_ROW_OFF 14      /* bar top to the cap-10 baseline: (18 - 10) / 2 + 10 */
#define PANEL_ROWS_TOP 150
#define PANEL_NOTE_RULE 400    /* the list may reach 386; the note sits under the last row (md_rows_end + 4 hairline, + 22 first line) */
#define PANEL_DIM_LINES 2       /* F-CONTRACT-LEDGER-DIM: two more note lines reserved under a card that has a dim ledger run (measured with the real briefings, tests/ledger_fit_test.c: contract 1 is 5 lines at 100 %, no contract needs more; a longer pair shrinks together to 70 %) */
#define LOBBY_TAG_RGB 0xffb38227u   /* the host tag (lobby title, JOIN list details): MW_ACCENT at 70 % */
#define PANEL_NOTE_LINES 3     /* #48: the note lines reserved under every card (the third is where a page puts its own last line) */
#define PANEL_FOOT_RULE 442
#define PANEL_FOOT_BASE 456
#define FOOT_VERSION_MARGIN 24   /* #44: the version's right margin, and the clear it keeps from the hints */
#define FOOT_VERSION_CLEAR 32
#define MAIN_FOOT_GAP 28       /* MAIN: SETTINGS / CREDITS a pitch + 8 below the rows above */
#define RD_BOTTOM() (md_panel ? PANEL_FOOT_RULE - 8 : CARD_BOTTOM - 10)   /* the reading text of the two-pane pages stops here */
#define RD_RIGHT() (md_panel ? PANEL_PAGE_W - 8 : CARD_R)                    /* ... and its scrollbar sits here */
#define RD_PITCH() (md_panel ? 14 : 16)
#define LIST_ADJUST 16   /* the value is a choice LEFT / RIGHT steps: drawn "< VALUE >" (a panel row; the other pages carry their own brackets) */
#define PANEL_BG 0xb2000000u  /* 70 % (Gouache 2026-11-04: 55 % let the ring bleed under the rows) */
static int md_main_top = 300, md_logo;   /* md_main_top: MAIN's panel top for its rows (page_main); md_logo: this page has the logo bottom right (menu_draw_logo_shown) */
static int md_xp_roster;   /* the crossplay roster's cards are on the right of this page (xp_lobby_draw): no logo, the room is theirs (SPEC 2026-11-20) */
static int md_lobby;   /* #487: the LOBBY's title line: no rule under the (empty) page name, the indicator quiet on the title baseline (lobby_begin) */
static int md_panel, md_rows_end, md_net_shown;   /* md_net_shown: the link indicator took the header's right end this page, the version yields */
   /* md_rows_end: the bottom of the last row drawn, where the hairline and the note start */
static int panel_w(void) { return md_panel == PANEL_MAIN ? PANEL_MAIN_W : PANEL_PAGE_W; }
static int panel_pct(mw_font_t f, int cap) {
    if (mw_dossier_text()) return f == MW_FONT_HEADER ? MW_HEADER_SCALE : f == MW_FONT_ITEM ? MD_ROW_SCALE : 100;   /* Saira: its nominal sizes draw 1:1 (cap 12 / 10 / 8) */
    const int c = mw_cap_height(f, 100); return c > 0 ? cap * 100 / c : 100; }
#define HEADER_BASE 59
#define TAB_BASE 91
#define FOOTER_BASE 456
#define STRIP_Y MD_STRIP_Y
#define ROW_PITCH 40
#define ROW_SLAB_H 36

typedef struct {
    const mw_sink_t *s;
    const menu_draw_info_t *info;
    int list_top;   /* baseline of the first list row */
    int pitch;      /* between list rows */
    int card_top;
    int pulse;
    int header_w;   /* the width the header was drawn at (a subtitle goes beside it) */
    const menu_t *m;   /* DOSSIER v2: the page's file line (crumb_text) */
    int numbered;      /* DOSSIER v2: "01" before each row */
    int list_bottom;   /* the list windows above this (CARD_BOTTOM; the VIDEO ledger: its foot block) */
    int ledger;        /* DOSSIER v2 VIDEO: the rows full width, the card a foot block under them, MEMORY at its right */
} page_t;

typedef struct {
    const char *name;            /* the selected row's name (LARGE, wraps to two lines) */
    const char *value;           /* its current value, or NULL */
    int adjustable;              /* LEFT / RIGHT change it: chevrons around the value */
    const char *const *options;  /* every choice, or NULL */
    int option_count, option_current;
    int slider_max, slider_value;   /* a number slider under the value (AGE): 0..slider_max, slider_max 0 = none */
    const char *note;            /* SMALL, wrapped */
    const char *note_dim;        /* F-CONTRACT-LEDGER-DIM (Gouache): a second note run drawn right after the note in the mute colour (a contract brief's Enemy / Hold ledger under the order lines) */
    const char *extra_title, *extra;   /* a second block under the note (the pause menu's objective) */
    int extra_lines;             /* #305: every '\n' of extra starts a line of its own, each wrapped by words at the width (the objective's bullets) */
    const char *status;          /* the last line of the card, faint (the VMU save result) */
    uint32_t status_colour;
    int foot;                    /* the note and status stop above this baseline (FEET FIRST VIDEO: MEMORY under the card), 0: the card's bottom */
    int note_bottom;             /* the panel: the note's last baseline may go down to here at full size before it shrinks (OBJECT SHADOWS' long notes, Gouache 2026-12-01), 0: the 3 reserved lines */
    int badge;                   /* the difficulty badge at the top right: MENU_ICON_* + 1, 0 none (the name then wraps short of it) */
    int badge_slate;             /* the badge as a word right of the name, slate, note size: "BEST HEROIC" (FIREFIGHT's best beaten, pass 2) */
    int value_dim;               /* the value is a choice this disc cannot play: dimmed (FIREFIGHT FIGHT) */
    unsigned ends;               /* #159: MENU_END_FIRST / MENU_END_LAST: a stepped value at an end, that chevron not drawn (its space kept) */
    const char *pop_name, *pop_line;   /* #199 the FILTER note card (Gouache's spec): in the note's place while it shows */
    unsigned pop_alpha;          /* ... 0..255, the fade */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    const char *tag;             /* #493: the panel note's first line, the accent at 70 % (the JOIN list's host tag), NULL none */
#endif
} card_t;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
#define CARD_TAG(c) ((c)->tag)
#else
#define CARD_TAG(c) ((const char *)0)
#endif

#include "menu_theme_colours.h"

static int glow(uint64_t now) {
    unsigned g = (unsigned)((now / 8) % 100);
    return (int)(g > 50 ? 100 - g : g);
}

static int tw(const mw_sink_t *s, mw_font_t f, const char *t, int pct) { return s->width(s->user, f, t, pct); }

/* DOSSIER v2: a row's value in the rows' own font (FEET FIRST: SMALL) */
#define VALUE_FONT (mw_theme->rules || md_panel ? MW_FONT_ITEM : MW_FONT_SMALL)
#define PANEL_VALUE_FLOOR 75   /* a panel row's value shrinks to this, never lower (Gouache 2026-12-01: under it the type smears on a CRT); longer words are the fix, not the layout */
#define VALUE_FLOOR 70   /* a row's value shrinks to this before it is shortened (pass 2: never a second line) */
#define VALUE_PCT (mw_theme->rules ? MD_ROW_SCALE : 100)
#define NUMBER_W 24   /* DOSSIER v2: the "01" before a numbered row's label */

/* DOSSIER v2 (Gouache, 2026-11-03): the file a page is in, at the top right: "FILE 06 / VIDEO / EFFECTS". The number is the main menu row of the section
 * (01 CAMPAIGN .. 07 CREDITS); the first start's questions say FIRST START. 0: no line. */
#define CRUMB_FIRST 8   /* the first start's questions */
static const uint8_t crumb_file[PAGE_DEBUG + 1] = {   /* by page; 0: no line */
    [PAGE_CAMPAIGN] = 1, [PAGE_CAMPAIGN_START] = 1, [PAGE_PAUSE] = 1, [PAGE_HELP] = 1,
    [PAGE_OUTPOST] = 3, [PAGE_FIREFIGHT] = 3, [PAGE_FF_SCORES] = 3, [PAGE_FF_CODEX] = 3, [PAGE_OP_PROFILE] = 3, [PAGE_OP_INTERESTS] = 3, [PAGE_OP_ROSTER] = 3,
    [PAGE_OP_ARMOUR_UP] = 3, [PAGE_OP_BASE] = 3, [PAGE_OP_CODEX] = 3, [PAGE_OP_TALK] = 3, [PAGE_OP_REWARD] = 3, [PAGE_OP_ROSTER_NOTE] = 3, [PAGE_OP_SQUAD_ASK] = 3, [PAGE_OP_STORY] = 3, [PAGE_OP_CONTRACTS] = 3,
    [PAGE_OP_BRIEFING] = 3, [PAGE_OP_IMPORT] = 3, [PAGE_OP_FIELDOPS] = 3,
    [PAGE_DISCOG] = 4, [PAGE_RECORDINGS] = 4,   /* EXTRAS' pages (row 4 of the main list since 11-04 night) */
    [PAGE_SETTINGS] = 5, [PAGE_AUDIO] = 5, [PAGE_CONSOLE] = 5, [PAGE_VMU] = 5, [PAGE_CONTROLS] = 5, [PAGE_REMAP] = 5, [PAGE_GUIDE] = 5, [PAGE_VIDEO] = 5, [PAGE_DEBUG] = 5,
    [PAGE_DEFAULTS_CONFIRM] = 5, [PAGE_WIDE_TEST] = 5,
    [PAGE_THEME_ASK] = CRUMB_FIRST, [PAGE_EXPERIENCE] = CRUMB_FIRST, [PAGE_SCHEME_ASK] = CRUMB_FIRST, [PAGE_SCHEME_WARN] = CRUMB_FIRST };
static int crumb_text(const menu_t *m, const char *title, const char *tab, char *out, size_t cap) {
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (m->page == PAGE_MP_CUSTOM) { lang_snprintf(out, cap, "FILE 02 / MULTIPLAYER / %s", title); return 1; }   /* UI-09 brief */
#endif
    if (m->page == PAGE_EXTRAS) { lang_snprintf(out, cap, "FILE 04 / EXTRAS"); return 1; }
    const int file = (unsigned)m->page <= PAGE_DEBUG ? crumb_file[m->page] : 0;
    if (!file) return 0;
    if (file == 1 && (m->page == PAGE_CAMPAIGN || m->page == PAGE_CAMPAIGN_START)) title = "CAMPAIGN";
    if (file == CRUMB_FIRST) lang_snprintf(out, cap, "FIRST START / %s", title);
    else lang_snprintf(out, cap, tab ? "FILE %02d / %s / %s" : "FILE %02d / %s", file, title, tab);
    return 1;
}

/* The wash a page takes over the title scene (F-MENU-REDO step 2). */
int menu_page_wash(const menu_t *m) { return m->page == PAGE_TITLE ? MW_WASH_OFF : m->page == PAGE_HELP || m->page == PAGE_GUIDE ? MW_WASH_ALL : MW_WASH_LEFT; }

/* scrim (none over the title scene: the wash, scene.c) + header + the accent rule under it; tabs: a strip sits under the header and everything below moves down 24 px */
/* F-MP-VERSION (2026-11-03): one version at a time, the percent as the number (version.h HALO_VERSION_SHOWN): "v0.55 b6" on the campaign's pages, "MP 0.15 b6" on
 * MULTIPLAYER's and its match pause, both dim on the title, "v0.55 b6  MP 0.15". b is the one build counter, read from halo_version_string ("v0.5.5 Build 6 (hash)", its
 * "Debug Mode" form too); the hash stays in the serial log */
enum { VERSION_CAMPAIGN, VERSION_MP, VERSION_BOTH };
static int version_text(const menu_draw_info_t *info, int which, char *out, size_t size) {
#define VERSION_C HALO_VERSION_SHOWN(HALO_VERSION_MAJOR, HALO_VERSION_MINOR, HALO_VERSION_PATCH)
#define VERSION_MP_C HALO_VERSION_SHOWN(HALO_MP_VERSION_MAJOR, HALO_MP_VERSION_MINOR, HALO_MP_VERSION_PATCH)
    /* the mode word is an argument so lang_snprintf looks the language's word up ("MP " row: the full mode word, never abbreviated; Gouache 2026-11-16): a whole format with the version number is no table key */
    char b[8];   /* the build number */
    if (!info->version || sscanf(info->version, "v%*[0-9.] Build %7s", b) != 1) return 0;
    if (which == VERSION_CAMPAIGN) lang_snprintf(out, size, "v" VERSION_C " b%s", b);
    else if (which == VERSION_MP) lang_snprintf(out, size, "%s" VERSION_MP_C " b%s", "MP ", b);
    else lang_snprintf(out, size, "v" VERSION_C " b%s  %s" VERSION_MP_C, b, "MP ");
    return 1;
}

/* MULTIPLAYER's pages and every page over a match's pause (its SETTINGS too) show the MP version; MAIN stays the campaign's (MP ELF only) */
static int version_which(const menu_t *m) {
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (m && (menu_mp_page(m->page) || m->mp_pause)) return VERSION_MP;
#else
    (void)m;
#endif
    return VERSION_CAMPAIGN;
}

static int panel_kind(const menu_t *m, int full_width) {
    if (m->page == PAGE_MAIN) return PANEL_MAIN;
    if (full_width) return PANEL_OFF;   /* the text sheets (HELP, the questions) */
    return PANEL_PAGE;
}

/* The logo's word line, letter by letter (tracked), centred on cx: the title's under its logo, the panel pages' under the logo bottom right */
static void logo_words(const mw_sink_t *s, mw_font_t f, int cx, int base, int track) {
    static const char word[] = "DREAMCAST EVOLVED";
    char one[2] = { 0, 0 };
    int w = 0, x;
    for (const char *c = word; *c; c++) { one[0] = *c; w += tw(s, f, one, 100) + (c[1] ? track : 0); }
    x = cx - (w + 1) / 2;
    for (const char *c = word; *c; c++) {
        one[0] = *c;
        if (*c != ' ') s->text(s->user, f, x, base, one, MW_HEAD, 100);
        x += tw(s, f, one, 100) + track;
    }
}

/* #400 (hardware boot: the BASE menu showed a price but never how much she has; the same mid-Firefight): OUTPOST's SUPPLY balance is in the title band, right, on every page where it is earned or spent.
 * The pages are the hub, the contracts and their briefing, the roster, the base and the codex; the count is the profile's (m->op.supply), as the base buys with it. */
static int op_supply_page(menu_page_t pg) {
    return pg == PAGE_OUTPOST || pg == PAGE_OP_BASE || pg == PAGE_OP_CONTRACTS || pg == PAGE_OP_BRIEFING || pg == PAGE_OP_ROSTER || pg == PAGE_OP_CODEX || pg == PAGE_OP_ROSTER_NOTE || pg == PAGE_OP_SQUAD_ASK;   /* #399: both prompts carry it too (Gouache) */
}
static void op_supply_chip(const page_t *p, int baseline, int right) {
    if (!p->m || !op_supply_page(p->m->page)) return;
    if (p->m->page == PAGE_OP_CONTRACTS || p->m->page == PAGE_OP_BRIEFING) right -= 38;   /* the contract's difficulty badge sits at the band's right end: 12 px clear of it (Gouache) */
    char number[16];
    lang_snprintf(number, sizeof(number), "%lu", (unsigned long)p->m->op.supply);
    const int w = tw(p->s, MW_FONT_SMALL, number, 100);
    mw_text_right(p->s, MW_FONT_SMALL, right, baseline, number, MW_WHITE, 100);   /* the count lit, the label one step down (no accent: Gouache) */
    mw_text_right(p->s, MW_FONT_SMALL, right - w - tw(p->s, MW_FONT_SMALL, " ", 100), baseline, "SUPPLY", MW_MUTE, 100);
}
static void begin_panel(page_t *p, const char *title) {
    const mw_sink_t *s = p->s;
    const int w = panel_w(), top = md_panel == PANEL_MAIN ? md_main_top : 112;
    s->rect(s->user, 0, top, w, PANEL_BOT - top, PANEL_BG);
    if (md_panel == PANEL_MAIN) s->rect(s->user, 0, top, w, 1, mw_theme->hair);   /* a page has no line above its name (Cortana's render vs the mock) */
    s->rect(s->user, 0, PANEL_BOT - 1, w, 1, mw_theme->hair);
    md_rows_end = PANEL_ROWS_TOP; md_net_shown = 0;
    md_list_x = PANEL_TEXT_X; md_list_w = PANEL_VALUE_R + 6 - PANEL_TEXT_X; md_card_x = PANEL_TEXT_X; md_card_r = PANEL_VALUE_R;
    p->pulse = glow(p->info->now);
    p->numbered = 0;
    p->pitch = PANEL_PITCH;
    p->list_bottom = PANEL_NOTE_RULE - 14;   /* the warning (a VMU that did not save) sits on the line above the rule */
    md_logo = (md_panel == PANEL_MAIN || (!p->info->resident && !p->m->campaign_active)) && !md_xp_roster;   /* the logo bottom right: MAIN, and a page outside a running game (scene.c); not under the roster */
    if (md_logo) logo_words(s, MW_FONT_SMALL, 480, 412, 5);   /* its words under it (her morning call 11-05): SMALL, tracked 5, centred under the logo (scene.c x 336..624, y 352..395) */
    if (md_panel == PANEL_MAIN) { p->list_top = top + 8 + PANEL_ROW_OFF; return; }
    p->header_w = mw_text_fit(s, MW_FONT_HEADER, PANEL_TEXT_X, top + 22, title, MW_HEAD, PANEL_VALUE_R - PANEL_TEXT_X - 70, panel_pct(MW_FONT_HEADER, 12), 60, 0);
    op_supply_chip(p, top + 20, PANEL_VALUE_R);
    if (!md_lobby) s->rect(s->user, 0, top + 30, w, 1, mw_theme->hair);
    p->list_top = PANEL_ROWS_TOP + PANEL_ROW_OFF;
}

static void begin_tab(page_t *p, const char *title, const char *tab, int full_width) {
    const mw_sink_t *s = p->s;
    const int dossier = mw_theme->rules;
    md_panel = panel_kind(p->m, full_width);
    if (md_panel) { begin_panel(p, title ? title : ""); return; }
    if (!p->info->on_scene) s->rect(s->user, 0, 0, full_width ? 640 : LIST_X + LIST_W + 14, 480, MW_SCRIM);
    if (!title) title = "";   /* MAIN: the logo has the place */
    else if (dossier) {   /* DOSSIER v2: the line in slate, the file at the right, a slate rule under the title */
        char crumb[64];
        s->text(s->user, MW_FONT_SMALL, LIST_X, 30, "HALO DREAMCAST EVOLVED", MW_MUTE, 100);
        if (crumb_text(p->m, title, tab, crumb, sizeof(crumb))) mw_text_right(s, MW_FONT_SMALL, CARD_R, 30, crumb, MW_MUTE, 100);
        s->rect(s->user, LIST_X, 70, CARD_R - LIST_X, 1, MW_MUTE);
    } else {
        s->text(s->user, MW_FONT_SMALL, LIST_X + 3, 32, "HALO DREAMCAST EVOLVED", MW_MUTE, 100);
    }
    p->header_w = mw_text_fit(s, MW_FONT_HEADER, LIST_X + (dossier ? 0 : 4), dossier ? 60 : HEADER_BASE, title, MW_HEAD, full_width ? 640 - 2 * LIST_X : LIST_W - 8,
                              mw_theme->header_pct, dossier ? 70 : 105, 0);   /* inside the panel: shrunk to fit, 70 % of 150 at the least (DOSSIER: 105 %, the v2 sheet) */
    op_supply_chip(p, dossier ? 62 : HEADER_BASE, dossier ? CARD_R : LIST_X + LIST_W);
    p->numbered = dossier && title[0];
    p->list_top = 122;
    p->pitch = mw_theme->pitch;
    p->card_top = 72;
    p->pulse = glow(p->info->now);
}
static void begin(page_t *p, const char *title, int tabs, int full_width) { (void)tabs; begin_tab(p, title, NULL, full_width); }

/* A list row: the label, and its value at the right in the small font. A row whose values do not all fit beside the label (any one of them: the row decides, never the
 * current value, so the layout does not jump as the player steps through) puts its value on a second line under the label, right aligned to the same edge, in the same
 * colour as the other values (mockup, 2026-10-22); the row is VALUE_LINE taller and the selected bar still covers the label line only. */
#define VALUE_LINE 16
#define LIST_ROWS_MAX 48   /* #51: the ACHIEVEMENTS page 24 + 2 x (header + 11);  the 27 contracts of STORY > CONTRACTS; the ROSTER's 21 people + 8 imported friends + IMPORT (+ the 8 walk-ins to come) */
#define LIST_ICON_W 20     /* an item with an icon (an imported friend) moves its label right by the icon's 16 px and a gap */
typedef struct { const char *label, *value; int two_line, dim; } list_item_t;   /* dim: LIST_DIM (any other row passes 0 or 1) | LIST_ICON (the imported-friend icon before the label; a fifth field would break every positional initialiser under -Wextra) */
#define LIST_DIM 1
#define LIST_ICON 2
#define LIST_VALUE_DIM 8   /* the value only, dimmed: a choice this disc cannot play (FIREFIGHT FIGHT, pass 2 G4) */
#define LIST_KEEP_VALUE 4   /* the value is never dropped: the label is squeezed (down to LIST_KEEP_MIN_PCT, then shortened) to leave room for it: the DISCOGRAPHY track times */
#define LIST_KEEP_MIN_PCT 50
#define LIST_KEEP_GAP 14
#define LIST_END_FIRST 32   /* #159: with LIST_ADJUST, the value is at its first step: the "<" hidden, its space kept (menu_row_ends) */
#define LIST_END_LAST 64    /* ... at its last step: the ">" hidden */
#define LIST_VALUE_MUTE 128 /* the value only, one step down (the footer hints' slate, not faint): a panel row's value that is not a status (ONLINE SETUP's "...", Gouache 11-10) */
#define LIST_VALUE_COST 256   /* #400: a price value ("LV 0   COST 100"): the words one step down, the digits lit (cost_value) */
#define LIST_COST_LOCKED 512  /* #400: ... and she cannot pay it: the whole value in the LOCKED grey */
#define LIST_BUSY 1024        /* #467: a row whose work is under way (REFRESH while the list is fetched): dots after the label, stepping every BROWSER_BUSY_MS; use with LIST_DIM (menu_draw_time_key redraws on the step) */
#define LIST_GATED 2048       /* F-MP-CONSOLE-LIST gate: with LIST_DIM, the row stays faint under the cursor (the one row; every other dim row stays readable there) */
#define BROWSER_BUSY_MS 450u
#define BROWSER_BUSY_STEPS 3
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* A panel row whose "< NAME >" value carries md_row_mark's map mark after the "<". */
#define LIST_MARK 4096
/* The mark of the next LIST_MARK row (MAP_MARK_*), set just before list_row_ex. */
static unsigned md_row_mark;
static menu_draw_mark_fn mark_hook;

void menu_draw_set_mark_hook(menu_draw_mark_fn hook) {
    mark_hook = hook;
}

#define MARK_TOP 11   /* a mark's top above the baseline: 12 rows centred on 10 px capitals */
/* The Map Pack rows of mp_maps follow the retail rows (map.c asserts the layout). */
static int map_is_pack(int map) {
    return map >= MAP_MP_RETAIL_COUNT && map < MAP_MP_RETAIL_COUNT + MAP_MP_PACK_COUNT;
}

/* A match map's mark: a map in its own folder is Halo CE's; a Halo 2 arena (it sits on a CE
 * map's folder, map.c) is Halo 2's, with the plus when it is a Map Pack row. */
static unsigned map_mark_of(int map) {
    const map_mp_t *mm = map_mp((unsigned)(MAP_MP_FIRST + map));
    if (!mm)
        return MAP_MARK_NONE;
    if (!strcmp(mm->folder, mm->info.id))
        return MAP_MARK_CE;
    if (map_is_pack(map))
        return MAP_MARK_H2_PACK;
    return MAP_MARK_H2;
}

/* Width of the mark before a panel row's "< NAME >" value; 0 when the row has none. */
static int panel_mark_w(const list_item_t *it, const char *value, int inline_value) {
    if (!inline_value || !(it->dim & LIST_MARK) || !mark_hook)
        return 0;
    if (value[0] != '<' || value[1] != ' ')
        return 0;
    return map_mark_w(md_row_mark);
}

/* "< [mark] NAME >": the name and its ">" at the value's edge, the mark and the "<" before
 * them. 0 when it does not fit or the mark cannot be drawn: the caller draws the plain value. */
static int panel_marked_value(const mw_sink_t *s, int base, const char *value, int mark_w,
                              uint32_t colour, int room, int pct) {
    const char *name = value + 2;
    const int name_w = tw(s, MW_FONT_ITEM, name, pct);
    const int need = name_w + mark_w + tw(s, MW_FONT_ITEM, "<", pct) + 2 * MAP_MARK_GAP;
    if (need > room)
        return 0;
    const int name_x = PANEL_VALUE_R - name_w;
    const int mark_x = name_x - MAP_MARK_GAP - mark_w;
    if (!mark_hook(s, md_row_mark, mark_x, base - MARK_TOP, colour))
        return 0;
    mw_text_right(s, MW_FONT_ITEM, PANEL_VALUE_R, base, name, colour, pct);
    mw_text_right(s, MW_FONT_ITEM, mark_x - MAP_MARK_GAP, base, "<", colour, pct);
    return 1;
}

/* The lobby's map mark, left of the map's name (`name`, right-aligned on the line at y). */
static void lobby_map_mark(const mw_sink_t *s, int map, const char *name, int y) {
    const unsigned mark = map_mark_of(map);
    const int w = map_mark_w(mark);
    if (!mark_hook || !w)
        return;
    const int x = PANEL_VALUE_R - tw(s, MW_FONT_SMALL, name, 100) - MAP_MARK_GAP - w;
    mark_hook(s, mark, x, y - MARK_TOP, MW_WHITE);
}
#endif

/* DOSSIER: the rule under a row, where the slab would end; selected: a paper rule and a 2 px slate tick left of the row (v2: no amber) */
static void row_rule(const page_t *p, int base, int selected, int two_line) {
    const mw_sink_t *s = p->s;
    const int y = base + (p->pitch - 11) / 2 + (two_line ? VALUE_LINE : 0);   /* Gouache 2026-11-04: the rule sits mid-gap under the cap-11 row */
    s->rect(s->user, LIST_X, y, LIST_W, 1, selected ? MW_ACCENT : mw_theme->hair);
    if (selected) s->rect(s->user, LIST_X - 10, base - 16, 2, p->pitch - 3 + (two_line ? VALUE_LINE : 0), mw_theme->tick);
}

/* a panel row: the selected one a full-width bar (FEET FIRST: ice 22 % over the black, white text; DOSSIER: paper 80 %, dark text, a lighter 1 px top line), label at x 16, the
 * value right-aligned at x 288 in the same face */
static int md_tick_only;   /* the two profile pages (ACHIEVEMENTS, SKULLS): panel_row draws a tick, not the bar */
/* #400 (Gouache): a price value right-aligned at `right`: its words (LV, COST) in the muted grey, its numbers lit, so six rows do not shout COST six times; a price she cannot pay is all in the LOCKED grey. */
#define COST_VALUE_MAX_W 140   /* the room beside the longest BASE label at the panel's row size */
static void cost_value(const mw_sink_t *s, int right, int base, const char *value, int pct, int locked, int selected, uint32_t on) {
    const int natural = tw(s, MW_FONT_ITEM, value, pct);
    if (natural > COST_VALUE_MAX_W && pct > 60) pct = pct * COST_VALUE_MAX_W / natural < 60 ? 60 : pct * COST_VALUE_MAX_W / natural;   /* a longer language: smaller, never into the label (SHOOTING RANGE is the widest) */
    int x = right - tw(s, MW_FONT_ITEM, value, pct);
    char token[24];
    for (const char *c = value; *c;) {
        if (*c == ' ') { x += tw(s, MW_FONT_ITEM, " ", pct); c++; continue; }
        int n = 0;
        while (c[n] && c[n] != ' ' && n < 23) { token[n] = c[n]; n++; }
        token[n] = 0;
        const int number = token[0] >= '0' && token[0] <= '9';
        s->text(s->user, MW_FONT_ITEM, x, base, token, locked ? MW_FAINT : number ? (selected ? on : MW_WHITE) : MW_MUTE, pct);
        x += tw(s, MW_FONT_ITEM, token, pct);
        c += n;
    }
}
/* #467: the dots of a LIST_BUSY row, a text of their own so the label keeps its translation. */
static void busy_dots(const page_t *p, int x, int base, int pct, uint32_t colour) {
    static const char *const dots[BROWSER_BUSY_STEPS] = { ".", "..", "..." };
    p->s->text(p->s->user, MW_FONT_ITEM, x, base, dots[(unsigned)((p->info->now / BROWSER_BUSY_MS) % BROWSER_BUSY_STEPS)], colour, pct);
}

static void panel_row(const page_t *p, int base, const list_item_t *it, int selected) {
    const mw_sink_t *s = p->s;
    const int dim = it->dim & LIST_DIM, pct = panel_pct(MW_FONT_ITEM, 10), rules = mw_theme->rules;
    if (selected && md_tick_only) s->rect(s->user, 0, base - PANEL_ROW_OFF, rules ? 2 : 3, PANEL_BAR_H, mw_theme->tick);   /* ACHIEVEMENTS / SKULLS: the tick, no bar (Gouache) */
    else if (selected) {
        if (rules) { s->rect(s->user, 0, base - PANEL_ROW_OFF, panel_w(), PANEL_BAR_H, (mw_theme->accent & 0x00ffffffu) | 0xcc000000u); s->rect(s->user, 0, base - PANEL_ROW_OFF, panel_w(), 1, 0xffe8eef4u); }
        else s->rect(s->user, 0, base - PANEL_ROW_OFF, panel_w(), PANEL_BAR_H, (mw_theme->tick & 0x00ffffffu) | 0x4d000000u);   /* ice at 30 % over the panel: the mock's #2a3640 */
    }
    const uint32_t on = md_tick_only ? 0xffffffffu : rules ? 0xff141c26u : mw_theme->selected;   /* a tick row: the name white */
    const uint32_t colour = selected ? (dim ? (rules ? 0xff4a5866u : (it->dim & LIST_GATED) ? MW_FAINT : MW_ITEM) : on) : dim ? MW_FAINT : MW_ITEM;   /* a dim row under the cursor stays readable */
    char bracket[48];
    const char *value = it->value;
    if (value && value[0] && (it->dim & LIST_ADJUST)) {
        lang_snprintf(bracket, sizeof(bracket), "%c %s %c", (it->dim & LIST_END_FIRST) ? FONT_GHOST_LT : '<', value, (it->dim & LIST_END_LAST) ? FONT_GHOST_GT : '>');
        value = bracket;
    }
    const int has_value = value && value[0];
    const int two = has_value && it->two_line;   /* Gouache 2026-11-14 (OUTPOST profile backstory): the label alone on line 1 at the full width, the value on line 2 right-aligned, as list_row_at does */
    int room = PANEL_VALUE_R - PANEL_TEXT_X, value_room = PANEL_VALUE_R - PANEL_TEXT_X - 40;
    if (has_value && !two) room -= tw(s, MW_FONT_ITEM, value, pct) + 14;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    const int mark_w = panel_mark_w(it, value, has_value && !two);
    if (mark_w)
        room -= mark_w + MAP_MARK_GAP;
#endif
    const int row_end = base - PANEL_ROW_OFF + PANEL_PITCH + (two ? VALUE_LINE : 0);
    if (row_end > md_rows_end) md_rows_end = row_end;
    const int shift = (it->dim & LIST_ICON) ? LIST_ICON_W : 0;   /* an imported friend: its icon before the name (as the other rows) */
    if (has_value && !two && !(it->dim & LIST_VALUE_COST)) {   /* every label at the page's one size (Gouache 2026-12-01): a long value gives way, the label never shrinks */
        const int label_full = tw(s, MW_FONT_ITEM, it->label, pct) + shift;
        if (room < label_full && label_full + 14 + 40 <= PANEL_VALUE_R - PANEL_TEXT_X) {
            value_room = PANEL_VALUE_R - PANEL_TEXT_X - label_full - 14; room = label_full;
            if (value == bracket && tw(s, MW_FONT_ITEM, value, PANEL_VALUE_FLOOR) > value_room)   /* ... first the arrows' padding */
                lang_snprintf(bracket, sizeof(bracket), "%c%s%c", (it->dim & LIST_END_FIRST) ? FONT_GHOST_LT : '<', it->value, (it->dim & LIST_END_LAST) ? FONT_GHOST_GT : '>');
        }
    }
    if (shift) opi_draw(s, PANEL_TEXT_X, base - PANEL_ROW_OFF + 1, 1, dim ? 0.5f : 1.0f);
    const int label_w = mw_text_fit(s, MW_FONT_ITEM, PANEL_TEXT_X + shift, base, it->label, colour, room - shift, pct, 60, 0);
    if (it->dim & LIST_BUSY) busy_dots(p, PANEL_TEXT_X + shift + label_w + 2, base, pct, colour);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    const int value_dim = dim || (it->dim & (LIST_VALUE_DIM | LIST_VALUE_MUTE));   /* UI-13: SET UP MATCH's MAP that crossplay cannot play, the value alone faint */
    const uint32_t value_colour = selected ? (value_dim && !dim ? (rules ? 0xff4a5866u : MW_ITEM) : colour) : value_dim ? ((it->dim & LIST_VALUE_MUTE) && !dim ? MW_MUTE : MW_FAINT) : MW_VALUE;
#else
    const uint32_t value_colour = selected ? colour : dim ? MW_FAINT : MW_VALUE;
#endif
    if (two) mw_text_fit(s, MW_FONT_ITEM, PANEL_VALUE_R, base + VALUE_LINE, value, value_colour, PANEL_VALUE_R - PANEL_TEXT_X - 12, pct, 60, 1);   /* also on the selected row: the panel's card is only the note, nothing else shows the current choice (list_row_at hides it because ITS card does) */
    else if (has_value && (it->dim & LIST_VALUE_COST)) cost_value(s, PANEL_VALUE_R, base, value, pct, (it->dim & LIST_COST_LOCKED) != 0, selected, on);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    else if (mark_w && panel_marked_value(s, base, value, mark_w, value_colour, value_room, pct)) {
        /* drawn with its mark; otherwise the plain value below */
    }
#endif
    else if (has_value) mw_text_fit(s, MW_FONT_ITEM, PANEL_VALUE_R, base, value, value_colour, value_room, pct, PANEL_VALUE_FLOOR, 1);
}

static void list_row_at(const page_t *p, int base, const list_item_t *it, int selected, int index) {
    const mw_sink_t *s = p->s;
    if (md_panel) { panel_row(p, base, it, selected); return; }
    if (mw_theme->rules) row_rule(p, base, selected, it->two_line);
    else if (selected) s->rect(s->user, LIST_X - 14, base - 18, 3, (p->pitch == ROW_PITCH ? ROW_SLAB_H : p->pitch - 3) + (it->two_line ? VALUE_LINE : 0), mw_theme->tick);   /* FEET FIRST pass 1 (Gouache): a 3 px square tick at the list's margin, no slab; a two-line row's tick runs under its value */
    int shift = (it->dim & LIST_ICON) ? LIST_ICON_W : 0;
    const int dim = it->dim & LIST_DIM;
    if (p->numbered) {   /* DOSSIER v2: the row's number in slate */
        char number[12];
        lang_snprintf(number, sizeof(number), "%02d", index + 1);
        s->text(s->user, MW_FONT_SMALL, LIST_X + 4 + shift, base, number, dim ? MW_FAINT : MW_MUTE, 100);
        shift += NUMBER_W;
    }
    const uint32_t on = !dim ? mw_theme->selected : MW_MUTE;   /* no slab under a greyed row now: muted, as an unselected one */
    if (it->dim & LIST_ICON) opi_draw(s, LIST_X + 4, base - 14, 1, dim ? 0.5f : 1.0f);
    const int has_value = it->value && it->value[0], one_line = has_value && !it->two_line;
    const int keep = (it->dim & LIST_KEEP_VALUE) && one_line;   /* a long song name is squeezed so its time still shows (2026-10-29) */
    /* pass 2 (Gouache, 2026-11-03, wording render): a value is never under its key: one line, right-aligned. The label squeezes first, down to 72 % (85 % of its 84 %), so
     * the value keeps its size; a label that still leaves no room stays whole at that size and the value gives way (shrunk to VALUE_FLOOR, then shortened: a row with a
     * long value shows its short form, G3f). A LIST_KEEP_VALUE row keeps its value whole and squeezes the label further (the DISCOGRAPHY's track time). */
    const int keep_w = keep ? tw(s, VALUE_FONT, it->value, VALUE_PCT) + LIST_KEEP_GAP : 0;
    int label_room = LIST_W - 8 - shift - keep_w;
    if (one_line && !keep) {
        const int want = label_room - tw(s, VALUE_FONT, it->value, VALUE_PCT) - LIST_KEEP_GAP, floor_w = tw(s, MW_FONT_ITEM, it->label, 72);
        label_room = want > floor_w ? want : floor_w < label_room ? floor_w : label_room;
    }
    const int label_w = mw_text_fit(s, MW_FONT_ITEM, LIST_X + 4 + shift, base, it->label, selected ? on : dim ? MW_FAINT : MW_ITEM,
                                    label_room, MD_ROW_SCALE, keep ? LIST_KEEP_MIN_PCT : 72, 0);
    if (it->dim & LIST_BUSY) busy_dots(p, LIST_X + 4 + shift + label_w + 2, base, MD_ROW_SCALE, selected ? on : dim ? MW_FAINT : MW_ITEM);
    if (!has_value || (selected && it->two_line)) return;
    const uint32_t colour = (it->dim & LIST_VALUE_DIM) ? (selected ? MW_MUTE : MW_FAINT) : selected ? on : dim ? MW_FAINT : mw_theme->rules ? MW_VALUE : MW_MUTE;
    if (it->two_line) mw_text_fit(s, VALUE_FONT, LIST_X + LIST_W - 6, base + VALUE_LINE, it->value, colour, LIST_W - 12, VALUE_PCT, VALUE_PCT * 4 / 5, 1);   /* OUTPOST's own two-line rows (FRIEND ID, the background) */
    else {
        const int room = LIST_W - 10 - shift - label_w - LIST_KEEP_GAP;
        if (!keep && room * 2 < tw(s, VALUE_FONT, it->value, VALUE_FLOOR)) return;   /* under half the value left: none beside the label, the card has it */
        mw_text_fit(s, VALUE_FONT, LIST_X + LIST_W - 6, base, it->value, colour, room, VALUE_PCT, keep ? VALUE_PCT : VALUE_FLOOR, 1);
    }
}

static void list_row_ex(const page_t *p, int k, const char *label, const char *value, int selected, int dim) {
    const list_item_t it = { label, value, 0, dim };
    list_row_at(p, p->list_top + k * p->pitch, &it, selected, k);
}

static void list_row(const page_t *p, int k, const char *label, const char *value, int selected) { list_row_ex(p, k, label, value, selected, 0); }

/* The rows of a page whose rows may have a second line: positions from the real heights; when they do not all fit above the card's bottom the list windows around the
 * selected row (mw_list_window) and a progress bar says so (rows counted, as the REMAP list). */
static void list_rows(const page_t *p, const list_item_t *items, int count, int selected) {
    int heights[LIST_ROWS_MAX] = { 0 }, first, shown;
    if (count > LIST_ROWS_MAX) count = LIST_ROWS_MAX;
    for (int i = 0; i < count; i++) heights[i] = p->pitch + (items[i].two_line ? VALUE_LINE : 0);
    const int top = p->list_top - (md_panel ? PANEL_ROW_OFF : 18), avail = (p->list_bottom ? p->list_bottom : CARD_BOTTOM) - 4 - top;
    mw_list_window(heights, count, selected, avail, &first, &shown);
    int y = top;
    for (int i = first; i < first + shown; i++) {
        list_row_at(p, y + (md_panel ? PANEL_ROW_OFF : 18), &items[i], i == selected, i);
        y += heights[i];
    }
    if (shown < count) {
        mw_scrollbar_t bar;
        mw_scrollbar_layout(&bar, md_panel ? PANEL_PAGE_W - 6 : LIST_X + LIST_W + 4, top, avail - 6, first, shown, count);
        mw_scrollbar_draw(p->s, &bar);
    }
}

/* The chips of a card: ONE row at the normal size when they fit; else up to TWO rows at the normal size (the first rows hold as many as fit, balanced so the
 * second is not a lone chip), tightening only when two rows still do not fit; the small font narrowed on one row is the last resort. The names stay whole (the
 * frame draws the scaled font scaled, the HUD path through hud_small_text_scaled). 0 when nothing fits: the row is not drawn. */
#define CHIPS_MAX 12
typedef struct { int scale, pad, gap, rows, split, width[CHIPS_MAX]; } chip_row_t;   /* split: the index of the first chip of the second row */
static int chip_run(const chip_row_t *row, int from, int to) {   /* the width of chips [from, to) with the row's padding and gap */
    int total = 0;
    for (int i = from; i < to; i++) total += row->width[i] + 2 * row->pad + (i > from ? row->gap : 0);
    return total;
}
static int chip_row_fit(const mw_sink_t *s, const char *const *names, int count, chip_row_t *row) {
    static const struct { int scale, pad, gap, rows; } tries[] = {
        { 100, 3, 14, 1 }, { 100, 3, 8, 1 },                                   /* one row, as before */
        { 100, 3, 8, 2 }, { 90, 3, 6, 2 }, { 80, 2, 5, 2 },                    /* two rows before shrinking a single row */
        { 90, 3, 6, 1 }, { 80, 2, 5, 1 }, { 70, 2, 4, 1 } };
    if (count > CHIPS_MAX) return 0;
    for (unsigned t = 0; t < sizeof(tries) / sizeof(tries[0]); t++) {
        row->scale = tries[t].scale; row->pad = tries[t].pad; row->gap = tries[t].gap; row->rows = tries[t].rows; row->split = count;
        for (int i = 0; i < count; i++) row->width[i] = tw(s, MW_FONT_SMALL, names[i], tries[t].scale);
        if (tries[t].rows == 1) {
            if (chip_run(row, 0, count) <= CARD_W) return 1;
            continue;
        }
        int best = -1, best_worst = 0;   /* the split that fits both rows and leaves the narrower widest row */
        for (int k = 1; k < count; k++) {
            const int a = chip_run(row, 0, k), b = chip_run(row, k, count);
            if (a > CARD_W || b > CARD_W) continue;
            const int worst = a > b ? a : b;
            if (best < 0 || worst < best_worst) { best = k; best_worst = worst; }
        }
        if (best > 0) { row->split = best; return 1; }
    }
    return 0;
}

/* DOSSIER v2 (Gouache): MEMORY at the foot of the VIDEO pages' right column, the console's own figures from the last level's end of load (level.c sets menu_memory at the
 * HEAP after load row, the RAM gate's moment; the pool at the PVR init row, per video mode: 1,817 KB at 640x480 2X, 3,418 KB at 320x240). No reads at menu time, no per-frame cost.
 * Before any level has loaded: the block says so, no figures. */
menu_memory_t menu_memory;
#define MEM_X 330   /* DOSSIER's ledger: right of the foot block */
#define MEM_R 599
#define MEM_TOP 380   /* the block's first baseline; FEET FIRST: under the card, CARD_X..CARD_R (pass 2, Gouache) */
static void memory_meter(const mw_sink_t *s, int x, int r, int y, const char *label, int used, int total) {   /* used / total in hundredths of a MB */
    char figure[48];
    lang_snprintf(figure, sizeof(figure), "%d.%02d / %d.%02d", used / 100, used % 100, total / 100, total % 100);
    s->text(s->user, MW_FONT_SMALL, x, y, label, MW_MUTE, 100);
    const int bx = x + 62, bw = r - bx - tw(s, MW_FONT_SMALL, "00.00 / 00.00", 100) - 12;
    s->rect(s->user, bx, y - 6, bw, 4, 0x407f97b0u);
    if (total <= 0) return;
    if (used > total) used = total;
    if (used > 0) s->rect(s->user, bx, y - 6, bw * used / total, 4, MW_ACCENT);
    mw_text_right(s, MW_FONT_SMALL, r, y, figure, MW_ACCENT, 100);
}
#define MEM_RAM_KB 16384u   /* the console's 16 MB */
static int mb100(uint32_t kb) { return (int)(kb * 100u / 1024u); }   /* hundredths of a MB */
static void memory_draw(const page_t *p, int x, int r) {
    const mw_sink_t *s = p->s;
    const int MEM_TOP_Y = md_panel ? PANEL_FOOT_RULE - 50 : MEM_TOP;   /* the panel: the block sits above the hints */
    const menu_memory_t *mem = &menu_memory;
    s->text(s->user, MW_FONT_SMALL, x, MEM_TOP_Y, "MEMORY", MW_ACCENT, 100);
    if (!mem->vram_pool_kb || !mem->ram_free_kb) { s->text(s->user, MW_FONT_SMALL, x, MEM_TOP_Y + 22, "After a level loads", MW_MUTE, 100); return; }
    mw_text_right(s, MW_FONT_SMALL, r, MEM_TOP_Y, p->info->resident ? "THIS LEVEL" : "LAST LEVEL", MW_MUTE, 100);
    const uint32_t ram_free = mem->ram_free_kb < MEM_RAM_KB ? mem->ram_free_kb : MEM_RAM_KB, vram_free = mem->vram_free_kb < mem->vram_pool_kb ? mem->vram_free_kb : mem->vram_pool_kb;
    memory_meter(s, x, r, MEM_TOP_Y + 22, "SYSTEM", mb100(MEM_RAM_KB - ram_free), mb100(MEM_RAM_KB));
    memory_meter(s, x, r, MEM_TOP_Y + 42, "VIDEO", mb100(mem->vram_pool_kb - vram_free), mb100(mem->vram_pool_kb));
}

/* The difficulty badge (menu_draw.h): Halo CE's icon for `icon` at the top right of the card, right aligned to its edge, beside the SELECTED tag and above the
 * value; without the hook (or icons) four small squares, lit up to the level, at the top of that place. */
#define BADGE_GAP 8   /* between the badge and the name's lines */
static menu_draw_icon_fn icon_hook;
void menu_draw_set_icon_hook(menu_draw_icon_fn hook) { icon_hook = hook; }
static void badge_draw(const page_t *p, unsigned icon) {
    if (icon >= MENU_ICONS) icon = MENU_ICON_LEGENDARY;
    if (icon_hook && icon_hook(p->s, icon, CARD_R - MENU_ICON_W, p->card_top + 6)) return;
    for (int i = 0; i < MENU_ICONS; i++) p->s->rect(p->s->user, CARD_R - MENU_ICONS * 16 + i * 16 + 2, p->card_top + 8, 12, 12, i <= (int)icon ? MW_ACCENT : 0x99324858u);
}

/* a panel page's colour chip or icon: at the header's right end, where the card's corner was (a page with a link indicator never carries one) */
#define PANEL_DECO_X (PANEL_VALUE_R - 44)
#define PANEL_DECO_Y 116
#define DECO_X() (md_panel ? PANEL_DECO_X : CARD_R - 44)
#define DECO_Y(p) (md_panel ? PANEL_DECO_Y : (p)->card_top + 8)

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* An extra block of short lines split at '\n' (the Xbox search's addresses, Gouache 11-05): each line whole on its own, or none when they do not all fit above bottom
 * (the note keeps the count). Any other extra wraps as before. */
static int card_extra_lines(const mw_sink_t *s, int x, int y, const char *text, int w, int lead, int bottom) {
    if (!strchr(text, '\n')) return mw_wrap_fit(s, MW_FONT_SMALL, x, y, text, MW_WHITE, w, lead, bottom, 100, 70);
    int n = 1;
    for (const char *c = text; *c; c++) n += *c == '\n';
    if (y + (n - 1) * lead > bottom) return 0;
    for (int i = 0; i < n; i++) {
        const char *e = strchr(text, '\n');
        char line[24];
        size_t len = e ? (size_t)(e - text) : strlen(text);
        if (len >= sizeof line) len = sizeof line - 1;
        dce_memcpy(line, text, len); line[len] = 0;
        mw_text_fit(s, MW_FONT_SMALL, x, y + i * lead, line, MW_WHITE, w, 100, 70, 0);
        text = e ? e + 1 : text;
    }
    return n * lead;
}
#define CARD_EXTRA(s, x, y, t, w, lead, bottom) card_extra_lines(s, x, y, t, w, lead, bottom)
#else
#define CARD_EXTRA(s, x, y, t, w, lead, bottom) mw_wrap_fit(s, MW_FONT_SMALL, x, y, t, MW_WHITE, w, lead, bottom, 100, 70)
#endif
/* #305: an extra whose '\n' lines (the objective's bullets) each wrap by words at the width, one after the other, ALL under one scale (as mw_wrap_fit: shrink from 100 % to 70 %
 * until the last line's baseline is at or above bottom; at the floor the lines that do not fit are cut, never drawn past bottom). Returns the height drawn. */
static int card_extra_wrapped(const mw_sink_t *s, int x, int y, const char *text, int w, int lead, int bottom) {
    char seg[160];
    int p = 100, pitch = lead, n;
    for (;; p -= 5) {
        if (p < 70) p = 70;
        pitch = lead * p / 100;
        if (pitch < mw_cap_height(MW_FONT_SMALL, p) + 3) pitch = mw_cap_height(MW_FONT_SMALL, p) + 3;
        n = 0;
        for (const char *t = text; *t;) {
            const char *e = strchr(t, '\n');
            size_t len = e ? (size_t)(e - t) : strlen(t);
            if (len >= sizeof seg) len = sizeof seg - 1;
            dce_memcpy(seg, t, len); seg[len] = 0;
            if (len) n += mw_wrap_lines(s, MW_FONT_SMALL, seg, w, p);
            t = e ? e + 1 : t + strlen(t);
        }
        if (y + (n - 1) * pitch <= bottom || p == 70) break;
    }
    int row = 0;
    for (const char *t = text; *t;) {
        const char *e = strchr(t, '\n');
        size_t len = e ? (size_t)(e - t) : strlen(t);
        if (len >= sizeof seg) len = sizeof seg - 1;
        dce_memcpy(seg, t, len); seg[len] = 0;
        const int room = (bottom - y) / pitch + 1 - row;   /* lines left above bottom */
        if (len && room > 0) row += mw_wrap(s, MW_FONT_SMALL, x, y + row * pitch, seg, MW_WHITE, w, pitch, room, p);
        t = e ? e + 1 : t + strlen(t);
    }
    return row * pitch;
}
#define CARD_EXTRA_OF(c, s, x, y, t, w, lead, bottom) ((c)->extra_lines ? card_extra_wrapped(s, x, y, t, w, lead, bottom) : CARD_EXTRA(s, x, y, t, w, lead, bottom))
/* A card's status line (Gouache 11-05): never smaller, never "...". At the normal small size on one line; when it does not fit, a second line below it (`lead` lower) if that
 * baseline is at or above `bottom`; when two lines do not fit, the message is cut at a word and the first words (the count of SUPPLY) stay. Returns the lines drawn. */
static int status_lines(const mw_sink_t *s, int x, int base, const char *text, uint32_t argb, int w, int lead, int bottom) {
    const int room = base + lead <= bottom ? 2 : 1;
    return mw_wrap(s, MW_FONT_SMALL, x, base, text, argb, w, lead, room, 100);
}

/* #199 the FILTER note card (Gouache's spec, both themes): the dark card at 0.92, one 2 px rule on the left in the theme's line colour (FEET FIRST ice, DOSSIER paper),
 * the name in the row font, what changes in the note font, `A OK` dim at its right; a line too long for the card splits at its full stop (the hint goes up beside the name).
 * Returns the height it took. */
static int pop_card(const mw_sink_t *s, int x, int y, int w, const char *name, const char *line, unsigned alpha, int panel) {
    const uint32_t a = alpha > 255u ? 255u : alpha, fa = a << 24 | 0x00ffffffu;
    const int hint_w = mw_chip_width(s, MW_BTN_A) + 6 + tw(s, MW_FONT_SMALL, "OK", 100), full = w - 24, width = tw(s, MW_FONT_SMALL, line, 100);
    const char *stop = strstr(line, ". ");
    const int up = width > full - hint_w - 12, split = width > full && stop;   /* up: the hint beside the name, the line its whole width */
    char first[80];
    lang_snprintf(first, sizeof first, "%.*s", split ? (int)(stop - line) + 1 : (int)strlen(line), line);
    const int top = panel ? 16 : 24, lead = panel ? 15 : 20, h = top + (split ? 2 : 1) * lead + (panel ? 8 : 12);   /* the panel: inside the note's three lines, above MEMORY */
    mw_layer(s, 1);
    s->rect(s->user, x, y, w, h, ((MW_POP_ALPHA * a / 255u) << 24) | MW_POP_RGB);
    s->rect(s->user, x, y, 2, h, (mw_theme->rules ? MW_ACCENT : mw_theme->tick) & fa);
    s->text(s->user, MW_FONT_ITEM, x + 12, y + top, name, MW_WHITE & fa, MD_ROW_SCALE);
    mw_text_fit(s, MW_FONT_SMALL, x + 12, y + top + lead, first, MW_BODY & fa, up ? full : full - hint_w - 12, 100, 70, 0);
    if (split) mw_text_fit(s, MW_FONT_SMALL, x + 12, y + top + 2 * lead, stop + 2, MW_BODY & fa, full, 100, 70, 0);
    if (a == 255u) {   /* the hint at full fade only: the chip has its own colours */
        const int hy = up ? y + top : y + top + lead, hx = x + w - 12 - hint_w;
        mw_chip(s, MW_BTN_A, hx, hy);
        s->text(s->user, MW_FONT_SMALL, hx + mw_chip_width(s, MW_BTN_A) + 6, hy, "OK", MW_MUTE, 100);
    }
    mw_layer(s, 0);
    return h;
}

/* the card: SELECTED tag, name, the value large (chevrons when LEFT / RIGHT change it), the options as a row of chips, a rule, the note */
static void card_draw(const page_t *p, const card_t *c) {
    const mw_sink_t *s = p->s;
    if (md_panel) {   /* the panel keeps the note (2 lines at most, under a hairline), the OBJECTIVE under the rows, a warning where the second note line goes */
        if (md_panel == PANEL_MAIN) return;
        if (c->badge > 0 && !c->badge_slate) {   /* a contract's difficulty: Halo CE's icon (or the four squares) at the header's right end, in the version's place */
            const unsigned icon = (unsigned)c->badge - 1u < MENU_ICONS ? (unsigned)c->badge - 1u : MENU_ICON_LEGENDARY;
            if (!icon_hook || !icon_hook(s, icon, PANEL_VALUE_R - MENU_ICON_W, 114))
                for (int i = 0; i < MENU_ICONS; i++) s->rect(s->user, PANEL_VALUE_R - MENU_ICONS * 16 + i * 16 + 2, 118, 12, 12, i <= (int)icon ? MW_ACCENT : 0x99324858u);
            md_net_shown = 1;
        }
        if (c->badge > 0 && c->badge_slate) {   /* the hardest difficulty beaten, a word at the header's right end */
            static const char *const best[MENU_ICONS] = { "BEST EASY", "BEST NORMAL", "BEST HEROIC", "BEST LEGENDARY" };
            mw_text_right(s, MW_FONT_SMALL, PANEL_VALUE_R, 112 + 22, best[(c->badge - 1) % MENU_ICONS], MW_MUTE, 100);
            md_net_shown = 1;   /* it takes the version's place on this page */
        }
        const int long_note = c->note_bottom && c->note && c->note[0] && mw_wrap_lines(s, MW_FONT_SMALL, c->note, PANEL_VALUE_R - PANEL_TEXT_X, 100) > PANEL_NOTE_LINES;
        const int rule = md_rows_end + 4, base = rule + 18 - (long_note ? 4 : 0), warn = c->status && c->status[0];   /* the ROCKFORT notes (4 / 5 lines) 4 px higher: 16 px clear over MEMORY (Gouache 2026-12-01) */
        s->rect(s->user, 0, rule, PANEL_PAGE_W, 1, mw_theme->hair);
        const int has_dim = c->note_dim && c->note_dim[0], lines_cap = PANEL_NOTE_LINES + (has_dim ? PANEL_DIM_LINES : 0);   /* a ledger run gets its own lines (5 in all) */
        if (c->pop_name && c->pop_alpha) { pop_card(s, 0, rule + 2, PANEL_PAGE_W, c->pop_name, c->pop_line, c->pop_alpha, 1); return; }   /* #199: in the note's place */
        const int tag_h = CARD_TAG(c) ? 14 : 0;   /* #493: the tag takes the note's first line; the note keeps the same last line (2 lines, then it shrinks) */
        if (tag_h) s->text(s->user, MW_FONT_SMALL, PANEL_TEXT_X, base, CARD_TAG(c), LOBBY_TAG_RGB, 100);
        const int widow_n = !has_dim && c->note_bottom && c->note && c->note[0] && base + (mw_wrap_lines(s, MW_FONT_SMALL, c->note, PANEL_VALUE_R - PANEL_TEXT_X, 100) - 1) * 14 <= c->note_bottom
                          ? mw_wrap_widow(s, MW_FONT_SMALL, PANEL_TEXT_X, base, c->note, MW_BODY, PANEL_VALUE_R - PANEL_TEXT_X, 14, 100) : 0;   /* full size, no one-word last line (Gouache) */
        const int note_h0 = widow_n ? widow_n * 14 : has_dim ? mw_wrap_fit2(s, MW_FONT_SMALL, PANEL_TEXT_X, base, c->note, MW_BODY, c->note_dim, MW_MUTE, PANEL_VALUE_R - PANEL_TEXT_X, 14, base + (lines_cap - 1) * 14, 100, 70)
                         : c->note && c->note[0] ? mw_wrap_fit(s, MW_FONT_SMALL, PANEL_TEXT_X, base + tag_h, c->note, MW_BODY, PANEL_VALUE_R - PANEL_TEXT_X, 14,
                                                               c->note_bottom > base + (PANEL_NOTE_LINES - 1) * 14 ? c->note_bottom : base + (PANEL_NOTE_LINES - 1) * 14, 100, 70) : 0;
        const int note_h = note_h0 + tag_h;
        const int status_n = warn ? status_lines(s, PANEL_TEXT_X, base + note_h + 2, c->status, c->status_colour ? c->status_colour : MW_MUTE, PANEL_VALUE_R - PANEL_TEXT_X, 14, PANEL_FOOT_RULE - 8) : 0;
        const int used = note_h + (warn ? 20 + (status_n - 1) * 14 : 8), fixed = lines_cap * 14 + 8;   /* #48: three note lines are reserved, so the OBJECTIVE sits at one place whatever the note says */
        const int ey = base + (used > fixed ? used : fixed) + 14;
        if (c->extra && c->extra[0] && ey + 16 + 14 <= PANEL_FOOT_RULE - 4) {   /* no room under a full list: the block goes (the note and the footer keep theirs) */
            const int y = ey;
            mw_text_fit(s, MW_FONT_SMALL, PANEL_TEXT_X, y, c->extra_title ? c->extra_title : "", MW_MUTE, PANEL_VALUE_R - PANEL_TEXT_X, 100, 70, 0);   /* the longest title (the adapter warning) fits the column */
            CARD_EXTRA_OF(c, s, PANEL_TEXT_X, y + 16, c->extra, PANEL_VALUE_R - PANEL_TEXT_X, 14, PANEL_FOOT_RULE - 8);
        }
        return;
    }
    const int top = p->card_top;
       /* the pips are approximate: said on the tag line, at the right */
    if (c->badge > 0 && !c->badge_slate) badge_draw(p, (unsigned)c->badge - 1u);
    int y = top + 29;   /* no name (the pause, pass 2 G2: the row already says it): the note takes its line */
    if (c->name) {
        const int lines = mw_wrap(s, MW_FONT_ITEM, CARD_X + 1, top + 53, c->name, MW_HEAD, c->badge > 0 && !c->badge_slate ? CARD_W - MENU_ICON_W - BADGE_GAP : CARD_W, 22, 2, MD_ROW_SCALE);
        y = top + 54 + (lines > 0 ? lines - 1 : 0) * 22 + 26;
        if (c->badge > 0 && c->badge_slate && lines == 1) {   /* pass 2 (Gouache, wording render): the word, not squares */
            static const char *const best[MENU_ICONS] = { "BEST EASY", "BEST NORMAL", "BEST HEROIC", "BEST LEGENDARY" };
            s->text(s->user, MW_FONT_SMALL, CARD_X + 1 + tw(s, MW_FONT_ITEM, c->name, MD_ROW_SCALE) + 12, top + 53, best[(c->badge - 1) % MENU_ICONS], MW_MUTE, 100);
        }
    }
    chip_row_t row;
    const int dossier = mw_theme->rules, chips_shown = c->options && c->option_count > 1 && chip_row_fit(s, c->options, c->option_count, &row);   /* fitted first: no chips, the value shows */
    if (c->value && c->value[0] && dossier) {   /* DOSSIER v2: one size; a row with chips shows none (the lit chip is the value: option row, chips, one note) */
        if (!chips_shown) {
            int n = mw_wrap(s, MW_FONT_ITEM, CARD_X, y + 6, c->value, c->value_dim ? MW_FAINT : MW_WHITE, CARD_W, 22, 2, MD_ROW_SCALE);
            y += 12 + 22 * (n > 0 ? n : 1);
        } else y += 4;
    } else if (c->value && c->value[0]) {
        const int big = tw(s, MW_FONT_HEADER, c->value, 100) < CARD_W - 40;
        const mw_font_t font = big ? MW_FONT_HEADER : MW_FONT_ITEM;
        int x = CARD_X;
        if (c->adjustable) {
            if (!(c->ends & MENU_END_FIRST)) mw_chevron_cap(s, CARD_X, font, 100, y + 6, 12, MW_LEFT, MW_ACCENT);
            x += 16;
            if (!(c->ends & MENU_END_LAST)) mw_chevron_cap(s, CARD_R - 8, font, 100, y + 6, 12, MW_RIGHT, MW_ACCENT);
        }
        int n = mw_wrap(s, font, x, y + 6, c->value, c->value_dim ? MW_FAINT : MW_WHITE, CARD_W - 40, 26, 2, 100);
        y += 12 + 26 * (n > 0 ? n : 1);
    } else y += 4;
    if (chips_shown) {   /* a chip per choice in one or two rows; the current one lit */
        const int box = mw_cap_height(MW_FONT_SMALL, row.scale) + 7;
        int x = CARD_X, line = 0;
        for (int i = 0; i < c->option_count; i++) {
            if (i == row.split) { x = CARD_X; line++; }
            const int on = i == c->option_current, top_y = y - 12 + line * (box + 6), w = row.width[i] + 2 * row.pad;
            if (!on) {   /* an outlined paper chip, no grey fill; the current one filled, its name in ink (DOSSIER v2; FEET FIRST pass 2, Gouache) */
                s->rect(s->user, x, top_y, w, 1, MW_ACCENT); s->rect(s->user, x, top_y + box - 1, w, 1, MW_ACCENT);
                s->rect(s->user, x, top_y, 1, box, MW_ACCENT); s->rect(s->user, x + w - 1, top_y, 1, box, MW_ACCENT);
            } else s->rect(s->user, x, top_y, w, box, MW_ACCENT);
            s->text(s->user, MW_FONT_SMALL, x + row.pad, mw_text_centre_y(MW_FONT_SMALL, row.scale, top_y, box), c->options[i], on ? 0xff061020u : MW_ACCENT, row.scale);
            x += row.width[i] + 2 * row.pad + row.gap;
        }
        y += 12 + line * (box + 6);
    } else if (c->slider_max > 0) {   /* a number slider: the track, the filled part, a tick every tenth */
        const int w = CARD_W, h = 8, fill = c->slider_value <= 0 ? 0 : (c->slider_value >= c->slider_max ? w : w * c->slider_value / c->slider_max);
        s->rect(s->user, CARD_X, y - 6, w, h, 0x99324858u);
        if (fill > 0) s->rect(s->user, CARD_X, y - 6, fill, h, MW_ACCENT);
        for (int t = 1; t < 10; t++) s->rect(s->user, CARD_X + w * t / 10, y - 8, 1, h + 4, MW_MUTE);
        y += 14;
    } else y += 2;   /* no chips: the names would not fit two rows of the card even at the smallest (the value line above has the name) */
    y += 18;
    if (c->pop_name && c->pop_alpha) y += pop_card(s, CARD_X - 12, y - 18, CARD_W + 12, c->pop_name, c->pop_line, c->pop_alpha, 0) - 12;   /* #199: in the note's place */
    else if ((c->note && c->note[0]) || (c->note_dim && c->note_dim[0])) {
        const int bottom = c->foot ? c->foot : CARD_BOTTOM, limit = c->extra && c->extra[0] ? bottom - 70 : bottom - 26;
        if (c->note_dim && c->note_dim[0]) y += mw_wrap_fit2(s, MW_FONT_SMALL, CARD_X, y, c->note, MW_BODY, c->note_dim, MW_MUTE, CARD_W, 20, limit, 100, 70) + 6;   /* the order and the ledger one step dimmer, one fit */
        else y += mw_wrap_fit(s, MW_FONT_SMALL, CARD_X, y, c->note, MW_BODY, CARD_W, 20, limit, 100, 70) + 6;   /* the whole note, smaller if it must be */
    }
    if (c->extra && c->extra[0]) {
        if (c->extra_title) { mw_text_fit(s, MW_FONT_SMALL, CARD_X, y + 6, c->extra_title, MW_MUTE, CARD_W, 100, 80, 0); y += 22; }
        y += CARD_EXTRA_OF(c, s, CARD_X, c->extra_title ? y + 6 : y - 6, c->extra, CARD_W, 20, CARD_BOTTOM - 26);
    }
    if (c->status && c->status[0]) status_lines(s, CARD_X, y + 6, c->status, c->status_colour ? c->status_colour : MW_MUTE, CARD_W, 20, CARD_BOTTOM - 6);
}

/* help strip: chips and words, one status line under them (music state), the version at the right. A failed level load is not here: it is the pop-up (menu_draw_load_error). */
static void footer(const page_t *p, const mw_hint_t *hints, int count, const char *plain, int show_version) {
    const mw_sink_t *s = p->s;
    const menu_draw_info_t *info = p->info;
    if (!info->controller) { hints = NULL; count = 0; plain = "CONNECT DREAMCAST CONTROLLER"; }
    if (md_panel) {   /* the hints are the panel's last line */
        if (md_panel == PANEL_MAIN) return;
        char version[40];
        const int version_w = version_text(info, version_which(p->m), version, sizeof(version)) ? tw(s, MW_FONT_SMALL, version, 100) : 0;
        static const char *const words[MW_BTN_COUNT] = { "A", "B", "X", "Y", "L", "R", "START", "UP/DOWN", "LEFT/RIGHT" };
        const int hint_r = PANEL_VALUE_R;
        s->rect(s->user, 0, PANEL_FOOT_RULE, PANEL_PAGE_W, 1, mw_theme->hair);   /* plain dim words, no glyphs: "A SELECT    B BACK" */
        int hx = PANEL_TEXT_X, used = PANEL_TEXT_X;
        const char *shown[8];   /* the word of each hint: the keyboard's key names while the keys are in use (ENTER, ESC, LEFT/RIGHT are longer than A, B) */
        int first = 0, word_gap = 6, hint_gap = 14;
        if (count > 8) count = 8;
        for (int i = 0; i < count; i++) shown[i] = mw_keyboard_keys() ? mw_button_label(hints[i].button) : words[hints[i].button];
        while (mw_keyboard_keys()) {   /* the longer key names: tighter gaps first, then the first hints go, so the last (BACK) stays on the line; the pad's words are laid out as before */
            int wide = 0;
            for (int i = first; i < count; i++) wide += tw(s, MW_FONT_SMALL, shown[i], 100) + word_gap + tw(s, MW_FONT_SMALL, hints[i].label, 100) + (i > first ? hint_gap : 0);
            if (PANEL_TEXT_X + wide <= hint_r || first >= count - 1) break;
            if (word_gap == 6) { word_gap = 4; hint_gap = 8; } else first++;
        }
        for (int i = first; i < count; i++) {
            if (hx + tw(s, MW_FONT_SMALL, shown[i], 100) + word_gap + tw(s, MW_FONT_SMALL, hints[i].label, 100) > hint_r) break;   /* never past the panel: the last hints drop */
            s->text(s->user, MW_FONT_SMALL, hx, PANEL_FOOT_BASE, shown[i], MW_MUTE, 100);
            hx += tw(s, MW_FONT_SMALL, shown[i], 100) + word_gap;
            s->text(s->user, MW_FONT_SMALL, hx, PANEL_FOOT_BASE, hints[i].label, MW_MUTE, 100);
            used = hx += tw(s, MW_FONT_SMALL, hints[i].label, 100);
            hx += hint_gap;
        }
        if (plain) { mw_text_fit(s, MW_FONT_SMALL, PANEL_TEXT_X, PANEL_FOOT_BASE, plain, MW_MUTE, hint_r - PANEL_TEXT_X, 100, 80, 0); used = PANEL_TEXT_X + tw(s, MW_FONT_SMALL, plain, 100); }
        /* the one version rule (Gouache, #44): the footer's right end, 24 px in from the panel edge, the hints' font and slate; 32 px clear of the hints or it is dropped. No header copy. */
        if (version_w && used + FOOT_VERSION_CLEAR <= PANEL_PAGE_W - FOOT_VERSION_MARGIN - version_w)
            mw_text_right(s, MW_FONT_SMALL, PANEL_PAGE_W - FOOT_VERSION_MARGIN, PANEL_FOOT_BASE, version, MW_MUTE, 100);
        return;
    }
    mw_help_strip(s, hints, count, LIST_X, CARD_R, FOOTER_BASE, STRIP_Y, 640);
    if (plain) mw_text_fit(s, MW_FONT_SMALL, LIST_X, FOOTER_BASE, plain, MW_BODY, CARD_R - LIST_X, 100, 80, 0);
    const char *status = !info->music_ready && !info->resident ? "Music unavailable" :   /* resident (pause) menu: the title stream is shut down on purpose (main.c audio_shutdown before a level) */
                          info->music_muted ? "Music muted" : NULL;
    char version[40];
    const int version_w = show_version && version_text(info, VERSION_BOTH, version, sizeof(version)) ? tw(s, MW_FONT_SMALL, version, 100) : 0;   /* the title page: no header has it; both versions */
    if (status) mw_text_right(s, MW_FONT_SMALL, CARD_R - (version_w ? version_w + 12 : 0), FOOTER_BASE, status, MW_FAINT, 100);
    if (version_w) mw_text_right(s, MW_FONT_SMALL, CARD_R, FOOTER_BASE, version, MW_MUTE, 100);
}

static const char *debug_name(int v) { return v == DEBUG_INFO_KOS ? "KOS" : v == DEBUG_INFO_FOGGY ? "FOGGY" : v == 3 ? "ASSETS" : v == 2 ? "VERBOSE" : v ? "SIMPLE" : "OFF"; }
static const char *const on_off[2] = { "OFF", "ON" };
static const char *const debug_options[DEBUG_INFO_TIERS] = { "OFF", "SIMPLE", "VERBOSE", "ASSETS", "FOGGY", "KOS" };
static const char *const difficulty_names[4] = { "EASY", "NORMAL", "HEROIC", "LEGENDARY" };
static const mw_hint_t hints_select[2] = { { MW_BTN_A, "SELECT" }, { MW_BTN_B, "BACK" } };
static const mw_hint_t hints_adjust[2] = { { MW_BTN_LEFTRIGHT, "ADJUST" }, { MW_BTN_B, "BACK" } };
static const mw_hint_t hints_pause[2] = { { MW_BTN_A, "SELECT" }, { MW_BTN_B, "RESUME" } };
static const mw_hint_t hints_choose[3] = { { MW_BTN_UPDOWN, "CHOOSE" }, { MW_BTN_A, "SELECT" }, { MW_BTN_B, "CANCEL" } };
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
static const mw_hint_t hints_back[1] = { { MW_BTN_B, "BACK" } };   /* UI-13: a faint row (the cursor lands, A and LEFT / RIGHT do nothing) */
#endif

/* ---- VIDEO rows: the words of every value, as main.c had them (the hint of a value says what it costs) */
/* Distances are shown in metres: Halo's world unit (wu) is 10 feet = 3.048 m (the cyborg's 0.70 wu standing height is the Chief's 2.13 m). Only the shown number changes. */
static int metres(float wu) { return (int)(wu * 3.048f + 0.5f); }

/* by VIDEO_PRESET_*, CUSTOM last */
static const char *const presets[] = {
    "< PERFORMANCE >", "< BALANCED >", "< FIDELITY >", "< CUSTOM >"
};
static const char *const margins[] = { "< NONE >", "< SMALL >", "< MEDIUM >", "< LARGE >" };
static const char *const crt_filter_names[VIDEO_CRT_COUNT] = { "OFF", "CRT (FLATSCREEN)", "AERIALS", "REC ROOM" };   /* FILTER (#155; Gouache 2026-11-09: DAD'S TV -> AERIALS, GRAMPA'S TV -> REC ROOM) */
/* Value names say what the value does (2026-10-21); the notes say what an option does (2026-10-24) and may name its cost in plain words, never a judgement
 * ("Uses more CPU.", "Loads take more time."; never slow / fast / best / smooth: 2026-11-10, Gouache's table, her row-by-row picks) */
static const char *const levels[] = { "< LOW >", "< MEDIUM >", "< HIGH >", "< SUPER HIGH >" };   /* Halo's own LOD names */
static const char *const object_levels[VIDEO_OBJECT_DETAIL_LEVELS] = { "", "< LOW >", "", "", "", "< DYNAMIC >" };   /* OBJECT DETAIL by stored value (menu.h VIDEO_OBJECT_*): only LOW (1) and DYNAMIC (5) are offered (2026-11-15); a retired value reads DYNAMIC (video_object_sanitize) and never reaches a label */
static const char *const level_notes[VIDEO_OBJECT_DETAIL_LEVELS] = { "",
                                           "Models use their lightest version.",
                                           "", "", "",
                                           "The enemy you aim at is shown in full detail." };   /* Gouache's notes 2026-11-15, one short sentence each */
/* G3g (11-03, Scholar words, Parity order): one word set by cost, OFF LOW MEDIUM HIGH MAX in the menu's order (video_wall_order 0, 4, 1, 2, 3); stored values unchanged */
static const char *const wall_levels[] = { "< OFF >", "< MEDIUM >", "< HIGH >", "< MAX >", "< LOW >" };   /* by stored value (menu.h): 1 chrome, 2 tinted chrome, 3 real map, 4 glass only */
static const char *const wall_notes[] = { "No shine; glass only tinted.",
                                          "Shine on metal walls and glass.",
                                          "Shine on more walls, in each level's own colour.",
                                          "Real reflections in cutscenes; in play it looks as HIGH.",
                                          "Shine on glass only." };
static const char *const vehicle_levels[] = { "< OFF >", "< CHROME, YOURS >", "< REAL, NEAR >", "< REAL, ALL >" };
static const char *const vehicle_notes[] = { "No shine on vehicle bodies.",
                                             "Chrome on the vehicle you ride.",
                                             "Real reflections nearby in cutscenes; chrome on yours in play.",
                                             "Real reflections on every vehicle in cutscenes; chrome on yours in play." };
/* CHARACTER SHINE (menu.h reflection_armour, stored and named as before: HALOCFG byte VIDEO_MORE_AT + 8 is unchanged, F85). It no longer names the Master Chief's armour: his armour glint is always on. What it still sets:
 * the visor, the monitor and the enemies' reflections (off / on, the mesh level), and from FINER up the monitor's eye glow and flare (#102 F-MONITOR-EYE, level.c
 * monitor_eye_capture), docs/GAME_GUIDE.md Video settings. */
static const char *const shine_levels[] = { "< OFF >", "< LIGHT >", "< FINER, FOES TOO >", "< FINEST, FOES TOO >" };
static const char *const shine_short[] = { "OFF", "LIGHT", "FINER", "FINEST" };   /* G3f: the list row's form */
static const char *const shine_notes[] = { "No shine.",
                                           "Light shine, coarse.",
                                           "Finer shine (4x), foes too.",
                                           "Finest shine (16x), foes too." };
/* OBJECT LIGHTING in the menu's order (video_lighting_order; #282, her words SIMPLE and FULL 2026-11-11; the notes are Gouache's 2026-11-10 ROOM and MAX lines) */
static const char *const lighting[VIDEO_LIGHTING_MENU] = { "< ROOM LIGHTS >", "< ROOM + WEAPONS >", "< FULL LIGHTING >" };   /* #437 */
static const char *const lighting_notes[VIDEO_LIGHTING_MENU] = { "Characters take the light of the place they stand in.",
                                                                 "Gunfire and swords also light the walls.",
                                                                 "Lamps and gunfire light characters and walls. Uses more CPU." };

static const char *const video_shape_names[VIDEO_SHAPE_COUNT] = { "4:3", "16:10", "16:9" };

/* One row of a VIDEO tab, by id (menu.h video_row_id_t): its label, its value text ("" for an action row) and the help line under the list. */
static const char *const shadow_names[VIDEO_SHADOW_COUNT] = { "OFF", "", "", "CHAO", "FAIRY", "", "", "",
                                                                "", "ROCKFORT HIGH", "ROCKFORT LOW", "", "WORLD SERIES", "", "", "", "" };   /* by stored value; "" = deprecated (13 / 16 SHADOW MAP LOW / HIGH removed 2026-12-02 and 15 YOKOSUKA: load as ROCKFORT LOW).
                                                                 * CHAO was ITALIAN, ROCKFORT was FOGGY HILL (2026-11-03; identifiers keep the old names) */

static void debug_row_text(const video_t *v, video_row_id_t id, const char **label, char *value, size_t cap, const char **note);   /* below the pages marker */
#define MENU_MAIN_ONLY_NOTE "Change this from the main menu."   /* 2026-11-23 (menu.c menu_pause_locked): the one note on every VIDEO row that needs a load, in a running game; PT / DE / EL / FR / IT / JA / RU rows in src/lang_xx.json */
#define MENU_FOOT_CONES_NOTE "Always foot cones in MULTIPLAYER and FIREFIGHT."   /* 2026-11-30 (docs/EXECUTIVEACTIONS.md): level.c video_live forces VIDEO_SHADOW_FAIRY; PT / RU / DE / FR / IT / EL / JA rows in the lang files */
#define MENU_FX_OFF_NOTE "Not used in MULTIPLAYER and FIREFIGHT."   /* #354 (Gouache's text): the one note on every dim EFFECTS / CAMERA row in a match and in FIREFIGHT; PT / RU rows in src/lang_pt.json / lang_ru.json */
static void video_row_text(const menu_t *m, video_row_id_t id, const char **label, char *value, size_t cap, const char **note) {
    const video_t *v = &m->video;
    int width = video_res_width[v->res_index];
    value[0] = 0;
    switch (id) {
        case VROW_QUALITY:
            *label = "QUALITY";
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
            *note = m->campaign_active ? "Sets all but resolution and AGE. In a match: 100% distance."   /* F15.d: level.c video_apply_options; Gouache + Scholar 11-03 */
                                       : "Sets every tab, AGE aside. In a match: 100% distance.";
#else
            *note = m->campaign_active ? "Sets every option but resolution and AGE."
                                       : "Sets every tab at once, AGE aside. Change one and it reads CUSTOM.";
#endif
            lang_snprintf(value, cap, "%s", presets[video_preset_match(v, VIDEO_MATCH_RUNNING(m))]); break;
        case VROW_WIDESCREEN:
            *label = "SCREEN SHAPE";
            *note = v->res_index == VIDEO_RES_WIDE ? "Set the TV to stretch. No 4:3 at 768x480."
                                                   : "Match your TV. Widescreen: set the TV to stretch.";
            lang_snprintf(value, cap, "%s", video_shape_names[v->widescreen >= 0 && v->widescreen < VIDEO_SHAPE_COUNT ? v->widescreen : 0]); break;
        case VROW_RESOLUTION:   /* the video mode of levels and cutscenes (level.c level_pvr_start); menus always run at 640x480 */
            *label = "RESOLUTION";
            if (video_res_locked(v)) { *note = "320x240 with REC ROOM. Next load."; lang_snprintf(value, cap, "320x240"); break; }   /* #199: greyed, the stored value kept */
            if (m->campaign_active) { *note = MENU_MAIN_ONLY_NOTE; lang_snprintf(value, cap, "%dx%d", width, video_res_height[v->res_index]); break; }
            *note = v->res_index == VIDEO_RES_WIDE ? "Experimental wide picture. May blank the screen. Next load."
                  : width >= 640 ? "640x480: sharp. RIGHT tests 768x480 (experimental, back after 10 s). Applies on the next load."
                                 : "320x240: softer picture. Applies on the next load.";
            lang_snprintf(value, cap, "< %dx%d >", width, video_res_height[v->res_index]); break;
        case VROW_CAMPAIGN_FOV:
            *label = "FIELD OF VIEW";
            *note = "View width, 40 to 90 degrees. Cutscenes unchanged.";
            lang_snprintf(value, cap, "< %d DEG >", v->campaign_fov); break;
        case VROW_FRAME_RATE:
            *label = "FRAME RATE";
            *note = v->frame_rate == VIDEO_FPS_UNCAPPED ? "Up to 60 frames a second. Camera and aim feel lighter."
                                                         : "A steady 30 frames a second.";
            lang_snprintf(value, cap, "< %s >", v->frame_rate == VIDEO_FPS_UNCAPPED ? "UNCAPPED" : "30 CAP"); break;
        case VROW_HUD_MARGIN:
            *label = "HUD MARGIN"; *note = "Keeps the HUD off the screen edges.";
            lang_snprintf(value, cap, "%s", margins[v->hud_margin]); break;
        case VROW_HUD_SIZE:
            *label = "HUD SIZE"; *note = "Makes the shield bar, ammo and messages bigger.";
            lang_snprintf(value, cap, "< %d %% >", 100 + 25 * v->hud_size); break;
        case VROW_FILTER:   /* #155: a picture look, no preset sets it; the drawing is level.c's (Cortana) */
            *label = "FILTER";
            *note = v->crt_filter == VIDEO_CRT_FLAT ? "An old flat TV: fine lines, shimmering colour dots, a soft glow."
                  : v->crt_filter == VIDEO_CRT_TV ? "Teleport back to the year 2001, slam sugary beverages and crunchy snacks."
                  : v->crt_filter == VIDEO_CRT_GRAMPA ? "Wood paneling, a haze of smoke, a tube older than the couch."
                  : "A clean picture.";
            lang_snprintf(value, cap, "< %s >", crt_filter_names[v->crt_filter >= 0 && v->crt_filter < VIDEO_CRT_COUNT ? v->crt_filter : VIDEO_CRT_OFF]); break;
        case VROW_DEFAULTS:
            *label = "RESTORE DEFAULTS"; *note = "Every video option back to Balanced."; break;
        case VROW_DRAW_DISTANCE:
            *label = "DRAW DISTANCE"; *note = "How far the world is drawn. Fog hides the edge.";
            if (video_draw_dynamic(v->draw_distance)) {
                static char dyn_note[144];   /* level.c dd_frame, dyndist.h: after OBJECT DETAIL DYNAMIC, this, then the detail maps; 50% floor in a vehicle (dyndist_mode) */
                const int strong = v->draw_distance == VIDEO_DRAW_DYNAMIC_STRONG;
                const char *const base = strong ? "Holds 30 frames a second: 30 to 90%; 50% in a vehicle." : "Holds 30 frames a second: 50 to 90%.";
                if (menu_dyndist_live_pct > 0) lang_snprintf(dyn_note, sizeof(dyn_note), "%s Now %d%%.", base, menu_dyndist_live_pct);
                else lang_snprintf(dyn_note, sizeof(dyn_note), "%s", base);
                *note = dyn_note;
                lang_snprintf(value, cap, strong ? "< DYNAMIC (STRONG) >" : "< DYNAMIC >"); break;
            }
            lang_snprintf(value, cap, "< %d%% >", video_draw_percent(v->draw_distance)); break;
        case VROW_DETAIL_DISTANCE:
            *label = "DETAIL DISTANCE"; *note = "Fine surface detail on walls this close.";
            if (video_detail_distance[v->detail_distance] <= 0.0f) { lang_snprintf(value, cap, "< OFF >"); }
            else { lang_snprintf(value, cap, "< %d m >", metres(video_detail_distance[v->detail_distance])); }
            break;
        case VROW_OBJECT_DISTANCE:   /* level.c object_reach: props, vehicles and allied / neutral bipeds fade out here; enemies keep their own rule (#265: the 80 wu fade) */
            *label = "OBJECT DISTANCE"; *note = "Props, vehicles and allies fade past this.";
            if (video_object_distance[v->object_distance] <= 0.0f) { lang_snprintf(value, cap, "< FAR >"); }
            else { lang_snprintf(value, cap, "< %d m >", metres(video_object_distance[v->object_distance])); }
            break;
        case VROW_WEAPON_SHAKE:   /* #173 / #197: menu_t, not video_t; the note says the value */
            *label = "WEAPON SHAKE"; *note = m->weapon_shake ? "Your view kicks with each shot." : "A steady view when you fire.";
            lang_snprintf(value, cap, "%s", m->weapon_shake ? "ON" : "OFF"); break;
#if !(defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER)
#endif
        case VROW_FAR_PROPS:   /* level.c xfar_on: the XFAR far-far trees (cross-quads) and rocks; campaign only, OUTPOST / FIREFIGHT always show them */
            *label = "FAR PROPS"; *note = "Trees and rocks stay to 152 m. OFF: they fade with objects. Next load.";
            lang_snprintf(value, cap, "%s", v->far_props ? "ON" : "OFF"); break;
        case VROW_OBJECT_DETAIL:
            *label = "OBJECT DETAIL"; *note = level_notes[v->object_detail];
            lang_snprintf(value, cap, "%s", object_levels[v->object_detail]); break;
        case VROW_CUTSCENE_DETAIL:
            *label = "CUTSCENE DETAIL"; *note = "The heroes in cutscenes. MEDIUM and up: Cortana glows.";
            lang_snprintf(value, cap, "%s", levels[v->cutscene_detail]); break;
        case VROW_OBJECT_LIGHTING:
            *label = "LIGHTING";   /* Gouache 2026-12-01: the tab already says OBJECTS, and the long values fit at the row size */ *note = lighting_notes[video_lighting_pos(v)];
            lang_snprintf(value, cap, "%s", lighting[video_lighting_pos(v)]); break;
        case VROW_OBJECT_SHADOWS:
            *label = "SHADOWS";
            {   /* names (2026-10-22); a deprecated value (never offered, menu_sanitize moves it) reads as its replacement */
                const char *const *names = shadow_names;
                static const char *const notes[VIDEO_SHADOW_COUNT] = {
                    "No shadows at all.", "", "",
                    "A soft round blob under the 16 nearest characters.",
                    "Foot cones to 61 m, up to 8 a character.",
                    "", "",
                    "",
                    "",
                    "Character torso and limbs receive soft self-shadowing that appear in cutscenes and in-game for the nearest four actors. All characters receive FAIRY shadows in addition.",
                    "Character torso and limbs receive soft self-shadowing that appear in cutscenes. All characters receive FAIRY shadows in addition.",
                    "",
                    "Body-shaped blue-grey shadows. Next load. Used with permission by John" MW_HARD_SPACE_S "Brooks.",   /* the credit's name never splits (menu_layout_test) */
                    "",
                    "",
                    "",
                    "" };   /* 13 / 16 SHADOW MAP LOW / HIGH removed 2026-12-02, 15 YOKOSUKA retired: they load as ROCKFORT LOW */
                const int s = video_shadow_kept[v->object_shadows < 0 ? 0 : v->object_shadows >= VIDEO_SHADOW_COUNT ? VIDEO_SHADOW_COUNT - 1 : v->object_shadows];
                *note = notes[s];
                lang_snprintf(value, cap, "< %s >", names[s]);
            }
            break;
        case VROW_AGE:   /* level.c jig_prepare: Cortana's chest springs, a few vertices a frame; AGE is a general setting, today it drives Cortana's physics; not a QUALITY knob */
            *label = "AGE";
            *note = "The \"Tomonobu Itagaki would be proud\" option.";
            if (v->age <= 0) lang_snprintf(value, cap, "< OFF >"); else lang_snprintf(value, cap, "< %d >", v->age > VIDEO_AGE_MAX ? VIDEO_AGE_MAX : v->age);   /* no option name in a value (Gouache) */
            break;
#if SHADERS_TEST   /* LANG DEV BEGIN: test-image rows, English only (tools/lang_strings.py) */
        case VROW_SHADER_FORCE_DETAIL: {
            static const char *const force[VIDEO_FORCE_DETAIL_VALUES] = { "< OFF >", "< 49 M >", "< 37 M >", "< 27 M >", "< 18 M >", "< 9 M >" };
            *label = "FORCE DETAIL"; *note = "Test image only. Fixes the fine detail range.";
            lang_snprintf(value, cap, "%s", force[v->shader_force_detail < 0 || v->shader_force_detail >= VIDEO_FORCE_DETAIL_VALUES ? 0 : v->shader_force_detail]); break;
        }
        case VROW_SHADER_DETAIL_FADE:
            *label = "DETAIL FADE"; *note = "Test image only. Fine detail fades later.";
            lang_snprintf(value, cap, "%s", v->shader_detail_fade ? "< 85 % >" : "< 70 % >"); break;
#endif   /* LANG DEV END */
        case VROW_WALL_REFLECTIONS:
            *label = "WALL + GLASS SHINE"; *note = wall_notes[v->reflection_environment];   /* every glass follows this row (menu.h video_wall_glass) */
            lang_snprintf(value, cap, "%s", wall_levels[v->reflection_environment]); break;
        case VROW_REFLECTION_DISTANCE:
            *label = "REFLECTION DISTANCE"; *note = "How far shine reaches. Further when zoomed.";
            lang_snprintf(value, cap, "< %d m >", metres(video_reflection_distance[v->reflection_distance])); break;
        case VROW_VEHICLE_REFLECTIONS:
            *label = "VEHICLE SHINE"; *note = vehicle_notes[v->reflection_vehicles];   /* vehicle glass follows WALL + GLASS SHINE */
            lang_snprintf(value, cap, "%s", vehicle_levels[v->reflection_vehicles]); break;
        case VROW_ARMOUR_REFLECTIONS:
            *label = "CHARACTER SHINE"; *note = shine_notes[v->reflection_armour];
            lang_snprintf(value, cap, "%s", shine_levels[v->reflection_armour]); break;
        case VROW_PARTICLES:
            *label = "PARTICLES";
            *note = v->particles == VIDEO_PARTICLE_XTREME ? "Sparks, smoke and marks at once. Rocket trail 2.4 s."
                  : v->particles == 2 ? "Sparks, smoke and marks at once, with shorter rocket trails."
                  : v->particles == 1 ? "Sparks, smoke and marks at once. Rocket trail 1 s."
                  : "Sparks, smoke and marks at once. Rocket trail 0.5 s.";
            if (v->particles == VIDEO_PARTICLE_XTREME) lang_snprintf(value, cap, "< 256, ALL EMITTERS >");
            else lang_snprintf(value, cap, "< %d >", video_particle_cap[v->particles]);
            break;
        /* LANG DEV BEGIN: the dev tools rows, English only (tools/lang_strings.py) */
        case VROW_TOOL_LOOK_DIAG:   /* #266 b3 (dev images only): aim_look_square's blend, AIM_LOOK_DIAG_K + a step */
            *label = "LOOK DIAGONAL";
            *note = "Stick look speed on a diagonal. 0% before, 100% the original. Not saved.";
            lang_snprintf(value, cap, "< %d%% >", VIDEO_LOOK_DIAG_PCT(v->look_diag));
            break;
        case VROW_TOOL_DETAIL_DEPTH: {   /* #460 (dev images only): the world detail layer's lift over its base pass (level.c detail_depth_layer) */
            static const char *const depth_name[5] = { "NORMAL", "SAME Z", "x4", "x16", "ALWAYS" };
            *label = "DETAIL DEPTH";
            *note = "Detail layer lift. ALWAYS ignores depth. Not saved.";
            lang_snprintf(value, cap, "< %s >", depth_name[v->detail_depth < 5 ? v->detail_depth : 0]);
            break;
        }
        /* LANG DEV END */
#if PVR_FX_SUBSET
        case VROW_BLOOM_ON: *label = "BLOOM (EXP)"; *note = "Experimental glow round bright spots."; lang_snprintf(value, cap, "%s", v->fx_bloom_on == 1 ? "ON" : "OFF"); break;   /* 2026-11-12: On / Off only, the strength is fixed (DEBUG > SH4DER) */
        case VROW_FX_GRAIN:
            *label = "GRAIN";
            *note = "Fine film grain over the picture.";
            lang_snprintf(value, cap, "%s", v->fx_grain == 1 ? "ON" : "OFF");
            break;
        case VROW_GODRAYS_ON: *label = "GODRAYS"; *note = "Streaks of light from the sun."; lang_snprintf(value, cap, "%s", v->fx_rays_on == 1 ? "ON" : "OFF"); break;
        case VROW_DIFFRACTION: *label = "DIFFRACTION"; *note = "Colour fringes on the light streaks. Needs GODRAYS."; lang_snprintf(value, cap, "%s", v->fx_diffraction == 1 ? "ON" : "OFF"); break;   /* 2026-11-20: SH4FTS 0.65 with GODRAYS on; the strength is fixed */
        case VROW_NORMAL_MAPS: *label = "NORMAL MAPS"; *note = "Blended passes that simulate complex surface details when a dynamic light source hits a surface with a normal map. Some props may use lower texture resolution to fit them."; lang_snprintf(value, cap, "%s", v->fx_normal == 1 ? "ON" : "OFF"); break;   /* 2026-11-20: the torch bump pass (F-TORCH-BUMP-B40); its textures load with the level */
#endif
#if PVR_FX_LIVE   /* LANG DEV BEGIN: the SH4DER / LENS rows (dev images only) */
        case VROW_FX_BLOOM: case VROW_FX_RAYS: case VROW_FX_SHAFTS: {   /* #303 (dev images only): the library's frame effects */
            const int s = id == VROW_FX_BLOOM ? v->fx_bloom : id == VROW_FX_RAYS ? v->fx_rays : v->fx_shafts;
            const float lv = id == VROW_FX_BLOOM ? sh4der_fx_bloom_value(s) : id == VROW_FX_RAYS ? sh4der_fx_rays_value(s) : sh4der_fx_shafts_value(s);
            *label = id == VROW_FX_BLOOM ? "BLOOM" : id == VROW_FX_RAYS ? "RAYS" : "SH4FTS";
            *note = id == VROW_FX_BLOOM ? "Glow round bright spots. Uses 17 KB. Not saved."
                  : id == VROW_FX_RAYS ? "Sun streaks. Needs the glow's 17 KB. Not saved."
                  : "Dark shapes cast shade from the sun. Uses 16 KB. Not saved.";
            if (s) lang_snprintf(value, cap, "< %.2f >", (double)lv); else lang_snprintf(value, cap, "< OFF >");
            break;
        }
        case VROW_FX_BOX:   /* #132 (dev images only): where the glow and rays may draw */
            *label = "BOX";
            *note = "Glow and rays only inside a middle box. Not saved.";
            if (v->fx_box) lang_snprintf(value, cap, "< %.2f >", (double)sh4der_fx_box_size(v->fx_box)); else lang_snprintf(value, cap, "< OFF >");
            break;
        case VROW_FX_EDGE:   /* #132 (dev images only) */
            *label = "BOX EDGE";
            *note = "Soft edge for the box. Glow and rays only. Not saved.";
            if (v->fx_edge) lang_snprintf(value, cap, "< %.2f >", (double)sh4der_fx_edge_width(v->fx_edge)); else lang_snprintf(value, cap, "< HARD >");
            break;
        case VROW_FX_COPIES:   /* #132 (dev images only) */
            *label = "RAY COPIES";
            *note = "More copies make longer rays. Not saved.";
            lang_snprintf(value, cap, "< %d >", sh4der_fx_copies(v->fx_copies));
            break;
        case VROW_FX_HALO:   /* #132 (dev images only) */
            *label = "GLOW PASSES";
            *note = "Extra passes add glow only above 1.00. Not saved.";
            lang_snprintf(value, cap, "< %d >", sh4der_fx_halo_passes(v->fx_halo));
            break;
        case VROW_FX_CURVE:   /* #303 (dev images only) */
            *label = "BLOOM CURVE";
            *note = "How the glow starts: straight or squared. Not saved.";
            lang_snprintf(value, cap, "< %s >", v->fx_curve ? "SQUARED" : "STRAIGHT");
            break;
        case VROW_FX_READ:   /* #303 (dev images only): the glow's source, two reads a cell or one */
            *label = "FRAME READ";
            *note = v->fx_read ? "Thin lines may glow. Uses the least CPU. Not saved." : "Two reads a cell. Uses more CPU. Not saved.";   /* F-NOTES-NEUTRAL: the allowed cost words only (test_menu_text_pass) */
            lang_snprintf(value, cap, "< %s >", v->fx_read ? "1 READ" : "2 READS");
            break;
        case VROW_FX_FOG_COLOUR: {   /* #312 (dev images only) */
            static const char *const colours[MENU_FOG_COLOUR_STEPS] = { "DEFAULT", "TAG", "BLACK", "GREY 12%", "GREY 25%", "GREY 50%" };
            *label = "FOG COLOUR";
            *note = "Colour of the distance fog. Not saved.";
            lang_snprintf(value, cap, "< %s >", colours[v->fx_fog_colour < MENU_FOG_COLOUR_STEPS ? v->fx_fog_colour : 0]);
            break;
        }
        case VROW_NM_RANGE: {   /* F-NM-DEBUG-ROWS (dev images only): how far the torch's normal map reaches */
            *label = "RANGE";
            *note = menu_nm_range == MENU_NM_RANGE_ALL ? "No distance cut, no fade. Uses more CPU. Not saved." : "How far the normal map reaches. Not saved.";
            if (menu_nm_range == MENU_NM_RANGE_ALL) lang_snprintf(value, cap, "< 100%% >"); else lang_snprintf(value, cap, "< %d M >", (int)(menu_nm_range_m(menu_nm_range) + 0.5f));
            break;
        }
        case VROW_NM_AREA:
            *label = "AREA";
            *note = "Width of the torch's normal map cone. Not saved.";
            lang_snprintf(value, cap, "< %d%% >", (int)(menu_nm_area_pct(menu_nm_area) + 0.5f));
            break;
        case VROW_NM_FADE:
            *label = "FADE";
            *note = "Share of the cone at full strength. Not saved.";
            lang_snprintf(value, cap, "< %d%% >", (int)(menu_nm_fade_pct(menu_nm_fade) + 0.5f));
            break;
#if TORCH_C_DEBUG
        case VROW_NM_MULTI:   /* F-TORCH-C-DEBUG */
            *label = "NORMAL MAP PASSES";   /* the notes: , the wall at 70 degrees grazing, and the error against all eight passes (Cortana's sheet bump4_shot_adaptive.png, 70 deg wall, stand-in plate, host metric, unmeasured on SH-4; the numbers 0 / 0 / 49.3 / 68.5 % are Cortana's rerun, wall70_rerun.json in her bump4 rerun70 folder, 2026-11-30); OFF is the game's one light pass */
            static const char *const names[MENU_NM_MULTI_STEPS] = { "OFF", "BEST 2" };
            static const char *const notes[MENU_NM_MULTI_STEPS] = {
                "One light pass, as in the game. Next load.",
                "Wall, 70 deg grazing: Nx2, NxNz-. Error vs full 49 %. Next load." };
            const int nm = menu_nm_multi >= 0 && menu_nm_multi < MENU_NM_MULTI_STEPS ? menu_nm_multi : 0;
            *note = notes[nm];
            lang_snprintf(value, cap, "< %s >", names[nm]);
            break;
#endif
        case VROW_NM_LOAD: {   /* last frame: pieces, nodes and list units against the caps */
            static char live[96];
            *label = "LOAD";
            lang_snprintf(live, sizeof live, "Cells %u of %u, nodes %u of %u, units %u of %u. Not saved.", menu_nm_cells, menu_nm_cells_max, menu_nm_nodes, menu_nm_nodes_max, menu_nm_units, menu_nm_units_max);
            *note = live;
            lang_snprintf(value, cap, "%u", menu_nm_units);
            break;
        }
        case VROW_FX_MIP: {   /* #512 (dev images only): one mip bias for the world and the models */
            static const char *const name[MENU_MIP_DEBUG_STEPS] = { "GAME", "SHARP", "SHARPEST", "SOFT" };
            static const char *const say[MENU_MIP_DEBUG_STEPS] = { "Texture blur as the game sets it. Not saved.", "Sharper far textures. Not saved.",
                                                                  "Sharpest: close to no mip maps. Not saved.", "Softer far textures. Not saved." };
            *label = "MIP TEST";
            *note = say[menu_mip_debug >= 0 && menu_mip_debug < MENU_MIP_DEBUG_STEPS ? menu_mip_debug : 0];
            lang_snprintf(value, cap, "< %s >", name[menu_mip_debug >= 0 && menu_mip_debug < MENU_MIP_DEBUG_STEPS ? menu_mip_debug : 0]);
            break;
        }
        case VROW_FX_FOG_DIST: {   /* #312 (dev images only): where the fog turns solid, as a share of DRAW DISTANCE */
            static const uint8_t pct[MENU_FOG_DIST_STEPS] = { 90, 100, 80, 70, 60, 50 };
            *label = "FOG DISTANCE";
            *note = "Where the fog turns solid, % of draw distance. Not saved.";
            lang_snprintf(value, cap, "< %d%% >", pct[v->fx_fog_dist < MENU_FOG_DIST_STEPS ? v->fx_fog_dist : 0]);
            break;
        }
#endif
        case VROW_TOOL_THEATRE:   /* F-THEATRE (dev images only) */
            *label = "PLAY SCENE";
            *note = "LEFT / RIGHT picks a cutscene, A plays it. Writes no save.";
            if (m->campaign_active) lang_snprintf(value, cap, "END THE GAME FIRST");
            else lang_snprintf(value, cap, "< %s >", theatre_scenes[menu_theatre_pick].name);
            break;
        /* LANG DEV END */
        case VROW_VEHICLE_PARTICLES:   /* Halo: DCE DEPARTURE (src/vehicle_fx_density.h): visual only, no gameplay */
            *label = "VEHICLE PARTICLES";
            *note = "Dust, spray, smoke and fire from vehicles.";
            lang_snprintf(value, cap, "< %d%% >", (int)video_vehicle_particle_pct[v->vehicle_particles]); break;
        case VROW_FLASHLIGHT:
            *label = "FLASHLIGHT ON OBJECTS"; *note = v->flash_objects ? "Flashlight also lights characters and props." : "Flashlight lights walls only.";
            lang_snprintf(value, cap, "%s", v->flash_objects ? "ON" : "OFF"); break;
        /* LANG DEV BEGIN: DEBUG INFO, the title code's row */
        case VROW_DEBUG_INFO:
            *label = "DEBUG INFO";
            *note = "Frame rate and timings on screen.";
            lang_snprintf(value, cap, "< %s >", debug_name(m->debug_info)); break;
        /* LANG DEV END */
        case VROW_DEBUG_SHIP_CARDS: case VROW_DEBUG_ALL_CARDS: case VROW_DEBUG_UPFAILS: case VROW_DEBUG_MEMLOG: case VROW_DEBUG_LOGSCREEN: case VROW_DEBUG_LADDER:
        case VROW_DEBUG_KEEPNAMES: case VROW_DEBUG_SERIAL: case VROW_CMP_HIDE: case VROW_CMP_TREES: case VROW_CMP_ROCKS: case VROW_CMP_BALANCED: case VROW_CMP_SPHERE: case VROW_CMP_PERCEPTION: case VROW_CMP_BOULDER_HULLS: case VROW_CMP_REJECT_OFF: case VROW_CMP_KEEP_ON: case VROW_DEBUG_GRENADE_FLEE: case VROW_TOOL_TELEPORT:
        case VROW_TOOL_NEXT: case VROW_TOOL_GOD: case VROW_TOOL_FREEZE: case VROW_TOOL_VIS: case VROW_TOOL_LIFT: case VROW_SKULL_GRUNT: case VROW_SKULL_ALL:
        case VROW_FLASH_BEAM: case VROW_FLASH_CORE: case VROW_FLASH_EDGE: case VROW_FLASH_REACH: case VROW_FLASH_AMBER: case VROW_FLASH_POWER: case VROW_LAMP_FILL: case VROW_LAMP_SWEEP:
        case VROW_FLASH_CARVE_START: case VROW_FLASH_CARVE_END:   /* #293 */
        case VROW_DEBUG_ENEMY_CAP: case VROW_DEBUG_ENEMY_FADE:   /* #265 */
        case VROW_DEBUG_TORCH_INT:
        case VROW_DEBUG_AI_MOVE_HZ: case VROW_DEBUG_DETOUR_MEMO: case VROW_DEBUG_AI_UNREACHABLE: case VROW_DEBUG_AI_SWARM: case VROW_DEBUG_AI_DETOUR_BUDGET: case VROW_DEBUG_AI_SKIP_ASYNC: case VROW_DEBUG_BSP_CHUNKS: case VROW_DEBUG_AI_FAST_COLL: case VROW_DEBUG_AI_HENS_EYES:   /* #441 */
        case VROW_DEBUG_CTL_A: case VROW_DEBUG_CTL_B: case VROW_DEBUG_CTL_C: case VROW_DEBUG_CTL_D: case VROW_DEBUG_CTL_SECOND: case VROW_DEBUG_CTL_SUBS:   /* #442 */
#if SERIAL_VERBOSE
        case VROW_DEBUG_XF_MOVCA:   /* #438 / #436, a PARITYTEST image only */
#endif
#if defined(NET_LOG) && NET_LOG
        case VROW_DEBUG_NET_LOG:
#endif
            debug_row_text(v, id, label, value, cap, note); break;
        case VROW_TEXTURE_FILTER: {   /* 2026-11-27; the row name and the note are Gouache's (final): the values stay English, the note is translated */
            static const char *const filters[VIDEO_TF_COUNT] = { "< OFF >", "< FAKE AF >", "< BILINEAR >" };
            *label = "TEXTURE FILTER"; *note = "Keeps surfaces clear at a slant.";
            lang_snprintf(value, cap, "%s", filters[v->texture_filter < 0 || v->texture_filter >= VIDEO_TF_COUNT ? VIDEO_TF_FAKE_AF : v->texture_filter]); break;
        }
        default:
            *label = ""; *note = ""; break;
    }
    const size_t n = strlen(value);   /* #159 (Gouache): a stepped value at an end hides that chevron, its space kept (font.h FONT_GHOST_*) */
    if (n >= 4 && value[0] == '<' && value[1] == ' ' && value[n - 2] == ' ' && value[n - 1] == '>') {
        const unsigned ends = menu_video_row_ends(m, id);
        if (ends & MENU_END_FIRST) value[0] = FONT_GHOST_LT;
        if (ends & MENU_END_LAST) value[n - 1] = FONT_GHOST_GT;
    }
}


/* ---- pages */
/* LANG DEV BEGIN: debug_row_text, English only (tools/lang_strings.py) */
/* The DEBUG, COMPARE and TOOLS rows (dev images only, menu_dev_image): engineering text for the testers (memory words allowed here, not in the player rows). */
static void debug_row_text(const video_t *v, video_row_id_t id, const char **label, char *value, size_t cap, const char **note) {
    switch (id) {
#if SERIAL_VERBOSE
        case VROW_DEBUG_XF_MOVCA:   /* #438 / #436 (Lead GO 2026-12-02, her photo protocol): level.c XF_LINE_PARTIAL, this session only */
            *label = "FAST CACHE WRITES";
            *note = "OFF is slower; a lock that stays with OFF is not this.";
            lang_snprintf(value, cap, "%s", xf_movca ? "ON" : "OFF"); break;
#endif
#if defined(NET_LOG) && NET_LOG
        case VROW_DEBUG_NET_LOG: {
            static const char *const states[BBALOG_STATES] = {
                "OFF", "ON", "NO ADAPTER", "DCLOAD", "BUSY"
            };
            *label = "NET LOG";
            *note = "Sends the log over the network. Uses 115 KB.";
            lang_snprintf(value, cap, "%s", states[bbalog_state()]);
            break;
        }
#endif
        case VROW_DEBUG_SHIP_CARDS:   /* level.c debug_ship_cards (dev images only) */
            *label = "DISABLE VEHICLE CARDS";
            *note = "Banshee, Ghost, Wraith and dropship draw their simplest model far away. Applies on the next load.";
            lang_snprintf(value, cap, "%s", v->debug_ship_cards ? "ON" : "OFF"); break;
        case VROW_DEBUG_ALL_CARDS:
            *label = "DISABLE ALL CARDS";
            *note = "No flat pictures: things draw their model up close and vanish where the picture was. Applies on the next load.";
            lang_snprintf(value, cap, "%s", v->debug_all_cards ? "ON" : "OFF"); break;
        case VROW_DEBUG_MEMLOG:
            *label = "MEMORY LOG";
            *note = "Screen of free memory per load phase, failed sounds and freed tag names. Next load fills it.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_MEMLOG ? "ON" : "OFF"); break;
        case VROW_DEBUG_LOGSCREEN:
            *label = "LOG ON SCREEN";
            *note = "The last 100 serial log lines on screen, a page at a time, for screenshots.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_LOGSCREEN ? "ON" : "OFF"); break;
        case VROW_DEBUG_LADDER: {
            static const char *const steps[MENU_DBG_LADDER_STEPS] = { "< OFF >", "< L1 >", "< L1+L2 >", "< L1+L2+L4 >" };
            *label = "FORCE RAM LADDER";
            *note = "Forces the tight-map steps (L1, L2, L4) on any map. Applies on the next load.";
            lang_snprintf(value, cap, "%s", steps[v->debug_ladder < 0 ? 0 : v->debug_ladder >= MENU_DBG_LADDER_STEPS ? MENU_DBG_LADDER_STEPS - 1 : v->debug_ladder]); break;
        }
        case VROW_DEBUG_KEEPNAMES:
            *label = "KEEP TAG NAMES";
            *note = "Keeps map file names loaded, so each log line names its file. Applies on the next load.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_KEEPNAMES ? "ON" : "OFF"); break;
        case VROW_DEBUG_SERIAL:
            *label = "SERIAL LOG";
            *note = "What goes out the cable; more rows, slower game. Next load.";
            {   static const char *const tier_name[] = { "OFF", "ERRORS", "FULL", "FLOOD" };   /* F-SERIAL-OFF: the boot tier is SERIAL_BOOT (OFF) */
                lang_snprintf(value, cap, "%s", tier_name[serial_menu_tier(v->debug_serial)]); }
            break;
        case VROW_CMP_HIDE:
            *label = "ENEMY HIDE/SLEEP OFF";
            *note = "Enemies past 244 m drawn and targetable again; far ones keep thinking. Applies at once.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_HIDE_OFF ? "ON" : "OFF"); break;
        case VROW_CMP_TREES:
            *label = "CROSS-QUADS OFF";
            *note = "Far trees past the object distance are not drawn as crossed pictures. At once.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_QUADS_OFF ? "ON" : "OFF"); break;
        case VROW_CMP_ROCKS:
            *label = "FAR ROCKS OFF";
            *note = "Far rocks and small props past the object distance are not drawn. At once.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_ROCKS_OFF ? "ON" : "OFF"); break;
        case VROW_CMP_BALANCED:
            *label = "BALANCED NEAR/FAR OFF";
            *note = "At Balanced every enemy gets the sharper model again, not just the aimed and nearest ones. At once.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_BALANCED_OFF ? "ON" : "OFF"); break;
        case VROW_CMP_SPHERE:
            *label = "SPHERE CAP OFF";
            *note = "Real reflection maps on walls, glass and vehicles in play, as the setting says. On resume.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_SPHERE_OFF ? "ON" : "OFF"); break;
        case VROW_CMP_REJECT_OFF:
            *label = "SURFACE REJECT OFF";
            *note = "Collision tests every nearby surface in full. Same result, uses more CPU. At once.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_REJECT_OFF ? "ON" : "OFF"); break;
        case VROW_FLASH_CORE: case VROW_FLASH_EDGE: case VROW_FLASH_REACH: case VROW_FLASH_AMBER: case VROW_FLASH_POWER: case VROW_LAMP_FILL: case VROW_LAMP_SWEEP: {   /* F-FLASH-TUNE and the two lamp rows (flashlight_tune.h): this session only */
            static const char *const names[FLT_ROWS] = { "FLASHLIGHT CORE", "FLASHLIGHT EDGE", "FLASHLIGHT REACH", "FLASHLIGHT AMBER", "FLASHLIGHT POWER", "LAMP FILL", "LAMP SWEEP" };
            static const char *const notes[FLT_ROWS] = { "Full strength this far off the aim. Not saved.", "The light ends this far off the aim. Not saved.", "How far the light carries. Not saved.",
                                                         "Warmth of the light. 0% is white. Not saved.", "How strong the light is. Not saved.",
                                                         "Soft light lamps add to characters. Not saved.", "How hard a turning lamp's beam sweeps. Not saved." };
            const int r = (int)id - VROW_FLASH_CORE, n = flt_value(r, v->flash_tune[r]);
            *label = names[r];
            *note = notes[r];
            if (r == FLT_REACH) lang_snprintf(value, cap, "< %d M >", (int)((float)n * FLT_METRES_PER_WU + 0.5f));
            else lang_snprintf(value, cap, r <= FLT_EDGE ? "< %d DEG >" : "< %d%% >", n);
            break;
        }
        case VROW_DEBUG_ENEMY_CAP: {   /* #265 (dev images): the most idle enemies the distance fade draws */
            const int n = menu_enemy_cap_value();
            *label = "FAR ENEMY CAP";
            *note = "Most idle enemies drawn, furthest go first. Not saved.";
            if (n) lang_snprintf(value, cap, "< %d >", n); else lang_snprintf(value, cap, "< OFF >");
            break;
        }
        case VROW_DEBUG_ENEMY_FADE: {   /* #265: where an idle enemy starts to fade in (wu; metres x 3.048) */
            const float wu = menu_enemy_fade_wu();
            *label = "ENEMY FADE START";
            *note = "Idle enemies fade in from this distance. Not saved.";
            lang_snprintf(value, cap, "< %d M >", (int)(wu * 3.048f + 0.5f));
            break;
        }
        case VROW_FLASH_CARVE_START: case VROW_FLASH_CARVE_END: {   /* #293 (dev images): the note is the live read-out where the player stands */
            static char live[64];
            const float n = id == VROW_FLASH_CARVE_START ? menu_carve_start_value() : menu_carve_end_value();
            *label = id == VROW_FLASH_CARVE_START ? "CARVE START" : "CARVE END";
            lang_snprintf(live, sizeof live, "Light here %d%%. Dark outside the spot %d%%. Not saved.", menu_carve_lum_pct, menu_carve_share_pct);
            *note = live;
            lang_snprintf(value, cap, "< %d%% >", (int)(n * 100.0f + 0.5f));
            break;
        }
        case VROW_FLASH_BEAM: {
            static const char *const beams[FLT_BEAMS + 1] = { "< CUSTOM >", "< XBOX >", "< SPOT A >", "< SPOT C >", "< SPOT B >" };
            *label = "FLASHLIGHT BEAM";
            *note = "Four ready shapes, wide to tight. Not saved.";
            lang_snprintf(value, cap, "%s", beams[flt_beam_of(v->flash_tune) + 1]);
            break;
        }
        case VROW_DEBUG_AI_MOVE_HZ: {   /* #441 (dev images): the steps a second the enemies walk */
            *label = "AI MOVE HZ";
            *note = "Steps a second enemies walk. Not saved.";
            if (menu_ai_move_hz_tiers()) lang_snprintf(value, cap, "%s", "TIERS");   /* F-AI-RATE-TIER: the last step */
            else lang_snprintf(value, cap, "< %d >", menu_ai_move_hz_value());
            break;
        }
        case VROW_DEBUG_DETOUR_MEMO:   /* #441 */
            *label = "AI DETOUR MEMO";
            *note = "Stuck enemies reuse a way round found nearby. Not saved.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_DETOUR_MEMO ? "OFF" : "ON"); break;   /* ON by default (2026-12-05): the bit set = OFF */
        case VROW_DEBUG_AI_UNREACHABLE:   /* #441 */
            *label = "AI UNREACHABLE";
            *note = "Enemies drop firing spots they cannot reach. Not saved.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_AI_UNREACHABLE ? "OFF" : "ON"); break;   /* ON by default (2026-12-05): the bit set = OFF */
        case VROW_DEBUG_AI_SWARM:   /* #441 */
            *label = "AI INFECTION SWARM";
            *note = "Infection forms run straight at you. Not saved.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_AI_SWARM ? "OFF" : "ON"); break;   /* ON by default (2026-12-05): the bit set = OFF */
        case VROW_DEBUG_AI_DETOUR_BUDGET:   /* #441 */
            *label = "AI DETOUR BUDGET";
            *note = "Stuck enemies look for a way round one at a time. Not saved.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_AI_DETOUR_BUDGET ? "OFF" : "ON"); break;   /* ON by default (2026-12-05): the bit set = OFF */
        case VROW_DEBUG_CTL_A: case VROW_DEBUG_CTL_B: case VROW_DEBUG_CTL_C: case VROW_DEBUG_CTL_D: {   /* #442 (dev images): a port's main device, live; the note is the whole answer, for a photo */
            static const char *const names[4] = { "CONTROLLER PORT A", "CONTROLLER PORT B", "CONTROLLER PORT C", "CONTROLLER PORT D" };
            static char text[4][96];
            const int p = (int)(id - VROW_DEBUG_CTL_A);
            const menu_ctl_port_t *c = &menu_ctl_port[p];
            *label = names[p];
            if (!c->present) { lang_snprintf(value, cap, "NONE"); *note = "No device on this port."; break; }
            lang_snprintf(value, cap, "%08X", (unsigned)c->caps);
            if (c->controller) lang_snprintf(text[p], sizeof text[p], "%s, B %04X, L %d %d, R %d %d, T %d %d", c->name, (unsigned)(c->buttons & 0xffffu), c->jx, c->jy, c->j2x, c->j2y, c->lt, c->rt);
            else lang_snprintf(text[p], sizeof text[p], "%s, functions %08X", c->name, (unsigned)c->functions);
            *note = text[p];
            break;
        }
        case VROW_DEBUG_CTL_SECOND: {   /* the first controller's verdict: the word, the stick seen to move, the mode, what the game plays */
            static char text[96];
            *label = "SECOND STICK";
            lang_snprintf(value, cap, "%s", menu_ctl_second ? "YES" : "NO");
            lang_snprintf(text, sizeof text, "word %s, seen %d, mode %s", menu_ctl_trusted ? "ok" : "claims all", menu_ctl_seen, controls_second_stick_mode == STICK2_ON ? "ON" : controls_second_stick_mode == STICK2_OFF ? "OFF" : "AUTO");
            *note = text;
            break;
        }
        case VROW_DEBUG_CTL_SUBS: {   /* the function words of the units 1..5 behind each port (a VMU, a rumble pack, a microphone) */
            static char text[96];
            int n = 0, at = 0;
            text[0] = 0;
            for (int p = 0; p < 4; p++)
                for (int k = 0; k < 5; k++) {
                    if (!menu_ctl_port[p].subf[k]) continue;
                    n++;
                    if (at < (int)sizeof(text) - 16) at += lang_snprintf(text + at, sizeof(text) - (size_t)at, "%s%c%d %08X", at ? ", " : "", 'A' + p, k + 1, (unsigned)menu_ctl_port[p].subf[k]);
                }
            *label = "SUB-DEVICES";
            lang_snprintf(value, cap, "%d", n);
            *note = n ? text : "No VMU, rumble pack or microphone answered.";
            break;
        }
        case VROW_DEBUG_AI_SKIP_ASYNC:   /* #441 */
            *label = "AI SKIP ASYNC";
            *note = "Enemies check a shortcut over several ticks. Not saved.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_AI_SKIP_ASYNC ? "OFF" : "ON"); break;   /* ON by default (2026-12-05): the bit set = OFF */
        case VROW_DEBUG_BSP_CHUNKS:   /* F-BSP-CHUNKS */
            *label = "BSP CHUNKS";
            *note = "Loads one half of the first level at a time. Not saved.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_BSP_CHUNKS ? "ON" : "OFF"); break;
        case VROW_DEBUG_AI_FAST_COLL:   /* F-AI-FAST-COLL */
            *label = "AI FAST COLL";
            *note = "Faster enemy collision walk and probes. Not saved.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_AI_FAST_COLL ? "OFF" : "ON"); break;   /* ON by default (2026-12-05): the bit set = OFF */
        case VROW_DEBUG_AI_HENS_EYES:   /* F-AI-HENS-EYES */
            *label = "AI HENS EYES";
            *note = "Enemies look ahead on flat floors. Not saved.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_AI_HENS_EYES ? "OFF" : "ON"); break;   /* ON by default (2026-12-07): the bit set = OFF */
        case VROW_DEBUG_TORCH_INT:
            *label = "TORCH INTENSITY";
            *note = "The torch lights walls as one brightness a vertex. At once.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_TORCH_INT_OFF ? "OFF" : "ON"); break;   /* ON by default (2026-12-13): the bit set = OFF */
        case VROW_DEBUG_GRENADE_FLEE:
            *label = "GRENADE PROBE";
            *note = "Enemies test their run from a grenade with a full walk. At once.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_GRENADE_FLEE ? "ON" : "OFF"); break;
        case VROW_CMP_KEEP_ON:
            *label = "KEEP ACROSS BSP";
            *note = "Next part of a level reuses what it shares. Loads take less time.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_KEEP_ON ? "ON" : "OFF"); break;
        case VROW_CMP_BOULDER_HULLS:
            *label = "BOULDER HULLS";
            *note = "Walking and AI use simple hulls on the four desert boulder types. Shots keep the real rock. At once.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_BOULDER_HULLS ? "ON" : "OFF"); break;
        case VROW_CMP_PERCEPTION:
            *label = "ENEMY EYES FROM TAGS";
            *note = "Enemies see by their own sight range and angle.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_PERCEPTION ? "ON" : "OFF"); break;
        case VROW_TOOL_TELEPORT:
            *label = "TELEPORT TO CLUSTER";
            *note = "LEFT / RIGHT picks a room of this map, A moves you to its middle when you resume.";
#if SERIAL_VERBOSE
            if (menu_debug_control_first >= 0 && menu_debug_pick >= menu_debug_control_first) {   /* level.c debug_teleport_control: the picks past the rooms */
                *note = "A stands you in front of the control when you resume.";
                lang_snprintf(value, cap, "< CONTROL %d OF %d >", menu_debug_pick - menu_debug_control_first + 1, menu_debug_control_count);
                break;
            }
#endif
            if (menu_debug_clusters > 0) lang_snprintf(value, cap, "< %d OF %d%s >", menu_debug_pick + 1, menu_debug_clusters,
                                                  menu_debug_cluster_valid && !menu_debug_cluster_valid(menu_debug_pick) ? " EMPTY" : "");
            else lang_snprintf(value, cap, "IN A LEVEL ONLY");
            break;
        case VROW_TOOL_NEXT:
            *label = "NEXT CLUSTER";
            *note = "A moves you to the middle of the next room of this map, in order, when you resume.";
            if (menu_debug_clusters > 0) lang_snprintf(value, cap, "%d OF %d", menu_debug_pick + 1, menu_debug_clusters);
            else lang_snprintf(value, cap, "IN A LEVEL ONLY");
            break;
        case VROW_TOOL_GOD:
            *label = "GODMODE";
            *note = "You take no damage. At once. Campaign only: never in OUTPOST or FIREFIGHT.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_GOD ? "ON" : "OFF"); break;
        case VROW_TOOL_FREEZE:
            *label = "FREEZE AI";
            *note = "Every character stands still and does not think or shoot. At once.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_FREEZE ? "ON" : "OFF"); break;
        case VROW_TOOL_VIS:
            *label = "SHOW HIDDEN WALLS";
            *note = "Draws the ground and walls that hills and buildings hide. For comparing. At once.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_VIS_OFF ? "ON" : "OFF"); break;
        case VROW_TOOL_LIFT:
            *label = "HIDE GRAV LIFT";
            *note = "Hides the lift beam. At once.";
            lang_snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_LIFT_OFF ? "ON" : "OFF"); break;
        case VROW_TOOL_GIVE_SHIELD:
            *label = "GIVE OVER SHIELD";
            *note = "Gives the over shield on the next frame. Session only.";
            lang_snprintf(value, cap, "%s", "< A >"); break;
        case VROW_TOOL_GIVE_CAMO:
            *label = "GIVE CAMO";
            *note = "Gives active camouflage on the next frame. Session only.";
            lang_snprintf(value, cap, "%s", "< A >"); break;
        case VROW_SKULL_GRUNT:   /* GitHub #33: Gouache + Scholar wording; the value is the skull's own ON / OFF */
            *label = "GRUNT BIRTHDAY PARTY";
            *note = "Grunt headshots burst into confetti and cheers.";
            lang_snprintf(value, cap, "%s", v->skull_party ? "ON" : "OFF"); break;
        case VROW_SKULL_ALL:   /* #473 (dev images; English only like the rest of debug_row_text) */
            *label = "ALL SKULLS";
            *note = "Every skull on. Boom in hand at each start. Achievements on.";
            lang_snprintf(value, cap, "%s", v->skull_all ? "ON" : "OFF"); break;
        case VROW_DEBUG_UPFAILS:
            *label = "UPFAILS";
            *note = "Lists every texture, picture, model and file that failed to load, on screen and in the log.";
            lang_snprintf(value, cap, "%s", v->debug_upfails ? "ON" : "OFF"); break;
        default: *label = ""; *note = ""; break;
    }
}
/* LANG DEV END */

#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
__attribute__((unused)) static const char *const late_names[2] = { "OFF", "ON" };   /* JOIN IN PROGRESS */
#endif
/* Disc 3 rolls the multiplayer credits. */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#define MAIN_CREDITS_LABEL "CREDITS (MP)"
#else
#define MAIN_CREDITS_LABEL "CREDITS"
#endif
static void page_main(page_t *p, const menu_t *m) {
    /* by id (menu.h main_id_t); the order on screen is menu.c menu_main_order */
    static const char *const labels[MAIN_IDS] = {
        "CAMPAIGN",
        "MULTIPLAYER",
        "OUTPOST FIREFIGHT",
        "ONI DATABASE",
        "DISCOGRAPHY",
        "SETTINGS",
        MAIN_CREDITS_LABEL,
        "RECORDINGS",
        "EXTRAS"
    };
    static const char *const notes[MAIN_IDS] = {
        "Choose any level to play.",
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
        "Slayer, Team Slayer, CTF, Oddball, King, Crazy King or Race, up to 7 bots.",   /* both ELFs (F15.exec: the campaign ELF's row hops to the MP ELF) */
#else
        "Slayer or Team Slayer with up to 7 bots.",
#endif
        "Waves of Flood or Covenant in an arena. Alone or with up to 3 bots.",
        "Model viewer: heroes, enemies, vehicles, weapons.",
        "The music player. Albums, or one track at a time.",
        "Controls, video, audio and console.", "The people behind Halo.", "Replay the scenes you have seen.", "Models, music and the cutscenes you have seen."
    };
    (void)notes;   /* UI-11: no note line on MAIN (Gouache 2026-11-04) */
    const int rows = menu_main_rows(m), cursor = m->main_row >= 0 && m->main_row < rows ? m->main_row : 0;   /* a running campaign hides OUTPOST FIREFIGHT, DREAMCAST MAGIC and DISCOGRAPHY */
    int gap = 0;
    for (int i = 0; i < rows; i++) if (menu_main_id(m, i) == MAIN_SETTINGS || menu_main_id(m, i) == MAIN_CREDITS) gap = MAIN_FOOT_GAP;
    md_main_top = PANEL_BOT - 8 - rows * PANEL_PITCH - gap - 8;   /* her morning call 11-05: 8 head, the rows, the foot rows' gap, 8 foot; 6 rows: 300 */
    begin(p, NULL, 0, 0);
    char version[40];
    if (version_text(p->info, VERSION_CAMPAIGN, version, sizeof(version))) mw_text_right(p->s, MW_FONT_SMALL, 624, 428, version, MW_FAINT, 100);   /* dim, under the logo's words (412) */
    int y = p->list_top, foot = 0;
    for (int i = 0; i < rows; i++) {
        const int id = menu_main_id(m, i);
        if (!foot && (id == MAIN_SETTINGS || id == MAIN_CREDITS)) {   /* SETTINGS and CREDITS: foot rows, a pitch + 8 apart, the hairline in the middle (402 under 6 rows) */
            foot = 1;
            p->s->rect(p->s->user, 0, y - PANEL_ROW_OFF + MAIN_FOOT_GAP / 2, PANEL_MAIN_W, 1, mw_theme->hair);
            y += MAIN_FOOT_GAP;
        }
        const list_item_t it = { i == 0 && (p->info->level_paused || p->info->resident) ? "RESUME" : labels[id], NULL, 0, 0 };
        list_row_at(p, y, &it, i == cursor, i);
        y += PANEL_PITCH;
    }
    footer(p, hints_select, 2, NULL, 0);
}

/* EXTRAS (11-04 night, like ODST's): ONI DATABASE, DISCOGRAPHY, THEATRE; the words are Gouache's and Scholar's (MENU_LAYOUT.md "Compact pass REDONE"). THEATRE with no scene seen sits faint. */
static void page_extras(page_t *p, const menu_t *m) {
    static const char *const labels[EXTRAS_ROWS] = { "ONI DATABASE", "DISCOGRAPHY", "THEATRE", "ACHIEVEMENTS", "SKULLS" };
    static const char *const notes[EXTRAS_ROWS] = { "The models, up close.", "The music, track by track.", "Replay the cutscenes you have seen.", "What you have earned.", "Skulls you have found. Switch them on." };
    const int row = m->extras_row < EXTRAS_ROWS ? m->extras_row : 0;
    list_item_t items[EXTRAS_ROWS];
    for (int i = 0; i < EXTRAS_ROWS; i++) items[i] = (list_item_t){ labels[i], NULL, 0, (i == EXTRAS_THEATRE && !m->played) || (i == EXTRAS_ONI && !GALLERY_MODE) || (i == EXTRAS_DISCOG && !DISCOGRAPHY_MODE) ? LIST_DIM : 0 };
    begin(p, "EXTRAS", 0, 0);
    list_rows(p, items, EXTRAS_ROWS, row);
    card_t c = { 0 };
    c.name = labels[row];
    c.note = row == EXTRAS_THEATRE && !m->played ? "No cutscenes seen yet." : notes[row];
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* ACHIEVEMENTS (#23, Gouache's final look, Cortana's values 2026-11-06): the shown rows in bit order, the selected one a theme tick and a white name (NO bar on either theme), an earned one DONE at the right, a locked one faint
 * with the right side EMPTY; the count at the header's right end, the note of the selected row under the list; B BACK. The words are profile_vmu.c's (Gouache's copy). */
static void profile_count_head(const page_t *p, const char *text) {
    mw_text_right(p->s, MW_FONT_SMALL, md_panel ? PANEL_VALUE_R : CARD_R, md_panel ? 134 : 60, text, MW_FAINT, 100);
}
static void page_achievements(page_t *p, const menu_t *m) {
    const unsigned rows = profile_page_rows();
    list_item_t items[PRF_PAGE_ROWS_MAX];
    char heads[2][24];
    const int row = m->ach_row < rows ? m->ach_row : 0;
    for (unsigned i = 0; i < rows; i++) {
        unsigned idx;
        const int kind = profile_page_row(i, &idx);
        if (kind == PRF_ROW_HEAD_OUTPOST || kind == PRF_ROW_HEAD_MP) {   /* #51 a block header: the block's count at its right, never selectable */
            const int mp = kind == PRF_ROW_HEAD_MP;
            lang_snprintf(heads[mp], sizeof(heads[mp]), "%u OF %u", mp ? profile_mp_earned() : profile_outpost_earned(), PRF_PAGE_BLOCK_ROWS);
            items[i] = (list_item_t){ mp ? "MULTIPLAYER" : "OUTPOST", heads[mp], 0, LIST_DIM };
            continue;
        }
        const int done = kind == PRF_ROW_CAMPAIGN ? (profile.p.ach >> idx & 1u) : (profile.p.ach2 >> idx & 1u);
        const char *name = kind == PRF_ROW_CAMPAIGN ? profile_ach_name(idx) : profile_ach2_name(idx);
        items[i] = (list_item_t){ done ? name : "???", done ? "DONE" : NULL, 0, done ? 0 : LIST_DIM };   /* #49: a locked row shows ??? (dim), the note under the list says what it asks; an unlock names it */
    }
    begin(p, "ACHIEVEMENTS", 0, 0);
    char count[24];
    unsigned sel;
    const int skind = profile_page_row((unsigned)row, &sel);
    if (skind == PRF_ROW_OUTPOST || skind == PRF_ROW_HEAD_OUTPOST) lang_snprintf(count, sizeof(count), "%u OF %u", profile_outpost_earned(), PRF_PAGE_BLOCK_ROWS);
    else if (skind == PRF_ROW_MP || skind == PRF_ROW_HEAD_MP) lang_snprintf(count, sizeof(count), "%u OF %u", profile_mp_earned(), PRF_PAGE_BLOCK_ROWS);
    else lang_snprintf(count, sizeof(count), "%u OF %u", profile_earned_count(), profile_shown_count());
    profile_count_head(p, count);
    md_tick_only = 1;
    list_rows(p, items, (int)rows, row);
    md_tick_only = 0;
    card_t c = { 0 };
    c.name = items[row].label;
    c.note = skind == PRF_ROW_CAMPAIGN ? profile_ach_note(sel) : skind == PRF_ROW_OUTPOST || skind == PRF_ROW_MP ? profile_ach2_note(sel) : "";
    card_draw(p, &c);
    static const mw_hint_t hints_back_only[1] = { { MW_BTN_B, "BACK" } };
    footer(p, hints_back_only, 1, NULL, 0);
}

/* SKULLS (#33, player page): the shipped skulls; found = the name and ON / OFF, unfound = ? faint with the right side empty (the cursor skips it); any skull ON says once, faint under the title, that achievements
 * are off (retail MCC, Lead 2026-11-06). The note of the selected found skull sits under the list. */
static void page_skulls(page_t *p, const menu_t *m) {
    static const char *const notes[PRF_SKULLS] = { "Ammo and grenades never run out.", "Grunt headshots burst into confetti and cheers.", "A death restarts the level.", "Grunts, Jackals and Elites take twice as much to kill.",
                                                  "Explosions reach twice as far.", "Dropped weapons hold half their ammo.", "Melee kills drop a plasma grenade that shifts colour." };
    const unsigned rows = profile_skull_rows();
    list_item_t items[PRF_SKULLS + 1];
    const int row = m->skull_row <= rows ? m->skull_row : 0;   /* rows = HEAD START (#473) */
    for (unsigned i = 0; i < rows; i++) {
        const int skull = profile_skull_at(i), found = skull >= 0 && (profile.p.skulls_found >> skull & 1u);
        items[i] = (list_item_t){ found ? profile_skull_name((unsigned)skull) : "?", found ? ((profile.p.skulls_selected >> skull & 1u) ? "ON" : "OFF") : NULL, 0, found ? 0 : LIST_DIM };
    }
    const int head_start = profile_head_start_unlocked();   /* #473: a Headhunter reward; faint with no value until it is earned (Gouache FINAL 2026-11-23) */
    items[rows] = (list_item_t){ "HEAD START", head_start ? (profile.head_start ? "ON" : "OFF") : NULL, 0, head_start ? 0 : LIST_DIM };
    begin(p, "SKULLS", 0, 0);
    char count[24];
    lang_snprintf(count, sizeof(count), "%u OF %u", (unsigned)__builtin_popcount(profile.p.skulls_found & PRF_SKULL_SHIPPED), rows);
    profile_count_head(p, count);
    if (!profile_may_earn() && !md_panel) p->s->text(p->s->user, MW_FONT_SMALL, LIST_X, 88, "Skulls on, achievements off.", MW_FAINT, 100);
    md_tick_only = 1;
    list_rows(p, items, (int)rows + 1, row);
    md_tick_only = 0;
    const int skull = (unsigned)row < rows ? profile_skull_at((unsigned)row) : -1, found = skull >= 0 && (profile.p.skulls_found >> skull & 1u);
    card_t c = { 0 };
    c.name = found ? items[row].label : (unsigned)row == rows && head_start ? items[row].label : NULL;
    c.note = found ? notes[skull] : (unsigned)row == rows && head_start ? "Begin each campaign level holding the Boom skull." : NULL;
    card_draw(p, &c);
    if (!profile_may_earn() && md_panel) mw_text_right(p->s, MW_FONT_SMALL, PANEL_VALUE_R, md_rows_end + 4 + 18 + (PANEL_NOTE_LINES - 1) * 14, "Skulls on, achievements off.", MW_FAINT, 100);   /* #48: the note's last line, right-aligned, while skulls are on */
    footer(p, hints_select, 2, NULL, 0);
}

/* The SAVING corner of a menu page (profile_save.h: one frame before the write): bottom right, the toast's material, one mute word; shown at least half a second so it never flickers (the same rule as the level's). */
static void saving_corner_draw(const page_t *p) {
    const mw_sink_t *s = p->s;
    const int x = 640 - 16 - 120, y = 480 - 16 - 34;
    s->rect(s->user, x, y, 120, 34, (99u << 24) | (mw_theme->rules ? 0x141c26u : 0x050a12u));
    if (mw_theme->rules) { s->rect(s->user, x, y, 120, 1, 0xffe8eef4u); s->rect(s->user, x, y + 33, 120, 1, 0xff7f97b0u); }
    else s->rect(s->user, x, y, 3, 34, 0xff8fb8d8u);
    s->text(s->user, MW_FONT_SMALL, x + 14, y + 22, "SAVING", MW_MUTE, 100);
}
static void profile_saving_draw(const page_t *p) {
    static uint32_t until;
    const uint32_t now = (uint32_t)p->info->now;
    if (profile.write_pending) { if (now >= until) until = now + 500u; prf_saving_drawn(&profile); }
    if (now >= until) return;
    saving_corner_draw(p);
}

/* RECORDINGS (F-THEATRE, slice 2; a Halo: DCE extra): the scenes seen, in story order; a row not seen yet keeps its place with no name */
static void page_recordings(page_t *p, const menu_t *m) {
    static const char *const missions[MAP_COUNT] = { "THE PILLAR OF AUTUMN", "HALO", "THE TRUTH AND RECONCILIATION", "THE SILENT CARTOGRAPHER", "ASSAULT ON THE CONTROL ROOM",
                                                     "343 GUILTY SPARK", "THE LIBRARY", "TWO BETRAYALS", "KEYES", "THE MAW" };
    list_item_t items[RECORDINGS];
    const int rows = menu_recording_rows(m), row = m->rec_row >= 0 && m->rec_row < rows ? m->rec_row : 0;
    begin(p, "RECORDINGS", 0, 0);
    for (int i = 0; i < rows; i++) {
        const int id = menu_recording_id(m, i), seen = (int)(m->played >> id & 1u);
        items[i] = (list_item_t){ seen ? recordings[id].name : "?????", NULL, 0, seen ? 0 : LIST_DIM };
    }
    list_rows(p, items, rows, row);
    const int id = menu_recording_id(m, row), seen = (int)(m->played >> id & 1u);
    card_t c = { 0 };
    c.name = items[row].label;
    c.value = seen && recordings[id].map < MAP_COUNT ? missions[recordings[id].map] : NULL;
    c.note = seen ? "Press A to play." : "Not seen yet.";
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* A HIGH SCORES entry's arena (the high nibble of its side byte, firefight.h FF_PICKS): nothing for PURGATORY (old entries are PURGATORY), ", NAME" for the others. */
static const char *arena_suffix(unsigned pick) {
    static const char *const names[MENU_FF_ARENAS] = { "", ", TERMINUS", ", BEACHHEAD", ", HIGH GROUND", ", ICEFALL", ", WHITEOUT", ", LANDFALL", ", SALT PAN", ", KESTREL YARD", ", VARGA RING", ", LOW CAIRN", ", DEAD LIGHT", ", LOCKOUT", ", ZANZIBAR", ", MIDSHIP", ", IVORY TOWER" };
    return pick < MENU_FF_ARENAS ? names[pick] : "";
}

/* A side this disc cannot host: the disc that has it (START asks for it, contracts' pattern), the image, or this disc (pass 2, Lead 11-03) */
static const char *ff_side_away(const menu_t *m, int side, char *buf, size_t cap) {
    const unsigned disc = menu_ff_side_disc(m, side);
    if (m->single_image) return "Not on this image.";
    if (!disc) return "Not on this disc.";
    lang_snprintf(buf, cap, "On disc %u: START asks for it.", disc);
    return buf;
}

/* The multiplayer program hands OUTPOST, FIREFIGHT and the campaign to the campaign program,
 * so it never draws their pages; the FIREFIGHT test build (DCE_MP_FF) keeps OUTPOST and
 * FIREFIGHT. A page it never draws is marked unused there. */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#define MENU_DRAW_CAMPAIGN 0
#if defined(DCE_MP_FF) && DCE_MP_FF
#define MENU_DRAW_MODES 1
#else
#define MENU_DRAW_MODES 0
#endif
#else
#define MENU_DRAW_CAMPAIGN 1
#define MENU_DRAW_MODES 1
#endif
#if MENU_DRAW_MODES
#define MODE_PAGE
#else
#define MODE_PAGE __attribute__((unused))
#endif
#if MENU_DRAW_CAMPAIGN
#define CAMPAIGN_PAGE
#else
#define CAMPAIGN_PAGE __attribute__((unused))
#endif

/* FIREFIGHT's start page (a Halo: DCE extra, not in the original game): FIGHT picks what the waves are made of, START begins. */
MODE_PAGE static void page_firefight(page_t *p, const menu_t *m) {
    static const char *const sides[MENU_FF_SIDES] = { "FLOOD", "COVENANT", "QUARANTINE" };
    static const char *const side_notes[MENU_FF_SIDES] = {
        "Infection, combat and carrier forms. Their guns drop for you.",
        "Grunts, Jackals, Elites and Hunters. Their guns drop for you.",
        "Covenant, Flood and the odd Sentinel. Sentinels pay three times."
    };
    const int side = m->ff_side >= 0 && m->ff_side < MENU_FF_SIDES ? m->ff_side : 0;
    const int ok = menu_ff_side_ok(m, side);
    char away[40];
    static const char *const arenas[MENU_FF_ARENAS] = { "PURGATORY", "TERMINUS", "BEACHHEAD", "HIGH GROUND", "ICEFALL", "WHITEOUT", "LANDFALL", "SALT PAN", "KESTREL YARD", "VARGA RING", "LOW CAIRN", "DEAD LIGHT", "LOCKOUT", "ZANZIBAR", "MIDSHIP", "IVORY TOWER" };   /* firefight.h ff_pick_names: LANDFALL at 2 and 6 duplicate, not renamed here -- cross-file with firefight.h / firefight_arenas.h / tests/test_firefight_arena.py, flagged to the lead rather than renamed alone */
    /* MENU_WORDING.md section 7 (Scholar, 2026-11-03): one line each; the barrier left the note for the row's value (barrier_m) */
    static const char *const arena_notes[MENU_FF_ARENAS] = {
        "A flat floor under the host level's sky.",
        "A darker flat ruin, half gravity. Wave 10 goes wild.",
        "A beach under Forerunner pylons, stairs and decks.",
        "Plateau and shore slopes by a Forerunner wall. Wave 10 goes wild.",
        "A snow canyon of cliffs and rock terraces.",
        "An open snow bowl and a Forerunner door. Wave 10 goes wild.",
        "A small field under the drop zone.",
        "A wide dry flat, long sight lines, little cover.",
        "An old shipyard of walls and crates in short lanes.",
        "A dead refinery of rust pillars and narrow lanes.",
        "A rock field by the old dig site.",
        "A night arena, near black. Bring the flashlight.",
        "Stairs, decks and narrow lanes under snow.",
        "A sunlit beach: seawall, big wheel, gate and crane.",
        "A small Covenant hall around a raised centre.",
        "A park of concrete blocks, a pool and glass."
    };
    /* the barrier's distance, metres (firefight.h ff_arenas radius / firefight_arenas.h radius x 3.048: 18, 14, 13, 15, 16 and 22 wu) */
    static const uint8_t barrier_m[MENU_FF_ARENAS] = { 55, 43, 67, 67, 67, 67, 40, 55, 46, 49, 49, 49, 67, 67, 67, 67 };
    const int arena = m->ff_arena >= 0 && m->ff_arena < MENU_FF_ARENAS ? m->ff_arena : 0;
    const unsigned arena_mask = menu_ff_arena_mask(m);   /* the card lists only the arenas this side's host offers (4 on a host with real-level arenas) */
    const char *arena_list[MENU_FF_ARENAS];
    int arena_count = 0, arena_at = 0;
    for (int a = 0; a < MENU_FF_ARENAS; a++)
        if (arena_mask >> a & 1u) { if (a == arena) arena_at = arena_count; arena_list[arena_count++] = arenas[a]; }
    static const char *const rates[2] = { "60", "30" };   /* FRAME RATE, in the order of FFR_FLAG_FPS30 */
    static const char *const rate_notes[2] = {
        "60 fps for this run only, video at Performance. Crowded waves hold 30. Saved settings unchanged.",
        "30: your own video settings, as in the campaign."
    };
    const int rate = (m->ff_table.flags & FFR_FLAG_FPS30) ? 1 : 0;
    char value[24], arena_value[24], rate_value[12], players_note[200];   /* the card points at these after the row blocks close: function scope */
    lang_snprintf(value, sizeof(value), ok ? "< %s >" : "%s", sides[side]);   /* pass 2 G4: a fight this disc cannot host keeps its name, dimmed; the card says why */
    begin(p, OUTPOST_RELEASE ? "FIREFIGHT" : "OUTPOST FIREFIGHT", 0, 0);
    list_row_ex(p, 0, "FIGHT", value, m->ff_row == 0, ok ? 0 : LIST_VALUE_DIM);
    lang_snprintf(arena_value, sizeof(arena_value), "< %s >", arenas[arena]);
    char arena_row[32];
    lang_snprintf(arena_row, sizeof(arena_row), "%s  %u m", arena_value, (unsigned)barrier_m[arena]);   /* section 7 (Gouache): ARENA  PURGATORY  55 m */
    list_row(p, 1, "ARENA", arena_row, m->ff_row == 1);
    const unsigned diff = ffd_level_from_flags(m->ff_table.flags);   /* DIFFICULTY (src/firefight_difficulty.h): the HALOFIRE flags, NORMAL by default */
    char diff_value[24], diff_note[400];   /* PT-BR / RU: "< %s >" of the hardest name, 15 */
    lang_snprintf(diff_value, sizeof(diff_value), "< %s >", ff_diff_names[diff]);
    list_row(p, MENU_FF_ROW_DIFF, "DIFFICULTY", diff_value, m->ff_row == MENU_FF_ROW_DIFF);
    lang_snprintf(rate_value, sizeof(rate_value), "< %s >", rates[rate]);
    list_row(p, MENU_FF_ROW_FPS, "FRAME RATE", rate_value, m->ff_row == MENU_FF_ROW_FPS);
    const unsigned players = menu_ff_players_of(m, ffa_players_from_flags(m->ff_table.flags));
    static const char *const players_options[4] = { "1", "2", "3", "4" };
    char players_value[12];
    lang_snprintf(players_value, sizeof(players_value), "< %u >", players);
    list_row(p, MENU_FF_ROW_PLAYERS, "PLAYERS", players_value, m->ff_row == MENU_FF_ROW_PLAYERS);
    list_row(p, MENU_FF_ROW_START, "START", NULL, m->ff_row == MENU_FF_ROW_START);
    list_row(p, MENU_FF_ROW_SCORES, "HIGH SCORES", NULL, m->ff_row == MENU_FF_ROW_SCORES);
    if (!OUTPOST_RELEASE) list_row(p, MENU_FF_ROW_CODEX, "CODEX", NULL, m->ff_row == MENU_FF_ROW_CODEX);
    card_t c = { 0 };
    if (m->ff_row == 0) {
        c.name = "FIGHT";
        c.value = sides[side];   /* the card's own arrows frame it (pass 2: no "< >" twice, as VIDEO) */
        c.adjustable = menu_ff_side_pickable(m, side);   /* F-FF-DISC-PROMPT: a side on the other disc is a pick too (still dim: not on this disc) */
        c.options = sides;
        c.option_count = MENU_FF_SIDES;
        c.option_current = side;
        c.note = ok ? side_notes[side] : ff_side_away(m, side, away, sizeof(away));
        c.value_dim = !ok;
    } else if (m->ff_row == 1) {
        c.name = "ARENA";
        c.value = arenas[arena];
        c.adjustable = 1;
        c.options = arena_list;
        c.option_count = arena_count;
        c.option_current = arena_at;
        c.note = arena_notes[arena];
    } else if (m->ff_row == MENU_FF_ROW_DIFF) {
        /* the numbers are the step's own (firefight_difficulty.h ffd_steps), so a tuned table never leaves the card behind */
        const ffd_step_t *st = ffd_step(ff_step_free(diff));
        const int units = (int)(st->units * 100.0f + 0.5f) - 100, gap = (int)(st->interval * 100.0f + 0.5f) - 100;   /* percent, rounded */
        const int dmg = (int)(st->damage_add * 100.0f + (st->damage_add >= 0.0f ? 0.5f : -0.5f)), pts = (int)(st->score * 100.0f + 0.5f);
        if (diff == FF_DIFF_NORMAL) lang_snprintf(diff_note, sizeof(diff_note), "Harder waves pay more. Points x%d.%02d.", pts / 100, pts % 100);   /* MENU_WORDING.md G4 */
        else lang_snprintf(diff_note, sizeof(diff_note), "%s: %d%% %s enemies, %d%% %s apart, %d%% %s damage taken. Points x%d.%02d.", ff_diff_names[diff],
                      units < 0 ? -units : units, units < 0 ? "fewer" : "more", gap < 0 ? -gap : gap, gap < 0 ? "less time" : "more time", dmg < 0 ? -dmg : dmg, dmg < 0 ? "less" : "more", pts / 100, pts % 100);
        c.name = "DIFFICULTY";
        c.value = ff_diff_names[diff];
        c.adjustable = 1;
        c.options = ff_diff_names;
        c.option_count = FF_DIFFS;
        c.option_current = (int)diff;
        c.note = diff_note;
    } else if (m->ff_row == MENU_FF_ROW_FPS) {
        c.name = "FRAME RATE";
        c.value = rates[rate];
        c.adjustable = 1;
        c.options = rates;
        c.option_count = 2;
        c.option_current = rate;
        c.note = rate_notes[rate];
    } else if (m->ff_row == MENU_FF_ROW_PLAYERS) {
        static const char *const players_notes[4] = {
            "1: alone. A death ends the run.",
            "2: you and REEF (Blue), a teammate who follows, shoots and revives you. The default.",
            "3: you, REEF (Blue) and KILN (Red).",
            "4: you, REEF (Blue), KILN (Red) and QUILL (White)."
        };
        const unsigned top = menu_ff_players_max(m);
        c.name = "PLAYERS";
        c.value = players_value + 2; players_value[strlen(players_value) - 2] = 0;   /* "< 2 >" -> "2": the list row is drawn already */
        c.adjustable = top > 1u;
        c.options = players_options;
        c.option_count = (int)top;
        c.option_current = (int)players - 1;
        c.note = players_notes[players - 1];
        if (OUTPOST_RELEASE) {   /* OUTPOST: only the bots she has recruited and seated are named, and offered */
            uint8_t ids[OPS_SLOTS];
            const unsigned seated = menu_ff_bots_seated(m, ids), bots = players - 1u;
            size_t n = (size_t)lang_snprintf(players_note, sizeof(players_note), "%u: ", players);
            if (!bots) n += (size_t)lang_snprintf(players_note + n, sizeof(players_note) - n, "alone. A death ends the run.");
            else {
                n += (size_t)lang_snprintf(players_note + n, sizeof(players_note) - n, bots == 1u ? "you and %u bot: " : "you and %u bots: ", bots);
                for (unsigned i = 0; i < bots; i++) {
                    char friend_name[8];
                    const char *who = opr_rows[ids[i] < OPS_ROSTER ? ids[i] : 0].callsign;   /* a friend (id 21..28) has no roster row: its name is built from the save */
                    if (ids[i] >= OPS_ROSTER) { ops_import_name(&m->op.import[ids[i] - OPS_ID_IMPORT0], friend_name); who = friend_name; }
                    n += (size_t)lang_snprintf(players_note + n, sizeof(players_note) - n, "%s%.8s", i == 0 ? "" : i + 1u == bots ? " and " : ", ", who);
                }
                n += (size_t)lang_snprintf(players_note + n, sizeof(players_note) - n, ".");
            }
            if (seated < OPS_SLOTS && n < sizeof(players_note))
                lang_snprintf(players_note + n, sizeof(players_note) - n, ops_recruited(&m->op) + ops_import_count(&m->op) > seated ? " Seat more bots on ROSTER." : " Recruit more bots on ROSTER.");
            c.note = players_note;
        }
    } else if (!OUTPOST_RELEASE && m->ff_row == MENU_FF_ROW_CODEX) {
        c.name = "CODEX";
        c.note = "Who fights beside you: the three bots.";
    } else if (m->ff_row == MENU_FF_ROW_SCORES) {
        c.name = "HIGH SCORES";
        c.note = m->ff_table.count ? "Your best sixteen runs." : "No runs yet. Survive a wave to be on the list.";
    } else {
        c.name = "START";
        c.note = ok ? "Clear a wave, rest, take the loot. Ten waves, then endless." : ff_side_away(m, side, away, sizeof(away));
    }
    const int best = ffr_best_won_level(&m->ff_table);   /* pass 2 (design call via Lead 11-03): the hardest DIFFICULTY beaten, none won: no badge */
    c.badge = best < 0 ? 0 : (int)menu_icon_of_level((unsigned)best) + 1;
    c.badge_slate = 1;
    card_draw(p, &c);
    footer(p, hints_adjust, 2, NULL, 0);
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* ---- HOST / JOIN / LEAVE MULTIPLAYER (F-NET-JOIN-UI; her sheet 3, 2026-11-03, option A: Cortana's look, Scholar's words). What they read is m->mp_net
 * (src/net/menu_net.c, once a frame). The dot at the top right of every MULTIPLAYER page while a link dials, is open, closes or was lost: its colour and the 3 bars are the link
 * quality (net_play.h NET_Q_*: GOOD green, OKAY amber, BAD red), the words the state; a dial, a join and a lost link blink the dot (menu_draw_time_key). */
#define NET_DOT_GOOD 0xff6fd08cu   /* sheet 3's two new colours (option A) */
#define NET_DOT_BAD 0xffff6b5eu
#define LOBBY_TAG_Y (LOBBY_TITLE_Y - 18)   /* the host tag's baseline: the title's cap height plus 4 px over it (Gouache) */
#define LOBBY_TITLE_Y 142   /* #487: the LOBBY title's baseline, 8 px of air over the header's 134; its rule at 150 */
#define NET_IND_BASE (md_panel ? 134 : 56)            /* the dot's baseline: beside the header, under the version */
#define NET_BARS_W 13              /* the 3 bars: 3 px wide, 5 px apart */
#define NET_BLINK_MS 500u          /* the dot blinks every half second (menu_draw_time_key redraws on the same beat) */
#define NET_PLATE_H 44             /* a player plate; plates 6 px apart, from NET_PLATE_TOP */
#define NET_PLATE_PITCH 50
#define NET_PLATE_TOP 122
static const mw_hint_t hints_digit[3] = { { MW_BTN_UPDOWN, "DIGIT" }, { MW_BTN_LEFTRIGHT, "MOVE" }, { MW_BTN_B, "BACK" } };
/* a plate's colour from the roster byte (net_roster.h): team red / blue in a team game, else the player's armour row */
static uint32_t net_plate_argb(uint8_t c) {
    if (c & NET_COLOUR_TEAM_GAME) return opp_colour_argb(c & NET_COLOUR_BLUE ? 170u : 0u);
    return 0xFF000000u | mp_profile_colours[net_colour_row(c)];
}
static int net_blinks(const menu_net_view_t *v) { return v->ind.state == NET_IND_CONNECTING || v->ind.state == NET_IND_JOINING || v->ind.state == NET_IND_LOST; }
static void net_dot(const mw_sink_t *s, int cx, int cy, uint32_t col) {
    static const int half[9] = { 2, 3, 4, 4, 4, 4, 4, 3, 2 };
    for (int i = 0; i < 9; i++) s->rect(s->user, cx - half[i], cy - 4 + i, half[i] * 2 + 1, 1, col);
}
static void net_bars(const mw_sink_t *s, int x, int base, int lit, uint32_t on) {
    for (int b = 0; b < 3; b++) { const int h = 4 + b * 3; s->rect(s->user, x + b * 5, base - h, 3, h, b < lit ? on : MW_FAINT); }
}
static int net_bars_lit(int quality) { return quality == NET_Q_GOOD ? 3 : quality == NET_Q_OKAY ? 2 : quality == NET_Q_BAD ? 1 : 0; }
static uint32_t net_q_colour(int quality) {
#if DCE_OPENCE
    if (quality == 255) return NET_DOT_GOOD; /* native admission has no RTT sample, no bars: the link is up, the dot is green (Jilted Valkyrie, b27; was MW_MUTE grey) */
#endif
    return quality == NET_Q_GOOD ? NET_DOT_GOOD : quality == NET_Q_OKAY ? MW_ACCENT : NET_DOT_BAD;
}
static const char *net_link_word(int link, int ether) {
    if (link == NET_LINK_MODEM) return "DIAL-UP";
    if (link != NET_LINK_BBA) return "";
    return ether == 2 ? "W5500" : ether == 1 ? "LAN ADAPTER" : "BBA";
}

/* offline: the word when no link is open after a lost one (JOIN says OFFLINE, the others CONNECTION LOST); returns the x where it starts (its dot), 0 when none shows */
static int net_indicator(const page_t *p, const menu_net_view_t *v, const char *offline) {
    const mw_sink_t *s = p->s;
    const char *word = NULL;
    int quality = NET_Q_NONE, ms = -1;
    switch (v->ind.state) {
    case NET_IND_CONNECTING: word = "CONNECTING"; quality = NET_Q_OKAY; break;
    case NET_IND_JOINING: word = "JOINING"; quality = NET_Q_OKAY; break;
    case NET_IND_LEAVING: word = "LEAVING"; quality = NET_Q_OKAY; break;
    case NET_IND_LOST: word = "CONNECTION LOST"; quality = NET_Q_BAD; break;
    case NET_IND_WAITING: word = "ONLINE"; quality = v->ind.quality; break;
    case NET_IND_ONLINE: word = v->held && v->link == NET_LINK_MODEM ? "LINE IN USE" : "ONLINE"; quality = v->ind.quality; ms = v->ind.ping_ms == NET_PING_NONE ? -1 : v->ind.ping_ms; break;
    default: if (v->lost) { word = offline; quality = NET_Q_BAD; } break;
    }
    if (!word) return 0;
    md_net_shown = 1;
    const int bars = v->ind.state == NET_IND_ONLINE || v->ind.state == NET_IND_WAITING ? net_bars_lit(quality) : 0;   /* CONNECTING / LEAVING / LOST: no bars */
    const int quiet = md_lobby && bars > 1;   /* #487, 2026-11-30: a good link in the LOBBY keeps its green dot and bars and its ping; only the text (ONLINE, link, ms) stays MW_MUTE; a weak or lost one keeps its colour */
    const uint32_t col = net_q_colour(quality), txt = quiet ? MW_MUTE : bars == 0 && quality == NET_Q_BAD ? NET_DOT_BAD : bars == 1 ? MW_WARN : MW_WHITE;   /* lost: red, alone */
    if (md_lobby) {   /* 2026-11-30: a row on every lobby indicator change (once per change, never per frame) */
        static int lg_state = -1, lg_q = -1, lg_bars = -1;
        static uint32_t lg_col;
        static uint8_t lg_rows;   /* 40 rows a session (Lead's ruling 2026-11-30), then one "ROWS capped" line */
        if (v->ind.state != lg_state || quality != lg_q || bars != lg_bars || col != lg_col) {
            lg_state = v->ind.state; lg_q = quality; lg_bars = bars; lg_col = col;
            if (lg_rows == 40u) { lg_rows = 41u; printf("LOBBY DOT: ROWS capped\n"); }
            else if (lg_rows < 40u && ++lg_rows)
            printf("LOBBY DOT: state %d quality %d colour %08lX bars lit %d\n", v->ind.state, quality, (unsigned long)col, bars);
        }
    }
    const int base = md_lobby ? LOBBY_TITLE_Y : NET_IND_BASE;
    char t[48];
    if (ms >= 0) lang_snprintf(t, sizeof(t), "%s  %s %d ms", word, net_link_word(v->link, v->ether), ms); else lang_snprintf(t, sizeof(t), "%s", word);
    int r = md_lobby ? PANEL_VALUE_R : CARD_R - 8;
    net_bars(s, r - NET_BARS_W, base, bars, col);
    r -= NET_BARS_W + 8;
    mw_text_right(s, MW_FONT_SMALL, r + 1, base + 1, t, 0xff000000u, 100);   /* over a bright limb: a shadow, as the version */
    mw_text_right(s, MW_FONT_SMALL, r, base, t, txt, 100);
    if (!net_blinks(v) || !((p->info->now / NET_BLINK_MS) & 1u)) net_dot(s, r - tw(s, MW_FONT_SMALL, t, 100) - 10, base - 5, col);
    return r - tw(s, MW_FONT_SMALL, t, 100) - 10 - 4;   /* the dot is 9 px wide */
}

static const char *net_error_text(int e) {
    switch (e) {
    case NET_E_NO_ADAPTER: return "NO NETWORK ADAPTER";
    case NET_E_DHCP: return "NO ADDRESS FROM THE NETWORK";
    case NET_E_NO_DIALTONE: return "NO DIAL TONE";
    case NET_E_NO_CARRIER: return "NO ANSWER ON THE LINE";
    case NET_E_PPP: return "LOGIN FAILED";
    case NET_E_BIND: return "PORT IN USE";
    case NET_E_NOMEM: return "NOT ENOUGH MEMORY";
    case NET_E_NONE: return NULL;
    default: return "CONNECTION LOST";   /* NET_E_LINK_LOST, NET_E_SOCKET */
    }
}
/* STATUS while the link comes up, or after it closed; NULL when it is up (the caller says what the session does) */
static const char *net_link_status(const menu_net_view_t *v) {
    if (v->checking) return v->checking == 3 ? "CANCELLING DATA CHECK" : "CHECKING GAME DATA";
    if (v->data_error) return v->data_error == NET_R_GAMETYPE ? "UNSUPPORTED MAP OR RULES" : "GAME DATA CHECK FAILED";
    if (v->ind.state == NET_IND_CONNECTING) return v->trying == NET_LINK_MODEM ? "DIALLING, ABOUT 30 s" : "CONNECTING";
    if (v->ind.state == NET_IND_LEAVING) return "LEAVING";
    if (v->ind.state != NET_IND_NONE && v->ind.state != NET_IND_LOST) return NULL;
    if (v->lost) return "CONNECTION LOST";
    const char *e = net_error_text(v->error);
    return e ? e : "OFFLINE";
}
static int net_joined(const menu_net_view_t *v) { return v->status == NET_PLAY_JOINED || v->status == NET_PLAY_PEER_QUIET; }
static void net_ip_text(uint32_t ip, char out[16]) {   /* 3 digits an octet, as the JOIN page types it */
    lang_snprintf(out, 16, "%03u.%03u.%03u.%03u", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 0xFFu), (unsigned)(ip >> 8 & 0xFFu), (unsigned)(ip & 0xFFu));
}
/* a list line that is not a row (STATUS, the HOST address): its value on a second line when it does not fit beside the label; returns the next baseline */
static int net_line(const page_t *p, int base, const char *label, const char *value, int selected, int dim) {
    /* merge with menu-themes pass 2 (two_line_value gone: menu rows are one line now): the network page keeps its own rule, the value under the label when it does not fit */
    const int room = LIST_W - 22 - tw(p->s, MW_FONT_ITEM, label, MD_ROW_SCALE);
    const list_item_t it = { label, value, value && value[0] && !md_panel && tw(p->s, MW_FONT_SMALL, value, 100) >= room, dim };
    list_row_at(p, base, &it, selected, (base - p->list_top) / p->pitch);   /* DOSSIER numbers it as the row in its place */
    return base + p->pitch + (it.two_line ? VALUE_LINE : 0);
}

/* CUSTOMISE: your name (menu_t mp_name); none yet: SPARTAN (Lead ruling 11-03: everywhere, CE has no default name) */
#define MP_CALLSIGN_CAP (MENU_MP_NAME_LEN + 1)
static void mp_callsign(const menu_t *m, char out[MP_CALLSIGN_CAP]) {
    if (m->mp_name[0]) { dce_memcpy(out, m->mp_name, MENU_MP_NAME_LEN); out[MENU_MP_NAME_LEN] = 0; } else dce_memcpy(out, "SPARTAN", 8);
}

/* UI-13: the panel header "PARENT / PAGE" (the page in slate, the two at one size, shrunk together to fit), and the link indicator (offline: its word, net_indicator);
 * while the indicator holds the header's right end, the page's name alone, left of it */
static void mp_title(page_t *p, const char *parent, const char *page, const char *offline) {
    begin(p, "", 0, 0);
    const int link_x = offline ? net_indicator(p, &p->m->mp_net, offline) : 0;   /* OFFLINE (BOTS): no link, no indicator */
    if (link_x) {
        p->header_w = mw_text_fit(p->s, MW_FONT_HEADER, PANEL_TEXT_X, 112 + 22, page, MW_HEAD, link_x - 10 - PANEL_TEXT_X, panel_pct(MW_FONT_HEADER, 12), 60, 0);
        return;
    }
    const mw_sink_t *s = p->s;
    char t[40];
    lang_snprintf(t, sizeof(t), "/ %s", page);
    int pct = panel_pct(MW_FONT_HEADER, 12);
    const int w = tw(s, MW_FONT_HEADER, parent, pct) + 8 + tw(s, MW_FONT_HEADER, t, pct), room = PANEL_VALUE_R - PANEL_TEXT_X;
    if (w > room) pct = pct * room / w - 1;
    const int pw = tw(s, MW_FONT_HEADER, parent, pct);
    s->text(s->user, MW_FONT_HEADER, PANEL_TEXT_X, 112 + 22, parent, MW_HEAD, pct);
    s->text(s->user, MW_FONT_HEADER, PANEL_TEXT_X + pw + 8, 112 + 22, t, MW_MUTE, pct);
    p->header_w = pw + 8 + tw(s, MW_FONT_HEADER, t, pct);
}

/* UI-13: a hairline in an 8 px gap above row k (the rows from k move down MP_GAP), mid-way between the bars */
#define MP_GAP 8
/* the kind FIND pages: Chupathingy (native admission on) is FIND MATCH, the signed console list is CONSOLE LIST (F-MP-CONSOLE-LIST) */
static const char *find_title(const menu_t *m) { return menu_mp_crossplay_on(m) ? "FIND MATCH" : "CONSOLE LIST"; }
static void mp_hairline(const page_t *p, int k) {
    p->s->rect(p->s->user, 0, p->list_top - PANEL_ROW_OFF + k * p->pitch + (PANEL_PITCH - PANEL_BAR_H + MP_GAP) / 2 - 1, PANEL_PAGE_W, 1, mw_theme->hair);
}

/* a player plate: the colour swatch (the team's in TEAM SLAYER), callsign, YOU, HOST; the other player's ping and bars (no READY: the wire has no ready state, Lead 2026-11-03; the second line's word is Gouache's and Scholar's) */
static void net_plate(const page_t *p, int x, int y, int w, const net_play_slot_t *sl, uint32_t stripe) {
    const mw_sink_t *s = p->s;
    const int h = NET_PLATE_H;
    if (md_panel) {   /* the panel: a hair outline, the colour bar at the left */
        s->rect(s->user, x, y, w, 1, mw_theme->hair); s->rect(s->user, x, y + h - 1, w, 1, mw_theme->hair);
        s->rect(s->user, x, y, 1, h, mw_theme->hair); s->rect(s->user, x + w - 1, y, 1, h, mw_theme->hair);
    } else mw_card(s, x, y, w, h);
    if (!sl->present) { s->text(s->user, MW_FONT_SMALL, x + 16, y + h / 2 + 5, "WAITING", MW_FAINT, 100); return; }
    s->rect(s->user, x, y, 6, h, stripe);
    s->text(s->user, MW_FONT_ITEM, x + 16, y + 19, sl->name, MW_WHITE, 90);
    if (sl->is_you) s->text(s->user, MW_FONT_SMALL, x + 16 + tw(s, MW_FONT_ITEM, sl->name, 90) + 8, y + 19, "YOU", MW_MUTE, 100);
    if (sl->is_host) mw_text_right(s, MW_FONT_SMALL, x + w - 8, y + 19, "HOST", MW_ACCENT, 100);
    if (sl->ping_ms != NET_PING_NONE) {
        char t[16];
        lang_snprintf(t, sizeof(t), "%u ms", (unsigned)sl->ping_ms);
        mw_text_right(s, MW_FONT_SMALL, x + w - 26, y + 35, t, MW_MUTE, 100);
        net_bars(s, x + w - 21, y + 35, net_bars_lit(sl->quality), MW_WHITE);
    }
}

/* UI-13: the lobby's START alone, as the match it starts: bots, or none while they are locked (PC CROSSPLAY: main.c passes 0) */
#define MP_ALONE_BOTS "Alone, it is you and the bots."
#define MP_ALONE_SOLO "Nobody has joined."   /* Gouache 11-05: no bots word while they are locked */
#define MP_ALONE(m) (menu_mp_bots_locked(m) ? MP_ALONE_SOLO : MP_ALONE_BOTS)
#define MP_XPLAY_NOTE "No bots. Only maps PC players have."   /* Gouache 11-05: what the switch does in this build (no PC traffic: Parity) */
/* LOCAL (LAN) CROSSPLAY NONE / PC (Gouache words; upstream's XBOX left with its probe): the value and its note */
static const char *const lan_xplay_names[MENU_LAN_XPLAYS] = { "NONE", "PC" };
static const char *const lan_xplay_notes[MENU_LAN_XPLAYS] = { "Dreamcast consoles only. Bots and every map.", MP_XPLAY_NOTE };   /* Lead 11-05 */

/* HOST: STATUS, ADDRESS by kind of host (typed direct: public; LOCAL (LAN): this console's; listed: none), START (both READY; alone on a typed host, the bots). The plates once the link is up. */
/* HOST ADDRESS row (Gouache + Scholar, MP_OPTIONS_TREE.md "HOST page ADDRESS row"): the value and the note for the lookup's state. The port is the fixed 05150. */
static void host_address(const menu_net_view_t *v, char value[16], const char **note) {
    lang_snprintf(value, 16, "%s", "NONE");
    switch (v->pub_state) {
    case PA_OPEN: case PA_UNCONFIRMED:
        if (v->pub_ip) { net_ip_text(v->pub_ip, value); *note = v->pub_state == PA_OPEN ? "Friends type this address. Port 05150 is open." : "The router did not open port 05150. Open it by hand, then share this address."; return; }
        *note = "The router did not answer. Look up your address there and open port 05150."; return;
    case PA_SHARED: *note = "Your provider shares one address between homes. Others cannot reach this console."; return;
    case PA_SILENT: *note = "The router did not answer. Look up your address there and open port 05150."; return;
    case PA_NOLINK: *note = "No network link. Check the cable and the adapter."; return;
    case PA_GATED: *note = "This connection hides your address. Use CONSOLE LIST to host."; return;
    default: lang_snprintf(value, 16, "%s", "..."); *note = "Asking the router for your address."; return;
    }
}

#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG   /* TEST IMAGE ONLY text: connect speed and uplink drops beside the status */   /* LANG DEV BEGIN */
const char *net_link_modem_row(void);
static const char *net_diag_st(const char *st) {
    static char buf[64];
    const char *row = net_link_modem_row();
    if (!row[0]) return st;
    lang_snprintf(buf, sizeof buf, "%s %s", st, row);
    return buf;
}
#else
#define net_diag_st(st) (st)
#endif   /* LANG DEV END */
#define LOBBY_NAME_FLOOR_PCT 35    /* the smallest a name is drawn: 11 letters fit a 131 px card */
#if DCE_OPENCE
/* The crossplay roster past two players (menu_xp_lobby.h; SPEC 2026-11-20 sec. 1, lobby16 boards): PLAYERS n / cap and, past the tested count, the experimental line,
 * then one card a player on the right-hand column (x 334, w 270, 22 px pitch from y 74): MW_CARD, the team wash (a gradient, none without one) and its 2 px edge in
 * a Team Slayer game, the armour colour's 3 px edge in a free for all; the name (ITEM, white), DC after it, YOU, and HOST on roster player 0. Open slots below
 * the players are quiet cards with no word. No READY words and no signal bars: the wire has neither (Lead 2026-11-03, the ready plan). */
static void xp_lobby_draw(const page_t *p, const menu_xp_roster_t *xr) {
    const mw_sink_t *s = p->s;
    /* the room's slots; 0 (not joined from the list): the players */
    unsigned cap = xr->capacity > xr->players ? xr->capacity : xr->players;
    if (cap > XP_LOBBY_MAX)
        cap = XP_LOBBY_MAX;
    xp_lobby_cell_t cell[XP_LOBBY_MAX];
    xp_lobby_layout(xr->players, cap, xr->teams, xr->team, XP_LOBBY_X, XP_LOBBY_W, XP_LOBBY_TOP, cell);
    char head[32];
    lang_snprintf(head, sizeof(head), "PLAYERS  %u / %u", (unsigned)xr->players, cap);
    s->text(s->user, MW_FONT_SMALL, XP_LOBBY_X, XP_LOBBY_HEADER_Y, head, MW_WHITE, 100);
    if (xr->capacity > XP_LOBBY_EXP_CAP)
        s->text(s->user, MW_FONT_SMALL, XP_LOBBY_X, XP_LOBBY_NOTE_Y, "EXP", MP_TEAM_HEAD_RED, 100);
    else if (xr->capacity == XP_LOBBY_EXPERIMENTAL_CAP)   /* amber at 70 %, no box */
        s->text(s->user, MW_FONT_SMALL, XP_LOBBY_X, XP_LOBBY_NOTE_Y, "Experimental: 16 players.",
                0xffb29669u, 100);
    for (unsigned i = 0; i < cap; i++) {
        const xp_lobby_cell_t *c = &cell[i];
        if (c->open) { s->rect(s->user, c->x, c->y, c->w, c->h, XP_LOBBY_OPEN_ARGB); continue; }
        s->rect(s->user, c->x, c->y, c->w, c->h, MW_CARD);
        const int team = xr->teams ? (xr->team[i] & 1) : -1;
        if (team >= 0) {
            const uint32_t hue = team ? MP_TEAM_BLUE : MP_TEAM_RED;
            mw_grad(s, c->x, c->y, c->w * XP_LOBBY_WASH_PCT / 100, c->h, (MP_TEAM_WASH_ALPHA << 24) | (hue & 0x00ffffffu), hue & 0x00ffffffu);
            s->rect(s->user, c->x, c->y, XP_LOBBY_EDGE_TEAM, c->h, team ? MP_TEAM_HEAD_BLUE : MP_TEAM_HEAD_RED);
        } else {
            const unsigned armour = xr->colour[i];
            s->rect(s->user, c->x, c->y, XP_LOBBY_EDGE_FFA, c->h, armour < MP_PROFILE_COLOURS ? 0xff000000u | mp_profile_colours[armour] : MP_TEAM_FFA_EDGE);
        }
        const int base = c->y + c->h - (c->h - 10) / 2 - 1;   /* the cap line's baseline: top + 14 on a 20 px card */
        const int host = i == 0, you = i == xr->you, dc = xr->dreamcast >> i & 1u;
        const int dcw = dc ? tw(s, MW_FONT_SMALL, MP_DC_MARK, 100) : 0, youw = you ? tw(s, MW_FONT_SMALL, "YOU", 100) : 0, hostw = host ? tw(s, MW_FONT_SMALL, "HOST", 100) : 0;
        const int room = c->w - 10 - 6 - (host ? hostw + 8 : 0) - (dc ? 5 + dcw + 6 : 0) - (you ? 6 + youw : 0);   /* the name shrinks, never the words */
        const int name_pct =
            mw_fit_scale(s, MW_FONT_ITEM, xr->name[i], room, 100, LOBBY_NAME_FLOOR_PCT);
        lang_raw++;
        s->text(s->user, MW_FONT_ITEM, c->x + 10, base, xr->name[i], MW_WHITE, name_pct);
        const int nw = tw(s, MW_FONT_ITEM, xr->name[i], name_pct);
        lang_raw--;
        const int right = c->x + 10 + nw;
        if (dc) s->text(s->user, MW_FONT_SMALL, right + 5, base, MP_DC_MARK, MW_MUTE, 100);
        if (you) s->text(s->user, MW_FONT_SMALL, right + (dc ? dcw + 6 : 0) + 6, base, "YOU", MW_MUTE, 100);
        if (host) mw_text_right(s, MW_FONT_SMALL, c->x + c->w - 6, base, "HOST", MW_WHITE, 100);
    }
}
#endif
/* a PC host's roster past two players is on this page (the HOST and JOIN pages draw it, xp_lobby_draw): true when the list is up */
static int xp_roster_on(const menu_t *m) {
#if DCE_OPENCE
    const menu_xp_roster_t *xr = menu_xp_roster ? menu_xp_roster() : NULL;
    return m->mp_native && m->mp_net.players && xr && xr->players > 2u;
#else
    (void)m;
    return 0;
#endif
}
/* #487 LOBBY (Gouache PASS 2026-11-30 and his re-rules; Cortana's mock lobby487_v2): the HOST page and a joined guest's JOIN page. Top the actions, middle the people,
 * bottom the facts. The title LOBBY with 8 px of air (baseline 142, its rule at 150), the link quiet on the title line; the rows (no STATUS row); one card a player:
 * x 16..288, 34 px, MW_CARD, your own one step lighter (no outline, no YOU); the slot colour (team or armour, never retinted) as the one mark, 2 px at x 14, full card
 * height; the name white once ready (the host knows each guest's file check, mp_lobby_can_start's test; a guest sees every present name white), MP_DC_MARK only where PCs
 * can be in the room, HOST quiet at the right; no ping on a card. The status line 36 px above the footer rule in every state (an error in white, sentence case); the facts
 * (the match, the address to type, the dial-up note) 18 px apart above it. */
#define LOBBY_CARD_H 34
#define LOBBY_CARD_PITCH 50          /* 16 px between cards; tighter when 3 or 4 players need the room above the facts */
#define LOBBY_CARD_PITCH_MIN 38
#define LOBBY_OWN_CARD 0xb80e1218u   /* MW_CARD (0xb8060a10) one step lighter, +8 a channel, same hue (Gouache 11-30: a whisper on a CRT; +12 at most if a CRT eats it) */
#define LOBBY_LINE_Y (PANEL_FOOT_RULE - 36)
#define LOBBY_FACT_PITCH 18
#define LOBBY_FACTS_MAX 4
#define LOBBY_ROWS_TOP 158           /* the rows' bar top, under the title's rule */
/* this console's own toggle as the host last said it (the roster's word on the "you" slot) */
static int mp_lobby_my_ready_view(const menu_net_view_t *v) {
    for (unsigned i = 0; i < NET_MAX_HUMANS; i++) if (v->slots[i].present && v->slots[i].is_you) return v->slots[i].ready;
    return 0;
}
typedef struct { const char *label, *text; } lobby_fact_t;   /* label (mute) then text (white: it is read and typed); no label: the text mute */
/* the lobby's room line, cut once (mw_text_fit through a sink that keeps the text): the name, its width, the cut text and its scale; 80 B BSS */
static struct { char name[33], cut[37]; int width, pct; } md_room;
static void md_room_cut(void *user, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, int pct) {
    (void)user; (void)font; (void)x; (void)baseline; (void)argb;
    size_t n = strlen(text); if (n > sizeof md_room.cut - 1u) n = sizeof md_room.cut - 1u;
    dce_memcpy(md_room.cut, text, n); md_room.cut[n] = 0; md_room.pct = pct;
}
/* the host tag's words (2026-12-03, Gouache's look; menu_native_details.h MENU_HOST_TAG_*): one source for the lobby and the JOIN list */
static const char *host_tag_text(int kind) { return kind == 1 ? "DEDICATED SERVER" : kind == 2 ? "PLAYER HOSTED" : NULL; }
static int md_lobby_right = PANEL_VALUE_R;   /* the connection word's left edge on the title line: the room name stops short of it */
static void lobby_begin(page_t *p, const menu_net_view_t *v) {
    const mw_sink_t *s = p->s;
    md_lobby = 1;
    begin(p, "", 0, 0);
    s->text(s->user, MW_FONT_HEADER, PANEL_TEXT_X, LOBBY_TITLE_Y, "LOBBY", MW_HEAD, panel_pct(MW_FONT_HEADER, 12));
    {   /* 2026-12-03, Gouache's look: the host tag one quiet line over the title, the accent at 70 %, nothing when the list did not say */
        const char *tag = host_tag_text(menu_xp_host_tag ? menu_xp_host_tag() : 0);
        if (tag) s->text(s->user, MW_FONT_SMALL, PANEL_TEXT_X, LOBBY_TAG_Y, tag, LOBBY_TAG_RGB, 100);
    }
    s->rect(s->user, 0, LOBBY_TITLE_Y + 8, PANEL_PAGE_W, 1, mw_theme->hair);
    {   const int edge = net_indicator(p, v, "CONNECTION LOST"); md_lobby_right = edge ? edge : PANEL_VALUE_R; }   /* 0: no word drawn, the line is free to the value edge */
    md_lobby = 0;
    p->list_top = LOBBY_ROWS_TOP + PANEL_ROW_OFF;
}
/* A caps name or status word in the case the bottom lines read: title (each word's first letter kept) or sentence (the first letter kept), lowered in the language's code
 * page as firefight_chat.h ffc_lower does (Latin-1, CP1251; CP1253's capitals 0xC1-0xD9); Japanese has no case; a name of 3 letters or fewer (CTF) stays as it is. */
static void lobby_case(char *t, int title) {
    const int lang = lang_get(), ru = lang == LANG_RU, el = lang == LANG_EL;
    if (lang == LANG_JA || strlen(t) <= 3) return;
    int keep = 1;
    for (unsigned char *c = (unsigned char *)t; *c; c++) {
        const unsigned u = *c;
        if (u == ' ' || u == '-') { keep = title; continue; }
        if (keep) { keep = 0; continue; }
        if (u >= 'A' && u <= 'Z') *c = (unsigned char)(u + 32);
        else if (el ? u >= 0xC1 && u <= 0xD9 && u != 0xD2 : u >= 0xC0 && u <= (ru ? 0xDFu : 0xDEu) && (ru || u != 0xD7)) *c = (unsigned char)(u + 32);
        else if (ru && u == 0xA8) *c = 0xB8;
    }
}
/* the match's score as the INFO block reads it: "25 kills" / "No limit" (a key per unit: a language puts its unit where it agrees) */
static void lobby_goal(const net_match_t *mt, char *out, size_t cap) {
    const int kills = mt->gametype != NET_GAME_CTF && mt->gametype != NET_GAME_RACE && mt->gametype != NET_GAME_ODDBALL && mt->gametype != NET_GAME_KING && mt->gametype != NET_GAME_CRAZY_KING;
    if (!mt->score && kills) { lang_snprintf(out, cap, "No limit"); return; }
    lang_snprintf(out, cap, mt->gametype == NET_GAME_CTF ? "%u captures" : mt->gametype == NET_GAME_RACE ? "%u laps" : kills ? "%u kills" : "%u min", (unsigned)mt->score);
}
/* #487 / b26 (Cortana's lobby notes, Gouache PASS): the four quiet lines MAP, GAME, SCORE, VEHICLES under the rows, the label mute at the left, the value white at the right */
/* C5: a PC host's time limit (menu_xp_roster: minutes, 0 none), -1 when no native lobby holds it */
static int lobby_time_limit(const menu_t *m) {
#if DCE_OPENCE
    const menu_xp_roster_t *xr = m->mp_native && menu_xp_roster ? menu_xp_roster() : NULL;
    if (xr) return xr->time_limit;
#else
    (void)m;
#endif
    return -1;
}
static void lobby_info(const page_t *p, const menu_net_view_t *v, int time_limit) {   /* time_limit: minutes, 0 none, < 0 no row (C5: a PC host's lobby only) */
    const mw_sink_t *s = p->s;
    if (v->match.map >= MAP_MP_COUNT) return;
    const map_info_t *mi = map_info((unsigned)(MAP_MP_FIRST + v->match.map));
    char goal[24];
    lobby_goal(&v->match, goal, sizeof goal);
    char mins[16];
    if (time_limit > 0) lang_snprintf(mins, sizeof mins, "%u min", (unsigned)time_limit); else lang_snprintf(mins, sizeof mins, "No limit");
    const char *lab[5] = { "MAP", "GAME", "SCORE", "VEHICLES", "TIME" };
    const char *val[5] = { mi ? mi->title : "?", mp_type_names[v->match.gametype < MP_TYPE_COUNT ? v->match.gametype : 0], goal, v->vehicles ? "ON" : "OFF", mins };
    const int gy = LOBBY_ROWS_TOP + 2 * PANEL_PITCH + 30;   /* below two rows, whatever the page shows */
    for (int i = 0, rows = time_limit < 0 ? 4 : 5; i < rows; i++) {   /* C5: the 5th, TIME, at gy + 72, above the 4th bottom fact (LOBBY_LINE_Y - 72) */
        s->text(s->user, MW_FONT_SMALL, PANEL_TEXT_X, gy + i * LOBBY_FACT_PITCH, lab[i], MW_MUTE, 100);
        mw_text_right(s, MW_FONT_SMALL, PANEL_VALUE_R, gy + i * LOBBY_FACT_PITCH, val[i], MW_WHITE, 100);
    }
    lobby_map_mark(s, v->match.map, val[0], gy);
}
/* one player of the room's column: name, the slot stripe (0: none = team or armour hue), team 0 red / 1 blue / -1 none, ready 1 / 0 / -1 (this wire has no ready), bars lit 0..3 (0: no data) */
#define LOBBY_NAME_DIM 0xffc6cdd4u   /* MW_MUTE lifted 60 % toward white: a dim name on a banner (Gouache 11-30) */
typedef struct { const char *name; uint32_t stripe; int8_t team, ready; uint8_t host, you, bars; } lobby_pl_t;
/* 3 bars 2 px wide, 4 px apart, 3 / 5 / 7 high, the left edge at right - 10 (Cortana's SPEC 1) */
static void lobby_bars(const mw_sink_t *s, int right, int base, int lit) {
    for (int b = 0; b < 3; b++) { const int h = 3 + 2 * b; s->rect(s->user, right - 10 + b * 4, base - h, 2, h, b < lit ? MW_WHITE : MW_FAINT); }
}
/* The room's column on the right (every room size; menu_xp_lobby.h's geometry: x 334, w 270, card 20, pitch 22, top 74): PLAYERS n / cap, the experimental note only past the tested
 * count, and the pager "L n / m R" when REC ROOM's big type leaves room for 8 rows a page. Card MW_CARD, an open slot quiet, the 2 px slot stripe, a team's wash (a gradient, alpha 100
 * to 0 over 86 px), your own card a 1 px accent line 4 px left of it; the name white when host / ready / no ready on this wire, MW_MUTE when NOT READY; at the right the word
 * HOST (mute) / READY (white) / NOT READY (faint) and, where the host has a measure, the bars left of it. */
#define LOBBY_NAME_INSET 10        /* the name's left edge inside its card */
#define LOBBY_NAME_GAP 6           /* air between the name and the words at the right */
#define LOBBY_BARS_W 16            /* the signal bars and their gap */
static void lobby_room(const page_t *p, const menu_t *m, const lobby_pl_t *pl, unsigned n, unsigned cap, int teams, int experimental) {
    const mw_sink_t *s = p->s;
    if (!n) return;
    if (cap < n) cap = n;
    if (cap > XP_LOBBY_MAX) cap = XP_LOBBY_MAX;
    const unsigned per = m->video.crt_filter == VIDEO_CRT_GRAMPA && cap > 8u ? 8u : XP_LOBBY_MAX, pages = (cap + per - 1u) / per;
    const unsigned page = m->mp_lobby_page < pages ? m->mp_lobby_page : pages - 1u;
    char head[32];
    lang_snprintf(head, sizeof head, "PLAYERS  %u / %u", n, cap);
    s->text(s->user, MW_FONT_SMALL, XP_LOBBY_X, XP_LOBBY_HEADER_Y, head, MW_WHITE, 100);
    if (pages > 1u) {
        char pg[24];
        lang_snprintf(pg, sizeof pg, "L  %u / %u  R", page + 1u, pages);
        mw_text_right(s, MW_FONT_SMALL, XP_LOBBY_X + XP_LOBBY_W - 6, XP_LOBBY_HEADER_Y, pg, MW_MUTE, 100);   /* one right edge with HOST */
    }
    if (experimental) s->text(s->user, MW_FONT_SMALL, XP_LOBBY_X, XP_LOBBY_NOTE_Y, "Experimental: 16 players.", MW_MUTE, 100);
    xp_lobby_cell_t cell[XP_LOBBY_MAX];
    uint8_t team[XP_LOBBY_MAX];
    for (unsigned i = 0; i < n; i++) team[i] = (uint8_t)(pl[i].team > 0);
    xp_lobby_layout(n, cap, teams, team, XP_LOBBY_X, XP_LOBBY_W, XP_LOBBY_TOP, cell);
    const int rp = panel_pct(MW_FONT_ITEM, 10);
    for (unsigned i = page * per; i < cap && i < (page + 1u) * per; i++) {
        xp_lobby_cell_t c = cell[i];
        if (pages > 1u) c.y = (int16_t)(XP_LOBBY_TOP + (int)(i - page * per) * XP_LOBBY_PITCH);   /* a page is a plain run, no team gap */
        if (i >= n) { s->rect(s->user, c.x, c.y, c.w, c.h, XP_LOBBY_OPEN_ARGB); continue; }
        const lobby_pl_t *q = &pl[i];
        s->rect(s->user, c.x, c.y, c.w, c.h, MW_CARD);
        {   /* the full banner (b26 call, Gouache FINAL PASS 11-30): the slot colour (a team's hue, else the armour colour) as one wash across the whole card, alpha 150 at the left to 40 at the right; no strip, no outline.
             * Legibility: the colour is scaled to a luma of 100 or less (same hue; a yellow turns olive), the red banner's own. A flat alpha 90 rect is the fallback if the gradient speckles on a TV. */
            const uint32_t hue = teams && q->team >= 0 ? (q->team ? MP_TEAM_BLUE : MP_TEAM_RED) : q->stripe;
            unsigned r = hue >> 16 & 255u, g = hue >> 8 & 255u, b = hue & 255u;
            const unsigned luma = (r * 299u + g * 587u + b * 114u) / 1000u;
            if (luma > 100u) { r = r * 100u / luma; g = g * 100u / luma; b = b * 100u / luma; }
            const uint32_t rgb = r << 16 | g << 8 | b;
            mw_grad(s, c.x, c.y, c.w, c.h, (150u << 24) | rgb, (40u << 24) | rgb);
        }
        if (q->you) s->rect(s->user, c.x - 4, c.y, 1, c.h, MW_ACCENT);
        const int base = c.y + c.h - (c.h - 10) / 2 - 1;
        int right = c.x + c.w - 6;
        const char *word = q->host ? "HOST" : q->ready == 1 ? "READY" : q->ready == 0 ? "NOT READY" : NULL;
        const int word_w = word ? tw(s, MW_FONT_SMALL, word, 100) + LOBBY_NAME_GAP : 0;
        const int bars_w = q->bars ? LOBBY_BARS_W : 0;
        /* the name gets what the right-hand words and bars leave, and shrinks to fit it */
        const int name_room = c.w - LOBBY_NAME_INSET - LOBBY_NAME_GAP - word_w - bars_w;
        /* the whole name, never cut: a long one is drawn smaller (a player name is raw text) */
        const int name_pct =
            mw_fit_scale(s, MW_FONT_ITEM, q->name, name_room, rp, LOBBY_NAME_FLOOR_PCT);
        lang_raw++;
        s->text(s->user, MW_FONT_ITEM, c.x + LOBBY_NAME_INSET, base, q->name,
                q->host || q->ready != 0 ? MW_WHITE : LOBBY_NAME_DIM, name_pct);
        lang_raw--;
        if (q->bars) { lobby_bars(s, right, base, q->bars); right -= LOBBY_BARS_W; }
        if (word) mw_text_right(s, MW_FONT_SMALL, right, base, word, q->host ? MW_MUTE : q->ready == 1 ? MW_WHITE : MW_MUTE, 100);   /* NOT READY: MUTE on a banner (Gouache 11-30) */
    }
}
/* the room from what the page has: a PC host's roster past two players (menu_xp_roster: teams, no ready wire, no bars), else the view's plates (a DC-hosted room has the ready wire;
 * the host's page shows every guest's bars, a guest's the host row's; a PC host's room none). host_view: this console hosts. */
static void lobby_room_draw(const page_t *p, const menu_t *m, const menu_net_view_t *v, int host_view) {
    lobby_pl_t pl[XP_LOBBY_MAX];
    unsigned n = 0, cap = 0;
    int teams = 0, experimental = 0;
    const int native = menu_mp_crossplay_on(m);
#if DCE_OPENCE
    const menu_xp_roster_t *xr = m->mp_native && menu_xp_roster ? menu_xp_roster() : NULL;
    if (xr && xr->players > 2u && (host_view || v->players)) {
        n = xr->players < XP_LOBBY_MAX ? xr->players : XP_LOBBY_MAX;
        cap = xr->capacity > n ? xr->capacity : n;
        teams = xr->teams;
        experimental = xr->capacity == XP_LOBBY_EXPERIMENTAL_CAP;
        for (unsigned i = 0; i < n; i++) {
            const unsigned a = xr->colour[i];
            pl[i] = (lobby_pl_t){ xr->name[i], a < MP_PROFILE_COLOURS ? 0xff000000u | mp_profile_colours[a] : MP_TEAM_FFA_EDGE, (int8_t)(xr->teams ? (xr->team[i] & 1) : -1), -1, i == 0, i == xr->you, 0 };
        }
    }
#endif
    if (!n) {
        for (unsigned i = 0; i < NET_MAX_HUMANS && n < XP_LOBBY_MAX; i++) {
            const net_play_slot_t *sl = &v->slots[i];
            if (!sl->present) continue;
            const int bars = host_view ? !sl->is_you : sl->is_host && !native;   /* only a measure that exists: a PC host's room has none */
            pl[n++] = (lobby_pl_t){ sl->name, net_plate_argb(sl->colour), -1, native ? -1 : sl->ready, sl->is_host, sl->is_you, (uint8_t)(bars ? net_bars_lit(sl->quality) : 0) };
        }
        cap = v->capacity;
    }
    lobby_room(p, m, pl, n, cap, teams, experimental);
}
/* the dial-up note as two facts (one line would leave the panel), pushed on f; returns the count */
static int lobby_modem_facts(const menu_net_view_t *v, lobby_fact_t *f, int nf) {
    if (v->link != NET_LINK_MODEM || !v->vehicles || nf + 2 > LOBBY_FACTS_MAX) return nf;
    f[nf++] = (lobby_fact_t){ NULL, "update less often" };   /* bottom up */
    f[nf++] = (lobby_fact_t){ NULL, "Dial-up compatibility mode: vehicles" };
    return nf;
}
/* the bottom: the status line (an error white, else mute), the facts upward from it, f[0] the lowest */
static void lobby_bottom(const page_t *p, const char *line, int error, const lobby_fact_t *f, int nf) {
    const mw_sink_t *s = p->s;
    const int room = PANEL_VALUE_R - PANEL_TEXT_X;
    if (line) mw_text_fit(s, MW_FONT_SMALL, PANEL_TEXT_X, LOBBY_LINE_Y, line, error ? MW_WHITE : MW_MUTE, room, 100, 80, 0);
    for (int i = 0; i < nf; i++) {
        const int y = LOBBY_LINE_Y - (i + 1) * LOBBY_FACT_PITCH;
        if (!f[i].label) { mw_text_fit(s, MW_FONT_SMALL, PANEL_TEXT_X, y, f[i].text, MW_MUTE, room, 100, 80, 0); continue; }
        s->text(s->user, MW_FONT_SMALL, PANEL_TEXT_X, y, f[i].label, MW_MUTE, 100);
        const int lw = tw(s, MW_FONT_SMALL, f[i].label, 100) + tw(s, MW_FONT_SMALL, " ", 100);
        mw_text_fit(s, MW_FONT_SMALL, PANEL_TEXT_X + lw, y, f[i].text, MW_WHITE, room - lw, 100, 80, 0);
    }
}
/* the STATUS row's words where the link went wrong, in a sentence (Gouache 11-30: "Game data check failed.", white, no red, no caps); NULL: nothing wrong */
static const char *lobby_error(const menu_net_view_t *v, char *out, size_t cap) {
    const char *w = v->data_error ? net_link_status(v) : v->error ? net_error_text(v->error) : NULL;
    if (!w) return NULL;
    lang_snprintf(out, cap, "%s.", w);
    lobby_case(out, 0);
    return out;
}

static void page_mp_host(page_t *p, const menu_t *m) {
    const menu_net_view_t *v = &m->mp_net;
    md_xp_roster = xp_roster_on(m);
    char addr[16];   /* F-MP-PUBADDR: HEAD-TO-HEAD (IP) shows the PUBLIC address only (pub_ip is 0 for every private / shared range); LOCAL (LAN) its own, below; a listed host none */
    const char *addr_note = NULL;
    host_address(v, addr, &addr_note);
    lobby_begin(p, v);
    const int joined = net_joined(v), change = v->round_room, rows = change ? 3 : 2, row = m->mp_host_row < rows ? m->mp_host_row : rows - 1;
    const int alone_bots = !joined && m->mp_kind != MP_KIND_FIND && !menu_mp_crossplay(m) && menu_mp_net_bots(m) > 0;   /* alone on a typed host: START is the match with bots, never alone with none (#531), not with PC CROSSPLAY */
    list_row_ex(p, 0, "START", NULL, row == 0, v->can_start || alone_bots ? 0 : LIST_DIM | LIST_GATED);   /* every guest ready: the network match; faint, no bright bar, until it can start (Gouache 11-30) */
    if (change) list_row_ex(p, 1, "CHANGE GAME", NULL, row == 1, 0);   /* F-MP-ROOM-RULES: a room back from a match */
    list_row_ex(p, rows - 1, "LEAVE", NULL, row == rows - 1, 0);
    lobby_fact_t f[LOBBY_FACTS_MAX];
    int nf = 0;
    char ln[32], err[48];
    if (m->mp_kind == MP_KIND_H2H && v->pub_ip) f[nf++] = (lobby_fact_t){ "ADDRESS", addr };   /* the field's own digits (JOIN types them so); a listed host (FIND MATCH) shows none */
    else if (m->mp_kind == MP_KIND_LAN && v->ip) {
        char lan[16];
        net_ip_text(v->ip, lan);
        lang_snprintf(ln, sizeof(ln), "%s : %05u", lan, v->port ? (unsigned)v->port : (unsigned)NET_PORT_DEFAULT);
        f[nf++] = (lobby_fact_t){ "ADDRESS", ln };
        addr_note = "Others on your network type this address.";
    }
    lobby_info(p, v, -1);   /* MAP, GAME, SCORE, VEHICLES */
    const char *line;
    if (v->players) {   /* the link is up: the cards */
        nf = lobby_modem_facts(v, f, nf);
        lobby_room_draw(p, m, v, 1);   /* the room's column on the right: every size, a PC host's roster past two players included */
        line = v->can_start ? "Everyone is ready." : joined ? "Start when everyone is ready." : alone_bots ? "Everyone is ready." : MP_ALONE_SOLO;
        if (!joined && m->mp_kind == MP_KIND_H2H && !v->pub_ip) line = addr_note;   /* no public address: the router's words, until someone joins */
    } else {   /* opening: the words the card said, on the line */
        line = v->checking ? (v->checking == 3 ? "Finishing cancellation." : "Checking the game files. Please wait.") :
               v->ind.state == NET_IND_CONNECTING ? "Opening the connection." : v->ind.state == NET_IND_LEAVING ? "Closing the connection." :
               m->mp_kind == MP_KIND_FIND ? (v->lost || v->error ? "Go back and HOST to try again." : "Opening your match.") : addr_note;
    }
    const char *bad = v->data_error || (v->error && !v->players) ? lobby_error(v, err, sizeof err) : NULL;   /* no STATUS row in the LOBBY: its words on the line */
    lobby_bottom(p, bad ? bad : line, bad != NULL, f, nf);
    footer(p, hints_select, 2, NULL, 0);
}

/* the address with the digit being typed in brackets: "192.168.[0]01.020" */
static void net_digits_text(const menu_t *m, int at, int n, int dots, int edit_pos, char *out, size_t cap) {
    size_t k = 0;
    for (int i = 0; i < n && k + 4 < cap; i++) {
        if (dots && i && i % 3 == 0) out[k++] = '.';
        const int ed = edit_pos == at + i;
        if (ed) out[k++] = '[';
        out[k++] = (char)('0' + m->mp_join_digits[at + i] % 10);
        if (ed) out[k++] = ']';
    }
    out[k] = 0;
}

/* JOIN: the host's ADDRESS and PORT (typed digit by digit), JOIN, and STATUS (with the host's setup once joined) */
/* #484 (b25: a Delta host's join waited 21 s with no word): past MP_JOIN_QUIET_S of no answer the JOIN card says how long, and that B cancels. */
#define MP_JOIN_QUIET_S 30u
static const char *join_quiet_note(unsigned seconds) {
    static char note[64];
    lang_snprintf(note, sizeof note, "No answer for %u seconds.", seconds);
    return note;
}
static const mw_hint_t hints_cancel_join[1] = { { MW_BTN_B, "CANCEL" } };
static void page_mp_join(page_t *p, const menu_t *m) {
    const menu_net_view_t *v = &m->mp_net;
    md_xp_roster = xp_roster_on(m) && m->mp_join_row == MP_JOIN_GO;   /* the JOIN row's roster (the draw below) */
    const int edit = m->mp_join_edit ? m->mp_join_pos : -1, row = m->mp_join_row;
    char addr[24], port[12];
    net_digits_text(m, 0, MENU_MP_JOIN_ADDR, 1, edit, addr, sizeof(addr));
    net_digits_text(m, MENU_MP_JOIN_ADDR, MENU_MP_JOIN_PORT, 0, edit, port, sizeof(port));
    const char *st = net_link_status(v);
    if (v->ind.state == NET_IND_NONE && !v->lost && !v->error && !v->checking && !v->data_error) st = "";   /* nothing tried yet */
    if (v->lost && v->ind.state == NET_IND_NONE) st = "OFFLINE";
    if (!st) switch (v->status) {
        case NET_PLAY_JOINING: st = "JOINING..."; break;
        case NET_PLAY_JOINED: st = "JOINED, WAITING FOR HOST"; break;
        case NET_PLAY_PEER_QUIET: st = "WAITING FOR THE HOST"; break;
        case NET_PLAY_REFUSED: st = v->reason == NET_R_FULL || v->reason == NET_R_CLOSED ? "GAME FULL" : v->reason == NET_R_MAP ? "DIFFERENT MAP DATA" : "DIFFERENT VERSION"; break;
        case NET_PLAY_NO_ANSWER: st = "NO ANSWER"; break;
        case NET_PLAY_LOST: st = "CONNECTION LOST"; break;
        case NET_PLAY_ENDED: st = "THE HOST LEFT"; break;
        default: st = ""; break;
        }
#if DCE_OPENCE
    if (m->mp_native && !v->checking && !v->data_error && !v->error && v->ind.state != NET_IND_LEAVING) {
        switch (v->reason) {
        case MENU_NATIVE_WAIT_PLAYER: st = "WAITING FOR THE HOST"; break;   /* #428: the roster does not count this console yet; was "A SECOND PLAYER" (the POC's two-player wording) */
        case MENU_NATIVE_UNSUPPORTED: case MENU_NATIVE_RULES: case MENU_NATIVE_MAP: case MENU_NATIVE_MODE: st = "MATCH NOT AVAILABLE"; break;
        case MENU_NATIVE_GAME_PENDING: st = "WAITING FOR THE HOST"; break;   /* #428: matches work; was "NO MATCHES YET" */
        case MENU_NATIVE_REJECTED: st = "HOST REFUSED THE CONNECTION"; break;
        case MENU_NATIVE_NO_VPN: case MENU_NATIVE_PASSWORD: case MENU_NATIVE_NOT_OPEN: case MENU_NATIVE_DISCORD: case MENU_NATIVE_ADDRESS_FULL: st = "HOST REFUSED THE CONNECTION"; break;
        case MENU_NATIVE_FULL: st = "GAME FULL"; break;   /* the legacy refusal's own status above (NET_PLAY_REFUSED) */
        case MENU_NATIVE_CONNECTION: st = "CONNECTION ENDED"; break;
        case MENU_NATIVE_GAME_RUNNING: st = "GAME ALREADY RUNNING"; break;
        case MENU_NATIVE_GAME_OVER: st = "GAME OVER"; break;   /* C13 interim: the same words as the report's title (lang row exists) */
        case MENU_NATIVE_SETUP: st = "ONLINE SETUP NEEDED"; break;
        case MENU_NATIVE_VERSION: st = "HOST VERSION DIFFERS"; break;
        default: break;
        }
    }
#endif
    if (net_joined(v)) {   /* #487 LOBBY: the guest's room: one row, LEAVE (A or B); the host's setup quiet under it; every present name white (a guest knows no file checks) */
        md_xp_roster = xp_roster_on(m);
        lobby_begin(p, v);
        {   /* 12-03: which room this is, on the title line after LOBBY (the host's own text: no translation), cut to fit before the connection word */
            const char *room = menu_net_room_name ? menu_net_room_name() : NULL;
            if (room) {
                const int x = PANEL_TEXT_X + tw(p->s, MW_FONT_HEADER, "LOBBY", panel_pct(MW_FONT_HEADER, 12)) + 12, width = md_lobby_right - 12 - x;
                if (width > 40) {
                    lang_raw++;
                    if (width != md_room.width || strcmp(room, md_room.name)) {   /* Lead: the cut once a name or width change, not each frame */
                        mw_sink_t cut = *p->s; cut.text = md_room_cut;
                        size_t n = strlen(room); if (n > sizeof md_room.name - 1u) n = sizeof md_room.name - 1u;
                        dce_memcpy(md_room.name, room,
                            n); md_room.name[n] = 0; md_room.width = width;
                        mw_text_fit(&cut, MW_FONT_ITEM, 0, 0, room, MW_MUTE, width, 100, 70, 0);
                    }
                    p->s->text(p->s->user, MW_FONT_ITEM, x, LOBBY_TITLE_Y, md_room.cut, MW_MUTE, md_room.pct);
                    lang_raw--;
                }
            }
        }
        const int grows = menu_mp_lobby_guest_rows(m), grow = m->mp_host_row < grows ? m->mp_host_row : grows - 1;
        if (grows > 1 && menu_mp_crossplay_on(m)) list_row_ex(p, 0, "START SOONER", NULL, grow == 0, v->can_start & 2 ? 0 : LIST_DIM | LIST_GATED);   /* C10/L7: a PC player host; faint until pressable */
        else if (grows > 1) list_row_ex(p, 0, mp_lobby_my_ready_view(v) ? "NOT READY" : "READY", NULL, grow == 0, v->verified ? 0 : LIST_DIM | LIST_GATED);   /* faint until this console's own file check is done */
        list_row_ex(p, grows - 1, "LEAVE", NULL, grow == grows - 1, 0);
        lobby_fact_t f[LOBBY_FACTS_MAX];
        int nf = 0;
#if DCE_OPENCE
        if (!m->mp_native || v->reason == MENU_NATIVE_GAME_PENDING || v->reason == MENU_NATIVE_WAIT_PLAYER || v->reason == MENU_NATIVE_RULES || v->reason == MENU_NATIVE_MODE)   /* #489: a roster still settling keeps the host's game (menu_native_details.h); #501: a refused game's setup too */
#endif
            lobby_info(p, v, lobby_time_limit(m));   /* the host's match: MAP, GAME, SCORE, VEHICLES, a PC host's TIME (C5) */
        nf = lobby_modem_facts(v, f, nf);
        const int ready_rows = grows > 1 && !menu_mp_crossplay_on(m);   /* a DC host's READY row (C10/L7: a PC host's row is START SOONER, its line stays the wait) */
        const char *line = ready_rows && !v->verified ? "Checking the game files. Please wait." : ready_rows && !mp_lobby_my_ready_view(v) ? "Tell the host when you are set." : "Waiting for the host to start.";   /* Gouache 11-30, Cortana's lobby notes */
#if DCE_OPENCE
        char starts[48];   /* C7: the host's countdown (packet 7 seconds), while it runs */
        /* a dedicated PC server has no host player to ask: its own countdown starts the match,
         * so LEAVE is the only row */
        if (m->mp_native && grows == 1 && menu_mp_crossplay_on(m))
            line = "The server starts the match. You do not need to ready up.";
        if (m->mp_native && v->starts_in) {
            if (v->starts_in == 1) lang_snprintf(starts, sizeof starts, "Game starts in 1 second.");
            else lang_snprintf(starts, sizeof starts, "Game starts in %u seconds.", (unsigned)v->starts_in);
            line = starts;
        }
        if (m->mp_native && v->reason == MENU_NATIVE_UNSUPPORTED) line = "Choose another game type.";
        if (m->mp_native && v->reason == MENU_NATIVE_RULES) line = "This server's rules are not supported.";   /* #501: the cause, in plain words */
        if (m->mp_native && v->reason == MENU_NATIVE_MAP) line = "This server's map is not available.";
        if (m->mp_native && v->reason == MENU_NATIVE_MODE) line = "Mode not currently supported";   /* #538; the wording: decision 2026-12-10 */
#endif
        lobby_room_draw(p, m, v, 0);
        lobby_bottom(p, line, 0, f, nf);
        footer(p, hints_select, 2, NULL, 0);
        return;
    }
    const int h2h = m->mp_kind == MP_KIND_H2H, listed = m->mp_join_listed, rows = listed ? 1 : menu_mp_join_rows(m);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    if (h2h) mp_title(p, "MULTIPLAYER", "HEAD-TO-HEAD (IP)", "OFFLINE"); else if (m->mp_kind == MP_KIND_LAN) mp_title(p, "LOCAL (LAN)", listed ? "JOIN" : "JOIN BY ADDRESS", "OFFLINE"); else mp_title(p, find_title(m), menu_directory_modem && listed && menu_directory_modem(m) ? "MODEM RESTRICTED" : listed ? "JOIN" : "DIRECT CONNECT", "OFFLINE");
#else
    if (h2h) mp_title(p, "MULTIPLAYER", "HEAD-TO-HEAD (IP)", "OFFLINE"); else if (m->mp_kind == MP_KIND_LAN) mp_title(p, "LOCAL (LAN)", listed ? "JOIN" : "JOIN BY ADDRESS", "OFFLINE"); else mp_title(p, find_title(m), listed ? "JOIN" : "DIRECT CONNECT", "OFFLINE");
#endif
    if (!listed) {
        list_row(p, MP_JOIN_ADDRESS, "ADDRESS", addr, row == MP_JOIN_ADDRESS);
        list_row(p, MP_JOIN_PORT, "PORT", port, row == MP_JOIN_PORT);
    }
    list_row_ex(p, listed ? 0 : MP_JOIN_GO, "JOIN", NULL, row == MP_JOIN_GO, net_joined(v) || v->status == NET_PLAY_JOINING ? LIST_DIM : 0);
    if (h2h && !listed) list_row(p, MP_JOIN_HOST, "HOST", NULL, row == MP_JOIN_HOST);
    const int st_base = p->list_top + rows * p->pitch;
    (void)net_line(p, st_base, "STATUS", net_diag_st(st), 0, 0);   /* the host's setup is the LOBBY's (#487) */
    card_t c = { 0 };
    switch (row) {
    case MP_JOIN_ADDRESS: c.name = "ADDRESS"; c.value = addr;
#if DCE_OPENCE
        c.note = m->mp_native ? "The PC host's address." : "The other console's address.";
#else
        c.note = "The other console's address.";
#endif
        break;
    case MP_JOIN_PORT: c.name = "PORT"; c.value = port; c.note = "Leave it unless your friend says otherwise."; break;
    case MP_JOIN_HOST: c.name = "HOST"; c.note = "Set up a match and wait for one console."; break;
    default:
        c.name = "JOIN";
        c.note = !m->mp_join_listed && (!menu_mp_join_ip(m) || !menu_mp_join_port(m)) ? "Set the host's address first." :
                 v->checking ? (v->checking == 3 ? "Finishing cancellation." : "Checking the game files. Please wait.") :
#if DCE_OPENCE
                 v->reason == MENU_NATIVE_SETUP ? "Online play is not set up on this console." :
                 v->reason == MENU_NATIVE_VERSION ? "The host runs another version. Update your disc, or ask the host to." :
                 v->reason == MENU_NATIVE_NO_VPN ? "This server doesn't allow VPNs." :   /* Chupathingy's words (halo_join_reasons.h JOIN_REASON_NO_VPN): rejection 8 / 9 */
                 /* F-MP-JOIN-REASONS-L8, the same file's sentences (src/net/join_reasons.h has the codes): 3 PASSWORD, 4 FULL, 5 NOT_OPEN, 10-12 DISCORD (the host's "with OpenCE" cut: no engine name in a note), 13 ADDRESS_FULL */
                 v->reason == MENU_NATIVE_PASSWORD ? "Password needed." :
                 v->reason == MENU_NATIVE_FULL ? "Game is full." :
                 v->reason == MENU_NATIVE_NOT_OPEN ? "Not taking players right now." :
                 v->reason == MENU_NATIVE_DISCORD ? "This server only lets in players who link a Discord account." :
                 v->reason == MENU_NATIVE_ADDRESS_FULL ? "Too many players from your address." :
#endif
                 (v->status == NET_PLAY_JOINING || v->ind.state == NET_IND_CONNECTING) && m->mp_join_wait_s >= MP_JOIN_QUIET_S ? join_quiet_note(m->mp_join_wait_s) :   /* #484 */
                 v->status == NET_PLAY_JOINING || v->ind.state == NET_IND_CONNECTING ? "Waiting for the host to answer." :
                 m->mp_join_listed && (v->lost || v->status == NET_PLAY_REFUSED || v->status == NET_PLAY_NO_ANSWER || v->error) ? "Go back and REFRESH to try again." :
                 v->lost ? "Connection lost. JOIN to try again." :
                 v->status == NET_PLAY_REFUSED || v->status == NET_PLAY_NO_ANSWER || v->error ? "Try again, or check the address." :
                 "Join that console's match.";
        break;
    }
#if DCE_OPENCE
    if (m->mp_native && row == MP_JOIN_GO) {
        if ((!v->busy || v->held) && !v->lost && !v->error && !v->data_error) c.note = "Connect to a compatible PC host.";
    }
    const menu_xp_roster_t *xr = menu_xp_roster ? menu_xp_roster() : NULL;
    if (m->mp_native && row == MP_JOIN_GO && v->players && xr && xr->players > 2u) {
        /* A PC host's roster past two players (broadband crossplay, up to 16): one column of cards on the right of the page (menu_xp_lobby.h,
         * SPEC 2026-11-20). The note stays in the panel, where the plates' note is. */
        xp_lobby_draw(p, xr);
        card_draw(p, &c);
    } else if (m->mp_native && row == MP_JOIN_GO && v->players) {
        const int top = md_panel ? md_rows_end + 32 : NET_PLATE_TOP;   /* UI-11: under the rows, inside the panel, as the lobby */
        for (unsigned i = 0; i < v->players && i < 2u; i++)   /* a PC host's native match: two plates */
        {
            net_plate(p, CARD_X, top + (int)i * NET_PLATE_PITCH, CARD_W, &v->slots[i], net_plate_argb(v->slots[i].colour));
            if (xr && (xr->dreamcast >> i & 1u) && v->slots[i].present)   /* the plate's name is at x + 16, YOU 8 px after it (net_plate) */
                p->s->text(p->s->user, MW_FONT_SMALL, CARD_X + 16 + tw(p->s, MW_FONT_ITEM, v->slots[i].name, 90) + (v->slots[i].is_you ? 8 + tw(p->s, MW_FONT_SMALL, "YOU", 100) : 0) + tw(p->s, MW_FONT_SMALL, " ", 100),
                           top + (int)i * NET_PLATE_PITCH + 19, MP_DC_MARK, MP_DC_MARK_ARGB, MP_DC_MARK_PCT);
        }
        mw_text_fit(p->s, MW_FONT_SMALL, CARD_X, top + 2 * NET_PLATE_PITCH + 18,
                    c.note, MW_MUTE, CARD_W, 100, 80, 0);
        if (xr && xr->capacity == XP_LOBBY_EXPERIMENTAL_CAP) mw_text_fit(p->s, MW_FONT_SMALL, CARD_X, top + 2 * NET_PLATE_PITCH + 36, "Experimental: 16 players.", MW_MUTE, CARD_W, 100, 80, 0);
    } else
#endif
    card_draw(p, &c);
    if (m->mp_join_edit) footer(p, hints_digit, 3, NULL, 0);
    else if (menu_net_joining && menu_net_joining()) footer(p, hints_cancel_join, 1, NULL, 0);   /* #484: B ends the join under way */
    else footer(p, hints_select, 2, NULL, 0);
}

/* LEAVE MULTIPLAYER: B on the MULTIPLAYER page with a link up (leaving closes it; on dial-up, the phone line) */
static const mw_hint_t hints_leave[2] = { { MW_BTN_A, "SELECT" }, { MW_BTN_B, "CANCEL" } };   /* Gouache 11-10: two rows need no UP/DOWN hint; B CANCEL and the version fit in both themes */
static void page_mp_leave(page_t *p, const menu_t *m) {
    const menu_net_view_t *v = &m->mp_net;
    const int leave = m->mp_leave_row == MP_LEAVE_DISCONNECT;
    mp_title(p, "MULTIPLAYER", "LEAVE", "CONNECTION LOST");
    list_row(p, MP_LEAVE_STAY, "STAY CONNECTED", NULL, !leave);
    list_row_ex(p, MP_LEAVE_DISCONNECT, "DISCONNECT", NULL, leave, menu_net_joining && menu_net_joining() ? LIST_DIM : 0);   /* #484: greyed while a join is under way */
    card_t c = { 0 };
    c.name = leave ? "DISCONNECT" : "STAY CONNECTED";
    c.note = !leave ? "Back to the multiplayer screen." : net_joined(v) ? "Ends the game for the other player too." : "Closes the connection.";
    /* DISCONNECT pressed: the line is hung up on the close thread (up to 7 s on the modem), so the page says so until the link is down. */
    if (m->mp_start_wait == 2 || v->ind.state == NET_IND_LEAVING) { c.name = "DISCONNECTING"; c.note = "Hanging up. Please wait."; }
    card_draw(p, &c);
    footer(p, hints_leave, 2, NULL, 0);
}
static const mw_hint_t hints_check_vmu[2]={{MW_BTN_A,"CHECK VMU"},{MW_BTN_B,"BACK"}};
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
#include "net/directory_console_text.h"
static const mw_hint_t hints_set_up[2]={{MW_BTN_A,DCON_TEXT_BUTTON},{MW_BTN_B,"BACK"}};
static const mw_hint_t hints_setup_renew[2]={{MW_BTN_A,"RENEW NOW"},{MW_BTN_B,"BACK"}};
/* A on the card's row does what the card needs (menu_net.c online_begin): SET UP gathers, RENEW NOW syncs the intact record, the rest checks again. */
#define ONLINE_HINTS (menu_online_view()->state==DSET_NEEDS_TRANSFER?hints_set_up:menu_online_view()->state==DSET_RENEW?hints_setup_renew:hints_check_vmu)
#else
#define ONLINE_HINTS hints_check_vmu
#endif
static int online_setup_card(card_t *c,char slot[16],char note[96]) {
    const directory_setup_view_t *v=menu_online_view?menu_online_view():NULL;
    if(!v||v->state==DSET_IDLE||v->state==DSET_CANCELLED||v->state==DSET_READY)return 0;
    c->name="SET UP ONLINE PLAY";c->adjustable=0;c->options=NULL;c->option_count=0;
    if(v->state==DSET_NO_CARD)strcpy(slot,"NO VMU");
    else if(v->state==DSET_CHECKING)strcpy(slot,"CHECKING VMU");
    else lang_snprintf(slot,16,"VMU %c%u",'A'+v->port,v->unit);
    c->value=slot;
    switch(v->state) {
    case DSET_CHECKING:c->note="Checking online-play setup...";break;
    case DSET_NO_CARD:c->note="Insert a VMU to continue.";break;
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    case DSET_NEEDS_TRANSFER:c->note=DCON_TEXT_OFFER;break;
    case DSET_SYNC:case DSET_CONNECTING:c->note=DCON_TEXT_CONNECTING;break;
    case DSET_SAVING:c->note=DCON_TEXT_SAVING;break;
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG && defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    case DSET_SETUP_FAILED: {
        extern void directory_console_last_text(char *,size_t);
        char last[64];directory_console_last_text(last,sizeof last);
        lang_snprintf(note,96,"Could not finish. %s",last);c->note=note;
        break;
    }
#else
    case DSET_SETUP_FAILED:c->note=DCON_TEXT_FAILED;break;
#endif
#else
    case DSET_NEEDS_TRANSFER:c->note="Online-play setup cannot be created in this build.";break;
#endif
    case DSET_CLOCK:c->note="Set the console clock, then check again.";break;
    case DSET_RENEW:c->note="Online-play setup needs to be renewed.";break;
    case DSET_CORRUPT:c->note="Online-play setup could not be verified.";break;
    case DSET_FULL:
        lang_snprintf(note,96,v->needed==1?"%u free block required for online setup.":"%u free blocks required for online setup.",v->needed);c->note=note;break;
    case DSET_CHANGED:c->note="The VMU changed. Checking again...";break;
    default:c->note="Could not read this VMU. Reinsert it.";break;
    }
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    if(v->state==DSET_SYNC||v->state==DSET_CONNECTING||v->state==DSET_SAVING)return 1;
#endif
    return v->state==DSET_CHECKING?1:2;
}
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
/* Days since 1970-01-01 to a date (Hinnant's civil_from_days), for the "valid until" line. */
static void setup_date(uint32_t utc, char out[16]) {
    uint32_t z = utc / 86400u + 719468u, era = z / 146097u, doe = z - era * 146097u;
    const uint32_t yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u, doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    const uint32_t mp = (5u * doy + 2u) / 153u, d = doy - (153u * mp + 2u) / 5u + 1u, mo = mp < 10u ? mp + 3u : mp - 9u, y = yoe + era * 400u + (mo <= 2u);
    /* The % keep GCC's width check inside 16 bytes (-Wformat-truncation); y < 2107, mo 1..12 and d 1..31 are unchanged by them. */
    lang_snprintf(out, 16, "%04u-%02u-%02u", (unsigned)(y % 10000u), (unsigned)(mo % 100u), (unsigned)(d % 100u));
}
static const mw_hint_t hints_setup_wait[1] = { { MW_BTN_B, "CANCEL" } };
/* #339 (Gouache 2026-11-14): a failed setup's held reason, what happened then what to do. A dropped link says so, unless the disc or the console failed first. */
static const char *online_why_note(unsigned why, int lost) {
    if (lost && why != DWHY_NO_CONFIG && why != DWHY_NO_VMU && why != DWHY_MEMORY) return DCON_TEXT_LOST;
    switch (why) {
    case DWHY_NO_CONFIG: return DCON_TEXT_NO_CONFIG;
    case DWHY_NO_NETWORK: return DCON_TEXT_NO_NETWORK;
    case DWHY_SERVER: return DCON_TEXT_SERVER;
    case DWHY_VERIFY: return DCON_TEXT_VERIFY;
    case DWHY_VMU_SAVE: return DCON_TEXT_VMU_SAVE;
    case DWHY_NO_VMU: return DCON_TEXT_NO_VMU;
    case DWHY_MEMORY: return DCON_TEXT_MEMORY;
    case DWHY_DAMAGED: return DCON_TEXT_DAMAGED;
    case DWHY_CLOCK: return DCON_TEXT_CLOCK;
    default: return DCON_TEXT_FAILED;
    }
}
/* The dot alone at the header's right end, no word and no bars (ONLINE SETUP, Gouache 11-10: the full title keeps its size; the page's note says the state).
 * lost_said: the page's note says the link was lost; a lost link shows its red dot only then (red beside calm words tells two stories). */
static void net_indicator_dot(const page_t *p, const menu_net_view_t *v, int lost_said) {
    int quality = NET_Q_OKAY;   /* CONNECTING, JOINING, LEAVING */
    switch (v->ind.state) {
    case NET_IND_CONNECTING: case NET_IND_JOINING: case NET_IND_LEAVING: break;
    case NET_IND_WAITING: case NET_IND_ONLINE: quality = v->ind.quality; break;
    default: if (!lost_said) return; quality = NET_Q_BAD; break;   /* NET_IND_LOST, or no link after a lost one */
    }
    if (!net_blinks(v) || !((p->info->now / NET_BLINK_MS) & 1u)) net_dot(p->s, PANEL_VALUE_R - 4, NET_IND_BASE - 5, net_q_colour(quality));
}
/* MULTIPLAYER > ONLINE SETUP: one row (the card's action) and a card with the status. Set up: the VMU and the date it is valid until (every time the
 * console goes online it renews itself, so an active player never sees it lapse); not set up: the offer, then the gather, link and save of online_setup_card. */
static void page_mp_setup(page_t *p, const menu_t *m) {
    const directory_setup_view_t *v = menu_online_view ? menu_online_view() : NULL;
    static char slot[16], note[96], when[16];
    card_t c = { 0 };
    list_item_t row = { "CHECK VMU", NULL, 0, 0 };
    const mw_hint_t *hints = hints_select; int hint_count = 2;   /* Gouache 11-10: the row names what A does, the footer says A SELECT (the version keeps its place) */
    mp_title(p, "MULTIPLAYER", "ONLINE SETUP", NULL);   /* one title at one size, whatever the link does: the dot alone beside it */
    const int lost = m->mp_net.lost || m->mp_net.ind.state == NET_IND_LOST;
    const int held = v && v->why;   /* #339: a failed setup's reason stays up until a button press, whatever a later check of the card found */
    net_indicator_dot(p, &m->mp_net, lost && v && (v->state == DSET_SETUP_FAILED || held));
    const int idle = !v || v->state == DSET_IDLE || v->state == DSET_CANCELLED;
    if (held) {
        c.name = "ONLINE SETUP";
        if (v->why != DWHY_NO_VMU && v->why != DWHY_NO_CONFIG) { lang_snprintf(slot, sizeof slot, "VMU %c%u", 'A' + v->port, v->unit); c.value = slot; }
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG && defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
        { extern void directory_console_last_text(char *,size_t); char last[64]; directory_console_last_text(last, sizeof last); lang_snprintf(note, sizeof note, "Could not finish. %s", last); c.note = note; }
#else
        c.note = online_why_note(v->why, lost);
#endif
        row.label = "TRY AGAIN";
    } else if (!idle && v->state == DSET_READY) {
        c.name = "ONLINE SETUP";
        lang_snprintf(slot, sizeof slot, "VMU %c%u", 'A' + v->port, v->unit);
        c.value = slot;
        if (v->until) { setup_date(v->until, when); lang_snprintf(note, sizeof note, "Set up. Valid until %s. It renews each time you go online.", when); }
        else lang_snprintf(note, sizeof note, "Set up on this VMU. It renews each time you go online.");
        c.note = note;
        row.label = "RENEW NOW";
    } else if (idle) {
        c.name = "ONLINE SETUP"; c.note = "Checking the VMU..."; row.dim = LIST_DIM; hints = hints_setup_wait; hint_count = 1;
    } else {
        const int kind = online_setup_card(&c, slot, note);   /* 1: checking, 2: needs the player */
        c.name = "ONLINE SETUP";
        if (kind == 1 || v->state == DSET_SYNC || v->state == DSET_CONNECTING || v->state == DSET_SAVING) { row.label = "SETTING UP..."; row.dim = LIST_DIM; hints = hints_setup_wait; hint_count = 1; }
        else if (v->state == DSET_NEEDS_TRANSFER) row.label = DCON_TEXT_BUTTON;
        else if (v->state == DSET_RENEW) row.label = "RENEW NOW";   /* owner 11-09: was CHECK VMU only, a dead end */
        else if (v->state == DSET_SETUP_FAILED || v->state == DSET_CLOCK) row.label = "TRY AGAIN";   /* Gouache 11-10: CHECK VMU only on a VMU fault */
        if (v->state == DSET_CONNECTING && m->mp_net.ind.state == NET_IND_CONNECTING && m->mp_net.trying == NET_LINK_MODEM) c.note = DCON_TEXT_DIALLING;
#if !(defined(NET_MODEM_DIAG) && NET_MODEM_DIAG && defined(SERIAL_VERBOSE) && SERIAL_VERBOSE)
        if (v->state == DSET_SETUP_FAILED && lost) c.note = DCON_TEXT_LOST;   /* a red dot never says it alone */
#endif
    }
    list_row_at(p, p->list_top, &row, !(row.dim & LIST_DIM), 0);   /* a status row (dim) takes no bar: nothing to press */
    card_draw(p, &c);
    footer(p, hints, hint_count, NULL, 0);
}
#endif
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
#include "net/crossplay_catalog.h"
#include "net/crossplay_modem_limits.h"
/* Public list wording. 0: the shared DCE wording fits this state. modem: the link up is a modem. */
static int public_browser_card(card_t *c, const directory_browser_view_t *v, int selected, int modem, char *note, size_t size) {
    /* enum crossplay_reason. Gouache's words (2026-11-19; sentence case, a period, under 40 characters) where Chupathingy has no string of its own, Chupathingy's
     * (halo_join_reasons.h) where it has. NULL: composed below (capacity, map, modem players), or never shown with this list (stale: the list carries no age;
     * dedicated: this build refuses no dedicated server). */
    static const char *const reasons[] = {
        "Not taking players right now.", NULL, "The host is on another version.", NULL, NULL, "Slayer only.",
        NULL, "Modem: no vehicles.", "Modem: Slayer only.", NULL, "Game is full.", "Needs broadband.", "Public games: not joinable here.", NULL };
    if (v->error == DB_ERR_ENTROPY) { c->note = "Needs VMU online setup. Press A on REFRESH."; return 1; }
    (void)modem;
    /* The page's own refetch failed and the last list is still shown (crossplay_provider.c): REFRESH's note says so (Gouache's words: no counter). */
    if (v->update_failed && selected == 0 && (v->state == DB_READY || v->state == DB_EMPTY)) { c->note = "List did not update. Showing the last one."; return 1; }
    /* A disc without XPPINS.CFG names no official server: the list's head row says so, on a modem and on broadband alike (Gouache: one line, in the header). */
    if (!v->pins && selected == 0 && (v->state == DB_READY || v->state == DB_EMPTY)) { c->note = "No official servers on this disc."; return 1; }
    if (v->state == DB_EMPTY) { c->note = "No games are listed right now."; return 1; }
    if (v->state == DB_ERROR) {
        c->note = v->error == DB_ERR_CA ? DCON_TEXT_NO_CONFIG :
                  v->error == DB_ERR_ENTROPY ? "Needs VMU online setup. Press A on REFRESH." :
                  v->error == DB_ERR_CLOCK ? "Set the console clock before connecting." :
                  v->error == DB_ERR_VERIFY ? "Could not verify the game list's certificate." :
                  v->error == DB_ERR_PROTOCOL ? "The game list could not be read. Try REFRESH." :
                  v->error == DB_ERR_MEMORY ? "Not enough memory to load games." :
                  v->error == DB_ERR_JOIN ? "Couldn't connect to the host." :   /* Chupathingy's own words */
                  "Could not reach the game list. Try REFRESH.";   /* one line for the player whatever the cause (a name that did not resolve too): the cause is the serial XPLIST row's error= */
        return 1;
    }
    if (selected >= 1 && selected - 1 < (int)v->count && v->state != DB_LOADING) {
        const directory_browser_row_t *r = &v->rows[selected - 1];
        /* Chupathingy's own words for a refusal (halo_join_reasons.h): the map by its name; a host past the newest version this console joins needs an update here
         * (JOIN_REASON_NEEDS_UPDATE), one below the lowest is "older" (HOST_OLDER), any other "another" (OTHER_VERSION: the reasons[] entry). */
        const crossplay_limits_t *lim = crossplay_limits();
        const unsigned lowest = lim->broadband_version && lim->broadband_version < lim->network_version ? lim->broadband_version : lim->network_version;
        const unsigned highest = lim->delta_last > lim->network_version ? lim->delta_last : lim->network_version;   /* 44: the newest OpenCE release */
        char made[56];   /* the refusals that carry a name or a number */
        made[0] = 0;
        if (r->reason == CP_REASON_MAP) lang_snprintf(made, sizeof made, "Map not installed: %s.", r->map);
        else if (r->reason == CP_REASON_CAPACITY) lang_snprintf(made, sizeof made, "Holds %u. You can join %u.", (unsigned)r->capacity, (unsigned)lim->max_capacity);
        else if (r->reason == CP_REASON_MODEM_PLAYERS) lang_snprintf(made, sizeof made, "Modem: up to %u players.", (unsigned)CROSSPLAY_MODEM_MAX_PLAYERS);
        const char *why = made[0] ? made :
                          r->reason == CP_REASON_VERSION && r->version > highest ? "Needs a newer Chupathingy." :
                          r->reason == CP_REASON_VERSION && r->version < lowest ? "The host is on an older version." :
                          r->official && r->joinable ? "OFFICIAL SERVER" :
                          r->joinable && r->capacity > XP_LOBBY_EXP_CAP ? "EXP" :
                          r->joinable && r->capacity > OPENCE_XP_TESTED_PLAYERS ? "EXPERIMENTAL 16" :   /* 2026-11-19: more slots than a console has proven */
                          r->reason < sizeof reasons / sizeof reasons[0] ? reasons[r->reason] : NULL;
        lang_snprintf(note, size, "%s  %s  v%u%s%s", r->map, r->mode, r->version, why ? "  " : "", why ? why : "");
        c->note = note;
        c->tag = host_tag_text(menu_xp_row_host_tag ? menu_xp_row_host_tag((unsigned)(selected - 1)) : 0);   /* #493: the details pane's first line */
        return 1;
    }
    if (selected == 0 && v->pages > 1 && v->state != DB_LOADING) {
        lang_snprintf(note, size, "%u games%s. Left and right change page.", v->total, v->partial ? " shown of more" : "");
        c->note = note;
        return 1;
    }
    return 0;
}
#endif
static void page_mp_browser(page_t *p, const menu_t *m) {
    const directory_browser_view_t *v = menu_directory_view ? menu_directory_view() : NULL;
    const unsigned count = v && v->count <= DIRECTORY_BROWSER_ROWS ? v->count : 0;
    list_item_t rows[DIRECTORY_BROWSER_ROWS + 1] = {{0}};
    char slots[DIRECTORY_BROWSER_ROWS][8];
    rows[0].label = "REFRESH";
    /* #467: while the list is being fetched REFRESH is greyed (nothing to press), takes no bar (the ONLINE SETUP status row's rule) and its dots step. */
    const int busy = v && v->state == DB_LOADING;
    if (busy) rows[0].dim = LIST_DIM | LIST_BUSY;
    else if (menu_net_join_busy && menu_net_join_busy()) rows[0].dim = LIST_DIM;   /* #484: a join under way or closing: no fetch beside it (menu.c) */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    char page_text[24];
    static char public_note[128];
    const int public_list = menu_mp_crossplay_on(m) && v;
    if (public_list && v->pages > 1) { lang_snprintf(page_text, sizeof page_text, "PAGE %u/%u", v->page + 1u, v->pages); rows[0].value = page_text; }
#endif
    for (unsigned i = 0; i < count; ++i) {
        lang_snprintf(slots[i], sizeof slots[i], "%u/%u", v->rows[i].players, v->rows[i].capacity);
        rows[i+1].label = v->rows[i].name;
        rows[i+1].value = slots[i];
        rows[i+1].dim = v->state != DB_READY || !v->rows[i].joinable ? LIST_DIM : 0;
    }
    const int selected = m->mp_row >= 0 && m->mp_row < (int)count + 1 ? m->mp_row : 0;
    if (m->mp_kind == MP_KIND_LAN) mp_title(p, "LOCAL (LAN)", "JOIN", "CONNECTION LOST");   /* F-DC-HOST-BBA-LIST: the LAN's own list (src/net_lan_beacon.h) in the same page */
    else {
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
#if defined(DCE_XP_MODEM_PROFILE) && DCE_XP_MODEM_PROFILE
    /* Modem profile: pinned official servers stay joinable, so the title names them. */
    mp_title(p, find_title(m), menu_directory_modem && menu_directory_modem(m) ? "JOIN - OFFICIAL ONLY" : "JOIN", "CONNECTION LOST");
#else
    mp_title(p, find_title(m), menu_directory_modem && menu_directory_modem(m) ? "JOIN - BROADBAND ONLY" : "JOIN", "CONNECTION LOST");
#endif
#else
    mp_title(p, find_title(m), "JOIN", "CONNECTION LOST");
#endif
    }
    list_rows(p, rows, (int)count + 1, busy && selected == 0 ? -1 : selected);
    card_t c = {0}; c.name = rows[selected].label;
    c.value = menu_mp_crossplay_on(m) ? "PC MATCHES" : "DREAMCAST MATCHES";
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    if (public_list && public_browser_card(&c, v, selected, menu_directory_modem && menu_directory_modem(m), public_note, sizeof public_note)) { }
    else
#endif
    if (!v || v->state == DB_IDLE) c.note = "Select REFRESH to find matches.";
    else if (v->state == DB_LOADING) c.note = "Finding matches...";
    else if (v->state == DB_EMPTY) c.note = "No compatible matches found.";
    else if (v->state == DB_STALE) c.note = "This list is out of date. Try REFRESH.";
    else if (v->state == DB_ERROR) {
        c.note = v->error == DB_ERR_VERIFY ? "Could not verify the match list." :
                 v->error == DB_ERR_ENTROPY ? "Secure connection setup is unavailable." :
                 v->error == DB_ERR_CLOCK ? "Set the console clock before connecting." :
                 v->error == DB_ERR_CONFIG ? "No match directory is configured." :
                 v->error == DB_ERR_PROTOCOL ? "Dreamcast match listings: not in this build." :
                 v->error == DB_ERR_MEMORY ? "Not enough memory to load matches." :
                 v->error == DB_ERR_JOIN ? "Could not join this match. Try REFRESH." :
                 "Could not load matches. Try REFRESH.";
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
        if (v->error != DB_ERR_JOIN) {
            extern void directory_fetch_last_text(char *,size_t);
            static char diag_note[96];char last[40];directory_fetch_last_text(last,sizeof last);
            lang_snprintf(diag_note,sizeof diag_note,"No list. Code %d. %s",(int)v->error,last);c.note=diag_note;
        }
#endif
    } else if (selected >= 1) {
        const directory_browser_row_t *r = &v->rows[selected-1];
        c.value = r->map; c.note = r->players >= r->capacity ? "This match is full." :
            !r->joinable ? "This match is not available to join." : r->mode;
    } else c.note = "Check for available matches.";
    char online_slot[16],online_note[96];
    const int setup=selected==0?online_setup_card(&c,online_slot,online_note):0;
    card_draw(p, &c);
    footer(p,setup==1?hints_select+1:setup==2?ONLINE_HINTS:hints_select,setup==1?1:2,NULL,0);
}

#define MP_NOTE_SCORES "Online needs a listed score and a supported map."

/* The note of the match setup page's START (or DONE) row. */
static const char *mp_start_note(const menu_t *m, int net_ok, int find_off, int map_off,
                                 int off) {
    if (m->mp_round_edit)
        return net_ok ? "The room plays this next." : MP_NOTE_SCORES;
    if (find_off)
        return MP_NOTE_SCORES;
    if (map_off)
        return "Not available during crossplay.";
    if (off)
        return "Start the match.";
    if (!net_ok)
        return "Plays with bots on this console only.";
    return "Open the match and wait.";
}

/* SET UP MATCH (F15, UI-13; MP ELF only): the match a LOCAL (LAN) or HEAD-TO-HEAD (IP) HOST opens; START opens the lobby, where START alone is the match with bots
 * (menu.c PAGE_MP / PAGE_MP_HOST, main.c launch 17 level_multiplayer). A hairline over START. */
static void page_mp(page_t *p, const menu_t *m) {
    static const char *const type_notes[MENU_MP_TYPES] = {
        "Every player for themselves. The most kills wins.", "Red against Blue. The team with most kills wins.",
        "Take their flag to your base. The most captures wins.", "Hold the hill. The most time on it wins.",
        "Hold the hill, which moves every minute.", "Carry the ball. The most time holding it wins.",
        "Touch every flag in order. The most laps wins."
    };
    static const char *const teams[2] = { "RED", "BLUE" };
    static const char *const skills[MENU_MP_SKILLS] = { "EASY", "NORMAL", "HEROIC", "LEGENDARY" };
    static const char *const skill_notes[MENU_MP_SKILLS] = {   /* the reaction times of mp_bot.h mp_bot_skill (react_ticks / 30) */
        "Bots react in 0.8 s and miss often.", "Bots react in 0.5 s.", "Bots react in 0.33 s and aim well.", "Bots react in 0.23 s and rarely miss."
    };
    static const char *const bot_counts[MENU_MP_BOTS_MAX + 1] = {
        "0", "1", "2", "3", "4", "5", "6", "7"
#if MENU_MP_BOTS_MAX > 7
        , "8", "9", "10", "11", "12", "13", "14", "15"
#endif
    };
    static const char *const map_notes[MAP_MP_COUNT] = {   /* map.c mp_maps order. Scholar checked 16 (2026-11-03), ZANZIBAR text Gouache 2026-11-07 */
        "A small canyon with a creek between two bases.",
        "A frozen canyon that bends between two bases.",
        "A Covenant plant of ledges, lifts and a waterfall.",
        "A tight loop of corridors and ramps.",
        "A tall indoor well of floors, ramps and ledges.",
        "A high stone yard of ramps, pits and tombstones.",
        "Small cool blue rooms, ramps and teleporters.",
        "A dark ring of walkways around a central core.",
        "Two facing ships joined only by teleporters.",
        "A wide canyon with two bases, long sight lines.",
        "A small square arena round a central pillar.",
        "Small lab rooms joined only by teleporters.",
        "A long narrow hall with a room at each end.",
        "A small Covenant hall around a raised centre.",
        "A snowy tower of walkways and long drops.",
        "A tall white tower of floors joined by lifts.",
        "A seaside base facing a beach under a great wheel.",
        "A four-way arena with crates and vent lifts.",
        "A symmetrical arena with a power lift.",
        "A floodlit arena with two recharge stations.",
        "Platforms and walkways around a rocky pillar.",
        "", "", "", "", "", "", "", "", "",   /* Map Pack rows: no note until its text is sourced */
        "", "", "", "",   /* the four later Halo 2 rows: the same */
        "A steep canyon with two bases, ramps and a tunnel.",
        "A ringed island with beaches, ocean water and bases.",
        "High twilight bridges suspended over a deep chasm.",
        "An icy valley with frozen caves and twin bases.",
        "A vast Halo ring span linked by bridges and teleporters.",
        "A misty pine valley with a waterfall and rocky stream."
    };
    const char *const *const types = mp_type_names;
    const int type = m->mp_type >= 0 && m->mp_type < MENU_MP_TYPES ? m->mp_type : 0, tg = mp_type_teams(type), map = m->mp_map >= 0 && m->mp_map < MAP_MP_COUNT ? m->mp_map : 0;
    const int locked = menu_mp_bots_locked(m), xplay = menu_mp_crossplay(m) != 0, map_off = xplay && !menu_mp_map_shared(map), lan = m->mp_kind == MP_KIND_LAN, off = menu_mp_offline(m);
    /* find_off: the note only; START stays lit and the press goes on (menu.c). */
    const int lx = lan ? menu_mp_lan_xplay(m) : MENU_LAN_NONE;
    const int net_ok = menu_mp_net_rules(m);
    const int find_off = m->mp_kind == MP_KIND_FIND && !net_ok;
    const int no_start = map_off;
    const int bots_max = menu_mp_bots_max(m);   /* OFFLINE (BOTS) 7, a network match 6 (#532) */
    const int bots = locked ? 0 : m->mp_bots >= off && m->mp_bots <= MENU_MP_BOTS_MAX ? (m->mp_bots > bots_max ? bots_max : m->mp_bots) : off ? 3 : 0, team = m->mp_team & 1;   /* OFFLINE (BOTS): 1..7 */   /* the saved count is kept; locked shows 0 */
    const int score_n = menu_mp_score_count(type), score = m->mp_score >= 0 && m->mp_score < score_n ? m->mp_score : 0, skill = m->mp_skill >= 0 && m->mp_skill < MENU_MP_SKILLS ? m->mp_skill : 1;
    const char *map_names[MAP_MP_COUNT];
    int map_n = 0, map_at = 0;   /* the maps on this disc only (#589: a Map Pack map this disc lacks has no row), and where the chosen one sits */
    for (int i = 0; i < MAP_MP_COUNT; i++) {
        if (!map_mp_installed(i)) continue;
        if (i == map) map_at = map_n;
        const map_info_t *mi = map_info((unsigned)(MAP_MP_FIRST + i)); map_names[map_n++] = mi ? mi->title : "?";
    }
    char score_names[16][8];
    const char *scores[16];
    for (int i = 0; i < score_n && i < 16; i++) { lang_snprintf(score_names[i], sizeof(score_names[i]), "%d", mp_type_score_value(type, i)); scores[i] = score_names[i]; }
    const char *offered_names[MENU_MP_TYPES];   /* only the types whose art draws (mp_type_offered) */
    int offered_n = 0, offered_at = 0;
    for (int t = 0; t < MENU_MP_TYPES; t++) if (mp_type_offered(t)) { if (t == type) offered_at = offered_n; offered_names[offered_n++] = types[t]; }
    char type_value[24], map_value[24], bots_value[16], team_value[24], score_value[24], skill_value[24], note[128];   /* PT-BR / RU: "< VERMELHO >" 12, the hardest skill 15 (the PT-BR / RU table lengths) */
    lang_snprintf(type_value, sizeof(type_value), "< %s >", types[type]);
    lang_snprintf(map_value, sizeof(map_value), "< %s >", map_names[map_at]);
    lang_snprintf(bots_value, sizeof(bots_value), locked ? "%d" : "< %d >", bots);
    lang_snprintf(team_value, sizeof(team_value), "< %s >", teams[team]);
    lang_snprintf(score_value, sizeof(score_value), "< %s >", scores[score]);
    lang_snprintf(skill_value, sizeof(skill_value), locked ? "%s" : "< %s >", skills[skill]);
    const int modem_host = menu_mp_modem_host(m), dialup_room = menu_mp_dialup_room(m);   /* F-DC-HOST-BBA-LIST: a phone line hosts one-on-one Slayer; ALLOW MODEM on: no vehicles */
    const char *const lock_note = modem_host ? "A phone line plays one-on-one: Slayer to 10." : "No bots during crossplay.";
    mp_title(p, off ? "OFFLINE (BOTS)" : m->mp_kind == MP_KIND_H2H ? "HEAD-TO-HEAD (IP)" : m->mp_kind == MP_KIND_FIND ? find_title(m) : "LOCAL (LAN)", "SET UP MATCH", off ? NULL : "CONNECTION LOST");
    int k = 0;
    list_row_ex(p, k++, "GAME TYPE", type_value, m->mp_row == MP_ROW_TYPE, modem_host ? LIST_VALUE_DIM : 0);
    md_row_mark = map_mark_of(map);
    const int map_flags = (map_off ? LIST_VALUE_DIM : 0) | LIST_MARK;
    list_row_ex(p, k++, "MAP", map_value, m->mp_row == MP_ROW_MAP, map_flags);
    if (lan && !m->mp_round_edit) list_row_ex(p, k++, "CROSSPLAY", lan_xplay_names[lx], m->mp_row == MP_ROW_XPLAY, LIST_ADJUST);
    list_row_ex(p, k++, "BOTS", bots_value, m->mp_row == MP_ROW_BOTS, locked ? LIST_DIM : 0);
    list_row_ex(p, k++, "TEAM", tg ? team_value : NULL, m->mp_row == MP_ROW_TEAM, tg ? 0 : LIST_DIM);   /* a type without teams: faint (the cursor skips it) */
    list_row_ex(p, k++, "SCORE", score_value, m->mp_row == MP_ROW_SCORE, modem_host ? LIST_VALUE_DIM : 0);
    list_row_ex(p, k++, "BOT SKILL", skill_value, m->mp_row == MP_ROW_SKILL, locked ? LIST_DIM : 0);
    {
        const int cap_live = m->mp_kind != MP_KIND_OFFLINE && !m->mp_round_edit && net_ok && !menu_mp_crossplay_on(m);
        char cap_value[16];
        lang_snprintf(cap_value, sizeof(cap_value), "< %d >", menu_mp_cap(m));
        list_row_ex(p, k++, "PLAYERS", cap_live ? cap_value : NULL, m->mp_row == MP_ROW_CAP, cap_live ? 0 : LIST_DIM);
    }
    {
        const int late_live = menu_mp_net_rules(m) && !menu_mp_crossplay_on(m), late_lock = late_live && menu_mp_late_locked(m);   /* on and locked while bots play (#532) */
        list_row_ex(p, k++, "JOIN IN PROGRESS", late_live ? (late_lock ? "ON" : m->mp_late ? "< ON >" : "< OFF >") : NULL, m->mp_row == MP_ROW_LATE, late_live ? (late_lock ? LIST_VALUE_DIM : 0) : LIST_DIM);   /* faint when the match is not a network match (the cursor skips it) */
    }
    {
        const int modem_live = m->mp_kind != MP_KIND_OFFLINE && !m->mp_round_edit && menu_mp_net_rules(m) && !menu_mp_crossplay_on(m) && !modem_host;   /* menu.c mp_modem_row_live */
        list_row_ex(p, k++, "ALLOW MODEM", modem_live ? (m->mp_allow_modem ? "< ON >" : "< OFF >") : NULL, m->mp_row == MP_ROW_MODEM, modem_live ? 0 : LIST_DIM);   /* faint when it does not apply (the cursor skips it) */
    }
    const int veh_live = map_mp_has_vehicles(map_mp((unsigned)(MAP_MP_FIRST + map))) && !dialup_room, veh_on = mpo_vehicles_on(type);   /* a dial-up room has none */
    list_row_ex(p, k++, "VEHICLES", veh_live ? (veh_on ? "< ON >" : "< OFF >") : NULL, m->mp_row == MP_ROW_VEHICLES, veh_live ? 0 : LIST_DIM);   /* faint on a map without vehicles (the cursor skips it) */
    list_row(p, k++, "GAME OPTIONS", mpo_custom_any() ? "CUSTOM" : "DEFAULT", m->mp_row == MP_ROW_OPTIONS);
    mp_hairline(p, k);
    const list_item_t start = { m->mp_round_edit ? "DONE" : "START", NULL, 0, no_start ? LIST_DIM : 0 };
    list_row_at(p, p->list_top + k * p->pitch + MP_GAP, &start, m->mp_row == MP_ROW_START, k);
    card_t c = { 0 };
    c.adjustable = 1;
    int faint = 0;
    switch (m->mp_row) {
    case MP_ROW_TYPE: c.name = "GAME TYPE"; c.value = type_value; c.options = offered_names; c.option_count = offered_n; c.option_current = offered_at; c.note = modem_host ? lock_note : type_notes[type]; if (modem_host) { c.adjustable = 0; faint = 1; } break;
    case MP_ROW_MAP: {
        const map_mp_t *mm = map_mp((unsigned)(MAP_MP_FIRST + map));
        const int swapped = mm && strcmp(mm->folder, mm->info.id) != 0;   /* a Halo 2 arena on a CE map's folder (map.c): its weapons are the CE stand-ins */
        lang_snprintf(note, sizeof(note), "%s%s", map_notes[map], swapped ? (map_notes[map][0] ? " Some weapons swapped." : "Some weapons swapped.") : "");   /* WHAT, not WHERE: no disc number (Cortana 2026-11-03) */
        c.name = "MAP"; c.value = map_value; c.options = map_names; c.option_count = map_n; c.option_current = map_at; c.note = map_off ? "Not available during crossplay." : note;
        break;
    }
    case MP_ROW_XPLAY: c.name = "CROSSPLAY"; c.value = lan_xplay_names[lx]; c.note = lan_xplay_notes[lx]; break;
    case MP_ROW_BOTS:
        if (locked) { c.name = "BOTS"; c.adjustable = 0; c.note = lock_note; faint = 1; break; }
        if (!bots) lang_snprintf(note, sizeof(note), "No bots: you alone on the map.");
        else lang_snprintf(note, sizeof(note), tg ? "%d players in all, split across both teams." : "%d players in all.", bots + 1);   /* one line on the card (no orphan word) */
        c.name = "BOTS"; c.value = bots_value; c.options = bot_counts + off; c.option_count = bots_max + 1 - off; c.option_current = bots - off; c.note = note;
        break;
    case MP_ROW_TEAM: c.name = "TEAM"; c.value = team_value; c.options = teams; c.option_count = 2; c.option_current = team; c.note = "Pick your side."; break;
    case MP_ROW_SCORE: c.name = "SCORE"; c.value = score_value; c.options = scores; c.option_count = score_n; c.option_current = score; c.note = modem_host ? lock_note : "Reach it and the match ends."; if (modem_host) { c.adjustable = 0; faint = 1; } break;
    case MP_ROW_SKILL:
        if (locked) { c.name = "BOT SKILL"; c.adjustable = 0; c.note = lock_note; faint = 1; break; }
        c.name = "BOT SKILL"; c.value = skill_value; c.options = skills; c.option_count = MENU_MP_SKILLS; c.option_current = skill; c.note = skill_notes[skill];
        break;
    case MP_ROW_CAP:
        c.name = "PLAYERS";
        lang_snprintf(note, sizeof(note), "< %d >", menu_mp_cap(m));
        c.value = note;
        c.note = menu_mp_modem_host(m) ? "Most players in the room, you included." : "Most players in the room, you included. Bots fill empty places.";
        if (menu_mp_cap(m) > MENU_MP_CAP_SAFE) {
            c.status = "(EXP) Experimental: more than 16 players may lag or fail.";
            c.status_colour = MW_WARN;
        }
        break;
    case MP_ROW_LATE:
        if (menu_mp_late_locked(m)) { c.name = "JOIN IN PROGRESS"; c.adjustable = 0; c.note = "Always on with bots, so players can join."; faint = 1; break; }   /* #532 */
        c.name = "JOIN IN PROGRESS"; c.value = m->mp_late ? "< ON >" : "< OFF >"; c.options = late_names; c.option_count = 2; c.option_current = m->mp_late != 0;
        c.note = m->mp_late ? "New players can join while the match runs." : "Only the players who start the match can play.";
        break;
    case MP_ROW_MODEM:
        c.name = "ALLOW MODEM"; c.value = m->mp_allow_modem ? "< ON >" : "< OFF >"; c.options = late_names; c.option_count = 2; c.option_current = m->mp_allow_modem != 0;
        c.note = m->mp_allow_modem ? "Dial-up players can join: 4 players, no vehicles." : "Only broadband players can join.";
        break;
    case MP_ROW_VEHICLES:
        c.name = "VEHICLES"; c.value = veh_on ? "< ON >" : "< OFF >"; c.options = late_names; c.option_count = 2; c.option_current = veh_on;
        c.note = "Off lets a dial-up match hold 4 players, on holds 2.";
        break;
    case MP_ROW_OPTIONS: c.name = "GAME OPTIONS"; c.adjustable = 0; c.note = "Rules, players, items and indicators for this match."; break;
    default:
        c.name = m->mp_round_edit ? "DONE" : "START";
        c.adjustable = 0;
        c.note = mp_start_note(m, net_ok, find_off, map_off, off);
        faint = no_start;
        break;
    }
    char online_slot[16], online_note[96];
    const int setup = m->mp_kind == MP_KIND_FIND && m->mp_row == MP_ROW_START && !m->mp_round_edit ? online_setup_card(&c, online_slot, online_note) : 0;
    card_draw(p, &c);
    if (setup) footer(p, setup == 1 ? hints_select + 1 : ONLINE_HINTS, setup == 1 ? 1 : 2, NULL, 0);
    else if (faint) footer(p, hints_back, 1, NULL, 0);
    else if (m->mp_row >= MP_ROW_OPTIONS) footer(p, hints_select, 2, NULL, 0); else footer(p, hints_adjust, 2, NULL, 0);
}

/* MULTIPLAYER (UI-13, MP ELF only; docs/archive/ui/MP_OPTIONS_TREE.md "FINAL: MULTIPLAYER by type"): the three kinds of match, a hairline, CUSTOMISE and GAME OPTIONS. */
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
/* The ONLINE SETUP row's value, from the last VMU check (none yet: no value). */
static const char *online_setup_short(int *dim) {
    const directory_setup_view_t *v = menu_online_view ? menu_online_view() : NULL;
    *dim = 0;
    if (!v) return NULL;
    if (v->state == DSET_READY || v->state == DSET_SYNC || v->state == DSET_CONNECTING || v->state == DSET_SAVING) return "SET UP";
    if (v->state == DSET_NEEDS_TRANSFER) return "NOT SET UP";
    *dim = LIST_VALUE_MUTE;   /* Gouache 11-10: never blank beside SPARTAN and DEFAULT; what is not a status is the hints' slate */
    if (v->state == DSET_IDLE || v->state == DSET_CHECKING || v->state == DSET_CANCELLED || v->state == DSET_CHANGED) return "...";   /* not checked yet */
    return v->state == DSET_RENEW ? "RENEW" : "CHECK";   /* CHECK: no VMU, clock, full, unverified, unread, a failed setup */
}
#endif
static void page_mp_hub(page_t *p, const menu_t *m) {
    static const char *const names[MP_HUB_ROWS] = { "OFFLINE (BOTS)", "PLAY ONLINE", "FIND MATCH", "CONSOLE LIST", "LOCAL (LAN)", "HEAD-TO-HEAD (IP)", "CUSTOMISE", "GAME OPTIONS" };
    static const char *const notes[MP_HUB_ROWS] = {
        "You against bots on this console. No network.",   /* OFFLINE (BOTS): Gouache 11-05 */
        "Host or join an online lobby.",   /* PLAY ONLINE (2026-11-30) */
        "Play people online.",   /* FIND MATCH: Gouache 11-07 */
        "Play consoles that have online setup.",   /* CONSOLE LIST: Gouache FINAL 2026-11-23 */
        "Consoles on the same network.", "One other console, by its address.",
        "Your callsign and armour, as others see them.",
        "Rules, players, items and indicators for matches you host."
    };
    char callsign[MP_CALLSIGN_CAP];
    mp_callsign(m, callsign);
    const int gated = menu_console_list_gated && menu_console_list_gated();   /* no DIRDCE.CFG on a console setup disc: faint, A does nothing */
    const char *console_value = NULL;   /* exactly the ONLINE SETUP row's short status (online_setup_short, Gouache FINAL 2026-11-23): "..." not checked yet, SET UP, NOT SET UP, RENEW, CHECK; no new mapping */
    int console_dim = 0;
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    if (!gated) console_value = online_setup_short(&console_dim);
    if (console_value && !strcmp(console_value, "SET UP")) console_value = NULL;   /* v1d (Gouache FINAL): all well is a quiet row; beside a play row "SET UP" reads as an order. The ONLINE SETUP row on the page keeps it */
#endif
    const char *values[MP_HUB_ROWS] = { NULL, NULL, NULL, console_value, NULL, NULL, callsign, mpo_custom_any() ? "CUSTOM" : "DEFAULT" };
    const int row = menu_mp_hub_row_of(m->mp_hub_row);
    begin(p, "MULTIPLAYER", 0, 0);
    int k = 0, custom_k = 0;
    for (int id = 0; id < MP_HUB_ROWS; id++) {   /* the rows this image shows (FIND MATCH only in a crossplay image) */
        if (!menu_mp_hub_shown(id)) continue;
        if (id == MP_HUB_CUSTOM) custom_k = k;
        const list_item_t it = { names[id], values[id], 0, id != MP_HUB_CONSOLE ? 0 : gated ? LIST_DIM | LIST_GATED : console_dim };
        list_row_at(p, p->list_top + k * p->pitch + (id >= MP_HUB_CUSTOM ? MP_GAP : 0), &it, id == row, k);
        k++;
    }
    mp_hairline(p, custom_k);
    net_indicator(p, &m->mp_net, "CONNECTION LOST");
    card_t c = { 0 };
    c.name = names[row]; c.value = values[row]; c.note = row == MP_HUB_CONSOLE && gated ? "Console matches are unavailable." : notes[row];
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* PLAY ONLINE (2026-11-30): CROSSPLAY ON / OFF (remembered) and GO ONLINE; nothing else. ON opens the Chupathingy list, OFF the console list. */
static void page_mp_online(page_t *p, const menu_t *m) {
    const int has = menu_mp_online_has_xplay(), first = has ? MP_ONLINE_XPLAY : MP_ONLINE_GO;
    const int row = m->mp_online_row >= first && m->mp_online_row <= MP_ONLINE_GO ? m->mp_online_row : first;
    const int on = menu_mp_online_xplay(m);
    const int gated = !on && menu_console_list_gated && menu_console_list_gated();   /* no DIRDCE.CFG on a console setup disc: faint, A does nothing */
    mp_title(p, "MULTIPLAYER", "PLAY ONLINE", "CONNECTION LOST");
    if (has) list_row_ex(p, 0, "CROSSPLAY", on ? "ON" : "OFF", row == MP_ONLINE_XPLAY, LIST_ADJUST);
    list_row_ex(p, MP_ONLINE_GO - first, "GO ONLINE", NULL, row == MP_ONLINE_GO, gated ? LIST_DIM | LIST_GATED : 0);
    card_t c = { 0 };
    if (row == MP_ONLINE_XPLAY) { c.name = "CROSSPLAY"; c.value = on ? "ON" : "OFF"; c.adjustable = 1; c.note = "Play with gamers on other platforms."; }
    else { c.name = "GO ONLINE"; c.note = gated ? "Console matches are unavailable." : on ? "Host or join an online lobby. Powered by RetroNetPlay and Chupathingy." : "Host or join an online lobby."; }
    card_draw(p, &c);
    if (row == MP_ONLINE_XPLAY) footer(p, hints_adjust, 2, NULL, 0); else footer(p, hints_select, 2, NULL, 0);
}

/* A room of more than MP_BIG_ROOM players asks first: the recommended most, the room's capacity, PROCEED or BACK (the cursor on BACK). */
static void page_mp_big(page_t *p, const menu_t *m) {   /* the over-16 warning: her menu spec, in her words (docs/EXECUTIVEACTIONS.md, "Over-16 warning, "); the 16 and the sentence are hers; the number in her ## is the room's capacity (the server row's `capacity`, menu.c mp_big_cap), not the players in it now */
    char text[256];
    lang_snprintf(text, sizeof text, "The recommended maximum player count on Dreamcast is 16. You are about to join a %u player server and may experience some performance issues. Do you wish to proceed?", (unsigned)m->mp_big_cap);
    mp_title(p, "MULTIPLAYER", "JOIN", "CONNECTION LOST");
    list_row_ex(p, 0, "PROCEED", NULL, m->mp_big_cur == 0, 0);
    list_row_ex(p, 1, "BACK", NULL, m->mp_big_cur == 1, 0);
    card_t c = { 0 };
    c.name = "BIG ROOM"; c.extra = text;
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* FIND MATCH / CONSOLE LIST / LOCAL (LAN) (UI-13, F-MP-CONSOLE-LIST): FIND MATCH (the crossplay list, native admission on): JOIN (no HOST: #483). CONSOLE LIST (the signed console list, native off): ONLINE SETUP (a console
 * setup build only), JOIN, HOST. LOCAL (LAN): CROSSPLAY (NONE / PC), JOIN, HOST. */
static void page_mp_kind(page_t *p, const menu_t *m) {
    const int first = menu_mp_kind_first(m);   /* the first row shown: ONLINE SETUP (CONSOLE LIST, console setup build), CROSSPLAY (LOCAL (LAN)), else JOIN */
    const int last = menu_mp_kind_last(m);   /* #483: JOIN where this build cannot host the match (no HOST row, Gouache 11-30) */
    const int find = m->mp_kind == MP_KIND_FIND, row = m->mp_kind_row >= first && m->mp_kind_row <= last ? m->mp_kind_row : first;
    const int lx = find ? MENU_LAN_NONE : menu_mp_lan_xplay(m), on = lx != MENU_LAN_NONE;
    mp_title(p, "MULTIPLAYER", find ? find_title(m) : "LOCAL (LAN)", "CONNECTION LOST");
    int setup_dim = 0;
    const char *setup_value = NULL;
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    if (find && !menu_mp_crossplay_on(m)) setup_value = online_setup_short(&setup_dim);
#endif
    if (first == MP_KIND_XPLAY) {
        if (find) list_row_ex(p, MP_KIND_SETUP, "ONLINE SETUP", setup_value, row == MP_KIND_SETUP, setup_dim);
        else list_row_ex(p, MP_KIND_XPLAY, "CROSSPLAY", lan_xplay_names[lx], row == MP_KIND_XPLAY, LIST_ADJUST);
    }
    list_row_ex(p, MP_KIND_JOIN - first, "JOIN", NULL, row == MP_KIND_JOIN, 0);
    if (last == MP_KIND_HOST) list_row_ex(p, MP_KIND_HOST - first, "HOST", NULL, row == MP_KIND_HOST, 0);
    card_t c = { 0 };
    switch (row) {
    case MP_KIND_XPLAY:
        if (find) { c.name = "ONLINE SETUP"; c.value = setup_value; c.note = "Set up, check or renew online play on this console's VMU."; }
        else { c.name = "CROSSPLAY"; c.value = lan_xplay_names[lx]; c.adjustable = 1; c.note = lan_xplay_notes[lx]; }
        break;
    case MP_KIND_JOIN: c.name = "JOIN"; c.note = find ? "Pick an open match from the list." : "Type the other console's address."; break;   /* Gouache 11-05 */
    default: c.name = "HOST"; c.note = find ? "Set up a match and open it to the internet." : on ? "Set up a match for your network." : "Set up a match for your network. " MP_ALONE_BOTS; break;
    }
    card_draw(p, &c);
    if (row == MP_KIND_XPLAY && !find) footer(p, hints_adjust, 2, NULL, 0); else footer(p, hints_select, 2, NULL, 0);
}

/* GAME OPTIONS (UI-12, docs/archive/ui/MP_OPTIONS_TREE.md): the hub, and the page a hub row opens. A value row is "< VALUE >"; a row the engine does not read yet is faint with
 * its one value (a fixed list never jumps); the last row of a page is RESTORE DEFAULTS. DREAMCAST rows are the VIDEO page's rows (one stored value, two places). */
static void page_mp_opt(page_t *p, const menu_t *m) {
    static const char *const hub_names[MPO_HUB_ROWS] = { "SLAYER", "PLAYERS", "ITEMS", "INDICATORS", "DREAMCAST", "RESTORE DEFAULTS" };
    static const char *const hub_notes[MPO_HUB_ROWS] = { "The rules of this game type.", "Lives, health, shields and respawn.", "Weapons, vehicles and grenades on the map.",
                                                         "What the tracker and the screen show you.", "Dreamcast settings that act in a match.", "A restores every page. B keeps them." };
    static const mw_hint_t hints_hub[2] = { { MW_BTN_A, "OPEN" }, { MW_BTN_B, "BACK" } };
    card_t c = { 0 };
    if (m->page == PAGE_MP_OPT) {
        begin(p, "GAME OPTIONS", 0, 0);
        for (int i = 0; i < MPO_HUB_ROWS; i++)
            list_row(p, i, i == MPO_HUB_MODE ? mp_type_names[m->mp_type >= 0 && m->mp_type < MENU_MP_TYPES ? m->mp_type : 0] : hub_names[i], i == MPO_HUB_RESTORE ? NULL : i == MPO_HUB_DREAMCAST ? (video_preset_match(&m->video, VIDEO_MATCH_RUNNING(m)) == VIDEO_PRESET_CUSTOM ? "CUSTOM" : "DEFAULT") : mpo_page_custom(mpo_mode(m->mp_type), i) ? "CUSTOM" : "DEFAULT", m->mp_opt_row == i);
        c.note = hub_notes[m->mp_opt_row < MPO_HUB_ROWS ? m->mp_opt_row : 0];
        card_draw(p, &c);
        footer(p, m->mp_opt_row == MPO_HUB_RESTORE ? hints_select : hints_hub, 2, NULL, 0);
        return;
    }
    const int type = m->mp_type >= 0 && m->mp_type < MENU_MP_TYPES ? m->mp_type : 0, page = m->mp_opt_page < MPO_PAGES ? m->mp_opt_page : 0, mode = mpo_mode(type);
    uint8_t ids[MPO_MAX_ROWS];
    int n;
    if (page == MPO_PAGE_DREAMCAST) { n = MPO_DC_ROWS; for (int i = 0; i < n; i++) ids[i] = (uint8_t)(MPO_DC_BASE + i); }
    else n = mpo_page_rows(mode, page, ids);
    mp_variant_t cur;
    mpo_variant(&cur, type);
    begin(p, page == MPO_PAGE_MODE ? "GAME OPTIONS" : hub_names[page], 0, 0);   /* a breadcrumb "GAME OPTIONS / X" collides with the version at the header right */
    const int sub = m->mp_opt_sub, restore = page != MPO_PAGE_DREAMCAST;
    const char *note = NULL, *status = NULL;
    int adjust = 0;
    for (int i = 0; i < n; i++) {
        const char *label = "", *dc_note = NULL;
        char value[48], word[24];
        value[0] = 0;
        int flags = LIST_ADJUST;
        if (MPO_IS_DC(ids[i])) {
            video_row_text(m, (video_row_id_t)mpo_dc_rows[ids[i] - MPO_DC_BASE], &label, value, sizeof(value), &dc_note);
            flags = 0;   /* VIDEO's value text carries its own "< >" */
            if (menu_fx_row_forced(mpo_dc_rows[ids[i] - MPO_DC_BASE])) { flags = LIST_DIM; dc_note = mpo_dc_rows[ids[i] - MPO_DC_BASE] == VROW_OBJECT_SHADOWS ? MENU_FOOT_CONES_NOTE : MENU_FX_OFF_NOTE; }   /* #354: PARTICLES / VEHICLE PARTICLES are not used in a match */
            if (mpo_dc_rows[ids[i] - MPO_DC_BASE] == VROW_OBJECT_SHADOWS) label = "SHADOWS";   /* the long value would shrink the label */
        } else if (ids[i] == MPO_SCORE_MIRROR) {
            label = mpo_score_label(mode);
            mpo_score_word(type, m->mp_score, value, sizeof(value));
        } else if (ids[i] == MPO_TEAM_MIRROR) {
            label = "TEAM PLAY";
            lang_snprintf(value, sizeof(value), "%s", mpo_word("OFF|ON", mp_type_teams(type), word, sizeof(word)));
            if (mode != MP_MODE_SLAYER) flags = LIST_DIM;
        } else {
            const mpo_def_t *d = mpo_def(ids[i]);
            const int idx = mp_setting_get(&cur, ids[i]);
            label = d->label;
            lang_snprintf(value, sizeof(value), "%s", mpo_word(d->vals, idx < 0 ? 0 : idx, word, sizeof(word)));
            if (!d->live) flags = LIST_DIM;
        }
        list_row_ex(p, i, label, value, sub == i, flags);
        if (i == n - 1 && restore && md_panel) {   /* the hairline above RESTORE DEFAULTS */
            const int top = p->list_top - PANEL_ROW_OFF + PANEL_PITCH * n;
            p->s->rect(p->s->user, PANEL_TEXT_X, top - 1, PANEL_VALUE_R - PANEL_TEXT_X, 1, mw_theme->hair);
        }
        if (sub == i) {
            const mpo_def_t *d = MPO_IS_DC(ids[i]) ? NULL : mpo_def(ids[i]);
            note = dc_note ? dc_note : d ? d->note : NULL;
            if (d && !d->live) status = "Not part of the match.";
            adjust = !(flags & LIST_DIM);
        }
    }
    if (restore) {
        list_row(p, n, "RESTORE DEFAULTS", NULL, sub == n);
        if (sub == n) note = "A restores this page. B keeps it.";
    }
    c.note = note; c.status = status;
    card_draw(p, &c);
    (void)adjust;
    footer(p, sub < n ? hints_adjust : hints_select, 2, NULL, 0);   /* a page of chevron rows says ADJUST; RESTORE says SELECT */
}

/* CUSTOMISE (UI-09, docs/archive/ui/CUSTOMISE_BRIEF.md "Her rows", Gouache): NAME (8 characters), COLOUR (one of OpenCE's 18 profile_color_table shades, CE names in CE
 * order, player_profile.c:199-219), SEX (MALE / FEMALE), DONE. The card's foot is your lobby plate as net_plate draws it (no model, no new asset). */
static void page_mp_custom(page_t *p, const menu_t *m) {
    static const char *const shades[MENU_MP_ARMOURS] = { "WHITE", "BLACK", "RED", "BLUE", "GRAY", "YELLOW", "GREEN", "PINK", "PURPLE", "CYAN", "COBALT", "ORANGE",
                                                          "TEAL", "SAGE", "BROWN", "TAN", "MAROON", "SALMON" };
    static const char *const genders[2] = { "MALE", "FEMALE" };
    static const mw_hint_t hints_custom[3] = { { MW_BTN_LEFTRIGHT, "CHANGE" }, { MW_BTN_A, "SELECT" }, { MW_BTN_B, "BACK" } };
    const int row = m->mp_custom_row < MP_CUSTOM_ROWS ? m->mp_custom_row : MP_CUSTOM_NAME, armour = menu_mp_armour(m), female = menu_mp_female(m);
    const uint32_t shade = 0xff000000u | mp_profile_colours[armour];
    char callsign[MP_CALLSIGN_CAP], tag[MENU_MP_NAME_LEN + 3];
    mp_callsign(m, callsign);
    if (m->profile_edit) { int n = 0; for (int i = 0; i < MENU_MP_NAME_LEN; i++) { const int at = i == m->profile_pos; if (at) tag[n++] = '['; tag[n++] = m->mp_name[i] ? m->mp_name[i] : ' '; if (at) tag[n++] = ']'; } tag[n] = 0; }   /* as the PROFILE page */
    else lang_snprintf(tag, sizeof(tag), "%s", callsign);
    begin(p, "CUSTOMISE", 0, 0);
    list_row(p, MP_CUSTOM_NAME, "NAME", tag, row == MP_CUSTOM_NAME);
    list_row_ex(p, MP_CUSTOM_COLOUR, "COLOUR", shades[armour], row == MP_CUSTOM_COLOUR, LIST_ADJUST);
    list_row_ex(p, MP_CUSTOM_SEX, "SEX", genders[female], row == MP_CUSTOM_SEX, LIST_ADJUST);
    list_row(p, MP_CUSTOM_DONE, "DONE", NULL, row == MP_CUSTOM_DONE);
    if (md_panel) {   /* the swatch left of the COLOUR value, 44 x 22 centred on the 18 px bar */
        char v[24];
        lang_snprintf(v, sizeof(v), "< %s >", shades[armour]);
        const int sx = PANEL_VALUE_R - tw(p->s, MW_FONT_ITEM, v, panel_pct(MW_FONT_ITEM, 10)) - 10 - 44, sy = p->list_top - PANEL_ROW_OFF + PANEL_PITCH * MP_CUSTOM_COLOUR - 2;
        p->s->rect(p->s->user, sx, sy, 44, 22, shade);
        p->s->rect(p->s->user, sx, sy, 44, 1, mw_theme->hair); p->s->rect(p->s->user, sx, sy + 21, 44, 1, mw_theme->hair);
        p->s->rect(p->s->user, sx, sy, 1, 22, mw_theme->hair); p->s->rect(p->s->user, sx + 43, sy, 1, 22, mw_theme->hair);
    }
    const int plate_y = md_panel ? PANEL_ROWS_TOP + 4 * PANEL_PITCH + 74 : CARD_BOTTOM - NET_PLATE_H - 20;   /* the panel: under the four rows */
    card_t c = { 0 };
    c.foot = plate_y - 16;
    switch (row) {
    case MP_CUSTOM_NAME: c.name = "NAME"; c.value = tag; c.note = menu_mp_name_rejected() ? "That name is reserved. Your old name stays." : "Up to eight characters. Other players see it on your plate."; break;
    case MP_CUSTOM_COLOUR: c.name = "COLOUR"; c.value = shades[armour]; c.adjustable = 1; c.note = "Your shade in free-for-all. Team games use the team colour."; break;
    case MP_CUSTOM_SEX:
        c.name = "SEX"; c.value = genders[female]; c.adjustable = 1; c.options = genders; c.option_count = 2; c.option_current = female;
        c.note = "Your voice and build. Same armour, same stats.";
        break;
    default: c.name = "DONE"; c.note = "Back to MULTIPLAYER. B does the same."; break;
    }
    card_draw(p, &c);
    if (row == MP_CUSTOM_COLOUR && !md_panel) p->s->rect(p->s->user, CARD_R - 44, p->card_top + 8, 44, 22, shade);   /* the swatch, as the PROFILE page's */
    if (mw_theme->rules && !md_panel) p->s->rect(p->s->user, CARD_X, plate_y - 10, CARD_W, 1, MW_RULE);   /* DOSSIER: the plate under a hairline */
    if (md_panel) p->s->text(p->s->user, MW_FONT_SMALL, PANEL_TEXT_X, plate_y - 8, "YOUR PLATE", MW_MUTE, 100);
    net_play_slot_t you = { 0 };
    you.present = 1; you.is_you = 1; you.ping_ms = NET_PING_NONE;
    lang_snprintf(you.name, sizeof(you.name), "%s", callsign);
    net_plate(p, CARD_X, plate_y, CARD_W, &you, shade);
    if (m->profile_edit) footer(p, hints_adjust, 2, NULL, 0); else footer(p, hints_custom, 3, NULL, 0);
}
#endif

/* The OUTPOST hub (docs/archive/outpost/OUTPOST.md O1, a Halo: DCE DEPARTURE): one row per screen. The values read the save (HALOPOST, outpost_save.h). */
MODE_PAGE static void page_outpost(page_t *p, const menu_t *m) {
    static const char *const names[OP_ROWS] = { "STORY", "ROSTER", "BASE", "FIREFIGHT", "CODEX", "PROFILE", "FIELD OPS (VMU)" };
    static const char *const notes[OP_ROWS] = {
        "The story, contract by contract.",
        "Your squad. Each first clear brings someone new.",
        "Spend SUPPLY on the base. Opens at contract 5.",
        "Your own run: arena, enemy, difficulty. Story untouched.",
        "Squad cards, talks and the documents you have found.",
        "Your Spartan: callsign, colour, background, likes.",
        "Training on a VMU card: skills and SUPPLY earned."
    };
    const int row = m->op_row >= 0 && m->op_row < OP_ROWS ? m->op_row : 0;
    char roster_count[16], base_value[24], archive_value[16], story_value[16];
    lang_snprintf(story_value, sizeof(story_value), "%u OF %u", opc_cleared_count(m->op.chain), (unsigned)OPC_CONTRACTS);
    if (od_new(&m->op)) lang_snprintf(archive_value, sizeof(archive_value), "%u NEW", od_new(&m->op)); else archive_value[0] = 0;
    if (ops_base_open(&m->op)) { unsigned bought = 0; for (unsigned f = 0; f < OPS_FACILITIES; f++) bought += obase_level(m->op.base, f); lang_snprintf(base_value, sizeof(base_value), "%u OF %u", bought, (unsigned)(OPS_FACILITIES * OBA_LEVELS)); }   /* #400: the SUPPLY is in the title band now: the upgrades, as the neighbours count */
    else lang_snprintf(base_value, sizeof(base_value), "CLOSED");
    lang_snprintf(roster_count, sizeof(roster_count), "%u OF %u", ops_recruited(&m->op), (unsigned)OPR_RECRUITABLE);
    begin(p, "OUTPOST", 0, 0);
    for (int i = 0; i < OP_ROWS; i++) list_row(p, i, names[i], i == OP_ROW_ROSTER ? roster_count : i == OP_ROW_BASE ? base_value : i == OP_ROW_PROFILE ? m->op.tag : i == OP_ROW_CODEX ? archive_value : i == OP_ROW_STORY ? story_value : NULL, i == row);
    card_t c = { 0 };
    c.name = names[row];
    char codex_note[48];
    lang_snprintf(codex_note, sizeof(codex_note), "Read to the end: NEW clears, %u SUPPLY.", (unsigned)OD_READ_POINTS);   /* MENU_WORDING.md G5 */
    c.note = row == OP_ROW_CODEX && archive_value[0] ? codex_note : notes[row];
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* STORY (OUTPOST, a Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST_CHAIN_API.md): CONTINUE and CONTRACTS, the 27-contract list and the briefing. A contract's place, enemy, objective and stars are fixed by the story;
 * only DIFFICULTY is the player's. Player text: metres, no counts of triangles. */
/* a contract's fixed rating (1..4 stars) as the card's difficulty badge: Halo CE's EASY .. LEGENDARY icon (menu_icons.h), never the player's DIFFICULTY */
static int contract_badge(unsigned stars) { return (int)menu_icon_of_stars(stars) + 1; }
/* the best score of a cleared contract and the difficulty word it was made at (the step is stars + offset, firefight_difficulty.h) */
static void best_text(const menu_t *m, unsigned n, char *out, size_t cap) {
    const int step = m->op.chain_step[n - 1u] - (int)opc_stars(n) + 1;
    if (!m->op.chain_best[n - 1u]) { out[0] = 0; return; }
    lang_snprintf(out, cap, "Best %lu on %s.", (unsigned long)m->op.chain_best[n - 1u], step >= 0 && step < FF_DIFFS ? ff_diff_names[step] : ff_diff_names[FF_DIFF_NORMAL]);
}
/* the briefing as a card note: the story's two lines (the order), then the ledger (the enemy, the objective); ledger NULL: one run, as the OBJECTIVE block shows it */
static void brief_split(const menu_t *m, unsigned n, char *out, size_t cap, char *ledger, size_t lcap) {
    const opc_contract_t *c = opc_get(n);
    const char *lines[3] = { 0, 0, 0 };
    const int k = m->story ? ost_brief(m->story, n, lines) : 0;
    size_t at = 0;
    out[0] = 0;
    for (int i = 0; i < k && i < 2; i++) { at += (size_t)lang_snprintf(out + at, cap - at, "%s ", lines[i] ? lines[i] : ""); if (at >= cap) at = cap - 1u; }   /* snprintf returns the length it wanted: never past the buffer */
    if (ledger) { if (at) out[at - 1u] = 0; at = 0; } else { ledger = out + at; lcap = cap - at; }
    lang_snprintf(ledger, lcap, "Enemy: %s. Hold %s for 10 waves%s.", c ? opc_side_names[c->side] : "?", c ? c->place : "?", c && (c->flags & OPC_F_MAYHEM) ? "; the last wave is MAYHEM" : "");
}
static void brief_text(const menu_t *m, unsigned n, char *out, size_t cap) { brief_split(m, n, out, cap, NULL, 0); }
/* the card's last line for a contract that cannot start as it is (NULL: nothing to say): locked, or open but on the other disc (START then asks for that disc) */
/* pass 2 (Gouache): the warning colour only for a failure; a lock or a disc to insert is a fact, muted */
static uint32_t refusal_colour(const char *refusal) { return !strncmp(refusal, "NOT ON", 6) ? MW_WARN : MW_MUTE; }
static const char *contract_refusal(const menu_t *m, unsigned n, char *buf, size_t cap) {
    const opc_contract_t *c = opc_get(n);
    if (!c) return NULL;
    if (!opc_open(m->op.chain, n)) { lang_snprintf(buf, cap, "LOCKED: CLEAR CONTRACT %u FIRST", n - 1u); return buf; }
    if (!(m->con_present >> (n - 1u) & 1u)) {
        if (m->single_image) lang_snprintf(buf, cap, "NOT ON THIS IMAGE");   /* a complete image has every map: a missing file, no disc to ask for */
        else lang_snprintf(buf, cap, "ON DISC %u: START ASKS FOR IT", (unsigned)c->disc);
        return buf;
    }
    return NULL;
}
MODE_PAGE static void page_op_story(page_t *p, const menu_t *m, int contracts) {
    const unsigned next = opc_next(m->op.chain);
    char refusal[64], best[48], brief[240], ledger[128], count[16], nextv[24];   /* nextv: "ALL CLEARED" in PT-BR is 14 */
    lang_snprintf(count, sizeof(count), "%u OF %u", opc_cleared_count(m->op.chain), (unsigned)OPC_CONTRACTS);
    if (next) lang_snprintf(nextv, sizeof(nextv), "%u", next); else lang_snprintf(nextv, sizeof(nextv), "ALL CLEARED");
    card_t c = { 0 };
    if (!contracts) {
        begin(p, "STORY", 0, 0);
        list_row(p, 0, "CONTINUE", nextv, m->story_menu_row == 0);
        list_row(p, 1, "CONTRACTS", count, m->story_menu_row != 0);
        if (m->story_menu_row != 0) {
            c.name = "CONTRACTS";
            c.note = "27 contracts in order. Each clear opens the next.";
        } else if (!next) {
            c.name = "ALL CONTRACTS CLEARED";
            c.note = "Every contract is cleared. CONTRACTS lists them; any of them can be played again for a better score.";
        } else {
            const opc_contract_t *k = opc_get(next);
            brief_split(m, next, brief, sizeof(brief), ledger, sizeof(ledger));
            c.name = k->place; c.value = k->level;
            c.note = brief; c.note_dim = ledger;
            c.status = contract_refusal(m, next, refusal, sizeof(refusal));
            if (c.status) c.status_colour = refusal_colour(c.status);
            c.badge = contract_badge(k->stars);
        }
        card_draw(p, &c);
        static const mw_hint_t hints[2] = { { MW_BTN_A, "OPEN" }, { MW_BTN_B, "BACK" } };
        footer(p, hints, 2, NULL, 0);
        return;
    }
    const int row = m->con_row >= 0 && m->con_row < OPC_CONTRACTS ? m->con_row : 0;
    const unsigned n = (unsigned)row + 1u;
    list_item_t items[OPC_CONTRACTS];
    char labels[OPC_CONTRACTS][48], values[OPC_CONTRACTS][16];
    for (unsigned i = 1; i <= OPC_CONTRACTS; i++) {
        const int open = opc_open(m->op.chain, i);
        lang_snprintf(labels[i - 1u], sizeof(labels[0]), "%u %s", i, opc_contracts[i - 1u].place);
        if (opc_done(m->op.chain, i)) lang_snprintf(values[i - 1u], sizeof(values[0]), "CLEARED");
        else if (!open) lang_snprintf(values[i - 1u], sizeof(values[0]), "LOCKED");
        else if (!(m->con_present >> (i - 1u) & 1u)) {
            if (m->single_image) lang_snprintf(values[i - 1u], sizeof(values[0]), "MISSING");   /* single image: no disc number */
            else lang_snprintf(values[i - 1u], sizeof(values[0]), "DISC %u", (unsigned)opc_contracts[i - 1u].disc);
        }
        else lang_snprintf(values[i - 1u], sizeof(values[0]), "OPEN");   /* confirmation is AVAILABLE; it does not fit the row beside the longer place names (tried, rendered) */
        items[i - 1u] = (list_item_t){ labels[i - 1u], values[i - 1u], 0, !open && !opc_done(m->op.chain, i) };
    }
    begin(p, "CONTRACTS", 0, 0);
    list_rows(p, items, OPC_CONTRACTS, row);
    const opc_contract_t *k = opc_get(n);
    brief_split(m, n, brief, sizeof(brief), ledger, sizeof(ledger));
    best_text(m, n, best, sizeof(best));
    c.name = k->place; c.value = k->level;
    c.note = brief; c.note_dim = ledger;
    if (best[0]) { c.extra_title = "BEST"; c.extra = best; }
    c.status = contract_refusal(m, n, refusal, sizeof(refusal));
    if (c.status) c.status_colour = refusal_colour(c.status);
    c.badge = contract_badge(k->stars);
    card_draw(p, &c);
    static const mw_hint_t hints[2] = { { MW_BTN_A, "BRIEFING" }, { MW_BTN_B, "BACK" } };
    footer(p, hints, 2, NULL, 0);
}

/* the briefing: DIFFICULTY (the only choice) and START */
MODE_PAGE static void page_op_briefing(page_t *p, const menu_t *m) {
    const unsigned n = (unsigned)(m->brief_n >= 1 && m->brief_n <= OPC_CONTRACTS ? m->brief_n : 1);
    const opc_contract_t *k = opc_get(n);
    const unsigned level = ops_mission_difficulty(&m->op), step = ff_step_of(k->stars, level);
    char title[24], brief[240], story[160], ledger[128], note[260], best[48], refusal[64];
    lang_snprintf(title, sizeof(title), "CONTRACT %u", n);
    begin(p, title, 0, 0);
    list_row(p, 0, "DIFFICULTY", ff_diff_names[level], m->brief_row == BRIEF_ROW_DIFFICULTY);
    list_row(p, 1, "START", NULL, m->brief_row != BRIEF_ROW_DIFFICULTY);
    brief_text(m, n, brief, sizeof(brief));
    brief_split(m, n, story, sizeof(story), ledger, sizeof(ledger));
    best_text(m, n, best, sizeof(best));
    card_t c = { 0 };
    static const char *const words[FF_DIFFS] = { "EASY", "NORMAL", "HEROIC", "LEGENDARY" };
    if (m->brief_row == BRIEF_ROW_DIFFICULTY) {
        { const int pts = (int)(ffd_steps[step].score * 100.0f + 0.5f); lang_snprintf(note, sizeof(note), "Harder waves pay more. Points x%d.%02d.", pts / 100, pts % 100); }   /* MENU_WORDING.md G4: one line, both places */
        c.name = "DIFFICULTY"; c.value = ff_diff_names[level]; c.adjustable = 1;
        c.options = words; c.option_count = FF_DIFFS; c.option_current = (int)level;
        c.note = note;
    } else {
        c.name = k->place; c.value = k->level;
        c.note = story; c.note_dim = ledger;
        c.status = contract_refusal(m, n, refusal, sizeof(refusal));
        if (c.status) c.status_colour = refusal_colour(c.status);
        else if (best[0]) c.status = best;
    }
    if (m->brief_row == BRIEF_ROW_DIFFICULTY) { c.extra_title = "BRIEFING"; c.extra = brief; }
    c.badge = contract_badge(k->stars);
    card_draw(p, &c);
    static const mw_hint_t hints[3] = { { MW_BTN_LEFTRIGHT, "DIFFICULTY" }, { MW_BTN_A, "START" }, { MW_BTN_B, "BACK" } };
    footer(p, hints, 3, NULL, 0);
}

/* PROFILE (OUTPOST O4, a Halo: DCE DEPARTURE): the tag, colour, gender, interests and five background picks that the squad's talk uses; the tag shows instead of CHIEF in the chat and the report. */
MODE_PAGE static void page_op_profile(page_t *p, const menu_t *m) {
    const ops_t *o = &m->op;
    const int row = m->profile_row >= 0 && m->profile_row < PROFILE_ROWS && menu_profile_row_shown(m, m->profile_row) ? m->profile_row : PROFILE_TAG;   /* FRIEND ID does not exist until the profile is made */
    const int made = (o->flags & OPS_F_CREATED) != 0, ok = opp_callsign_ok(o);
    char tag[12], hue[12], picks[16];
    { int n = 0; for (int i = 0; i < OPS_TAG_LEN; i++) { const int at = m->profile_edit && i == m->profile_pos; if (at) tag[n++] = '['; tag[n++] = o->tag[i] ? o->tag[i] : ' '; if (at) tag[n++] = ']'; } tag[n] = 0; }   /* the letter being edited in brackets; a 0 (the callsign ends there) shows as a space */
    lang_snprintf(hue, sizeof(hue), "%u", (unsigned)o->colour);
    lang_snprintf(picks, sizeof(picks), "%u OF %u", ops_interest_count(o), (unsigned)OPS_INTEREST_PICKS);
    /* made (OPS_F_CREATED): only the TAG and DONE can change, the rest is shown dimmed; DONE is off, and says why, while the callsign is not allowed */
    char id[8];
    lang_snprintf(id, sizeof(id), "%04X", (unsigned)o->char_id);
    list_item_t items[PROFILE_ROWS];
    dce_memset(items, 0, sizeof(items));
    char friend_code[OPSH_TEXT_LEN];
    const int friend_ok = made && opsh_encode_ops(o, friend_code) == OPSH_OK;   /* the code is made from the profile every time it is shown; a refused callsign has none */
    if (!friend_ok) strcpy(friend_code, "-");
    items[PROFILE_TAG] = (list_item_t){ "TAG", tag, 0, 0 };
    items[PROFILE_FRIEND] = (list_item_t){ "FRIEND ID", friend_code, 1, 0 };   /* two lines: the code under its label; only drawn once made */
    items[PROFILE_COLOUR] = (list_item_t){ "COLOUR", hue, 0, made };
    items[PROFILE_GENDER] = (list_item_t){ "GENDER", o->gender == OPS_GENDER_FEMALE ? "FEMALE" : "MALE", 0, made };
    items[PROFILE_INTERESTS] = (list_item_t){ "INTERESTS", picks, 0, made };
    for (int f = 0; f < OPS_BACKSTORY; f++) items[PROFILE_FIELD0 + f] = (list_item_t){ opp_field_names[f], opp_choices[f][o->backstory[f] % OPS_BACKSTORY_CHOICES], 1, made };
    items[PROFILE_ROMANCE] = (list_item_t){ "ROMANCE FLAVOUR", (o->flags & OPS_F_ROMANCE) ? "ON" : "OFF", 0, made };
    items[PROFILE_RANDOM] = (list_item_t){ "RANDOMISE", NULL, 0, made };
    items[PROFILE_ID] = (list_item_t){ "CHARACTER ID", made ? id : "-", 0, !made };
    items[PROFILE_DONE] = (list_item_t){ "DONE", ok ? NULL : "Callsign not allowed", !ok, !ok };   /* the message sits under DONE until the callsign is fixed */
    begin(p, "PROFILE", 0, 0);
    {   /* the rows that exist: FRIEND ID only once the profile is made */
        list_item_t shown[PROFILE_ROWS];
        int n = 0, at = 0;
        for (int i = 0; i < PROFILE_ROWS; i++) if (menu_profile_row_shown(m, i)) { if (i == row) at = n; shown[n++] = items[i]; }
        list_rows(p, shown, n, at);
    }
    static const char *const genders[2] = { "MALE", "FEMALE" };
    static const char *const onoff[2] = { "OFF", "ON" };
    char friend_note[360];
    card_t c = { 0 };
    if (row == PROFILE_TAG) {
        c.name = "TAG"; c.value = tag;
        c.note = m->profile_edit ? "UP / DOWN change the letter, LEFT / RIGHT move on, A or B when done. A blank makes it shorter." : "One to four characters: A-Z, 0-9, a hyphen in place 2 or 3. Your squad calls you by it.";
    } else if (row == PROFILE_FRIEND) {
        c.name = "FRIEND ID"; c.value = friend_code;
        if (friend_ok) lang_snprintf(friend_note, sizeof(friend_note), "Your code. A friend types it in ROSTER, IMPORT. Your progress is never shared.");
        else lang_snprintf(friend_note, sizeof(friend_note), "No code while the callsign is not allowed.");
        c.note = friend_note;
    } else if (row == PROFILE_COLOUR) {
        c.name = "COLOUR"; c.value = hue; c.adjustable = 1; c.slider_max = 255; c.slider_value = o->colour;
        c.note = "Your armour's colour, around the whole circle. The squad keeps their own colours; the swatch above shows yours.";
    } else if (row == PROFILE_GENDER) {
        c.name = "GENDER"; c.value = items[PROFILE_GENDER].value; c.adjustable = 1; c.options = genders; c.option_count = 2; c.option_current = o->gender == OPS_GENDER_FEMALE;
        c.note = "Your voice and how the squad talks to you. Your armour is the same for both.";
    } else if (row == PROFILE_INTERESTS) {
        c.name = "INTERESTS"; c.value = picks;
        c.note = "Pick up to three likes. Squad mates who share one warm to you sooner. A opens the list.";
    } else if (row >= PROFILE_FIELD0 && row < PROFILE_FIELD0 + OPS_BACKSTORY) {
        const int f = row - PROFILE_FIELD0;
        c.name = opp_field_names[f]; c.value = items[row].value; c.adjustable = 1; c.options = opp_choices[f]; c.option_count = OPS_BACKSTORY_CHOICES; c.option_current = o->backstory[f] % OPS_BACKSTORY_CHOICES;
        c.note = opp_field_notes[f];
    } else if (row == PROFILE_ROMANCE) {
        c.name = "ROMANCE FLAVOUR"; c.value = items[PROFILE_ROMANCE].value; c.adjustable = 1; c.options = onoff; c.option_count = 2; c.option_current = (o->flags & OPS_F_ROMANCE) ? 1 : 0;
        c.note = "ON: squad mates may tease you in talk once close. Words only. OFF: none.";
    } else if (row == PROFILE_RANDOM) {
        c.name = "RANDOMISE"; c.note = made ? "Set when the profile was made." : "A draws every choice on this page again, the callsign too (a clean one). New profiles only.";
    } else if (row == PROFILE_ID) {
        c.name = "CHARACTER ID"; c.value = made ? id : "-";
        c.note = "Your number. It stays with this character when the callsign changes.";
    } else {
        c.name = "DONE";
        c.note = ok ? "Back to the outpost. B does the same." : "Callsign not allowed: DONE comes back when the callsign is a clean one.";
    }
    if (made && row != PROFILE_TAG && row != PROFILE_DONE && row != PROFILE_ID && row != PROFILE_FRIEND) { c.adjustable = 0; c.note = "Set when the profile was made; only your callsign changes now."; }
    card_draw(p, &c);
    if (row == PROFILE_COLOUR) p->s->rect(p->s->user, DECO_X(), DECO_Y(p), 44, 22, opp_colour_argb(o->colour));   /* the swatch, by the tag line */
    footer(p, m->profile_edit ? hints_adjust : hints_select, 2, NULL, 0);
}

/* Flatten the BIO's body lines into a card note. The first line is its name,
 * already shown by the card. Return stored length for appending page-specific help. */
static unsigned import_bio_note(const char *name, unsigned tier, uint16_t interests, char *note, unsigned cap) {
    char lines[OPSH_BIO_LINES][OPSH_LINE_MAX + 1];
    const unsigned count = opsh_bio(name, tier, interests, lines);
    unsigned used = 0;
    note[0] = 0;
    for (unsigned i = 1; i < count; i++) {
        if (i > 1) used = opsh_append(note, used, cap, " ");
        used = opsh_append(note, used, cap, lines[i]);
    }
    return used;
}

/* ROSTER (OUTPOST O2, a Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST.md 3.1): the 21 people. A locked one is a silhouette with the clear that brings it; an unlocked one is recruited with A (free, BARRACKS caps how
 * many are kept); a recruited one walks through team seats 1, 2, 3 and out with A. The card: rank and role, skill, weapon, driving, how close you are. The seats are what flies with you (outpost_team.h). */
MODE_PAGE static void page_op_roster(page_t *p, const menu_t *m) {
    const ops_t *o = &m->op;
    const int rows = (int)menu_op_roster_rows(m), row = m->rost_row >= 0 && m->rost_row < rows ? m->rost_row : 0;
    const int imp = menu_op_roster_import(m, row), import_row = row == rows - 1;   /* an imported friend / the IMPORT row (Halo: DCE DEPARTURE, outpost_share.h) */
    list_item_t items[OPS_ROSTER + OPS_IMPORTS + 1];
    char seats[OPS_ROSTER][16], names[OPS_IMPORTS][8], import_seats[OPS_IMPORTS][16];
    dce_memset(items, 0, sizeof(items));
    for (int i = 0; i < OPS_ROSTER; i++) {
        const int st = o->bot[i].state, seat = ops_slot_of(o, (unsigned)i);
        seats[i][0] = 0;
        if (st == OPS_BOT_RECRUITED) { if (seat >= 0) lang_snprintf(seats[i], sizeof(seats[i]), "SEAT %d", seat % 3 + 1); else lang_snprintf(seats[i], sizeof(seats[i]), "IN RESERVE"); }
        else if (st == OPS_BOT_UNLOCKED) lang_snprintf(seats[i], sizeof(seats[i]), "NEW");
        items[i] = (list_item_t){ st == OPS_BOT_LOCKED ? "? ? ?" : opr_rows[i].callsign, seats[i], 0, st == OPS_BOT_LOCKED };
    }
    for (int r = OPS_ROSTER; r < rows - 1; r++) {   /* one row per imported friend, in slot order, with the icon */
        const int slot = menu_op_roster_import(m, r);
        const int seat = ops_slot_of(o, (unsigned)OPS_ID_IMPORT0 + (unsigned)slot);
        ops_import_name(&o->import[slot], names[r - OPS_ROSTER]);
        if (seat >= 0) lang_snprintf(import_seats[r - OPS_ROSTER], sizeof(import_seats[0]), "SEAT %d", seat % 3 + 1); else lang_snprintf(import_seats[r - OPS_ROSTER], sizeof(import_seats[0]), "IN RESERVE");
        items[r] = (list_item_t){ names[r - OPS_ROSTER], import_seats[r - OPS_ROSTER], 0, LIST_ICON };
    }
    items[rows - 1] = (list_item_t){ "IMPORT", NULL, 0, 0 };
    begin(p, "ROSTER", 0, 0);
    list_rows(p, items, rows, row);
    const opr_row_t *r = &opr_rows[row < OPS_ROSTER ? row : 0];
    const int st = row < OPS_ROSTER ? o->bot[row].state : OPS_BOT_RECRUITED;
    char name[24], value[40], note[400];
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
    ocx_card_t card = { 0 };
#else
    ocx_card_t card;
#endif
    const int have = row < OPS_ROSTER && ocx_card(row, &card);
    note[0] = 0;
    if (imp >= 0) {   /* an imported friend: built name, the BIO from the code, trust; A seats them like any recruit, L sends them home */
        const ops_import_t *im = &o->import[imp];
        const int seat = ops_slot_of(o, (unsigned)OPS_ID_IMPORT0 + (unsigned)imp);
        ops_import_name(im, name);
        const unsigned at = import_bio_note(name, im->tier, im->interests, note, sizeof(note));
        lang_snprintf(note + at, sizeof(note) - at, " Trust: %s. A seats them in the team. L sends them home.", oaf_tier_name[ops_affinity_tier_of(im->affinity)]);
        if (seat >= 0) lang_snprintf(value, sizeof(value), "SEAT %d", seat % 3 + 1); else lang_snprintf(value, sizeof(value), "IN RESERVE");
    } else if (import_row) {
        lang_snprintf(name, sizeof(name), "IMPORT");
        lang_snprintf(value, sizeof(value), "%u OF %u HELD", ops_import_count(o), (unsigned)OPS_IMPORTS);
        lang_snprintf(note, sizeof(note), "Enter a friend's FRIEND ID (on their PROFILE page) to add them as a recruit. Up to %u friends.", (unsigned)OPS_IMPORTS);
    } else if (st == OPS_BOT_LOCKED) {
        lang_snprintf(name, sizeof(name), "LOCKED");
        value[0] = 0;
        if (r->flags & OPR_F_REWARD) lang_snprintf(note, sizeof(note), "%s", OCX_SIM_LOCKED_HINT);
        else if (opc_unlocking((unsigned)row)) lang_snprintf(note, sizeof(note), "Clear contract %u, %s, to bring this person to the outpost.", opc_unlocking((unsigned)row), opc_contracts[opc_unlocking((unsigned)row) - 1u].place);
    } else {
        lang_snprintf(name, sizeof(name), "%s", r->callsign);
        lang_snprintf(value, sizeof(value), "%s", st == OPS_BOT_UNLOCKED ? "A: RECRUIT" : seats[row][0] ? seats[row] : "");
        lang_snprintf(note, sizeof(note), "%s %s. %s. %s. Trust: %s.", have && card.rank_role ? card.rank_role : "", opr_skill_names[r->skill % OPR_SKILLS], opr_weapon_names[r->pref_weapon % 8], opr_drive_names[r->drive_pref % 3],
                 oaf_tier_name[ops_affinity_tier(o, (unsigned)row)]);
    }
    card_t c = { 0 };
    c.name = name; c.value = value; c.note = note;
    card_draw(p, &c);
    if (imp >= 0) opi_draw(p->s, md_panel ? PANEL_VALUE_R - opi_size(1) : CARD_R - opi_size(1), DECO_Y(p), 1, 1.0f);   /* the icon at the card's corner, as the list row has it */
    if (row < OPS_ROSTER && st != OPS_BOT_LOCKED && (r->flags & OPR_F_FIXED_COLOUR)) p->s->rect(p->s->user, DECO_X(), DECO_Y(p), 44, 22, r->argb);   /* the armour colour of a companion */
    static const mw_hint_t hints[2] = { { MW_BTN_A, "RECRUIT / SEAT" }, { MW_BTN_B, "BACK" } };
    static const mw_hint_t hints_import[2] = { { MW_BTN_A, "IMPORT" }, { MW_BTN_B, "BACK" } };
    static const mw_hint_t hints_friend[3] = { { MW_BTN_A, "SEAT" }, { MW_BTN_L, "SEND HOME" }, { MW_BTN_B, "BACK" } };
    footer(p, imp >= 0 ? hints_friend : import_row ? hints_import : hints, imp >= 0 ? 3 : 2, NULL, 0);
}

/* IMPORT (OUTPOST Friend ID, a Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST_SHARE_CODE.md): the code line, the grid of the 64 case-sensitive symbols, one refusal line; the card of the decoded friend; the questions of a full squad. */
static const char *import_error_text(const menu_t *m, char *buf, size_t cap) {
    switch (m->imp_err) {
        case OPSH_E_INCOMPLETE: return "CODE NOT COMPLETE";
        case OPSH_E_CHECK: return "CHECK FAILED: LOOK AGAIN AT THE CODE";
        case OPSH_E_DUPLICATE: {
            char name[8];
            ops_import_name(&m->op.import[m->imp_slot >= 0 && m->imp_slot < OPS_IMPORTS ? m->imp_slot : 0], name);
            lang_snprintf(buf, cap, "ALREADY IN YOUR SQUAD: %s", name);
            return buf;
        }
        case 0: return NULL;
        default: return "CODE NOT RECOGNISED";   /* OPSH_E_BAD and OPSH_E_BANNED read the same: the page is not an oracle for the list of refused names */
    }
}

MODE_PAGE static void page_op_import(page_t *p, const menu_t *m) {
    const mw_sink_t *s = p->s;
    char code[OPSH_TEXT_LEN], name[24], newname[8], value[40], note[400], err[48];
    begin(p, "IMPORT", 0, 0);
    /* Missing symbols stay visible without altering case or adding separators. */
    for (int i = 0; i < OPSH_SYMBOLS; i++) code[i] = i < m->imp_n ? m->imp_code[i] : '_';
    code[OPSH_SYMBOLS] = 0;
    card_t c = { 0 };
    c.name = name; c.value = value; c.note = note;
    name[0] = value[0] = note[0] = 0;
    int icon = 0;
    if (md_panel && m->imp_stage == IMP_GRID) md_rows_end = 180 + IMP_ROWS * 22 + 40;   /* the pad grid and a refusal line are the rows: the note starts under them */
    if (m->imp_stage == IMP_GRID) {
        const int x0 = LIST_X, cell_w = LIST_W / IMP_COLS, cell_h = 22, y0 = 180;
        mw_text_fit(s, MW_FONT_ITEM, LIST_X + 4, p->list_top + 2, code, MW_WHITE, LIST_W - 8, MD_ROW_SCALE, 72, 0);
        for (int k = 0; k < IMP_CELLS; k++) {
            const int x = x0 + (k % IMP_COLS) * cell_w, y = y0 + (k / IMP_COLS) * cell_h, on = k == m->imp_cell;
            char one[2] = { opsh_alphabet[k], 0 };
            if (on) mw_selected_bar(s, x, y, cell_w - 2, cell_h - 2, p->pulse);
            else s->rect(s->user, x, y, cell_w - 2, cell_h - 2, 0x66324858u);
            s->text(s->user, MW_FONT_ITEM, x + (cell_w - 2 - tw(s, MW_FONT_ITEM, one, 100)) / 2, mw_text_centre_y(MW_FONT_ITEM, 100, y, cell_h - 2), one, on ? MW_WHITE : MW_ITEM, 100);
        }
        const char *text = import_error_text(m, err, sizeof(err));
        if (text) mw_wrap(s, MW_FONT_SMALL, LIST_X + 4, y0 + IMP_ROWS * cell_h + 22, text, 0xffffa060u, LIST_W - 8, 16, 2, 100);   /* one refusal under the grid, gone at the next key */
        lang_snprintf(name, sizeof(name), "FRIEND ID");
        lang_snprintf(value, sizeof(value), "%d OF %d", m->imp_n, OPSH_SYMBOLS);
        lang_snprintf(note, sizeof(note), "8 symbols, case sensitive (A-Z, a-z, 0-9, + /). D-pad picks, A types, B deletes, R clears.");
    } else if (m->imp_stage == IMP_CONFIRM) {
        if (md_panel) md_rows_end = PANEL_ROWS_TOP + 36;   /* the typed code is the row */
        const ops_share_t *d = &m->imp_decoded;
        mw_text_fit(s, MW_FONT_ITEM, LIST_X + 4, p->list_top + 2, code, MW_WHITE, LIST_W - 8, MD_ROW_SCALE, 72, 0);
        menu_imp_new_name(m, newname);
        lang_snprintf(name, sizeof(name), "%s", newname);
        lang_snprintf(value, sizeof(value), "%s %s", d->gender ? "FEMALE" : "MALE", opsh_role_name(opsh_role(d->interests)));
        const unsigned at = import_bio_note(newname, d->tier, d->interests, note, sizeof(note));
        lang_snprintf(note + at, sizeof(note) - at, " Starts as a stranger. A keeps this friend, B goes back to the code.");
        icon = 1;
    } else {   /* the full squad: the 8 held; UP / DOWN pick one, then the last question */
        list_item_t items[OPS_IMPORTS];
        char names[OPS_IMPORTS][8];
        int n = 0, at = 0;
        dce_memset(items, 0, sizeof(items));
        for (int i = 0; i < OPS_IMPORTS; i++) {
            if (!(m->op.import[i].flags & 1u)) continue;
            ops_import_name(&m->op.import[i], names[n]);
            if (m->imp_stage == IMP_SENDHOME ? i == m->imp_slot : n == m->imp_row) at = n;
            items[n] = (list_item_t){ names[n], opsh_role_name(opsh_role(m->op.import[i].interests)), 0, LIST_ICON };
            n++;
        }
        list_rows(p, items, n, at);
        if (m->imp_stage == IMP_FULL) {
            lang_snprintf(name, sizeof(name), "SQUAD FULL");
            lang_snprintf(value, sizeof(value), "%d OF %d HELD", n, OPS_IMPORTS);
            lang_snprintf(note, sizeof(note), "You keep %d friends already. Pick the one to send home to make room for %.4s. Nothing changes until you say so.", n, m->imp_decoded.tag);
        } else {
            const int slot = m->imp_slot >= 0 && m->imp_slot < OPS_IMPORTS ? m->imp_slot : 0;
            ops_import_name(&m->op.import[slot], name);
            lang_snprintf(value, sizeof(value), "SEND HOME?");
            if (m->imp_pending) {
                menu_imp_new_name(m, newname);
                lang_snprintf(note, sizeof(note), "SEND %s HOME FOR %s? A sends them home; B goes back.", name, newname);
            } else lang_snprintf(note, sizeof(note), "SEND %s HOME? A sends them home and their trust with you is lost. B cancels.", name);
        }
    }
    card_draw(p, &c);
    if (icon) opi_draw(s, md_panel ? PANEL_VALUE_R - opi_size(1) : CARD_R - opi_size(1), DECO_Y(p), 1, 1.0f);
    static const mw_hint_t hints_grid[3] = { { MW_BTN_A, "TYPE" }, { MW_BTN_B, "DELETE" }, { MW_BTN_R, "CLEAR" } };
    static const mw_hint_t hints_ok[2] = { { MW_BTN_A, "KEEP" }, { MW_BTN_B, "BACK" } };
    static const mw_hint_t hints_pick[3] = { { MW_BTN_UPDOWN, "CHOOSE" }, { MW_BTN_A, "SELECT" }, { MW_BTN_B, "BACK" } };
    static const mw_hint_t hints_yes[2] = { { MW_BTN_A, "SEND HOME" }, { MW_BTN_B, "BACK" } };
    if (m->imp_stage == IMP_GRID) footer(p, hints_grid, 3, NULL, 0);
    else if (m->imp_stage == IMP_CONFIRM) footer(p, hints_ok, 2, NULL, 0);
    else if (m->imp_stage == IMP_FULL) footer(p, hints_pick, 3, NULL, 0);
    else footer(p, hints_yes, 2, NULL, 0);
}

#define CODEX_LINES_MAX 120
typedef struct { const char *text; int length; uint8_t kind; } codex_line_t;   /* kind 0 body, 1 field title */

/* F2: the whole text in the language first (a field is one key), its lines are pieces of it (lang_raw: no lookup of a probe; codex_draw_body draws them raw) */
static int codex_wrap(const mw_sink_t *s, const char *text, int width, codex_line_t *lines, int count, int cap) {
    const char *at = LT(text);
    lang_raw++;
    while (*at && count < cap) {
        while (*at == ' ') at++;
        const char *start = at, *best = at;
        int best_len = 0;
        char probe[96];
        for (const char *q = at; ; q++) {
            if (*q == ' ' || *q == 0) {
                const int n = (int)(q - start);
                if (n >= (int)sizeof(probe)) break;
                dce_memcpy(probe, start, (size_t)n);
                probe[n] = 0;
                if (tw(s, MW_FONT_SMALL, probe, 100) > width && best_len) break;
                best = q;
                best_len = n;
                if (*q == 0) break;
            }
        }
        if (!best_len) { best = at + 1; best_len = 1; }
        lines[count++] = (codex_line_t){ start, best_len, 0 };
        at = best;
    }
    lang_raw--;
    return count;
}
/* a wrapped line: a body line is a piece of a looked-up text (raw), a field title a key of its own */
static void codex_draw_line(const mw_sink_t *s, int x, int y, const codex_line_t *l, uint32_t argb) {
    char buf[96];
    const int n = l->length < (int)sizeof(buf) - 1 ? l->length : (int)sizeof(buf) - 1;
    dce_memcpy(buf, l->text, (size_t)n);
    buf[n] = 0;
    if (!l->kind) lang_raw++;
    s->text(s->user, MW_FONT_SMALL, x, y, buf, argb, 100);
    if (!l->kind) lang_raw--;
}

/* CODEX (OUTPOST, a Halo: DCE DEPARTURE): the 21 people as a list (a locked one is a silhouette), the selected one's card scrolls: name, age, then the eight fields of outpost_codex.h ocx_card (rank and role ... namesake). A talks. */
static void codex_tabs(page_t *p, int tab) {
    static const char *const names[2] = { "PEOPLE", "ARCHIVE" };
    s_tab_tight = 1;
    mw_draw_tabs(p->s, names, 2, tab, md_panel ? PANEL_TEXT_X : LIST_X + 5, md_panel ? PANEL_VALUE_R : CARD_R, md_panel ? PANEL_ROWS_TOP + 10 : TAB_BASE, NULL, NULL);
    s_tab_tight = 0;
    if (md_panel) p->list_top += 22;   /* the tab names are the line under the page name */
}

/* The CODEX's ARCHIVE section (OUTPOST, a Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST.md 3.4): the 31 documents of 83's story file: the opening (listed once it has played), a report for each contract (once cleared), the ending (once TERMINUS is held);
 * a locked one reads ???. A reads an open one in the reader (main.c launch 11); reading it to the end the first time clears NEW and pays SUPPLY and EARNED, closing early leaves it NEW. */
static void page_op_codex_story(page_t *p, const menu_t *m) {
    const ops_t *o = &m->op;
    const int row = m->story_row >= 0 && m->story_row < OD_DOCS ? m->story_row : 0;
    list_item_t items[OD_DOCS];
    char titles[OD_DOCS][40];
    dce_memset(items, 0, sizeof(items));
    for (unsigned id = 0; id < OD_DOCS; id++) {
        const int open = od_open(o, id);
        od_title(id, titles[id], sizeof(titles[id]));
        items[id] = (list_item_t){ open ? titles[id] : "?????", open ? (od_read(o, id) ? lang_trc("state", "READ") : "NEW") : NULL, 0, !open };
    }
    begin(p, "CODEX", 1, 0);
    codex_tabs(p, 1);
    list_rows(p, items, OD_DOCS, row);
    const int open = od_open(o, (unsigned)row);
    char note[160];
    card_t c = { 0 };
    if (open) {
        c.name = titles[row]; c.value = od_read(o, (unsigned)row) ? lang_trc("state", "READ") : "NEW";
        lang_snprintf(note, sizeof(note), "%s", row == 0 ? "The opening: how the detachment came to the platform. A reads it again." : row == OD_TIE_IN ? "How the contracts came about. A reads it." : row == OD_BRIDGE ? "A page for the second disc. A reads it." : row == OD_ENDING ? "The ending of the outpost's first chapter. A reads it." :
                 "The contract report and a diary page. UP / DOWN scroll; A pauses.");
        if (!od_read(o, (unsigned)row)) c.status = "READ TO THE END: NEW CLEARS, 25 SUPPLY";
    } else {
        c.name = "LOCKED";
        od_locked_hint((unsigned)row, note, sizeof(note));
    }
    c.note = note;
    card_draw(p, &c);
    static const mw_hint_t hints[4] = { { MW_BTN_L, "TAB" }, { MW_BTN_R, "TAB" }, { MW_BTN_A, "READ" }, { MW_BTN_B, "BACK" } };
    footer(p, hints, 4, NULL, 0);
}

MODE_PAGE static void page_op_codex(page_t *p, const menu_t *m) {
    if (m->cdx_tab) { page_op_codex_story(p, m); return; }
    const mw_sink_t *s = p->s;
    const ops_t *o = &m->op;
    const int row = m->cdx_row >= 0 && m->cdx_row < OPS_ROSTER ? m->cdx_row : 0;
    list_item_t items[OPS_ROSTER];
    dce_memset(items, 0, sizeof(items));
    for (int i = 0; i < OPS_ROSTER; i++) {
        const int st = o->bot[i].state;
        items[i] = (list_item_t){ st == OPS_BOT_LOCKED ? "? ? ?" : opr_rows[i].callsign, st == OPS_BOT_LOCKED ? NULL : oaf_tier_name[ops_affinity_tier(o, (unsigned)i)], 0, st == OPS_BOT_LOCKED };
    }
    begin(p, "CODEX", 1, 0);
    codex_tabs(p, 0);
    if (md_panel) p->list_bottom = 256;   /* four people in the window, the card text under them */
    list_rows(p, items, OPS_ROSTER, row);
    const opr_row_t *r = &opr_rows[row];
    const int locked = o->bot[row].state == OPS_BOT_LOCKED;
    const int top = md_panel ? 262 - 14 : p->card_top, x = CARD_X, right = RD_RIGHT();
    if (md_panel) s->rect(s->user, 0, 262, PANEL_PAGE_W, 1, mw_theme->hair);
    ocx_card_t card;
    const int have = ocx_card(row, &card);
    codex_line_t lines[CODEX_LINES_MAX];
    int count = 0;
    if (locked || !have) {
        mw_text_fit(s, MW_FONT_HEADER, x, top + 30, "LOCKED", MW_HEAD, CARD_W, md_panel ? panel_pct(MW_FONT_HEADER, 12) : 100, 60, 0);
        static char hint[120];
        if (r->flags & OPR_F_REWARD) lang_snprintf(hint, sizeof(hint), "%s", OCX_SIM_LOCKED_HINT);
        else if (opc_unlocking((unsigned)row)) lang_snprintf(hint, sizeof(hint), "Clear contract %u, %s, to bring this person to the outpost.", opc_unlocking((unsigned)row), opc_contracts[opc_unlocking((unsigned)row) - 1u].place);
        else hint[0] = 0;
        count = codex_wrap(s, hint, CARD_W - 16, lines, 0, CODEX_LINES_MAX);
    } else {
        char head[96];
        if (r->flags & OPR_F_FIXED_COLOUR) s->rect(s->user, x, top + 14, 14, 14, r->argb);
        mw_text_fit(s, MW_FONT_HEADER, x + ((r->flags & OPR_F_FIXED_COLOUR) ? 22 : 0), top + 30, r->callsign, MW_HEAD, CARD_W - 120, md_panel ? panel_pct(MW_FONT_HEADER, 12) : 100, 60, 0);
        lang_snprintf(head, sizeof(head), "%s   AGE %d", card.full ? card.full : "", card.age);
        mw_text_fit(s, MW_FONT_SMALL, x, top + 52, head, MW_BODY, CARD_W, 100, 70, 0);
        s->rect(s->user, x, top + 60, CARD_W, 1, MW_RULE);
        struct { const char *title, *text; } fields[] = {
            { "RANK AND ROLE", card.rank_role }, { "HOMETOWN", card.hometown }, { "RELATIONSHIP", card.relationship }, { "DRIVING", card.driving },
            { "SAYING", card.saying }, { "IN A FIGHT", card.fight_tell }, { "BACKSTORY", card.backstory }, { "NAMESAKE", card.namesake },
        };
        for (unsigned f = 0; f < sizeof(fields) / sizeof(fields[0]) && count < CODEX_LINES_MAX - 1; f++) {
            if (!fields[f].text || !fields[f].text[0]) continue;
            lines[count++] = (codex_line_t){ fields[f].title, (int)strlen(fields[f].title), 1 };
            count = codex_wrap(s, fields[f].text, CARD_W - 16, lines, count, CODEX_LINES_MAX);
        }
    }
    const int pitch = RD_PITCH(), first_y = top + 80, last_y = RD_BOTTOM();
    const int visible = (last_y - first_y) / pitch + 1;
    menu_codex_max_scroll = count > visible ? count - visible : 0;
    int scroll = m->cdx_scroll < 0 ? 0 : m->cdx_scroll > menu_codex_max_scroll ? menu_codex_max_scroll : m->cdx_scroll;
    for (int i = 0; i < visible && scroll + i < count; i++) {
        const codex_line_t *l = &lines[scroll + i];
        codex_draw_line(s, x + (l->kind ? 0 : 8), first_y + i * pitch, l, l->kind ? MW_MUTE : MW_WHITE);
    }
    if (count > visible) {
        mw_scrollbar_t bar;
        mw_scrollbar_layout(&bar, md_panel ? right : right + 4, first_y - 12, last_y - first_y + 8, scroll, visible, count);
        mw_scrollbar_draw(s, &bar);
    }
    static const mw_hint_t hints[5] = { { MW_BTN_L, "TAB" }, { MW_BTN_R, "TAB" }, { MW_BTN_LEFTRIGHT, "SCROLL" }, { MW_BTN_A, "TALK" }, { MW_BTN_B, "BACK" } };
    footer(p, hints, 5, NULL, 0);
}

/* TALK (OUTPOST O8, a Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST.md 3.5): the list is what the person can answer now (the topic wheel, new topics first), or the choices of a topic about someone, something or somewhere; the card is the log
 * of the talk, newest at the bottom. Words are 83's lines (outpost_chat.h), picked by outpost_talk.c. */
MODE_PAGE static void page_op_talk(page_t *p, const menu_t *m) {
    const mw_sink_t *s = p->s;
    const int id = m->talk_id >= 0 && m->talk_id < OPS_ROSTER ? m->talk_id : 0;
    const int rows = m->talk_stage ? m->talk_choice_n : m->talk_topic_n;
    const int sel = rows > 0 ? (m->talk_sel < 0 ? 0 : m->talk_sel >= rows ? rows - 1 : m->talk_sel) : 0;
    list_item_t items[MENU_TALK_MAX + 1];
    dce_memset(items, 0, sizeof(items));
    int count = 0;
    for (int i = 0; i < rows && i < MENU_TALK_MAX; i++) {
        const int v = m->talk_stage ? m->talk_choice[i] : m->talk_topics[i];
        const char *label;
        if (!m->talk_stage) label = v >= OCT_T_GREETING && v < OCT_T_END ? oct_topic_label[v - OCT_T_GREETING] : "?";
        else if (m->talk_choice_kind == OCT_SLOT_BOT) label = v < OPR_COUNT ? opr_rows[v].callsign : "?";
        else if (m->talk_choice_kind == OCT_SLOT_INTEREST) label = v < OPX_INTERESTS ? opx_interest_name[v] : "?";
        else label = v < 8 ? opr_arena_names[v] : "?";
        items[count++] = (list_item_t){ label, NULL, 0, 0 };
    }
    if (!count) items[count++] = (list_item_t){ "(NOTHING TO SAY)", NULL, 0, 1 };
    char title[40];
    lang_snprintf(title, sizeof(title), "TALK: %.12s", opr_rows[id].callsign);
    begin(p, title, 0, 0);
    if (md_panel) p->list_bottom = 238;   /* four topics in the window, the talk under them */
    list_rows(p, items, count, sel);
    const int top = md_panel ? 232 : p->card_top, x = CARD_X;
    char head[48];
    lang_snprintf(head, sizeof(head), "%s   %s", m->op.tag, m->talk_stage ? "CHOOSE" : oaf_tier_name[ops_affinity_tier(&m->op, (unsigned)id)]);
    mw_text_fit(s, MW_FONT_SMALL, x, top + 26, head, MW_MUTE, CARD_W, 100, 70, 0);
    s->rect(s->user, md_panel ? 0 : x, top + 34, md_panel ? PANEL_PAGE_W : CARD_W, 1, md_panel ? mw_theme->hair : MW_RULE);
    codex_line_t lines[48];
    int nl = 0;
    char texts[MENU_TALK_LOG][MENU_TALK_LINE + 24];
    for (int i = 0; i < m->talk_log_n && i < MENU_TALK_LOG; i++) {
        const int who = m->talk_who[i];
        lang_snprintf(texts[i], sizeof(texts[i]), "%.12s: %.96s", who == 0 ? m->op.tag : who == 1 ? opr_rows[id].callsign : "NOTE", m->talk_log[i]);
        if (who == 2) lang_snprintf(texts[i], sizeof(texts[i]), "%s", m->talk_log[i]);
        nl = codex_wrap(s, texts[i], CARD_W - 16, lines, nl, 48);
    }
    const int pitch = RD_PITCH(), first_y = top + 58, last_y = RD_BOTTOM(), visible = (last_y - first_y) / pitch + 1;
    const int from = nl > visible ? nl - visible : 0;   /* the newest at the bottom */
    for (int i = from; i < nl; i++) codex_draw_line(s, x, first_y + (i - from) * pitch, &lines[i], MW_WHITE);
    static const mw_hint_t hints[2] = { { MW_BTN_A, "ASK" }, { MW_BTN_B, "BACK" } };
    footer(p, hints, 2, NULL, 0);
}

/* REWARD (OUTPOST O11): TERMINUS cleared for the first time brings the training core online: 83's public text, ten short lines. A goes on. */
MODE_PAGE static void page_op_reward(page_t *p, const menu_t *m) {
    (void)m;
    begin(p, "SIMULATOR ONLINE", 0, 0);
    list_row(p, 0, "NEW ENTRY", OCX_SIM_NAME, 1);
    const mw_sink_t *s = p->s;
    const int top = md_panel ? md_rows_end - 4 - 34 + 22 : p->card_top, x = CARD_X;   /* the panel: the lines under the one row */
    for (int i = 0; i < OCX_SIM_UNLOCK_LINES; i++) mw_text_fit(s, MW_FONT_SMALL, x, top + 34 + i * (md_panel ? 16 : 20), ocx_sim_unlock[i], i == 0 || i == OCX_SIM_UNLOCK_LINES - 1 ? MW_HEAD : MW_WHITE, CARD_W, 100, 70, 0);
    static const mw_hint_t hints[1] = { { MW_BTN_A, "CONTINUE" } };
    footer(p, hints, 1, NULL, 0);
}

/* ROSTER OPEN (#399,: after Contract 1 first ends, say the roster can add team members now; Gouache's wording): shown once, after the first clear of Contract 1, before the pages that follow it.
 * Two rows like the seat ask: OPEN ROSTER, CONTINUE (B is CONTINUE). */
MODE_PAGE static void page_op_roster_note(page_t *p, const menu_t *m) {
    static const char *const labels[SQUAD_ROWS] = { "OPEN ROSTER", "CONTINUE" };
    const int row = m->squad_row >= 0 && m->squad_row < SQUAD_ROWS ? m->squad_row : 0;
    begin(p, "ROSTER OPEN", 0, 0);
    for (int i = 0; i < SQUAD_ROWS; i++) list_row(p, i, labels[i], NULL, i == row);
    card_t c = { 0 };
    c.note = "People you have met can join your team.";
    card_draw(p, &c);
    static const mw_hint_t hints[1] = { { MW_BTN_A, "SELECT" } };
    footer(p, hints, 1, NULL, 0);
}

/* TEAM SEATS OPEN (#399,: a contract's start with an open seat says so and asks ADD SQUAD or CONTINUE): between the briefing's START and the run. */
MODE_PAGE static void page_op_squad_ask(page_t *p, const menu_t *m) {
    static const char *const labels[SQUAD_ROWS] = { "ADD SQUAD", "CONTINUE" };
    const int row = m->squad_row >= 0 && m->squad_row < SQUAD_ROWS ? m->squad_row : 0;
    char note[96];
    begin(p, "TEAM SEATS OPEN", 0, 0);
    for (int i = 0; i < SQUAD_ROWS; i++) list_row(p, i, labels[i], NULL, i == row);
    lang_snprintf(note, sizeof(note), "Team seats open: %d of %d.", m->squad_open, OPS_SLOTS);
    card_t c = { 0 };
    c.note = note;
    card_draw(p, &c);
    static const mw_hint_t hints[2] = { { MW_BTN_A, "SELECT" }, { MW_BTN_B, "BACK" } };
    footer(p, hints, 2, NULL, 0);
}

/* FIELD OPS (VMU, docs/archive/feature/VMU_MINIGAME.md; Halo: DCE DEPARTURE, not OpenCE): the report of the start-up check of the VMU cards (outpost_train.h ot_check): what it found, the SUPPLY it paid and the skill levels the character keeps.
 * The levels are shown; their effect on the game is not wired yet (outpost_caps.h). */
MODE_PAGE static void page_op_fieldops(page_t *p, const menu_t *m) {
    const ot_report_t *r = &m->train_report;
    const ops_t *o = &m->op;
    char value[32], status[64], note[320];
    const char *name = "NO CARD";
    switch (r->kind) {
        case OT_MERGED:
            name = "TRAINING MERGED";
            lang_snprintf(note, sizeof(note), "%u levels and %u XP came in from the VMU card. Paid: %u SUPPLY, and as much EARNED.", r->levels, r->xp, r->supply);
            break;
        case OT_NOTHING_NEW:
            name = "NOTHING NEW";
            lang_snprintf(note, sizeof(note), "The VMU card holds no training newer than the last merge. Nothing paid.");
            break;
        case OT_OTHERS_ONLY:
            name = "NOT YOURS";
            lang_snprintf(note, sizeof(note), "The VMU cards hold another character's training. Nothing was taken.");
            break;
        default:
            lang_snprintf(note, sizeof(note), "No FIELD OPS character on a VMU card. Copy FIELDCHR to a VMU in any slot, then start the game again.");
            break;
    }
    lang_snprintf(value, sizeof(value), "%lu SUPPLY", (unsigned long)o->supply);
    lang_snprintf(status, sizeof(status), "SHIELD %u  MOVE %u  MELEE %u  REVIVE %u  AIM %u", (unsigned)o->train.level[0], (unsigned)o->train.level[1], (unsigned)o->train.level[2], (unsigned)o->train.level[3], (unsigned)o->train.level[4]);
    begin(p, "FIELD OPS", 0, 0);
    list_row(p, 0, "REPORT", value, 1);
    card_t c = { 0 };
    c.name = name;
    c.value = value;
    c.note = note;
    c.status = status;
    card_draw(p, &c);
    static const mw_hint_t hints[1] = { { MW_BTN_A, "BACK" } };
    footer(p, hints, 1, NULL, 0);
}

/* BASE (OUTPOST O9, a Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST_BASE.md): six facilities at levels 0 to 3 bought with SUPPLY, and PRACTICE (the SHOOTING RANGE run). The card: the level, the price of the next one, what the level does and what
 * the next adds (outpost_base.h obase_rows), the ARMOURY's second weapon as chips from level 2, and the last answer. Closed until contract 5, THE RUBBLE, is cleared. */
MODE_PAGE static void page_op_base(page_t *p, const menu_t *m) {
    const ops_t *o = &m->op;
    const int row = m->base_row >= 0 && m->base_row < BASE_ROWS ? m->base_row : 0, open = ops_base_open(o);
    list_item_t items[BASE_ROWS];
    char levels[BASE_ROWS][16];
    dce_memset(items, 0, sizeof(items));
    int engineer_row = 0;   /* an ENGINEER in the team's roster takes 10 % off the MOTOR POOL (the price the card shows) */
    for (unsigned i = 0; i < OPS_ROSTER && i < OPR_COUNT; i++) if (o->bot[i].state == OPS_BOT_RECRUITED && opr_rows[i].skill == OPR_SKILL_ENGINEER) engineer_row = 1;
    for (int f = 0; f < OPS_FACILITIES; f++) {
        const unsigned l = obase_level(o->base, (unsigned)f);
        const uint32_t cost = l >= OBA_LEVELS ? 0u : obase_cost(o->base, (unsigned)f, engineer_row);
        if (l >= OBA_LEVELS) lang_snprintf(levels[f], sizeof(levels[f]), "MAX"); else if (open && cost) lang_snprintf(levels[f], sizeof(levels[f]), "LV %u   COST %lu", l, (unsigned long)cost); else lang_snprintf(levels[f], sizeof(levels[f]), "LEVEL %u", l);   /* #400: the price on its row, dim when she cannot pay it */
        items[f] = (list_item_t){ obase_rows[f].name, levels[f], 0, !open ? LIST_DIM : (open && cost ? (LIST_VALUE_COST | (cost > o->supply ? LIST_COST_LOCKED : 0)) : 0) };
    }
    lang_snprintf(levels[BASE_ROW_PRACTICE], sizeof(levels[BASE_ROW_PRACTICE]), "%s", obase_range(o->base).open ? "OPEN" : "CLOSED");
    items[BASE_ROW_PRACTICE] = (list_item_t){ "PRACTICE", levels[BASE_ROW_PRACTICE], 0, !open || !obase_range(o->base).open };
    begin(p, "BASE", 0, 0);
    list_rows(p, items, BASE_ROWS, row);
    static const char *const messages[6] = { "", "BOUGHT.", "NOT ENOUGH SUPPLY.", "ALREADY AT THE TOP LEVEL.", "CLEAR CONTRACT 5, THE RUBBLE, TO OPEN THE BASE.", "BUY THE SHOOTING RANGE FIRST." };
    char value[48], note[300], status[96];   /* status: the supply count and a message, PT-BR 75 (the PT-BR / RU table lengths) */
    card_t c = { 0 };
    const char *pick_names[4];
    const int msg = open ? m->base_msg % 6 : 0;   /* closed: the count alone (the message would repeat the note) */
    lang_snprintf(status, sizeof(status), "%s", messages[msg]);   /* #400: the count is in the title band now */
    c.status = status;
    if (!open) {
        c.name = "BASE CLOSED"; c.note = "The detachment holds no base yet. Clear contract 5, THE RUBBLE, and the outpost moves in.";
    } else if (row == BASE_ROW_PRACTICE) {
        c.name = "PRACTICE";
        c.note = obase_range(o->base).open ? "A starts a practice run: target dummies, no waves, no score. Saved records stay." : "The shooting range is closed. Buy it first (SHOOTING RANGE).";
    } else {
        const unsigned f = (unsigned)row, l = obase_level(o->base, f);
        int engineer = 0;
        for (unsigned i = 0; i < OPS_ROSTER && i < OPR_COUNT; i++) if (o->bot[i].state == OPS_BOT_RECRUITED && opr_rows[i].skill == OPR_SKILL_ENGINEER) engineer = 1;
        const uint32_t price = obase_cost(o->base, f, engineer);
        if (price) lang_snprintf(value, sizeof(value), "LEVEL %u   COST %lu", l, (unsigned long)price); else lang_snprintf(value, sizeof(value), "LEVEL %u   MAX", l);
        c.value_dim = price > o->supply;   /* #400: dim when she cannot pay it */
        lang_snprintf(note, sizeof(note), "%s.%s%s", obase_rows[f].line[l], price ? " NEXT: " : "", price ? obase_rows[f].line[l + 1] : "");
        c.name = obase_rows[f].name; c.value = value; c.note = note;
        if (f == OBA_ARMOURY && l >= 2) {   /* the second weapon: LEFT / RIGHT */
            uint8_t picks[4];
            const unsigned n = obase_armoury_picks(l, picks);
            for (unsigned i = 0; i < n; i++) pick_names[i] = opr_weapon_names[picks[i] % 8];
            c.adjustable = 1; c.options = pick_names; c.option_count = (int)n; c.option_current = o->armoury_pick < n ? o->armoury_pick : 0;
        }
    }
    card_draw(p, &c);
    static const mw_hint_t hints[2] = { { MW_BTN_A, "BUY" }, { MW_BTN_B, "BACK" } };   /* #400 (Gouache): short, so the footer version stays; PRACTICE starts, below */
    static const mw_hint_t hints_start[2] = { { MW_BTN_A, "START" }, { MW_BTN_B, "BACK" } };
    static const mw_hint_t hints_short[1] = { { MW_BTN_B, "BACK" } };
    int cannot_pay = 0;   /* #400: the A BUY prompt is off on a row she cannot pay (Gouache) */
    if (open && row != BASE_ROW_PRACTICE) { const unsigned f = (unsigned)row; const uint32_t cost = obase_level(o->base, f) >= OBA_LEVELS ? 0u : obase_cost(o->base, f, engineer_row); cannot_pay = cost > o->supply; }
    if (cannot_pay) footer(p, hints_short, 1, NULL, 0); else footer(p, row == BASE_ROW_PRACTICE ? hints_start : hints, 2, NULL, 0);
}

/* ARMOUR UP (OUTPOST O12, a Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST.md 3.7): shown after the debrief when a contract clear raised the tier (C05 MARK V, C15 MARK VI). Flat quads and text: the old and the new name, the SERVICE bar, the colour chip and
 * the bonuses of the new tier (outpost_caps.h, which replace the last tier's, they do not add). A continues. The new body is seen in the next mission's third person view; the first person arms stay the same. */
MODE_PAGE static void page_op_armour_up(page_t *p, const menu_t *m) {
    static const char *const stats[3] = { "SHIELD RECHARGE DELAY", "MOVEMENT SPEED", "MELEE DAMAGE" };   /* oc_stat_t OC_SHIELD_DELAY, OC_MOVE_SPEED, OC_MELEE_DAMAGE */
    const unsigned now = (unsigned)(m->au_new < 0 ? 0 : m->au_new >= OA_TIERS ? OA_TIERS - 1 : m->au_new), was = (unsigned)(m->au_old < 0 ? 0 : m->au_old >= OA_TIERS ? OA_TIERS - 1 : m->au_old);
    char name[40], value[40], note[240];
    lang_snprintf(name, sizeof(name), "%s > %s", oa_name[was], oa_name[now]);
    const unsigned tier = oa_tier_for(m->op.chain, m->op.tier), next = oa_next_contract(tier);   /* the story chain (C05 MARK V, C15 MARK VI) */
    if (next) lang_snprintf(value, sizeof(value), "NEXT ARMOUR AT C%02u", next);
    else lang_snprintf(value, sizeof(value), "TOP ARMOUR");
    oc_levels_t lv = { (uint8_t)now, 0, 0, 0 };
    int n = lang_snprintf(note, sizeof(note), "You earned a new armour. Bonuses: ");
    for (int s = 0; s < 3 && n > 0 && n < (int)sizeof(note) - 50; s++) {
        const int amount = oc_source_amount(s, OC_SRC_ARMOUR, OC_WHO_PLAYER, &lv);
        if (amount) n += lang_snprintf(note + n, sizeof(note) - (size_t)n, "%s%s %c%d.%d%%", n > 34 ? ", " : "", stats[s], oc_shortens(s) ? '-' : '+', amount / 10, amount % 10);
    }
    lang_snprintf(note + n, sizeof(note) - (size_t)n, ". They replace the last tier's.");
    begin(p, "ARMOUR UP", 0, 0);
    list_row(p, 0, "FROM", oa_name[was], 0);
    list_row(p, 1, "TO", oa_name[now], 1);
    card_t c = { 0 };
    c.name = name; c.value = value; c.slider_max = 100; c.slider_value = (int)oa_service_percent(m->op.chain, tier);
    c.note = note;
    card_draw(p, &c);
    p->s->rect(p->s->user, DECO_X(), DECO_Y(p), 44, 22, opp_colour_argb(m->op.colour));   /* the colour chip: your armour takes it */
    static const mw_hint_t hints[1] = { { MW_BTN_A, "CONTINUE" } };
    footer(p, hints, 1, NULL, 0);
}

/* The 16 interests: a list, A toggles the highlighted one, three at most. */
MODE_PAGE static void page_op_interests(page_t *p, const menu_t *m) {
    list_item_t items[OPS_INTEREST_BITS];
    for (int i = 0; i < OPS_INTEREST_BITS; i++) items[i] = (list_item_t){ opp_interest_names[i], ops_interest_has(&m->op, (unsigned)i) ? "YES" : NULL, 0, 0 };
    const int row = m->int_row >= 0 && m->int_row < OPS_INTEREST_BITS ? m->int_row : 0;
    begin(p, "INTERESTS", 0, 0);
    list_rows(p, items, OPS_INTEREST_BITS, row);
    card_t c = { 0 };
    c.name = opp_interest_names[row];
    c.value = ops_interest_has(&m->op, (unsigned)row) ? "YES" : "NO";
    c.note = ops_interest_count(&m->op) >= OPS_INTEREST_PICKS && !ops_interest_has(&m->op, (unsigned)row) ? "Three are picked. Turn one off first." : "A toggles it. Up to three. Squad mates with the same interest warm to you faster.";
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* FIREFIGHT HIGH SCORES (a Halo: DCE extra): the sixteen best runs by score; the card shows the highlighted one: wave, side, difficulty, time survived, kills and the weapon fired most.
 * DIFFICULTY (docs/archive/outpost/OUTPOST_MISSIONS.md 3.1): a row ends with the first letter of its word (E, N, H, L: the full words do not fit the row beside the players and the wave) and C and the contract's number for
 * a contract run; the card spells the word out. A row from before reads NORMAL, free play. */
MODE_PAGE static void page_ff_scores(page_t *p, const menu_t *m) {
    static const char *const sides[MENU_FF_SIDES] = { "FLOOD", "COVENANT", "QUARANTINE" };
    const ffr_table_t *t = &m->ff_table;
    begin(p, "HIGH SCORES", 0, 0);
    char label[FFR_MAX][24], value[FFR_MAX][24];   /* label: "NO RUNS YET" in RU is 15 */
    const int rows = t->count ? t->count : 1;
    list_item_t items[FFR_MAX];
    for (int i = 0; i < rows; i++) {
        if (!t->count) { lang_snprintf(label[i], sizeof(label[i]), "NO RUNS YET"); value[i][0] = 0; }
        else {
            lang_snprintf(label[i], sizeof(label[i]), "%lu", (unsigned long)t->e[i].score);
            char pl[8];
            ffr_players_text(pl, sizeof(pl), t->e[i].humans ? t->e[i].humans : 1u, t->e[i].bots);
            char contract[8] = "";
            if (t->e[i].contract) lang_snprintf(contract, sizeof(contract), " C%u", (unsigned)t->e[i].contract);
            lang_snprintf(value[i], sizeof(value[i]), "%s W%u%s %c%s", pl, (unsigned)t->e[i].wave, t->e[i].won ? "*" : "", ff_diff_names[ffr_entry_level(&t->e[i])][0], contract);
        }
        items[i] = (list_item_t){ label[i], value[i][0] ? value[i] : NULL, 0, 0 };
    }
    list_rows(p, items, rows, m->ff_score_row);
    card_t c = { 0 };
    char name[24], note[200];
    if (t->count) {
        const int k = m->ff_score_row >= 0 && m->ff_score_row < t->count ? m->ff_score_row : 0;
        const ffr_entry_t *e = &t->e[k];
        const int fav = ffr_favourite(e);
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
        lang_snprintf(name, sizeof(name), "#%u  %lu", (unsigned)k + 1u, (unsigned long)e->score);
#else
        lang_snprintf(name, sizeof(name), "#%d  %lu", k + 1, (unsigned long)e->score);
#endif
        char pl[8];
        ffr_players_text(pl, sizeof(pl), e->humans ? e->humans : 1u, e->bots);
        char contract[16] = "";
        if (e->contract) lang_snprintf(contract, sizeof(contract), ", contract %u", (unsigned)e->contract);
        lang_snprintf(note, sizeof(note), "Wave %u%s, vs %s%s%s, %s, %s%s. Time %u:%02u. %u kills. Favourite weapon: %s.", (unsigned)e->wave, e->won ? " (all 10 cleared)" : "",
                 sides[(e->side & 15) < MENU_FF_SIDES ? (e->side & 15) : 0], arena_suffix(e->side >> 4), e->endless ? ", endless" : "", pl, ff_diff_names[ffr_entry_level(e)], contract,
                 (unsigned)(e->seconds / 60u), (unsigned)(e->seconds % 60u), (unsigned)e->kills, fav >= 0 ? ffr_weapon_names[fav] : "none");
        c.name = name;
        c.note = note;
    } else {
        c.name = "HIGH SCORES";
        c.note = "Survive at least one wave in OUTPOST FIREFIGHT and your run is kept here.";
    }
    if (!m->ff_saved) { c.status = "No VMU: scores not saved."; c.status_colour = MW_WARN; }   /* G3: a save that worked is silence */
    card_draw(p, &c);
    footer(p, hints_select + 1, 1, NULL, 0);
}

/* #215 the confirm card of the restart rows and save-and-quit (Gouache's spec, both themes): the pause dims 40 % behind, the pop-up card family (the 2 px rule on the
 * left, no icon, no red), the row name, what is lost, NO / YES chips centred (NO first, lit on open; YES never coloured but lit), the A / B hints. */
static void confirm_card(const page_t *p, const char *name, const char *line, int yes) {
    const mw_sink_t *s = p->s;
    static const char *const chip[2] = { "NO", "YES" };
    const int w = 420, x = (640 - w) / 2, box = mw_cap_height(MW_FONT_SMALL, 100) + 7, pad = 14, gap = 24;
    const int cw[2] = { tw(s, MW_FONT_SMALL, chip[0], 100) + 2 * pad, tw(s, MW_FONT_SMALL, chip[1], 100) + 2 * pad };
    const int hw[2] = { mw_chip_width(s, MW_BTN_A) + 6 + tw(s, MW_FONT_SMALL, "CHOOSE", 100), mw_chip_width(s, MW_BTN_B) + 6 + tw(s, MW_FONT_SMALL, "BACK", 100) };
    const int h = 24 + 20 + 24 + box + 30 + 14, y = (480 - h) / 2, chips_y = y + 24 + 20 + 16, hint_y = chips_y + box + 26;
    mw_layer(s, 1);   /* the dim too: over the page's letters */
    s->rect(s->user, 0, 0, 640, 480, 0x66000000u);
    s->rect(s->user, x, y, w, h, MW_POP_BG);
    s->rect(s->user, x, y, 2, h, mw_theme->rules ? MW_ACCENT : mw_theme->tick);
    s->text(s->user, MW_FONT_ITEM, x + 12, y + 24, name, MW_WHITE, MD_ROW_SCALE);
    mw_text_fit(s, MW_FONT_SMALL, x + 12, y + 44, line, MW_BODY, w - 24, 100, 70, 0);
    int cx = x + (w - cw[0] - gap - cw[1]) / 2;
    for (int i = 0; i < 2; i++) {
        const int on = i == (yes != 0);
        if (on) s->rect(s->user, cx, chips_y, cw[i], box, MW_ACCENT);
        else { s->rect(s->user, cx, chips_y, cw[i], 1, MW_ACCENT); s->rect(s->user, cx, chips_y + box - 1, cw[i], 1, MW_ACCENT); s->rect(s->user, cx, chips_y, 1, box, MW_ACCENT); s->rect(s->user, cx + cw[i] - 1, chips_y, 1, box, MW_ACCENT); }
        s->text(s->user, MW_FONT_SMALL, cx + pad, mw_text_centre_y(MW_FONT_SMALL, 100, chips_y, box), chip[i], on ? 0xff061020u : MW_ACCENT, 100);
        cx += cw[i] + gap;
    }
    int hx = x + (w - hw[0] - 30 - hw[1]) / 2;
    hx += mw_chip(s, MW_BTN_A, hx, hint_y) + 6; s->text(s->user, MW_FONT_SMALL, hx, hint_y, "CHOOSE", MW_MUTE, 100); hx += hw[0] - mw_chip_width(s, MW_BTN_A) - 6 + 30;
    hx += mw_chip(s, MW_BTN_B, hx, hint_y) + 6; s->text(s->user, MW_FONT_SMALL, hx, hint_y, "BACK", MW_MUTE, 100);
    mw_layer(s, 0);
}

static void page_pause(page_t *p, const menu_t *m) {
    static const char *const labels[PAUSE_ROWS] = { "RESUME GAME", "RESTART CHECKPOINT", "RESTART LEVEL", "SETTINGS", "SAVE", "SAVE AND QUIT" };   /* menu.h PAUSE_ROW_* (#123 order; #135 no MAIN MENU row) */
    static const char *const notes[PAUSE_ROWS] = { "Back to the level.", "Reload the last checkpoint.", "Start the level again.", "Controls, video, audio and console.",
                                         "Saves your last checkpoint.", "Saves your last checkpoint, then leaves for the title." };   /* MENU_WORDING.md G2 */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (m->mp_pause) {   /* a match's pause: the game runs on behind it (menu.h MP_PAUSE_*) */
        static const char *const mp_labels[MP_PAUSE_ROWS] = { "CARNAGE REPORT", "RESUME GAME", "SETTINGS", "QUIT MATCH" };
        static const char *const mp_notes[MP_PAUSE_ROWS] = { "Every player's score, kills, assists and deaths so far.", "Back to the match.", "Controls, video, audio and console.", "Leave the match." };
        const int row = m->pause_row < MP_PAUSE_ROWS ? m->pause_row : 0;
        begin(p, "MATCH", 0, 0);
        for (int i = 0; i < MP_PAUSE_ROWS; i++) list_row(p, i, mp_labels[i], NULL, i == row);
        card_t c = { 0 };
        c.name = mp_labels[row];
        c.note = mp_notes[row];
        card_draw(p, &c);
        footer(p, hints_pause, 2, NULL, 0);
        return;
    }
#endif
    begin(p, "PAUSED", 0, 0);
    p->numbered = 0;   /* DOSSIER: the pause page keeps plain rows (Senior's s_07) */
    for (int i = 0; i < PAUSE_ROWS; i++) list_row(p, i, labels[i], NULL, i == m->pause_row);
    card_t c = { 0 };   /* pass 2 G2: no repeated title, the panel is the note and the OBJECTIVE */
    c.note = notes[m->pause_row];
    if (m->objective[0]) { c.extra_title = "OBJECTIVE"; c.extra = m->objective; c.extra_lines = 1; }
    if (m->pause_save_result[0]) { c.status = m->pause_save_result; c.status_colour = m->pause_save_failed ? MW_WARN : 0; }   /* #79: the SAVE row's result line */
    card_draw(p, &c);
    if (m->pause_save == 2) saving_corner_draw(p);   /* #79: the frame before the write */
    footer(p, hints_pause, 2, NULL, 0);
    if (m->pause_confirm > 1 && m->pause_confirm <= PAUSE_ROWS) {   /* #215: over the whole page (Gouache's strings) */
        const int row = m->pause_confirm - 1;
        confirm_card(p, labels[row], row == PAUSE_ROW_RESTART_LEVEL ? "The whole level starts over."
                     : row == PAUSE_ROW_SAVE_QUIT && m->pause_no_checkpoint ? "No checkpoint yet, so nothing is saved." : "Play since the last checkpoint is lost.", m->pause_confirm_yes);
    }
}

static const char *const theme_names[2] = { "FEET FIRST", "DOSSIER" };

static void page_settings(page_t *p, const menu_t *m) {
    static const char *const labels[SROW_IDS] = { "LANGUAGE", "SUBTITLES", "CONTROLS", "VIDEO", "AUDIO", "CONSOLE", "THEME", "MASTER CHIEF", "RESTORE ALL DEFAULTS", "DEBUG" };
    static const char *const notes[SROW_IDS] = {
        "Menu and subtitle text. Changes at once.", "Spoken lines shown as text.",
        "Scheme, look speed, rumble and buttons.", "Picture, distance, detail and effects.", "Music and menu sounds.", "What each VMU shows.",
        "How the menus look.",
        "Which Master Chief you play. Next level.",
        "Controls, video, audio and console back to default.",
        "Test panels, comparisons and tools."
    };
    static const char *const chiefs[2] = { "HALO 1", "HALO 2" };
    const int alt = (m->unlocks & (int)MENU_FLAG_ALT_CHIEF) != 0;
    const int rows = menu_settings_rows(m);
    begin(p, "SETTINGS", 0, 0);
    const char *langs[LANG_COUNT];   /* LANGUAGE: the offered ones, each named in itself */
    int lang_count = 0, lang_at = 0;
    for (int l = 0; l < LANG_COUNT; l++) if (lang_offered >> l & 1u) { if (l == m->language) lang_at = lang_count; langs[lang_count++] = lang_name(l); }
    const int subs = menu_subtitles_on(m);
    for (int i = 0; i < rows; i++) { const int id = menu_settings_row_id(m, i); list_row_ex(p, i, labels[id], id == SROW_CHIEF ? chiefs[alt] : id == SROW_THEME ? theme_names[m->theme != 0] : id == SROW_LANGUAGE ? lang_name(m->language) : id == SROW_SUBTITLES ? on_off[subs] : NULL, i == m->settings_row, LIST_ADJUST); }
    const int r = menu_settings_row_id(m, m->settings_row);
    card_t c = { 0 };
    c.name = labels[r];
    c.note = notes[r];
    if (r == SROW_THEME) { c.value = theme_names[m->theme != 0]; c.adjustable = 1; c.options = theme_names; c.option_count = 2; c.option_current = m->theme != 0; }
    if (r == SROW_CHIEF) { c.value = chiefs[alt]; c.adjustable = 1; c.options = chiefs; c.option_count = 2; c.option_current = alt; }
    if (r == SROW_LANGUAGE) { c.value = lang_name(m->language); c.adjustable = 1; c.options = langs; c.option_count = lang_count; c.option_current = lang_at; }
    if (r == SROW_SUBTITLES) { c.value = on_off[subs]; c.adjustable = 1; c.options = on_off; c.option_count = 2; c.option_current = subs; }
    if (!p->info->saved_ok) { c.status = "No VMU: settings not saved."; c.status_colour = MW_WARN; }   /* G3: a save that worked is silence */
    card_draw(p, &c);
    footer(p, hints_adjust, 2, NULL, 0);
}

static void page_audio(page_t *p, const menu_t *m) {
    static const char *const labels[AUDIO_ROWS] = { "MUSIC VOLUME", "MENU SOUNDS", "RESTORE DEFAULTS" };
    static const char *const notes[AUDIO_ROWS] = { "How loud the music is.", "The cursor and button sounds.", "Music volume and menu sounds." };
    char volume[16];
    if (m->music_enabled && m->music_volume) lang_snprintf(volume, sizeof(volume), "%d%%", m->music_volume * 10);
    else lang_snprintf(volume, sizeof(volume), "OFF");
    const char *values[AUDIO_ROWS] = { volume, on_off[!!m->effects_enabled], NULL };
    begin(p, "AUDIO", 0, 0);
    const unsigned volume_ends = menu_row_ends(m, PAGE_AUDIO, AROW_VOLUME);
    for (int i = 0; i < AUDIO_ROWS; i++)
        list_row_ex(p, i, labels[i], values[i], i == m->audio_row, LIST_ADJUST | (i == AROW_VOLUME ? (volume_ends & MENU_END_FIRST ? LIST_END_FIRST : 0) | (volume_ends & MENU_END_LAST ? LIST_END_LAST : 0) : 0));
    card_t c = { 0 };
    c.name = labels[m->audio_row];
    c.value = values[m->audio_row];
    c.adjustable = c.value != NULL;
    c.ends = menu_row_ends(m, PAGE_AUDIO, m->audio_row);
    c.note = notes[m->audio_row];
    if (m->audio_row == AROW_SOUNDS) { c.options = on_off; c.option_count = 2; c.option_current = !!m->effects_enabled; }
    if (!p->info->saved_ok) { c.status = "No VMU: settings not saved."; c.status_colour = MW_WARN; }   /* G3: a save that worked is silence */
    card_draw(p, &c);
    footer(p, hints_adjust, 2, NULL, 0);
}

static void page_console(page_t *p, const menu_t *m) {
    static const char *const labels[CONSOLE_ROWS] = { "VMU SCREENS", "RESTORE DEFAULTS" };
    static const char *const notes[CONSOLE_ROWS] = { "What each VMU shows in a level.", "The VMU screens." };
    begin(p, "CONSOLE", 0, 0);
    for (int i = 0; i < CONSOLE_ROWS; i++) list_row(p, i, labels[i], NULL, i == m->console_row);
    card_t c = { 0 };
    c.name = labels[m->console_row];
    c.note = notes[m->console_row];
    if (!p->info->saved_ok) { c.status = "No VMU: settings not saved."; c.status_colour = MW_WARN; }   /* G3: a save that worked is silence */
    card_draw(p, &c);
    footer(p, hints_adjust, 2, NULL, 0);
}

static void page_vmu(page_t *p, const menu_t *m) {
    begin(p, "VMU SCREENS", 0, 0);
    char label[VMU_SLOTS][8], value[VMU_SLOTS][24];
    for (int i = 0; i < VMU_SLOTS; i++) {
        lang_snprintf(label[i], sizeof(label[i]), "VMU %d", i + 1);
        lang_snprintf(value[i], sizeof(value[i]), "%s", vmu_screen_name(vmu_screen_effective(m->vmu_screen, i)));
        list_row(p, i, label[i], value[i], i == m->vmu_row);
    }
    list_row(p, VMU_SLOTS, "RESTORE DEFAULTS", NULL, m->vmu_row == VMU_SLOTS);
    card_t c = { 0 };   /* MENU_WORDING.md G3i */
    if (m->vmu_row < VMU_SLOTS) { c.name = label[m->vmu_row]; c.value = value[m->vmu_row]; c.adjustable = 1; c.note = vmu_screen_note(vmu_screen_effective(m->vmu_screen, m->vmu_row)); }
    else { c.name = "RESTORE DEFAULTS"; c.note = "VMU 1 LOADOUT, VMU 2 CORTANA."; }
    c.status = "VMU 1 is the first found, port A first.";   /* Gouache 11-03: answers which one is VMU 1, every row */
    card_draw(p, &c);
    footer(p, hints_adjust, 2, NULL, 0);
}

static void page_controls(page_t *p, const menu_t *m) {
    static const char *const labels[CONTROLS_ROWS] = { "CONTROL SCHEME", "SECOND STICK", "LOOK SPEED", "INVERT LOOK Y", "RUMBLE STRENGTH", "HEARTBEAT", "REMAP CONTROLS", "BUTTON GUIDE", "RESTORE DEFAULTS", "FISHING ROD (EXP)" };
    static const char *const notes[CONTROLS_ROWS] = {
        "Stick and face buttons, dual stick, or mouse.", "AUTO checks the pad; ON or OFF is your choice.", "Turn speed and mouse speed.", "Push up to look down.",
        "How hard the pad shakes.", "The pad beats while your shield is down.",   /* F-RUMBLE-HEARTBEAT */
        "Change what each button does.", "What each button does now.", "All schemes, bindings and rumble.",
        "Experimental: tilt, swing and reel the rod to play."   /* Gouache 2026-11-14 (rod_wording.md); which move does what: docs/CONTROLS.md */
    };
    char speed[8];
    lang_snprintf(speed, sizeof(speed), "%d", m->controls.look_sens);
    char rumble[16];
    if (menu_rumble_percent(m->rumble_strength)) lang_snprintf(rumble, sizeof(rumble), "%d%%", menu_rumble_percent(m->rumble_strength));
    else lang_snprintf(rumble, sizeof(rumble), "OFF");
    static const char *const stick2_values[STICK2_MODES] = { "AUTO", "ON", "OFF" };   /* #442 */
    const char *values[CONTROLS_ROWS] = { controls_scheme_name(m->controls.scheme), stick2_values[(unsigned)m->controls.second_stick < STICK2_MODES ? m->controls.second_stick : 0], speed, on_off[!!m->controls.invert_y], rumble, on_off[!!m->heartbeat], NULL, NULL, NULL, on_off[!!m->controls.rod_on] };
    begin(p, "CONTROLS", 0, 0);
    list_item_t items[CONTROLS_ROWS];
    for (int i = 0; i < CONTROLS_ROWS; i++) items[i] = (list_item_t){ labels[i], values[i], 0, 0 };
    if (m->controls.scheme == SCHEME_CLASSIC_MOUSE) items[CROW_REMAP].dim = LIST_DIM;   /* a fixed layout (Gouache 2026-11-14): the row is faint, the cursor can still rest on it */
    char scheme_short[24];   /* G3f: the row's short form, the scheme's name without its bracket */
    lang_snprintf(scheme_short, sizeof(scheme_short), "%s", values[0]);   /* #335: the name in the language first, then cut at its bracket (PT and RU keep " (") */
    char *bracket = strstr(scheme_short, " (");
    if (bracket) *bracket = 0;
    items[0].value = scheme_short;
    list_rows(p, items, CONTROLS_ROWS, m->controls_row);
    card_t c = { 0 };
    c.name = labels[m->controls_row];
    c.value = values[m->controls_row];
    c.adjustable = c.value != NULL;
    c.ends = menu_row_ends(m, PAGE_CONTROLS, m->controls_row);
    c.note = m->controls_row == 0 && m->controls.scheme == SCHEME_DUAL_STICK ? "Needs a second stick; without one the D-pad looks." :
             m->controls_row == CROW_REMAP && m->controls.scheme == SCHEME_CLASSIC_MOUSE ? "This scheme cannot be remapped." : notes[m->controls_row];   /* real-hardware report 2026-10-23: the look was dead on a one-stick pad */
    if (m->controls_row == CROW_SECOND_STICK) { c.options = stick2_values; c.option_count = STICK2_MODES; c.option_current = (unsigned)m->controls.second_stick < STICK2_MODES ? m->controls.second_stick : 0; }
    if (m->controls_row == CROW_INVERT) { c.options = on_off; c.option_count = 2; c.option_current = !!m->controls.invert_y; }
    if (m->controls_row == CROW_HEARTBEAT) { c.options = on_off; c.option_count = 2; c.option_current = !!m->heartbeat; }
    char rod_raw[64];   /* FISHING ROD (EXP): X held on the row, the rod's raw axes and capability word live (her rod calibrates the numbers; no serial needed) */
    if (m->controls_row == CROW_ROD) {
        c.options = on_off; c.option_count = 2; c.option_current = !!m->controls.rod_on;
        if (menu_rod_seen && menu_rod_readout) {
            lang_snprintf(rod_raw, sizeof(rod_raw), "X %d  Y %d  Z %d  REEL %d  %08X", menu_rod_raw[0], menu_rod_raw[1], menu_rod_raw[2], menu_rod_raw[3], menu_rod_word);
            c.note = rod_raw;
        }
    }
    card_draw(p, &c);
    footer(p, hints_adjust, 2, NULL, 0);
}

/* The saved game's level (or the NEXT one, after a win) and difficulty: the RESUME row's label names the level
 * itself (2026-10-29 correction: "RESUME <level>", not a separate CONTINUE row with the name as a value) and
 * the difficulty rides the value line when it still fits beside the label. */
static void campaign_save_resume(const menu_t *m, char *label, size_t label_n, const char **value) {
    const map_info_t *saved = map_info((unsigned)m->save_map);
    if (m->save_won && (unsigned)m->save_map + 1u < MAP_COUNT) saved = map_info((unsigned)m->save_map + 1u);
    lang_snprintf(label, label_n, "RESUME %s", saved ? saved->title : "?");
    *value = difficulty_names[m->save_difficulty & 3];
}

/* 2026-10-29 ruling, after watching new players get confused by the flat idle list: RESUME <level> or LEVEL SELECT
 * first, only shown when a save exists (menu.c MAIN_CAMPAIGN routing skips straight to PAGE_CAMPAIGN with no save: one
 * less click, nothing to continue). Plain labels, a one-line note under each row. */
CAMPAIGN_PAGE static void page_campaign_start(page_t *p, const menu_t *m) {
    char resume[64];
    const char *value;
    campaign_save_resume(m, resume, sizeof(resume), &value);
    begin(p, "CAMPAIGN", 0, 0);
    md_list_w = MD_LEVEL_LIST_W; md_card_x = MD_LEVEL_CARD_X;   /* RESUME <level>: LEVEL SELECT's wide list, the name whole (pass 2) */
    list_item_t items[2] = { { resume, value, 0, 0 }, { "LEVEL SELECT", NULL, 0, 0 } };
    list_rows(p, items, 2, m->campaign_row);
    card_t c = { 0 };
    if (m->campaign_row == 0) { c.name = resume; c.value = value; c.note = "Resume your saved game where you left off."; }
    else { c.name = "LEVEL SELECT"; c.note = "Pick a level and difficulty."; }
    if (p->info->save_message && strstr(p->info->save_message, "not saved")) { c.status = p->info->save_message; c.status_colour = MW_WARN; }   /* G3: only a save that failed */
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* F-MENU-BANNERS: the level banner of LEVEL SELECT (her mock, 2026-11-03): 270 x 152 at (334, 76), the card's text below it (card_top 208). The frame sink
 * records the request (menu_sink_frame.c) and scene.c draws the picture over the frame; the game in progress (the pause) and every sink without images keep the
 * text and the card where they were. Returns 1 when the picture is drawn on this page. */
#define BANNER_X 336   /* UI-11: the level picture on the art side, right of the panel */
#define BANNER_Y 112
#define BANNER_W 288   /* the card's width: LEVEL SELECT 236 x 133 (DOSSIER) / 241 x 136 (FEET FIRST); 270 x 152 at FEET FIRST's full card */
#define BANNER_H ((BANNER_W * 152 + 135) / 270)
#define BANNER_CARD_TOP 208
static int page_banner(const page_t *p, int level) {
    const mw_sink_t *s = p->s;
    if (!s->image || !s->image(s->user, MW_IMAGE_SP, level, BANNER_X, BANNER_Y, BANNER_W, BANNER_H)) return 0;
    if (mw_theme->rules) {   /* DOSSIER: a 1 px rule round the picture, outside it (FEET FIRST has none) */
        const int x = BANNER_X, y = BANNER_Y, w = BANNER_W, h = BANNER_H;
        s->rect(s->user, x - 1, y - 1, w + 2, 1, MW_MUTE);
        s->rect(s->user, x - 1, y + h, w + 2, 1, MW_MUTE);
        s->rect(s->user, x - 1, y, 1, h, MW_MUTE);
        s->rect(s->user, x + w, y, 1, h, MW_MUTE);
    }
    return 1;
}

/* LEVEL SELECT (2026-11-03 order: the START POINT row is gone for players, it did not work right; menu.c keeps start_section at 0). Idle rows: START, LEVEL, DIFFICULTY;
 * a game in progress (the pause): RESUME, RESTART CHECKPOINT, NEW CAMPAIGN, LEVEL, DIFFICULTY, ABANDON TO TITLE. A dev image (F-DEBUG-START-POINTS) has START POINT under
 * DIFFICULTY: a10's section names, a compiled or Alpha map's BSP names (engineering text, dev rows only). */
CAMPAIGN_PAGE static void page_campaign(page_t *p, const menu_t *m) {
    const map_info_t *level = map_info((unsigned)m->level);
    if (!level) level = map_info(MAP_A10);
    char disc[40], note[96], section[40];
    lang_snprintf(disc, sizeof(disc), "Disc %d.", level->disc);
    const int active = m->campaign_active, dev = menu_dev_image != 0;
    const int rows = (active ? 6 : 3) + dev;
    const int level_row = active ? 3 : 1, diff_row = active ? 4 : 2, section_row = dev ? diff_row + 1 : -1;
    if (dev) {
        if (m->level == MAP_A10) lang_snprintf(section, sizeof(section), "%s", p->info->section_name ? p->info->section_name((unsigned)m->start_section) : "");
        else {
            const unsigned bsp = map_start_bsp((unsigned)m->level, (unsigned)m->start_section);
            lang_snprintf(section, sizeof(section), "%s", level->bsps[bsp < level->bsp_count ? bsp : 0]);
            for (char *ch = section; *ch; ch++) if (*ch >= 'a' && *ch <= 'z') *ch = (char)(*ch - 32);   /* upper case like the menu font */
        }
    }
    static const char *const active_labels[6] = { "RESUME", "RESTART CHECKPOINT", "NEW CAMPAIGN", "LEVEL", "DIFFICULTY", "ABANDON TO TITLE" };
    static const char *const active_notes[6] = { "Back to the level.", "Reload the last checkpoint.", "Start again with the options below.", "", "", "Leave the campaign for the title." };
    /* 2026-10-29 ruling: CONTINUE moved to PAGE_CAMPAIGN_START; this page's idle rows are always LEVEL SELECT's own list now
     * (START, LEVEL, DIFFICULTY), reached either with no save at all or via LEVEL SELECT (never with CONTINUE to show). */
    begin(p, p->info->level_paused ? "PAUSED" : "LEVEL SELECT", 0, 0);
    /* the level's name IS the LEVEL row, one line at row size (Gouache: DOSSIER v2 fix B; FEET FIRST pass 2); the list to x 339 holds the longest
     * (ASSAULT ON THE CONTROL ROOM, 264 px at 84 %), the card from 363 */
    md_list_w = MD_LEVEL_LIST_W; md_card_x = MD_LEVEL_CARD_X;
    if (!active && !p->info->level_paused && page_banner(p, m->level)) p->card_top = BANNER_CARD_TOP;   /* after the scrim begin() draws: the rule stays on top */
    list_item_t items[LIST_ROWS_MAX];
    char level_number[16];
    lang_snprintf(level_number, sizeof(level_number), "%02d", m->level + 1);   /* the campaign order, 01-10 */
    for (int i = 0; i < rows; i++) {
        const int at = dev && i > section_row ? i - 1 : i;   /* ABANDON TO TITLE under START POINT */
        const char *label = i == section_row ? /* LANG DEV BEGIN */ "START POINT" /* LANG DEV END */ : i == level_row ? level->title : active ? active_labels[at] : i == 0 ? "START" : "DIFFICULTY";
        const char *value = i == diff_row ? difficulty_names[m->difficulty & 3] : i == level_row ? level_number : i == section_row ? section : NULL;
        const unsigned ends = i == diff_row ? menu_row_ends(m, PAGE_CAMPAIGN, i) : 0;   /* #159: DIFFICULTY clamps; LEVEL and START POINT wrap and keep both */
        items[i] = (list_item_t){ label, value, 0, i == diff_row || i == level_row || i == section_row ? LIST_ADJUST | (ends & MENU_END_FIRST ? LIST_END_FIRST : 0) | (ends & MENU_END_LAST ? LIST_END_LAST : 0) : 0 };   /* UI-11: these rows step with LEFT / RIGHT */
    }
    const int r = m->campaign_row < 0 || m->campaign_row >= rows ? 0 : m->campaign_row;   /* a stale row (the list shrank) reads as the first row */
    list_rows(p, items, rows, r);
    card_t c = { 0 };
    _Static_assert(MAP_COUNT == 10, "LEVEL chips 01-10: one per campaign level");
    static const char *const level_numbers[MAP_COUNT] = { "01", "02", "03", "04", "05", "06", "07", "08", "09", "10" };   /* the campaign's order (map.c maps[], Scholar 2026-11-03); the map codes stay in the serial log (Lead, 2026-11-03) */
    if (r == level_row) {
        c.name = level->title; c.adjustable = 1;   /* the level's name at one size, the chips under it */
        c.options = level_numbers; c.option_count = MAP_COUNT; c.option_current = m->level;
        c.note = level->alpha ? "Preview only: this level is unfinished." : "Choose any level.";
        if (m->single_image) lang_snprintf(note, sizeof(note), "%s", c.note);   /* every map on this image: no disc to name (disc_single_image) */
        else lang_snprintf(note, sizeof(note), "%s %s", disc, c.note);
        c.note = note;
    } else if (r == diff_row) {
        c.name = "DIFFICULTY"; c.value = difficulty_names[m->difficulty & 3]; c.adjustable = 1; c.ends = menu_row_ends(m, PAGE_CAMPAIGN, r);   /* clamped EASY .. LEGENDARY */
        c.options = difficulty_names; c.option_count = 4; c.option_current = m->difficulty & 3;
        static const char *const difficulty_notes[4] = {   /* main_menu/difficulty_select/difficulty_descriptions (OpenCE port/assets/menus/ce/strings.xml) */
            "Your foes cower and fall before your unstoppable onslaught, yet final victory will leave you wanting more.",
            "Hordes of aliens vie to destroy you, but nerves of steel and a quick trigger finger give you a solid chance to prevail.",
            "Your enemies are as numerous as they are ferocious; their attacks are devastating. Survival is not guaranteed.",
            "You face opponents who have never known defeat, who laugh in alien tongues at your efforts to survive. This is suicide." };
        c.note = difficulty_notes[m->difficulty & 3];
    } else if (r == section_row) {
        /* LANG DEV BEGIN: START POINT, dev images only (F-DEBUG-START-POINTS) */
        c.name = "START POINT"; c.value = section; c.adjustable = 1;
        c.note = m->level == MAP_A10 ? "Begin later in the mission." : "Start in another area; the story begins again.";
        /* LANG DEV END */
    } else if (active) {
        const int at = dev && r > section_row ? r - 1 : r;
        c.name = active_labels[at]; c.note = active_notes[at];
    } else {
        c.name = level->title; c.note = level->alpha ? "Preview only: this level is unfinished." : "Begin the level with the options below.";
    }
    if (p->info->save_message && strstr(p->info->save_message, "not saved")) { c.status = p->info->save_message; c.status_colour = MW_WARN; }   /* G3: only a save that failed */
    else if (m->save_present && m->level == m->save_map && (m->difficulty & 3) != (m->save_difficulty & 3) && (r == diff_row || r == 0 || !active)) {   /* ui_widget_game_data_input_functions.c :3011 warn_if_difficulty_will_nuke_saved_game; main_menu/difficulty_select/warning_message */
        c.status = "WARNING! This difficulty loses your saved progress on this level."; c.status_colour = MW_WARN;
    }
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

static void page_defaults_confirm(page_t *p, const menu_t *m) {
    const int restore = m->defaults_choice != 0;
    begin(p, "RESTORE ALL DEFAULTS", 0, 1);
    list_row(p, 0, "KEEP MY SETTINGS", NULL, !restore);
    list_row(p, 1, "RESTORE ALL DEFAULTS", NULL, restore);
    card_t c = { 0 };
    c.name = restore ? "RESTORE ALL DEFAULTS" : "KEEP MY SETTINGS";
    c.note = !restore ? "Nothing changes." : m->campaign_active && m->run_active ? "Every setting but video back to its default."
                                                                 : "Every setting back to its default.";
    c.extra = restore ? "Your saved game stays." : NULL;
    card_draw(p, &c);
    footer(p, hints_choose, 3, NULL, 0);
}

/* 768x480 WIDE live test (menu.h menu_wide_test_step): drawn by main.c in the 768x480 mode, centred in its frame. */
static void page_wide_test(page_t *p, const menu_t *m) {
    begin(p, "768x480 TEST", 0, 0);
    list_row(p, 0, "ACCEPT CHANGES", NULL, m->wide_choice == 0);
    list_row(p, 1, "CANCEL", NULL, m->wide_choice == 1);
    char note[160];
    const uint64_t left_ms = p->info->now < m->wide_deadline ? m->wide_deadline - p->info->now : 0;
    lang_snprintf(note, sizeof(note), "If you can read this, press UP then %s. Otherwise do nothing: it goes back to 640x480 in %u s.", mw_keyboard_keys() ? "ENTER" : "A", (unsigned)((left_ms + 999) / 1000));
    card_t c = { 0 };
    c.name = "TESTING 768x480";
    c.note = note;
    c.extra_title = "EXPERIMENTAL";
    c.extra = "May blank the screen. 2X anti-aliasing is forced off.";
    card_draw(p, &c);
    footer(p, hints_choose, 3, NULL, 0);
}

/* The first start: which controls do you have (menu.c PAGE_SCHEME_ASK), then, for DUAL STICK, the adapter warning (PAGE_SCHEME_WARN). Platform UI, not OpenCE. */
static void page_scheme_ask(page_t *p, const menu_t *m) {
    static const char *const notes[CONTROLS_SCHEMES] = {
        "The stick moves, the face buttons look, the D-pad acts. One stick is enough.",
        "The face buttons move, the stick looks, the D-pad acts. One stick is enough. The default.",
        "Left stick moves, right stick looks. Needs a PantherDC or a USB4Maple adapter.",
        "A keyboard and a mouse.",
        "Move with the pad, look and fire with the mouse."
    };
    begin(p, "CONTROLS", 0, 0);
    const char *names[CONTROLS_SCHEMES];
    list_item_t items[CONTROLS_SCHEMES];
    for (int i = 0; i < CONTROLS_SCHEMES; i++) { names[i] = controls_scheme_name(i); items[i] = (list_item_t){ names[i], NULL, 0, 0 }; }
    list_rows(p, items, CONTROLS_SCHEMES, m->scheme_row);
    card_t c = { 0 };
    const int row = m->scheme_row < 0 ? 0 : m->scheme_row >= CONTROLS_SCHEMES ? CONTROLS_SCHEMES - 1 : m->scheme_row;
    c.name = names[row];
    c.note = notes[row];
    c.extra_title = "WHICH CONTROLS DO YOU HAVE?";
    c.extra = "CONTROLS in the menu changes it later.";
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* The first start's second question (menu.c PAGE_THEME_ASK): the whole page draws in the highlighted row. Platform UI, not OpenCE. */
static void page_theme_ask(page_t *p, const menu_t *m) {
    static const char *const notes[2] = { "Dark glass, one ice-blue line.", "Steel and white, thin lines." };
    const int row = m->theme_row != 0;
    begin(p, "THEME", 0, 0);
    for (int i = 0; i < 2; i++) list_row(p, i, theme_names[i], NULL, i == row);
    card_t c = { 0 };
    c.name = theme_names[row];
    c.note = notes[row];
    c.extra_title = "WHICH THEME DO YOU WANT?";
    c.extra = "SETTINGS changes it later.";
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* The first start's third question (menu.c PAGE_EXPERIENCE; Cortana's layout, her texts 2026-11-02): rows = VIDEO_PRESET_*, drawn in the chosen theme. Platform UI, not OpenCE. */
static void page_experience(page_t *p, const menu_t *m) {
    static const char *const names[VIDEO_PRESETS] = { "PERFORMANCE", "BALANCED", "FIDELITY" };
    static const char *const notes[VIDEO_PRESETS] = {
        "Fewer effects, shorter view. Uses the least CPU.",
        "The middle road. Detail steps down if frames drop, so the frame rate holds.",
        "Every light effect on. Frame rate can drop." };   /* MENU_WORDING.md G1; 2026-11-20: FIDELITY back (the note is new, neutral: no ranking word) */
    int row = m->experience_row;   /* the arrays are VIDEO_PRESETS long */
    if (row < 0)
        row = 0;
    if (row >= VIDEO_PRESETS)
        row = VIDEO_PRESETS - 1;
    begin(p, "EXPERIENCE", 0, 0);
    for (int i = 0; i < VIDEO_PRESETS; i++) list_row(p, i, names[i], NULL, i == row);
    card_t c = { 0 };
    c.note = notes[row];
    c.extra = "SETTINGS changes it later.";   /* UI-11: the panel */
    card_draw(p, &c);
    memory_draw(p, PANEL_TEXT_X, PANEL_VALUE_R);
    footer(p, hints_select, 2, NULL, 0);
}

/* #212 the first start's last question (menu.c PAGE_FILTER_ASK; Gouache's strings, the EXPERIENCE page's bones): rows = VIDEO_CRT_*, the VIDEO row's notes, the next-load change dim under it. */
static void page_filter_ask(page_t *p, const menu_t *m) {
    static const char *const notes[VIDEO_CRT_COUNT] = { "A clean picture.", "An old flat TV: fine lines, shimmering colour dots, a soft glow.",
        "Teleport back to the year 2001, slam sugary beverages and crunchy snacks.", "Wood paneling, a haze of smoke, a tube older than the couch." };   /* the VIDEO FILTER row's (filter_choice) */
    static const mw_hint_t hints[2] = { { MW_BTN_A, "CHOOSE" }, { MW_BTN_B, "NO FILTER" } };
    const int row = m->filter_row < VIDEO_CRT_COUNT ? m->filter_row : VIDEO_CRT_OFF;
    begin(p, "TV FILTER", 0, 0);
    for (int i = 0; i < VIDEO_CRT_COUNT; i++) list_row(p, i, crt_filter_names[i], NULL, i == row);
    card_t c = { 0 };
    c.note = notes[row];
    c.status = row == VIDEO_CRT_TV ? "Anti-aliasing turns off at the next load." : row == VIDEO_CRT_GRAMPA ? "Resolution goes to 320x240 at the next load. Anti-aliasing stays on." : NULL;
    c.extra = "Want a TV filter? You can change it later in VIDEO.";
    card_draw(p, &c);
    footer(p, hints, 2, NULL, 0);
}

static void page_scheme_warn(page_t *p, const menu_t *m) {
    begin(p, "DUAL STICK", 0, 0);
    list_row(p, 0, "KEEP DUAL STICK", NULL, m->scheme_warn_choice == 0);
    list_row(p, 1, "CHOOSE ANOTHER", NULL, m->scheme_warn_choice == 1);
    card_t c = { 0 };
    c.name = m->scheme_warn_choice ? "CHOOSE ANOTHER" : "KEEP DUAL STICK";
    c.note = m->scheme_warn_choice ? "Back to the list of controls." : "You have the adapter. DUAL STICK is kept.";
    c.extra_title = "NEEDS A PANTHERDC OR A USB4MAPLE ADAPTER";
    c.extra = "DUAL STICK: the second stick looks. Needs a PantherDC or USB4Maple adapter.";
    card_draw(p, &c);
    footer(p, hints_choose, 3, NULL, 0);
}

static void page_help(page_t *p, const menu_t *m) {
    const mw_sink_t *s = p->s;
    begin(p, "HELP", 0, 1);
    const int lines = menu_help_lines(m->help), top = 160;
    int line = 0;
    for (const char *t = m->help; *t && line < m->help_scroll + MENU_HELP_VISIBLE;) {
        char buffer[MENU_HELP_COLUMNS + 1];
        t = menu_help_line(t, buffer);
        if (line >= m->help_scroll) s->text(s->user, MW_FONT_SMALL, LIST_X, top + (line - m->help_scroll) * 20, buffer, MW_BODY, 100);
        line++;
    }
    mw_scrollbar_t bar;
    mw_scrollbar_layout(&bar, CARD_R, top - 12, MENU_HELP_VISIBLE * 20 - 6, m->help_scroll, MENU_HELP_VISIBLE, lines);
    mw_scrollbar_draw(s, &bar);
    static const mw_hint_t scroll[3] = { { MW_BTN_UPDOWN, "SCROLL" }, { MW_BTN_A, "CONTINUE" }, { MW_BTN_B, "CONTINUE" } };
    static const mw_hint_t plain[2] = { { MW_BTN_A, "CONTINUE" }, { MW_BTN_B, "CONTINUE" } };
    footer(p, lines > MENU_HELP_VISIBLE ? scroll : plain, lines > MENU_HELP_VISIBLE ? 3 : 2, NULL, 0);
}

/* #335: what ffc_wheel_hint_text says ("HOLD B", "HOLD D-PAD UP", "HOLD START"), in the MENU's table: that function's LB texts are the FIREFIGHT table's, which a menu page has not loaded. Same inputs, same words. */
static void wheel_hint_menu(const controls_map_t *map, char *out, size_t size) {
    if (ffc_wheel_b(map)) { lang_snprintf(out, size, "HOLD B"); return; }
    const int pad = ffc_wheel_pad(map);
    lang_snprintf(out, size, pad == PAD_DUP ? "HOLD D-PAD UP" : pad == PAD_DDOWN ? "HOLD D-PAD DOWN" : pad == PAD_DLEFT ? "HOLD D-PAD LEFT" : pad == PAD_DRIGHT ? "HOLD D-PAD RIGHT" : "HOLD START");
}

static void page_guide(page_t *p, const menu_t *m) {
    const mw_sink_t *s = p->s;
    char title[64];
    lang_snprintf(title, sizeof(title), "BUTTON GUIDE");
    begin(p, title, 0, 1);
    s->text(s->user, MW_FONT_SMALL, LIST_X, 144, controls_scheme_name(m->controls.scheme), MW_MUTE, 100);
    const controls_map_t *map = &m->controls.maps[m->controls.scheme];
    const int col_w = 180;   /* three columns of six: the name, and its binding under it (bindings run to 170 px) */
    for (int a = 0; a < ACT_COUNT; a++) {
        char binding[64];
        int col = a / 6, base = 178 + (a % 6) * 38, x = LIST_X + col * (col_w + 12);
        controls_binding_text(map, a, binding, sizeof(binding));
        mw_text_fit(s, MW_FONT_ITEM, x, base, controls_action_name(a), MW_ITEM, col_w, MD_ROW_SCALE, 72, 0);
        mw_text_fit(s, MW_FONT_SMALL, x, base + 16, binding, MW_VALUE, col_w, 100, 80, 0);
    }
    mw_text_fit(s, MW_FONT_SMALL, LIST_X, 178 + 6 * 38, m->controls.scheme == SCHEME_KEY_MOUSE ? "ESC: pause  mouse: aim" : "START: pause", MW_MUTE, col_w, 100, 80, 0);   /* #276 (Gouache): one line under the grid, pause under column 1, chat under column 2 (FLASHLIGHT took the sixth row) */
    {   /* FIREFIGHT's bot chat (src/firefight_chat.h, a Halo: DCE extra): the wheel's input in this scheme, as the game finds it (the first free D-pad direction, else START held) */
        char hint[24], wheel[48];
        wheel_hint_menu(map, hint, sizeof(hint));
        if (m->controls.scheme == SCHEME_KEY_MOUSE) lang_snprintf(wheel, sizeof(wheel), "chat: T or ENTER");
        else lang_snprintf(wheel, sizeof(wheel), "chat wheel: %s", hint);
        mw_text_fit(s, MW_FONT_SMALL, LIST_X + (col_w + 12), 178 + 6 * 38, wheel, MW_MUTE, col_w, 100, 80, 0);
    }
    static const mw_hint_t back[1] = { { MW_BTN_B, "BACK" } };
    footer(p, back, 1, NULL, 0);
}

/* PRESS START breathes: 0 .. 80 in steps of 10 (a step a redraw: the page is drawn when something changed, main.c menu_cache.c) */
static unsigned title_pulse(uint64_t now) {
    const unsigned pulse = (unsigned)((now / 8) % 160), q = pulse > 80 ? 160 - pulse : pulse;
    return q / 10 * 10;
}

int menu_draw_logo_shown(void) { return md_logo; }

unsigned menu_draw_time_key(const menu_t *m, uint64_t now) {
    if (m->page == PAGE_TITLE) return title_pulse(now) / 10;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (menu_mp_page(m->page) && net_blinks(&m->mp_net)) return 1u + (unsigned)((now / NET_BLINK_MS) & 1u);   /* the dot blinks: 2 redraws a second */
    if (m->page == PAGE_MP_BROWSER && menu_directory_view) {   /* #467: the fetch's dots (MULTIPLAYER builds only: the list and its view are not in the campaign's) */
        const directory_browser_view_t *bv = menu_directory_view();
        if (bv && bv->state == DB_LOADING) return 4u + (unsigned)((now / BROWSER_BUSY_MS) % BROWSER_BUSY_STEPS);
    }
#endif
    if (m->page == PAGE_WIDE_TEST) return now < m->wide_deadline ? (unsigned)((m->wide_deadline - now + 999) / 1000) : 0;   /* the seconds the page shows */
    return 0;
}

static void page_title(page_t *p) {
    const mw_sink_t *s = p->s;
    p->pulse = glow(p->info->now);
    const unsigned q = title_pulse(p->info->now);
    unsigned r = 150 + q, g = 170 + q, b = 175 + q;
    logo_words(s, MW_FONT_HEADER, MW_TITLE_LOGO_X + MW_TITLE_LOGO_W / 2, MW_TITLE_WORD_BASE, MW_TITLE_WORD_TRACK);   /* F-TITLE-LOCKUP: centred under the logo (scene.c) */
    const char *press = mw_keyboard_keys() ? "PRESS ENTER" : "PRESS START";   /* centred under the lockup (chosen of Gouache's mock) */
    s->text(s->user, MW_FONT_ITEM, (640 - s->width(s->user, MW_FONT_ITEM, press, 100)) / 2, MW_TITLE_PRESS_BASE, press, 0xff000000u | (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b), 100);
    footer(p, NULL, 0, NULL, 1);   /* the version only: the lockup carries the name */
}

/* ---- VIDEO: five tabs; the value arrays above give each row's name, value and note; the chips list every choice of the rows that have few */
/* "< HIGH >" -> "HIGH" (a toggle's "ON" stays; an end's hidden chevron too) */
static const char *plain(const char *v, char *out, size_t cap) {
    size_t n = strlen(v);
    if (n >= 4 && (v[0] == '<' || v[0] == FONT_GHOST_LT) && v[1] == ' ') { v += 2; n -= 4; }
    if (n >= cap) n = cap - 1;
    dce_memcpy(out, v, n);
    out[n] = 0;
    return out;
}

#define VIDEO_CHIPS 10
typedef struct { char text[VIDEO_CHIPS][20]; const char *chip[VIDEO_CHIPS]; int count, current; } chips_t;

static void chips_from(chips_t *c, const char *const *names, int count, int current) {
    c->count = count > VIDEO_CHIPS ? VIDEO_CHIPS : count;
    for (int i = 0; i < c->count; i++) { plain(names[i], c->text[i], sizeof(c->text[i])); c->chip[i] = c->text[i]; }
    c->current = current;
}

static void chips_distance(chips_t *c, const float *values, int count, int current, const char *zero) {
    c->count = count > VIDEO_CHIPS ? VIDEO_CHIPS : count;
    for (int i = 0; i < c->count; i++) {
        if (values[i] <= 0.0f) lang_snprintf(c->text[i], sizeof(c->text[i]), "%s", zero);
        else lang_snprintf(c->text[i], sizeof(c->text[i]), "%d", metres(values[i]));
        c->chip[i] = c->text[i];
    }
    c->current = current;
}

/* The choices of one row as chips; count 0: the row has too many (DRAW DISTANCE, SHADOWS, REFLECTION DISTANCE) or none. */
static void video_chips(const video_t *v, video_row_id_t id, chips_t *c, int quality) {
    static const char *const off_on[2] = { "OFF", "ON" };
    static const char *const sizes[VIDEO_RES_COUNT] = { "320x240", "640x480", "768x480 EXP" };
    static const char *const particles[VIDEO_PARTICLE_COUNT] = { "32", "64", "96", "256" };
    const char *wall[VIDEO_WALL_COUNT];
    c->count = 0; c->current = -1;
    switch (id) {
        case VROW_QUALITY:
            chips_from(c, presets, VIDEO_PRESETS, quality < VIDEO_PRESETS ? quality : -1);
            break;
        case VROW_WIDESCREEN: {   /* 768x480 has no 4:3 chip */
            const int first = v->res_index == VIDEO_RES_WIDE ? VIDEO_SHAPE_1610 : VIDEO_SHAPE_43;
            chips_from(c, video_shape_names + first, VIDEO_SHAPE_COUNT - first, (v->widescreen < first ? first : v->widescreen) - first);
            break;
        }
        case VROW_RESOLUTION: chips_from(c, sizes, VIDEO_RES_COUNT, v->res_index); break;
        case VROW_FRAME_RATE: { static const char *const fps[VIDEO_FPS_COUNT] = { "30 CAP", "UNCAPPED" }; chips_from(c, fps, VIDEO_FPS_COUNT, v->frame_rate); break; }
        case VROW_HUD_MARGIN: chips_from(c, margins, 4, v->hud_margin); break;
        case VROW_HUD_SIZE: { static const char *const sizes_hud[HUD_SIZE_MAX + 1] = { "100 %", "125 %", "150 %" }; chips_from(c, sizes_hud, HUD_SIZE_MAX + 1, v->hud_size); break; }
        case VROW_FILTER: chips_from(c, crt_filter_names, VIDEO_CRT_COUNT, v->crt_filter); break;
        case VROW_DETAIL_DISTANCE: chips_distance(c, video_detail_distance, VIDEO_DETAIL_DISTANCE_COUNT, v->detail_distance, "OFF"); break;
        case VROW_OBJECT_DISTANCE: chips_distance(c, video_object_distance, VIDEO_OBJECT_DISTANCE_COUNT, v->object_distance, "FAR"); break;
        case VROW_FAR_PROPS: chips_from(c, off_on, 2, !!v->far_props); break;
#if !(defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER)

#endif
#if PVR_FX_SUBSET
        case VROW_BLOOM_ON: chips_from(c, off_on, 2, v->fx_bloom_on == 1); break;
        case VROW_GODRAYS_ON: chips_from(c, off_on, 2, v->fx_rays_on == 1); break;
        case VROW_DIFFRACTION: chips_from(c, off_on, 2, v->fx_diffraction == 1); break;
        case VROW_NORMAL_MAPS: chips_from(c, off_on, 2, v->fx_normal == 1); break;
        case VROW_FX_GRAIN:
            chips_from(c, off_on, 2, v->fx_grain == 1);
            break;
#endif
        case VROW_OBJECT_DETAIL: {   /* in video_object_order (the strings are by stored value) */
            const char *names[VIDEO_OBJECT_MENU];
            for (int i = 0; i < VIDEO_OBJECT_MENU; i++) names[i] = object_levels[video_object_order[i]];
            chips_from(c, names, VIDEO_OBJECT_MENU, -1);
            for (int i = 0; i < VIDEO_OBJECT_MENU; i++) if (video_object_order[i] == v->object_detail) c->current = i;
            break;
        }
        case VROW_CUTSCENE_DETAIL: chips_from(c, levels, 4, v->cutscene_detail); break;
        case VROW_OBJECT_LIGHTING: chips_from(c, lighting, VIDEO_LIGHTING_MENU, video_lighting_pos(v)); break;
        case VROW_FLASHLIGHT: chips_from(c, off_on, 2, !!v->flash_objects); break;
        case VROW_OBJECT_SHADOWS: {   /* the six values of the menu in video_shadow_order; the names never fit the card, the list needs them to choose its layout */
            const char *names[VIDEO_SHADOW_MENU];
            const int kept = video_shadow_kept[v->object_shadows < 0 ? 0 : v->object_shadows >= VIDEO_SHADOW_COUNT ? VIDEO_SHADOW_COUNT - 1 : v->object_shadows];
            for (int i = 0; i < VIDEO_SHADOW_MENU; i++) names[i] = shadow_names[video_shadow_order[i]];
            chips_from(c, names, VIDEO_SHADOW_MENU, -1);
            for (int i = 0; i < VIDEO_SHADOW_MENU; i++) if (video_shadow_order[i] == kept) c->current = i;
            break;
        }
        case VROW_WALL_REFLECTIONS:   /* in the order LEFT / RIGHT cycles them (menu.h video_wall_order); the strings are by stored value */
            for (int i = 0; i < VIDEO_WALL_COUNT; i++) wall[i] = wall_levels[video_wall_order[i]];
            chips_from(c, wall, VIDEO_WALL_COUNT, -1);
            for (int i = 0; i < VIDEO_WALL_COUNT; i++) if (video_wall_order[i] == v->reflection_environment) c->current = i;
            break;
        case VROW_VEHICLE_REFLECTIONS: chips_from(c, vehicle_levels, 4, v->reflection_vehicles); break;
        case VROW_ARMOUR_REFLECTIONS: chips_from(c, shine_levels, 4, v->reflection_armour); break;
        case VROW_PARTICLES: chips_from(c, particles, VIDEO_PARTICLE_COUNT, v->particles); break;
        case VROW_VEHICLE_PARTICLES: {
            static const char *const veh[VIDEO_VEHICLE_PARTICLE_COUNT] = { "25", "40", "50", "60", "70", "80", "90", "100" };
            chips_from(c, veh, VIDEO_VEHICLE_PARTICLE_COUNT, v->vehicle_particles);
            break;
        }
        default: break;
    }
}

const char *menu_draw_video_note(const menu_t *m, int tab, int row) {
    const char *label, *note = "";
    char value[40];
    video_row_text(m, video_tab_rows[tab][row], &label, value, sizeof(value), &note);
    return note;
}

static const mw_hint_t hints_video[4] = { { MW_BTN_L, "TAB" }, { MW_BTN_R, "TAB" }, { MW_BTN_LEFTRIGHT, "ADJUST" }, { MW_BTN_B, "BACK" } };

static void page_video(page_t *p, const menu_t *m) {
    static const char *const tab_names[VIDEO_TABS_ALL] = { "DISPLAY", "CAMERA", "DISTANCE", "OBJECTS", "EFFECTS", /* LANG DEV BEGIN */ "INFO", "RENDER", "COMPARE", "TOOLS", "AI", "CONTROLLERS", /* LANG DEV END */ PVR_FX_TAB_NAMES "SKULLS" };
    const int tab = m->video_tab, rows = video_tab_row_count[tab];
    const int first = tab >= VIDEO_TABS ? VIDEO_TABS : 0;   /* PAGE_DEBUG: the same page over its own tabs */
    begin_tab(p, first ? /* LANG DEV BEGIN */ "DEBUG" /* LANG DEV END */ : "VIDEO", tab_names[tab], 0);
    if (md_panel) { p->list_top += 22; p->list_bottom = PANEL_FOOT_RULE - 50 - 70; }   /* UI-11: the tab names are the line under the page name; the rows stop above the note and MEMORY */
    else if (mw_theme->rules) {   /* DOSSIER v2 ledger (Gouache): the rows full width, the card a foot block under them (rule at 262), MEMORY at its right */
        md_list_w = CARD_R - LIST_X; md_card_x = LIST_X; md_card_r = MEM_X - 20;
        p->ledger = 1; p->list_bottom = 262; p->card_top = 262 - 27;
        p->s->rect(p->s->user, LIST_X, 262, MEM_R - LIST_X, 1, MW_MUTE);
        memory_draw(p, MEM_X, MEM_R);   /* every row, not only the ones with a cost */
    }
    s_tab_tight = 1;
    mw_draw_tabs(p->s, tab_names + first, first ? VIDEO_TABS_ALL - VIDEO_TABS : VIDEO_TABS, tab - first, md_panel ? PANEL_TEXT_X : LIST_X + (mw_theme->rules ? 0 : 5), md_panel ? PANEL_VALUE_R : mw_theme->rules ? MEM_R : CARD_R, md_panel ? PANEL_ROWS_TOP + 10 : TAB_BASE, NULL, NULL);
    s_tab_tight = 0;
    card_t c = { 0 };
    chips_t chips = { { { 0 } }, { NULL }, 0, -1 };
    char current[40] = "";
    const char *picked_note = "";
    list_item_t items[LIST_ROWS_MAX];
    char shown[LIST_ROWS_MAX][40];
    const int quality = video_preset_match(&m->video, VIDEO_MATCH_RUNNING(m));
    for (int r = 0; r < rows; r++) {
        const char *label, *note;
        char value[40];
        chips_t row_chips = { { { 0 } }, { NULL }, 0, -1 };
        video_row_text(m, video_tab_rows[tab][r], &label, value, sizeof(value), &note);
        plain(value, shown[r], sizeof(shown[r]));
        const video_row_id_t row_id = video_tab_rows[tab][r];
        const char *row_value = row_id == VROW_ARMOUR_REFLECTIONS ? shine_short[m->video.reflection_armour & 3] : shown[r];   /* G3f: short in the row, long on the card */
        const int dbg_off = menu_dbg_row_locked(row_id);   /* MP ELF: a debug enhancement or cheat is off in a match (information rows stay) */
        if (dbg_off) { lang_snprintf(shown[r], sizeof(shown[r]), "OFF"); note = "Off in a match."; }
        const int fx_off = menu_fx_row_forced(row_id);   /* #354: dim, the saved value stays shown, one note */
        if (fx_off) note = row_id == VROW_OBJECT_SHADOWS ? MENU_FOOT_CONES_NOTE : MENU_FX_OFF_NOTE;
        const int match_set = menu_match_video_locked(row_id);
        if (match_set && row_id == VROW_FRAME_RATE)
            note = "Fixed at 30 fps in a match.";
        else if (match_set)
            note = "Set by the match.";
        const int main_only = !fx_off && menu_pause_locked(m, row_id);   /* 2026-11-23: in a running game, the rows that need a load: dim, the saved value stays shown, one note */
        if (main_only) note = MENU_MAIN_ONLY_NOTE;
#if PVR_FX_SUBSET
        const int fx_nogodrays = row_id == VROW_DIFFRACTION && m->video.fx_rays_on != 1;   /* 2026-11-20: DIFFRACTION greyed with GODRAYS off */
#else
        const int fx_nogodrays = 0;
#endif

        /* greyed: nothing changes it in a running game (RESOLUTION, ANTI-ALIASING, FILTER, and in
         * the campaign FAR PROPS, BUMP; OBJECT SHADOWS steps past the volume values,
         * menu_shadow_blocked) */
        const int locked = dbg_off || fx_off || fx_nogodrays || main_only || match_set ||
                           (video_res_locked(&m->video) && row_id == VROW_RESOLUTION);   /* ... or the resolution with REC ROOM (#199) */
        video_chips(&m->video, row_id, &row_chips, quality);
        if (row_id == VROW_DEBUG_INFO) chips_from(&row_chips, debug_options, DEBUG_INFO_TIERS, m->debug_info);
        if (row_id == VROW_WEAPON_SHAKE) chips_from(&row_chips, on_off, 2, !!m->weapon_shake);   /* #197: menu_t, video_chips sees video_t only */
        const unsigned ends = menu_video_row_ends(m, row_id);
        items[r] = (list_item_t){ label, row_value, 0, locked | (locked ? 0 : LIST_ADJUST | (ends & MENU_END_FIRST ? LIST_END_FIRST : 0) | (ends & MENU_END_LAST ? LIST_END_LAST : 0)) };
        if (r == m->video_row) {
            c.name = label; picked_note = note;
            lang_snprintf(current, sizeof(current), "%.39s", shown[r]);
            chips = row_chips;
            for (int i = 0; i < chips.count; i++) chips.chip[i] = chips.text[i];   /* the pointers of the copy */
            c.adjustable = value[0] != 0 && !locked;
            c.ends = ends;
            if (locked || row_id == VROW_OBJECT_SHADOWS) chips.count = 0;   /* no chips on the card for OBJECT SHADOWS: its seven names fill rows, two rows of chips push the credit line out of the card (the list row still uses the names) */
        }
    }
    list_rows(p, items, rows, m->video_row);
    c.value = current[0] ? current : NULL;
    c.note = picked_note;
    if (chips.count > 1) { c.options = chips.chip; c.option_count = chips.count; c.option_current = chips.current; }
    if (!mw_theme->rules && !md_panel) c.foot = MEM_TOP - 12;   /* pass 2 (Gouache): MEMORY under the card replaces the cost pips */
    if (video_tab_rows[tab][m->video_row] == VROW_CAMPAIGN_FOV) { c.slider_max = VIDEO_FOV_MAX - VIDEO_FOV_MIN; c.slider_value = m->video.campaign_fov - VIDEO_FOV_MIN; }
    if (video_tab_rows[tab][m->video_row] == VROW_AGE) { c.slider_max = VIDEO_AGE_MAX; c.slider_value = m->video.age; }   /* AGE: a number slider, no chips */
    if (!p->info->saved_ok) { c.status = "No VMU: settings not saved."; c.status_colour = MW_WARN; }   /* G3: a save that worked is silence */
    if (md_panel && video_tab_rows[tab][m->video_row] == VROW_OBJECT_SHADOWS)   /* her ROCKFORT notes (4 and 5 lines): full size down to one MEMORY step above MEMORY (pinned over the footer), a status line keeps its own */
        c.note_bottom = PANEL_FOOT_RULE - 50 - 22 - (c.status ? 20 : 0);
    if (m->filter_pop) {   /* #199 the FILTER note card (Gouache's strings): what changes at the next load; menu.c closes it */
        const uint64_t t = p->info->now - m->filter_pop_at, left = t < MENU_FILTER_POP_MS ? MENU_FILTER_POP_MS - t : 0;
        const uint64_t f = t < left ? t : left;
        c.pop_alpha = f >= MENU_FILTER_POP_FADE_MS ? 255u : (unsigned)(f * 255u / MENU_FILTER_POP_FADE_MS);
        c.pop_name = m->filter_pop == VIDEO_CRT_GRAMPA ? "REC ROOM" : "AERIALS";
        c.pop_line = m->filter_pop == VIDEO_CRT_TV ? "Takes effect at the next load." : "Resolution goes to 320x240 at the next load.";   /* ANTI-ALIASING removed (2026-12-05) */   /* the player's AA OFF: nothing to keep on */
    }
    card_draw(p, &c);
    if (md_panel) memory_draw(p, PANEL_TEXT_X, PANEL_VALUE_R);
    else if (!mw_theme->rules) memory_draw(p, CARD_X, CARD_R);
    footer(p, hints_video, 4, NULL, 0);
}

/* ---- REMAP: the actions as a window of nine rows with a progress bar; the card holds the two slots */
static void binding_name(const controls_binding_t *b, char *name, size_t cap) {
    if (!b->input) lang_snprintf(name, cap, "-");
    else if (b->modifier) {
        char a[20], c[20];
        controls_input_name_lang(b->input, a, sizeof(a)); controls_input_name_lang(b->modifier, c, sizeof(c));   /* #335: each input in the language; lang_snprintf only translated its format */
        lang_snprintf(name, cap, "%s+%s", a, c);
    } else controls_input_name_lang(b->input, name, cap);
}

/* #516: a button row's name: the D-pad, the triggers, the face buttons, the stick */
static const char *remap_button_name(int row, char *buf, size_t cap) {
    const unsigned in = menu_remap_button_input(row);
    if (in == IN_PAD + PAD_L) return LT("L TRIGGER");
    if (in == IN_PAD + PAD_R) return LT("R TRIGGER");
    controls_input_name_lang(in, buf, cap);
    return buf;
}

static void remap_slot_word(const char *t, char *out, size_t cap) {
    while (*t == ' ' || *t == '(') t++;
    size_t n = 0;
    while (t[n] && t[n] != ')' && n + 1 < cap) { out[n] = t[n]; n++; }
    out[n] = 0;
}

#define REMAP_VISIBLE 9
#define REMAP_PITCH 26
static void page_remap(page_t *p, const menu_t *m) {
    const mw_sink_t *s = p->s;
    begin(p, "REMAP", 0, 0);
    if (!md_panel) p->pitch = REMAP_PITCH;
    const int visible = md_panel ? 6 : REMAP_VISIBLE, pitch = md_panel ? PANEL_PITCH : REMAP_PITCH;   /* the panel: six actions, the slots under them */
    if (md_panel) md_net_shown = 1;   /* the scheme name takes the header end: no version here */
    mw_text_fit(s, MW_FONT_SMALL, LIST_X + p->header_w + 12, md_panel ? 134 : HEADER_BASE, controls_scheme_name(m->controls.scheme), MW_MUTE, LIST_X + LIST_W + 14 - 8 - (LIST_X + p->header_w + 12), 100, 70, 0);   /* beside the header, inside the panel */
    /* the pad schemes: a row per button, a TAP and a HOLD slot */
    const int by_button = menu_remap_by_button(m->controls.scheme);
    const int first = mw_window_first(m->remap_row, visible, REMAP_ROWS);
    for (int k = 0; k < visible && first + k < REMAP_ROWS; k++) {
        const int row = first + k;
        char bname[24];
        list_row(p, k, row == ACT_COUNT ? "RESTORE THIS SCHEME" : by_button ? remap_button_name(row, bname, sizeof(bname)) : controls_action_name(row), NULL, row == m->remap_row);
    }
    mw_scrollbar_t bar;
    mw_scrollbar_layout(&bar, md_panel ? PANEL_PAGE_W - 6 : LIST_X + LIST_W + 4, p->list_top - (md_panel ? PANEL_ROW_OFF : 18), visible * pitch - 4, first, visible, REMAP_ROWS);
    mw_scrollbar_draw(s, &bar);
    const int top = md_panel ? PANEL_ROWS_TOP + 6 * PANEL_PITCH + 14 - 100 + 58 : p->card_top;   /* the panel: the slots from y 258 + 58 under a hairline */
    if (md_panel) s->rect(s->user, 0, PANEL_ROWS_TOP + 6 * PANEL_PITCH + 6, PANEL_PAGE_W, 1, mw_theme->hair);
    else s->text(s->user, MW_FONT_SMALL, CARD_X, top + 26, "ACTION", MW_MUTE, 100);
    if (m->remap_row == ACT_COUNT) {
        if (!md_panel) mw_wrap(s, MW_FONT_ITEM, CARD_X, top + 54, "RESTORE THIS SCHEME", MW_HEAD, CARD_W, 22, 2, 100);
        mw_wrap(s, MW_FONT_SMALL, CARD_X, md_panel ? top + 58 : top + 100, "Put every button of this scheme back to its default.", MW_BODY, CARD_W, 16, 3, 100);
    } else {
        char bname[24];
        if (!md_panel) mw_text_fit(s, MW_FONT_ITEM, CARD_X, top + 54, by_button ? remap_button_name(m->remap_row, bname, sizeof(bname)) : controls_action_name(m->remap_row), MW_HEAD, CARD_W, 100, 75, 0);
        const controls_map_t *map = &m->controls.maps[m->controls.scheme];
        const unsigned button = by_button ? menu_remap_button_input(m->remap_row) : 0;
        for (int slot = 0; slot < CONTROLS_SLOTS; slot++) {
            char name[40], tag[48];
            const int active = slot == m->remap_slot, y = top + 100 + slot * (md_panel ? 50 : 58);
            const int no_hold = by_button && slot == 1 && m->remap_row >= PAD_DIGITALS;   /* a stick direction has only a TAP */
            tag[0] = 0;
            if (by_button) {   /* the action the slot does, and what the scheme's default would put there */
                int act = controls_button_action(map, button, slot);
                const int def = controls_button_default(m->controls.scheme, button, slot);
                if (m->remap_pick && active) { int choices[ACT_COUNT + 1]; const int n = menu_remap_choices(slot, choices); act = choices[m->remap_choice % n]; }   /* the picker shows the one it is on */
                if (no_hold) lang_snprintf(name, sizeof(name), "-");
                else lang_snprintf(name, sizeof(name), "%s", act >= 0 ? LT(controls_action_name(act)) : "-");
                if (!no_hold) { if (act == def) lang_snprintf(tag, sizeof(tag), "%s", LT("DEFAULT")); else lang_snprintf(tag, sizeof(tag), "%s: %s", LT("DEFAULT"), def >= 0 ? LT(controls_action_name(def)) : "-"); }
            } else binding_name(&map->slot[m->remap_row][slot], name, sizeof(name));
            const uint32_t edge = active && !md_panel ? MW_ACCENT : mw_theme->hair;   /* pass 2 (Gouache): a hairline box, no filled panel */
            s->rect(s->user, CARD_X, y - 18, CARD_W, 1, edge); s->rect(s->user, CARD_X, y + 23, CARD_W, 1, edge);
            s->rect(s->user, CARD_X, y - 18, 1, 42, edge); s->rect(s->user, CARD_R - 1, y - 18, 1, 42, edge);
            char label[24];
            if (by_button) remap_slot_word(LT(slot ? " (HOLD)" : " (TAP)"), label, sizeof(label));   /* the guide's " (TAP)" / " (HOLD)" words, without their brackets */
            else lang_snprintf(label, sizeof(label), "SLOT %d", slot + 1);
            s->text(s->user, MW_FONT_SMALL, CARD_X + 10, y - 2, label, MW_MUTE, 100);
            if (tag[0]) mw_text_right(s, MW_FONT_SMALL, CARD_R - 10, y - 2, tag, MW_MUTE, 100);
            mw_text_fit(s, MW_FONT_ITEM, CARD_X + 10, y + 17, name, active ? MW_WHITE : MW_BODY, CARD_W - 20 - (active ? 36 : 0), 100, 75, 0);
            if (m->remap_pick && active && by_button) { mw_text_right(s, MW_FONT_SMALL, CARD_R - 10, y + 17, "< >", MW_ACCENT, 100); }   /* the picker: LEFT / RIGHT step through the actions */
            else if (active && md_panel) { s->rect(s->user, CARD_X, y - 18, 3, 42, MW_ACCENT); mw_text_right(s, MW_FONT_SMALL, CARD_R - 10, y + 17, "< >", MW_MUTE, 100); }   /* UI-11: a hair box, the accent bar at its left */
            else if (active) { mw_chevron(s, CARD_R - 26, y - 2, 10, MW_LEFT, MW_ACCENT); mw_chevron(s, CARD_R - 14, y - 2, 10, MW_RIGHT, MW_ACCENT); }
        }
        const int note_y = md_panel ? top + 50 : top + 240;
        if (m->remap_capture) mw_wrap(s, MW_FONT_SMALL, CARD_X, note_y, "PRESS THE NEW BUTTON, KEY OR MOUSE ...  START / ESC: CLEAR", MW_ACCENT,   /* DOSSIER: a prompt, not a failure: paper */ CARD_W, 16, 3, 100);
        else if (by_button && m->remap_pick) mw_wrap(s, MW_FONT_SMALL, CARD_X, note_y, m->remap_slot ? "LEFT / RIGHT: pick what the hold does. A: keep it. B: cancel." : "LEFT / RIGHT: pick what the tap does. A: keep it. B: cancel.", MW_ACCENT, CARD_W, 16, 3, 100);
        else if (by_button) {   /* Y puts back only the slot the cursor is on: once it differs from the default the note says which and what it goes back to */
            const int act = controls_button_action(map, button, m->remap_slot), def = controls_button_default(m->controls.scheme, button, m->remap_slot);
            char note[96];
            if (act != def) lang_snprintf(note, sizeof(note), m->remap_slot ? "Y: only the hold goes back to %s. The tap stays." : "Y: only the tap goes back to %s. The hold stays.", def >= 0 ? LT(controls_action_name(def)) : "-");
            else lang_snprintf(note, sizeof(note), m->remap_row >= PAD_DIGITALS ? "A: change it. Y: put this one back." : "LEFT / RIGHT: tap or hold. A: change it. Y: put this one back.");
            mw_wrap(s, MW_FONT_SMALL, CARD_X, note_y, note, MW_BODY, CARD_W, 16, 3, 100);
        }
        else mw_wrap(s, MW_FONT_SMALL, CARD_X, note_y, mw_keyboard_keys() ? "LEFT / RIGHT: slot 1 or 2. ENTER: change it, then press the new button." : "LEFT / RIGHT: slot 1 or 2. A: change it, then press the new button.", MW_BODY, CARD_W, 16, 3, 100);
    }
    static const mw_hint_t hints[3] = { { MW_BTN_UPDOWN, "ACTION" }, { MW_BTN_A, "CHANGE" }, { MW_BTN_B, "BACK" } };
    static const mw_hint_t hints_button[3] = { { MW_BTN_A, "CHANGE" }, { MW_BTN_Y, "DEFAULT" }, { MW_BTN_B, "BACK" } };
    static const mw_hint_t hints_pick[2] = { { MW_BTN_A, "KEEP" }, { MW_BTN_B, "CANCEL" } };
    if (by_button && m->remap_pick) footer(p, hints_pick, 2, NULL, 0);
    else if (by_button) footer(p, hints_button, 3, NULL, 0);
    else footer(p, hints, m->remap_capture ? 0 : 3, m->remap_capture ? "WAITING FOR AN INPUT" : NULL, 0);
}

/* DISCOGRAPHY (a Halo: DCE extra): PLAY ALL and the albums, an album's tracks, the player (src/discography.h, discog_player.h). The track's title is shown exactly as
 * the table spells it; a subtitle is the second line of its list row and the first words of the player's note. */
static void page_discog(page_t *p, const menu_t *m) {
    static const char *const buttons[DG_BUTTONS] = { "BACK", "PLAY / PAUSE", "NEXT", "LOOP 1", "LOOP ALL" };
    static const mw_hint_t hints_player[3] = { { MW_BTN_LEFTRIGHT, "BUTTON" }, { MW_BTN_A, "PRESS" }, { MW_BTN_B, "BACK" } };
    const discog_player_t *dp = &m->dg_player;
    int rows[DISCOG_ALBUMS + 1], flats[DISCOG_MAX_TRACKS];
    card_t c = { 0 };
    if (m->dg_view == DG_VIEW_PLAYER && discog_track(dp->flat)) {
        const discog_track_t *tr = discog_track(dp->flat);
        int album, track;
        discog_unflat(dp->flat, &album, &track);
        char note[200], now[16], total[16];
        discog_time_text(dp->pos_ms, now, sizeof(now));
        discog_time_text(dp->len_ms, total, sizeof(total));
        const char *artist = discog_artist(dp->flat);
        lang_snprintf(note, sizeof(note), "%s%s%s / %s. %s%s%s. %s%s", md_panel ? artist : "", md_panel && artist[0] ? ". " : "", now, total, tr->subtitle, tr->subtitle[0] ? ". " : "", discog_albums[album].name,
                 dp->paused ? "Paused" : "Playing", dp->loop == DP_LOOP_ONE ? ". Loop 1." : dp->loop == DP_LOOP_ALL ? ". Loop all." : "");
        begin(p, discog_albums[album].name, 0, 0);
        list_row(p, 0, tr->title, NULL, 1);
        c.name = tr->title;
        c.value = discog_artist(dp->flat);
        c.options = buttons;
        c.option_count = DG_BUTTONS;
        c.option_current = m->dg_button;
        c.note = note;
        card_draw(p, &c);
        footer(p, hints_player, 3, NULL, 0);
        return;
    }
    if (m->dg_view == DG_VIEW_ALBUM) {
        const int n = dp_album_rows(m->dg_present, m->dg_album, flats);
        list_item_t items[DISCOG_MAX_TRACKS] = { { 0 } };
        char length[DISCOG_MAX_TRACKS][16];
        begin(p, discog_albums[m->dg_album].name, 0, 0);
        for (int i = 0; i < n; i++) {
            const discog_track_t *tr = discog_track(flats[i]);
            discog_time_text(m->dg_length_ms[flats[i]], length[i], sizeof(length[i]));
            items[i] = (list_item_t){ tr->title, tr->subtitle[0] ? tr->subtitle : length[i], tr->subtitle[0] != 0, tr->subtitle[0] ? 0 : LIST_KEEP_VALUE };   /* a time is squeezed in beside a long title, never dropped */
        }
        const int sel = m->dg_row >= 0 && m->dg_row < n ? m->dg_row : 0;
        list_rows(p, items, n, sel);
        if (n) {
            const discog_track_t *tr = discog_track(flats[sel]);
            static char track_note[160];
            c.name = tr->title;
            c.value = discog_artist(flats[sel]);
            if (md_panel && c.value[0]) { lang_snprintf(track_note, sizeof(track_note), "%s. %s", c.value, tr->subtitle[0] ? tr->subtitle : "Press A to play it."); c.note = track_note; }   /* UI-11: the panel has no card name / value: the credit leads the note */
            else c.note = tr->subtitle[0] ? tr->subtitle : "Press A to play it.";
        }
        card_draw(p, &c);
        footer(p, hints_select, 2, NULL, 0);
        return;
    }
    const int n = dp_list_rows(m->dg_present, rows);
    list_item_t items[DISCOG_ALBUMS + 1] = { { 0 } };
    begin(p, "DISCOGRAPHY", 0, 0);
    for (int i = 0; i < n; i++) items[i] = (list_item_t){ rows[i] < 0 ? "PLAY ALL" : discog_albums[rows[i]].name, NULL, 0, 0 };
    const int row = m->dg_row >= 0 && m->dg_row < n ? m->dg_row : 0;
    list_rows(p, items, n, row);
    if (n) {
        if (rows[row] < 0) {
            c.name = "PLAY ALL";
            c.note = "Every album, back to back.";
        } else {
            static char note[64];
            const int count = dp_album_rows(m->dg_present, rows[row], flats);
            lang_snprintf(note, sizeof(note), count == 1 ? "%s%s%d track. Press A to see them." : "%s%s%d tracks. Press A to see them.", md_panel && discog_albums[rows[row]].artist[0] ? discog_albums[rows[row]].artist : "", md_panel && discog_albums[rows[row]].artist[0] ? ". " : "", count);
            c.name = discog_albums[rows[row]].name;
            c.value = discog_albums[rows[row]].artist[0] ? discog_albums[rows[row]].artist : NULL;
            c.note = note;
        }
    }
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* FIREFIGHT's CODEX (a Halo: DCE extra): the three bots of src/firefight_bots.h (the text is the data table, docs/archive/firefight/FIREFIGHT_BOTS.md is the same). The list names each bot with its armour colour chip;
 * the card shows the highlighted bot: name, full name, age, then the fields and the backstory, wrapped, scrolled by LEFT / RIGHT (L / R a page) with a scrollbar. Flat quads and the menu font only.
 * The wrap is measured here (the font's widths), so the limit of the scroll is set for menu.c (menu_codex_max_scroll) each frame. */

MODE_PAGE static void page_ff_codex(page_t *p, const menu_t *m) {
    const mw_sink_t *s = p->s;
    const int bot = m->ff_codex_row >= 0 && m->ff_codex_row < FFB_BOTS ? m->ff_codex_row : 0;
    const ffb_person_t *who = &ffb_people[bot];
    begin(p, "CODEX", 0, 0);
    for (int i = 0; i < FFB_BOTS; i++) {
        list_row(p, i, ffb_people[i].name, ffb_people[i].colour, i == bot);
        const int base = p->list_top + i * p->pitch;
        s->rect(s->user, md_panel ? 5 : LIST_X - 4, base - (md_panel ? 11 : 12), md_panel ? 4 : 6, md_panel ? 12 : 14, ffb_people[i].argb);   /* the armour colour chip */
    }
    const int top = md_panel ? PANEL_ROWS_TOP + FFB_BOTS * PANEL_PITCH + 12 - 14 : p->card_top, x = CARD_X, right = RD_RIGHT();
    if (md_panel) s->rect(s->user, 0, top + 14, PANEL_PAGE_W, 1, mw_theme->hair);
    s->rect(s->user, x, top + 14, 14, 14, who->argb);
    mw_text_fit(s, MW_FONT_HEADER, x + 22, top + 30, who->name, MW_HEAD, CARD_W - 120, md_panel ? panel_pct(MW_FONT_HEADER, 12) : 100, 60, 0);
    char head[96];
    lang_snprintf(head, sizeof(head), "%s   AGE %d", who->full, who->age);
    mw_text_fit(s, MW_FONT_SMALL, x, top + 52, head, MW_BODY, CARD_W, 100, 70, 0);
    s->rect(s->user, x, top + 60, CARD_W, 1, MW_RULE);

    /* the scrolling part: field titles and wrapped bodies */
    codex_line_t lines[CODEX_LINES_MAX];
    int count = 0;
    struct { const char *title, *text; } fields[] = {
        { "RANK AND ROLE", who->rank_role }, { "HOMETOWN", who->hometown }, { "RELATIONSHIP", who->relationship }, { "DRIVING", who->driving },
        { "SAYING", who->saying }, { "IN A FIGHT", who->fight_tell }, { "BACKSTORY", who->backstory }, { "NAMESAKE", who->namesake },
    };
    for (unsigned f = 0; f < sizeof(fields) / sizeof(fields[0]) && count < CODEX_LINES_MAX - 1; f++) {
        lines[count++] = (codex_line_t){ fields[f].title, (int)strlen(fields[f].title), 1 };
        count = codex_wrap(s, fields[f].text, CARD_W - 16, lines, count, CODEX_LINES_MAX);
    }
    const int pitch = RD_PITCH(), first_y = top + 80, last_y = RD_BOTTOM();
    const int visible = (last_y - first_y) / pitch + 1;
    menu_codex_max_scroll = count > visible ? count - visible : 0;
    int scroll = m->ff_codex_scroll < 0 ? 0 : m->ff_codex_scroll > menu_codex_max_scroll ? menu_codex_max_scroll : m->ff_codex_scroll;
    for (int i = 0; i < visible && scroll + i < count; i++) {
        const codex_line_t *l = &lines[scroll + i];
        codex_draw_line(s, x + (l->kind ? 0 : 8), first_y + i * pitch, l, l->kind ? MW_MUTE : MW_WHITE);
    }
    if (count > visible) {
        mw_scrollbar_t bar;
        mw_scrollbar_layout(&bar, md_panel ? right : right + 4, first_y - 12, last_y - first_y + 8, scroll, visible, count);
        mw_scrollbar_draw(s, &bar);
    }
    static const mw_hint_t hints[3] = { { MW_BTN_UPDOWN, "BOT" }, { MW_BTN_LEFTRIGHT, "SCROLL" }, { MW_BTN_B, "BACK" } };
    footer(p, hints, 3, NULL, 0);
}

/* ---- the failed-load pop-up (2026-10-25: the a30_a "Out of RAM" footer line was cut; "make it a pop-up error where OK is displayed to go away"). The page behind is dimmed, the card is
 * centred on the 640 x 480 menu (the menus always draw at 640, WIDE centres them), the text is wrapped over as many lines as it needs (shrunk to 70 % before the 8th line, then cut at a whole word:
 * never "..."), and the OK button is lit. */
#define POPUP_W 440
#define POPUP_PAD 24
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* a MULTIPLAYER failure (menu_mp_fail; Gouache 11-05, MP_OPTIONS_TREE.md "MULTIPLAYER failure pop-ups"): solid black over the page dimmed 40 %, x 168..472, a hairline top and bottom,
 * the title cap 12, the reason cap 8 (one or two lines), "A CLOSE" slate at the foot, left; both themes alike */
#define MP_POP_X 168
#define MP_POP_W 304
#define MP_POP_PAD 16
static void mp_fail_popup(const mw_sink_t *s, const char *text, int kind) {
    static const char *const titles[] = { [MENU_POP_JOIN] = "CANNOT JOIN", [MENU_POP_NET] = "NO NETWORK", [MENU_POP_HOST] = "CANNOT HOST", [MENU_POP_LOST] = "CONNECTION LOST", [MENU_POP_CONNECTING] = "CONNECTING" };
    const int tx = MP_POP_X + MP_POP_PAD, tw_ = MP_POP_W - 2 * MP_POP_PAD, small = panel_pct(MW_FONT_SMALL, 8);
    int lines = mw_wrap_lines(s, MW_FONT_SMALL, text, tw_, small);
    lines = lines < 1 ? 1 : lines > 2 ? 2 : lines;
    const int lead = 14, h = 76 + (lines - 1) * lead, y = (480 - h) / 2;
    s->rect(s->user, MP_POP_X, y, MP_POP_W, h, MW_POP_BG);   /* solid: the rows behind never read through (Gouache 11-05); the pop-ups' one card (F-POPUP-OPACITY) */
    s->rect(s->user, MP_POP_X, y, MP_POP_W, 1, mw_theme->hair);
    s->rect(s->user, MP_POP_X, y + h - 1, MP_POP_W, 1, mw_theme->hair);
    mw_text_fit(s, MW_FONT_HEADER, tx, y + 26, kind < (int)(sizeof titles / sizeof titles[0]) && titles[kind] ? titles[kind] : "", MW_WHITE, tw_, panel_pct(MW_FONT_HEADER, 12), 60, 0);
    mw_wrap(s, MW_FONT_SMALL, tx, y + 44, text, MW_WHITE, tw_, lead, 2, small);
    const int foot = y + h - 14;
    const int cw = mw_chip(s, MW_BTN_A, tx, foot);
    s->text(s->user, MW_FONT_SMALL, tx + cw + 6, foot, "CLOSE", MW_MUTE, 100);
}
#endif
void menu_draw_load_error(const mw_sink_t *s, const char *text, int kind) {   /* kind MENU_POP_*: HOP = F15.exec's hop pop-up, no title, B BACK (Gouache 11-04) */
    if (!text || !text[0]) return;
#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
    if (kind == MENU_POP_DISC) kind = MENU_POP_HOP;   /* DISC GATE: the hop's card, no title, B BACK */
#endif
    const mw_sink_t lang_sink = mw_lang_sink(s);   /* lang.h: English, the sink itself */
    s = &lang_sink;
    mw_layer(s, 1);   /* the dim and the card over the page's letters */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (kind >= MENU_POP_JOIN) { s->rect(s->user, 0, 0, 640, 480, 0x66000000u); mp_fail_popup(s, text, kind); mw_layer(s, 0); return; }   /* the page behind dimmed, black 40 % (Gouache 11-05) */
#endif
    const int back = kind;   /* LOAD 0 or HOP 1 here */
    char title_text[48];
    const char *title = "COULD NOT LOAD LEVEL";
    const char *split = back ? NULL : strchr(text, '\n');   /* "TITLE\nline" (the crossplay failures, Gouache's wording): a title of its own; no newline keeps today's title */
    if (split) {
        size_t n = (size_t)(split - text);
        if (n >= sizeof title_text) n = sizeof title_text - 1;
        dce_memcpy(title_text, text, n);
        title_text[n] = 0;
        title = title_text;
        text = split + 1;
    }
    const int x = (640 - POPUP_W) / 2, tx = x + POPUP_PAD, tw_ = POPUP_W - 2 * POPUP_PAD;
    int pct = 100;
    while (pct > 70 && mw_wrap_lines(s, MW_FONT_SMALL, text, tw_, pct) > MD_POPUP_LINES) pct -= 5;
    int lines = mw_wrap_lines(s, MW_FONT_SMALL, text, tw_, pct);
    if (lines > MD_POPUP_LINES) lines = MD_POPUP_LINES;
    if (lines < 1) lines = 1;
    const int lead = 16, title_h = back ? 20 : 52, button_h = 30;
    const int h = title_h + lines * lead + 20 + button_h + 22;
    const int y = (480 - h) / 2;
    s->rect(s->user, 0, 0, 640, 480, 0xa0000000u);   /* the page behind stays visible, dimmed */
    s->rect(s->user, x, y, POPUP_W, h, MW_POP_BG);   /* the pop-ups' one card (mw_card's 72 % let the rows read through the words) */
    s->rect(s->user, x, y, POPUP_W, 2, (0xe6u << 24) | MW_ACCENT_RGB);
    s->rect(s->user, x, y + h - 2, POPUP_W, 2, (0xe6u << 24) | MW_ACCENT_RGB);
    if (!back) {
        mw_text_fit(s, MW_FONT_ITEM, tx, y + 32, title, MW_WARN, tw_, 100, 80, 0);
        s->rect(s->user, tx, y + 42, tw_, 1, MW_RULE);
    }
    mw_wrap(s, MW_FONT_SMALL, tx, y + title_h + 14, text, MW_WHITE, tw_, lead, MD_POPUP_LINES, pct);
    /* OK, lit: the A / ENTER chip and the word, centred in a bright button */
    const mw_button_t chip = back ? MW_BTN_B : MW_BTN_A;
    const char *const word = back ? "BACK" : "OK";
    const int chip_w = mw_chip_width(s, chip), word_w = tw(s, MW_FONT_ITEM, word, 100);
    const int bw = chip_w + 10 + word_w + 36, bx = x + (POPUP_W - bw) / 2, by = y + h - 22 - button_h;
    s->rect(s->user, bx, by, bw, button_h, (0x50u << 24) | MW_ACCENT_RGB);
    s->rect(s->user, bx, by, bw, 2, MW_ACCENT);
    s->rect(s->user, bx, by + button_h - 2, bw, 2, MW_ACCENT);
    s->rect(s->user, bx, by, 2, button_h, MW_ACCENT);
    s->rect(s->user, bx + bw - 2, by, 2, button_h, MW_ACCENT);
    const int baseline = mw_text_centre_y(MW_FONT_ITEM, 100, by, button_h);
    mw_chip(s, chip, bx + 18, mw_text_centre_y(MW_FONT_SMALL, 100, by, button_h));
    s->text(s->user, MW_FONT_ITEM, bx + 18 + chip_w + 10, baseline, word, MW_WHITE, 100);
    mw_layer(s, 0);
}

static int menu_keys_in_use;   /* menu_draw_set_keys */
void menu_draw_set_keys(int on) { menu_keys_in_use = on != 0; }

static int draw_page_body(const mw_sink_t *s, const menu_t *m, const menu_draw_info_t *info) {
    page_t p = { s, info, 0, ROW_PITCH, 0, 0, 0, m, 0, 0, 0 };
    mw_theme_set(m->page == PAGE_THEME_ASK ? m->theme_row : m->theme);
    md_list_w = mw_theme->list_w; md_card_x = mw_theme->card_x; md_card_r = mw_theme->card_r; md_list_x = MD_LIST_X; md_panel = PANEL_OFF; md_rows_end = 0;
    font_tabular_digits = mw_theme->rules;   /* DOSSIER v2: figures in columns */
    mw_set_keyboard_keys(m->controls.scheme == SCHEME_KEY_MOUSE || menu_keys_in_use);   /* the chips and footer name the keyboard's keys, the title says PRESS ENTER: the scheme, or a keyboard that was used last */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (m->page == PAGE_MP) { page_mp(&p, m); return 1; }   /* outside the menu_page_t list (menu.h) */
    if (m->page == PAGE_MP_HUB) { page_mp_hub(&p, m); return 1; }
    if (m->page == PAGE_MP_ONLINE) { page_mp_online(&p, m); return 1; }
    if (m->page == PAGE_MP_BIG) { page_mp_big(&p, m); return 1; }
    if (m->page == PAGE_MP_KIND) { page_mp_kind(&p, m); return 1; }
    if (m->page == PAGE_MP_BROWSER) { page_mp_browser(&p, m); return 1; }
    if (m->page == PAGE_MP_HOST) { page_mp_host(&p, m); return 1; }
    if (m->page == PAGE_MP_JOIN) { page_mp_join(&p, m); return 1; }
    if (m->page == PAGE_MP_LEAVE) { page_mp_leave(&p, m); return 1; }
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    if (m->page == PAGE_MP_SETUP) { page_mp_setup(&p, m); return 1; }
#endif
    if (m->page == PAGE_MP_CUSTOM) { page_mp_custom(&p, m); return 1; }
    if (menu_mp_opt_page(m->page)) { page_mp_opt(&p, m); return 1; }
#endif
    if (m->page == PAGE_EXTRAS) { page_extras(&p, m); return 1; }   /* outside the menu_page_t list (menu.h), in both ELFs */
    if (m->page == PAGE_ACHIEVEMENTS) { page_achievements(&p, m); return 1; }
    if (m->page == PAGE_SKULLS) { page_skulls(&p, m); return 1; }
    if (m->page == PAGE_FILTER_ASK) { page_filter_ask(&p, m); return 1; }   /* #212: outside the menu_page_t list, both ELFs */
    switch (m->page) {
        case PAGE_TITLE: page_title(&p); return 1;
        case PAGE_MAIN: page_main(&p, m); return 1;
        case PAGE_PAUSE: page_pause(&p, m); return 1;
        /* OUTPOST and FIREFIGHT run in the campaign program (menu.c MAIN_FIREFIGHT) */
#if MENU_DRAW_MODES
        case PAGE_OUTPOST: page_outpost(&p, m); return 1;
        case PAGE_OP_STORY: page_op_story(&p, m, 0); return 1;
        case PAGE_OP_CONTRACTS: page_op_story(&p, m, 1); return 1;
        case PAGE_OP_BRIEFING: page_op_briefing(&p, m); return 1;
        case PAGE_OP_PROFILE: page_op_profile(&p, m); return 1;
        case PAGE_OP_ROSTER: page_op_roster(&p, m); return 1;
        case PAGE_OP_IMPORT: page_op_import(&p, m); return 1;
        case PAGE_OP_ARMOUR_UP: page_op_armour_up(&p, m); return 1;
        case PAGE_OP_BASE: page_op_base(&p, m); return 1;
        case PAGE_OP_CODEX: page_op_codex(&p, m); return 1;
        case PAGE_OP_TALK: page_op_talk(&p, m); return 1;
        case PAGE_OP_REWARD: page_op_reward(&p, m); return 1;
        case PAGE_OP_ROSTER_NOTE: page_op_roster_note(&p, m); return 1;
        case PAGE_OP_SQUAD_ASK: page_op_squad_ask(&p, m); return 1;
        case PAGE_OP_FIELDOPS: page_op_fieldops(&p, m); return 1;
        case PAGE_OP_INTERESTS: page_op_interests(&p, m); return 1;
        case PAGE_FIREFIGHT: page_firefight(&p, m); return 1;
        case PAGE_FF_SCORES: page_ff_scores(&p, m); return 1;
        case PAGE_FF_CODEX: page_ff_codex(&p, m); return 1;
#endif
        case PAGE_DISCOG: page_discog(&p, m); return 1;
        case PAGE_RECORDINGS: page_recordings(&p, m); return 1;
        case PAGE_SETTINGS: page_settings(&p, m); return 1;
        case PAGE_AUDIO: page_audio(&p, m); return 1;
        case PAGE_CONSOLE: page_console(&p, m); return 1;
        case PAGE_VMU: page_vmu(&p, m); return 1;
        case PAGE_CONTROLS: page_controls(&p, m); return 1;
        /* CAMPAIGN runs in the campaign program */
#if MENU_DRAW_CAMPAIGN
        case PAGE_CAMPAIGN_START: page_campaign_start(&p, m); return 1;
        case PAGE_CAMPAIGN: page_campaign(&p, m); return 1;
#endif
        case PAGE_DEFAULTS_CONFIRM: page_defaults_confirm(&p, m); return 1;
        case PAGE_HELP: page_help(&p, m); return 1;
        case PAGE_WIDE_TEST: page_wide_test(&p, m); return 1;
        case PAGE_THEME_ASK: page_theme_ask(&p, m); return 1;
        case PAGE_EXPERIENCE: page_experience(&p, m); return 1;
        case PAGE_SCHEME_ASK: page_scheme_ask(&p, m); return 1;
        case PAGE_SCHEME_WARN: page_scheme_warn(&p, m); return 1;
        case PAGE_GUIDE: page_guide(&p, m); return 1;
        case PAGE_VIDEO: case PAGE_DEBUG: page_video(&p, m); return 1;
        case PAGE_REMAP: page_remap(&p, m); return 1;
        default: return 0;
    }
}

int menu_draw_page(const mw_sink_t *s, const menu_t *m, const menu_draw_info_t *info) {
    const mw_sink_t lang_sink = mw_lang_sink(s);   /* lang.h: every page's text and width through lang_tr; English, the sink itself */
    s = &lang_sink;
    if (s->image) s->image(s->user, MW_IMAGE_BEGIN, 0, 0, 0, 0, 0);   /* the page's pictures start over (menu_sink_frame.c) */
    md_logo = 0;
    md_xp_roster = 0;
    const int drawn = draw_page_body(s, m, info);
    if (drawn && m->load_error[0]) menu_draw_load_error(s, m->load_error, m->load_error_back);   /* the pop-up over the page */
    if (drawn) { const page_t sp = { s, info, 0, ROW_PITCH, 0, 0, 0, m, 0, 0, 0 }; profile_saving_draw(&sp); }   /* #23 / #33: the SAVING corner over any page while a profile write is armed */
    mw_theme_end();
    font_tabular_digits = 0;
    md_list_w = MD_LIST_W; md_card_x = MD_CARD_X; md_card_r = MD_CARD_R; md_list_x = MD_LIST_X; md_panel = PANEL_OFF;
    if (s->image) s->image(s->user, MW_IMAGE_END, 0, 0, 0, 0, 0);   /* no picture asked for on this page: the banners are freed */
    return drawn;
}
