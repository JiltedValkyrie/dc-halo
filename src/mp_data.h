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
#endif
