/* Host test of #169 S2 (src/mp_bot_style.h, src/mp_bot.h): the 8 B style rows (Scholar's split and edits, her row on Kilo), the pickup styles in the roam goal pick
 * (RUSH, OPPORTUNIST, SOMETIMES), the VULTURE anchor, the dwell at a wander node and the VULTURE's hunt for the taker (#169 S6). Run by tests/test_mp_engine.py. */
#include <stdio.h>
#include <string.h>
#include "mp_bot.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

enum { ZEALOT, ULTRA, RANGER, BRAVO, ECHO, KILO, TANGO, WALKER, TEABAGGER, JUMPER, COWARD, ZERGER, HOG, CLOWN };

static mp_body_t body[MP_MAX_PLAYERS];
static mp_bot_world_t world;
static mp_item_t items[4];

#define GW 12
static mp_nav_node_t nodes[GW * GW];
static mp_nav_link_t links[GW * GW * 4];
static mp_nav_t nav;
static void grid(void) {   /* GW x GW nodes 2 wu apart, 4-neighbour links */
    int nl = 0;
    for (int y = 0; y < GW; y++)
        for (int x = 0; x < GW; x++) {
            const int i = y * GW + x;
            nodes[i].pos[0] = 2.0f * (float)x; nodes[i].pos[1] = 2.0f * (float)y; nodes[i].pos[2] = 0.0f;
            nodes[i].first = (uint16_t)nl; nodes[i].count = 0;
            const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
            for (int k = 0; k < 4; k++) {
                const int nx = x + dx[k], ny = y + dy[k];
                if (nx < 0 || ny < 0 || nx >= GW || ny >= GW) continue;
                links[nl].to = (uint16_t)(ny * GW + nx); links[nl].kind = MP_LINK_WALK; links[nl].cost = 2.0f; nl++; nodes[i].count++;
            }
        }
    nav.nodes = nodes; nav.links = links; nav.node_count = GW * GW; nav.link_count = (uint16_t)nl;
}

static void reset(void) {
    memset(body, 0, sizeof(body)); memset(&world, 0, sizeof(world)); memset(items, 0, sizeof(items));
    body[0].alive = 1;
    world.body = body; world.count = 1; world.item = items;
}
static void item(int i, int kind, float x, float y) {
    items[i].kind = (uint8_t)kind; items[i].present = 1; items[i].value = 40; items[i].wpn = MP_PREF_NONE;   /* no gun kind: pref x1 for every persona */
    items[i].pos[0] = x; items[i].pos[1] = y;
    if (world.item_count <= i) world.item_count = i + 1;
}
static int see_all(void *user, const float a[3], const float b[3]) { (void)user; (void)a; (void)b; return 1; }
static int goal_of(int persona, uint32_t seed) {   /* the roam goal item of a fresh bot of this persona at the origin */
    mp_bot_t b; mp_bot_init(&b, 0, MP_SKILL_NORMAL, seed);
    b.persona = (uint8_t)persona;
    mp_bot_out_t o; memset(&o, 0, sizeof(o));
    mp_bot_roam(&b, &world, &o);
    return b.goal_item;
}

