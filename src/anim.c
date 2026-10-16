#include <math.h>
#include <string.h>
#include "anim.h"

/* DCN2 (tools/assets/convert_anims.py):
 *   0 'DCN2', 4 node_count u16, 6 anim_count u16, 8 slots int16[28], 64 parents int16[node_count] (padded to 4),
 *   then anim_count x 48: name[32], frames u16, loop u16, next s16, type u16 (0 base, 1 overlay), data_offset u32, pad 4.
 *   animation data: node flags (1 byte per node, padded to 4: bit0 rotation animated, bit1 translation animated),
 *   defaults per node {int16 quat x4, f32 pos x3} (20 bytes), then per frame the animated nodes' {rotation 8 B, translation 12 B}. */
typedef struct { char name[32]; uint16_t frames, loop; int16_t next; uint16_t type; uint32_t offset; uint32_t pad; } entry_t;

int anim_set_init(anim_set_t *set, const void *blob, size_t size) {
    const uint8_t *b = blob;
    memset(set, 0, sizeof(*set));
    if (size < 64 || memcmp(b, "DCN2", 4))
        return -1;
    memcpy(&set->node_count, b + 4, 2);
    memcpy(&set->anim_count, b + 6, 2);
    size_t table = 64 + (((size_t)set->node_count * 2 + 3) & ~(size_t)3);
    if (set->node_count > ANIM_MAX_NODES || table + (size_t)set->anim_count * 48 > size)
        return -1;
    set->blob = b;
    set->slots = (const int16_t *)(b + 8);
    set->parent = (const int16_t *)(b + 64);
    set->table = b + table;
    return 0;
}

static const entry_t *entry(const anim_set_t *s, int i) {
    return (const entry_t *)(s->table + 48 * i);
}

int anim_find(const anim_set_t *s, const char *name) {
    for (int i = 0; i < s->anim_count; i++)
        if (!strncmp(entry(s, i)->name, name, 31))
            return i;
    return -1;
}

static int find_name_or_permutation(const anim_set_t *s, const char *target) {
    int exact = anim_find(s, target);
    if (exact >= 0) return exact;
    size_t target_len = strlen(target);
    const size_t name_cap = sizeof(((entry_t *)0)->name);
    if (target_len + 2 >= name_cap) return -1;
    int first = -1;
    for (int i = 0; i < s->anim_count; ++i) {
        const char *candidate = entry(s, i)->name;
        if (strncmp(candidate, target, target_len) || candidate[target_len] != '%') continue;
        size_t digit = target_len + 1;
        if (candidate[digit] < '0' || candidate[digit] > '9') continue;
        while (digit < name_cap && candidate[digit] >= '0' && candidate[digit] <= '9') ++digit;
        if (digit == name_cap || candidate[digit]) continue;
        if (first < 0) first = i;
        if (digit == target_len + 2 && candidate[target_len + 1] == '0') return i;
    }
    return first;
}

int anim_slot(const anim_set_t *s, int slot) {
    int i = slot >= 0 && slot < ANIM_SLOTS ? s->slots[slot] : -1;
    return i >= 0 && i < s->anim_count ? i : -1;
}

int anim_find_idle(const anim_set_t *s) {
    static const char *const names[] = { "stand pistol idle", "stand rifle idle", "alert pistol idle", "alert rifle idle",
                                         "stand unarmed idle", "alert unarmed idle", "first-person idle", NULL };
    for (const char *const *n = names; *n; n++) {
        int i = find_name_or_permutation(s, *n);
        if (i >= 0)
            return i;
    }
    for (int i = 0; i < s->anim_count; i++)
        if (strstr(entry(s, i)->name, "idle") && entry(s, i)->frames > 1)
            return i;
    return -1;
}

