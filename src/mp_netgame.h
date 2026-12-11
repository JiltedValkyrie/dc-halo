/* MULTIPLAYER map data reader: mpgame.bin (tools/assets/export_netgame.py, format v1 there) -> pointers into the loaded buffer, bounds checked.
 * Pure and portable (no KOS), host tested by tests/mp_netgame_test.c (tests/test_export_netgame.py). Plan: docs/archive/multiplayer/MP_PORT_PLAN.md S4;
 * tracker F15. The rows are OpenCE's scenario netgame rows 1:1 (player starting locations, netgame flags, netgame equipment, item collections).
 * Little endian on disc and on the SH-4: the rows are read in place (the buffer must be 4-byte aligned; the loader's memalign). */
#ifndef MP_NETGAME_H
#define MP_NETGAME_H

#include <stdint.h>
#include <string.h>
#include "mp_engine.h"
#include "dce_mem.h"

#define MP_NETGAME_PATH_BYTES 64
#define MP_NETGAME_LIFT_BYTES 112   /* a lift row: mp_lift.h mp_lift_t (kind byte first, 0 box / 1 pill / 2 wedge) */
#define MP_NETGAME_KILL_BYTES 60    /* a kill box row: mp_kill.h mp_kill_box_t */
#define MP_NETGAME_EXTRA_BYTES 4    /* version 2 after the header: u16 kill boxes, u16 pad */
enum { MP_FLAG_CTF = 0, MP_FLAG_TELEPORT_FROM = 6, MP_FLAG_TELEPORT_TO = 7 };

typedef struct { char magic[4]; uint16_t version, starts, flags, items, collections, perms, paths, lifts; } mp_netgame_header_t;
typedef struct { float pos[3], facing; int16_t team, bsp, types[4]; } mp_netgame_start_t;
typedef struct { float pos[3], facing; int16_t type, usage; } mp_netgame_flag_t;
typedef struct { float pos[3], facing; int16_t types[4], team, spawn_time; uint16_t flags; int16_t collection; } mp_netgame_item_t;
typedef struct { uint16_t first, count; int16_t default_spawn_time; uint16_t pad; } mp_netgame_coll_t;
typedef struct { float weight; int16_t path; uint16_t pad; } mp_netgame_perm_t;
_Static_assert(sizeof(mp_netgame_header_t) == 20 && sizeof(mp_netgame_start_t) == 28 && sizeof(mp_netgame_flag_t) == 20 && sizeof(mp_netgame_item_t) == 32 &&
               sizeof(mp_netgame_coll_t) == 8 && sizeof(mp_netgame_perm_t) == 8, "mpgame.bin v1 row sizes (export_netgame.py)");

typedef struct {
    const mp_netgame_header_t *h;
    const mp_netgame_start_t *start;
    const mp_netgame_flag_t *flag;
    const mp_netgame_item_t *item;
    const mp_netgame_coll_t *coll;
    const mp_netgame_perm_t *perm;
    const char *path;   /* paths x MP_NETGAME_PATH_BYTES */
    const void *lift;   /* h->lifts x MP_NETGAME_LIFT_BYTES (a Map Pack map's gravity lifts, #589), 4-byte aligned */
    const void *kill;   /* kills x MP_NETGAME_KILL_BYTES (kill boxes), 4-byte aligned */
    uint16_t kills;     /* 0 in a version 1 file */
} mp_netgame_t;

