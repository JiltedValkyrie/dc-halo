#include <math.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>
#include <string.h>
#include "anim.h"
#include "dce_mem.h"

/* DCN2 (tools/assets/convert_anims.py):
 *   0 'DCN2', 4 node_count u16, 6 anim_count u16, 8 slots int16[28], 64 parents int16[node_count] (padded to 4),
 *   then anim_count x 48: name[32], frames u16, loop u16, next s16, type u16 (0 base, 1 overlay), data_offset u32, left_foot u8, right_foot u8, 2 spare (MP throw: primary key+1; class idle: 0x8000 | (throw index+1);
 *   bit 14 0x4000 alone: a world relative clip (#288); otherwise 0).
 *   animation data: node flags (1 byte per node, padded to 4: bit0 rotation animated, bit1 translation animated),
 *   defaults per node {int16 quat x4, f32 pos x3} (20 bytes), then per frame the animated nodes' {rotation 8 B, translation 12 B}. */
typedef struct { char name[32]; uint16_t frames, loop; int16_t next; uint16_t type; uint32_t offset; uint8_t left_foot, right_foot; uint16_t spare; } entry_t;

int anim_set_init(anim_set_t *set, const void *blob, size_t size) {
    const uint8_t *b = blob;
    dce_memset(set, 0, sizeof(*set));
    if (size < 64 || memcmp(b, "DCN2", 4))
        return -1;
    dce_memcpy(&set->node_count, b + 4, 2);
    dce_memcpy(&set->anim_count, b + 6, 2);
    size_t table = 64 + (((size_t)set->node_count * 2 + 3) & ~(size_t)3);
    if (set->node_count > ANIM_MAX_NODES || table + (size_t)set->anim_count * 48 > size)
        return -1;
    set->blob = b;
    set->blob_size = (uint32_t)size;
    set->slots = (const int16_t *)(b + 8);
    set->parent = (const int16_t *)(b + 64);
    set->table = b + table;
    return 0;
}

size_t anim_set_append_size(const uint8_t *base, size_t base_size, const uint8_t *extra, size_t extra_size) {
    anim_set_t b, e;
    if (anim_set_init(&b, base, base_size) || anim_set_init(&e, extra, extra_size) || b.node_count != e.node_count || !e.anim_count) return 0;
    if (memcmp(b.parent, e.parent, (size_t)b.node_count * 2) || (size_t)b.anim_count + e.anim_count > 0x7fff) return 0;
    const size_t bt = (size_t)(b.table - base), et = (size_t)(e.table - extra);
    const size_t bdata = bt + (size_t)b.anim_count * 48, edata = et + (size_t)e.anim_count * 48;
    if (bdata > base_size || edata > extra_size) return 0;
    const size_t head = bt + ((size_t)b.anim_count + e.anim_count) * 48 + (base_size - bdata);
    return ((head + 3) & ~(size_t)3) + (extra_size - edata);
}

int anim_set_append(const uint8_t *base, size_t base_size, const uint8_t *extra, size_t extra_size, uint8_t *out, size_t out_size) {
    const size_t total = anim_set_append_size(base, base_size, extra, extra_size);
    if (!total || out_size < total) return -1;
    anim_set_t b, e;
    anim_set_init(&b, base, base_size);
    anim_set_init(&e, extra, extra_size);
    const size_t bt = (size_t)(b.table - base), et = (size_t)(e.table - extra);
    const size_t bn = b.anim_count, en = e.anim_count;
    const size_t bdata = bt + bn * 48, edata = et + en * 48;
    const size_t shift = en * 48;                                              /* the base's data moves down by the extra table */
    const size_t estart = ((bt + (bn + en) * 48 + (base_size - bdata)) + 3) & ~(size_t)3;   /* the extra data, 4 aligned like every clip's */
    dce_memset(out, 0, total);
    dce_memcpy(out, base, bt);
    const uint16_t count = (uint16_t)(bn + en);
    dce_memcpy(out + 6, &count, 2);
    for (size_t i = 0; i < bn; i++) {
        entry_t x;
        dce_memcpy(&x, b.table + 48 * i, 48);
        x.offset += (uint32_t)shift;
        dce_memcpy(out + bt + 48 * i, &x, 48);
    }
    for (size_t i = 0; i < en; i++) {
        entry_t x;
        dce_memcpy(&x, e.table + 48 * i, 48);
        x.offset = (uint32_t)(estart + (x.offset - edata));
        x.next = x.next >= 0 ? (int16_t)(x.next + (int)bn) : (int16_t)-1;
        dce_memcpy(out + bt + 48 * (bn + i), &x, 48);
    }
    dce_memcpy(out + bt + (bn + en) * 48, base + bdata, base_size - bdata);
    dce_memcpy(out + estart, extra + edata, extra_size - edata);
    return 0;
}

static const entry_t *entry(const anim_set_t *s, int i) {
    return (const entry_t *)(s->table + 48 * i);
}

#define ANIM_ENTRY_BYTES 48u

/* The blob holds its clip table: table and table end inside [blob, blob + blob_size). */
static int set_table_inside(const anim_set_t *set, uintptr_t blob, uintptr_t table) {
    if (table < blob || table - blob > set->blob_size)
        return 0;
    const uintptr_t left = set->blob_size - (table - blob);
    return (uintptr_t)set->anim_count * ANIM_ENTRY_BYTES <= left;
}

#ifdef _arch_dreamcast
#include <arch/arch.h>
/* The linker's end of .bss (shlelf.xc _end): the heap starts after it. */
extern char anim_heap_start[] __asm__("_end");

int anim_set_ok(const anim_set_t *set) {
    const uintptr_t top = _arch_mem_top;
    const uintptr_t at = (uintptr_t)set;
    if (!arch_valid_address(at) || top - at < sizeof(*set))
        return 0;
    const uintptr_t blob = (uintptr_t)set->blob;
    if (blob < (uintptr_t)anim_heap_start || blob >= top || set->blob_size > top - blob)
        return 0;
    if (!set_table_inside(set, blob, (uintptr_t)set->table))
        return 0;
    return set->node_count <= ANIM_MAX_NODES;
}
#else
int anim_set_ok(const anim_set_t *set) {
    if (!set || !set->blob || set->node_count > ANIM_MAX_NODES)
        return 0;
    return set_table_inside(set, (uintptr_t)set->blob, (uintptr_t)set->table);
}
#endif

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

#define DCWC_ROW_V0 20u          /* label 16 B, idle, move */
#define DCWC_VERSION_THROW 2u    /* rows carry airborne and throw-grenade */