int anim_stance_find(const void *blob, size_t size, const char *label, size_t label_len, int16_t *idle, int16_t *move) {
    const uint8_t *b = blob;
    char want[16];
    size_t n = 0;
    while (label && n < label_len && n < sizeof(want) && label[n]) n++;
    if (!b || size < 8 || memcmp(b, "DCWC", 4) || n == sizeof(want)) return -1;
    for (size_t i = 0; i < n; i++) want[i] = (char)(label[i] >= 'A' && label[i] <= 'Z' ? label[i] + 32 : label[i]);
    uint16_t count;
    memcpy(&count, b + 4, 2);
    if (8 + (size_t)count * 20 > size) return -1;
    for (unsigned i = 0; i < count; i++) {
        const uint8_t *row = b + 8 + i * 20;
        size_t len = 0;
        while (len < 16 && row[len]) len++;
        if (len != n || memcmp(row, want, n)) continue;   /* the exporter stores lower case */
        memcpy(idle, row + 16, 2);
        memcpy(move, row + 18, 2);
        return 0;
    }
    return -1;
}

int anim_find_related(const anim_set_t *s, int idle, const char *action) {
    if (!s || idle < 0 || idle >= s->anim_count || !action || !*action)
        return -1;
    const char *name = entry(s, idle)->name;
    const size_t name_cap = sizeof(((entry_t *)0)->name);
    size_t length = 0;
    while (length < name_cap && name[length]) ++length;
    if (length == name_cap) return -1;
    /* OpenCE units.c unit_animation_set_state selects another slot in the
     * same seat and weapon class. DCN2 keeps names but omits that hierarchy. */
    const char *suffix = strstr(name, " idle");
    if (!suffix || (suffix[5] && suffix[5] != '%')) return -1;
    size_t prefix = (size_t)(suffix - name), action_len = strlen(action);
    if (prefix + 1 + action_len >= name_cap) return -1;
    char target[32];
    memcpy(target, name, prefix);
    target[prefix] = ' ';
    memcpy(target + prefix + 1, action, action_len + 1);
    return find_name_or_permutation(s, target);
}

int anim_frame_count(const anim_set_t *s, int anim) {
    return anim >= 0 && anim < s->anim_count ? entry(s, anim)->frames : 0;
}

int anim_loop_frame(const anim_set_t *s, int anim) {
    return anim >= 0 && anim < s->anim_count ? entry(s, anim)->loop : 0;
}

int anim_is_overlay(const anim_set_t *s, int anim) {
    return anim >= 0 && anim < s->anim_count && entry(s, anim)->type == 1;
}

void anim_play(animator_t *a, int anim, int looping) {
    a->anim = anim;
    a->t = 0;
    a->looping = looping;
    a->done = 0;
}

void anim_update(const anim_set_t *s, animator_t *a, float dt) {
    if (a->anim < 0 || a->anim >= s->anim_count)
        return;
    const entry_t *e = entry(s, a->anim);
    a->t += dt * ANIM_FPS;
    if (a->t < e->frames - 1)
        return;
    if (a->looping) {
        float span = (float)(e->frames - e->loop);
        a->t = span > 1 ? e->loop + shz_fmodf(a->t - e->loop, span) : 0;
    } else if (e->next >= 0 && e->next < s->anim_count) {
        a->anim = e->next;
        a->t = 0;
    } else {
        a->t = (float)(e->frames - 1);
        a->done = 1;
    }
}

/* ---- 3x4 matrices: SH4ZAM's XMTRX ---- */

void anim_mat_identity(anim_mat_t *m) {
    memset(m, 0, sizeof(*m));
    m->elem[0] = m->elem[4] = m->elem[8] = 1.0f;
}

void anim_mat_mul(const anim_mat_t *a, const anim_mat_t *b, anim_mat_t *out) {
    shz_xmtrx_load_3x4(a);
    shz_xmtrx_apply_3x4(b);
    shz_xmtrx_store_3x4(out);
}

/* OpenCE matrix4x3_rotation_from_quaternion: forward, left and up are the images of the x, y, z axes (columns here); not-quite-unit
 * quaternions are fine, the matrix is scaled by 2/|q|^2 as there. */
