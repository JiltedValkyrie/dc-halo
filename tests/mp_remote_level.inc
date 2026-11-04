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
/* ONLINE_TYPE */
_Static_assert(sizeof(mp_online_t) == 2500, "current online state uses 2500 B of bot-nav storage");
_Static_assert(sizeof(mp_online_t) <= sizeof(mp_nav_work_t), "existing storage fits");
typedef struct { mp_match_t match; mp_online_t online; float pitch[7]; } mp_run_t;
static mp_run_t *mp_run;
static int mp_mode, mp_leave, link_run, accepts, tags_available;
static char campaign_error[128];
static struct { gameplay_actor_t actors[GP_MAX_ACTORS]; } gameplay;
static bipmove_player_info_t motion_tags;
static uint8_t incoming[MP_INPUT_BYTES];
static unsigned incoming_len;
static int incoming_kind;
int mp_net_match_state(const mp_net_ticket_t *t) { return t && t->nonce == 7 ? link_run : -1; }
int mp_net_playing(const mp_net_ticket_t *t) { CHECK(mp_net_match_state(t) == 1); accepts++; return 1; }
int mp_net_poll(mp_net_data_fn fn, void *user) {
    if (fn && incoming_len) { fn(user, incoming_kind, incoming, incoming_len); incoming_len = 0; }
    return 0;
}
static int mp_level_bot_slot(int p) { return p == 1 && gameplay.actors[4].occupied ? 4 : -1; }
static float player_clip(void *user, const float a[3], const float b[3], float height, float normal[3]) {
    (void)user; (void)a; (void)b; (void)height; (void)normal; return 1.0f;
}
static int test_player_tags(bipmove_player_info_t *pi, bipmove_kind_t *kind) {
    *pi = motion_tags; *kind = M.player; return tags_available;
}
/* The fixture BSP has no matg tag payload. Only that data-read boundary is
 * substituted; the exported production motion, capsule and collision run. */
#define amove_player_tags test_player_tags
/* LEVEL_FUNCTIONS */
#undef amove_player_tags

static void move_remote(mp_run_t *r) {
    net_action_t action;
    net_input_host_action(&r->online.input, r->match.game.tick, &action);
    mp_level_remote_move(r, &action);
}

