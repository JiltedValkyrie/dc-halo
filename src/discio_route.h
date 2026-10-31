/* Include LAST in a loader .c: its fopen / fread go through discio.h (docs/archive/campaign/DISC_LOAD_PLAN.md D1). Never in a file that streams (audio.c,
 * credits_play.c, dialogue.c, sfx.c, video.c): KOS has one CD stream, the streams keep their own stdio buffering. */
#ifndef HALO_DISCIO_ROUTE_H
#define HALO_DISCIO_ROUTE_H
#include "discio.h"
#define fopen(path, mode) disc_fopen(path, mode)
#define fread(dst, size, count, f) disc_fread(dst, size, count, f)
#endif
