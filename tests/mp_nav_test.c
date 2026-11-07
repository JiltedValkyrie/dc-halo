/* Host test of src/mp_nav.h (MULTIPLAYER bot routes; docs/archive/multiplayer/MP_PORT_PLAN.md S3). Run by tests/test_mp_engine.py. */
#include <stdio.h>
#include <stdlib.h>
#include "mp_nav.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

static mp_nav_work_t work;

/* Senior's review fuzz (2026-11-03, his scratch navfuzz.c, copied): 512 random nodes, 4-12 random links each, uneven costs (>= the straight distance, so
 * A* is admissible), against a plain O(n^2) Dijkstra. The old lazy-deletion heap of MP_NAV_MAX entries lost 3 of 300 reachable goals. */
#define FN 512
static mp_nav_node_t fnodes[FN];
static mp_nav_link_t flinks[FN * 12];
static int dense_fuzz(int trials, int *fail, int *bad) {
    *fail = *bad = 0;
    srand(3);
    for (int trial = 0; trial < trials; trial++) {
        int nl = 0;
        const int deg = 4 + trial % 9;
        for (int i = 0; i < FN; i++) {
            fnodes[i].pos[0] = (float)(rand() % 100); fnodes[i].pos[1] = (float)(rand() % 100); fnodes[i].pos[2] = 0;
            fnodes[i].first = (uint16_t)nl; fnodes[i].count = 0;
            for (int k = 0; k < deg; k++) {
                const int to = rand() % FN;
                if (to == i) continue;
                flinks[nl].to = (uint16_t)to; flinks[nl].kind = MP_LINK_WALK; flinks[nl].cost = 1.0f + (float)(rand() % 400) * 0.01f; nl++; fnodes[i].count++;
            }
        }
        for (int i = 0; i < FN; i++)
            for (int k = fnodes[i].first; k < fnodes[i].first + fnodes[i].count; k++) {
                const float d = mp_nav_dist(fnodes[i].pos, fnodes[flinks[k].to].pos);
                if (flinks[k].cost < d) flinks[k].cost = d;
            }
        if (trial & 1)   /* #40: teleporters, cheaper than their length (the straight distance alone is no longer a bound) */
            for (int t = 0; t < 1 + trial % MP_NAV_TEL_MAX; t++) { const int k = rand() % nl; flinks[k].kind = MP_LINK_TELEPORT; flinks[k].cost = 0.5f; }
        work.tel_links = NULL;   /* rebuilt in place: find its teleporters again */
        mp_nav_t nav = { fnodes, flinks, FN, (uint16_t)nl };
        const int s = rand() % FN, e = rand() % FN;
        static float dist[FN]; static char done[FN];
        for (int i = 0; i < FN; i++) { dist[i] = 3.4e38f; done[i] = 0; }
        dist[s] = 0;
        for (int it = 0; it < FN; it++) {
            int u = -1;
            for (int i = 0; i < FN; i++) if (!done[i] && (u < 0 || dist[i] < dist[u])) u = i;
            if (u < 0 || dist[u] > 3e38f) break;
            done[u] = 1;
            for (int k = fnodes[u].first; k < fnodes[u].first + fnodes[u].count; k++) if (dist[u] + flinks[k].cost < dist[flinks[k].to]) dist[flinks[k].to] = dist[u] + flinks[k].cost;
        }
        uint16_t r[FN];
        if (s == e) continue;
        for (int mode = trial & 1; mode < 2; mode++) {   /* A* (no teleporters only) and the teleporter-aware A* (teleports 1) */
            const int n = mp_nav_route(&nav, &work, s, e, mode, r, FN);
            const int reachable = dist[e] < 3e38f;
            if (reachable && n < 0) { (*fail)++; continue; }
            if (!reachable && n >= 0) { (*bad)++; continue; }
            if (reachable) {
                float c = 0; int cur = s;
                for (int i = 0; i < n; i++) {
                    float best = 1e30f;
                    for (int k = fnodes[cur].first; k < fnodes[cur].first + fnodes[cur].count; k++) if (flinks[k].to == r[i] && flinks[k].cost < best) best = flinks[k].cost;
                    c += best; cur = r[i];
                }
                if (r[n - 1] != e || c > dist[e] * 1.0005f + 0.01f) (*bad)++;
            }
        }
    }
    return trials;
}

