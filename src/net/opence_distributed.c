/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Source label for every `network_*.c:lines` cite below: the OpenCE gameplay layer (stock 41 objects / damage, OpenCE 899219cc), whose rules stay truth for gameplay.
 * The wire LAYOUT of a Chupathingy host (Delta 43/44) is Chupathingy's network_distributed.c / network_rules.[ch] (pin 93e5a61c), compared by tests/test_delta_wire.py
 * (no mismatch found). The line numbers below are OpenCE's, not re-mapped to Chupathingy's files (F-MP-NET-RECITE, Lead 2026-12-03). */
#include "opence_distributed.h"

#include <sh4zam/shz_sh4zam.h>
#include <float.h>
#include <string.h>
#include "../dce_mem.h"

_Static_assert(sizeof(float) == 4 && FLT_RADIX == 2 && FLT_MANT_DIG == 24 &&
               FLT_MAX_EXP == 128, "requires IEEE binary32");
_Static_assert(sizeof(opence_dist_iter_t) <= 64, "iterator budget");
_Static_assert(sizeof(opence_object_change_t) == 132, "object scratch budget");
_Static_assert(sizeof(opence_unit_state_t) <= 80, "unit scratch budget");
_Static_assert(sizeof(opence_inventory_t) == 64, "inventory scratch budget");
_Static_assert(sizeof(opence_player_statistics_t) <= 64, "statistics scratch budget");
_Static_assert(sizeof(opence_relayed_action_t) <= 28, "action scratch budget");
_Static_assert(sizeof(opence_object_state_t) == 44, "object state scratch budget");
_Static_assert(sizeof(opence_damage_event_t) == 108, "damage scratch budget");
_Static_assert(sizeof(opence_slayer_player_t) <= 20, "indexed rules scratch budget");
_Static_assert(sizeof(opence_pickup_t) == 8 && sizeof(opence_host_notice_t) == 160,
               "presentation scratch budget");

static uint16_t u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | (uint16_t)((uint16_t)p[1] << 8));
}
static uint32_t u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int16_t s16(const uint8_t *p)
{
    uint16_t n = u16(p);
    return n <= INT16_MAX ? (int16_t)n : (int16_t)(-1 - (int32_t)(UINT16_MAX - n));
}
static int8_t s8(uint8_t n)
{
    return n <= INT8_MAX ? (int8_t)n : (int8_t)(-1 - (int)(UINT8_MAX - n));
}
static int32_t s32(const uint8_t *p)
{
    uint32_t n = u32(p);
    return n <= INT32_MAX ? (int32_t)n : -1 - (int32_t)(UINT32_MAX - n);
}
static void w16(uint8_t *p, uint16_t n)
{
    p[0] = (uint8_t)n; p[1] = (uint8_t)(n >> 8);
}
static void w32(uint8_t *p, uint32_t n)
{
    p[0] = (uint8_t)n; p[1] = (uint8_t)(n >> 8);
    p[2] = (uint8_t)(n >> 16); p[3] = (uint8_t)(n >> 24);
}
static float f32(const uint8_t *p)
{
    uint32_t bits = u32(p);
    float value;
    dce_memcpy(&value, &bits, 4);
    return value;
}
static void wf32(uint8_t *p, float value)
{
    uint32_t bits;
    dce_memcpy(&bits, &value, 4);
    w32(p, bits);
}
/* Bit checks remain effective under the game's -ffast-math. */
static int finite32(float value)
{
    uint32_t bits;
    dce_memcpy(&bits, &value, 4);
    return (bits & UINT32_C(0x7f800000)) != UINT32_C(0x7f800000);
}
/* A received forward or up axis, normalised in place: 1 = kept, 0 = refused. Zero (a delete's axes) stays zero; a native sender's unit vector is 1
 * within rounding, so a squared length outside 0.5..1.5 is refused. shz_mag_sqr3f is the same multiply-add chain as the hand form (SH4ZAM's FIPR
 * dot is off, inline/sh4/shz_scalar_sh4.inl.h:25, 57-58; the SW backend is the same expression). shz_inv_sqrtf is NOT exact on the console: on SH-4
 * it is the fsrra approximation (shz_scalar_sh4.inl.h:77-80), exact 1/sqrtf only in the host build. Safe here: m is already 0.5..1.5 (no zero or
 * denormal reaches it), and the result is DC-local orientation, never hashed, sent back or compared bit for bit. Wire bytes are read before it and
 * are not changed by it. */
static int axis_normalise(float v[3])
{
    const float m = shz_mag_sqr3f(v[0], v[1], v[2]);
    if (m == 0.0f) return 1;
    if (m < 0.5f || m > 1.5f) return 0;
    const float s = shz_inv_sqrtf(m);
    v[0] *= s; v[1] *= s; v[2] *= s;
    return 1;
}
static int bounded(float value, float bound)
{
    return finite32(value) && value >= -bound && value <= bound;
}
static int point(const float v[3], float bound)
{
    return bounded(v[0], bound) && bounded(v[1], bound) && bounded(v[2], bound);
}
static int object_id(int32_t id)
{
    /* network_distributed.c:886-890; network_objects.c:2472-2498;
     * halo_port_capacity.h:105. Never strip the identifier/salt. */
    return id != -1 && ((uint32_t)id >> 16) != 0 &&
           ((uint32_t)id & UINT32_C(0xffff)) < 8192;
}
static int player(uint8_t n) { return n < 128 || n == 255; }

/* The host's wire layout (Chupathingy Delta 43/44; port/linux/game/network_rules.h:482-500, network_rules.c:1261-1295 and 1050-1092):
 * 0 = the stock 41 / our own 42 (unit parts 0..5), 42 = pose part (bit 6, 30 B, last), 43+ = also the deck part (bit 7, 28 B, after the up).
 * Set by the lobby once the host answered, 0 when the session ends. */
static uint8_t wire_delta;
void opence_dist_set_delta(unsigned version) { wire_delta = (uint8_t)(version >= 42 ? version : 0); }

/* network_distributed.c:1762-1921. Length only, no struct casts or allocation.
 * Reject noncanonical part combinations native write cannot produce. */
static size_t unit_size(const uint8_t *p, size_t size)
{
    size_t n = 3;
    uint8_t flags, parts;
    if (size < 3) return 0;
    flags = p[1]; parts = p[2];
    if ((parts & 0x40) && !wire_delta) return 0;
    if ((parts & 0x80) && wire_delta < 43) return 0;
    if (!(flags & OPENCE_UNIT_ALIVE)) {
        if (parts & (uint8_t)~OPENCE_UNIT_KILLER) return 0;
        n += (parts & OPENCE_UNIT_KILLER) ? 1u : 0u;
    } else {
        if ((parts & OPENCE_UNIT_KILLER) ||
            ((parts & OPENCE_UNIT_UP) && !(flags & OPENCE_UNIT_PLACED))) return 0;
        n += 4;
        if (parts & OPENCE_UNIT_RIDING) n += 6;
        if (flags & OPENCE_UNIT_PLACED) n += 24 + ((parts & OPENCE_UNIT_UP) ? 6u : 0u);
        else if (parts & 0x80) return 0;   /* the deck rides after the up of a placed unit only */
        if (parts & 0x80) n += 28;
        if (flags & OPENCE_UNIT_PREDICTED) n += 2;
        n += 4;
        if (parts & OPENCE_UNIT_DAMAGE) n += 8;
        if (parts & OPENCE_UNIT_POWERUPS) n += 4;
        if (parts & OPENCE_UNIT_CAMOUFLAGE) n += 2;
        if (parts & 0x40) n += 30;
    }
    return n <= size ? n : 0;
}

/* network_distributed.c:2976-3046: 14 mandatory bytes plus distinct earlier
 * button masks; host update is once per message, not per action. */
static size_t action_size(const uint8_t *p, size_t size)
{
    size_t n = 14;
    unsigned i;
    if (size < 14 || (p[1] & 0xf8)) return 0;
    for (i = 0; i < 3; ++i) if (p[1] & (1u << i)) n += 2;
    return n <= size ? n : 0;
}

