/* Real mover over synthetic room/ramp BSPs. No network, private map or emulator.
 * Including the module permits ownership/state isolation checks without a debug
 * API or extra runtime storage. Local trace also runs in a campaign-only build. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actor_mover.c"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c); exit(1); } } while (0)
static uint32_t trace = 2166136261u;
static void hash_bytes(const void *p, size_t n) {
    const unsigned char *b = p;
    while (n--) { trace ^= *b++; trace *= 16777619u; }
}

#if DCE_MULTIPLAYER
static int slots_read;
static int no_slot(void *user, unsigned body, amove_slot_t *out) {
    (void)user; (void)body; (void)out;
    slots_read++;
    return 0;
}
static float door(void *user, const float a[3], const float b[3], float height, float normal[3]) {
    (void)user;
    CHECK(height >= 0.0f);
    if (b[0] <= 0.75f || b[0] <= a[0]) return 1.0f;
    normal[0] = -1.0f; normal[1] = normal[2] = 0.0f;
    return (0.75f - a[0]) / (b[0] - a[0]);
}

static void ownership(void) {
    amove_reset_all();
    amove_player_in_t in = { .delta = {0, 0}, .heading = {1, 0}, .dt = 1.0f / 30.0f,
        .crouch = 0, .fall_speed = 0, .airborne = 1, .exact = 0 };
    amove_player_out_t out;
    float feet[3] = {0, 0, 1.5f}, local[3] = {-1, 0, 1.5f};
    CHECK(amove_player_step(&in, local, &out) == 0);
    const body_t local_state = bodies[AMOVE_PLAYER_BODY];
    bodies[1].flying = 1;
    bodies[1].air_low = -1000.0f;
    CHECK(amove_human_step(1, 101, &in, NULL, feet, &out) == 0);
    CHECK(bodies[1].st.airborne);
    CHECK(!bodies[1].flying && bodies[1].air_low > -1000.0f);
    const body_t saved = bodies[1];
    const amove_body_t npc = { .id = 202, .variant_tag = GP_INVALID_ID, .kind = GP_MARINE };
    const float delta[3] = {0.05f, 0, 0}, up[3] = {0, 0, 1};
    float pos[3]; memcpy(pos, bodies[1].last, sizeof pos);
    CHECK(amove_step(1, &npc, 100, pos, delta) == 1);
    CHECK(!memcmp(&saved, &bodies[1], sizeof saved));
    CHECK(!memcmp(pos, saved.last, sizeof pos));
    slots_read = 0;
    CHECK(amove_settle(100, no_slot, NULL) == 0 && slots_read == 0);
    CHECK(!memcmp(&saved, &bodies[1], sizeof saved));

    /* Same-position identity changes and same-id respawns both restart physics. */
    uint32_t resets = amove_total_resets;
    bodies[1].air_low = -1000.0f;
    CHECK(amove_human_step(1, 303, &in, NULL, feet, &out) == 0);
    CHECK(amove_total_resets == resets + 1 && bodies[1].id == 303);
    CHECK(bodies[1].air_low > -1000.0f);
    amove_reset(1);
    CHECK(amove_human_step(1, 303, &in, NULL, feet, &out) == 0);
    CHECK(amove_total_resets == resets + 2);
    const body_t replacement = bodies[1];
    float moved[3] = {0.5f, 0, 1.5f};
    amove_human_moved(1, 101, moved);
    amove_human_on_floor(1, 101, up);
    amove_clip_t clip;
    const float start[3] = {0, 0, 1.5f};
    float end[3] = {1, 0, 1.5f};
    amove_human_clip(1, 101, start, end, 0, door, NULL, &clip);
    CHECK(end[0] == 1.0f && !memcmp(&replacement, &bodies[1], sizeof replacement));
    amove_human_moved(1, 303, moved);
    CHECK(bodies[1].last[0] == moved[0]);
    amove_human_on_floor(1, 303, up);
    CHECK(!bodies[1].st.airborne && bodies[1].st.velocity[2] == 0.0f);
    amove_human_clip(1, 303, start, end, 0, door, NULL, &clip);
    CHECK(end[0] <= 0.75001f && bodies[1].last[0] == end[0]);
    CHECK(!memcmp(&local_state, &bodies[AMOVE_PLAYER_BODY], sizeof local_state));

    const unsigned invalid[] = {GP_MAX_ACTORS, AMOVE_PLAYER_BODY, AMOVE_SLOTS, ~0u};
    for (unsigned i = 0; i < sizeof invalid / sizeof *invalid; i++) {
        float before[3]; memcpy(before, feet, sizeof before);
        CHECK(amove_human_step(invalid[i], 101, &in, NULL, feet, &out) == -1);
        CHECK(!memcmp(before, feet, sizeof before));
        amove_human_moved(invalid[i], 101, moved);
        amove_human_on_floor(invalid[i], 101, up);
    }
    CHECK(amove_human_step(1, GP_INVALID_ID, &in, NULL, feet, &out) == -1);
    M.on = 0;
    CHECK(amove_human_step(1, 303, &in, NULL, feet, &out) == -1);
    M.on = 1;
    amove_reset(1);   /* explicit release before AI owns the slot again */
    (void)amove_step(1, &npc, 101, pos, delta);
    CHECK(bodies[1].id == npc.id && bodies[1].kind_gp == npc.kind);
}
#endif

