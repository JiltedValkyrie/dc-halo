/* Host: gcc -std=gnu17 -O2 -Wall -Wextra -Werror -ffast-math -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/firefight_allies_test.c -lm
 * The match's players (src/firefight_allies.h): the downed rules, who revives whom, the bot's plan, the HALOFIRE flags. */
#include <stdio.h>
#include "firefight_allies.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
static const float DT = 1.0f / 30.0f;
static unsigned events[16], event_slot[16], event_count;
static unsigned seen_reviver = 0xFFu;   /* ffa_t.reviving[0] as the REVIVING callback sees it */
static void on_event(void *user, unsigned kind, int slot, float arg) { (void)arg; if (kind == FFA_E_REVIVING && slot == 0 && user) seen_reviver = ((const ffa_t *)user)->reviving[0]; if (event_count < 16) { events[event_count] = kind; event_slot[event_count++] = (unsigned)slot; } }
static int saw(unsigned kind, unsigned slot) { for (unsigned i = 0; i < event_count; i++) if (events[i] == kind && event_slot[i] == slot) return 1; return 0; }
static void place(ffa_t *a, unsigned slot, float x, float y, int crouched) { a->bot[slot - 1].pos[0] = x; a->bot[slot - 1].pos[1] = y; a->bot[slot - 1].pos[2] = 0; a->bot[slot - 1].crouched = (uint8_t)crouched; }
static void init_linked(ffa_t *a, unsigned players) { ffa_init(a, players); for (unsigned i = 0; i < FFA_BOTS; i++) a->bot[i].actor = (int16_t)i; }   /* every bot has its actor (the level links them on its first frame) */
static int run(ffa_t *a, float seconds, int res[4]) {
    int ev_any = 0;
    for (int i = 0; i < (int)(seconds * 30.0f + 0.5f); i++) { ffa_step(a, DT, res); for (int k = 0; k < 4; k++) ev_any |= res[k]; if (res[0] || res[1] || res[2] || res[3]) break; }
    return ev_any;
}

