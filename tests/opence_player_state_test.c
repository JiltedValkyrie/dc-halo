/* Lifecycle/ordering fixtures over real native wire-shaped unit entries.
 * The resolver models success/failure of an external actual-object layer;
 * it does not establish a real loaded map or playable network session. */
#include "net/opence_player_state.h"

#include <stdio.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; \
    printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
#define A_ID INT32_C(0x0001000b)
#define B_ID INT32_C(0x0002000b)
#define C_ID INT32_C(0x0003000b)
#define R_ID INT32_C(0x0004000c)
#define REV 7u

typedef struct {
    opence_player_object_t object[4];
    unsigned present, calls;
    int result;
} objects_t;

static int resolve(void *user, int32_t id, opence_player_object_t *out)
{
    objects_t *objects = user;
    unsigned i;
    ++objects->calls;
    for (i = 0; i < 4; ++i) if (objects->object[i].native_id == id) {
        if (!(objects->present & (1u << i))) return 0;
        *out = objects->object[i]; return objects->result;
    }
    return 0;
}

static void object_init(objects_t *o)
{
    static const int32_t ids[4] = { A_ID, B_ID, C_ID, R_ID };
    static const uint32_t times[4] = { 90, 120, 130, 91 };
    unsigned i;
    memset(o, 0, sizeof(*o)); o->present = 15; o->result = 1;
    for (i = 0; i < 4; ++i) {
        o->object[i].content_revision = REV;
        o->object[i].native_id = ids[i];
        o->object[i].definition_id = INT32_C(0x12340009);
        o->object[i].creation_tick = times[i];
        o->object[i].local_generation = i + 1;
        o->object[i].local_unit = (uint16_t)(i == 3 ? 4 : 3);
    }
}

static void w16(uint8_t *p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static void w32(uint8_t *p, uint32_t v) {
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24);
}
static void wf(uint8_t *p, float v) { uint32_t b; memcpy(&b,&v,4); w32(p,b); }

/* Native field order independently taken from distributed_unit_state_write,
 * network_distributed.c:1762-1830. No application encoder is called here. */
static size_t alive(uint8_t *b, uint8_t player, int32_t id,
                    uint8_t flags, float x, uint16_t body, uint16_t ack)
{
    size_t n=3;
    memset(b,0,64); b[0]=player; b[1]=flags | OPENCE_UNIT_ALIVE;
    w32(b+n,(uint32_t)id); n+=4;
    if (flags & OPENCE_UNIT_PLACED) {
        wf(b+n,x); wf(b+n+4,2); wf(b+n+8,3); n+=12;
        w16(b+n,1024); n+=6;
        w16(b+n,32767); n+=6;
    }
    if (flags & OPENCE_UNIT_PREDICTED) { w16(b+n,ack); n+=2; }
    w16(b+n,body); w16(b+n+2,8192); n+=4;
    return n;
}
static size_t dead(uint8_t *b, uint8_t player, uint8_t killer)
{
    memset(b,0,4); b[0]=player;
    if (killer != 255) { b[2]=OPENCE_UNIT_KILLER; b[3]=killer; return 4; }
    return 3;
}
static int take(opence_player_state_t *s, objects_t *objects, uint32_t tick,
                 const uint8_t *b, size_t n, uint8_t count)
{
    opence_dist_view_t v;
    memset(&v,0,sizeof(v)); v.entries=b; v.size=n;
    memcpy(&v.tick,&tick,4); v.kind=OPENCE_DIST_UNITS; v.count=count;
    return opence_player_state_take(s,REV,&v,resolve,objects);
}

static void test_init(void)
{
    opence_player_state_t s, saved;
    uint8_t roster[2]={17,99};
    memset(&s,0x4a,sizeof(s)); saved=s;
    CHECK(opence_player_state_init(&s,0,roster,2,0)==OPENCE_PLAYER_INVALID);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    CHECK(opence_player_state_init(&s,REV,roster,2,2)==OPENCE_PLAYER_INVALID);
    roster[1]=17;
    CHECK(opence_player_state_init(&s,REV,roster,2,0)==OPENCE_PLAYER_INVALID);
    roster[1]=128;
    CHECK(opence_player_state_init(&s,REV,roster,2,0)==OPENCE_PLAYER_INVALID);
    roster[1]=99;
    CHECK(opence_player_state_init(&s,REV,roster,2,0)==0);
    CHECK(s.active && s.content_revision==REV && s.roster[0]==17 && s.roster[1]==99);
    CHECK(s.player[0].valid==0 && s.player[1].native_id==-1);
    CHECK(s.player[0].unit.unit_id==-1 && s.player[0].unit.up[2]==32767);
    CHECK(sizeof(s)<=OPENCE_PLAYER_STATE_MAX); /* 8 inboxes since the N-player roster (was 2 in 256) */
}

