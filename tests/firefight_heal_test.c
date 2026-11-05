/* The bots and the packs (src/firefight_heal.h) and the seat plan's heal exit (src/firefight_hog.h): thresholds, point blank, calm / nearer / critical, the detour cap, the leash,
 * the commitment (hysteresis) and its time cap, the cooldowns, the seat rules (stopped, calm, near), and the get-out / board-again cycle. */
#include <stdio.h>
#include <string.h>
#include "firefight_hog.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static ffhl_bot_t bot(float health, float shield, float enemy_d) {
    ffhl_bot_t b;
    memset(&b, 0, sizeof(b));
    b.max_body = 75.0f; b.max_shield = 75.0f; b.health = health; b.shield = shield; b.enemy_d = enemy_d;
    return b;
}
static ffhl_pack_t pack(float x, float y, unsigned kind) { ffhl_pack_t p; memset(&p, 0, sizeof(p)); p.pos[0] = x; p.pos[1] = y; p.kind = (uint8_t)kind; p.live = 1; return p; }

int main(void) {
    const float player[3] = { 0, 0, 0 }, leash = 20.0f, dt = 1.0f / 30.0f;
    ffhl_t s;
    {   /* thresholds: health under 80 % wants a health pack, shield under 50 % a shield pack */
        ffhl_pack_t p[2] = { pack(5, 0, FFHL_PACK_HEALTH), pack(-5, 0, FFHL_PACK_SHIELD) };
        ffhl_bot_t b = bot(75, 75, 1e9f);
        ffhl_init(&s); CHECK(ffhl_foot(&s, &b, p, 2, player, leash, 1, dt) == -1, "full: no pack");
        b = bot(59, 75, 1e9f); ffhl_init(&s); CHECK(ffhl_foot(&s, &b, p, 2, player, leash, 1, dt) == 0, "health 79 %%: the health pack");
        b = bot(75, 30, 1e9f); ffhl_init(&s); CHECK(ffhl_foot(&s, &b, p, 2, player, leash, 1, dt) == 1, "shield 40 %%: the shield pack");
        b = bot(61, 75, 1e9f); ffhl_init(&s); CHECK(ffhl_foot(&s, &b, p, 2, player, leash, 1, dt) == -1, "health 81 %%: none");
        b = bot(59, 75, 1e9f); b.max_shield = 0; b.shield = 0; ffhl_init(&s); CHECK(ffhl_foot(&s, &b, p, 2, player, leash, 1, dt) == 0, "no shield at all: never a shield pack");
    }
    {   /* the fight: point blank never; calm, nearer than the enemy, or critical goes */
        ffhl_pack_t p[1] = { pack(6, 0, FFHL_PACK_HEALTH) };
        ffhl_bot_t b = bot(50, 30, 4.0f); ffhl_init(&s); CHECK(ffhl_foot(&s, &b, p, 1, player, leash, 1, dt) == -1, "enemy at point blank: keeps fighting");
        b = bot(50, 30, 10.0f); ffhl_init(&s); CHECK(ffhl_foot(&s, &b, p, 1, player, leash, 1, dt) == 0, "pack 6 wu, enemy 10 wu: the pack is nearer: goes");
        b = bot(50, 30, 7.0f); ffhl_init(&s); CHECK(ffhl_foot(&s, &b, p, 1, player, leash, 1, dt) == -1, "pack 6 wu, enemy 7 wu, not critical: stays");
        b = bot(30, 10, 7.0f); ffhl_init(&s); CHECK(ffhl_foot(&s, &b, p, 1, player, leash, 1, dt) == 0, "critical (27 %%): goes unless point blank");
    }
    {   /* the detour cap and the leash */
        ffhl_pack_t far = pack(16, 0, FFHL_PACK_HEALTH), off = pack(0, 21, FFHL_PACK_HEALTH);
        ffhl_bot_t b = bot(50, 75, 1e9f);
        ffhl_init(&s); CHECK(ffhl_foot(&s, &b, &far, 1, player, 40.0f, 1, dt) == -1, "past the detour cap");
        ffhl_init(&s); CHECK(ffhl_foot(&s, &b, &off, 1, player, leash, 1, dt) == -1, "past the player's leash");
        b.pos[1] = 10.0f;
        ffhl_init(&s); CHECK(ffhl_foot(&s, &b, &off, 1, player, 25.0f, 1, dt) == 0, "inside both");
    }
    {   /* hysteresis: committed, it goes on when the enemy comes nearer (not point blank); ends when taken; gives up at the time cap, then cools down */
        ffhl_pack_t p[1] = { pack(6, 0, FFHL_PACK_HEALTH) };
        ffhl_bot_t b = bot(50, 75, 1e9f);
        ffhl_init(&s);
        CHECK(ffhl_foot(&s, &b, p, 1, player, leash, 1, dt) == 0, "starts");
        b.enemy_d = 7.0f;
        CHECK(ffhl_foot(&s, &b, p, 1, player, leash, 1, dt) == 0, "an enemy at 7 wu: still committed");
        p[0].live = 0;
        CHECK(ffhl_foot(&s, &b, p, 1, player, leash, 1, dt) == -1 && s.pack == -1 && s.cool <= 0.0f, "taken by someone: done, no cooldown");
        p[0].live = 1; b.enemy_d = 1e9f;
        ffhl_init(&s);
        CHECK(ffhl_foot(&s, &b, p, 1, player, leash, 1, dt) == 0, "again");
        int frames = 0;
        while (ffhl_foot(&s, &b, p, 1, player, leash, 1, dt) == 0 && frames < 1000) frames++;
        CHECK(frames >= (int)(FFHL_MAX_S * 30.0f) - 2 && frames <= (int)(FFHL_MAX_S * 30.0f) + 2, "gives up after %d frames", frames);
        CHECK(s.cool > 0.0f && ffhl_foot(&s, &b, p, 1, player, leash, 1, dt) == -1, "cooling down");
        for (int f = 0; f < (int)(FFHL_COOL_S * 30.0f) + 2; f++) (void)ffhl_foot(&s, &b, p, 1, player, leash, 1, 0.0f), s.cool -= dt;
        CHECK(ffhl_foot(&s, &b, p, 1, player, leash, 1, dt) == 0, "after the cooldown it may go again");
        ffhl_init(&s); (void)ffhl_foot(&s, &b, p, 1, player, leash, 1, dt);
        b.enemy_d = 3.0f;
        CHECK(ffhl_foot(&s, &b, p, 1, player, leash, 1, dt) == -1 && s.cool > 0.0f, "point blank during the walk: gives up");
        b.enemy_d = 1e9f; b.health = 75.0f;
        ffhl_init(&s); p[0].live = 1;
        CHECK(ffhl_foot(&s, &b, p, 1, player, leash, 1, dt) == -1, "healed: none");
    }
    {   /* in a seat: hurt under half, stopped, calm, a pack within the detour of the vehicle */
        const float veh[3] = { 0, 0, 0 };
        ffhl_pack_t p[1] = { pack(8, 0, FFHL_PACK_HEALTH) };
        ffhl_bot_t b = bot(30, 20, 1e9f);   /* 33 % */
        ffhl_init(&s); CHECK(ffhl_seat(&s, &b, p, 1, veh, 0.2f, 1, 0.5f) == 1 && s.from_seat && s.pack == 0, "stopped and calm: gets out");
        ffhl_init(&s); CHECK(ffhl_seat(&s, &b, p, 1, veh, 6.0f, 1, 0.5f) == 0, "moving: keeps the seat");
        b.enemy_d = 11.0f; ffhl_init(&s); CHECK(ffhl_seat(&s, &b, p, 1, veh, 0.0f, 1, 0.5f) == 0, "an enemy at 11 wu: keeps the seat (no exit mid-combat)");
        b = bot(60, 30, 1e9f); ffhl_init(&s); CHECK(ffhl_seat(&s, &b, p, 1, veh, 0.0f, 1, 0.5f) == 0, "60 %% fit: keeps the seat");
        ffhl_pack_t far = pack(11, 0, FFHL_PACK_HEALTH);
        b = bot(30, 20, 1e9f); ffhl_init(&s); CHECK(ffhl_seat(&s, &b, &far, 1, veh, 0.0f, 1, 0.5f) == 0, "a pack past the detour: keeps the seat");
        /* out, walks (foot rule, committed even off the leash), takes it, then may board */
        ffhl_init(&s);
        CHECK(ffhl_seat(&s, &b, p, 1, veh, 0.0f, 1, 0.5f) == 1, "out");
        CHECK(ffhl_seat(&s, &b, p, 1, veh, 3.0f, 1, 0.5f) == 1, "still out while leaving (hysteresis, the vehicle may move)");
        const float far_player[3] = { 100, 0, 0 };
        b.enemy_d = 8.0f;
        CHECK(ffhl_foot(&s, &b, p, 1, far_player, leash, 1, dt) == 0, "on foot: walks to the pack it got out for, whatever the leash");
        p[0].live = 0;
        CHECK(ffhl_foot(&s, &b, p, 1, far_player, leash, 1, dt) == -1 && !s.from_seat && s.seat_cool <= 0.0f, "taken: done, free to board, no seat cooldown");
        /* a walk out of a seat given up blocks the next exit for a while */
        p[0].live = 1; b.enemy_d = 1e9f;
        ffhl_init(&s); (void)ffhl_seat(&s, &b, p, 1, veh, 0.0f, 1, 0.5f);
        int ticks = 0;
        while (ffhl_foot(&s, &b, p, 1, player, leash, 1, dt) == 0 && ticks < 2000) ticks++;
        CHECK(s.seat_cool > 0.0f && ffhl_seat(&s, &b, p, 1, veh, 0.0f, 1, 0.5f) == 0, "given up: no exit during the seat cooldown");
        /* an exit that never happens (the seat would not let it out) times out too */
        ffhl_init(&s); (void)ffhl_seat(&s, &b, p, 1, veh, 0.0f, 1, 0.5f);
        int checks = 0;
        while (ffhl_seat(&s, &b, p, 1, veh, 0.0f, 1, 0.5f) == 1 && checks < 100) checks++;
        CHECK(checks <= (int)(FFHL_SEAT_MAX_S / 0.5f) + 1 && s.seat_cool > 0.0f, "a stuck exit gives up after %d checks", checks);
    }
    {   /* the seat plan: a heal bot gets out of any seat and is not boarded; done, it boards again (the player rides) */
        ffh_in_t in; memset(&in, 0, sizeof(in));
        in.player_role = FFH_ROLE_DRIVER; in.usable = 1; in.has[FFH_ROLE_DRIVER] = in.has[FFH_ROLE_GUNNER] = in.has[FFH_ROLE_PASSENGER] = 1;
        ffh_bot_t bots[FFA_BOTS]; memset(bots, 0, sizeof(bots));
        for (unsigned i = 0; i < FFA_BOTS; i++) { bots[i].alive = 1; bots[i].role = -1; bots[i].dist = 30.0f; bots[i].drive_pref = FFB_PREF_IF_NOBODY; }
        bots[0].role = FFH_ROLE_GUNNER; bots[0].dist = 1.0f; bots[0].heal = 1;
        ffh_out_t out;
        ffh_assign(&in, bots, &out);
        CHECK(out.bot[0].act == FFH_EXIT, "the gunner gets out for a pack");
        bots[0].role = -1; bots[0].dist = 6.0f;
        ffh_assign(&in, bots, &out);
        CHECK(out.bot[0].act != FFH_BOARD, "walking to the pack: not boarded");
        bots[0].heal = 0;
        ffh_assign(&in, bots, &out);
        CHECK(out.bot[0].act == FFH_BOARD && out.bot[0].role == FFH_ROLE_GUNNER, "done: boards its seat again");
        bots[1].role = FFH_ROLE_PASSENGER; bots[1].heal = 1; bots[1].dist = 1.0f; bots[0].heal = 0;
        ffh_assign(&in, bots, &out);
        CHECK(out.bot[1].act == FFH_EXIT, "the passenger too");
    }
    {   /* v2 (lead review): a HOLD order or a revive. A HOLD bot never leaves its seat; a revive plan never starts a walk; a walk under way that cannot steer ends at once, no cooldown,
         * and a bot out of a seat for it is free to board again at once */
        const float veh[3] = { 0, 0, 0 };
        ffhl_pack_t p[1] = { pack(8, 0, FFHL_PACK_HEALTH) };
        ffhl_bot_t b = bot(30, 20, 1e9f);
        ffhl_init(&s);
        CHECK(ffhl_seat(&s, &b, p, 1, veh, 0.0f, 0, 0.5f) == 0 && !s.from_seat && s.pack == -1, "HOLD: keeps its seat");
        for (int k = 0; k < 40; k++) CHECK(ffhl_seat(&s, &b, p, 1, veh, 0.0f, 0, 0.5f) == 0, "HOLD: still seated at check %d", k);
        ffhl_init(&s);
        CHECK(ffhl_seat(&s, &b, p, 1, veh, 0.0f, 1, 0.5f) == 1, "out for the pack");
        CHECK(ffhl_seat(&s, &b, p, 1, veh, 0.0f, 0, 0.5f) == 0 && !s.from_seat && s.seat_cool <= 0.0f, "then ordered to HOLD (or chosen to revive): the exit is dropped, no cooldown");
        ffhl_pack_t q[1] = { pack(6, 0, FFHL_PACK_HEALTH) };
        ffhl_bot_t f = bot(50, 75, 1e9f);
        ffhl_init(&s);
        CHECK(ffhl_foot(&s, &f, q, 1, player, leash, 0, dt) == -1 && s.pack == -1, "a revive plan never starts a walk");
        CHECK(s.cool <= 0.0f, "and burns no cooldown");
        ffhl_init(&s);
        CHECK(ffhl_foot(&s, &f, q, 1, player, leash, 1, dt) == 0, "a walk starts");
        CHECK(ffhl_foot(&s, &f, q, 1, player, leash, 0, dt) == -1 && s.pack == -1 && s.cool <= 0.0f, "a HOLD order mid-walk ends it at once, no cooldown");
        CHECK(ffhl_foot(&s, &f, q, 1, player, leash, 1, dt) == 0, "free to go again when the plan allows");
        /* out of a seat, then on foot a plan that cannot steer: the walk ends and the seat plan boards it again */
        ffhl_init(&s);
        CHECK(ffhl_seat(&s, &b, p, 1, veh, 0.0f, 1, 0.5f) == 1 && s.from_seat, "out of the seat");
        CHECK(ffhl_foot(&s, &b, p, 1, player, leash, 0, dt) == -1 && !s.from_seat && s.seat_cool <= 0.0f, "cannot steer: ends at once");
        ffh_in_t in; memset(&in, 0, sizeof(in));
        in.player_role = FFH_ROLE_DRIVER; in.usable = 1; in.has[FFH_ROLE_DRIVER] = in.has[FFH_ROLE_GUNNER] = in.has[FFH_ROLE_PASSENGER] = 1;
        ffh_bot_t bots[FFA_BOTS]; memset(bots, 0, sizeof(bots));
        for (unsigned i = 0; i < FFA_BOTS; i++) { bots[i].alive = 1; bots[i].role = -1; bots[i].dist = 30.0f; bots[i].drive_pref = FFB_PREF_IF_NOBODY; }
        bots[0].dist = 2.0f; bots[0].heal = s.from_seat;   /* level.c: o->heal = from_seat on foot */
        ffh_out_t out;
        ffh_assign(&in, bots, &out);
        CHECK(out.bot[0].act == FFH_BOARD, "re-boards at the next seat check");
    }
    {   /* F-OUTPOST-BOT-LOOT: a bot low on grenades walks to a drop of its own type; never the other type, never when stocked, never out of a seat */
        ffhl_pack_t p[2] = { pack(5, 0, FFHL_PACK_GRENADE + 1u), pack(-5, 0, FFHL_PACK_GRENADE + 0u) };
        ffhl_bot_t b = bot(75, 75, 1e9f); b.grenade_type = 0; b.grenades = 1;
        ffhl_init(&s); CHECK(ffhl_foot(&s, &b, p, 2, player, leash, 1, dt) == 1, "1 frag: the frag drop (the plasma one is skipped)");
        b.grenades = FFHL_GREN_WANT; ffhl_init(&s); CHECK(ffhl_foot(&s, &b, p, 2, player, leash, 1, dt) == -1, "stocked: none");
        b.grenades = 0; b.grenade_type = 0xffu; ffhl_init(&s); CHECK(ffhl_foot(&s, &b, p, 2, player, leash, 1, dt) == -1, "no grenade type: none");
        b.grenade_type = 0; b.grenades = 0; b.enemy_d = 3.0f; ffhl_init(&s); CHECK(ffhl_foot(&s, &b, p, 2, player, leash, 1, dt) == -1, "enemy at point blank: keeps fighting");
        b.enemy_d = 1e9f; b.health = 20.0f; b.shield = 0.0f;   /* fit 13 %: it would leave for a health pack */
        ffhl_init(&s); CHECK(ffhl_seat(&s, &b, p, 2, player, 0.0f, 1, dt) == 0, "a hurt bot in a seat still does not leave it for a grenade drop");
    }
    printf(fails ? "firefight_heal_test: %d FAILED\n" : "firefight_heal_test: ok\n", fails);
    return fails != 0;
}