#if DCE_MULTIPLAYER
#include "mp_fx_stub.inc"
#include "mp_modes_stubs.h"
#define mp_level_roster_follow(r) ((void)(r))   /* a seat changing hands: tests/test_net_players.py */
int mp_net_round_heard(void) { return 0; }
/* the death cry pick: not this test */
#define mp_dv_wire(v) 0
#define mp_dv_voc(a,b,c,d) 0
#include "mp_lift.h"   /* #77: the generated mover carries a remote human on a lift; no lifts in this test */
static const mp_lift_t *mp_lift_rows;
static unsigned mp_lift_n;
#include "mp_remote_level_generated.h"
#endif

int main(int argc, char **argv) {
    CHECK(argc == 3);
    bipmove_bsp_t bsp;
    memset(&bsp, 0, sizeof bsp);
    CHECK(coll_load(argv[1]) == 0);
    CHECK(bipmove_load_files(&bsp, argv[1], argv[2]) == 0);
    M.bsp = &bsp; M.on = 1;
    bipmove_kind_default(&M.player, 0.2f);
    M.player.height_standing = 0.7f;
    M.player.height_crouching = 0.5f;
    M.fallback = M.player;
    for (unsigned rate = 0; rate < 4; rate++) {
        const float dt[] = {1.0f/60, 1.0f/30, 1.0f/20, 1.0f/15};
        amove_reset_all();
        float feet[3] = {0, 0, 1.5f};
        amove_player_out_t local = { .fall_speed = 0, .grounded = 0 };
#if DCE_MULTIPLAYER
        float remote[3] = {0, 0, 1.5f}, other[3] = {-1, 0, 1.5f};
        amove_player_out_t separate = {0};
#endif
        for (int tick = 0; tick < 240; tick++) {
            if (tick == 120) {
                feet[0] = -1; feet[1] = 1; feet[2] = 1.5f;
#if DCE_MULTIPLAYER
                memcpy(remote, feet, sizeof feet);
#endif
            }
            const int jumping = tick == 40 || tick == 160;
            amove_player_in_t in = {
                .delta = { (tick < 100 ? 1.4f : -0.8f) * dt[rate], 0.3f * dt[rate] },
                .heading = {1, 0}, .dt = dt[rate], .crouch = (tick / 30) % 2 ? 1.0f : 0.0f,
                .fall_speed = jumping ? -2.0f : local.fall_speed,
                .airborne = jumping || !local.grounded, .exact = 0 };
            const float aim[3] = {0.8f, 0, 0.6f};
            CHECK(amove_player_step_aim(&in, aim, feet, &local) == 0);
            hash_bytes(feet, sizeof feet);
            hash_bytes(&local, sizeof local);
#if DCE_MULTIPLAYER
            amove_player_out_t peer;
            const body_t before = bodies[AMOVE_PLAYER_BODY];
            CHECK(amove_human_step(1, 101, &in, aim, remote, &peer) == 0);
            CHECK(!memcmp(feet, remote, sizeof feet));
            CHECK(!memcmp(&local, &peer, sizeof local));
            CHECK(!memcmp(&bodies[1].st, &before.st, sizeof before.st));
            in.delta[0] = -in.delta[0]; in.delta[1] = 0;
            in.fall_speed = separate.fall_speed; in.airborne = !separate.grounded;
            CHECK(amove_human_step(2, 202, &in, NULL, other, &separate) == 0);
            CHECK(!memcmp(&before, &bodies[AMOVE_PLAYER_BODY], sizeof before));
#endif
        }
    }
#if DCE_MULTIPLAYER
    ownership();
    remote_level_checks();
#endif
    printf("PASS local trace %08x; pool %zu bytes\n", trace, sizeof bodies);
    M.bsp = NULL; M.on = 0;
    bipmove_free(&bsp);
    coll_free();
    return 0;
}
