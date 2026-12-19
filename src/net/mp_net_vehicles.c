/* Size-built (-Os) half of mp_net_vehicles.h: src/net/, so the campaign never builds it (mk/mp.mk). */
#include "../mp_net_vehicles.h"
#include "../dce_mem.h"

static uint32_t mp_nv_axis_pack(const float v[3]) {
    uint32_t out = 0;
    for (unsigned k = 0; k < 3; k++) {
        const float x = net_input_pin(net_f32_or_zero(&v[k]), -1.0f, 1.0f) * MP_NV_AXIS_SCALE;
        out |= ((uint32_t)net_snap_round(x) & 0x3FFu) << (10u * k);
    }
    return out;
}

static void mp_nv_axis_unpack(uint32_t bits, float v[3]) {
    for (unsigned k = 0; k < 3; k++) {
        int32_t x = (int32_t)(bits >> (10u * k) & 0x3FFu);
        if (x >= 512) x -= 1024;
        v[k] = (float)x / MP_NV_AXIS_SCALE;
    }
}

static int mp_nv_axis_valid(const float v[3]) { return shz_vec3_magnitude_sqr(shz_vec3_init(v[0], v[1], v[2])) > 0.5f; }

static void mp_nv_ease_axis(float v[3], const float to[3], float k) {
    for (unsigned i = 0; i < 3; i++) v[i] += (to[i] - v[i]) * k;
    const float m = shz_vec3_magnitude_sqr(shz_vec3_init(v[0], v[1], v[2]));
    if (m < 0.01f) { dce_memcpy(v, to, 12); return; }
    const float s = shz_inv_sqrtf(m);
    for (unsigned i = 0; i < 3; i++) v[i] *= s;
}

unsigned mp_nv_put(uint8_t *out, uint64_t live, uint16_t echo, const mp_nv_entry_t *e, unsigned n) {
    if (n > MP_NV_MAX_ENTRIES) return 0;
    out[0] = (uint8_t)n; net_put16(out + 1, echo);
    net_put32(out + 3, (uint32_t)live); net_put32(out + 7, (uint32_t)(live >> 32));
    for (unsigned i = 0; i < n; i++, e++) {
        uint8_t *b = out + MP_NV_HEAD_BYTES + i * MP_NV_ENTRY_BYTES;
        if (e->placement >= MP_NV_PLACEMENTS) return 0;
        for (unsigned s = 0; s < MP_NV_SEATS; s++) if (e->rider[s] > NET_MAX_PLAYERS) return 0;
        b[0] = e->placement; b[1] = e->flags; b[2] = (uint8_t)(e->rider[0] | e->rider[1] << 4); b[3] = (uint8_t)(e->rider[2] | e->rider[3] << 4); b += 1; b[3] = e->body;
        b[4] = (uint8_t)e->turn; b[5] = e->wheel; b[6] = (uint8_t)e->speed; dce_memcpy(b + 7, e->susp, 4);
        for (unsigned k = 0; k < 3; k++) {
            const float p = net_f32_or_zero(&e->com[k]);
            if (shz_fabsf(p) > MP_NV_POS_BOUND) return 0;
            const uint32_t q = (uint32_t)net_snap_round(p * MP_NV_POS_SCALE);
            b[11 + 3*k] = (uint8_t)q; b[12 + 3*k] = (uint8_t)(q >> 8); b[13 + 3*k] = (uint8_t)(q >> 16);
            net_put16(b + 20 + 2*k, (uint16_t)net_snap_part_pack(net_f32_or_zero(&e->vel[k]), NET_SNAP_VELOCITY_SCALE));
        }
        net_put32(b + 26, mp_nv_axis_pack(e->forward)); net_put32(b + 30, mp_nv_axis_pack(e->up)); b[34] = e->rider[4];
    }
    return MP_NV_HEAD_BYTES + n * MP_NV_ENTRY_BYTES;
}