/* F-MP-LOBBY-L4: the roster sizes a dedicated server can send: 0 players refused, 1 and 16 (OPENCE_PLAYER_SLOTS) taken, 17 and a bad local slot refused, two entries for one body refused */
static void test_roster_sizes(void)
{
    opence_player_state_t s, saved;
    uint8_t roster[OPENCE_PLAYER_SLOTS + 1];
    unsigned i;
    for (i = 0; i < sizeof roster; ++i) roster[i] = (uint8_t)(10 + i);
    memset(&s, 0x4a, sizeof s); saved = s;
    CHECK(opence_player_state_init(&s, REV, roster, 0, 0) == OPENCE_PLAYER_INVALID && !memcmp(&s, &saved, sizeof s));   /* no player: nothing taken, state untouched */
    CHECK(opence_player_state_init(&s, REV, roster, 1, 0) == 0 && s.count == 1 && s.local_slot == 0 && s.roster[0] == 10 && s.roster[1] == 255);   /* the lone player of a dedicated server */
    CHECK(opence_player_state_init(&s, REV, roster, 1, 1) == OPENCE_PLAYER_INVALID);   /* a second local slot in a roster of one */
    roster[1] = roster[0];
    CHECK(opence_player_state_init(&s, REV, roster, 2, 0) == OPENCE_PLAYER_INVALID);   /* two slots on one machine's body: refused */
    roster[1] = 11;
    CHECK(opence_player_state_init(&s, REV, roster, OPENCE_PLAYER_SLOTS, OPENCE_PLAYER_SLOTS - 1) == 0 && s.count == OPENCE_PLAYER_SLOTS && s.roster[OPENCE_PLAYER_SLOTS - 1] == 10 + OPENCE_PLAYER_SLOTS - 1);
    CHECK(opence_player_state_init(&s, REV, roster, OPENCE_PLAYER_SLOTS + 1, 0) == OPENCE_PLAYER_INVALID);   /* 17 */
    CHECK(sizeof s <= OPENCE_PLAYER_STATE_MAX);
}