static int shape(uint8_t kind, uint8_t count, const uint8_t *p, size_t size,
                 unsigned transport, unsigned direction)
{
    unsigned from_client, reliable;
    size_t stride = 0;
    switch (kind) {
    case OPENCE_DIST_PREDICTION: from_client = 1; reliable = 0; break;
    case OPENCE_DIST_UNITS: from_client = 0; reliable = 0; break;
    case OPENCE_DIST_STATISTICS: from_client = 0; reliable = 0; stride = 64; break;
    case OPENCE_DIST_INVENTORIES: from_client = 0; reliable = 0; stride = 64; break;
    case OPENCE_DIST_OBJECTS: from_client = 0; reliable = 1; stride = 132; break;
    case OPENCE_DIST_OBJECT_STATES: from_client = 0; reliable = 0; stride = 44; break;
    case OPENCE_DIST_RULES: from_client = 0; reliable = 1; break;
    case OPENCE_DIST_SYNCHRONIZED: from_client = 0; reliable = 1; break;
    case OPENCE_DIST_COMPACT_OBJECTS: case OPENCE_DIST_COMPACT_STATE: from_client = 0; reliable = 1; break;
    case OPENCE_DIST_READY: from_client = 1; reliable = 1; break;
    case OPENCE_DIST_CLIENT_BUILD: from_client = 1; reliable = 1; break;
    case OPENCE_DIST_HITS: from_client = 1; reliable = 1; stride = 108; break;
    case OPENCE_DIST_FIRE_ORIGINS: from_client = 1; reliable = 0; stride = 8; break;
    case OPENCE_DIST_INPUTS: from_client = 1; reliable = 0; stride = 52; break;
    case OPENCE_DIST_ACTIONS: from_client = 0; reliable = 0; break;
    case OPENCE_DIST_PINGS: from_client = 0; reliable = 0; stride = 4; break;
    case OPENCE_DIST_PICKUPS: from_client = 0; reliable = 1; stride = 8; break;
    case OPENCE_DIST_NOTICE:
    case OPENCE_DIST_AIM_ASSIST:
    case OPENCE_DIST_SHIELD_EFFECTS: from_client = 0; reliable = 1; break;
    case OPENCE_DIST_DAMAGE:
        from_client = 0; reliable = transport == OPENCE_DIST_TCP; stride = 108; break;
    /* network_distributed.h: host presentation with no game state (flinch picks, vote status,
     * voice, map sharing, chat). Every real host sends some; the client plays none of them. */
    case 75: case 79: case 81: case 82: case 84: case 85: case 88: case 89:
    case OPENCE_DIST_COMPACT_KILLS: case OPENCE_DIST_COMPACT_UNITS: case OPENCE_DIST_COMPACT_OBJECT_STATES:
    case OPENCE_DIST_COMPACT_ACTIONS:
        return direction == OPENCE_DIST_FROM_HOST ? OPENCE_DIST_OK : OPENCE_DIST_ROUTE;
    default: return direction == OPENCE_DIST_FROM_HOST ? OPENCE_DIST_OK : OPENCE_DIST_UNSUPPORTED;   /* a newer host's kind we do not know: ignored, the match goes on */
    }
    /* Native send paths: network_objects.c:1190-1235,1276-1332,3567-3584;
     * network_distributed.c:2120-2175,2766-2797,4854-4917;
     * network_damage.c:2873-2901. This subset requires their actual transports.
     * Caller must authenticate/select the peer; a direction enum cannot. */
    if (direction != from_client || reliable != (transport == OPENCE_DIST_TCP))
        return OPENCE_DIST_ROUTE;
    /* Exact mandatory policy headers: network_aim_assist.c:15-20,70-81;
     * network_shield_effects.c:30-35,126-143 / .h:6-16. */
    if (kind == OPENCE_DIST_AIM_ASSIST || kind == OPENCE_DIST_SHIELD_EFFECTS)
        return count == 1 && size == 4 && !u16(p + 2) &&
               u16(p) <= (kind == OPENCE_DIST_AIM_ASSIST ? 1u : 6u) ?
               OPENCE_DIST_OK : OPENCE_DIST_INVALID;
    /* Native sender strlen truncates159 bytes then adds NUL; receiver bounds
     * and sanitizes presentation (network_distributed.c:4025-4071,5080-5099). */
    if (kind == OPENCE_DIST_NOTICE)
        return !count && size >= 1 && size <= 160 && p[size - 1] == 0 &&
               memchr(p, 0, size - 1) == NULL ? OPENCE_DIST_OK : OPENCE_DIST_INVALID;
    if (stride) {
        unsigned i;
        if (size != stride * count) return OPENCE_DIST_INVALID;
        /* network_damage.c:2609-2680: only kill events repeated via TCP. */
        if (kind == OPENCE_DIST_DAMAGE && reliable)
            for (i = 0; i < count; ++i)
                if (p[i * stride] != OPENCE_DAMAGE_KILL) return OPENCE_DIST_ROUTE;
        return OPENCE_DIST_OK;
    }
    /* game_engine.c:9757-9818, game_engine_slayer.c:725-811. This size
     * recognizes ONLY the standard Slayer shape; context is checked by the
     * typed reader. No mode can be inferred solely from a wire length. */
    if (kind == OPENCE_DIST_RULES)
        return !count && (size == OPENCE_COMPACT_STATE_SLAYER || size == OPENCE_COMPACT_STATE_CTF || size == OPENCE_COMPACT_STATE_KING ||
                          size == OPENCE_COMPACT_STATE_ODDBALL || size == OPENCE_COMPACT_STATE_RACE) ? OPENCE_DIST_OK : OPENCE_DIST_UNSUPPORTED;
    if (kind == OPENCE_DIST_READY)
        return !size && count <= 1 ? OPENCE_DIST_OK : OPENCE_DIST_INVALID;
    /* dce_compact.h: the generation byte, then count records (the least is a 5 B delete) or a state (mode, u16 size). */
    if (kind == OPENCE_DIST_COMPACT_OBJECTS)
        return count >= 1 && size >= 6 ? OPENCE_DIST_OK : OPENCE_DIST_INVALID;
    if (kind == OPENCE_DIST_COMPACT_STATE)
        return !count && size >= 4 ? OPENCE_DIST_OK : OPENCE_DIST_INVALID;
#if defined(DCE_XP_MODEM_PROFILE) && DCE_XP_MODEM_PROFILE
    /* network_distributed.h:167-180: one fixed 12+16+144+64+512 B build record. Without this
     * rule the record fell to the unit parser and the modem notice was never sent. */
    if (kind == OPENCE_DIST_CLIENT_BUILD)
        return count == 1 && size == 748 ? OPENCE_DIST_OK : OPENCE_DIST_INVALID;
#endif
    if (kind == OPENCE_DIST_SYNCHRONIZED)
        return !size && !count ? OPENCE_DIST_OK : OPENCE_DIST_INVALID;
    if (kind == OPENCE_DIST_ACTIONS) {
        if (size < 4) return OPENCE_DIST_INVALID;
        p += 4; size -= 4;
    }
    while (count--) {
        size_t n = kind == OPENCE_DIST_ACTIONS ? action_size(p, size) : unit_size(p, size);
        if (!n) return OPENCE_DIST_INVALID;
        p += n; size -= n;
    }
    return !size ? OPENCE_DIST_OK : OPENCE_DIST_INVALID;
}

int opence_dist_next(opence_dist_iter_t *it, opence_dist_view_t *view)
{
    const uint8_t *p;
    size_t length;
    int result;
    if (!it || !view || it->failed || !it->frame) return OPENCE_DIST_INVALID;
    if (it->cursor == it->size) return OPENCE_DIST_END;
    if (it->cursor > it->size || it->size - it->cursor < 8) goto malformed;
    p = it->frame + it->cursor;
    if (it->batch) {
        /* network_distributed.c:1003-1058,4755-4787: LE length includes the
         * six-byte inner header; no outer u16 and no recursive batch. */
        length = u16(p);
        if (length < 6 || length > it->size - it->cursor - 2) goto malformed;
    } else {
        length = it->size - 2;
    }
    if (p[2] == OPENCE_DIST_BATCH) goto malformed;
    result = shape(p[2], p[3], p + 8, length - 6, it->transport, it->direction);
    if (result != OPENCE_DIST_OK) { it->failed = 1; return result; }
    view->kind = p[2]; view->count = p[3]; view->tick = s32(p + 4);
    view->entries = p + 8; view->size = length - 6;
    it->cursor += length + 2;
    return OPENCE_DIST_OK;
malformed:
    it->failed = 1;
    return OPENCE_DIST_INVALID;
}

