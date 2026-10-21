/* Controller VMU LCDs while a level plays: each shows one of the SETTINGS / VMU SCREENS screens (menu.h VMU_SCREEN_*). */
#ifndef VMU_H
#define VMU_H

#include <stdint.h>
#include "menu.h"

typedef struct {
    float fps;
    uint32_t tris, verts, peak_tris;   /* submitted world, model and particle geometry this frame; the level's peak triangles */
    float frame_ms;                    /* frame time (frame_profile window mean) */
    unsigned worst_ms, cpu, gpu;       /* worst frame, CPU and GPU busy % (the SIMPLE overlay's numbers) */
    unsigned ram, vram;                /* used %, sys_usage */
    float x, y, z, yaw;                /* camera, world units and radians */
} vmu_stats_t;

/* Draws screens[i] (NULL: vmu_screens_defaults) on the i-th LCD in Maple enumeration order, the Halo logo on any LCD past
 * VMU_SLOTS; no VMU = no-op. stats NULL = zeros (level start). The logo is written only when that LCD was not already showing
 * it, the live screens on every call: call sparingly, maple traffic is slow. */
void vmu_screens_show(const int *screens, const vmu_stats_t *stats);
void vmu_screens_clear(void);   /* blank every LCD (level exit) */

#endif