static void test_pose_vitality_and_atomicity(void)
{
    opence_player_state_t s,saved;
    objects_t objects;
    uint8_t roster[2]={17,99}, b[128];
    size_t n,k;
    object_init(&objects);
    CHECK(opence_player_state_init(&s,REV,roster,2,0)==0);
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED|OPENCE_UNIT_PREDICTED,1,16384,65534);
    CHECK(take(&s,&objects,100,b,n,1)==1);
    CHECK(s.player[0].native_id==A_ID && s.player[0].definition_id==INT32_C(0x12340009));
    CHECK(s.player[0].local_unit==3 && s.player[0].local_generation==1);
    CHECK(s.player[0].pose_tick==100 && s.player[0].vitality_tick==100);
    CHECK(s.player[0].prediction_tick==100 && s.player[0].unit.predicted_tick==-2);
    CHECK(s.player[0].unit.body==16384 && s.player[0].unit.shield==8192);
    CHECK(s.player[0].unit.velocity[0]==1024 && s.player[0].unit.position[0]==1);
    saved=s;
    CHECK(take(&s,&objects,100,b,n,1)==0 && memcmp(&s,&saved,sizeof(s))==0);
    wf(b+7,5);
    CHECK(take(&s,&objects,100,b,n,1)==OPENCE_PLAYER_AMBIGUOUS);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    n=alive(b,99,R_ID,OPENCE_UNIT_PLACED,9,14000,0);
    CHECK(take(&s,&objects,100,b,n,1)==1); /* equal tick, other player */
    CHECK(s.player[1].native_id==R_ID && s.player[1].pose_tick==100);
    saved=s;
    n=alive(b,99,A_ID,OPENCE_UNIT_PLACED,8,14000,0);
    CHECK(take(&s,&objects,101,b,n,1)==OPENCE_PLAYER_OBJECT);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    n=alive(b,17,A_ID,0,0,12000,0);
    CHECK(take(&s,&objects,101,b,n,1)==1);
    CHECK(s.player[0].unit.position[0]==1 && s.player[0].pose_tick==100);
    CHECK(s.player[0].vitality_tick==101 && s.player[0].unit.body==12000);
    CHECK(s.player[0].prediction_tick==100 && s.player[0].unit.predicted_tick==-2);
    CHECK((s.player[0].valid & OPENCE_PLAYER_POSE)!=0 && !(s.player[0].unit.flags & OPENCE_UNIT_PLACED));
    saved=s;
    CHECK(take(&s,&objects,101,b,n,1)==0 && memcmp(&s,&saved,sizeof(s))==0);
    CHECK(take(&s,&objects,99,b,n,1)==0 && memcmp(&s,&saved,sizeof(s))==0);
    /* Good first entry, a player outside the roster second (joined after the load): the roster's entry applies, the other is
     * read past and changes nothing of player 1. */
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED,2,10000,0);
    k=alive(b+n,77,R_ID,OPENCE_UNIT_PLACED,10,12000,0);
    { opence_player_state_t joiner=s;
      CHECK(take(&joiner,&objects,102,b,n+k,2)==1);
      CHECK(joiner.player[0].unit.position[0]==2 && joiner.player[0].unit.body==10000);
      CHECK(memcmp(&joiner.player[1],&saved.player[1],sizeof saved.player[1])==0);
      /* a truncated outsider entry still refuses the whole view */
      saved=joiner;
      CHECK(take(&joiner,&objects,103,b,n+k-1,2)==OPENCE_PLAYER_INVALID && memcmp(&joiner,&saved,sizeof saved)==0); }
    /* The host adds that player to the match (ADD_PLAYER_INGAME): appended to the roster with an empty inbox; added once; a full
     * roster or a bad slot refuses. Its unit entry then is no longer an outsider's. */
    { opence_player_state_t joined=s;
      CHECK(opence_player_state_add(&joined,77)==2 && joined.count==3 && joined.roster[2]==77 && joined.player[2].unit.player==77);
      CHECK(joined.player[2].native_id==-1 && !(joined.player[2].valid&OPENCE_PLAYER_BOUND));
      CHECK(opence_player_state_add(&joined,77)==2 && joined.count==3);
      CHECK(opence_player_state_add(&joined,17)==0 && opence_player_state_add(&joined,128)==OPENCE_PLAYER_INVALID);
      for (unsigned q=0;joined.count<OPENCE_PLAYER_SLOTS;q++) CHECK(opence_player_state_add(&joined,40+q)>=3);
      CHECK(opence_player_state_add(&joined,120)==OPENCE_PLAYER_INVALID && joined.count==OPENCE_PLAYER_SLOTS);
      opence_player_state_t closed=s; opence_player_state_close(&closed);
      CHECK(opence_player_state_add(&closed,77)==OPENCE_PLAYER_INVALID);
      /* the view that skipped player 77 now reaches it: the entry is read for roster index 2 (its unit is not bound here, so
       * the whole view is refused as an unknown object instead of the entry being skipped) */
      joined=s; CHECK(opence_player_state_add(&joined,77)==2);
      CHECK(take(&joined,&objects,102,b,n+k,2)!=1 || joined.player[2].native_id!=-1); }
    saved=s;
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    k=alive(b+n,99,R_ID,OPENCE_UNIT_PLACED,10,12000,0);
    objects.present &= ~8u;
    CHECK(take(&s,&objects,102,b,n+k,2)==OPENCE_PLAYER_OBJECT);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    objects.present |= 8u;
    CHECK(take(&s,&objects,102,b,n+k,2)==2);
    CHECK(s.player[0].unit.position[0]==2 && s.player[1].unit.position[0]==10);
    saved=s;
    k=alive(b+n,17,A_ID,OPENCE_UNIT_PLACED,8,12000,0);
    CHECK(take(&s,&objects,103,b,n+k,2)==OPENCE_PLAYER_INVALID);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    CHECK(take(&s,&objects,103,b,n+1,1)==OPENCE_PLAYER_INVALID);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    CHECK(take(&s,&objects,103,b,n-1,1)==OPENCE_PLAYER_INVALID);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    n=alive(b,99,R_ID,OPENCE_UNIT_PLACED,11,10000,0);
    CHECK(take(&s,&objects,103,b,n,1)==1); saved=s;
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED,3,9000,0);
    k=alive(b+n,99,R_ID,OPENCE_UNIT_PLACED,12,10000,0);
    CHECK(take(&s,&objects,103,b,n+k,2)==OPENCE_PLAYER_AMBIGUOUS);
    CHECK(memcmp(&s,&saved,sizeof(s))==0); /* first update also rolled back */
}