static void remote_level_checks(void) {
    amove_reset_all();
    mp_run_t run;
    memset(&run, 0, sizeof run); memset(&gameplay, 0, sizeof gameplay);
    mp_run = &run; mp_mode = 2; mp_leave = 0; link_run = 1; accepts = 0; tags_available = 1;
    run.online.ticket.role = NET_ROLE_HOST; run.online.ticket.nonce = 7; run.online.ticket.proto = NET_PROTO_LEGACY;
    run.match.game.count = 2; run.match.game.p[1].alive = 1; run.match.game.p[1].speed = 1.0f;
    net_input_host_reset(&run.online.input); mp_motion_reset(&run.online.motion);
    gameplay_actor_t *actor = &gameplay.actors[4];
    actor->occupied = 1; actor->id = 42; actor->pos[2] = 1.3f;
    motion_tags = (bipmove_player_info_t){.run_forward_speed=2.25f, .run_backward_speed=2,
        .run_sideways_speed=2, .sneak_forward_speed=1, .sneak_backward_speed=1,
        .sneak_sideways_speed=1, .run_acceleration=0.32f, .sneak_acceleration=0.32f,
        .airborne_acceleration=0.035f};
    M.player.jump_velocity = 0.07f; M.player.crouch_transition_time = 0.2f;
    /* Before the first valid packet, neutral gravity retains spawn facing. */
    actor->yaw = 1.25f; run.pitch[0] = 0.2f;
    move_remote(&run);
    CHECK(actor->yaw == 1.25f && run.pitch[0] == 0.2f && !run.online.input.valid);
    CHECK(actor->pos[2] < 1.3f && !mp_leave);
    net_input_guest_t guest = {0}; net_input_t packet;
    net_action_t action = {.weapon=-1, .grenade=-1, .zoom=-1};
    /* A foreign player and malformed/short payload never become an action. */
    net_input_guest_tick(&guest, 0, 0, 0, &action, &packet);
    incoming_len = mp_input_put(incoming, run.online.ticket.proto, &packet, 7, run.online.ticket.match.seed, run.online.authority.player[1].life); incoming_kind = NET_K_INPUT;
    mp_level_poll(); CHECK(!accepts && !run.online.input.valid);
    packet.player = 1; packet.weapon = 7;
    incoming_len = mp_input_put(incoming, run.online.ticket.proto, &packet, 7, run.online.ticket.match.seed, run.online.authority.player[1].life); mp_level_poll(); CHECK(!accepts);
    incoming_len = 3; mp_level_poll(); CHECK(!accepts);
    /* Settle, then strafe left: positive wire j increases world y at yaw 0. */
    for (int tick = 0; tick < 70; tick++) {
        run.match.game.tick = tick;
        if (tick == 40) { run.online.ticket.proto = NET_PROTO; run.online.authority.player[1].life = 1; }
        action.throttle_j = tick >= 40 ? 1.0f : 0.0f;
        net_input_guest_tick(&guest, 1, (uint32_t)tick, (uint32_t)tick, &action, &packet);
        incoming_len = mp_input_put(incoming, run.online.ticket.proto, &packet, 7, run.online.ticket.match.seed, run.online.authority.player[1].life); mp_level_poll();
        move_remote(&run);
        CHECK(!mp_leave && accepts == tick + 1);
    }
    CHECK(actor->pos[1] > 0.5f && actor->moving && actor->move_dir == GP_MOVE_FACE_RIGHT);
    const int accepted = accepts;
    incoming_len = mp_input_put(incoming, run.online.ticket.proto, &packet, 7, run.online.ticket.match.seed, run.online.authority.player[1].life); mp_level_poll(); CHECK(accepts == accepted);
    /* Silence releases controls; the normal acceleration model brakes. */
    for (int tick = 70; tick < 120; tick++) { run.match.game.tick = tick; move_remote(&run); }
    CHECK(shz_vec2_magnitude_sqr(shz_vec2_init(run.online.motion.velocity[0], run.online.motion.velocity[1])) < 1.0e-6f);
    /* Held jump has the OpenCE recovery gate. Held crouch blends at tag time. */
    float impact, pos[3] = {0, 0, 0.01f};
    amove_reset(4); mp_motion_reset(&run.online.motion);
    run.online.motion.grounded = 1; run.online.motion.grounded_ticks = 6;
    action.throttle_j = 0; action.flags = NET_INPUT_JUMP;
    CHECK(mp_motion_step(&run.online.motion,4,42,&action,&motion_tags,&M.player,1,0,pos,NULL,NULL,&impact) & MP_MOTION_JUMP);
    CHECK(run.online.motion.fall < 0 && !run.online.motion.grounded && pos[2] > 0.01f);
    action.flags = NET_INPUT_CROUCH;
    for (int k=0;k<7;k++) CHECK(mp_motion_step(&run.online.motion,4,42,&action,&motion_tags,&M.player,1,0,pos,NULL,NULL,&impact) >= 0);
    CHECK(run.online.motion.crouch == 1.0f);
    /* A standing capsule taller than this room cannot stand or jump. */
    const float standing = M.player.height_standing;
    M.player.height_standing = 40;
    run.online.motion.grounded = 1; run.online.motion.grounded_ticks = 20;
    action.flags = NET_INPUT_JUMP;
    CHECK(!(mp_motion_step(&run.online.motion,4,42,&action,&motion_tags,&M.player,1,0,pos,NULL,NULL,&impact) & MP_MOTION_JUMP));
    CHECK(run.online.motion.crouch == 1.0f);
    M.player.height_standing = standing;
    /* No guest authority, stale ticket, dead body, bad physics or failed link. */
    run.online.ticket.role = NET_ROLE_GUEST;
    packet.tick++; incoming_len=mp_input_put(incoming, run.online.ticket.proto, &packet, 7, run.online.ticket.match.seed, run.online.authority.player[1].life); mp_level_poll(); CHECK(accepts==accepted);
    run.online.ticket.role=NET_ROLE_HOST; run.online.ticket.nonce=8;
    incoming_len=mp_input_put(incoming, run.online.ticket.proto, &packet, 7, run.online.ticket.match.seed, run.online.authority.player[1].life); mp_level_poll(); CHECK(accepts==accepted && mp_leave);
    run.online.ticket.nonce=7; mp_leave=0;
    run.match.game.p[1].alive=0; float saved[3]; memcpy(saved,actor->pos,sizeof saved);
    move_remote(&run); CHECK(!memcmp(saved,actor->pos,sizeof saved));
    run.match.game.p[1].alive=1; tags_available=0;
    move_remote(&run); CHECK(mp_leave && strstr(campaign_error,"physics unavailable"));
    mp_leave=0; link_run=-1; mp_level_poll(); CHECK(mp_leave && strstr(campaign_error,"connection lost"));
    mp_run=NULL;
}