/* a W x H grid of nodes 1 wu apart, 4-neighbour walk links, with an optional wall (a column x = wall_x cut but for row gap_y) */
#define GW 20
#define GH 20
static mp_nav_node_t nodes[GW * GH];
static mp_nav_link_t links[GW * GH * 4 + 4];

static int build(int wall_x, int gap_y, int teleport_a, int teleport_b) {
    int nl = 0;
    for (int y = 0; y < GH; y++)
        for (int x = 0; x < GW; x++) {
            const int i = y * GW + x;
            nodes[i].pos[0] = (float)x; nodes[i].pos[1] = (float)y; nodes[i].pos[2] = 0.0f;
            nodes[i].first = (uint16_t)nl; nodes[i].count = 0;
            const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
            for (int k = 0; k < 4; k++) {
                const int nx = x + dx[k], ny = y + dy[k];
                if (nx < 0 || ny < 0 || nx >= GW || ny >= GH) continue;
                const int crosses = wall_x >= 0 && ((x == wall_x - 1 && nx == wall_x) || (x == wall_x && nx == wall_x - 1)) && y != gap_y;
                if (crosses) continue;
                links[nl].to = (uint16_t)(ny * GW + nx); links[nl].kind = MP_LINK_WALK; links[nl].cost = 1.0f; nl++; nodes[i].count++;
            }
            if (i == teleport_a) { links[nl].to = (uint16_t)teleport_b; links[nl].kind = MP_LINK_TELEPORT; links[nl].cost = 0.5f; nl++; nodes[i].count++; }
        }
    return nl;
}

static float route_cost(const mp_nav_t *nav, int from, const uint16_t *r, int n) {
    float c = 0.0f;
    int cur = from;
    for (int i = 0; i < n; i++) {
        const mp_nav_node_t *nd = &nav->nodes[cur];
        float best = -1.0f;
        for (int k = nd->first; k < nd->first + nd->count; k++) if (nav->links[k].to == r[i]) best = nav->links[k].cost;
        if (best < 0.0f) return -1.0f;   /* not a link */
        c += best; cur = r[i];
    }
    return c;
}