static void test_object_binding(void)
{
    opence_player_state_t s,saved;
    objects_t objects;
    uint8_t roster[2]={17,99}, b[64];
    size_t n;
    object_init(&objects); CHECK(opence_player_state_init(&s,REV,roster,2,0)==0); saved=s;
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED,1,16384,0);
    objects.present=0;
    CHECK(take(&s,&objects,100,b,n,1)==OPENCE_PLAYER_OBJECT);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    objects.present=15; objects.object[0].content_revision=REV+1;
    CHECK(take(&s,&objects,100,b,n,1)==OPENCE_PLAYER_OBJECT);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    objects.object[0].content_revision=REV; objects.object[0].local_unit=UINT16_MAX;
    CHECK(take(&s,&objects,100,b,n,1)==OPENCE_PLAYER_OBJECT);
    objects.object[0].local_unit=3; objects.object[0].local_generation=0;
    CHECK(take(&s,&objects,100,b,n,1)==OPENCE_PLAYER_OBJECT);
    objects.object[0].local_generation=1;
    objects.result=-1;
    CHECK(take(&s,&objects,100,b,n,1)==OPENCE_PLAYER_OBJECT);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    objects.result=1;
    CHECK(take(&s,&objects,89,b,n,1)==0 && memcmp(&s,&saved,sizeof(s))==0);
    CHECK(take(&s,&objects,100,b,n,1)==1); saved=s;
    objects.object[0].local_generation=2;
    CHECK(take(&s,&objects,101,b,n,1)==OPENCE_PLAYER_OBJECT);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    objects.object[0].local_generation=1;
    CHECK(opence_player_state_forget(&s,REV,A_ID,2)==0);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    CHECK(opence_player_state_forget(&s,REV,A_ID,1)==1);
    CHECK(s.player[0].valid==OPENCE_PLAYER_CLOCK && s.player[0].retired_id==A_ID);
    CHECK(s.player[0].native_id==-1 && s.player[0].local_unit==UINT16_MAX);
    saved=s;
    CHECK(take(&s,&objects,101,b,n,1)==0 && memcmp(&s,&saved,sizeof(s))==0);
    n=alive(b,17,B_ID,0,0,16384,0);
    CHECK(take(&s,&objects,120,b,n,1)==1);
    CHECK(s.player[0].native_id==B_ID && !(s.player[0].valid & OPENCE_PLAYER_POSE));
    CHECK(!(s.player[0].valid & OPENCE_PLAYER_PREDICTION));
    saved=s;
    objects.object[2].creation_tick=119;
    n=alive(b,17,C_ID,OPENCE_UNIT_PLACED,4,16000,0);
    CHECK(take(&s,&objects,131,b,n,1)==0); /* later arrival cannot attach an older object */
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
}

