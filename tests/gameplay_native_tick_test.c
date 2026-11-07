/* Actual gameplay loops, synthetic state. No native simulation/transport claim. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gameplay.h"

static unsigned checks;
#define CHECK(c) do { checks++; if (!(c)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c); exit(1); } } while (0)
static gameplay_t g;
/* Opaque no-write oracle only: never restore or interpret bytes as state. */
static unsigned char saved[sizeof g];
static const unsigned char *const game_bytes = (const unsigned char *)&g;
static const float feet[3] = { 0.0f, 0.0f, 0.0f };
static unsigned callbacks;

#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE && defined(NATIVE_TICK_BOUND)
typedef struct { unsigned phase, kind; uint32_t pre, post; float death_age, flash; unsigned projectile_active; } observation_t;
static observation_t observations[2 * GP_MAX_STEPS];
static int native_mode = 1;
static unsigned native_damage_calls;
int gameplay_native_client(const gameplay_t *game) { return game==&g && native_mode; }
int gameplay_native_damage(const gameplay_t *game,const gameplay_native_damage_t *hit,const gameplay_world_t *world) {
    (void)world;CHECK(game==&g);CHECK(hit->scale>=0.0f);
    native_damage_calls++;return native_mode?GP_HIT_NATIVE_DROPPED:GP_HIT_NOT_NATIVE;
}
void gameplay_native_tick_boundary(const gameplay_t *game, unsigned phase, unsigned kind,
                                    uint32_t pre, uint32_t post) {
    /* A linked adapter owns runtime native-mode filtering. */
    if (!native_mode) return;
    CHECK(game == &g);
    CHECK(callbacks < sizeof observations / sizeof observations[0]);
    CHECK(post == pre + 1u);
    CHECK(game->tick == (phase == GP_NATIVE_TICK_BEFORE ? pre : post));
    CHECK(phase == (callbacks & 1u));
    observations[callbacks++] = (observation_t){phase, kind, pre, post,
        game->actors[0].death_age, game->player.damage_flash, game->projectiles[0].active};
}
#define OBSERVED 1
#else
#define OBSERVED 0
#endif

static void setup(void) {
    memset(&g, 0, sizeof g);
    g.tick = 100;
    g.player.health = 75.0f;
    g.player.shield = 100.0f;
    g.player.damage_flash = 1.0f;
    g.actors[0].occupied = 1;
    g.actors[0].state = GP_DEAD;
    g.actors[0].kind = GP_MARINE;
    g.actors[0].death_age = 0.25f;
    callbacks = 0;
}

static void update(float dt, int guest) {
#if DCE_MULTIPLAYER
    if (guest) { gameplay_update_guest(&g, dt); return; }
#else
    (void)guest;
#endif
    gameplay_update(&g, dt, feet, NULL);
}

static void observed(unsigned count, int guest, uint32_t pre) {
    CHECK(callbacks == (OBSERVED ? 2u * count : 0u));
#if OBSERVED
    for (unsigned i = 0; i < count; i++) {
        const observation_t *before = &observations[2 * i], *after = before + 1;
        CHECK(before->pre == pre + i && after->pre == before->pre);
        CHECK(before->post == pre + i + 1u && after->post == before->post);
        CHECK(before->kind == (guest ? GP_NATIVE_TICK_PRESENTATION : GP_NATIVE_TICK_SIMULATION));
        CHECK(after->kind == before->kind);
        /* Work occurs between boundaries; AFTER does not precede actor aging. */
        CHECK(fabsf(after->death_age - before->death_age - GP_STEP) < 0.000001f);
        CHECK(after->flash < before->flash);
        if (i) CHECK(before->death_age == observations[2 * i - 1].death_age);
    }
#else
    (void)count; (void)guest; (void)pre;
#endif
}

static void clock_cases(int guest) {
    setup();
    update(GP_STEP * 0.25f, guest);
    CHECK(g.tick == 100 && g.accumulator > 0.0f);
    observed(0, guest, 100);
    update(GP_STEP * 0.75f, guest);
    CHECK(g.tick == 101);
    observed(1, guest, 100);

    setup();
    update(GP_STEP * 3.0f, guest);
    CHECK(g.tick == 100u + (GP_MAX_STEPS < 3 ? GP_MAX_STEPS : 3));
    observed(GP_MAX_STEPS < 3 ? GP_MAX_STEPS : 3, guest, 100);

    setup();
    update(1.0f, guest);
    CHECK(g.tick == 100u + GP_MAX_STEPS && g.dropped_ticks == 1);
    CHECK(g.accumulator < GP_STEP);
    observed(GP_MAX_STEPS, guest, 100);
    callbacks = 0;
    update(GP_STEP * 0.25f, guest);
    CHECK(g.tick == 100u + GP_MAX_STEPS); /* dropped time creates no later history */
    observed(0, guest, 100u + GP_MAX_STEPS);

    /* Explicitly stale accumulated time still runs only actual bounded work. */
    setup();
    g.accumulator = GP_STEP * (GP_MAX_STEPS + 2u);
    update(GP_STEP, guest);
    CHECK(g.tick == 100u + GP_MAX_STEPS);
    observed(GP_MAX_STEPS, guest, 100);

    setup();
    g.tick = UINT32_MAX;
    update(GP_STEP, guest);
    CHECK(g.tick == 0);
    observed(1, guest, UINT32_MAX);

    setup();
    memcpy(saved, game_bytes, sizeof saved);
    uint32_t bad_bits[] = { 0x7f800000u, 0xff800000u, 0x7fc00001u };
    update(0.0f, guest); update(-GP_STEP, guest);
    for (unsigned i = 0; i < sizeof bad_bits / sizeof bad_bits[0]; i++) {
        float bad; memcpy(&bad, &bad_bits[i], sizeof bad);
        update(bad, guest);
    }
    CHECK(memcmp(game_bytes, saved, sizeof saved) == 0);
    observed(0, guest, 100);
}

