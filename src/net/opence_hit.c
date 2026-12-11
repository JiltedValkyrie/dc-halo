/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "opence_hit.h"
#include <string.h>
#include "../dce_mem.h"

#if DCE_MULTIPLAYER
/* IEEE bit checks stay effective under -ffast-math. */
static int finite32(float f) {
    uint32_t u; dce_memcpy(&u,&f,4);
    return (u & 0x7f800000u)!=0x7f800000u;
}
static int vector(const float *v, float bound) {
    if (!v) return 0;
    for (unsigned i=0;i<3;i++)
        if (!finite32(v[i]) || v[i]<-bound || v[i]>bound) return 0;
    return 1;
}
static int object_id(int32_t id) {
    /* OpenCE port/linux/game/network_distributed.c:886-890 requires nonzero
     * datum salt; network_objects.c:2480-2486 bounds absolute index by tracked
     * objects, whose capacity is halo_port_capacity.h:105 (8192). */
    return id!=-1 && ((uint32_t)id>>16)!=0 && ((uint32_t)id&65535u)<8192u;
}
static int tag_id(int32_t id) { return id!=-1 && ((uint32_t)id>>16)!=0; }

void opence_hit_close(opence_hit_t *s) { if (s) dce_memset(s,0,sizeof *s); }
void opence_hit_cancel(opence_hit_t *s) {
    if (!s) return;
    if (s->epoch==UINT32_MAX) s->loaded=0;
    else ++s->epoch;
    s->head=s->count=s->life=s->clock=s->peek_count=0;
    s->observed=0; s->local_generation=0;
    s->local_id=-1; s->host_tick=s->client_tick=s->peek_tick=-1;
}
int opence_hit_begin(opence_hit_t *s, const opence_load_ticket_t *ticket,
        uint32_t generation, const opence_content_t *v,
        opence_content_read_fn read, void *user) {
    if (!s) return 0;
    opence_hit_close(s);
    if (!ticket || !ticket->generation || !ticket->revision || !generation ||
        !v || !read || !v->tags || ticket->sidecar_crc!=v->crc ||
        v->projectiles>OPENCE_CONTENT_MAX_PROJECTILES) return 0;
    for (uint32_t i=0;i<v->projectiles;i++) {
        uint32_t native, damage[4], tag;
        if (!opence_content_projectile(v,read,user,i,&native,damage) ||
            !opence_content_tag(v,read,user,native,"proj",&tag)) {
            opence_hit_close(s); return 0;
        }
        s->mapping[i].projectile_tag=tag;
        s->mapping[i].impact_damage_id=damage[0];
    }
    s->connection_generation=ticket->generation;
    s->content_generation=generation; s->revision=ticket->revision;
    s->mappings=(uint8_t)v->projectiles; s->loaded=1;
    opence_hit_cancel(s); return 1;
}

