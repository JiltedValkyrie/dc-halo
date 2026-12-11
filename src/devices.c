#include "devices.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

/* Port of OpenCE source/devices/devices.c (device_update, groups) and device_machines.c (machine_update). Dreamcast
 * departures are listed in docs/archive/campaign/CAMPAIGN_RUNTIME.md: biped spheres are the player and resident actors only, every device
 * ticks at 30 Hz regardless of PVS, and only machines bound into the loaded BSP can auto-open. */

static float clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

/* ---- device sounds (devices.h) ---- */
typedef struct { uint32_t id, tag[DEVICE_FX_KINDS], machine, bsp_mask; } fx_row_t;   /* bsp_mask: the BSPs that place the device, bit per scenario BSP index (the 'DBSP' section), all ones without it */
/* RAM diet D7: the rows of the loaded devfx.bin on the heap, sized from its count (largest map a50: 214 rows, 10,272 B) instead of a
 * DEVICE_FX_MAX static (30,720 B). Not part of devices_t, so checkpoints and the VMU save do not see it. Freed by the next device_fx_load. */
static fx_row_t *fx_rows;
static float bind_frame[DEVICE_NAMES][12];        /* devices_bind's origin and rotation (a placement frame); not in devices_t: a checkpoint copies that */
static unsigned fx_count;
typedef struct { uint32_t tag; float min, max; } fx_dist_t;
static fx_dist_t *fx_dist;                        /* the optional 'DDST' section: one row per snd! the rows name */
static unsigned fx_dist_count;
static uint16_t fx_index[DEVICE_NAMES];           /* object name -> row + 1, 0 none (zero at start: no table, no sounds) */
static struct { uint16_t id; uint8_t kind; } fx_queue[DEVICE_FX_QUEUE];
static unsigned fx_head, fx_used;

static void fx_reset(void) {
    fx_count = fx_head = fx_used = 0;
    fx_dist_count = 0;
    free(fx_dist);
    fx_dist = NULL;
    dce_memset(fx_index, 0, sizeof(fx_index));
    free(fx_rows);
    fx_rows = NULL;
}

int device_fx_load(const void *blob, size_t size) {
    const uint8_t *b = blob;
    const size_t row = 4 * (2 + DEVICE_FX_KINDS);
    uint32_t count;
    fx_reset();
    if (!b || size < 8 || memcmp(b, "DCDX", 4)) return -1;
    dce_memcpy(&count, b + 4, 4);
    const size_t rows_end = 8 + (size_t)count * row;
    uint32_t dist_n = 0;
    size_t dist_at = 0;
    int dist_seen = 0;
    if (count > DEVICE_FX_MAX || size < rows_end) return -1;
    /* optional sections after the rows, each once, any order: 'DDST' | n | n x {tag, min, max}; 'DBSP' | n | n x {object name, bsp mask}: exactly, else the whole file is refused */
    size_t at = rows_end;
    uint32_t bsp_n = 0;
    size_t bsp_at = 0;
    while (at < size) {
        uint32_t n;
        if (size < at + 8) return -1;
        dce_memcpy(&n, b + at + 4, 4);
        if (!memcmp(b + at, "DDST", 4) && !dist_seen) {
            if (n > 4096 || size < at + 8 + (size_t)n * 12) return -1;
            dist_seen = 1; dist_n = n; dist_at = at + 8; at += 8 + (size_t)n * 12;
        } else if (!memcmp(b + at, "DBSP", 4) && !bsp_at) {
            if (n > DEVICE_NAMES || size < at + 8 + (size_t)n * 8) return -1;
            bsp_n = n; bsp_at = at + 8; at += 8 + (size_t)n * 8;
        } else return -1;
    }
    if (!count) return 0;
    fx_rows = malloc((size_t)count * sizeof(*fx_rows));
    if (!fx_rows) { printf("DEVFX: no RAM for %lu rows, the machines are silent\n", (unsigned long)count); return -1; }
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *r = b + 8 + (size_t)i * row;
        dce_memcpy(&fx_rows[i].id, r, 4);
        for (int k = 0; k < DEVICE_FX_KINDS; k++) dce_memcpy(&fx_rows[i].tag[k], r + 4 + 4 * k, 4);
        dce_memcpy(&fx_rows[i].machine, r + 4 + 4 * DEVICE_FX_KINDS, 4);
        fx_rows[i].bsp_mask = 0xFFFFFFFFu;
        if (fx_rows[i].id >= DEVICE_NAMES) { fx_reset(); return -1; }
        fx_index[fx_rows[i].id] = (uint16_t)(i + 1);
    }
    fx_count = count;
    for (uint32_t i = 0; i < bsp_n; i++) {   /* the BSPs each device is placed in */
        uint32_t id, mask;
        dce_memcpy(&id, b + bsp_at + (size_t)i * 8, 4);
        dce_memcpy(&mask, b + bsp_at + (size_t)i * 8 + 4, 4);
        if (id < DEVICE_NAMES && fx_index[id]) fx_rows[fx_index[id] - 1].bsp_mask = mask;
    }
    if (dist_n) {
        fx_dist = malloc((size_t)dist_n * sizeof(*fx_dist));
        if (fx_dist) {
            for (uint32_t i = 0; i < dist_n; i++) {
                const uint8_t *r = b + dist_at + (size_t)i * 12;
                dce_memcpy(&fx_dist[i].tag, r, 4);
                dce_memcpy(&fx_dist[i].min, r + 4, 4);
                dce_memcpy(&fx_dist[i].max, r + 8, 4);
            }
            fx_dist_count = dist_n;
        }   /* no RAM: the device_door fallback */
    }
    return 0;
}

