#include <math.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "ai_nav.h"
#include "dce_mem.h"

static float dist3(const float a[3], const float b[3]) {
    shz_vec3_t d = shz_vec3_sub(shz_vec3_init(a[0], a[1], a[2]), shz_vec3_init(b[0], b[1], b[2]));
    return shz_sqrtf(shz_vec3_dot(d, d));
}

/* A* over portals: the state is "standing in portal p". From a portal you step into the cluster on its far side and out through any of
 * that cluster's other portals; the cost is the distance between the portal centres. The start joins every portal of its cluster, the
 * goal is reached from every portal of its cluster. */
unsigned ai_nav_path_calls;   /* searches made since the program started: the port's dearest AI call; host tests count them (declare it extern), not game state */

static int nav_search(const ai_nav_t *nav, const float from[3], const float to[3], float out[][3], int max, int avoid_shut);

int ai_nav_path(const ai_nav_t *nav, const float from[3], const float to[3], float out[][3], int max) {
    ai_nav_path_calls++;
    int n = nav->portal_blocked ? nav_search(nav, from, to, out, max, 1) : -1;
    return n >= 0 ? n : nav_search(nav, from, to, out, max, 0);   /* nothing round a shut door: the route through it (a script may open it) */
}

static int nav_search(const ai_nav_t *nav, const float from[3], const float to[3], float out[][3], int max, int avoid_shut) {
    int start = nav->cluster_at(nav->user, from), goal = nav->cluster_at(nav->user, to);
    if (start < 0 || goal < 0) return -1;
    if (start == goal) return 0;
    if (nav->portal_count <= 0 || nav->portal_count > AI_NAV_MAX_PORTALS) return -1;
    static float g_cost[AI_NAV_MAX_PORTALS], f_cost[AI_NAV_MAX_PORTALS];
    static int16_t parent[AI_NAV_MAX_PORTALS];
    static uint8_t state[AI_NAV_MAX_PORTALS];   /* 0 unseen, 1 open, 2 closed */
    static int16_t via_cluster[AI_NAV_MAX_PORTALS];   /* the cluster this portal was entered into */
    int n = nav->portal_count;
    for (int p = 0; p < n; p++) { g_cost[p] = 1e30f; f_cost[p] = 1e30f; parent[p] = -1; state[p] = 0; via_cluster[p] = -1; }
    for (int p = 0; p < n; p++) {
        const ai_nav_portal_t *pt = &nav->portals[p];
        int other;
        if (pt->front == start) other = pt->back;
        else if (pt->back == start) other = pt->front;
        else continue;
        if (other < 0 || (avoid_shut && nav->portal_blocked(nav->user, p))) continue;
        g_cost[p] = dist3(from, pt->centroid);
        f_cost[p] = g_cost[p] + dist3(pt->centroid, to);
        via_cluster[p] = (int16_t)other;
        state[p] = 1;
    }
    int found = -1;
    for (int guard = 0; guard < n * 4; guard++) {
        int best = -1;
        for (int p = 0; p < n; p++)
            if (state[p] == 1 && (best < 0 || f_cost[p] < f_cost[best])) best = p;
        if (best < 0) break;
        if (via_cluster[best] == goal) { found = best; break; }
        state[best] = 2;
        int cluster = via_cluster[best];
        for (int q = 0; q < n; q++) {
            if (q == best || state[q] == 2) continue;
            const ai_nav_portal_t *pq = &nav->portals[q];
            int other;
            if (pq->front == cluster) other = pq->back;
            else if (pq->back == cluster) other = pq->front;
            else continue;
            if (other < 0 || (avoid_shut && nav->portal_blocked(nav->user, q))) continue;
            float cost = g_cost[best] + dist3(nav->portals[best].centroid, pq->centroid);
            if (cost >= g_cost[q]) continue;
            g_cost[q] = cost;
            f_cost[q] = cost + dist3(pq->centroid, to);
            parent[q] = (int16_t)best;
            via_cluster[q] = (int16_t)other;
            state[q] = 1;
        }
    }
    if (found < 0) return -1;
    int chain[AI_NAV_MAX_PORTALS], count = 0;
    for (int p = found; p >= 0 && count < AI_NAV_MAX_PORTALS; p = parent[p]) chain[count++] = p;
    int written = 0;
    for (int k = count - 1; k >= 0 && written < max; k--)
        dce_memcpy(out[written++], nav->portals[chain[k]].centroid, 3 * sizeof(float));
    return written;
}
