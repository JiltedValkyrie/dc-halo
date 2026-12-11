#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "impostor.h"
#include "env_levels.h"
#include "dce_mem.h"

/* impostors.pak blob (tools/assets/bake_impostors.py), little endian:
 *   0 'DCIM', 4 version u16, 6 cels u16, 8 side u16, 10 grid u16, 12 fmt u8, 13 flags u8, 14 mips u8, 15 pad,
 *   16 half f32, 20 radius f32, 24 cutoff0 f32, 28 centre 3f, 40 texture offset u32, 44 texture size u32,
 *   48 cels x {direction 3f, right 3f, up 3f}. */
int impostor_parse(impostor_t *im, const void *blob, uint32_t size) {
    const uint8_t *b = blob;
    uint16_t version;
    dce_memset(im, 0, sizeof(*im));
    if (size < IMPOSTOR_HEADER || memcmp(b, "DCIM", 4))
        return -1;
    dce_memcpy(&version, b + 4, 2);
    dce_memcpy(&im->cels, b + 6, 2);
    dce_memcpy(&im->side, b + 8, 2);
    dce_memcpy(&im->grid, b + 10, 2);
    im->fmt = b[12]; im->flags = b[13]; im->mips = b[14];
    dce_memcpy(&im->half, b + 16, 4);
    dce_memcpy(&im->radius, b + 20, 4);
    dce_memcpy(&im->cutoff0, b + 24, 4);
    dce_memcpy(im->centre, b + 28, 12);
    dce_memcpy(&im->tex_offset, b + 40, 4);
    dce_memcpy(&im->tex_size, b + 44, 4);
    if (version != 1 || !im->cels || im->cels > IMPOSTOR_MAX_CELS || !im->grid || (uint32_t)im->grid * im->grid < im->cels ||
        im->side < 8 || im->side > 1024 || (im->side & (im->side - 1)) || !(im->half > 0.0f) ||
        im->tex_offset < IMPOSTOR_HEADER + (uint32_t)im->cels * IMPOSTOR_CEL_BYTES || (im->tex_offset & 31) || !im->tex_size ||
        size < IMPOSTOR_HEADER + (uint32_t)im->cels * IMPOSTOR_CEL_BYTES)
        return -1;
    dce_memcpy(im->cel, b + IMPOSTOR_HEADER, (size_t)im->cels * IMPOSTOR_CEL_BYTES);
    return 0;
}

unsigned impostor_pick(const impostor_t *im, const float v[3]) {
    unsigned best = 0;
    float best_dot = -1e30f;
    for (unsigned i = 0; i < im->cels; i++) {
        const float *d = im->cel[i];
        float dot = shz_vec3_dot(shz_vec3_init(d[0], d[1], d[2]),
                                 shz_vec3_init(v[0], v[1], v[2]));
        if (dot > best_dot) { best_dot = dot; best = i; }
    }
    return best;
}

