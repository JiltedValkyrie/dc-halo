/* KallistiOS mounts /cd from the low-density contents list. On a GD-ROM that lists only the
 * small warning track, so the link wraps the call and answers with the high-density list. */
#include <stdbool.h>
#include <dc/cdrom.h>
#include "gdrom_toc.h"

#define GDROM_CAMPAIGN 1u
#define GDROM_MULTIPLAYER 2u
#define CDR_MULTIPLAYER 3u
/* The low-density area of a GD-ROM ends before this sector. The CD images here are far longer. */
#define HIGH_DENSITY_START 45150u

static int mounted;

int __real_cdrom_read_toc(cd_toc_t *toc, bool high_density);
int __wrap_cdrom_read_toc(cd_toc_t *toc, bool high_density);

/* A drive emulator may report a CD image as a GD-ROM. It has no high-density list, so the normal one
 * is used. On a real GD-ROM the read error is returned, never the warning track. */
static int read_cd_image_toc(cd_toc_t *toc, int high_error) {
    const int result = __real_cdrom_read_toc(toc, false);
    if (result != ERR_OK)
        return result;
    return TOC_LBA(toc->leadout_sector) < HIGH_DENSITY_START ? high_error : ERR_OK;
}

int __wrap_cdrom_read_toc(cd_toc_t *toc, bool high_density) {
    int type = -1;
    const int known = cdrom_get_status(NULL, &type) == ERR_OK;
    if (high_density || !known || type != CD_GDROM)
        return __real_cdrom_read_toc(toc, high_density);
    const int result = __real_cdrom_read_toc(toc, true);
    if (result == ERR_NO_DISC || result == ERR_DISC_CHG)
        return result;
    if (result != ERR_OK)
        return read_cd_image_toc(toc, result);
    mounted = 1;
    return ERR_OK;
}

int gdrom_mounted(void) {
    return mounted;
}

unsigned gdrom_disc_number(unsigned cdr_disc) {
    if (!mounted)
        return cdr_disc;
    return cdr_disc == CDR_MULTIPLAYER ? GDROM_MULTIPLAYER : GDROM_CAMPAIGN;
}
