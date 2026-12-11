/* A scripted actor's flashlight (hs units_set_desired_flashlight_state, units.c:1564: a50's marines at night), as one frame light per unit.
 * The light is characters\marine_armored\flashlight_marine: radius 3.0 wu, falloff 20 degrees, cutoff 45 degrees, white (the dump of the tag), pushed like the Warthog's spot.
 * Halo: DCE DEPARTURES: no gel and no lens flare (a plain cone, per vertex, VRAM 0), the light sits at chest height along the facing (no marker, no aim pitch), at most
 * ACTOR_FLASHLIGHTS_MAX a frame, nearest first, OBJECT LIGHTING LIGHTS and up. A lit unit is not brighter to enemy perception (actor_perception.c:4142, :4216). Pure, host tested. */
#ifndef DCE_ACTOR_FLASHLIGHT_H
#define DCE_ACTOR_FLASHLIGHT_H

#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "dynlight.h"
#include "dce_mem.h"

#define ACTOR_FLASHLIGHTS_MAX 4
#define ACTOR_FLASHLIGHT_RADIUS 3.0f
#define ACTOR_FLASHLIGHT_COS_FALLOFF 0.9396926f
#define ACTOR_FLASHLIGHT_COS_CUTOFF 0.7071068f

/* The slot for a light dd (squared) from the camera: a free one, else the farthest kept one if this is nearer, else -1 (a full frame keeps the nearest). */
static inline int actor_flashlight_slot(float dist[ACTOR_FLASHLIGHTS_MAX], int *count, float dd) {
    int at = *count;
    if (at == ACTOR_FLASHLIGHTS_MAX) {
        int far = 0;
        for (int k = 1; k < ACTOR_FLASHLIGHTS_MAX; k++) if (dist[k] > dist[far]) far = k;
        if (dist[far] <= dd) return -1;
        at = far;
    } else (*count)++;
    dist[at] = dd;
    return at;
}

static inline void actor_flashlight_make(dynlight_frame_light_t *l, const float pos[3], float height, float yaw) {
    const shz_sincos_t s = shz_sincosf(yaw);
    dce_memset(l, 0, sizeof(*l));
    l->pos[0] = pos[0]; l->pos[1] = pos[1]; l->pos[2] = pos[2] + height * 0.7f;
    l->fwd[0] = s.cos; l->fwd[1] = s.sin;
    l->colour[0] = l->colour[1] = l->colour[2] = 1.0f;
    l->radius = ACTOR_FLASHLIGHT_RADIUS;
    l->inv_r2 = 1.0f / (ACTOR_FLASHLIGHT_RADIUS * ACTOR_FLASHLIGHT_RADIUS);
    l->brightness = 1.0f;   /* 0.299 + 0.587 + 0.114 */
    l->fscale = 1.0f / (ACTOR_FLASHLIGHT_COS_FALLOFF - ACTOR_FLASHLIGHT_COS_CUTOFF);   /* rasterizer_xbox.c :1121-1135 */
    l->foffset = -ACTOR_FLASHLIGHT_COS_CUTOFF * l->fscale;
    l->object = -1;
    l->gel = -1;
    l->flags = DYNLIGHT_F_DYNAMIC | DYNLIGHT_F_NO_SPECULAR | DYNLIGHT_F_PORT_HELD;
}

#endif