static void authority_and_offline(void) {
    setup();
    g.player.shield = 10.0f;
    g.player.camo_ticks = 30;
    update(GP_STEP, 0);
    CHECK(g.player.shield > 10.0f && g.player.camo_ticks == 29);
#if DCE_MULTIPLAYER
    setup();
    g.player.shield = 10.0f;
    g.player.camo_ticks = 30;
    g.player.stun_ticks = 2;
    g.player.body_stun = 0.5f;
    g.player_pos[0] = 9.0f;
    g.projectiles[0].pos[0] = 12.0f;
    update(GP_STEP, 1);
    CHECK(g.player.shield == 10.0f && g.player.camo_ticks == 30);
    CHECK(g.player.stun_ticks == 1 && g.player.body_stun == 0.5f);
    CHECK(g.player_pos[0] == 9.0f && g.projectiles[0].pos[0] == 12.0f);
    observed(1, 1, 100);
#endif
    setup(); memcpy(saved, game_bytes, sizeof saved);
    gameplay_update(&g, GP_STEP, NULL, NULL);
    float bad_feet[3] = {0}; uint32_t nan_bits = 0x7fc00001u;
    memcpy(&bad_feet[1], &nan_bits, sizeof nan_bits);
    gameplay_update(&g, GP_STEP, bad_feet, NULL);
    CHECK(memcmp(game_bytes, saved, sizeof saved) == 0 && callbacks == 0);
#if OBSERVED
    native_mode = 0;
    update(GP_STEP, 0);
    CHECK(g.tick == 101 && callbacks == 0);
    native_mode = 1;
#endif
}

static void projectile_boundary(void) {
    setup();
    /* An invalid definition is culled by the real final projectile pass. This
     * tests AFTER at loop end, rather than merely after actor/shield work. */
    g.projectiles[0].active = 1;
    g.projectiles[0].def = UINT8_MAX;
    update(GP_STEP, 0);
    CHECK(!g.projectiles[0].active);
#if OBSERVED
    CHECK(observations[0].projectile_active && !observations[1].projectile_active);
#endif
#if DCE_MULTIPLAYER
    setup();
    g.projectiles[0].active = 1;
    g.projectiles[0].def = UINT8_MAX;
    update(GP_STEP, 1);
    CHECK(g.projectiles[0].active); /* guest never simulates even this cleanup */
#if OBSERVED
    CHECK(observations[0].projectile_active && observations[1].projectile_active);
#endif
#endif
}

int main(void) {
#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE && defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    setup();
    gameplay_world_t native_world={0};
    g.player.shield=10.0f;g.player.camo_ticks=30;
    g.projectiles[0].active=1;g.projectiles[0].def=UINT8_MAX;
    memcpy(saved,game_bytes,sizeof saved);
    float saved_death_age=g.actors[0].death_age;
    CHECK(!gameplay_update_native_tick(&g,99,&native_world));
    CHECK(memcmp(&g,&saved,sizeof g)==0);
    CHECK(gameplay_update_native_tick(&g,100,&native_world));
    CHECK(g.tick==100 && g.accumulator==0 && callbacks==0);
    CHECK(!g.projectiles[0].active && g.player.shield==10.0f && g.player.camo_ticks==30);
    CHECK(g.actors[0].death_age>saved_death_age);
#if OBSERVED
    setup();
    gameplay_mp_t native_match={.damage_scale=1.0f};
    gameplay_mp_set(&native_match);
    gameplay_damage_player(&g,50,&native_world);
    CHECK(native_damage_calls==1 && g.player.health==75.0f && g.player.shield==100.0f);
    wpn_damage_def_t definition={0};
    gameplay_native_replay_t replay={.definition=&definition,.target=-1,.owner=GP_TARGET_NONE,.scale=1,
        .kind=GP_NATIVE_REPLAY_AFTERMATH,.body_damage=10,.shield_damage=10,.aftermath_flags=UINT32_MAX};
    CHECK(gameplay_native_replay(&g,&replay,&native_world)==1);
    CHECK(g.player.health==75.0f && g.player.shield==100.0f && !g.player.dead);
    replay.kind=GP_NATIVE_REPLAY_KILL;replay.total=10;
    CHECK(gameplay_native_replay(&g,&replay,&native_world)==1);
    CHECK(g.player.dead && native_damage_calls==1);
    CHECK(gameplay_native_replay(&g,&replay,&native_world)==0);
    CHECK(gameplay_native_kill_fallback(&g,-1,&native_world)==0);
    gameplay_mp_set(NULL);
#endif
#endif
    clock_cases(0);
#if DCE_MULTIPLAYER
    clock_cases(1);
#endif
    authority_and_offline();
    projectile_boundary();
    /* Stable semantic state lets Python compare native-hook absence/no-op with
     * ordinary DCE without relying on padding or addresses in gameplay_t. */
    setup();
#if OBSERVED
    native_mode = 0;
#endif
    update(GP_STEP * 1.5f, 0);
    printf("PASS native tick: %u checks; state %u/%u/%.6f/%.6f/%.6f; size %zu\n",
        checks, g.tick, g.dropped_ticks, (double)g.accumulator,
        (double)g.player.damage_flash, (double)g.actors[0].death_age, sizeof g);
    return 0;
}
