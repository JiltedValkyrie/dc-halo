/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "../dce_mem.h"
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
/* See opence_lobby.h. Default admission cannot launch a map. The separately
 * gated private world probe grants no gameplay capability. Data verification,
 * admission, loading, object construction and gameplay remain separate facts. */
#include "opence_lobby.h"
#include "xp_route.h"
#include "net_wait.h"
#include "../mp_data.h"
#include "../map_mp.h"
#include "../disc_prompt.h"   /* DISC GATE (GD-ROM images): disc_gate_ready */
#include "../net.h"
#include <stdio.h>
#include <string.h>

/* D1/O4: packet 18 (graceful exit from the pregame lobby) is still being written in CLOSING; bounded by OPENCE_LEAVE_WAIT_MS (one lobby at a time, like close_started_ms). */
static uint8_t leaving;
#define OPENCE_LEAVE_WAIT_MS 1000u
static uint32_t roster_said;   /* #494 fix 4: the last XPROSTER packet's hash; a resent 21/22 prints no second row (reset at each begin) */

int opence_lobby_begin(opence_lobby_t *l, const char *player, uint32_t ip,
                       uint16_t port, uint32_t generation) {
    if (!l) return -1;
    dce_memset(l, 0, sizeof *l);
    leaving = 0; roster_said = 0;
    l->phase = OPENCE_LOBBY_CLOSED;
    if (!player || !generation || !ip || !(ip >> 24) ||
        (ip >> 24) >= 224u || !port || (net_link_state() != NET_L_DOWN && !(net_link_state() == NET_L_UP && net_link_is_held()))) return -1;   /* F-NET-CONNECT-FIRST: or the UP link the MULTIPLAYER menus hold */
    l->generation = generation; l->host_ip = ip; l->host_port = port;
    if (!opence_transport_init(&l->transport, &l->session,
            opence_transport_socket_io(), NULL, "Halo DCE", player,
            l->udp, sizeof l->udp)) return -1;
    /* The host names the map in its settings: content is checked then (settings()). */
    l->map = -1;
    if (net_link_state() == NET_L_DOWN && net_link_open(0, NULL) < 0) {
        opence_transport_close(&l->transport);
        return -1;
    }
    l->phase = OPENCE_LOBBY_LINK;
    return 0;
}

int opence_lobby_begin_invite(opence_lobby_t *l, const char *player, const char *invite, uint32_t generation) {
    if (!l) return -1;
    dce_memset(l, 0, sizeof *l);
    leaving = 0; roster_said = 0;
    l->phase = OPENCE_LOBBY_CLOSED;
    if (!player || !invite || !generation || (net_link_state() != NET_L_DOWN && net_link_state() != NET_L_UP)) return -1;
    l->generation = generation; l->host_ip = XP_ROUTE_IP; l->host_port = XP_GAME_PORT; l->route_invite = invite;
    if (!opence_transport_init(&l->transport, &l->session, xp_route_io(), NULL, "Halo DCE", player,
            l->udp, sizeof l->udp)) return -1;
    /* The host names the map in its settings: content is checked then (settings()). */
    l->map = -1;
    if (net_link_state() == NET_L_DOWN && net_link_open(0, NULL) < 0) {
        opence_transport_close(&l->transport);
        return -1;
    }
    l->phase = OPENCE_LOBBY_LINK;
    return 0;
}

/* When the close began (one lobby at a time): the route's drain is waited for NET_CLOSE_WAIT_MS, then the link closes anyway. */
static uint32_t close_started_ms;
/* The leave's last step: the stream closes (before network-stack teardown), then the route (its worker drains in poll). One serial row a leave. */
static void leave_done(opence_lobby_t *l, const char *how) {
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    printf("XPLEAVE exit=%s by=%u ms=%lu\n", !l->transport.leave ? how : l->transport.phase != OPENCE_TRANSPORT_STREAM ? "failed" : !l->transport.tx_size ? "sent" : how, (unsigned)l->failure,
           (unsigned long)(uint32_t)(net_link_ms() - close_started_ms));
#else
    (void)how;
#endif
    opence_transport_close(&l->transport);
    if (l->route_invite) xp_route_stop();
}
void opence_lobby_end(opence_lobby_t *l) {
#if DCE_OPENCE_WORLD_PROBE
    if (l) dce_memset(&l->probe_clock,0,sizeof l->probe_clock);
#endif
    if (!l || l->phase >= OPENCE_LOBBY_CLOSING) return;
    if (l->data_pending) mp_data_cancel();
    close_started_ms = net_wait_start(net_link_ms());
    l->phase = OPENCE_LOBBY_CLOSING;
    if (opence_transport_leave(&l->transport)) leave_done(l, "none");
    else leaving = 1;   /* the CLOSING poll finishes it */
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
    if (l->data_pending || l->profile_revision == s->revision) return;
    const opence_stock_map_t *map = opence_content_session_map(s);
    /* First settings, or the host moved to another stock map before loading:
     * verify that map's staged files on the shared worker, then come back here.
     * A custom or unknown map starts no disc read and is refused below. */
    if (map && !l->probe_taken && (!l->verified || l->map != (int8_t)map->mp_index)) {
        l->verified = 0; l->probe_valid = 0; l->map = (int8_t)map->mp_index;
#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
        if (!disc_gate_ready("/cd/MP.BIN")) { l->failure = OPENCE_LOBBY_DATA; return; }   /* DISC GATE: disc 3 out or the lid open: no read of an open drive; the menu's JOIN asks for it again */
#endif
        if (mp_data_begin_native(l->map, &l->content) < 0) l->failure = OPENCE_LOBBY_DATA;
        else l->data_pending = 1;
        return;
    }
    l->profile_revision = s->revision;
    int result = opence_content_profile(s, OPENCE_PROFILE_SLAYER,
                                       OPENCE_CONTENT_GAME_CAPABILITIES, &l->profile);
    if (result == OPENCE_CONTENT_BAD_RULES)
        result = opence_content_profile(s, OPENCE_PROFILE_ON_FOOT,
                                       OPENCE_CONTENT_GAME_CAPABILITIES, &l->profile);
    if (result == OPENCE_CONTENT_BAD_RULES)
        result = opence_content_profile(s, OPENCE_PROFILE_ON_FOOT_WEAPONS,
                                       OPENCE_CONTENT_GAME_CAPABILITIES, &l->profile);
    l->profile_result = (uint8_t)(-result); /* exact refusal; no ready call */
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    printf("XPPROFILE result=%d revision=%lu rule236=%u delta=%u\n", result, (unsigned long)s->revision, (unsigned)s->settings.map_rules[236], (unsigned)opence_session_delta(s));   /* #503: once a revision (profile_revision) */
#endif
#if DCE_OPENCE_WORLD_PROBE
    if (l->probe_taken) {
        /* The host balanced teams while this console loads: same content, a new revision (opence_content_ticket_rebind). */
        if (!opence_lobby_probe_current(l) &&
            !(opence_content_ticket_rebind(&l->probe_ticket,&l->session,l->generation) && opence_lobby_probe_current(l)))
            l->failure=OPENCE_LOBBY_DATA;
        return;
    }
    l->probe_valid=0;
    /* Any stock profile with no missing capability. Admission grants no gameplay. */
    if (l->verified &&
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
        result==OPENCE_CONTENT_OK) l->probe_valid=1;
#else
        result==OPENCE_CONTENT_MISSING_CAPABILITY) l->probe_valid=1;
