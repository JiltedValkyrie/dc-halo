/* DC v1 lobby, MP ELF only. main.c calls once per title frame after menu_update.
 * OpenCE reference: network_client_manager.c, network_game_client_accepted_into_game:
 * acceptance enters PREGAME and requests settings; it does not start gameplay.
 * This uses the existing DCE UDP departure, not the OpenCE wire protocol.
 * One net_play_t + 4 control bytes, no allocation; menu fields are MP-only.
 * net_kos owns the existing link allocation. No VRAM/AICA allocation here.
 * Admission slice: executable and map files checked by mp_data's worker.
 * Synchronized start/gameplay remain pending. Never launch an offline match
 * merely because WELCOME arrived. */
#ifndef DCE_MP_LOBBY_H
#define DCE_MP_LOBBY_H
#include "menu.h"
#include "map_mp.h"
#include "net_play.h"
#include "mp_data.h"

typedef struct {
    net_play_t play;
    uint8_t active, closing, back, preserve_status;
    uint8_t preparing, checked, role, map, score;
} mp_lobby_t;

static inline void mp_lobby_status(menu_t *m, const char *status) {
    snprintf(m->mp_net_status, sizeof m->mp_net_status, "%s", status);
}

static inline const char *mp_lobby_link_error(int error) {
    switch (error) {
    case NET_E_NO_ADAPTER: return "No broadband adapter or modem found.";
    case NET_E_DHCP: return "No address assigned. Check the network settings.";
    case NET_E_NO_DIALTONE: return "No dial tone.";
    case NET_E_NO_CARRIER: return "No carrier. Check the phone connection.";
    case NET_E_PPP: return "Internet login failed. Check the saved ISP settings.";
    case NET_E_SOCKET: case NET_E_BIND: return "Cannot open the network port.";
    case NET_E_LINK_LOST: return "Network connection lost.";
    case NET_E_NOMEM: return "Not enough memory to open the network.";
    default: return "Cannot open the network connection.";
    }
}

static inline const char *mp_lobby_refusal(int reason) {
    switch (reason) {
    case NET_R_OLD: case NET_R_NEW: case NET_R_BUILD: return "Different builds. Use the same build on both players.";
    case NET_R_FULL: return "The host already has a player.";
    case NET_R_CLOSED: return "The host closed the session.";
    case NET_R_MAP: return "Map data does not match.";
    case NET_R_GAMETYPE: return "Unsupported game rules.";
    default: return "The host refused the connection.";
    }
}

static inline void mp_lobby_close(mp_lobby_t *l, menu_t *m, int preserve_status, int reason) {
    if (l->preparing) mp_data_cancel();
    if (l->active && !l->closing) net_play_leave(&l->play, reason);
    l->closing = 1;
    l->preserve_status = (uint8_t)preserve_status;
    m->mp_net_busy = 1;
    if (!preserve_status) mp_lobby_status(m, "Closing connection...");
}

static inline int mp_lobby_rules_valid(const net_match_t *match) {
    return match->slot == 1 && match->map < MP_DATA_CE_MAPS && match->gametype == 0 &&
           (match->score == 10 || match->score == 15 || match->score == 25 || match->score == 50);
}