static int stance_row(const void *blob, size_t size, const char *label, size_t label_len,
                      int16_t *idle, int16_t *move, int16_t *airborne, int16_t *throw_clip) {
    const uint8_t *b = blob;
    char want[16];
    size_t n = 0;
    while (label && n < label_len && n < sizeof(want) && label[n]) n++;
    if (!b || size < 8 || memcmp(b, "DCWC", 4) || n == sizeof(want)) return -1;
    for (size_t i = 0; i < n; i++) want[i] = (char)(label[i] >= 'A' && label[i] <= 'Z' ? label[i] + 32 : label[i]);
    uint16_t count, version;
    dce_memcpy(&count, b + 4, 2);
    /* the pad word: 0 20 B rows; 1 22 B rows with the airborne clip; 2 24 B rows with the
     * throw-grenade clip too */
    dce_memcpy(&version, b + 6, 2);
    if (version > DCWC_VERSION_THROW) return -1;
    size_t stride = DCWC_ROW_V0 + 2u * version;
    if (8 + (size_t)count * stride > size) return -1;
    for (unsigned i = 0; i < count; i++) {
        const uint8_t *row = b + 8 + i * stride;
        size_t len = 0;
        while (len < 16 && row[len]) len++;
        if (len != n || memcmp(row, want, n)) continue;   /* the exporter stores lower case */
        dce_memcpy(idle, row + 16, 2);
        dce_memcpy(move, row + 18, 2);
        if (airborne) {
            *airborne = -1;
            if (version) dce_memcpy(airborne, row + 20, 2);
        }
        if (throw_clip) {
            *throw_clip = -1;
            if (version >= DCWC_VERSION_THROW) dce_memcpy(throw_clip, row + 22, 2);
        }
        return 0;
    }
    return -1;
}

int anim_stance_find_air(const void *blob, size_t size, const char *label, size_t label_len,
                         int16_t *idle, int16_t *move, int16_t *airborne) {
    return stance_row(blob, size, label, label_len, idle, move, airborne, NULL);
}

int anim_stance_find_throw(const void *blob, size_t size, const char *label, size_t label_len,
                           int16_t *throw_clip) {
    int16_t idle;
    int16_t move;
    return stance_row(blob, size, label, label_len, &idle, &move, NULL, throw_clip);
}

int anim_stance_find(const void *blob, size_t size, const char *label, size_t label_len, int16_t *idle, int16_t *move) {
    return anim_stance_find_air(blob, size, label, label_len, idle, move, NULL);
}

int anim_mouth_find(const void *blob, size_t size, int16_t *mouth) {
    const uint8_t *b = blob;
    if (!b || !mouth || size != 8 || memcmp(b, "DCMA", 4)) return -1;
    dce_memcpy(mouth, b + 4, 2);
    return 0;
}

int anim_emotion_find(const void *blob, size_t size, int16_t *emotion) {
    const uint8_t *b = blob;
    uint16_t word;
    if (!b || !emotion || size != 8 || memcmp(b, "DCMA", 4)) return -1;
    dce_memcpy(&word, b + 6, 2);
    if (!word) return -1;
    *emotion = (int16_t)(word - 1u);
    return 0;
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
    dce_memcpy(target, name, prefix);
    target[prefix] = ' ';
    dce_memcpy(target + prefix + 1, action, action_len + 1);
    return find_name_or_permutation(s, target);
}

int anim_find_in_seat(const anim_set_t *s, int idle, const char *seat) {
    if (!s || idle < 0 || idle >= s->anim_count || !seat || !*seat)
        return -1;
    const char *name = entry(s, idle)->name;
    const size_t name_cap = sizeof(((entry_t *)0)->name);
    size_t length = 0;
    while (length < name_cap && name[length]) ++length;
    const char *space = memchr(name, ' ', length);
    if (length == name_cap || !space) return -1;
    size_t seat_len = strlen(seat), rest = length - (size_t)(space - name);
    if (seat_len + rest >= name_cap) return -1;
    char target[32];
    dce_memcpy(target, seat, seat_len);
    dce_memcpy(target + seat_len, space, rest);
    target[seat_len + rest] = 0;
    return find_name_or_permutation(s, target);
}

