/* tests/test_gdrom_toc.py: src/gdrom_toc.c over a model drive holding the lists of a CD-R and of
 * a GD-ROM, with KallistiOS's own cdrom_locate_data_track (KOS_LOCATE, cut from cdrom.c). */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "gdrom_toc.c"
#include KOS_LOCATE

static int drive_type, drive_status;
static int high_error;
static bool cd_image;   /* the disc is a CD image, whatever type the drive reports */
static bool asked_high, asked_low;

int cdrom_get_status(int *status, int *disc_type) {
    (void)status;
    *disc_type = drive_type;
    return drive_status;
}

static uint32_t track(uint32_t ctrl, uint32_t sector) { return ctrl << 28 | 1u << 24 | sector; }

int __real_cdrom_read_toc(cd_toc_t *toc, bool high) {
    asked_high = high;
    asked_low |= !high;
    memset(toc, 0xff, sizeof(*toc));
    if (high && high_error != ERR_OK)
        return high_error;
    if (cd_image) {   /* audio, then data */
        toc->first = 1u << 16;
        toc->last = 2u << 16;
        toc->entry[0] = track(0, 150);
        toc->entry[1] = track(4, 11852);
        toc->leadout_sector = 330000;
    } else if (high) {
        toc->first = toc->last = 3u << 16;
        toc->entry[2] = track(4, 45150);
    } else {
        toc->first = 1u << 16;
        toc->last = 2u << 16;
        toc->entry[0] = track(4, 150);
        toc->entry[1] = track(0, 750);
        toc->leadout_sector = 1276;
    }
    return ERR_OK;
}

static uint32_t mount(int type, int status) {
    cd_toc_t toc;
    drive_type = type;
    drive_status = status;
    cd_image = type != CD_GDROM;
    assert(__wrap_cdrom_read_toc(&toc, false) == ERR_OK);
    return cdrom_locate_data_track(&toc);
}

/* A drive that says GD-ROM and refuses the high-density list. */
static int refused(bool holds_cd_image, int error, cd_toc_t *toc) {
    drive_type = CD_GDROM;
    drive_status = ERR_OK;
    cd_image = holds_cd_image;
    high_error = error;
    asked_low = false;
    const int result = __wrap_cdrom_read_toc(toc, false);
    high_error = ERR_OK;
    return result;
}

static void test_refused_list(void) {
    cd_toc_t toc;
    assert(refused(true, ERR_SYS, &toc) == ERR_OK && cdrom_locate_data_track(&toc) == 11852);
    assert(!gdrom_mounted());
    assert(refused(false, ERR_SYS, &toc) == ERR_SYS);   /* a GD-ROM: never the warning track */
    assert(refused(true, ERR_DISC_CHG, &toc) == ERR_DISC_CHG && !asked_low);
    assert(refused(true, ERR_NO_DISC, &toc) == ERR_NO_DISC && !asked_low);
}

int main(void) {
    test_refused_list();
    assert(mount(CD_CDROM_XA, ERR_OK) == 11852 && !asked_high && !gdrom_mounted());
    for (unsigned n = 1; n <= 3; n++)
        assert(gdrom_disc_number(n) == n);
    assert(mount(CD_GDROM, -1) == 150 && !asked_high);   /* control: KallistiOS alone */
    assert(mount(CD_GDROM, ERR_OK) == 45150 && asked_high && gdrom_mounted());
    assert(gdrom_disc_number(1) == 1 && gdrom_disc_number(2) == 1 && gdrom_disc_number(3) == 2);
    puts("gdrom_toc ok");
    return 0;
}