int mp_nv_take(mp_nv_packet_t *out, const uint8_t *data, unsigned len) {
    mp_nv_packet_t p;
    if (len < MP_NV_HEAD_BYTES || data[0] > MP_NV_MAX_ENTRIES || len != MP_NV_HEAD_BYTES + data[0] * MP_NV_ENTRY_BYTES) return 0;
    dce_memset(&p, 0, sizeof p);
    p.count = data[0]; p.echo = net_get16(data + 1);
    p.live = (uint64_t)net_get32(data + 3) | (uint64_t)net_get32(data + 7) << 32;
    uint64_t seen = 0;
    for (unsigned i = 0; i < p.count; i++) {
        const uint8_t *b = data + MP_NV_HEAD_BYTES + i * MP_NV_ENTRY_BYTES;
        mp_nv_entry_t *e = &p.entry[i];
        e->placement = b[0]; e->flags = b[1]; e->rider[0] = b[2] & 15u; e->rider[1] = b[2] >> 4; e->rider[2] = b[3] & 15u; e->rider[3] = b[3] >> 4; e->rider[4] = b[35]; b += 1; e->body = b[3];
        if (e->placement >= MP_NV_PLACEMENTS || (e->flags & ~MP_NV_FLAGS) || !(p.live >> e->placement & 1u) || (seen >> e->placement & 1u)) return 0;
        for (unsigned s = 0, used = 0; s < MP_NV_SEATS; s++) {
            if (!e->rider[s]) continue;
            if (e->rider[s] > NET_MAX_PLAYERS || (used >> e->rider[s] & 1u)) return 0;
            used |= 1u << e->rider[s];
        }
        seen |= UINT64_C(1) << e->placement;
        e->turn = (int8_t)b[4]; e->wheel = b[5]; e->speed = (int8_t)b[6]; dce_memcpy(e->susp, b + 7,
            4);
        for (unsigned k = 0; k < 3; k++) {
            uint32_t q = (uint32_t)b[11 + 3*k] | (uint32_t)b[12 + 3*k] << 8 | (uint32_t)b[13 + 3*k] << 16;
            if (q & 0x800000u) q |= 0xFF000000u;
            e->com[k] = (float)(int32_t)q / MP_NV_POS_SCALE;
            e->vel[k] = (float)(int16_t)net_get16(b + 20 + 2*k) / NET_SNAP_VELOCITY_SCALE;
        }
        mp_nv_axis_unpack(net_get32(b + 26), e->forward); mp_nv_axis_unpack(net_get32(b + 30), e->up);
        if (!mp_nv_axis_valid(e->forward) || !mp_nv_axis_valid(e->up)) return 0;
    }
    *out = p;
    return 1;
}

static int mp_nv_occupied(const mp_nv_entry_t *e) { return (e->rider[0] | e->rider[1] | e->rider[2] | e->rider[3] | e->rider[4]) != 0; }
/* 0 for an empty vehicle at rest: quiet until a keyframe. */
static uint8_t mp_nv_sig(const mp_nv_entry_t *e) {
    uint32_t h = e->flags;
    for (unsigned s = 0; s < MP_NV_SEATS; s++) h = h * 11u + e->rider[s];
    return (uint8_t)(h ^ h >> 8);
}

unsigned mp_nv_pick(mp_nv_host_t *h, const mp_nv_entry_t *c, unsigned n, unsigned key_ticks, uint32_t tick, uint8_t out[MP_NV_MAX_ENTRIES]) {
    unsigned got = 0;
    uint64_t taken = 0;
    for (unsigned i = 0; i < n; i++) {
        const unsigned p = c[i].placement & (MP_NV_PLACEMENTS - 1u);
        const uint8_t sig = mp_nv_sig(&c[i]);
        if (sig != h->sig[p] || (c[i].flags & MP_NV_MOVING)) { h->sig[p] = sig; h->repeat[p] = MP_NV_REPEAT; }
    }
    for (unsigned pass = 0; pass < 2; pass++)
        for (unsigned k = 0; k < n && got < MP_NV_MAX_ENTRIES; k++) {
            const unsigned i = (k + h->rot) % n, p = c[i].placement & (MP_NV_PLACEMENTS - 1u);
            if (!h->repeat[p] || (taken >> i & 1u) || (!pass && !mp_nv_occupied(&c[i]))) continue;
            taken |= UINT64_C(1) << i; out[got++] = (uint8_t)i;
            if (!(c[i].flags & MP_NV_MOVING)) h->repeat[p]--;
        }
    if (got == MP_NV_MAX_ENTRIES) h->rot++;   /* more than fit: the next SNAP starts further on */
    if (n && got < MP_NV_MAX_ENTRIES && key_ticks && tick % key_ticks == 0) {
        const unsigned i = (tick / key_ticks) % n;
        if (!(taken >> i & 1u)) out[got++] = (uint8_t)i;
    }
    return got;
}

int mp_nv_snap_take(mp_snapshot_t *pose, mp_authority_t *a, unsigned me, unsigned n, uint32_t tag,
        const uint8_t *data, unsigned len, mp_nv_packet_t *trailer, uint8_t *fresh) {
    mp_nv_packet_t next;
    if (!data || n < 2 || n > NET_MAX_PLAYERS || len < MP_AUTH_SNAP_BYTES(mp_auth_shown(n)))
        return 0;
    const unsigned state = MP_AUTH_SNAP_BYTES(mp_auth_shown(n));
    const int has = len > state;
    if (has && !mp_nv_take(&next, data + state, len - state)) return 0;
    if (!mp_authority_take(pose, a, me, n, tag, data, state)) return 0;
    if (has) { *trailer = next; *fresh = 1; }
    return 1;
}

