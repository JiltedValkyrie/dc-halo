/* The connect check's two values, from the build, no disc read (her rule 11-05: "checking game data needs to not happen ... outside of a version check").
 * Pure. The wire keeps its two u32 fields and NET_PROTO. Same computation in tools/net/net_version.py, tests/test_net_version.py compares them.
 * build: CRC32 of the version string (version, build number, commit, -dirty) and the image's option flags: equal or refuse, NET_R_BUILD.
 * map:   CRC32 of build, map index and folder: a map one image knows the same way, not the disc's bytes. */
#ifndef DCE_NET_VERSION_H
#define DCE_NET_VERSION_H
#include <stdint.h>
#include <string.h>
#include "net_manifest.h"

static inline uint32_t net_version_build(const char *version, unsigned flags) {
    const uint8_t suffix[5] = { 'D', 'C', 'V', '2', (uint8_t)flags };
    return net_manifest_crc(net_manifest_crc(0, version, (unsigned)strlen(version)), suffix, sizeof suffix);
}
static inline uint32_t net_version_map(uint32_t build, unsigned map, const char *folder) {
    uint8_t head[5];
    net_put32(head, build); head[4] = (uint8_t)map;
    return net_manifest_crc(net_manifest_crc(0, head, sizeof head), folder, (unsigned)strlen(folder));
}
#endif
