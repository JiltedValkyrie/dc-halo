/* src/net/menu_net.c (F-NET-JOIN-UI, MP ELF only: mk/mp.mk, outside the Makefile wildcard of src/ files): the MULTIPLAYER HOST / JOIN / LEAVE pages' link.
 * One mp_lobby_t (src/mp_lobby.h, bounded static state, no heap); menu.c calls these through weak hooks (menu.h), so a host test of menu.c alone links without it.
 *
 * Each frame menu_net_tick polls the link and the session and copies what the pages draw into m->mp_net (menu_t: the page cache sees a change). A failed link
 * is closed here at once (Senior 2026-11-03: host / join refuse a FAILED link, so the player's next HOST / JOIN opens a fresh one, never a redial loop);
 * its error and CONNECTION LOST stay on the page until the next HOST / JOIN.
 *
 * Who the player is on the wire (HELLO / WELCOME): the callsign is the OUTPOST profile's (m->op.tag, 1-4 characters; "SPARTAN" when there is none, Lead 2026-11-03: CE has no default player name, SPARTAN is the human default of MP_BOT_NAMES.md), the colour
 * the team's in TEAM SLAYER (RED / BLUE, OpenCE game_engine.c:7150 team colour) else the profile's (m->op.colour, a hue, outpost_profile.h opp_colour_argb).
 * The build fingerprint hashes the actual boot executable; selected map files are verified by mp_data before admission.
 * The menu owns the only controller; main.c must not tick a second lobby. Online LOAD dispatch never substitutes an offline launch. */
#define MENU_NET_IMPLEMENTATION
#include "../menu.h"
#include "../net_play.h"
#include "../mp_lobby.h"
#include "../mp_net.h"
#include "directory_runtime.h"
#include "directory_publish.h"
#include "directory_relay.h"
#include "directory_setup.h"
#include <string.h>
#if DCE_OPENCE
#include "opence_lobby.h"
#include "../map_mp.h"
static opence_lobby_t *native; /* 4 B, paid by discarded 12 B icon header */
#endif

#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0
#endif

#define NET_POLL_GAP_ROW_MS 3000u
#define MENU_NET_HUE_RED 0u      /* opp_colour_argb hues: 0 red, 170 blue (240 degrees) */
#define MENU_NET_HUE_BLUE 170u

static mp_lobby_t lobby;
static uint8_t directory_leave_pending;
static uint8_t online_action; /* 1 refresh,2 host; never manual direct connect */
static uint32_t online_generation,online_stamp;
#define np lobby.play
static int host_open(menu_t *m);
static uint32_t online_identity(const menu_t *m,unsigned action) {
    uint32_t h=2166136261u;
    const unsigned values[]={action,(unsigned)m->page,(unsigned)m->mp_row,(unsigned)menu_mp_crossplay_on(m),
        action==2?(unsigned)m->mp_map:0,action==2?(unsigned)m->mp_type:0,
        action==2?(unsigned)m->mp_score:0,action==2?(unsigned)m->mp_team:0,
        action==2?(unsigned)m->op.colour:0};
    for(unsigned i=0;i<sizeof values/sizeof *values;i++)h=(h^values[i])*16777619u;
    if(action==2)for(unsigned i=0;i<OPS_TAG_LEN;i++)h=(h^(unsigned char)m->op.tag[i])*16777619u;
    return h;
}
const struct directory_setup_view *menu_online_view(void) {return directory_setup_view();}
void menu_online_cancel(void) {
    if(online_action||!directory_setup_drained()) {
        online_action=0;directory_setup_cancel();
    }
}
static int online_begin(menu_t *m,unsigned action) {
    if(online_action) {
        const directory_setup_view_t *v=directory_setup_view();
        if(v->state==DSET_CHECKING)return 1;
        /* CHECK VMU retries validation only. KOS may reuse the same device
         * pointer after removal/reinsertion; no private setup is implied. */
    }
    directory_runtime_cancel();
    online_generation=directory_setup_begin(action==2);if(!online_generation)return -1;
    online_action=(uint8_t)action;online_stamp=online_identity(m,action);
    /* A platform test can complete immediately; real VMU checks are async. */
    if(directory_setup_view()->state==DSET_READY){online_action=0;return 0;}
    return 1;
}
static void online_poll(menu_t *m) {
    if(online_action&&online_stamp!=online_identity(m,online_action))menu_online_cancel();
    if(directory_runtime_drained()&&directory_publish_drained())directory_setup_poll();
    const directory_setup_view_t *v=directory_setup_view();
    m->mp_setup_revision=v->revision;
    if(!online_action||!directory_setup_drained()||v->generation!=online_generation)return;
    if(directory_setup_device_changed()) {
        online_generation=directory_setup_begin(online_action==2);return;
    }
    if(v->state!=DSET_READY)return;
    const unsigned action=online_action;online_action=0;
    if(action==1)directory_runtime_refresh(menu_mp_crossplay_on(m)?DB_PROTOCOL_NATIVE:DB_PROTOCOL_DCE);
    else if(!host_open(m)){m->page=PAGE_MP_HOST;m->mp_start_wait=0;}
}

