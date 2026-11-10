#include "net/opence_hit.h"
#include <stdio.h>
#include <string.h>

static unsigned checks, failures, reads, resolves, currents;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; fprintf(stderr,"line%d: %s\n",__LINE__,#x); } } while (0)
static uint8_t sidecar[184];
static opence_hit_t state;
static opence_player_state_t players;
static opence_hit_context_t context;
static gameplay_native_hit_t hit;
static opence_hit_binding_t binding;
static float muzzle[3]={-8,2,3}, direction[3]={1,0,0}, point[3]={4,2,3}, normal[3]={-1,0,0};
static int resolve_ok=1, current_ok=1;
static int32_t stale_id;
static void w16(uint8_t *p, uint16_t u) { p[0]=(uint8_t)u; p[1]=(uint8_t)(u>>8); }
static void w32(uint8_t *p, uint32_t u) { for (unsigned i=0;i<4;i++) p[i]=(uint8_t)(u>>(8*i)); }
static void wf(uint8_t *p, float f) { uint32_t u; memcpy(&u,&f,4); w32(p,u); }
static int read_content(void *u, uint32_t off, void *out, size_t size) {
    (void)u; ++reads;
    if (off>sizeof sidecar || size>sizeof sidecar-off) return 0;
    memcpy(out,sidecar+off,size); return 1;
}
static int resolve(void *u, const gameplay_native_hit_t *v, opence_hit_binding_t *out) {
    (void)u; ++resolves;
    if (!resolve_ok || v->owner!=-1 || v->target!=5 || v->target_actor_id!=0x50005u ||
        v->owner_actor_id!=GP_INVALID_ID) return 0;
    *out=binding; return 1;
}
static int current(void *u, int32_t id, uint32_t generation) {
    (void)u; ++currents;
    return current_ok && id!=stale_id && (id==0x4560002 || id==0x4560003) && generation==binding.target_generation;
}
static int observe(void) { return opence_hit_observe(&state,&players,&context,&hit,resolve,NULL); }
static int fresh(void) { ++context.collision_serial; return observe(); }
static void setup(void) {
    memset(sidecar,0,sizeof sidecar);
    w32(sidecar+128,0x9010000u); w32(sidecar+132,0); memcpy(sidecar+136,"jpt!",4);
    w32(sidecar+140,0x9020001u); w32(sidecar+144,1); memcpy(sidecar+148,"proj",4);
    w32(sidecar+152,0x9010000u); w32(sidecar+156,0);
    w32(sidecar+160,0x9020001u); w32(sidecar+164,0x9010000u);
    for (unsigned i=0;i<3;i++) w32(sidecar+168+4*i,UINT32_MAX);
    w32(sidecar+180,0);
    opence_content_t content={.tags=2,.damages=1,.projectiles=1,.crc=123,.bytes=184};
    opence_load_ticket_t ticket={.generation=7,.revision=9,.sidecar_crc=123};
    CHECK(opence_hit_begin(&state,&ticket,11,&content,read_content,NULL)==1);
    memset(&players,0,sizeof players); players.active=1; players.content_revision=9;
    players.roster[0]=17; players.roster[1]=23; players.count=2;
    opence_player_inbox_t *b=&players.player[0];
    b->valid=OPENCE_PLAYER_CLOCK|OPENCE_PLAYER_BOUND|OPENCE_PLAYER_POSE|OPENCE_PLAYER_VITALITY;
    b->native_id=0x1230001; b->definition_id=0x7890008; b->local_generation=3;
    b->host_tick=100; b->creation_tick=b->life_tick=90;
    b->unit.player=17; b->unit.unit_id=b->native_id;
    b->unit.flags=OPENCE_UNIT_ALIVE|OPENCE_UNIT_PLACED;
    memset(&context,0,sizeof context); context.native_authority=1;
    context.connection_generation=7; context.content_generation=11; context.revision=9;
    context.client_tick=105; context.host_tick=100;
    memset(&hit,0,sizeof hit); hit.muzzle=muzzle; hit.direction=direction; hit.point=point; hit.normal=normal;
    hit.owner=-1; hit.owner_actor_id=GP_INVALID_ID; hit.target=5; hit.target_actor_id=0x50005;
    hit.projectile_tag=1; hit.distance=12; hit.scale=0.75f; hit.node=hit.region=hit.material=-1;
    memset(&binding,0,sizeof binding); binding.owner_id=b->native_id; binding.owner_definition_id=b->definition_id;
    binding.owner_generation=b->local_generation; binding.target_id=0x4560002;
    binding.target_definition_id=0x7890008; binding.target_generation=4; binding.owner_team=-1;
    binding.target_position[0]=5; binding.target_position[1]=6; binding.target_position[2]=7;
    resolve_ok=current_ok=1; stale_id=-1;
}
static void oracle(uint8_t out[108]) {
    memset(out,0,108); w32(out,0x4560002); w32(out+4,0x9010000); w32(out+8,8);
    out[12]=17; w16(out+14,65535); w32(out+16,0x1230001);
    for (unsigned i=0;i<3;i++) {
        wf(out+20+4*i,point[i]); wf(out+32+4*i,point[i]); wf(out+44+4*i,direction[i]);
        wf(out+72+4*i,binding.target_position[i]); wf(out+84+4*i,normal[i]);
    }
    wf(out+56,0.75f); wf(out+60,1); w16(out+68,65535);
    w16(out+96,65535); w16(out+98,65535); w16(out+100,65535); out[102]=1; w32(out+104,100);
}
static void wire_and_transfer(void) {
    setup(); unsigned before=reads;
    CHECK(fresh()==GP_HIT_NATIVE_REPORTED); CHECK(reads==before);
    CHECK(observe()==GP_HIT_NATIVE_DROPPED); CHECK(state.count==1);
    uint8_t packet[4095], copy[4095], expected[108]; opence_hit_receipt_t r, r2;
    memset(packet,0xa5,sizeof packet); memset(&r,0xa5,sizeof r);
    CHECK(!opence_hit_take(&state,&players,&context,current,NULL,packet,115,&r));
    CHECK(packet[0]==0xa5 && r.count==0xa5 && state.count==1);
    CHECK(opence_hit_take(&state,&players,&context,current,NULL,packet,sizeof packet,&r)==116);
    CHECK(state.count==1); memcpy(copy,packet,116);
    CHECK(opence_hit_take(&state,&players,&context,current,NULL,packet,sizeof packet,&r2)==116);
    CHECK(memcmp(packet,copy,116)==0); CHECK(!opence_hit_commit(&state,&r));
    r=r2;
    oracle(expected); CHECK(memcmp(packet+8,expected,108)==0);
    opence_dist_iter_t it; opence_dist_view_t view;
    CHECK(opence_dist_init(&it,packet,116,OPENCE_DIST_TCP,OPENCE_DIST_FROM_CLIENT)==OPENCE_DIST_OK);
    CHECK(opence_dist_next(&it,&view)==OPENCE_DIST_OK); CHECK(view.kind==OPENCE_DIST_HITS && view.count==1 && view.tick==105);
    CHECK(opence_hit_commit(&state,&r)==1); CHECK(!opence_hit_commit(&state,&r)); CHECK(!state.count);
    CHECK(fresh()==GP_HIT_NATIVE_REPORTED);
    CHECK(opence_hit_take(&state,&players,&context,current,NULL,packet,sizeof packet,&r)==116);
    CHECK(fresh()==GP_HIT_NATIVE_REPORTED); CHECK(!opence_hit_commit(&state,&r)); CHECK(state.count==2);
    opence_hit_cancel(&state); CHECK(state.loaded && !state.count); CHECK(!opence_hit_commit(&state,&r));
    CHECK(observe()==GP_HIT_NATIVE_DROPPED); /* cancel never revives old token */
    CHECK(reads==before);
}
static void pressure(void) {
    setup(); uint8_t packet[4095]; opence_hit_receipt_t r;
    for (unsigned i=0;i<45;i++) CHECK(fresh()==GP_HIT_NATIVE_REPORTED); /* 15 pellets x3 */
    CHECK(state.count==45);
    for (unsigned i=45;i<OPENCE_HIT_QUEUE;i++) CHECK(fresh()==GP_HIT_NATIVE_REPORTED);
    CHECK(fresh()==GP_HIT_NATIVE_DROPPED); CHECK(state.count==48);
    CHECK(opence_hit_take(&state,&players,&context,current,NULL,packet,sizeof packet,&r)==4004);
    CHECK(r.count==37); CHECK(opence_hit_commit(&state,&r)); CHECK(state.count==11);
    CHECK(opence_hit_take(&state,&players,&context,current,NULL,packet,sizeof packet,&r)==1196);
    CHECK(r.count==11); CHECK(opence_hit_commit(&state,&r)); CHECK(!state.count);
    for (unsigned i=48;i<256;i++) {
        CHECK(fresh()==GP_HIT_NATIVE_REPORTED);
        CHECK(opence_hit_take(&state,&players,&context,current,NULL,packet,sizeof packet,&r)==116);
        CHECK(opence_hit_commit(&state,&r));
    }
    CHECK(state.observed==256); CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    ++context.client_tick; CHECK(fresh()==GP_HIT_NATIVE_REPORTED); CHECK(state.count==1 && state.observed==1);
    ++context.client_tick; CHECK(fresh()==GP_HIT_NATIVE_REPORTED); CHECK(state.count==2); /* reliable staging survives ticks */
    --context.client_tick; CHECK(fresh()==GP_HIT_NATIVE_DROPPED); CHECK(state.count==2);
    CHECK(!opence_hit_take(&state,&players,&context,current,NULL,packet,sizeof packet,&r)); CHECK(!state.count);
    setup(); for (unsigned i=0;i<45;i++) CHECK(fresh()==GP_HIT_NATIVE_REPORTED);
    CHECK(opence_hit_take(&state,&players,&context,current,NULL,packet,350,&r)==332);
    CHECK(r.count==3 && state.count==45); /* retained transport backpressure: no commit */
    CHECK(opence_hit_take(&state,&players,&context,current,NULL,packet,350,&r)==332 && state.count==45);
    ++context.client_tick; ++context.host_tick;
    opence_hit_receipt_t old=r;
    CHECK(opence_hit_take(&state,&players,&context,current,NULL,packet,350,&r)==332);
    CHECK(!opence_hit_commit(&state,&old));
    old=r; old.count=2; CHECK(!opence_hit_commit(&state,&old));
    CHECK(opence_hit_commit(&state,&r) && state.count==42);
    CHECK(packet[4]==106 && packet[112]==100); /* current actual client / original collision host */
    for (unsigned i=0;i<14;i++) {
        CHECK(opence_hit_take(&state,&players,&context,current,NULL,packet,350,&r)==332);
        CHECK(opence_hit_commit(&state,&r));
    }
    CHECK(!state.count);
    setup(); for (unsigned i=0;i<45;i++) CHECK(fresh()==GP_HIT_NATIVE_REPORTED);
    CHECK(opence_hit_take(&state,&players,&context,current,NULL,packet,sizeof packet,&r)==4004);
    CHECK(opence_hit_commit(&state,&r)); CHECK(state.head==37 && state.count==8);
    binding.target_id=0x4560003;
    for (unsigned i=0;i<10;i++) CHECK(fresh()==GP_HIT_NATIVE_REPORTED);
    stale_id=0x4560002;
    CHECK(opence_hit_take(&state,&players,&context,current,NULL,packet,350,&r)==332);
    CHECK(state.count==10 && packet[8]==3 && packet[116]==3 && packet[224]==3);
    CHECK(opence_hit_commit(&state,&r) && state.count==7); /* in-place purge across ring wrap */
}
static void life_and_clock(void) {
    uint8_t packet[4095], copy[116]; opence_hit_receipt_t r;
    setup(); CHECK(fresh()==GP_HIT_NATIVE_REPORTED);
    CHECK(opence_hit_take(&state,&players,&context,current,NULL,copy,sizeof copy,&r)==116);
    context.host_tick=101; players.player[0].host_tick=101;
    players.player[0].unit.flags=0; players.player[0].unit.unit_id=-1;
    players.player[0].valid&=(uint8_t)~OPENCE_PLAYER_VITALITY; players.player[0].valid|=OPENCE_PLAYER_DEATH;
    CHECK(fresh()==GP_HIT_NATIVE_DROPPED); CHECK(state.count==1);
    CHECK(opence_hit_take(&state,&players,&context,current,NULL,packet,sizeof packet,&r)==116);
    CHECK(memcmp(copy,packet,116)==0); CHECK(opence_hit_commit(&state,&r)); /* original host100 retained */
    setup(); CHECK(fresh()==GP_HIT_NATIVE_REPORTED); ++players.player[0].local_generation;
    CHECK(!opence_hit_take(&state,&players,&context,current,NULL,packet,sizeof packet,&r)); CHECK(!state.count);
    setup(); CHECK(fresh()==GP_HIT_NATIVE_REPORTED); ++binding.target_generation;
    CHECK(!opence_hit_take(&state,&players,&context,current,NULL,packet,sizeof packet,&r)); CHECK(!state.count);
    setup(); CHECK(fresh()==GP_HIT_NATIVE_REPORTED);
    binding.target_id=0x4560003; CHECK(fresh()==GP_HIT_NATIVE_REPORTED);
    stale_id=0x4560002;
    CHECK(opence_hit_take(&state,&players,&context,current,NULL,packet,sizeof packet,&r)==116);
    CHECK(state.count==1 && packet[8]==3); CHECK(opence_hit_commit(&state,&r));
    setup(); CHECK(fresh()==GP_HIT_NATIVE_REPORTED); ++context.connection_generation;
    CHECK(fresh()==GP_HIT_NATIVE_DROPPED && !state.count);
    setup(); ++context.content_generation; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); ++context.revision; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); context.host_tick=99; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); context.host_tick=-1; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); context.client_tick=-1; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); context.host_tick=101; CHECK(fresh()==GP_HIT_NATIVE_REPORTED);
    context.host_tick=100; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); binding.owner_id^=0x10000; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); ++binding.owner_generation; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); binding.owner_definition_id^=0x10000; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); binding.target_id=2; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); binding.target_id=(int32_t)0xffff1fffu; CHECK(fresh()==GP_HIT_NATIVE_REPORTED);
    setup(); binding.target_id=(int32_t)0xffff2000u; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); binding.target_id=-1; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); binding.target_definition_id=8; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); binding.target_generation=0; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); hit.target_actor_id^=0x10000; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); players.player[0].unit.parts|=OPENCE_UNIT_RIDING; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); CHECK(fresh()==GP_HIT_NATIVE_REPORTED); context.native_authority=0;
    CHECK(observe()==GP_HIT_NOT_NATIVE && !state.count);
    CHECK(opence_hit_observe(NULL,NULL,NULL,NULL,NULL,NULL)==GP_HIT_NATIVE_DROPPED);
    context.native_authority=2; CHECK(observe()==GP_HIT_NATIVE_DROPPED);
    setup(); state.epoch=UINT32_MAX; CHECK(fresh()==GP_HIT_NATIVE_DROPPED && !state.loaded);
    setup(); CHECK(fresh()==GP_HIT_NATIVE_REPORTED); binding.target_id=0x4560003;
    CHECK(fresh()==GP_HIT_NATIVE_REPORTED); stale_id=0x4560002; state.epoch=UINT32_MAX-1;
    CHECK(!opence_hit_take(&state,&players,&context,current,NULL,packet,sizeof packet,&r) && !state.loaded);
}
static float bits_float(uint32_t u) { float f; memcpy(&f,&u,4); return f; }
static void malformed(void) {
    const uint32_t nonfinite[]={0x7fc00001u,0x7f800000u,0xff800000u,0x7f800001u};
    for (unsigned n=0;n<4;n++) for (unsigned field=0;field<7;field++) {
        setup(); float bad[3]={1,0,0}; bad[n%3]=bits_float(nonfinite[n]);
        switch(field) {
        case 0: hit.muzzle=bad; break; case 1: hit.point=bad; break;
        case 2: hit.direction=bad; break; case 3: hit.normal=bad; break;
        case 4: hit.scale=bad[n%3]; break; case 5: hit.distance=bad[n%3]; break;
        default: memcpy(binding.target_position,bad,12); break;
        }
        CHECK(fresh()==GP_HIT_NATIVE_DROPPED && !state.count);
    }
    setup(); hit.node=0; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); hit.region=hit.body_part=1; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); hit.material=hit.surface_type=1; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); hit.body_part=9; hit.surface_type=65000; CHECK(fresh()==GP_HIT_NATIVE_REPORTED);
    setup(); hit.scale=1.1f; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); hit.scale=-0.1f; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); hit.distance=-1; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); hit.projectile_tag=0x10001; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); hit.projectile_index=1; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); state.mapping[0].impact_damage_id=OPENCE_CONTENT_NONE; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); float zero[3]={0}; hit.direction=zero; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); hit.point=NULL; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); resolve_ok=0; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); binding.owner_team=128; CHECK(fresh()==GP_HIT_NATIVE_DROPPED);
    setup(); context.collision_serial=UINT32_MAX; CHECK(observe()==GP_HIT_NATIVE_REPORTED);
    context.collision_serial=1; CHECK(observe()==GP_HIT_NATIVE_DROPPED);
    ++players.player[0].local_generation; ++binding.owner_generation;
    CHECK(observe()==GP_HIT_NATIVE_DROPPED); /* serial is connection-scoped, no life reset */
    setup(); context.collision_serial=1; CHECK(observe()==GP_HIT_NATIVE_REPORTED);
    ++players.player[0].local_generation; ++binding.owner_generation;
    context.collision_serial=1; CHECK(observe()==GP_HIT_NATIVE_DROPPED);
    CHECK(fresh()==GP_HIT_NATIVE_REPORTED); /* real new token, same connection, new life */
}
static void loader(void) {
    setup(); opence_content_t v={.tags=2,.damages=1,.projectiles=1,.crc=123,.bytes=184};
    opence_load_ticket_t t={.generation=7,.revision=9,.sidecar_crc=123};
    sidecar[160]^=1; CHECK(!opence_hit_begin(&state,&t,11,&v,read_content,NULL) && !state.loaded);
    setup(); sidecar[164]^=1; CHECK(!opence_hit_begin(&state,&t,11,&v,read_content,NULL) && !state.loaded);
    setup(); t.sidecar_crc=124; CHECK(!opence_hit_begin(&state,&t,11,&v,read_content,NULL));
    setup(); t.sidecar_crc=123; v.projectiles=33; CHECK(!opence_hit_begin(&state,&t,11,&v,read_content,NULL));
    CHECK(!opence_hit_begin(NULL,&t,11,&v,read_content,NULL)); opence_hit_cancel(NULL); opence_hit_close(NULL);
}
int main(int argc, char **argv) {
    if (argc==2 && strcmp(argv[1],"--wire")==0) {
        setup(); if (fresh()!=GP_HIT_NATIVE_REPORTED) return 1;
        return fwrite(state.queue[0].entry,1,108,stdout)==108?0:1;
    }
    wire_and_transfer(); pressure(); life_and_clock(); malformed(); loader();
    printf("opence_hit: %u failures, %u checks; state %zu B, receipt %zu B; reads %u resolves %u current %u\n",
        failures,checks,sizeof state,sizeof(opence_hit_receipt_t),reads,resolves,currents);
    return failures?1:0;
}
