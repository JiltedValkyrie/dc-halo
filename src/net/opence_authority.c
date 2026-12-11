/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "opence_authority.h"
#include "../dce_mem.h"
_Static_assert(OPENCE_AUTH_PLAYERS<=OPENCE_KING_SLOTS,"#544: a King score per roster slot");
#include <limits.h>
#include <stdio.h>
#include <string.h>

enum { INVENTORY_INTERVAL=3, INVENTORY_MARGIN=2, RETRY_TICKS=90,
       PICKUP_TICKS=90, DEATH_WAIT=15, MAX_GRENADES=16,
       LATCHED_BUTTONS=0x84d0 };

/* B-4 / E18 (review #239, #162): a failed callback or a malformed frame stops the authority for the match, as it did before
 * PR #162. The next facts would apply on a half-updated inventory or score. The world ends the match on it (mp_native_record
 * in level.c maps the stop to OPENCE_WORLD_INVALID). Logged once: the first failure, while active. */
static int failure_at(opence_authority_t *s, int why, int line) {
    if (s) {
        if (s->active) printf("crossplay: host authority stopped (%d) at opence_authority.c:%d, match ends (logged once)\n", why, line);   /* #494: which check */
        s->active=0; s->failure=(int8_t)why;
    }
    return why;
}
#define failure(s,why) failure_at((s),(why),__LINE__)
/* #494: a fact for a unit the game no longer has (its player left: packet 22, the world deleted it; or a stale life) is dropped and
 * the match goes on, as Chupathingy's client keeps its game when a player it cannot remove leaves (Chupathingy main 254bbf11,
 * network_client_message_handler.c:1956-1960: the remove fails, it logs, result TRUE; networking is Chupathingy's, AGENTS 2026-11-23).
 * The callback says so by returning 0; -1 stays a malformed fact (B-4 above). Logged once a match. */
