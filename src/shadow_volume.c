/* Shadow volumes (src/shadow_volume.h for the OpenCE trace and the Dreamcast adaptation). */
#include "shadow_volume.h"

#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

static shz_vec3_t v3(const float p[3]) { return shz_vec3_init(p[0], p[1], p[2]); }
static void put(float out[3], shz_vec3_t v) { out[0] = v.x; out[1] = v.y; out[2] = v.z; }

static float signed_volume(const sv_mesh_t *m) {
    float vol = 0.0f;
    for (unsigned t = 0; t < m->nt; t++) {
        shz_vec3_t a = v3(m->v[m->tri[t][0]]), b = v3(m->v[m->tri[t][1]]), c = v3(m->v[m->tri[t][2]]);
        vol += shz_vec3_dot(a, shz_vec3_cross(b, c));
    }
    return vol * (1.0f / 6.0f);
}

int sv_prism(sv_mesh_t *out, const float top[3], const float dir[3], float length, const float ax[3], const float ay[3], unsigned sides) {
    out->nv = out->nt = 0;
    if (sides < 3 || sides > SV_MAX_SIDES || !(length > 1e-4f))
        return 0;
    shz_vec3_t t = v3(top), a = v3(ax), b = v3(ay), d = shz_vec3_scale(v3(dir), length);
    const float k = sides == 4 ? 1.41421356f : 1.0f;   /* the box: corners at +-ax +-ay */
    const float step = 6.28318531f / (float)sides, start = sides == 4 ? 0.78539816f : 0.0f;
    for (unsigned i = 0; i < sides; i++) {
        shz_sincos_t sc = shz_sincosf(start + step * (float)i);
        shz_vec3_t p = shz_vec3_add(t, shz_vec3_add(shz_vec3_scale(a, k * sc.cos), shz_vec3_scale(b, k * sc.sin)));
        put(out->v[i], p);
        put(out->v[sides + i], shz_vec3_add(p, d));
    }
    if (sides == 4)   /* exact corners (the sincos approximation leaves a few ulps) */
        for (unsigned i = 0; i < 4; i++) {
            const float sx = (i == 0 || i == 3) ? 1.0f : -1.0f, sy = i < 2 ? 1.0f : -1.0f;
            put(out->v[i], shz_vec3_add(t, shz_vec3_add(shz_vec3_scale(a, sx), shz_vec3_scale(b, sy))));
            put(out->v[4 + i], shz_vec3_add(v3(out->v[i]), d));
        }
    out->nv = (uint8_t)(2 * sides);
    unsigned n = 0;
    for (unsigned i = 1; i + 1 < sides; i++) {   /* the caps: fans, the second reversed */
        out->tri[n][0] = 0; out->tri[n][1] = (uint8_t)i; out->tri[n][2] = (uint8_t)(i + 1); n++;
        out->tri[n][0] = (uint8_t)sides; out->tri[n][1] = (uint8_t)(sides + i + 1); out->tri[n][2] = (uint8_t)(sides + i); n++;
    }
    for (unsigned i = 0; i < sides; i++) {   /* the sides: edge i -> i + 1 walked backward, as the top cap's opposite */
        const uint8_t t0 = (uint8_t)i, t1 = (uint8_t)((i + 1) % sides), b0 = (uint8_t)(sides + t0), b1 = (uint8_t)(sides + t1);
        out->tri[n][0] = t1; out->tri[n][1] = t0; out->tri[n][2] = b0; n++;
        out->tri[n][0] = t1; out->tri[n][1] = b0; out->tri[n][2] = b1; n++;
    }
    out->nt = (uint8_t)n;
    const float vol = signed_volume(out);
    const float bound = 4.0f * shz_sqrtf(shz_vec3_dot(a, a) * shz_vec3_dot(b, b)) * length;   /* the volume of the box with these axes square to the sweep */
    if (!(shz_fabsf(vol) > 1e-3f * bound)) {   /* flat: the axes and the sweep (nearly) share a plane */
        out->nv = out->nt = 0;
        return 0;
    }
    if (vol < 0.0f)
        for (unsigned i = 0; i < n; i++) {
            uint8_t s = out->tri[i][1];
            out->tri[i][1] = out->tri[i][2];
            out->tri[i][2] = s;
        }
    return (int)n;
}