static const opence_player_inbox_t *accepted(const opence_hit_t *s,
        const opence_player_state_t *p, const opence_hit_context_t *c, int observing) {
    const unsigned needed=OPENCE_PLAYER_CLOCK|OPENCE_PLAYER_BOUND|
        (observing?(OPENCE_PLAYER_POSE|OPENCE_PLAYER_VITALITY):0);
    if (!s || !s->loaded || !p || !c || c->native_authority!=1 ||
        c->connection_generation!=s->connection_generation ||
        c->content_generation!=s->content_generation || c->revision!=s->revision ||
        c->host_tick<0 || c->client_tick<0 || !p->active ||
        p->content_revision!=s->revision || p->local_slot>=OPENCE_PLAYER_SLOTS) return NULL;
    const opence_player_inbox_t *b=&p->player[p->local_slot];
    if ((b->valid&needed)!=needed || !b->local_generation ||
        !object_id(b->native_id) || !tag_id(b->definition_id) ||
        (observing && ((b->unit.flags&(OPENCE_UNIT_ALIVE|OPENCE_UNIT_PLACED))!=
            (OPENCE_UNIT_ALIVE|OPENCE_UNIT_PLACED) ||
        (b->unit.parts&OPENCE_UNIT_RIDING) || b->unit.unit_id!=b->native_id)) ||
        p->roster[p->local_slot]>=128 || b->unit.player!=p->roster[p->local_slot] ||
        (uint32_t)c->host_tick<b->host_tick || (uint32_t)c->host_tick<b->life_tick ||
        (uint32_t)c->host_tick<b->creation_tick) return NULL;
    return b;
}
static int same_life(const opence_hit_t *s, const opence_player_inbox_t *b) {
    return s->life && s->local_generation==b->local_generation && s->local_id==b->native_id;
}
int opence_hit_observe(opence_hit_t *s, const opence_player_state_t *p,
        const opence_hit_context_t *c, const gameplay_native_hit_t *v,
        opence_hit_resolve_fn resolve, void *user) {
    if (c && c->native_authority==0) { opence_hit_cancel(s); return GP_HIT_NOT_NATIVE; }
    const opence_player_inbox_t *b=accepted(s,p,c,1);
    if (!b) {
        /* Native does not clear already observed hits when a same-life death
         * arrives before tick-end. Still refuse any further dead-life shots. */
        const opence_player_inbox_t *old=accepted(s,p,c,0);
        if (!old || !same_life(s,old) || c->client_tick!=s->client_tick ||
            c->host_tick<s->host_tick) opence_hit_cancel(s);
        return GP_HIT_NATIVE_DROPPED;
    }
    if (!same_life(s,b)) {
        opence_hit_cancel(s); s->local_generation=b->local_generation;
        s->local_id=b->native_id; s->life=1;
    }
    if ((s->clock && (c->client_tick<s->client_tick || c->host_tick<s->host_tick)) ||
        c->client_tick<s->peek_tick ||
        !c->collision_serial || c->collision_serial<=s->collision_serial)
        return GP_HIT_NATIVE_DROPPED;
    if (!s->clock || c->client_tick>s->client_tick) {
        s->observed=0;
    }
    s->clock=1; s->client_tick=c->client_tick; s->host_tick=c->host_tick;
    s->collision_serial=c->collision_serial;
    if (s->observed>=OPENCE_HIT_NATIVE_PER_TICK) return GP_HIT_NATIVE_DROPPED;
    if (!v || !resolve || s->count==OPENCE_HIT_QUEUE ||
        v->target_kind>GP_NATIVE_HIT_VEHICLE ||
        v->projectile_index>=s->mappings ||
        v->projectile_tag!=s->mapping[v->projectile_index].projectile_tag ||
        s->mapping[v->projectile_index].impact_damage_id==OPENCE_CONTENT_NONE ||
        !vector(v->muzzle,32768) || !vector(v->point,32768) ||
        !vector(v->direction,2) || !vector(v->normal,2) ||
        !finite32(v->distance) || v->distance<0 ||
        !finite32(v->scale) || v->scale<0 || v->scale>1 ||
        v->node!=-1 || v->region!=-1 || v->material!=-1)
        return GP_HIT_NATIVE_DROPPED;
    /* Caller seam supplies normalized ray and real collision normal. Never
     * normalize/change geometry or infer material/model indices from DCE enums. */
    const float d2=v->direction[0]*v->direction[0]+v->direction[1]*v->direction[1]+
        v->direction[2]*v->direction[2];
    if (d2<0.99f || d2>1.01f) return GP_HIT_NATIVE_DROPPED;
    opence_hit_binding_t binding;
    dce_memset(&binding,0,sizeof binding);
    if (resolve(user,v,&binding)!=1 || binding.owner_id!=b->native_id ||
        binding.owner_generation!=b->local_generation ||
        binding.owner_definition_id!=b->definition_id || !binding.target_generation ||
        !object_id(binding.target_id) || !tag_id(binding.target_definition_id) ||
        binding.owner_team<-1 || binding.owner_team>=128 ||
        !vector(binding.target_position,32768)) return GP_HIT_NATIVE_DROPPED;
    opence_hit_report_t report;
    dce_memset(&report,0,sizeof report);
    report.target_id=binding.target_id;
    report.damage.definition_id=(int32_t)s->mapping[v->projectile_index].impact_damage_id;
    /* source/items/projectiles.c:1560-1575, source/objects/damage.c:505-520.
     * Defaults are native constructor values before object_cause_damage, whose
     * first operation is network_damage_deals (:1463), not guessed modifiers. */
    report.damage.flags=8; report.damage.owner_player=p->roster[p->local_slot];
    report.damage.owner_team=binding.owner_team; report.damage.owner_object_id=binding.owner_id;
    dce_memcpy(report.damage.origin,v->point,12); dce_memcpy(report.damage.epicenter,v->point,12);
    dce_memcpy(report.damage.direction,v->direction,12); report.damage.scale=v->scale;
    report.damage.multiplier=1; report.damage.material_type=-1;
    dce_memcpy(report.target_position,binding.target_position,12);
    dce_memcpy(report.normal,v->normal,12);
    report.node=report.region=report.material=-1; report.has_normal=1;
    report.observed_host_tick=c->host_tick;
    opence_hit_entry_t *e=&s->queue[(s->head+s->count)%OPENCE_HIT_QUEUE];
    if (!opence_dist_encode_hit(e->entry,sizeof e->entry,&report)) return GP_HIT_NATIVE_DROPPED;
    e->target_id=binding.target_id; e->target_generation=binding.target_generation;
    if (s->epoch==UINT32_MAX) { opence_hit_close(s); return GP_HIT_NATIVE_DROPPED; }
    ++s->epoch; s->peek_count=0; ++s->observed; ++s->count; return GP_HIT_NATIVE_REPORTED;
}