static uint8_t stale_told;
static int stale(int line) {
    if (!stale_told) { stale_told=1; printf("crossplay: host fact for a departed or stale unit dropped at opence_authority.c:%d, match goes on (logged once)\n", line); }
    return OPENCE_AUTH_IGNORED;
}
static int slot_for(const opence_authority_t *s, unsigned player) {
    for (unsigned i=0;i<s->count;i++) if (s->roster[i]==player) return (int)i;
    return -1;
}
static int resolve(opence_authority_t *s, int32_t id, opence_authority_object_t *o) {
    dce_memset(o,0,sizeof *o);
    if (id==-1) return 0;
    const int r=s->ops.resolve(s->user,id,o);
    if (r<0) return failure(s,OPENCE_AUTH_CALLBACK);
    if (!r) { dce_memset(o,0,sizeof *o); return 0; }
    if (r!=1 || o->id!=id || !o->generation || o->kind<OPENCE_AUTH_BIPED ||
        o->kind>OPENCE_AUTH_STATIC || o->alive>1)
        return failure(s,OPENCE_AUTH_CALLBACK);
    return 1;
}
static int read_inventory(opence_authority_t *s, const opence_authority_object_t *o,
                          opence_authority_inventory_state_t *v) {
    dce_memset(v,0,sizeof *v);
    const int r=s->ops.inventory_read(s->user,o,v);
    if (r<0 || r>1) return failure(s,OPENCE_AUTH_CALLBACK);
    if (r && (v->inventory.unit_id!=o->id || v->inventory.current_weapon<-1 ||
              v->inventory.current_weapon>3)) return failure(s,OPENCE_AUTH_CALLBACK);
    return r;
}
static int mutate(opence_authority_t *s, int result) {
    if (result<0 || result>1) return failure(s,OPENCE_AUTH_CALLBACK);
    return result;
}
static unsigned rtt_ceil(float f) {
    uint32_t bits; dce_memcpy(&bits,&f,4);
    /* Native NaN/nonpositive fallback6; clamp before conversion, even fast-math. */
    if ((bits&UINT32_C(0x7fffffff))>=UINT32_C(0x7f800000) || !(f>0)) return 6;
    if (f>60) f=60;
    unsigned n=(unsigned)f;
    return n+(f>(float)n);
}
static int settled(int32_t now, int32_t then, float rtt) {
    return then<0 || (now>=then && (uint32_t)(now-then)>rtt_ceil(rtt)+INVENTORY_INTERVAL+INVENTORY_MARGIN);
}
static void own_note(opence_authority_t *s, const opence_authority_object_t *o,
                     const opence_authority_inventory_state_t *v, int32_t now, int compare) {
    opence_authority_own_t *p=&s->own;
    if (!p->valid || p->previous.inventory.unit_id!=o->id || p->generation!=o->generation) {
        dce_memset(p,0,sizeof *p);
        p->generation=o->generation;
        for (unsigned i=0;i<2;i++) p->grenade_tick[i]=-1;
        for (unsigned i=0;i<4;i++) {
            p->weapon_tick[i]=-1;
            p->previous.inventory.weapon_ids[i]=-1;
        }
        compare=0;
    }
    for (unsigned i=0;i<2;i++)
        if (compare && v->inventory.grenades[i]<p->previous.inventory.grenades[i]) p->grenade_tick[i]=now;
    for (unsigned i=0;i<4;i++) {
        if (v->inventory.weapon_ids[i]==-1) continue;
        if (p->previous.inventory.weapon_ids[i]!=v->inventory.weapon_ids[i]) p->weapon_tick[i]=-1;
        else if (compare) {
            int used=v->fired_tick[i]!=p->previous.fired_tick[i];
            for (unsigned m=0;m<2;m++)
                used|=v->reloading[i][m] ||
                    v->inventory.rounds_total[i][m]!=p->previous.inventory.rounds_total[i][m] ||
                    v->inventory.rounds_loaded[i][m]!=p->previous.inventory.rounds_loaded[i][m];
            if (used) p->weapon_tick[i]=now;
        }
    }
    p->previous=*v; p->valid=1;
}
static void retry_remove(opence_authority_t *s, unsigned i) {
    s->retry[i]=s->retry[--s->retry_count];
    dce_memset(&s->retry[s->retry_count],0,sizeof s->retry[0]);
}
static void retry_forget(opence_authority_t *s, int32_t id) {
    for (unsigned i=0;i<s->retry_count;i++) if (s->retry[i].inventory.unit_id==id) {
        retry_remove(s,i); return;
    }
}
static void retry_keep(opence_authority_t *s, const opence_inventory_t *v,
                       uint32_t generation, int32_t now) {
    unsigned i;
    for (i=0;i<s->retry_count;i++) if (s->retry[i].inventory.unit_id==v->unit_id) break;
    if (i==s->retry_count) {
        if (s->retry_count<OPENCE_AUTH_RETRIES) ++s->retry_count;
        else {
            i=0;
            for (unsigned k=1;k<s->retry_count;k++)
                if (s->retry[k].received_tick<s->retry[i].received_tick) i=k;
        }
    }
    s->retry[i]=(opence_authority_retry_t){*v,generation,now,1};
}
/* Whole-object check does not imply whole-application: receipt below applies
 * every available slot immediately, as network_objects.c3040-3179. */
