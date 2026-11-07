/* MP connect values, her rule 11-05: the only connect check is the version. No disc read, no worker, no wait: begin/poll answer on the next poll from the build
 * (src/net/mp_data_kos.c, src/net_version.h). -1 map: build only, before JOIN. 0..15: build + that map's value. Game-thread calls only. */
#ifndef DCE_MP_DATA_H
#define DCE_MP_DATA_H
#include <stdint.h>
#define MP_DATA_NET_MAPS 16   /* every row of map.c mp_maps: the 13 CE maps and the 3 hosted Halo 2 maps (F-MP-MAPS-ONLINE) */
typedef struct { uint32_t build, map_crc; int error; } mp_data_result_t;
int mp_data_begin(int map);             /* 0 started, -1 busy/unavailable */
int mp_data_poll(mp_data_result_t *r);  /* 1 success, -1 no request */
void mp_data_cancel(void);              /* ends the request (native: asynchronous, poll until terminal) */
uint32_t mp_data_build(void);           /* this image's version value, equal or refuse (net_proto.h HELLO) */
uint32_t mp_data_map_crc(int map);      /* the wire and listing map_crc: from the version value and the map, not the disc */
#ifndef DCE_OPENCE
#define DCE_OPENCE 0
#endif
#if DCE_OPENCE
#include "net/copyleft/opence_content_kos.h"
/* Shares the SAME worker and reaping discipline. Caller owns output56B and
 * keeps it alive until terminal poll; never inspect it before that poll.
 * The worker writes only actual successful content evidence, never readiness.
 * Wrong-kind polls return -1 without reaping/consuming the other kind's job.
 * error receives NET_DATA_* on terminal native poll. */
int mp_data_begin_native(int map, opence_verified_content_t *output);
int mp_data_poll_native(int *error);
#endif
#endif