int device_fx_distance(uint32_t tag, float *minimum, float *maximum) {
    for (unsigned i = 0; i < fx_dist_count; i++)
        if (fx_dist[i].tag == tag) { *minimum = fx_dist[i].min; *maximum = fx_dist[i].max; return 1; }
    return 0;
}

unsigned device_fx_count(void) { return fx_count; }

int device_fx_row(unsigned i, uint32_t *object, uint32_t *tag) {
    if (i >= fx_count) return 0;
    *object = fx_rows[i].id;
    *tag = fx_rows[i].machine;
    return 1;
}

unsigned device_fx_tags(uint32_t *out, unsigned max) {
    unsigned n = 0;
    for (unsigned i = 0; i < fx_count; i++)
        for (int k = 0; k < DEVICE_FX_KINDS; k++) {
            uint32_t tag = fx_rows[i].tag[k];
            unsigned j = 0;
            if (tag == 0xFFFFFFFFu) continue;
            while (j < n && out[j] != tag) j++;
            if (j == n && n < max) out[n++] = tag;
        }
    return n;
}

/* device_fx_tags for the machines placed in scenario BSP `bsp` only (a device placed nowhere known, or a file without 'DBSP', counts everywhere; bsp >= 32: all). */
unsigned device_fx_tags_in(uint32_t *out, unsigned max, unsigned bsp) {
    unsigned n = 0;
    for (unsigned i = 0; i < fx_count; i++) {
        if (bsp < 32 && !(fx_rows[i].bsp_mask >> bsp & 1u)) continue;
        for (int k = 0; k < DEVICE_FX_KINDS; k++) {
            uint32_t tag = fx_rows[i].tag[k];
            unsigned j = 0;
            if (tag == 0xFFFFFFFFu) continue;
            while (j < n && out[j] != tag) j++;
            if (j == n && n < max) out[n++] = tag;
        }
    }
    return n;
}

static void device_fx(unsigned id, int kind) {   /* devices.c device_effect_new: the table holds only the effects that carry a sound */
    if (id >= DEVICE_NAMES || !fx_index[id] || fx_rows[fx_index[id] - 1].tag[kind] == 0xFFFFFFFFu || fx_used >= DEVICE_FX_QUEUE) return;
    unsigned at = (fx_head + fx_used++) % DEVICE_FX_QUEUE;
    fx_queue[at].id = (uint16_t)id;
    fx_queue[at].kind = (uint8_t)kind;
}

/* math/real_math.c accelerate_to_position, minimum 0 and maximum 1. OpenCE NAMES the 4th and 5th parameters
 * (maximum_velocity, acceleration) but device_update passes (acceleration, velocity) in that slot order: the 4th is the
 * per-tick ACCELERATION limit `a` (it clamps the velocity step) and the 5th is the maximum VELOCITY `v` (the cruise speed).
 * Keep the call-site meaning; swapping them breaks every door. Returns 1 on arrival. */
static int accelerate_to_position(float *position, float *velocity, float target, float a, float v, int periodic) {
    float pos = *position, vel = *velocity, delta = target - pos, out;
    if (periodic) {
        if (delta > .5f) delta -= 1.0f;
        else if (delta < -.5f) delta += 1.0f;
    }
    int arrived = 0;
    if (shz_fabsf(delta - vel) <= (a < v ? a : v)) {
        vel = 0;
        out = clamp01(target);
        arrived = 1;
    } else {
        float braking = (a + a) * shz_fabsf(delta), speed = braking >= v * v ? v : shz_sqrtf(braking), step;
        if (delta < 0) speed = -speed;
        step = speed - vel;
        if (shz_fabsf(step) > a) step = step < 0 ? -a : a;
        vel += step;
        out = shz_fmaf(step, .5f, vel) + pos;
        if (periodic) {
            if (out < 0) out += 1.0f;
            else if (out > 1) out -= 1.0f;
        }
        out = clamp01(out);
    }
    *velocity = vel;
    *position = out;
    return arrived;
}

#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0
#endif
#if SERIAL_VERBOSE   /* ELEV rows (below, elevator_log): PARITYTEST images only, a release image carries neither the state nor the rows. 80 B of state + 1 B count */
static uint32_t elev_moving[(DEVICE_NAMES + 31) / 32];
static uint8_t elev_rows;
#endif
void devices_init(devices_t *d) {
    dce_memset(d, 0, sizeof(*d));
#if SERIAL_VERBOSE
    dce_memset(elev_moving, 0, sizeof(elev_moving)); elev_rows = 0;   /* the ELEV row budget is per level */
#endif
    for (unsigned i = 0; i < DEVICE_NAMES; i++) { d->dev[i].power_group = d->dev[i].position_group = -1; d->dev[i].power = 1; }
}
/* Boxes go, and so does every binding: only machines placed in the loaded BSP may tick their auto-open check. */
void devices_clear_area(devices_t *d) {
    d->count = 0;
    for (unsigned i = 0; i < DEVICE_NAMES; i++) { d->dev[i].bound = 0; d->dev[i].absent = 0; }
}

static int new_group(devices_t *d, float value, uint8_t flags) {
    if (d->group_count >= DEVICE_GROUPS) return -1;
    d->groups[d->group_count].value = value;
    d->groups[d->group_count].flags = flags;
    return (int)d->group_count++;
}