int opence_dist_init(opence_dist_iter_t *it, const void *frame, size_t size,
                     enum opence_dist_transport transport,
                     enum opence_dist_direction direction)
{
    const uint8_t *p = frame;
    opence_dist_iter_t scan;
    opence_dist_view_t view;
    uint16_t header;
    int result;
    if (!it) return OPENCE_DIST_INVALID;
    dce_memset(it, 0, sizeof(*it)); it->failed = 1;
    if (!p || size < 8 || size > OPENCE_DIST_TCP_MAX ||
        (transport != OPENCE_DIST_TCP && transport != OPENCE_DIST_UDP) ||
        (direction != OPENCE_DIST_FROM_HOST && direction != OPENCE_DIST_FROM_CLIENT) ||
        (transport == OPENCE_DIST_UDP && size > OPENCE_DIST_UDP_MAX)) return OPENCE_DIST_INVALID;
    /* message_header.h:13-41 / .c:44-81; network_connection.c:817-857.
     * Only this u16 is network order; native distributed flags are zero. */
    header = (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
    if ((header & 15u) != 8u || (header >> 4) != size) return OPENCE_DIST_INVALID;
    dce_memset(&scan, 0, sizeof(scan));
    scan.frame = p; scan.size = size; scan.tick = s32(p + 4);
    scan.transport = (uint8_t)transport; scan.direction = (uint8_t)direction;
    scan.batch = p[2] == OPENCE_DIST_BATCH;
    if (scan.batch) {
        if (transport != OPENCE_DIST_UDP) return OPENCE_DIST_ROUTE;
        if (p[3] || size < 16) return OPENCE_DIST_INVALID;
        scan.cursor = 8;
    }
    while ((result = opence_dist_next(&scan, &view)) == OPENCE_DIST_OK) { }
    if (result != OPENCE_DIST_END) return result;
    scan.cursor = scan.batch ? 8 : 0;
    *it = scan;
    return OPENCE_DIST_OK;
}

int opence_dist_object(const opence_dist_view_t *view, size_t index,
                       opence_object_change_t *out)
{
    opence_object_change_t v;
    const uint8_t *p;
    float *vectors[] = {v.position, v.forward, v.up, v.velocity, v.angular_velocity,
                        v.colors[0], v.colors[1], v.colors[2], v.colors[3]};
    size_t i, j;
    if (!view || !out || !view->entries || view->kind != OPENCE_DIST_OBJECTS ||
        view->size != (size_t)view->count * 132 || index >= view->count)
        return OPENCE_DIST_INVALID;
    p = view->entries + 132 * index;
    /* network_objects.c:250-343,1135-1165. Delete sender zeroes unused fields
     * (:1190-1235); retain received fields but never interpret them as create. */
    v.change = p[0]; v.flags = p[1]; v.owner_player = p[2]; v.shader_permutation = p[3];
    v.object_id = s32(p + 4); v.definition_id = s32(p + 8);
    v.owner_team = s16(p + 12); v.variant = s16(p + 14);
    if (v.change > 1 || (v.flags & 0xf8) || !object_id(v.object_id) ||
        !player(v.owner_player) || v.owner_team < -1 || v.owner_team >= 128 ||
        (!v.change && v.definition_id == -1)) return OPENCE_DIST_INVALID;
    for (i = 0; i < 9; ++i) for (j = 0; j < 3; ++j) {
        vectors[i][j] = f32(p + 16 + (i * 3 + j) * 4);
        if (!finite32(vectors[i][j])) return OPENCE_DIST_INVALID;
    }
    /* Review: finite is not enough. World coordinates stay in +-32768 wu; forward and up are directions (a delete sends zeros). */
    for (j = 0; j < 3; ++j)
        if (v.position[j] < -32768.0f || v.position[j] > 32768.0f) return OPENCE_DIST_INVALID;
    /* forward and up: as OpenCE's normalize3d, with the fsrra scale on SH-4 (axis_normalise). */
    for (i = 1; i <= 2; ++i)
        if (!axis_normalise(vectors[i])) return OPENCE_DIST_INVALID;
    dce_memcpy(v.region_permutations, p + 124, 8);
    *out = v;
    return OPENCE_DIST_OK;
}

int opence_dist_unit(const opence_dist_view_t *view, size_t *offset,
                     opence_unit_state_t *out)
{
    opence_unit_state_t v;
    const uint8_t *p;
    size_t n, i;
    if (!view || !offset || !out || !view->entries || *offset > view->size ||
        (view->kind != OPENCE_DIST_UNITS && view->kind != OPENCE_DIST_PREDICTION))
        return OPENCE_DIST_INVALID;
    p = view->entries + *offset;
    n = unit_size(p, view->size - *offset);
    if (!n || p[0] >= 128) return OPENCE_DIST_INVALID;
    dce_memset(&v, 0, sizeof(v));
    v.unit_id = -1; v.vehicle_id = -1; v.seat = -1; v.killer = 255; v.up[2] = 32767;
    v.player = p[0]; v.flags = p[1]; v.parts = p[2]; p += 3;
    if (!(v.flags & OPENCE_UNIT_ALIVE)) {
        if (v.parts & OPENCE_UNIT_KILLER) v.killer = *p;
        if (!player(v.killer)) return OPENCE_DIST_INVALID;
    } else {
        v.unit_id = s32(p); p += 4;
        if (!object_id(v.unit_id)) return OPENCE_DIST_INVALID;
        if (v.parts & OPENCE_UNIT_RIDING) {
            v.vehicle_id = s32(p); v.seat = s16(p + 4); p += 6;
            if (!object_id(v.vehicle_id) || v.seat < -1) return OPENCE_DIST_INVALID;
        }
        if (v.flags & OPENCE_UNIT_PLACED) {
            for (i = 0; i < 3; ++i) { v.position[i] = f32(p); p += 4; }
            /* network_distributed.h:202; .c:1946. Axis orthogonality/motion
             * and already-created living object checks remain caller policy. */
            if (!point(v.position, 32768.0f)) return OPENCE_DIST_INVALID;
            for (i = 0; i < 3; ++i) { v.velocity[i] = s16(p); p += 2; }
            for (i = 0; i < 3; ++i) { v.forward[i] = s16(p); p += 2; }
            if (v.parts & OPENCE_UNIT_UP)
                for (i = 0; i < 3; ++i) { v.up[i] = s16(p); p += 2; }
            if (v.parts & 0x80) p += 28;   /* the deck part: passed over, this port plays none */
        }
        if (v.flags & OPENCE_UNIT_PREDICTED) { v.predicted_tick = s16(p); p += 2; }
        v.body = u16(p); v.shield = u16(p + 2); p += 4;
        if (v.parts & OPENCE_UNIT_DAMAGE)
            for (i = 0; i < 4; ++i) { v.damage[i] = u16(p); p += 2; }
        if (v.parts & OPENCE_UNIT_POWERUPS)
            for (i = 0; i < 2; ++i) { v.powerup_ticks[i] = s16(p); p += 2; }
        if (v.parts & OPENCE_UNIT_CAMOUFLAGE) {
            v.unit_flags = p[0]; v.camouflage = p[1];
            if (v.unit_flags & 0xfc) return OPENCE_DIST_INVALID;
        }
    }
    *out = v; *offset += n;
    return OPENCE_DIST_OK;
}

static const uint8_t *fixed_entry(const opence_dist_view_t *v, size_t index,
                                  unsigned kind, size_t stride)
{
    if (!v || !v->entries || v->kind != kind || index >= v->count ||
        v->size != (size_t)v->count * stride) return NULL;
    return v->entries + stride * index;
}

int opence_dist_inventory(const opence_dist_view_t *view, size_t index, opence_inventory_t *out)
{
    opence_inventory_t v;
    const uint8_t *p = fixed_entry(view, index, OPENCE_DIST_INVENTORIES, 64);
    size_t i, j;
    if (!p || !out) return OPENCE_DIST_INVALID;
    /* network_objects.c:312-325,1618-1657,1802-1809,3100-3160.
     * Raw signed magazine counts retained: actual native magazine limits and
     * negative-to-zero application require the matching weapon definition. */
    dce_memset(&v, 0, sizeof(v));
    v.unit_id = s32(p); v.grenades[0] = s8(p[4]); v.grenades[1] = s8(p[5]);
    v.current_weapon = s8(p[6]);
    if (!object_id(v.unit_id) || v.current_weapon < -1 || v.current_weapon >= 4 ||
        v.grenades[0] < 0 || v.grenades[0] > 16 || v.grenades[1] < 0 || v.grenades[1] > 16)
        return OPENCE_DIST_INVALID;
    for (i = 0; i < 4; ++i) {
        v.weapon_ids[i] = s32(p + 8 + i * 4); v.age[i] = u16(p + 56 + i * 2);
        if (v.weapon_ids[i] != -1 && !object_id(v.weapon_ids[i])) return OPENCE_DIST_INVALID;
        for (j = 0; j < 2; ++j) {
            v.rounds_total[i][j] = s16(p + 24 + i * 4 + j * 2);
            v.rounds_loaded[i][j] = s16(p + 40 + i * 4 + j * 2);
        }
    }
    *out = v;
    return OPENCE_DIST_OK;
}

int opence_dist_statistics(const opence_dist_view_t *view, size_t index,
                           opence_player_statistics_t *out)
{
    opence_player_statistics_t v;
    const uint8_t *p = fixed_entry(view, index, OPENCE_DIST_STATISTICS, 64);
    size_t i;
    if (!p || !out) return OPENCE_DIST_INVALID;
    /* game/game.h:58-117, network_distributed.c:440-448,3606-3688.
     * Ignore ABI padding at2,38,62; retain the six-byte game-type union. */
    dce_memset(&v, 0, sizeof(v));
    v.player = s16(p); v.sort_key = s16(p + 4); v.games_played = s16(p + 6);
    v.games_won = s16(p + 8); v.kills_in_a_row = s16(p + 10);
    v.multiple_kills = s16(p + 12); v.last_kill_time = s16(p + 14);
    for (i = 0; i < 4; ++i) { v.kills[i] = s16(p + 16 + i * 2); v.assists[i] = s16(p + 24 + i * 2); }
    v.friendly_fire_kills = s16(p + 32); v.deaths = s16(p + 34); v.suicides = s16(p + 36);
    v.shots_fired = s32(p + 40); v.shots_hit = s32(p + 44); v.seconds_online = s32(p + 48);
    v.killed_teammate_since_death = s16(p + 52); v.custom_data_size = s16(p + 54);
    dce_memcpy(v.multiplayer, p + 56, 6);
    if (v.player < 0 || v.player >= 128 || v.custom_data_size < 0 || v.custom_data_size > 6)
        return OPENCE_DIST_INVALID;
    *out = v;
    return OPENCE_DIST_OK;
}

int opence_dist_action(const opence_dist_view_t *view, size_t *offset, opence_relayed_action_t *out)
{
    opence_relayed_action_t v;
    const uint8_t *p;
    size_t cursor, n, i;
    if (!view || !offset || !out || !view->entries || view->kind != OPENCE_DIST_ACTIONS ||
        view->size < 4) return OPENCE_DIST_INVALID;
    cursor = *offset ? *offset : 4;
    if (cursor < 4 || cursor > view->size) return OPENCE_DIST_INVALID;
    p = view->entries + cursor; n = action_size(p, view->size - cursor);
    if (!n) return OPENCE_DIST_INVALID;
    /* network_distributed.c:392-410,2976-3046,3280-3348. */
    dce_memset(&v, 0, sizeof(v));
    v.host_update = s32(view->entries); v.player = p[0]; v.parts = p[1];
    v.weapon = s8(p[2]); v.grenade = s8(p[3]); v.zoom = s8(p[4]);
    v.yaw = s16(p + 5); v.pitch = s16(p + 7);
    v.throttle[0] = s8(p[9]); v.throttle[1] = s8(p[10]); v.trigger = p[11];
    v.buttons[0] = u16(p + 12); p += 14;
    if (v.player >= 128 || v.weapon < -1 || v.weapon >= 4 ||
        v.grenade < -1 || v.grenade >= 2 || v.zoom < -1) return OPENCE_DIST_INVALID;
    for (i = 1; i < 4; ++i) {
        v.buttons[i] = v.buttons[i - 1];
        if (v.parts & (1u << (i - 1))) { v.buttons[i] = u16(p); p += 2; }
    }
    *out = v; *offset = cursor + n;
    return OPENCE_DIST_OK;
}

int opence_dist_object_state(const opence_dist_view_t *view, size_t index, opence_object_state_t *out)
{
    opence_object_state_t v;
    const uint8_t *p = fixed_entry(view, index, OPENCE_DIST_OBJECT_STATES, 44);
    size_t i;
    if (!p || !out) return OPENCE_DIST_INVALID;
    /* network_objects.c:293-310,1608-1615; quantized axes/velocity same scales
     * as units, angular velocity /4096. Bit4, not bit5 alone, asserts light. */
    dce_memset(&v, 0, sizeof(v));
    v.object_id = s32(p); v.flags = p[4]; v.predicted_tick = s16(p + 6);
    if (!object_id(v.object_id) || (v.flags & 0xc0)) return OPENCE_DIST_INVALID;
    for (i = 0; i < 3; ++i) {
        v.position[i] = f32(p + 8 + i * 4); v.forward[i] = s16(p + 20 + i * 2);
        v.up[i] = s16(p + 26 + i * 2); v.velocity[i] = s16(p + 32 + i * 2);
        v.angular_velocity[i] = s16(p + 38 + i * 2);
    }
    if (!point(v.position, 32768)) return OPENCE_DIST_INVALID;
    *out = v;
    return OPENCE_DIST_OK;
}

static int read_damage(const uint8_t *p, opence_damage_t *v)
{
    size_t i;
    /* network_damage.c:291-310,556-598,1960-1970: owner may be absent for
     * environment damage. Shared damage is68 B; kind10 starts it at8, while
     * kind11 starts it at4. Neither may be cast to the other layout. */
    dce_memset(v, 0, sizeof(*v));
    v->definition_id = s32(p); v->flags = u32(p + 4); v->owner_player = p[8];
    v->owner_team = s16(p + 10); v->owner_object_id = s32(p + 12);
    for (i = 0; i < 3; ++i) {
        v->origin[i] = f32(p + 16 + i * 4); v->epicenter[i] = f32(p + 28 + i * 4);
        v->direction[i] = f32(p + 40 + i * 4);
    }
    v->scale = f32(p + 52); v->multiplier = f32(p + 56);
    v->material_effect_scale = f32(p + 60); v->material_type = s16(p + 64);
    return v->definition_id != -1 && player(v->owner_player) &&
           v->owner_team >= -1 && v->owner_team < 128 &&
           (v->owner_object_id == -1 || object_id(v->owner_object_id)) &&
           point(v->origin, 32768) && point(v->epicenter, 32768) && point(v->direction, 2) &&
           finite32(v->scale) && finite32(v->multiplier) && finite32(v->material_effect_scale);
}

int opence_dist_damage(const opence_dist_view_t *view, size_t index, opence_damage_event_t *out)
{
    opence_damage_event_t v;
    const uint8_t *p = fixed_entry(view, index, OPENCE_DIST_DAMAGE, 108);
    if (!p || !out) return OPENCE_DIST_INVALID;
    /* network_damage.c:312-337,850-965,2609-2680,2686-2760. No life mutation,
     * score addition or replay here. Reliable kills repeat; dedup by actual
     * full life identity at application. Aftermath is explicitly not death. */
    dce_memset(&v, 0, sizeof(v));
    v.kind = p[0]; v.player = p[1]; v.kill_flags = p[2]; v.object_id = s32(p + 4);
    if (v.kind > OPENCE_DAMAGE_STATIC || !player(v.player) || (v.kill_flags & 0xf8) ||
        (v.kind == OPENCE_DAMAGE_PLAYER_EFFECT ? (v.object_id != -1 || v.player == 255) :
         !object_id(v.object_id)) || !read_damage(p + 8, &v.damage)) return OPENCE_DIST_INVALID;
    v.being_damaged_flags = u32(p + 76); v.shield_damage = f32(p + 80);
    v.body_damage = f32(p + 84); v.body_multiplier = f32(p + 88); v.total_damage = f32(p + 92);
    v.body_part = s16(p + 96); v.node = s16(p + 98); v.region = s16(p + 100);
    v.material = s16(p + 102); v.killer_score = s32(p + 104);
    if (!finite32(v.shield_damage) || !finite32(v.body_damage) || !finite32(v.body_multiplier) ||
        !finite32(v.total_damage) || v.node < -1 || v.region < -1 || v.region >= 8 ||
        v.material < -1) return OPENCE_DIST_INVALID;
    *out = v;
    return OPENCE_DIST_OK;
}

int opence_dist_slayer(const opence_dist_view_t *view, unsigned player_index,
                       unsigned team_index, enum opence_rules_context context,
                       opence_slayer_player_t *out)
{
    opence_slayer_player_t v;
    const uint8_t *p;
    if (context != OPENCE_RULES_STANDARD_SLAYER) return OPENCE_DIST_UNSUPPORTED;
    if (!view || !out || !view->entries || view->kind != OPENCE_DIST_RULES ||
        view->count || view->size != 1412 || player_index >= 128 || team_index >= 128)
        return OPENCE_DIST_INVALID;
    /* game_engine.c:655-661,9757-9818; game_engine_slayer.c:119-125,725-811.
     * Postgame prefix then128 team scores,128 individual scores,128 targets,
     *128 speeds. No array copied. Context must exclude Infection/mods. */
    p = view->entries; dce_memset(&v, 0, sizeof(v));
    v.postgame_state = s32(p); v.team_score = s32(p + 4 + team_index * 4);
    v.individual_score = s32(p + 516 + player_index * 4);
    v.target = p[1028 + player_index]; v.speed = u16(p + 1156 + player_index * 2);
    if (v.postgame_state < 0 || v.postgame_state > 3 || !player(v.target)) return OPENCE_DIST_INVALID;
    *out = v;
    return OPENCE_DIST_OK;
}

int opence_dist_ctf(const opence_dist_view_t *view, enum opence_rules_context context, opence_ctf_state_t *out)
{
    opence_ctf_state_t v;
    const uint8_t *p;
    if (context != OPENCE_RULES_CTF) return OPENCE_DIST_UNSUPPORTED;
    if (!view || !out || !view->entries || view->kind != OPENCE_DIST_RULES || view->count || view->size != OPENCE_COMPACT_STATE_CTF)
        return OPENCE_DIST_INVALID;
    /* Chupathingy (pin 93e5a61c): the postgame prefix, then source/game/game_engine_ctf.c ctf_network_state (0x38 assert :1629, written :1646): weapon_indices[2] +4, scores[2] +12,
     * flag_warnings[2] +20 (2 B pad), flag_warning_ticks[2] +24, flag_swap_timer +32, flag_indices[2] +36, flag_team_indices[2] +44,
     * captures +48, capturers +50, grabs +52, grabbers +54, returns +56, returners +58. Read byte-wise: no wider access to the buffer. */
    p = view->entries; dce_memset(&v, 0, sizeof(v));
    v.postgame_state = s32(p); v.swap_timer = s32(p + 32);
    for (unsigned t = 0; t < 2; ++t) {
        v.score[t] = s32(p + 12 + t * 4); v.warning[t] = p[20 + t];
        v.flag_id[t] = s32(p + 36 + t * 4); v.flag_team[t] = s16(p + 44 + t * 2);
        v.captures[t] = p[48 + t]; v.capturers[t] = p[50 + t]; v.grabs[t] = p[52 + t];
        v.grabbers[t] = p[54 + t]; v.returns[t] = p[56 + t]; v.returners[t] = p[58 + t];
        if ((v.flag_id[t] != -1 && !object_id(v.flag_id[t])) || v.flag_team[t] < -1 || v.flag_team[t] > 1 || v.warning[t] > 1 ||
            !player(v.capturers[t]) || !player(v.grabbers[t]) || !player(v.returners[t])) return OPENCE_DIST_INVALID;
    }
    if (v.postgame_state < 0 || v.postgame_state > 3 || v.swap_timer < 0) return OPENCE_DIST_INVALID;
    *out = v;
    return OPENCE_DIST_OK;
}

int opence_dist_king(const opence_dist_view_t *view, enum opence_rules_context context, const uint8_t *team, unsigned count, opence_king_state_t *out)
{
    opence_king_state_t v;
    const uint8_t *p;
    if (context != OPENCE_RULES_KING) return OPENCE_DIST_UNSUPPORTED;
    if (!view || !out || !team || count > OPENCE_KING_SLOTS || !view->entries || view->kind != OPENCE_DIST_RULES || view->count ||
        view->size != OPENCE_COMPACT_STATE_KING) return OPENCE_DIST_INVALID;
    /* Chupathingy (pin 93e5a61c): the postgame prefix, then source/game/game_engine_king.h king_globals at 128 slots: score[128] +4, score_tick[128] +516,
     * on_the_hill[128] +1028, hill_point_count +1156, hill_points[12] +1160, convex_hull[12] +1304, hill_center +1400, hill_state +1412,
     * hill_controlled_count +1416, hill_previous_controller +1420, hill_top +1424, hill_bottom +1428, hill_id +1432, hill_timer +1436. Read byte-wise. */
    p = view->entries; dce_memset(&v, 0, sizeof(v));
    v.postgame_state = s32(p); v.hill_id = s32(p + 1432);
    if (v.postgame_state < 0 || v.postgame_state > 3 || v.hill_id < -32768 || v.hill_id > 32767) return OPENCE_DIST_INVALID;
    for (unsigned i = 0; i < count; ++i) {
        if (team[i] >= 128) return OPENCE_DIST_INVALID;
        v.score[i] = s32(p + 4 + team[i] * 4u);
        if (v.score[i] < 0) return OPENCE_DIST_INVALID;
    }
    *out = v;
    return OPENCE_DIST_OK;
}

int opence_dist_oddball(const opence_dist_view_t *view, enum opence_rules_context context, const uint8_t *roster, const uint8_t *team, unsigned count,
                        opence_oddball_state_t *out)
{
    opence_oddball_state_t v;
    const uint8_t *p;
    if (context != OPENCE_RULES_ODDBALL) return OPENCE_DIST_UNSUPPORTED;
    if (!view || !out || !roster || !team || count > OPENCE_KING_SLOTS || !view->entries || view->kind != OPENCE_DIST_RULES || view->count ||
        view->size != OPENCE_COMPACT_STATE_ODDBALL) return OPENCE_DIST_INVALID;
    /* Chupathingy (pin 93e5a61c): the postgame prefix, then source/game/game_engine_oddball.c oddball_network_state at 128 slots: team_score[128] +4,
     * individual_score[128] +516, ball_spawn_timer[16] +1028, current_ball_owner[16] +1092, resets +1108, touched_resets +1109, transfers +1110,
     * transfer_player +1111. Read byte-wise. */
    p = view->entries; dce_memset(&v, 0, sizeof(v));
    v.postgame_state = s32(p);
    if (v.postgame_state < 0 || v.postgame_state > 3) return OPENCE_DIST_INVALID;
    for (unsigned i = 0; i < count; ++i) {
        if (team[i] >= 128 || roster[i] >= 128) return OPENCE_DIST_INVALID;
        v.team_score[i] = s32(p + 4 + team[i] * 4u); v.individual_score[i] = s32(p + 516 + roster[i] * 4u);
        if (v.team_score[i] < 0 || v.individual_score[i] < 0) return OPENCE_DIST_INVALID;
    }
    for (unsigned b = 0; b < OPENCE_ODDBALL_BALLS; ++b) {
        v.spawn_timer[b] = s32(p + 1028 + b * 4u); v.owner[b] = p[1092 + b];
        if (v.spawn_timer[b] < 0 || !player(v.owner[b])) return OPENCE_DIST_INVALID;
    }
    v.resets = p[1108]; v.touched_resets = p[1109]; v.transfers = p[1110]; v.transfer_player = p[1111];
    if (!player(v.transfer_player)) return OPENCE_DIST_INVALID;
    *out = v;
    return OPENCE_DIST_OK;
}

/* a host flag index: 0..31 (MAXIMUM_RACE_FLAGS), or -1 none */
static int race_flag(int32_t f) { return f >= -1 && f < 32; }
int opence_dist_race(const opence_dist_view_t *view, enum opence_rules_context context, const uint8_t *roster, const uint8_t *team, unsigned count,
                     opence_race_state_t *out)
{
    opence_race_state_t v;
    const uint8_t *p;
    if (context != OPENCE_RULES_RACE) return OPENCE_DIST_UNSUPPORTED;
    if (!view || !out || !roster || !team || count > OPENCE_KING_SLOTS || !view->entries || view->kind != OPENCE_DIST_RULES || view->count ||
        view->size != OPENCE_COMPACT_STATE_RACE) return OPENCE_DIST_INVALID;
    /* Chupathingy (pin 93e5a61c): the postgame prefix, then source/game/game_engine_race.c race_network_state (:1614) at 128 slots: race_globals
     * (lap_completed_value +4, first_flag[128] +8, lap_bit_vector[128] +520, rally_flag +1032, team_laps[128] +1036, persistent_team_score +1548,
     * vehicles_have_been_added +1552), touches[128] +1556, laps[128] +1684, best_laps[128] +1812, last_lap_times[128] +1940, best_lap_times[128] +2196,
     * laps_completed[128] +2452. Read byte-wise. */
    p = view->entries; dce_memset(&v, 0, sizeof(v));
    v.postgame_state = s32(p); v.done_mask = (uint32_t)s32(p + 4); v.rally_flag = s32(p + 1032);
    if (v.postgame_state < 0 || v.postgame_state > 3 || !race_flag(v.rally_flag)) return OPENCE_DIST_INVALID;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned a = roster[i];
        if (team[i] >= 128 || a >= 128) return OPENCE_DIST_INVALID;
        v.first_flag[i] = s32(p + 8 + a * 4u); v.lap_bits[i] = (uint32_t)s32(p + 520 + a * 4u); v.team_laps[i] = s32(p + 1036 + team[i] * 4u);
        v.touches[i] = p[1556 + a]; v.laps[i] = p[1684 + a]; v.best_laps[i] = p[1812 + a];
        v.last_lap_time[i] = s16(p + 1940 + a * 2u); v.best_lap_time[i] = s16(p + 2196 + a * 2u); v.laps_completed[i] = s16(p + 2452 + a * 2u);
        if (!race_flag(v.first_flag[i]) || v.team_laps[i] < 0 || v.last_lap_time[i] < 0 || v.best_lap_time[i] < 0 || v.laps_completed[i] < 0)
            return OPENCE_DIST_INVALID;
    }
    *out = v;
    return OPENCE_DIST_OK;
}

