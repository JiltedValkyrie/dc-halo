/* Halo icon on the controller VMU LCD while a level plays. */
#ifndef VMU_H
#define VMU_H

void vmu_icon_show(void);    /* draw on every VMU with an LCD; no VMU = no-op */
void vmu_icon_clear(void);

#endif