void devices_load_scenario(devices_t *d, const campaign_door_t *rows, unsigned n, const campaign_group_t *groups, unsigned ngroups) {
    d->group_count = 0;
    for (unsigned i = 0; i < ngroups && i < CAMPAIGN_MAX_GROUPS; i++)
        new_group(d, clamp01(groups[i].initial), (groups[i].flags & 1) ? DEVICE_GROUP_ONCE : 0);
    unsigned scenario = d->group_count;
    for (unsigned i = 0; i < n; i++) {
        const campaign_door_t *r = &rows[i];
        if (r->object_name >= DEVICE_NAMES) continue;
        device_t *dev = &d->dev[r->object_name];
        dce_memset(dev, 0, sizeof(*dev));
        int pg = r->power_group < scenario ? (int)r->power_group : -1;
        int ng = r->position_group < scenario ? (int)r->position_group : -1;
        if (pg < 0) pg = new_group(d, (r->device_flags & 2) ? 0.0f : 1.0f, 0);
        if (ng < 0) ng = new_group(d, (r->device_flags & 1) ? 1.0f : 0.0f, (r->device_flags & 4) ? DEVICE_GROUP_ONCE : 0);
        if (pg < 0 || ng < 0) { printf("devices: group table full\n"); continue; }
        dev->power_group = (int16_t)pg;
        dev->position_group = (int16_t)ng;
        dev->power = d->groups[pg].value;
        dev->position = d->groups[ng].value;
        dev->v_pow = r->v_pow; dev->a_pow = r->a_pow; dev->v_pos = r->v_pos; dev->a_pos = r->a_pos;
        dev->v_dep = r->v_dep; dev->a_dep = r->a_dep;
        dev->delay_max = r->delay_ticks; dev->activation_radius = r->activation_radius; dev->bound_radius = r->bound_radius;
        dce_memcpy(dev->bound_offset, r->bound_offset, sizeof(dev->bound_offset));
        dev->open_max = (int32_t)r->door_open_ticks;
        dev->type = (uint8_t)r->type;
        dev->mflags = (uint8_t)r->machine_flags;
        dev->dflags = (uint8_t)(((r->device_flags & 8) ? DEVICE_F_REVERSED : 0) | ((r->device_flags & 16) ? DEVICE_F_NOT_USABLE : 0) |
                                ((r->tag_flags & 1) ? DEVICE_F_LOOPS : 0) | ((r->tag_flags & 2) ? DEVICE_F_DISCRETE : 0));
        dev->elevator = (uint8_t)((r->tag_flags >> 10 & 1u) != 0 && r->type == 1);   /* _machine_is_elevator_bit of a platform */
        dev->graph_tag = r->graph_tag;
        dev->valid = 1;
    }
}

int devices_bind(devices_t *d, unsigned id, const float pos[3], const float rotation[9]) {
    if (id >= DEVICE_NAMES || !d->dev[id].valid) return -1;
    device_t *dev = &d->dev[id];
    shz_vec3_t off = shz_vec3_init(dev->bound_offset[0], dev->bound_offset[1], dev->bound_offset[2]);
    for (int k = 0; k < 3; k++)
        dev->centre[k] = pos[k] + shz_vec3_dot(shz_vec3_init(rotation[k * 3], rotation[k * 3 + 1], rotation[k * 3 + 2]), off);
    dev->forward[0] = rotation[0]; dev->forward[1] = rotation[3]; dev->forward[2] = rotation[6];   /* column 0 */
    dev->bound = 1;
    dce_memcpy(bind_frame[id], pos, 12);
    dce_memcpy(bind_frame[id] + 3, rotation, 36);
    return 0;
}

int devices_frame(const devices_t *d, unsigned id, float origin[3], float r[9]) {
    if (id >= DEVICE_NAMES || !d->dev[id].valid || !d->dev[id].bound) return 0;
    dce_memcpy(origin, bind_frame[id], 12);
    dce_memcpy(r, bind_frame[id] + 3, 36);
    return 1;
}

int devices_function_inputs(const devices_t *d, unsigned id, float out[5]) {   /* devices.c device_export_function_values :273-345 */
    if (id >= DEVICE_NAMES || !d->dev[id].valid) return 0;
    const device_t *dev = &d->dev[id];
    out[0] = dev->power;
    out[1] = dev->power_velocity != 0.0f && dev->v_pow > 0.0f ? clamp01(shz_fabsf(dev->power_velocity) / dev->v_pow) : 0.0f;
    out[2] = dev->position;
    out[3] = dev->position_velocity != 0.0f && dev->v_pos > 0.0f ? clamp01(shz_fabsf(dev->position_velocity) / dev->v_pos) : 0.0f;
    out[4] = dev->delay_max <= 0.0f || (float)dev->delay_ticks == dev->delay_max ? 0.0f : clamp01((float)dev->delay_ticks / dev->delay_max);
    return 1;
}

/* World bounds of lo..hi: through skin (node bind space -> model space, 3x4 row major) when given, then the placement. */
static void box_bounds(device_box_t *b, const float skin[12]) {
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (int c = 0; c < 8; c++) {
        float p[3] = { c & 1 ? b->hi[0] : b->lo[0], c & 2 ? b->hi[1] : b->lo[1], c & 4 ? b->hi[2] : b->lo[2] };
        float q[3];
        if (skin) {
            shz_vec4_t v = shz_vec4_init(p[0], p[1], p[2], 1.0f);
            for (int r = 0; r < 3; r++) q[r] = shz_vec4_dot(shz_vec4_init(skin[r * 4], skin[r * 4 + 1], skin[r * 4 + 2], skin[r * 4 + 3]), v);
        } else dce_memcpy(q, p, sizeof(q));
        for (int k = 0; k < 3; k++) {
            float w = b->pos[k] + shz_vec3_dot(shz_vec3_init(b->rotation[k * 3], b->rotation[k * 3 + 1], b->rotation[k * 3 + 2]),
                                               shz_vec3_init(q[0], q[1], q[2]));
            lo[k] = shz_fminf(lo[k], w);
            hi[k] = shz_fmaxf(hi[k], w);
        }
    }
    dce_memcpy(b->world_lo, lo, sizeof(lo));
    dce_memcpy(b->world_hi, hi, sizeof(hi));
}