static void directory_host_poll(void) {
    if(!directory_leave_pending&&lobby.checked&&!lobby.preparing&&!lobby.data_error&&
       np.opened&&np.started&&np.role==NET_ROLE_HOST&&net_link_state()==NET_L_UP&&mp_lobby_publish_open(&lobby)) {
        const net_match_t *match=net_play_match(&np);
        directory_publish_info_t info={0};
        info.build=np.build;info.map_crc=match->map_crc;info.port=net_link_port();
        info.map=match->map;info.mode=match->gametype;info.score=match->score;
        info.players=net_play_joined(&np)?2:1;
        memcpy(info.name,np.s.me.name,NET_NAME_LEN);
        directory_publish_poll(&info);
    } else directory_publish_poll(NULL);
}

static void menu_net_me(const menu_t *m, net_player_t *me) {
    memset(me, 0, sizeof *me);
    me->colour = m->mp_type ? (m->mp_team ? MENU_NET_HUE_BLUE : MENU_NET_HUE_RED) : m->op.colour;
    size_t n = 0;
    while (n < OPS_TAG_LEN && m->op.tag[n]) n++;
    memcpy(me->name, n ? m->op.tag : "SPARTAN", n ? n : sizeof "SPARTAN" - 1);   /* no terminator copied: the memset keeps one */
}

/* a new HOST / JOIN: what the last link left on the page goes */
static void menu_net_fresh(menu_t *m) { m->mp_net.error = 0; m->mp_net.lost = 0; m->mp_net.reason = 0; }

/* Guest through the relay. Token first, then the lobby, so game HELLO's 10 s clock never waits on
 * HTTPS. Hello repeats each 2 s until WELCOME: a lost one costs a retry, and repeats hold the relay's
 * 20 s guest timer through the file check. No grant (no relay, or 404): direct, the same lobby. */
static struct { uint32_t ip,hello_due;uint16_t port;uint8_t pending,armed,hello[24]; } relay_guest;
static void relay_guest_stop(void) {
    if(relay_guest.pending)directory_relay_cancel();
    relay_guest.armed=0;
}
static void relay_guest_poll(menu_t *m) {
    if(relay_guest.pending) {
        directory_dce_join_t join;
        const int r=directory_relay_poll(&join);
        if(r) {
            const int cancelled=directory_relay_was_cancelled();
            relay_guest.pending=0;directory_relay_release();
            if(!cancelled) {
                if(r>0) {
                    memcpy(relay_guest.hello,"DCERLY2",8);memcpy(relay_guest.hello+8,join.token,16);
                    relay_guest.ip=join.ip;relay_guest.port=join.port;relay_guest.armed=1;relay_guest.hello_due=net_link_ms();
                }
                net_player_t me;menu_net_me(m,&me);
                if(mp_lobby_open(&lobby,NET_ROLE_GUEST,NULL,&me,relay_guest.ip,relay_guest.port,SERIAL_VERBOSE)<0){m->mp_net.lost=1;relay_guest.armed=0;}
            }
        }
    }
    if(!relay_guest.armed)return;
    if((!lobby.preparing&&!np.opened)||net_play_joined(&np)){relay_guest.armed=0;return;}
    if(net_link_state()==NET_L_UP&&(int32_t)(net_link_ms()-relay_guest.hello_due)>=0) {
        (void)net_link_send(relay_guest.ip,relay_guest.port,relay_guest.hello,24);relay_guest.hello_due=net_link_ms()+2000;
    }
}