uint32_t impostor_crc32(const void *data, uint32_t size) {
    const uint8_t *p = data;
    uint32_t crc = ~0u;
    while (size--) {
        crc ^= *p++;
        for (int bit = 0; bit < 8; bit++) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static float motion_float(const uint8_t *p) {
    float value;
    dce_memcpy(&value, p, 4);
    return value;
}

/* Bit check remains effective under the Dreamcast build's -ffast-math. */
static int motion_finite(const uint8_t *p) {
    uint32_t bits;
    dce_memcpy(&bits, p, 4);
    return (bits & 0x7f800000u) != 0x7f800000u;
}

/* Bytes of a twiddled, mipmapped VQ texture of one side (tools/assets/cbm.vq_encode): the 2048 byte codebook, one index per 2x2 block of every
 * level down to 2x2, and the 1x1 level's index. 512 -> 89430, the size every 8 / 58 view atlas has; 1024 -> 351574. */
static uint32_t motion_vq_bytes(unsigned side) {
    uint32_t bytes = 2048 + 1;
    for (unsigned s = side; s >= 2; s >>= 1) bytes += (s / 2) * (s / 2);
    return bytes;
}

int impostor_motion_parse(impostor_motion_t *m, const void *blob, uint32_t size) {
    const uint8_t *b = blob;
    uint16_t version, views;
    uint32_t atlas, roots, samples;
    dce_memset(m, 0, sizeof(*m));
    if (size < 32 || memcmp(b, "DCIA", 4)) return -1;
    dce_memcpy(&version, b + 4, 2); dce_memcpy(&m->frames, b + 6, 2);
    dce_memcpy(&m->poses, b + 8, 2); dce_memcpy(&views, b + 10, 2);
    dce_memcpy(&atlas, b + 12, 4); dce_memcpy(&roots, b + 16, 4); dce_memcpy(&samples, b + 20, 4);
    dce_memcpy(&m->graph_crc, b + 24, 4);
    dce_memcpy(&m->model_crc, b + 28, 4);
    /* Two layouts: the 8 / 58 view clip atlas (512 square, 16 x 16 cells of 32 px, up to 32 poses) and Cortana's one front view (1024
     * square, 4 x 4 cells of 256 px, up to 16 poses: cortana_card.py, an additive card). */
    int classic = views == 8 || views == 58, hires = views == 1;
    if (version != 1 || !m->frames || !m->poses || m->poses > (hires ? 16u : 32u) || (!classic && !hires) ||
        roots != 32 || samples != roots + (uint32_t)m->frames * 28 ||
        atlas < samples + (uint32_t)m->poses * 20 || (atlas & 31) || atlas > size ||
        impostor_parse(&m->atlas, b + atlas, size - atlas) < 0 ||
        m->atlas.cels != views || (uint32_t)m->poses * views > (uint32_t)m->atlas.grid * m->atlas.grid ||
        m->atlas.tex_offset > size - atlas || m->atlas.fmt != 0 || m->atlas.flags != 7 ||
        m->atlas.side != (hires ? 1024 : 512) || m->atlas.grid != (hires ? 4 : 16) || m->atlas.mips != (hires ? 11 : 10) ||
        m->atlas.tex_size != motion_vq_bytes(m->atlas.side))
        return -1;
    m->texture_offset = atlas + m->atlas.tex_offset;
    m->roots = b + roots; m->samples = b + samples;
    for (unsigned i = 0; i < m->frames; i++) {
        float q[4];
        for (unsigned j = 0; j < 7; j++) {
            float v = motion_float(m->roots + i * 28 + j * 4);
            if (!motion_finite(m->roots + i * 28 + j * 4)) return -1;
            if (j < 4) q[j] = v;
        }
        float norm = shz_quat_magnitude_sqr(shz_quat_init(q[3], q[0], q[1], q[2]));
        if (norm < .01f || norm > 4.0f) return -1;
    }
    float previous = -1;
    for (unsigned i = 0; i < m->poses; i++) {
        const uint8_t *p = m->samples + i * 20;
        for (unsigned j = 0; j < 5; j++) if (!motion_finite(p + j * 4)) return -1;
        float frame = motion_float(p);
        if (frame <= previous || frame < 0 || frame > m->frames - 1 || !(motion_float(p + 4) > 0)) return -1;
        previous = frame;
    }
    if (motion_float(m->samples) != 0 || previous != m->frames - 1) return -1;
    return 0;
}

void impostor_motion_sample(const impostor_motion_t *m, float frame, impostor_sample_t *out) {
    if (!(frame >= 0)) frame = 0;
    if (frame > m->frames - 1) frame = (float)(m->frames - 1);
    unsigned a = (unsigned)frame, b = a + 1 < m->frames ? a + 1 : a;
    float fraction = frame - a;
    float qa[4], qb[4];
    dce_memcpy(qa, m->roots + a * 28, 16); dce_memcpy(qb, m->roots + b * 28, 16);
    shz_quat_t q0 = shz_quat_init(qa[3], qa[0], qa[1], qa[2]);
    shz_quat_t q1 = shz_quat_init(qb[3], qb[0], qb[1], qb[2]);
    shz_quat_t q = shz_quat_nlerp(q0, q1, fraction);
    out->rotation[0] = q.x; out->rotation[1] = q.y;
    out->rotation[2] = q.z; out->rotation[3] = q.w;
    for (unsigned i = 0; i < 3; i++) {
        float x = motion_float(m->roots + a * 28 + 16 + i * 4);
        float y = motion_float(m->roots + b * 28 + 16 + i * 4);
        out->translation[i] = shz_lerpf(x, y, fraction);
    }
    unsigned pose = 0;
    while (pose + 1 < m->poses && frame >= .5f *
           (motion_float(m->samples + pose * 20) + motion_float(m->samples + (pose + 1) * 20))) pose++;
    out->half = motion_float(m->samples + pose * 20 + 4);
    dce_memcpy(out->centre, m->samples + pose * 20 + 8, 12);
    out->first_cell = pose * m->atlas.cels;
    unsigned lo = 0;   /* the last pose at or before the frame, and the next one */
    while (lo + 1 < m->poses && frame >= motion_float(m->samples + (lo + 1) * 20)) lo++;
    unsigned hi = lo + 1 < m->poses ? lo + 1 : lo;
    float span = motion_float(m->samples + hi * 20) - motion_float(m->samples + lo * 20);
    float t = hi != lo && span > 0.0f ? (frame - motion_float(m->samples + lo * 20)) / span : 0.0f;
    t = shz_saturatef(t);
    unsigned pick[2] = { lo, hi };
    out->pair_weight[0] = 1.0f - t; out->pair_weight[1] = t;
    for (unsigned i = 0; i < 2; i++) {
        out->pair_cell[i] = pick[i] * m->atlas.cels;
        out->pair_half[i] = motion_float(m->samples + pick[i] * 20 + 4);
        dce_memcpy(out->pair_centre[i], m->samples + pick[i] * 20 + 8, 12);
    }
}

void impostor_uv(const impostor_t *im, unsigned cel, float uv[4]) {
    float cell = 1.0f / (float)im->grid;
    uv[0] = (float)(cel % im->grid) * cell;
    uv[1] = (float)(cel / im->grid) * cell;
    uv[2] = uv[0] + cell;
    uv[3] = uv[1] + cell;
}

int impostor_card(const float c[3], const float up[3], const float right[3], float half, float bias, float near_z,
                  float out[4][3]) {
    shz_vec2_t screen_up = shz_vec2_init(up[0], up[1]);
    float len2 = shz_vec2_magnitude_sqr(screen_up);
    if (len2 < 0.09f) {   /* the view's up points along the eye ray: its right gives the roll instead */
        float right2 = shz_vec2_magnitude_sqr(shz_vec2_init(right[0], right[1]));
        if (right2 < 1e-8f) screen_up = shz_vec2_init(0.0f, 1.0f);
        else screen_up = shz_vec2_scale(shz_vec2_init(-right[1], right[0]), shz_inv_sqrtf(right2));
    } else {
        screen_up = shz_vec2_scale(screen_up, shz_inv_sqrtf(len2));
    }
    shz_vec2_t screen_right = shz_vec2_init(screen_up.y, -screen_up.x);
    float dist2 = shz_vec3_magnitude_sqr(shz_vec3_init(c[0], c[1], c[2]));
    float dist = dist2 > 1e-12f ? shz_sqrtf(dist2) : 0.0f, k = 1.0f;
    if (bias > 0.0f && dist > 1e-6f)
        k = (dist - (bias < dist * 0.5f ? bias : dist * 0.5f)) * shz_invf(dist);
    shz_vec3_t centre = shz_vec3_scale(shz_vec3_init(c[0], c[1], c[2]), k);
    float h = half * k;
    if (centre.z <= near_z)
        return 0;
    for (int i = 0; i < 4; i++) {
        float sx = (i & 1) ? 1.0f : -1.0f, sy = (i & 2) ? -1.0f : 1.0f;
        shz_vec2_t offset = shz_vec2_scale(shz_vec2_add(shz_vec2_scale(screen_right, sx),
                                                        shz_vec2_scale(screen_up, sy)), h);
        shz_vec2_t corner = shz_vec2_add(shz_vec2_init(centre.x, centre.y), offset);
        out[i][0] = corner.x;
        out[i][1] = corner.y;
        out[i][2] = centre.z;
    }
    return 1;
}

/* Nearest first. Without pressure: near meshes until half the objects' budget is spent, far meshes up to all of it, then
 * cards (the old port drew nothing more). Under pressure an object with a card has half that budget, so the farthest
 * become cards first and the nearest keep their meshes; one without a card keeps the old rule (far unless a hero).
 * force_mesh (the object's representation is "mesh": OpenCE's only behaviour) skips every card rule but still obeys the
 * list (full: not drawn, never a card) and the mesh range, and is treated like an object without a card.
 * floor_near (a character inside its OpenCE super-low cutoff, level.c character_floor) is the near mesh unless a forced card, the mesh range
 * or a full list decides. */
const impostor_detail_t impostor_detail_levels[IMPOSTOR_DETAIL_LEVELS] = {
    { 96.0f, 6.0f, 9.0f, 1, 1, ENV_LEVEL_VISOR },                  /* performance: actor cards, lowest LOD only; the Chief's visor on its base mesh */
    { 64.0f, 4.0f, 12.0f, 0, 0, ENV_LEVEL_TESS },                  /* balanced: the old medium; the visor tessellated 4x */
    { 0.001f, IMPOSTOR_PIXELS, 1.0e9f, 0, 0, ENV_LEVEL_FULL },     /* fidelity: near mesh while the budget allows, far then cards by budget; visor 16x + armor reflection */
    { 0.001f, IMPOSTOR_PIXELS, 1.0e9f, 0, 0, ENV_LEVEL_FULL },     /* xtreme: fidelity's rules; only the hero tier differs (model_tier.h) */
};

int impostor_choose(const impostor_choice_t *c) {
    float lod_pixels = c->lod_pixels > 0.0f ? c->lod_pixels : IMPOSTOR_LOD_PIXELS;
    float card_pixels = c->card_pixels > 0.0f ? c->card_pixels : IMPOSTOR_PIXELS;
    float card_distance = c->card_distance > 0.0f ? c->card_distance : IMPOSTOR_DISTANCE;
    /* Live enemies keep their source far mesh beyond the ordinary mesh reach, on every preset. */
    if (c->keep_far && c->beyond_mesh) return IMPOSTOR_DRAW_FAR;
    if (c->force_card && !c->locked)
        return c->has_card ? IMPOSTOR_DRAW_CARD : IMPOSTOR_DRAW_NONE;
    if (c->list_full)   /* a shooter keeps its lowest version even then: the player must see who shoots; so does a cutscene character (keep_far) */
        return c->has_card && !c->locked && !c->force_mesh ? IMPOSTOR_DRAW_CARD : c->shooter || c->keep_far ? IMPOSTOR_DRAW_FAR : IMPOSTOR_DRAW_NONE;
    if (c->locked)
        return IMPOSTOR_DRAW_NEAR;
    if (c->all_cards && c->actor && c->has_card && !c->force_mesh && !c->floor_near)
        return IMPOSTOR_DRAW_CARD;
    if (c->force_mesh) {
        if (c->beyond_mesh)
            return c->shooter ? IMPOSTOR_DRAW_FAR : IMPOSTOR_DRAW_NONE;
        if (c->floor_near)
            return IMPOSTOR_DRAW_NEAR;
        uint32_t half = c->budget / 2;
        int far = c->radius_px < lod_pixels || c->spent > half || (c->pressure && !c->hero) || c->always_far;
        return far ? IMPOSTOR_DRAW_FAR : IMPOSTOR_DRAW_NEAR;
    }
    if (c->has_card && (c->force_card || (!c->floor_near && c->distance_sq > card_distance * card_distance)))
        return IMPOSTOR_DRAW_CARD;
    uint32_t budget = c->pressure && c->has_card ? c->budget / 2 : c->budget;
    if (c->has_card && (c->beyond_mesh || (!c->floor_near && (c->spent > budget || (!c->animated && c->radius_px < card_pixels)))))
        return IMPOSTOR_DRAW_CARD;
    if (c->beyond_mesh)
        return c->shooter ? IMPOSTOR_DRAW_FAR : IMPOSTOR_DRAW_NONE;
    if (c->floor_near)
        return IMPOSTOR_DRAW_NEAR;
    int far = c->radius_px < lod_pixels || c->spent > budget / 2 || (c->pressure && !c->hero && !c->has_card) || c->always_far;
    return far ? IMPOSTOR_DRAW_FAR : IMPOSTOR_DRAW_NEAR;
}

int impostor_camera_inside(const float r[9], const float pos[3], float scale, const float lo[3], const float hi[3], const float cam[3]) {
    if (scale <= 0.0f) return 0;
    shz_vec3_t d = shz_vec3_init(cam[0] - pos[0], cam[1] - pos[1], cam[2] - pos[2]);
    float inv = 1.0f / scale;
    for (int k = 0; k < 3; k++) {   /* local k = column k of the placement matrix dotted with d: (r[k], r[3 + k], r[6 + k]) as level.c placement_matrix */
        float local = shz_vec3_dot(shz_vec3_init(r[k], r[3 + k], r[6 + k]), d) * inv;
        if (local < lo[k] || local > hi[k]) return 0;
    }
    return 1;
}

int impostor_card_resident(const impostor_card_state_t *s) {
    return s->atlas == IMPOSTOR_ATLAS_RESIDENT && s->clips_resident >= s->clips_needed;
}

int impostor_card_verdict(const impostor_card_state_t *s) {
    if (!s->card_requested)
        return IMPOSTOR_CARD_NONE;
    return impostor_card_resident(s) ? IMPOSTOR_CARD_OK : IMPOSTOR_CARD_DEGRADE;
}

int impostor_card_mesh_skippable(const impostor_card_state_t *s) {
    return impostor_card_verdict(s) == IMPOSTOR_CARD_OK && !s->mesh_requested;
}

const char *impostor_card_reason(const impostor_card_state_t *s) {
    switch (s->atlas) {
    case IMPOSTOR_ATLAS_UNTRIED: return "atlas not loaded";
    case IMPOSTOR_ATLAS_NO_PAK: return "impostors.pak unavailable";
    case IMPOSTOR_ATLAS_NO_ROW: return "no atlas row (model not baked or excluded)";
    case IMPOSTOR_ATLAS_BAD: return "atlas unreadable";
    case IMPOSTOR_ATLAS_VRAM: return "atlas does not fit VRAM cap/reserve";
    default: break;
    }
    return s->clips_resident < s->clips_needed ? "scripted clip atlases incomplete" : "resident";
}

unsigned impostor_card_representation(unsigned representation, int verdict) {
    return representation == 2 && verdict == IMPOSTOR_CARD_DEGRADE ? 0 : representation;
}