int opence_dist_ping(const opence_dist_view_t *view, size_t index, opence_player_ping_t *out)
{
    opence_player_ping_t v;
    const uint8_t *p = fixed_entry(view, index, OPENCE_DIST_PINGS, 4);
    if (!p || !out || p[0] >= 128) return OPENCE_DIST_INVALID;
    /* network_distributed.c:456-465,3542-3558. 65535 UNKNOWN retained. */
    dce_memset(&v, 0, sizeof(v)); v.player = p[0]; v.milliseconds = u16(p + 2);
    *out = v;
    return OPENCE_DIST_OK;
}

int opence_dist_aim_assist(const opence_dist_view_t *view, opence_aim_assist_policy_t *out)
{
    const uint8_t *p = fixed_entry(view, 0, OPENCE_DIST_AIM_ASSIST, 4);
    if (!p || !out || view->count != 1 || u16(p) > 1 || u16(p + 2)) return OPENCE_DIST_INVALID;
    out->block_mouse = u16(p);
    return OPENCE_DIST_OK;
}

int opence_dist_shield_effects(const opence_dist_view_t *view, opence_shield_effects_policy_t *out)
{
    const uint8_t *p = fixed_entry(view, 0, OPENCE_DIST_SHIELD_EFFECTS, 4);
    if (!p || !out || view->count != 1 || u16(p) > 6 || u16(p + 2)) return OPENCE_DIST_INVALID;
    out->effects = u16(p);
    return OPENCE_DIST_OK;
}

