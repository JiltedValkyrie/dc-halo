/* Host test of the bot quirks in src/mp_bot.h (F-MP-BOT-QUIRKS, docs/archive/multiplayer/MP_BOT_QUIRKS_DESIGN.md): teabag, walk, hop and jitter, zerg, coward hold,
 * clown notice and blind, the 18 B row, a seven bot match. Run by tests/test_mp_engine.py. */
#include <stdio.h>
#include <string.h>
#include "mp_bot.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

enum { WALKER = 7, TEABAGGER, JUMPER, COWARD, ZERGER, HOG, CLOWN };   /* row indices of the quirk personas */

static mp_body_t body[MP_MAX_PLAYERS];
static mp_bot_world_t world;
static mp_bot_self_t self;

static int los(void *user, const float a[3], const float b[3]) { (void)user; (void)a; (void)b; return 1; }

static void reset(int count) {
    memset(body, 0, sizeof(body));
    for (int i = 0; i < count; i++) { body[i].team = (int8_t)i; body[i].alive = 1; }
    memset(&world, 0, sizeof(world));
    world.body = body; world.count = count;
    world.radar_range = 25.0f; world.radar_speed2 = 0.25f;
    world.los = los;
    memset(&self, 0, sizeof(self));
    self.facing[0] = 1.0f; self.health = 1.0f; self.shield = 1.0f; self.range = 40.0f; self.fight = 12.0f;
}

static void think(mp_bot_t *b, mp_bot_out_t *o) {
    int rays = 8;
    mp_bot_think(b, &world, &self, &rays, o);
}

/* the level's part, a walk of up to 0.3 wu a tick toward move_to, and the look at the aim point */
static void walk(const mp_bot_out_t *o, float pos[3]) {
    if (o->aim) {
        shz_vec3_t d = shz_vec3_normalize_safe(shz_vec3_sub(mp_bot_v(o->aim_at), mp_bot_eye(pos)));
        self.facing[0] = d.x; self.facing[1] = d.y; self.facing[2] = d.z;
    }
    if (!o->move) return;
    const float dx = o->move_to[0] - pos[0], dy = o->move_to[1] - pos[1], len = shz_sqrtf(dx * dx + dy * dy);
    if (len < 0.01f) return;
    const float k = (len < 0.3f ? len : 0.3f) / len;
    pos[0] += dx * k; pos[1] += dy * k;
}

/* Bot 0 (persona p) kills at tick 100 a player whose corpse lies at (corpse, 0); returns the crouch pairs it made over 400 ticks. enemy: a living enemy in view. */
static int teabag_pairs(int p, float corpse, int enemy, int carry, int *last_tick) {
    reset(2);
    body[1].alive = (uint8_t)enemy;
    body[1].pos[0] = 12.0f;
    self.carry = (uint8_t)carry;
    mp_bot_t b; mp_bot_init(&b, 0, MP_SKILL_NORMAL, 7);
    b.persona = (uint8_t)p;
    const float victim[3] = { corpse, 0.0f, 0.0f };
    int pairs = 0, prev = 0;
    mp_bot_out_t o;
    for (world.tick = 100; world.tick < 500; world.tick++) {
        if (world.tick == 100) mp_bot_killed(&b, body[0].pos, victim, world.tick);
        think(&b, &o);
        walk(&o, body[0].pos);
        if (o.crouch && !prev) { pairs++; if (last_tick) *last_tick = world.tick; }
        prev = o.crouch;
    }
    return pairs;
}