static int inventory_objects(opence_authority_t *s, const opence_inventory_t *v,
    opence_authority_object_t *unit, opence_authority_object_t weapons[4], uint8_t *available) {
    int whole=resolve(s,v->unit_id,unit);
    if (whole<0) return whole;
    if (whole && unit->kind!=OPENCE_AUTH_BIPED) whole=0;
    *available=0;
    for (unsigned i=0;i<4;i++) {
        int r=resolve(s,v->weapon_ids[i],&weapons[i]);
        if (r<0) return r;
        if (v->weapon_ids[i]==-1 || (r && weapons[i].kind==OPENCE_AUTH_WEAPON)) *available|=(uint8_t)(1u<<i);
        else whole=0;
    }
    return whole;
}
static int inventory_apply(opence_authority_t *s, const opence_inventory_t *v,
                           int32_t now, float rtt, int keep) {
    opence_authority_object_t unit, weapons[4]; uint8_t available;
    const int whole=inventory_objects(s,v,&unit,weapons,&available);
    if (whole<0) return whole;
    if (whole) retry_forget(s,v->unit_id);
    else if (keep) retry_keep(s,v,unit.id==v->unit_id?unit.generation:0,now);
    if (!unit.generation || unit.kind!=OPENCE_AUTH_BIPED || !unit.alive) return whole?0:OPENCE_AUTH_DEFERRED;
    const int player=slot_for(s,unit.player);
    if (player<0) return failure(s,OPENCE_AUTH_UNSUPPORTED);
    opence_authority_inventory_state_t current;
    int r=read_inventory(s,&unit,&current); if (r<=0) return r<0?r:(whole?0:OPENCE_AUTH_DEFERRED);
    opence_authority_inventory_plan_t plan; dce_memset(&plan,0,sizeof plan);
    plan.inventory=current.inventory;
    const int local=(unsigned)player==s->local_slot;
    const opence_authority_own_t *own=local && s->own.valid && s->own.generation==unit.generation &&
        s->own.previous.inventory.unit_id==unit.id?&s->own:NULL;
    int32_t inventory_ids[4]; dce_memcpy(inventory_ids,current.inventory.weapon_ids,sizeof inventory_ids);
    int selected=current.inventory.current_weapon;
    for (unsigned i=0;i<4;i++) {
        if (!(available&(1u<<i))) continue;
        plan.weapon_generation[i]=weapons[i].generation;
        if (inventory_ids[i]!=v->weapon_ids[i]) {
            plan.slot_mask|=(uint8_t)(1u<<i);
            if (selected==(int)i) selected=-1;
            inventory_ids[i]=-1;
            /* release_item removes any prior unit inventory reference before
             * ADD. Even an unavailable later slot can lose its old weapon. */
            if (v->weapon_ids[i]!=-1) for (unsigned j=0;j<4;j++)
                if (inventory_ids[j]==v->weapon_ids[i]) {
                    inventory_ids[j]=-1;
                    if (selected==(int)j) selected=-1;
                }
            inventory_ids[i]=v->weapon_ids[i];
        }
        plan.inventory.weapon_ids[i]=v->weapon_ids[i];
    }
    /* Native selection follows the slot edits: DROP clears current even
     * when that slot is immediately refilled with another actual object. */
    if (v->current_weapon>=0 && v->current_weapon<4 &&
        selected!=v->current_weapon &&
        (!local || selected<0 || plan.inventory.weapon_ids[(unsigned)selected]==-1)) {
        plan.select_weapon=1; plan.inventory.current_weapon=v->current_weapon;
    }
    for (unsigned i=0;i<4;i++) {
        if (v->weapon_ids[i]==-1 || !(available&(1u<<i))) continue;
        if (own && own->previous.inventory.weapon_ids[i]==v->weapon_ids[i] &&
            !settled(now,own->weapon_tick[i],rtt)) continue;
        opence_authority_weapon_limits_t limits; dce_memset(&limits,0,sizeof limits);
        r=s->ops.weapon_limits(s->user,&weapons[i],&limits);
        if (r!=1 || limits.magazines>2) return failure(s,OPENCE_AUTH_CALLBACK);
        for (unsigned m=0;m<limits.magazines;m++) {
            if (limits.total[m]<0 || limits.loaded[m]<0) return failure(s,OPENCE_AUTH_CALLBACK);
            int total=v->rounds_total[i][m], loaded=v->rounds_loaded[i][m];
            if (total<0) total=0;
            if (total>limits.total[m]) total=limits.total[m];
            if (loaded<0) loaded=0;
            if (loaded>limits.loaded[m]) loaded=limits.loaded[m];
            plan.inventory.rounds_total[i][m]=(int16_t)total;
            plan.inventory.rounds_loaded[i][m]=(int16_t)loaded;
        }
        plan.inventory.age[i]=v->age[i]; plan.ammo_mask|=(uint8_t)(1u<<i);
    }
    for (unsigned i=0;i<2;i++) {
        int count=v->grenades[i]; if (count<0) count=0; if (count>MAX_GRENADES) count=MAX_GRENADES;
        if (!own || count<current.inventory.grenades[i] || settled(now,own->grenade_tick[i],rtt)) {
            plan.inventory.grenades[i]=(int8_t)count; plan.grenade_mask|=(uint8_t)(1u<<i);
        }
    }
    {   const int applied=s->ops.inventory_apply(s->user,&unit,&plan);
        if (applied<0 || applied>1) return failure(s,OPENCE_AUTH_CALLBACK);
        if (!applied) return stale(__LINE__); }
    if (own) {
        r=read_inventory(s,&unit,&current);
        if (r!=1) return failure(s,OPENCE_AUTH_CALLBACK);
        own_note(s,&unit,&current,now,0); /* host correction is not local use */
    }
    return whole?OPENCE_AUTH_APPLIED:OPENCE_AUTH_DEFERRED;
}

