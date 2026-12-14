/* Host platform/session boundary for extracted production level functions.
 * The input queue, motion model and collision mover below are real code. */
#include "mp_net.h"
#include "mp_level.h"
#include "mp_nav.h"
#include "mp_body.h"
#include "mp_motion.h"
#include "mp_weapon.h"
#include "mp_snapshot.h"
#include "mp_authority.h"
#include "mp_input.h"
#include "mp_prediction.h"
#include "mp_prediction_host.h"
#include "mp_damage.h"
#include "devices.h"
#include "elevator.h"
#include "grenade_throw.h"
/* ONLINE_TYPE */
_Static_assert(sizeof(mp_online_t) <= sizeof(mp_nav_work_t), "a network match costs less than the bots' A* work");
typedef struct { uint8_t held; } mp_bot_trigger_t;
typedef struct { mp_match_t match; mp_online_t online; float pitch[7], bot_camo[7]; uint16_t bot_camo_ticks[7]; gthrow_t gthrow[7]; mp_bot_trigger_t trig[7]; } mp_run_t;
static mp_run_t *mp_run;
static gthrow_t player_throw;
static int mp_mode, mp_leave, link_run, accepts, tags_available;
static char campaign_error[128];
static gameplay_t gameplay;
static const gameplay_world_t combat_world={0};
static int landing_hits, local_landing_hits, campaign_mode, firefight_mode, cinema_mode, cinematic_on;
static float air_time, landing_amount;
static int god_active(void) { return 0; }
static void skull_held_apply(void) {}   /* the campaign skull bundle: no campaign skull in a match (tests/test_skull_bundle.py pins the level.c one) */
void gameplay_damage_actor(gameplay_t *g,int slot,float damage,const gameplay_world_t *world) {
    CHECK(g==&gameplay && slot==4 && world==&combat_world && damage>0);
    landing_hits++;landing_amount=damage;
    g->actors[slot].health-=damage;
    if(g->actors[slot].health<=0) g->actors[slot].state=GP_DEAD;
}
void gameplay_damage_player(gameplay_t *g,float damage,const gameplay_world_t *world) {
    CHECK(g==&gameplay && world==&combat_world && damage>0);local_landing_hits++;
}
static weapon_t weapon;
static int player_vehicle = -1;
static float yaw, pitch;
static bipmove_player_info_t motion_tags;
static devices_t devices;
static uint8_t lift_dev[DEVICE_NAMES];
static uint8_t incoming[MP_INPUT_BYTES];
static unsigned incoming_len;
static int incoming_kind;
int mp_net_match_state(const mp_net_ticket_t *t) { return t && t->nonce[1] == 7 ? link_run : -1; }
int mp_net_playing(const mp_net_ticket_t *t, unsigned slot) { CHECK(slot == 1 && mp_net_match_state(t) == 1); accepts++; return 1; }
int mp_net_from(const mp_net_ticket_t *t) { (void)t; return 1; }
int mp_net_poll(mp_net_data_fn fn, void *user) {
    if (fn && incoming_len) { fn(user, incoming_kind, incoming, incoming_len); incoming_len = 0; }
    return 0;
}
static int mp_level_bot_slot(int p) { return p == 1 && gameplay.actors[4].occupied && gameplay.actors[4].state!=GP_DEAD ? 4 : -1; }
static float player_clip(void *user, const float a[3], const float b[3], float height, float normal[3]) {
    (void)user; (void)a; (void)b; (void)height; (void)normal; return 1.0f;
}
static int test_player_tags(bipmove_player_info_t *pi, bipmove_kind_t *kind) {
    *pi = motion_tags; *kind = M.player; return tags_available;
}
/* The fixture BSP has no matg tag payload. Only that data-read boundary is
 * substituted; the exported production motion, capsule and collision run. */
