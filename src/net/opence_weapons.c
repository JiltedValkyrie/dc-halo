/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "opence_weapons.h"
#include <string.h>
#include "../dce_mem.h"

_Static_assert(sizeof(opence_weapon_slot_t)==96, "native weapon identity budget");
_Static_assert(sizeof(opence_weapons_t)==396, "native four-slot inventory budget");
static int supported(unsigned kind) {
    /* Every weapons.bin kind this map converted. The host chooses what exists. */
    return kind<WPN_TYPES && weapon_def(kind)->tag!=WPN_NONE;
}
static int same(const opence_weapon_slot_t *a, int32_t id, uint32_t generation) {
    return id!=-1 && a->id==id && a->generation==generation;
}
static int find(const opence_weapons_t *s, int32_t id, uint32_t generation) {
    for (int i=0;i<4;i++) if (same(&s->slot[i],id,generation)) return i;
    return -1;
}
static void empty(opence_weapon_slot_t *p) {
    dce_memset(p,0,sizeof *p); p->id=-1; p->fired_tick=-1; p->machine.kind=WPN_TYPES;
}
static void capture(opence_weapons_t *s, const weapon_t *w) {
    if (s->current>=0) weapon_machine_save(&s->slot[(unsigned)s->current].machine,w);
}
/* units.c unit_weapon_next_index(NONE,0): compare slot0 with the first
 * usable later slot, unless slot0 must be readied; ties keep slot0. */
static int backup(const opence_weapons_t *s) {
    int selected=-1;
    for (int i=0;i<4;i++) if (s->slot[i].id!=-1) {
        if (selected<0 || s->slot[selected].used_tick<s->slot[i].used_tick) selected=i;
        if (i!=0 || (weapon_def(s->slot[i].machine.kind)->flags&WPN_FLAG_MUST_BE_READIED)) break;
    }
    return selected;
}
static void forget(opence_weapons_t *s, unsigned i) {
    empty(&s->slot[i]);
    if (s->current==(int)i) s->current=-1;
    if (s->desired==(int)i || s->desired==-1) s->desired=(int8_t)backup(s);
}
/* Compatibility mirror only. Duplicate definitions have independent native
 * objects; the selected object's copy wins the campaign kind-indexed view. */