#endif
#endif
}

#if DCE_OPENCE_WORLD_PROBE
static int probe_clock_start(opence_lobby_t *l) {
    if (!opence_lobby_probe_current(l) || !l->probe_taken || !l->world ||
        !l->world->active || l->world->failure ||
        memcmp(&l->world->ticket,&l->probe_ticket,sizeof l->probe_ticket) ||
        l->session.phase!=OPENCE_LOADED ||
        l->session.loaded_revision!=l->probe_ticket.revision) return 0;
    /* LOADED becomes true only after transport finishes the real CLIENT_LOADED
     * write (session_sent), including when packet20 follows in the same poll.
     * Chupathingy (pin 93e5a61c) network_client_manager.c:1953-2062 network_game_client_game_has_started (sends client_loaded); game_time.c:476-533 (client catch-up guard). */
    if (!l->probe_clock.gate.active) {
        opence_clock_start(&l->probe_clock.gate);
        l->probe_clock.decision=OPENCE_CLOCK_HOLD;
    }
    return 1;
}
#endif
static void event(void *context, unsigned medium, const opence_session_event_t *e) {
    opence_lobby_t *l = context;
    (void)medium;
    if (e->kind == OPENCE_EVENT_COUNTDOWN) l->countdown_ms = net_link_ms();   /* C7: menu_native_starts_in ages it */
#if DCE_OPENCE_WORLD_PROBE
    if (l->failure) return;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    if (l->finished) {
        /* GAME_OVER still drains final scores (native idle_postgame). A new
         * settings record or pregame marker seals the old report permanently. */
        if (e->kind==OPENCE_EVENT_SETTINGS ||
            (e->kind==OPENCE_EVENT_PACKET && (e->packet_kind==30 || e->packet_kind==31)))
            l->finished=2;
        if (l->finished==1 && e->kind==OPENCE_EVENT_DISTRIBUTED && l->world &&
            l->session.phase==OPENCE_LOADED &&
            opence_lobby_probe_current(l) &&
            !memcmp(&l->world->ticket,&l->probe_ticket,sizeof l->probe_ticket) &&
            opence_world_take_postgame(l->world,e->frame,e->size,
                medium==OPENCE_TRANSPORT_TCP?OPENCE_DIST_TCP:OPENCE_DIST_UDP)<0)
            l->failure=OPENCE_LOBBY_DATA;
        return;
    }
#else
    if (l->finished) return;
#endif
    if (l->probe_taken && (!opence_lobby_probe_current(l) ||
        (l->world && (!l->world->active || l->world->failure ||
         memcmp(&l->world->ticket,&l->probe_ticket,sizeof l->probe_ticket))))) {
        l->failure=OPENCE_LOBBY_DATA; return;
    }
    if (e->kind==OPENCE_EVENT_PACKET && e->packet_kind==20 && probe_clock_start(l)) {
        opence_clock_update_t update;
        if (medium!=OPENCE_TRANSPORT_TCP || !opence_clock_decode(&update,e->frame,e->size)) {
            l->failure=OPENCE_LOBBY_DATA; return;
        }
        /* Borrowed session.frame dies at the next feed. Copy scalar facts NOW;
         * no retained frame pointer, no distributed-header/host clock conflation.
         * Native client1631-1681 accepts even older update numbers; invalid
         * times still advance next_update_number but never release first hold. */
        opence_probe_clock_t *c=&l->probe_clock;
        c->host=update; c->seen=1;
        c->time_valid=update.game_time>=0 && update.game_time<=OPENCE_CLOCK_MAX_TIME;
        if (l->runtime_tick) {
            c->decision=(uint8_t)opence_tick_observe(l->runtime_tick,&update);
            c->gate=l->runtime_tick->clock;c->correction_target=l->runtime_tick->target;
        } else c->decision=(uint8_t)opence_clock_observe(&c->gate,(uint32_t)l->probe_tick,&update,&c->correction_target);
        if (c->decision==OPENCE_CLOCK_CORRECT) c->correction_required=1;
        /* Frozen presentation owns no simulation/history. Retain correction as
         * a prerequisite; do NOT assign gameplay.tick or notify completion. */
    }
    /* Chupathingy network_messages.h (pin 93e5a61c): game over and postgame/pregame transitions end the match through ordinary teardown (no rematch or
     * migration). In-game roster changes do NOT: ADD_PLAYER_INGAME (21) and REMOVE_PLAYER_INGAME (22) leave the match running, as the
     * stock client does (Chupathingy network_client_message_handler.c:1902-1903 and :1955, pin 93e5a61c: "a player this machine cannot add does not end its game", "nor one it
     * cannot remove"). The departed player's objects go through the world's ordinary deletes; a joiner outside the 2-player ticket stays a
     * soft row. v42 server 11-09: the DC's DISCONNECT made the other client leave in the same second. */
    if (l->probe_taken && e->kind==OPENCE_EVENT_PACKET) {
        if (e->packet_kind==21 || e->packet_kind==22) {
            /* A joiner is added to the match (the level draws them); a leaver's objects go through the world's deletes. */
            const int queued=e->packet_kind==21 && opence_lobby_queue_joined(l,e->frame,e->size);
            uint32_t h=2166136261u^e->packet_kind;   /* FNV-1a over the frame: one row per roster event, not per resend */
            for (size_t i=0;e->frame && i<e->size;i++) h=(h^e->frame[i])*16777619u;
            if (h==roster_said) return;
            roster_said=h;
            printf("XPROSTER in-game player %s (packet %u, %u B%s): the match goes on\n",e->packet_kind==21?"added":"removed",
                (unsigned)e->packet_kind,(unsigned)e->size,e->packet_kind==21?(queued?", queued":", not queued"):"");
            return;
        }
        /* Chupathingy network_messages.h (pin 93e5a61c): GAME_OVER, SWITCH_TO_PREGAME, EXIT_POSTGAME.
         * A new roster/map requires a new session; do not keep stale objects. */
        if (e->packet_kind==23 || e->packet_kind==30 || e->packet_kind==31) {
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
            l->finished=e->packet_kind==23?1:2; return;
#else
            l->finished=1; return;
#endif
        }
    }
    if (e->kind==OPENCE_EVENT_DISTRIBUTED && l->world && l->session.phase==OPENCE_LOADED) {
        if (opence_world_take(l->world,e->frame,e->size,
                medium==OPENCE_TRANSPORT_TCP?OPENCE_DIST_TCP:OPENCE_DIST_UDP)<0)
            l->failure=OPENCE_LOBBY_DATA;
    }
#endif
    if (e->kind == OPENCE_EVENT_REJECTED) {
        l->rejection = (uint8_t)(l->session.rejection_reason < 0 || l->session.rejection_reason > 255 ? 255 : l->session.rejection_reason);   /* L8: 256 never reads as 0 (VERSION) */
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
        printf("QAREJECT reason=%u phase=%d ms=%lu\n",(unsigned)l->rejection,(int)l->session.phase,(unsigned long)net_link_ms());
#endif
        l->failure = OPENCE_LOBBY_REFUSED;
    } else if (e->kind == OPENCE_EVENT_CLOSED) l->failure = OPENCE_LOBBY_TRANSPORT;
}
#if DCE_OPENCE_WORLD_PROBE
static int source_read(void *context, uint32_t offset, void *out, size_t bytes) {
    opence_lobby_t *l=context;
    if (offset!=32 || bytes!=32) return 0;
    dce_memcpy(out,l->content.source_sha256,32); return 1;
}
int opence_lobby_queue_joined(opence_lobby_t *l, const uint8_t *frame, size_t size) {
    if (!l || !frame || size!=3u+32u+1u) { if (l) l->joined_dropped++; return 0; }
    const uint8_t *p=frame+3;
    if (p[31]>=128 || p[28]>=128) { l->joined_dropped++; return 0; }
    if (l->joined_count>=sizeof l->joined/sizeof l->joined[0]) { l->joined_dropped++; return 0; }
    l->joined[l->joined_count].slot=p[31]; l->joined[l->joined_count].machine=p[28];
    l->joined[l->joined_count].team=p[30];
    /* The packet's wchar name is big-endian (the message encoder's), the settings rows little-endian: stored little-endian. */
    for (unsigned c=0;c<12;c++) { l->joined[l->joined_count].name[c*2]=p[c*2+1]; l->joined[l->joined_count].name[c*2+1]=p[c*2]; }
    l->joined_count++;
    return 1;
}
int opence_lobby_probe_current(const opence_lobby_t *l) {
    if (!(l && l->phase==OPENCE_LOBBY_SESSION && l->verified && l->probe_valid &&
        !l->failure && l->transport.connection_generation==l->generation)) return 0;
    /* A match that is running stays running when the roster changes (the other player left or came back, v42 server 11-09: the DC left in the
     * same second as the joiner, the roster below 2 being BAD_ROSTER). The load ticket is checked against the live settings only until the world
     * is loaded; after that the host's own rules end the match (game over, pregame: packets 23, 30, 31), as for a stock client. */
    if (l->probe_taken && l->world && l->world->active) return 1;
    return opence_content_ticket_current(&l->probe_ticket,&l->session,l->generation);
}
int opence_lobby_probe_loaded(opence_lobby_t *l, opence_world_t *world, int32_t loaded_tick) {
    if (!opence_lobby_probe_current(l) || !l->probe_taken || !world ||
        l->world || loaded_tick<0 || loaded_tick>OPENCE_CLOCK_MAX_TIME ||
        !world->active || world->failure) return 0;
    {   /* a team-only rebind after the world began: the world's ticket takes the same revision */
        opence_load_ticket_t same=world->ticket; same.revision=l->probe_ticket.revision;
        if (memcmp(&same,&l->probe_ticket,sizeof same)) return 0;
        world->ticket.revision=l->probe_ticket.revision;
    }
    if (!opence_session_load_complete(&l->session,l->probe_ticket.revision)) return 0;
    l->world=world; l->probe_tick=loaded_tick;
    dce_memset(&l->probe_clock,0,sizeof l->probe_clock);
    return 1; /* poll retains/retries the request through partial writes */
}
void opence_lobby_probe_detach(opence_lobby_t *l) {
    if (l) { l->world=NULL; l->runtime_tick=NULL;
    dce_memset(&l->probe_clock,0,sizeof l->probe_clock); }
}
int opence_lobby_bind_tick(opence_lobby_t *l,opence_tick_t *s) {
    if (!l || !s || !l->world || l->runtime_tick || !opence_lobby_probe_current(l)) return 0;
    opence_tick_init(s);
    if (opence_tick_start(s,l->generation,l->probe_ticket.revision,(uint32_t)l->probe_tick)!=1 ||
        opence_tick_bind(s,&l->world->players)!=1) return 0;
    l->runtime_tick=s;
    if (l->probe_clock.seen) (void)opence_tick_observe(s,&l->probe_clock.host);
    return 1;
}
const opence_probe_clock_t *opence_lobby_probe_clock(const opence_lobby_t *l) {
    return opence_lobby_probe_current(l) && l->probe_taken && l->world &&
        l->world->active && !l->world->failure &&
        !memcmp(&l->world->ticket,&l->probe_ticket,sizeof l->probe_ticket) &&
        l->session.phase==OPENCE_LOADED && l->session.loaded_revision==l->probe_ticket.revision &&
        l->probe_clock.gate.active ? &l->probe_clock : NULL;
}
static void probe_poll(opence_lobby_t *l) {
    if (!l->probe_valid || l->failure) return;
    if (l->runtime_tick) l->probe_tick=(int32_t)l->runtime_tick->tick;
    if (l->probe_taken && (!opence_lobby_probe_current(l) ||
        (l->world && (!l->world->active || l->world->failure ||
         memcmp(&l->world->ticket,&l->probe_ticket,sizeof l->probe_ticket))))) {
        fail(l,OPENCE_LOBBY_DATA); return;
    }
    if (!l->probe_taken && !opence_lobby_probe_current(l)) {
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
        if (!opence_content_ticket(&l->probe_ticket,&l->session,l->generation,
#else
        if (!opence_content_world_ticket(&l->probe_ticket,&l->session,l->generation,
#endif
                &l->profile,&l->content.view,source_read,l)) return;
    }
    /* a late begin (a game in progress): the content check completes in LOADING, no PRECACHE or START is sent */
    if (l->session.phase==OPENCE_LOADING && l->session.late_begin && !l->session.precached)
        (void)opence_session_precache_complete(&l->session,l->probe_ticket.revision,OPENCE_CONTENT_ALL);
    if (l->session.phase==OPENCE_LOBBY && !l->session.precached) {
        if (opence_session_precache_complete(&l->session,l->probe_ticket.revision,OPENCE_CONTENT_ALL))
            opence_transport_request(&l->transport,OPENCE_REQUEST_PRECACHE);
    }   /* C10/L7: no START of our own; only a START SOONER press asks (opence_lobby_start_sooner) */
    if (l->session.phase==OPENCE_LOADING && l->world && l->session.loaded_revision==l->probe_ticket.revision)
        opence_transport_request(&l->transport,OPENCE_REQUEST_LOADED);
    (void)probe_clock_start(l);
    OPENCE_XP_MODEM_LOBBY_TELL(l);
    if (l->session.phase==OPENCE_LOADED && l->world && !l->world->synchronized &&
        (!l->probe_ready || net_link_ms()-l->probe_request_ms>=l->probe_retry_ms)) {
        uint8_t ready[8];
        /* Native kind9 requests the host's object set; it is NOT an assertion
         * that objects are synchronized (Chupathingy, pin 93e5a61c: port/linux/game/network_objects.c:4509-4532 sends client_ready; network_distributed.c:6291-6310 takes objects_synchronized).
         * Only a later kind8 after successful construction marks that fact.
         * DEPARTURE: a frozen read-only probe has no completed simulation
         * ticks. Use wall time only for native 1/2/4 second request backoff
         * (Chupathingy port/linux/game/network_objects.c:4509 network_objects_client_tick, ready interval doubled), never for inputs. */
        size_t n=opence_dist_frame(ready,sizeof ready,OPENCE_DIST_READY,l->world->retry_objects?1:0,l->probe_tick,NULL,0,
            OPENCE_DIST_TCP,OPENCE_DIST_FROM_CLIENT);
        if (n && opence_transport_reliable(&l->transport,ready,n)>0) {
            l->probe_request_ms=net_link_ms();
            l->probe_retry_ms=!l->probe_ready?1000:l->probe_retry_ms<4000?l->probe_retry_ms*2:4000;
            l->probe_ready=1;
            l->world->retry_objects=0;
        }
    }
}
#endif

/* F-XP-POSTGAME-EXIT (hardware 11-09, official TEST 2 on a modem): once the match is decided (GAME_OVER seen: finished), the host moving on to its
 * next game ends this session from the host's side; that is not a lost connection. Chupathingy's own client stays for the next round there
 * (network_client_message_handler.c:2023-2068 handle_message_server_switch_to_pregame -> network_client_manager.c:1152 network_game_client_switch_to_pregame, from idle_postgame
 * :3702, pin 93e5a61c). This client has no next-round load (event() above: the probe returns through ordinary teardown), so it ends the session in order:
 * the game stream closes (the host logs the leave), the tunnel says BYE, the link closes, and the menus show no CONNECTION LOST. Orderly: the
 * next game's settings, countdown or start refused by the session (opence_session.c: STATE), the host closing its game connection, the host's
 * graceful exit (packet 9: session CLOSED). Still failures: the link and the tunnel (checked before the transport), a silent host (TIMEOUT), a
 * socket error, a malformed frame. */
static int postgame_end(const opence_lobby_t *l, int result) {
    if (!l->finished) return 0;
    if (result >= 0) return l->session.phase == OPENCE_CLOSED;
    return l->transport.error == OPENCE_TRANSPORT_PEER_CLOSED ||
        (l->transport.error == OPENCE_TRANSPORT_SESSION && l->transport.session_error == OPENCE_ERROR_STATE);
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
                else l->verified = 1; /* settings() below now reads the profile */
            }
        }
    }
    const int link = net_link_state();
    if (l->phase == OPENCE_LOBBY_CLOSING) {
        if (leaving) {
            if (!opence_transport_leave(&l->transport) && !net_wait_expired(close_started_ms, net_link_ms(), OPENCE_LEAVE_WAIT_MS)) return l->phase;
            leaving = 0; leave_done(l, "timeout");
            close_started_ms = net_wait_start(net_link_ms());   /* the route's drain wait starts here */
        }
        if (l->route_invite) {
            /* A worker stuck in DNS or a socket must not keep the modem off hook: past the wait the link closes for the player (the line drops), but
             * net_kos.c keeps the KOS stack until the worker has ended (net_park), so nothing is freed under its call; xp_route_start or the link reaps it. */
            const int drained = xp_route_drained();
            if (!drained && !net_wait_expired(close_started_ms, net_link_ms(), NET_CLOSE_WAIT_MS)) return l->phase;
        }
        if (!l->data_pending) {
            if (link == NET_L_DOWN || (link == NET_L_UP && net_link_is_held())) l->phase = OPENCE_LOBBY_CLOSED;   /* F-NET-CONNECT-FIRST: the session is over, the held link stays */
            else if (link != NET_L_CLOSING) net_link_close();
        }
        return l->phase;
    }
    if (link == NET_L_FAILED) {
        l->link_error = (uint8_t)net_link_error(); fail(l, OPENCE_LOBBY_NETWORK);
        return l->phase;
    }
    /* Before the link is up no modem has started: only now can this know. */
    if (l->phase == OPENCE_LOBBY_LINK && link == NET_L_UP) l->transport.slow_line = net_link_type() == NET_LINK_MODEM;
    if (l->phase == OPENCE_LOBBY_LINK && link == NET_L_UP && l->route_invite) {
        if (xp_route_start(l->route_invite) < 0) { fail(l, OPENCE_LOBBY_TRANSPORT); return l->phase; }
        l->phase = OPENCE_LOBBY_ROUTE;
    }
    if (l->phase == OPENCE_LOBBY_ROUTE) {
        if (link != NET_L_UP || xp_route_state() == XP_FAILED) {
            l->transport_error = OPENCE_LOBBY_ROUTE_ERROR(xp_route_failure());
            fail(l, link != NET_L_UP ? OPENCE_LOBBY_NETWORK : OPENCE_LOBBY_TRANSPORT);
            return l->phase;
        }
        if (xp_route_state() != XP_CONNECTED) return l->phase;
        l->phase = OPENCE_LOBBY_LINK; /* host reached: admission as on a direct address */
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
        if (l->route_invite && xp_route_state() != XP_CONNECTED) {
            l->transport_error = OPENCE_LOBBY_ROUTE_ERROR(xp_route_failure()); fail(l, OPENCE_LOBBY_TRANSPORT); return l->phase;
        }
        const int result = opence_transport_poll(&l->transport, event, l);
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
        /* DCESTREAM: the stream's state every 5 s (transport and the tunnel's KCP), to see a wedge on the serial log */
        if (l->route_invite) {
            static uint32_t diag_at; static int diag_started;
            const uint32_t diag_now = net_link_ms();
            if (!diag_started || diag_now - diag_at >= 5000u) {
                char row[420];
                diag_started = 1; diag_at = diag_now;
                row[0] = 0; (void)xp_route_stream_diag(row, sizeof row);
                printf("DCESTREAM ms=%lu tphase=%u terr=%u sphase=%u rx_ago=%lu used=%u fsz=%u rxB=%lu txB=%lu txq=%u udp_ign=%lu polls_res=%d | %s\n",
                    (unsigned long)diag_now, (unsigned)l->transport.phase, (unsigned)l->transport.error, (unsigned)l->session.phase,
                    (unsigned long)(diag_now - l->transport.last_receive), (unsigned)l->session.used, (unsigned)l->session.frame_size,
                    (unsigned long)l->transport.received_bytes, (unsigned long)l->transport.sent_bytes, (unsigned)l->transport.tx_size,
                    (unsigned long)l->transport.ignored_datagrams, result, row);
            }
        }
#endif
        if (l->failure) opence_lobby_end(l);
        else if (l->session.phase == OPENCE_REJECTED) {
            l->rejection = (uint8_t)(l->session.rejection_reason < 0 || l->session.rejection_reason > 255 ? 255 : l->session.rejection_reason);   /* L8: 256 never reads as 0 (VERSION) */
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
        printf("QAREJECT reason=%u phase=%d ms=%lu\n",(unsigned)l->rejection,(int)l->session.phase,(unsigned long)net_link_ms());
#endif
            fail(l, OPENCE_LOBBY_REFUSED);
        } else if (result < 0 || l->session.phase >= OPENCE_CLOSED) {
            l->transport_error = l->transport.error;
            if (postgame_end(l, result)) opence_lobby_end(l);   /* the match was decided: an orderly close, not CONNECTION LOST */
            else fail(l, OPENCE_LOBBY_TRANSPORT);
        } else if (!l->finished) {
            settings(l);
#if DCE_OPENCE_WORLD_PROBE
            if (l->failure) opence_lobby_end(l);
            else probe_poll(l);
#endif
        }
    }
    return l->phase;
}
#else /* POC-ONLY BASELINE */
/* See opence_lobby.h. Default admission cannot launch a map. The separately
 * gated private world probe grants no gameplay capability. Data verification,
 * admission, loading, object construction and gameplay remain separate facts. */
