/* MULTIPLAYER bot navigation: A* over a baked waypoint graph of the map's walkable floor. Pure and portable (no KOS), host tested by tests/mp_nav_test.c
 * (tests/test_mp_engine.py). Plan: docs/archive/multiplayer/MP_PORT_PLAN.md S3; tracker F15.
 *
 * DEPARTURE (bots are ; Halo CE retail has no bots). OpenCE's AI paths over the sbsp pathfinding surfaces (ai/path.c, ai/path_structure_bsp.c, up to
 * 131072 surfaces), which the port neither exports nor can afford; the campaign's src/ai_nav.c walks portal centres, which open terrain (Blood Gulch is a
 * few clusters) does not have. So the bake (S4, PC side, from the collision floors as tools/assets/arena_bake.py finds them) writes a graph of standable
 * nodes and the links a body can walk, jump down or take through a teleporter; the bot steers between the nodes with its own mover. At most MP_NAV_MAX
 * nodes; the search's work arrays are the caller's (one per match, bots search in turn). The open set is an indexed binary heap with decrease-key (each
 * node at most once in it: no capacity loss on dense graphs, Senior review 2026-11-03). Math: SH4ZAM. */
#ifndef MP_NAV_H
#define MP_NAV_H

#include <stdint.h>
#include <string.h>
#include "sh4zam/shz_sh4zam.h"
#include "dce_mem.h"

#define MP_NAV_MAX 1024   /* was 512 (Lead 2026-11-03): the reader's cap; a map's own cap is the bake's (mp_nav_bake.py MAP_NODE_CAP: Blood Gulch 512); work arrays 17 KB, heap, one per match */
#define MP_NAV_NONE (-1)
#define MP_NAV_TEL_MAX 16   /* #40: teleporter links the heuristic knows (CE maps: at most a few pairs); more: plain Dijkstra */
#define MP_NAV_SHUT 2u      /* links one search can be told to skip (a bot's blocked links) */
#define MP_NAV_Z_WEIGHT 3.0f   /* mp_nav_nearest: height counts 3x (a node on the floor above or below is not "near") */

enum { MP_LINK_WALK = 0, MP_LINK_DROP = 1, MP_LINK_JUMP = 2, MP_LINK_TELEPORT = 3 };

typedef struct { float pos[3]; uint16_t first, count; } mp_nav_node_t;   /* its links are links[first .. first + count) */
typedef struct { uint16_t to; uint8_t kind, pad; float cost; } mp_nav_link_t;   /* cost: wu of travel (a teleporter: its own small cost) */
typedef struct {
    const mp_nav_node_t *nodes; const mp_nav_link_t *links; uint16_t node_count, link_count;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    const uint8_t *blocked;   /* #569: a bit per link the search skips (Zanzibar's gate while it is closed or moving), NULL none */
#endif
} mp_nav_t;

typedef struct {   /* the search's work arrays: MP_NAV_MAX x 17 B = 17 KB, the caller's (heap, one per match) */
    float g[MP_NAV_MAX], f[MP_NAV_MAX];
    int16_t parent[MP_NAV_MAX];
    uint16_t heap[MP_NAV_MAX];
    int16_t heappos[MP_NAV_MAX];   /* where a node sits in heap[] while open */
    uint8_t state[MP_NAV_MAX];     /* 0 unseen, 1 open, 2 closed */
    uint16_t route[MP_NAV_MAX];    /* the caller's whole route buffer (mp_bot_plan: off the stack, 2 KB) */
    int expanded, partial;         /* last search: nodes closed; 1 when the expansion cap stopped it (the route then ends at the node nearest the goal) */
    /* #40 teleporter-aware heuristic (mp_nav_tel_prepare): the graph's teleporter links, found once per graph, and per search each exit's lower bound to the goal */
    const mp_nav_link_t *tel_links;   /* the graph they were found in (with tel_nodes, tel_count): another graph finds them again */
    uint16_t tel_nodes, tel_count;
    int tel_n;                        /* -1: more than MP_NAV_TEL_MAX (the search then runs as plain Dijkstra) */
    float tel_src[MP_NAV_TEL_MAX][3], tel_dst[MP_NAV_TEL_MAX][3], tel_cost[MP_NAV_TEL_MAX], tel_lb[MP_NAV_TEL_MAX];
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    uint16_t shut[MP_NAV_SHUT];       /* links the next search skips, as index + 1 (0: none) */
#endif
} mp_nav_work_t;

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* 1 when link k is one the search was told to skip (mp_bot_plan: the planning bot's
 * blocked links). */
