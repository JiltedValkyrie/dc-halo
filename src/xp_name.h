/* The Dreamcast mark in a crossplay player name (her idea 2026-11-19; Gouache's and Parity's spec). Halo: DCE DEPARTURE, a naming convention only: no wire field changes.
 * A PC host's game carries no SEX and no platform for a player (OpenCE struct network_player: name, colour index, icon, machine, controller, team), so a Dreamcast says both in
 * the one field every host relays as it is, the 11-character name: it ends in exactly "(F)" or "(M)", upper case, no space before it. Sent on the native / crossplay path only
 * (menu_net.c); a Dreamcast-to-Dreamcast match keeps the roster's colour byte (net_roster.h). Reading (level.c, menu_net.c): a remote name with that exact ending is a Dreamcast
 * player of that sex; any other name is not one (never guessed) and draws the male body. On every Dreamcast screen the ending is cut off the name; the match list and the
 * carnage report draw "DC" after it instead. A PC or Xbox player sees the ending as part of the name. A PC player whose own name ends that way reads as a Dreamcast: accepted.
 * Plain C, no KOS: host tested by tests/xp_name_test.c. */
#ifndef DCE_XP_NAME_H
#define DCE_XP_NAME_H
#include <stddef.h>
#include <string.h>
#include "dce_mem.h"

#define XP_NAME_MAX 11u        /* OpenCE's network player name: 11 characters and a NUL (players.c:1249-1250) */
#define XP_NAME_TAG_LEN 3u     /* "(F)" / "(M)" */
#define XP_NAME_OWN_MAX (XP_NAME_MAX - XP_NAME_TAG_LEN)   /* 8: the CUSTOMISE name's own limit (menu.h MENU_MP_NAME_LEN) */
enum { XP_NAME_NONE, XP_NAME_MALE, XP_NAME_FEMALE };
/* The mark a Dreamcast player's row shows after the name, on the lobby match list and the carnage / scoreboard report only, this console's own row too; never in the kill feed
 * or over a head (Gouache + 2026-11-19): the letters, one space after the name, 70 % of the row's type, 70 % light grey, neutral on a team wash, no box. */
#define MP_DC_MARK "DC"
#define MP_DC_MARK_PCT 70
#define MP_DC_MARK_ARGB 0xffb3b3b3u

/* The ending of `name`: XP_NAME_FEMALE for an exact trailing "(F)", XP_NAME_MALE for "(M)", else XP_NAME_NONE. A name that is nothing but the ending has none (it stays a name). */
static inline int xp_name_tag(const char *name) {
    const size_t n = name ? strlen(name) : 0;
    if (n <= XP_NAME_TAG_LEN || name[n - 3] != '(' || name[n - 1] != ')') return XP_NAME_NONE;
    return name[n - 2] == 'F' ? XP_NAME_FEMALE : name[n - 2] == 'M' ? XP_NAME_MALE : XP_NAME_NONE;
}
/* Cuts the ending off `name` in place and returns what it was (XP_NAME_*); a name without one is untouched. */
static inline int xp_name_strip(char *name) {
    const int tag = xp_name_tag(name);
    if (tag != XP_NAME_NONE) name[strlen(name) - XP_NAME_TAG_LEN] = 0;
    return tag;
}
/* The name this console sends: at most XP_NAME_OWN_MAX characters of `name`, then the ending. '|' (it splits Chupathingy's roster field 'team:name|team:name'; OpenCE's
 * player_name_clean drops it too) and ':' are left out; '(' and ')' are kept as they are. out: XP_NAME_MAX + 1 bytes. An empty name becomes SPARTAN, as the caller's default. */
static inline void xp_name_make(char out[XP_NAME_MAX + 1u], const char *name, int female) {
    size_t n = 0;
    for (const char *c = name ? name : ""; *c && n < XP_NAME_OWN_MAX; c++)
        if (*c != '|' && *c != ':' && (unsigned char)*c >= 32u && (unsigned char)*c <= 126u) out[n++] = *c;
    if (!n) { dce_memcpy(out, "SPARTAN", 7); n = 7; }
    out[n++] = '('; out[n++] = female ? 'F' : 'M'; out[n++] = ')';
    out[n] = 0;
}
#endif
