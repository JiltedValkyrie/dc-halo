/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "opence_world.h"
#include <stdio.h>
#include <string.h>
#include "../dce_mem.h"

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
/* Ask the host for the object set again (the lobby sends READY with the retry flag, backing off 1, 2, 4 s). */
static void resync(opence_world_t *w) { w->synchronized=0; w->retry_objects=1; }
/* A shape-checked fact this probe does not apply (kinds 0..95). */
static void mark_unapplied(opence_world_t *w, unsigned kind) { w->unapplied[kind/32]|=UINT32_C(1)<<(kind%32); }
#if DCE_XP_PC_MAPS
/* @pc trial state: one world at a time; begin clears it, so an Xbox match after a PC one binds as before. */
#define PC_UNBOUND_ROWS 48u
static uint8_t pc_family;
static uint8_t pc_unbound_count;
static int32_t pc_unbound_seen[PC_UNBOUND_ROWS];
#endif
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
    dce_memset(w,0,sizeof *w);
#if DCE_XP_PC_MAPS
    pc_family=0; pc_unbound_count=0;
#endif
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
        dce_memcpy(&d->native_id,row,4); d->dce_tag=i; d->kind=(uint8_t)kind;
    }
    unsigned local=0;
    while (local<ticket->count && local<OPENCE_XP_PLAYERS && ticket->slots[local]!=ticket->local_slot) local++;
    if (local>=ticket->count ||
        opence_player_state_init(&w->players,ticket->revision,ticket->slots,ticket->count,local)!=0)
        return fail(w,OPENCE_WORLD_INVALID);
    w->active=1;
    return OPENCE_WORLD_OK;
}
#if DCE_XP_PC_MAPS
int opence_world_pc_family(void) { return pc_family; }
int opence_world_pc_map(opence_world_t *w, int32_t pc_biped, uint32_t dce_biped) {
    if (!w || !w->active || !pc_biped) return 0;
    for (unsigned i=0;i<w->definitions;i++) {
        if (w->definition[i].kind!=OPENCE_WORLD_BIPED || w->definition[i].dce_tag!=dce_biped) continue;
        opence_world_definition_t d=w->definition[i];
        d.native_id=pc_biped;
        dce_memset(w->definition,0,sizeof w->definition);
        w->definition[0]=d; w->definitions=1;
        pc_family=3;
        return 1;
    }
    return 0;
}
/* XPPC row: a PC definition id with no Dreamcast twin, once per id, PC_UNBOUND_ROWS a join */
static void pc_unbound(int32_t id) {
    for (unsigned i=0;i<pc_unbound_count;i++) if (pc_unbound_seen[i]==id) return;
    if (pc_unbound_count>=PC_UNBOUND_ROWS) return;
    pc_unbound_seen[pc_unbound_count++]=id;
    printf("XPPC unbound %08lx (%u of %u)\n",(unsigned long)(uint32_t)id,(unsigned)pc_unbound_count,PC_UNBOUND_ROWS);
}
#endif
static const opence_world_definition_t *definition(const opence_world_t *w, int32_t id) {
    for (unsigned i=0;i<w->definitions;i++)
        if (w->definition[i].native_id==id) return &w->definition[i];
    return NULL;
}
/* C1-1: the compact object loop finds a record's object by the low 16 bits of its id once per record. slot_hint[low byte]
 * remembers the slot last found for that byte. The hint is verified on every use, never trusted: a stale or shared byte falls
 * back to the scan. The scan is exact because one live object holds each 16-bit index (change() replaces by that index). */
static opence_world_object_t *find_by_index(opence_world_t *w, uint16_t index) {
    uint8_t *hint=&w->slot_hint[index&255u];
    if (*hint) {
        opence_world_object_t *b=&w->object[*hint-1u];
        if (b->active && ((uint32_t)b->native_id&65535u)==index) return b;
    }
    for (unsigned j=0;j<OPENCE_WORLD_OBJECTS;j++)
        if (w->object[j].active && ((uint32_t)w->object[j].native_id&65535u)==index) { *hint=(uint8_t)(j+1); return &w->object[j]; }
    return NULL;
}
/* B-4: OPENCE_WORLD_INVALID from the record callback means the authority stopped (opence_authority.c failure): the match ends,
 * as before PR #162. Any other refusal of a record stays a soft drop. */
static int record_refused(opence_world_t *w, int result) {
    return result==OPENCE_WORLD_INVALID?fail(w,OPENCE_WORLD_INVALID):soft(w,OPENCE_SOFT_RECORD);
}
/* E17 (review #239): a native destroy that fails keeps the entry: the body may still exist, so the world must not forget the id
 * (a later create could then duplicate the body). Logged once (soft), and the next delete of the id retries. */