int mp_nv_smooth(mp_nv_track_t *t, float com[3], float forward[3], float up[3], float vel[3], unsigned ticks) {
    if (!t->have) return 0;
    int jumped = 0;
    for (unsigned n = 0; n < ticks; n++) {
        if (t->age < MP_NV_COAST_TICKS) { t->age++; for (unsigned k = 0; k < 3; k++) t->com[k] += t->vel[k]; }
        else dce_memset(t->vel, 0, 12);
        float d2 = 0.0f;
        for (unsigned k = 0; k < 3; k++) { const float d = t->com[k] - com[k]; d2 += d*d; }
        if (d2 > MP_NV_SNAP_WU * MP_NV_SNAP_WU) { dce_memcpy(com, t->com, 12); dce_memcpy(forward, t->forward, 12); dce_memcpy(up, t->up, 12); jumped = 1; continue; }
        for (unsigned k = 0; k < 3; k++) com[k] += (t->com[k] - com[k]) * MP_NV_BLEND;
        mp_nv_ease_axis(forward, t->forward, MP_NV_BLEND); mp_nv_ease_axis(up, t->up, MP_NV_BLEND);
    }
    dce_memcpy(vel, t->vel, 12);
    return jumped;
}

void mp_nv_seat_tick(uint8_t *phase, uint8_t *left, unsigned ticks) {
    if (*phase != 1 && *phase != 2) return;
    *left = (uint8_t)(*left > ticks ? *left - ticks : 0u);
    if (!*left && *phase == 1) *phase = 0;
}

void mp_nv_control(const net_action_t *a, int scout, vehicle_control_t *c) {
    dce_memset(c, 0, sizeof *c);
    c->throttle_i = net_input_pin(net_f32_or_zero(&a->throttle_i), -1.0f, 1.0f);
    c->throttle_j = net_input_pin(net_f32_or_zero(&a->throttle_j), -1.0f, 1.0f);
    if (scout) {
        const float m2 = c->throttle_i * c->throttle_i + c->throttle_j * c->throttle_j;
        if (m2 > 1.0f) { const float k = shz_inv_sqrtf(m2); c->throttle_i *= k; c->throttle_j *= k; }
    }
    const shz_sincos_t y = shz_sincosf(net_f32_or_zero(&a->yaw)), p = shz_sincosf(net_f32_or_zero(&a->pitch));
    c->facing[0] = p.cos * y.cos; c->facing[1] = p.cos * y.sin; c->facing[2] = p.sin;
    c->flags = ((a->flags & NET_INPUT_JUMP) ? VEHICLE_CTL_JUMP : 0u) | ((a->flags & NET_INPUT_CROUCH) ? VEHICLE_CTL_CROUCH : 0u);
}

void mp_nv_own_note(mp_nv_own_t *o, uint32_t tick, const float com[3]) {
    dce_memcpy(o->com[tick & (MP_NV_RING - 1u)], com, 12); o->tick[tick & (MP_NV_RING - 1u)] = tick;
}

int mp_nv_own_correct(mp_nv_own_t *o, const mp_nv_entry_t *e, uint16_t echo, uint32_t now, float com[3], float forward[3], float up[3], float vel[3]) {
    const uint32_t age = (uint16_t)((uint16_t)now - echo), then = now - age, i = then & (MP_NV_RING - 1u);
    const float *ref = age < MP_NV_RING && o->tick[i] == then ? o->com[i] : com;
    float d2 = 0.0f;
    for (unsigned k = 0; k < 3; k++) { o->err[k] = e->com[k] - ref[k]; d2 += o->err[k] * o->err[k]; }
    if (d2 > MP_NV_SNAP_WU * MP_NV_SNAP_WU) {
        dce_memcpy(com, e->com, 12); dce_memcpy(forward, e->forward, 12); dce_memcpy(up, e->up, 12); dce_memcpy(vel, e->vel, 12);
        dce_memset(o->err, 0, sizeof o->err); dce_memset(o->tick, 0, sizeof o->tick);
        return 1;
    }
    mp_nv_ease_axis(forward, e->forward, 0.1f); mp_nv_ease_axis(up, e->up, 0.1f);
    for (unsigned k = 0; k < 3; k++) vel[k] += (e->vel[k] - vel[k]) * 0.1f;
    return 0;
}

void mp_nv_own_tick(mp_nv_own_t *o, float com[3], unsigned ticks) {
    for (unsigned n = 0; n < ticks; n++)
        for (unsigned k = 0; k < 3; k++) {
            const float d = o->err[k] * 0.2f;
            com[k] += d; o->err[k] -= d;
            for (unsigned i = 0; i < MP_NV_RING; i++) o->com[i][k] += d;   /* the history moves with the correction, so it is not counted twice */
        }
}

