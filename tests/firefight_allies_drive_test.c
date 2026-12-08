/* Host: gcc -std=gnu17 -O2 -Wall -Wextra -Werror -ffast-math "-Dmemalign(a,n)=malloc(n)" -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/firefight_allies_drive_test.c src/gameplay.c src/weapon.c src/collision.c -lm
 * The bots over the real gameplay.c (src/firefight_allies_drive.h): they follow, stand and shoot, go to a downed player and revive it, go down themselves. An open flat world. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "firefight_allies_drive.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
static gameplay_t game;
static ffa_t allies;
static unsigned events[32], event_slot[32], event_count;

static float trace(void *u, const float a[3], const float b[3], float r) { (void)u; (void)a; (void)b; (void)r; return 1.0f; }
static float trace_n(void *u, const float a[3], const float b[3], float r, float n[3]) { (void)u; (void)a; (void)b; (void)r; n[0] = n[1] = 0; n[2] = 1; return 1.0f; }
static int move(void *u, float pos[3], const float d[3]) { (void)u; for (int k = 0; k < 3; k++) pos[k] += d[k]; return 0; }
static void world_event(void *u, unsigned k, uint32_t id, const float p[3], const float t[3]) { (void)u; (void)k; (void)id; (void)p; (void)t; }
static void ffa_on_event(void *user, unsigned kind, int slot, float arg) { (void)user; (void)arg; if (event_count < 32) { events[event_count] = kind; event_slot[event_count++] = (unsigned)slot; } }
static int saw(unsigned kind, unsigned slot) { for (unsigned i = 0; i < event_count; i++) if (events[i] == kind && event_slot[i] == slot) return 1; return 0; }

/* #256: a wall at x = 5 (a move that would end past it is refused) and a ledge at y > 3 (no floor there) */
static float wall_trace(void *u, const float a[3], const float b[3], float r) {
    (void)u; (void)r;
    if (a[0] == b[0] && a[1] == b[1]) return b[1] > 3.0f ? 1.0f : 0.5f;   /* the floor probe: a hit unless over the ledge */
    return (a[0] < 5.0f) != (b[0] < 5.0f) ? 0.5f : 1.0f;
}
static int wall_move(void *u, float pos[3], const float d[3]) { (void)u; if (pos[0] + d[0] >= 5.0f) { pos[1] += d[1]; return 1; } for (int k = 0; k < 3; k++) pos[k] += d[k]; return 0; }
typedef struct { int res[4]; float clock; } run_t;
static gameplay_world_t world(void) { gameplay_world_t w = { trace, move, world_event, NULL, trace_n, NULL, NULL, NULL }; return w; }

static void setup(unsigned players, const float player_at[3]) {
    gameplay_init(&game, 1, 33);
    game.player.invulnerable = 1;
    memset(&allies, 0, sizeof(allies));
    allies.event = ffa_on_event;
    ffa_init(&allies, players);
    event_count = 0;
    memcpy(game.player_pos, player_at, 12);
}
static int add_bot(unsigned slot, float x, float y) {
    const float at[3] = { x, y, 0 };
    const int s = gameplay_spawn(&game, 100 + slot, 1, 1, GP_MARINE, GP_HUMAN, at, 0.0f);
    game.actors[s].cooldown = 0.0f;
    gameplay_set_speed_scale(s, 1.0f / gameplay_walk_speed(GP_MARINE));   /* as level.c firefight_bot_apply_skill: a Chief bot keeps the 1.0 wu/s base (F-AI-SPEED) */
    allies.bot[slot - 1].actor = (int16_t)s;
    memcpy(allies.bot[slot - 1].pos, at, 12);
    return s;
}
/* n game ticks; stop when stop() says so */
static int ticks(unsigned n, run_t *r, int player_crouched, int (*stop)(void)) {
    const gameplay_world_t w = world();
    for (unsigned i = 0; i < n; i++) {
        gameplay_update(&game, GP_STEP, game.player_pos, &w);
        r->clock += GP_STEP;
        ffa_frame(&game, &allies, GP_STEP, r->clock, player_crouched, r->res);
        for (int k = 1; k <= 3; k++)   /* the level stands a revived bot up the frame ffa_frame says so (here: the same actor, full again) */
            if (r->res[k] == FFV_EV_REVIVED && allies.bot[k - 1].actor >= 0) {
                gameplay_actor_t *act = &game.actors[allies.bot[k - 1].actor];
                act->state = GP_IDLE; act->health = act->max_body * FFV_HEALTH; act->shield = act->max_shield * FFV_SHIELD;
            }
        if (stop && stop()) return (int)i + 1;
    }
    return (int)n;
}
static int player_up(void) { return allies.player_state == FFA_ALIVE; }


/* B3's fake world: a wall at x 17.5 .. 18.5, y -6 .. 6 that blocks the line of sight, and a route that sends anything starting beyond x 15 through (10, 8) */
static int test_los(void *u, const float a[3], const float b[3]) {
    (void)u;
    const float lo = a[0] < b[0] ? a[0] : b[0], hi = a[0] < b[0] ? b[0] : a[0];
    if (!(lo < 18.0f && hi > 18.0f)) return 1;
    const float t = (18.0f - a[0]) / (b[0] - a[0]);
    const float y = a[1] + t * (b[1] - a[1]);
    return !(y > -6.0f && y < 6.0f);
}
static int test_route(void *u, const float from[3], const float to[3], float out[][3], int max) {
    (void)to;
    if (u) (*(int *)u)++;
    if (from[0] > 10.5f && max >= 1) { out[0][0] = 10.0f; out[0][1] = 8.0f; out[0][2] = 0.0f; return 1; }
    return 0;
}
static int test_route_none(void *u, const float from[3], const float to[3], float out[][3], int max) { (void)u; (void)from; (void)to; (void)out; (void)max; return -1; }

