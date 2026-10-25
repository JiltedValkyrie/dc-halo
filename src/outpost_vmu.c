/* OUTPOST's save on the VMU (outpost_save.h): the file HALOPOST, a vmu_pkg of OPS_FILE_BYTES (896: with the 128 byte package header two blocks, always the same size), written like HALOFIRE (firefight_vmu.c) and apart from it, from
 * HALOCFG and from the campaign save: a bad or missing file never touches them. No card: the session keeps the RAM copy `outpost` and outpost_store() reports -1. DEPARTURE, not OpenCE: OpenCE has no Firefight. */
#include "outpost_save.h"

ops_t outpost;

#ifdef _arch_dreamcast
#include <kos.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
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
    memset(&pkg, 0, sizeof(pkg));
    strcpy(pkg.desc_short, "Halo OUTPOST");
    strcpy(pkg.desc_long, "OUTPOST roster, base and progress");
    strcpy(pkg.app_id, "HaloDCE");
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