#include "opence_lobby.h"
#include "../mp_data.h"
#include "../map_mp.h"
#include "../disc_prompt.h"   /* DISC GATE (GD-ROM images): disc_gate_ready */
#include "../net.h"
#include "net_wait.h"
#include <stdio.h>
#include <string.h>

/* D1/O4: packet 18 (graceful exit from the pregame lobby) is still being written in CLOSING; bounded by OPENCE_LEAVE_WAIT_MS (one lobby at a time, like close_started_ms). */
static uint8_t leaving;
#define OPENCE_LEAVE_WAIT_MS 1000u

int opence_lobby_begin(opence_lobby_t *l, const char *player, uint32_t ip,
                       uint16_t port, uint32_t generation) {
    if (!l) return -1;
    dce_memset(l, 0, sizeof *l);
    leaving = 0;
    l->phase = OPENCE_LOBBY_CLOSED;
    if (!player || !generation || !ip || !(ip >> 24) ||
        (ip >> 24) >= 224u || !port || (net_link_state() != NET_L_DOWN && !(net_link_state() == NET_L_UP && net_link_is_held()))) return -1;   /* F-NET-CONNECT-FIRST: or the UP link the MULTIPLAYER menus hold */
    l->generation = generation; l->host_ip = ip; l->host_port = port;
    if (!opence_transport_init(&l->transport, &l->session,
            opence_transport_socket_io(), NULL, "Halo DCE", player,
            l->udp, sizeof l->udp)) return -1;
#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
    if (!disc_gate_ready("/cd/MP.BIN")) { opence_transport_close(&l->transport); return -1; }   /* DISC GATE: as the map check above */
#endif
    if (mp_data_begin_native(MAP_MP_DEFAULT, &l->content) < 0) {
        opence_transport_close(&l->transport);
        return -1;
    }
    l->data_pending = 1; l->phase = OPENCE_LOBBY_CHECK;
    return 0;
}