int opence_dist_pickup(const opence_dist_view_t *view, size_t index, opence_pickup_t *out)
{
    opence_pickup_t v;
    const uint8_t *p = fixed_entry(view, index, OPENCE_DIST_PICKUPS, 8);
    if (!p || !out) return OPENCE_DIST_INVALID;
    /* network_distributed.c:430-438,3440-3507; game/players.c:288-314,
     *1570-1628,4315-4326. Native presentation notice; inventory is separate. */
    v.player = p[0]; v.kind = p[1]; v.count = s16(p + 2); v.definition_id = s32(p + 4);
    if (v.player >= 128 || v.kind > OPENCE_PICKUP_POWERUP || v.count < 0 ||
        v.definition_id == -1) return OPENCE_DIST_INVALID;
    *out = v;
    return OPENCE_DIST_OK;
}

int opence_dist_notice(const opence_dist_view_t *view, opence_host_notice_t *out)
{
    opence_host_notice_t v;
    size_t i;
    if (!view || !out || !view->entries || view->kind != OPENCE_DIST_NOTICE ||
        shape(view->kind, view->count, view->entries, view->size,
              OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) != OPENCE_DIST_OK) return OPENCE_DIST_INVALID;
    dce_memset(&v, 0, sizeof(v));
    for (i = 0; i + 1 < view->size; ++i) {
        uint8_t c = view->entries[i];
        v.text[i] = c < 32 || c > 126 ? '?' : (char)c;
    }
    *out = v;
    return OPENCE_DIST_OK;
}

