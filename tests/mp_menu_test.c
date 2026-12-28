/* tests/mp_menu_test.c (F15 S7, UI-13; MP ELF only: built with -DDCE_MULTIPLAYER=1): the MULTIPLAYER row and pages through the real menu.c. The row is live (no F-MP-GREY
 * skip), A opens the hub (FIND MATCH, LOCAL (LAN), HEAD-TO-HEAD (IP), CUSTOMISE, GAME OPTIONS), LOCAL (LAN) HOST opens SET UP MATCH (PAGE_MP): the rows wrap, TEAM is
 * skipped in SLAYER, a new GAME TYPE takes its own SCORE (15 / 50, mp_engine.h mp_variant_slayer), START (no link in this test) asks main.c for launch 17; PC CROSSPLAY
 * locks the bots and skips the Halo 2 arenas; B walks back to the main menu, and a running campaign hides the row. Run by tests/test_mp_engine.py. */
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "map_mp.h"
#include "menu_mp_opt.h"
#include "exec_hop.h"

#if !(defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER)
#error "mp_menu_test needs -DDCE_MULTIPLAYER=1 (the MP ELF's menu)"
#endif

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint64_t now;
static menu_sound_t tap(menu_t *m, unsigned key) {
    menu_update(m, 0, now += 20);
    return menu_update(m, key, now += 20);
}