int devices_add(devices_t *d, unsigned id, const float pos[3], const float rotation[9], const float lo[3], const float hi[3]) {
    if (id >= DEVICE_NAMES) return -1;
    if (d->count >= DEVICE_MAX) { printf("devices: DEVICE_MAX boxes reached, door %u has no collision\n", id); return -1; }
    device_box_t *b = &d->boxes[d->count++];
    dce_memset(b, 0, sizeof(*b));
    b->id = (uint16_t)id;
    dce_memcpy(b->pos, pos, 12); dce_memcpy(b->rotation, rotation, 36); dce_memcpy(b->lo, lo, 12); dce_memcpy(b->hi, hi, 12);
    box_bounds(b, NULL);
    return 0;
}
int devices_add_model(devices_t *d, unsigned id, const float pos[3], const float rotation[9], const coll_model_t *model,
                      const float to_node_bind[12], int node, const float lo[3], const float hi[3]) {
    if (devices_add(d, id, pos, rotation, lo, hi)) return -1;
    device_box_t *b = &d->boxes[d->count - 1];
    b->model = model; b->node = (int16_t)node;
    dce_memcpy(b->to_node_bind, to_node_bind, sizeof(b->to_node_bind));
    dce_memcpy(b->to_node, to_node_bind, sizeof(b->to_node));
    return 0;
}

/* to_node = to_node_bind * inv_skin (3x4 row-major affine product): a point of the posed model, unposed, then into the
 * node's bind space, which is where the baked collision tree lives. */
void devices_box_pose(devices_t *d, unsigned box, const float inv_skin[12], const float skin[12]) {
    if (box >= d->count) return;
    device_box_t *b = &d->boxes[box];
    if (!b->model) return;
    const float *a = b->to_node_bind;
    for (int r = 0; r < 3; r++) {
        shz_vec4_t row = shz_vec4_init(a[r * 4], a[r * 4 + 1], a[r * 4 + 2], a[r * 4 + 3]);
        for (int c = 0; c < 4; c++)
            b->to_node[r * 4 + c] = shz_vec4_dot(row, shz_vec4_init(inv_skin[c], inv_skin[4 + c], inv_skin[8 + c], c == 3 ? 1.0f : 0.0f));
    }
    box_bounds(b, skin);
}

/* ---- groups ---- */
static int group_change(devices_t *d, int g, float value) {   /* devices.c device_group_change */
    if (g < 0 || (unsigned)g >= d->group_count) return 0;
    value = clamp01(value);
    device_group_t *grp = &d->groups[g];
    if (grp->value == value || ((grp->flags & DEVICE_GROUP_ONCE) && (grp->flags & DEVICE_GROUP_CHANGED))) return 0;
    grp->value = value;
    grp->flags |= DEVICE_GROUP_CHANGED;
    if (fx_count)   /* :790: every device on this power group plays its repowered (value > 0) or depowered effect */
        for (unsigned i = 0; i < DEVICE_NAMES; i++)
            if (d->dev[i].valid && d->dev[i].power_group == g) device_fx(i, value > 0 ? DEVICE_FX_REPOWERED : DEVICE_FX_DEPOWERED);
    return 1;
}
static void group_snap(devices_t *d, int g, float value) {   /* devices.c device_group_set_actual_value: no change-once check */
    if (g < 0 || (unsigned)g >= d->group_count) return;
    value = clamp01(value);
    d->groups[g].value = value;
    for (unsigned i = 0; i < DEVICE_NAMES; i++) {
        device_t *dev = &d->dev[i];
        if (!dev->valid) continue;
        if (dev->power_group == g) { dev->changed = 1; dev->power = value; dev->power_velocity = 0; }
        if (dev->position_group == g) { dev->changed = 1; dev->position = value; dev->position_velocity = 0; }
    }
}
void devices_set_power(devices_t *d, unsigned id, float v) {
    if (id >= DEVICE_NAMES || !d->dev[id].valid) return;
    d->dev[id].power = clamp01(v);
    d->dev[id].changed = 1;
    group_change(d, d->dev[id].power_group, v);
}
int devices_set_desired_position(devices_t *d, unsigned id, float v) {
    return id < DEVICE_NAMES && d->dev[id].valid ? group_change(d, d->dev[id].position_group, v) : 0;
}
void devices_set_actual_position(devices_t *d, unsigned id, float v) {
    if (id < DEVICE_NAMES && d->dev[id].valid) group_snap(d, d->dev[id].position_group, v);
}
int devices_melee_open(devices_t *d, unsigned id) {   /* device_machines.c:170 machine_try_to_open_with_damage */
    if (id >= DEVICE_NAMES || !d->dev[id].valid || !(d->dev[id].mflags & DEVICE_MACHINE_OPENED_BY_MELEE)) return 0;
    group_snap(d, d->dev[id].position_group, 1.0f);
    return 1;
}
int devices_group_set(devices_t *d, unsigned g, float v) { return g < d->group_count ? group_change(d, (int)g, v) : 0; }
void devices_group_set_immediate(devices_t *d, unsigned g, float v) { if (g < d->group_count) group_snap(d, (int)g, v); }
void devices_set_automatic(devices_t *d, unsigned id, int on) {
    if (id < DEVICE_NAMES) d->dev[id].mflags = (uint8_t)(on ? d->dev[id].mflags & ~1u : d->dev[id].mflags | 1u);
}
void devices_set_machine_flag(devices_t *d, unsigned id, unsigned bit, int on) {
    if (id < DEVICE_NAMES && d->dev[id].valid && bit < 8) d->dev[id].mflags = (uint8_t)(on ? d->dev[id].mflags | (1u << bit) : d->dev[id].mflags & ~(1u << bit));
}
void devices_group_once_more(devices_t *d, unsigned g, int on) {
    if (g >= d->group_count) return;
    d->groups[g].flags = (uint8_t)((on ? d->groups[g].flags | DEVICE_GROUP_ONCE : d->groups[g].flags & ~DEVICE_GROUP_ONCE) & ~DEVICE_GROUP_CHANGED);
}
float devices_group_get(const devices_t *d, unsigned g) { return g < d->group_count ? d->groups[g].value : 0; }

