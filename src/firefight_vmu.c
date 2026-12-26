/* FIREFIGHT's record on the VMU (firefight_record.h): the file HALOFIRE, a vmu_pkg of 492 bytes at most (the 128 byte package header makes 620: two blocks, always the same size once sixteen runs are kept), written like HALOCFG (settings.c) and apart from it: a bad or
 * missing file never touches the settings or the campaign save, and HALOCFG stays at its version. DEPARTURE, not OpenCE: OpenCE has no Firefight. */
#include "firefight_record.h"
#include "firefight_vmu.h"
#include "dce_mem.h"

#ifdef _arch_dreamcast
#include <kos.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include "vmu_save_icon.h"
#include <stdlib.h>

static maple_device_t *card(void) { return maple_enum_type(0, MAPLE_FUNC_MEMCARD); }

int firefight_vmu_load(ffr_table_t *t) {
    dce_memset(t, 0, sizeof(*t));
    maple_device_t *dev = card();
    void *buf = NULL;
    int size = 0;
    if (!dev || vmufs_read(dev, FFR_FILE_NAME, &buf, &size) < 0) return -1;
    int result = -1;
    vmu_pkg_t pkg;
    if (vmu_pkg_parse(buf, (size_t)size, &pkg) == 0 && pkg.data_len >= 12 && pkg.data_len <= (int)FFR_FILE_MAX) {
        /* the package pads its data to the block: the file's own size is its count */
        const uint8_t *d = pkg.data;
        const unsigned want = 12u + (unsigned)d[4] * FFR_ENTRY_BYTES;
        result = want <= (unsigned)pkg.data_len ? ffr_unpack(t, d, want) : -1;
    }
    free(buf);
    return result;
}

int firefight_vmu_save(const ffr_table_t *t) {
    maple_device_t *dev = card();
    if (!dev) return -1;
    uint8_t blob[FFR_FILE_MAX];
    const unsigned n = ffr_pack(t, blob);
    vmu_pkg_t pkg;
    dce_memset(&pkg, 0, sizeof(pkg));
    strcpy(pkg.desc_short, "Halo OUTPOST");
    strcpy(pkg.desc_long, "OUTPOST FIREFIGHT high scores");
    strcpy(pkg.app_id, "HaloDCE");
    vmu_halo_icon_apply(&pkg);
    pkg.data = blob;
    pkg.data_len = (int)n;
    uint8_t *out = NULL;
    int out_size = 0;
    if (vmu_pkg_build(&pkg, &out, &out_size) < 0) return -1;
    const int result = vmufs_write(dev, FFR_FILE_NAME, out, out_size, VMUFS_OVERWRITE) < 0 ? -1 : 0;
    free(out);
    return result;
}
#else
int firefight_vmu_load(ffr_table_t *t) { dce_memset(t, 0, sizeof(*t)); return -1; }
int firefight_vmu_save(const ffr_table_t *t) { (void)t; return -1; }
#endif
