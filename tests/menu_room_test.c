/* src/net/menu_room.h: the lobby's room name (her 2026-12-03). Run: python3 -m unittest tests.test_lobby_room_name */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "net/menu_room.h"

int main(void) {
    menu_room_t r; memset(&r, 0, sizeof r);
    char pick[MENU_ROOM_LEN + 1u];
    /* a pick, then a refused join: the join took the pick, never named the room; the next join (a game link, no pick) inherits nothing */
    menu_room_pick(&r, "Blood Gulch 24/7");
    menu_room_take(&r, pick);
    assert(!strcmp(pick, "Blood Gulch 24/7") && !r.pick[0]);
    assert(!menu_room_shown(&r, 1));
    menu_room_take(&r, pick);
    assert(!pick[0]);
    /* set after the join really starts, shown only while a lobby is live */
    menu_room_pick(&r, "Sidewinder CTF");
    menu_room_take(&r, pick);
    menu_room_started(&r, pick);
    assert(!strcmp(menu_room_shown(&r, 1), "Sidewinder CTF"));
    assert(!menu_room_shown(&r, 0));   /* closed or failed: none */
    /* a refused second pick while that lobby runs never renames it */
    menu_room_pick(&r, "Other room");
    menu_room_take(&r, pick);
    assert(!strcmp(menu_room_shown(&r, 1), "Sidewinder CTF"));
    /* leaving forgets it */
    menu_room_leave(&r);
    assert(!menu_room_shown(&r, 1));
    /* host text: 32 characters at most, printable ASCII only */
    menu_room_started(&r, "0123456789012345678901234567890123456789");
    assert(strlen(r.name) == MENU_ROOM_LEN && !strncmp(r.name, "01234567890123456789012345678901", MENU_ROOM_LEN));
    menu_room_started(&r, "caf\xc3\xa9\t\"x\"\x7f");
    assert(!strcmp(r.name, "caf??\?\"x\"?"));
    menu_room_started(&r, NULL);
    assert(!r.name[0] && !menu_room_shown(&r, 1));
    puts("menu_room: PASS");
    return 0;
}