/* ---- per tick ---- */
static void device_tick(devices_t *d, unsigned id, device_t *dev) {   /* devices.c device_update */
    if (dev->power_group >= 0) {
        float target = d->groups[dev->power_group].value;
        if (target != dev->power || dev->power_velocity != 0) {
            float old = dev->power;
            accelerate_to_position(&dev->power, &dev->power_velocity, target, dev->a_pow, dev->v_pow, 0);
            if (old != dev->power) dev->changed = 1;
        }
    }
    if (dev->position_group >= 0) {
        float target = d->groups[dev->position_group].value;
        if (target != dev->position || dev->position_velocity != 0) {
            float a = (1 - dev->power) * dev->a_dep + dev->power * dev->a_pos;
            float v = (1 - dev->power) * dev->v_dep + dev->power * dev->v_pos;
            int forward = dev->position_velocity > 0;
            if (!((float)dev->delay_ticks >= dev->delay_max) && dev->position == 0 && !(target < dev->position)) {
                if (++dev->delay_ticks == 1) device_fx(id, DEVICE_FX_DELAY);   /* :485 */
            } else {
                float old = dev->position, old_velocity = dev->position_velocity;
                if (shz_fabsf(dev->position_velocity) > v) dev->position_velocity = forward ? v : -v;
                if (accelerate_to_position(&dev->position, &dev->position_velocity, target, a, v, (dev->dflags & DEVICE_F_LOOPS) != 0))
                    device_fx(id, forward ? DEVICE_FX_OPENED : DEVICE_FX_CLOSED);   /* :509: the stop effect of the direction the tick began in */
                else if (dev->position_velocity != 0 && old_velocity * dev->position_velocity <= 0)
                    device_fx(id, dev->position_velocity > old_velocity ? DEVICE_FX_OPEN : DEVICE_FX_CLOSE);   /* :520: the start effect */
                if (old != dev->position) dev->changed = 1;
            }
        } else dev->delay_ticks = 0;
    }
}

static void machine_tick(devices_t *d, unsigned id, device_t *dev, const device_biped_t *bipeds, unsigned n) {   /* device_machines.c machine_update */
    if (dev->type == 2) {   /* spins: position advances by the powered/depowered velocity, wraps, mirrors into its group */
        dev->position += (1 - dev->power) * dev->v_dep + dev->power * dev->v_pos;
        if (dev->position >= 1.0f) dev->position -= 1.0f;
        dev->position_velocity = 0;
        dev->changed = 1;
        if (dev->position_group >= 0) d->groups[dev->position_group].value = dev->position;
    }
    if (dev->type != 0) return;
    if (dev->bound && !(dev->mflags & 1) && ((d->tick + id) & 3) == 0) {
        float r = dev->activation_radius < 1e-6f ? dev->bound_radius : dev->activation_radius;
        int activate = 0;
        shz_vec3_t c = shz_vec3_init(dev->centre[0], dev->centre[1], dev->centre[2]);
        for (unsigned i = 0; i < n; i++) {
            const device_biped_t *b = &bipeds[i];
            shz_vec3_t bc = shz_vec3_init(b->centre[0], b->centre[1], b->centre[2]);
            float reach = r + b->radius;
            if (!(shz_vec3_distance_sqr(c, bc) < reach * reach)) continue;
            if ((dev->mflags & 2) && dev->position == 0 && !b->enemy &&
                shz_vec3_dot(shz_vec3_sub(bc, c), shz_vec3_init(dev->forward[0], dev->forward[1], dev->forward[2])) > 0) continue;
            activate = 1;
        }
        if (activate) {
            group_change(d, dev->position_group, 1.0f);
            dev->door_open_ticks = -3;
        }
    }
    if (dev->position == 1.0f) {
        if (++dev->door_open_ticks > dev->open_max) group_change(d, dev->position_group, 0.0f);
    } else dev->door_open_ticks = 0;
}

#if SERIAL_VERBOSE
/* ELEV rows (#36, Parity's lift reads): one row per start and per stop of an elevator machine, never per frame, 64 a level. dev = the object name index (c10: lift_a 0, lift_b 1, lift_d 3). 84 B, PARITYTEST only. */
static void elevator_log(const devices_t *d, unsigned id, const device_t *dev) {
    const uint32_t bit = 1u << (id & 31), was = elev_moving[id >> 5] & bit;
    const int moving = dev->position_velocity != 0.0f;
    if (!moving == !was || elev_rows >= 64) return;
    elev_moving[id >> 5] ^= bit;
    elev_rows++;
    const float target = dev->position_group >= 0 ? d->groups[dev->position_group].value : dev->position;
    if (moving) printf("ELEV dev %u start pos %.3f -> target %.3f, tick %u\n", id, (double)dev->position, (double)target, (unsigned)d->tick);
    else printf("ELEV dev %u stop pos %.3f, target %.3f, tick %u\n", id, (double)dev->position, (double)target, (unsigned)d->tick);
}
#endif

