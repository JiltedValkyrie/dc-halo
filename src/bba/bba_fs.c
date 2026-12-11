/* BBA boot (tracker F-BBA-BOOT): the game booted over the Broadband Adapter by dcload-ip (tools/bba_boot.py, launcher "Boot on Dreamcast (BBA)") reads its
 * disc from folders on the PC. Linked only into the BBA ELFs (mk/bba.mk); the Makefile's source list (the .c files directly in src/) never holds it, so a release image is unchanged.
 *
 * KOS mounts the CD at /cd and, when dcload runs, the PC at /pc (kernel/arch/dreamcast/kernel/init.c), before constructors run. This constructor swaps
 * /cd for a read-only handler that opens /pc<root><path> for each root in BBA_ROOTS, in order: the BBA exec images (HALO.BIN / MP.BIN), the staged
 * disc folder, then the extra files a disc carries. Every game read already goes through /cd, so nothing else changes. dc-tool-ip on Windows opens
 * /pc paths from the root of the drive it runs on, so each root is a folder on that drive without its letter ("/<checkout>/assets_build/disc").
 * Booted from a disc (no dcload over IP), it does nothing. */
#include <kos.h>
#include <dc/fs_dcload.h>
#include <kos/nmmgr.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../dce_mem.h"

#ifndef BBA_ROOTS
#error "BBA_ROOTS: the folders on the PC, ';'-separated, each without its drive letter (mk/bba.mk)"
#endif

#define BBA_ROOT_MAX 8
#define BBA_PATH_MAX 512

static char bba_roots[BBA_ROOT_MAX][BBA_PATH_MAX / 2];
static int bba_root_n;

static int bba_path(char *out, int root, const char *fn) {
    return snprintf(out, BBA_PATH_MAX, "/pc%s%s", bba_roots[root], fn) < BBA_PATH_MAX;
}

/* A handle is the /pc file + 1 (0 is the open failure KOS expects). */
static void *bba_open(vfs_handler_t *vfs, const char *fn, int mode) {
    (void)vfs;
    if ((mode & O_MODE_MASK) != O_RDONLY) { errno = EROFS; return NULL; }   /* a disc is read only */
    char path[BBA_PATH_MAX];
    for (int r = 0; r < bba_root_n; r++) {
        if (!bba_path(path, r, fn)) continue;
        const file_t f = fs_open(path, mode);
        if (f != FILEHND_INVALID) return (void *)(intptr_t)(f + 1);
    }
    errno = ENOENT;
    return NULL;
}

static file_t bba_file(void *h) { return (file_t)((intptr_t)h - 1); }
static int bba_close(void *h) { return fs_close(bba_file(h)); }
static ssize_t bba_read(void *h, void *buf, size_t n) { return fs_read(bba_file(h), buf, n); }
static off_t bba_seek(void *h, off_t off, int whence) { return fs_seek(bba_file(h), off, whence); }
static off_t bba_tell(void *h) { return fs_tell(bba_file(h)); }
static size_t bba_total(void *h) { return fs_total(bba_file(h)); }
static const dirent_t *bba_readdir(void *h) { return fs_readdir(bba_file(h)); }
static int bba_rewinddir(void *h) { return fs_rewinddir(bba_file(h)); }

static int bba_stat(vfs_handler_t *vfs, const char *fn, struct stat *st, int flag) {
    (void)vfs;
    char path[BBA_PATH_MAX];
    for (int r = 0; r < bba_root_n; r++)
        if (bba_path(path, r, fn) && fs_stat(path, st, flag) == 0) return 0;
    errno = ENOENT;
    return -1;
}

static vfs_handler_t bba_vh = {
    { "/cd", 0, 0x00010000, 0, NMMGR_TYPE_VFS, NMMGR_LIST_INIT },
    0, NULL,
    bba_open, bba_close, bba_read, NULL, bba_seek, bba_tell, bba_total, bba_readdir,
    NULL, NULL, NULL, NULL, NULL, bba_stat, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, bba_rewinddir, NULL
};

__attribute__((constructor)) static void bba_fs_init(void) {
    if (dcload_type != DCLOAD_TYPE_IP) return;   /* booted from a disc: the disc, as always */
    const char *s = BBA_ROOTS;
    while (*s && bba_root_n < BBA_ROOT_MAX) {
        const char *e = strchr(s, ';');
        const size_t n = e ? (size_t)(e - s) : strlen(s);
        if (n && n < sizeof(bba_roots[0])) { dce_memcpy(bba_roots[bba_root_n], s, n); bba_roots[bba_root_n][n] = 0; bba_root_n++; }
        s += n + (e != NULL);
    }
    nmmgr_handler_t *cd = nmmgr_lookup("/cd");   /* the CD handler is only unhooked, not shut down: iso_reset (src/disc_prompt.c) still uses its caches */
    if (cd) nmmgr_handler_remove(cd);
    nmmgr_handler_add(&bba_vh.nmmgr);
    printf("BBA: /cd is read from the PC, %d folders, first %s\n", bba_root_n, bba_root_n ? bba_roots[0] : "(none)");
}