static uint32_t close_started_ms;
static void leave_done(opence_lobby_t *l, const char *how) {
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    printf("XPLEAVE exit=%s by=%u ms=%lu\n", !l->transport.leave ? how : l->transport.phase != OPENCE_TRANSPORT_STREAM ? "failed" : !l->transport.tx_size ? "sent" : how, (unsigned)l->failure,
           (unsigned long)(uint32_t)(net_link_ms() - close_started_ms));
#else
    (void)how;
#endif
    opence_transport_close(&l->transport); /* before network-stack teardown */
}
void opence_lobby_end(opence_lobby_t *l) {
#if DCE_OPENCE_WORLD_PROBE
    if (l) dce_memset(&l->probe_clock,0,sizeof l->probe_clock);
#endif
    if (!l || l->phase >= OPENCE_LOBBY_CLOSING) return;
    if (l->data_pending) mp_data_cancel();
    close_started_ms = net_wait_start(net_link_ms());
    l->phase = OPENCE_LOBBY_CLOSING;
    if (opence_transport_leave(&l->transport)) leave_done(l, "none");
    else leaving = 1;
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
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    printf("XPPROFILE result=%d revision=%lu rule236=%u delta=%u\n", result, (unsigned long)s->revision, (unsigned)s->settings.map_rules[236], (unsigned)opence_session_delta(s));   /* #503: once a revision (profile_revision) */
#endif
#if DCE_OPENCE_WORLD_PROBE
    if (l->probe_taken) {
        if (!opence_lobby_probe_current(l)) l->failure=OPENCE_LOBBY_DATA;
        return;
    }
    l->probe_valid=0;
    /* Probe scope is deliberately on-foot only. Vehicle construction and
     * gameplay are not granted by a successful native admission. */
    if (l->verified && l->profile.profile==OPENCE_PROFILE_ON_FOOT &&
        result==OPENCE_CONTENT_MISSING_CAPABILITY) l->probe_valid=1;
#endif
}