void devices_update(devices_t *d, float dt, const device_biped_t *bipeds, unsigned n) {
    if (!(dt > 0)) return;
    d->accumulator += dt;
    if (d->accumulator > DEVICE_TICK * DEVICE_MAX_TICKS) d->accumulator = DEVICE_TICK * DEVICE_MAX_TICKS;
    for (int steps = 0; d->accumulator + 0.000001f >= DEVICE_TICK && steps < DEVICE_MAX_TICKS; steps++) {
        d->accumulator -= DEVICE_TICK;
        for (unsigned i = 0; i < DEVICE_NAMES; i++) {
            device_t *dev = &d->dev[i];
            if (!dev->valid) continue;
            device_tick(d, i, dev);
            machine_tick(d, i, dev, bipeds, n);
#if SERIAL_VERBOSE
            if (dev->elevator) elevator_log(d, i, dev);
#endif
        }
        d->tick++;
    }
}

void devices_set_absent(devices_t *d, unsigned id, int absent) {
    if (id < DEVICE_NAMES) d->dev[id].absent = absent != 0;
}

static float trace_boxes(const devices_t *d, const float a[3], const float b[3], float radius, float normal[3], int *hit_id, int skip_featured);

float devices_trace(const devices_t *d, const float a[3], const float b[3], float radius, float normal[3]) {
    return trace_boxes(d, a, b, radius, normal, NULL, 0);
}

float devices_trace_hit(const devices_t *d, const float a[3], const float b[3], float radius, float normal[3], int *hit_id) {
    return trace_boxes(d, a, b, radius, normal, hit_id, 0);
}

unsigned devices_melee_material(const devices_t *d, unsigned id) {
    for (unsigned i = 0; i < d->count; i++)
        if (d->boxes[i].id == id && d->boxes[i].melee_material) return d->boxes[i].melee_material - 1u;
    return 0xFFFFu;
}

float devices_trace_unfeatured(const devices_t *d, const float a[3], const float b[3], float radius, float normal[3]) {
    return trace_boxes(d, a, b, radius, normal, NULL, 1);
}

int devices_box_at_rest(const devices_t *d, unsigned box) {
    if (box >= d->count) return 0;
    unsigned id = d->boxes[box].id;
    return id >= DEVICE_NAMES || (d->dev[id].position_velocity == 0.0f && !d->dev[id].absent);
}

/* level.c door_open_hidden hides the mesh of a door (a model whose tag name says door) at position 1 and not closing, and a graph-less model
 * is never re-posed (devices_refresh_poses skips it), so its baked collision would stand in an invisible doorway. The same condition removes the box:
 * a valid type 0 device, not reversed, at position 1 with velocity >= 0. Plain boxes never set open_hidden (the plain-box rule below stays as it was). */
int devices_box_open_passable(const devices_t *d, unsigned box) {
    if (box >= d->count || !d->boxes[box].open_hidden || d->boxes[box].id >= DEVICE_NAMES) return 0;
    const device_t *dev = &d->dev[d->boxes[box].id];
    return dev->valid && dev->type == 0 && !(dev->dflags & DEVICE_F_REVERSED) && dev->position >= 1.0f && dev->position_velocity >= 0.0f;
}

