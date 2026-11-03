/* Host test of src/mp_bot.h (MULTIPLAYER bot brain; docs/archive/multiplayer/MP_PORT_PLAN.md S3). Run by tests/test_mp_engine.py. */
#include <stdio.h>
#include <string.h>
#include "mp_bot.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

/* the world's rays: a wall on the plane x = wall_x (when on) blocks every segment that crosses it */
static int wall_on;
static float wall_x;
static int rays_cast;
static int los(void *user, const float a[3], const float b[3]) {
    (void)user;
    rays_cast++;
    return !(wall_on && ((a[0] < wall_x) != (b[0] < wall_x)));
}

static mp_body_t body[MP_MAX_PLAYERS];
static mp_bot_world_t world;
static mp_bot_self_t self;

static void reset(int count) {
    memset(body, 0, sizeof(body));
    for (int i = 0; i < count; i++) { body[i].team = (int8_t)i; body[i].alive = 1; }
    memset(&world, 0, sizeof(world));
    world.body = body; world.count = count;
    world.radar_range = 25.0f; world.radar_speed2 = 0.5f * 0.5f;
    world.los = los;
    memset(&self, 0, sizeof(self));
    self.facing[0] = 1.0f; self.health = 1.0f; self.shield = 1.0f; self.range = 40.0f; self.fight = 12.0f;
    wall_on = 0;
}

static void think(mp_bot_t *b, int rays, mp_bot_out_t *o) {
    int r = rays;
    mp_bot_think(b, &world, &self, &r, o);
}

/* the level's part: turn the look to the aim point */
static void turn(const mp_bot_out_t *o) {
    if (!o->aim) return;
    shz_vec3_t d = shz_vec3_normalize_safe(shz_vec3_sub(mp_bot_v(o->aim_at), mp_bot_eye(body[0].pos)));
    self.facing[0] = d.x; self.facing[1] = d.y; self.facing[2] = d.z;
}

static int first_fire(int skill) {
    reset(2);
    body[1].pos[0] = 20.0f;
    mp_bot_t b; mp_bot_init(&b, 0, skill, 99);
    mp_bot_out_t o;
    for (world.tick = 100; world.tick < 200; world.tick++) {
        think(&b, 8, &o);
        if (o.fire) return world.tick - 100;
        turn(&o);
    }
    return -1;
}

