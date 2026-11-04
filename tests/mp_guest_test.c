/* Real gameplay clock, weapon structures and extracted guest consumer. Model,
 * camera/corpse and actor-pool allocation are counted platform boundaries. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/weapon.c"
#include "mp_guest.h"
#include "mp_input.h"
#include "mp_prediction.h"
#include "mp_prediction_host.h"
#include "elevator.h"
#include "mp_motion.h"
#include "mp_net.h"
#include "mp_nav.h"
#include "grenade_throw.h"
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#c); exit(1); } } while (0)
#define NEAR(a,b) (shz_fabsf((a)-(b)) < .000001f)
#define MP_LEVEL_END_TICKS 600
static gameplay_t gameplay, expected;
static weapon_t weapon;
static gthrow_t player_throw;
static float cam[3], yaw, pitch, player_head, player_fall, land_freeze, grounded_ticks, walk_speed_ticks;
static int mp_mode, mp_leave, campaign_armed, zoom_level, player_grounded;
static uint8_t crouch_latched;
static float walk_vel[2];
static elevator_rider_t player_lift={-1,0};
static int campaign, born_local, born_remote, died_local, died_remote, views, audio_stops, resets, fail_spawn;
static int run_state=1;
int mp_net_match_state(const mp_net_ticket_t *ticket) { return ticket->nonce==7 ? run_state : -1; }
void amove_reset(unsigned slot) { CHECK(slot==AMOVE_PLAYER_BODY); resets++; }
static void viewmodel_init(void) { views++; }
static void weapon_audio_silence(void) { audio_stops++; }
static void player_died(const float *pos) { CHECK(pos==gameplay.player_pos); died_local++; }
static void campaign_set_dead(int *c, uint32_t row) { CHECK(c==&campaign && row==0); }
static int actor_death_start(int slot, gameplay_actor_t *a, unsigned *delay) {
    CHECK(slot==5 && a==&gameplay.actors[5] && a->state==GP_DEAD);
    *delay=0; died_remote++; return 1;
}
#include "mp_guest_generated.h"

static void setup(mp_run_t *r) {
    memset(r,0,sizeof *r); memset(&gameplay,0,sizeof gameplay); memset(&weapon,0,sizeof weapon);
    mp_run=r; mp_mode=2; mp_leave=0; run_state=1; fail_spawn=0;
    born_local=born_remote=died_local=died_remote=views=audio_stops=resets=0;
    r->online.ticket=(mp_net_ticket_t){.nonce=7,.role=NET_ROLE_GUEST,.proto=NET_PROTO};
    mp_match_begin(&r->match,0,1,0,15);
    player_head=COLL_HEAD; player_fall=9; player_grounded=1;
    r->online.snapshot.clock.valid=1; r->online.snapshot.clock.tick=10;
    for (unsigned wire=0;wire<2;wire++) {
        r->online.snapshot.wire[wire]=(net_snap_player_t){.player=(uint8_t)wire,.flags=NET_SNAP_ALIVE|NET_SNAP_PLACED,
            .killer=NET_SNAP_NO_PLAYER,.weapon=0,.body=.5f,.shield=.25f,.pos={10.0f+wire,3,2},.vel={.1f,0,0},.yaw=.7f,.pitch=.2f};
        mp_authority_player_t *a=&r->online.authority.player[wire];
        a->life=1; a->speed=1; a->team=(uint8_t)wire; a->score=3+(int)wire;
        a->kills=4+(uint16_t)wire; a->deaths=1; a->grenades=2;
        a->weapon[0]=(mp_authority_weapon_t){.kind=wire ? WPN_RIFLE : WPN_PISTOL,.mag=7,.reserve=42};
        a->weapon[1]=(mp_authority_weapon_t){.kind=WPN_TYPES};
        a->zoom=-1;
    }
    r->online.authority.rules_tick=10;
    r->online.authority.team_score[0]=3; r->online.authority.team_score[1]=4;
}

static void guest_lifecycle(void) {
    mp_run_t r; setup(&r); float fall=123; int ground=1;
    mp_level_guest_apply(&fall,&ground);
    CHECK(born_local==1 && born_remote==1 && resets==1 && r.online.guest_valid);
    CHECK(gameplay.player.health==50 && gameplay.player.shield==25 && !gameplay.player.dead);
    CHECK(gameplay.actors[5].health==37.5f && gameplay.actors[5].shield==22.5f);
    CHECK(gameplay.player_pos[0]==11 && gameplay.actors[5].pos[0]==10 && cam[0]==11);
    CHECK(fall==0 && ground==0 && yaw==.7f && pitch==.2f);
    CHECK(r.match.game.p[0].score==4 && r.match.game.p[1].score==3 && r.match.game.p[0].kills==5);
    CHECK(r.match.game.team_score[0]==4 && r.match.game.team_score[1]==3);
    CHECK(r.match.game.p[0].team==0 && r.match.game.p[1].team==1);
    CHECK(weapon.kind==WPN_RIFLE && weapon.mag==7 && weapon.reserve==42 && !weapon.slots[WPN_PISTOL].owned);
    CHECK(gameplay.actors[5].weapon==WPN_PISTOL && r.match.actor_of[1]==5 && r.match.player_of_actor[5]==1);
    mp_level_guest_apply(&fall,&ground); CHECK(born_local==1 && born_remote==1 && !died_local && !died_remote);
    /* Entire dead interval lost: both new lives reset exactly once. */
    r.online.snapshot.clock.tick=20; r.online.authority.rules_tick=20;
    r.online.authority.player[0].life=2; r.online.authority.player[1].life=2;
    r.online.authority.player[1].deaths=2; r.online.authority.player[1].score=-1;
    r.online.snapshot.wire[1].pos[0]=30; r.online.snapshot.wire[1].yaw=1.2f;
    fall=9;ground=1; mp_level_guest_apply(&fall,&ground);
    CHECK(born_local==2 && born_remote==2 && resets==2 && cam[0]==30 && yaw==1.2f && fall==0 && !ground);
    CHECK(r.match.game.p[0].deaths==2 && r.match.game.p[0].score==-1);
    /* Ordinary corrections keep the player's view and spawn counters. */
    yaw=2.0f; pitch=.5f; r.online.snapshot.clock.tick++;
    mp_level_guest_apply(&fall,&ground); CHECK(yaw==2.0f && pitch==.5f && born_local==2 && born_remote==2);
    /* Host death applies without local kill credit or an inventory action. */
    for (unsigned i=0;i<2;i++) r.online.snapshot.wire[i].flags=0;
    r.online.snapshot.wire[1].killer=0; r.online.snapshot.clock.tick++;
    r.online.authority.player[1].respawn=90;
    mp_level_guest_apply(&fall,&ground);
    CHECK(died_local==1 && died_remote==1 && audio_stops==1 && gameplay.player.dead);
    CHECK(r.match.actor_of[1]==-1 && r.match.player_of_actor[5]==-1 && r.match.game.p[0].score==-1);
    CHECK(r.match.game.p[0].respawn_timer==90 && r.online.dead_killer[0]==1);
    r.online.snapshot.clock.tick++; mp_level_guest_apply(&fall,&ground);
    CHECK(died_local==1 && died_remote==1);
    /* FFA slot mapping must not invert red/blue team identities. */
    r.match.game.v.teams=1; r.online.snapshot.clock.tick++;
    mp_level_guest_apply(&fall,&ground);
    CHECK(r.match.game.p[0].team==1 && r.match.game.p[1].team==0 && r.match.game.team_score[0]==3);
    CHECK(r.match.hook.team[GP_PLAYER]==1 && r.match.hook.team[GP_MP_FACTION0]==0);
    /* Terminal postgame state is applied without advancing rules locally. */
    r.online.authority.over=1; r.online.authority.end_ticks=MP_LEVEL_END_TICKS;
    r.online.snapshot.clock.tick++; mp_level_guest_apply(&fall,&ground);
    CHECK(mp_leave && r.match.game.over && r.match.game.tick==20);
}