int main(void) {
    uint16_t r[MP_NAV_MAX];
    mp_nav_t nav = { nodes, links, GW * GH, (uint16_t)build(-1, -1, -1, -1) };
    const int a = 0, b = GH * GW - 1;
    int n = mp_nav_route(&nav, &work, a, b, 0, r, MP_NAV_MAX);
    CHECK(n == (GW - 1) + (GH - 1) && r[n - 1] == b && route_cost(&nav, a, r, n) == (float)n, "open grid: the Manhattan route, every step a link");
    CHECK(mp_nav_route(&nav, &work, a, a, 0, r, MP_NAV_MAX) == 0, "same node: 0");
    CHECK(mp_nav_route(&nav, &work, a, 9999, 0, r, MP_NAV_MAX) == -1, "bad index: -1");
    CHECK(mp_nav_route(&nav, &work, a, b, 0, r, 5) == -1, "route longer than out: -1");
    /* a wall at x = 10 with one gap at y = 15: the route goes through the gap */
    nav.link_count = (uint16_t)build(10, 15, -1, -1);
    const int left = 5 * GW + 2, right = 5 * GW + 17;
    n = mp_nav_route(&nav, &work, left, right, 0, r, MP_NAV_MAX);
    int through_gap = 0;
    for (int i = 0; i < n; i++) if (r[i] == 15 * GW + 10) through_gap = 1;
    CHECK(n == 15 + 20 && through_gap && route_cost(&nav, left, r, n) == (float)n, "wall: round by the gap (15 across + 2 x 10 up and down)");
    /* no gap: no route */
    nav.link_count = (uint16_t)build(10, -5, -1, -1);
    CHECK(mp_nav_route(&nav, &work, left, right, 0, r, MP_NAV_MAX) == -1, "walled off: -1");
    /* a teleporter across the wall: Dijkstra (teleports 1) takes it */
    const int tp_a = 5 * GW + 3, tp_b = 5 * GW + 16;
    nav.link_count = (uint16_t)build(10, -5, tp_a, tp_b);
    n = mp_nav_route(&nav, &work, left, right, 1, r, MP_NAV_MAX);
    CHECK(n == 3 && r[0] == tp_a && r[1] == tp_b && r[2] == right, "teleporter: walk 1, teleport, walk 1");
    /* #40: the heuristic counts the teleporter, so a capped plan goes straight to it: 8 closed nodes reach the far side (plain Dijkstra closes every node within 2 wu first) */
    n = mp_nav_route_capped(&nav, &work, left, right, 1, r, MP_NAV_MAX, 8);
    CHECK(work.partial == 0 && n == 3 && r[1] == tp_b && work.expanded <= 5, "teleporter, cap 8: the whole route, a few closed nodes");
    CHECK(work.tel_n == 1 && work.tel_lb[0] == 1.0f, "one teleporter, its exit 1 wu from the goal");
    work.tel_links = NULL;
    /* nearest node */
    const float p[3] = { 3.4f, 7.6f, 0.2f };
    CHECK(mp_nav_nearest(&nav, p) == 8 * GW + 3, "nearest node");
    /* random graphs: A* cost equals Dijkstra cost (admissible heuristic) */
    srand(7);
    int agree = 1;
    for (int t = 0; t < 200; t++) {
        nav.link_count = (uint16_t)build(1 + rand() % (GW - 2), rand() % GH, -1, -1);
        const int s = rand() % (GW * GH), e = rand() % (GW * GH);
        uint16_t r2[MP_NAV_MAX];
        const int n1 = mp_nav_route(&nav, &work, s, e, 0, r, MP_NAV_MAX), n2 = mp_nav_route(&nav, &work, s, e, 1, r2, MP_NAV_MAX);
        if (n1 != n2 || (n1 > 0 && route_cost(&nav, s, r, n1) != route_cost(&nav, s, r2, n2))) agree = 0;
    }
    CHECK(agree, "A* = Dijkstra on 200 walled grids");
    /* dense graphs: every reachable goal found, at the Dijkstra cost (indexed heap, decrease-key) */
    int fail, bad;
    dense_fuzz(300, &fail, &bad);
    CHECK(fail == 0 && bad == 0, "dense fuzz: 300 x 512 nodes, no lost route, no over-cost route");
    /* the expansion cap: a partial route toward the goal, marked partial */
    nav.link_count = (uint16_t)build(-1, -1, -1, -1);
    n = mp_nav_route_capped(&nav, &work, 0, GH * GW - 1, 0, r, MP_NAV_MAX, 16);
    CHECK(work.partial == 1 && work.expanded == 16 && n > 0 && r[n - 1] != GH * GW - 1, "cap 16: partial route");
    CHECK(n > 0 && mp_nav_dist(nodes[r[n - 1]].pos, nodes[GH * GW - 1].pos) < mp_nav_dist(nodes[0].pos, nodes[GH * GW - 1].pos), "... ending nearer the goal");
    n = mp_nav_route_capped(&nav, &work, 0, GH * GW - 1, 0, r, MP_NAV_MAX, 4096);
    CHECK(work.partial == 0 && n == (GW - 1) + (GH - 1), "a cap past the graph: the whole route");
    /* nearest: height weighted (a node 2 wu below is farther than one 4 wu across) */
    nodes[0].pos[0] = 0; nodes[0].pos[1] = 0; nodes[0].pos[2] = -2.0f;
    const float q[3] = { 0.0f, 0.0f, 0.0f };
    const int near = mp_nav_nearest(&nav, q);
    CHECK(near != 0 && nodes[near].pos[2] == 0.0f, "nearest: the floor node, not the one 2 wu below");
    nodes[0].pos[2] = 0.0f;
    printf("mp_nav: %d failures\n", failures);
    return failures != 0;
}
