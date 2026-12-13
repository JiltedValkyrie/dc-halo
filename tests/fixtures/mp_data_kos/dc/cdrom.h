/* Host-only shape of the KOS API used by mp_data_kos.c. Each harness defines it. */
#ifndef TEST_MP_DATA_KOS_CDROM_H
#define TEST_MP_DATA_KOS_CDROM_H
#include <stddef.h>
#define ERR_OK 0   /* KOS dc/cdrom.h */
#define ERR_SYS 3
#define ERR_TIMEOUT 6
int cdrom_stream_progress(size_t *size);
#endif