size_t opence_dist_encode_prediction(void *dst, size_t cap, const opence_unit_state_t *v)
{
    if (!dst || !v || !object_id(v->unit_id) || v->player >= 128 ||
        (v->flags & (OPENCE_UNIT_ALIVE | OPENCE_UNIT_PLACED)) !=
            (OPENCE_UNIT_ALIVE | OPENCE_UNIT_PLACED) ||
        (v->flags & (OPENCE_UNIT_PREDICTED | OPENCE_UNIT_FRIENDLY_FIRE | OPENCE_UNIT_VEHICLE_KILL)) ||
        (v->parts & (OPENCE_UNIT_RIDING | OPENCE_UNIT_KILLER)) ||
        v->vehicle_id != -1 || !point(v->position,32768) || (v->unit_flags & 0xfc)) return 0;
    unsigned parts=0;
    if (v->up[0] || v->up[1] || v->up[2] != 32767) parts |= OPENCE_UNIT_UP;
    if (v->damage[0] || v->damage[1] || v->damage[2] || v->damage[3]) parts |= OPENCE_UNIT_DAMAGE;
    if (v->powerup_ticks[0] || v->powerup_ticks[1]) parts |= OPENCE_UNIT_POWERUPS;
    if (v->unit_flags || v->camouflage) parts |= OPENCE_UNIT_CAMOUFLAGE;
    const size_t n=35u + ((parts & OPENCE_UNIT_UP)?6u:0u) +
        ((parts & OPENCE_UNIT_DAMAGE)?8u:0u) + ((parts & OPENCE_UNIT_POWERUPS)?4u:0u) +
        ((parts & OPENCE_UNIT_CAMOUFLAGE)?2u:0u);
    if (cap<n) return 0;
    uint8_t *p=dst;
    p[0]=v->player;p[1]=v->flags;p[2]=(uint8_t)parts;p+=3;
    w32(p,(uint32_t)v->unit_id);p+=4;
    for(unsigned i=0;i<3;i++,p+=4) wf32(p,v->position[i]);
    for(unsigned i=0;i<3;i++,p+=2) w16(p,(uint16_t)v->velocity[i]);
    for(unsigned i=0;i<3;i++,p+=2) w16(p,(uint16_t)v->forward[i]);
    if(parts & OPENCE_UNIT_UP) for(unsigned i=0;i<3;i++,p+=2) w16(p,(uint16_t)v->up[i]);
    w16(p,v->body);w16(p+2,v->shield);p+=4;
    if(parts & OPENCE_UNIT_DAMAGE) for(unsigned i=0;i<4;i++,p+=2) w16(p,v->damage[i]);
    if(parts & OPENCE_UNIT_POWERUPS) for(unsigned i=0;i<2;i++,p+=2) w16(p,(uint16_t)v->powerup_ticks[i]);
    if(parts & OPENCE_UNIT_CAMOUFLAGE) {p[0]=v->unit_flags;p[1]=v->camouflage;}
    return n;
}

size_t opence_dist_encode_fire_origin(void *dst, size_t cap, const opence_fire_origin_t *v)
{
    if (!dst || !v || cap < 8 || v->player >= 128) return 0;
    /* Exact unpack/reach test from network_damage.c2795-2818; quantization at
     * the sphere boundary can make an otherwise valid float offset too far. */
    const float x=v->offset[0]/4096.0f,y=v->offset[1]/4096.0f,z=v->offset[2]/4096.0f;
    if (x*x+y*y+z*z > .4f*.4f) return 0;
    uint8_t *p=dst;p[0]=v->player;p[1]=0;
    for(unsigned i=0;i<3;i++)w16(p+2+2*i,(uint16_t)v->offset[i]);
    return 8;
}

size_t opence_dist_encode_input(void *dst, size_t cap, const opence_player_input_t *v)
{
    uint8_t *p = dst;
    size_t i;
    /* network_distributed.c:370-391,2766-2797; players.h:52-69;
     * player_queues_new.c:1082-1092; units.h:29,103-145,314-318. */
    if (!p || !v || cap < 52 || v->player >= 128 || v->coop_no_friendly_fire > 1 ||
        !finite32(v->yaw) || !finite32(v->pitch) || !bounded(v->throttle[0], 1) ||
        !bounded(v->throttle[1], 1) || !bounded(v->trigger, 1) || v->trigger < 0 ||
        v->weapon < -1 || v->weapon > 3 || v->grenade < -1 || v->grenade > 1 ||
        v->zoom < -1 || (v->controls & UINT32_C(0xffff0000))) return 0;
    dce_memset(p, 0, 52);
    p[0] = v->player; p[1] = v->bsp; p[2] = v->coop_no_friendly_fire;
    w32(p + 4, (uint32_t)v->client_tick); w32(p + 8, (uint32_t)v->observed_host_tick);
    w32(p + 12, v->controls); wf32(p + 16, v->yaw); wf32(p + 20, v->pitch);
    wf32(p + 24, v->throttle[0]); wf32(p + 28, v->throttle[1]); wf32(p + 32, v->trigger);
    w16(p + 36, (uint16_t)v->weapon); w16(p + 38, (uint16_t)v->grenade);
    w16(p + 40, (uint16_t)v->zoom);
    for (i = 0; i < 4; ++i) w16(p + 44 + i * 2, v->buttons[i]);
    return 52;
}

size_t opence_dist_encode_hit(void *dst, size_t cap, const opence_hit_report_t *v)
{
    uint8_t *p = dst;
    const opence_damage_t *d;
    size_t i;
    if (!p || !v || cap < 108) return 0;
    d = &v->damage;
    /* network_damage.c:282-358,1940-1970,2198-2474. Exact native maxima where
     * available; tag group, indices within the actual model, damage flags and
     * dynamic weapon/history bounds require native/content knowledge. */
    if (!object_id(v->target_id) || d->definition_id == -1 || d->owner_player >= 128 ||
        !object_id(d->owner_object_id) || d->owner_team < -1 || d->owner_team >= 128 ||
        !point(d->origin, 32768) || !point(d->epicenter, 32768) || !point(d->direction, 2) ||
        !bounded(d->scale, 1.5f) || d->scale < 0 || !finite32(d->multiplier) ||
        !finite32(d->material_effect_scale) || !point(v->target_position, 32768) ||
        !point(v->normal, v->has_normal ? 2.0f : FLT_MAX) || v->has_normal > 1 ||
        v->node < -1 || v->region < -1 || v->region >= 8 || v->material < -1 ||
        v->observed_host_tick == -1) return 0;
    dce_memset(p, 0, 108);
    w32(p, (uint32_t)v->target_id); w32(p + 4, (uint32_t)d->definition_id);
    w32(p + 8, d->flags); p[12] = d->owner_player;
    w16(p + 14, (uint16_t)d->owner_team); w32(p + 16, (uint32_t)d->owner_object_id);
    for (i = 0; i < 3; ++i) {
        wf32(p + 20 + i * 4, d->origin[i]); wf32(p + 32 + i * 4, d->epicenter[i]);
        wf32(p + 44 + i * 4, d->direction[i]); wf32(p + 72 + i * 4, v->target_position[i]);
        wf32(p + 84 + i * 4, v->normal[i]);
    }
    wf32(p + 56, d->scale); wf32(p + 60, d->multiplier);
    wf32(p + 64, d->material_effect_scale); w16(p + 68, (uint16_t)d->material_type);
    w16(p + 96, (uint16_t)v->node); w16(p + 98, (uint16_t)v->region);
    w16(p + 100, (uint16_t)v->material); p[102] = v->has_normal;
    w32(p + 104, (uint32_t)v->observed_host_tick);
    return 108;
}