int mp_net_poll(mp_net_data_fn on_data, void *user) {
#if DCE_OPENCE
    if (native) { opence_lobby_poll(native); return NET_PLAY_OFF; }
#endif
#if SERIAL_VERBOSE
    /* Test images: a poll gap near the peer's 15 s drop timer (uninterruptible load step). */
    static uint32_t last_poll;
    const uint32_t poll_now=net_link_ms();
    if(np.opened&&last_poll&&poll_now-last_poll>=NET_POLL_GAP_ROW_MS)printf("NET %c poll gap %lu ms (peer drops at %u)\n",np.tag,(unsigned long)(poll_now-last_poll),NET_DROP_MS);
    last_poll=poll_now;
#endif
    const int status=mp_lobby_poll(&lobby, on_data, user);
    directory_host_poll();return status;
}

int mp_net_directory_drained(void) { return directory_publish_drained(); }
int mp_net_clock_offset(int32_t *offset) {
    if (!np.started || !np.s.srtt) return 0;
    *offset = np.s.peer_clock_offset; return 1;
}
int mp_net_can_start(void) {
#if DCE_OPENCE
    if (native) return 0;
#endif
    return mp_lobby_can_start(&lobby);
}
int mp_net_start(void) {
#if DCE_OPENCE
    if (native) return 0;
#endif
    return mp_lobby_start(&lobby);
}
int menu_net_start(void) { return mp_net_start(); }
int menu_net_load_ready(void) {
#if DCE_OPENCE
#if DCE_OPENCE_WORLD_PROBE
    if (native) return opence_lobby_probe_current(native) && !native->probe_taken && native->session.phase==OPENCE_LOADING;
#else
    if (native) return 0; /* real native loader/object integration still pending */
#endif
#endif
    return lobby.checked && !lobby.preparing && !lobby.data_error &&
        np.opened && np.link == NET_L_UP && net_link_state() == NET_L_UP && net_play_joined(&np) &&
        net_pregame_bind(&lobby.pending.game, &np.s) &&
        lobby.pending.game.phase >= NET_PRE_LOAD && !lobby.pending.game.load_taken;
}
#if DCE_OPENCE_WORLD_PROBE
opence_lobby_t *mp_net_native_probe_take(void) {
    if (!native || !menu_net_load_ready()) return NULL;
    native->probe_taken=1; return native;
}
void mp_net_native_probe_finish(opence_lobby_t *l) {
    if (l && l==native) { opence_lobby_probe_detach(l); l->probe_taken=0; opence_lobby_end(l); }
}
#endif

/* Compare the whole agreed match, not just map/CRC or the current phase. The
 * nonce distinguishes a guest that rejoined while this loader was busy. */
static int mp_net_ticket_current(const mp_net_ticket_t *t) {
#if DCE_OPENCE
    if (native) return 0;
#endif
    if (!t || t->role != np.role || t->proto != np.s.proto || !np.started || !np.opened) return 0;
    const net_match_t *m = net_play_match(&np);
    const uint32_t nonce = np.role == NET_ROLE_HOST ? np.s.peer_nonce : np.s.nonce;
    return t->nonce == nonce && t->match.slot == m->slot && t->match.map == m->map &&
           t->match.gametype == m->gametype && t->match.score == m->score &&
           t->match.seed == m->seed && t->match.map_crc == m->map_crc;
}

int mp_net_take_load(mp_net_ticket_t *t) {
#if DCE_OPENCE
    if (native) return 0;
#endif
    if (!t || !lobby.checked || lobby.preparing || lobby.data_error ||
        !np.opened || np.link != NET_L_UP || net_link_state() != NET_L_UP || !net_play_joined(&np) ||
        !net_pregame_bind(&lobby.pending.game, &np.s) ||
        !net_pregame_take_load(&lobby.pending.game)) return 0;
    memset(t, 0, sizeof *t);
    t->match = *net_play_match(&np); t->role = (uint8_t)np.role;
    t->local_link = np.s.link; t->peer_link = np.s.peer_link; t->proto = np.s.proto;
    t->nonce = lobby.pending.game.nonce;
    const int local = np.role == NET_ROLE_HOST ? 0 : 1;
    t->player[local] = np.s.me; t->player[local ^ 1] = np.s.peer;
    return 1;
}

int mp_net_match_state(const mp_net_ticket_t *t) {
    if (!mp_net_ticket_current(t) || !lobby.checked || lobby.preparing || lobby.data_error ||
        np.link != NET_L_UP || net_link_state() != NET_L_UP || !net_play_joined(&np) ||
        !net_pregame_bind(&lobby.pending.game, &np.s) ||
        !lobby.pending.game.load_taken || lobby.pending.game.phase < NET_PRE_LOAD) return -1;
    return lobby.pending.game.phase == NET_PRE_RUN;
}

