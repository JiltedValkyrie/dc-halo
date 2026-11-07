/* Real gameplay pool and production level population; synthetic placements
 * and tag lookup stand in for a loaded BSP. No target/runtime claim. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gameplay.h"
#include "collision.h"
#include "mp_level.h"
#include "mp_net.h"
#include "mp_prediction.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c); exit(1); } } while (0)
static gameplay_t gameplay;
static int mp_mode=2, show_stats, firefight_mode;
static float cam[3], player_head=COLL_HEAD;
typedef struct { unsigned kind, model, hidden, absent; float pos[3]; } placement_t;
static placement_t placements[8];
static unsigned static_placement_count;
static struct { uint32_t tag; } models[]={{101}};
typedef struct { mp_match_t match; struct {mp_net_ticket_t ticket;} online; } mp_run_t;
static mp_run_t run, *mp_run=&run;
static mp_match_t *mp_live=&run.match;
static const wpn_item_t item={.kind=WPN_ITEM_HEALTH,.amount=100};
static const wpn_item_t *fixture_item_ptr(uint32_t tag) { (void)tag; return &item; }
static const float *pickup_original_pos(unsigned i,const float *pos) { (void)i; return pos; }
static unsigned firefight_pickup_amount(unsigned kind,unsigned amount) { (void)kind; return amount; }
static void skull_pickups_populate(const float *feet) { (void)feet; CHECK(mp_mode); }
#define weapon_item fixture_item_ptr
#include "mp_pickup_generated.h"
#undef weapon_item

static const float host[3]={0,0,0}, peer[3]={50,0,0}, far[3]={100,0,0};
static int present(uint32_t id) {
    for (unsigned i=0;i<GP_MAX_PICKUPS;i++)
        if (gameplay.pickups[i].occupied && gameplay.pickups[i].id==id) return (int)i;
    return -1;
}
static unsigned residents(int drops_only) {
    unsigned n=0;
    for (unsigned i=0;i<GP_MAX_PICKUPS;i++)
        n+=gameplay.pickups[i].occupied && (!drops_only || !gameplay.pickups[i].model_tag);
    return n;
}
static void reset(void) {
    gameplay_release(&gameplay); gameplay_init(&gameplay,1,1);
    memset(&run,0,sizeof run); mp_run=&run; mp_live=&run.match; mp_mode=2;
    memset(placements,0,sizeof placements); static_placement_count=0;
    cam[0]=cam[1]=0; cam[2]=coll_eye_offset(player_head)+COLL_RADIUS;
    run.online.ticket.role=NET_ROLE_HOST; run.online.ticket.humans=2;
    run.match.game.p[1].in_game=run.match.game.p[1].alive=1;
    run.match.actor_of[1]=5;
    gameplay.actors[5]=(gameplay_actor_t){.occupied=1,.id=0,.state=GP_IDLE};
    memcpy(gameplay.actors[5].pos,peer,12);
}
static void pool(void) {
    reset();
    CHECK(gameplay_spawn_pickup(&gameplay,1,101,GP_PICKUP_HEALTH,100,host)>=0);
    CHECK(gameplay_spawn_pickup(&gameplay,2,101,GP_PICKUP_HEALTH,100,peer)>=0);
    CHECK(gameplay_spawn_weapon_pickup(&gameplay,3,0,1,10,7,128,peer)>=0);
    CHECK(gameplay_spawn_pickup(&gameplay,4,101,GP_PICKUP_HEALTH,100,far)>=0);
    gameplay_update_pickup_residency_pair(&gameplay,host,peer,4);
    CHECK(present(1)>=0 && present(2)>=0 && present(3)>=0 && present(4)<0);
    gameplay_update_pickup_residency(&gameplay,host,4);
    CHECK(present(1)>=0 && present(2)<0 && present(3)<0);
    gameplay_update_pickup_residency_pair(&gameplay,host,peer,4);
    int slot=present(3); CHECK(slot>=0);
    CHECK(gameplay.pickups[slot].amount==11 && gameplay.pickups[slot].loaded==7 && gameplay.pickups[slot].age_q==128);
    gameplay_remove_pickup(&gameplay,slot);
    gameplay_update_pickup_residency_pair(&gameplay,host,peer,4);
    CHECK(present(3)<0); /* taken never resurrected */
    CHECK(gameplay_spawn_pickup(&gameplay,2,101,GP_PICKUP_HEALTH,100,peer)>=0);
    float invalid[3]; memcpy(invalid,peer,12); uint32_t nan=0x7fc00000; memcpy(invalid,&nan,4);
    gameplay_update_pickup_residency_pair(&gameplay,host,invalid,4);
    CHECK(present(1)>=0 && present(2)<0); /* fast-math must not accept NaN */
    CHECK(gameplay_spawn_pickup(&gameplay,2,101,GP_PICKUP_HEALTH,100,peer)>=0);
    gameplay_update_pickup_residency_pair(&gameplay,host,NULL,4); CHECK(present(2)<0);
    float edge[3]={54,0,0};
    CHECK(gameplay_spawn_pickup(&gameplay,5,101,GP_PICKUP_AMMO,10,edge)>=0);
    gameplay_update_pickup_residency_pair(&gameplay,host,peer,4); CHECK(present(5)>=0);
    edge[0]=54.1f; CHECK(gameplay_spawn_pickup(&gameplay,6,101,GP_PICKUP_AMMO,10,edge)>=0);
    gameplay_update_pickup_residency_pair(&gameplay,host,peer,4); CHECK(present(6)<0);
    gameplay.pickup_pack_range=8; edge[0]=56;
    CHECK(gameplay_spawn_pickup(&gameplay,7,101,GP_PICKUP_HEALTH,100,edge)>=0);
    gameplay_update_pickup_residency_pair(&gameplay,host,peer,4); CHECK(present(7)>=0);
    reset();
    for (unsigned i=0;i<GP_MAX_PICKUPS;i++)
        CHECK(gameplay_spawn_weapon_pickup(&gameplay,100+i,0,1,10,7,0,i&1?peer:host)>=0);
    gameplay_update_pickup_residency_pair(&gameplay,host,peer,4);
    CHECK(residents(1)==GP_MAX_DROP_RESIDENT && residents(0)==GP_MAX_DROP_RESIDENT);
    CHECK(gameplay_spawn_pickup(&gameplay,300,101,GP_PICKUP_HEALTH,100,peer)>=0);
    CHECK(gameplay_spawn_pickup(&gameplay,301,101,GP_PICKUP_HEALTH,100,host)>=0);
    /* Eviction retains dropped inventory for a later visit. No doubled pool. */
    gameplay_update_pickup_residency_pair(&gameplay,far,NULL,4); CHECK(residents(0)==0);
    gameplay_update_pickup_residency_pair(&gameplay,host,peer,4); CHECK(residents(1)==GP_MAX_DROP_RESIDENT);
}
static void authority_and_population(void) {
    reset();
    float out[NET_MAX_GUESTS][3]; CHECK(mp_level_pickup_peers(out) && !memcmp(out,peer,12));
    gameplay.player.dead=1; CHECK(mp_level_pickup_peers(out)); /* host death cannot hide guest's items */
    gameplay.player.dead=0;
    run.online.ticket.role=NET_ROLE_GUEST; CHECK(!mp_level_pickup_peers(out));
    run.online.ticket.role=NET_ROLE_HOST;
    mp_mode=1; CHECK(!mp_level_pickup_peers(out)); mp_mode=2;
    run.match.game.p[1].alive=0; CHECK(!mp_level_pickup_peers(out)); run.match.game.p[1].alive=1;
    run.match.game.p[1].in_game=0; CHECK(!mp_level_pickup_peers(out)); run.match.game.p[1].in_game=1;
    gameplay.actors[5].id=9; CHECK(!mp_level_pickup_peers(out)); gameplay.actors[5].id=0;
    gameplay.actors[5].state=GP_DEAD; CHECK(!mp_level_pickup_peers(out)); gameplay.actors[5].state=GP_IDLE;
    gameplay.actors[5].occupied=0; CHECK(!mp_level_pickup_peers(out)); gameplay.actors[5].occupied=1;
    mp_live=NULL; CHECK(!mp_level_pickup_peers(out)); mp_live=&run.match;
    mp_run=NULL; CHECK(!mp_level_pickup_peers(out)); mp_run=&run;
    uint32_t inf=0x7f800000; memcpy(gameplay.actors[5].pos,&inf,4);
    CHECK(!mp_level_pickup_peers(out)); memcpy(gameplay.actors[5].pos,peer,12);
    static_placement_count=5;
    for(unsigned i=0;i<5;i++) {placements[i].kind=3;placements[i].pos[0]=50+(float)i;}
    placements[1].absent=1; placements[2].hidden=1;
    populate_pickups();
    CHECK(residents(0)==2); /* peer's x=50 and boundary x=53; no hidden/absent/x=54 */
    for(unsigned i=0;i<GP_MAX_PICKUPS;i++) if(gameplay.pickups[i].occupied)
        CHECK(gameplay.pickups[i].pos[0]==50 || gameplay.pickups[i].pos[0]==53);
    gameplay.player.dead=1; populate_pickups(); CHECK(residents(0)==2);
    run.match.game.p[1].alive=0; populate_pickups(); CHECK(residents(0)==0);
    run.match.game.p[1].alive=1; populate_pickups(); CHECK(residents(0)==2);
    gameplay_remove_pickup(&gameplay,0); populate_pickups(); CHECK(residents(0)==1 && placements[0].hidden);
    run.online.ticket.role=NET_ROLE_GUEST; populate_pickups(); CHECK(residents(0)==0);
    run.online.ticket.role=NET_ROLE_HOST; mp_mode=1; populate_pickups(); CHECK(residents(0)==0);
}
int main(void) {
    _Static_assert(GP_MAX_PICKUPS==40 && GP_MAX_DROP_RESIDENT==16,"existing shared pool caps");
    pool(); authority_and_population(); gameplay_release(&gameplay);
    puts("PASS pickup residency: two centers, authority, persistence, shared caps"); return 0;
}