float sv_caster(sv_mesh_t *out, const shadow_caster_t *c, const float point[3], const float normal[3], float fraction) {
    out->nv = out->nt = 0;
    shz_vec3_t s = v3(c->dir), n = v3(normal);
    const float facing = -shz_vec3_dot(s, n);
    if (!(facing > SHADOW_MIN_FACING) || !(c->radius > 0.0f))
        return 0.0f;
    const float reach = SHADOW_REACH * c->radius;
    const float along = fraction * reach;   /* centre to the hit along the vector */
    const float fade = shz_saturatef((reach - along) / ((SHADOW_REACH - SHADOW_FULL) * c->radius));
    if (fade < SV_FADE_CUT)
        return 0.0f;
    /* a plane tilted under the footprint rises / falls by extent x tan(tilt) across it: the prism reaches that far past the hit too */
    shz_vec3_t ax = v3(c->axis_x), ay = v3(c->axis_y);
    const float extent = shz_sqrtf(shz_vec3_dot(ax, ax)) + shz_sqrtf(shz_vec3_dot(ay, ay));
    const float tilt = shz_sqrtf(shz_saturatef(1.0f - facing * facing)) * shz_invf(facing);
    const float pad = SV_MARGIN + extent * tilt;
    const float s0 = along - pad < 0.0f ? along - pad : 0.0f, s1 = along + pad;   /* from the centre (or above it, close to the floor) */
    shz_vec3_t top = shz_vec3_add(v3(c->centre), shz_vec3_scale(s, s0));
    float topf[3];
    put(topf, top);
    (void)point;   /* the plane enters through fraction (the hit lies on the ray) */
    if (!sv_prism(out, topf, c->dir, s1 - s0, c->axis_x, c->axis_y, SV_CASTER_SIDES))
        return 0.0f;
    return fade;
}

int sv_limb(sv_mesh_t *out, const float centre[3], float r, const float dir[3], const float point[3], const float normal[3], float reach) {
    out->nv = out->nt = 0;
    shz_vec3_t s = v3(dir), n = v3(normal), c = v3(centre);
    const float facing = -shz_vec3_dot(s, n);
    if (!(facing > SHADOW_MIN_FACING) || !(r >= SV_LIMB_MIN_RADIUS))
        return 0;
    const float tc = shz_vec3_dot(shz_vec3_sub(v3(point), c), n) * shz_invf(-facing);   /* the centre to the plane along dir */
    if (!(tc <= reach))
        return 0;
    const float w = r * SV_LIMB_WIDTH;
    const float tilt = shz_sqrtf(shz_saturatef(1.0f - facing * facing)) * shz_invf(facing);
    const float pad = SV_MARGIN + 2.0f * w * tilt;
    const float s0 = tc - pad < r ? tc - pad : r, s1 = tc + pad;   /* from under the sphere: a limb never darkens itself */
    /* two axes across dir: dir x (the world axis least along it) */
    const float ex = shz_fabsf(s.x), ey = shz_fabsf(s.y), ez = shz_fabsf(s.z);
    shz_vec3_t helper = ex <= ey && ex <= ez ? shz_vec3_init(1.0f, 0.0f, 0.0f) : ey <= ez ? shz_vec3_init(0.0f, 1.0f, 0.0f) : shz_vec3_init(0.0f, 0.0f, 1.0f);
    shz_vec3_t a = shz_vec3_normalize_safe(shz_vec3_cross(s, helper));
    shz_vec3_t b = shz_vec3_cross(s, a);
    float top[3], ax[3], ay[3];
    put(top, shz_vec3_add(c, shz_vec3_scale(s, s0)));
    put(ax, shz_vec3_scale(a, w));
    put(ay, shz_vec3_scale(b, w));
    return sv_prism(out, top, dir, s1 - s0, ax, ay, SV_LIMB_SIDES);
}

unsigned sv_pick_nodes(const float *radius, unsigned nodes, unsigned cap, uint8_t *out) {
    uint8_t keep[256] = { 0 };
    unsigned count = 0;
    if (nodes > 256) nodes = 256;
    while (count < cap) {
        int best = -1;
        for (unsigned n = 0; n < nodes; n++)
            if (!keep[n] && radius[n] >= SV_LIMB_MIN_RADIUS && (best < 0 || radius[n] > radius[best]))
                best = (int)n;
        if (best < 0) break;
        keep[best] = 1;
        count++;
    }
    unsigned k = 0;
    for (unsigned n = 0; n < nodes; n++)
        if (keep[n]) out[k++] = (uint8_t)n;
    return k;
}

/* The point where edge (i, j) of the mesh meets z = near_z, computed from the lower index so both triangles of the edge get the same bits. */
static void edge_point(const sv_mesh_t *m, unsigned i, unsigned j, float near_z, float out[3]) {
    if (i > j) { unsigned s = i; i = j; j = s; }
    const float *a = m->v[i], *b = m->v[j];
    const float t = (near_z - a[2]) / (b[2] - a[2]);
    out[0] = shz_lerpf(a[0], b[0], t);
    out[1] = shz_lerpf(a[1], b[1], t);
    out[2] = near_z;
}

static void copy3(float d[3], const float s[3]) { d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; }

