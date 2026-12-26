/* OUTPOST's save on the VMU (outpost_save.h): the file HALOPOST, a vmu_pkg of OPS_FILE_BYTES (896: with the 128 byte package header two blocks, always the same size), written like HALOFIRE (firefight_vmu.c) and apart from it, from
 * HALOCFG and from the campaign save: a bad or missing file never touches them. No card: the session keeps the RAM copy `outpost` and outpost_store() reports -1. DEPARTURE, not OpenCE: OpenCE has no Firefight. */
#include "outpost_save.h"
#include "outpost_train.h"   /* FIELD OPS (VMU): the auto-check reads FIELDCHR from every card (outpost_train_scan) */
#include "dce_mem.h"

ops_t outpost;

#ifdef _arch_dreamcast
#include <kos.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include "vmu_save_icon.h"
#include <stdlib.h>

static maple_device_t *card(void) { return maple_enum_type(0, MAPLE_FUNC_MEMCARD); }

int outpost_load(void) {
    ops_default(&outpost);
    maple_device_t *dev = card();
    void *buf = NULL;
    int size = 0;
    if (!dev || vmufs_read(dev, OPS_FILE_NAME, &buf, &size) < 0) return -1;
    int result = -1;
    vmu_pkg_t pkg;
    if (vmu_pkg_parse(buf, (size_t)size, &pkg) == 0 && pkg.data_len >= OPS_HEADER_BYTES + OPS_BODY_BYTES) result = ops_unpack(&outpost, pkg.data, (unsigned)pkg.data_len);
    free(buf);
    return result;
}

int outpost_store(void) {
    maple_device_t *dev = card();
    if (!dev) return -1;
    uint8_t blob[OPS_FILE_BYTES];
    const unsigned n = ops_pack(&outpost, blob);
    vmu_pkg_t pkg;
    dce_memset(&pkg, 0, sizeof(pkg));
    strcpy(pkg.desc_short, "Halo OUTPOST");
    strcpy(pkg.desc_long, "OUTPOST roster, base and progress");
    strcpy(pkg.app_id, "HaloDCE");
    vmu_halo_icon_apply(&pkg);
    pkg.data = blob;
    pkg.data_len = (int)n;
    uint8_t *out = NULL;
    int out_size = 0;
    if (vmu_pkg_build(&pkg, &out, &out_size) < 0) return -1;
    const int result = vmufs_write(dev, OPS_FILE_NAME, out, out_size, VMUFS_OVERWRITE) < 0 ? -1 : 0;
    free(out);
    return result;
}
#else
int outpost_load(void) { ops_default(&outpost); return -1; }
int outpost_store(void) { return -1; }
#endif

/* FIELD OPS (VMU, docs/archive/feature/VMU_MINIGAME.md section 3): the FIELDCHR data file of every memory card (8 at most), each read as a vmu_pkg holding one 16 byte record.
 * A card without a readable record counts as ok 0 and changes nothing. The rules (identity, replay, caps, pay) are outpost_train.h's ot_check. */
#define OT_CARDS_MAX 8
#define OT_TRAIN_FILE "FIELDCHR"

#ifdef _arch_dreamcast
static int train_read(maple_device_t *dev, vchr_t *out) {
    void *buf = NULL;
    int size = 0;
    if (vmufs_read(dev, OT_TRAIN_FILE, &buf, &size) < 0) return -1;
    int result = -1;
    vmu_pkg_t pkg;
    if (vmu_pkg_parse(buf, (size_t)size, &pkg) == 0 && pkg.data_len >= VCHR_FILE_BYTES && vchr_unpack(pkg.data, out) == VCHR_OK) result = 0;
    free(buf);
    return result;
}
#endif

unsigned outpost_train_scan(ot_report_t *r) {
    vchr_card_t cards[OT_CARDS_MAX];
    unsigned n = 0;
#ifdef _arch_dreamcast
    dce_memset(cards, 0, sizeof(cards));
    for (size_t k = 0; n < OT_CARDS_MAX; k++) {
        maple_device_t *dev = maple_enum_type(k, MAPLE_FUNC_MEMCARD);
        if (!dev) break;
        cards[n].ok = (uint8_t)(train_read(dev, &cards[n].rec) == 0);
        n++;
    }
#endif
    ot_check(&outpost, cards, n, r);
    return n;
}
