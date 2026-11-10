/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "chupathingy_flow.h"
#include <string.h>

static int active(const chupa_flow_t *f) {
    return f && f->phase >= CHUPA_ADMITTING && f->phase <= CHUPA_PLAY;
}
static void phase(chupa_flow_t *f, unsigned value, uint32_t now) {
    if (f->phase != value) { f->phase = (uint8_t)value; f->entered_ms = now; }
}
static int fail(chupa_flow_t *f, unsigned reason) {
    if (!f) return -1;
    if (!f->reason) f->reason = (uint8_t)reason;
    /* Cancellation is deferred until poll/stop, outside transport callbacks. */
    f->phase = CHUPA_FAILED;
    return -1;
}
static void cancel(chupa_flow_t *f) {
    if (f->owned && f->ops && f->ops->cancel) {
        f->owned = 0;
        f->ops->cancel(f->context, f->receipt);
    }
}
static int valid_settings(const opence_session_t *s) {
    return s && s->settings_valid && s->revision &&
        s->settings_bytes == opence_session_settings_size(s);
}
int chupa_flow_current(const chupa_flow_t *f, chupa_receipt_t r) {
    return active(f) && valid_settings(f->session) && r.generation && r.revision &&
        f->receipt.generation == r.generation && f->receipt.revision == r.revision &&
        f->session->revision == r.revision;
}
int chupa_flow_begin(chupa_flow_t *f, int enabled, int available,
        opence_session_t *s, const chupa_flow_ops_t *ops, void *ctx,
        uint32_t generation, uint32_t now, int admission_only) {
    if (!f || f->busy || active(f) || f->owned) return -1;
    const uint32_t last = f->last_generation;
    memset(f, 0, sizeof *f); f->last_generation = last;
    if (!enabled) return 0;
    if (!available) return fail(f, CHUPA_UNAVAILABLE);
    if (!s || s->phase != OPENCE_IDLE || !generation || generation <= last ||
        (admission_only != 0 && admission_only != 1)) return fail(f, CHUPA_ARGUMENT);
    if (!admission_only && opence_session_network(s) != OPENCE_SESSION_NETWORK_VERSION) return fail(f, CHUPA_UNAVAILABLE);
    if (!admission_only && (!ops || !ops->verify || !ops->load || !ops->event ||
            !ops->world || !ops->tick || !ops->cancel)) return fail(f, CHUPA_GAME_BINDING);
    f->session = s; f->ops = ops; f->context = ctx;
    f->receipt.generation = generation; f->last_generation = generation;
    f->phase = CHUPA_ADMITTING; f->entered_ms = now;
    f->admission_only = (uint8_t)admission_only;
    return 1;
}
void chupa_flow_stop(chupa_flow_t *f, unsigned reason) {
    if (!f || f->busy) return;
    f->busy = 1; cancel(f); f->busy = 0;
    if (reason && !f->reason) f->reason = (uint8_t)reason;
    f->session = NULL; f->ops = NULL; f->context = NULL;
    memset(&f->receipt, 0, sizeof f->receipt);
    f->has_tick = 0;
    if (f->phase != CHUPA_FAILED) f->phase = CHUPA_ENDED;
}
int chupa_flow_event(chupa_flow_t *f, unsigned medium,
        const opence_session_event_t *e, uint32_t now) {
    if (!active(f) || f->busy || !e || !f->session || medium > 1) return -1;
    opence_session_t *s = f->session;
    if (e->kind == OPENCE_EVENT_REJECTED) {
        f->rejection = (uint16_t)s->rejection_reason;
        return fail(f, CHUPA_HOST_REFUSED);
    }
    if (e->kind == OPENCE_EVENT_CLOSED) return fail(f, CHUPA_DISCONNECTED);
    if (e->kind == OPENCE_EVENT_ACCEPTED) {
        if (medium || s->phase != OPENCE_ADMITTED || f->phase != CHUPA_ADMITTING)
            return fail(f, CHUPA_PROTOCOL);
        phase(f, CHUPA_ROSTER, now); return 1;
    }
    if (e->kind == OPENCE_EVENT_SETTINGS) {
        if (medium || !valid_settings(s) || s->phase != OPENCE_LOBBY)
            return fail(f, CHUPA_PROTOCOL);
        /* No live settings/roster changes in this bounded native profile. */
        if (f->phase >= CHUPA_LOAD) return fail(f, CHUPA_UNSUPPORTED_EVENT);
        if (f->receipt.revision && f->receipt.revision != s->revision) {
            /* Poll cancels the old receipt before a new verify begins. */
            phase(f, CHUPA_ROSTER, now);
        }
        return 1;
    }
    if (e->kind == OPENCE_EVENT_COUNTDOWN) return medium ? fail(f, CHUPA_PROTOCOL) : 1;
    if (e->kind == OPENCE_EVENT_BEGIN) {
        if (medium || f->admission_only || f->phase != CHUPA_WAIT_BEGIN ||
            !chupa_flow_current(f, f->receipt) || s->phase != OPENCE_LOADING ||
            s->content_revision != f->receipt.revision || !s->precached)
            return fail(f, CHUPA_STALE);
        phase(f, CHUPA_LOAD, now); return 1;
    }
    /* A host can send its first clock/object frame in the same transport poll
     * that finishes CLIENT_LOADED. Do not wait for another render iteration. */
    if (f->phase == CHUPA_LOAD && s->phase == OPENCE_LOADED &&
        s->loaded_revision == f->receipt.revision && chupa_flow_current(f, f->receipt))
        phase(f, CHUPA_SYNC, now);
    if (e->kind == OPENCE_EVENT_DISTRIBUTED || e->kind == OPENCE_EVENT_PACKET) {
        /* Settings fragments are explicit incomplete packet-6 events. */
        if (e->kind == OPENCE_EVENT_PACKET && (e->packet_kind == 6 || e->packet_kind == 10))
            return medium ? fail(f, CHUPA_PROTOCOL) : 1;
        if (f->admission_only || s->phase != OPENCE_LOADED ||
            (f->phase != CHUPA_SYNC && f->phase != CHUPA_PLAY) ||
            !chupa_flow_current(f, f->receipt)) return fail(f, CHUPA_UNSUPPORTED_EVENT);
        if (e->kind == OPENCE_EVENT_PACKET &&
            (e->packet_kind == 21 || e->packet_kind == 22 || e->packet_kind == 23 ||
             e->packet_kind == 30 || e->packet_kind == 31))
            return fail(f, CHUPA_UNSUPPORTED_EVENT);
        f->busy = 1;
        int result = f->ops->event(f->context, medium, e, f->receipt);
        f->busy = 0;
        return result == 1 ? 1 : fail(f, result == 0 ? CHUPA_UNSUPPORTED_EVENT : CHUPA_PROTOCOL);
    }
    return fail(f, CHUPA_PROTOCOL);
}
int chupa_flow_poll(chupa_flow_t *f, uint32_t now, int *request) {
    if (request) *request = -1;
    if (!f || !request || f->busy) return -1;
    if (f->phase == CHUPA_OFF || f->phase == CHUPA_ENDED) return 0;
    if (f->phase == CHUPA_FAILED) {
        f->busy = 1; cancel(f); f->busy = 0; return -1;
    }
    opence_session_t *s = f->session;
    if (!s || s->phase >= OPENCE_REJECTED) return fail(f, CHUPA_DISCONNECTED);
    uint32_t timeout = f->phase == CHUPA_VERIFY ? CHUPA_VERIFY_MS :
        f->phase == CHUPA_LOAD ? CHUPA_LOAD_MS :
        f->phase == CHUPA_SYNC ? CHUPA_SYNC_MS : CHUPA_LOBBY_MS;
    if (f->phase != CHUPA_PLAY && (uint32_t)(now - f->entered_ms) >= timeout)
        return fail(f, CHUPA_TIMEOUT);
    if (f->phase == CHUPA_ADMITTING) {
        if (s->phase == OPENCE_IDLE && !s->prepared) *request = OPENCE_REQUEST_JOIN;
        return 0;
    }
    if (s->phase == OPENCE_ADMITTED && !s->settings_requested && !s->prepared) {
        *request = OPENCE_REQUEST_SETTINGS; return 0;
    }
    if (!valid_settings(s)) return 0; /* incomplete replacement blocks all work */
    if (s->phase == OPENCE_LOBBY && opence_session_local_player(s) < 0) {
        if (!s->player_requested && !s->prepared && s->settings.player_count < OPENCE_XP_MODEM_PLAYERS)
            *request = OPENCE_REQUEST_PLAYER;
        else if (!s->player_requested && s->settings.player_count >= OPENCE_XP_MODEM_PLAYERS)
            return fail(f, CHUPA_CONTENT);
        return 0;
    }
    if (s->phase == OPENCE_LOBBY && f->phase <= CHUPA_VERIFY) {
        if (s->settings.player_count != OPENCE_XP_MODEM_PLAYERS) return 0;
        if (f->admission_only) return 0;
        if (f->receipt.revision != s->revision) {
            f->busy = 1; cancel(f); f->busy = 0;
            f->receipt.revision = s->revision;
            phase(f, CHUPA_VERIFY, now);
        }
        f->owned = 1; f->busy = 1;
        int result = f->ops->verify(f->context, s, f->receipt);
        f->busy = 0;
        if (result < 0) return fail(f, CHUPA_CONTENT);
        if (result == 0) return 0;
        if (result != 1 || !opence_session_precache_complete(s, f->receipt.revision, OPENCE_CONTENT_ALL))
            return fail(f, CHUPA_STALE);
        phase(f, CHUPA_WAIT_BEGIN, now);
    }
    if (!f->admission_only && f->phase >= CHUPA_WAIT_BEGIN &&
        !chupa_flow_current(f, f->receipt)) return fail(f, CHUPA_STALE);
    if (f->phase == CHUPA_WAIT_BEGIN && !s->prepared) {
        if (!s->precached) *request = OPENCE_REQUEST_PRECACHE;
        else if (!s->start_requested) *request = OPENCE_REQUEST_START;
    } else if (f->phase == CHUPA_LOAD) {
        if (s->phase == OPENCE_LOADED) { phase(f, CHUPA_SYNC, now); return 0; }
        if (s->loaded_revision != f->receipt.revision) {
            f->busy = 1; int result = f->ops->load(f->context, s, f->receipt); f->busy = 0;
            if (result < 0) return fail(f, CHUPA_CONTENT);
            if (!result) return 0;
            if (result != 1 || !opence_session_load_complete(s, f->receipt.revision))
                return fail(f, CHUPA_STALE);
        }
        if (!s->prepared) *request = OPENCE_REQUEST_LOADED;
    } else if (f->phase == CHUPA_SYNC || f->phase == CHUPA_PLAY) {
        if (s->phase != OPENCE_LOADED) return fail(f, CHUPA_STALE);
        f->busy = 1; int result = f->ops->world(f->context, f->receipt); f->busy = 0;
        if (result == CHUPA_WORLD_FAILED) return fail(f, CHUPA_GAME_BINDING);
        if (result == CHUPA_WORLD_ENDED) {
            phase(f, CHUPA_ENDED, now);
            f->busy = 1; cancel(f); f->busy = 0; return 0;
        }
        if (result == CHUPA_WORLD_SYNCED) phase(f, CHUPA_PLAY, now);
        else if (result == CHUPA_WORLD_WAIT) phase(f, CHUPA_SYNC, now);
        else return fail(f, CHUPA_GAME_BINDING);
    }
    return f->phase == CHUPA_PLAY ? 1 : 0;
}
int chupa_flow_tick(chupa_flow_t *f, chupa_receipt_t r, int32_t tick) {
    if (!f || f->busy || f->phase != CHUPA_PLAY || f->admission_only ||
        !chupa_flow_current(f, r) || f->session->phase != OPENCE_LOADED) return -1;
    if (tick < 0 || tick == INT32_MAX ||
        (f->has_tick && (uint32_t)tick != f->last_tick + 1u)) return fail(f, CHUPA_TICK_ORDER);
    f->busy = 1; int result = f->ops->tick(f->context, tick, r); f->busy = 0;
    if (result != 1) return fail(f, CHUPA_GAME_BINDING);
    f->last_tick = (uint32_t)tick; f->has_tick = 1; return 1;
}
int chupa_flow_rebase(chupa_flow_t *f, chupa_receipt_t r, int32_t next) {
    if (!f || f->busy || f->phase != CHUPA_PLAY || !chupa_flow_current(f, r) ||
        !f->has_tick || next <= 0 || next == INT32_MAX || (uint32_t)next <= f->last_tick) return -1;
    f->last_tick = (uint32_t)next - 1; return 1;
}
const char *chupa_flow_reason(unsigned r) {
    static const char *const text[] = {
        "", "Crossplay is not included in this image.", "Invalid crossplay request.",
        "Leave the current match before switching.", "Unsupported or invalid host data.",
        "The host refused the join.", "Map, rules or content could not be verified.",
        "Native gameplay binding is unavailable or failed.", "The match changed; join again.",
        "The crossplay operation timed out.", "Connection lost.",
        "This host event is not supported yet.", "Crossplay cancelled.",
        "Native simulation tick order is invalid."
    };
    return r < sizeof text / sizeof *text ? text[r] : "Crossplay failed.";
}
