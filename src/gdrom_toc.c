/* KallistiOS mounts /cd from the low-density contents list. On a GD-ROM that lists only the
 * small warning track, so the link wraps the call and answers with the high-density list. */
#include <stdbool.h>
#include <dc/cdrom.h>
#include "gdrom_toc.h"

#define GDROM_CAMPAIGN 1u
#define GDROM_MULTIPLAYER 2u
#define CDR_MULTIPLAYER 3u

static int mounted;

int __real_cdrom_read_toc(cd_toc_t *toc, bool high_density);
int __wrap_cdrom_read_toc(cd_toc_t *toc, bool high_density);

int __wrap_cdrom_read_toc(cd_toc_t *toc, bool high_density) {
    int type = -1;
    const int known = cdrom_get_status(NULL, &type) == ERR_OK;
    if (high_density || !known || type != CD_GDROM)
        return __real_cdrom_read_toc(toc, high_density);
    const int result = __real_cdrom_read_toc(toc, true);
    if (result == ERR_OK)
        mounted = 1;
    return result;
}

int gdrom_mounted(void) {
    return mounted;
}

unsigned gdrom_disc_number(unsigned cdr_disc) {
    if (!mounted)
        return cdr_disc;
    return cdr_disc == CDR_MULTIPLAYER ? GDROM_MULTIPLAYER : GDROM_CAMPAIGN;
}
