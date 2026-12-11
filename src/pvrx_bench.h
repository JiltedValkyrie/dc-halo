#ifndef PVRX_BENCH_H
#define PVRX_BENCH_H

/* The PVR-DMA texture copy check of a test image (pvrx_bench.c): call right after pvr_init, while
 * nothing renders. Runs once a boot; needs 1 MB RAM and 512 KB video memory for its run, freed
 * after. Test images only (SERIAL_VERBOSE): a release image has no call and no code. */
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
void pvrx_bench_once(void);
#endif

#endif