size_t opence_dist_frame(void *dst, size_t cap, uint8_t kind, uint8_t count,
                         int32_t tick, const void *payload, size_t size,
                         enum opence_dist_transport transport,
                         enum opence_dist_direction direction)
{
    uint8_t *p = dst;
    uint16_t header;
    if (!p || (size && !payload) || size > OPENCE_DIST_TCP_MAX - 8 || cap < size + 8 ||
        (transport != OPENCE_DIST_TCP && transport != OPENCE_DIST_UDP) ||
        (direction != OPENCE_DIST_FROM_HOST && direction != OPENCE_DIST_FROM_CLIENT) ||
        (transport == OPENCE_DIST_UDP && size > OPENCE_DIST_UDP_MAX - 8) ||
        shape(kind, count, payload, size, transport, direction) != OPENCE_DIST_OK) return 0;
    if (size) dce_memmove(p + 8, payload, size);
    header = (uint16_t)(((size + 8) << 4) | 8);
    p[0] = (uint8_t)(header >> 8); p[1] = (uint8_t)header;
    p[2] = kind; p[3] = count; w32(p + 4, (uint32_t)tick);
    return size + 8;
}

/* ---------- network version 42: the compact reliable forms (dce_compact.h). DCE-fork wire (lamb2k/opence-dce-server, the official servers), not Chupathingy's and not Delta's:
 * kept only for a 42 advertisement WITHOUT the Delta tag (see opence_session.h). */

void opence_compact_reset(opence_compact_t *c)
{
    dce_memset(c, 0, sizeof(*c));
    dce_change_context_reset(&c->change);
}

/* the generation byte: another one than this stream holds starts it afresh (as the server's expand does) */
static int compact_generation(opence_compact_t *c, uint8_t generation)
{
    if (!c->valid || c->generation != generation) {
        if (c->failed && c->generation == generation) return OPENCE_DIST_INVALID;
        opence_compact_reset(c);
        c->generation = generation; c->valid = 1;
    }
    return c->failed ? OPENCE_DIST_INVALID : OPENCE_DIST_OK;
}

int opence_dist_compact_begin(const opence_dist_view_t *view, opence_compact_t *c)
{
    if (!view || !c || !view->entries || view->kind != OPENCE_DIST_COMPACT_OBJECTS ||
        view->size < 6 || view->count < 1) return OPENCE_DIST_INVALID;
    return compact_generation(c, view->entries[0]);
}

int opence_dist_compact_object(const opence_dist_view_t *view, size_t *offset, opence_compact_t *c,
                               opence_object_change_t *out)
{
    struct dce_change d;
    opence_object_change_t v;
    size_t at, n, i, j;
    if (!view || !offset || !c || !out || !view->entries || view->kind != OPENCE_DIST_COMPACT_OBJECTS ||
        c->failed) return OPENCE_DIST_INVALID;
    at = *offset ? *offset : 1;
    if (at > view->size) return OPENCE_DIST_INVALID;
    n = dce_change_decode(&c->change, view->entries + at, view->size - at, &d);
    if (!n) { c->failed = 1; return OPENCE_DIST_INVALID; }
    *offset = at + n;
    dce_memset(&v, 0, sizeof(v));
    v.change = d.change; v.flags = d.flags; v.owner_player = d.owner_player; v.shader_permutation = d.shader;
    v.object_id = d.object_index; v.definition_id = d.definition_index;
    v.owner_team = d.owner_team; v.variant = d.variant;
    for (j = 0; j < 3; ++j) {
        v.position[j] = d.position[j]; v.forward[j] = d.forward[j]; v.up[j] = d.up[j];
        v.velocity[j] = d.velocity[j]; v.angular_velocity[j] = d.angular_velocity[j];
    }
    for (i = 0; i < 4; ++i) for (j = 0; j < 3; ++j) v.colors[i][j] = d.colors[i][j];
    dce_memcpy(v.region_permutations, d.regions, 8);
    /* the checks of opence_dist_object, on what a native sender can make */
    if (v.change > 1 || (v.flags & 0xf8) || !object_id(v.object_id) ||
        (!v.change && (!player(v.owner_player) || v.owner_team < -1 || v.owner_team >= 128 ||
                       v.definition_id == -1))) return OPENCE_DIST_ROUTE;
    if (!v.change) {
        float *vectors[] = {v.position, v.forward, v.up, v.velocity, v.angular_velocity};
        for (i = 0; i < 5; ++i) for (j = 0; j < 3; ++j)
            if (!finite32(vectors[i][j])) return OPENCE_DIST_ROUTE;
        for (j = 0; j < 3; ++j)
            if (v.position[j] < -32768.0f || v.position[j] > 32768.0f) return OPENCE_DIST_ROUTE;
        for (i = 1; i <= 2; ++i)
            if (!axis_normalise(vectors[i])) return OPENCE_DIST_ROUTE;
    }
    *out = v;
    return OPENCE_DIST_OK;
}

int opence_dist_compact_state(const opence_dist_view_t *view, opence_compact_t *c)
{
    size_t size;
    int r;
    if (!view || !c || !view->entries || view->kind != OPENCE_DIST_COMPACT_STATE || view->count ||
        view->size < 4) return OPENCE_DIST_INVALID;
    r = compact_generation(c, view->entries[0]);
    if (r != OPENCE_DIST_OK) return r;
    size = c->state_size;
    if (!dce_state_decode(c->state, &size, sizeof(c->state), view->entries + 1, view->size - 1)) {
        c->failed = 1; return OPENCE_DIST_INVALID;
    }
    c->state_size = (uint16_t)size;
    return OPENCE_DIST_OK;
}

/* ---------- network version 42: the datagram forms (kinds 99 and 100) rewritten as legacy entries */

/* Security review S3-1 / S3-2 (2026-11-09): dce_compact.c (the server's codec, a byte copy) commits a decoded record as its chain's new base before
 * this client validates it. So a record refused here, or one whose position left the 24-bit range a key can carry (a dead unit's position is in no
 * legacy entry, so no other check sees it), takes its chain down at once (valid 0) and asks for keys: no later delta builds on a refused base,
 * and a kept base is always inside +-2^23, so the decoder's int32 += int16 cannot overflow however many deltas follow. Wire bytes unchanged. */
static int c_position_ok(const int32_t p[3])
{
    for (int i = 0; i < 3; ++i) if (p[i] < -8388608 || p[i] > 8388607) return 0;
    return 1;
}

int opence_dist_compact_unit(const opence_dist_view_t *view, size_t *offset, struct dce_unit_chain *chains,
                             uint8_t *out, size_t *out_size, uint8_t *need_keys)
{
    struct dce_unit u;
    opence_dist_view_t one;
    opence_unit_state_t check;
    size_t n, at = 0, i, k;
    int status = 0;
    if (!view || !offset || !chains || !out || !out_size || !need_keys || !view->entries ||
        view->kind != OPENCE_DIST_COMPACT_UNITS || *offset > view->size) return OPENCE_DIST_INVALID;
    *out_size = 0;
    n = dce_unit_decode(chains, OPENCE_COMPACT_UNIT_CHAINS, view->entries + *offset, view->size - *offset, &u, &status);
    if (!n) return OPENCE_DIST_INVALID;
    *offset += n;
    if (!status) { *need_keys = 1; return OPENCE_DIST_OK; }
    /* status 1: the record's chain is chains[u.player] (dce_unit_decode picks it by the head's index) and now holds u */
    if (!c_position_ok(u.position)) { chains[u.player].valid = 0; *need_keys = 1; return OPENCE_DIST_ROUTE; }
    /* the legacy unit entry (opence_dist_unit's order) */
    out[at++] = u.player; out[at++] = u.flags; out[at++] = u.parts;
    if (!(u.flags & OPENCE_UNIT_ALIVE)) {
        if (u.parts & OPENCE_UNIT_KILLER) out[at++] = u.killer;
    } else {
        w32(out + at, u.unit_index); at += 4;
        if (u.parts & OPENCE_UNIT_RIDING) { w32(out + at, u.vehicle_index); w16(out + at + 4, (uint16_t)u.seat); at += 6; }
        if (u.flags & OPENCE_UNIT_PLACED) {
            for (i = 0; i < 3; ++i) { wf32(out + at, dce_position_dequantize(u.position[i])); at += 4; }
            for (i = 0; i < 3; ++i) { w16(out + at, (uint16_t)u.velocity[i]); at += 2; }
            for (i = 0; i < 3; ++i) { w16(out + at, (uint16_t)u.forward[i]); at += 2; }
            if (u.parts & OPENCE_UNIT_UP) for (i = 0; i < 3; ++i) { w16(out + at, (uint16_t)u.up[i]); at += 2; }
        }
        if (u.flags & OPENCE_UNIT_PREDICTED) { w16(out + at, (uint16_t)u.predicted); at += 2; }
        w16(out + at, u.body); w16(out + at + 2, u.shield); at += 4;
        if (u.parts & OPENCE_UNIT_DAMAGE) for (k = 0; k < 4; ++k) { w16(out + at, u.damage[k]); at += 2; }
        if (u.parts & OPENCE_UNIT_POWERUPS) for (k = 0; k < 2; ++k) { w16(out + at, (uint16_t)u.powerups[k]); at += 2; }
        if (u.parts & OPENCE_UNIT_CAMOUFLAGE) { out[at++] = u.unit_flags; out[at++] = u.camouflage; }
    }
    /* what a native sender can make: the checks of the legacy decoder, on this one entry */
    dce_memset(&one, 0, sizeof(one));
    one.entries = out; one.size = at; one.count = 1; one.kind = OPENCE_DIST_UNITS;
    i = 0;
    if (opence_dist_unit(&one, &i, &check) != OPENCE_DIST_OK || i != at) { chains[u.player].valid = 0; *need_keys = 1; return OPENCE_DIST_ROUTE; }
    *out_size = at;
    return OPENCE_DIST_OK;
}