int main(void) {
    int res[4];
    ffa_t a;
    memset(&a, 0, sizeof(a));
    a.event = on_event;
    a.user = &a;
    /* the players: 1 alone, 2 you + REEF (the default), 4 everyone */
    init_linked(&a, 1);
    CHECK(ffa_alive_bots(&a) == 0 && ffa_bots_for(1) == 0 && ffa_bots_for(2) == 1 && ffa_bots_for(4) == 3 && ffa_bots_for(9) == 3 && ffa_bots_for(0) == 0, "bots for players");
    const float body[3] = { 5, 5, 0 };
    CHECK(ffa_player_died(&a, body) == 0 && a.player_state == FFA_DEAD, "alone: the death is final, as today");
    init_linked(&a, 2);
    CHECK(ffa_alive_bots(&a) == 1 && a.bot[0].state == FFA_ALIVE && a.bot[1].state == FFA_ABSENT, "2 players = REEF");
    /* the player dies with REEF alive: downed, 30 s, REEF comes and crouches 5 s */
    event_count = 0;
    CHECK(ffa_player_died(&a, body) == 1 && a.player_state == FFA_DOWNED && saw(FFA_E_PLAYER_DOWN, 0), "downed");
    memcpy(a.player_pos, body, sizeof(body));
    place(&a, 1, 5.5f, 5.0f, 0);
    run(&a, 10.0f, res);
    CHECK(a.player_state == FFA_DOWNED && a.player_v.progress == 0.0f, "REEF in the circle standing does nothing");
    place(&a, 1, 5.5f, 5.0f, 1);
    run(&a, 6.0f, res);
    CHECK(res[0] == FFV_EV_REVIVED && a.player_state == FFA_ALIVE && saw(FFA_E_REVIVING, 0) && saw(FFA_E_PLAYER_REVIVED, 0), "REEF crouching in the circle revives the player");
    CHECK(seen_reviver == 1u, "the REVIVING callback already sees who revives: REEF = 1 (%u)", seen_reviver);
    /* nobody comes: dead after 30 s */
    init_linked(&a, 2); event_count = 0;
    ffa_player_died(&a, body);
    place(&a, 1, 20, 20, 0);
    run(&a, 31.0f, res);
    CHECK(res[0] == FFV_EV_EXPIRED && a.player_state == FFA_DEAD && saw(FFA_E_PLAYER_DEAD, 0), "30 s and dead");
    /* the only bot dies after the player: all lost at once */
    init_linked(&a, 2); event_count = 0;
    ffa_player_died(&a, body);
    CHECK(!ffa_all_lost(&a), "REEF is up: not lost yet");
    const float at[3] = { 8, 8, 0 };
    CHECK(ffa_bot_died(&a, 1, at) == 0 && a.bot[0].state == FFA_DEAD && ffa_all_lost(&a), "the last friend falls: lost");
    /* a bot dies while the player lives: downed, the player (crouched in its circle) revives it */
    init_linked(&a, 3); event_count = 0;
    CHECK(ffa_bot_died(&a, 2, at) == 1 && a.bot[1].state == FFA_DOWNED && saw(FFA_E_BOT_DOWN, 2), "KILN downed");
    a.player_pos[0] = 8.3f; a.player_pos[1] = 8; a.player_pos[2] = 0; a.player_crouched = 1;
    run(&a, 6.0f, res);
    CHECK(res[2] == FFV_EV_REVIVED && a.bot[1].state == FFA_ALIVE && saw(FFA_E_BOT_REVIVED, 2), "the player revives KILN by crouching in its circle");
    /* a bot is revived by another bot too, but not by itself */
    init_linked(&a, 4); event_count = 0;
    ffa_bot_died(&a, 2, at);
    place(&a, 2, at[0], at[1], 1);   /* the downed one's own record says crouched at its own body: it must not revive itself */
    place(&a, 1, 30, 30, 0);
    a.player_pos[0] = 40; a.player_pos[1] = 40;
    run(&a, 6.0f, res);
    CHECK(a.bot[1].state == FFA_DOWNED, "a downed bot does not revive itself");
    place(&a, 3, 8.2f, 8.1f, 1);
    run(&a, 6.0f, res);
    CHECK(a.bot[1].state == FFA_ALIVE, "QUILL crouching at the body revives it");
    /* the player is downed while a bot stands, then the bot falls: only then is the run lost */
    init_linked(&a, 4);
    ffa_bot_died(&a, 1, at);
    ffa_bot_died(&a, 2, at);
    CHECK(ffa_player_died(&a, body) == 1, "QUILL is still up: the player is downed");
    CHECK(ffa_bot_died(&a, 3, at) == 0 && ffa_all_lost(&a), "then QUILL falls and the run is lost");
    /* the picker: the nearest living bot, not an unsafe one */
    init_linked(&a, 4);
    place(&a, 1, 10, 0, 0); place(&a, 2, 3, 0, 0); place(&a, 3, 6, 0, 0);
    const float origin[3] = { 0, 0, 0 };
    uint8_t unsafe[3] = { 0, 0, 0 };
    CHECK(ffa_pick_reviver(&a, origin, unsafe) == 1, "KILN is nearest");
    unsafe[1] = 1;
    CHECK(ffa_pick_reviver(&a, origin, unsafe) == 2, "KILN is too hurt: QUILL goes");
    a.bot[2].state = FFA_DEAD; a.bot[1].state = FFA_DOWNED;
    CHECK(ffa_pick_reviver(&a, origin, NULL) == 0, "only the living are picked");
    /* a ghost (ALIVE, no actor) cannot be sent and does not keep the run going */
    init_linked(&a, 4);
    place(&a, 1, 10, 0, 0); place(&a, 2, 3, 0, 0); place(&a, 3, 6, 0, 0);
    a.bot[1].actor = -1;
    CHECK(ffa_pick_reviver(&a, origin, NULL) == 2, "the nearest bot has no actor: the next one is picked");
    CHECK(ffa_alive_bots(&a) == 3 && ffa_standing_bots(&a) == 2, "alive 3, standing 2");
    a.player_state = FFA_DOWNED;
    a.bot[0].actor = a.bot[2].actor = -1;
    CHECK(ffa_all_lost(&a), "the player is down and every living bot is a ghost: lost");
    a.bot[0].actor = 0;
    CHECK(!ffa_all_lost(&a), "one bot with an actor: not lost");
    /* the plan */
    init_linked(&a, 2);
    ffa_bot_view_t in = { .pos = { 12, 0, 0 }, .health_fraction = 1.0f, .fit = 1.0f, .enemy_distance = 1.0e9f, .enemy_near_body = 1.0e9f, .clock = 100.0f };
    ffa_bot_plan_t plan;
    memcpy(a.player_pos, origin, sizeof(origin));
    ffa_bot_decide(&a, 1, &in, -1, &plan);
    CHECK(plan.want == FFA_WANT_FOLLOW && plan.follow_wu == FFA_FOLLOW_NORMAL_WU, "follows at 6 wu by default");
    a.orders[0].follow = FFB_FOLLOW_TIGHT;
    ffa_bot_decide(&a, 1, &in, -1, &plan);
    CHECK(plan.follow_wu == 3.0f, "tight 3 wu");
    a.orders[0].follow = FFB_FOLLOW_FAR;
    ffa_bot_decide(&a, 1, &in, -1, &plan);
    CHECK(plan.follow_wu == 14.0f, "far 14 wu");
    a.orders[0].follow = FFB_FOLLOW_NORMAL; a.orders[0].stance = FFB_STANCE_HOLD;
    ffa_bot_decide(&a, 1, &in, -1, &plan);
    CHECK(plan.want == FFA_WANT_HOLD && plan.goal[0] == 12.0f, "HOLD stays where it is");
    a.orders[0].stance = FFB_STANCE_NORMAL;
    ffa_player_died(&a, body);
    ffa_bot_decide(&a, 1, &in, 0, &plan);
    CHECK(plan.want == FFA_WANT_GO_REVIVE && plan.goal[0] == 5.0f, "the player is down and safe: go to the body");
    in.enemy_near_body = 2.0f;
    a.player_v.downed_left = FFV_DOWNED_SECONDS;
    ffa_bot_decide(&a, 1, &in, 0, &plan);
    CHECK(plan.want == FFA_WANT_FOLLOW, "an enemy at the body: not safe, keep following");
    a.player_v.downed_left = FFV_DOWNED_SECONDS - FFA_REVIVE_FALLBACK_S + 1.0f;   /* downed 11 s */
    ffa_bot_decide(&a, 1, &in, 0, &plan);
    CHECK(plan.want == FFA_WANT_FOLLOW, "11 s down with an enemy at the body: still waits");
    a.player_v.downed_left = FFV_DOWNED_SECONDS - FFA_REVIVE_FALLBACK_S - 1.0f;   /* downed 13 s */
    ffa_bot_decide(&a, 1, &in, 0, &plan);
    CHECK(plan.want == FFA_WANT_GO_REVIVE, "13 s down with an enemy at 2 wu: the fallback sends it");
    in.health_fraction = 0.1f; in.enemy_distance = 2.0f;
    ffa_bot_decide(&a, 1, &in, 0, &plan);
    CHECK(plan.want == FFA_WANT_FOLLOW, "the fallback does not send a bot that is too hurt with an enemy on it");
    in.health_fraction = 1.0f; in.enemy_distance = 1.0e9f;
    a.player_v.downed_left = FFV_DOWNED_SECONDS;
    a.orders[0].revive_first_until = 200.0f;
    ffa_bot_decide(&a, 1, &in, 0, &plan);
    CHECK(plan.want == FFA_WANT_GO_REVIVE, "revive first beats the enemy near the body");
    in.health_fraction = 0.1f; in.enemy_distance = 2.0f;
    ffa_bot_decide(&a, 1, &in, 0, &plan);
    CHECK(plan.want == FFA_WANT_FOLLOW, "too hurt with an enemy on it: no");
    in.health_fraction = 1.0f; in.enemy_distance = 1.0e9f; in.pos[0] = 5.4f; in.pos[1] = 5.0f;
    ffa_bot_decide(&a, 1, &in, 0, &plan);
    CHECK(plan.want == FFA_WANT_REVIVE && plan.crouch, "inside the circle: stop and crouch");
    ffa_bot_decide(&a, 1, &in, -1, &plan);
    CHECK(plan.want == FFA_WANT_FOLLOW, "not the chosen reviver: follows");
    /* the flags */
    CHECK(ffa_players_from_flags(0) == FFA_PLAYERS_DEFAULT && ffa_players_from_flags(1) == FFA_PLAYERS_DEFAULT, "an old file reads the default 2");
    for (unsigned p = 1; p <= 4; p++) {
        const unsigned f = ffa_flags_with_players(1u, p);
        CHECK(ffa_players_from_flags(f) == p && (f & 1u) == 1u, "players %u survive the flags and bit 0 stays", p);
    }
    CHECK(ffa_players_from_flags(ffa_flags_with_players(0, 1)) == 1, "1 player is remembered, not read as the default");
    CHECK(ffa_argb(1) == 0xff4f8cffu && ffa_argb(2) == 0xffe05050u && ffa_argb(3) == 0xfff0f0f0u, "the armour colours match the chat's");
    float rgb[3];
    ffa_rgb(1, rgb);
    CHECK(rgb[2] > rgb[0] && rgb[2] > 0.9f, "REEF is blue");
    {   /* OUTPOST M2 (INDEX VAULT's shaft): a bot whose ADVANCE would cross a no-go cell fights crouched where it stands; the same pick with no cells walks; off the height gate it walks */
        static ffa_t t;
        uint8_t bits[13] = { 0 };   /* a 10 x 10 grid from (4, -5): columns 3..6 set (x 7..11), a band across the way to the enemy */
        for (unsigned j = 0; j < 10; j++)
            for (unsigned i = 3; i <= 6; i++) { const unsigned n = j * 10 + i; bits[n >> 3] |= (uint8_t)(1u << (n & 7u)); }
        const ff_nogo_t g = { 0, 10, 10, { { 0 } }, 40, -50, -10, 20, bits, NULL };
        for (int mode = 0; mode < 3; mode++) {
            memset(&t, 0, sizeof(t));
            ffa_init(&t, 2);
            if (mode) ffa_set_nogo(&t, &g);
            ffa_bot_view_t v;
            memset(&v, 0, sizeof(v));
            v.pos[0] = 1.0f; v.pos[2] = mode == 2 ? 10.0f : 0.0f; v.health_fraction = v.fit = 1.0f;
            v.enemy_pos[0] = 21.0f; v.enemy_distance = 20.0f; v.enemy_near_body = 1e9f;
            for (int i = 0; i < FFA_BOTS; i++) v.enemy_near_bots[i] = 1e9f;
            ffa_bot_plan_t pl;
            ffa_bot_decide(&t, 1, &v, -1, &pl);
            ffa_bot_tactics(&t, 1, &v, DT, &t.tac[0], &pl);
            if (mode == 1) CHECK(pl.want == FFA_WANT_FIGHT && pl.cover_crouch && t.tac[0].phase == FFA_PH_STAND, "M2: the advance over the no-go band is not walked (want %d)", pl.want);
            else CHECK(pl.want == FFA_WANT_ADVANCE, "M2: %s: the advance is walked (want %d)", mode ? "off the height gate" : "no cells", pl.want);
        }
        {   /* a kill volume (8..12, -5..5, -20..-1): a bot whose actor died down it is lost (dead, no downed body), one on the floor beside it is downed as before */
            const ff_nogo_t k = { 1, 10, 10, { { 80, -50, -200, 120, 50, -10 } }, 40, -50, -10, 20, bits, NULL };
            const float down[3] = { 10.0f, 0.0f, -15.0f }, beside[3] = { 2.0f, 0.0f, 0.0f };
            memset(&t, 0, sizeof(t));
            ffa_init(&t, 3);   /* two bots */
            ffa_set_nogo(&t, &k);
            CHECK(ffa_fell_lost(&t, down) && !ffa_fell_lost(&t, beside), "M2: down the shaft is lost, beside it is not");
            ffa_bot_lost(&t, 1, down);
            CHECK(t.bot[0].state == FFA_DEAD, "M2: the bot down the shaft is dead (state %d)", t.bot[0].state);
            CHECK(ffa_bot_died(&t, 2, beside) == 1 && t.bot[1].state == FFA_DOWNED, "M2: the bot beside it is downed");
            ffa_player_lost(&t);
            CHECK(t.player_state == FFA_DEAD, "M2: the player down the shaft is dead for good");
        }
    }
    printf("firefight_allies_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
