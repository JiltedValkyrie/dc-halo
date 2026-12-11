/* Shared MP admission reader; one copy for DC and native content checks. */
#include "../net_manifest_io.h"
#include "../dce_mem.h"

/* Keep this frame separate: KOS fopen nests two PATH_MAX (4 KiB) arrays.
 * Allocating the read buffer across fopen would overflow the 16 KiB worker.
 * Four-sector requests amortize the existing aligned KOS stream path. */
__attribute__((noinline)) int net_manifest_read_open(FILE *f, uint32_t *size, uint32_t *crc,
                                    net_manifest_continue_fn keep_going, void *user) {
    uint8_t buf[NET_MANIFEST_READ_BYTES] __attribute__((aligned(32)));
    *size = *crc = 0;
    int result = NET_DATA_OK;
    for (;;) {
        const size_t n = disc_fread(buf, 1, sizeof buf, f);
        if (ferror(f)) { result = NET_DATA_IO; break; }
        /* Keep the existing cancellation/yield cadence for BOTH DC and native
         * callers. Only the blocking read grows; CRC work stays in 2 KiB steps.
         * The do loop preserves the callback on an empty final EOF read. */
        size_t done = 0;
        do {
            size_t part = n - done;
            if (part > NET_MANIFEST_CRC_BYTES) part = NET_MANIFEST_CRC_BYTES;
            if (part > UINT32_MAX - *size) { result = NET_DATA_FORMAT; break; }
            *size += (uint32_t)part; *crc = net_manifest_crc(*crc, buf + done, (unsigned)part);
            if (keep_going && !keep_going(user)) { result = NET_DATA_CANCEL; break; }
            done += part;
        } while (done < n);
        if (result != NET_DATA_OK) break;
        /* A short read ending exactly on a CRC boundary subsumes the old
         * reader's empty EOF read. Retain that callback, without another I/O. */
        if (n && n < sizeof buf && !(n % NET_MANIFEST_CRC_BYTES) &&
            keep_going && !keep_going(user)) { result = NET_DATA_CANCEL; break; }
        if (n < sizeof buf) { if (!feof(f)) result = NET_DATA_IO; break; }
    }
    return result;
}