void opence_authority_close(opence_authority_t *s) { if (s) dce_memset(s,0,sizeof *s); }
int opence_authority_add(opence_authority_t *s, unsigned native, unsigned team) {
    if (!s || !s->active || native>=128 || team>=128) return 0;
    for (unsigned i=0;i<s->count;i++) if (s->roster[i]==native) return 1;
    if (s->count>=OPENCE_AUTH_PLAYERS) return 0;
    const unsigned i=s->count;
    dce_memset(&s->player[i],0,sizeof s->player[i]);
    s->player[i].unit=-1; s->player[i].dead_since=-1;
    s->roster[i]=(uint8_t)native; s->team[i]=(uint8_t)team; s->count=(uint8_t)(i+1u);
    return 1;
}
int opence_authority_begin(opence_authority_t *s, uint32_t connection,
    uint32_t revision, const uint8_t *roster, const uint8_t *team, unsigned count,
    unsigned local, const opence_authority_ops_t *ops, void *user) {
    if (!s || !connection || !revision || !roster || !team || !ops || count<1 || count>OPENCE_AUTH_PLAYERS || local>=count ||
        !ops->resolve || !ops->inventory_read || !ops->weapon_limits || !ops->inventory_apply ||
        !ops->statistics || !ops->rules || !ops->pickup || !ops->damage || !ops->fallback_kill) return 0;
    for (unsigned i=0;i<count;i++) {
        if (roster[i]>=128 || team[i]>=128) return 0;
        for (unsigned k=0;k<i;k++) if (roster[k]==roster[i]) return 0;
    }
    dce_memset(s,0,sizeof *s); s->ops=*ops; s->user=user; stale_told=0;
    s->connection=connection; s->revision=revision; s->local_slot=(uint8_t)local; s->count=(uint8_t)count;
    dce_memcpy(s->roster,roster,count); dce_memcpy(s->team,team,count);
    s->active=1; s->aim_block_mouse=1; s->picked.definition=-1;
    for (unsigned i=0;i<count;i++) { s->player[i].unit=-1; s->player[i].dead_since=-1; }
    return 1;
}

/* Decode entire view before any callback. Shape-valid framing alone does not
 * guarantee typed semantic fields. No partial application from malformed tail. */