int anim_frame_count(const anim_set_t *s, int anim) {
    return anim >= 0 && anim < s->anim_count ? entry(s, anim)->frames : 0;
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
int anim_class_throw(const anim_set_t *s, int idle) {
    if (!s || idle < 0 || idle >= s->anim_count) return -1;
    const unsigned word = entry(s, idle)->spare;
    const int clip = (int)(word & 0x7fffu) - 1;
    return (word & 0x8000u) && clip >= 0 && clip < s->anim_count ? clip : -1;
}

int anim_primary_key_frame(const anim_set_t *s, int anim) {
    if (!s || anim < 0 || anim >= s->anim_count) return -1;
    const entry_t *e = entry(s, anim);
    return e->spare && e->spare <= 256 && e->spare <= e->frames ? (int)e->spare - 1 : -1;
}
#endif

int anim_loop_frame(const anim_set_t *s, int anim) {
    return anim >= 0 && anim < s->anim_count ? entry(s, anim)->loop : 0;
}

int anim_foot_frames(const anim_set_t *s, int anim, int *left, int *right) {
    int l = 0, r = 0;
    if (s && anim >= 0 && anim < s->anim_count) {
        l = entry(s, anim)->left_foot;
        r = entry(s, anim)->right_foot;
    }
    if (left) *left = l;
    if (right) *right = r;
    return l || r;
}

int anim_world_relative(const anim_set_t *s, int anim) {
    return s && anim >= 0 && anim < s->anim_count && (entry(s, anim)->spare & 0xC000u) == 0x4000u;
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

static void update_hold(const anim_set_t *s, animator_t *a, float dt, int back_off) {
    if (a->anim < 0 || a->anim >= s->anim_count)
        return;
    float hold = (float)(entry(s, a->anim)->frames - 1 - back_off);
    if (hold < 0.0f) hold = 0.0f;
    if (a->done) {
        a->t = hold;
        return;
    }
    a->t += dt * ANIM_FPS;
    if (a->t >= hold) {
        a->t = hold;
        a->done = 1;
    }
}

void anim_update_oneshot(const anim_set_t *s, animator_t *a, float dt) {
    update_hold(s, a, dt, 0);
}

void anim_update_dying(const anim_set_t *s, animator_t *a, float dt) {
    update_hold(s, a, dt, 1);
}

int anim_dying_hold_frame(const anim_set_t *s, int anim) {
    if (anim < 0 || anim >= s->anim_count) return -1;
    int frames = entry(s, anim)->frames;
    return frames > 2 ? frames - 2 : 0;
}

/* ---- 3x4 matrices: SH4ZAM's XMTRX ---- */

void anim_mat_identity(anim_mat_t *m) {
    dce_memset(m, 0, sizeof(*m));
    m->elem[0] = m->elem[4] = m->elem[8] = 1.0f;
}

void anim_mat_mul(const anim_mat_t *a, const anim_mat_t *b, anim_mat_t *out) {
    shz_xmtrx_load_apply_store_3x4(out, a, b);   /* the load, multiply and store pipelined; out never aliases a or b at the call sites */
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

/* PERF #2 (Networking's report, 2026-11-06): the clip data is read with typed loads when it is 4 aligned (an 8 or 12 byte memcpy from a uint8_t * is a real call on the SH-4: GCC's block move
 * refuses an alignment under 4). Every offset inside a clip is a multiple of 4 (flags padded to 4, defaults 20 B a node, a frame 8 B / 12 B a channel), so one test of the clip's start decides for
 * all of it; an unaligned blob keeps the memcpy. The values read are the same bytes: the outputs are bit-identical (tests/anim_typed_loads_test.c over every real graph). */
typedef int16_t __attribute__((may_alias)) anim_i16_t;
typedef float __attribute__((may_alias)) anim_f32_t;
typedef struct { const uint8_t *flags, *defaults, *frames; int stride; int aligned; } adata_t;

static inline void load_q16(const uint8_t *p, int aligned, int16_t q[4]) {
    if (aligned) { const anim_i16_t *s = (const anim_i16_t *)p; q[0] = s[0]; q[1] = s[1]; q[2] = s[2]; q[3] = s[3]; }
    else dce_memcpy(q, p, 8);
}

static inline void load_f3(const uint8_t *p, int aligned, float v[3]) {
    if (aligned) { const anim_f32_t *s = (const anim_f32_t *)p; v[0] = s[0]; v[1] = s[1]; v[2] = s[2]; }
    else dce_memcpy(v, p, 12);
}

static anim_bad_clip_fn bad_clip_hook;

void anim_set_bad_clip_hook(anim_bad_clip_fn hook) {
    bad_clip_hook = hook;
}

/* One report a run: a clip whose data is not inside its blob. */
static void bad_clip_report(int anim, uint32_t offset, uint32_t blob_size) {
    static uint8_t said;
    if (said)
        return;
    said = 1;
    if (bad_clip_hook)
        bad_clip_hook(anim, offset, blob_size);
}

/* The clip's data header (flags, defaults) lies inside the blob. */
static int clip_head_fits(const anim_set_t *set, const entry_t *e) {
    const uint32_t nn = set->node_count;
    const uint32_t head = ((nn + 3u) & ~3u) + nn * 20u;
    return e->offset <= set->blob_size && set->blob_size - e->offset >= head;
}

/* The clip's data, or d.flags NULL (reported once) when it does not lie inside its blob. */
static __attribute__((noinline)) adata_t adata(const anim_set_t *set, int anim, const entry_t *e) {
    adata_t d;
    int nn = set->node_count;
    d.flags = NULL;
    if (!clip_head_fits(set, e)) {
        bad_clip_report(anim, e->offset, set->blob_size);
        return d;
    }
    d.flags = set->blob + e->offset;
    d.defaults = d.flags + ((nn + 3) & ~3);
    d.frames = d.defaults + nn * 20;
    d.aligned = !((uintptr_t)d.flags & 3);
    d.stride = 0;
    for (int n = 0; n < nn; n++)
        d.stride += ((d.flags[n] & 1) ? 8 : 0) + ((d.flags[n] & 2) ? 12 : 0);
    const uint32_t used = (uint32_t)(d.frames - set->blob) + (uint32_t)d.stride * e->frames;
    if (used > set->blob_size) {
        bad_clip_report(anim, e->offset, set->blob_size);
        d.flags = NULL;
    }
    return d;
}

static void read_default_rot(const uint8_t *d, int aligned, anim_orient_t *o) {
    int16_t q[4];
    load_q16(d, aligned, q);
    for (int k = 0; k < 4; k++)
        o->rot[k] = q[k] * (1.0f / 32767.0f);
}

static void read_default_pos(const uint8_t *d, int aligned, anim_orient_t *o) {
    load_f3(d + 8, aligned, o->pos);
}

void anim_orient_base(const anim_set_t *set, int anim, float t, anim_orient_t out[]) {
    int nn = set->node_count;
    if (anim < 0 || anim >= set->anim_count) {
        for (int n = 0; n < nn; n++) {
            dce_memset(&out[n], 0, sizeof(out[n]));
            out[n].rot[3] = 1.0f;
        }
        return;
    }
    const entry_t *e = entry(set, anim);
    if (e->frames == 0) {   /* an empty clip has no frame to read: the bind pose */
        anim_orient_base(set, -1, 0.0f, out);
        return;
    }
    adata_t d = adata(set, anim, e);
    if (!d.flags) {   /* the clip is not inside its blob: the bind pose */
        anim_orient_base(set, -1, 0.0f, out);
        return;
    }
    const float last_frame = (float)(e->frames - 1);
    if (!(t >= 0.0f))   /* negative or NaN: frame 0 */
        t = 0.0f;
    if (t > last_frame)   /* holding the last frame is normal */
        t = last_frame;
    int f0 = (int)t, f1 = f0 + 1;
    float fr = t - f0;
    if (f0 >= e->frames - 1) { f0 = e->frames - 1; f1 = f0; fr = 0; }
    const uint8_t *p0 = d.frames + (size_t)f0 * d.stride, *p1 = d.frames + (size_t)f1 * d.stride;
    int blend = f1 != f0 && fr > 0.001f;
    for (int n = 0; n < nn; n++) {
        anim_orient_t *o = &out[n];
        if (!(d.flags[n] & 1)) read_default_rot(d.defaults + n * 20, d.aligned, o);   /* an animated channel is written whole below: its default is never read */
        if (!(d.flags[n] & 2)) read_default_pos(d.defaults + n * 20, d.aligned, o);
        if (d.flags[n] & 1) {
            int16_t q[4], r[4];
            load_q16(p0, d.aligned, q);
            load_q16(p1, d.aligned, r);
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
            load_f3(p0, d.aligned, a);
            load_f3(p1, d.aligned, b);
            if (blend) {
                shz_vec3_t position = shz_vec3_lerp(shz_vec3_init(a[0], a[1], a[2]),
                                                    shz_vec3_init(b[0], b[1], b[2]), fr);
                o->pos[0] = position.x; o->pos[1] = position.y; o->pos[2] = position.z;
            } else dce_memcpy(o->pos, a, sizeof(a));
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
            load_q16(p0, d->aligned, q16);
            p0 += 8;
            shz_quat_t overlay = shz_quat_init(q16[3] * (1.0f / 32767.0f), q16[0] * (1.0f / 32767.0f),
                                               q16[1] * (1.0f / 32767.0f), q16[2] * (1.0f / 32767.0f));
            if (p1) {
                int16_t r16[4];
                load_q16(p1, d->aligned, r16);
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
            load_f3(p0, d->aligned, tr);
            p0 += 12;
            shz_vec3_t t = shz_vec3_init(tr[0], tr[1], tr[2]);
            if (p1) {
                float nx[3];
                load_f3(p1, d->aligned, nx);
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
    adata_t d = adata(set, anim, e);
    if (!d.flags)
        return;
    overlay_nodes(set, &d, d.frames + (size_t)frame * d.stride, NULL, 0.0f, scale, io);
}

void anim_orient_overlay_mapped(const anim_set_t *set, int anim, int frame, float scale, const uint8_t map[], int count, anim_orient_t io[]) {
    if (!set || !map || !io || count < 1 || count > ANIM_MAX_NODES || !anim_is_overlay(set, anim)) return;
    anim_orient_t delta[ANIM_MAX_NODES];
    anim_orient_base(set, -1, 0.0f, delta);   /* identity rotation / zero translation */
    anim_orient_overlay(set, anim, frame, scale, delta);
    for (int n = 0; n < count; ++n) {
        unsigned source = map[n];
        if (source >= set->node_count) continue;
        float rotation[4];
        quat_mul(delta[source].rot, io[n].rot, rotation);
        dce_memcpy(io[n].rot, rotation, sizeof(rotation));
        io[n].pos[0] += delta[source].pos[0];
        io[n].pos[1] += delta[source].pos[1];
        io[n].pos[2] += delta[source].pos[2];
    }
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
    adata_t d = adata(set, anim, e);
    if (!d.flags)
        return;
    overlay_nodes(set, &d, d.frames + (size_t)i * d.stride, d.frames + (size_t)next * d.stride, f, scale, io);
}

static shz_quat_t q16_of(const uint8_t *p, int aligned) {
    int16_t q[4];
    load_q16(p, aligned, q);
    return shz_quat_init(q[3] * (1.0f / 32767.0f), q[0] * (1.0f / 32767.0f), q[1] * (1.0f / 32767.0f), q[2] * (1.0f / 32767.0f));
}

/* 9c AIM: models/model_animations.c:1756 aiming_screen_apply, the node part (:1883-1958): per rotated node the four cell quaternions interpolated and normalised along yaw,
 * then the two results along pitch, multiplied onto the orientation; per translated node the bilinear blend of the four translations added. The cell (frames, fractions)
 * comes from vehicle.c vehicle_aim_pose. */
void anim_orient_overlay_grid(const anim_set_t *set, int anim, const int16_t frame[4], float yaw_fraction, float pitch_fraction, anim_orient_t io[]) {
    if (!anim_is_overlay(set, anim) || !frame)
        return;
    const entry_t *e = entry(set, anim);
    for (int k = 0; k < 4; k++)
        if (frame[k] < 0 || frame[k] >= e->frames) return;   /* :1869-1875 animation_frame_valid */
    if (!(yaw_fraction >= 0.0f && yaw_fraction <= 1.0f && pitch_fraction >= 0.0f && pitch_fraction <= 1.0f)) return;   /* also NaN */
    adata_t d = adata(set, anim, e);
    if (!d.flags)
        return;
    const uint8_t *p[4];
    for (int k = 0; k < 4; k++) p[k] = d.frames + (size_t)frame[k] * d.stride;
    const float iy = 1.0f - yaw_fraction, ip = 1.0f - pitch_fraction;
    for (int n = 0; n < set->node_count; n++) {
        anim_orient_t *o = &io[n];
        if (d.flags[n] & 1) {
            shz_quat_t r0 = shz_quat_nlerp(q16_of(p[0], d.aligned), q16_of(p[1], d.aligned), yaw_fraction);
            shz_quat_t r1 = shz_quat_nlerp(q16_of(p[2], d.aligned), q16_of(p[3], d.aligned), yaw_fraction);
            shz_quat_t r = shz_quat_nlerp(r0, r1, pitch_fraction);
            float q[4] = { r.x, r.y, r.z, r.w };
            quat_mul(q, o->rot, o->rot);
            for (int k = 0; k < 4; k++) p[k] += 8;
        }
        if (d.flags[n] & 2) {
            float t[4][3];
            for (int k = 0; k < 4; k++) { load_f3(p[k], d.aligned, t[k]); p[k] += 12; }
            shz_vec3_t a = shz_vec3_add(shz_vec3_scale(shz_vec3_init(t[0][0], t[0][1], t[0][2]), iy), shz_vec3_scale(shz_vec3_init(t[1][0], t[1][1], t[1][2]), yaw_fraction));
            shz_vec3_t b = shz_vec3_add(shz_vec3_scale(shz_vec3_init(t[2][0], t[2][1], t[2][2]), iy), shz_vec3_scale(shz_vec3_init(t[3][0], t[3][1], t[3][2]), yaw_fraction));
            shz_vec3_t s = shz_vec3_add(shz_vec3_add(shz_vec3_init(o->pos[0], o->pos[1], o->pos[2]), shz_vec3_scale(a, ip)), shz_vec3_scale(b, pitch_fraction));
            o->pos[0] = s.x; o->pos[1] = s.y; o->pos[2] = s.z;
        }
    }
}

void anim_orient_bind(const uint8_t *model_nodes, int count, anim_orient_t out[]) {
    for (int n = 0; n < count; n++) {   /* DCMD node: translation at +8, rotation quat xyzw at +20 (as rig_init) */
        dce_memcpy(out[n].pos, model_nodes + 44 * n + 8, 12);
        dce_memcpy(out[n].rot, model_nodes + 44 * n + 20, 16);
    }
}

int anim_device_find(const void *blob, size_t size, int16_t *position, int16_t *power) {
    const uint8_t *b = blob;
    if (!b || size < 8 || memcmp(b, "DCDV", 4)) return -1;
    dce_memcpy(position, b + 4, 2);
    dce_memcpy(power, b + 6, 2);
    return 0;
}

/* 'DCVS' kind 1: 12 B header {magic, version u16 (1), kind u16 (1), count u16, ext u16}, count x 48 {label[32], enter, exit, idle, acc x3, look s16, flags u16},
 * then (ext 72) count x 72 {armed_idle s16, aim s16, flags u16, type_count u8, pad u8, x0 x1 y0 y1 f32, types[12][4]}, then (ext bit 15, #4)
 * count x 16 {enter_snd u32, exit_snd u32 (0xFFFFFFFF none), enter_frame s16, exit_frame s16, 4 pad}. */
enum { RIDER_HEAD = 12, RIDER_ROW = 48, RIDER_EXT = 72, RIDER_SND = 16, RIDER_SND_FLAG = 0x8000 };
static char lower_ascii(char c) { return (char)(c >= 'A' && c <= 'Z' ? c + 32 : c); }
int anim_rider_find(const void *blob, size_t size, const char *seat_label, anim_rider_t *out) {
    const uint8_t *b = blob;
    if (!b || !seat_label || !out || size < RIDER_HEAD || memcmp(b, "DCVS", 4)) return -1;
    uint16_t version, kind, count, ext;
    dce_memcpy(&version, b + 4, 2); dce_memcpy(&kind, b + 6, 2); dce_memcpy(&count, b + 8, 2); dce_memcpy(&ext, b + 10, 2);
    const int snd = (ext & RIDER_SND_FLAG) != 0;
    ext = (uint16_t)(ext & ~RIDER_SND_FLAG);
    if (version != 1 || kind != 1 || (ext != 0 && ext != RIDER_EXT)) return -1;
    if ((size_t)RIDER_HEAD + (size_t)count * (RIDER_ROW + ext + (snd ? RIDER_SND : 0)) > size) return -1;
    for (unsigned k = 0; k < count; k++) {
        const uint8_t *row = b + RIDER_HEAD + (size_t)k * RIDER_ROW;
        size_t i = 0;
        for (; i < 32; i++) {
            const char a = lower_ascii((char)row[i]), w = lower_ascii(seat_label[i]);
            if (a != w) break;
            if (!a) { i = 32; break; }
        }
        if (i != 32) continue;
        dce_memset(out, 0, sizeof(*out));
        dce_memcpy(&out->enter, row + 32, 2); dce_memcpy(&out->exit, row + 34, 2); dce_memcpy(&out->idle, row + 36, 2);
        out->armed_idle = out->aim = -1;
        out->enter_snd = out->exit_snd = ANIM_RIDER_NO_SOUND;
        if (snd) {
            const uint8_t *e = b + RIDER_HEAD + (size_t)count * (RIDER_ROW + ext) + (size_t)k * RIDER_SND;
            dce_memcpy(&out->enter_snd, e, 4); dce_memcpy(&out->exit_snd, e + 4, 4);
            dce_memcpy(&out->enter_snd_frame, e + 8, 2); dce_memcpy(&out->exit_snd_frame, e + 10,
                2);
        }
        if (ext) {
            const uint8_t *e = b + RIDER_HEAD + (size_t)count * RIDER_ROW + (size_t)k * RIDER_EXT;
            uint16_t flags;
            dce_memcpy(&out->armed_idle, e, 2); dce_memcpy(&out->aim, e + 2, 2); dce_memcpy(&flags,
                e + 4, 2);
            out->has_ext = 1;
            out->armed = (uint8_t)(flags & 1u);
            out->type_count = e[6] > ANIM_RIDER_TYPES ? ANIM_RIDER_TYPES : e[6];
            dce_memcpy(out->bounds, e + 8, 16);
            dce_memcpy(out->types, e + 24, sizeof(out->types));
        }
        return 0;
    }
    return -1;
}

int anim_rider_weapon_ok(const anim_rider_t *r, const char *label, size_t label_len) {
    if (!r || !label) return 0;
    size_t n = 0;
    while (n < label_len && n < 4 && label[n]) n++;
    if (!n || (n == 4 && label_len > 4 && label[4])) return 0;   /* the unarmed '' label is no weapon; a longer label is no 4 byte type */
    for (unsigned k = 0; k < r->type_count && k < ANIM_RIDER_TYPES; k++) {
        size_t m = 0;
        while (m < 4 && r->types[k][m]) m++;
        if (m != n) continue;
        size_t i = 0;
        while (i < n && lower_ascii(r->types[k][i]) == lower_ascii(label[i])) i++;
        if (i == n) return 1;
    }
    return 0;
}

/* ---- unit damage animations: 'DCDA' (layout in tools/assets/convert_anims.py) ----
 * header 32: magic, table_count u16, clip_count u16, airborne_dead s16, landing_dead s16, variant_count u16, flags u16, table_off,
 * clips_off, variants_off, info_off u32.  table: s16 x table_count.  clips: 16 each {weight f32, next s16, main s16, info_type u8,
 * flags u8, info_frames u16, info_off u32}.  variants: 24 each {tag u32, soft f32, hard f32, death f32, soft_ticks u16,
 * hard_ticks u16, flags u32}.  info: float32 per frame (2, 3 or 4 floats for info_type 1, 2, 3). */
enum { DAMAGE_HEADER = 32, DAMAGE_CLIP = 16, DAMAGE_VARIANT = 24, DAMAGE_MAX_CLIPS = 4096, DAMAGE_MOVES_MAGIC = 0x564D };   /* 'MV': the moves trailer (F-AI-SPEED step 2) */

/* [off, off + count * stride) lies inside size, without overflowing */
static int span_ok(size_t size, uint32_t off, size_t count, size_t stride) {
    return off <= size && count <= (size - off) / stride;
}

int anim_damage_init(anim_damage_t *d, const void *blob, size_t size, int anim_count) {
    const uint8_t *b = blob;
    dce_memset(d, 0, sizeof(*d));
    if (!b || size < DAMAGE_HEADER || memcmp(b, "DCDA", 4))
        return -1;
    anim_damage_t t;
    dce_memset(&t, 0, sizeof(t));
    dce_memcpy(&t.table_count, b + 4, 2);
    dce_memcpy(&t.clip_count, b + 6, 2);
    dce_memcpy(&t.airborne_dead, b + 8, 2);
    dce_memcpy(&t.landing_dead, b + 10, 2);
    dce_memcpy(&t.variant_count, b + 12, 2);
    dce_memcpy(&t.flags, b + 14, 2);
    dce_memcpy(&t.table_off, b + 16, 4);
    dce_memcpy(&t.clips_off, b + 20, 4);
    dce_memcpy(&t.variants_off, b + 24, 4);
    dce_memcpy(&t.info_off, b + 28, 4);
    if (t.table_count > ANIM_DAMAGE_TABLE || t.clip_count > DAMAGE_MAX_CLIPS || !t.variant_count)
        return -1;
    if (anim_count >= 0 && t.clip_count != anim_count)
        return -1;   /* baked against another graph */
    if (!span_ok(size, t.table_off, t.table_count, 2) || !span_ok(size, t.clips_off, t.clip_count, DAMAGE_CLIP) ||
        !span_ok(size, t.variants_off, t.variant_count, DAMAGE_VARIANT) || t.info_off > size)
        return -1;
    if (t.airborne_dead < -1 || t.airborne_dead >= (int)t.clip_count || t.landing_dead < -1 || t.landing_dead >= (int)t.clip_count)
        return -1;
    if (t.flags & ANIM_DAMAGE_BLOB_MOVES) {   /* the moves trailer: rows, then count u16 and 'MV' as the last 4 bytes; a bad one is dropped, the rest of the blob stays */
        uint16_t n = 0, magic = 0;
        if (size >= (size_t)t.info_off + 4u) { dce_memcpy(&n, b + size - 4, 2); dce_memcpy(&magic, b + size - 2, 2); }
        if (magic != DAMAGE_MOVES_MAGIC || (size_t)n * 4u > size - 4u - t.info_off) t.flags &= (uint16_t)~ANIM_DAMAGE_BLOB_MOVES;
    }
    t.blob = b;
    t.size = size;
    *d = t;
    return 0;
}

int anim_damage_index(int type, int direction, int part) {
    if (type < 0 || type >= ANIM_DAMAGE_TYPES || direction < 0 || direction >= ANIM_DAMAGE_DIRECTIONS ||
        part < 0 || part >= ANIM_DAMAGE_PARTS)
        return -1;
    return (type * ANIM_DAMAGE_DIRECTIONS + direction) * ANIM_DAMAGE_PARTS + part;
}

static const uint8_t *damage_clip(const anim_damage_t *d, int clip) {
    if (!d || !d->blob || clip < 0 || clip >= d->clip_count) return NULL;
    return d->blob + d->clips_off + (size_t)clip * DAMAGE_CLIP;
}

int anim_damage_head(const anim_damage_t *d, int type, int direction, int part) {
    int i = anim_damage_index(type, direction, part);
    if (!d || !d->blob || i < 0 || i >= d->table_count) return -1;   /* OpenCE: an index past the block is none (units.c:6682) */
    int16_t clip;
    dce_memcpy(&clip, d->blob + d->table_off + (size_t)i * 2, 2);
    return clip >= 0 && clip < d->clip_count ? clip : -1;
}

float anim_damage_weight(const anim_damage_t *d, int clip) {
    const uint8_t *c = damage_clip(d, clip);
    float w = 0.0f;
    if (c) dce_memcpy(&w, c, 4);
    return w;
}

static int clip_link(const anim_damage_t *d, int clip, int at) {
    const uint8_t *c = damage_clip(d, clip);
    int16_t v = -1;
    if (c) dce_memcpy(&v, c + at, 2);
    return v >= 0 && v < d->clip_count ? v : -1;
}

int anim_damage_next(const anim_damage_t *d, int clip) { return clip_link(d, clip, 4); }
int anim_damage_main(const anim_damage_t *d, int clip) { return clip_link(d, clip, 6); }

int anim_damage_is_clip(const anim_damage_t *d, int clip) {
    const uint8_t *c = damage_clip(d, clip);
    return c && (c[9] & 1);
}

int anim_damage_pick(const anim_damage_t *d, int head, float r) {
    if (!d || head < 0 || head >= d->clip_count) return -1;
    int a = head, last = head, steps = 0;
    while (a >= 0) {
        if (steps++ >= d->clip_count) return head;   /* a loop: the port's "bad permutation list is its first animation" */
        last = a;
        if (r <= anim_damage_weight(d, a)) return a;
        a = anim_damage_next(d, a);
    }
    return last;
}

int anim_damage_is_front_clip(const anim_damage_t *d, int type, int part, int clip) {
    int front = anim_damage_head(d, type, ANIM_DAMAGE_FRONT, part);
    return front >= 0 && anim_damage_main(d, clip) == front;
}

int anim_damage_airborne_dead(const anim_damage_t *d) { return d && d->blob ? d->airborne_dead : -1; }
int anim_damage_landing_dead(const anim_damage_t *d) { return d && d->blob ? d->landing_dead : -1; }

static void damage_variant(const anim_damage_t *d, int i, anim_damage_thresholds_t *out) {
    const uint8_t *v = d->blob + d->variants_off + (size_t)i * DAMAGE_VARIANT;
    dce_memcpy(&out->biped_tag, v, 4);
    dce_memcpy(&out->soft_ping, v + 4, 4);
    dce_memcpy(&out->hard_ping, v + 8, 4);
    dce_memcpy(&out->hard_death, v + 12, 4);
    dce_memcpy(&out->soft_ticks, v + 16, 2);
    dce_memcpy(&out->hard_ticks, v + 18, 2);
    dce_memcpy(&out->flags, v + 20, 4);
}

int anim_damage_thresholds(const anim_damage_t *d, uint32_t biped_tag, anim_damage_thresholds_t *out) {
    if (!d || !d->blob || !out || !d->variant_count) return -1;
    for (int i = 0; i < d->variant_count; i++) {
        uint32_t tag;
        dce_memcpy(&tag, d->blob + d->variants_off + (size_t)i * DAMAGE_VARIANT, 4);
        if (tag == biped_tag) {
            damage_variant(d, i, out);
            return 0;
        }
    }
    damage_variant(d, 0, out);
    return 1;
}

int anim_damage_thresholds_shared(const anim_damage_t *d) {
    return d && d->blob && (d->flags & 1);
}

int anim_damage_frame_info(const anim_damage_t *d, int clip, int frame, float out[4]) {
    static const uint8_t floats[4] = { 0, 2, 3, 4 };
    out[0] = out[1] = out[2] = out[3] = 0.0f;
    const uint8_t *c = damage_clip(d, clip);
    if (!c) return ANIM_INFO_NONE;
    uint8_t kind = c[8];
    uint16_t frames;
    uint32_t off;
    dce_memcpy(&frames, c + 10, 2);
    dce_memcpy(&off, c + 12, 4);
    if (kind == ANIM_INFO_NONE || kind > ANIM_INFO_DX_DY_DZ_DYAW || frame < 0 || frame >= frames) return ANIM_INFO_NONE;
    size_t stride = (size_t)floats[kind] * 4;
    if (off < d->info_off || !span_ok(d->size, off, frames, stride)) return ANIM_INFO_NONE;
    float v[4] = { 0 };
    dce_memcpy(v, d->blob + off + (size_t)frame * stride, stride);
    /* biped_update_moving: type 1 and 2 are dx dy [dyaw]; type 3 is dx dy dz dyaw.  Ours: dx, dy, dz, dyaw. */
    out[0] = v[0];
    out[1] = v[1];
    if (kind == ANIM_INFO_DX_DY_DYAW) out[3] = v[2];
    if (kind == ANIM_INFO_DX_DY_DZ_DYAW) { out[2] = v[2]; out[3] = v[3]; }
    return kind;
}

float anim_damage_move_speed(const anim_damage_t *d, int clip) {
    if (!d || !d->blob || !(d->flags & ANIM_DAMAGE_BLOB_MOVES) || clip < 0) return 0.0f;   /* init checked the trailer */
    uint16_t n;
    dce_memcpy(&n, d->blob + d->size - 4, 2);
    const uint8_t *rows = d->blob + d->size - 4 - (size_t)n * 4;
    int lo = 0, hi = (int)n - 1;
    while (lo <= hi) {   /* rows ascend by clip */
        const int mid = (lo + hi) >> 1;
        int16_t c;
        uint16_t milli;
        dce_memcpy(&c, rows + (size_t)mid * 4, 2);
        if (c == clip) { dce_memcpy(&milli, rows + (size_t)mid * 4 + 2, 2); return (float)milli * 0.001f; }
        if (c < clip) lo = mid + 1; else hi = mid - 1;
    }
    return 0.0f;
}

/* UNIT_DAMAGE_REAR_CONE_ANGLE 0.7853981852531433 and UNIT_DAMAGE_FRONT_CONE_ANGLE 2.159845009446144 (units.c:762), as cosines */
#define COS_REAR_CONE 0.7071067657322372f
#define COS_FRONT_CONE (-0.5555702829935534f)

int anim_damage_direction_from_angle(float angle) {
    float m = shz_fabsf(angle);
    if (m < 0.7853981852531433f) return ANIM_DAMAGE_BACK;
    if (m > 2.159845009446144f) return ANIM_DAMAGE_FRONT;
    return angle > 0.0f ? ANIM_DAMAGE_LEFT : ANIM_DAMAGE_RIGHT;
}

int anim_damage_direction(const float damage_xy[2], const float forward_xy[2], int *valid) {
    shz_vec2_t a = shz_vec2_init(damage_xy[0], damage_xy[1]), b = shz_vec2_init(forward_xy[0], forward_xy[1]);
    int ok = shz_vec2_magnitude_sqr(a) > 0.0f && shz_vec2_magnitude_sqr(b) > 0.0f;   /* units.c:7152 normalize2d(..) > 0 */
    if (valid) *valid = ok;
    if (!ok) return ANIM_DAMAGE_BACK;   /* angle stays 0.f */
    a = shz_vec2_normalize(a);
    b = shz_vec2_normalize(b);
    float dot = shz_vec2_dot(a, b);
    if (dot > COS_REAR_CONE) return ANIM_DAMAGE_BACK;
    if (dot < COS_FRONT_CONE) return ANIM_DAMAGE_FRONT;
    return shz_vec2_cross(a, b) < 0.0f ? ANIM_DAMAGE_RIGHT : ANIM_DAMAGE_LEFT;   /* real_math.c signed_angle_between_vectors2d */
}

float anim_damage_angle(const float damage_xy[2], const float forward_xy[2]) {
    shz_vec2_t a = shz_vec2_normalize_safe(shz_vec2_init(damage_xy[0], damage_xy[1]));
    shz_vec2_t b = shz_vec2_normalize_safe(shz_vec2_init(forward_xy[0], forward_xy[1]));
    if (shz_vec2_magnitude_sqr(a) <= 0.0f || shz_vec2_magnitude_sqr(b) <= 0.0f) return 0.0f;
    return shz_vec2_angle_between(a, b);   /* atan2(cross, dot) of unit vectors == acos(dot), signed by cross(a, b) as OpenCE */
}

/* ---- AI weapon overlays: 'DCFA' (layout in tools/assets/convert_anims.py) ----
 * header 8: magic, label_count u16, chain_count u16.  labels: 28 each {label char[16], clips s16[6]}.  chains: 8 each {clip s16, next s16,
 * weight f32}.  The timing rules below are OpenCE units/units.c and models/model_animations.c, cited at each function. */
enum { FIRE_HEADER = 8, FIRE_LABEL = 28, FIRE_NAME = 16, FIRE_CHAIN = 8 };

static int fire_counts(const uint8_t *b, size_t size, unsigned *labels, unsigned *chains) {
    uint16_t lc, cc;
    if (!b || size < FIRE_HEADER || memcmp(b, "DCFA", 4)) return 0;
    dce_memcpy(&lc, b + 4, 2);
    dce_memcpy(&cc, b + 6, 2);
    size_t rest = size - FIRE_HEADER;
    if (rest / FIRE_LABEL < lc || (rest - (size_t)lc * FIRE_LABEL) / FIRE_CHAIN < cc) return 0;
    *labels = lc;
    *chains = cc;
    return 1;
}

int anim_fire_find(const void *blob, size_t size, const char *label, size_t label_len, int16_t clips[ANIM_FIRE_CLIPS]) {
    const uint8_t *b = blob;
    char want[FIRE_NAME];
    size_t n = 0;
    unsigned count, chains;
    while (label && n < label_len && n < sizeof(want) && label[n]) n++;
    if (n == sizeof(want) || !fire_counts(b, size, &count, &chains)) return -1;
    for (size_t i = 0; i < n; i++) want[i] = (char)(label[i] >= 'A' && label[i] <= 'Z' ? label[i] + 32 : label[i]);   /* units.c:8192 _stricmp */
    for (unsigned i = 0; i < count; i++) {
        const uint8_t *row = b + FIRE_HEADER + (size_t)i * FIRE_LABEL;
        size_t len = 0;
        while (len < FIRE_NAME && row[len]) len++;
        if (len != n || memcmp(row, want, n)) continue;   /* the exporter stores lower case */
        dce_memcpy(clips, row + FIRE_NAME, ANIM_FIRE_CLIPS * 2);
        return 0;
    }
    return -1;
}

int anim_fire_clip(const int16_t clips[ANIM_FIRE_CLIPS], int overlay_action) {
    return overlay_action >= ANIM_OVERLAY_PRIMARY_RECOIL && overlay_action < ANIM_OVERLAY_ACTIONS ? clips[overlay_action - 1] : -1;
}

int anim_fire_pick(const void *blob, size_t size, int head, float r) {
    const uint8_t *b = blob;
    unsigned labels, chains;
    if (head < 0 || !fire_counts(b, size, &labels, &chains)) return -1;
    const uint8_t *table = b + FIRE_HEADER + (size_t)labels * FIRE_LABEL;
    int a = head, last = head;
    for (unsigned steps = 0; a >= 0; steps++) {
        if (steps > chains) return head;   /* a loop: model_animations.c:720 "a bad list is its first animation" */
        const uint8_t *row = NULL;
        for (unsigned i = 0; i < chains && !row; i++) {
            int16_t clip;
            dce_memcpy(&clip, table + (size_t)i * FIRE_CHAIN, 2);
            if (clip == a) row = table + (size_t)i * FIRE_CHAIN;
        }
        last = a;
        if (!row) return a;   /* the chain table lists every clip the bake reached; an unlisted one stands alone */
        float weight;
        int16_t next;
        dce_memcpy(&next, row + 2, 2);
        dce_memcpy(&weight, row + 4, 4);
        if (r <= weight) return a;   /* model_animations.c:743 random <= runtime_normalized_weight */
        a = next;
    }
    return last;
}

/* ---- AI melee: 'DCMC' (layout in tools/assets/convert_anims.py) ----
 * header 8: magic, label_count u16, chain_count u16.  labels: 20 each {label char[16], attack s16, 2 spare}.  chains (12 each: clip s16, next s16, weight
 * f32, key frame u16, 2 spare) follow: anim_melee_next walks them (the level plays the permutation gameplay.c drew; gameplay.c times the swing from its
 * own copy of that permutation's numbers). */
enum { MELEE_HEADER = 8, MELEE_LABEL = 20, MELEE_NAME = 16, MELEE_CHAIN = 12 };

int anim_melee_find(const void *blob, size_t size, const char *label, size_t label_len, int16_t *attack) {
    const uint8_t *b = blob;
    char want[MELEE_NAME];
    size_t n = 0;
    uint16_t count, chains;
    while (label && n < label_len && n < sizeof(want) && label[n]) n++;
    if (!b || !attack || n == sizeof(want) || size < MELEE_HEADER || memcmp(b, "DCMC", 4)) return -1;
    dce_memcpy(&count, b + 4, 2);
    dce_memcpy(&chains, b + 6, 2);
    size_t rest = size - MELEE_HEADER;
    if (rest / MELEE_LABEL < count || (rest - (size_t)count * MELEE_LABEL) / MELEE_CHAIN < chains) return -1;
    for (size_t i = 0; i < n; i++) want[i] = (char)(label[i] >= 'A' && label[i] <= 'Z' ? label[i] + 32 : label[i]);   /* units.c:8192 _stricmp */
    for (unsigned i = 0; i < count; i++) {
        const uint8_t *row = b + MELEE_HEADER + (size_t)i * MELEE_LABEL;
        size_t len = 0;
        while (len < MELEE_NAME && row[len]) len++;
        if (len != n || memcmp(row, want, n)) continue;   /* the exporter stores lower case */
        dce_memcpy(attack, row + MELEE_NAME, 2);
        return 0;
    }
    return -1;
}

enum { AIM_HEADER = 8, AIM_ROW = 24 };

int anim_aim_find(const void *blob, size_t size, int idle, anim_aim_t *out) {
    const uint8_t *b = blob;
    uint16_t version, count;
    if (!b || !out || idle < 0 || idle > INT16_MAX || size < AIM_HEADER || memcmp(b, "DCAI", 4)) return -1;
    dce_memcpy(&version, b + 4, 2);
    dce_memcpy(&count, b + 6, 2);
    if (version != 1 || (size - AIM_HEADER) / AIM_ROW < count) return -1;
    for (unsigned i = 0; i < count; i++) {
        const uint8_t *row = b + AIM_HEADER + (size_t)i * AIM_ROW;
        int16_t clip;
        dce_memcpy(&clip, row, 2);
        if (clip != idle) continue;
        out->idle = clip;
        out->yaw_neg = row[4]; out->yaw_pos = row[5]; out->pitch_neg = row[6]; out->pitch_pos = row[7];
        dce_memcpy(&out->yaw_neg_delta, row + 8, 4); dce_memcpy(&out->yaw_pos_delta, row + 12, 4);
        dce_memcpy(&out->pitch_neg_delta, row + 16, 4); dce_memcpy(&out->pitch_pos_delta, row + 20,
            4);
        return 0;
    }
    return -1;
}

int anim_melee_next(const void *blob, size_t size, int clip, int16_t *next) {
    const uint8_t *b = blob;
    uint16_t count, chains;
    if (!b || !next || clip < 0 || clip > INT16_MAX || size < MELEE_HEADER || memcmp(b, "DCMC", 4)) return -1;
    dce_memcpy(&count, b + 4, 2);
    dce_memcpy(&chains, b + 6, 2);
    size_t rest = size - MELEE_HEADER;
    if (rest / MELEE_LABEL < count || (rest - (size_t)count * MELEE_LABEL) / MELEE_CHAIN < chains) return -1;
    const uint8_t *table = b + MELEE_HEADER + (size_t)count * MELEE_LABEL;
    for (unsigned i = 0; i < chains; i++) {
        const uint8_t *row = table + (size_t)i * MELEE_CHAIN;
        int16_t c;
        dce_memcpy(&c, row, 2);
        if (c != clip) continue;
        dce_memcpy(next, row + 2, 2);
        return 0;
    }
    return -1;
}

int anim_overlay_for_weapon_state(int weapon_state) {
    switch (weapon_state) {   /* units.c:3628 unit_handle_weapon_state_change; states 5 and 6 are action animations (reloads) there */
    case ANIM_WEAPON_PRIMARY_RECOIL: return ANIM_OVERLAY_PRIMARY_RECOIL;
    case ANIM_WEAPON_SECONDARY_RECOIL: return ANIM_OVERLAY_SECONDARY_RECOIL;
    case ANIM_WEAPON_PRIMARY_CHAMBER: return ANIM_OVERLAY_PRIMARY_CHAMBER;
    case ANIM_WEAPON_SECONDARY_CHAMBER: return ANIM_OVERLAY_SECONDARY_CHAMBER;
    case ANIM_WEAPON_PRIMARY_CHARGED: return ANIM_OVERLAY_PRIMARY_CHARGED;
    case ANIM_WEAPON_SECONDARY_CHARGED: return ANIM_OVERLAY_SECONDARY_CHARGED;
    default: return ANIM_OVERLAY_NONE;
    }
}

int anim_overlay_restarts(int current_action, int new_action) {
    return new_action >= ANIM_OVERLAY_PRIMARY_RECOIL && new_action < ANIM_OVERLAY_ACTIONS && new_action >= current_action;   /* units.c:3561 */
}

const char *anim_dive_action(unsigned kind) {
    static const char *const names[] = { "dive-front", "dive-back", "dive-left", "dive-right", "evade-left", "evade-right" };
    return kind < sizeof(names) / sizeof(names[0]) ? names[kind] : NULL;
}

unsigned anim_dive_ticks(int frame_count) { return frame_count >= 3 ? (unsigned)(frame_count - 1) : 0u; }

int anim_dive_pose_frame(unsigned age, int frame_count) {
    const int last = frame_count - 2;
    if (last < 0) return 0;
    const int frame = age > 0 ? (int)age - 1 : 0;
    return frame < last ? frame : last;
}

int anim_overlay_may_start(int unit_state) {
    switch (unit_state) {   /* units.c:3565-3578 */
    case ANIM_UNIT_HARD_PING: case ANIM_UNIT_DYING_AIRBORNE: case ANIM_UNIT_DYING: case ANIM_UNIT_ENTERING_SEAT:
    case ANIM_UNIT_EXITING_SEAT: case ANIM_UNIT_AI_IMPULSE: case ANIM_UNIT_MELEE_ATTACK: case ANIM_UNIT_MELEE_AIRBORNE:
    case ANIM_UNIT_MELEE_CONTINUOUS: case ANIM_UNIT_THROW_GRENADE: case ANIM_UNIT_RESURRECT_FRONT: case ANIM_UNIT_RESURRECT_BACK:
    case ANIM_UNIT_LEAP_START: case ANIM_UNIT_LEAP_MELEE:
        return 0;
    default:
        return 1;
    }
}

int anim_overlay_loops(int unit_state) {
    return unit_state >= ANIM_UNIT_TURN_RIGHT && unit_state <= ANIM_UNIT_MOVE_FRONT;   /* units.c:7992 */
}

int anim_step(int frame_count, int loop_frame, int *frame) {
    if (frame_count < 1) {
        *frame = 0;
        return ANIM_STEP_RESTARTED;
    }
    int f = *frame + 1;   /* model_animations.c:540 state->frame_index++ */
    if (f >= frame_count) {
        if (loop_frame > 0) {
            *frame = loop_frame < frame_count - 1 ? loop_frame : frame_count - 1;
            return ANIM_STEP_LOOPED;
        }
        *frame = 0;   /* the permutation is re-picked from runtime_parent_animation_index (model_animations.c:535) */
        return ANIM_STEP_RESTARTED;
    }
    *frame = f;
    return f + 1 == frame_count && loop_frame == 0 ? ANIM_STEP_WILL_RESTART : ANIM_STEP_RUNNING;
}

int anim_overlay_tick(int frame_count, int loop_frame, int unit_state, int *frame) {
    if (frame_count < 1) {
        *frame = 0;
        return ANIM_OVERLAY_CLEARED;
    }
    switch (anim_step(frame_count, loop_frame, frame)) {
    case ANIM_STEP_WILL_RESTART:
    case ANIM_STEP_LOOPED:
        return anim_overlay_loops(unit_state) ? ANIM_OVERLAY_RUNNING : ANIM_OVERLAY_CLEARED;   /* units.c:10525-10531 results 2 and 4 */
    case ANIM_STEP_RESTARTED:
        return ANIM_OVERLAY_REPICK;
    default:
        return ANIM_OVERLAY_RUNNING;
    }
}

int anim_soft_ping_tick(int frame_count, int loop_frame, int *frame) {
    if (frame_count < 1) {
        *frame = 0;
        return ANIM_OVERLAY_CLEARED;
    }
    switch (anim_step(frame_count, loop_frame, frame)) {
    case ANIM_STEP_WILL_RESTART:
        return ANIM_OVERLAY_CLEARED;   /* units.c:10353-10356 result 2 only */
    case ANIM_STEP_RESTARTED:
        return ANIM_OVERLAY_REPICK;
    default:
        return ANIM_OVERLAY_RUNNING;
    }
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

void anim_orient_state(const anim_set_t *set, int anim, float frame, int prev_anim, float prev_frame, float weight, anim_orient_t io[]) {
    if (anim < 0 || anim >= set->anim_count || set->node_count > ANIM_MAX_NODES) return;
    anim_orient_t clip[ANIM_MAX_NODES];
    anim_orient_base(set, anim, frame, clip);
    if (weight < 1.0f) {
        anim_orient_t from[ANIM_MAX_NODES];
        if (prev_anim >= 0 && prev_anim < set->anim_count) anim_orient_base(set, prev_anim, prev_frame, from);
        else dce_memcpy(from, io, (size_t)set->node_count * sizeof(io[0]));
        anim_orient_blend(from, clip, set->node_count, weight);
    }
    dce_memcpy(io, clip, (size_t)set->node_count * sizeof(io[0]));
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
        dce_memcpy(&parent, n, 2);
        dce_memcpy(t, n + 8, 12);
        dce_memcpy(q, n + 20, 16);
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
        r[9] = -(shz_dot6f(r[0], r[3], r[6], m[9], m[10], m[11]));
        r[10] = -(shz_dot6f(r[1], r[4], r[7], m[9], m[10], m[11]));
        r[11] = -(shz_dot6f(r[2], r[5], r[8], m[9], m[10], m[11]));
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