int main(void) {
    const float origin[3] = { 0, 0, 0 };
    run_t r;
    /* a bot far away walks to the player and stops at his side (follow 6 wu) */
    memset(&r, 0, sizeof(r)); setup(2, origin);
    int b = add_bot(1, 20, 0);
    ticks(30 * 40, &r, 0, NULL);
    float d = ffa_dist2d(game.actors[b].pos, origin);
    CHECK(d < 7.5f, "it follows to within 6 wu + slack (%f)", d);
    CHECK(d > 0.5f, "and does not stand on top of him (%f)", d);
    float rested[3]; memcpy(rested, game.actors[b].pos, 12);
    ticks(30 * 5, &r, 0, NULL);
    CHECK(ffa_dist2d(game.actors[b].pos, rested) < 0.5f, "inside the distance it stays put (moved %f)", ffa_dist2d(game.actors[b].pos, rested));
    /* TIGHT keeps it close, FAR lets it stay out */
    memset(&r, 0, sizeof(r)); setup(2, origin);
    b = add_bot(1, 10, 0);
    allies.orders[0].follow = FFB_FOLLOW_TIGHT;
    ticks(30 * 30, &r, 0, NULL);
    CHECK(ffa_dist2d(game.actors[b].pos, origin) < 4.6f, "tight: about 3 wu (%f)", ffa_dist2d(game.actors[b].pos, origin));
    memset(&r, 0, sizeof(r)); setup(2, origin);
    b = add_bot(1, 10, 0);
    allies.orders[0].follow = FFB_FOLLOW_FAR;
    ticks(30 * 5, &r, 0, NULL);
    CHECK(ffa_dist2d(game.actors[b].pos, origin) > 9.0f, "far: it does not close in (%f)", ffa_dist2d(game.actors[b].pos, origin));
    /* it shoots an enemy it senses: a grunt 6 wu from the bot dies or is hurt */
    memset(&r, 0, sizeof(r)); setup(2, origin);
    b = add_bot(1, 3, 0);
    const float grunt_at[3] = { 9, 0, 0 };
    const int e = gameplay_spawn(&game, 7, 1, 1, GP_GRUNT, GP_COVENANT, grunt_at, 3.14159265f);
    game.actors[e].cooldown = 1.0e9f;
    ticks(30 * 20, &r, 0, NULL);
    CHECK(game.actors[e].state == GP_DEAD || game.actors[e].health < game.actors[e].max_body, "the bot shoots the grunt (health %f of %f)", game.actors[e].health, game.actors[e].max_body);
    /* the player goes down: REEF comes from 15 wu, crouches inside the circle, 5 s, and he is up again */
    memset(&r, 0, sizeof(r)); setup(2, origin);
    b = add_bot(1, 15, 0);
    game.player.dead = 1;
    const int n = ticks(30 * 60, &r, 0, player_up);
    CHECK(allies.player_state == FFA_ALIVE && saw(FFA_E_PLAYER_DOWN, 0) && saw(FFA_E_PLAYER_REVIVED, 0), "the bot revives the player (state %u after %.1f s)", allies.player_state, (double)n / 30.0);
    CHECK(n > 30 * 18 && n < 30 * 40, "15 wu of walking and 5 s of crouching take 20 .. 40 s (%.1f)", (double)n / 30.0);
    CHECK(saw(FFA_E_REVIVING, 0), "the revive began (the chat's REVIVING)");
    CHECK(game.actors[b].dcrouch & GP_DCROUCH_DOWN || allies.bot[0].crouched, "it crouched for it");
    /* an enemy at the body keeps the bot away unless revive-first is ordered */
    memset(&r, 0, sizeof(r)); setup(2, origin);
    b = add_bot(1, 15, 0);
    game.player.dead = 1;
    const float guard_at[3] = { 1, 1, 0 };
    const int g1 = gameplay_spawn(&game, 8, 1, 1, GP_GRUNT, GP_COVENANT, guard_at, 0.0f);
    game.actors[g1].cooldown = 1.0e9f;
    game.actors[g1].health = game.actors[g1].max_body = 1.0e6f;   /* it stays */
    ticks(30 * 8, &r, 0, NULL);
    CHECK(allies.player_state == FFA_DOWNED && allies.player_v.progress == 0.0f, "an enemy at the body: not revived in 8 s");
    allies.orders[0].revive_first_until = 1.0e6f;
    ticks(30 * 12, &r, 0, NULL);
    CHECK(ffa_dist2d(game.actors[b].pos, origin) < 3.0f || allies.player_state != FFA_DOWNED, "revive first: it goes in (distance %f)", ffa_dist2d(game.actors[b].pos, origin));
    /* a bot goes down: its record says so, the player (crouched in its circle) brings it back */
    memset(&r, 0, sizeof(r)); setup(2, origin);
    b = add_bot(1, 4, 0);
    game.actors[b].health = 1.0f;
    gameplay_damage_actor(&game, b, 10000.0f, NULL);
    ticks(2, &r, 0, NULL);
    CHECK(allies.bot[0].state == FFA_DOWNED && saw(FFA_E_BOT_DOWN, 1), "REEF went down (state %u)", allies.bot[0].state);
    memcpy(game.player_pos, game.actors[b].pos, 12); game.player_pos[0] += 0.5f;
    ticks(30 * 7, &r, 1, NULL);
    CHECK(allies.bot[0].state == FFA_ALIVE && saw(FFA_E_BOT_REVIVED, 1), "the player crouching in the circle revives REEF (state %u)", allies.bot[0].state);
    /* the last friend gone: the run is lost at once */
    memset(&r, 0, sizeof(r)); setup(2, origin);
    b = add_bot(1, 4, 0);
    game.player.dead = 1;
    ticks(3, &r, 0, NULL);
    CHECK(allies.player_state == FFA_DOWNED, "downed with REEF up");
    gameplay_damage_actor(&game, b, 10000.0f, NULL);
    ticks(3, &r, 0, NULL);
    CHECK(ffa_all_lost(&allies), "REEF falls too: lost");
    /* a ghost bot: no actor for it (the slots were full): asked for again every 0.5 s, downed after 2 s, then the player can revive it */
    {
        ffa_t ghost_a;
        ffa_ghost_t ghost;
        memset(&ghost, 0, sizeof(ghost));
        memset(&ghost_a, 0, sizeof(ghost_a));
        ghost_a.event = ffa_on_event;
        ffa_init(&ghost_a, 2);
        event_count = 0;
        int retries = 0, downs = 0;
        for (int t = 0; t < 40 && !downs; t++) {   /* 0.25 s steps: exact in a float */
            const int g = ffa_ghost_step(&ghost, &ghost_a, 0, 0.25f);
            retries += g == FFA_GHOST_RETRY;
            if (g == FFA_GHOST_DOWN) { downs++; CHECK(ffa_bot_died(&ghost_a, 1, origin) == 1, "the ghost is downed with the player up"); }
        }
        CHECK(retries == 3 && downs == 1, "a ghost: 3 retries (0.5 s each) then one down at 2 s (retries %d downs %d)", retries, downs);
        CHECK(ghost_a.bot[0].state == FFA_DOWNED && saw(FFA_E_BOT_DOWN, 1), "a normal down: the record and the event");
        ffa_init(&ghost_a, 2);
        memset(&ghost, 0, sizeof(ghost));
        for (int t = 0; t < 30; t++) ffa_ghost_step(&ghost, &ghost_a, 0, 1.0f / 30.0f);
        ghost_a.bot[0].actor = 5;   /* a slot came free */
        CHECK(ffa_ghost_step(&ghost, &ghost_a, 0, 1.0f / 30.0f) == FFA_GHOST_NONE && ghost.lost[0] == 0.0f, "an actor back: the clocks start again");
        CHECK(ffa_ghost_step(&ghost, &ghost_a, 7, 1.0f) == FFA_GHOST_NONE, "a bot index out of range is nothing");
    }
    /* the reviver and the seats (HOGDRV): a bot in a vehicle seat is passed over while another living bot is on foot and fit; the nearest seated one is picked when nobody else can */
    memset(&r, 0, sizeof(r)); setup(3, origin);
    const int s1 = add_bot(1, 3, 0);
    const int s2 = add_bot(2, 15, 0);
    game.player.dead = 1;
    ticks(3, &r, 0, NULL);
    CHECK(ffa_reviver(&game, &allies) == 0, "the nearer bot is the reviver on foot (%d)", ffa_reviver(&game, &allies));
    game.actors[s1].ai_flags |= GP_AI_SEATED;
    ticks(1, &r, 0, NULL);
    CHECK(ffa_reviver(&game, &allies) == 1, "REEF sits in the Warthog: KILN, on foot, goes (%d)", ffa_reviver(&game, &allies));
    game.actors[s2].ai_flags |= GP_AI_SEATED;
    ticks(1, &r, 0, NULL);
    CHECK(ffa_reviver(&game, &allies) == 0, "both seated: the nearest is asked to climb out (%d)", ffa_reviver(&game, &allies));
    game.actors[s1].ai_flags &= (uint16_t)~GP_AI_SEATED;
    game.actors[s1].health = 1.0f; game.actors[s1].shield = 0.0f;   /* REEF is on foot but nearly dead with an enemy on him, KILN is seated: the hurt one is still unsafe, so nobody is fit on foot and KILN is picked */
    const float foe_at[3] = { 4, 0, 0 };
    const int foe = gameplay_spawn(&game, 9, 1, 1, GP_GRUNT, GP_COVENANT, foe_at, 3.14159265f);
    game.actors[foe].cooldown = 1.0e9f; game.actors[foe].health = game.actors[foe].max_body = 1.0e6f;
    ticks(1, &r, 0, NULL);
    CHECK(ffa_reviver(&game, &allies) == 1, "a hurt bot on foot with an enemy on it does not count as fit (%d)", ffa_reviver(&game, &allies));
    memset(&r, 0, sizeof(r)); setup(2, origin);
    add_bot(1, 3, 0);
    CHECK(ffa_reviver(&game, &allies) == -1, "the player is not down: nobody is picked");
    /* FFVEH0 (d2): a bot that boarded while its crouch was held sits uncrouched: the vehicle stopped inside the downed player's circle revives nobody */
    memset(&r, 0, sizeof(r)); setup(2, origin);
    b = add_bot(1, 0.5f, 0);
    game.actors[b].dcrouch |= (uint8_t)(GP_DCROUCH_HELD | GP_DCROUCH_DOWN);
    allies.bot[0].crouched = 1;
    game.actors[b].ai_flags |= GP_AI_SEATED;   /* level.c vehicle_enter_actor's state: in a seat, held at the marker */
    game.player.dead = 1;
    ticks(30 * 3, &r, 0, NULL);
    CHECK(!allies.bot[0].crouched && !(game.actors[b].dcrouch & (GP_DCROUCH_HELD | GP_DCROUCH_DOWN)), "seated: the held crouch is dropped (crouched %u, dcrouch %u)",
          allies.bot[0].crouched, game.actors[b].dcrouch);
    CHECK(allies.player_state == FFA_DOWNED && allies.player_v.progress == 0.0f, "and the seated bot inside the circle does not revive (progress %f)", allies.player_v.progress);
    /* B1 tactics: an enemy 25 wu out, standing still and armoured. The bot (follow 6 wu, leash 18) walks to the fight, strafes and crouches while it shoots, and never leaves the leash */
    {
        float far_x = 0.0f, side_max = 0.0f, near_min = 1.0e9f, away_max = 0.0f;
        unsigned crouched_ticks = 0, moving_ticks = 0;
        memset(&r, 0, sizeof(r)); setup(2, origin);
        b = add_bot(1, 4, 0);
        const float dummy_at[3] = { 25, 0, 0 };
        const int dm = gameplay_spawn(&game, 20, 1, 1, GP_GRUNT, GP_COVENANT, dummy_at, 3.14159265f);
        game.actors[dm].cooldown = 1.0e9f; game.actors[dm].health = game.actors[dm].max_body = 1.0e6f; game.actors[dm].ai_flags |= GP_AI_BRAINDEAD;
        for (int i = 0; i < 30 * 30; i++) {
            float before[3]; memcpy(before, game.actors[b].pos, 12);
            ticks(1, &r, 0, NULL);
            const float *p2 = game.actors[b].pos;
            if (ffa_dist2d(before, p2) > 0.001f) moving_ticks++;
            if (p2[0] > far_x) far_x = p2[0];
            if (fabsf(p2[1]) > side_max) side_max = fabsf(p2[1]);
            if (i > 30 * 5) { const float de = ffa_dist2d(p2, dummy_at); if (de < near_min) near_min = de; }
            const float dp = ffa_dist2d(p2, origin); if (dp > away_max) away_max = dp;
            crouched_ticks += (game.actors[b].dcrouch & GP_DCROUCH_DOWN) != 0;
        }
        CHECK(far_x > 11.0f, "it advances toward the fight (reached x %f)", far_x);
        CHECK(away_max < 6.0f + FFA_LEASH_EXTRA_WU + 1.5f, "but not past the leash from the player (%f)", away_max);
        CHECK(near_min > FFA_TOO_CLOSE_WU, "and stays off the enemy (%f)", near_min);
        CHECK(side_max > 1.0f, "it strafes (sideways %f)", side_max);
        CHECK(crouched_ticks > 30 && crouched_ticks < 30 * 28, "it shoots crouched part of the time (%u ticks)", crouched_ticks);
        CHECK(moving_ticks > 60, "and it moves (%u ticks)", moving_ticks);
        /* HOLD: it stays where it was and shoots, whatever is in sight */
        memset(&r, 0, sizeof(r)); setup(2, origin);
        b = add_bot(1, 4, 0);
        allies.orders[0].stance = FFB_STANCE_HOLD;
        const int dm2 = gameplay_spawn(&game, 21, 1, 1, GP_GRUNT, GP_COVENANT, dummy_at, 3.14159265f);
        game.actors[dm2].cooldown = 1.0e9f; game.actors[dm2].health = game.actors[dm2].max_body = 1.0e6f; game.actors[dm2].ai_flags |= GP_AI_BRAINDEAD;
        ticks(30 * 10, &r, 0, NULL);
        CHECK(ffa_dist2d(game.actors[b].pos, origin) > 3.5f && fabsf(game.actors[b].pos[0] - 4.0f) < 0.5f, "HOLD: it stays put (x %f)", game.actors[b].pos[0]);
        /* hurt: it falls back behind the player and crouches, then returns to the fight once healed */
        memset(&r, 0, sizeof(r)); setup(2, origin);
        b = add_bot(1, 8, 0);
        const float near_at[3] = { 16, 0, 0 };
        const int dm3 = gameplay_spawn(&game, 22, 1, 1, GP_GRUNT, GP_COVENANT, near_at, 3.14159265f);
        game.actors[dm3].cooldown = 1.0e9f; game.actors[dm3].health = game.actors[dm3].max_body = 1.0e6f; game.actors[dm3].ai_flags |= GP_AI_BRAINDEAD;
        game.actors[b].health = game.actors[b].max_body * 0.2f; game.actors[b].shield = 0.0f;
        ticks(30 * 12, &r, 0, NULL);
        CHECK(allies.tac[0].retreat && ffa_dist2d(game.actors[b].pos, origin) < 4.5f, "hurt: it falls back to the player (%f, retreat %u)", ffa_dist2d(game.actors[b].pos, origin), allies.tac[0].retreat);
        CHECK(game.actors[b].dcrouch & GP_DCROUCH_DOWN, "and shoots crouched from there");
        game.actors[b].health = game.actors[b].max_body; game.actors[b].shield = game.actors[b].max_shield;
        ticks(30 * 12, &r, 0, NULL);
        CHECK(!allies.tac[0].retreat && ffa_dist2d(game.actors[b].pos, near_at) < FFA_FIGHT_WU + 4.0f, "healed: back to the fight (%f, retreat %u, health %f)", ffa_dist2d(game.actors[b].pos, near_at), allies.tac[0].retreat, allies.bot[0].health);
    }
    /* B4: a calm, hurt bot takes a health pack within reach; a full one leaves it; an enemy near keeps it from going */
    {
        memset(&r, 0, sizeof(r)); setup(2, origin);
        b = add_bot(1, 3, 0);
        const float pack_at[3] = { 8, 2, 0 };
        gameplay_spawn_pickup(&game, 0x10001u, 0, GP_PICKUP_HEALTH, 50, pack_at);
        game.actors[b].health = game.actors[b].max_body * 0.3f;
        ticks(30 * 20, &r, 0, NULL);
        CHECK(game.actors[b].health > game.actors[b].max_body * 0.7f, "a hurt bot takes the health pack (health %f of %f)", game.actors[b].health, game.actors[b].max_body);
        int left = 0; for (int k = 0; k < GP_MAX_PICKUPS; k++) left += game.pickups[k].occupied;
        CHECK(left == 0, "and the pack (50 units, 50 missing) is gone (%d left)", left);
        memset(&r, 0, sizeof(r)); setup(2, origin);
        b = add_bot(1, 3, 0);
        gameplay_spawn_pickup(&game, 0x10002u, 0, GP_PICKUP_HEALTH, 50, pack_at);
        ticks(30 * 10, &r, 0, NULL);
        left = 0; for (int k = 0; k < GP_MAX_PICKUPS; k++) left += game.pickups[k].occupied;
        CHECK(left == 1, "a bot at full health leaves it");
        memset(&r, 0, sizeof(r)); setup(2, origin);
        b = add_bot(1, 3, 0);
        gameplay_spawn_pickup(&game, 0x10003u, 0, GP_PICKUP_HEALTH, 50, pack_at);
        game.actors[b].health = game.actors[b].max_body * 0.3f;
        const float foe2_at[3] = { 12, 0, 0 };
        const int foe2 = gameplay_spawn(&game, 23, 1, 1, GP_GRUNT, GP_COVENANT, foe2_at, 3.14159265f);
        game.actors[foe2].cooldown = 1.0e9f; game.actors[foe2].health = game.actors[foe2].max_body = 1.0e6f; game.actors[foe2].ai_flags |= GP_AI_BRAINDEAD;
        ticks(30 * 10, &r, 0, NULL);
        left = 0; for (int k = 0; k < GP_MAX_PICKUPS; k++) left += game.pickups[k].occupied;
        CHECK(left == 1, "an enemy within 15 wu and the pack not at its feet: it does not go for the pack");
        /* a pack at its feet in the middle of a fight, the enemy 9 wu off: it grabs it */
        memset(&r, 0, sizeof(r)); setup(2, origin);
        b = add_bot(1, 3, 0);
        const float near_pack[3] = { 5, 1, 0 };
        gameplay_spawn_pickup(&game, 0x10004u, 0, GP_PICKUP_HEALTH, 50, near_pack);
        game.actors[b].health = game.actors[b].max_body * 0.3f;
        const int foe3 = gameplay_spawn(&game, 26, 1, 1, GP_GRUNT, GP_COVENANT, foe2_at, 3.14159265f);
        game.actors[foe3].cooldown = 1.0e9f; game.actors[foe3].health = game.actors[foe3].max_body = 1.0e6f; game.actors[foe3].ai_flags |= GP_AI_BRAINDEAD;
        ticks(30 * 10, &r, 0, NULL);
        CHECK(game.actors[b].health > game.actors[b].max_body * 0.6f, "a pack at its feet, the enemy 9 wu off: it grabs it (health %f)", game.actors[b].health);
        /* residency: a health pack 12 wu from the player stays on the floor with the pack range, a weapon pickup does not */
        memset(&r, 0, sizeof(r)); setup(2, origin);
        game.pickup_pack_range = FFA_PACK_RESIDENT_WU;
        const float far_pack[3] = { 12, 0, 0 };
        gameplay_spawn_pickup(&game, 0x10005u, 0, GP_PICKUP_HEALTH, 50, far_pack);
        gameplay_spawn_pickup(&game, 0x10006u, 0, GP_PICKUP_GRENADE, 1, far_pack);
        gameplay_update_pickup_residency(&game, origin, 4.0f);
        int packs = 0, grens = 0; for (int k = 0; k < GP_MAX_PICKUPS; k++) { packs += game.pickups[k].occupied && game.pickups[k].kind == GP_PICKUP_HEALTH; grens += game.pickups[k].occupied && game.pickups[k].kind == GP_PICKUP_GRENADE; }
        CHECK(packs == 1 && grens == 0, "the pack range keeps the health pack resident 12 wu off, not the grenade (%d, %d)", packs, grens);
    }
    /* #342 COVER ME: the bot stands at the player's back (3.5 wu behind his look), watches that way, walks to no far fight; ATTACK hunts the nearest enemy near the player, sweeps, ends after 10 s with none */
    {
        memset(&r, 0, sizeof(r)); setup(2, origin);
        b = add_bot(1, -12, 3);   /* the player looks +x: his back is -x (a bot in front would meet his body: the level steers round it, ai_chase_steer) */
        game.player_aim[0] = 1.0f;
        allies.orders[0].stance = FFB_STANCE_COVER;
        ticks(30 * 12, &r, 0, NULL);
        CHECK(ffa_dist2d(game.actors[b].pos, (float[3]){ -FFA_COVER_FOLLOW_WU, 0, 0 }) < FFA_COVER_SLACK_WU + 0.5f, "COVER ME: at his back (%f, %f)", game.actors[b].pos[0], game.actors[b].pos[1]);
        CHECK(fabsf(sinf(game.actors[b].yaw - 3.14159265f)) < 0.2f && cosf(game.actors[b].yaw - 3.14159265f) > 0.9f, "COVER ME: it watches his back (yaw %f)", game.actors[b].yaw);
        const float far_foe_at[3] = { 40, 0, 0 };   /* 40 wu from him: no walk to it, COVER keeps within 6 wu */
        const int ff2 = gameplay_spawn(&game, 30, 1, 1, GP_GRUNT, GP_COVENANT, far_foe_at, 3.14159265f);
        game.actors[ff2].cooldown = 1.0e9f; game.actors[ff2].health = game.actors[ff2].max_body = 1.0e6f; game.actors[ff2].ai_flags |= GP_AI_BRAINDEAD;
        float farthest = 0.0f;
        for (int i = 0; i < 30 * 20; i++) { ticks(1, &r, 0, NULL); const float d = ffa_dist2d(game.actors[b].pos, origin); if (d > farthest) farthest = d; }
        CHECK(farthest < FFA_COVER_MAX_WU + FFA_COVER_SLACK_WU, "COVER ME: never farther than its limit from him (%f)", farthest);
    }
    {
        memset(&r, 0, sizeof(r)); setup(2, origin);
        b = add_bot(1, 2, 0);
        allies.orders[0].stance = FFB_STANCE_PUSH;
        const float hunt_foe_at[3] = { 30, 0, 0 };
        const int hf = gameplay_spawn(&game, 31, 1, 1, GP_GRUNT, GP_COVENANT, hunt_foe_at, 3.14159265f);
        game.actors[hf].cooldown = 1.0e9f; game.actors[hf].health = game.actors[hf].max_body = 1.0e6f; game.actors[hf].ai_flags |= GP_AI_BRAINDEAD;
        float closest = 1.0e9f;
        for (int i = 0; i < 30 * 30; i++) { ticks(1, &r, 0, NULL); const float d = ffa_dist2d(game.actors[b].pos, hunt_foe_at); if (d < closest) closest = d; }
        CHECK(closest < FFA_HUNT_CLOSE_WU + 3.0f, "ATTACK: it goes to the enemy, not beside the player (closest %f)", closest);
        CHECK(allies.tac[0].hunt_over == FFA_HUNT_OVER_NONE && allies.tac[0].hunt == FFA_HUNT_ON, "ATTACK: still on while the enemy lives");
        game.actors[hf].state = GP_DEAD;   /* the enemy dies: it sweeps, then 10 s with none ends the order */
        unsigned over_at = 0;
        for (unsigned i = 0; i < 30 * 15 && !over_at; i++) { ticks(1, &r, 0, NULL); if (allies.tac[0].hunt_over) over_at = i; }
        CHECK(over_at > 30 * 9 && allies.tac[0].hunt_over == FFA_HUNT_OVER_CLEAR, "ATTACK: over about %.1f s after the last enemy (over %u)", FFA_HUNT_QUIET_S, allies.tac[0].hunt_over);
        allies.orders[0].stance = FFB_STANCE_NORMAL; ticks(1, &r, 0, NULL);
        CHECK(allies.tac[0].hunt == FFA_HUNT_IDLE, "ATTACK: a new order starts a new hunt");
    }
    /* #256 UNSTICK: a unit told to walk into a wall (x >= 5) pushes 2 s, then goes another open way (no ledge: y > 3 has no floor), and the normal goal comes back */
    {
        setup(1, origin);
        const float at[3] = { 4, 0, 0 };
        const int u = gameplay_spawn(&game, 200, 1, 1, GP_MARINE, GP_HUMAN, at, 0.0f);
        game.actors[u].goal_valid = 1; game.actors[u].goal[0] = 12; game.actors[u].goal[1] = 0; game.actors[u].goal[2] = 0;
        gameplay_world_t w = world();
        w.trace = wall_trace; w.move = wall_move;
        unsigned first = 0; float max_y = -1e9f;
        for (unsigned i = 0; i < 30 * 12; i++) {
            gameplay_update(&game, GP_STEP, game.player_pos, &w);
            game.actors[u].goal_valid = i < 30 * 6 ? 1 : 0;
            if (!first && gameplay_unstick_count()) first = i + 1;
            if (game.actors[u].pos[1] > max_y) max_y = game.actors[u].pos[1];
        }
        CHECK(first >= 55 && first <= 75, "#256: the first escape after about 2 s of pushing (tick %u)", first);
        CHECK(gameplay_unstick_count() >= 1 && gameplay_unstick_count() <= 6, "#256: a bounded number of tries (%u)", gameplay_unstick_count());
        CHECK(max_y < 3.0f, "#256: never off the ledge (y %f)", max_y);
        CHECK(fabsf(game.actors[u].pos[1]) > 0.3f || game.actors[u].pos[0] < 3.5f, "#256: it went another way (%f, %f)", game.actors[u].pos[0], game.actors[u].pos[1]);
    }
    /* B3: the level's eyes. A fake world with a wall (x 17.5 .. 18.5, y -6 .. 6) blocks the line of sight; the COVER stance hides behind what hides it and peeks back out; a fake route sends a far bot round a corner */
    {
        static int route_calls;
        route_calls = 0;
        memset(&r, 0, sizeof(r)); setup(2, origin);
        ffa_set_env(&allies, NULL, test_los, NULL);
        b = add_bot(1, 4, 0);
        allies.orders[0].stance = FFB_STANCE_COVER;
        const float cover_foe_at[3] = { 25, 0, 0 };
        const int cf = gameplay_spawn(&game, 24, 1, 1, GP_GRUNT, GP_COVENANT, cover_foe_at, 3.14159265f);
        game.actors[cf].cooldown = 1.0e9f; game.actors[cf].health = game.actors[cf].max_body = 1.0e6f; game.actors[cf].ai_flags |= GP_AI_BRAINDEAD;
        unsigned hide_ticks = 0, peek_ticks = 0;
        for (int i = 0; i < 30 * 40; i++) {
            ticks(1, &r, 0, NULL);
            hide_ticks += allies.tac[0].phase == FFA_PH_HIDE;
            peek_ticks += allies.tac[0].phase == FFA_PH_STAND;
        }
        CHECK(hide_ticks > 30 * 3 && peek_ticks > 30 * 3, "COVER: it hides and peeks (hide %u, peek %u ticks)", hide_ticks, peek_ticks);
        CHECK(ffa_dist2d(game.actors[b].pos, origin) < 6.0f + 4.0f + 1.5f, "and stays inside the cover leash (%f)", ffa_dist2d(game.actors[b].pos, origin));
        /* no los callback: COVER only crouches in place */
        memset(&r, 0, sizeof(r)); setup(2, origin);
        b = add_bot(1, 4, 0);
        allies.orders[0].stance = FFB_STANCE_COVER;
        const int cf2 = gameplay_spawn(&game, 25, 1, 1, GP_GRUNT, GP_COVENANT, cover_foe_at, 3.14159265f);
        game.actors[cf2].cooldown = 1.0e9f; game.actors[cf2].health = game.actors[cf2].max_body = 1.0e6f; game.actors[cf2].ai_flags |= GP_AI_BRAINDEAD;
        unsigned hid = 0;
        for (int i = 0; i < 30 * 20; i++) { ticks(1, &r, 0, NULL); hid += allies.tac[0].phase == FFA_PH_HIDE; }
        CHECK(hid == 0, "no line of sight callback: it never hides (%u)", hid);
        /* the route: a bot 20 wu from the player walks through the waypoint (10, 8) on its way */
        memset(&r, 0, sizeof(r)); setup(2, origin);
        ffa_set_env(&allies, test_route, NULL, &route_calls);
        b = add_bot(1, 20, 0);
        float closest = 1.0e9f;
        for (int i = 0; i < 30 * 40; i++) {
            ticks(1, &r, 0, NULL);
            const float wp[3] = { 10, 8, 0 };
            const float dd = ffa_dist2d(game.actors[b].pos, wp);
            if (dd < closest) closest = dd;
        }
        CHECK(closest < 1.6f, "the route: it went through the waypoint (closest %f)", closest);
        CHECK(route_calls > 0 && route_calls < 30 * 40 / 15 + 4, "and asked the route at most every half second (%d calls in 40 s)", route_calls);
        CHECK(ffa_dist2d(game.actors[b].pos, origin) < 7.5f, "then reached the player's side (%f)", ffa_dist2d(game.actors[b].pos, origin));
        /* a route of 0 or -1: straight, as without one */
        memset(&r, 0, sizeof(r)); setup(2, origin);
        ffa_set_env(&allies, test_route_none, NULL, NULL);
        b = add_bot(1, 20, 0);
        ticks(30 * 40, &r, 0, NULL);
        CHECK(ffa_dist2d(game.actors[b].pos, origin) < 7.5f, "no route (-1): straight at the goal (%f)", ffa_dist2d(game.actors[b].pos, origin));
        ffa_set_env(&allies, NULL, NULL, NULL);
        ffa_init(&allies, 2);
        CHECK(allies.route == NULL && allies.los == NULL, "ffa_init keeps what the level set (here: nothing)");
    }
    /* 9c, playtest 2 item 17: a bot walking to a seat (boarding) keeps the goal the level gave it: no follow, tactics, pack or route touches it */
    {
        memset(&r, 0, sizeof(r)); setup(2, origin);
        b = add_bot(1, 20, 0);
        allies.bot[0].boarding = 1;
        game.actors[b].goal_valid = 1; game.actors[b].goal[0] = 30.0f; game.actors[b].goal[1] = 30.0f; game.actors[b].goal[2] = 0.0f;
        game.actors[b].ai_flags &= (uint16_t)~GP_AI_HOLD;
        ticks(30 * 3, &r, 0, NULL);
        CHECK(game.actors[b].goal_valid && game.actors[b].goal[0] == 30.0f && game.actors[b].goal[1] == 30.0f && !(game.actors[b].ai_flags & GP_AI_HOLD), "boarding: the level's goal and flags are untouched (goal %f %f)", game.actors[b].goal[0], game.actors[b].goal[1]);
        allies.bot[0].boarding = 0;
        ticks(30 * 2, &r, 0, NULL);
        CHECK(game.actors[b].goal[0] != 30.0f, "and the bot follows again when it is not boarding");
    }
    /* OUTPOST M2 (INDEX VAULT's shaft): a round shaft of holes within 4 wu of (10, 0) with a lip cell round it lies between the bot at (20, 0) and the player at the origin. The follow goes round
     * it, a revive walk goes round it, PUSH's own chase is turned into a side step, and the bot never stands on a hole cell */
    {
        static uint8_t bits[50], holes[50];   /* a 20 x 20 grid from (0, -10) */
        memset(bits, 0, sizeof(bits)); memset(holes, 0, sizeof(holes));
        for (int j = 0; j < 20; j++)
            for (int i = 0; i < 20; i++) {
                const float dx = (float)i + 0.5f - 10.0f, dy = (float)j - 10.0f + 0.5f;
                if (dx * dx + dy * dy > 16.0f) continue;
                const unsigned c = (unsigned)(j * 20 + i);
                holes[c >> 3] |= (uint8_t)(1u << (c & 7u));
                for (int dj = -1; dj <= 1; dj++)
                    for (int di = -1; di <= 1; di++) {
                        const int ii = i + di, jj = j + dj;
                        if (ii >= 0 && jj >= 0 && ii < 20 && jj < 20) { const unsigned m = (unsigned)(jj * 20 + ii); bits[m >> 3] |= (uint8_t)(1u << (m & 7u)); }
                    }
            }
        static const ff_nogo_t shaft = { 0, 20, 20, { { 0 } }, 0, -100, -10, 10, bits, holes };
        for (int revive = 0; revive < 2; revive++) {
            memset(&r, 0, sizeof(r)); setup(2, origin);
            ffa_set_nogo(&allies, &shaft);
            b = add_bot(1, 20, 0);
            if (revive) game.player.dead = 1;
            unsigned on_hole = 0;
            for (unsigned t = 0; t < 30 * 60 && !(revive && allies.player_state == FFA_ALIVE && saw(FFA_E_PLAYER_REVIVED, 0)); t++) {
                ticks(1, &r, 0, NULL);
                on_hole += (unsigned)ff_nogo_hole(&shaft, game.actors[b].pos[0], game.actors[b].pos[1]);
            }
            if (revive) CHECK(saw(FFA_E_PLAYER_REVIVED, 0), "M2: the revive walk goes round the shaft (bot at %f %f)", game.actors[b].pos[0], game.actors[b].pos[1]);
            else CHECK(ffa_dist2d(game.actors[b].pos, origin) < 7.5f, "M2: the follow goes round the shaft (%f)", ffa_dist2d(game.actors[b].pos, origin));
            CHECK(on_hole == 0, "M2: %s: never over a hole (%u ticks)", revive ? "revive" : "follow", on_hole);
        }
        /* PUSH's chase (no goal, no HOLD): gameplay.c would close on last_target in a straight line over the shaft; it becomes a side step off that line */
        memset(&r, 0, sizeof(r)); setup(2, origin);
        ffa_set_nogo(&allies, &shaft);
        b = add_bot(1, 20, 0);
        gameplay_actor_t *act = &game.actors[b];
        act->goal_valid = 0; act->ai_flags &= (uint16_t)~GP_AI_HOLD;
        act->last_target[0] = 0.0f; act->last_target[1] = 0.0f; act->last_target[2] = 0.0f;
        ffa_nogo_walk(&allies, &allies.tac[0], act, 0);
        CHECK(act->goal_valid && !(act->ai_flags & GP_AI_HOLD) && !ff_nogo_blocks(&shaft, act->pos, act->goal[0], act->goal[1]) && fabsf(act->goal[1]) > 0.5f,
              "M2: the chase over the shaft is a side step (goal %f %f)", act->goal[0], act->goal[1]);
        act->goal_valid = 0; act->last_target[1] = 9.5f; act->last_target[0] = 20.0f - 6.0f;   /* a clear chase is gameplay.c's own */
        ffa_nogo_walk(&allies, &allies.tac[0], act, 0);
        CHECK(!act->goal_valid, "M2: a clear chase is left to gameplay.c");
        ffa_set_nogo(&allies, NULL);
    }
    /* alone: nothing to do, no crash */
    memset(&r, 0, sizeof(r)); setup(1, origin);
    game.player.dead = 1;
    ticks(10, &r, 0, NULL);
    CHECK(allies.player_state == FFA_DEAD, "alone: dead for good");
    printf("firefight_allies_drive_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
