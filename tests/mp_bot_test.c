/* Host test of src/mp_bot.h (MULTIPLAYER bot brain; docs/archive/multiplayer/MP_PORT_PLAN.md S3). Run by tests/test_mp_engine.py. */
#include <stdio.h>
#include <string.h>
#include "mp_bot.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

/* the world's rays: a wall on the plane x = wall_x (when on) blocks every segment that crosses it; the floor z = 0 (when on, where y >= floor_ymin) blocks
 * a segment through it (#256: the unstick's ledge test looks for it under the next two steps) */
static int wall_on;
static float wall_x;
static int floor_on = 1;
static float floor_ymin = -1.0e9f;
static int rays_cast;
static float pipe_z = 1.0e9f;   /* a pipe across the world: a ray wholly above it is shut */

static int los(void *user, const float a[3], const float b[3]) {
    (void)user;
    rays_cast++;
    if (a[2] > pipe_z && b[2] > pipe_z)
        return 0;
    if (floor_on && (a[2] < 0.0f) != (b[2] < 0.0f) && a[1] >= floor_ymin) return 0;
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

/* #40 cause 2: body 0 walks its move_to at the level's 2.25 wu/s and stops at the walls of the box lo..hi (a body does not pass a wall) */
static void walk_boxed(const mp_bot_out_t *o, float xlo, float xhi, float ylo, float yhi) {
    if (!o->move) return;
    const float dx = o->move_to[0] - body[0].pos[0], dy = o->move_to[1] - body[0].pos[1], len = shz_sqrtf(dx * dx + dy * dy), step = 2.25f / 30.0f;
    if (len > step) { body[0].pos[0] += dx / len * step; body[0].pos[1] += dy / len * step; } else { body[0].pos[0] = o->move_to[0]; body[0].pos[1] = o->move_to[1]; }
    body[0].pos[0] = shz_clampf(body[0].pos[0], xlo, xhi); body[0].pos[1] = shz_clampf(body[0].pos[1], ylo, yhi);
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

/* Fire rhythm and panic checks: the first tick and the number of ticks sampled. */
#define FIRE_TEST_FIRST_TICK 100
#define FIRE_TEST_TICKS 200
#define FIRE_TEST_SPAN_RATIO 5.0f        /* far spread at least this times the near one */
#define FIRE_TEST_BODIES 2

/* A bot with an enemy (body 1) in a two-body world, at tick FIRE_TEST_FIRST_TICK. */
static void fire_test_setup(mp_body_t *bodies, mp_bot_world_t *fw, mp_bot_t *fb) {
    memset(bodies, 0, sizeof(mp_body_t) * FIRE_TEST_BODIES);
    memset(fw, 0, sizeof *fw);
    mp_bot_init(fb, 0, MP_SKILL_NORMAL, 7u);
    bodies[1].alive = 1;
    bodies[1].team = 1;
    fw->body = bodies;
    fw->count = FIRE_TEST_BODIES;
    fw->tick = FIRE_TEST_FIRST_TICK;
    fb->target = 1;
}

/* The aim spread grows with range and with the target's speed. */
static void test_aim_spread_grows(void) {
    mp_body_t bodies[FIRE_TEST_BODIES];
    mp_bot_world_t fw;
    mp_bot_t fb;
    fire_test_setup(bodies, &fw, &fb);
    const float near_span = mp_bot_aim_span_wu(&fb, &fw, 3.0f, 1.0f);
    const float far_span = mp_bot_aim_span_wu(&fb, &fw, 30.0f, 1.0f);
    bodies[1].vel[0] = 5.0f;
    const float fast_span = mp_bot_aim_span_wu(&fb, &fw, 30.0f, 1.0f);
    CHECK(far_span > near_span * FIRE_TEST_SPAN_RATIO && fast_span > far_span,
          "aim spread grows with range and target speed");
}

/* Fire comes in bursts with pauses. */
static void test_fire_comes_in_bursts(void) {
    mp_body_t bodies[FIRE_TEST_BODIES];
    mp_bot_world_t fw;
    mp_bot_t fb;
    fire_test_setup(bodies, &fw, &fb);
    int fired = 0;
    int paused = 0;
    for (int32_t t = FIRE_TEST_FIRST_TICK; t < FIRE_TEST_FIRST_TICK + FIRE_TEST_TICKS; t++) {
        if (mp_bot_burst_ok(&fb, t)) {
            fired++;
        } else {
            paused++;
        }
    }
    CHECK(fired >= MP_BOT_BURST_MIN_TICKS && paused >= MP_BOT_PAUSE_MIN_TICKS
          && fired < FIRE_TEST_TICKS, "fire comes in bursts with pauses");
}

/* A hard hit starts a panic, and no health drop means no panic. */
static void test_hard_hit_panics(void) {
    mp_body_t bodies[FIRE_TEST_BODIES];
    mp_bot_world_t fw;
    mp_bot_t fb;
    mp_bot_self_t hit;
    fire_test_setup(bodies, &fw, &fb);
    memset(&hit, 0, sizeof hit);
    fb.last_health = 1.0f;
    hit.health = 0.7f;
    mp_bot_panic_check(&fb, &fw, &hit);
    CHECK(mp_bot_panicking(&fb, fw.tick)
          && !mp_bot_panicking(&fb, fw.tick + MP_BOT_PANIC_TICKS), "a hard hit starts a panic");
    fb.panic_until = 0;
    hit.health = 0.7f;
    mp_bot_panic_check(&fb, &fw, &hit);
    CHECK(!mp_bot_panicking(&fb, fw.tick), "no drop and no hit: no panic");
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
    CHECK(b.target == 1 && !b.target_eyes && !o.aim && !o.fire, "behind, moving, 10 wu: on the radar, not yet noticed: no aim, no fire");
    world.tick = 6 + mp_bot_skill(MP_SKILL_NORMAL).react_ticks;
    think(&b, 8, &o);
    CHECK(b.target == 1 && !b.target_eyes && o.aim && !o.fire, "... noticed after react_ticks: aims, no fire");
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
    mp_item_t items[2] = { { { -6.0f, 3.0f, 0.0f }, MP_ITEM_HEALTH, 1, 5, MP_PREF_NONE, 0 }, { { 30.0f, 0.0f, 0.0f }, MP_ITEM_WEAPON, 1, 9, WPN_RIFLE, 0 } };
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
    mp_item_t rocket = { { 20.0f, 16.0f, 0.0f }, MP_ITEM_POWER, 1, 9, WPN_ROCKET, 0 };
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

    /* grenade gates (actions.c:3311-3331 try_to_throw): the facing within 30 degrees of the throw, no body damage this tick */
    {
        reset(2);
        body[1].pos[0] = 10.0f;
        self.grenades = 2; self.hurt = 0;
        mp_bot_init(&b, 0, MP_SKILL_LEGENDARY, 1);
        int asked = 0;
        for (world.tick = 0; world.tick < 60; world.tick++) {   /* the look held 40 degrees off the target: never */
            self.facing[0] = 0.766044f; self.facing[1] = 0.642788f; self.facing[2] = 0.0f;
            think(&b, 8, &o); asked += o.grenade;
        }
        CHECK(asked == 0, "no throw with the facing 40 degrees off");
        for (; world.tick < 120; world.tick++) {   /* 25 degrees off: inside the 30 */
            self.facing[0] = 0.906308f; self.facing[1] = 0.422618f; self.facing[2] = 0.0f;
            think(&b, 8, &o); asked += o.grenade;
        }
        CHECK(asked == 1, "a throw with the facing 25 degrees off");
        mp_bot_init(&b, 0, MP_SKILL_LEGENDARY, 1);
        self.hurt = 1; asked = 0;
        for (world.tick = 0; world.tick < 60; world.tick++) { think(&b, 8, &o); asked += o.grenade; turn(&o); }
        CHECK(asked == 0, "no throw while hurt");
        self.hurt = 0;
        for (; world.tick < 120; world.tick++) { think(&b, 8, &o); asked += o.grenade; turn(&o); }
        CHECK(asked == 1, "a throw once the damage stops");
        self.grenades = 0;
        mp_bot_init(&b, 0, MP_SKILL_LEGENDARY, 1); asked = 0;
        for (world.tick = 0; world.tick < 120; world.tick++) { think(&b, 8, &o); asked += o.grenade; turn(&o); }
        CHECK(asked == 0, "no frags: no throw");
    }

    /* a target known by radar only (behind, walking): not turned to before the skill's react_ticks (acknowledgement, actor_perception.c:1460-1475), then turned to */
    {
        reset(2);
        body[1].pos[0] = -10.0f; body[1].vel[0] = 2.0f;   /* behind the bot (it faces +x), on the radar */
        self.facing[0] = 1.0f; self.facing[1] = 0.0f; self.facing[2] = 0.0f;
        self.grenades = 0; self.hurt = 0;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        b.state = MP_BOT_ROAM;
        world.tick = 500;
        const int react = mp_bot_skill(MP_SKILL_NORMAL).react_ticks;
        int aimed_at = -1;
        for (int t = 0; t < 2 * react && aimed_at < 0; t++, world.tick++) { think(&b, 8, &o); if (o.aim) aimed_at = t; }
        CHECK(b.target == 1 && aimed_at == react, "radar only: the turn waits react_ticks");
    }

    /* grenade avoid (actions.c:4517-4532: the danger line within radius + 3.5 wu): a frag at rest 2 wu east of the bot, blast 5 wu */
    {
        reset(2);
        body[1].alive = 0; body[1].pos[0] = -100.0f;
        mp_danger_t frag = { { 2.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, 5.0f, 1, MP_NONE };
        world.danger = &frag; world.danger_count = 1;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        world.tick = 0;
        think(&b, 8, &o);
        world.tick = MP_BOT_NOTICE_TICKS - 1;
        think(&b, 8, &o);
        CHECK(b.avoid_tick <= world.tick, "a frag 2 wu east: not run from until it was perceived 30 ticks");
        world.tick = MP_BOT_NOTICE_TICKS;
        think(&b, 8, &o);
        CHECK(o.move && o.move_to[0] < body[0].pos[0] - 3.0f, "a frag 2 wu east: runs west");
        frag.pos[0] = 9.0f;   /* 9 wu: past 5 + 3.5 */
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        world.tick = 1000; think(&b, 8, &o); world.tick += MP_BOT_SPAWN_TICKS; think(&b, 8, &o);
        world.tick += MP_BOT_NOTICE_TICKS; think(&b, 8, &o);
        CHECK(b.avoid_tick <= world.tick, "9 wu away: not perceived, not avoided");
        frag.pos[0] = 7.9f; frag.vel[0] = -0.15f;   /* flying at the bot from just inside 8 wu: the line ends 1.15 wu east of it */
        think(&b, 8, &o);
        world.tick += MP_BOT_NOTICE_TICKS; think(&b, 8, &o);
        CHECK(b.avoid_tick > world.tick && o.move && o.move_to[0] < body[0].pos[0] - 3.0f, "flying at it from 7.9 wu: avoided after 30 ticks, away from the line's end");
        frag.pos[0] = 4.0f; frag.vel[0] = 0.25f;   /* 4 wu, flying away: the segment starts at 4 */
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        world.tick = 2000; think(&b, 8, &o); world.tick += MP_BOT_SPAWN_TICKS; think(&b, 8, &o);
        world.tick += MP_BOT_NOTICE_TICKS; think(&b, 8, &o);
        CHECK(b.avoid_tick > world.tick, "4 wu flying away: still inside 8.5 at its start");
        frag.vel[0] = 0.0f; frag.stuck = 0;   /* stuck to the bot itself: not avoided */
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        world.tick = 3000; think(&b, 8, &o); world.tick += MP_BOT_SPAWN_TICKS; think(&b, 8, &o);
        world.tick += MP_BOT_NOTICE_TICKS; think(&b, 8, &o);
        CHECK(b.avoid_tick <= world.tick, "stuck to itself: not run from");
        frag.stuck = MP_NONE;
        wall_on = 1; wall_x = 1.0f;   /* a wall between the bot and the frag: not seen */
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        world.tick = 4000; think(&b, 8, &o); world.tick += MP_BOT_SPAWN_TICKS; think(&b, 8, &o);
        world.tick += MP_BOT_NOTICE_TICKS; think(&b, 8, &o);
        CHECK(b.avoid_tick <= world.tick, "unseen: not run from");
        wall_on = 0;
        think(&b, 8, &o);
        world.tick += MP_BOT_NOTICE_TICKS; think(&b, 8, &o);
        const int32_t until = b.avoid_tick;
        CHECK(until == world.tick + MP_BOT_AVOID_TICKS, "seen: 1 s");
        world.danger_count = 0;
        world.tick = until; think(&b, 8, &o);
        CHECK(b.avoid_tick == until, "gone: no new avoid after the 1 s");
        world.danger = NULL;
    }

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
    mp_item_t far_item = { { 20.0f, 16.0f, 0.0f }, MP_ITEM_POWER, 1, 9, WPN_ROCKET, 0 };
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
    {   /* #40 cause 5: two unreachable items (one-way drops) no longer take turns: each failed one is out for this life; a death clears it */
        mp_item_t two[2] = { far_item, far_item };
        two[1].pos[0] = 4.0f; two[1].pos[1] = 16.0f;
        world.item = two; world.item_count = 2;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        world.tick = 0; think(&b, 8, &o);
        world.tick = MP_BOT_SPAWN_TICKS;
        int tries[2] = { 0, 0 }, last = -1;
        for (int t = 0; t < 12 * MP_BOT_PLAN_TICKS; t++, world.tick++) {
            think(&b, 8, &o);
            if (b.goal_item >= 0 && b.goal_item != last) tries[b.goal_item]++;
            last = b.goal_item;
            if (mp_bot_plan_due(&b, world.tick)) mp_bot_plan(&b, &world, &work, 0);
        }
        CHECK(tries[0] == 1 && tries[1] == 1, "each unreachable item tried once in 12 s");
        CHECK(b.goal_item == -1 && mp_bot_item_done(&b, 0) && mp_bot_item_done(&b, 1) && !b.items_done[0], "both out, not as stood on");
        body[0].alive = 0; think(&b, 8, &o); body[0].alive = 1;
        CHECK(!mp_bot_item_done(&b, 0) && !mp_bot_item_done(&b, 1), "a death clears them");
        world.item = &far_item; world.item_count = 1;
    }
    grid();   /* links back */

    /* #40 cause 6: beside a wall the plan starts at the nearest node the bot sees, not the nearest one through the wall */
    reset(2);
    body[1].alive = 0;
    grid();
    world.nav = &nav;
    wall_on = 1; wall_x = 4.5f;   /* between the grid's x 4 and x 6 columns */
    body[0].pos[0] = 4.6f; body[0].pos[1] = 10.0f;
    CHECK(mp_nav_nearest(&nav, body[0].pos) == 5 * GW + 2, "the straight nearest node: x 4, through the wall");
    rays_cast = 0;
    CHECK(mp_bot_nearest_seen(&world, body[0].pos) == 5 * GW + 3, "the seen one: x 6, its own side");
    CHECK(rays_cast >= 1 && rays_cast <= MP_BOT_NEAR_TRIES, "at most MP_BOT_NEAR_TRIES rays");
    rays_cast = 0;
    CHECK(mp_bot_nearest_seen(&world, nodes[7].pos) == 7 && rays_cast == 0, "a node at the point: no ray");
    wall_x = 100.0f;
    CHECK(mp_bot_nearest_seen(&world, body[0].pos) == 5 * GW + 2, "no wall: the nearest, as mp_nav_nearest");
    wall_x = 4.5f;
    world.los = NULL;
    CHECK(mp_bot_nearest_seen(&world, body[0].pos) == 5 * GW + 2, "no ray hook: the nearest");
    world.los = los;
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
    b.self = 0; b.goal_pos[0] = 20.0f; b.goal_pos[1] = 10.0f; b.goal_pos[2] = 0.0f;
    b.goal_node = (int16_t)mp_nav_nearest(&nav, b.goal_pos);
    CHECK(mp_bot_plan(&b, &world, &work, 0) > 0, "planned");
    int west = 0;
    for (int i = 0; i < b.route_n; i++) west += nodes[b.route[i]].pos[0] < wall_x;
    CHECK(west == 0, "the route never crosses back to the wall's far side");
    CHECK(b.route_n > 0 && nodes[b.route[0]].pos[0] > 7.0f, "it starts at x 6 (the start is not in the route): its first node is x 8, not x 6 from the x 4 start");
    wall_on = 0;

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

    /* ---- personas (Scholar's table, MP_BOT_PERSONALITIES.md; Senior 2026-11-03) ---- */
    CHECK(mp_bot_persona_row(0) && mp_bot_persona_row(13) && !mp_bot_persona_row(14) && !mp_bot_persona_row(MP_PERSONA_NONE), "fourteen rows (seven plus the quirk personas), NONE has none");
    CHECK(sizeof(mp_bot_persona_t) == 18, "a row is 18 B");
    for (unsigned q = 0; q < 7; q++) { const mp_bot_persona_t *r = mp_bot_persona_row(q); CHECK(r->walk_pct == 100 && !r->teabag && !r->hop && !r->hold && r->notice_pct == 100 && !(r->flags & ~MP_Q_ROCKETHOP), "the first seven rows have neutral quirks (#169 S5: the rocket hop aside)"); }
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
    CHECK(b.persona == MP_PERSONA_NONE && b.follow == MP_NONE && b.anchor == MP_NAV_NONE && mp_bot_memory(&b) == MP_BOT_MEMORY_TICKS, "init: no persona, the skill alone");
    b.persona = 0;   /* Zealot, aggression 90 */
    CHECK(mp_bot_memory(&b) == MP_BOT_MEMORY_TICKS + MP_BOT_MEMORY_TICKS * 270 / 100, "hunter memory: x (1 + 3 x 0.9)");
    CHECK(mp_bot_pref_mul(mp_bot_persona(&b), WPN_ROCKET) == 3.0f && mp_bot_pref_mul(mp_bot_persona(&b), WPN_PLASMA_RIFLE) == 1.25f &&
          mp_bot_pref_mul(mp_bot_persona(&b), WPN_NEEDLER) == 1.0f && mp_bot_pref_mul(NULL, WPN_ROCKET) == 1.0f, "pref weights");

    /* retreat: shield first, then the persona's health mark (Zealot 20 %, Kilo 70 %; LEGENDARY -10) */
    self.shield = 0.0f; self.health = 0.25f;
    CHECK(!mp_bot_retreats(&b, &self, 0), "Zealot at 25 % health: fights on");
    self.health = 0.15f;
    CHECK(mp_bot_retreats(&b, &self, 0), "Zealot at 15 %: breaks off");
    self.shield = 0.5f;
    CHECK(mp_bot_retreats(&b, &self, 1), "still away while the shield is under retreat_resume (0.65)");
    self.shield = 0.7f;
    CHECK(!mp_bot_retreats(&b, &self, 1), "shield back: returns");
    self.shield = 0.1f; self.health = 0.05f;
    CHECK(!mp_bot_retreats(&b, &self, 0), "any shield left: no retreat");
    b.skill = MP_SKILL_LEGENDARY; self.shield = 0.0f; self.health = 0.15f;
    CHECK(!mp_bot_retreats(&b, &self, 0), "LEGENDARY Zealot breaks off under 10 %");
    b.skill = MP_SKILL_NORMAL; b.persona = 5;   /* Kilo */
    self.health = 0.65f;
    CHECK(mp_bot_retreats(&b, &self, 0), "Kilo at 65 %: runs");

    /* accuracy: Bravo (120 %) against Echo (100 %), same seed, same draws */
    {
        mp_bot_t e1, e2;
        reset(2);
        body[1].pos[0] = 10.0f;
        mp_bot_init(&e1, 0, MP_SKILL_NORMAL, 5); mp_bot_init(&e2, 0, MP_SKILL_NORMAL, 5);
        e1.persona = 4; e2.persona = 3;
        think(&e1, 8, &o); think(&e2, 8, &o);
        const float r0 = e2.aim_err[0] / e1.aim_err[0], r1 = e2.aim_err[1] / e1.aim_err[1];
        CHECK(e1.aim_err[0] != 0.0f && r0 > 1.199f && r0 < 1.201f && r1 > 1.199f && r1 < 1.201f, "Bravo's aim error is 1.2 x Echo's");
    }

    /* #230: a picked-up gun the persona does not prefer (not the spawn kit) aims x1.5; a pref gun and the kit as before */
    {
        mp_bot_t e1, e2;
        float r[2];
        for (int k = 0; k < 2; k++) {
            reset(2);
            body[1].pos[0] = 10.0f;
            mp_bot_init(&e1, 0, MP_SKILL_NORMAL, 5); mp_bot_init(&e2, 0, MP_SKILL_NORMAL, 5);
            e1.persona = e2.persona = 1;   /* Ultra: pistol, rocket, plasma rifle, AR */
            self.gun[0] = WPN_PISTOL; think(&e1, 8, &o);
            self.gun[0] = k ? WPN_SHOTGUN : WPN_ROCKET; think(&e2, 8, &o);
            r[k] = e2.aim_err[0] / e1.aim_err[0];
        }
        self.gun[0] = WPN_PISTOL;
        CHECK(r[0] > 0.999f && r[0] < 1.001f && r[1] > 1.499f && r[1] < 1.501f, "Ultra: the rocket (its pref) aims as the pistol, a shotgun it does not prefer x1.5");
    }
    /* lost sight: a cautious persona holds, a hunter chases */
    for (int k = 0; k < 2; k++) {
        reset(2);
        body[1].pos[0] = 10.0f; body[1].pos[1] = 1.0f;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        b.persona = k ? 0 : 2;   /* Zealot (90) : Ranger (40) */
        world.tick = 100;
        think(&b, 8, &o);
        CHECK(b.state == MP_BOT_ENGAGE && b.target == 1, "seen");
        wall_on = 1; wall_x = 5.0f;
        world.tick = 100 + MP_BOT_FIRE_FRESH_TICKS + 4;
        think(&b, 8, &o);
        CHECK(b.state == MP_BOT_ENGAGE, "still known");
        if (k) CHECK(o.move && o.move_to[0] == 10.0f && o.move_to[1] == 1.0f, "Zealot: to where it was seen");
        else CHECK(!o.move && o.aim, "Ranger: holds, watches the spot");
    }
    /* #40 (Parity b2): the radar keeps a moving enemy behind a wall known for ever; a cautious persona watches MP_BOT_WATCH_TICKS, then hunts. Its stand-still is named WATCH, unchanged */
    {
        reset(2);
        body[1].pos[0] = 10.0f; body[1].pos[1] = 1.0f;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        b.persona = 2;   /* Ranger (40) */
        world.stuck_watch = 1;
        world.tick = 100;
        think(&b, 8, &o);
        wall_on = 1; wall_x = 5.0f; body[1].vel[0] = 2.0f;   /* behind the wall, moving: on the radar every tick */
        int held = 0, hunt_at = -1;   /* held: ticks it stood watching */
        uint8_t why = 0;
        for (world.tick = 100 + MP_BOT_FIRE_FRESH_TICKS + 1; world.tick < 400 && hunt_at < 0; world.tick++) {   /* past the last fresh sighting: no strafe */
            think(&b, 8, &o);
            if (!o.move) { held++; why = b.stuck_why; } else hunt_at = world.tick;
        }
        CHECK(b.target == 1, "radar: still known");
        CHECK(hunt_at >= 100 + MP_BOT_WATCH_TICKS && hunt_at <= 100 + MP_BOT_WATCH_TICKS + 2 && o.move_to[0] == 10.0f, "Ranger watches 5 s from the last sighting, then hunts to where it was sensed");
        CHECK(why == MP_STUCK_WATCH && held >= MP_BOT_WATCH_TICKS - MP_BOT_FIRE_FRESH_TICKS - 2, "it stood watching, and the hold is named WATCH");
    }
    /* F-MP-NAV-CROUCH: a route link the bake marks low (WALK, PAD bit 0) is walked crouched; the next link, a fight step and an unmarked link stand */
    {
        reset(1);
        grid();
        world.nav = &nav;
        for (int k = nodes[1].first; k < nodes[1].first + nodes[1].count; k++) if (links[k].to == 2) links[k].pad = 1;   /* node 1 -> 2: under a beam */
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 3);
        b.route[0] = 1; b.route[1] = 2; b.route[2] = 3; b.route_n = 3; b.route_i = 1;
        memset(&o, 0, sizeof(o)); o.move = 1; memcpy(o.move_to, nodes[2].pos, sizeof(o.move_to));
        CHECK(mp_bot_low_link(&b, &world, &o), "1 -> 2 marked: crouched");
        b.route_i = 2; memcpy(o.move_to, nodes[3].pos, sizeof(o.move_to));
        CHECK(!mp_bot_low_link(&b, &world, &o), "2 -> 3 not marked: stands");
        b.route_i = 1; o.move_to[0] = 9.0f;
        CHECK(!mp_bot_low_link(&b, &world, &o), "a step that is not the route's: stands");
        b.route_i = 0; memcpy(o.move_to, nodes[1].pos, sizeof(o.move_to));
        CHECK(!mp_bot_low_link(&b, &world, &o), "the plan's first link (no node before it here): stands");
        world.nav = NULL; b.route_i = 1; memcpy(o.move_to, nodes[2].pos, sizeof(o.move_to));
        CHECK(!mp_bot_low_link(&b, &world, &o), "no nav: stands");
        for (int k = nodes[1].first; k < nodes[1].first + nodes[1].count; k++) links[k].pad = 0;
    }
    /* #227 CLIMB: a ladder (bake: landing 0 -> shaft 1 -> landing 2, kind WALK, PAD bit 1): the ends of a ladder link are reached in height too; on one with height to go the bot
     * pushes at the shaft's xy, looks up / down, holds its fire; the stuck watch leaves it alone; 6 s on one link drops the route */
    {
        reset(1);
        grid();
        world.nav = &nav; world.stuck_watch = 1;
        nodes[1].pos[2] = 1.5f; nodes[2].pos[2] = 3.0f;   /* the shaft halfway up, the top landing 3 wu up */
        for (int n = 0; n < 3; n++)
            for (int k = nodes[n].first; k < nodes[n].first + nodes[n].count; k++) if (n == 1 || links[k].to == 1) links[k].pad = 2;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 3);
        const float goal[3] = { 4.0f, 0.0f, 3.0f };
        b.route[0] = 0; b.route[1] = 1; b.route[2] = 2; b.route_n = 3; b.route_i = 1;
        body[0].pos[0] = 1.8f; body[0].pos[1] = 0.0f; body[0].pos[2] = 0.0f;
        world.tick = 50;
        memset(&o, 0, sizeof(o)); o.fire = 1;
        mp_bot_go(&b, &world, goal, &o); mp_bot_climb(&b, &world, &o);
        CHECK(b.route_i == 1 && o.climb == 1 && o.move_to[0] == 2.0f && o.move_to[1] == 0.0f && !o.fire, "at the foot: the shaft is not reached (1.5 wu up), it looks up at the ladder, no shot");
        body[0].pos[2] = 1.6f;
        memset(&o, 0, sizeof(o));
        mp_bot_go(&b, &world, goal, &o); mp_bot_climb(&b, &world, &o);
        CHECK(b.route_i == 2 && o.climb == 1 && o.move_to[0] == 2.0f, "past the shaft: on to the top landing, still at the ladder face (the shaft's xy)");
        for (int k = 0; k < 120; k++) { world.tick++; memset(&o, 0, sizeof(o)); mp_bot_go(&b, &world, goal, &o); mp_bot_climb(&b, &world, &o); mp_bot_stuck(&b, &world, &o); }
        CHECK(b.stuck_why == MP_STUCK_NONE && b.unstick_until <= world.tick && o.climb == 1, "4 s climbing in place: the stuck watch leaves it alone");
        body[0].pos[2] = 3.0f;
        memset(&o, 0, sizeof(o));
        mp_bot_go(&b, &world, goal, &o); mp_bot_climb(&b, &world, &o);
        CHECK(o.climb == 0 && b.climb_tick == 0 && o.move_to[0] == 4.0f, "at the top: walks to the landing");
        b.route[0] = 2; b.route[1] = 1; b.route[2] = 0; b.route_n = 3; b.route_i = 1;
        body[0].pos[0] = 2.2f;
        const float down[3] = { 0.0f, 0.0f, 0.0f };
        memset(&o, 0, sizeof(o));
        mp_bot_go(&b, &world, down, &o); mp_bot_climb(&b, &world, &o);
        CHECK(b.route_i == 1 && o.climb == -1, "down the ladder: looks down");
        int dropped = -1;
        for (int k = 0; k <= MP_BOT_CLIMB_TICKS + 1 && dropped < 0; k++) {
            world.tick++; memset(&o, 0, sizeof(o));
            mp_bot_go(&b, &world, down, &o); mp_bot_climb(&b, &world, &o);
            if (b.route_n == 0) dropped = k;
        }
        CHECK(dropped == MP_BOT_CLIMB_TICKS - 1 && b.need_route && mp_bot_unreachable(&b, world.tick) && o.climb == 0, "6 s on one ladder link: the route dropped, a new plan, the #227 roam");
        b.route[0] = 0; b.route[1] = 3; b.route_n = 2; b.route_i = 1; b.unreach_until = 0;
        body[0].pos[0] = 6.0f; body[0].pos[2] = 0.0f;
        memset(&o, 0, sizeof(o));
        const float flat[3] = { 6.0f, 0.0f, 0.0f };
        mp_bot_go(&b, &world, flat, &o); mp_bot_climb(&b, &world, &o);
        CHECK(o.climb == 0 && b.route_i == 2, "a plain link: no climb, reached in 2D as before");
        for (int n = 0; n < 3; n++) for (int k = nodes[n].first; k < nodes[n].first + nodes[n].count; k++) links[k].pad = 0;
        nodes[1].pos[2] = nodes[2].pos[2] = 0.0f;
    }
    /* #40: a walk that goes nowhere (the body does not move: a wall the nav does not know): after MP_BOT_STUCK_TICKS BLOCKED, the route and the goal dropped, a 2 wu walk a random way */
    {
        reset(1);
        grid();
        world.nav = &nav; world.stuck_watch = 1;
        pipe_z = 0.6f;   /* over the hop's way, under the jump's: the hop / crouch / around turns */
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 3);
        body[0].pos[0] = 1.0f; body[0].pos[1] = 1.0f;
        int blocked_at = -1, unstick = 0;
        int16_t goal_before = MP_NAV_NONE;
        for (world.tick = 0; world.tick < 200 && blocked_at < 0; world.tick++) {
            const int16_t g = b.goal_node;
            think(&b, 8, &o);
            if (world.tick % 30 == 0) mp_bot_plan(&b, &world, &work, 0);
            if (b.stuck_why == MP_STUCK_BLOCKED) { blocked_at = world.tick; goal_before = g; }
        }
        CHECK(blocked_at >= MP_BOT_PUSH_TICKS && blocked_at <= MP_BOT_PUSH_TICKS + MP_BOT_SPAWN_TICKS + 2, "#256: no progress for 2 s while walking: BLOCKED");
        CHECK(goal_before != MP_NAV_NONE && b.goal_node == MP_NAV_NONE && b.route_n == 0 && b.stuck_n == 1, "route and goal dropped, one recovery");
        CHECK(o.move && fabsf(shz_sqrtf((o.move_to[0] - 1.0f) * (o.move_to[0] - 1.0f) + (o.move_to[1] - 1.0f) * (o.move_to[1] - 1.0f)) - 2.0f) < 0.01f, "walks 2 wu one way");
        CHECK(o.hop && !o.crouch, "#169 S1: the first recovery hops as it sets off");
        int crouched = 0, hops = 0;
        for (int k = 0; k < MP_BOT_UNSTICK_TICKS - 1; k++) { world.tick++; think(&b, 8, &o); unstick += o.move; crouched += o.crouch; hops += o.hop; }
        CHECK(unstick == MP_BOT_UNSTICK_TICKS - 1, "for MP_BOT_UNSTICK_TICKS");
        CHECK(crouched == 0 && hops == 0, "#169 S1: one hop, standing");
        /* #169 S1: still blocked: the second recovery walks crouched the whole 0.67 s, the third turns one random way standing, the fourth hops again */
        uint8_t kind_seen[4] = { 0, 0, 0, 0 };
        int crouch_ticks = 0, crouch_moving = 0;
        for (int n = b.stuck_n; world.tick < 2000 && b.stuck_n < 4; ) {
            world.tick++; think(&b, 8, &o);
            if (world.tick % 30 == 0) mp_bot_plan(&b, &world, &work, 0);
            if (b.stuck_n != n) { n = b.stuck_n; kind_seen[n] = (uint8_t)(1 + o.hop * 2 + o.crouch * 4); }
            if (n == 2 && world.tick < b.unstick_until) { crouch_ticks++; crouch_moving += o.move && o.crouch; }
        }
        CHECK(b.stuck_n == 4, "#169 S1: blocked again (the body never moves)");
        CHECK(kind_seen[2] == 1 + 4 && kind_seen[3] == 1 && mp_bot_unstick_kind(4) == MP_UNSTICK_HOP, "#169 S1: crouch, then around (no hop, no crouch), then a hop again");
        CHECK(crouch_ticks == MP_BOT_UNSTICK_TICKS && crouch_moving == crouch_ticks, "#169 S1: the crouched walk stays down while it moves (no stand-up)");
        CHECK(mp_bot_unstick_kind(0) == MP_UNSTICK_AROUND && mp_bot_unstick_kind(1) == MP_UNSTICK_HOP && mp_bot_unstick_kind(2) == MP_UNSTICK_CROUCH && mp_bot_unstick_kind(3) == MP_UNSTICK_AROUND, "#169 S1: the turn of kinds");
        while (world.tick + 1 < b.unstick_until) { world.tick++; think(&b, 8, &o); }   /* the last recovery walk ends */
        body[0].pos[0] = 3.0f;   /* it got out: progress clears the stand-still */
        world.tick++; think(&b, 8, &o);
        CHECK(b.stuck_why == MP_STUCK_NONE, "progress: no stand-still");
        pipe_z = 1.0e9f;
        world.nav = NULL;
    }
    /* A lip under the jump's top (the way open at 0.75 wu, a floor ahead): the recovery jumps */
    {
        reset(1);
        grid();
        world.nav = &nav;
        world.stuck_watch = 1;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 3);
        body[0].pos[0] = 1.0f;
        body[0].pos[1] = 1.0f;
        int blocked = 0;
        for (world.tick = 0; world.tick < 200 && !blocked; world.tick++) {
            think(&b, 8, &o);
            if (world.tick % 30 == 0)
                mp_bot_plan(&b, &world, &work, 0);
            blocked = b.stuck_why == MP_STUCK_BLOCKED;
        }
        CHECK(blocked && o.jump && !o.hop && !o.crouch, "a clear way over a lip: one jump");
        world.tick++;
        think(&b, 8, &o);
        CHECK(o.move && !o.jump, "the jump is asked once");
        world.nav = NULL;
    }
    /* A route link marked JUMP (a floor step): pressed on it for a few ticks, the bot jumps once */
    {
        reset(1);
        grid();
        world.nav = &nav;
        world.stuck_watch = 1;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 3);
        nodes[1].pos[0] = 1.0f;
        nodes[1].pos[2] = 0.5f;
        links[0].kind = MP_LINK_JUMP;   /* node 0 to node 1 */
        b.route[0] = 1;
        b.route_n = 1;
        b.route_i = 0;
        b.route_from = 0;
        body[0].pos[0] = 0.6f;
        body[0].pos[1] = 0.0f;
        world.tick = 100;
        memset(&o, 0, sizeof(o));
        o.move = 1;
        dce_memcpy(o.move_to, nodes[1].pos, sizeof(o.move_to));
        b.stuck_walk = MP_BOT_STEP_PRESS_TICKS - 1;
        mp_bot_step_jump(&b, &world, &o);
        CHECK(!o.jump, "a step link: no jump before the walk has pressed on it");
        body[0].pos[0] = 0.2f;   /* at the step's near node: the step face is right ahead */
        b.stuck_walk = 0;
        mp_bot_step_jump(&b, &world, &o);
        CHECK(o.jump, "a step link: at its near node, one jump at once");
        o.jump = 0;
        b.hop_tick = 0;
        body[0].pos[0] = 0.6f;
        b.stuck_walk = MP_BOT_STEP_PRESS_TICKS;
        mp_bot_step_jump(&b, &world, &o);
        CHECK(o.jump && b.unstick_dir[0] > 0.99f,
              "a step link: pressed on it, one jump toward the node");
        memset(&o, 0, sizeof(o));
        o.move = 1;
        dce_memcpy(o.move_to, nodes[1].pos, sizeof(o.move_to));
        mp_bot_step_jump(&b, &world, &o);
        CHECK(!o.jump, "a step link: no second jump in the cooldown");
        world.tick += MP_BOT_STEP_COOL_TICKS;
        mp_bot_step_jump(&b, &world, &o);
        CHECK(o.jump, "a step link: it jumps again when the cooldown is over");
        memset(&o, 0, sizeof(o));
        o.move = 1;
        dce_memcpy(o.move_to, nodes[1].pos, sizeof(o.move_to));
        world.tick += MP_BOT_STEP_COOL_TICKS;
        body[0].pos[2] = 0.45f;
        mp_bot_step_jump(&b, &world, &o);
        CHECK(!o.jump, "a step link: on top of the step it does not jump");
        body[0].pos[2] = 0.0f;
        links[0].kind = MP_LINK_WALK;
        mp_bot_step_jump(&b, &world, &o);
        CHECK(!o.jump, "a plain walk link is never jumped");
        world.nav = NULL;
    }
    /* #256 (her rule 2026-11-10: a bot pushing against something goes a random way after about 1 s, never off a cliff): a wall 0.5 wu ahead (the hop's way is shut at the
     * chest), a ledge 0.5 wu to its -y side. Every recovery walks an open way with floor: not into the wall, not over the ledge. Boxed in with no floor anywhere: it stands. */
    {
        reset(1);
        world.nav = NULL; world.stuck_watch = 1;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 3);
        b.state = MP_BOT_ROAM;
        body[0].pos[0] = 1.0f; body[0].pos[1] = 1.0f;
        wall_on = 1; wall_x = 1.5f; floor_ymin = 0.5f;
        int recoveries = 0, bad = 0, first = -1, hopped = 0;
        for (world.tick = 1; world.tick < 3000 && recoveries < 24; world.tick++) {
            memset(&o, 0, sizeof(o));
            o.move = 1; o.move_to[0] = 3.0f; o.move_to[1] = 1.0f;   /* it keeps pushing at the wall */
            const uint8_t n = b.stuck_n;
            mp_bot_stuck(&b, &world, &o);
            if (b.stuck_n == n) continue;
            recoveries++;
            if (first < 0) first = world.tick;
            hopped += o.hop;
            const float dx = (o.move_to[0] - 1.0f) * 0.5f, dy = (o.move_to[1] - 1.0f) * 0.5f;
            if (!o.move || dx >= 0.25f || dy < -0.25f) bad++;
        }
        CHECK(first >= MP_BOT_PUSH_TICKS - 1 && first <= MP_BOT_PUSH_TICKS + 1, "#256: BLOCKED after 2 s of pushing");
        CHECK(recoveries == 24 && bad == 0, "#256: every recovery walks an open way with floor (not the wall, not the ledge)");
        CHECK(hopped == 0, "#256: the hop's way is shut by the wall: no hop into it");
        floor_on = 0;   /* no floor anywhere (ledges all round) */
        const uint8_t n = b.stuck_n;
        b.unstick_until = 0;
        for (int k = 0; k < MP_BOT_PUSH_TICKS; k++) { world.tick++; memset(&o, 0, sizeof(o)); o.move = 1; o.move_to[0] = 3.0f; o.move_to[1] = 1.0f; mp_bot_stuck(&b, &world, &o); }
        CHECK(b.stuck_n == n + 1 && !o.move && b.unstick_until <= world.tick, "#256: no open way with floor: it stands and tries again");
        floor_on = 1; floor_ymin = -1.0e9f; wall_on = 0;
    }
    /* #40 (her three recorded matches: 50 of 72 BOT stuck rows were a chase with route 0/0): a hunter whose target sits where no route goes walks at the wall, is BLOCKED after
     * MP_BOT_STUCK_TICKS, and (before) walked at it again at once, 22 recoveries a match. Now a BLOCKED chase holds MP_BOT_WALL_HOLD_TICKS (no hunt walk, still aiming), then hunts again */
    {
        reset(2);
        body[1].pos[0] = 10.0f; body[1].pos[1] = 1.0f;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        b.persona = 0;   /* Zealot (90): hunts */
        world.stuck_watch = 1;
        world.tick = 100;
        think(&b, 8, &o);
        wall_on = 1; wall_x = 5.0f; body[1].vel[0] = 2.0f;   /* behind the wall, on the radar every tick; the still body never gets nearer */
        int first = -1, second = -1, walked_in_hold = 0;
        for (world.tick = 100 + MP_BOT_FIRE_FRESH_TICKS + 1; world.tick < 100 + 6 * MP_BOT_WALL_HOLD_TICKS; world.tick++) {
            think(&b, 8, &o);
            if (first < 0 && b.stuck_n == 1) first = world.tick;
            if (first >= 0 && second < 0) {
                if (world.tick > first + MP_BOT_UNSTICK_TICKS && world.tick < first + MP_BOT_WALL_HOLD_TICKS && o.move) walked_in_hold++;
                if (b.stuck_n == 2) second = world.tick;
            }
        }
        CHECK(first > 0 && b.state == MP_BOT_ENGAGE, "the chase was BLOCKED once");
        CHECK(walked_in_hold == 0, "after the recovery walk it stands and holds for MP_BOT_WALL_HOLD_TICKS: no hunt walk at the wall");
        CHECK(second >= first + MP_BOT_WALL_HOLD_TICKS + MP_BOT_PUSH_TICKS - 2 && b.stuck_n <= 5, "then it hunts again (and is blocked again after 1 s): one recovery about every 6.7 s, not one a 1.7 s");
        wall_on = 0;
        body[1].vel[0] = 0.0f;
    }
    /* #40 (Lead): 8 FFA bots spread on a nav grid, the bodies walking their move_to at 2.25 wu/s (the level's walk): every bot sees an enemy and fires within 10 s */
    {
        reset(8);
        grid();
        world.nav = &nav; world.stuck_watch = 1;
        mp_bot_t crowd[8];
        mp_bot_self_t selves[8];
        mp_bot_out_t outs[8];
        int engaged_at[8], fired_at[8];
        for (int i = 0; i < 8; i++) {
            mp_bot_init(&crowd[i], i, MP_SKILL_NORMAL, 100u + (uint32_t)i);
            crowd[i].persona = (uint8_t)(i % MP_PERSONA_COUNT);
            body[i].pos[0] = (float)((i & 1) ? 22 : 0) - (float)(i & 1) * (float)(i >> 2); body[i].pos[1] = (float)((i & 2) ? 22 : 0) + (float)(i >> 2) * ((i & 2) ? -2.0f : 2.0f);
            selves[i] = self;
            const float cx = 11.0f - body[i].pos[0], cy = 11.0f - body[i].pos[1], cl = shz_sqrtf(cx * cx + cy * cy);
            selves[i].facing[0] = cx / cl; selves[i].facing[1] = cy / cl; selves[i].facing[2] = 0.0f;   /* facing the middle, as a spawn faces into the map */
            engaged_at[i] = fired_at[i] = -1;
        }
        for (world.tick = 0; world.tick < 300; world.tick++) {
            mp_bots_think(crowd, 8, &world, selves, 4, outs);
            mp_bots_plan_one(crowd, 8, &world, &work, 0);
            for (int i = 0; i < 8; i++) {
                const mp_bot_out_t *q = &outs[i];
                if (crowd[i].target != MP_NONE && crowd[i].target_eyes && engaged_at[i] < 0) engaged_at[i] = world.tick;
                if (q->fire && fired_at[i] < 0) fired_at[i] = world.tick;
                if (q->move) {
                    const float dx = q->move_to[0] - body[i].pos[0], dy = q->move_to[1] - body[i].pos[1], len = shz_sqrtf(dx * dx + dy * dy), step = 2.25f / 30.0f;
                    if (len > 0.05f) { const float k = (len < step ? len : step) / len; body[i].pos[0] += dx * k; body[i].pos[1] += dy * k; body[i].vel[0] = dx * k * 30.0f; body[i].vel[1] = dy * k * 30.0f; }
                } else body[i].vel[0] = body[i].vel[1] = 0.0f;
                const shz_vec3_t look = shz_vec3_normalize_safe(shz_vec3_sub(mp_bot_v(q->aim ? q->aim_at : q->move_to), mp_bot_eye(body[i].pos)));
                if (q->aim || q->move) { selves[i].facing[0] = look.x; selves[i].facing[1] = look.y; selves[i].facing[2] = q->aim ? look.z : 0.0f; }   /* the level turns at once here */
            }
        }
        int all = 1;
        for (int i = 0; i < 8; i++) all &= engaged_at[i] >= 0 && fired_at[i] >= 0;
        CHECK(all, "8 bots on a nav grid: every one sees an enemy and fires within 10 s");
        world.nav = NULL;
    }
    /* #40: two followers that took each other: one roams */
    {
        reset(3);
        for (int i = 0; i < 3; i++) body[i].team = 0;
        body[1].pos[0] = 2.0f; body[2].pos[0] = 40.0f;
        mp_bot_t pair[2];
        mp_bot_init(&pair[0], 0, MP_SKILL_NORMAL, 1); mp_bot_init(&pair[1], 1, MP_SKILL_NORMAL, 2);
        pair[0].persona = 3; pair[1].persona = 4;   /* Bravo, Echo: both followers; the human (player 2) is far */
        mp_bots_follow(pair, 2, &world);
        CHECK((pair[0].follow == MP_NONE) != (pair[1].follow == MP_NONE), "the pair: one follows, one roams");
        CHECK(pair[1].follow == 0, "the second follows the first");
    }

    /* hearing (actor_perception.c:2601 actor_audibility_at_point): hearing 50 wu, no target = alert x 0.7 = 35 wu; behind x 0.8 = 28; medium x 0.45; silent
     * never; past 40 wu never (actors.c:4080 clusters). A shot behind a wall and past the radar (25) is known but never fired at. */
    CHECK(mp_bot_hear_distance(50.0f, MP_SOUND_LOUD, 0, 3) == 50.0f && mp_bot_hear_distance(50.0f, MP_SOUND_LOUD, 0, 2) == 35.0f, "loud: combat x 1, alert x 0.7");
    CHECK(mp_bot_hear_distance(50.0f, MP_SOUND_LOUD, 1, 2) == 50.0f * 0.8f * 0.7f && mp_bot_hear_distance(50.0f, MP_SOUND_LOUD, 0, 1) == 50.0f * 0.4f, "behind x 0.8, mode 1 x 0.4");
    CHECK(mp_bot_hear_distance(50.0f, MP_SOUND_QUIET, 0, 3) == 50.0f * 0.2f && mp_bot_hear_distance(50.0f, MP_SOUND_MEDIUM, 0, 3) == 50.0f * 0.45f &&
          mp_bot_hear_distance(50.0f, MP_SOUND_SHOUT, 0, 3) == 50.0f * 0.7f, "quiet x 0.2, medium x 0.45, shout x 0.7");
    CHECK(mp_bot_hear_distance(50.0f, MP_SOUND_SILENT, 0, 3) == 0.0f && mp_bot_hear_distance(50.0f, 9, 0, 3) == 0.0f && mp_bot_hear_distance(0.0f, MP_SOUND_LOUD, 0, 3) == 0.0f,
          "silent, a bad volume or deaf: never");
    {
        const struct { float x, hearing; uint8_t noise, firing; int heard; const char *what; } cases[] = {
            { 30.0f, 0.0f, MP_SOUND_LOUD, 1, 0, "deaf (no perception row): nothing" },
            { 30.0f, 50.0f, MP_SOUND_LOUD, 1, 1, "loud ahead at 30 (< 35): heard" },
            { -30.0f, 50.0f, MP_SOUND_LOUD, 1, 0, "loud behind at 30 (> 28): not heard" },
            { 30.0f, 50.0f, MP_SOUND_MEDIUM, 1, 0, "medium at 30 (> 15.75): not heard" },
            { 30.0f, 50.0f, MP_SOUND_SILENT, 1, 0, "silent weapon: not heard" },
            { 30.0f, 50.0f, MP_SOUND_LOUD, 0, 0, "not firing: nothing" },
            { 39.5f, 80.0f, MP_SOUND_LOUD, 1, 1, "under 40 wu: heard" },
            { 41.0f, 80.0f, MP_SOUND_LOUD, 1, 0, "past 40 wu (the cluster cut): never" },
        };
        for (unsigned k = 0; k < sizeof(cases) / sizeof(cases[0]); k++) {
            reset(2);
            body[1].pos[0] = cases[k].x; body[1].firing = cases[k].firing; body[1].noise = cases[k].noise;
            wall_on = 1; wall_x = cases[k].x > 0.0f ? 5.0f : -5.0f;
            world.hearing = cases[k].hearing;
            mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
            world.tick = 200;
            think(&b, 8, &o);
            if (cases[k].heard) CHECK(b.target == 1 && !b.target_eyes && b.react_tick == INT32_MAX && !o.fire, cases[k].what);
            else CHECK(b.target == MP_NONE, cases[k].what);
        }
    }
    world.hearing = 0.0f;

    /* weapon pref: same value, same distance; Zealot walks to the rocket launcher, Bravo to the rifle (6 wu: within Bravo's OPPORTUNIST reach, #169 S2) */
    for (int k = 0; k < 2; k++) {
        reset(2);
        body[1].alive = 0;
        mp_item_t two[2] = { { { 6.0f, 0.0f, 0.0f }, MP_ITEM_WEAPON, 1, 5, WPN_RIFLE, 0 }, { { -6.0f, 0.0f, 0.0f }, MP_ITEM_POWER, 1, 5, WPN_ROCKET, 0 } };
        world.item = two; world.item_count = 2;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        b.persona = k ? 3 : 0;
        world.tick = 0; think(&b, 8, &o);
        world.tick = MP_BOT_SPAWN_TICKS; think(&b, 8, &o);
        CHECK(b.state == MP_BOT_ROAM && o.move && o.move_to[0] == (k ? 6.0f : -6.0f), k ? "Bravo: the rifle (x2)" : "Zealot: the rockets (x3)");
    }

    /* power timer: the rockets come back in 200 ticks: Zealot walks there now, Kilo does not; 400 ticks out is too early for anyone */
    for (int k = 0; k < 3; k++) {
        reset(2);
        body[1].alive = 0;
        mp_item_t pad = { { -10.0f, 0.0f, 0.0f }, MP_ITEM_POWER, 0, 9, WPN_ROCKET, 0 };
        world.item = &pad; world.item_count = 1;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        b.persona = k == 1 ? 5 : 0;
        world.tick = 0; think(&b, 8, &o);
        world.tick = MP_BOT_SPAWN_TICKS;
        pad.respawn_tick = world.tick + (k == 2 ? 400 : 200);
        think(&b, 8, &o);
        if (k == 0) CHECK(o.move && o.move_to[0] == -10.0f && b.goal_item == 0, "Zealot: back at the pad before it returns");
        else CHECK(!o.move && b.goal_item < 0, k == 1 ? "Kilo: no timer" : "400 ticks out: not yet");
    }
    world.item = NULL; world.item_count = 0;

    /* item mask (Lead ruling B): a bot stands on an item and takes nothing; it does not go back to it until the spot refills, across its deaths */
    {
        reset(2);
        body[1].alive = 0; body[1].pos[0] = -100.0f;
        mp_item_t two[2] = { { { 0.5f, 0.0f, 0.0f }, MP_ITEM_WEAPON, 1, 9, WPN_RIFLE, 0 }, { { 10.0f, 0.0f, 0.0f }, MP_ITEM_WEAPON, 1, 5, WPN_RIFLE, 0 } };
        world.item = two; world.item_count = 2;
        mp_bot_t bots[2];
        mp_bot_init(&bots[0], 0, MP_SKILL_NORMAL, 1);
        mp_bot_init(&bots[1], 1, MP_SKILL_NORMAL, 2);
        CHECK(!bots[0].items_done[0] && !bots[0].items_done[1], "init: nothing done");
        world.tick = 0;
        think(&bots[0], 8, &o);
        CHECK(mp_bot_item_done(&bots[0], 0) && !mp_bot_item_done(&bots[0], 1), "item under its feet: done");
        world.tick = MP_BOT_SPAWN_TICKS;
        think(&bots[0], 8, &o);
        CHECK(bots[0].state == MP_BOT_ROAM && bots[0].goal_item == 1 && o.move && o.move_to[0] == 10.0f, "roam: the other item, not the one it stood on");
        CHECK(two[0].present == 1, "took nothing: the item stays for the human");
        body[0].pos[0] = 5.0f;   /* walked off */
        world.tick++;
        think(&bots[0], 8, &o);
        CHECK(bots[0].goal_item == 1, "off the spot: still not wanted (the closer, higher value one)");
        body[0].alive = 0;
        world.tick++;
        think(&bots[0], 8, &o);
        CHECK(bots[0].state == MP_BOT_DEAD && mp_bot_item_done(&bots[0], 0), "dies: the mask stays (spot state)");
        body[0].alive = 1;
        bots[1].items_done[0] = 1u;
        mp_bots_item_refill(bots, 2, 0);
        CHECK(!mp_bot_item_done(&bots[0], 0) && !mp_bot_item_done(&bots[1], 0), "refill: every bot may want it again");
        world.tick += MP_BOT_SPAWN_TICKS + 1;
        think(&bots[0], 8, &o);
        world.tick += MP_BOT_SPAWN_TICKS + 1;
        think(&bots[0], 8, &o);
        CHECK(bots[0].goal_item == 0 && o.move_to[0] == 0.5f, "after the refill: wanted again (9 at 4.5 wu beats 5 at 5 wu)");
        /* another floor (Parity: Hang 'Em High / Midship): an item over or under the bot's head is not touched; one on its floor (a step up) is */
        mp_item_t floors[3] = { { { 5.2f, 0.0f, 1.5f }, MP_ITEM_WEAPON, 1, 9, WPN_RIFLE, 0 }, { { 5.0f, 0.3f, -1.4f }, MP_ITEM_WEAPON, 1, 9, WPN_RIFLE, 0 },
                                { { 4.8f, 0.0f, 0.3f }, MP_ITEM_WEAPON, 1, 9, WPN_RIFLE, 0 } };
        world.item = floors; world.item_count = 3;
        body[0].pos[0] = 5.0f; body[0].pos[1] = 0.0f; body[0].pos[2] = 0.0f;
        mp_bot_init(&bots[1], 0, MP_SKILL_NORMAL, 3);
        world.tick++;
        think(&bots[1], 8, &o);
        CHECK(!mp_bot_item_done(&bots[1], 0) && !mp_bot_item_done(&bots[1], 1) && mp_bot_item_done(&bots[1], 2), "floor above / below: not done; its own floor: done");
        world.item = two; world.item_count = 2;
        CHECK(!mp_bot_item_done(&bots[0], MP_BOT_ITEM_BITS), "past the mask: never masked");
        mp_bots_item_refill(bots, 2, MP_BOT_ITEM_BITS);   /* no-op, no write past the mask */
        mp_bots_item_refill(bots, 2, -1);

        /* a retreating bot passes over a done health pack */
        reset(2);
        body[1].pos[0] = 10.0f;
        mp_item_t pack[1] = { { { 0.3f, 0.2f, 0.0f }, MP_ITEM_HEALTH, 1, 5, MP_PREF_NONE, 0 } };
        world.item = pack; world.item_count = 1;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        self.health = 0.6f; self.shield = 0.0f;
        think(&b, 8, &o);
        CHECK(b.state == MP_BOT_RETREAT && mp_bot_item_done(&b, 0) && !(o.move_to[0] == 0.3f && o.move_to[1] == 0.2f), "retreat: the pack it stands on gives nothing, it flees on");
        self.health = 1.0f; self.shield = 1.0f;
    }
    world.item = NULL; world.item_count = 0;

    /* F-MP-ZANZIBAR (#52): MP_ITEMS_MAX 72 spots, Zanzibar's 65th (the camouflage) and up to the 72nd are bot-visible: the mask covers items 64..71 (word 2), refills clear them, 96 is the first bit past it */
    {
        enum { SPOTS = 72 };
        static mp_item_t many[SPOTS];
        reset(2);
        body[1].alive = 0; body[1].pos[0] = -100.0f;
        for (int i = 0; i < SPOTS; i++) { many[i] = (mp_item_t){ { 500.0f + (float)i, 500.0f, 0.0f }, MP_ITEM_WEAPON, 0, 5, WPN_RIFLE, 0 }; }   /* all away, none present */
        many[70].pos[0] = 0.5f; many[70].pos[1] = 0.0f; many[70].present = 1;   /* under its feet */
        many[71].pos[0] = 10.0f; many[71].pos[1] = 0.0f; many[71].present = 1;  /* the next goal */
        world.item = many; world.item_count = SPOTS;
        mp_bot_t bots[2];
        mp_bot_init(&bots[0], 0, MP_SKILL_NORMAL, 1);
        mp_bot_init(&bots[1], 1, MP_SKILL_NORMAL, 2);
        CHECK(sizeof(bots[0].items_done) * 8 >= SPOTS && MP_BOT_ITEM_BITS >= SPOTS, "the mask covers every spot of MP_ITEMS_MAX");
        world.tick = MP_BOT_SPAWN_TICKS;
        think(&bots[0], 8, &o);
        CHECK(mp_bot_item_done(&bots[0], 70) && !mp_bot_item_done(&bots[0], 71) && !mp_bot_item_done(&bots[0], 64) && !mp_bot_item_done(&bots[0], 6), "item 70: done (word 2); 71, 64 and 6 are not");
        CHECK(bots[0].items_done[0] == 0u && bots[0].items_done[1] == 0u && bots[0].items_done[2] == 1u << 6, "only bit 70 (word 2, bit 6) is set");
        world.tick += MP_BOT_SPAWN_TICKS;
        think(&bots[0], 8, &o);
        CHECK(bots[0].goal_item == 71 && o.move && o.move_to[0] == 10.0f, "the 72nd spot is a goal");
        bots[1].items_done[2] = 1u << 7;   /* bot 1 stood on item 71 */
        mp_bots_item_refill(bots, 2, 70);
        CHECK(!mp_bot_item_done(&bots[0], 70) && mp_bot_item_done(&bots[1], 71), "refill 70 clears 70 only");
        mp_bots_item_refill(bots, 2, 71);
        CHECK(!mp_bot_item_done(&bots[1], 71), "refill 71 clears 71");
        mp_bots_item_refill(bots, 2, SPOTS);   /* 72..95: inside the mask, no spot: harmless */
        mp_bots_item_refill(bots, 2, MP_BOT_ITEM_BITS - 1);
        mp_bots_item_refill(bots, 2, MP_BOT_ITEM_BITS);   /* no-op, no write past the mask */
        CHECK(bots[0].items_done[2] == 0u && bots[1].items_done[2] == 0u, "the refills left nothing set");
    }
    world.item = NULL; world.item_count = 0;

    /* F-MP-BOT-AMMO: ammo is wanted by a bot that is low on that gun, never otherwise; a dry bot breaks off a fight and walks to ammo, then a gun, then health */
    {
        reset(2);
        body[1].alive = 0;
        mp_item_t ammo[2] = { { { 8.0f, 0.0f, 0.0f }, MP_ITEM_AMMO, 1, 0, WPN_RIFLE, 0 }, { { 20.0f, 0.0f, 0.0f }, MP_ITEM_WEAPON, 1, 80, WPN_SHOTGUN, 0 } };
        world.item = ammo; world.item_count = 2;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 4);
        self.gun[0] = WPN_RIFLE; self.gun[1] = WPN_PISTOL; self.low = 0;
        world.tick = 0; think(&b, 8, &o); world.tick = MP_BOT_SPAWN_TICKS; think(&b, 8, &o);
        CHECK(b.goal_item == 1, "not low: the ammo pack is no goal, the gun is");
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 4);
        self.low = 1;
        world.tick = 0; think(&b, 8, &o); world.tick = MP_BOT_SPAWN_TICKS; think(&b, 8, &o);
        CHECK(b.goal_item == 0 && o.move, "low: it walks to the ammo of its gun first");
        ammo[0].wpn = WPN_ROCKET;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 4);
        world.tick = 0; think(&b, 8, &o); world.tick = MP_BOT_SPAWN_TICKS; think(&b, 8, &o);
        CHECK(b.goal_item == 1, "ammo of a gun it does not carry: not wanted");
        ammo[0].wpn = WPN_RIFLE;

        reset(2);
        body[1].pos[0] = 10.0f;
        mp_item_t dry[3] = { { { -6.0f, 3.0f, 0.0f }, MP_ITEM_HEALTH, 1, 0, MP_PREF_NONE, 0 }, { { 0.0f, -9.0f, 0.0f }, MP_ITEM_WEAPON, 1, 80, WPN_SHOTGUN, 0 },
                             { { 0.0f, 15.0f, 0.0f }, MP_ITEM_AMMO, 1, 0, WPN_PISTOL, 0 } };
        world.item = dry; world.item_count = 3;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        self.gun[0] = WPN_RIFLE; self.gun[1] = WPN_PISTOL; self.low = 2;
        think(&b, 8, &o);
        CHECK(b.state == MP_BOT_RETREAT && o.move && o.move_to[1] == 15.0f && o.aim, "both dry, full health: it breaks off for the ammo of its gun, even the far one");
        dry[2].present = 0;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        world.tick++;
        think(&b, 8, &o);
        CHECK(b.state == MP_BOT_RETREAT && o.move_to[1] == -9.0f, "no ammo up: a gun it takes");
        dry[1].value = 0;   /* a refused gun carries value 0 (mp_bot_item_row) */
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        world.tick++;
        think(&b, 8, &o);
        CHECK(b.state == MP_BOT_RETREAT && o.move_to[0] == -6.0f && o.move_to[1] == 3.0f, "no ammo, no gun: the health pack");
        self.low = 0;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        world.tick++;
        think(&b, 8, &o);
        CHECK(b.state == MP_BOT_ENGAGE, "ammo back: it fights again");
        /* nothing to reach (no item at all): the dry retreat is given up after MP_BOT_DRY_GIVEUP_TICKS, it fights on; ammo back clears the count */
        world.item = NULL; world.item_count = 0;
        self.low = 2;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        world.tick++;
        think(&b, 8, &o);
        CHECK(b.state == MP_BOT_RETREAT, "both dry, nothing to reach: it starts a retreat");
        for (int k = 0; k < MP_BOT_DRY_GIVEUP_TICKS + 2; k++) { world.tick++; think(&b, 8, &o); }
        CHECK(b.state == MP_BOT_ENGAGE && b.dry_ticks == MP_BOT_DRY_GIVEUP_TICKS, "15 s with nothing to reach: the retreat is given up, it fights");
        self.low = 1; world.tick++; think(&b, 8, &o);
        CHECK(b.dry_ticks == 0, "a gun with rounds again clears the give-up");
        world.item = dry; world.item_count = 3;
        memset(&self.gun, 0, sizeof(self.gun));
    }
    world.item = NULL; world.item_count = 0;

    /* camper anchor: Ranger takes the highest node within 20 wu of his spawn and wanders only inside 20 wu of it; Zealot anchors at his spawn's node */
    reset(2);
    body[1].alive = 0;
    grid();
    nodes[4 * GW + 4].pos[2] = 1.0f;
    world.nav = &nav;
    body[0].pos[0] = 0.2f; body[0].pos[1] = 0.1f;
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 9);
    b.persona = 2;
    world.tick = 0; think(&b, 8, &o);
    CHECK(b.anchor == 4 * GW + 4, "Ranger: the high node is his spot");
    {
        int inside = 1;
        for (int k = 0; k < 300; k++) {
            const int n = mp_bot_wander_node(&b, &world);
            if (shz_vec3_distance(mp_bot_v(nodes[n].pos), mp_bot_v(nodes[b.anchor].pos)) > 20.0f) inside = 0;
        }
        CHECK(inside, "Ranger wanders within 20 wu of it");
    }
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 9);
    b.persona = 0;
    world.tick = 0; think(&b, 8, &o);
    CHECK(b.anchor == 0, "Zealot: his spawn's node");
    nodes[4 * GW + 4].pos[2] = 0.0f;
    world.nav = NULL;

    /* Team Slayer: Bravo and Echo follow Ultra (a leader beats a nearer mate); an enemy is nobody's mate; FFA: nobody follows */
    {
        mp_bot_t t[3];
        reset(4);
        body[0].team = body[1].team = body[2].team = 0; body[3].team = 1;
        body[0].pos[0] = 0.0f; body[1].pos[0] = 1.0f; body[2].pos[0] = 12.0f; body[3].pos[0] = 0.5f;
        mp_bot_init(&t[0], 0, MP_SKILL_NORMAL, 1); t[0].persona = 3;   /* Bravo */
        mp_bot_init(&t[1], 1, MP_SKILL_NORMAL, 2); t[1].persona = 4;   /* Echo */
        mp_bot_init(&t[2], 2, MP_SKILL_NORMAL, 3); t[2].persona = 1;   /* Ultra */
        mp_bots_follow(t, 3, &world);
        CHECK(t[0].follow == 2 && t[1].follow == 2 && t[2].follow == MP_NONE, "followers take the leader, the leader follows nobody");
        body[2].alive = 0;
        mp_bots_follow(t, 3, &world);
        CHECK(t[0].follow == MP_NONE && t[1].follow == 0, "leader dead: the nearest mate; the two took each other, so the first roams (#40: a pair that follows itself stands for ever)");
        body[2].alive = 1;
        mp_bots_follow(t, 3, &world);
        body[3].alive = 0;
        t[0].state = MP_BOT_ROAM;
        mp_bot_roam(&t[0], &world, &o);
        CHECK(o.move && o.move_to[0] == 12.0f, "Bravo walks to Ultra");
        body[0].pos[0] = 9.0f;
        memset(&o, 0, sizeof(o));
        mp_bot_roam(&t[0], &world, &o);
        CHECK(!o.move, "within 4 wu: holds");
        body[1].team = 1; body[2].team = 2; body[3].team = 3;
        mp_bots_follow(t, 3, &world);
        CHECK(t[0].follow == MP_NONE && t[1].follow == MP_NONE, "FFA: no mates");
    }

    /* #40 cause 2 (Junior's cause list): the fight's short moves steer straight. A wall on the strafe side, behind a back-off, behind a grenade run: the move turns
     * within MP_BOT_LOCAL_TICKS windows instead of pressing the wall for the whole strafe span (45-105 ticks) or until MP_BOT_STUCK_TICKS. */
    {
        mp_bot_t b;
        mp_bot_out_t o;
        int worst = 0;
        for (uint32_t seed = 1; seed <= 8; seed++) {   /* strafe: a wall 0.3 wu north, the target 8 wu east */
            reset(2);
            world.stuck_watch = 1;
            body[1].pos[0] = 8.0f;
            mp_bot_init(&b, 0, MP_SKILL_NORMAL, seed);
            int run = 0;
            for (world.tick = 0; world.tick < 300; world.tick++) {
                memset(&o, 0, sizeof(o));
                think(&b, 8, &o);
                const int pressing = o.move && body[0].pos[1] >= 0.299f && o.move_to[1] > body[0].pos[1] + 0.01f;
                run = pressing ? run + 1 : 0;
                if (run > worst) worst = run;
                walk_boxed(&o, -50.0f, 50.0f, -50.0f, 0.3f);
            }
        }
        CHECK(worst <= 2 * MP_BOT_LOCAL_TICKS + 2, "strafe into a wall: the other way within two watch windows");
        reset(2);   /* back-off: the target 3 wu east, a wall 0.3 wu behind */
        world.stuck_watch = 1;
        body[1].pos[0] = 3.0f;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 5);
        int side_at = -1;
        for (world.tick = 0; world.tick < 200 && side_at < 0; world.tick++) {
            memset(&o, 0, sizeof(o));
            think(&b, 8, &o);
            walk_boxed(&o, -0.3f, 50.0f, -50.0f, 50.0f);
            if (fabsf(body[0].pos[1]) > 0.5f) side_at = (int)world.tick;
        }
        CHECK(side_at >= 0 && side_at < MP_BOT_SPAWN_TICKS + 3 * MP_BOT_LOCAL_TICKS, "backed into a wall: sidesteps within 1 s (26 ticks; before: 71, the 60-tick stuck rule)");
        reset(2);   /* grenade run: a frag at rest 2 wu east, a wall 0.3 wu west */
        world.stuck_watch = 1;
        body[1].alive = 0; body[1].pos[0] = -100.0f;
        mp_danger_t frag = { { 2.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, 5.0f, 1, MP_NONE };
        world.danger = &frag; world.danger_count = 1;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 3);
        side_at = -1;
        for (world.tick = 0; world.tick < 200 && side_at < 0; world.tick++) {
            memset(&o, 0, sizeof(o));
            think(&b, 8, &o);
            walk_boxed(&o, -0.3f, 50.0f, -50.0f, 50.0f);
            if (fabsf(body[0].pos[1]) > 0.5f) side_at = (int)world.tick;
        }
        CHECK(side_at >= 0 && side_at < MP_BOT_SPAWN_TICKS + MP_BOT_NOTICE_TICKS + 3 * MP_BOT_LOCAL_TICKS,
              "grenade run into a wall: turns 90 degrees (before: never)");
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 3);   /* still bodies (stuck_watch 0): no watch, the old straight moves */
        world.stuck_watch = 0;
        CHECK(!mp_bot_local_blocked(&b, &world, MP_LOCAL_STRAFE), "still bodies: never blocked");
    }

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

    {   /* #207: a flip row (MP_ITEM_FLIP) is wanted while the vehicle is down; claimed (respawn_tick = player + 1) it is the claimer's only */
        mp_item_t flip = { { 4.0f, 0.0f, 0.0f }, MP_ITEM_FLIP, 1, 120, MP_PREF_NONE, 0 };
        mp_bot_world_t fw;
        memset(&fw, 0, sizeof(fw));
        fw.item = &flip; fw.item_count = 1;
        mp_bot_t f1, f2;
        mp_bot_init(&f1, 1, MP_SKILL_NORMAL, 1); mp_bot_init(&f2, 2, MP_SKILL_NORMAL, 1);
        CHECK(mp_bot_item_wanted(&f1, &fw, 0) && mp_bot_item_wanted(&f2, &fw, 0), "unclaimed flip row: every bot");
        flip.respawn_tick = 2;
        CHECK(mp_bot_item_wanted(&f1, &fw, 0) && !mp_bot_item_wanted(&f2, &fw, 0), "claimed by player 1: only bot 1");
        flip.present = 0; flip.value = 0;
        CHECK(!mp_bot_item_wanted(&f1, &fw, 0), "vehicle up: nobody");
    }

    {   /* #209: a ride row (MP_ITEM_RIDE) takes the flip row's claim; a carrier wants no vehicle; nothing is a goal from a seat */
        mp_item_t ride = { { 4.0f, 0.0f, 0.0f }, MP_ITEM_RIDE, 1, 100, MP_PREF_NONE, 0 };
        mp_item_t gun = { { 4.0f, 0.0f, 0.0f }, MP_ITEM_WEAPON, 1, 80, WPN_PLASMA_RIFLE, 0 };
        mp_bot_world_t fw;
        memset(&fw, 0, sizeof(fw));
        fw.item = &ride; fw.item_count = 1;
        mp_bot_t f1, f2;
        mp_bot_init(&f1, 1, MP_SKILL_NORMAL, 1); mp_bot_init(&f2, 2, MP_SKILL_NORMAL, 1);
        CHECK(mp_bot_item_wanted(&f1, &fw, 0) && mp_bot_item_wanted(&f2, &fw, 0), "unclaimed ride row: every bot on foot");
        ride.respawn_tick = 2;
        CHECK(mp_bot_item_wanted(&f1, &fw, 0) && !mp_bot_item_wanted(&f2, &fw, 0), "claimed by player 1: only bot 1");
        ride.respawn_tick = 0; f1.carry = 1;
        CHECK(!mp_bot_item_wanted(&f1, &fw, 0) && mp_bot_item_wanted(&f2, &fw, 0), "a carrier stays on foot");
        f1.carry = 0; f1.seat = MP_SEAT_RIDE;
        CHECK(!mp_bot_item_wanted(&f1, &fw, 0), "seated: no vehicle goal");
        fw.item = &gun; f1.seat = MP_SEAT_DRIVE;
        CHECK(!mp_bot_item_wanted(&f1, &fw, 0) && mp_bot_item_wanted(&f2, &fw, 0), "at the wheel: no pickup goal either");
    }

    {   /* #229: the persona's seat (mp_bot_style.h mp_bot_seat_row, Scholar's table): a Ghost (the wheel only) for a DRIVER, not a GUNNER or a RIDER; FOOT never */
        mp_item_t ride = { { 4.0f, 0.0f, 0.0f }, MP_ITEM_RIDE, 1, 100, MP_RIDE_WHEEL, 0 };
        mp_bot_world_t fw;
        memset(&fw, 0, sizeof(fw));
        fw.item = &ride; fw.item_count = 1;
        mp_bot_t zealot, ultra, bravo, coward, kilo;
        mp_bot_init(&zealot, 1, MP_SKILL_NORMAL, 1); zealot.persona = 0;
        mp_bot_init(&ultra, 2, MP_SKILL_NORMAL, 1); ultra.persona = 1;
        mp_bot_init(&bravo, 3, MP_SKILL_NORMAL, 1); bravo.persona = 3;
        mp_bot_init(&coward, 4, MP_SKILL_NORMAL, 1); coward.persona = 10;
        mp_bot_init(&kilo, 5, MP_SKILL_NORMAL, 1); kilo.persona = MP_STYLE_KILO;
        CHECK(mp_bot_item_wanted(&zealot, &fw, 0) && !mp_bot_item_wanted(&ultra, &fw, 0) && !mp_bot_item_wanted(&bravo, &fw, 0) && !mp_bot_item_wanted(&coward, &fw, 0) &&
              mp_bot_item_wanted(&kilo, &fw, 0), "a Ghost: the drivers (Kilo a driver), not the gunner, the rider or the coward");
        ride.wpn = MP_RIDE_GUN | MP_RIDE_PASS;
        CHECK(!mp_bot_item_wanted(&kilo, &fw, 0), "Kilo: the wheel taken, no other seat");
        ride.wpn = MP_RIDE_WHEEL;
        ride.wpn = MP_RIDE_GUN | MP_RIDE_PASS;   /* a Warthog with a mate at the wheel */
        CHECK(!mp_bot_item_wanted(&zealot, &fw, 0) && mp_bot_item_wanted(&ultra, &fw, 0) && mp_bot_item_wanted(&bravo, &fw, 0) && !mp_bot_item_wanted(&coward, &fw, 0), "the wheel taken: the gunner and the rider");
        ride.wpn = MP_RIDE_PASS;
        CHECK(!mp_bot_item_wanted(&ultra, &fw, 0) && mp_bot_item_wanted(&bravo, &fw, 0), "only the side seat: the rider");
        ride.wpn = MP_RIDE_WHEEL | MP_RIDE_GUN | MP_RIDE_PASS;
        CHECK(!mp_bot_item_wanted(&coward, &fw, 0), "Coward never takes a seat");
        CHECK(mp_bot_seat_row(6)->seat == MP_SEATPREF_DRIVER && mp_bot_seat_row(6)->wait_s == 10 && mp_bot_seat_row(6)->horn, "Tango waits 10 s, answers the horn");
        CHECK(mp_bot_seat_row(MP_STYLE_KILO)->seat == MP_SEATPREF_DRIVER && mp_bot_seat_row(MP_STYLE_KILO)->wait_s == 10 && mp_bot_seat_row(MP_STYLE_KILO)->horn, "Kilo drives, waits 10 s, answers the horn");
        CHECK(mp_bot_seat_row(8)->seat == MP_SEATPREF_RIDER && !mp_bot_seat_row(8)->wait_s && mp_bot_seat_row(8)->horn, "Teabagger rides, answers the horn");
        CHECK(mp_bot_seat_row(MP_STYLE_ROWS) == NULL, "14 rows");
    }

    {   /* #229: at the wheel waiting for a mate (mp_bot_self_t.hold) it asks no move; free, it drives on */
        reset(2);
        body[1].pos[0] = 400.0f;
        self.range = 1000.0f; self.seat = MP_SEAT_DRIVE; self.hold = 1;
        mp_bot_init(&b, 0, MP_SKILL_LEGENDARY, 1);
        int moved = 0;
        for (world.tick = 10; world.tick < 60; world.tick++) { think(&b, 8, &o); moved |= o.move; turn(&o); }
        CHECK(!moved && b.stuck_why == MP_STUCK_NONE, "held: no move, no BLOCKED");
        self.hold = 0; think(&b, 8, &o);
        CHECK(o.move, "the mate is in: it drives");
    }

    {   /* #169 S5: no rocket shot inside its own splash (it backs off); the pistol fires at the same range; the rocket fires at 10 wu */
        const struct { uint8_t gun; float x; int fire; const char *what; } cases[] = {
            { WPN_ROCKET, 3.0f, 0, "#169 S5: the rocket at 3 wu: no shot" },
            { WPN_PISTOL, 3.0f, 1, "#169 S5: the pistol at 3 wu: fires" },
            { WPN_ROCKET, 10.0f, 1, "#169 S5: the rocket at 10 wu: fires" },
        };
        for (int k = 0; k < 3; k++) {
            reset(2);
            body[1].pos[0] = cases[k].x;
            self.gun[0] = cases[k].gun;
            mp_bot_init(&b, 0, MP_SKILL_LEGENDARY, 1);
            int fired = 0, back = 0;
            for (world.tick = 10; world.tick < 60; world.tick++) { think(&b, 8, &o); fired |= o.fire; back |= o.move && o.move_to[0] < body[0].pos[0]; turn(&o); }
            CHECK(fired == cases[k].fire, cases[k].what);
            if (k == 0) CHECK(back, "#169 S5: the rocket at 3 wu: backs off");
        }
        self.gun[0] = MP_PREF_NONE;
    }

    {   /* #169 S5: a rocket hopper (Zealot) with the rocket in a fight hops 21 .. 33 ticks apart; with the pistol it does not (its hop % is 0) */
        for (int k = 0; k < 2; k++) {
            reset(2);
            body[1].pos[0] = 12.0f;
            self.gun[0] = k ? WPN_PISTOL : WPN_ROCKET;
            mp_bot_init(&b, 0, MP_SKILL_LEGENDARY, 1); b.persona = 0;
            int hops = 0, last = -1, gap_ok = 1;
            for (world.tick = 10; world.tick < 310; world.tick++) {
                think(&b, 8, &o); turn(&o);
                if (!o.hop) continue;
                if (last >= 0 && (world.tick - last < MP_BOT_ROCKET_HOP_MIN || world.tick - last > MP_BOT_ROCKET_HOP_MAX)) gap_ok = 0;
                last = world.tick; hops++;
            }
            if (!k) CHECK(hops >= 8 && gap_ok, "#169 S5: the rocket: a hop every 0.7 .. 1.1 s");
            else CHECK(hops == 0, "#169 S5: the pistol: no rocket hop");
        }
        reset(2);   /* a Zerger (CHARGE) with the rocket at 3 wu: no shot, backs off (no freeze); with the shotgun it charges in */
        body[1].pos[0] = 3.0f;
        self.gun[0] = WPN_ROCKET;
        mp_bot_init(&b, 0, MP_SKILL_LEGENDARY, 1); b.persona = 11;
        { int fired = 0, back = 0; for (world.tick = 10; world.tick < 60; world.tick++) { think(&b, 8, &o); fired |= o.fire; back |= o.move && o.move_to[0] < body[0].pos[0]; turn(&o); }
          CHECK(!fired && back, "#169 S5: a Zerger with the rocket at 3 wu: no shot, backs off"); }
        reset(2);
        body[1].pos[0] = 3.0f;
        self.gun[0] = WPN_SHOTGUN;
        mp_bot_init(&b, 0, MP_SKILL_LEGENDARY, 1); b.persona = 11;
        { int in = 0; for (world.tick = 10; world.tick < 60; world.tick++) { think(&b, 8, &o); in |= o.move && o.move_to[0] > body[0].pos[0]; turn(&o); }
          CHECK(in, "#169 S5: a Zerger with the shotgun at 3 wu: charges in"); }
        CHECK(mp_bot_persona_row(6)->flags & MP_Q_ROCKETHOP && mp_bot_persona_row(11)->flags & MP_Q_ROCKETHOP && mp_bot_persona_row(11)->flags & MP_Q_CHARGE &&
              !(mp_bot_persona_row(1)->flags & MP_Q_ROCKETHOP), "#169 S5: Tango and Zerger hop with rockets, Ultra does not");
        self.gun[0] = MP_PREF_NONE;
    }

    {   /* #209: in a gun or passenger seat the bot aims and fires, never moves or throws; on foot the same bot goes for the target */
        int moved = 0, fired = 0, threw = 0;
        reset(2);
        body[1].pos[0] = 400.0f;
        self.range = 1000.0f; self.grenades = 2; self.seat = MP_SEAT_RIDE;
        mp_bot_init(&b, 0, MP_SKILL_LEGENDARY, 1);
        for (world.tick = 10; world.tick < 120; world.tick++) { think(&b, 8, &o); moved |= o.move; fired |= o.fire; threw |= o.grenade; turn(&o); }
        CHECK(!moved && fired && !threw, "a seat: aims and fires, no move, no throw");
        reset(2);
        body[1].pos[0] = 400.0f;
        mp_bot_init(&b, 0, MP_SKILL_LEGENDARY, 1);
        world.tick = 10; think(&b, 8, &o);
        CHECK(o.move, "on foot: it goes for it");
    }

    {   /* #209: at the wheel a route node counts as reached MP_BOT_DRIVE_NODE_WU off (a Warthog at speed passes it), on foot MP_BOT_NODE_WU */
        reset(1);
        grid(); world.nav = &nav;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        const float goal[3] = { 22.0f, 0.0f, 0.0f };
        memcpy(b.goal_pos, goal, sizeof(goal)); b.goal_node = (int16_t)mp_nav_nearest(&nav, goal);
        b.route[0] = 1; b.route[1] = 2; b.route_n = 2; b.route_i = 0;   /* nodes at x = 2 and 4 */
        body[0].pos[0] = 0.0f;   /* 2 wu from node 1 */
        mp_bot_go(&b, &world, goal, &o);
        CHECK(b.route_i == 0 && o.move_to[0] == 2.0f, "on foot: 2 wu off is not there");
        b.seat = MP_SEAT_DRIVE;
        mp_bot_go(&b, &world, goal, &o);
        CHECK(b.route_i == 1 && o.move_to[0] == 4.0f, "at the wheel: 2 wu off is there, on to the next");
    }

    {   /* #227 (her Boarding Action log: bots chased her across a void, route 0/0 plan_failed 1, for minutes): a hunt with no route is dropped for 5 s (it roams), then tried again */
        reset(2);
        grid(); nav.link_count = 0; for (int i = 0; i < GW * GW; i++) nodes[i].count = 0;   /* no links: no route anywhere */
        world.nav = &nav;
        body[1].pos[0] = 22.0f; body[1].pos[1] = 22.0f;
        self.range = 5.0f; self.fight = 3.0f;   /* out of range: it hunts */
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
        world.tick = 0; think(&b, 8, &o);
        world.tick = MP_BOT_SPAWN_TICKS; think(&b, 8, &o);
        CHECK(b.state == MP_BOT_ENGAGE && o.move && !mp_bot_unreachable(&b, world.tick), "out of range: hunts");
        CHECK(mp_bot_plan(&b, &world, &work, 0) == -1 && b.plan_failed, "no route to it");
        world.tick += MP_BOT_PLAN_TICKS; think(&b, 8, &o);
        CHECK(mp_bot_unreachable(&b, world.tick) && !b.plan_failed && b.state == MP_BOT_ENGAGE, "no route: the hunt is off for MP_BOT_UNREACH_TICKS, still engaged (fires if it shows)");
        const int32_t until = b.unreach_until;
        CHECK(until == world.tick + MP_BOT_UNREACH_TICKS, "5 s");
        world.tick = until - 1; CHECK(mp_bot_unreachable(&b, world.tick), "within the 5 s: off");
        world.tick = until; CHECK(!mp_bot_unreachable(&b, world.tick), "then the hunt again");
        body[0].alive = 0; think(&b, 8, &o);
        CHECK(b.unreach_until == 0, "a death clears it");
    }
    {   /* #233 (her Blood Gulch match: 'Valkyrie is just running across the map instead of bum-rushing her favourite weapon'): a hunt takes a wanted power gun first */
        reset(2);
        grid(); world.nav = &nav;
        body[1].pos[0] = 22.0f; body[1].pos[1] = 22.0f;
        self.range = 5.0f; self.fight = 3.0f;   /* out of range: it hunts */
        mp_item_t rocket = { { 6.0f, 0.0f, 0.0f }, MP_ITEM_POWER, 1, 200, WPN_ROCKET, 0 };
        world.item = &rocket; world.item_count = 1;
        for (int k = 0; k < 3; k++) {
            mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1);
            b.persona = k == 1 ? 5 : 6;   /* Tango (RUSH, rocket pref) / Kilo (OPPORTUNIST, no rocket pref) */
            self.gun[0] = k == 2 ? WPN_ROCKET : MP_PREF_NONE; self.gun[1] = MP_PREF_NONE;   /* k 2: Tango holds the rocket already */
            world.tick = 0; think(&b, 8, &o);
            world.tick = MP_BOT_SPAWN_TICKS; think(&b, 8, &o);
            CHECK(b.state == MP_BOT_ENGAGE && o.move, "out of range: hunts");
            if (k == 0) CHECK(b.goal_item == 0, "Tango: the rocket first (6 wu, nearer than the hunt)");
            else CHECK(b.goal_item == -1, k == 1 ? "Kilo: no rocket pref, not RUSH: the hunt" : "a rocket in hand: the hunt");
        }
        rocket.present = 0;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 1); b.persona = 6; self.gun[0] = MP_PREF_NONE;
        world.tick = 0; think(&b, 8, &o); world.tick = MP_BOT_SPAWN_TICKS; think(&b, 8, &o);
        CHECK(b.goal_item == -1, "a taken rocket: the hunt");
        world.item = NULL; world.item_count = 0; world.nav = NULL;
        self.gun[0] = self.gun[1] = 0;
    }
    {   /* #228 SEEK (her Blood Gulch log: the bots piled in their base): with no target a pushing persona's wander node is near the enemies, a camper / cautious one stays home */
        reset(3);
        grid(); world.nav = &nav;
        body[1].pos[0] = 22.0f; body[1].pos[1] = 22.0f; body[2].pos[0] = 20.0f; body[2].pos[1] = 22.0f;
        mp_bot_init(&b, 0, MP_SKILL_NORMAL, 7);
        int seek = 0, near = 0;
        b.persona = 0;   /* Zealot (90) */
        for (int i = 0; i < 400; i++) {
            const int n = mp_bot_seek_node(&b, &world);
            if (n < 0) continue;
            seek++;
            near += nodes[n].pos[0] + nodes[n].pos[1] > 22.0f;   /* the enemies' half of the grid */
        }
        CHECK(seek > 320 && seek < 395, "Zealot: seeks in about 90 % of its picks");
        CHECK(near > seek * 8 / 10, "a seek node lies on the enemies' side");
        static const uint8_t home[5] = { 2, 3, 7, 10, 12 };   /* Ranger (camper), Bravo (80, but its follow comes first: seeks), Walker, Coward, Hog */
        for (int k = 0; k < 5; k++) {
            b.persona = home[k];
            int any = 0;
            for (int i = 0; i < 100; i++) any += mp_bot_seek_node(&b, &world) >= 0;
            CHECK(home[k] == 3 ? any > 50 : any == 0, "campers and the cautious hold; Bravo (aggression 80) seeks when it follows nobody");
        }
        body[1].alive = body[2].alive = 0;
        b.persona = 11;   /* Zerger (100) */
        CHECK(mp_bot_seek_node(&b, &world) == -1, "no living enemy: the home wander");
        world.nav = NULL;
    }
    test_aim_spread_grows();
    test_fire_comes_in_bursts();
    test_hard_hit_panics();
    printf("mp_bot: %d failures (mp_bot_t %u B)\n", failures, (unsigned)sizeof(mp_bot_t));
    return failures != 0;
}