int sv_clip_near(const sv_mesh_t *m, float near_z, float out[SV_CLIP_MAX_TRIS][3][3]) {
    unsigned behind = 0;
    for (unsigned i = 0; i < m->nv; i++) behind += m->v[i][2] < near_z;
    int n = 0;
    if (behind == m->nv) return 0;
    if (!behind) {
        for (unsigned t = 0; t < m->nt; t++, n++)
            for (int k = 0; k < 3; k++) copy3(out[n][k], m->v[m->tri[t][k]]);
        return n;
    }
    for (unsigned t = 0; t < m->nt; t++) {   /* Sutherland-Hodgman against z >= near_z, then a fan (keeps the winding) */
        float poly[4][3];
        int pn = 0;
        for (int k = 0; k < 3; k++) {
            const unsigned i = m->tri[t][k], j = m->tri[t][(k + 1) % 3];
            const int in_i = m->v[i][2] >= near_z, in_j = m->v[j][2] >= near_z;
            if (in_i) copy3(poly[pn++], m->v[i]);
            if (in_i != in_j) edge_point(m, i, j, near_z, poly[pn++]);
        }
        for (int k = 1; k + 1 < pn && n < SV_CLIP_MAX_TRIS; k++, n++) {
            copy3(out[n][0], poly[0]);
            copy3(out[n][1], poly[k]);
            copy3(out[n][2], poly[k + 1]);
        }
    }
    /* the cover: where the (convex) volume crosses the plane, a convex polygon; its points are the crossing edges' points and any vertex on it */
    float pts[SV_MAX_VERTS * 3][3], ang[SV_MAX_VERTS * 3];
    int np = 0;
    for (unsigned t = 0; t < m->nt; t++)
        for (int k = 0; k < 3; k++) {
            const unsigned i = m->tri[t][k], j = m->tri[t][(k + 1) % 3];
            if (i < j && (m->v[i][2] < near_z) != (m->v[j][2] < near_z) && np < SV_MAX_VERTS * 3)
                edge_point(m, i, j, near_z, pts[np++]);
        }
    for (unsigned i = 0; i < m->nv && np < SV_MAX_VERTS * 3; i++)
        if (m->v[i][2] == near_z) copy3(pts[np++], m->v[i]);
    float cx = 0.0f, cy = 0.0f;
    for (int i = 0; i < np; i++) { cx += pts[i][0]; cy += pts[i][1]; }
    if (np < 3) return n;
    cx /= (float)np; cy /= (float)np;
    for (int i = 0; i < np; i++) ang[i] = shz_atan2f(pts[i][1] - cy, pts[i][0] - cx);
    for (int i = 1; i < np; i++)   /* insertion sort by angle (counter-clockwise seen from +z) */
        for (int j = i; j > 0 && ang[j] < ang[j - 1]; j--) {
            float a = ang[j]; ang[j] = ang[j - 1]; ang[j - 1] = a;
            float p[3]; copy3(p, pts[j]); copy3(pts[j], pts[j - 1]); copy3(pts[j - 1], p);
        }
    int u = 0;   /* drop repeats (a vertex on the plane is also its edges' point) */
    for (int i = 0; i < np; i++)
        if (!u || pts[i][0] != pts[u - 1][0] || pts[i][1] != pts[u - 1][1]) copy3(pts[u++], pts[i]);
    if (u > 1 && pts[u - 1][0] == pts[0][0] && pts[u - 1][1] == pts[0][1]) u--;
    /* outward is -z (the kept part lies at z >= near_z). A mesh of positive signed volume (sv_prism in a right-handed space) wants the cover clockwise
     * seen from +z: the fan walks the counter-clockwise ring backward. Camera space (x right, y up, z depth) is a mirror of the world, where the
     * mesh's volume reads negative: then the ring forward. The PVR does not cull modifier triangles; the winding keeps the clipped mesh closed. */
    const int forward = signed_volume(m) < 0.0f;
    for (int k = 1; k + 1 < u && n < SV_CLIP_MAX_TRIS; k++, n++) {
        copy3(out[n][0], pts[0]);
        copy3(out[n][1], pts[forward ? k : k + 1]);
        copy3(out[n][2], pts[forward ? k + 1 : k]);
    }
    return n;
}

float sv_shadow_scale(const float shadow_color[3], float intensity) {
    const float darkness = 1.0f - (shz_dot6f(shadow_color[0], shadow_color[1], shadow_color[2], 0.299f, 0.587f, 0.114f));
    const float s = 1.0f - shz_saturatef(darkness) * shz_saturatef(intensity);
    return s < SV_SCALE_MIN ? SV_SCALE_MIN : s;
}

float sv_scale_step(float current, float target) {
    return shz_lerpf(current, target, SV_SCALE_RATE);
}