static void guards_and_retry(void) {
    mp_run_t r; setup(&r); float fall=3; int ground=1;
    r.online.ticket.role=NET_ROLE_HOST; mp_level_guest_apply(&fall,&ground); CHECK(!born_local && !born_remote);
    r.online.ticket.role=NET_ROLE_GUEST; r.online.ticket.proto=NET_PROTO_LEGACY;
    mp_level_guest_apply(&fall,&ground); CHECK(!born_remote);
    r.online.ticket.proto=NET_PROTO; r.online.snapshot.clock.valid=0;
    mp_level_guest_apply(&fall,&ground); CHECK(!born_remote);
    r.online.snapshot.clock.valid=1; run_state=0;
    mp_level_guest_apply(&fall,&ground); CHECK(!born_remote);
    run_state=1; fail_spawn=1; mp_level_guest_apply(&fall,&ground);
    CHECK(!r.online.guest_valid && !born_local && !born_remote);
    fail_spawn=0; mp_level_guest_apply(&fall,&ground); CHECK(born_local==1 && born_remote==1);
    CHECK(mp_authority_local(&r.online.authority,&r.online.snapshot,NET_ROLE_GUEST,2)==NULL);
    /* A removed/changed active weapon cannot credit the old unfinished reload. */
    weapon.reload_t=1; weapon.reload_total=10; weapon.mag=0; weapon.reserve=99;
    const mp_authority_player_t *a=&r.online.authority.player[0];
    CHECK(mp_guest_inventory(&weapon,r.online.local_slots,a,0));
    CHECK(weapon.kind==WPN_PISTOL && weapon.mag==7 && weapon.reserve==42 && !weapon.slots[WPN_RIFLE].owned);
    CHECK(mp_guest_inventory(&weapon,r.online.local_slots,a,NET_INPUT_NONE));
    CHECK(weapon.kind==WPN_TYPES && !weapon.mag && !weapon.reserve);
}

