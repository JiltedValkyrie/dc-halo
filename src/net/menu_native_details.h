/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* #489: whether the joined lobby shows the host's game (map, game type, score). The map and rules are the host's settings
 * alone: a roster still settling (BAD_ROSTER: our player not in the host's list yet, b32 players=1) keeps them on screen.
 * Only a map or rules the content check refused hides them. profile = -opence_content_profile() result (opence_lobby.c). */
#ifndef DCE_MENU_NATIVE_DETAILS_H
#define DCE_MENU_NATIVE_DETAILS_H
#include "opence_content.h"
#include "crossplay_catalog.h"

static inline int menu_native_details_shown(int map, int profile) {
    return map >= 0 && (profile == -OPENCE_CONTENT_OK || profile == -OPENCE_CONTENT_MISSING_CAPABILITY ||
                        profile == -OPENCE_CONTENT_BAD_ROSTER);
}
/* the lobby's "waiting for a player" reason (MENU_NATIVE_WAIT_PLAYER): the roster alone, never a bad session state (that one draws no host game) */
static inline int menu_native_waits_player(int profile) { return profile == -OPENCE_CONTENT_BAD_ROSTER; }
/* her words 2026-12-03, Gouache's look: the lobby's host tag from the list's hosting field (Delta list.md: official = Chupathingy's [C] servers, a dedicated server too;
 * dedicated; player). None or a word the list does not define: no tag, never a guess. */
enum { MENU_HOST_TAG_NONE, MENU_HOST_TAG_DEDICATED, MENU_HOST_TAG_PLAYER };   /* menu_draw.c lobby_begin: DEDICATED SERVER / PLAYER HOSTED */
static inline int menu_native_host_tag(unsigned hosting) {
    return hosting == CP_HOST_OFFICIAL || hosting == CP_HOST_DEDICATED ? MENU_HOST_TAG_DEDICATED : hosting == CP_HOST_PLAYER ? MENU_HOST_TAG_PLAYER : MENU_HOST_TAG_NONE;
}
/* C7: the lobby's "Game starts in n seconds." n = the host's packet 7 seconds (network_client_message_handler.c pregame_countdown, int16, -1 none),
 * shown only while it is above 0 and heard in the last 2 s: the host sends about every 1 s, a pause sends NONE (-1, clears at once; Chupathingy
 * network_server_manager.c:4439-4470) and a stop sends nothing (:5017-5019), so an old number clears itself. Our adaptation, display only, no wire change. Unsigned age: wrap safe. */
#define MENU_NATIVE_COUNTDOWN_STALE_MS 2000u
static inline uint8_t menu_native_starts_in(int cd, uint32_t seen, uint32_t now) {
    if (cd <= 0 || now - seen > MENU_NATIVE_COUNTDOWN_STALE_MS) return 0;
    return cd > 255 ? 255 : (uint8_t)cd;
}
#endif