static int destroy(opence_world_t *w, opence_world_object_t *b) {
    if (!b->dropped && w->ops.destroy(w->user,b)!=1) { soft(w,OPENCE_SOFT_DESTROY); return 0; }
    opence_player_state_forget(&w->players,w->ticket.revision,b->native_id,b->generation);
    dce_memset(&w->object_chain[b-w->object],0,sizeof w->object_chain[0]);
    dce_memset(b,0,sizeof *b); w->objects--;
    return 1;
}
/* The id stays known, so its later states and delete are quiet instead of asking for a resend. */
static void placeholder(opence_world_t *w, opence_world_object_t *b, const opence_object_change_t *c, uint32_t tick, uint8_t kind) {
    *b=(opence_world_object_t){c->object_id,c->definition_id,++w->next_generation,
        tick,tick,0,0,kind,c->owner_player,c->flags,1,0,OPENCE_WORLD_DROPPED};
    w->objects++;
}
static int retryable_biped(const opence_world_t *w, const opence_world_definition_t *d,
        const opence_object_change_t *c) {
    /* Legacy object flag 4 means dead (OpenCE network_objects.c). A failed
     * corpse or an unsupported object is never a deferred player spawn. */
    if (d->kind!=OPENCE_WORLD_BIPED || (c->flags&4)) return 0;
    for (unsigned i=0;i<w->players.count && i<OPENCE_XP_PLAYERS;i++) if (c->owner_player==w->players.roster[i]) return 1;
    return 0;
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
#if DCE_XP_PC_MAPS
        if (pc_family) pc_unbound(c->definition_id); else   /* expected on a PC map: not a dropped fact (soft_run) */
#endif
        soft(w,OPENCE_SOFT_DEFINITION);
        if (same) { if (same->native_id==c->object_id) return 0; if (!destroy(w,same)) return 0; free_slot=same; }
        if (free_slot) placeholder(w,free_slot,c,tick,0);
        return 0;
    }
    if (same && newer(same->changed_tick,tick)) return 0;
    if (same && same->native_id==c->object_id && same->definition_id==c->definition_id) {
        int result=1;
        /* No live ownership migration: the owner follows the host, the body stays as built. */
        if (same->kind==OPENCE_WORLD_BIPED && same->owner!=c->owner_player) soft(w,OPENCE_SOFT_OWNER);
        if (same->dropped==OPENCE_WORLD_RETRY_CREATE) {
            uint16_t local;
            if (!retryable_biped(w,d,c)) same->dropped=OPENCE_WORLD_DROPPED;
            else {
                if (w->ops.create(w->user,d,c,&local)!=1) result=soft(w,OPENCE_SOFT_CREATE);
                /* This generation has never exposed a handle. Keep its host
                 * creation tick, so a unit state already in flight can bind. */
                else { same->local_unit=local; same->dropped=0; }
            }
        } else if (!same->dropped && w->ops.change(w->user,same,c)!=1) soft(w,OPENCE_SOFT_CHANGE);
        same->changed_tick=tick; same->owner=c->owner_player; same->flags=c->flags;
        return result;
    }
    if (same) { if (!destroy(w,same)) return 0; free_slot=same; }
    if (!free_slot || w->next_generation==UINT32_MAX) return soft(w,OPENCE_SOFT_CAPACITY);
    uint16_t local;
    if (w->ops.create(w->user,d,c,&local)!=1) {
        soft(w,OPENCE_SOFT_CREATE); placeholder(w,free_slot,c,tick,d->kind);
        if (retryable_biped(w,d,c)) free_slot->dropped=OPENCE_WORLD_RETRY_CREATE;
        return 0;
    }
    *free_slot=(opence_world_object_t){c->object_id,c->definition_id,++w->next_generation,
        tick,tick,0,local,d->kind,c->owner_player,c->flags,1,0,0};
    w->objects++;
    return 1;
}
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
/* a row each time a count of compact messages or states doubles (1, 2, 4, ...): the serial log shows they are being read */
static void compact_diag(const opence_world_t *w, unsigned count, const char *what) {
    if (count && !(count&(count-1)))
        printf("DCECOMPACT %s=%u messages=%u records=%u states=%u bad=%u soft=%u mask=%x\n",what,count,(unsigned)w->compact_messages,
            (unsigned)w->compact_records,(unsigned)w->compact_states,(unsigned)w->compact_bad,(unsigned)w->soft_count,(unsigned)w->soft_mask);
}
#define COMPACT_DIAG(w,count,what) compact_diag(w,count,what)
#else
#define COMPACT_DIAG(w,count,what) ((void)0)
#endif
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
    /* A v41 host (stock OpenCE) has no compact kinds: one is a fact this client cannot place, dropped like any unknown kind. */
    if (w->ticket.legacy && v->kind>=OPENCE_DIST_COMPACT_OBJECTS && v->kind<=OPENCE_DIST_COMPACT_ACTIONS) return soft(w,OPENCE_SOFT_KIND);
    if (v->kind==OPENCE_DIST_COMPACT_OBJECTS) {
        /* The same facts as kind 5, in the compact form: one stream of records whose tables the earlier ones built. */
        opence_object_change_t c;
        size_t offset=0;
        /* B-8: a reliable stream that broke in this generation applies nothing after it, and nothing else asks the host
         * again: resync, as the other object breaks do. */
        if (opence_dist_compact_begin(v,&w->compact)!=OPENCE_DIST_OK) { w->compact_bad++; resync(w); return soft(w,OPENCE_SOFT_ROW); }
        if (w->object_clock && newer(w->object_tick,tick)) {
            /* (the records still pass through the tables: skipping them would leave the stream's state behind) */
            for (unsigned i=0;i<v->count;i++) {
                const int r=opence_dist_compact_object(v,&offset,&w->compact,&c);
                if (r==OPENCE_DIST_INVALID) { w->compact_bad++; resync(w); return soft(w,OPENCE_SOFT_ROW); }
            }
            return 0;
        }
        for (unsigned i=0;i<v->count;i++) {
            const int r=opence_dist_compact_object(v,&offset,&w->compact,&c);
            if (r==OPENCE_DIST_INVALID) { w->compact_bad++; w->object_tick=tick; w->object_clock=1; resync(w); return soft(w,OPENCE_SOFT_ROW); }
            if (r!=OPENCE_DIST_OK) { soft(w,OPENCE_SOFT_ROW); continue; }
            w->compact_records++;
            (void)change(w,&c,tick);
        }
        w->compact_messages++; COMPACT_DIAG(w,w->compact_messages,"objects");
        w->object_tick=tick; w->object_clock=1; return 1;
    }
    if (v->kind==OPENCE_DIST_COMPACT_STATE) {
        /* The game state of kind 7, whole or as a diff of the last: rebuilt, then read as the standard Slayer's. */
        opence_dist_view_t state;
        if (opence_dist_compact_state(v,&w->compact)!=OPENCE_DIST_OK) { w->compact_bad++; return soft(w,OPENCE_SOFT_RECORD); }
        w->compact_states++; COMPACT_DIAG(w,w->compact_states,"states");
        if (w->compact.state_size!=OPENCE_COMPACT_STATE_SLAYER && w->compact.state_size!=OPENCE_COMPACT_STATE_CTF && w->compact.state_size!=OPENCE_COMPACT_STATE_KING &&
            w->compact.state_size!=OPENCE_COMPACT_STATE_ODDBALL && w->compact.state_size!=OPENCE_COMPACT_STATE_RACE) { mark_unapplied(w,OPENCE_DIST_RULES); return 0; }
        state=*v; state.kind=OPENCE_DIST_RULES; state.count=0;
        state.entries=w->compact.state; state.size=w->compact.state_size;
        if (w->ops.record) {
            int result=w->ops.record(w->user,&state,batched);
            return result<0?record_refused(w,result):result;
        }
        mark_unapplied(w,OPENCE_DIST_RULES);
        return 0;
    }
    /* Kills (97, reserved) and relayed actions (101): host presentation this client does not play. */
    if (v->kind==OPENCE_DIST_COMPACT_KILLS||v->kind==OPENCE_DIST_COMPACT_ACTIONS) return 0;
    if (v->kind==OPENCE_DIST_COMPACT_UNITS) {
        /* Unit states as delta chains: each record rebuilt as a legacy kind 2 entry, then read as such. */
        uint8_t *legacy=w->compact_scratch;
        size_t offset=0,used=0;
        unsigned n=0;
        for (unsigned i=0;i<v->count;i++) {
            uint8_t one[OPENCE_COMPACT_UNIT_LEGACY_MAX];
            size_t one_size=0;
            const int r=opence_dist_compact_unit(v,&offset,w->unit_chain,one,&one_size,&w->need_keys);
            if (r==OPENCE_DIST_INVALID) { w->compact_bad++; soft(w,OPENCE_SOFT_ROW); break; }
            if (r!=OPENCE_DIST_OK) { soft(w,OPENCE_SOFT_ROW); continue; }
            if (!one_size) { w->dg_unit_drops++; continue; }
            if (n>=OPENCE_COMPACT_UNITS_PER_VIEW) { soft(w,OPENCE_SOFT_ROW); continue; }
            dce_memcpy(legacy+used,one,one_size); used+=one_size; n++;
        }
        w->dg_units+=n; COMPACT_DIAG(w,w->dg_units,"units");
        if (!n) return 0;
        opence_dist_view_t legacy_view=*v;
        legacy_view.kind=OPENCE_DIST_UNITS; legacy_view.count=(uint8_t)n; legacy_view.entries=legacy; legacy_view.size=used;
        return take_view(w,&legacy_view,batched);
    }
    if (v->kind==OPENCE_DIST_COMPACT_OBJECT_STATES) {
        /* Object states as delta chains (one per object slot): rebuilt as legacy kind 6 entries, read as such. */
        uint8_t *legacy=w->compact_scratch;
        size_t offset=0;
        unsigned n=0;
        int accepted=0, broken=0;
        for (unsigned i=0;i<=v->count;i++) {
            if (i==v->count || n==OPENCE_COMPACT_OBJECTS_PER_VIEW) {
                if (n) {
                    opence_dist_view_t legacy_view=*v;
                    legacy_view.kind=OPENCE_DIST_OBJECT_STATES; legacy_view.count=(uint8_t)n; legacy_view.entries=legacy;
                    legacy_view.size=(size_t)n*OPENCE_COMPACT_OBJECT_LEGACY;
                    accepted+=take_view(w,&legacy_view,batched)>0;
                    n=0;
                }
                if (i==v->count) break;
            }
            uint16_t index=0;
            struct dce_object_chain *chain=NULL;
            /* A record that cannot be read ends the frame: its length is unknown, so the rest is lost. */
            if (opence_dist_compact_object_index(v,offset,&index)!=OPENCE_DIST_OK) { w->compact_bad++; soft(w,OPENCE_SOFT_ROW); broken=1; break; }
            { opence_world_object_t *b=find_by_index(w,index); if (b) chain=&w->object_chain[b-w->object]; }
            size_t one_size=0;
            const int r=opence_dist_compact_object_state(v,&offset,chain,legacy+(size_t)n*OPENCE_COMPACT_OBJECT_LEGACY,&one_size,&w->need_keys);
            if (r==OPENCE_DIST_INVALID) { w->compact_bad++; soft(w,OPENCE_SOFT_ROW); broken=1; break; }
            if (r!=OPENCE_DIST_OK) { soft(w,OPENCE_SOFT_ROW); continue; }
            if (!one_size) { w->dg_object_drops++; continue; }
            w->dg_objects++; n++;
        }
        /* B-2: the records decoded before a broken one already advanced their delta chains (opence_dist_compact_object_state),
         * so they are applied now, not dropped with the break. Then the world asks the host for a resync, as the legacy
         * object path does for a missing object (synchronized=0, retry_objects=1: the lobby sends READY with the retry flag). */
        if (n) {
            opence_dist_view_t legacy_view=*v;
            legacy_view.kind=OPENCE_DIST_OBJECT_STATES; legacy_view.count=(uint8_t)n; legacy_view.entries=legacy;
            legacy_view.size=(size_t)n*OPENCE_COMPACT_OBJECT_LEGACY;
            accepted+=take_view(w,&legacy_view,batched)>0;
        }
        if (broken) resync(w);
        COMPACT_DIAG(w,w->dg_objects,"objectstates");
        return broken?0:(accepted?1:0);
    }
    if (v->kind==OPENCE_DIST_OBJECT_STATES) {
        for (unsigned i=0;i<v->count;i++) {
            opence_object_state_t s;
            if (opence_dist_object_state(v,i,&s)!=1) { soft(w,OPENCE_SOFT_ROW); continue; }
            opence_world_object_t *b=(opence_world_object_t *)opence_world_find(w,s.object_id);
            if (!b) { resync(w); return 0; }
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
        if (changed==OPENCE_PLAYER_OBJECT) { resync(w); return 0; }
        if (changed<0) return soft(w,OPENCE_SOFT_PLAYER);
        if (changed) for (unsigned i=0;i<w->players.count;i++) {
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
        return result<0?record_refused(w,result):result;
    }
    /* This adapter is a private read-only world probe, not a game client.
     * Shape-checked non-world facts remain explicitly unapplied. The caller
     * keeps the gameplay capability mask zero and exposes incomplete status. */
    if (v->kind<96) { mark_unapplied(w,v->kind); return 0; }
    return soft(w,OPENCE_SOFT_KIND);
}
static int take_frame(opence_world_t *w, const void *frame, size_t bytes,
        enum opence_dist_transport transport) {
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
/* Security review S3-4 (2026-11-09): the soft model keeps a match through a surprising fact, not through a host that sends little else. Drops
 * (owner changes included) count until a clean frame (it applied something and dropped nothing); OPENCE_SOFT_RUN_MAX of them in a row end the
 * match as a protocol failure: the world fails (INVALID), the lobby marks it DATA and the level leaves through its world-failure path, as one bad
 * fact did before the soft model. */
int opence_world_take(opence_world_t *w, const void *frame, size_t bytes,
        enum opence_dist_transport transport) {
    if (!w || !w->active || w->failure) return OPENCE_WORLD_INVALID;
    const uint32_t before=w->soft_count;
    const int accepted=take_frame(w,frame,bytes,transport);
    const uint32_t dropped=w->soft_count-before;
    if (!dropped) { if (accepted>0) w->soft_run=0; return accepted; }
    w->soft_run=(uint8_t)(w->soft_run+dropped>=OPENCE_SOFT_RUN_MAX?OPENCE_SOFT_RUN_MAX:w->soft_run+dropped);
    if (w->soft_run<OPENCE_SOFT_RUN_MAX) return accepted;
    printf("crossplay: %u host facts dropped in a row, match ended (protocol)\n",(unsigned)OPENCE_SOFT_RUN_MAX);
    return fail(w,OPENCE_WORLD_INVALID);
}
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
/* OpenCE network_client_manager.c:network_game_client_idle_postgame still
 * drains final host messages. Keep only scores; never run object/gameplay
 * callbacks or advance a simulation/sender epoch on the frozen report. */
int opence_world_take_postgame(opence_world_t *w, const void *frame, size_t bytes,
        enum opence_dist_transport transport) {
    if (!w || !w->active || w->failure) return OPENCE_WORLD_INVALID;
    opence_dist_iter_t it;
    if (opence_dist_init(&it,frame,bytes,transport,OPENCE_DIST_FROM_HOST)!=1)
        return soft(w,OPENCE_SOFT_FRAME);
    if (it.tick<0) return soft(w,OPENCE_SOFT_CLOCK);
    if (w->sender_clock && transport==OPENCE_DIST_UDP &&
        ((int64_t)it.tick-w->sender_tick < -450 ||
         (int64_t)it.tick-w->sender_tick > 450)) return 0;
    opence_dist_view_t view;
    int result, accepted=0;
    while ((result=opence_dist_next(&it,&view))==1) {
        if (view.tick<0) { soft(w,OPENCE_SOFT_CLOCK); continue; }
        if (view.kind!=OPENCE_DIST_STATISTICS && view.kind!=OPENCE_DIST_RULES &&
            view.kind!=OPENCE_DIST_COMPACT_STATE) continue;
        int done=take_view(w,&view,it.batch);
        if (done>0) accepted+=done;
    }
    if (result<0) soft(w,OPENCE_SOFT_FRAME);
    /* #244 D3: the sender clock stays where the match left it (the comment above); a UDP drain frame over 450 ticks (15 s) past it is dropped, and the scores
     * are already latched by then. */
    return accepted;
}
#endif
int opence_world_close(opence_world_t *w) {
    if (!w) return 0;
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
    if (w->active) printf("DCECOMPACT closed messages=%u records=%u states=%u bad=%u state_size=%u soft=%u\n",
        (unsigned)w->compact_messages,(unsigned)w->compact_records,(unsigned)w->compact_states,
        (unsigned)w->compact_bad,(unsigned)w->compact.state_size,(unsigned)w->soft_count);
    if (w->active) printf("DCECOMPACT closed units=%u unit_drops=%u objectstates=%u object_drops=%u need_keys=%u\n",
        (unsigned)w->dg_units,(unsigned)w->dg_unit_drops,(unsigned)w->dg_objects,(unsigned)w->dg_object_drops,(unsigned)w->need_keys);
#endif
    int okay=1;
    if (w->active) for (unsigned i=0;i<OPENCE_WORLD_OBJECTS;i++)
        if (w->object[i].active && !destroy(w,&w->object[i])) okay=0;
    w->active=0; w->synchronized=0;
    opence_player_state_close(&w->players);
    return okay;
}