#if DCE_OPENCE_WORLD_PROBE
static int probe_clock_start(opence_lobby_t *l) {
    if (!opence_lobby_probe_current(l) || !l->probe_taken || !l->world ||
        !l->world->active || l->world->failure ||
        memcmp(&l->world->ticket,&l->probe_ticket,sizeof l->probe_ticket) ||
        l->session.phase!=OPENCE_LOADED ||
        l->session.loaded_revision!=l->probe_ticket.revision) return 0;
    /* LOADED becomes true only after transport finishes the real CLIENT_LOADED
     * write (session_sent), including when packet20 follows in the same poll.
     * Chupathingy (pin 93e5a61c) network_client_manager.c:1953-2062 network_game_client_game_has_started (sends client_loaded); game_time.c:476-533 (client catch-up guard). */
    if (!l->probe_clock.gate.active) {
        opence_clock_start(&l->probe_clock.gate);
        l->probe_clock.decision=OPENCE_CLOCK_HOLD;
    }
    return 1;
}
#endif
static void event(void *context, unsigned medium, const opence_session_event_t *e) {
    opence_lobby_t *l = context;
    (void)medium;
    if (e->kind == OPENCE_EVENT_COUNTDOWN) l->countdown_ms = net_link_ms();   /* C7: menu_native_starts_in ages it */
#if DCE_OPENCE_WORLD_PROBE
    if (l->failure) return;
    if (l->probe_taken && (!opence_lobby_probe_current(l) ||
        (l->world && (!l->world->active || l->world->failure ||
         memcmp(&l->world->ticket,&l->probe_ticket,sizeof l->probe_ticket))))) {
        l->failure=OPENCE_LOBBY_DATA; return;
    }
    if (e->kind==OPENCE_EVENT_PACKET && e->packet_kind==20 && probe_clock_start(l)) {
        opence_clock_update_t update;
        if (medium!=OPENCE_TRANSPORT_TCP || !opence_clock_decode(&update,e->frame,e->size)) {
            l->failure=OPENCE_LOBBY_DATA; return;
        }
        /* Borrowed session.frame dies at the next feed. Copy scalar facts NOW;
         * no retained frame pointer, no distributed-header/host clock conflation.
         * Native client1631-1681 accepts even older update numbers; invalid
         * times still advance next_update_number but never release first hold. */
        opence_probe_clock_t *c=&l->probe_clock;
        c->host=update; c->seen=1;
        c->time_valid=update.game_time>=0 && update.game_time<=OPENCE_CLOCK_MAX_TIME;
        c->decision=(uint8_t)opence_clock_observe(&c->gate,(uint32_t)l->probe_tick,&update,&c->correction_target);
        if (c->decision==OPENCE_CLOCK_CORRECT) c->correction_required=1;
        /* Frozen presentation owns no simulation/history. Retain correction as
         * a prerequisite; do NOT assign gameplay.tick or notify completion. */
    }
    /* Chupathingy network_messages.h (pin 93e5a61c): in-game roster changes, game over and
     * postgame/pregame transitions require a new load/session contract. The
     * read-only probe returns through ordinary teardown instead of retaining
     * stale actors or pretending to implement rematch or migration. */
    if (l->probe_taken && e->kind==OPENCE_EVENT_PACKET &&
        (e->packet_kind==21 || e->packet_kind==22 || e->packet_kind==23 ||
         e->packet_kind==30 || e->packet_kind==31)) l->failure=OPENCE_LOBBY_DATA;
    if (e->kind==OPENCE_EVENT_DISTRIBUTED && l->world && l->session.phase==OPENCE_LOADED) {
        if (opence_world_take(l->world,e->frame,e->size,
                medium==OPENCE_TRANSPORT_TCP?OPENCE_DIST_TCP:OPENCE_DIST_UDP)<0)
            l->failure=OPENCE_LOBBY_DATA;
    }
#endif
    if (e->kind == OPENCE_EVENT_REJECTED) {
        l->rejection = (uint8_t)(l->session.rejection_reason < 0 || l->session.rejection_reason > 255 ? 255 : l->session.rejection_reason);   /* L8: 256 never reads as 0 (VERSION) */
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
        printf("QAREJECT reason=%u phase=%d ms=%lu\n",(unsigned)l->rejection,(int)l->session.phase,(unsigned long)net_link_ms());
#endif
        l->failure = OPENCE_LOBBY_REFUSED;
    } else if (e->kind == OPENCE_EVENT_CLOSED) l->failure = OPENCE_LOBBY_TRANSPORT;
}
#if DCE_OPENCE_WORLD_PROBE
static int source_read(void *context, uint32_t offset, void *out, size_t bytes) {
    opence_lobby_t *l=context;
    if (offset!=32 || bytes!=32) return 0;
    dce_memcpy(out,l->content.source_sha256,32); return 1;
}
int opence_lobby_probe_current(const opence_lobby_t *l) {
    if (!(l && l->phase==OPENCE_LOBBY_SESSION && l->verified && l->probe_valid &&
        !l->failure && l->transport.connection_generation==l->generation)) return 0;
    /* A match that is running stays running when the roster changes (the other player left or came back, v42 server 11-09: the DC left in the
     * same second as the joiner, the roster below 2 being BAD_ROSTER). The load ticket is checked against the live settings only until the world
     * is loaded; after that the host's own rules end the match (game over, pregame: packets 23, 30, 31), as for a stock client. */
    if (l->probe_taken && l->world && l->world->active) return 1;
    return opence_content_ticket_current(&l->probe_ticket,&l->session,l->generation);
}
int opence_lobby_probe_loaded(opence_lobby_t *l, opence_world_t *world, int32_t loaded_tick) {
    if (!opence_lobby_probe_current(l) || !l->probe_taken || !world ||
        l->world || loaded_tick<0 || loaded_tick>OPENCE_CLOCK_MAX_TIME ||
        !world->active || world->failure ||
        memcmp(&world->ticket,&l->probe_ticket,sizeof l->probe_ticket)) return 0;
    if (!opence_session_load_complete(&l->session,l->probe_ticket.revision)) return 0;
    l->world=world; l->probe_tick=loaded_tick;
    dce_memset(&l->probe_clock,0,sizeof l->probe_clock);
    return 1; /* poll retains/retries the request through partial writes */
}
void opence_lobby_probe_detach(opence_lobby_t *l) {
    if (l) { l->world=NULL; dce_memset(&l->probe_clock,0,sizeof l->probe_clock); }
}
const opence_probe_clock_t *opence_lobby_probe_clock(const opence_lobby_t *l) {
    return opence_lobby_probe_current(l) && l->probe_taken && l->world &&
        l->world->active && !l->world->failure &&
        !memcmp(&l->world->ticket,&l->probe_ticket,sizeof l->probe_ticket) &&
        l->session.phase==OPENCE_LOADED && l->session.loaded_revision==l->probe_ticket.revision &&
        l->probe_clock.gate.active ? &l->probe_clock : NULL;
}
static void probe_poll(opence_lobby_t *l) {
    if (!l->probe_valid || l->failure) return;
    if (l->probe_taken && (!opence_lobby_probe_current(l) ||
        (l->world && (!l->world->active || l->world->failure ||
         memcmp(&l->world->ticket,&l->probe_ticket,sizeof l->probe_ticket))))) {
        fail(l,OPENCE_LOBBY_DATA); return;
    }
    if (!l->probe_taken && !opence_lobby_probe_current(l)) {
        if (!opence_content_world_ticket(&l->probe_ticket,&l->session,l->generation,
                &l->profile,&l->content.view,source_read,l)) return;
    }
    if (l->session.phase==OPENCE_LOBBY && !l->session.precached) {
        if (opence_session_precache_complete(&l->session,l->probe_ticket.revision,OPENCE_CONTENT_ALL))
            opence_transport_request(&l->transport,OPENCE_REQUEST_PRECACHE);
    }   /* C10/L7: no START of our own; only a START SOONER press asks (opence_lobby_start_sooner) */
    if (l->session.phase==OPENCE_LOADING && l->world && l->session.loaded_revision==l->probe_ticket.revision)
        opence_transport_request(&l->transport,OPENCE_REQUEST_LOADED);
    (void)probe_clock_start(l);
    OPENCE_XP_MODEM_LOBBY_TELL(l);
    if (l->session.phase==OPENCE_LOADED && l->world && !l->world->synchronized &&
        (!l->probe_ready || net_link_ms()-l->probe_request_ms>=l->probe_retry_ms)) {
        uint8_t ready[8];
        /* Native kind9 requests the host's object set; it is NOT an assertion
         * that objects are synchronized (Chupathingy, pin 93e5a61c: port/linux/game/network_objects.c:4509-4532 sends client_ready; network_distributed.c:6291-6310 takes objects_synchronized).
         * Only a later kind8 after successful construction marks that fact.
         * DEPARTURE: a frozen read-only probe has no completed simulation
         * ticks. Use wall time only for native 1/2/4 second request backoff
         * (Chupathingy port/linux/game/network_objects.c:4509 network_objects_client_tick, ready interval doubled), never for inputs. */
        size_t n=opence_dist_frame(ready,sizeof ready,OPENCE_DIST_READY,l->world->retry_objects?1:0,l->probe_tick,NULL,0,
            OPENCE_DIST_TCP,OPENCE_DIST_FROM_CLIENT);
        if (n && opence_transport_reliable(&l->transport,ready,n)>0) {
            l->probe_request_ms=net_link_ms();
            l->probe_retry_ms=!l->probe_ready?1000:l->probe_retry_ms<4000?l->probe_retry_ms*2:4000;
            l->probe_ready=1;
            l->world->retry_objects=0;
        }
    }
}
#endif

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
                    if (net_link_state() == NET_L_DOWN && net_link_open(0, NULL) < 0) fail(l, OPENCE_LOBBY_NETWORK);
                    else l->phase = OPENCE_LOBBY_LINK;
                }
            }
        }
    }
    const int link = net_link_state();
    if (l->phase == OPENCE_LOBBY_CLOSING) {
        if (leaving) {
            if (!opence_transport_leave(&l->transport) && !net_wait_expired(close_started_ms, net_link_ms(), OPENCE_LEAVE_WAIT_MS)) return l->phase;
            leaving = 0; leave_done(l, "timeout");
        }
        if (!l->data_pending) {
            if (link == NET_L_DOWN || (link == NET_L_UP && net_link_is_held())) l->phase = OPENCE_LOBBY_CLOSED;   /* F-NET-CONNECT-FIRST: the session is over, the held link stays */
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
            l->rejection = (uint8_t)(l->session.rejection_reason < 0 || l->session.rejection_reason > 255 ? 255 : l->session.rejection_reason);   /* L8: 256 never reads as 0 (VERSION) */
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
        printf("QAREJECT reason=%u phase=%d ms=%lu\n",(unsigned)l->rejection,(int)l->session.phase,(unsigned long)net_link_ms());
#endif
            fail(l, OPENCE_LOBBY_REFUSED);
        } else if (result < 0 || l->session.phase >= OPENCE_CLOSED) {
            l->transport_error = l->transport.error; fail(l, OPENCE_LOBBY_TRANSPORT);
        } else {
            settings(l);
#if DCE_OPENCE_WORLD_PROBE
            if (l->failure) opence_lobby_end(l);
            else probe_poll(l);
#endif
        }
    }
    return l->phase;
}
#endif /* POC-ONLY END */