void anim_mat_from(const float q[4], const float t[3], anim_mat_t *m) {
    shz_vec4_t rotation = shz_vec4_init(q[0], q[1], q[2], q[3]);
    float n2 = shz_vec4_dot(rotation, rotation);
    float s = n2 > 1e-12f ? 2.0f * shz_invf_fsrra(n2) : 0.0f;
    float x = s * q[0], y = s * q[1], z = s * q[2], w = q[3];
    float wx = w * x, wy = w * y, wz = w * z, xx = q[0] * x, xy = q[0] * y, xz = q[0] * z, yy = q[1] * y, yz = q[1] * z, zz = q[2] * z;
    float *e = m->elem;
    e[0] = 1 - (yy + zz); e[1] = xy - wz;       e[2] = xz + wy;        /* forward */
    e[3] = xy + wz;       e[4] = 1 - (xx + zz); e[5] = yz - wx;        /* left */
    e[6] = xz - wy;       e[7] = yz + wx;       e[8] = 1 - (xx + yy);  /* up */
    e[9] = t[0]; e[10] = t[1]; e[11] = t[2];
}

/* ---- orientations ---- */

typedef struct { const uint8_t *flags, *defaults, *frames; int stride; } adata_t;

static adata_t adata(const anim_set_t *set, const entry_t *e) {
    adata_t d;
    int nn = set->node_count;
    d.flags = set->blob + e->offset;
    d.defaults = d.flags + ((nn + 3) & ~3);
    d.frames = d.defaults + nn * 20;
    d.stride = 0;
    for (int n = 0; n < nn; n++)
        d.stride += ((d.flags[n] & 1) ? 8 : 0) + ((d.flags[n] & 2) ? 12 : 0);
    return d;
}

static void read_default(const uint8_t *d, anim_orient_t *o) {
    int16_t q[4];
    memcpy(q, d, 8);
    for (int k = 0; k < 4; k++)
        o->rot[k] = q[k] * (1.0f / 32767.0f);
    memcpy(o->pos, d + 8, 12);
}

void anim_orient_base(const anim_set_t *set, int anim, float t, anim_orient_t out[]) {
    int nn = set->node_count;
    if (anim < 0 || anim >= set->anim_count) {
        for (int n = 0; n < nn; n++) {
            memset(&out[n], 0, sizeof(out[n]));
            out[n].rot[3] = 1.0f;
        }
        return;
    }
    const entry_t *e = entry(set, anim);
    adata_t d = adata(set, e);
    int f0 = (int)t, f1 = f0 + 1;
    float fr = t - f0;
    if (f0 >= e->frames - 1) { f0 = e->frames - 1; f1 = f0; fr = 0; }
    const uint8_t *p0 = d.frames + (size_t)f0 * d.stride, *p1 = d.frames + (size_t)f1 * d.stride;
    int blend = f1 != f0 && fr > 0.001f;
    for (int n = 0; n < nn; n++) {
        anim_orient_t *o = &out[n];
        read_default(d.defaults + n * 20, o);
        if (d.flags[n] & 1) {
            int16_t q[4], r[4];
            memcpy(q, p0, 8);
            memcpy(r, p1, 8);
            float rr[4];
            for (int k = 0; k < 4; k++) {
                o->rot[k] = q[k] * (1.0f / 32767.0f);
                rr[k] = r[k] * (1.0f / 32767.0f);
            }
            if (blend) {   /* OpenCE quaternions_interpolate: the shortest way round */
                shz_quat_t rotation = shz_quat_lerp(
                    shz_quat_init(o->rot[3], o->rot[0], o->rot[1], o->rot[2]),
                    shz_quat_init(rr[3], rr[0], rr[1], rr[2]), fr);
                o->rot[0] = rotation.x; o->rot[1] = rotation.y;
                o->rot[2] = rotation.z; o->rot[3] = rotation.w;
            }
            p0 += 8; p1 += 8;
        }
        if (d.flags[n] & 2) {
            float a[3], b[3];
            memcpy(a, p0, 12);
            memcpy(b, p1, 12);
            if (blend) {
                shz_vec3_t position = shz_vec3_lerp(shz_vec3_init(a[0], a[1], a[2]),
                                                    shz_vec3_init(b[0], b[1], b[2]), fr);
                o->pos[0] = position.x; o->pos[1] = position.y; o->pos[2] = position.z;
            } else memcpy(o->pos, a, sizeof(a));
            p0 += 12; p1 += 12;
        }
    }
}

