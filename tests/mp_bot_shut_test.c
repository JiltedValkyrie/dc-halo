/* Host test of src/mp_bot.h's blocked-link memory: a route link a bot was BLOCKED on is skipped
 * by its next plans, and a death opens it again. Run by tests/test_mp_engine.py. */
#define DCE_MULTIPLAYER 1
#include <stdio.h>
#include <string.h>
#include "mp_bot.h"

static int failures;
#define CHECK(c, msg)                                                       \
    do {                                                                    \
        if (!(c)) {                                                         \
            failures++;                                                     \
            fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg);    \
        }                                                                   \
    } while (0)

/* Four nodes: 0 -> 1 -> 3 is the short way (4 wu), 0 -> 2 -> 3 the long one (6 wu). */
enum {
    NODE_START,
    NODE_SHORT,
    NODE_LONG,
    NODE_GOAL,
    NODE_COUNT
};
#define LINK_COUNT 4

static mp_nav_node_t nodes[NODE_COUNT];
static mp_nav_link_t links[LINK_COUNT];
static mp_nav_t nav;
static mp_nav_work_t work;
static mp_body_t body[MP_MAX_PLAYERS];
static mp_bot_world_t world;

static void node_at(int i, float x, float y, uint16_t first, uint16_t count) {
    nodes[i].pos[0] = x;
    nodes[i].pos[1] = y;
    nodes[i].pos[2] = 0.0f;
    nodes[i].first = first;
    nodes[i].count = count;
}

static void link_to(int k, int to, float cost) {
    links[k].to = (uint16_t)to;
    links[k].kind = MP_LINK_WALK;
    links[k].cost = cost;
}

static void build(void) {
    node_at(NODE_START, 0.0f, 0.0f, 0, 2);
    node_at(NODE_SHORT, 2.0f, 0.0f, 2, 1);
    node_at(NODE_LONG, 0.0f, 3.0f, 3, 1);
    node_at(NODE_GOAL, 4.0f, 0.0f, 4, 0);
    link_to(0, NODE_SHORT, 2.0f);
    link_to(1, NODE_LONG, 3.0f);
    link_to(2, NODE_GOAL, 2.0f);
    link_to(3, NODE_GOAL, 3.0f);
    nav.nodes = nodes;
    nav.links = links;
    nav.node_count = NODE_COUNT;
    nav.link_count = LINK_COUNT;
    body[0].alive = 1;
    world.body = body;
    world.count = 1;
    world.nav = &nav;
}

static int plan(mp_bot_t *b) {
    b->goal_node = NODE_GOAL;
    memcpy(b->goal_pos, nodes[NODE_GOAL].pos, sizeof(b->goal_pos));
    return mp_bot_plan(b, &world, &work, 0);
}

int main(void) {
    mp_bot_t b;
    build();
    mp_bot_init(&b, 0, MP_SKILL_NORMAL, 7);
    CHECK(plan(&b) == 2 && b.route[0] == NODE_SHORT, "the short way first");
    mp_bot_shut_link(&b, &world);
    CHECK(b.shut[0] == 1u, "BLOCKED on its first link: link 0 shut");
    CHECK(plan(&b) == 2 && b.route[0] == NODE_LONG, "the next plan goes the long way");
    CHECK(work.shut[0] == 0u && work.shut[1] == 0u,
          "the search's shut list is cleared after the plan");
    mp_bot_shut_link(&b, &world);
    CHECK(b.shut[0] == 2u && b.shut[1] == 1u, "a second BLOCKED: both links shut, newest first");
    CHECK(plan(&b) < 0 && b.plan_failed, "no way left: the plan fails (the no-route path)");
    body[0].alive = 0;
    mp_bot_out_t o;
    int rays = 0;
    mp_bot_self_t self;
    memset(&self, 0, sizeof(self));
    mp_bot_think(&b, &world, &self, &rays, &o);
    CHECK(b.shut[0] == 0u && b.shut[1] == 0u, "a death opens them");
    printf("mp_bot_shut: %d failures\n", failures);
    return failures != 0;
}
