/* Free-fly viewer for converted a10 BSP sections (DCBS) with PVR textures from bitmaps.pak. */
#ifndef HALO_LEVEL_H
#define HALO_LEVEL_H

/* Loads /cd/a10/bsp/<name>.dcb and runs a fly-through until START is pressed. Returns 0 on exit, -1 if the assets are missing. */
int level_view(const char *name);

#endif