/* q0 * q1, Hamilton product as OpenCE quaternions_multiply */
static void quat_mul(const float a[4], const float b[4], float out[4]) {
    /* SH4ZAM constructor takes w first; asset quaternions store xyzw. */
    shz_quat_t r = shz_quat_mult(shz_quat_init(a[3], a[0], a[1], a[2]),
                               shz_quat_init(b[3], b[0], b[1], b[2]));
    out[0] = r.x; out[1] = r.y; out[2] = r.z; out[3] = r.w;
}

/* One overlay frame onto the orientations.  p0 is the frame's per-node data; p1 the next frame's when interpolating (continuous),
 * else NULL (OpenCE overlay_animation_apply[_scaled]).  Continuous follows overlay_animation_apply_continuous: quaternions
 * interpolated and normalised, translations lerped, then added (the DCN2 bake has no scale channel). */
static void overlay_nodes(const anim_set_t *set, const adata_t *d, const uint8_t *p0, const uint8_t *p1, float f, float scale,
                          anim_orient_t io[]) {
    for (int n = 0; n < set->node_count; n++) {
        anim_orient_t *o = &io[n];
        if (d->flags[n] & 1) {
            int16_t q16[4];
            memcpy(q16, p0, 8);
            p0 += 8;
            shz_quat_t overlay = shz_quat_init(q16[3] * (1.0f / 32767.0f), q16[0] * (1.0f / 32767.0f),
                                               q16[1] * (1.0f / 32767.0f), q16[2] * (1.0f / 32767.0f));
            if (p1) {
                int16_t r16[4];
                memcpy(r16, p1, 8);
                p1 += 8;
                overlay = shz_quat_nlerp(overlay, shz_quat_init(r16[3] * (1.0f / 32767.0f), r16[0] * (1.0f / 32767.0f),
                                                                r16[1] * (1.0f / 32767.0f), r16[2] * (1.0f / 32767.0f)), f);
            }
            if (!p1 || scale != 1.0f)
                overlay = shz_quat_lerp(shz_quat_identity(), overlay, scale);
            float q[4] = { overlay.x, overlay.y, overlay.z, overlay.w };
            quat_mul(q, o->rot, o->rot);
        }
        if (d->flags[n] & 2) {
            float tr[3];
            memcpy(tr, p0, 12);
            p0 += 12;
            shz_vec3_t t = shz_vec3_init(tr[0], tr[1], tr[2]);
            if (p1) {
                float nx[3];
                memcpy(nx, p1, 12);
                p1 += 12;
                t = shz_vec3_lerp(t, shz_vec3_init(nx[0], nx[1], nx[2]), f);
            }
            shz_vec3_t position = shz_vec3_add(shz_vec3_init(o->pos[0], o->pos[1], o->pos[2]), shz_vec3_scale(t, scale));
            o->pos[0] = position.x; o->pos[1] = position.y; o->pos[2] = position.z;
        }
    }
}

void anim_orient_overlay(const anim_set_t *set, int anim, int frame, float scale, anim_orient_t io[]) {
    if (!anim_is_overlay(set, anim))
        return;
    const entry_t *e = entry(set, anim);
    if (frame < 0 || frame >= e->frames)
        return;
    adata_t d = adata(set, e);
    overlay_nodes(set, &d, d.frames + (size_t)frame * d.stride, NULL, 0.0f, scale, io);
}

void anim_orient_overlay_continuous(const anim_set_t *set, int anim, float frame, float scale, anim_orient_t io[]) {
    if (!anim_is_overlay(set, anim))
        return;
    const entry_t *e = entry(set, anim);
    int count = e->frames;
    if (count <= 0 || !(frame >= 0.0f))   /* also rejects NaN */
        return;
    int i = (int)frame;
    float f = frame - (float)i;
    if (i >= count) { i = count - 1; f = 1.0f; }
    int next = i + 1 == count ? 0 : i + 1;   /* wraps to frame 0 after the last, as OpenCE does */
    adata_t d = adata(set, e);
    overlay_nodes(set, &d, d.frames + (size_t)i * d.stride, d.frames + (size_t)next * d.stride, f, scale, io);
}

