/* F15.itemrest: the pose a netgame weapon or equipment item comes to rest in (OpenCE items/items.c item_align_to_normal_and_point :503-572 + objects.c
 * object_align_marker_to_matrix :2001-2034, called from item_update :689-703 when the item lands on a floor with n.k > 0.7071). Pure rule, no KOS: level.c runs it once per
 * item at the load (and once on a refill that rolls another weapon), tests/mp_item_rest_test.c on the host.
 *
 * An item does not rest by its origin: its model's "ground point" marker (a node-local matrix, rotated about 90 to 120 degrees on a rifle, pistol, plasma weapon, needler, sniper,
 * shotgun, rocket launcher) is put ON the contact point with the marker's up axis along the surface normal, so a rifle lies on its side, not standing on its origin. The marker's
 * forward turns by the shortest arc from the marker's up to the normal (items.c :530-546; a marker pointing straight down uses cross(cross(n, forward), n)), the target matrix is
 * [forward', n x forward', n] at the contact point, and the object matrix is target * inverse(marker matrix). The item starts as object_placement_data_new makes it
 * (objects.c:1242: forward (1,0,0), up (0,0,1); game_engine.c:9109 applies the netgame block's facing only on a custom edition map), so the start rotation is the identity and the marker
 * in the world is the marker in the model.
 * Dreamcast difference (DEPARTURE F15.itemrest): OpenCE tumbles the item in flight and, at rest, spins it about the marker up by a random angular velocity (items.c :437-459 on the first
 * rest tick, :879-925 each tick), reading the live marker matrix every tick (objects.c:2110-2121). The port has no angular state for a placed pickup and no RNG at the placement: it
 * is posed once, its yaw FIXED by the marker forward's shortest arc (no tumble, no spin). A slope of 45 degrees or more (n.z <= 0.7071) or no hit: the origin on the floor as before
 * (OpenCE slides the item on; level.c mp_item_rest_pose). No 0.05 wu lift: items.c :697 puts the marker on collision.point; the 0.05 is only the lift-off of a placement (weapon_place)
 * and of an embedded bounce (item_phys.h). */
#ifndef MP_ITEM_REST_H
#define MP_ITEM_REST_H

#include "sh4zam/shz_sh4zam.h"

/* marker: the ground point in model space as an anim_mat_t holds it (forward, left, up columns, then the position: 12 floats). n: the unit surface normal. contact: the world
 * point it lies on. r: placement_t.r (model -> world, row-major 3x3); pos: the model origin in the world. The marker comes out at contact, its up along n. */
static inline void mp_item_rest(const float marker[12], const float contact[3], const float n[3], float r[9], float pos[3]) {
    const shz_vec3_t mf = shz_vec3_init(marker[0], marker[1], marker[2]), ml = shz_vec3_init(marker[3], marker[4], marker[5]), mu = shz_vec3_init(marker[6], marker[7], marker[8]);
    const shz_vec3_t nn = shz_vec3_init(n[0], n[1], n[2]);
    const float scale = shz_sqrtf(2.0f * (shz_vec3_dot(mu, nn) + 1.0f));
    shz_vec3_t nf;
    if (scale > 0.01f) {   /* items.c :532: q = (up x n / scale, scale / 2), applied to the forward */
        const shz_vec3_t qv = shz_vec3_scale(shz_vec3_cross(mu, nn), 1.0f / scale);
        const float qw = scale * 0.5f;
        const shz_vec3_t t = shz_vec3_cross(qv, mf);   /* v' = v + 2 w (qv x v) + 2 qv x (qv x v) */
        nf = shz_vec3_add(mf, shz_vec3_add(shz_vec3_scale(t, 2.0f * qw), shz_vec3_scale(shz_vec3_cross(qv, t), 2.0f)));
    } else {
        nf = shz_vec3_cross(shz_vec3_cross(nn, mf), nn);   /* items.c :549-552 */
    }
    nf = shz_vec3_normalize(nf);
    const shz_vec3_t nl = shz_vec3_cross(nn, nf);   /* matrix4x3_rotation_from_vectors: left = up x forward */
    const shz_vec3_t c[3] = { nf, nl, nn }, m[3] = { mf, ml, mu };
    for (int row = 0; row < 3; row++)   /* R = target * marker^T = sum_k c_k m_k^T */
        for (int col = 0; col < 3; col++)
            r[row * 3 + col] = c[0].e[row] * m[0].e[col] + c[1].e[row] * m[1].e[col] + c[2].e[row] * m[2].e[col];
    for (int k = 0; k < 3; k++)   /* origin = contact - R * marker position */
        pos[k] = contact[k] - (r[k * 3] * marker[9] + r[k * 3 + 1] * marker[10] + r[k * 3 + 2] * marker[11]);
}

#endif