static int validate(const opence_dist_view_t *v, const opence_authority_t *s) {
    if (!v || v->tick<0 || (v->size && !v->entries)) return 0;
    size_t offset=0;
    switch (v->kind) {
    case OPENCE_DIST_INVENTORIES: {
        opence_inventory_t x;
        for (unsigned i=0;i<v->count;i++) if (opence_dist_inventory(v,i,&x)!=1) return 0;
        return 1;
    }
    case OPENCE_DIST_STATISTICS: {
        opence_player_statistics_t x;
        for (unsigned i=0;i<v->count;i++) if (opence_dist_statistics(v,i,&x)!=1) return 0;
        return 1;
    }
    case OPENCE_DIST_DAMAGE: {
        opence_damage_event_t x;
        for (unsigned i=0;i<v->count;i++) if (opence_dist_damage(v,i,&x)!=1) return 0;
        return 1;
    }
    case OPENCE_DIST_PICKUPS: {
        opence_pickup_t x;
        for (unsigned i=0;i<v->count;i++) if (opence_dist_pickup(v,i,&x)!=1) return 0;
        return 1;
    }
    case OPENCE_DIST_ACTIONS: {
        opence_relayed_action_t x;
        for (unsigned i=0;i<v->count;i++) if (opence_dist_action(v,&offset,&x)!=1) return 0;
        return offset==v->size;
    }
    case OPENCE_DIST_RULES: {
        opence_slayer_player_t x;
        if (s->rules_context==OPENCE_RULES_CTF) { opence_ctf_state_t c; return s->ops.ctf && opence_dist_ctf(v,OPENCE_RULES_CTF,&c)==1; }
        if (s->rules_context==OPENCE_RULES_KING) { opence_king_state_t k; return s->ops.king && opence_dist_king(v,OPENCE_RULES_KING,s->team,s->count,&k)==1; }
        if (s->rules_context==OPENCE_RULES_ODDBALL) {
            opence_oddball_state_t o; return s->ops.oddball && opence_dist_oddball(v,OPENCE_RULES_ODDBALL,s->roster,s->team,s->count,&o)==1;
        }
        if (s->rules_context==OPENCE_RULES_RACE) {
            opence_race_state_t o; return s->ops.race && opence_dist_race(v,OPENCE_RULES_RACE,s->roster,s->team,s->count,&o)==1;
        }
        for (unsigned i=0;i<s->count;i++) if (opence_dist_slayer(v,s->roster[i],s->team[i],OPENCE_RULES_STANDARD_SLAYER,&x)!=1) return 0;
        return 1;
    }
    case OPENCE_DIST_PINGS: {
        opence_player_ping_t x;
        for (unsigned i=0;i<v->count;i++) if (opence_dist_ping(v,i,&x)!=1) return 0;
        return 1;
    }
    case OPENCE_DIST_AIM_ASSIST: { opence_aim_assist_policy_t x; return opence_dist_aim_assist(v,&x)==1; }
    case OPENCE_DIST_SHIELD_EFFECTS: { opence_shield_effects_policy_t x; return opence_dist_shield_effects(v,&x)==1; }
    case OPENCE_DIST_NOTICE: { opence_host_notice_t x; return opence_dist_notice(v,&x)==1; }
    default: return -1;
    }
}
static int stale_kind(unsigned kind, int batched) {
    return kind==OPENCE_DIST_INVENTORIES || kind==OPENCE_DIST_STATISTICS ||
        kind==OPENCE_DIST_ACTIONS || kind==OPENCE_DIST_PINGS ||
        (kind==OPENCE_DIST_DAMAGE && batched);
}
int opence_authority_take(opence_authority_t *s, const opence_dist_view_t *v,
    int32_t now, float rtt, int batched) {
    if (!s || !s->active || now<0 || (batched!=0 && batched!=1)) return OPENCE_AUTH_INVALID;
    const int valid=validate(v,s);
    if (valid<0) return OPENCE_AUTH_UNSUPPORTED;
    if (!valid) return failure(s,OPENCE_AUTH_INVALID);
    if (stale_kind(v->kind,batched)) {
        const uint32_t bit=UINT32_C(1)<<v->kind;
        if ((s->kind_valid&bit) && v->tick<s->kind_tick[v->kind]) return OPENCE_AUTH_IGNORED;
        s->kind_valid|=bit; s->kind_tick[v->kind]=v->tick;
    }
    int result=OPENCE_AUTH_IGNORED;
    switch (v->kind) {
    case OPENCE_DIST_INVENTORIES:
        for (unsigned i=0;i<v->count;i++) {
            opence_inventory_t x; opence_dist_inventory(v,i,&x);
            if (s->ops.held) s->ops.held(s->user,&x);
            const int r=inventory_apply(s,&x,now,rtt,1);
            if (r<0) return r;
            if (r>result) result=r;
        }
        return result;
    case OPENCE_DIST_STATISTICS:
        for (unsigned i=0;i<v->count;i++) {
            opence_player_statistics_t x; opence_dist_statistics(v,i,&x);
            const int slot=slot_for(s,(unsigned)x.player); if (slot<0) continue;
            const int r=mutate(s,s->ops.statistics(s->user,(unsigned)slot,&x)); if (r<0) return r;
            s->player[slot].statistics=x; s->player[slot].statistics_valid=1; result=OPENCE_AUTH_APPLIED;
        }
        return result;
    case OPENCE_DIST_RULES:
        if (s->rules_context==OPENCE_RULES_CTF) {
            if (!s->ops.ctf) return OPENCE_AUTH_IGNORED;   /* validate refuses this first; kept so take never trusts it */
            opence_ctf_state_t x; opence_dist_ctf(v,OPENCE_RULES_CTF,&x);
            const int r=mutate(s,s->ops.ctf(s->user,&x)); if (r<0) return r;
            return OPENCE_AUTH_APPLIED;
        }
        if (s->rules_context==OPENCE_RULES_KING) {
            if (!s->ops.king) return OPENCE_AUTH_IGNORED;
            opence_king_state_t x; opence_dist_king(v,OPENCE_RULES_KING,s->team,s->count,&x);
            const int r=mutate(s,s->ops.king(s->user,&x)); if (r<0) return r;
            return OPENCE_AUTH_APPLIED;
        }
        if (s->rules_context==OPENCE_RULES_ODDBALL) {
            if (!s->ops.oddball) return OPENCE_AUTH_IGNORED;
            opence_oddball_state_t x; opence_dist_oddball(v,OPENCE_RULES_ODDBALL,s->roster,s->team,s->count,&x);
            const int r=mutate(s,s->ops.oddball(s->user,&x)); if (r<0) return r;
            return OPENCE_AUTH_APPLIED;
        }
        if (s->rules_context==OPENCE_RULES_RACE) {
            if (!s->ops.race) return OPENCE_AUTH_IGNORED;
            opence_race_state_t x; opence_dist_race(v,OPENCE_RULES_RACE,s->roster,s->team,s->count,&x);
            const int r=mutate(s,s->ops.race(s->user,&x)); if (r<0) return r;
            return OPENCE_AUTH_APPLIED;
        }
        for (unsigned i=0;i<s->count;i++) {
            opence_slayer_player_t x; opence_dist_slayer(v,s->roster[i],s->team[i],OPENCE_RULES_STANDARD_SLAYER,&x);
            const int r=mutate(s,s->ops.rules(s->user,i,&x)); if (r<0) return r;
            s->player[i].rules=x; s->player[i].rules_valid=1;
        }
        return OPENCE_AUTH_APPLIED;
    case OPENCE_DIST_ACTIONS: {
        size_t offset=0;
        for (unsigned i=0;i<v->count;i++) {
            opence_relayed_action_t x; opence_dist_action(v,&offset,&x);
            const int slot=slot_for(s,x.player); if (slot<0 || (unsigned)slot==s->local_slot) continue;
            opence_authority_player_t *p=&s->player[slot];
            if (p->action_valid && x.host_update<=p->action.host_update) continue;
            unsigned count=p->action_valid?(uint32_t)x.host_update-(uint32_t)p->action.host_update:1;
            if (count>4) count=4;
            for (unsigned n=0;n<count;n++) p->pending|=x.buttons[n];
            p->action=x; p->action_valid=1; result=OPENCE_AUTH_APPLIED;
        }
        return result;
    }
    case OPENCE_DIST_PICKUPS:
        for (unsigned i=0;i<v->count;i++) {
            opence_pickup_t x; opence_dist_pickup(v,i,&x);
            const int slot=slot_for(s,x.player); if (slot<0) continue;
            const int r=mutate(s,s->ops.pickup(s->user,(unsigned)slot,&x)); if (r<0) return r;
            if ((unsigned)slot==s->local_slot && x.kind==OPENCE_PICKUP_WEAPON) {
                const opence_authority_player_t *p=&s->player[slot];
                s->picked=(opence_authority_pickup_t){p->unit,x.definition_id,now,p->generation};
            }
            result=OPENCE_AUTH_APPLIED;
        }
        return result;
    case OPENCE_DIST_DAMAGE:
        for (unsigned i=0;i<v->count;i++) {
            opence_damage_event_t x; opence_dist_damage(v,i,&x);
            opence_authority_object_t object, *target=NULL;
            if (x.kind==OPENCE_DAMAGE_PLAYER_EFFECT) {
                if (x.player!=s->roster[s->local_slot]) continue;
            } else if (x.kind!=OPENCE_DAMAGE_STATIC) {
                const int found=resolve(s,x.object_id,&object); if (found<0) return found;
                if (!found || object.kind!=OPENCE_AUTH_BIPED || (x.kind==OPENCE_DAMAGE_KILL && !object.alive)) continue;
                target=&object;
            }
            const int r=mutate(s,s->ops.damage(s->user,&x,target)); if (r<0) return r;
            if (r) result=OPENCE_AUTH_APPLIED;
        }
        return result;
    case OPENCE_DIST_PINGS:
        for (unsigned i=0;i<v->count;i++) {
            opence_player_ping_t x; opence_dist_ping(v,i,&x); const int slot=slot_for(s,x.player);
            if (slot>=0) { s->player[slot].ping=x.milliseconds; result=OPENCE_AUTH_APPLIED; }
        }
        return result;
    case OPENCE_DIST_AIM_ASSIST: {
        opence_aim_assist_policy_t x; opence_dist_aim_assist(v,&x);
        s->aim_block_mouse=x.block_mouse; s->policy_valid|=1; return OPENCE_AUTH_APPLIED;
    }
    case OPENCE_DIST_SHIELD_EFFECTS: {
        opence_shield_effects_policy_t x; opence_dist_shield_effects(v,&x);
        s->shield_effects=x.effects; s->policy_valid|=2; return OPENCE_AUTH_APPLIED;
    }
    case OPENCE_DIST_NOTICE: {
        opence_host_notice_t x; opence_dist_notice(v,&x);
        return s->ops.notice?mutate(s,s->ops.notice(s->user,&x)):OPENCE_AUTH_IGNORED;
    }
    default: return OPENCE_AUTH_UNSUPPORTED;
    }
}