int main(void) {
    /* ---- the row ---- */
    CHECK(sizeof(mp_bot_persona_t) == 18 && MP_PERSONA_COUNT == 14, "an 18 B row, 14 rows");
    CHECK(mp_bot_persona_row(CLOWN) && !mp_bot_persona_row(14), "row 14 (index 13) is the last");
    {   /* neutral personas and none: no quirk */
        mp_bot_t b; mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        CHECK(mp_bot_speed_pct(&b) == 100 && mp_bot_react(&b) == 15 && !mp_bot_q(&b, MP_Q_CHARGE), "no persona: run speed, the skill's react ticks");
    }

    /* ---- teabag: a safe teabagger finishes 3..5 pairs; nobody else does ---- */
    {
        int last = 0;
        const int n = teabag_pairs(TEABAGGER, 3.0f, 0, 0, &last);
        CHECK(n >= 3 && n <= 5, "a teabagger over a nearby corpse makes 3..5 pairs");
        CHECK(last - 100 <= MP_BOT_TEABAG_GIVEUP_TICKS, "... inside the give-up time");
    }
    CHECK(teabag_pairs(TEABAGGER, 30.0f, 0, 0, NULL) == 0, "a corpse 30 wu away: no walk to it");
    CHECK(teabag_pairs(TEABAGGER, 3.0f, 1, 0, NULL) == 0, "an enemy in view: the safe gate says no");
    CHECK(teabag_pairs(TEABAGGER, 3.0f, 0, 1, NULL) == 0, "carrying the flag or ball: no teabag");
    for (int p = 0; p < 7; p++) CHECK(teabag_pairs(p, 3.0f, 0, 0, NULL) == 0, "the first seven personas never teabag");
    CHECK(teabag_pairs(MP_PERSONA_NONE, 3.0f, 0, 0, NULL) == 0, "no persona: no teabag");
    for (int p = WALKER; p <= HOG; p++) if (p != TEABAGGER) CHECK(teabag_pairs(p, 3.0f, 0, 0, NULL) == 0, "only the teabagger and the clown teabag");
    {
        const int n = teabag_pairs(CLOWN, 3.0f, 1, 1, NULL);
        CHECK(n >= 3 && n <= 5, "the clown teabags with an enemy in view and the flag in hand");
        CHECK(teabag_pairs(CLOWN, 3.0f, 0, 0, NULL) >= 3, "... and when safe");
    }
    {   /* the cooldown: a second kill 100 ticks later is ignored, one 700 ticks later starts again */
        reset(2); body[1].alive = 0;
        mp_bot_t b; mp_bot_init(&b, 0, MP_SKILL_NORMAL, 7); b.persona = TEABAGGER;
        const float victim[3] = { 2.0f, 0.0f, 0.0f };
        mp_bot_out_t o;
        int pairs = 0, prev = 0;
        for (world.tick = 100; world.tick < 1000; world.tick++) {
            if (world.tick == 100 || world.tick == 200 || world.tick == 800) mp_bot_killed(&b, body[0].pos, victim, world.tick);
            think(&b, &o); walk(&o, body[0].pos);
            if (o.crouch && !prev) pairs++;
            prev = o.crouch;
        }
        CHECK(pairs >= 6 && pairs <= 10, "kills at 100, 200, 800: the middle one is inside the cooldown, so two sequences (6..10 pairs)");
    }
    {   /* a death ends a sequence */
        reset(2); body[1].alive = 0;
        mp_bot_t b; mp_bot_init(&b, 0, MP_SKILL_NORMAL, 7); b.persona = TEABAGGER;
        const float victim[3] = { 2.0f, 0.0f, 0.0f };
        mp_bot_out_t o;
        world.tick = 100; mp_bot_killed(&b, body[0].pos, victim, 100);
        CHECK(b.tb_n >= 3, "a sequence is set");
        body[0].alive = 0; world.tick = 101; think(&b, &o);
        CHECK(b.tb_n == 0, "the bot's death clears it");
    }

    /* ---- walk ---- */
    {
        reset(2); body[1].alive = 0;
        mp_bot_t b; mp_bot_init(&b, 0, MP_SKILL_NORMAL, 3); b.persona = WALKER;
        CHECK(mp_bot_speed_pct(&b) == 55, "a walker strolls without a target");
        reset(2); body[1].pos[0] = 15.0f;
        mp_bot_out_t o; for (world.tick = 1; world.tick < 40; world.tick++) { think(&b, &o); walk(&o, body[0].pos); }
        CHECK(b.target == 1 && mp_bot_speed_pct(&b) == 100, "... and runs with one");
    }

    /* ---- notice: the clown is slow, the skill still sets the base ---- */
    {
        mp_bot_t c, n; mp_bot_init(&c, 0, MP_SKILL_NORMAL, 1); mp_bot_init(&n, 0, MP_SKILL_NORMAL, 1);
        c.persona = CLOWN; n.persona = 0;
        CHECK(mp_bot_react(&c) == 15 * 250 / 100 && mp_bot_react(&n) == 15, "the clown notices after 2.5 x the react ticks");
        mp_bot_t l, e; mp_bot_init(&l, 0, MP_SKILL_LEGENDARY, 1); mp_bot_init(&e, 0, MP_SKILL_EASY, 1);
        l.persona = CLOWN; e.persona = 0;
        CHECK(mp_bot_react(&l) < mp_bot_react(&e), "a LEGENDARY clown is still quicker than an EASY plain bot: difficulty unchanged");
    }
    {   /* blind: hit from nowhere, no new target for MP_BOT_BLIND_TICKS (clown only) */
        for (int who = 0; who < 2; who++) {
            reset(2); body[1].pos[0] = 10.0f;
            mp_bot_t b; mp_bot_init(&b, 0, MP_SKILL_NORMAL, 5); b.persona = (uint8_t)(who ? 0 : CLOWN);
            mp_bot_out_t o;
            world.tick = 100; self.hurt = 1; think(&b, &o); self.hurt = 0;
            const int at0 = b.target;
            world.tick = 110; think(&b, &o);
            const int at10 = b.target;
            world.tick = 100 + MP_BOT_BLIND_TICKS + 2; think(&b, &o);
            if (!who) CHECK(at0 == MP_NONE && at10 == MP_NONE && b.target == 1, "the clown looks away 0.7 s after a hit, then sees it");
            else CHECK(at0 == 1, "a plain bot sees it at once");
        }
    }

    {   /* first sight with eyes: the first shot waits the persona's react time, not the plain skill's */
        for (int who = 0; who < 2; who++) {
            reset(2); body[1].pos[0] = 10.0f;
            mp_bot_t b; mp_bot_init(&b, 0, MP_SKILL_NORMAL, 5); b.persona = (uint8_t)(who ? 0 : CLOWN);
            mp_bot_out_t o;
            world.tick = 100; think(&b, &o); world.tick = 200; think(&b, &o);
            CHECK(b.target == 1, "the bot has the target by now");
            CHECK(b.react_tick == 100 + mp_bot_react(&b), who ? "a plain bot's first shot waits the skill react ticks" : "the clown's first shot waits 2.5 x the react ticks");
        }
    }

    /* ---- zerg and coward at low health ---- */
    {
        int retreat_z = 0;
        float dist_z = 99.0f;
        reset(2); body[1].pos[0] = 20.0f; self.shield = 0.0f; self.health = 0.1f;
        mp_bot_t z; mp_bot_init(&z, 0, MP_SKILL_NORMAL, 9); z.persona = ZERGER;
        mp_bot_out_t o;
        for (world.tick = 1; world.tick < 400; world.tick++) {
            think(&z, &o); walk(&o, body[0].pos);
            if (z.state == MP_BOT_RETREAT) retreat_z++;
        }
        dist_z = body[1].pos[0] - body[0].pos[0];
        CHECK(retreat_z == 0 && dist_z < MP_BOT_MELEE_WU + 0.2f, "a zerger at 10 % health never retreats and closes to melee reach");
        reset(2); body[1].pos[0] = 20.0f; self.shield = 0.0f; self.health = 0.1f;
        mp_bot_t t; mp_bot_init(&t, 0, MP_SKILL_NORMAL, 9); t.persona = TEABAGGER;
        int ret_t = 0;
        for (world.tick = 1; world.tick < 100; world.tick++) { think(&t, &o); walk(&o, body[0].pos); if (t.state == MP_BOT_RETREAT) ret_t++; }
        CHECK(ret_t > 0, "a plain persona at 10 % breaks off");
    }
    {   /* the coward breaks at 70 % health with the shield down, and holds 60 ticks after the shield is back */
        reset(2); body[1].pos[0] = 20.0f; self.shield = 0.0f; self.health = 0.7f;
        mp_bot_t c; mp_bot_init(&c, 0, MP_SKILL_NORMAL, 4); c.persona = COWARD;
        mp_bot_out_t o;
        int retreating_at = -1;
        for (world.tick = 1; world.tick < 20; world.tick++) { think(&c, &o); walk(&o, body[0].pos); if (c.state == MP_BOT_RETREAT && retreating_at < 0) retreating_at = world.tick; }
        CHECK(retreating_at > 0, "a coward at 70 % health with no shield retreats early");
        self.shield = 1.0f;
        int held = 0, back = -1;
        for (int t0 = world.tick; world.tick < t0 + 200; world.tick++) {
            think(&c, &o); walk(&o, body[0].pos);
            if (c.state == MP_BOT_RETREAT) held++; else if (back < 0) back = world.tick - t0;
        }
        CHECK(held >= 59 && held <= 62 && back >= 59, "... and holds its cover 60 ticks after the shield is back");
    }

    /* ---- jumper: jitters and hops; nobody else hops ---- */
    {
        int hops[2] = { 0, 0 }, flips[2] = { 0, 0 }, spacing_ok = 1;
        for (int who = 0; who < 2; who++) {
            reset(2); body[1].pos[0] = 20.0f;
            mp_bot_t b; mp_bot_init(&b, 0, MP_SKILL_NORMAL, 11); b.persona = (uint8_t)(who ? 0 : JUMPER);
            mp_bot_out_t o;
            float last_strafe = 0.0f;
            int last_hop = -1000;
            for (world.tick = 1; world.tick < 3000; world.tick++) {
                think(&b, &o); walk(&o, body[0].pos);
                body[0].pos[0] = 8.0f; body[0].pos[1] = 0.0f;   /* hold the range: a standoff, so the strafe runs the whole time */
                if (b.strafe != last_strafe) { flips[who]++; last_strafe = b.strafe; }
                if (o.hop) { hops[who]++; if (world.tick - last_hop < MP_BOT_HOP_COOL_TICKS) spacing_ok = 0; last_hop = world.tick; }
            }
        }
        CHECK(hops[0] >= 25 && hops[0] <= 66 && hops[1] == 0, "a jumper hops about 70 % of every 45 ticks, a plain bot never");
        CHECK(spacing_ok, "hops are at least the cooldown apart");
        CHECK(flips[0] > flips[1] * 2, "a jumper's strafe segments are a third as long: more than twice the reversals");
    }

    /* ---- a seven bot match: mixed personas, kills every 400 ticks, the sums obey the per bot rules ---- */
    {
        mp_bot_t bots[7];
        reset(8);
        for (int i = 0; i < 7; i++) {
            mp_bot_init(&bots[i], i + 1, MP_SKILL_NORMAL, 100u + (unsigned)i);
            bots[i].persona = (uint8_t)(WALKER + i);   /* walker .. clown */
            body[i + 1].pos[0] = (float)(i * 6); body[i + 1].pos[1] = (float)(i * 3);
        }
        body[0].pos[0] = 40.0f; body[0].pos[1] = 40.0f;   /* the human */
        int pairs[7] = { 0 }, prev[7] = { 0 }, hopped[7] = { 0 }, kills[7] = { 0 };
        mp_bot_out_t o;
        for (world.tick = 1; world.tick < 3000; world.tick++) {
            for (int i = 0; i < 7; i++) {
                if (world.tick % 400 == 50 + i) {
                    const float v[3] = { body[i + 1].pos[0] + 2.0f, body[i + 1].pos[1], body[i + 1].pos[2] };
                    mp_bot_killed(&bots[i], body[i + 1].pos, v, world.tick);
                    kills[i]++;
                }
                self.carry = 0;
                int rays = 8;
                mp_bot_think(&bots[i], &world, &self, &rays, &o);
                walk(&o, body[i + 1].pos);
                if (o.crouch && !prev[i]) pairs[i]++;
                prev[i] = o.crouch;
                hopped[i] += o.hop;
            }
        }
        for (int i = 0; i < 7; i++) {
            const mp_bot_persona_t *p = mp_bot_persona_row((unsigned)(WALKER + i));
            CHECK(pairs[i] <= kills[i] * 5, "never more than five pairs a kill");
            if (!p->teabag) CHECK(pairs[i] == 0, "a persona with teabag 0 never crouches");
            if (!p->hop) CHECK(hopped[i] == 0, "a persona with hop 0 never hops");
        }
        CHECK(hopped[JUMPER - WALKER] > 0, "the jumper hopped in the match");
    }

    printf("mp_bot_quirk: %d failures (mp_bot_t %u B, row %u B)\n", failures, (unsigned)sizeof(mp_bot_t), (unsigned)sizeof(mp_bot_persona_t));
    return failures != 0;
}