/* 0 and *ng filled, or -1 (bad magic / version, sizes not matching, an index out of range: the map has no multiplayer data). */
static inline int mp_netgame_parse(const void *buf, uint32_t len, mp_netgame_t *ng) {
    dce_memset(ng, 0, sizeof(*ng));
    if (!buf || len < sizeof(mp_netgame_header_t) || ((uintptr_t)buf & 3u)) return -1;
    const mp_netgame_header_t *h = (const mp_netgame_header_t *)buf;
    if (memcmp(h->magic, "MPG1", 4) != 0 || (h->version != 1 && h->version != 2)) return -1;
    uint32_t head = (uint32_t)sizeof(*h);
    if (h->version == 2) {
        if (len < head + MP_NETGAME_EXTRA_BYTES) return -1;
        ng->kills = *(const uint16_t *)((const uint8_t *)buf + head);
        head += MP_NETGAME_EXTRA_BYTES;
    }
    const uint32_t need = head + h->starts * 28u + h->flags * 20u + h->items * 32u +
                          h->collections * 8u + h->perms * 8u +
                          h->paths * (uint32_t)MP_NETGAME_PATH_BYTES +
                          h->lifts * (uint32_t)MP_NETGAME_LIFT_BYTES +
                          ng->kills * (uint32_t)MP_NETGAME_KILL_BYTES;
    if (need != len) return -1;
    const uint8_t *p = (const uint8_t *)buf + head;
    ng->h = h;
    ng->start = (const mp_netgame_start_t *)p; p += h->starts * 28u;
    ng->flag = (const mp_netgame_flag_t *)p;   p += h->flags * 20u;
    ng->item = (const mp_netgame_item_t *)p;   p += h->items * 32u;
    ng->coll = (const mp_netgame_coll_t *)p;   p += h->collections * 8u;
    ng->perm = (const mp_netgame_perm_t *)p;   p += h->perms * 8u;
    ng->path = (const char *)p;                p += h->paths * (uint32_t)MP_NETGAME_PATH_BYTES;
    ng->lift = p;
    ng->kill = p + h->lifts * (uint32_t)MP_NETGAME_LIFT_BYTES;
    for (unsigned i = 0; i < h->lifts; i++)
        if (p[i * MP_NETGAME_LIFT_BYTES] > 2u) return -1;   /* an unknown shape */
    for (unsigned i = 0; i < h->items; i++)
        if (ng->item[i].collection >= (int)h->collections) return -1;
    for (unsigned i = 0; i < h->collections; i++)
        if ((uint32_t)ng->coll[i].first + ng->coll[i].count > h->perms) return -1;
    for (unsigned i = 0; i < h->perms; i++)
        if (ng->perm[i].path >= (int)h->paths) return -1;
    for (unsigned i = 0; i < h->paths; i++)
        if (ng->path[i * MP_NETGAME_PATH_BYTES + MP_NETGAME_PATH_BYTES - 1] != 0) return -1;   /* NUL terminated */
    return 0;
}

static inline const char *mp_netgame_path(const mp_netgame_t *ng, int i) {
    return i >= 0 && i < ng->h->paths ? ng->path + i * MP_NETGAME_PATH_BYTES : NULL;
}

/* The engine's view of a start (mp_engine.h mp_start_t, what the spawn rating reads). */
static inline mp_start_t mp_netgame_start(const mp_netgame_t *ng, int i) {
    mp_start_t s;
    const mp_netgame_start_t *r = &ng->start[i];
    dce_memcpy(s.pos, r->pos, sizeof(s.pos));
    s.facing = r->facing;
    s.team = r->team;
    dce_memcpy(s.types, r->types, sizeof(s.types));
    return s;
}

/* The 'teleport to' flag a 'teleport from' flag sends to: the first target flag whose team index (invader 'usage id') is the source's
 * (game/game_engine.c:4537-4564 game_engine_update_teleporter over :5469 find_netgame_flags, maximum 1), or -1. */
static inline int mp_netgame_teleport_to(const mp_netgame_t *ng, int from) {
    if (from < 0 || from >= ng->h->flags || ng->flag[from].type != MP_FLAG_TELEPORT_FROM) return -1;
    for (int i = 0; i < ng->h->flags; i++)
        if (ng->flag[i].type == MP_FLAG_TELEPORT_TO && ng->flag[i].usage == ng->flag[from].usage) return i;
    return -1;
}

#endif