int main(void) {
    /* ---- the rows ---- */
    CHECK(sizeof(mp_bot_style_t) == 8 && MP_STYLE_ROWS == 14 && !mp_bot_style_row(14), "8 B a row, 14 rows");
    {
        const mp_bot_style_t *k = mp_bot_style_row(MP_STYLE_KILO);
        CHECK(MP_STYLE_KILO == KILO && k->pick == MP_PICK_OPPORTUNIST && k->near_wu == 12 && k->band[0] == WPN_RIFLE && k->band[1] == WPN_RIFLE && k->band[2] == WPN_SNIPER &&
              k->switch_t == 40 && k->dwell == 3, "Kilo carries her row: OPPORTUNIST, 12 wu, rifle / rifle / sniper, 40 ticks, 3 s stops");
        static const uint8_t split[14] = { MP_PICK_RUSH, MP_PICK_RUSH, MP_PICK_VULTURE, MP_PICK_OPPORTUNIST, MP_PICK_VULTURE, MP_PICK_OPPORTUNIST, MP_PICK_RUSH,
                                           MP_PICK_SOMETIMES, MP_PICK_OPPORTUNIST, MP_PICK_SOMETIMES, MP_PICK_VULTURE, MP_PICK_RUSH, MP_PICK_OPPORTUNIST, MP_PICK_SOMETIMES };
        int bad = 0, nests = 0;
        for (unsigned i = 0; i < MP_STYLE_ROWS; i++) {
            const mp_bot_style_t *s = mp_bot_style_row(i);
            bad += s->pick != split[i];
            bad += s->switch_t < 40;   /* her profile: no switch under 40 ticks */
            bad += s->band[0] == WPN_SNIPER || s->band[1] == WPN_SNIPER;   /* Scholar: the sniper far only */
            bad += (s->pick == MP_PICK_SOMETIMES) != (s->ignore_pct > 0);
            bad += (s->pick == MP_PICK_OPPORTUNIST) != (s->near_wu > 0);
            nests += s->dwell >= MP_STYLE_NEST_S;
        }
        CHECK(bad == 0, "Scholar's pick split, switch floor 40, sniper far only, ignore % only SOMETIMES, near only OPPORTUNIST");
        CHECK(nests == 2 && mp_bot_style_row(RANGER)->dwell >= MP_STYLE_NEST_S && mp_bot_style_row(COWARD)->dwell >= MP_STYLE_NEST_S, "the two camper rows crouch on a nest");
        CHECK(mp_bot_style_row(ULTRA)->band[0] == WPN_PISTOL && mp_bot_style_row(TANGO)->band[2] == WPN_PISTOL, "Scholar: Ultra close pistol, Tango far pistol");
        CHECK(mp_bot_style_row(WALKER)->ignore_pct == 35 && mp_bot_style_row(JUMPER)->ignore_pct == 50 && mp_bot_style_row(CLOWN)->ignore_pct == 50, "Scholar's ignore %");
    }

    /* ---- OPPORTUNIST: a gun only within near_wu, power within twice that ---- */
    reset();
    item(0, MP_ITEM_WEAPON, 9.0f, 0.0f);
    CHECK(goal_of(BRAVO, 1) == -1 && goal_of(KILO, 1) == 0, "Bravo (8 wu) leaves a gun 9 wu off, Kilo (12 wu) goes");
    items[0].kind = MP_ITEM_POWER; items[0].pos[0] = 20.0f;
    CHECK(goal_of(BRAVO, 1) == -1 && goal_of(KILO, 1) == 0 && goal_of(ECHO, 1) == 0, "power 20 wu off: Bravo no (16), Kilo yes (24), a VULTURE has no near cap");
    item(1, MP_ITEM_HEALTH, 30.0f, 0.0f);
    items[0].present = 0;
    CHECK(goal_of(BRAVO, 1) == 1, "the cap is for guns: health far off is still wanted");

    /* ---- RUSH: power x2 and from across the map ---- */
    reset();
    item(0, MP_ITEM_POWER, 30.0f, 0.0f);
    item(1, MP_ITEM_WEAPON, 5.0f, 0.0f);
    CHECK(goal_of(ZEALOT, 1) == 0 && goal_of(ZERGER, 1) == 0, "a RUSH row runs 30 wu to the power before a gun 5 wu off");
    CHECK(goal_of(ECHO, 1) == 1 && goal_of(TEABAGGER, 1) == 1, "the others take the near gun");
    {   /* a RUSH row goes early to a power item, as a power_timer persona (Zerger has no power_timer) */
        items[1].present = 0;
        items[0].present = 0; items[0].respawn_tick = 100;
        world.tick = 100 - MP_BOT_POWER_EARLY_TICKS / 2;
        CHECK(mp_bot_persona_row(ZERGER)->power_timer == 0 && goal_of(ZERGER, 1) == 0 && goal_of(WALKER, 1) == -1, "Zerger waits at a power spot about to refill, Walker does not");
        world.tick = 0;
    }

    /* ---- #169 S4: the sniper is a goal only for a persona that prefers it (Tango / Valkyrie: rocket, sniper) ---- */
    reset();
    item(0, MP_ITEM_POWER, 10.0f, 0.0f);
    items[0].wpn = WPN_SNIPER;
    CHECK(goal_of(TANGO, 1) == 0, "Tango walks to the sniper");
    CHECK(goal_of(ZEALOT, 1) == -1 && goal_of(RANGER, 1) == -1 && goal_of(KILO, 1) == -1, "nobody else wants it");
    items[0].kind = MP_ITEM_AMMO; items[0].value = 0;
    CHECK(goal_of(ZEALOT, 1) == -1, "sniper ammo: wanted only when low on a carried sniper (as any ammo)");

    /* ---- SOMETIMES: ignore_pct of the guns lie until the spot refills ---- */
    reset();
    item(0, MP_ITEM_WEAPON, 5.0f, 0.0f);
    {
        int clown = 0, walker = 0, kilo = 0;
        for (uint32_t s = 1; s <= 400; s++) { const uint32_t h = s * 2654435761u; clown += goal_of(CLOWN, h) < 0; walker += goal_of(WALKER, h) < 0; kilo += goal_of(KILO, h) < 0; }   /* spread seeds (a small xorshift seed starts small) */
        CHECK(clown > 160 && clown < 240, "Clown leaves about 50 % of the guns");
        CHECK(walker > 100 && walker < 180, "Walker about 35 %");
        CHECK(kilo == 0, "no roll for the other rows");
        mp_bot_t b;
        int seed = 1;
        for (;; seed++) {   /* a clown that leaves it */
            mp_bot_init(&b, 0, MP_SKILL_NORMAL, (uint32_t)seed); b.persona = CLOWN;
            mp_bot_out_t o; memset(&o, 0, sizeof(o));
            mp_bot_roam(&b, &world, &o);
            if (b.goal_item < 0) break;
        }
        int again = 0;
        for (int k = 0; k < 50; k++) { mp_bot_out_t o; memset(&o, 0, sizeof(o)); mp_bot_roam(&b, &world, &o); again += b.goal_item >= 0; }
        CHECK(again == 0, "one roll a refill: the gun it left stays left");
        int back = 0;
        for (int k = 0; k < 50 && !back; k++) { mp_bots_item_refill(&b, 1, 0); mp_bot_out_t o; memset(&o, 0, sizeof(o)); b.goal_item = -1; mp_bot_roam(&b, &world, &o); back = b.goal_item == 0; }
        CHECK(back, "the spot refilled: a new roll, it may go");
    }

    /* ---- VULTURE: the anchor 4..12 wu off the power spot ---- */
    reset(); grid();
    world.nav = &nav;
    item(0, MP_ITEM_POWER, 10.0f, 10.0f);
    {
        mp_bot_t b; mp_bot_init(&b, 0, MP_SKILL_NORMAL, 3);
        b.persona = ECHO;
        mp_bot_set_anchor(&b, &world);
        const float *a = nodes[b.anchor].pos, d = shz_sqrtf((a[0] - 10.0f) * (a[0] - 10.0f) + (a[1] - 10.0f) * (a[1] - 10.0f));
        CHECK(b.anchor >= 0 && d >= MP_BOT_VULTURE_NEAR_WU && d <= MP_BOT_VULTURE_FAR_WU, "Echo watches the power from 4..12 wu");
        b.persona = BRAVO;
        mp_bot_set_anchor(&b, &world);
        CHECK(b.anchor == 0, "a non-VULTURE row keeps its spawn node");
        items[0].pos[0] = 200.0f;   /* past twice its roam (35 wu) */
        b.persona = ECHO;
        mp_bot_set_anchor(&b, &world);
        CHECK(b.anchor == 0, "no power spot near: the spawn node");
    }

    /* ---- dwell: it stands at the wander node it reached, dwell s plus up to 1 s; a nest crouched ---- */
    reset(); grid();
    world.nav = &nav;
    {
        const int rows[3] = { KILO, RANGER, BRAVO };
        for (int r = 0; r < 3; r++) {
            mp_bot_t b; mp_bot_init(&b, 0, MP_SKILL_NORMAL, 9);
            b.persona = (uint8_t)rows[r];
            b.anchor = -1;
            body[0].pos[0] = 4.0f; body[0].pos[1] = 4.0f;
            b.goal_node = 2 * GW + 2; b.goal_pos[0] = 4.0f; b.goal_pos[1] = 4.0f; b.goal_pos[2] = 0.0f;   /* reached: the route done, standing on it */
            b.route_i = b.route_n = 0; b.need_route = b.route_more = 0;
            int held = 0, crouched = 0;
            mp_bot_out_t o;
            for (world.tick = 10; world.tick < 10 + 25 * 30; world.tick++) {
                memset(&o, 0, sizeof(o));
                mp_bot_roam(&b, &world, &o);
                if (o.move) break;
                held++; crouched += o.crouch;
            }
            const int dwell = mp_bot_style_row((unsigned)rows[r])->dwell * 30;
            if (rows[r] == BRAVO) CHECK(held == 0, "Bravo (dwell 0) walks on at once");
            else CHECK(held >= dwell && held <= dwell + 30, rows[r] == KILO ? "Kilo stops 3-4 s" : "Ranger sits 20-21 s");
            CHECK(rows[r] == RANGER ? crouched == held : crouched == 0, "only the nest is crouched");
            CHECK(rows[r] == BRAVO || b.dwell_until == 0, "the stop ends: the next node, dwell cleared");
        }
        world.tick = 0;
    }

    /* ---- #169 S6: the watched power item goes, the enemy on the spot is hunted first for 10 s ---- */
    {
        mp_bot_self_t self; memset(&self, 0, sizeof(self));
        self.facing[0] = 0.7071f; self.facing[1] = 0.7071f; self.health = self.shield = 1.0f;
        for (int k = 0; k < 7; k++) {
            reset(); grid();
            world.nav = &nav; world.los = see_all; world.count = 3;
            item(0, MP_ITEM_POWER, 10.0f, 10.0f);
            body[0].team = 0;
            body[1].alive = 1; body[1].team = k == 2 ? 0 : 1; body[1].pos[0] = 10.5f; body[1].pos[1] = 10.0f;   /* on the spot (k 2: a mate) */
            body[2].alive = 1; body[2].team = 2; body[2].pos[0] = 3.0f; body[2].pos[1] = 2.0f;                   /* a nearer enemy */
            if (k == 3) body[1].pos[0] = 14.0f;   /* 4 wu off the spot: not the taker */
            mp_bot_t b; mp_bot_init(&b, 0, MP_SKILL_NORMAL, 5);
            b.persona = k == 1 ? BRAVO : ECHO;
            mp_bot_set_anchor(&b, &world);
            CHECK((k == 1) == (b.watch_item < 0) && (k == 1 || b.watch_present == 1), "a VULTURE watches the power spot, a BRAVO none");
            world.tick = 100;
            mp_bot_steal(&b, &world);
            CHECK(b.steal == MP_NONE, "nothing went: no hunt");
            items[0].present = 0; world.tick = 101;
            mp_bot_steal(&b, &world);
            if (k >= 1 && k <= 3) { CHECK(b.steal == MP_NONE && b.target == MP_NONE, k == 1 ? "BRAVO: no hunt" : k == 2 ? "a mate took it: no hunt" : "nobody within 3 wu: no hunt"); continue; }
            CHECK(b.steal == 1 && b.target == 1 && b.steal_until == 101 + MP_BOT_STEAL_TICKS && b.react_tick == INT32_MAX, "the taker: target, known, not seen yet");
            int rays = 4;
            world.tick = 102; mp_bot_steal(&b, &world); mp_bot_sense(&b, &world, &self, &rays);
            CHECK(b.target == 1 && b.target_eyes, "the taker over the nearer enemy");
            if (k == 0) {
                world.tick = 101 + MP_BOT_STEAL_TICKS; mp_bot_steal(&b, &world);
                CHECK(b.steal == MP_NONE, "10 s: the hunt ends");
            } else if (k == 4) {
                body[1].alive = 0; world.tick = 103; mp_bot_steal(&b, &world);
                CHECK(b.steal == MP_NONE, "the taker died: the hunt ends");
            } else if (k == 5) {
                body[0].alive = 0; mp_bot_out_t o; world.tick = 103; mp_bot_think(&b, &world, &self, &rays, &o);
                CHECK(b.steal == MP_NONE, "the bot died: the hunt ends");
            } else {
                items[0].present = 1; world.tick = 103; mp_bot_steal(&b, &world);
                items[0].present = 0; body[2].pos[0] = 10.0f; body[2].pos[1] = 11.0f; body[1].pos[0] = 13.5f; world.tick = 104; mp_bot_steal(&b, &world);
                CHECK(b.steal == 2 && b.target == 2, "refilled and taken again: the new taker");
            }
        }
        world.tick = 0;
    }

    printf("mp_bot_style: %d failures\n", failures);
    return failures != 0;
}
