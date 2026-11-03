/* Blocking admission reader. Call ONLY on a worker, never on the frame thread.
 * Temporary stack: 2 KiB aligned read buffer plus parser/paths (< 4 KiB total),
 * two FILE handles maximum. disc_fopen is unbuffered on DC. No retained asset
 * data, VRAM or AICA. Callback after each chunk/record permits cancellation and
 * yielding; disc read latency itself is not claimed bounded. */
#ifndef DCE_NET_MANIFEST_IO_H
#define DCE_NET_MANIFEST_IO_H
#include <stdio.h>
#include "discio.h"
#include "net_manifest.h"

enum { NET_DATA_OK = 0, NET_DATA_IO, NET_DATA_FORMAT, NET_DATA_MISMATCH, NET_DATA_CANCEL };
typedef int (*net_manifest_continue_fn)(void *user);

static inline int net_manifest_file(const char *path, uint32_t *size, uint32_t *crc,
                                    net_manifest_continue_fn keep_going, void *user) {
    if (keep_going && !keep_going(user)) return NET_DATA_CANCEL;
    FILE *f = disc_fopen(path, "rb");
    if (!f) return NET_DATA_IO;
    uint8_t buf[2048] __attribute__((aligned(32)));
    *size = *crc = 0;
    int result = NET_DATA_OK;
    for (;;) {
        const size_t n = disc_fread(buf, 1, sizeof buf, f);
        if (ferror(f)) { result = NET_DATA_IO; break; }
        if (n > UINT32_MAX - *size) { result = NET_DATA_FORMAT; break; }
        *size += (uint32_t)n; *crc = net_manifest_crc(*crc, buf, (unsigned)n);
        if (keep_going && !keep_going(user)) { result = NET_DATA_CANCEL; break; }
        if (n < sizeof buf) { if (!feof(f)) result = NET_DATA_IO; break; }
    }
    if (fclose(f) && result == NET_DATA_OK) result = NET_DATA_IO;
    return result;
}

static inline int net_manifest_join_path(char out[256], const char *root, const char *rel) {
    const int n = snprintf(out, 256, "%s/%s", root, rel);
    return n > 0 && n < 256;
}

/* Verify every listed file; the manifest itself is also length/CRC/contract
 * checked. Stage immutable before publication; runtime media must not change
 * between validation and loading. Unlisted files are not a runtime census. */
static inline int net_manifest_verify(const char *root, const char *map, uint32_t *crc,
                                      net_manifest_continue_fn keep_going, void *user) {
    char path[256], rel[160];
    if (snprintf(rel, sizeof rel, "%s/pvp_manifest.bin", map) >= (int)sizeof rel ||
        !net_manifest_join_path(path, root, rel)) return NET_DATA_FORMAT;
    FILE *f = disc_fopen(path, "rb");
    if (!f) return NET_DATA_IO;
    net_manifest_t m;
    uint8_t b[NET_MANIFEST_RECORD];
    int result = NET_DATA_FORMAT;
    if (disc_fread(b, 1, NET_MANIFEST_HEADER, f) != NET_MANIFEST_HEADER ||
        !net_manifest_begin(&m, b, NET_MANIFEST_HEADER)) goto done;
    while (m.read < m.count) {
        if (keep_going && !keep_going(user)) { result = NET_DATA_CANCEL; goto done; }
        if (disc_fread(b, 1, sizeof b, f) != sizeof b || !net_manifest_record(&m, b, map)) goto done;
        if (!net_manifest_join_path(path, root, (const char *)b)) goto done;
        uint32_t size, file_crc;
        result = net_manifest_file(path, &size, &file_crc, keep_going, user);
        if (result != NET_DATA_OK) goto done;
        if (size != net_get32(b + 128) || file_crc != net_get32(b + 132)) { result = NET_DATA_MISMATCH; goto done; }
        result = NET_DATA_FORMAT;
    }
    if (disc_fread(b, 1, 1, f) || ferror(f) || !net_manifest_finish(&m)) goto done;
    *crc = m.crc;
    result = NET_DATA_OK;
done:
    if (fclose(f) && result == NET_DATA_OK) result = NET_DATA_IO;
    return result;
}

/* Hash actual boot bytes, not a version label that omits build flags. This is
 * the v1 32-bit build fingerprint, not cryptographic authentication. */
static inline int net_manifest_boot(const char *root, uint32_t *build,
                                    net_manifest_continue_fn keep_going, void *user) {
    char path[256];
    if (!net_manifest_join_path(path, root, "1ST_READ.BIN")) return NET_DATA_FORMAT;
    uint32_t size, crc;
    const int result = net_manifest_file(path, &size, &crc, keep_going, user);
    if (result != NET_DATA_OK) return result;
    if (!size) return NET_DATA_FORMAT;
    uint8_t suffix[8] = { 'D', 'C', 'V', '1' };
    net_put32(suffix + 4, size);
    *build = net_manifest_crc(crc, suffix, sizeof suffix);
    return NET_DATA_OK;
}
#endif