int mp_net_loaded(const mp_net_ticket_t *t) {
    if (mp_net_match_state(t) < 0) return 0;
    if (lobby.pending.game.phase >= NET_PRE_LOADED) return 1;
    return net_pregame_loaded(&lobby.pending.game, np.role);
}

unsigned mp_net_send(const mp_net_ticket_t *t, int kind, const void *data, unsigned len) {
    if (!data || !len || len > NET_MAX_PAYLOAD || mp_net_match_state(t) != 1) return 0;
    const int state_kind = t->role == NET_ROLE_HOST ? NET_K_SNAP : NET_K_INPUT;
    const int damage_kind = t->role == NET_ROLE_HOST ? NET_K_DAMAGE : NET_K_DAMAGE_ACK;
    if (kind != state_kind && (t->proto != NET_PROTO || (kind != damage_kind && !(kind == NET_K_ITEMS && t->role == NET_ROLE_HOST)))) return 0;
    return net_play_send(&np, kind, data, len);
}

int mp_net_playing(const mp_net_ticket_t *t) {
    if (mp_net_match_state(t) != 1) return 0;
    net_pregame_playing(&lobby.pending.game);
    return 1;
}

void mp_net_finish(const mp_net_ticket_t *t, int reason) {
    if (mp_net_ticket_current(t)) mp_lobby_end(&lobby, reason, 0);
}

#if DCE_OPENCE
int menu_net_crossplay(menu_t *m, int enabled) {
    if (!m || native || lobby.preparing || np.opened || net_link_state() != NET_L_DOWN) return -1;
    m->mp_crossplay = enabled != 0;
    memset(&m->mp_net, 0, sizeof m->mp_net);
    return 0;
}

static void native_tick(menu_t *m) {
    menu_net_view_t *v = &m->mp_net;
    if (!native) { v->busy = 0; return; } /* keep the last refusal on screen */
    opence_lobby_poll(native);
    memset(v, 0, sizeof *v);
    v->ind.ping_ms = NET_PING_NONE;
    v->busy = native->phase != OPENCE_LOBBY_CLOSED;
    v->checking = native->data_pending ? (native->phase == OPENCE_LOBBY_CLOSING ? 3 : 1) : 0;
    v->verified = native->verified;
    v->data_error = native->failure == OPENCE_LOBBY_DATA ? NET_R_MAP : 0;
    v->error = native->link_error;
    v->trying = (uint8_t)net_link_trying();
    const int up = net_link_state() == NET_L_UP;
    v->link = up ? (uint8_t)net_link_type() : 0;
    /* Listed host: the relay is the address. Only a host the directory cannot list shows one. */
    v->ip = up && (directory_setup_view()->state!=DSET_READY || directory_publish_failed()) ? net_link_ip() : 0; v->port = up ? net_link_port() : 0;
    if (native->phase == OPENCE_LOBBY_CLOSING) {
        v->status = NET_PLAY_CLOSING; v->ind.state = NET_IND_LEAVING;
    } else if (native->phase == OPENCE_LOBBY_LINK) {
        v->status = NET_PLAY_CONNECTING; v->ind.state = NET_IND_CONNECTING;
    } else if (native->phase == OPENCE_LOBBY_SESSION) {
        opence_session_t *s = &native->session;
        v->status = s->settings_valid ? NET_PLAY_JOINED : NET_PLAY_JOINING;
        v->ind.state = s->settings_valid ? NET_IND_ONLINE : NET_IND_JOINING;
        /* No native latency/quality estimate is measured by admission. */
        if (s->settings_valid) v->ind.quality = 255;
        if (s->settings_valid) {
            const int profile = -(int)native->profile_result;
            v->reason = profile == OPENCE_CONTENT_BAD_ROSTER || profile == OPENCE_CONTENT_BAD_STATE ? MENU_NATIVE_WAIT_PLAYER :
                profile == OPENCE_CONTENT_MISSING_CAPABILITY ? MENU_NATIVE_GAME_PENDING : MENU_NATIVE_UNSUPPORTED;
            v->players = s->settings.player_count;
            for (unsigned i = 0; i < v->players; i++) {
                net_play_slot_t *sl = &v->slots[i];
                const uint8_t *p = s->settings.players[i];
                sl->present = 1; sl->is_you = p[28] == s->machine; sl->ping_ms = NET_PING_NONE;
                for (unsigned c = 0; c < 12 && c < NET_NAME_LEN; c++) {
                    const unsigned cp = p[c * 2] | (unsigned)p[c * 2 + 1] << 8;
                    if (!cp) break;
                    sl->name[c] = cp >= 32 && cp < 127 ? (char)cp : '?';
                }
            }
            /* Show setup only after the exact native profile was recognized. */
            if (profile == OPENCE_CONTENT_MISSING_CAPABILITY) {
                v->match.map = MAP_MP_DEFAULT; v->match.gametype = 0; v->match.score = 15;
            }
        }
    }
    if (native->phase == OPENCE_LOBBY_CLOSED) {
#if DCE_OPENCE_WORLD_PROBE
        if (native->probe_taken) return; /* loader/world borrower still owns this loan */
#endif
        if (native->failure) {
            v->reason = native->failure == OPENCE_LOBBY_REFUSED ? MENU_NATIVE_REJECTED : MENU_NATIVE_CONNECTION;
            v->status = native->failure == OPENCE_LOBBY_REFUSED ? NET_PLAY_REFUSED : NET_PLAY_LOST;
            v->lost = native->failure != OPENCE_LOBBY_DATA; v->ind.state = v->lost ? NET_IND_LOST : NET_IND_NONE;
        }
        menu_native_arena_release(native); native = NULL;
    }
}
#endif

