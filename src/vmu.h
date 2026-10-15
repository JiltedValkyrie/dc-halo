/* Halo icon on the controller VMU LCD while a level plays. */
#ifndef VMU_H
#define VMU_H

#include <stdint.h>

void vmu_icon_show(void);    /* draw on every VMU with an LCD; no VMU = no-op */
void vmu_icon_clear(void);
/* First LCD: triangles, vertices, RAM/VRAM %. Second: XYZR (degrees), one decimal.
 * LCDs follow Maple enumeration order. Call sparingly: maple traffic. */
void vmu_diag_update(uint32_t tris, uint32_t verts, unsigned ram, unsigned vram,
                     float x, float y, float z, float yaw);

#endif