#define amove_player_tags test_player_tags
/* No sword lunge in this fixture: the host never carries a guest. */
static int mp_level_guest_carry(const mp_run_t *r, mp_remote_t *o, const float pos[3],
                                float carry[2]) {
    (void)r; (void)o; (void)pos; (void)carry;
    return 0;
}
/* LEVEL_FUNCTIONS */
#undef amove_player_tags

static void move_remote(mp_run_t *r) {
    net_action_t action;
    net_input_host_action(&r->online.remote[0].input, r->match.game.tick, &action);
    mp_level_remote_move(r, &r->online.remote[0], 1, &action);
}

static void remote_level_checks(void) {
    amove_reset_all();
    mp_run_t run;
    memset(&run, 0, sizeof run); memset(&gameplay, 0, sizeof gameplay);
    mp_run = &run; mp_mode = 2; mp_leave = 0; link_run = 1; accepts = 0; tags_available = 1;
    run.online.ticket.role = NET_ROLE_HOST; run.online.ticket.nonce[1] = 7; run.online.ticket.proto = NET_PROTO;
    run.online.ticket.humans = 2; run.online.authority.player[1].life = 1;
    run.match.game.count = 2; run.match.game.p[0].in_game = run.match.game.p[1].in_game = 1; run.match.game.p[1].alive = 1; run.match.game.p[1].speed = 1.0f;
    net_input_host_reset(&run.online.remote[0].input); mp_motion_reset(&run.online.remote[0].motion);
    gameplay_actor_t *actor = &gameplay.actors[4];
    actor->occupied = 1; actor->id = 0; actor->pos[2] = 1.3f;actor->health=100;
    motion_tags = (bipmove_player_info_t){.run_forward_speed=2.25f, .run_backward_speed=2,
        .run_sideways_speed=2, .sneak_forward_speed=1, .sneak_backward_speed=1,
        .sneak_sideways_speed=1, .run_acceleration=0.32f, .sneak_acceleration=0.32f,
        .airborne_acceleration=0.035f};
    M.player.jump_velocity = 0.07f; M.player.crouch_transition_time = 0.2f;
    /* Before the first valid packet, neutral gravity retains spawn facing. */
    actor->yaw = 1.25f; run.pitch[0] = 0.2f;
    move_remote(&run);
    CHECK(actor->yaw == 1.25f && run.pitch[0] == 0.2f && !run.online.remote[0].input.valid);
    CHECK(actor->pos[2] < 1.3f && !mp_leave);
    net_input_guest_t guest = {0}; net_input_t packet;
    net_action_t action = {.weapon=-1, .grenade=-1, .zoom=-1};
    /* A foreign player and malformed/short payload never become an action. */
    net_input_guest_tick(&guest, 0, 0, 0, &action, &packet);
    incoming_len = mp_input_put(incoming, run.online.ticket.proto, &packet, 7, run.online.ticket.match.seed, run.online.authority.player[1].life, NULL); incoming_kind = NET_K_INPUT;
    mp_level_poll(); CHECK(!accepts && !run.online.remote[0].input.valid);
    packet.player = 1; packet.weapon = 7;
    incoming_len = mp_input_put(incoming, run.online.ticket.proto, &packet, 7, run.online.ticket.match.seed, run.online.authority.player[1].life, NULL); mp_level_poll(); CHECK(!accepts);
    incoming_len = 3; mp_level_poll(); CHECK(!accepts);
    /* Settle, then strafe left: positive wire j increases world y at yaw 0. */
    for (int tick = 0; tick < 70; tick++) {
        run.match.game.tick = tick;
        action.throttle_j = tick >= 40 ? 1.0f : 0.0f;
        net_input_guest_tick(&guest, 1, (uint32_t)tick, (uint32_t)tick, &action, &packet);
        incoming_len = mp_input_put(incoming, run.online.ticket.proto, &packet, 7, run.online.ticket.match.seed, run.online.authority.player[1].life, NULL); mp_level_poll();
        move_remote(&run);
        CHECK(!mp_leave && accepts == tick + 1);
    }
    CHECK(actor->pos[1] > 0.5f && actor->moving && actor->move_dir == GP_MOVE_FACE_RIGHT);
    int accepted = accepts;
    incoming_len = mp_input_put(incoming, run.online.ticket.proto, &packet, 7, run.online.ticket.match.seed, run.online.authority.player[1].life, NULL); mp_level_poll(); CHECK(accepts == accepted);
    /* Silence releases controls; the normal acceleration model brakes. */
    for (int tick = 70; tick < 120; tick++) { run.match.game.tick = tick; move_remote(&run); }
    CHECK(shz_vec2_magnitude_sqr(shz_vec2_init(run.online.remote[0].motion.velocity[0], run.online.remote[0].motion.velocity[1])) < 1.0e-6f);
    /* Validated v3 datagram -> real host mover -> actual snapshot producer ->
     * guest history correction. No model stands in for the host's physics. */
    run.match.game.tick=120;action.flags=0;action.throttle_j=0;
    net_input_guest_tick(&guest,1,120,120,&action,&packet);
    mp_input_prediction_t predicted={.tick=120,.life=1,.valid=1};
    memcpy(predicted.pos,actor->pos,sizeof predicted.pos);predicted.pos[0]+=.5f;
    incoming_len=mp_input_put(incoming,NET_PROTO,&packet,7,run.online.ticket.match.seed,1,&predicted);
    mp_level_poll();CHECK(run.online.remote[0].prediction.pending.valid && !run.online.remote[0].prediction.echo_valid);
    move_remote(&run);CHECK(run.online.remote[0].prediction.echo_valid && !run.online.remote[0].prediction.pending.valid);
    CHECK(shz_fabsf(actor->pos[0]-predicted.pos[0])<.0001f);
    CHECK(run.online.remote[0].motion.velocity[0]==actor->vel[0]*30 && run.online.remote[0].motion.fall==-actor->vel[2]*30);
    run.match.game.tick++; /* the production mp_tick follows the physical step */
    controls_out_t co={0};net_snap_player_t poses[NET_MAX_PLAYERS];
    mp_level_snapshot_players(&run,&co,poses);
    CHECK((poses[1].flags&NET_SNAP_PREDICTED) && poses[1].predicted_time==120);
    /* Snapshot production reads the real local/remote throw state. */
    CHECK(!(poses[1].unit_flags&MP_AUTH_THROWING));
    run.match.game.p[0].alive=1;
    CHECK(gthrow_begin(&player_throw,121) && gthrow_begin(&run.gthrow[0],121));
    mp_level_snapshot_players(&run,&co,poses);
    CHECK((poses[0].unit_flags&MP_AUTH_THROWING) && (poses[1].unit_flags&MP_AUTH_THROWING));
    player_throw.state=run.gthrow[0].state=GTHROW_IDLE;run.match.game.p[0].alive=0;
    mp_level_snapshot_players(&run,&co,poses);
    CHECK(!(poses[1].unit_flags&MP_AUTH_THROWING));
    uint8_t snapshot[NET_MAX_PAYLOAD];CHECK(net_snap_put(snapshot,121,poses,2)==78);
    net_snap_player_t local;CHECK(net_snap_get_player(&local,snapshot,1));
    mp_prediction_t history={0};float historical[3]={local.pos[0]-4,local.pos[1],local.pos[2]};
    CHECK(mp_prediction_note(&history,120,1,historical,-1));
    float current[3]={historical[0]+.5f,historical[1],historical[2]};
    CHECK(mp_prediction_correct(&history,121,1,&local,-1,current)==1);
    CHECK(shz_fabsf(current[0]-(local.pos[0]+.5f))<.0001f); /* retains movement since echoed endpoint */
    /* A new but impossible claim gets no acknowledgement. Duplicate valid
     * input never re-enters pending; no post-rejection stale echo on the wire. */
    packet.tick=122;predicted.tick=122;predicted.pos[0]+=100;
    incoming_len=mp_input_put(incoming,NET_PROTO,&packet,7,run.online.ticket.match.seed,1,&predicted);
    mp_level_poll();move_remote(&run);run.match.game.tick++;
    mp_level_snapshot_players(&run,&co,poses);CHECK(!(poses[1].flags&NET_SNAP_PREDICTED));
    incoming_len=mp_input_put(incoming,NET_PROTO,&packet,7,run.online.ticket.match.seed,1,&predicted);
    mp_level_poll();CHECK(!run.online.remote[0].prediction.pending.valid);
    /* Forecast one actual host step, then replay it from the identical mover
     * state with a matching position but a forged velocity. The acknowledgement
     * must preserve every mover field, including acceleration at contacts. */
    run.online.remote[0].motion.velocity[0]=1.1f;
    const gameplay_actor_t before_actor=*actor;
    const mp_motion_t before_motion=run.online.remote[0].motion;
    const mp_prediction_host_t before_prediction=run.online.remote[0].prediction;
    const body_t before_body=bodies[4];
    move_remote(&run);
    const mp_motion_t expected_motion=run.online.remote[0].motion;
    memcpy(predicted.pos,actor->pos,sizeof predicted.pos);predicted.vel[0]=30;
    *actor=before_actor;run.online.remote[0].motion=before_motion;
    run.online.remote[0].prediction=before_prediction;bodies[4]=before_body;
    packet.tick++;predicted.tick=packet.tick;
    incoming_len=mp_input_put(incoming,NET_PROTO,&packet,7,run.online.ticket.match.seed,1,&predicted);
    mp_level_poll();move_remote(&run);
    CHECK(run.online.remote[0].prediction.echo_valid && !memcmp(&expected_motion,&run.online.remote[0].motion,sizeof expected_motion));
    accepted=accepts;
    /* Current host floor contact selects the lift policy; airborne, absent,
     * out-of-bounds and ordinary door contacts cannot select it. */
    devices.count=1;devices.boxes[0].id=2;devices.dev[2].valid=1;lift_dev[2]=1;
    memcpy(devices.boxes[0].world_lo,actor->pos,sizeof actor->pos);
    memcpy(devices.boxes[0].world_hi,actor->pos,sizeof actor->pos);
    CHECK(mp_level_prediction_riding(actor->pos,.2f,1));
    CHECK(!mp_level_prediction_riding(actor->pos,.2f,0));
    devices.dev[2].absent=1;CHECK(!mp_level_prediction_riding(actor->pos,.2f,1));
    devices.dev[2].absent=0;lift_dev[2]=0;CHECK(!mp_level_prediction_riding(actor->pos,.2f,1));
    lift_dev[2]=1;devices.boxes[0].world_lo[0]+=10;CHECK(!mp_level_prediction_riding(actor->pos,.2f,1));
    memset(&devices,0,sizeof devices);memset(lift_dev,0,sizeof lift_dev);
    /* Held jump has the OpenCE recovery gate. Held crouch blends at tag time. */
    float impact, pos[3] = {0, 0, 0.01f};
    amove_reset(4); mp_motion_reset(&run.online.remote[0].motion);
    run.online.remote[0].motion.grounded = 1; run.online.remote[0].motion.grounded_ticks = 6;
    action.throttle_j = 0; action.flags = NET_INPUT_JUMP;
    CHECK(mp_motion_step(&run.online.remote[0].motion,4,42,&action,&motion_tags,&M.player,1,0,pos,NULL,NULL,&impact) & MP_MOTION_JUMP);
    CHECK(run.online.remote[0].motion.fall < 0 && !run.online.remote[0].motion.grounded && pos[2] > 0.01f);
    action.flags = NET_INPUT_CROUCH;
    for (int k=0;k<7;k++) CHECK(mp_motion_step(&run.online.remote[0].motion,4,42,&action,&motion_tags,&M.player,1,0,pos,NULL,NULL,&impact) >= 0);
    CHECK(run.online.remote[0].motion.crouch == 1.0f);
    /* A standing capsule taller than this room cannot stand or jump. */
    const float standing = M.player.height_standing;
    M.player.height_standing = 40;
    run.online.remote[0].motion.grounded = 1; run.online.remote[0].motion.grounded_ticks = 20;
    action.flags = NET_INPUT_JUMP;
    CHECK(!(mp_motion_step(&run.online.remote[0].motion,4,42,&action,&motion_tags,&M.player,1,0,pos,NULL,NULL,&impact) & MP_MOTION_JUMP));
    CHECK(run.online.remote[0].motion.crouch == 1.0f);
    M.player.height_standing = standing;
    /* Only the current host-owned remote human can receive internal stun. */
    amove_reset(4);mp_motion_reset(&run.online.remote[0].motion);
    actor->pos[0]=actor->pos[1]=0;actor->pos[2]=1.5f;
    run.online.remote[0].motion.grounded=1;run.online.remote[0].motion.velocity[0]=motion_tags.run_forward_speed;
    action.flags=0;action.throttle_i=1;action.throttle_j=0;action.yaw=0;
    motion_tags.minimum_stun_time=.1f;motion_tags.maximum_stun_time=1;
    motion_tags.stun_movement_penalty=.5f;motion_tags.stun_turning_penalty=.5f;
    const float stun_hit[3]={.8f,.8f,.5f};
    mp_level_remote_stun(actor->id,stun_hit);CHECK(run.online.remote[0].motion.stun==0);
    actor->ai_flags|=GP_AI_REMOTE_HUMAN;
    mp_level_remote_stun(actor->id+1,stun_hit);CHECK(run.online.remote[0].motion.stun==0);
    run.online.ticket.role=NET_ROLE_GUEST;
    mp_level_remote_stun(actor->id,stun_hit);CHECK(run.online.remote[0].motion.stun==0);
    run.online.ticket.role=NET_ROLE_HOST;
    mp_level_remote_stun(actor->id,stun_hit);CHECK(run.online.remote[0].motion.stun==.8f && run.online.remote[0].motion.stun_ticks==18);
    run.online.remote[0].prediction.pending=predicted;run.online.remote[0].prediction.pending.valid=1;
    mp_level_remote_move(&run,&run.online.remote[0],1,&action);
    CHECK(run.online.remote[0].motion.stun_ticks==18 && !run.online.remote[0].prediction.pending.valid);
    CHECK(run.online.remote[0].motion.velocity[0]<motion_tags.run_forward_speed);
    for(int k=0;k<18;k++) { gameplay.tick++;mp_level_remote_move(&run,&run.online.remote[0],1,&action); }
    CHECK(run.online.remote[0].motion.stun==0 && run.online.remote[0].motion.stun_ticks==0);
    /* Actual host impulse enters the capsule once, before prediction. A queued
     * pre-hit pose must not erase the lift; next step must not apply it again. */
    amove_reset(4);mp_motion_reset(&run.online.remote[0].motion);
    actor->pos[0]=actor->pos[1]=0;actor->pos[2]=1.5f;
    action.flags=0;action.throttle_i=action.throttle_j=0;
    for(int k=0;k<90;k++) { mp_level_remote_move(&run,&run.online.remote[0],1,&action);run.match.game.tick++; }
    CHECK(run.online.remote[0].motion.grounded);
    const float floor_height=actor->pos[2];
    run.online.remote[0].prediction.pending=predicted;
    run.online.remote[0].prediction.pending.valid=1;run.online.remote[0].prediction.echo_valid=1;
    gameplay.knock_actor[4][0]=.02f;gameplay.knock_actor[4][2]=.08f;
    mp_level_remote_move(&run,&run.online.remote[0],1,&action);
    CHECK(!mp_leave && actor->pos[0]>0 && actor->pos[2]>floor_height && !run.online.remote[0].motion.grounded);
    CHECK(run.online.remote[0].motion.fall<0 && run.online.remote[0].motion.grounded_ticks==0);
    CHECK(!run.online.remote[0].prediction.pending.valid && !run.online.remote[0].prediction.echo_valid);
    CHECK(gameplay.knock_actor[4][0]==0 && gameplay.knock_actor[4][2]==0);
    const float fall_after=run.online.remote[0].motion.fall;
    mp_level_remote_move(&run,&run.online.remote[0],1,&action);CHECK(run.online.remote[0].motion.fall>fall_after);
    /* Downward impacts preserve sign; upward-only handling would lose these. */
    gameplay.knock_actor[4][2]=-.1f;
    mp_level_remote_move(&run,&run.online.remote[0],1,&action);CHECK(run.online.remote[0].motion.fall>0);
    /* A harmful real collision applies host damage once and keeps death state. */
    amove_reset(4);mp_motion_reset(&run.online.remote[0].motion);
    actor->pos[0]=actor->pos[1]=0;actor->pos[2]=1.5f;actor->health=1;
    run.online.remote[0].motion.fall=FALL_MAX_SPEED;run.online.remote[0].motion.air_ticks=8;
    landing_hits=0;
    for(int k=0;k<20 && !landing_hits;k++) mp_level_remote_move(&run,&run.online.remote[0],1,&action);
    CHECK(landing_hits==1 && landing_amount>=FALL_DAMAGE_MINIMUM && actor->state==GP_DEAD);
    mp_level_remote_move(&run,&run.online.remote[0],1,&action);CHECK(landing_hits==1);
    actor->state=GP_IDLE;actor->health=100;
    /* Host local fall uses the same curve; guest/campaign-off calls do not. */
    air_time=1;local_landing_hits=0;campaign_mode=0;
    player_fall_damage(FALL_MAX_SPEED);CHECK(local_landing_hits==1);
    run.online.ticket.role=NET_ROLE_GUEST;player_fall_damage(FALL_MAX_SPEED);CHECK(local_landing_hits==1);
    run.online.ticket.role=NET_ROLE_HOST;mp_mode=0;player_fall_damage(FALL_MAX_SPEED);CHECK(local_landing_hits==1);
    mp_mode=2;air_time=.1f;player_fall_damage(FALL_MAX_SPEED);CHECK(local_landing_hits==1);
    /* No guest authority, stale ticket, dead body, bad physics or failed link. */
    run.online.ticket.role = NET_ROLE_GUEST;
    CHECK(!mp_level_remote(&run,1)); /* a guest console owns no remote body: mp_level_remote_tick never moves one */
    packet.tick++; incoming_len=mp_input_put(incoming, run.online.ticket.proto, &packet, 7, run.online.ticket.match.seed, run.online.authority.player[1].life, NULL); mp_level_poll(); CHECK(accepts==accepted);
    run.online.ticket.role=NET_ROLE_HOST; run.online.ticket.nonce[1]=8;
    incoming_len=mp_input_put(incoming, run.online.ticket.proto, &packet, 7, run.online.ticket.match.seed, run.online.authority.player[1].life, NULL); mp_level_poll(); CHECK(accepts==accepted && mp_leave);
    run.online.ticket.nonce[1]=7; mp_leave=0;
    run.match.game.p[1].alive=0; float saved[3]; memcpy(saved,actor->pos,sizeof saved);
    move_remote(&run); CHECK(!memcmp(saved,actor->pos,sizeof saved));
    run.match.game.p[1].alive=1; tags_available=0;
    move_remote(&run); CHECK(mp_leave && strstr(campaign_error,"physics unavailable"));
    mp_leave=0; link_run=-1; mp_level_poll(); CHECK(mp_leave && strstr(campaign_error,"connection lost"));
    mp_run=NULL;
}
