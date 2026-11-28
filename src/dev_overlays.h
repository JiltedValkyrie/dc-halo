/* DEV_OVERLAYS (F-RAM-DEV-OVERLAYS, her 2026-11-27): the dev screens (DEBUG INFO stats and its VERBOSE / KOS panels, the CAMDIAG rows, the ocean DEBUG panel) are compiled only into a
 * PARITYTEST / dev image. Makefile / mk/mp.mk: DEV_OVERLAYS defaults to SERIAL_VERBOSE (a CDI_OUT name holding PARITYTEST), `make DEV_OVERLAYS=1` overrides; a release image gets 0 and its
 * code for them is dropped (constant guards at the call sites, the callees go unreferenced). The achievement toast, the SAVING corner and the OUTPOST PROFILE page are player screens, not here. */
#ifndef DCE_DEV_OVERLAYS_H
#define DCE_DEV_OVERLAYS_H
#include "serial_tier.h"

#ifndef DEV_OVERLAYS
#define DEV_OVERLAYS SERIAL_VERBOSE
#endif
#endif
