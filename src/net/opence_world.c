/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "opence_world.h"
#include <stdio.h>
#include <string.h>

static uint32_t read32(const uint8_t *p) {
    return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static int newer(uint32_t a, uint32_t b) { return a!=b && a-b<UINT32_C(0x80000000); }
static int fail(opence_world_t *w, int why) {
    if (w) { w->failure=(int8_t)why; w->synchronized=0; }
    return why;
}
/* Drop one fact and keep the match. Hard ends stay only at load (opence_world_begin):
 * a wrong map or content table has nothing to resync against. */
static int soft(opence_world_t *w, unsigned site) {
    if (!(w->soft_mask&(UINT32_C(1)<<site))) printf("crossplay: dropped host fact, check %u (logged once)\n",site);
    w->soft_mask|=UINT32_C(1)<<site; w->soft_count++;
    return 0;
}
const opence_world_object_t *opence_world_find(const opence_world_t *w, int32_t id) {
    if (!w || !w->active || id==-1) return NULL;
    for (unsigned i=0;i<OPENCE_WORLD_OBJECTS;i++)
        if (w->object[i].active && w->object[i].native_id==id) return &w->object[i];
    return NULL;
}
int opence_world_resolve(void *ctx, int32_t id, opence_player_object_t *out) {
    const opence_world_t *w=ctx;
    const opence_world_object_t *b=opence_world_find(w,id);
    if (!out || !b || b->dropped || b->kind!=OPENCE_WORLD_BIPED) return 0;
    *out=(opence_player_object_t){w->ticket.revision,b->created_tick,b->generation,
        b->native_id,b->definition_id,b->local_unit};
    return 1;
}
int opence_world_begin(opence_world_t *w, const opence_load_ticket_t *ticket,
        const opence_content_t *content, opence_content_read_fn read, void *ctx,
        const opence_world_ops_t *ops, void *user) {
    if (!w || !ticket || !content || !read || !ops || !ops->create ||
        !ops->change || !ops->destroy || !ops->state || !ops->unit ||
        !ticket->generation || !ticket->revision || content->crc!=ticket->sidecar_crc ||
        !content->tags || content->tags>OPENCE_CONTENT_MAX_TAGS) return OPENCE_WORLD_INVALID;
    memset(w,0,sizeof *w);
    uint8_t row[32];
    if (!read(ctx,32,row,32) || memcmp(row,ticket->source_sha256,32))
        return fail(w,OPENCE_WORLD_CONTENT);
    w->ticket=*ticket; w->ops=*ops; w->user=user;
    for (uint32_t i=0;i<content->tags;i++) {
        if (!read(ctx,128+i*12,row,12) || read32(row+4)!=i ||
            (read32(row)&65535u)!=i) return fail(w,OPENCE_WORLD_CONTENT);
        unsigned kind=0;
        if (!memcmp(row+8,"bipd",4)) kind=OPENCE_WORLD_BIPED;
        else if (!memcmp(row+8,"weap",4)) kind=OPENCE_WORLD_WEAPON;
        else if (!memcmp(row+8,"eqip",4)) kind=OPENCE_WORLD_EQUIPMENT;
        else if (!memcmp(row+8,"vehi",4)) kind=OPENCE_WORLD_VEHICLE;
        if (!kind) continue;
        if (w->definitions==OPENCE_WORLD_DEFINITIONS) return fail(w,OPENCE_WORLD_CAPACITY);
        opence_world_definition_t *d=&w->definition[w->definitions++];
        memcpy(&d->native_id,row,4); d->dce_tag=i; d->kind=(uint8_t)kind;
    }
    unsigned local=ticket->slots[0]==ticket->local_slot?0:1;
    if (ticket->slots[local]!=ticket->local_slot ||
        opence_player_state_init(&w->players,ticket->revision,ticket->slots,local)!=0)
        return fail(w,OPENCE_WORLD_INVALID);
    w->active=1;
    return OPENCE_WORLD_OK;
}
static const opence_world_definition_t *definition(const opence_world_t *w, int32_t id) {
    for (unsigned i=0;i<w->definitions;i++)
        if (w->definition[i].native_id==id) return &w->definition[i];
    return NULL;
}
static int destroy(opence_world_t *w, opence_world_object_t *b) {
    if (!b->dropped && w->ops.destroy(w->user,b)!=1) soft(w,OPENCE_SOFT_DESTROY);
    opence_player_state_forget(&w->players,w->ticket.revision,b->native_id,b->generation);
    memset(b,0,sizeof *b); w->objects--;
    return 1;
}
/* The id stays known, so its later states and delete are quiet instead of asking for a resend. */
static void placeholder(opence_world_t *w, opence_world_object_t *b, const opence_object_change_t *c, uint32_t tick, uint8_t kind) {
    *b=(opence_world_object_t){c->object_id,c->definition_id,++w->next_generation,
        tick,tick,0,0,kind,c->owner_player,c->flags,1,0,1};
    w->objects++;
}
static int change(opence_world_t *w, const opence_object_change_t *c, uint32_t tick) {
    opence_world_object_t *same=NULL,*free_slot=NULL;
    for (unsigned i=0;i<OPENCE_WORLD_OBJECTS;i++) {
        opence_world_object_t *b=&w->object[i];
        if (!b->active) { if (!free_slot) free_slot=b; continue; }
        if (((uint32_t)b->native_id&65535u)==((uint32_t)c->object_id&65535u)) same=b;
    }
    /* Deleted old salt never deletes the replacement occupying its index. */
    if (c->change==1) {
        if (!same || same->native_id!=c->object_id) return 0;
        if (newer(same->changed_tick,tick)) return 0;
        return destroy(w,same);
    }
    const opence_world_definition_t *d=definition(w,c->definition_id);
    if (!d) {
        soft(w,OPENCE_SOFT_DEFINITION);
        if (same) { if (same->native_id==c->object_id) return 0; destroy(w,same); free_slot=same; }
        if (free_slot) placeholder(w,free_slot,c,tick,0);
        return 0;
    }
    if (same && newer(same->changed_tick,tick)) return 0;
    if (same && same->native_id==c->object_id && same->definition_id==c->definition_id) {
        /* No live ownership migration: the owner follows the host, the body stays as built. */
        if (same->kind==OPENCE_WORLD_BIPED && same->owner!=c->owner_player) soft(w,OPENCE_SOFT_OWNER);
        if (!same->dropped && w->ops.change(w->user,same,c)!=1) soft(w,OPENCE_SOFT_CHANGE);
        same->changed_tick=tick; same->owner=c->owner_player; same->flags=c->flags;
        return 1;
    }
    if (same) { destroy(w,same); free_slot=same; }
    if (!free_slot || w->next_generation==UINT32_MAX) return soft(w,OPENCE_SOFT_CAPACITY);
    uint16_t local;
    if (w->ops.create(w->user,d,c,&local)!=1) {
        soft(w,OPENCE_SOFT_CREATE); placeholder(w,free_slot,c,tick,d->kind);
        return 0;
    }
    *free_slot=(opence_world_object_t){c->object_id,c->definition_id,++w->next_generation,
        tick,tick,0,local,d->kind,c->owner_player,c->flags,1,0,0};
    w->objects++;
    return 1;
}
static int take_view(opence_world_t *w, const opence_dist_view_t *v, int batched) {
    uint32_t tick=(uint32_t)v->tick;
    if (v->kind==OPENCE_DIST_OBJECTS) {
        if (w->object_clock && newer(w->object_tick,tick)) return 0;
        for (unsigned i=0;i<v->count;i++) {
            opence_object_change_t c;
            if (opence_dist_object(v,i,&c)!=1) { soft(w,OPENCE_SOFT_ROW); continue; }
            (void)change(w,&c,tick);
        }
        w->object_tick=tick; w->object_clock=1; return 1;
    }
    if (v->kind==OPENCE_DIST_OBJECT_STATES) {
        for (unsigned i=0;i<v->count;i++) {
            opence_object_state_t s;
            if (opence_dist_object_state(v,i,&s)!=1) { soft(w,OPENCE_SOFT_ROW); continue; }
            opence_world_object_t *b=(opence_world_object_t *)opence_world_find(w,s.object_id);
            if (!b) { w->synchronized=0; w->retry_objects=1; return 0; }
            if (b->dropped) continue;
            if (newer(b->created_tick,tick) || (b->state_clock && !newer(tick,b->state_tick))) continue;
            if (w->ops.state(w->user,b,&s)!=1) { soft(w,OPENCE_SOFT_STATE); continue; }
            b->state_tick=tick; b->state_clock=1;
        }
        return 1;
    }
    if (v->kind==OPENCE_DIST_UNITS) {
        size_t offset=0;
        for (unsigned i=0;i<v->count;i++) {
            opence_unit_state_t unit;
            if (opence_dist_unit(v,&offset,&unit)!=1) return soft(w,OPENCE_SOFT_ROW); /* variable rows: the rest cannot be found */
            opence_world_object_t *b=(opence_world_object_t *)opence_world_find(w,unit.unit_id);
            if ((unit.flags&OPENCE_UNIT_ALIVE) && b && b->owner!=unit.player) { soft(w,OPENCE_SOFT_OWNER); b->owner=unit.player; }
        }
        int changed=opence_player_state_take(&w->players,w->ticket.revision,v,opence_world_resolve,w);
        if (changed==OPENCE_PLAYER_OBJECT) { w->synchronized=0; w->retry_objects=1; return 0; }
        if (changed<0) return soft(w,OPENCE_SOFT_PLAYER);
        if (changed) for (unsigned i=0;i<2;i++) {
            const opence_player_inbox_t *p=&w->players.player[i];
            if ((p->valid&OPENCE_PLAYER_WIRE) && p->host_tick==tick &&
                w->ops.unit(w->user,i,p)!=1) soft(w,OPENCE_SOFT_UNIT);
        }
        return 1;
    }
    if (v->kind==OPENCE_DIST_SYNCHRONIZED) {
        /* A player waiting to spawn has no biped yet; the match start waits for both poses. */
        w->synchronized=1; return 1;
    }
    /* opence_distributed.c shape(): host presentation, no game state. */
    if (v->kind==75||v->kind==79||v->kind==81||v->kind==82||v->kind==84||v->kind==85||v->kind==88||v->kind==89) return 0;
    if (w->ops.record) {
        int result=w->ops.record(w->user,v,batched);
        return result<0?soft(w,OPENCE_SOFT_RECORD):result;
    }
    /* This adapter is a private read-only world probe, not a game client.
     * Shape-checked non-world facts remain explicitly unapplied. The caller
     * keeps the gameplay capability mask zero and exposes incomplete status. */
    if (v->kind<96) { w->unapplied[v->kind/32]|=UINT32_C(1)<<(v->kind%32); return 0; }
    return soft(w,OPENCE_SOFT_KIND);
}
int opence_world_take(opence_world_t *w, const void *frame, size_t bytes,
        enum opence_dist_transport transport) {
    if (!w || !w->active || w->failure) return OPENCE_WORLD_INVALID;
    opence_dist_iter_t it;
    if (opence_dist_init(&it,frame,bytes,transport,OPENCE_DIST_FROM_HOST)!=1)
        return soft(w,OPENCE_SOFT_FRAME);
    /* network_distributed.c:3930-3975: sender header window is independent
     * of the local simulation clock and each batch record's own timestamp. */
    if (it.tick<0) return soft(w,OPENCE_SOFT_CLOCK);
    if (w->sender_clock) {
        int64_t delta=(int64_t)it.tick-w->sender_tick;
        if (delta < -450 || delta > 450) {
            if (transport==OPENCE_DIST_UDP) return 0;
            w->object_clock=0;
            w->players.unit_clock=0;
            /* These are receive-order floors in the CURRENT sender epoch,
             * not gameplay timers. Tick0 is valid, so clear clock bits too. */
            for (unsigned i=0;i<OPENCE_WORLD_OBJECTS;i++) {
                w->object[i].state_clock=0;
                w->object[i].created_tick=w->object[i].changed_tick=w->object[i].state_tick=0;
            }
            for (unsigned i=0;i<OPENCE_PLAYER_SLOTS;i++) {
                opence_player_inbox_t *p=&w->players.player[i];
                p->valid&=(uint8_t)~(OPENCE_PLAYER_CLOCK|OPENCE_PLAYER_WIRE);
                p->host_tick=p->pose_tick=p->vitality_tick=p->prediction_tick=0;
                p->life_tick=p->creation_tick=p->death_tick=0;
            }
            if (w->ops.stream_rebase) w->ops.stream_rebase(w->user);
            w->sender_tick=(uint32_t)it.tick;
        } else if ((uint32_t)it.tick>w->sender_tick) w->sender_tick=(uint32_t)it.tick;
    } else { w->sender_tick=(uint32_t)it.tick; w->sender_clock=1; }
    opence_dist_view_t view;
    int result, accepted=0;
    while ((result=opence_dist_next(&it,&view))==1) {
        /* Only packet20 has the 0x3fffffff limit. Distributed tick is signed. */
        if (view.tick<0) { soft(w,OPENCE_SOFT_CLOCK); continue; }
        /* Clock wraps are ordered modularly, but half-range jumps are not
         * accepted. Per-kind/object stamps below reject delayed old facts. */
        uint32_t tick=(uint32_t)view.tick;
        if (w->host_clock && tick-w->host_tick==UINT32_C(0x80000000)) { soft(w,OPENCE_SOFT_CLOCK); continue; }
        int done=take_view(w,&view,it.batch); if (done<0) done=0;
        accepted+=done;
        if (!w->host_clock || newer(tick,w->host_tick)) { w->host_tick=tick; w->host_clock=1; }
    }
    if (result<0) soft(w,OPENCE_SOFT_FRAME);
    return accepted;
}
int opence_world_close(opence_world_t *w) {
    if (!w) return 0;
    int okay=1;
    if (w->active) for (unsigned i=0;i<OPENCE_WORLD_OBJECTS;i++)
        if (w->object[i].active && destroy(w,&w->object[i])<0) okay=0;
    w->active=0; w->synchronized=0;
    opence_player_state_close(&w->players);
    return okay;
}