static int players_valid(const opence_authority_t *s, const opence_player_state_t *p) {
    return p && p->active && p->content_revision==s->revision && p->local_slot==s->local_slot &&
        p->count==s->count && !memcmp(p->roster,s->roster,s->count);
}
int opence_authority_units(opence_authority_t *s, const opence_player_state_t *players,
    unsigned slot, int32_t now) {
    if (!s || !s->active || now<0 || slot>=s->count || !players_valid(s,players)) return OPENCE_AUTH_INVALID;
    const opence_player_inbox_t *b=&players->player[slot];
    opence_authority_player_t *p=&s->player[slot];
    if (!(b->valid&OPENCE_PLAYER_BOUND)) {
        p->unit=-1; p->generation=0; p->death_pending=0; p->dead_since=-1;
        if (slot==s->local_slot) s->own.valid=0;
        return OPENCE_AUTH_IGNORED;
    }
    if (!b->local_generation || b->native_id==-1 || b->unit.player!=s->roster[slot]) return failure(s,OPENCE_AUTH_INVALID);
    const int new_life=p->unit!=b->native_id || p->generation!=b->local_generation;
    if (new_life) {
        p->unit=b->native_id; p->generation=b->local_generation;
        p->death_pending=0; p->dead_since=-1;
        if (slot==s->local_slot) s->own.valid=0;
    }
    p->unit_host_tick=(int32_t)b->host_tick;
    if (b->unit.flags&OPENCE_UNIT_ALIVE) { p->death_pending=0; p->dead_since=-1; return OPENCE_AUTH_APPLIED; }
    opence_authority_object_t object;
    const int found=resolve(s,p->unit,&object); if (found<0) return found;
    if (!found || object.generation!=p->generation || !object.alive) return OPENCE_AUTH_IGNORED;
    if (!p->death_pending) { p->death_pending=1; p->dead_since=now; return OPENCE_AUTH_DEFERRED; }
    if (now>=p->dead_since && now-p->dead_since>=DEATH_WAIT) {
        const int killed=s->ops.fallback_kill(s->user,slot,&object);
        if (killed<0 || killed>1) return failure(s,OPENCE_AUTH_CALLBACK);
        if (!killed) { p->death_pending=0; return stale(__LINE__); }
        p->death_pending=0; return OPENCE_AUTH_APPLIED;
    }
    return OPENCE_AUTH_DEFERRED;
}
static int ready_pickup(opence_authority_t *s, int32_t now) {
    opence_authority_pickup_t *p=&s->picked;
    if (p->definition==-1) return 0;
    const opence_authority_player_t *life=&s->player[s->local_slot];
    if (p->unit!=life->unit || p->generation!=life->generation ||
        (now>=p->tick && now-p->tick>PICKUP_TICKS)) { p->definition=-1; return 0; }
    opence_authority_object_t object;
    int r=resolve(s,p->unit,&object); if (r<0) return r;
    if (!r || !object.alive || object.generation!=p->generation) { p->definition=-1; return 0; }
    opence_authority_inventory_state_t current;
    r=read_inventory(s,&object,&current); if (r<=0) return r;
    int matched=-1;
    for (unsigned i=0;i<4;i++) {
        opence_authority_object_t weapon;
        r=resolve(s,current.inventory.weapon_ids[i],&weapon); if (r<0) return r;
        if (!r || weapon.kind!=OPENCE_AUTH_WEAPON || weapon.definition_id!=p->definition) continue;
        if (current.inventory.current_weapon==(int)i) { p->definition=-1; return 0; }
        matched=(int)i;
    }
    if (matched<0) return OPENCE_AUTH_DEFERRED;
    opence_authority_inventory_plan_t plan; dce_memset(&plan,0,sizeof plan);
    plan.inventory=current.inventory; plan.inventory.current_weapon=(int8_t)matched; plan.select_weapon=1;
    {   const int applied=s->ops.inventory_apply(s->user,&object,&plan);
        if (applied<0 || applied>1) return failure(s,OPENCE_AUTH_CALLBACK);
        if (!applied) { p->definition=-1; return stale(__LINE__); } }   /* #494: the unit left before the pick applied */
    p->definition=-1; return OPENCE_AUTH_APPLIED;
}
int opence_authority_tick(opence_authority_t *s, const opence_player_state_t *players,
    int32_t now, float rtt) {
    if (!s || !s->active || now<0 || !players_valid(s,players) ||
        (s->tick_valid && (s->completed_tick==INT32_MAX || now!=s->completed_tick+1))) return OPENCE_AUTH_INVALID;
    unsigned i=0;
    while (i<s->retry_count) {
        const opence_authority_retry_t saved=s->retry[i];
        if (now>=saved.received_tick && now-saved.received_tick>=RETRY_TICKS) { retry_remove(s,i); continue; }
        opence_authority_object_t unit, weapons[4]; uint8_t available;
        const int whole=inventory_objects(s,&saved.inventory,&unit,weapons,&available); if (whole<0) return whole;
        if (saved.generation && unit.generation && saved.generation!=unit.generation) { retry_remove(s,i); continue; }
        if (whole) {
            retry_remove(s,i);
            const int r=inventory_apply(s,&saved.inventory,now,rtt,0); if (r<0) return r;
        } else ++i;
    }
    int r=ready_pickup(s,now); if (r<0) return r;
    const opence_player_inbox_t *b=&players->player[s->local_slot];
    opence_authority_object_t object;
    r=(b->valid&OPENCE_PLAYER_BOUND)?resolve(s,b->native_id,&object):0;
    if (r<0) return r;
    if (!r || !object.alive || object.generation!=b->local_generation) s->own.valid=0;
    else {
        opence_authority_inventory_state_t current;
        r=read_inventory(s,&object,&current); if (r<0) return r;
        if (r) own_note(s,&object,&current,now,1); else s->own.valid=0;
    }
    s->completed_tick=now; s->tick_valid=1; return OPENCE_AUTH_APPLIED;
}
int opence_authority_rebase(opence_authority_t *s, int32_t tick) {
    if (!s || !s->active || tick<0 || (s->tick_valid && tick<s->completed_tick)) return 0;
    s->completed_tick=tick; s->tick_valid=1; return 1;
}
void opence_authority_stream_rebase(opence_authority_t *s) {
    if (s) { s->kind_valid=0; dce_memset(s->kind_tick,0,sizeof s->kind_tick); }
}
int opence_authority_action(opence_authority_t *s, unsigned slot,
    opence_relayed_action_t *out, uint16_t *buttons) {
    if (!s || !s->active || !out || !buttons || slot>=s->count) return OPENCE_AUTH_INVALID;
    opence_authority_player_t *p=&s->player[slot];
    if (slot==s->local_slot || !p->action_valid) return OPENCE_AUTH_IGNORED;
    *out=p->action;
    const uint16_t combined=(uint16_t)(p->action.buttons[0]|p->pending);
    *buttons=(uint16_t)(combined&~p->latched);
    p->latched=(uint16_t)(combined&LATCHED_BUTTONS); p->pending=0;
    return OPENCE_AUTH_APPLIED;
}
