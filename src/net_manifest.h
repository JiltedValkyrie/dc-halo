/* DPM1 admission manifest, MP only. Producer: tools/net/pvp_manifest.py.
 * Adapt OpenCE network_game_client_handle_game_settings (map presence/version
 * before precache, source/networking/network_client_manager.c:1315-1344 at
 * 899219cc). DCE has converted files rather than one cache map: validate every
 * listed file and fold their sorted path/size/CRC records into WELCOME's map CRC.
 * CRC32 detects accidental mismatch, not a hostile peer or tampered manifest.
 * Pure parser: 152 B caller state (32-bit ABI), no globals/heap/VRAM/AICA. I/O is separate. */
#ifndef DCE_NET_MANIFEST_H
#define DCE_NET_MANIFEST_H
#include <stdint.h>
#include <string.h>
#include "net_proto.h"

#define NET_MANIFEST_HEADER 16u
#define NET_MANIFEST_RECORD 136u
#define NET_MANIFEST_PATH 128u
#define NET_MANIFEST_MAX 4096u

typedef struct {
    uint32_t expected_crc, expected_bytes, crc, bytes;
    uint16_t count, read;
    uint8_t required;
    char previous[NET_MANIFEST_PATH];
} net_manifest_t;

/* Streaming IEEE CRC32, same initial/final convention as zlib.crc32. Integer
 * work only; no table or unrelated gameplay module linked for the checksum. */
static inline uint32_t net_manifest_crc(uint32_t crc, const void *data, unsigned n) {
    const uint8_t *p = (const uint8_t *)data;
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        for (unsigned b = 0; b < 8; b++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static inline int net_manifest_begin(net_manifest_t *m, const uint8_t *b, unsigned n) {
    memset(m, 0, sizeof *m);
    if (n != NET_MANIFEST_HEADER || memcmp(b, "DPM1", 4) || net_get16(b + 4) != 1) return 0;
    m->count = net_get16(b + 6); m->expected_crc = net_get32(b + 8); m->expected_bytes = net_get32(b + 12);
    return m->count && m->count <= NET_MANIFEST_MAX;
}

static inline int net_manifest_path_valid(const uint8_t *p) {
    unsigned i = 0, component = 0;
    for (; i < NET_MANIFEST_PATH && p[i]; i++) {
        const unsigned c = p[i];
        if (c == '/') {
            if (!component || (component == 1 && p[i-1] == '.') ||
                (component == 2 && p[i-1] == '.' && p[i-2] == '.')) return 0;
            component = 0;
        } else {
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return 0;
            component++;
        }
    }
    if (!i || i == NET_MANIFEST_PATH || !component ||
        (component == 1 && p[i-1] == '.') || (component == 2 && p[i-1] == '.' && p[i-2] == '.')) return 0;
    for (; i < NET_MANIFEST_PATH; i++) if (p[i]) return 0;
    return 1;
}

static inline int net_manifest_root_payload(const char *path) {
    if (strchr(path, '/') || !strcmp(path, "halo.bin") || !strcmp(path, "mp.bin") ||
        !strcmp(path, "1st_read.bin") || !strcmp(path, "devmode.bin") || !strcmp(path, "image.bin")) return 0;
    const size_t n = strlen(path);
    return n > 4 && (!strcmp(path + n - 4, ".bin") || !strcmp(path + n - 4, ".pak"));
}

/* map is a trusted CE folder name from map_mp(), never a packet string.
 * Check this record before using its path for any I/O. */
static inline int net_manifest_record(net_manifest_t *m, const uint8_t *b, const char *map) {
    if (m->read >= m->count || !net_manifest_path_valid(b)) return 0;
    const char *path = (const char *)b;
    if (m->read && strcmp(m->previous, path) >= 0) return 0;
    const size_t ml = strlen(map);
    if (!ml || ml >= NET_MANIFEST_PATH - 1) return 0;
    if (!strncmp(path, map, ml) && path[ml] == '/') {
        const char *rel = path + ml + 1;
        if (!strcmp(rel, "pvp_manifest.bin")) return 0;
        if (!strcmp(rel, "map.bin")) m->required |= 1;
        else if (!strcmp(rel, "mpgame.bin")) m->required |= 2;
        else if (!strcmp(rel, "weapons.bin")) m->required |= 4;
        else if (!strcmp(rel, "tagindex.bin")) m->required |= 8;
        else if (strlen(rel) == ml + 8 && !strncmp(rel, "bsp/", 4) &&
                 !strncmp(rel + 4, map, ml) && !strcmp(rel + 4 + ml, ".dcc")) m->required |= 16;
    } else if (!net_manifest_root_payload(path)) return 0;
    const uint32_t size = net_get32(b + 128);
    if (size > UINT32_MAX - m->bytes) return 0;
    memcpy(m->previous, path, NET_MANIFEST_PATH);
    m->bytes += size; m->read++;
    m->crc = net_manifest_crc(m->crc, b, NET_MANIFEST_RECORD);
    return 1;
}

static inline int net_manifest_finish(const net_manifest_t *m) {
    return m->read == m->count && m->required == 31 && m->bytes == m->expected_bytes && m->crc == m->expected_crc;
}
#endif