static void test_death_and_new_life(void)
{
    opence_player_state_t s,saved;
    objects_t objects;
    uint8_t roster[2]={17,99}, b[64]; size_t n;
    object_init(&objects); CHECK(opence_player_state_init(&s,REV,roster,2,0)==0);
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED|OPENCE_UNIT_PREDICTED,1,16384,44);
    CHECK(take(&s,&objects,100,b,n,1)==1); saved=s;
    n=dead(b,17,99);
    CHECK(take(&s,&objects,100,b,n,1)==OPENCE_PLAYER_AMBIGUOUS);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    CHECK(take(&s,&objects,101,b,n,1)==1);
    CHECK(s.player[0].valid & OPENCE_PLAYER_DEATH);
    CHECK(!(s.player[0].valid & (OPENCE_PLAYER_VITALITY|OPENCE_PLAYER_PREDICTION)));
    CHECK(s.player[0].native_id==A_ID && s.player[0].unit.unit_id==-1);
    CHECK(s.player[0].unit.killer==99 && s.player[0].unit.body==16384); /* no invented zero */
    CHECK(take(&s,&objects,102,b,n,1)==1);
    CHECK(s.player[0].death_tick==101 && s.player[0].host_tick==102);
    n=alive(b,17,B_ID,0,0,15000,0);
    CHECK(take(&s,&objects,120,b,n,1)==1);
    CHECK(s.player[0].native_id==B_ID && s.player[0].retired_id==A_ID);
    CHECK(s.player[0].valid==(OPENCE_PLAYER_BOUND|OPENCE_PLAYER_CLOCK|OPENCE_PLAYER_VITALITY|OPENCE_PLAYER_WIRE));
    CHECK(s.player[0].pose_tick==0 && s.player[0].prediction_tick==0 && s.player[0].unit.predicted_tick==0);
    saved=s;
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED,2,16384,0);
    CHECK(take(&s,&objects,121,b,n,1)==0 && memcmp(&s,&saved,sizeof(s))==0);
    n=dead(b,17,99);
    CHECK(take(&s,&objects,119,b,n,1)==0 && memcmp(&s,&saved,sizeof(s))==0);
    CHECK(take(&s,&objects,120,b,n,1)==OPENCE_PLAYER_AMBIGUOUS);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    CHECK(take(&s,&objects,121,b,n,1)==1);
    CHECK(s.player[0].valid & OPENCE_PLAYER_DEATH);
    n=alive(b,17,C_ID,OPENCE_UNIT_PLACED|OPENCE_UNIT_PREDICTED,3,16384,1);
    CHECK(take(&s,&objects,130,b,n,1)==1);
    CHECK(s.player[0].native_id==C_ID && s.player[0].local_generation==3);
    CHECK(s.player[0].unit.position[0]==3 && s.player[0].unit.predicted_tick==1);
    CHECK(!(s.player[0].valid & OPENCE_PLAYER_DEATH));
}

static void test_wire_rejection_and_reset(void)
{
    opence_player_state_t s,saved;
    opence_dist_view_t v;
    objects_t objects;
    uint8_t roster[2]={17,99}, b[64]; size_t n;
    object_init(&objects); CHECK(opence_player_state_init(&s,REV,roster,2,0)==0); saved=s;
    n=alive(b,99,R_ID,OPENCE_UNIT_PLACED|OPENCE_UNIT_PREDICTED,1,16384,12);
    CHECK(take(&s,&objects,100,b,n,1)==OPENCE_PLAYER_UNSUPPORTED);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    /* Insert native riding fields after ID; this valid codec shape is outside
     * the initial on-foot consumer contract, not silently approximated. */
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED,1,16384,0);
    memmove(b+13,b+7,n-7); n+=6; b[2]|=OPENCE_UNIT_RIDING;
    w32(b+7,(uint32_t)R_ID); w16(b+11,0);
#if defined(DCE_XP_VEHICLES) && DCE_XP_VEHICLES
    /* XP_VEHICLES: the riding part is taken with the vehicle and seat it names (the level applies the seat) */
    CHECK(take(&s,&objects,100,b,n,1)==1);
    CHECK(s.player[0].unit.vehicle_id==R_ID && s.player[0].unit.seat==0 && (s.player[0].unit.parts&OPENCE_UNIT_RIDING));
    s=saved;
    /* a native rider has no PLACED pose: the last pose stays, the vehicle and seat change */
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED,5,16384,0);
    CHECK(take(&s,&objects,100,b,n,1)==1);
    n=alive(b,17,A_ID,0,0,12000,0);
    memmove(b+13,b+7,n-7); n+=6; b[2]|=OPENCE_UNIT_RIDING;
    w32(b+7,(uint32_t)R_ID); w16(b+11,2);
    CHECK(take(&s,&objects,101,b,n,1)==1);
    CHECK(s.player[0].unit.position[0]==5 && s.player[0].unit.vehicle_id==R_ID && s.player[0].unit.seat==2 && s.player[0].unit.body==12000);
    s=saved;