static float trace_boxes(const devices_t *d, const float a[3], const float b[3], float radius, float normal[3], int *hit_id, int skip_featured) {
    float best = 1;
    if (hit_id) *hit_id = -1;
    for (unsigned i = 0; i < d->count; i++) {
        const device_box_t *box = &d->boxes[i];
        int outside = 0;
        if (box->id < DEVICE_NAMES && d->dev[box->id].absent) continue;
        if (devices_box_open_passable(d, i)) continue;
        if (skip_featured && box->featured && devices_box_at_rest(d, i)) continue;   /* a mover feature (the level's door features): collision_move_pill met it already */
        for (int k = 0; k < 3; k++) if ((a[k] < box->world_lo[k] - radius && b[k] < box->world_lo[k] - radius) ||
                                       (a[k] > box->world_hi[k] + radius && b[k] > box->world_hi[k] + radius)) { outside = 1; break; }
        if (outside) continue;
        float p[3], v[3];
        for (int k = 0; k < 3; k++) {
            p[k] = v[k] = 0;
            for (int j = 0; j < 3; j++) {
                p[k] += (a[j] - box->pos[j]) * box->rotation[j * 3 + k];
                v[k] += (b[j] - a[j]) * box->rotation[j * 3 + k];
            }
        }
        if (box->model) {   /* OpenCE collision model: sweep the sphere through the node's own tree, in the node's current space */
            float na[3], nb[3];
            shz_vec4_t from = shz_vec4_init(p[0], p[1], p[2], 1.0f), to = shz_vec4_init(p[0] + v[0], p[1] + v[1], p[2] + v[2], 1.0f);
            for (int r = 0; r < 3; r++) {   /* row r of the 3x4 . (x y z 1): one FIPR each */
                shz_vec4_t row = shz_vec4_init(box->to_node[r * 4], box->to_node[r * 4 + 1], box->to_node[r * 4 + 2], box->to_node[r * 4 + 3]);
                na[r] = shz_vec4_dot(row, from);
                nb[r] = shz_vec4_dot(row, to);
            }
            coll_trace_t t;
            if (coll_model_trace(box->model, na, nb, radius, &t) && t.fraction < best) {
                best = t.fraction;
                if (hit_id) *hit_id = box->id;
                shz_vec3_t node_n = shz_vec3_init(t.normal[0], t.normal[1], t.normal[2]);
                float mn[3];
                for (int j = 0; j < 3; j++) mn[j] = shz_vec3_dot(shz_vec3_init(box->to_node[j], box->to_node[4 + j], box->to_node[8 + j]), node_n);   /* node -> model space is the rotation's transpose */
                shz_vec3_t model_n = shz_vec3_init(mn[0], mn[1], mn[2]);
                for (int k = 0; k < 3; k++) normal[k] = shz_vec3_dot(shz_vec3_init(box->rotation[k * 3], box->rotation[k * 3 + 1], box->rotation[k * 3 + 2]), model_n);
            }
            continue;
        }
        /* Plain box (no baked collision, never re-posed): an open door (position >= .9) lets the player through, as before. */
        if (box->id < DEVICE_NAMES && d->dev[box->id].position >= .9f) continue;
        float enter = 0, leave = 1, sgn = 0; int axis = -1, miss = 0, inside = 1;
        for (int k = 0; k < 3; k++) {
            float lo = box->lo[k] - radius, hi = box->hi[k] + radius;
            if (p[k] < lo || p[k] > hi) inside = 0;
            if (shz_fabsf(v[k]) < 1e-8f) { if (p[k] < lo || p[k] > hi) miss = 1; continue; }
            float inv = copysignf(shz_invf(fabsf(v[k])), v[k]);
            float t0 = (lo - p[k]) * inv, t1 = (hi - p[k]) * inv, sign = -1;
            if (t0 > t1) { float swap = t0; t0 = t1; t1 = swap; sign = 1; }
            if (t0 > enter) { enter = t0; axis = k; sgn = sign; }
            leave = shz_fminf(leave, t1);
            if (enter > leave) miss = 1;
        }
        /* Let a player already inside a closing door escape instead of trapping them. */
        if (inside || miss || axis < 0 || leave < 0 || enter < 0 || enter >= best) continue;
        best = shz_fmaxf(enter - .001f, 0.0f);
        if (hit_id) *hit_id = box->id;
        for (int k = 0; k < 3; k++) normal[k] = box->rotation[k * 3 + axis] * sgn;
    }
    return best;
}

/* ---- controls ---- */
int device_controls_parse(device_controls_t *t, const void *blob, size_t size) {
    dce_memset(t, 0, sizeof(*t));
    const uint8_t *b = blob;
    uint32_t count;
    if (!b || size < 8 || memcmp(b, "DCCT", 4)) return -1;
    dce_memcpy(&count, b + 4, 4);
    if (count > DEVICE_CONTROL_MAX || size != 8 + (size_t)count * 40) return -1;
    for (uint32_t i = 0; i < count; i++) {   /* name u32, model tag u32, type u16, triggers_when u16, call value f32, flags u32, custom name i32, icon text i32, pos 3f */
        const uint8_t *r = b + 8 + (size_t)i * 40;
        device_control_t *c = &t->c[i];
        dce_memcpy(&c->id, r, 4); dce_memcpy(&c->model_tag, r + 4, 4); dce_memcpy(&c->type, r + 8, 2); dce_memcpy(&c->triggers_when, r + 10, 2);
        dce_memcpy(&c->call_value, r + 12, 4); dce_memcpy(&c->flags, r + 16, 4); dce_memcpy(&c->custom_name, r + 20, 4); dce_memcpy(&c->icon_text, r + 24, 4);
        dce_memcpy(c->pos, r + 28, 12);
        if (c->id >= DEVICE_NAMES || c->type > DEVICE_CONTROL_CALL || c->triggers_when > DEVICE_CONTROL_DESTROYED || !(c->call_value == c->call_value)) {
            dce_memset(t, 0, sizeof(*t));
            return -1;
        }
    }
    t->count = count;
    return 0;
}

void device_controls_clear_area(device_controls_t *t) {
    for (unsigned i = 0; i < t->count; i++) t->c[i].bound = t->c[i].has_front = 0;
}

void device_control_bind(device_controls_t *t, unsigned index, const float rotation[9], const float front_local[3]) {
    if (index >= t->count) return;
    device_control_t *c = &t->c[index];
    c->bound = 1;
    c->has_front = front_local != NULL;
    if (!front_local) return;
    for (int k = 0; k < 3; k++)
        c->front[k] = shz_vec3_dot(shz_vec3_init(rotation[k * 3], rotation[k * 3 + 1], rotation[k * 3 + 2]), shz_vec3_init(front_local[0], front_local[1], front_local[2]));
}

int device_can_change_position(const devices_t *d, unsigned id) {   /* devices.c device_can_change_position */
    if (id >= DEVICE_NAMES || !d->dev[id].valid) return 0;
    const device_t *dev = &d->dev[id];
    if (dev->position_group < 0 || dev->power_group < 0) return 0;
    const device_group_t *pos = &d->groups[dev->position_group];
    if ((pos->flags & DEVICE_GROUP_ONCE) && (pos->flags & DEVICE_GROUP_CHANGED)) return 0;
    if (dev->dflags & DEVICE_F_NOT_USABLE) return 0;
    return d->groups[dev->power_group].value == 1.0f;
}