static inline int mp_nav_link_shut(const mp_nav_work_t *w, unsigned k) {
    for (unsigned i = 0; i < MP_NAV_SHUT; i++)
        if (w->shut[i] == k + 1u)
            return 1;
    return 0;
}
#endif

static inline float mp_nav_dist(const float a[3], const float b[3]) { return shz_vec3_distance(shz_vec3_init(a[0], a[1], a[2]), shz_vec3_init(b[0], b[1], b[2])); }

/* The node nearest to p, height weighted MP_NAV_Z_WEIGHT (the caller checks it can reach it). MP_NAV_NONE for an empty graph. */
static inline int mp_nav_nearest(const mp_nav_t *nav, const float p[3]) {
    int best = MP_NAV_NONE;
    float best_d = 3.4e38f;
    for (int i = 0; i < nav->node_count; i++) {
        const float *q = nav->nodes[i].pos;
        const float d = shz_vec3_magnitude_sqr(shz_vec3_init(q[0] - p[0], q[1] - p[1], (q[2] - p[2]) * MP_NAV_Z_WEIGHT));
        if (d < best_d) { best_d = d; best = i; }
    }
    return best;
}

static inline void mp_nav_heap_set(mp_nav_work_t *w, int i, uint16_t node) { w->heap[i] = node; w->heappos[node] = (int16_t)i; }

static inline void mp_nav_heap_up(mp_nav_work_t *w, int i) {
    const uint16_t node = w->heap[i];
    while (i > 0) {
        const int up = (i - 1) / 2;
        if (w->f[w->heap[up]] <= w->f[node]) break;
        mp_nav_heap_set(w, i, w->heap[up]);
        i = up;
    }
    mp_nav_heap_set(w, i, node);
}

static inline void mp_nav_heap_down(mp_nav_work_t *w, int n, int i) {
    const uint16_t node = w->heap[i];
    for (;;) {
        const int l = 2 * i + 1, r = l + 1;
        int m = -1;
        float fm = w->f[node];
        if (l < n && w->f[w->heap[l]] < fm) { m = l; fm = w->f[w->heap[l]]; }
        if (r < n && w->f[w->heap[r]] < fm) m = r;
        if (m < 0) break;
        mp_nav_heap_set(w, i, w->heap[m]);
        i = m;
    }
    mp_nav_heap_set(w, i, node);
}

/* #40 (Junior's cause 1: teleports = 1 made every bot plan plain Dijkstra, so a 256-node capped plan to a goal 15-70 wu off ended PARTIAL at a wall-side dead end on
 * 26-112 of 120 pairs): the lower bound of the travel from p to the goal in the graph relaxed to straight lines plus its teleporters, so it stays admissible and
 * consistent with them. Per search, each teleporter exit's bound to the goal (tel_lb: Dijkstra over the exits, at most MP_NAV_TEL_MAX^2 steps); then
 * h(p) = min(|p goal|, min over k of |p src_k| + cost_k + tel_lb[k]). With no teleporter it is the straight distance. */