size_t opence_hit_take(opence_hit_t *s, const opence_player_state_t *p,
        const opence_hit_context_t *c, opence_hit_current_fn current, void *user,
        void *frame, size_t cap, opence_hit_receipt_t *receipt) {
    const opence_player_inbox_t *b=accepted(s,p,c,0);
    if (!b || !same_life(s,b) || !s->clock || c->client_tick<s->client_tick || c->client_tick<s->peek_tick ||
        c->host_tick<s->host_tick) { opence_hit_cancel(s); return 0; }
    if (!s->count || !frame || !receipt || cap<8+OPENCE_DIST_HIT_BYTES) return 0;
    if (s->epoch==UINT32_MAX) { opence_hit_close(s); return 0; }
    if (!current) { opence_hit_cancel(s); return 0; }
    unsigned kept=0;
    for (unsigned i=0;i<s->count;i++) {
        const opence_hit_entry_t *e=&s->queue[(s->head+i)%OPENCE_HIT_QUEUE];
        /* Native network_damage.c:2442-2468 rejects each invalid report and
         * continues, never losing unrelated reports in the same message. */
        if (current(user,e->target_id,e->target_generation)==1) {
            if (kept!=i) s->queue[(s->head+kept)%OPENCE_HIT_QUEUE]=*e;
            ++kept;
        }
    }
    if (kept!=s->count) { s->count=(uint8_t)kept; s->peek_count=0; ++s->epoch; }
    if (s->epoch==UINT32_MAX) { opence_hit_close(s); return 0; }
    if (!s->count) return 0;
    unsigned n=(unsigned)((cap>OPENCE_DIST_TCP_MAX?OPENCE_DIST_TCP_MAX:cap)-8)/OPENCE_DIST_HIT_BYTES;
    if (n>s->count) n=s->count;
    uint8_t *out=frame;
    for (unsigned i=0;i<n;i++)
        dce_memcpy(out+8+i*OPENCE_DIST_HIT_BYTES,s->queue[(s->head+i)%OPENCE_HIT_QUEUE].entry,OPENCE_DIST_HIT_BYTES);
    /* Native distributed handler :5124-5125 passes entries/count, NOT wrapper
     * time, to network_damage_handle_reports. Age/history use each report's
     * host_time (network_damage.c:2247-2253), retained unchanged in entry. */
    size_t bytes=opence_dist_frame(frame,cap,OPENCE_DIST_HITS,(uint8_t)n,c->client_tick,
        out+8,n*OPENCE_DIST_HIT_BYTES,OPENCE_DIST_TCP,OPENCE_DIST_FROM_CLIENT);
    if (bytes) {
        ++s->epoch; s->peek_count=(uint8_t)n; s->peek_tick=c->client_tick; s->host_tick=c->host_tick;
        dce_memset(receipt,0,sizeof *receipt);
        receipt->connection_generation=s->connection_generation;
        receipt->content_generation=s->content_generation;
        receipt->local_generation=s->local_generation; receipt->local_id=s->local_id;
        receipt->client_tick=s->peek_tick; receipt->epoch=s->epoch; receipt->count=(uint8_t)n;
    }
    return bytes;
}
int opence_hit_commit(opence_hit_t *s, const opence_hit_receipt_t *r) {
    if (!s || !r || !s->loaded || !s->life || !s->clock || !r->count ||
        r->count>s->count || r->count!=s->peek_count || r->connection_generation!=s->connection_generation ||
        r->content_generation!=s->content_generation || r->local_generation!=s->local_generation ||
        r->local_id!=s->local_id || r->client_tick!=s->peek_tick || r->epoch!=s->epoch) return 0;
    if (s->epoch==UINT32_MAX) { opence_hit_close(s); return 0; }
    s->head=(uint8_t)((s->head+r->count)%OPENCE_HIT_QUEUE); s->count-=r->count;
    ++s->epoch; s->peek_count=0; return 1;
}
#endif
