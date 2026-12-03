/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Why a host refused our join, as the JOIN page names it (F-MP-JOIN-REASONS-L8).
 * Codes 0..6: Chupathingy source/networking/network_game_protocol.h (0 version too old, 1 too new, 2 bad join token, 3 bad password, 4 game is full,
 * 5 game is closed, 6 blacklisted machine; 7 is a name refused). Codes 8..13: an OpenCE dedicated server of network version 40 / 41, port/linux/game/
 * network_client_manager.c network_game_client_opence_refusal (8, 9 VPN; 10, 11, 12 Discord link; 13 address full). The sentences are
 * port/linux/include/halo_join_reasons.h JOIN_REASON_* (read at pin 93e5a61c; the Discord sentence there ends "with OpenCE", ours omits those words); they sit as literals in menu_draw.c (the language tool extracts them there).
 * Network rule: Chupathingy only, OpenCE is not consulted. */
#ifndef DCE_JOIN_REASONS_H
#define DCE_JOIN_REASONS_H
#include "../menu.h"

#if DCE_OPENCE
/* The menu's reason for a refusal code: a version one, one the player can act on, or the generic "refused" (2, 6, 7 and anything unknown). */
static inline unsigned join_reason_native(unsigned code) {
    switch (code) {
    case 0: case 1: return MENU_NATIVE_VERSION;
    case 3: return MENU_NATIVE_PASSWORD;
    case 4: return MENU_NATIVE_FULL;
    case 5: return MENU_NATIVE_NOT_OPEN;
    case 8: case 9: return MENU_NATIVE_NO_VPN;
    case 10: case 11: case 12: return MENU_NATIVE_DISCORD;
    case 13: return MENU_NATIVE_ADDRESS_FULL;
    default: return MENU_NATIVE_REJECTED;
    }
}
#endif
#endif
