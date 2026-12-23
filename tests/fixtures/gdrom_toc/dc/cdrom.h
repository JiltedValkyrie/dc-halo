/* Host-only shape of the KOS API used by src/gdrom_toc.c (KOS dc/cdrom.h, dc/syscalls.h). */
#ifndef TEST_GDROM_TOC_CDROM_H
#define TEST_GDROM_TOC_CDROM_H
#include <stdint.h>
#define ERR_OK 0
#define ERR_NO_DISC 1
#define ERR_DISC_CHG 2
#define ERR_SYS 3
#define CD_CDROM_XA 0x20
#define CD_GDROM 0x80
typedef struct {
    uint32_t entry[99];
    uint32_t first;
    uint32_t last;
    uint32_t leadout_sector;
} cd_toc_t;
#define TOC_LBA(n) ((n) & 0x00ffffffu)
#define TOC_CTRL(n) ((n) >> 28)
#define TOC_TRACK(n) (((n) >> 16) & 0xffu)
int cdrom_get_status(int *status, int *disc_type);
#endif
