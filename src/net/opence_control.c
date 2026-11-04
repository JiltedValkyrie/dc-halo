#include "opence_control.h"
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

enum { N_CROUCH=1u, N_JUMP=2u, N_ACTION=64u, N_MELEE=128u,
       N_FIRE=2048u, N_SECONDARY=4096u, N_GRENADE=8192u, N_SWAP=16384u };

/* Bit check remains valid under the game's -ffast-math flags. */
static int finite_value(float f) {
    uint32_t u; memcpy(&u,&f,sizeof u);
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
void opence_control_reset(opence_control_t *s) { if (s) memset(s,0,sizeof *s); }

int opence_control_sample(opence_control_t *s, const opence_player_state_t *p,
                          const controls_out_t *co, const opence_control_sample_t *v) {
    if (!s) return -1;
    if (!p || !co || !v || !v->generation || !finite_value(v->yaw) || !finite_value(v->pitch) ||
        v->weapon < -1 || v->weapon > 3 || v->grenade < -1 || v->grenade > 1 || v->zoom < -1 ||
        v->crouch > 1 || v->blocked > 1 || v->pickup_swap > 1) { opence_control_reset(s); return -1; }
    const unsigned axes[] = { ACT_FORWARD,ACT_BACK,ACT_STRAFE_LEFT,ACT_STRAFE_RIGHT,ACT_FIRE };
    for (unsigned n=0;n<sizeof axes/sizeof axes[0];n++)
        if (!fraction(co->value[axes[n]])) { opence_control_reset(s); return -1; }
    if (!p->active || !p->content_revision || p->local_slot >= OPENCE_PLAYER_SLOTS) {
        opence_control_reset(s); return 0;
    }
    const opence_player_inbox_t *b = &p->player[p->local_slot];
    const unsigned needed = OPENCE_PLAYER_CLOCK | OPENCE_PLAYER_BOUND | OPENCE_PLAYER_POSE | OPENCE_PLAYER_VITALITY;
    if ((b->valid & needed) != needed || !b->local_generation || b->native_id == -1 ||
        (b->unit.flags & (OPENCE_UNIT_ALIVE | OPENCE_UNIT_PLACED)) != (OPENCE_UNIT_ALIVE | OPENCE_UNIT_PLACED) ||
        (b->unit.parts & OPENCE_UNIT_RIDING) || b->host_tick > INT32_MAX ||
        p->roster[p->local_slot] >= 128 || b->unit.player != p->roster[p->local_slot]) {
        opence_control_reset(s); return 0;
    }
    if (!s->valid || s->generation != v->generation || s->revision != p->content_revision ||
        s->local_generation != b->local_generation || s->unit_id != b->native_id ||
        s->sampled.player != p->roster[p->local_slot]) opence_control_reset(s);
    s->valid=1; s->generation=v->generation; s->revision=p->content_revision;
    s->local_generation=b->local_generation; s->unit_id=b->native_id;
    opence_player_input_t *a=&s->sampled;
    memset(a,0,sizeof *a);
    a->player=p->roster[p->local_slot]; a->bsp=v->bsp;
    a->observed_host_tick=(int32_t)b->host_tick;
    a->yaw=v->yaw; a->pitch=v->pitch;
    a->weapon=v->weapon; a->grenade=v->grenade; a->zoom=v->zoom;
    s->blocked=v->blocked;
    if (v->blocked) {
        s->edges=0; s->edge_trigger=0; s->ready=0;
        memset(s->completed.buttons,0,sizeof s->completed.buttons);
        return 1;
    }
    a->controls=actions(co->held) | (v->crouch ? N_CROUCH : 0u);
    a->throttle[0]=co->value[ACT_FORWARD]-co->value[ACT_BACK];
    a->throttle[1]=co->value[ACT_STRAFE_LEFT]-co->value[ACT_STRAFE_RIGHT];
    const float length2=a->throttle[0]*a->throttle[0]+a->throttle[1]*a->throttle[1];
    if (length2 > 1.0f) {
        const float scale=shz_inv_sqrtf(length2); /* native player_control.c:1609 */
        a->throttle[0]*=scale; a->throttle[1]*=scale;
    }
    a->trigger=co->value[ACT_FIRE];
    if (v->pickup_swap && (a->controls & N_ACTION)) a->controls |= N_SWAP;
    s->edges |= (uint16_t)actions(co->pressed);
    if ((co->pressed & (1u << ACT_FIRE)) && co->value[ACT_FIRE] > s->edge_trigger)
        s->edge_trigger=co->value[ACT_FIRE];
    if (co->pressed & (1u << ACT_JUMP)) s->edges |= N_JUMP;
    if (co->pressed & (1u << ACT_MELEE)) s->edges |= N_MELEE;
    return 1;
}

int opence_control_complete(opence_control_t *s, int32_t tick) {
    if (!s || !s->valid) return 0;
    if (tick < 0 || tick == INT32_MAX || (s->clock && tick != s->completed.client_tick+1)) return -1;
    opence_player_input_t next=s->sampled;
    next.client_tick=tick; next.controls |= s->edges;
    if (s->edge_trigger > next.trigger) next.trigger=s->edge_trigger;
    for (unsigned i=1;i<4;i++) next.buttons[i]=s->blocked ? 0 : s->completed.buttons[i-1];
    next.buttons[0]=(uint16_t)next.controls;
    s->completed=next; s->edges=0; s->edge_trigger=0; s->clock=1; s->ready=1;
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
