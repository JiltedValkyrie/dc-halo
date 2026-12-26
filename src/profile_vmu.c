/* The PROFILE on the VMU (src/profile.h, src/profile_save.h): the files HALOPROF and HALOPRF2, each a vmu_pkg of PRF_FILE_BYTES (64: with the 128 byte package header one block), written alternately so a
 * write that dies half way cannot take the only good copy (KOS vmufs_write frees the old entry first: kos vmufs.c :726-743). Apart from HALOCFG, HALOSAV, HALOPOST and HALOFIRE: a bad or missing file never
 * touches them. No card: the session keeps the RAM profile and every write reports -1 (the lock still releases, prf_write). DEPARTURE, not OpenCE: OpenCE has no profile file. */
#include "profile.h"
#include <stdio.h>
#include <string.h>
#include "dce_mem.h"

/* the state itself (profile) and the words (profile_ach_name ...) are menu.c's and menu_draw.c's: the pages are their only readers besides level.c, and a host test that builds the menu alone links */

#ifdef _arch_dreamcast
#include <kos.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include "vmu_save_icon.h"
#include <stdlib.h>

static const char *file_name(int slot) { return slot ? PRF_FILE_B : PRF_FILE_A; }

/* every card is tried in order (the first one that holds the file wins on a read; a write goes to the first card, as HALOCFG does) */
static int card_read(void *user, int slot, uint8_t *buf, unsigned cap) {
    (void)user;
    for (size_t k = 0;; k++) {
        maple_device_t *dev = maple_enum_type(k, MAPLE_FUNC_MEMCARD);
        if (!dev) return -1;
        void *raw = NULL;
        int size = 0;
        if (vmufs_read(dev, file_name(slot), &raw, &size) < 0) continue;
        vmu_pkg_t pkg;
        int n = -1;
        if (vmu_pkg_parse(raw, (size_t)size, &pkg) == 0 && pkg.data_len > 0) {
            n = pkg.data_len < (int)cap ? pkg.data_len : (int)cap;
            dce_memcpy(buf, pkg.data, (size_t)n);
        }
        free(raw);
        if (n > 0) return n;
    }
}

static int card_write(void *user, int slot, const uint8_t *buf, unsigned n) {
    (void)user;
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_MEMCARD);
    if (!dev) return -1;
    vmu_pkg_t pkg;
    dce_memset(&pkg, 0, sizeof(pkg));
    strcpy(pkg.desc_short, "Halo Profile");
    strcpy(pkg.desc_long, "Achievements and skulls");
    strcpy(pkg.app_id, "HaloDCE");
    vmu_halo_icon_apply(&pkg);
    pkg.data = buf;
    pkg.data_len = (int)n;
    uint8_t *out = NULL;
    int out_size = 0;
    if (vmu_pkg_build(&pkg, &out, &out_size) < 0) return -1;
    const int rv = vmufs_write(dev, file_name(slot), out, out_size, VMUFS_OVERWRITE) < 0 ? -1 : 0;
    free(out);
    return rv;
}
#else
static int card_read(void *user, int slot, uint8_t *buf, unsigned cap) { (void)user; (void)slot; (void)buf; (void)cap; return -1; }
static int card_write(void *user, int slot, const uint8_t *buf, unsigned n) { (void)user; (void)slot; (void)buf; (void)n; return -1; }
#endif

void profile_boot(void) {
    const int good = prf_load(&profile, card_read, NULL);
    printf("PROFILE: %d good file(s), generation %lu, %d of %d achievements, skulls found %02x, selected %02x\n", good, (unsigned long)profile.generation,
           __builtin_popcount(profile.p.ach & PRF_SHOWN_MASK), __builtin_popcount(PRF_SHOWN_MASK), (unsigned)profile.p.skulls_found, (unsigned)profile.p.skulls_selected);
}

#ifdef _arch_dreamcast
static uint32_t now_ms(void) { return (uint32_t)timer_ms_gettime64(); }
#else
static uint32_t now_ms(void) { return 0; }
#endif

static void timed_write(int (*go)(prf_state_t *, prf_write_fn, void *)) {
    const uint32_t t0 = now_ms();
    const int rv = go(&profile, card_write, NULL);
    printf("PROFILE SAVE %u ms: %s, generation %lu\n", (unsigned)(now_ms() - t0), rv == 0 ? "written" : "FAILED (no card or no room; the next save point tries again)", (unsigned long)profile.generation);
}

void profile_frame(void) { if (profile.write_pending && profile.saving_drawn) timed_write(prf_write); }
void profile_flush(void) { if (profile.write_pending) timed_write(prf_write); }

