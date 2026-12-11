/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "opence_control.h"
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "../dce_mem.h"

enum { N_CROUCH=1u, N_JUMP=2u, N_ACTION=64u, N_MELEE=128u,
       N_FIRE=2048u, N_SECONDARY=4096u, N_GRENADE=8192u, N_SWAP=16384u,
       N_LATCHED=16u|64u|128u|1024u|32768u };

/* Bit check remains valid under the game's -ffast-math flags. */
static int finite_value(float f) {
    uint32_t u; dce_memcpy(&u,&f,sizeof u);
    return (u & 0x7f800000u) != 0x7f800000u;
}
static int fraction(float f) { return finite_value(f) && f >= 0 && f <= 1; }
static unsigned actions(uint32_t bits) {
    unsigned n = 0;
    if (bits & (1u << ACT_JUMP)) n |= N_JUMP;
    if (bits & (1u << ACT_FIRE)) n |= N_FIRE;
    /* DCE's combined reload/action maps to native controller X: the host
     * chooses use or fallback reload. Do not force keyboard-only reload too.
     * player_control.c:1455-1489; melee is use_equipment, not user_animation1. */
    if (bits & (1u << ACT_RELOAD)) n |= N_ACTION;
    if (bits & (1u << ACT_GRENADE)) n |= N_GRENADE | N_SECONDARY;
    return n;
}
void opence_control_reset(opence_control_t *s) { if (s) dce_memset(s,0,sizeof *s); }

int opence_control_sample(opence_control_t *s, const opence_player_state_t *p,
                          const controls_out_t *co, const opence_control_sample_t *v) {
    if (!s) return -1;
    if (!p || !co || !v || !v->generation || !finite_value(v->yaw) || !finite_value(v->pitch) ||
        v->weapon < -1 || v->weapon > 3 || v->grenade < -1 || v->grenade > 1 || v->zoom < -1 ||
        v->crouch > 1 || v->blocked > 1 || v->pickup_swap > 1 ||
        v->clock_held > 1 || v->observed_host_tick < -1) { opence_control_reset(s); return -1; }
    const unsigned axes[] = { ACT_FORWARD,ACT_BACK,ACT_STRAFE_LEFT,ACT_STRAFE_RIGHT,ACT_FIRE };
    for (unsigned n=0;n<sizeof axes/sizeof axes[0];n++)
        if (!fraction(co->value[axes[n]])) { opence_control_reset(s); return -1; }
    int roster_ok = p->active && p->content_revision && p->count >= 1 && p->count <= OPENCE_PLAYER_SLOTS && p->local_slot < p->count;
    for (unsigned i = 0; roster_ok && i < p->count; ++i) {
        if (p->roster[i] >= 128) roster_ok = 0;
        for (unsigned k = 0; roster_ok && k < i; ++k) if (p->roster[k] == p->roster[i]) roster_ok = 0;
    }
    if (!roster_ok) { opence_control_reset(s); return 0; }
    if (!s->valid || s->generation != v->generation || s->revision != p->content_revision ||
        s->slot != p->local_slot || s->sampled.player != p->roster[p->local_slot]) opence_control_reset(s);
    /* player_queues_new.c642-658: pending controls reset on the NEXT frame
     * after game time advances, not between catch-up ticks in this frame. */
    const int32_t completed_tick=s->clock ? s->completed.client_tick : -1;
    if (!s->fresh || s->sample_tick != completed_tick || v->clock_held || v->blocked) {
        s->edges=0; s->edge_trigger=0;
    }
    s->sample_tick=completed_tick;
    s->valid=s->fresh=1; s->generation=v->generation; s->revision=p->content_revision;
    s->slot=p->local_slot;
    opence_player_input_t *a=&s->sampled;
    dce_memset(a,0,sizeof *a);
    a->player=p->roster[p->local_slot]; a->bsp=v->bsp;
    a->observed_host_tick=v->observed_host_tick;
    a->yaw=v->yaw; a->pitch=v->pitch;
    a->weapon=v->weapon; a->grenade=v->grenade; a->zoom=v->zoom;
    s->blocked=v->blocked;
    if (v->blocked) {
        s->edges=0; s->edge_trigger=0; s->ready=0;
        return 1;
    }
    a->controls=actions(co->held) | (v->crouch ? N_CROUCH : 0u);
    a->throttle[0]=co->value[ACT_FORWARD]-co->value[ACT_BACK];
    a->throttle[1]=co->value[ACT_STRAFE_LEFT]-co->value[ACT_STRAFE_RIGHT];
    const float length2=shz_vec2_dot(shz_vec2_init(a->throttle[0],a->throttle[1]),shz_vec2_init(a->throttle[0],a->throttle[1]));
    if (length2 > 1.0f) {
        const float scale=shz_inv_sqrtf(length2); /* native player_control.c:1609 */
        a->throttle[0]*=scale; a->throttle[1]*=scale;
    }
    a->trigger=co->value[ACT_FIRE];
    if (v->pickup_swap && (a->controls & N_ACTION)) a->controls |= N_SWAP;
    s->edges |= (uint16_t)(a->controls | actions(co->pressed));
    if (co->value[ACT_FIRE] > s->edge_trigger)
        s->edge_trigger=co->value[ACT_FIRE];
    if (co->pressed & (1u << ACT_JUMP)) s->edges |= N_JUMP;
    if (co->pressed & (1u << ACT_MELEE)) s->edges |= N_MELEE;
    return 1;
}