#else
    CHECK(take(&s,&objects,100,b,n,1)==OPENCE_PLAYER_UNSUPPORTED);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
#endif
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED,1,16384,0);
    w32(b+7,UINT32_C(0x7fc00000));
    CHECK(take(&s,&objects,100,b,n,1)==OPENCE_PLAYER_INVALID);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED,1,16384,0);
    memset(&v,0,sizeof(v)); v.entries=b; v.size=n; v.count=1; v.kind=OPENCE_DIST_PREDICTION; v.tick=100;
    CHECK(opence_player_state_take(&s,REV,&v,resolve,&objects)==OPENCE_PLAYER_INVALID);
    v.kind=OPENCE_DIST_UNITS;
    CHECK(opence_player_state_take(&s,REV+1,&v,resolve,&objects)==OPENCE_PLAYER_INVALID);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    CHECK(opence_player_state_take(&s,REV,&v,NULL,&objects)==OPENCE_PLAYER_OBJECT);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    for (size_t cut=0;cut<n;cut++) {
        CHECK(take(&s,&objects,100,b,cut,1)==OPENCE_PLAYER_INVALID);
        CHECK(memcmp(&s,&saved,sizeof(s))==0);
    }
    CHECK(take(&s,&objects,100,b,n,3)==OPENCE_PLAYER_INVALID);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    CHECK(take(&s,&objects,100,b,n,1)==1);
    opence_player_state_close(&s);
    CHECK(!s.active && !s.content_revision);
    CHECK(take(&s,&objects,101,b,n,1)==OPENCE_PLAYER_INVALID);
    CHECK(opence_player_state_forget(&s,REV,A_ID,1)==OPENCE_PLAYER_INVALID);
    roster[0]=99; roster[1]=17;
    CHECK(opence_player_state_init(&s,REV+1,roster,2,1)==0);
    CHECK(s.roster[0]==99 && s.local_slot==1 && s.player[0].valid==0);
    CHECK(take(&s,&objects,101,b,n,1)==OPENCE_PLAYER_INVALID);
}

/* Parity 2026-11-10 (8-player patch): the distinct-body rule holds against EVERY other bound slot, not only slot ^ 1. */
static void test_three_players_need_distinct_bodies(void)
{
    opence_player_state_t s;
    objects_t objects;
    uint8_t roster[3]={17,99,5},b[64]; size_t n;
    object_init(&objects); CHECK(opence_player_state_init(&s,REV,roster,3,0)==0 && s.count==3);
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED,1,16384,0);            /* slot 0: A, local unit 3 */
    CHECK(take(&s,&objects,100,b,n,1)==1);
    n=alive(b,99,R_ID,OPENCE_UNIT_PLACED,1,16384,0);            /* slot 1: R, local unit 4 */
    CHECK(take(&s,&objects,100,b,n,1)==1);
    n=alive(b,5,C_ID,OPENCE_UNIT_PLACED,1,16384,0);             /* slot 2: C, local unit 3 = slot 0's body (slot 2 ^ 1 is slot 3: not a player) */
    CHECK(take(&s,&objects,100,b,n,1)==OPENCE_PLAYER_OBJECT);
    CHECK(!(s.player[2].valid & OPENCE_PLAYER_BOUND));
}

static void test_pending_death_reordering(void)
{
    opence_player_state_t s,saved;
    objects_t objects;
    uint8_t roster[2]={17,99},b[64]; size_t n;
    object_init(&objects); CHECK(opence_player_state_init(&s,REV,roster,2,0)==0);
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED,1,16384,0);
    CHECK(take(&s,&objects,100,b,n,1)==1);
    n=dead(b,17,99);
    CHECK(take(&s,&objects,101,b,n,1)==1); saved=s;
    CHECK(take(&s,&objects,101,b,n,1)==0 && memcmp(&s,&saved,sizeof(s))==0);
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED,1,16384,0);
    CHECK(take(&s,&objects,101,b,n,1)==OPENCE_PLAYER_AMBIGUOUS);
    CHECK(memcmp(&s,&saved,sizeof(s))==0 && s.player[0].death_tick==101);
    CHECK(take(&s,&objects,100,b,n,1)==0 && memcmp(&s,&saved,sizeof(s))==0);
    /* Native accepts a strictly newer correction if the actual unit is still
     * alive. Without that resolver proof even the newer correction cannot win. */
    objects.present &= ~1u;
    CHECK(take(&s,&objects,102,b,n,1)==OPENCE_PLAYER_OBJECT);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    objects.present |= 1u;
    CHECK(take(&s,&objects,102,b,n,1)==1);
    CHECK(!(s.player[0].valid & OPENCE_PLAYER_DEATH) && s.player[0].native_id==A_ID);
    n=dead(b,17,99);
    CHECK(take(&s,&objects,103,b,n,1)==1 && s.player[0].death_tick==103);
    CHECK(take(&s,&objects,104,b,n,1)==1 && s.player[0].death_tick==103);
    saved=s; n=dead(b,17,17);
    CHECK(take(&s,&objects,104,b,n,1)==OPENCE_PLAYER_AMBIGUOUS);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
}

