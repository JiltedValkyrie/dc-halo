/* See opence_lobby.h. This connection test deliberately cannot launch a map:
 * actual native world/collision capabilities remain zero. Data verification,
 * native admission and player registration are real, separate facts. */
#include "opence_lobby.h"
#include "../mp_data.h"
#include "../map_mp.h"
#include "../net.h"
#include <string.h>

int opence_lobby_begin(opence_lobby_t *l, const char *player, uint32_t ip,
                       uint16_t port, uint32_t generation) {
    if (!l) return -1;
    memset(l, 0, sizeof *l);
    l->phase = OPENCE_LOBBY_CLOSED;
    if (!player || !generation || !ip || !(ip >> 24) ||
        (ip >> 24) >= 224u || !port || net_link_state() != NET_L_DOWN) return -1;
    l->generation = generation; l->host_ip = ip; l->host_port = port;
    if (!opence_transport_init(&l->transport, &l->session,
            opence_transport_socket_io(), NULL, "Halo DCE", player,
            l->udp, sizeof l->udp)) return -1;
    if (mp_data_begin_native(MAP_MP_DEFAULT, &l->content) < 0) {
        opence_transport_close(&l->transport);
        return -1;
    }
    l->data_pending = 1; l->phase = OPENCE_LOBBY_CHECK;
    return 0;
}

void opence_lobby_end(opence_lobby_t *l) {
    if (!l || l->phase >= OPENCE_LOBBY_CLOSING) return;
    if (l->data_pending) mp_data_cancel();
    opence_transport_close(&l->transport); /* before network-stack teardown */
    l->phase = OPENCE_LOBBY_CLOSING;
}

static void fail(opence_lobby_t *l, unsigned failure) {
    if (!l->failure) l->failure = (uint8_t)failure;
    opence_lobby_end(l);
}

static void settings(opence_lobby_t *l) {
    opence_session_t *s = &l->session;
    if (!s->settings_valid) return;
    /* Actual player registration after authoritative settings, never synthetic
     * content readiness. A retained partial write is retried by transport. */
    if (!s->player_requested) opence_transport_request(&l->transport, OPENCE_REQUEST_PLAYER);
    if (l->profile_revision == s->revision) return;
    l->profile_revision = s->revision;
    int result = opence_content_profile(s, OPENCE_PROFILE_SLAYER,
                                       OPENCE_CONTENT_GAME_CAPABILITIES, &l->profile);
    if (result == OPENCE_CONTENT_BAD_RULES)
        result = opence_content_profile(s, OPENCE_PROFILE_ON_FOOT,
                                       OPENCE_CONTENT_GAME_CAPABILITIES, &l->profile);
    l->profile_result = (uint8_t)(-result); /* exact refusal; no ready call */
}

static void event(void *context, unsigned medium, const opence_session_event_t *e) {
    opence_lobby_t *l = context;
    (void)medium;
    if (e->kind == OPENCE_EVENT_REJECTED) {
        l->rejection = (uint8_t)l->session.rejection_reason;
        l->failure = OPENCE_LOBBY_REFUSED;
    } else if (e->kind == OPENCE_EVENT_CLOSED) l->failure = OPENCE_LOBBY_TRANSPORT;
}

int opence_lobby_poll(opence_lobby_t *l) {
    if (!l) return OPENCE_LOBBY_CLOSED;
    if (l->phase == OPENCE_LOBBY_CLOSED) return l->phase;
    if (l->data_pending) {
        int error = 0;
        const int done = mp_data_poll_native(&error);
        if (done) {
            l->data_pending = 0;
            if (l->phase != OPENCE_LOBBY_CLOSING) {
                if (done < 0 || error) fail(l, OPENCE_LOBBY_DATA);
                else {
                    l->verified = 1;
                    if (net_link_open(0, NULL) < 0) fail(l, OPENCE_LOBBY_NETWORK);
                    else l->phase = OPENCE_LOBBY_LINK;
                }
            }
        }
    }
    const int link = net_link_state();
    if (l->phase == OPENCE_LOBBY_CLOSING) {
        if (!l->data_pending) {
            if (link == NET_L_DOWN) l->phase = OPENCE_LOBBY_CLOSED;
            else if (link != NET_L_CLOSING) net_link_close();
        }
        return l->phase;
    }
    if (link == NET_L_FAILED) {
        l->link_error = (uint8_t)net_link_error(); fail(l, OPENCE_LOBBY_NETWORK);
        return l->phase;
    }
    if (l->phase == OPENCE_LOBBY_LINK && link == NET_L_UP) {
        uint8_t nonce[8];
        const uint32_t now = net_link_ms();
        for (unsigned i = 0; i < 4; i++) {
            nonce[i] = (uint8_t)(l->generation >> (8u * i));
            nonce[i + 4] = (uint8_t)(now >> (8u * i));
        }
        if (opence_transport_start(&l->transport, l->host_ip, l->host_port,
                                    0, nonce, l->generation) <= 0) fail(l, OPENCE_LOBBY_TRANSPORT);
        else l->phase = OPENCE_LOBBY_SESSION;
    }
    if (l->phase == OPENCE_LOBBY_SESSION) {
        if (link != NET_L_UP) { fail(l, OPENCE_LOBBY_NETWORK); return l->phase; }
        const int result = opence_transport_poll(&l->transport, event, l);
        if (l->failure) opence_lobby_end(l);
        else if (l->session.phase == OPENCE_REJECTED) {
            l->rejection = (uint8_t)l->session.rejection_reason;
            fail(l, OPENCE_LOBBY_REFUSED);
        } else if (result < 0 || l->session.phase >= OPENCE_CLOSED) {
            l->transport_error = l->transport.error; fail(l, OPENCE_LOBBY_TRANSPORT);
        } else settings(l);
    }
    return l->phase;
}
