/* MP connect values, 11-05: the only connect check is the version. No disc read, no worker, no wait: begin/poll answer on the next poll from the build
 * (src/net/mp_data_kos.c, src/net_version.h). -1 map: build only, before JOIN. 0..15: build + that map's value. Game-thread calls only. */
#ifndef DCE_MP_DATA_H
#define DCE_MP_DATA_H
#include <stdint.h>
#define MP_DATA_NET_MAPS 16   /* every row of map.c mp_maps: the 13 CE maps and the 3 hosted Halo 2 maps (F-MP-MAPS-ONLINE) */
#define MP_DATA_PACK_FIRST 21   /* map.c rows 21-29, the Map Pack maps (#589; map_mp.h MAP_MP_RETAIL_COUNT, map.c asserts it): online too, but only on a disc that has the map */
#define MP_DATA_PACK_COUNT 9
/* A row a network match can name. Rows 16-20 stay offline (not booted online). Whether a Map Pack row is on THIS disc is mp_data_begin's test: a guest without it
 * gets -1 there and leaves with NET_R_MAP (mp_lobby.h), the host's menu never offers it. Pure: the lobby header and its host tests use it. */
static inline int mp_data_net_row(unsigned map) { return map < MP_DATA_NET_MAPS || (map >= MP_DATA_PACK_FIRST && map < MP_DATA_PACK_FIRST + MP_DATA_PACK_COUNT); }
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
#include "net/opence_content_kos.h"
/* Shares the SAME worker and reaping discipline. Caller owns output56B and
 * keeps it alive until terminal poll; never inspect it before that poll.
 * The worker writes only actual successful content evidence, never readiness.
 * Wrong-kind polls return -1 without reaping/consuming the other kind's job.
 * error receives NET_DATA_* on terminal native poll. */
int mp_data_begin_native(int map, opence_verified_content_t *output);
int mp_data_poll_native(int *error);
#endif
#endif
