/* MP admission worker. One job at a time; game-thread calls only. No gameplay
 * or frame-thread disc reads. Result contains CRC fingerprints, not assets.
 * -1 map: boot executable only before JOIN. 0..12: boot + selected CE map.
 * No target acceptance until SH-4 compile and physical I/O/lifecycle checks. */
#ifndef DCE_MP_DATA_H
#define DCE_MP_DATA_H
#include <stdint.h>
#define MP_DATA_CE_MAPS 13
typedef struct { uint32_t build, map_crc; int error; } mp_data_result_t;
int mp_data_begin(int map);             /* 0 started, -1 busy/unavailable */
int mp_data_poll(mp_data_result_t *r);  /* 0 busy, 1 success, -1 failed/cancelled; reaps completed worker */
void mp_data_cancel(void);              /* asynchronous; poll until terminal before another begin */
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