int opence_dist_compact_object_index(const opence_dist_view_t *view, size_t offset, uint16_t *index)
{
    if (!view || !index || !view->entries || view->kind != OPENCE_DIST_COMPACT_OBJECT_STATES || offset >= view->size)
        return OPENCE_DIST_INVALID;
    return dce_object_peek(view->entries + offset, view->size - offset, index) ? OPENCE_DIST_OK : OPENCE_DIST_INVALID;
}

static int16_t c_axis(float x)
{
    const float scaled = x * 32767.0f + (x < 0.0f ? -0.5f : 0.5f);
    return scaled >= 32767.0f ? 32767 : scaled <= -32767.0f ? -32767 : (int16_t)scaled;
}

int opence_dist_compact_object_state(const opence_dist_view_t *view, size_t *offset, struct dce_object_chain *chain,
                                     uint8_t *out, size_t *out_size, uint8_t *need_keys)
{
    struct dce_object o;
    struct dce_object_chain scratch;
    opence_dist_view_t one;
    opence_object_state_t check;
    float f[3], up[3];
    size_t n, i;
    int status = 0;
    if (!view || !offset || !out || !out_size || !need_keys || !view->entries ||
        view->kind != OPENCE_DIST_COMPACT_OBJECT_STATES || *offset > view->size) return OPENCE_DIST_INVALID;
    *out_size = 0;
    if (!chain) { dce_memset(&scratch, 0, sizeof(scratch)); chain = &scratch; }
    n = dce_object_decode(chain, view->entries + *offset, view->size - *offset, &o, &status);
    if (!n) return OPENCE_DIST_INVALID;
    *offset += n;
    if (!status) { *need_keys = 1; return OPENCE_DIST_OK; }
    if (!c_position_ok(o.position)) { chain->valid = 0; *need_keys = 1; return OPENCE_DIST_ROUTE; }
    /* the legacy object state entry (44 B, opence_dist_object_state's layout) */
    dce_memset(out, 0, OPENCE_COMPACT_OBJECT_LEGACY);
    w32(out, o.object_index); out[4] = o.flags; w16(out + 6, (uint16_t)o.time);
    for (i = 0; i < 3; ++i) wf32(out + 8 + i * 4, dce_position_dequantize(o.position[i]));
    dce_axes_unpack(o.axes, f, up);
    for (i = 0; i < 3; ++i) {
        w16(out + 20 + i * 2, (uint16_t)c_axis(f[i])); w16(out + 26 + i * 2, (uint16_t)c_axis(up[i]));
        w16(out + 32 + i * 2, (uint16_t)o.velocity[i]); w16(out + 38 + i * 2, (uint16_t)o.angular_velocity[i]);
    }
    dce_memset(&one, 0, sizeof(one));
    one.entries = out; one.size = OPENCE_COMPACT_OBJECT_LEGACY; one.count = 1; one.kind = OPENCE_DIST_OBJECT_STATES;
    if (opence_dist_object_state(&one, 0, &check) != OPENCE_DIST_OK) { chain->valid = 0; *need_keys = 1; return OPENCE_DIST_ROUTE; }
    *out_size = OPENCE_COMPACT_OBJECT_LEGACY;
    return OPENCE_DIST_OK;
}

/* ---------- Chupathingy Delta 42..44: the header's 4 further bytes (the checkpoint epoch)
 * network_rules.c:1113-1244 (header_expand / header_strip / boundary_taken), network_distributed.c:6434-6552.
 * A Delta host writes every message as header(8) + epoch(u32, little endian) + body; a batch has the same 4 bytes in front of EVERY inner message
 * (its size word counts them). A client takes the host's messages of its current epoch alone, none before the first boundary, and the boundary
 * (kind 96, the header alone, count 0, over the stream, not in a batch, an epoch newer than its own) sets it. Everything of kind 92 and up is
 * a kind this port does not play (92 OpenCE's client build, 97..100 / 103..106 MCC, 107 riding): dropped here, as the spec drops them. */
#define EPOCH_BYTES 4u
#define EPOCH_KIND_FIRST 92u

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void put_header_size(uint8_t *p, size_t size)
{
    const uint16_t h = (uint16_t)(((p[0] << 8 | p[1]) & 0xfu) | (size << 4));
    p[0] = (uint8_t)(h >> 8); p[1] = (uint8_t)h;
}

size_t opence_dist_epoch_strip(uint8_t *frame, size_t size, int stream, uint32_t *epoch, int *event)
{
    size_t in = 8 + EPOCH_BYTES, at = 8;
    uint32_t e;
    if (event) *event = OPENCE_EPOCH_DROPPED;
    if (!frame || !epoch || size < in || size > OPENCE_DIST_TCP_MAX) { if (event) *event = OPENCE_EPOCH_BAD; return 0; }
    e = le32(frame + 8);
    if (frame[2] != OPENCE_DIST_BATCH) {
        if (frame[2] == 96) {
            if (size == in && !frame[3] && stream && e && (int32_t)(e - *epoch) > 0) {
                *epoch = e;
                if (event) *event = OPENCE_EPOCH_TAKEN;
            }
            return 0;
        }
        if (frame[2] >= EPOCH_KIND_FIRST || !*epoch || e != *epoch) return 0;
        dce_memmove(frame + 8, frame + in, size - in);
        put_header_size(frame, size - EPOCH_BYTES);
        return size - EPOCH_BYTES;
    }
    /* a batch (UDP): each inner message keeps if it is of the client's epoch and a kind this port plays; the rest are left out */
    while (in < size) {
        size_t length;
        if (size - in < 2) break;
        length = (size_t)frame[in] | ((size_t)frame[in + 1] << 8);
        if (length < 6 + EPOCH_BYTES || length > size - in - 2) break;
        if (*epoch && le32(frame + in + 2 + 6) == *epoch && frame[in + 2] < EPOCH_KIND_FIRST) {
            const size_t out = length - EPOCH_BYTES;
            frame[at] = (uint8_t)out; frame[at + 1] = (uint8_t)(out >> 8);
            dce_memmove(frame + at + 2, frame + in + 2, 6);
            dce_memmove(frame + at + 8, frame + in + 2 + 6 + EPOCH_BYTES, length - 6 - EPOCH_BYTES);
            at += 2 + out;
        }
        in += 2 + length;
    }
    if (at == 8) return 0;
    put_header_size(frame, at);
    return at;
}

size_t opence_dist_epoch_stamp(const uint8_t *frame, size_t size, uint8_t *out, size_t room, uint32_t epoch)
{
    size_t in = 8, at = 8 + EPOCH_BYTES;
    if (!frame || !out || frame == out || size < 8 || size + EPOCH_BYTES > room) return 0;
    dce_memcpy(out, frame, 8);
    out[8] = (uint8_t)epoch; out[9] = (uint8_t)(epoch >> 8); out[10] = (uint8_t)(epoch >> 16); out[11] = (uint8_t)(epoch >> 24);
    if (frame[2] != OPENCE_DIST_BATCH) {
        dce_memcpy(out + at, frame + in, size - in);
        at += size - in;
    } else {
        while (in < size) {
            size_t length;
            if (size - in < 2) return 0;
            length = (size_t)frame[in] | ((size_t)frame[in + 1] << 8);
            if (length < 6 || length > size - in - 2 || at + 2 + length + EPOCH_BYTES > room) return 0;
            out[at] = (uint8_t)(length + EPOCH_BYTES); out[at + 1] = (uint8_t)((length + EPOCH_BYTES) >> 8);
            dce_memcpy(out + at + 2, frame + in + 2, 6);
            out[at + 8] = (uint8_t)epoch; out[at + 9] = (uint8_t)(epoch >> 8);
            out[at + 10] = (uint8_t)(epoch >> 16); out[at + 11] = (uint8_t)(epoch >> 24);
            dce_memcpy(out + at + 12, frame + in + 8, length - 6);
            at += 2 + length + EPOCH_BYTES;
            in += 2 + length;
        }
    }
    if (at > 0xfff) return 0;
    put_header_size(out, at);
    return at;
}
