/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Her 2026-12-03: the guest lobby names the room joined (the list row, the LAN beacon's callsign, a.b.c.d:port). The name comes from the host or a list:
 * printable ASCII only (the menu font has nothing else), 32 characters at most. A pick is taken by the join that follows (refused or not: the next join
 * never inherits it); the room is named only once that join really starts; leaving, or no live lobby, shows none. menu_net.c is the caller. */
#ifndef DCE_MENU_ROOM_H
#define DCE_MENU_ROOM_H
#include <stddef.h>

#define MENU_ROOM_LEN 32u
typedef struct { char pick[MENU_ROOM_LEN + 1u], name[MENU_ROOM_LEN + 1u]; } menu_room_t;   /* 66 B */

static inline void menu_room_copy(char *dst, const char *src) {
    size_t n = 0;
    while (src && n < MENU_ROOM_LEN && src[n]) {   /* the length first: a 32 B source with no end is never read past */
        const unsigned char c = (unsigned char)src[n]; dst[n] = c >= 0x20u && c < 0x7fu ? (char)c : '?'; n++; }
    dst[n] = 0;
}
static inline void menu_room_pick(menu_room_t *r, const char *name) { menu_room_copy(r->pick, name); }       /* a row picked on a list */
static inline void menu_room_take(menu_room_t *r, char *out) { menu_room_copy(out, r->pick); r->pick[0] = 0; }   /* the join that follows takes the pick */
static inline void menu_room_started(menu_room_t *r, const char *name) { menu_room_copy(r->name, name); }   /* the join really started */
static inline void menu_room_leave(menu_room_t *r) { r->pick[0] = r->name[0] = 0; }
static inline const char *menu_room_shown(const menu_room_t *r, int live) { return live && r->name[0] ? r->name : NULL; }
#endif