/* a GW x GW grid nav, 2 wu apart, 4-neighbour links */
#define GW 12
static mp_nav_node_t nodes[GW * GW];
static mp_nav_link_t links[GW * GW * 4];
static mp_nav_t nav;
static mp_nav_work_t work;
static void grid(void) {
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

int main(void) {
    mp_bot_t b;
    mp_bot_out_t o;

    /* NO DISTANCE CAP: an enemy 400 wu away in view and clear is the target; out of rifle range it hunts, no shot */
    reset(2);
    body[1].pos[0] = 400.0f;
    mp_bot_init(&b, 0, MP_SKILL_LEGENDARY, 1);
    world.tick = 10;
    think(&b, 8, &o);
    CHECK(b.target == 1 && b.target_eyes && b.state == MP_BOT_ENGAGE, "400 wu: seen and engaged (no 18 / 30 / 50 wu cap)");
    CHECK(!o.fire && o.move && o.move_to[0] > 100.0f, "out of rifle range: goes for it, holds fire");
    /* a sniper rifle reaches it: fires after the reaction time */
    self.range = 1000.0f;
    int fired = 0;
    for (world.tick = 11; world.tick < 60 && !fired; world.tick++) { think(&b, 8, &o); fired = o.fire; turn(&o); }
    CHECK(fired, "sniper range: fires at 400 wu");

    /* reaction by skill */
    const int fe = first_fire(MP_SKILL_EASY), fl = first_fire(MP_SKILL_LEGENDARY);
    CHECK(fl >= 7 && fl <= 9 && fe >= 24 && fe <= 26, "first shot after the skill's reaction ticks (legendary 7, easy 24)");
    const int fn = first_fire(MP_SKILL_NORMAL), fh = first_fire(MP_SKILL_HEROIC);
    CHECK(fn >= 15 && fn <= 17 && fh >= 10 && fh <= 12, "normal 15, heroic 10");
    /* Scholar's table (Lead 2026-11-03), pinned */
    const mp_bot_skill_t se = mp_bot_skill(MP_SKILL_EASY), sn = mp_bot_skill(MP_SKILL_NORMAL), sh = mp_bot_skill(MP_SKILL_HEROIC), sl = mp_bot_skill(MP_SKILL_LEGENDARY);
    CHECK(se.aim_ticks == 15 && sn.aim_ticks == 10 && sh.aim_ticks == 8 && sl.aim_ticks == 6, "aim redraw 15 / 10 / 8 / 6");
    CHECK(se.aim_error == 0.14f && sn.aim_error == 0.08f && sh.aim_error == 0.05f && sl.aim_error == 0.035f, "aim error 0.14 / 0.08 / 0.05 / 0.035 rad");
    CHECK(se.retreat_at == 0.50f && se.retreat_resume == 0.80f && sn.retreat_at == 0.40f && sn.retreat_resume == 0.65f &&
          sh.retreat_at == 0.30f && sh.retreat_resume == 0.55f && sl.retreat_at == 0.25f && sl.retreat_resume == 0.50f, "retreat 50/80 40/65 30/55 25/50");
    CHECK(se.repos_min == 45 && se.repos_max == 105 && sn.repos_min == 45 && sn.repos_max == 105 && sh.repos_min == 30 && sh.repos_max == 75 &&
          sl.repos_min == 24 && sl.repos_max == 60, "strafe hold 1.5-3.5 / 1.5-3.5 / 1.0-2.5 / 0.8-2.0 s");
    CHECK(mp_bot_skill(99).react_ticks == 15, "an unknown skill is NORMAL");
    mp_bot_init(&b, 0, -3, 1);
    CHECK(b.skill == MP_SKILL_NORMAL, "default skill NORMAL");

    /* field of view: an enemy behind, standing still, is not known; one ray not spent on it */
    reset(2);
    body[1].pos[0] = -10.0f;
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
    rays_cast = 0;
    world.tick = 5;
    think(&b, 8, &o);
    CHECK(b.target == MP_NONE && rays_cast == 0, "behind and still: unknown, no ray");
    /* ... moving within the tracker range: heard; the bot turns to it but does not shoot */
    body[1].vel[0] = 2.0f;
    world.tick = 6;
    think(&b, 8, &o);
    CHECK(b.target == 1 && !b.target_eyes && o.aim && !o.fire, "behind, moving, 10 wu: on the radar, aim, no fire");
    /* moving out of tracker range (2D): nothing */
    reset(2);
    body[1].pos[0] = -40.0f; body[1].vel[0] = 2.0f;
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
    think(&b, 8, &o);
    CHECK(b.target == MP_NONE, "behind, moving, 40 wu: past the tracker");
    /* the tracker ignores height in multiplayer (motion_sensor.c:436) */
    reset(2);
    body[1].pos[0] = -10.0f; body[1].pos[2] = 30.0f; body[1].vel[0] = 2.0f;
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
    think(&b, 8, &o);
    CHECK(b.target == 1, "30 wu above, 10 wu across: on the tracker");
    /* firing behind a wall, standing still: on the tracker (should_draw_object) */
    reset(2);
    body[1].pos[0] = 10.0f; body[1].firing = 1;
    wall_on = 1; wall_x = 5.0f;
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
    think(&b, 8, &o);
    CHECK(b.target == 1 && !b.target_eyes && !o.fire, "firing behind a wall: heard, not shot at");
    /* still and behind a wall: unknown */
    body[1].firing = 0;
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
    think(&b, 8, &o);
    CHECK(b.target == MP_NONE, "still behind a wall: unknown");

    /* team mates are never targets */
    reset(3);
    body[1].pos[0] = 10.0f; body[1].team = 0;
    body[2].pos[0] = 30.0f;
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
    think(&b, 8, &o);
    CHECK(b.target == 2, "the mate at 10 wu is passed over, the enemy at 30 wu is the target");

    /* no rays left: the eyes see nothing new */
    reset(2);
    body[1].pos[0] = 10.0f;
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
    think(&b, 0, &o);
    CHECK(b.target == MP_NONE, "ray budget 0: no sighting");
    /* the current target gets the one ray */
    reset(3);
    body[1].pos[0] = 20.0f; body[2].pos[0] = 15.0f; body[2].pos[1] = 1.0f;
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
    b.target = 1; b.known_tick = world.tick = 50; memcpy(b.known, body[1].pos, sizeof(b.known));
    rays_cast = 0;
    think(&b, 1, &o);
    CHECK(b.target == 1 && b.target_eyes && rays_cast == 1, "one ray: spent on the current target, which stays (the other is not 0.7 x nearer)");

    /* memory: the target goes behind a wall; kept MP_BOT_MEMORY_TICKS, then forgotten -> ROAM */
    reset(2);
    body[1].pos[0] = 10.0f;
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
    world.tick = 200;
    think(&b, 8, &o);
    CHECK(b.target == 1, "seen");
    wall_on = 1; wall_x = 5.0f;
    world.tick = 200 + MP_BOT_MEMORY_TICKS;
    think(&b, 8, &o);
    CHECK(b.target == 1 && b.state == MP_BOT_ENGAGE && !o.fire && o.move && o.move_to[0] == 10.0f, "hidden 5 s: still hunted at the last place, no shot");
    world.tick = 201 + MP_BOT_MEMORY_TICKS;
    think(&b, 8, &o);
    CHECK(b.target == MP_NONE && b.state == MP_BOT_ROAM, "hidden past 5 s: forgotten, roam");
    /* a dead target is dropped at once */
    reset(2);
    body[1].pos[0] = 10.0f;
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
    think(&b, 8, &o);
    body[1].alive = 0;
    world.tick++;
    think(&b, 8, &o);
    CHECK(b.target == MP_NONE, "target died: dropped");

    /* retreat at 40 %, back at 65 %; a health pack is the goal */
    reset(2);
    body[1].pos[0] = 10.0f;
    mp_item_t items[2] = { { { -6.0f, 3.0f, 0.0f }, MP_ITEM_HEALTH, 1, 5, 0 }, { { 30.0f, 0.0f, 0.0f }, MP_ITEM_WEAPON, 1, 9, 0 } };
    world.item = items; world.item_count = 2;
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
    self.health = 0.6f; self.shield = 0.0f;   /* 0.30 */
    think(&b, 8, &o);
    CHECK(b.state == MP_BOT_RETREAT && o.move && o.move_to[0] == -6.0f && o.move_to[1] == 3.0f && o.aim, "30 %: retreat to the health pack, still aiming");
    self.shield = 0.4f;   /* 0.50 */
    world.tick++;
    think(&b, 8, &o);
    CHECK(b.state == MP_BOT_RETREAT, "50 %: still retreating (resume at 65 %)");
    self.shield = 0.8f;   /* 0.70 */
    world.tick++;
    think(&b, 8, &o);
    CHECK(b.state == MP_BOT_ENGAGE, "70 %: back to the fight");

    /* legendary presses: 30 % still fights */
    reset(2);
    body[1].pos[0] = 10.0f;
    mp_bot_init(&b, 0, MP_SKILL_LEGENDARY, 1);
    self.health = 0.6f; self.shield = 0.0f;
    think(&b, 8, &o);
    CHECK(b.state == MP_BOT_ENGAGE, "legendary at 30 %: presses (retreats under 25 %)");
    self.health = 0.4f;
    world.tick++;
    think(&b, 8, &o);
    CHECK(b.state == MP_BOT_RETREAT, "legendary at 20 %: retreat");

    /* death and spawn */
    body[0].alive = 0;
    world.tick++;
    think(&b, 8, &o);
    CHECK(b.state == MP_BOT_DEAD && b.target == MP_NONE && !o.move && !o.fire, "dead: nothing");
    reset(2);
    body[1].pos[0] = -50.0f;   /* far behind: unknown */
    world.tick = 1000;
    think(&b, 8, &o);
    CHECK(b.state == MP_BOT_SPAWN && !o.move, "respawned: looks around");
    world.tick = 1000 + MP_BOT_SPAWN_TICKS;
    think(&b, 8, &o);
    CHECK(b.state == MP_BOT_ROAM, "after the spawn pause: roam");

    /* roam over the nav graph to the item it wants, step by step */
    reset(2);
    body[1].pos[0] = -100.0f; body[1].alive = 0;
    grid();
    world.nav = &nav;
    mp_item_t rocket = { { 20.0f, 16.0f, 0.0f }, MP_ITEM_POWER, 1, 9, 0 };
    world.item = &rocket; world.item_count = 1;
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
    body[0].pos[0] = 0.2f; body[0].pos[1] = 0.1f;
    world.tick = 0;
    think(&b, 8, &o);
    world.tick = MP_BOT_SPAWN_TICKS;
    think(&b, 8, &o);
    CHECK(b.state == MP_BOT_ROAM && b.need_route && b.goal_node == 8 * GW + 10, "roam: wants the rocket launcher, asks for a route");
    CHECK(mp_bot_plan(&b, &world, &work, 0) == 18 && b.route_n == 18 && !b.need_route, "planned: 10 + 8 steps");
    int arrived = 0;
    for (int step = 0; step < 200 && !arrived; step++) {
        world.tick++;
        think(&b, 8, &o);
        if (b.need_route) mp_bot_plan(&b, &world, &work, 0);
        /* walk 1 wu toward move_to */
        const float dx = o.move_to[0] - body[0].pos[0], dy = o.move_to[1] - body[0].pos[1];
        const float d = shz_vec2_magnitude(shz_vec2_init(dx, dy));
        if (d > 1.0f) { body[0].pos[0] += dx / d; body[0].pos[1] += dy / d; } else { body[0].pos[0] = o.move_to[0]; body[0].pos[1] = o.move_to[1]; }
        arrived = shz_vec2_distance(shz_vec2_init(body[0].pos[0], body[0].pos[1]), shz_vec2_init(20.0f, 16.0f)) < 0.01f;
    }
    CHECK(arrived, "walked the route to the item");
    rocket.present = 0;   /* taken: wander to a node */
    world.tick++;
    think(&b, 8, &o);
    CHECK(b.goal_item == -1 && o.move && b.goal_node >= 0, "item gone: wanders to a node");

    /* grenade: once in the band, then every 6 s at most */
    reset(2);
    body[1].pos[0] = 10.0f;
    self.grenades = 2;
    mp_bot_init(&b, 0, MP_SKILL_LEGENDARY, 1);
    int throws = 0;
    for (world.tick = 0; world.tick < MP_BOT_GRENADE_TICKS; world.tick++) { think(&b, 8, &o); throws += o.grenade; turn(&o); }
    CHECK(throws == 1, "one grenade in 6 s");
    body[1].pos[0] = 30.0f;
    for (; world.tick < 3 * MP_BOT_GRENADE_TICKS; world.tick++) { think(&b, 8, &o); throws += o.grenade; turn(&o); }
    CHECK(throws == 1, "none at 30 wu (past the band)");

    /* strafe holds for 1.5-3.5 s */
    reset(2);
    body[1].pos[0] = 10.0f;
    mp_bot_init(&b, 0, MP_SKILL_LEGENDARY, 5);
    int changes = 0;
    float last = 0.0f;
    for (world.tick = 0; world.tick < 300; world.tick++) {
        think(&b, 8, &o);
        turn(&o);
        if (world.tick > 0 && b.repos_tick != (int32_t)last) changes++;
        last = (float)b.repos_tick;
    }
    CHECK(changes >= 300 / sl.repos_max - 1 && changes <= 300 / sl.repos_min + 1, "legendary: a firing position every 0.8-2.0 s");

    /* active camouflage: the eyes miss it (actor_perception.c:4183), the tracker still shows it moving or firing (motion_sensor.c:1037) */
    reset(2);
    body[1].pos[0] = 10.0f; body[1].camo = 1;
    mp_bot_init(&b, 0, MP_SKILL_LEGENDARY, 1);
    rays_cast = 0;
    think(&b, 8, &o);
    CHECK(b.target == MP_NONE && rays_cast == 0, "camouflaged, still, in front: unseen, no ray");
    body[1].vel[0] = 2.0f;
    world.tick++;
    think(&b, 8, &o);
    CHECK(b.target == 1 && !b.target_eyes && !o.fire, "camouflaged, moving: on the tracker, not shot at");
    body[1].vel[0] = 0.0f; body[1].firing = 1;
    world.tick++;
    think(&b, 8, &o);
    CHECK(b.target == 1 && !b.target_eyes, "camouflaged, firing: on the tracker");

    /* a failed plan keeps the old route, waits MP_BOT_PLAN_TICKS, then gives the goal up; one plan a second at most */
    reset(2);
    body[1].alive = 0;
    grid();
    nav.link_count = 0;   /* no links: every route fails */
    for (int i = 0; i < GW * GW; i++) nodes[i].count = 0;
    world.nav = &nav;
    mp_item_t far_item = { { 20.0f, 16.0f, 0.0f }, MP_ITEM_POWER, 1, 9, 0 };
    world.item = &far_item; world.item_count = 1;
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
    world.tick = 0; think(&b, 8, &o);
    world.tick = MP_BOT_SPAWN_TICKS; think(&b, 8, &o);
    CHECK(b.goal_item == 0 && mp_bot_plan_due(&b, world.tick), "goal: the item, plan due");
    b.route_n = 2; b.route[0] = 1; b.route[1] = 2; b.route_i = 0;   /* an old route */
    CHECK(mp_bot_plan(&b, &world, &work, 0) == -1 && b.plan_failed && b.route_n == 2, "failed: the old route is kept");
    b.need_route = 1;
    CHECK(!mp_bot_plan_due(&b, world.tick + MP_BOT_PLAN_TICKS - 1) && mp_bot_plan_due(&b, world.tick + MP_BOT_PLAN_TICKS), "no plan within a second");
    world.tick += MP_BOT_PLAN_TICKS - 1; think(&b, 8, &o);
    CHECK(b.goal_item == 0, "before the timer: still wants the item");
    world.tick++; think(&b, 8, &o);
    CHECK(b.goal_item == -1 && b.skip_item == 0 && b.goal_node >= 0, "after it: item given up, wanders");
    world.tick++; think(&b, 8, &o);
    CHECK(b.goal_item == -1, "the unreachable item stays skipped");
    grid();   /* links back */

    /* one A* a tick for the match, turning start */
    mp_bot_t team[3];
    for (int i = 0; i < 3; i++) { mp_bot_init(&team[i], 0, MP_SKILL_NORMAL, 1); team[i].need_route = 1; team[i].goal_node = 5; }
    reset(2); body[1].alive = 0; world.nav = &nav;
    int planned[3] = { 0, 0, 0 }, ticks_with_two = 0;
    for (world.tick = 0; world.tick < 3; world.tick++) {
        const int k = mp_bots_plan_one(team, 3, &world, &work, 0);
        if (k >= 0) planned[k]++;
        if (k < 0) ticks_with_two++;
    }
    CHECK(planned[0] == 1 && planned[1] == 1 && planned[2] == 1 && ticks_with_two == 0, "3 bots, 3 ticks: one plan each, one a tick");

    /* rays: 7 bots, all with an enemy in view, 2 rays a tick: every bot sees within 4 ticks (no starvation) */
    reset(8);
    for (int i = 0; i < 7; i++) { body[i].pos[0] = 0.0f; body[i].pos[1] = (float)i * 3.0f; body[i].team = 0; }
    body[7].pos[0] = 15.0f; body[7].pos[1] = 9.0f; body[7].team = 1;
    mp_bot_t seven[7];
    mp_bot_self_t selves[7];
    mp_bot_out_t outs[7];
    for (int i = 0; i < 7; i++) {
        mp_bot_init(&seven[i], i, MP_SKILL_LEGENDARY, (uint32_t)(i + 1));
        selves[i] = self;
    }
    int seen_by = 0;
    for (world.tick = 0; world.tick < 4; world.tick++) {
        mp_bots_think(seven, 7, &world, selves, 2, outs);
        for (int i = 0; i < 7; i++) if (seven[i].target == 7) seen_by |= 1 << i;
    }
    CHECK(seen_by == 0x7f, "2 rays a tick shared out: all 7 bots see the enemy by tick 4");

    /* aim redraw jittered by bot index */
    reset(3);
    body[2].pos[0] = 20.0f; body[2].team = 5;
    body[1].team = 0;
    mp_bot_t a0, a1;
    mp_bot_init(&a0, 0, MP_SKILL_NORMAL, 3); mp_bot_init(&a1, 1, MP_SKILL_NORMAL, 3);
    int redraw0 = -1, redraw1 = -1;
    for (world.tick = 1; world.tick < 12; world.tick++) {
        float e0 = a0.aim_err[0], e1 = a1.aim_err[0];
        int r = 8; mp_bot_think(&a0, &world, &self, &r, &o);
        r = 8; mp_bot_think(&a1, &world, &self, &r, &o);
        if (world.tick > 1 && a0.aim_err[0] != e0 && redraw0 < 0) redraw0 = world.tick;
        if (world.tick > 1 && a1.aim_err[0] != e1 && redraw1 < 0) redraw1 = world.tick;
    }
    CHECK(redraw0 == 10 && redraw1 == 9, "aim redraw: bot 0 at tick 10, bot 1 at tick 9");

    /* same seed, same bot */
    mp_bot_t b1, b2;
    mp_bot_out_t o1, o2;
    int same = 1;
    reset(2);
    body[1].pos[0] = 12.0f; body[1].pos[1] = 3.0f;
    mp_bot_init(&b1, 0, MP_SKILL_HEROIC, 77); mp_bot_init(&b2, 0, MP_SKILL_HEROIC, 77);
    for (world.tick = 0; world.tick < 120; world.tick++) {
        think(&b1, 8, &o1); think(&b2, 8, &o2);
        if (memcmp(&o1, &o2, sizeof(o1)) != 0) same = 0;
    }
    CHECK(same, "deterministic");

    printf("mp_bot: %d failures (mp_bot_t %u B)\n", failures, (unsigned)sizeof(mp_bot_t));
    return failures != 0;
}