int device_control_frontfacing(const device_control_t *c, const float aim[3]) {   /* devices.c device_frontfacing */
    if ((c->flags & DEVICE_CONTROL_BOTH_SIDES) || !c->has_front) return 1;
    return !(shz_vec3_dot(shz_vec3_init(aim[0], aim[1], aim[2]), shz_vec3_init(c->front[0], c->front[1], c->front[2])) > 0.0f);
}

/* math/real_math.c fast_vector_intersects_sphere: the segment point .. point + vector against the sphere (OpenCE's quadratic reduces to: the camera is
 * inside, or the closest approach lies on the segment and the line crosses the sphere, or the end of the segment is inside). Kept as OpenCE writes it. */
static int vector_intersects_sphere(const float point[3], const float vector[3], const float centre[3], float radius) {
    shz_vec3_t p = shz_vec3_sub(shz_vec3_init(point[0], point[1], point[2]), shz_vec3_init(centre[0], centre[1], centre[2]));
    shz_vec3_t v = shz_vec3_init(vector[0], vector[1], vector[2]);
    float c = shz_vec3_dot(p, p) - radius * radius;
    if (c < 0.0f) return 1;
    float b = shz_vec3_dot(v, p);
    if (b >= 0.0f) return 0;
    float a = shz_vec3_dot(v, v), disc = b * b - a * c;
    if (disc <= 0.0f) return 0;
    float nab = -a - b;
    if (nab < 0.0f) return 1;
    return nab * nab < disc;
}
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* #569 MULTIPLAYER (Zanzibar's gate, level.c mp_gate_*): a plain box moved with the part it stands for, and the control aim test for a keypad that is not a scenario control. */
void devices_box_place(devices_t *d, unsigned box, const float pos[3], const float rotation[9]) {
    if (box >= d->count) return;
    device_box_t *b = &d->boxes[box];
    dce_memcpy(b->pos, pos, 12); dce_memcpy(b->rotation, rotation, 36);
    box_bounds(b, NULL);
}
int devices_aim_meets_sphere(const float camera[3], const float aim[3], const float centre[3], float radius) {
    return vector_intersects_sphere(camera, aim, centre, radius);
}
#endif

int device_control_examine(const devices_t *d, const device_controls_t *t, const float body_centre[3], float body_radius, const float camera[3], const float aim[3]) {
    int best = -1;
    float best_d2 = 0;
    shz_vec3_t body = shz_vec3_init(body_centre[0], body_centre[1], body_centre[2]);
    for (unsigned i = 0; i < t->count; i++) {
        const device_control_t *c = &t->c[i];
        if (!c->bound || c->id >= DEVICE_NAMES || !d->dev[c->id].valid || !d->dev[c->id].bound || d->dev[c->id].absent) continue;   /* absent: no object yet, nothing to act on */
        const device_t *dev = &d->dev[c->id];
        float reach = dev->bound_radius + body_radius;   /* objects_in_sphere: point_in_sphere(centre, object centre, object radius + radius) */
        float d2 = shz_vec3_distance_sqr(body, shz_vec3_init(dev->centre[0], dev->centre[1], dev->centre[2]));
        if (!(d2 < reach * reach)) continue;
        if (!vector_intersects_sphere(camera, aim, dev->centre, dev->bound_radius) || !device_control_frontfacing(c, aim) || !device_can_change_position(d, c->id)) continue;
        if (best < 0 || d2 < best_d2) { best = (int)i; best_d2 = d2; }   /* player_set_action_result: the nearer of two of the same result */
    }
    return best;
}

int device_control_toggle(devices_t *d, const device_control_t *c) {   /* device_controls.c control_toggle */
    if (c->id >= DEVICE_NAMES || !d->dev[c->id].valid || d->dev[c->id].position_group < 0) return 0;
    int group = d->dev[c->id].position_group;
    float desired;
    switch (c->type) {
    case DEVICE_CONTROL_TOGGLE: desired = d->groups[group].value > 0.5f ? 0.0f : 1.0f; break;
    case DEVICE_CONTROL_ON: desired = 1.0f; break;
    case DEVICE_CONTROL_OFF: desired = 0.0f; break;
    default: desired = c->call_value; break;
    }
    int changed = group_change(d, group, desired);
    device_fx(c->id, !changed ? DEVICE_FX_DENY : desired > 0.5f ? DEVICE_FX_ON : DEVICE_FX_OFF);   /* device_controls.c :205-216 */
    return changed;
}

int devices_pop_sound(const devices_t *d, device_sound_t *out) {
    while (fx_used) {
        unsigned id = fx_queue[fx_head].id, kind = fx_queue[fx_head].kind;
        fx_head = (fx_head + 1) % DEVICE_FX_QUEUE;
        fx_used--;
        if (id >= DEVICE_NAMES || !fx_index[id] || !d->dev[id].valid || !d->dev[id].bound) continue;   /* a device of another BSP is out of earshot */
        out->id = id;
        out->tag = fx_rows[fx_index[id] - 1].tag[kind];
        out->kind = (uint8_t)kind;
        dce_memcpy(out->pos, d->dev[id].centre, sizeof(out->pos));
        out->min_dist = out->max_dist = 0.0f;
        device_fx_distance(out->tag, &out->min_dist, &out->max_dist);
        return 1;
    }
    return 0;
}

int device_control_touch(devices_t *d, const device_control_t *c) {   /* devices.c device_touched -> control_touched */
    return c->triggers_when == DEVICE_CONTROL_TOUCHED ? device_control_toggle(d, c) : 0;
}
