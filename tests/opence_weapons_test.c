/* Real weapon.c state machine; only object registry and collision are fixtures.
 * No assets, emulator, network or target-runtime acceptance implied. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "collision.h"
#include "net/copyleft/opence_weapons.h"
static int checks, failures;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; printf("FAIL line%d: %s\n",__LINE__,#c); } } while (0)
int coll_trace(const float a[3],const float b[3],float radius,coll_trace_t *t) {
    (void)a; (void)b; (void)radius; (void)t; return 0;
}
typedef struct { int32_t id; uint32_t generation; weapon_machine_t machine; } object_t;
static object_t objects[8];
static int reads,writes,fail_read;
static int transfer(void *u,int32_t id,uint32_t generation,weapon_machine_t *m,int write) {
    (void)u;
    for (unsigned i=0;i<8;i++) if (objects[i].id==id && objects[i].generation==generation) {
        if (write) { ++writes; objects[i].machine=*m; }
        else { ++reads; if (fail_read) return 0; *m=objects[i].machine; }
        return 1;
    }
    return 0;
}
static opence_authority_inventory_plan_t plan(int32_t unit) {
    opence_authority_inventory_plan_t p; memset(&p,0,sizeof p); p.inventory.unit_id=unit;
    for (unsigned i=0;i<4;i++) p.inventory.weapon_ids[i]=-1;
    p.inventory.current_weapon=-1; return p;
}
static void install(opence_authority_inventory_plan_t *p,unsigned slot,unsigned object,int mag,int reserve) {
    p->slot_mask|=(uint8_t)(1u<<slot); p->ammo_mask|=(uint8_t)(1u<<slot);
    p->inventory.weapon_ids[slot]=objects[object].id; p->weapon_generation[slot]=objects[object].generation;
    p->inventory.rounds_loaded[slot][0]=(int16_t)mag;
    p->inventory.rounds_total[slot][0]=(int16_t)reserve;
}
int main(void) {
    weapon_t live; weapon_init(&live);
    /* Synthetic loaded ready animation: test actual timer, no guessed floor. */
    ((wpn_def_t *)weapon_def(WPN_PISTOL))->fp_ticks[WFP_READY]=6;
    ((wpn_def_t *)weapon_def(WPN_RIFLE))->fp_ticks[WFP_READY]=3;
    for (unsigned i=0;i<8;i++) {
        objects[i].id=(int32_t)(0x10000+i); objects[i].generation=i+1;
        CHECK(opence_weapons_construct(&objects[i].machine,i%2?WPN_RIFLE:WPN_PISTOL,90+i));
        CHECK(objects[i].machine.mag==0 && objects[i].machine.reserve==0);
    }
    weapon_machine_t bad; memset(&bad,0x5a,sizeof bad); weapon_machine_t saved=bad;
    CHECK(!opence_weapons_construct(&bad,WPN_ROCKET,1)); CHECK(!memcmp(&bad,&saved,sizeof bad)); /* map has no such record */
    CHECK(!opence_weapons_construct(&bad,WPN_TYPES,1)); CHECK(!memcmp(&bad,&saved,sizeof bad));
    /* Every converted kind is a native object, not only AR and pistol. */
    for (unsigned k=WPN_PLASMA_PISTOL;k<WPN_TYPES;k++) {
        const uint32_t tag=weapon_def(k)->tag; ((wpn_def_t *)weapon_def(k))->tag=900+k;
        weapon_machine_t any; CHECK(opence_weapons_construct(&any,k,3) && any.kind==k && !any.mag && !any.reserve);
        ((wpn_def_t *)weapon_def(k))->tag=tag;
    }
    opence_weapons_t s; opence_weapons_begin(&s,&live,91,7);
    CHECK(s.current==-1 && s.desired==-1 && live.kind==WPN_TYPES && weapon_count(&live)==0);
    opence_authority_inventory_plan_t p=plan(91);
    for (unsigned i=0;i<4;i++) install(&p,i,i,10+(int)i,20+(int)i);
    p.select_weapon=1; p.inventory.current_weapon=2;
    CHECK(opence_weapons_apply(&s,&live,&p,transfer,NULL)); CHECK(reads==4 && !writes);
    CHECK(s.current==-1 && s.desired==2);
    CHECK(!opence_weapons_ready(&s,&live,1,20)); CHECK(opence_weapons_ready(&s,&live,0,20));
    CHECK(s.current==2 && live.mag==12 && live.reserve==22 && live.kind==WPN_PISTOL);
    CHECK(fabsf(live.cooldown-6.0f/30.0f)<1e-6f && live.slots[WPN_PISTOL].mag==12);
    float eye[3]={0},dir[3]={1,0,0}; int ev=0;
    for (int tick=1;tick<=6;tick++) {
        ev=weapon_update(&live,1.0f/30.0f,1,0,eye,dir);
        CHECK(((ev&WPN_EV_FIRE)!=0)==(tick==6)); opence_weapons_note(&s,&live,tick,ev);
    }
    CHECK(live.mag==11 && s.slot[2].fired_tick==6);
    live.reload_t=1.0f; live.reload_total=3.0f; live.heat=.45f; live.cooldown=.2f;
    live.charge_t=.4f; live.recoil_t=.7f; live.error=.9f; live.rate_of_fire=.8f;
    live.trigger_state=WPN_TRIGGER_CHARGING; live.overheated=1;
    weapon_machine_t before; weapon_machine_save(&before,&live);
    p=plan(91); p.ammo_mask=4; p.inventory.weapon_ids[2]=objects[2].id; p.inventory.rounds_loaded[2][0]=5;
    p.inventory.rounds_total[2][0]=43; p.inventory.age[2]=23456;
    CHECK(opence_weapons_apply(&s,&live,&p,transfer,NULL));
    weapon_machine_t after; weapon_machine_save(&after,&live);
    before.mag=5; before.reserve=43; before.age=23456.0f/65535.0f;
    CHECK(!memcmp(&before,&after,sizeof before)); CHECK(reads==4 && writes==0);
    CHECK(!opence_weapons_ready(&s,&live,0,20));
    opence_authority_inventory_state_t inv; const int8_t grenades[2]={3,1};
    opence_weapons_read(&s,&live,grenades,&inv);
    CHECK(inv.inventory.weapon_ids[0]==objects[0].id && inv.inventory.weapon_ids[2]==objects[2].id);
    CHECK(inv.inventory.rounds_loaded[0][0]==10 && inv.inventory.rounds_loaded[2][0]==5);
    CHECK(inv.reloading[2][0] && !inv.reloading[0][0] && inv.fired_tick[2]==6);
    CHECK(inv.inventory.age[2]==23456 && inv.inventory.grenades[0]==3);
    /* Native slot permutation detaches current; object state survives until
     * the actual ready transition, never during inventory correction. */
    p=plan(91); p.slot_mask=15;
    const unsigned order[4]={2,3,0,1};
    for (unsigned i=0;i<4;i++) { p.inventory.weapon_ids[i]=objects[order[i]].id; p.weapon_generation[i]=objects[order[i]].generation; }
    p.select_weapon=1; p.inventory.current_weapon=0;
    CHECK(opence_weapons_apply(&s,&live,&p,transfer,NULL));
    CHECK(s.current==-1 && s.desired==0 && reads==4 && writes==0);
    CHECK(!memcmp(&before,&s.slot[0].machine,sizeof before));
    CHECK(opence_weapons_ready(&s,&live,0,20));
    CHECK(live.mag==12 && live.reserve==36 && live.reload_t==0);
    /* Same-kind network replacement exports old object without putaway or
     * timer reset; new object receives its own real ready transition. */
    live.mag=5; live.reserve=43; live.reload_t=1; live.reload_total=3;
    live.cooldown=.2f; live.trigger_state=WPN_TRIGGER_CHARGING; live.charge_t=.4f;
    p=plan(91); install(&p,0,4,7,31); p.select_weapon=1; p.inventory.current_weapon=0;
    CHECK(opence_weapons_apply(&s,&live,&p,transfer,NULL));
    CHECK(s.current==-1 && s.desired==0 && writes==1 && reads==5);
    CHECK(objects[2].machine.mag==5 && objects[2].machine.reserve==43);
    CHECK(objects[2].machine.heat==.45f && objects[2].machine.reload_t==1);
    CHECK(objects[2].machine.cooldown==.2f && objects[2].machine.trigger_state==WPN_TRIGGER_CHARGING);
    CHECK(opence_weapons_ready(&s,&live,0,20)); CHECK(live.mag==7 && live.reserve==31 && live.heat==0);
    CHECK(fabsf(live.cooldown-6.0f/30.0f)<1e-6f);
    /* Re-pick actual old object, preserving its object-owned state. */
    p=plan(91); p.slot_mask=4; p.inventory.weapon_ids[2]=objects[2].id;
    p.weapon_generation[2]=objects[2].generation;
    CHECK(opence_weapons_apply(&s,&live,&p,transfer,NULL)); CHECK(s.slot[2].machine.heat==.45f);
    CHECK(s.slot[2].machine.mag==5 && s.slot[2].machine.reserve==43);
    CHECK(opence_weapons_request(&s,2)); CHECK(!opence_weapons_ready(&s,&live,1,20));
    live.melee_ticks=2; CHECK(!opence_weapons_ready(&s,&live,0,20)); live.melee_ticks=0;
    CHECK(opence_weapons_ready(&s,&live,0,20)); CHECK(live.heat==.45f && live.mag==12);
    CHECK(live.slots[WPN_PISTOL].mag==12 && s.slot[0].machine.mag==7);
    /* Invalid shape/identity never changes live gameplay. */
    opence_weapons_note(&s,&live,20,0); opence_weapons_t old=s; weapon_t old_live=live;
    p=plan(92); CHECK(!opence_weapons_apply(&s,&live,&p,transfer,NULL));
    p=plan(91); p.ammo_mask=16; CHECK(!opence_weapons_apply(&s,&live,&p,transfer,NULL));
    p=plan(91); p.ammo_mask=4; p.inventory.weapon_ids[2]=objects[2].id; p.inventory.rounds_loaded[2][1]=1;
    CHECK(!opence_weapons_apply(&s,&live,&p,transfer,NULL));
    p=plan(91); install(&p,0,6,1,1); p.weapon_generation[0]++;
    CHECK(!opence_weapons_apply(&s,&live,&p,transfer,NULL));
    p=plan(91); install(&p,0,6,1,1); fail_read=1;
    CHECK(!opence_weapons_apply(&s,&live,&p,transfer,NULL)); fail_read=0;
    CHECK(!memcmp(&s,&old,sizeof s) && !memcmp(&live,&old_live,sizeof live));
    CHECK(!opence_weapons_request(&s,4) && !opence_weapons_request(&s,-2));
    CHECK(opence_weapons_request(&s,-1)); CHECK(opence_weapons_ready(&s,&live,0,20));
    CHECK(s.current==-1 && live.kind==WPN_TYPES);
    p=plan(91); p.slot_mask=8; CHECK(opence_weapons_apply(&s,&live,&p,transfer,NULL));
    CHECK(opence_weapons_request(&s,3)); CHECK(!opence_weapons_ready(&s,&live,0,20));
    p=plan(91); install(&p,3,7,19,41); CHECK(opence_weapons_apply(&s,&live,&p,transfer,NULL));
    CHECK(opence_weapons_ready(&s,&live,0,20) && live.kind==WPN_RIFLE && live.mag==19);
    const float ready_timer=live.cooldown;
    CHECK(fabsf(ready_timer-3.0f/30.0f)<1e-6f);
    /* Repeated snapshots do not manufacture a timer or grant ammo. */
    for (unsigned i=0;i<64;i++) {
        p=plan(91); CHECK(opence_weapons_apply(&s,&live,&p,transfer,NULL));
        CHECK(live.cooldown==ready_timer && live.mag==19);
    }
    /* Native forget compares slot0 with first usable later slot, not an
     * invented most-recent scan over all four carried objects. */
    ((wpn_def_t *)weapon_def(WPN_PISTOL))->flags&=~WPN_FLAG_MUST_BE_READIED;
    s.slot[0].used_tick=8; s.slot[1].used_tick=12; s.slot[2].used_tick=99;
    p=plan(91); p.slot_mask=8;
    CHECK(opence_weapons_apply(&s,&live,&p,transfer,NULL));
    CHECK(s.current==-1 && s.desired==1);
    p=plan(91); install(&p,3,7,19,41); p.select_weapon=1; p.inventory.current_weapon=3;
    CHECK(opence_weapons_apply(&s,&live,&p,transfer,NULL));
    CHECK(opence_weapons_ready(&s,&live,0,30)); live.cooldown=.27f;
    /* Release from an unmarked old slot is required when its replacement
     * has not arrived. Pending selection cannot operate the absent object. */
    p=plan(91); p.slot_mask=1; p.inventory.weapon_ids[0]=objects[7].id;
    p.weapon_generation[0]=objects[7].generation;
    p.select_weapon=1; p.inventory.current_weapon=3;
    CHECK(opence_weapons_apply(&s,&live,&p,transfer,NULL));
    CHECK(s.slot[0].id==objects[7].id && s.slot[3].id==-1);
    CHECK(s.slot[0].machine.cooldown==.27f && s.current==-1 && s.desired==3);
    CHECK(!opence_weapons_ready(&s,&live,0,31));
    printf("opence_weapons: %d failures, %d checks; state%zu machine%zu\n",failures,checks,sizeof s,sizeof bad);
    return failures!=0;
}