static void test_wrap_and_unbound_death(void)
{
    opence_player_state_t s,saved;
    objects_t objects;
    uint8_t roster[2]={17,99},b[64]; size_t n;
    object_init(&objects); objects.object[0].creation_tick=UINT32_C(0xfffffff0);
    CHECK(opence_player_state_init(&s,REV,roster,2,0)==0);
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED,1,16384,0);
    CHECK(take(&s,&objects,UINT32_C(0xfffffffe),b,n,1)==1);
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED,2,12000,0);
    CHECK(take(&s,&objects,2,b,n,1)==1 && s.player[0].pose_tick==2);
    saved=s;
    CHECK(take(&s,&objects,UINT32_C(0xfffffffd),b,n,1)==0);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    CHECK(take(&s,&objects,UINT32_C(0x80000002),b,n,1)==OPENCE_PLAYER_AMBIGUOUS);
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    n=dead(b,99,255);
    CHECK(take(&s,&objects,2,b,n,1)==1);
    CHECK(s.player[1].valid==(OPENCE_PLAYER_CLOCK|OPENCE_PLAYER_DEATH|OPENCE_PLAYER_WIRE));
    CHECK(s.player[1].native_id==-1 && s.player[1].unit.unit_id==-1 && s.player[1].unit.killer==255);
    CHECK(opence_player_state_forget(&s,REV,R_ID,4)==0);
}

static void test_native_kind_clock(void)
{
    opence_player_state_t s,saved;
    objects_t objects;
    uint8_t roster[2]={17,99},b[64]; size_t n;
    object_init(&objects); CHECK(opence_player_state_init(&s,REV,roster,2,0)==0);
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED,1,16384,0);
    CHECK(take(&s,&objects,100,b,n,1)==1);
    CHECK(s.unit_clock && s.unit_tick==100); saved=s;
    n=alive(b,99,R_ID,OPENCE_UNIT_PLACED,9,16000,0);
    CHECK(take(&s,&objects,99,b,n,1)==0); /* native kind2 rejects older chunk, even a new player */
    CHECK(memcmp(&s,&saved,sizeof(s))==0);
    CHECK(take(&s,&objects,100,b,n,1)==1); /* same host tick remains valid */
    CHECK(take(&s,&objects,101,b,n,1)==1); saved=s;
    n=alive(b,17,A_ID,OPENCE_UNIT_PLACED,2,15000,0);
    CHECK(take(&s,&objects,100,b,n,1)==0 && memcmp(&s,&saved,sizeof(s))==0);
    objects.present &= ~1u;
    CHECK(take(&s,&objects,500,b,n,1)==OPENCE_PLAYER_OBJECT);
    CHECK(memcmp(&s,&saved,sizeof(s))==0 && s.unit_tick==101); /* invalid cannot poison kind clock */
}

int main(void)
{
    test_init(); test_roster_sizes(); test_pose_vitality_and_atomicity(); test_object_binding();
    test_death_and_new_life(); test_wire_rejection_and_reset(); test_pending_death_reordering(); test_three_players_need_distinct_bodies();
    test_wrap_and_unbound_death(); test_native_kind_clock();
    printf("opence_player_state: %u failures, %u checks, state=%zu player=%zu object=%zu\n",
           failures,checks,sizeof(opence_player_state_t),sizeof(opence_player_inbox_t),sizeof(opence_player_object_t));
    return failures ? 1 : 0;
}
