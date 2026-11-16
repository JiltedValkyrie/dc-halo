/* Host test of src/firefight_nav.h (#410: a contract piece's walk graph, the squad and the waves take the ramp). Run by tests/test_firefight_nav.py. */
#include <stdio.h>
#include <string.h>
#include "firefight_nav.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static mp_nav_work_t work;
static mp_nav_node_t nodes[MP_NAV_MAX];
static mp_nav_link_t links[MP_NAV_MAX * 2];
static int nn, nl;
static int adj[MP_NAV_MAX][2], adj_n[MP_NAV_MAX];

static int node(float x, float y, float z) { nodes[nn].pos[0] = x; nodes[nn].pos[1] = y; nodes[nn].pos[2] = z; adj_n[nn] = 0; return nn++; }
static void link2(int a, int b) { adj[a][adj_n[a]++] = b; adj[b][adj_n[b]++] = a; }
static mp_nav_t finish(void) {   /* walk links both ways, cost = the distance (as mp_nav_bake.py) */
    nl = 0;
    for (int i = 0; i < nn; i++) {
        nodes[i].first = (uint16_t)nl; nodes[i].count = (uint16_t)adj_n[i];
        for (int k = 0; k < adj_n[i]; k++) { links[nl].to = (uint16_t)adj[i][k]; links[nl].kind = MP_LINK_WALK; links[nl].cost = mp_nav_dist(nodes[i].pos, nodes[adj[i][k]].pos); nl++; }
    }
    mp_nav_t nav = { nodes, links, (uint16_t)nn, (uint16_t)nl };
    return nav;
}
static int at(const float p[3], float x, float y, float z) { return p[0] == x && p[1] == y && p[2] == z; }

int main(void) {
    {   /* THE CLIFFSIDE in small: a floor at z 0 along y 0, a ramp up x 8, a ledge at z 8 along y 6 (the goal straight above the wall) */
        nn = 0;
        int prev = -1;
        for (int i = 0; i <= 4; i++) { const int n = node(2.0f * i, 0, 0); if (prev >= 0) link2(prev, n); prev = n; }
        for (int i = 1; i <= 3; i++) { const int n = node(8, 2.0f * i, 2.0f * i); link2(prev, n); prev = n; }
        for (int i = 3; i >= 0; i--) { const int n = node(2.0f * i, 6, 8); link2(prev, n); prev = n; }
        const int lone = node(50, 50, 0);   /* no links */
        const mp_nav_t nav = finish();
        const float from[3] = { 0.2f, 0.1f, 0.0f }, to[3] = { 0.1f, 6.2f, 8.0f };
        float out[6][3];
        const int k = ffn_route(&nav, &work, from, to, out, 6);
        CHECK(k == 3);   /* thinned to the turns: the ramp's foot, its top, the ledge's end */
        CHECK(k == 3 && at(out[0], 8, 0, 0) && at(out[1], 8, 6, 6) && at(out[2], 0, 6, 8));
        CHECK(ffn_route(&nav, &work, from, to, out, 2) == 2 && at(out[1], 8, 6, 6));   /* the cap: the first waypoints */
        const float near0[3] = { 0.4f, -0.3f, 0.0f };
        CHECK(ffn_route(&nav, &work, from, near0, out, 6) == 0);   /* the same node: go straight */
        CHECK(ffn_route(&nav, &work, from, nodes[lone].pos, out, 6) == -1);   /* no route */
        CHECK(ffn_route(NULL, &work, from, to, out, 6) == -1);
        CHECK(ffn_route(&nav, NULL, from, to, out, 6) == -1);
        CHECK(ffn_route(&nav, &work, from, to, out, 0) == -1);
        const mp_nav_t none = { nodes, links, 0, 0 };
        CHECK(ffn_route(&none, &work, from, to, out, 6) == -1);   /* no graph: the caller's portal route */
    }
    {   /* a zigzag keeps every corner further off than FFN_LINE */
        nn = 0;
        const int a = node(0, 0, 0), b = node(4, 0, 0), c = node(4, 4, 0), d = node(8, 4, 0);
        link2(a, b); link2(b, c); link2(c, d);
        const mp_nav_t nav = finish();
        float out[6][3];
        CHECK(ffn_route(&nav, &work, nodes[a].pos, nodes[d].pos, out, 6) == 3 && at(out[0], 4, 0, 0) && at(out[1], 4, 4, 0) && at(out[2], 8, 4, 0));
    }
    {   /* a search over FFN_EXPAND nodes stops partway, toward the goal (the walker gets there and asks again) */
        nn = 0;
        int prev = -1;
        for (int i = 0; i < MP_NAV_MAX; i++) { const int n = node((float)i, (float)(i & 1) * 2.0f, 0); if (prev >= 0) link2(prev, n); prev = n; }
        const mp_nav_t nav = finish();
        float out[6][3];
        const int k = ffn_route(&nav, &work, nodes[0].pos, nodes[MP_NAV_MAX - 1].pos, out, 6);
        CHECK(k > 0 && work.partial && work.expanded == FFN_EXPAND);
        CHECK(k > 0 && out[k - 1][0] < (float)MP_NAV_MAX - 1.0f);
    }
    if (failures) return 1;
    puts("firefight_nav_test: ok");
    return 0;
}