void anim_orient_bind(const uint8_t *model_nodes, int count, anim_orient_t out[]) {
    for (int n = 0; n < count; n++) {   /* DCMD node: translation at +8, rotation quat xyzw at +20 (as rig_init) */
        memcpy(out[n].pos, model_nodes + 44 * n + 8, 12);
        memcpy(out[n].rot, model_nodes + 44 * n + 20, 16);
    }
}

int anim_device_find(const void *blob, size_t size, int16_t *position, int16_t *power) {
    const uint8_t *b = blob;
    if (!b || size < 8 || memcmp(b, "DCDV", 4)) return -1;
    memcpy(position, b + 4, 2);
    memcpy(power, b + 6, 2);
    return 0;
}

void anim_orient_blend(const anim_orient_t from[], anim_orient_t io[], int count, float f) {
    for (int n = 0; n < count; n++) {
        const float *a = from[n].rot;
        float *b = io[n].rot;
        shz_quat_t rotation = shz_quat_normalize_safe(shz_quat_lerp(
            shz_quat_init(a[3], a[0], a[1], a[2]),
            shz_quat_init(b[3], b[0], b[1], b[2]), f));
        b[0] = rotation.x; b[1] = rotation.y; b[2] = rotation.z; b[3] = rotation.w;
        shz_vec3_t position = shz_vec3_lerp(
            shz_vec3_init(from[n].pos[0], from[n].pos[1], from[n].pos[2]),
            shz_vec3_init(io[n].pos[0], io[n].pos[1], io[n].pos[2]), f);
        io[n].pos[0] = position.x; io[n].pos[1] = position.y; io[n].pos[2] = position.z;
    }
}

void anim_world(const anim_set_t *set, const anim_orient_t o[], const anim_mat_t *root, anim_mat_t world[]) {
    for (int n = 0; n < set->node_count; n++) {
        anim_mat_t local;
        anim_mat_from(o[n].rot, o[n].pos, &local);
        int p = set->parent[n];
        if (n == 0 || p < 0 || p >= n)
            anim_mat_mul(root, &local, &world[n]);
        else
            anim_mat_mul(&world[p], &local, &world[n]);
    }
}

/* ---- rigs ---- */

int rig_init(rig_t *rig, const uint8_t *nodes, int count, const uint8_t *map) {
    if (count <= 0 || count > ANIM_MAX_NODES)
        return -1;
    rig->count = count;
    anim_mat_t world[ANIM_MAX_NODES];
    for (int i = 0; i < count; i++) {
        const uint8_t *n = nodes + 44 * i;
        int16_t parent;
        float t[3], q[4];
        anim_mat_t local;
        memcpy(&parent, n, 2);
        memcpy(t, n + 8, 12);
        memcpy(q, n + 20, 16);
        anim_mat_from(q, t, &local);
        if (parent >= 0 && parent < i)
            anim_mat_mul(&world[parent], &local, &world[i]);
        else
            world[i] = local;
        /* rigid inverse: transpose the 3x3, rotate the position back */
        const float *m = world[i].elem;
        float *r = rig->inv_bind[i].elem;
        r[0] = m[0]; r[1] = m[3]; r[2] = m[6];
        r[3] = m[1]; r[4] = m[4]; r[5] = m[7];
        r[6] = m[2]; r[7] = m[5]; r[8] = m[8];
        r[9] = -(r[0] * m[9] + r[3] * m[10] + r[6] * m[11]);
        r[10] = -(r[1] * m[9] + r[4] * m[10] + r[7] * m[11]);
        r[11] = -(r[2] * m[9] + r[5] * m[10] + r[8] * m[11]);
        rig->map[i] = map ? map[i] : (uint8_t)i;
    }
    return 0;
}

void rig_skin(const rig_t *rig, const anim_mat_t world[], anim_mat_t skin[]) {
    for (int i = 0; i < rig->count; i++) {
        if (rig->map[i] == 0xFF)
            anim_mat_identity(&skin[i]);
        else
            anim_mat_mul(&world[rig->map[i]], &rig->inv_bind[i], &skin[i]);
    }
}