void menu_net_tick(menu_t *m) {
    directory_runtime_poll();
    online_poll(m);
    relay_guest_poll(m);
    if(directory_leave_pending&&directory_runtime_drained()&&directory_publish_drained()&&directory_setup_drained()&&directory_relay_drained()) {
        directory_leave_pending=0;menu_net_leave();
    }
    const directory_browser_view_t *directory=directory_runtime_view();
    if(m->mp_directory_revision!=directory->revision) {
        m->mp_directory_revision=directory->revision;
        if(m->page==PAGE_MP_BROWSER&&directory->state!=DB_LOADING) {
            m->mp_row=0;
            for(unsigned i=0;i<directory->count;i++)if(directory->rows[i].joinable){m->mp_row=(int)i+2;break;}
        }
    }
#if DCE_OPENCE
    if (m->mp_crossplay || native) {
        native_tick(m);
        m->mp_net.busy |= !directory_runtime_drained() || net_link_state()!=NET_L_DOWN;
        return;
    }
#endif
    menu_net_view_t *v = &m->mp_net;
    const int st = mp_net_poll(NULL, NULL);
    if (st == NET_PLAY_LINK_FAILED) {
        v->error = (uint8_t)net_link_error();
        menu_net_leave(); /* drains directory HTTPS before closing failed link */
    }
    if (net_play_take_lost(&np)) v->lost = 1;
    v->ind = net_play_indicator(&np);
    v->status = (uint8_t)(relay_guest.pending ? NET_PLAY_JOINING : st);
    v->trying = (uint8_t)net_link_trying();
    v->busy = (uint8_t)(mp_lobby_busy(&lobby) || !directory_runtime_drained() || !directory_publish_drained() || !directory_setup_drained() || !directory_relay_drained() || net_link_state()!=NET_L_DOWN);
    v->checking = lobby.preparing; v->data_error = lobby.data_error; v->verified = lobby.checked;
    v->can_start = (uint8_t)mp_net_can_start();
    const int up = net_link_state() == NET_L_UP;
    v->link = up ? (uint8_t)net_link_type() : (uint8_t)NET_LINK_NONE;
    v->ip = up ? net_link_ip() : 0;
    v->port = up ? net_link_port() : 0;
    if (np.started) v->reason = (uint8_t)net_play_reason(&np);
    v->match = np.role == NET_ROLE_GUEST && net_play_joined(&np) ? *net_play_match(&np) : (net_match_t){ 0 };
    v->players = (uint8_t)net_play_slots(&np, v->slots);
}