static opence_player_input_t raw_action(const opence_control_t *s) {
    opence_player_input_t action=s->sampled;
    action.controls |= s->edges;
    if (s->edge_trigger > action.trigger) action.trigger=s->edge_trigger;
    return action;
}
int opence_control_action(const opence_control_t *s, opence_player_input_t *out) {
    if (!s || !out) return -1;
    if (!s->valid || !s->fresh) return 0;
    *out=raw_action(s);
    out->controls &= ~(uint32_t)s->latched;
    return 1;
}
int opence_control_rebase(opence_control_t *s, int32_t tick) {
    if (!s || tick<0 || tick==INT32_MAX || (s->clock && tick<=s->completed.client_tick)) return -1;
    if (!s->valid) return 0;
    s->next_tick=tick; s->next_valid=1;
    s->edges=0; s->edge_trigger=0; s->ready=s->fresh=0;
    return 1;
}
int opence_control_complete(opence_control_t *s, int32_t tick) {
    if (!s || !s->valid || !s->fresh) return 0;
    if (tick < 0 || tick == INT32_MAX || (s->next_valid && tick != s->next_tick)) return -1;
    opence_player_input_t next=raw_action(s);
    next.client_tick=tick;
    for (unsigned i=1;i<4;i++) next.buttons[i]=s->completed.buttons[i-1];
    next.buttons[0]=(uint16_t)next.controls;
    s->completed=next; s->latched=(uint16_t)(next.controls & N_LATCHED);
    s->clock=s->ready=s->next_valid=1; s->next_tick=tick+1;
    return 1;
}

size_t opence_control_take(opence_control_t *s, void *frame, size_t cap) {
    if (!s || !s->valid || !s->ready || !frame || cap < 60u) return 0;
    uint8_t *p=frame;
    if (!opence_dist_encode_input(p+8,cap-8,&s->completed)) return 0;
    /* game_time.c:510-517 increments the clock after game_tick, before
     * distributed sends. The embedded input retains its pre-tick time. */
    const size_t n=opence_dist_frame(p,cap,OPENCE_DIST_INPUTS,1,s->completed.client_tick+1,
                                    p+8,52,OPENCE_DIST_UDP,OPENCE_DIST_FROM_CLIENT);
    if (n) s->ready=0;
    return n;
}