static inline void mp_nav_tel_prepare(const mp_nav_t *nav, mp_nav_work_t *w, const float goal[3]) {
    if (w->tel_links != nav->links || w->tel_nodes != nav->node_count || w->tel_count != nav->link_count) {
        w->tel_links = nav->links; w->tel_nodes = nav->node_count; w->tel_count = nav->link_count; w->tel_n = 0;
        for (unsigned i = 0; i < nav->node_count && w->tel_n >= 0; i++)
            for (unsigned k = nav->nodes[i].first; k < (unsigned)nav->nodes[i].first + nav->nodes[i].count && k < nav->link_count; k++) {
                if (nav->links[k].kind != MP_LINK_TELEPORT) continue;
                if (w->tel_n == MP_NAV_TEL_MAX) { w->tel_n = -1; break; }
                dce_memcpy(w->tel_src[w->tel_n], nav->nodes[i].pos, 12); dce_memcpy(w->tel_dst[w->tel_n], nav->nodes[nav->links[k].to].pos, 12);
                w->tel_cost[w->tel_n++] = nav->links[k].cost;
            }
    }
    uint8_t done[MP_NAV_TEL_MAX] = { 0 };
    for (int k = 0; k < w->tel_n; k++) w->tel_lb[k] = mp_nav_dist(w->tel_dst[k], goal);
    for (int it = 0; it < w->tel_n; it++) {
        int m = -1;
        for (int k = 0; k < w->tel_n; k++) if (!done[k] && (m < 0 || w->tel_lb[k] < w->tel_lb[m])) m = k;
        done[m] = 1;
        for (int j = 0; j < w->tel_n; j++) {   /* exit j walks to teleporter m's mouth, rides it, then m's bound */
            const float via = mp_nav_dist(w->tel_dst[j], w->tel_src[m]) + w->tel_cost[m] + w->tel_lb[m];
            if (!done[j] && via < w->tel_lb[j]) w->tel_lb[j] = via;
        }
    }
}
static inline float mp_nav_tel_h(const mp_nav_work_t *w, const float p[3], const float goal[3]) {
    float h = mp_nav_dist(p, goal);
    for (int k = 0; k < w->tel_n; k++) {
        const float via = mp_nav_dist(p, w->tel_src[k]) + w->tel_cost[k] + w->tel_lb[k];
        if (via < h) h = via;
    }
    return h;
}
static inline float mp_nav_heur(const mp_nav_work_t *w, int teleports, int dijkstra, const float p[3], const float goal[3]) {
    return dijkstra ? 0.0f : teleports ? mp_nav_tel_h(w, p, goal) : mp_nav_dist(p, goal);
}

/* A* from node `from` to node `to`: writes the node indices of the route after `from` up to and including the end into out (at most max), returns their
 * count; 0 when from == to, -1 when there is no route (or a bad index, or a route longer than max). Heuristic: straight distance (admissible: every walk or
 * drop link costs at least its length); a graph with teleporters (a teleporter's cost may be under its length): the caller passes teleports = 1 and the
 * heuristic counts them (mp_nav_tel_h), plain Dijkstra only past MP_NAV_TEL_MAX of them. max_expand > 0 caps the closed nodes (the per-plan CPU bound); when
 * it stops the search, w->partial = 1 and the route goes to the closed node with the least heuristic (the bot walks that far and plans again). */