static void mirror(const opence_weapons_t *s, weapon_t *w) {
    dce_memset(w->slots,0,sizeof w->slots);
    for (int i=0;i<4;i++) if (s->slot[i].id!=-1) {
        const weapon_machine_t *m=&s->slot[i].machine;
        weapon_slot_t *v=&w->slots[m->kind];
        if (v->owned && i!=s->current) continue;
        *v=(weapon_slot_t){m->mag,m->reserve,1,m->overheated,m->heat,m->age};
    }
}
int opence_weapons_construct(weapon_machine_t *m, unsigned kind, uint32_t seed) {
    if (!m || !supported(kind)) return 0;
    dce_memset(m,0,sizeof *m); m->kind=kind; m->seed=seed?seed:1u;
    return 1;
}
void opence_weapons_begin(opence_weapons_t *s, weapon_t *w, int32_t unit, uint32_t generation) {
    dce_memset(s,0,sizeof *s); s->unit=unit; s->generation=generation;
    s->current=s->desired=-1;
    for (unsigned i=0;i<4;i++) empty(&s->slot[i]);
    weapon_machine_load(w,&s->slot[0].machine); mirror(s,w);
}
int opence_weapons_request(opence_weapons_t *s, int slot) {
    if (!s || slot<-1 || slot>=4) return 0;
    s->desired=(int8_t)slot; return 1;
}
int opence_weapons_ready(opence_weapons_t *s, weapon_t *w, int busy, int32_t tick) {
    if (!s || !w || busy || weapon_melee_busy(w) || s->desired==s->current) return 0;
    if (s->desired>=0 && s->slot[(unsigned)s->desired].id==-1) return 0;
    if (s->current>=0) { weapon_machine_put_away(w); capture(s,w); }
    s->current=s->desired;
    if (s->current>=0) {
        weapon_machine_load(w,&s->slot[(unsigned)s->current].machine);
        weapon_machine_ready(w); capture(s,w);
        s->slot[(unsigned)s->current].used_tick=tick;
    } else {
        weapon_machine_t m; dce_memset(&m,0,sizeof m); m.kind=WPN_TYPES;
        weapon_machine_load(w,&m);
    }
    mirror(s,w); return 1;
}
int opence_weapons_apply(opence_weapons_t *s, weapon_t *w,
    const opence_authority_inventory_plan_t *p, opence_weapon_transfer_fn transfer, void *user) {
    if (!s || !w || !p || !transfer || p->inventory.unit_id!=s->unit || !s->generation ||
        (p->slot_mask&~15u) || (p->ammo_mask&~15u) ||
        (p->select_weapon && (p->inventory.current_weapon<-1 || p->inventory.current_weapon>=4))) return 0;
    capture(s,w);
    opence_weapons_t next=*s;
    for (unsigned i=0;i<4;i++) if (p->slot_mask&(1u<<i)) {
        const int32_t id=p->inventory.weapon_ids[i];
        if (same(&next.slot[i],id,p->weapon_generation[i]) || (id==-1 && next.slot[i].id==-1)) continue;
        if (next.slot[i].id!=-1) forget(&next,i);
        if (id==-1) continue;
        const uint32_t generation=p->weapon_generation[i];
        if (!generation) return 0;
        /* release_item drops any earlier inventory reference before ADD.
         * Preserve object state even when it moved from an earlier slot. */
        const int released=find(&next,id,generation);
        if (released>=0) forget(&next,(unsigned)released);
        const int old=find(s,id,generation);
        if (old>=0) next.slot[i]=s->slot[old];
        else {
            empty(&next.slot[i]); next.slot[i].id=id; next.slot[i].generation=generation;
            if (transfer(user,id,generation,&next.slot[i].machine,0)!=1 ||
                !supported(next.slot[i].machine.kind)) return 0;
        }
        next.slot[i].used_tick=0; /* unit_network_add_weapon */
    }
    for (unsigned i=0;i<4;i++) {
        if (p->ammo_mask&(1u<<i)) {
            if (next.slot[i].id==-1 || next.slot[i].id!=p->inventory.weapon_ids[i]) continue;
            if (p->inventory.rounds_loaded[i][0]<0 ||
                p->inventory.rounds_total[i][0]<0 || p->inventory.rounds_loaded[i][1] ||
                p->inventory.rounds_total[i][1]) return 0;
            next.slot[i].machine.mag=p->inventory.rounds_loaded[i][0];
            next.slot[i].machine.reserve=p->inventory.rounds_total[i][0];
            next.slot[i].machine.age=(float)p->inventory.age[i]/65535.0f;
        }
    }
    /* A removal exports the actual object even when the host simultaneously
     * fills the same slot with another object of the SAME definition.
     * Network DROP calls unit_drop_item, NOT weapon_put_away: timers survive. */
    for (unsigned i=0;i<4;i++) if (s->slot[i].id!=-1 &&
        find(&next,s->slot[i].id,s->slot[i].generation)<0 &&
        transfer(user,s->slot[i].id,s->slot[i].generation,&s->slot[i].machine,1)!=1) return 0;
    if (p->select_weapon) next.desired=p->inventory.current_weapon;
    *s=next;
    if (s->current>=0) weapon_machine_load(w,&s->slot[(unsigned)s->current].machine);
    else {
        weapon_machine_t m; dce_memset(&m,0,sizeof m); m.kind=WPN_TYPES;
        weapon_machine_load(w,&m);
    }
    mirror(s,w); return 1;
}
void opence_weapons_note(opence_weapons_t *s, const weapon_t *w, int32_t tick, int events) {
    capture(s,w);
    if (s->current>=0 && (events&(WPN_EV_FIRE|WPN_EV_FIRE2))) s->slot[(unsigned)s->current].fired_tick=tick;
}
void opence_weapons_read(opence_weapons_t *s, const weapon_t *w, const int8_t grenades[2],
                         opence_authority_inventory_state_t *out) {
    capture(s,w); dce_memset(out,0,sizeof *out); out->inventory.unit_id=s->unit;
    out->inventory.current_weapon=s->current;
    dce_memcpy(out->inventory.grenades,grenades,2);
    for (unsigned i=0;i<4;i++) {
        const opence_weapon_slot_t *p=&s->slot[i]; const weapon_machine_t *m=&p->machine;
        out->inventory.weapon_ids[i]=p->id; out->fired_tick[i]=p->fired_tick;
        if (p->id==-1) continue;
        out->inventory.rounds_loaded[i][0]=(int16_t)m->mag;
        out->inventory.rounds_total[i][0]=(int16_t)m->reserve;
        out->inventory.age[i]=(uint16_t)(m->age<=0?0:m->age>=1?65535:m->age*65535.0f+0.5f);
        out->reloading[i][0]=m->reload_t>0;
    }
}
