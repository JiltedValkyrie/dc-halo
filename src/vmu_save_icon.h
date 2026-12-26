/* Shared Halo O logo icon for Dreamcast VMU save packages (32x32 4bpp). */
#ifndef DCE_VMU_SAVE_ICON_H
#define DCE_VMU_SAVE_ICON_H

#ifdef _arch_dreamcast
#include <dc/vmu_pkg.h>

enum {
    VMU_HALO_ICON_FRAMES = 1,
    VMU_HALO_ICON_SPEED = 0
};

void vmu_halo_icon_apply(vmu_pkg_t *pkg);
#endif

#endif