int menu_net_host(menu_t *m) {
    if(!m||menu_mp_crossplay_on(m)||lobby.preparing||!directory_publish_drained()||net_link_state()==NET_L_CLOSING)return -1;
    const int setup=online_begin(m,2);return setup?setup:host_open(m);
}
static int host_open(menu_t *m) {
    directory_runtime_cancel();
    if(!directory_runtime_drained()||!directory_publish_drained())return -1;
#if DCE_OPENCE
    if (native || m->mp_crossplay) return -1; /* this client joins a native host */
#endif
    net_player_t me;
    menu_net_me(m, &me);
    const net_match_t match = { 1, (uint8_t)m->mp_map, (uint8_t)m->mp_type, (uint8_t)menu_mp_score(m->mp_score), net_link_ms() | 1u, 0u };   /* filled from verified map bytes before listening */
    menu_net_fresh(m);
    return mp_lobby_open(&lobby, NET_ROLE_HOST, &match, &me, 0, 0, SERIAL_VERBOSE);
}

int menu_net_join(menu_t *m) {
    menu_online_cancel(); /* direct LAN/manual connect has no VMU prerequisite */
    directory_setup_poll();
    if(!directory_setup_drained())return -1;
    directory_runtime_cancel();
    relay_guest_stop();
    if(!directory_runtime_drained()||!directory_publish_drained()||!directory_relay_drained())return -1;
    const uint32_t ip = menu_mp_join_ip(m);
    const uint16_t port = menu_mp_join_port(m);
    if (!ip || !port) return -1;
    net_player_t me;
    menu_net_me(m, &me);
#if DCE_OPENCE
    if (m->mp_crossplay) {
        if (native) return native->host_ip == ip && native->host_port == port && native->phase < OPENCE_LOBBY_CLOSING ? 0 : -1;
        if (lobby.preparing || np.opened || net_link_state() != NET_L_DOWN) return -1;
        uint32_t generation = 0;
        native = menu_native_arena_acquire(sizeof *native, &generation);
        if (!native) { m->mp_net.error = NET_E_NOMEM; return -1; }
        memset(&m->mp_net, 0, sizeof m->mp_net);
        if (opence_lobby_begin(native, me.name, ip, port, generation) < 0) {
            menu_native_arena_release(native); native = NULL;
            m->mp_net.data_error = NET_R_MAP; return -1;
        }
        native_tick(m); return 0;
    }
#endif
    menu_net_fresh(m);
    return mp_lobby_open(&lobby, NET_ROLE_GUEST, NULL, &me, ip, port, SERIAL_VERBOSE);
}

void menu_net_end(void) {
    directory_publish_stop();
#if DCE_OPENCE
    if (native) { opence_lobby_end(native); return; }
#endif
    mp_lobby_end(&lobby, NET_R_QUIT, 0);
}
void menu_net_leave(void) {
    menu_online_cancel();directory_setup_poll();
    directory_runtime_cancel();
    relay_guest_stop();
    directory_publish_stop();directory_publish_poll(NULL);
    if(!directory_runtime_drained()||!directory_publish_drained()||!directory_setup_drained()||!directory_relay_drained()){directory_leave_pending=1;return;}
#if DCE_OPENCE
    if (native) { opence_lobby_end(native); return; }
#endif
    mp_lobby_end(&lobby, NET_R_QUIT, 1);
}

void menu_directory_refresh(menu_t *m) {
    if(!m||lobby.preparing||np.opened)return;
#if DCE_OPENCE
    if(native)return;
#endif
    if(!online_begin(m,1))directory_runtime_refresh(menu_mp_crossplay_on(m)?DB_PROTOCOL_NATIVE:DB_PROTOCOL_DCE);
}
void menu_directory_cancel(void) {
    menu_online_cancel();
    directory_runtime_cancel();
}
const struct directory_browser_view *menu_directory_view(void) { return directory_runtime_view(); }
int menu_directory_join(menu_t *m,unsigned row) {
    directory_dce_entry_t entry;
    if(!m||!directory_runtime_select_dce(row,&entry))return -1;
    directory_runtime_cancel();directory_runtime_poll();
    if(!directory_runtime_drained()||!directory_relay_drained())return -1;
    m->mp_map=entry.map;m->mp_type=entry.mode;
    m->mp_score=entry.score==10?0:entry.score==15?1:entry.score==25?2:3;
    net_player_t me;menu_net_me(m,&me);menu_net_fresh(m);
    relay_guest.ip=entry.ip;relay_guest.port=entry.port;relay_guest.armed=0;
    if(directory_relay_begin(entry.id)<0) {
        const int error=mp_lobby_open(&lobby,NET_ROLE_GUEST,NULL,&me,entry.ip,entry.port,SERIAL_VERBOSE);
        if(error)directory_runtime_fail(DB_ERR_JOIN);
        return error;
    }
    relay_guest.pending=1;
    return 0;
}