static void guest_position_correction(void) {
    mp_run_t r;setup(&r);float fall=0;int ground=0;
    mp_level_guest_apply(&fall,&ground);
    float noted[3]={10,3,2};CHECK(mp_prediction_note(&r.online.prediction,10,1,noted,-1));
    gameplay.tick=12;gameplay.player_pos[0]=12;
    net_snap_player_t *s=&r.online.snapshot.wire[1];
    s->flags|=NET_SNAP_PREDICTED;s->predicted_time=10;s->pos[0]=15;
    s->vel[0]=.2f;s->vel[2]=-.3f;r.online.snapshot.clock.tick++;
    mp_level_guest_apply(&fall,&ground);
    CHECK(gameplay.player_pos[0]==17 && cam[0]==17 && resets==2);
    CHECK(NEAR(walk_vel[0],6) && NEAR(player_fall,9) && NEAR(fall,9));
    CHECK(r.online.prediction.own[10].pos[0]==15 && r.online.prediction.round_trip==2);
    s->vel[0]=.4f;r.online.snapshot.clock.tick++;
    mp_level_guest_apply(&fall,&ground);
    CHECK(gameplay.player_pos[0]==17 && resets==2 && NEAR(walk_vel[0],6));
    /* Without a prediction echo, use the source's direct tolerance fallback. */
    s->flags&=(uint8_t)~NET_SNAP_PREDICTED;s->pos[0]=20;r.online.snapshot.clock.tick++;
    mp_level_guest_apply(&fall,&ground);CHECK(gameplay.player_pos[0]==17 && resets==2);
    s->pos[0]=21;r.online.snapshot.clock.tick++;mp_level_guest_apply(&fall,&ground);
    CHECK(gameplay.player_pos[0]==21 && cam[0]==21 && resets==3 && NEAR(walk_vel[0],12));
    s->flags=0;r.online.snapshot.clock.tick++;mp_level_guest_apply(&fall,&ground);
    CHECK(!r.online.prediction.life && !r.online.prediction.valid);
}

static void presentation_clock(void) {
    memset(&gameplay,0,sizeof gameplay);
    gameplay.player.health=40; gameplay.player.shield=20; gameplay.player.camo_ticks=80;
    gameplay.player.damage_flash=.5f; gameplay.player.camo=.7f; gameplay.tick=100;
    gameplay.actors[0]=(gameplay_actor_t){.occupied=1,.state=GP_DEAD,.death_age=.5f,.flash=.5f,.hurt=.5f};
    gameplay.actors[1]=(gameplay_actor_t){.occupied=1,.state=GP_IDLE,.health=30,.shield=20,.cooldown=5,.pos={1,2,3},.vel={.1f,.2f,0}};
    gameplay.projectiles[0].active=1; gameplay.projectiles[0].pos[0]=3;
    gameplay.pickups[0].occupied=1; gameplay.pickups[0].pos[0]=4;
    expected=gameplay;
    gameplay_update_guest(&gameplay,GP_STEP*2);
    expected.tick+=2; expected.accumulator=0;
    for(unsigned n=0;n<2;n++) {expected.player.damage_flash-=GP_STEP;expected.actors[0].death_age+=GP_STEP;expected.actors[0].flash-=GP_STEP;expected.actors[0].hurt-=GP_STEP;}
    /* Fast-math constant folding differs by one ULP from the runtime corpse
     * clock. Check the five permitted float changes numerically, then require
     * every other byte (including all combat/projectile/pickup state) exact. */
    CHECK(NEAR(gameplay.accumulator,expected.accumulator));
    CHECK(NEAR(gameplay.player.damage_flash,expected.player.damage_flash));
    CHECK(NEAR(gameplay.actors[0].death_age,expected.actors[0].death_age));
    CHECK(NEAR(gameplay.actors[0].flash,expected.actors[0].flash));
    CHECK(NEAR(gameplay.actors[0].hurt,expected.actors[0].hurt));
    expected.accumulator=gameplay.accumulator;
    expected.player.damage_flash=gameplay.player.damage_flash;
    expected.actors[0].death_age=gameplay.actors[0].death_age;
    expected.actors[0].flash=gameplay.actors[0].flash;
    expected.actors[0].hurt=gameplay.actors[0].hurt;
    CHECK(!memcmp(&gameplay,&expected,sizeof gameplay)); /* includes every combat/projectile/pickup byte */
    const float invalids[]={0,-1};
    for(unsigned i=0;i<2;i++) gameplay_update_guest(&gameplay,invalids[i]);
    uint32_t bits=0x7fc00000u; float bad; memcpy(&bad,&bits,4); gameplay_update_guest(&gameplay,bad);
    CHECK(!memcmp(&gameplay,&expected,sizeof gameplay));
    gameplay_update_guest(&gameplay,1.0f);
    CHECK(gameplay.tick==102+GP_MAX_STEPS && gameplay.dropped_ticks==1 && gameplay.player.shield==20 && gameplay.player.camo_ticks==80);
}

int main(void) {
    guest_lifecycle(); guards_and_retry(); guest_position_correction(); presentation_clock();
    puts("PASS guest state: life mapping, no-statistics death, direct inventory, rules and presentation-only clock");
    return 0;
}
