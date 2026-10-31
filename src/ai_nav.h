/* Navigation for the scenario AI over the BSP's cluster and portal graph (the data every DCBS file already carries).
 *
 * OpenCE (ai/path.c, ai/path_structure_bsp.c) searches a pathfinding structure of up to 131072 surfaces baked into the sbsp. The
 * Dreamcast has neither the memory nor the CPU time for it, and the port does not export it: this finds the chain of clusters between
 * two points (A*) and returns the portal centres as waypoints. The caller steers between them with its own collision movement.
 * Dreamcast adaptation, documented in docs/archive/campaign/CAMPAIGN_RUNTIME.md ("AI"). */
#ifndef AI_NAV_H
#define AI_NAV_H

#include <stdint.h>

#define AI_NAV_MAX_PORTALS 512

typedef struct { int16_t front, back; float centroid[3]; } ai_nav_portal_t;

typedef struct {
    const ai_nav_portal_t *portals;   /* every portal of the BSP */
    int portal_count, cluster_count;
    int (*cluster_at)(void *user, const float p[3]);   /* the cluster of a point, -1 outside */
    void *user;
    /* Optional: 1 when a portal is shut for walking right now (a closed door that will not open for a unit: locked, unpowered or not automatic). The search
     * avoids such portals; when that leaves no route it searches again through them (a script may open the door). NULL: every portal is open. */
    int (*portal_blocked)(void *user, int portal);
} ai_nav_t;

/* Waypoints from `from` to `to`: the portal centres in order (the destination itself is not appended). Returns their count, 0 when the
 * points share a cluster (go straight), -1 when there is no route (or either point is outside every cluster). At most `max`. */
int ai_nav_path(const ai_nav_t *nav, const float from[3], const float to[3], float out[][3], int max);

#endif
