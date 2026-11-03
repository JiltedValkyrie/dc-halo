/* DC v1 lobby, MP ELF only. main.c calls once per title frame after menu_update.
 * OpenCE reference: network_client_manager.c, network_game_client_accepted_into_game:
 * acceptance enters PREGAME and requests settings; it does not start gameplay.
 * This uses the existing DCE UDP departure, not the OpenCE wire protocol.
 * One net_play_t + 4 control bytes, no allocation; menu fields are MP-only.
 * net_kos owns the existing link allocation. No VRAM/AICA allocation here.
 * Connection-only slice: map CRC/loading and synchronized match start remain
 * pending. Never launch an offline match merely because WELCOME arrived. */
#ifndef DCE_MP_LOBBY_H
#define DCE_MP_LOBBY_H
#include "menu.h"
#include "map_mp.h"
#include "net_play.h"

typedef struct {
    net_play_t play;
    uint8_t active, closing, back, preserve_status;
} mp_lobby_t;

static inline uint32_t mp_lobby_build_id(const char *version) {
    uint32_t hash = 2166136261u;
    for (; *version; version++) hash = (hash ^ (uint8_t)*version) * 16777619u;
    return hash;
}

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

static inline void mp_lobby_close(mp_lobby_t *l, menu_t *m, int preserve_status) {
    if (!l->closing) net_play_leave(&l->play, NET_R_QUIT);
    l->closing = 1;
    l->preserve_status = (uint8_t)preserve_status;
    m->mp_net_busy = 1;
    if (!preserve_status) mp_lobby_status(m, "Closing connection...");
}

static inline void mp_lobby_tick(mp_lobby_t *l, menu_t *m, uint32_t build) {
    const int action = m->mp_net_action;
    m->mp_net_action = MP_NET_NONE; /* a press opens once; never auto-redial */
    if (action == MP_NET_BACK || (l->active && m->page != PAGE_MP_NET)) l->back = 1;
    if (l->back || action == MP_NET_CANCEL) {
        if (l->active) mp_lobby_close(l, m, 0);
        else if (l->back) { m->page = PAGE_MP; l->back = 0; }
    }
    if (l->closing) {
        if (net_link_state() != NET_L_DOWN) return; /* includes pending dial cancellation */
        l->active = l->closing = 0; m->mp_net_busy = 0; m->mp_net_local_ip = 0;
        if (!l->preserve_status) mp_lobby_status(m, "Disconnected.");
        if (l->back) { m->page = PAGE_MP; l->back = 0; }
        return;
    }
    if (action == MP_NET_OPEN && !l->active && m->page == PAGE_MP_NET) {
        if (m->mp_net_role && (!m->mp_net_ip || (m->mp_net_ip >> 24) >= 224u || !(m->mp_net_ip >> 24))) {
            mp_lobby_status(m, "Enter the host's address before joining."); return;
        }
        if (!m->mp_net_role && (m->mp_type || m->mp_map < 0 || m->mp_map >= MAP_MP_COUNT)) {
            mp_lobby_status(m, "Select a valid map and Slayer before hosting."); return;
        }
        const net_match_t match = {1, (uint8_t)m->mp_map, 0, (uint8_t)menu_mp_score(m->mp_score), net_link_ms(), 0};
        const int result = m->mp_net_role ? net_play_join(&l->play, build, m->mp_net_ip, NET_PORT_DEFAULT, 0)
                                          : net_play_host(&l->play, build, &match, 0);
        if (result < 0) { mp_lobby_status(m, "Network busy. Close the previous connection first."); return; }
        l->active = 1; l->preserve_status = 0; m->mp_net_busy = 1;
    }
    if (!l->active) return;
    const int state = net_play_poll(&l->play, NULL, NULL);
    m->mp_net_local_ip = net_link_ip();
    switch (state) {
    case NET_PLAY_CONNECTING: mp_lobby_status(m, "Connecting to the network..."); break;
    case NET_PLAY_WAITING: mp_lobby_status(m, "Waiting for the other player to join."); break;
    case NET_PLAY_JOINING: mp_lobby_status(m, "Contacting the host..."); break;
    case NET_PLAY_JOINED: mp_lobby_status(m, "Connected. Match play is not available in this build."); break;
    case NET_PLAY_LINK_FAILED: mp_lobby_status(m, mp_lobby_link_error(net_link_error())); mp_lobby_close(l, m, 1); break;
    case NET_PLAY_REFUSED: mp_lobby_status(m, mp_lobby_refusal(net_play_reason(&l->play))); mp_lobby_close(l, m, 1); break;
    case NET_PLAY_NO_ANSWER: mp_lobby_status(m, "No answer from the host. Check its address and connection."); mp_lobby_close(l, m, 1); break;
    case NET_PLAY_LOST: mp_lobby_status(m, "The other player stopped responding."); mp_lobby_close(l, m, 1); break;
    case NET_PLAY_OFF: case NET_PLAY_ENDED: mp_lobby_status(m, "The connection ended."); mp_lobby_close(l, m, 1); break;
    default: break;
    }
}
#endif
