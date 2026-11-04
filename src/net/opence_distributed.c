#include "opence_distributed.h"

#include <float.h>
#include <string.h>

_Static_assert(sizeof(float) == 4 && FLT_RADIX == 2 && FLT_MANT_DIG == 24 &&
               FLT_MAX_EXP == 128, "requires IEEE binary32");
_Static_assert(sizeof(opence_dist_iter_t) <= 64, "iterator budget");
_Static_assert(sizeof(opence_object_change_t) == 132, "object scratch budget");
_Static_assert(sizeof(opence_unit_state_t) <= 80, "unit scratch budget");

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
    memcpy(&value, &bits, 4);
    return value;
}
static void wf32(uint8_t *p, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, 4);
    w32(p, bits);
}
/* Bit checks remain effective under the game's -ffast-math. */
static int finite32(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, 4);
    return (bits & UINT32_C(0x7f800000)) != UINT32_C(0x7f800000);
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

/* network_distributed.c:1762-1921. Length only, no struct casts or allocation.
 * Reject noncanonical part combinations native write cannot produce. */
static size_t unit_size(const uint8_t *p, size_t size)
{
    size_t n = 3;
    uint8_t flags, parts;
    if (size < 3) return 0;
    flags = p[1]; parts = p[2];
    if (parts & 0xc0) return 0;
    if (!(flags & OPENCE_UNIT_ALIVE)) {
        if (parts & (uint8_t)~OPENCE_UNIT_KILLER) return 0;
        n += (parts & OPENCE_UNIT_KILLER) ? 1u : 0u;
    } else {
        if ((parts & OPENCE_UNIT_KILLER) ||
            ((parts & OPENCE_UNIT_UP) && !(flags & OPENCE_UNIT_PLACED))) return 0;
        n += 4;
        if (parts & OPENCE_UNIT_RIDING) n += 6;
        if (flags & OPENCE_UNIT_PLACED) n += 24 + ((parts & OPENCE_UNIT_UP) ? 6u : 0u);
        if (flags & OPENCE_UNIT_PREDICTED) n += 2;
        n += 4;
        if (parts & OPENCE_UNIT_DAMAGE) n += 8;
        if (parts & OPENCE_UNIT_POWERUPS) n += 4;
        if (parts & OPENCE_UNIT_CAMOUFLAGE) n += 2;
    }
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
    case OPENCE_DIST_OBJECTS: from_client = 0; reliable = 1; stride = 132; break;
    case OPENCE_DIST_SYNCHRONIZED: from_client = 0; reliable = 1; break;
    case OPENCE_DIST_READY: from_client = 1; reliable = 1; break;
    case OPENCE_DIST_HITS: from_client = 1; reliable = 1; stride = 108; break;
    case OPENCE_DIST_INPUTS: from_client = 1; reliable = 0; stride = 52; break;
    default: return OPENCE_DIST_UNSUPPORTED;
    }
    /* Native send paths: network_objects.c:1190-1235,1276-1332,3567-3584;
     * network_distributed.c:2120-2175,2766-2797,4854-4917;
     * network_damage.c:2873-2901. This subset requires their actual transports.
     * Caller must authenticate/select the peer; a direction enum cannot. */
    if (direction != from_client || reliable != (transport == OPENCE_DIST_TCP))
        return OPENCE_DIST_ROUTE;
    if (stride) return size == stride * count ? OPENCE_DIST_OK : OPENCE_DIST_INVALID;
    if (kind == OPENCE_DIST_READY)
        return !size && count <= 1 ? OPENCE_DIST_OK : OPENCE_DIST_INVALID;
    if (kind == OPENCE_DIST_SYNCHRONIZED)
        return !size && !count ? OPENCE_DIST_OK : OPENCE_DIST_INVALID;
    while (count--) {
        size_t n = unit_size(p, size);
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
    memset(it, 0, sizeof(*it)); it->failed = 1;
    if (!p || size < 8 || size > OPENCE_DIST_TCP_MAX ||
        (transport != OPENCE_DIST_TCP && transport != OPENCE_DIST_UDP) ||
        (direction != OPENCE_DIST_FROM_HOST && direction != OPENCE_DIST_FROM_CLIENT) ||
        (transport == OPENCE_DIST_UDP && size > OPENCE_DIST_UDP_MAX)) return OPENCE_DIST_INVALID;
    /* message_header.h:13-41 / .c:44-81; network_connection.c:817-857.
     * Only this u16 is network order; native distributed flags are zero. */
    header = (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
    if ((header & 15u) != 8u || (header >> 4) != size) return OPENCE_DIST_INVALID;
    memset(&scan, 0, sizeof(scan));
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
    memcpy(v.region_permutations, p + 124, 8);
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
    memset(&v, 0, sizeof(v));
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
    memset(p, 0, 52);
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
    memset(p, 0, 108);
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
    if (size) memmove(p + 8, payload, size);
    header = (uint16_t)(((size + 8) << 4) | 8);
    p[0] = (uint8_t)(header >> 8); p[1] = (uint8_t)header;
    p[2] = kind; p[3] = count; w32(p + 4, (uint32_t)tick);
    return size + 8;
}
