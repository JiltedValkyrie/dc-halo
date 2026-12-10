/* #410 (hardware report 2026-11-15, FIREFIGHT contract 4 THE CLIFFSIDE: "her squad doesn't take the ramps up to her, they run straight at the wall below"): the way over a contract piece's
 * floor. Pure and portable (no KOS), host tested by tests/firefight_nav_test.c (tests/test_firefight_nav.py).
 *
 * Halo: DCE DEPARTURE. OpenCE paths an actor over the sbsp pathfinding surfaces and their edges (ai/path.c path_state_traverse, build_path_edges_for_surface;
 * ai/path_structure_bsp.c), which the port never exported (src/ai_nav.h: up to 131072 surfaces, memory and CPU). FIREFIGHT walked the cluster / portal graph
 * (ai_nav_path), which answers "go straight" inside one cluster: on open terrain a ramp, a ledge or a path round a cliff is invisible. The piece's own walk graph
 * (tools/assets/arena_bake.py piece_nav, from tools/assets/mp_nav_bake.py: standable cells, walk links up ramps, one-way drops, never through a sealer) is searched
 * by the MULTIPLAYER bots' A* (src/mp_nav.h). The route's nodes are thinned to the turns: a waypoint stands where walking straight from the previous one would
 * leave the route by more than FFN_LINE, so the walker goes straight between waypoints. Math: SH4ZAM. */
#ifndef DCE_FIREFIGHT_NAV_H
#define DCE_FIREFIGHT_NAV_H

#include "mp_nav.h"

#define FFN_LINE 0.5f      /* wu: a route node this far off the straight walk starts a new waypoint */
#define FFN_EXPAND 600     /* closed nodes a search at most (a piece's graph is at most 400 nodes: every search ends) */

/* Every node of route[i0 .. j] lies within FFN_LINE (xy) of the walk from p to node j. */
static inline int ffn_line_ok(const mp_nav_t *nav, const uint16_t *route, const float p[2], int i0, int j) {
    const float *q = nav->nodes[route[j]].pos;
    const shz_vec2_t a = shz_vec2_init(p[0], p[1]), d = shz_vec2_sub(shz_vec2_init(q[0], q[1]), a);
    const float len2 = shz_vec2_magnitude_sqr(d);
    for (int k = i0; k < j; k++) {
        const float *r = nav->nodes[route[k]].pos;
        const shz_vec2_t v = shz_vec2_sub(shz_vec2_init(r[0], r[1]), a);
        const float t = len2 > 1.0e-6f ? shz_clampf(shz_vec2_dot(v, d) * shz_invf(len2), 0.0f, 1.0f) : 0.0f;   /* the walk's nearest point to the node */
        if (shz_vec2_magnitude_sqr(shz_vec2_sub(v, shz_vec2_scale(d, t))) > FFN_LINE * FFN_LINE) return 0;
    }
    return 1;
}

/* Waypoints from `from` to `to` over the graph, at most max: the count (> 0), 0 when both are nearest the same node (go straight), -1 when the graph has no route. The
 * goal itself is not appended (as ai_nav_path); a search stopped by FFN_EXPAND ends at the node nearest the goal (the walker gets there and asks again). */
static inline int ffn_route(const mp_nav_t *nav, mp_nav_work_t *w, const float from[3], const float to[3], float out[][3], int max) {
    if (!nav || !w || !nav->node_count || max <= 0) return -1;
    const int a = mp_nav_nearest(nav, from), b = mp_nav_nearest(nav, to);
    if (a < 0 || b < 0) return -1;
    const int n = mp_nav_route_capped(nav, w, a, b, 0, w->route, MP_NAV_MAX, FFN_EXPAND);
    if (n <= 0) return n;
    int k = 0, i = 0;
    float p[2] = { from[0], from[1] };
    while (i < n && k < max) {
        int j = i;
        while (j + 1 < n && ffn_line_ok(nav, w->route, p, i, j + 1)) j++;
        const float *q = nav->nodes[w->route[j]].pos;
        out[k][0] = q[0]; out[k][1] = q[1]; out[k][2] = q[2];
        k++;
        p[0] = q[0]; p[1] = q[1];
        i = j + 1;
    }
    return k;
}

#endif