static inline int mp_nav_route_capped(const mp_nav_t *nav, mp_nav_work_t *w, int from, int to, int teleports, uint16_t *out, int max, int max_expand) {
    const int n = nav->node_count;
    w->expanded = 0;
    w->partial = 0;
    if (from < 0 || to < 0 || from >= n || to >= n || n > MP_NAV_MAX) return -1;
    if (from == to) return 0;
    dce_memset(w->state, 0, (size_t)n);
    const float *goal = nav->nodes[to].pos;
    int heap_n = 0, end = MP_NAV_NONE;
    float end_h = 3.4e38f;
    if (teleports) mp_nav_tel_prepare(nav, w, goal);
    const int dijkstra = teleports && w->tel_n < 0;
    w->g[from] = 0.0f;
    w->f[from] = mp_nav_heur(w, teleports, dijkstra, nav->nodes[from].pos, goal);
    w->parent[from] = MP_NAV_NONE;
    w->state[from] = 1;
    mp_nav_heap_set(w, heap_n++, (uint16_t)from);
    while (heap_n > 0) {
        const int cur = w->heap[0];
        if (--heap_n > 0) { mp_nav_heap_set(w, 0, w->heap[heap_n]); mp_nav_heap_down(w, heap_n, 0); }
        w->state[cur] = 2;
        w->expanded++;
        if (cur == to) { end = to; break; }
        const float h = dijkstra ? mp_nav_dist(nav->nodes[cur].pos, goal) : w->f[cur] - w->g[cur];   /* its heuristic; plain Dijkstra: the straight distance */
        if (h < end_h) { end_h = h; end = cur; }
        if (max_expand > 0 && w->expanded >= max_expand) { w->partial = 1; break; }
        const mp_nav_node_t *c = &nav->nodes[cur];
        for (unsigned k = c->first; k < (unsigned)c->first + c->count && k < nav->link_count; k++) {
            const mp_nav_link_t *l = &nav->links[k];
            const int nx = l->to;
            if (nx >= n || w->state[nx] == 2) continue;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
            if (nav->blocked && (nav->blocked[k >> 3] >> (k & 7u) & 1u)) continue;
            if (mp_nav_link_shut(w, k))
                continue;
#endif
            const float g = w->g[cur] + l->cost;
            if (w->state[nx] == 1 && g >= w->g[nx]) continue;
            w->f[nx] = g + (w->state[nx] == 1 ? w->f[nx] - w->g[nx] : mp_nav_heur(w, teleports, dijkstra, nav->nodes[nx].pos, goal));   /* an open node keeps its heuristic */
            w->g[nx] = g;
            w->parent[nx] = (int16_t)cur;
            if (w->state[nx] == 1) mp_nav_heap_up(w, w->heappos[nx]);   /* decrease-key */
            else { w->state[nx] = 1; mp_nav_heap_set(w, heap_n, (uint16_t)nx); mp_nav_heap_up(w, heap_n); heap_n++; }
        }
    }
    if (end != to && !w->partial) return -1;   /* the open set ran dry: no route */
    if (end == from || end == MP_NAV_NONE) return w->partial ? 0 : -1;
    int len = 0;
    for (int v = end; v != from; v = w->parent[v]) len++;
    if (len > max) return -1;
    int i = len;
    for (int v = end; v != from; v = w->parent[v]) out[--i] = (uint16_t)v;
    return len;
}

static inline int mp_nav_route(const mp_nav_t *nav, mp_nav_work_t *w, int from, int to, int teleports, uint16_t *out, int max) {
    return mp_nav_route_capped(nav, w, from, to, teleports, out, max, 0);
}

/* mpnav.bin v1 (tools/assets/mp_nav_bake.py): header 12 B 'MPN1', u16 version, u16 nodes, u16 links, u16 pad; then the node and link rows in place
 * (the buffer 4-byte aligned). 0 and *nav filled, or -1 (bad magic / version / size, over MP_NAV_MAX nodes, a link span or target out of range). */
_Static_assert(sizeof(mp_nav_node_t) == 16 && sizeof(mp_nav_link_t) == 8, "mpnav.bin v1 rows (mp_nav_bake.py NODE / LINK)");
static inline int mp_nav_parse(const void *buf, uint32_t len, mp_nav_t *nav) {
    dce_memset(nav, 0, sizeof(*nav));
    if (!buf || len < 12 || ((uintptr_t)buf & 3u)) return -1;
    const uint8_t *b = (const uint8_t *)buf;
    uint16_t version, nodes, links;
    dce_memcpy(&version, b + 4, 2); dce_memcpy(&nodes, b + 6, 2); dce_memcpy(&links, b + 8, 2);
    if (memcmp(b, "MPN1", 4) != 0 || version != 1 || nodes > MP_NAV_MAX || len != 12u + nodes * 16u + links * 8u) return -1;
    const mp_nav_node_t *n = (const mp_nav_node_t *)(b + 12);
    const mp_nav_link_t *l = (const mp_nav_link_t *)(b + 12 + nodes * 16u);
    for (unsigned i = 0; i < nodes; i++)
        if ((uint32_t)n[i].first + n[i].count > links) return -1;
    for (unsigned i = 0; i < links; i++)
        if (l[i].to >= nodes || l[i].kind > MP_LINK_TELEPORT || !(l[i].cost >= 0.0f)) return -1;
    nav->nodes = n; nav->links = l; nav->node_count = nodes; nav->link_count = links;
    return 0;
}

#endif
