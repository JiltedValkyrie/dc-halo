/* Opens for files that live on the disc (SH4DER-PVR tools/netload/sh4der_assetopen.h).
 * On the console: the disc first; in a development build with ASSET_PC_ROOT set, a file that is
 * not on the disc is read from that folder on the PC through dcload. A release build is disc
 * only. A path that does not start with /cd (or has no leading /) is opened as it is.
 * On a PC build (tests) these are plain stdio. */
#ifndef HALO_ASSET_OPEN_H
#define HALO_ASSET_OPEN_H
#include <stdio.h>
#ifdef _arch_dreamcast
#include "sh4der_assetopen.h"
#else
static inline FILE *sh4der_asset_fopen(const char *path, const char *mode) {
    return fopen(path, mode);
}
#endif
#endif