int main(void) {
    static menu_t m;
    menu_init(&m);
    CHECK(m.mp_type == 0 && m.mp_map == MAP_MP_DEFAULT && m.mp_bots == 3 && m.mp_team == 0 && menu_mp_score(m.mp_type, m.mp_score) == 15 && m.mp_skill == 1);   /* SLAYER, 4 players, 15 kills, NORMAL */
    CHECK(menu_mp_score(0, 1) == 10 && menu_mp_score(0, 2) == 15 && menu_mp_score(0, 3) == 25 && menu_mp_score(0, 4) == 50);   /* the kills list of mp_settings.h */
    CHECK(menu_mp_score(0, menu_mp_score_default(0)) == 15 && menu_mp_score(1, menu_mp_score_default(1)) == 50);
    CHECK(menu_mp_score(MP_TYPE_CTF, menu_mp_score_default(MP_TYPE_CTF)) == 3 && menu_mp_score(MP_TYPE_KING, menu_mp_score_default(MP_TYPE_KING)) == 2 * 1800);   /* captures; minutes in ticks (OpenCE's King builder: 2 minutes) */
    CHECK(menu_mp_score(MP_TYPE_RACE, menu_mp_score_default(MP_TYPE_RACE)) == 3);   /* laps */
    CHECK(PAGE_MP != PAGE_MAIN && PAGE_MP > PAGE_DEBUG);

    /* the main menu: the cursor rests on MULTIPLAYER (no F-MP-GREY skip in the MP ELF), A opens the page */
    m.page = PAGE_MAIN; m.main_row = 0;
    tap(&m, 0);
    const int mp_row = menu_main_shown_row_of(&m, MAIN_MULTIPLAYER);
    CHECK(mp_row > 0);
    for (int k = 0; k < 16 && menu_main_id(&m, m.main_row) != MAIN_MULTIPLAYER; k++) tap(&m, INPUT_DOWN);
    CHECK(menu_main_id(&m, m.main_row) == MAIN_MULTIPLAYER);
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT);
    CHECK(m.page == PAGE_MP_HUB && m.mp_hub_row == MP_HUB_OFFLINE && m.launch_level == 0);   /* the hub, OFFLINE (BOTS) first (Gouache 11-05) */
    CHECK(MP_HUB_ROWS == 8 && MP_HUB_ONLINE == 1 && MP_HUB_FIND == 2 && MP_HUB_CONSOLE == 3 && MP_KIND_SETUP == MP_KIND_XPLAY && MP_KIND_ROWS == 3 && MP_ROWS == 12 && MP_JOIN_HOST == MP_JOIN_ROWS);
    CHECK(!menu_mp_hub_shown(MP_HUB_FIND) && !menu_mp_hub_shown(MP_HUB_CONSOLE) && menu_mp_hub_shown(MP_HUB_ONLINE) && menu_mp_hub_row_of(MP_HUB_FIND) == MP_HUB_OFFLINE);   /* F-MP-CONSOLE-LIST: FIND MATCH (the crossplay list) is shown in a crossplay image only, no faint row */
    tap(&m, INPUT_UP); CHECK(m.mp_hub_row == MP_HUB_OPTIONS);   /* wraps */
    tap(&m, INPUT_DOWN);
    {   /* OFFLINE (BOTS): SET UP MATCH with the bots live (1..7), no CROSSPLAY row, START is the match at once (no lobby, no link: menu_net_host is not even called) */
        menu_t o = m;
        o.mp_bots = 0;
        CHECK(tap(&o, INPUT_ACCEPT) == MENU_ACCEPT && o.page == PAGE_MP && o.mp_kind == MP_KIND_OFFLINE && o.mp_row == MP_ROW_TYPE && o.mp_bots == 3);
        CHECK(!menu_mp_bots_locked(&o) && !menu_mp_crossplay(&o) && menu_mp_offline(&o));
        o.mp_bots = 1; o.mp_row = MP_ROW_BOTS;
        CHECK(tap(&o, INPUT_LEFT) == MENU_MOVE && o.mp_bots == MENU_MP_BOTS_MAX && tap(&o, INPUT_RIGHT) == MENU_MOVE && o.mp_bots == 1);   /* wraps inside 1..7, never 0 */
        o.mp_row = MP_ROW_TYPE;
        tap(&o, INPUT_UP); CHECK(o.mp_row == MP_ROW_START);   /* wraps to START */
        tap(&o, INPUT_DOWN); tap(&o, INPUT_DOWN); CHECK(o.mp_row == MP_ROW_MAP);
        o.mp_row = MP_ROW_START; o.mp_net.busy = 0;
        CHECK(tap(&o, INPUT_ACCEPT) == MENU_ACCEPT && o.launch_level == 17 && o.page == PAGE_MAIN && !o.mp_start_wait);
        menu_t b = m;
        b.page = PAGE_MP; b.mp_kind = MP_KIND_OFFLINE; b.mp_row = MP_ROW_TYPE;
        CHECK(tap(&b, INPUT_BACK) == MENU_BACK && b.page == PAGE_MP_HUB && b.mp_hub_row == MP_HUB_OFFLINE);
        menu_t k = m;   /* a link kept from LOCAL (LAN): START asks it to close and waits (menu_update starts the match once it is down) */
        k.page = PAGE_MP; k.mp_kind = MP_KIND_OFFLINE; k.mp_row = MP_ROW_START; k.mp_net.busy = 1;
        CHECK(tap(&k, INPUT_ACCEPT) == MENU_ACCEPT && k.mp_start_wait == 1 && k.launch_level == 0 && k.page == PAGE_MP);
    }
    tap(&m, INPUT_DOWN); CHECK(m.mp_hub_row == MP_HUB_ONLINE);   /* PLAY ONLINE is the one online row; FIND MATCH and CONSOLE LIST are opened from its page */
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_ONLINE);
    m.mp_online_row = MP_ONLINE_GO;

    /* FIND MATCH: PC CROSSPLAY is native admission only (no MP_OPENCE here: no row, the cursor starts on JOIN and never lands on it); JOIN opens the signed list; HOST opens SET UP MATCH, whose START needs menu_net_host (not linked: nothing) */
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_KIND && m.mp_kind == MP_KIND_FIND && m.mp_kind_row == MP_KIND_JOIN);
    m.dirty = 0; m.mp_crossplay = 0;
    CHECK(tap(&m, INPUT_RIGHT) == MENU_SILENT && m.mp_crossplay == 0 && !m.dirty);
    tap(&m, INPUT_UP); CHECK(m.mp_kind_row == MP_KIND_HOST);   /* two rows, wrapping: never XPLAY */
    tap(&m, INPUT_DOWN); CHECK(m.mp_kind_row == MP_KIND_JOIN);
    tap(&m, INPUT_DOWN); CHECK(m.mp_kind_row == MP_KIND_HOST);
    tap(&m, INPUT_DOWN); CHECK(m.mp_kind_row == MP_KIND_JOIN);
    {   /* LOCAL (LAN)'s CROSSPLAY: NONE / PC on its page; a saved XBOX bit (upstream's) reads NONE and stays */
        menu_t l = m;
        l.mp_kind = MP_KIND_LAN; l.mp_kind_row = MP_KIND_XPLAY; l.mp_crossplay = MENU_XPLAY_FIND | MENU_XPLAY_LAN_XBOX;
        CHECK(menu_mp_lan_xplay(&l) == MENU_LAN_NONE);
        CHECK(tap(&l, INPUT_LEFT) == MENU_MOVE && l.mp_crossplay == (MENU_XPLAY_FIND | MENU_XPLAY_LAN_XBOX | MENU_XPLAY_LAN) && menu_mp_lan_xplay(&l) == MENU_LAN_PC);
        CHECK(tap(&l, INPUT_RIGHT) == MENU_MOVE && menu_mp_lan_xplay(&l) == MENU_LAN_NONE);
        CHECK(tap(&l, INPUT_RIGHT) == MENU_MOVE && menu_mp_lan_xplay(&l) == MENU_LAN_PC);
        l.mp_kind_row = MP_KIND_HOST;
        CHECK(tap(&l, INPUT_ACCEPT) == MENU_ACCEPT && l.page == PAGE_MP);   /* PC: HOST opens SET UP MATCH */
    }
    CHECK(m.mp_kind_row == MP_KIND_JOIN);
    {   /* the list: REFRESH and the matches, no DIRECT CONNECT row (her 2026-11-30); B back to JOIN */
        menu_t l = m;
        CHECK(tap(&l, INPUT_ACCEPT) == MENU_ACCEPT && l.page == PAGE_MP_BROWSER && l.mp_row == 0);
        tap(&l, INPUT_DOWN); CHECK(l.mp_row == 0);   /* the one row wraps onto itself */
        CHECK(tap(&l, INPUT_BACK) == MENU_BACK && l.page == PAGE_MP_KIND && l.mp_kind_row == MP_KIND_JOIN);
    }
    tap(&m, INPUT_DOWN); CHECK(m.mp_kind_row == MP_KIND_HOST && tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP);
    CHECK(!menu_mp_bots_locked(&m));   /* open matches take bots since NET_PROTO 5; START alone still waits for a guest */
    m.mp_row = MP_ROW_START;
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.page == PAGE_MP && m.launch_level == 0 && !m.load_error[0]);   /* never the match with bots */
    m.mp_row = MP_ROW_TYPE;
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_KIND && m.mp_kind_row == MP_KIND_HOST);
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_ONLINE && m.mp_online_row == MP_ONLINE_GO);
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_HUB && m.mp_hub_row == MP_HUB_ONLINE);

    /* CUSTOMISE (UI-09) from the hub: CALLSIGN the OUTPOST TAG editor, ARMOUR 18 shades wrapping (1 + row, 0 unset), GENDER the profile's until it is made, DONE / B back on the row */
    m.mp_hub_row = MP_HUB_CUSTOM;
    CHECK(MENU_MP_ARMOURS == 18 && MP_CUSTOM_ROWS == 4);
    CHECK(m.mp_armour == 0 && menu_mp_armour(&m) == 0);
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_CUSTOM && m.mp_custom_row == MP_CUSTOM_NAME);
    memset(m.mp_name, 0, sizeof(m.mp_name)); memcpy(m.mp_name, "ABCDEFGH", 8);
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.profile_edit);
    CHECK(tap(&m, INPUT_UP) == MENU_MOVE && m.mp_name[0] != 'A' && m.dirty);   /* the TAG editor on the name's own 8 cells */
    for (int k = 0; k < 7; k++) tap(&m, INPUT_RIGHT);
    CHECK(m.profile_pos == 7); tap(&m, INPUT_RIGHT); CHECK(m.profile_pos == 0);   /* wraps in 8 */
    /* #665 a keyboard types the name: letters fill and advance, a hyphen only in place 2 or 3, Backspace blanks and steps back */
    memset(m.mp_name, 0, sizeof(m.mp_name)); m.profile_pos = 0;
    menu_type(&m, '-'); CHECK(m.mp_name[0] == 0 && m.profile_pos == 0);   /* no hyphen first */
    menu_type(&m, 'A'); menu_type(&m, '-'); menu_type(&m, 'B'); menu_type(&m, '!');
    CHECK(!strcmp(m.mp_name, "A-B") && m.profile_pos == 3);
    menu_type(&m, 8); CHECK(!strcmp(m.mp_name, "A-") && m.profile_pos == 2);
    menu_type(&m, 8); CHECK(!strcmp(m.mp_name, "A") && m.profile_pos == 1);
    menu_type(&m, 8); menu_type(&m, 8); CHECK(!m.mp_name[0] && m.profile_pos == 0);   /* empty reads SPARTAN; one more does nothing */
    for (int k = 0; k < 12; k++) menu_type(&m, '7');
    CHECK(!strcmp(m.mp_name, "77777777") && m.profile_pos == 7);   /* full: stays on the last place */
    memset(m.mp_name, 0, sizeof(m.mp_name)); memcpy(m.mp_name, "ABCDEFGH", 8); m.profile_pos = 0;
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && !m.profile_edit && m.page == PAGE_MP_CUSTOM);
    tap(&m, INPUT_DOWN); CHECK(m.mp_custom_row == MP_CUSTOM_COLOUR);
    m.dirty = 0;
    CHECK(tap(&m, INPUT_LEFT) == MENU_MOVE && menu_mp_armour(&m) == MENU_MP_ARMOURS - 1 && m.mp_armour == MENU_MP_ARMOURS && m.dirty);   /* SALMON: wraps back */
    tap(&m, INPUT_RIGHT); tap(&m, INPUT_RIGHT); CHECK(menu_mp_armour(&m) == 1 && m.mp_armour == 2);   /* BLACK */
    tap(&m, INPUT_DOWN); CHECK(m.mp_custom_row == MP_CUSTOM_SEX);
    /* SEX (her rule 11-05): MULTIPLAYER's own, any time, the OUTPOST profile made or not and never touched; not set (an older save) reads the profile's */
    m.op.flags |= OPS_F_CREATED; m.op.gender = OPS_GENDER_FEMALE; m.dirty = 0;
    CHECK(m.mp_armour >> 6 == MENU_MP_SEX_UNSET && menu_mp_female(&m));
    CHECK(tap(&m, INPUT_RIGHT) == MENU_MOVE && m.mp_armour >> 6 == MENU_MP_SEX_MALE && !menu_mp_female(&m) && m.op.gender == OPS_GENDER_FEMALE && m.dirty && menu_mp_armour(&m) == 1);   /* the armour kept */
    CHECK(tap(&m, INPUT_LEFT) == MENU_MOVE && m.mp_armour >> 6 == MENU_MP_SEX_FEMALE && menu_mp_female(&m));
    m.op.gender = OPS_GENDER_MALE;
    CHECK(menu_mp_female(&m) && tap(&m, INPUT_RIGHT) == MENU_MOVE && !menu_mp_female(&m) && m.op.gender == OPS_GENDER_MALE);   /* set: the profile no longer leads */
    m.op.flags &= (uint8_t)~OPS_F_CREATED; m.mp_armour &= MENU_MP_ARMOUR_BITS;
    tap(&m, INPUT_DOWN); CHECK(m.mp_custom_row == MP_CUSTOM_DONE);
    tap(&m, INPUT_DOWN); CHECK(m.mp_custom_row == MP_CUSTOM_NAME);   /* wraps */
    tap(&m, INPUT_UP);
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_BACK && m.page == PAGE_MP_HUB && m.mp_hub_row == MP_HUB_CUSTOM);
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_CUSTOM);
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_HUB && m.mp_hub_row == MP_HUB_CUSTOM);   /* B: as DONE */

    /* LOCAL (LAN): JOIN opens JOIN BY ADDRESS (B back on JOIN), HOST opens SET UP MATCH */
    m.mp_hub_row = MP_HUB_LAN;
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_KIND && m.mp_kind == MP_KIND_LAN && !menu_mp_bots_locked(&m));
    tap(&m, INPUT_DOWN);
    /* F-DC-HOST-BBA-LIST: LOCAL (LAN)'s JOIN opens the list (REFRESH and the hosts), as FIND MATCH does */
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_BROWSER && m.mp_row == 0);
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_KIND && m.mp_kind_row == MP_KIND_JOIN);
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_BROWSER); tap(&m, INPUT_DOWN); CHECK(m.mp_row == 0);
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_KIND && m.mp_kind_row == MP_KIND_JOIN);
    tap(&m, INPUT_DOWN);
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP && m.mp_row == MP_ROW_TYPE);

    /* GAME TYPE: TEAM SLAYER takes 50, SLAYER 15 again */
    CHECK(tap(&m, INPUT_RIGHT) == MENU_MOVE); CHECK(m.mp_type == 1 && menu_mp_score(m.mp_type, m.mp_score) == 50);
    tap(&m, INPUT_LEFT); CHECK(m.mp_type == 0 && menu_mp_score(m.mp_type, m.mp_score) == 15);
    tap(&m, INPUT_LEFT); CHECK(m.mp_type == MP_TYPE_RACE);   /* wraps over the offered types (MP_TYPE_ART_READY, all seven) */
    tap(&m, INPUT_RIGHT); CHECK(m.mp_type == 0);
    /* MAP starts on BLOOD GULCH and wraps over the match maps */
    tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_MAP);
    for (int k = 0; k < MAP_MP_COUNT - MAP_MP_PACK_COUNT - MAP_MP_PC_COUNT; k++) tap(&m, INPUT_RIGHT);   /* no /cd here: Map Pack and optional PC rows are not installed and are stepped over; rows 30-33 (#594) are */
    CHECK(m.mp_map == MAP_MP_DEFAULT);
    tap(&m, INPUT_LEFT); CHECK(m.mp_map == MAP_MP_DEFAULT - 1);
    /* PC CROSSPLAY (LOCAL (LAN)'s bit, mirrored here), then BOTS: 0..6 on a network match (#532: a place stays free), wrapping */
    tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_XPLAY);
    tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_BOTS);
    for (int k = 0; k < 4; k++) tap(&m, INPUT_LEFT);
    CHECK(m.mp_bots == MENU_MP_NET_BOTS_MAX);
    tap(&m, INPUT_RIGHT); CHECK(m.mp_bots == 0);
    /* SLAYER: TEAM is skipped both ways */
    tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_SCORE);
    tap(&m, INPUT_UP); CHECK(m.mp_row == MP_ROW_BOTS);
    /* TEAM SLAYER: the cursor stops on TEAM, RED / BLUE */
    m.mp_type = 1; m.mp_score = menu_mp_score_default(1);
    tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_TEAM);
    tap(&m, INPUT_RIGHT); CHECK(m.mp_team == 1);
    tap(&m, INPUT_RIGHT); CHECK(m.mp_team == 0);
    tap(&m, INPUT_LEFT); CHECK(m.mp_team == 1);
    /* SCORE and BOT SKILL wrap */
    tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_SCORE);
    for (int k = 0, n = menu_mp_score_count(m.mp_type); k < n; k++) tap(&m, INPUT_RIGHT);
    CHECK(m.mp_score == menu_mp_score_default(1));   /* TEAM SLAYER: the 11 kills values wrap back to 50 */
    tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_SKILL);
    for (int k = 0; k < MENU_MP_SKILLS; k++) tap(&m, INPUT_RIGHT);
    CHECK(m.mp_skill == 1);
    tap(&m, INPUT_LEFT); tap(&m, INPUT_LEFT); CHECK(m.mp_skill == MENU_MP_SKILLS - 1);
    /* A on a value row does nothing; START (this test links menu.c alone: no link, menu_net_host NULL) asks for the match at once */
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.launch_level == 0);
    /* JOIN IN PROGRESS: default ON (F-NET-REJOIN), LEFT / RIGHT flips it */
    tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_LATE && m.mp_late == 1);
    CHECK(tap(&m, INPUT_RIGHT) == MENU_MOVE && m.mp_late == 0); CHECK(tap(&m, INPUT_LEFT) == MENU_MOVE && m.mp_late == 1);    /* VEHICLES (F-NET-VEH-OFF): the same choice as ITEMS > VEHICLE SET; off and back is the type's own again, GAME OPTIONS DEFAULT */
    { for (int i = 0; i < MAP_MP_COUNT; i++) if (map_mp_has_vehicles(map_mp((unsigned)(MAP_MP_FIRST + i)))) { m.mp_map = i; break; } }
    /* ALLOW MODEM (F-DC-HOST-BBA-LIST): default OFF, LEFT / RIGHT flips it; ON makes the dial-up room: VEHICLES goes faint and the cursor skips it */
    tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_MODEM && m.mp_allow_modem == 0);
    CHECK(tap(&m, INPUT_RIGHT) == MENU_MOVE && m.mp_allow_modem == 1 && menu_mp_dialup_room(&m)); CHECK(tap(&m, INPUT_LEFT) == MENU_MOVE && m.mp_allow_modem == 0 && !menu_mp_dialup_room(&m));
    tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_VEHICLES && mpo_vehicles_on(m.mp_type));
    CHECK(tap(&m, INPUT_RIGHT) == MENU_MOVE && !mpo_vehicles_on(m.mp_type) && mpo_custom_any());
    { mp_variant_t v; mpo_variant(&v, m.mp_type); CHECK(v.vehicle_set == MP_VEH_SET_NONE); }
    CHECK(tap(&m, INPUT_LEFT) == MENU_MOVE && mpo_vehicles_on(m.mp_type) && !mpo_custom_any());
    for (int t = 0; t < MP_TYPE_COUNT; t++) {   /* every type, and Oddball whose own set is none */
        mp_variant_t v, base; mp_type_variant(&base, t); const int was = mpo_vehicles_on(t);
        mpo_vehicles_flip(t); CHECK(mpo_vehicles_on(t) == !was);
        mpo_variant(&v, t); CHECK((v.vehicle_set == MP_VEH_SET_NONE) == was);
        mpo_vehicles_flip(t); CHECK(mpo_vehicles_on(t) == was); mpo_variant(&v, t); CHECK(v.vehicle_set == base.vehicle_set); CHECK(!mpo_custom_any());
    }
    /* a map without vehicles: the cursor skips the row */
    { const int keep = m.mp_map; for (int i = 0; i < MAP_MP_COUNT; i++) { if (map_mp_has_vehicles(map_mp((unsigned)(MAP_MP_FIRST + i)))) continue; m.mp_map = i; break; }
      CHECK(!map_mp_has_vehicles(map_mp((unsigned)(MAP_MP_FIRST + m.mp_map))));
      m.mp_row = MP_ROW_MODEM; tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_OPTIONS); m.mp_map = keep; m.mp_row = MP_ROW_VEHICLES; }
    /* ALLOW MODEM on: VEHICLES is faint (skipped, and a flip does nothing); a map's own choice is kept for when it is switched off */
    { const int on = mpo_vehicles_on(m.mp_type); m.mp_allow_modem = 1; m.mp_row = MP_ROW_MODEM; tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_OPTIONS);
      m.mp_row = MP_ROW_VEHICLES; CHECK(tap(&m, INPUT_RIGHT) == MENU_SILENT && mpo_vehicles_on(m.mp_type) == on); m.mp_allow_modem = 0; m.mp_row = MP_ROW_VEHICLES; }
    /* a phone line hosts: Slayer to 10, no bots, no ALLOW MODEM row, GAME TYPE / SCORE locked (the rows read faint, LEFT / RIGHT do nothing) */
    { menu_t h = m; h.mp_kind = MP_KIND_LAN; h.mp_net.link = NET_LINK_MODEM; h.mp_type = MP_TYPE_CTF; h.mp_bots = 5; h.mp_row = MP_ROW_TYPE; h.mp_allow_modem = 1;
      CHECK(menu_mp_modem_host(&h) && menu_mp_dialup_room(&h) && menu_mp_bots_locked(&h));
      tap(&h, INPUT_UP); CHECK(h.mp_type == MP_TYPE_SLAYER && mp_type_score_value(h.mp_type, h.mp_score) == MP_MODEM_HOST_SCORE);   /* forced the frame the page is read */
      h.mp_row = MP_ROW_TYPE; CHECK(tap(&h, INPUT_RIGHT) == MENU_SILENT && h.mp_type == MP_TYPE_SLAYER);
      h.mp_row = MP_ROW_SCORE; CHECK(tap(&h, INPUT_RIGHT) == MENU_SILENT && mp_type_score_value(h.mp_type, h.mp_score) == MP_MODEM_HOST_SCORE);
      h.mp_row = MP_ROW_LATE; tap(&h, INPUT_DOWN); CHECK(h.mp_row != MP_ROW_MODEM);   /* the row is not for a phone line */
      menu_t o = m; o.mp_kind = MP_KIND_OFFLINE; o.mp_net.link = NET_LINK_MODEM; o.mp_allow_modem = 1; CHECK(!menu_mp_modem_host(&o) && !menu_mp_dialup_room(&o) && !menu_mp_bots_locked(&o)); }   /* OFFLINE (BOTS) never reads the line */
    tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_OPTIONS);
    tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_START);
    tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_TYPE); tap(&m, INPUT_UP); CHECK(m.mp_row == MP_ROW_START);   /* wraps */
    CHECK(tap(&m, INPUT_RIGHT) == MENU_SILENT);
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.launch_level == 17);
    m.launch_level = 0;
    m.page = PAGE_MP;

    /* PC CROSSPLAY ON (LOCAL (LAN)): bots 0 and locked (the saved count kept), the Halo 2 arenas skipped; a set arena: START does nothing */
    CHECK(MAP_MP_COUNT > 1 && menu_mp_map_shared(MAP_MP_DEFAULT));
    int arena = -1;
    for (int i = 0; i < MAP_MP_COUNT; i++) if (!menu_mp_map_shared(i)) { arena = i; break; }
    CHECK(arena >= 0);   /* map.c mp_maps: midship, lockout ... on CE folders */
    m.mp_row = MP_ROW_XPLAY; m.mp_bots = 5; m.mp_crossplay = 0;
    CHECK(tap(&m, INPUT_RIGHT) == MENU_MOVE && m.mp_crossplay == MENU_XPLAY_LAN && menu_mp_crossplay(&m) && menu_mp_bots_locked(&m));
    m.mp_row = MP_ROW_XPLAY;
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_MOVE && m.mp_crossplay == 0 && menu_mp_lan_xplay(&m) == MENU_LAN_NONE);   /* PC -> NONE */
    CHECK(tap(&m, INPUT_LEFT) == MENU_MOVE && m.mp_crossplay == MENU_XPLAY_LAN);   /* back: PC */
    m.mp_crossplay |= MENU_XPLAY_FIND;
    CHECK(tap(&m, INPUT_RIGHT) == MENU_MOVE && m.mp_crossplay == MENU_XPLAY_FIND);   /* FIND MATCH's own bit untouched */
    m.mp_crossplay = MENU_XPLAY_LAN;
    m.mp_row = MP_ROW_BOTS;
    CHECK(tap(&m, INPUT_RIGHT) == MENU_SILENT && m.mp_bots == 5);
    m.mp_row = MP_ROW_SKILL;
    CHECK(tap(&m, INPUT_RIGHT) == MENU_SILENT);
    m.mp_row = MP_ROW_MAP;
    for (int k = 0; k < 2 * MAP_MP_COUNT; k++) { tap(&m, INPUT_RIGHT); CHECK(menu_mp_map_shared(m.mp_map)); }
    m.mp_map = arena; m.mp_row = MP_ROW_START;
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.launch_level == 0);
    m.mp_row = MP_ROW_MAP; tap(&m, INPUT_RIGHT); CHECK(menu_mp_map_shared(m.mp_map));   /* the next step leaves it */
    m.mp_crossplay = 0; m.mp_map = MAP_MP_DEFAULT - 1;
    CHECK(!menu_mp_bots_locked(&m) && m.mp_bots == 5);
    m.mp_bots = 0;

    /* B: SET UP MATCH -> LOCAL (LAN) on HOST -> the hub on LOCAL (LAN) -> MAIN; the choices kept for the session */
    m.mp_row = MP_ROW_START;
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_KIND && m.mp_kind_row == MP_KIND_HOST);
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_HUB && m.mp_hub_row == MP_HUB_LAN);
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MAIN);
    CHECK(m.mp_type == 1 && m.mp_team == 1 && m.mp_score == menu_mp_score_default(1) && m.mp_skill == MENU_MP_SKILLS - 1 && m.mp_map == MAP_MP_DEFAULT - 1);

    /* HEAD-TO-HEAD (IP): ADDRESS, PORT, JOIN, HOST (four rows); HOST opens SET UP MATCH with no PC CROSSPLAY row; B back on HOST, then the hub */
    m.page = PAGE_MP_HUB; m.mp_hub_row = MP_HUB_H2H;
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_JOIN && m.mp_kind == MP_KIND_H2H && menu_mp_join_rows(&m) == MP_JOIN_ROWS + 1);
    tap(&m, INPUT_UP); CHECK(m.mp_join_row == MP_JOIN_HOST);
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP && m.mp_row == MP_ROW_TYPE);
    m.mp_crossplay = MENU_XPLAY_LAN | MENU_XPLAY_FIND; CHECK(!menu_mp_crossplay(&m) && !menu_mp_bots_locked(&m)); m.mp_crossplay = 0;
    tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN); CHECK(m.mp_row == MP_ROW_BOTS);   /* MAP, then BOTS: no PC CROSSPLAY */
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_JOIN && m.mp_join_row == MP_JOIN_HOST);
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_HUB && m.mp_hub_row == MP_HUB_H2H);

    /* GAME OPTIONS (UI-12): the hub, PLAYERS, the faint rows, the mirrors, RESTORE, B; the choices reach the variant */
    m.page = PAGE_MP_HUB; m.mp_hub_row = MP_HUB_OPTIONS;   /* from the hub, B goes back to the hub */
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_OPT && m.mp_opt_row == MPO_HUB_MODE && !m.mp_opt_back);
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_HUB && m.mp_hub_row == MP_HUB_OPTIONS);
    m.page = PAGE_MP; m.mp_kind = MP_KIND_LAN; m.mp_row = MP_ROW_OPTIONS; m.mp_type = 0; m.mp_score = 1;
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_OPT && m.mp_opt_row == MPO_HUB_MODE && !mpo_custom_any());
    tap(&m, INPUT_DOWN); CHECK(m.mp_opt_row == MPO_HUB_PLAYERS);
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_OPTP && m.mp_opt_page == MPO_PAGE_PLAYERS && m.mp_opt_sub == 0);   /* LIVES */
    tap(&m, INPUT_RIGHT);   /* INFINITE -> 1 */
    { mp_variant_t v; mpo_variant(&v, 0); CHECK(v.lives == 1 && mpo_custom_any() && mpo_page_custom(MP_MODE_SLAYER, MPO_PAGE_PLAYERS)); }
    tap(&m, INPUT_LEFT); CHECK(!mpo_custom_any());   /* back on the type's own value: DEFAULT again */
    tap(&m, INPUT_DOWN); tap(&m, INPUT_RIGHT);       /* HEALTH 100 -> 150 % */
    { mp_variant_t v; mpo_variant(&v, 0); CHECK(v.health > 1.49f && v.health < 1.51f); }
    tap(&m, INPUT_DOWN); CHECK(m.mp_opt_sub == 3);   /* SHIELDS is faint (no engine read): the cursor skips it */
    tap(&m, INPUT_RIGHT);
    { mp_variant_t v; mpo_variant(&v, 0); CHECK(v.respawn_time == 150); }
    tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN); CHECK(m.mp_opt_sub == 7);   /* GROWTH, ODD MAN OUT, (INVISIBLE skipped) SUICIDE */
    tap(&m, INPUT_DOWN); CHECK(m.mp_opt_sub == 8);   /* RESTORE DEFAULTS */
    CHECK(tap(&m, INPUT_RIGHT) == MENU_SILENT);
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && !mpo_custom_any());
    tap(&m, INPUT_DOWN); CHECK(m.mp_opt_sub == 0);   /* wraps */
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_OPT && m.mp_opt_row == MPO_HUB_PLAYERS);
    /* the mode page: KILLS TO WIN and TEAM PLAY are the first page's SCORE and GAME TYPE */
    m.mp_opt_row = MPO_HUB_MODE; tap(&m, INPUT_ACCEPT);
    CHECK(m.page == PAGE_MP_OPTP && m.mp_opt_page == MPO_PAGE_MODE);
    tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN); CHECK(m.mp_opt_sub == 3);   /* DEATH BONUS, KILL PENALTY, (KILL IN ORDER skipped) KILLS TO WIN */
    tap(&m, INPUT_RIGHT); CHECK(m.mp_score == 2);
    tap(&m, INPUT_DOWN); tap(&m, INPUT_RIGHT); CHECK(m.mp_type == 1 && m.mp_score == menu_mp_score_default(1));
    tap(&m, INPUT_UP); tap(&m, INPUT_UP); tap(&m, INPUT_RIGHT);   /* KILL PENALTY */
    { mp_variant_t v; mpo_variant(&v, 1); CHECK(v.no_kill_penalty); menu_mp_opt_apply(&v); }
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP && m.mp_row == MP_ROW_OPTIONS);
    mpo_restore_all(); m.mp_type = 0; m.mp_score = 1;
    /* every game type: the base of a row is the type's own variant (IRON CTF: 200 % health stays the default, the store stays 0), a step and back leaves it 0 */
    { mp_variant_t iron; mp_variant_preset(&iron, MP_PRESET_IRON_CTF); CHECK(mp_setting_get(&iron, MP_SET_HEALTH) == 3 && iron.health > 1.99f); }
    for (int t = 0; t < MP_TYPE_COUNT; t++) {
        mp_variant_t base, cur;
        mpo_restore_all(); m.mp_type = t; m.mp_score = menu_mp_score_default(t);
        mp_type_variant(&base, t); mpo_variant(&cur, t);
        CHECK(!mpo_custom_any() && cur.health == base.health && cur.score_to_win == base.score_to_win);
        CHECK(base.force_team_spawns == (t == MP_TYPE_TEAM_SLAYER) && cur.force_team_spawns == base.force_team_spawns);   /* #98 DEPARTURE: Team Slayer only, the menu keeps it */
        m.page = PAGE_MP_OPT; m.mp_opt_row = MPO_HUB_MODE; tap(&m, INPUT_ACCEPT);
        CHECK(m.page == PAGE_MP_OPTP && m.mp_opt_page == MPO_PAGE_MODE && mpo_page_custom(mpo_mode(t), MPO_PAGE_MODE) == 0);
        m.page = PAGE_MP_OPTP; m.mp_opt_page = MPO_PAGE_PLAYERS; m.mp_opt_sub = 1;   /* HEALTH */
        tap(&m, INPUT_RIGHT); CHECK(mpo_custom_any()); mpo_variant(&cur, t); CHECK(cur.health != base.health);
        tap(&m, INPUT_LEFT); CHECK(!mpo_custom_any());
        m.page = PAGE_MP_OPT; m.mp_opt_row = MPO_HUB_RESTORE; tap(&m, INPUT_ACCEPT); CHECK(!mpo_custom_any());
    }
    { /* ODDBALL: the JUGGERNAUT ball type counts points: the score word loses MIN, the unit follows, the number is kept */
        char w[16];
        mpo_restore_all(); mpo_score_word(MP_TYPE_ODDBALL, 1, w, sizeof(w)); CHECK(strstr(w, "MIN") && !mpo_score_points(MP_TYPE_ODDBALL));
        mpo_step(MP_TYPE_ODDBALL, MP_SET_BALL_TYPE, 1); mpo_step(MP_TYPE_ODDBALL, MP_SET_BALL_TYPE, 1);   /* NORMAL -> REVERSE TAG -> JUGGERNAUT */
        mpo_score_word(MP_TYPE_ODDBALL, 1, w, sizeof(w)); CHECK(mpo_score_points(MP_TYPE_ODDBALL) && !strstr(w, "MIN") && !strcmp(mpo_score_unit(MP_TYPE_ODDBALL), "Points"));
        mpo_restore_all();
    }
    { uint8_t ids[MPO_MAX_ROWS]; CHECK(mpo_page_rows(MP_MODE_ODDBALL, MPO_PAGE_MODE, ids) == 8 && mpo_page_rows(MP_MODE_CTF, MPO_PAGE_MODE, ids) == 5); }
    m.mp_type = MP_TYPE_SLAYER; m.mp_score = menu_mp_score_default(MP_TYPE_SLAYER); mpo_restore_all();
    /* the faint pages: ITEMS and INDICATORS have no live row, DREAMCAST rows are VIDEO's (one stored value) */
    m.page = PAGE_MP_OPT; m.mp_opt_row = MPO_HUB_ITEMS; tap(&m, INPUT_ACCEPT);
    CHECK(m.page == PAGE_MP_OPTP && m.mp_opt_sub == 4);   /* only RESTORE DEFAULTS */
    tap(&m, INPUT_BACK);
    m.mp_opt_row = MPO_HUB_DREAMCAST; tap(&m, INPUT_ACCEPT);
    CHECK(m.page == PAGE_MP_OPTP && m.mp_opt_page == MPO_PAGE_DREAMCAST && m.mp_opt_sub == 0);
    { const int far_before = m.video.far_props; for (int k = 0; k < 6; k++) { int d0 = m.video.object_distance, p0 = m.video.particles; (void)d0; (void)p0; tap(&m, INPUT_DOWN); }
      CHECK(m.mp_opt_sub < MPO_DC_ROWS && m.video.far_props == far_before && m.page == PAGE_MP_OPTP); }
    m.mp_opt_sub = 4;   /* PARTICLES: #354, a match ignores it: the row is dim and inert, the saved value stays */
    { const int p0 = m.video.particles; tap(&m, INPUT_RIGHT); CHECK(m.video.particles == p0 && m.page == PAGE_MP_OPTP && m.mp_opt_sub == 4); }
    m.mp_opt_sub = 5;   /* VEHICLE PARTICLES: the same */
    { const int v0 = m.video.vehicle_particles; tap(&m, INPUT_RIGHT); CHECK(m.video.vehicle_particles == v0 && m.page == PAGE_MP_OPTP && m.mp_opt_sub == 5); }
    CHECK(menu_fx_row_forced(VROW_PARTICLES) && menu_fx_row_forced(VROW_VEHICLE_PARTICLES) && !menu_fx_row_forced(VROW_OBJECT_DETAIL) && !menu_fx_row_forced(VROW_CAMPAIGN_FOV));   /* the lights and FIELD OF VIEW stay live */
    mpo_restore_all(); m.page = PAGE_MP; m.mp_row = MP_ROW_START;

    /* F15.exec R1: the campaign half runs in the campaign ELF: CAMPAIGN and OUTPOST ask main.c for the hop back (launch 19, HALO.BIN) */
    m.page = PAGE_MAIN; m.launch_level = 0;
    m.main_row = menu_main_shown_row_of(&m, MAIN_CAMPAIGN);
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.launch_level == 19 && m.page == PAGE_MAIN);
    m.launch_level = 0;
    if (FIREFIGHT_MODE) {
        m.main_row = menu_main_shown_row_of(&m, MAIN_FIREFIGHT);
        CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.launch_level == 19 && m.page == PAGE_MAIN);
        m.launch_level = 0;
    }

    /* a running campaign hides the row */
    static menu_t c;
    menu_init(&c);
    c.campaign_active = 1; c.page = PAGE_MAIN;
    tap(&c, 0);
    CHECK(menu_main_shown_row_of(&c, MAIN_MULTIPLAYER) == -1);

    /* a match's pause (her b3 notes 6 + 7, menu.h MP_PAUSE_*): CARNAGE REPORT / RESUME GAME / SETTINGS / QUIT MATCH, wrapping; no checkpoint, level restart or main menu */
    static menu_t p;
    menu_init(&p);
    p.page = PAGE_PAUSE; p.pause_row = MP_PAUSE_RESUME; p.mp_pause = 1; p.campaign_active = 1; p.launch_level = 0;
    CHECK(MP_PAUSE_CARNAGE == 0 && MP_PAUSE_ROWS == 4);   /* the report is the first row (her note 6) */
    tap(&p, INPUT_UP); CHECK(p.pause_row == MP_PAUSE_CARNAGE);
    CHECK(tap(&p, INPUT_ACCEPT) == MENU_ACCEPT && p.launch_level == MP_PAUSE_LAUNCH_CARNAGE && p.page == PAGE_PAUSE);   /* level.c opens the report */
    p.launch_level = 0;
    tap(&p, INPUT_UP); CHECK(p.pause_row == MP_PAUSE_QUIT);
    tap(&p, INPUT_DOWN); CHECK(p.pause_row == MP_PAUSE_CARNAGE);
    tap(&p, INPUT_DOWN); CHECK(p.pause_row == MP_PAUSE_RESUME);
    CHECK(tap(&p, INPUT_ACCEPT) == MENU_ACCEPT && p.launch_level == 2);   /* RESUME */
    p.launch_level = 0;
    tap(&p, INPUT_DOWN); CHECK(p.pause_row == MP_PAUSE_SETTINGS);
    CHECK(tap(&p, INPUT_ACCEPT) == MENU_ACCEPT && p.page == PAGE_SETTINGS && p.launch_level == 0);
    CHECK(tap(&p, INPUT_BACK) == MENU_BACK && p.page == PAGE_PAUSE);   /* SETTINGS goes back to the match's pause */
    p.pause_row = MP_PAUSE_SETTINGS;
    tap(&p, INPUT_DOWN); CHECK(p.pause_row == MP_PAUSE_QUIT);
    CHECK(tap(&p, INPUT_ACCEPT) == MENU_ACCEPT && p.launch_level == 4);   /* QUIT MATCH */
    p.launch_level = 0;
    CHECK(tap(&p, INPUT_BACK) == MENU_ACCEPT && p.launch_level == 2);   /* B resumes */
    for (int k = 0; k < 8; k++) { tap(&p, INPUT_DOWN); CHECK(p.pause_row >= 0 && p.pause_row < MP_PAUSE_ROWS); }
    /* the campaign pause in the MP ELF is unchanged: 6 rows (#135) */
    p.mp_pause = 0; p.pause_row = 0; p.page = PAGE_PAUSE;
    tap(&p, INPUT_UP); CHECK(p.pause_row == PAUSE_ROWS - 1);

    {   /* F15.exec landing: exec_hop stores the MAIN row chosen (hop_rec_store), the new main() takes it and presses A on that row, no PRESS START (exec_hop.h) */
        volatile uint32_t r[2] = { 0, 0 };
        CHECK(hop_rec_take(r) == -1);   /* a cold boot */
        hop_rec_store(r, MAIN_MULTIPLAYER);
        CHECK(hop_rec_take(r) == MAIN_MULTIPLAYER && hop_rec_take(r) == -1);   /* taken once, then cleared */
        hop_rec_store(r, MAIN_FIREFIGHT);
        r[1] ^= 1u; CHECK(hop_rec_take(r) == -1);   /* a broken record */
        CHECK(menu_main_row_of(-1) == -1);   /* main.c: no record, no landing */
        menu_t h;
        menu_init(&h);
        h.page = PAGE_MAIN; h.main_row = menu_main_row_of(MAIN_MULTIPLAYER);   /* as main.c: menu_init left previous 0 */
        CHECK(h.main_row >= 0);
        menu_update(&h, INPUT_ACCEPT, 0);
        CHECK(h.page == PAGE_MP_HUB && h.launch_level == 0);   /* the MP ELF lands on its MULTIPLAYER hub */
        tap(&h, INPUT_BACK); CHECK(h.page == PAGE_MAIN);   /* B: the MAIN panel, CAMPAIGN and FIREFIGHT there */
        menu_init(&h);
        h.page = PAGE_MAIN; h.main_row = menu_main_row_of(MAIN_CAMPAIGN);
        menu_update(&h, INPUT_ACCEPT, 0);
        CHECK(h.launch_level == 19);   /* CAMPAIGN in the MP ELF hops back with the record */
    }

    {   /* her order 2026-11-05 (F-MP-DEBUG-OFF): a match shows debug INFORMATION only. In the MP ELF the DEBUG / COMPARE / TOOLS rows that are not information are greyed and inert
         * (menu_dbg_row_locked); DEBUG INFO, SERIAL LOG, UPFAILS, MEMORY LOG, LOG ON SCREEN and KEEP TAG NAMES still work. */
        static menu_t d;
        int locked_rows = 0, info_rows = 0;
        const unsigned cheats = MENU_DBG_GOD | MENU_DBG_FREEZE | MENU_DBG_VIS_OFF | MENU_DBG_LIFT_OFF | MENU_DBG_PERCEPTION | MENU_DBG_BOULDER_HULLS | MENU_DBG_REJECT_OFF | MENU_DBG_KEEP_ON |
                                MENU_DBG_HIDE_OFF | MENU_DBG_QUADS_OFF | MENU_DBG_ROCKS_OFF | MENU_DBG_BALANCED_OFF | MENU_DBG_SPHERE_OFF;
        CHECK((MENU_DBG_INFO | MENU_DBG_CHEAT) == MENU_DBG_ALL && (MENU_DBG_INFO & MENU_DBG_CHEAT) == 0 && MENU_DBG_INFO == (MENU_DBG_MEMLOG | MENU_DBG_LOGSCREEN | MENU_DBG_KEEPNAMES));
        CHECK(MENU_DBG_CHEAT == cheats);
        menu_init(&d);
        menu_dev_image = 1;
        menu_debug_give = 0; menu_debug_teleport = -1; menu_debug_clusters = 5; menu_debug_pick = 2;
        for (int tab = VIDEO_TABS; tab < VIDEO_TABS_ALL; tab++)
            for (int r = 0; r < video_tab_row_count[tab]; r++) {
                const video_row_id_t id = video_tab_rows[tab][r];
                const int info = id == VROW_DEBUG_INFO || id == VROW_DEBUG_LOGSCREEN || id == VROW_DEBUG_MEMLOG || id == VROW_DEBUG_SERIAL || id == VROW_DEBUG_UPFAILS || id == VROW_DEBUG_KEEPNAMES;
                const video_t before = d.video;
                const int info_before = d.debug_info;
                d.page = PAGE_DEBUG; d.video_tab = tab; d.video_row = r;
                CHECK(menu_dbg_row_locked(id) == !info);   /* the CONTROLLERS rows (#442) are read only and greyed like the other non information rows */
                const menu_sound_t s = tap(&d, INPUT_ACCEPT);
                if (info) {
                    info_rows++;
                    CHECK(s == MENU_ACCEPT);
                    CHECK(memcmp(&before, &d.video, sizeof before) != 0 || d.debug_info != info_before);   /* an information row still changes */
                } else {
                    locked_rows++;
                    CHECK(s == MENU_SILENT && memcmp(&before, &d.video, sizeof before) == 0 && menu_debug_give == 0 && menu_debug_teleport == -1);
                    d.page = PAGE_DEBUG; d.video_tab = tab; d.video_row = r;
                    CHECK(tap(&d, INPUT_RIGHT) == MENU_SILENT && memcmp(&before, &d.video, sizeof before) == 0 && menu_debug_pick == 2);
                }
            }
        CHECK(info_rows == 6 && locked_rows == 36);   /* INFO tab 6 (FORCE RAM LADDER locked), RENDER 2, COMPARE 8, TOOLS 8, AI 9 (#441: MOVE HZ, DETOUR MEMO, UNREACHABLE, INFECTION SWARM, DETOUR BUDGET, SKIP ASYNC, BSP CHUNKS (F-BSP-CHUNKS, reachable since the count 6 -> 7), AI FAST COLL (1a128a4b) and AI HENS EYES (a0f7fda6), count 7 -> 9; CONTROLLERS 6 read only, #442), SKULLS 2 (the Grunt party and ALL SKULLS are campaign only: greyed in a match; ALL SKULLS reachable since the SKULLS count 1 -> 2, #473 P3b) */
        CHECK(menu_dbg_row_locked(VROW_QUALITY) == 0 && menu_dbg_row_locked(VROW_FLASHLIGHT) == 0 && menu_dbg_row_locked(VROW_WEAPON_SHAKE) == 0);
        menu_dev_image = 0; menu_debug_clusters = 0; menu_debug_pick = 0;
    }

    CHECK(mp_type_on_map(MP_TYPE_KING, 12) && mp_type_on_map(MP_TYPE_KING, 13) && mp_type_on_map(MP_TYPE_CTF, 14) && mp_type_on_map(MP_TYPE_ODDBALL, 15) && !mp_type_on_map(MP_TYPE_RACE, 15));   /* F-MP-H2-MODES: 0 race rows */
    CHECK(mp_type_on_map(MP_TYPE_SLAYER, 15) && mp_type_on_map(MP_TYPE_TEAM_SLAYER, 13));
    printf("mp_menu: %d failures\n", failures);
    return failures != 0;
}
