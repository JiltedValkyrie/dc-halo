/* Host-only shape of the KOS API used by mp_data_kos.c. Each harness defines it. */
#ifndef TEST_MP_DATA_KOS_CDROM_H
#define TEST_MP_DATA_KOS_CDROM_H
#define CD_STATUS_OPEN 6
#define CD_STATUS_NO_DISC 7
int cdrom_get_status(int *status, int *disc_type);
#endif