static inline void mp_lobby_tick(mp_lobby_t *l, menu_t *m) {
    const int action = m->mp_net_action;
    m->mp_net_action = MP_NET_NONE; /* a press opens once; never auto-redial */
    if (action == MP_NET_BACK || ((l->active || l->preparing) && m->page != PAGE_MP_NET)) l->back = 1;
    if (l->back || action == MP_NET_CANCEL) {
        if (l->active || l->preparing) mp_lobby_close(l, m, 0, NET_R_QUIT);
        else if (l->back) { m->page = PAGE_MP; l->back = 0; }
    }
    if (l->closing) {
        mp_data_result_t unused;
        if (l->preparing && !mp_data_poll(&unused)) return;
        l->preparing = 0;
        if (net_link_state() != NET_L_DOWN) return; /* includes pending dial cancellation */
        l->active = l->closing = l->checked = 0; m->mp_net_busy = 0; m->mp_net_local_ip = 0;
        if (!l->preserve_status) mp_lobby_status(m, "Disconnected.");
        if (l->back) { m->page = PAGE_MP; l->back = 0; }
        return;
    }
    if (action == MP_NET_OPEN && !l->active && !l->preparing && m->page == PAGE_MP_NET) {
        if (m->mp_net_role && (!m->mp_net_ip || (m->mp_net_ip >> 24) >= 224u || !(m->mp_net_ip >> 24))) {
            mp_lobby_status(m, "Enter the host's address before joining."); return;
        }
        if (!m->mp_net_role && (m->mp_type || m->mp_map < 0 || m->mp_map >= MP_DATA_CE_MAPS || m->mp_score < 0 || m->mp_score > 3)) {
            mp_lobby_status(m, "Select a Halo CE map and Slayer before hosting."); return;
        }
        if (mp_data_begin(m->mp_net_role ? -1 : m->mp_map) < 0) {
            mp_lobby_status(m, "Cannot check game data. Try connecting again."); return;
        }
        l->role = (uint8_t)m->mp_net_role; l->map = (uint8_t)m->mp_map;
        l->score = (uint8_t)menu_mp_score(m->mp_score);
        l->preparing = 1; l->checked = 0; l->preserve_status = 0; m->mp_net_busy = 1;
    }
    if (l->preparing == 1) { /* before opening a link: verify actual boot bytes, and host's map */
        mp_lobby_status(m, "Checking game data...");
        mp_data_result_t data;
        const int ready = mp_data_poll(&data);
        if (!ready) return;
        l->preparing = 0;
        if (ready < 0) {
            m->mp_net_busy = 0; mp_lobby_status(m, "Game data check failed. Check the multiplayer image."); return;
        }
        const net_match_t match = {1, l->map, 0, l->score, net_link_ms(), data.map_crc};
        const int result = l->role ? net_play_join(&l->play, data.build, m->mp_net_ip, NET_PORT_DEFAULT, 0)
                                  : net_play_host(&l->play, data.build, &match, 0);
        if (result < 0) { m->mp_net_busy = 0; mp_lobby_status(m, "Network busy. Close the previous connection first."); return; }
        l->active = 1; l->checked = (uint8_t)!l->role;
    }
    if (!l->active) return;
    const int state = net_play_poll(&l->play, NULL, NULL);
    m->mp_net_local_ip = net_link_ip();
    switch (state) {
    case NET_PLAY_CONNECTING: mp_lobby_status(m, "Connecting to the network..."); break;
    case NET_PLAY_WAITING: mp_lobby_status(m, "Waiting for the other player to join."); break;
    case NET_PLAY_JOINING: mp_lobby_status(m, "Contacting the host..."); break;
    case NET_PLAY_JOINED:
        if (!l->checked) {
            const net_match_t *match = net_play_match(&l->play);
            if (!mp_lobby_rules_valid(match)) {
                mp_lobby_status(m, "Unsupported map or game rules."); mp_lobby_close(l, m, 1, NET_R_GAMETYPE); break;
            }
            if (!l->preparing) {
                if (mp_data_begin(match->map) < 0) {
                    mp_lobby_status(m, "Cannot check the host's map."); mp_lobby_close(l, m, 1, NET_R_MAP); break;
                }
                l->preparing = 2;
            }
            mp_lobby_status(m, "Checking the host's map...");
            mp_data_result_t data;
            const int ready = mp_data_poll(&data);
            if (!ready) break; /* session is still polled above; PING keeps the modem session alive */
            l->preparing = 0;
            if (ready < 0 || data.map_crc != match->map_crc || data.build != l->play.build) {
                mp_lobby_status(m, "Map data does not match or could not be checked.");
                mp_lobby_close(l, m, 1, NET_R_MAP); break;
            }
            l->checked = 1;
        }
        mp_lobby_status(m, "Connected. Match play is not available in this build."); break;
    case NET_PLAY_LINK_FAILED: mp_lobby_status(m, mp_lobby_link_error(net_link_error())); mp_lobby_close(l, m, 1, NET_R_QUIT); break;
    case NET_PLAY_REFUSED: mp_lobby_status(m, mp_lobby_refusal(net_play_reason(&l->play))); mp_lobby_close(l, m, 1, NET_R_QUIT); break;
    case NET_PLAY_NO_ANSWER: mp_lobby_status(m, "No answer from the host. Check its address and connection."); mp_lobby_close(l, m, 1, NET_R_QUIT); break;
    case NET_PLAY_LOST: mp_lobby_status(m, "The other player stopped responding."); mp_lobby_close(l, m, 1, NET_R_QUIT); break;
    case NET_PLAY_OFF: case NET_PLAY_ENDED: mp_lobby_status(m, "The connection ended."); mp_lobby_close(l, m, 1, NET_R_QUIT); break;
    default: break;
    }
}
#endif
