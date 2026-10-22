/* OpenCE's object orientation from a scenario rotation (yaw, pitch, roll), as a rotation matrix with the object's axes as columns (the layout of level.c rotation()).
 *
 * OpenCE (D:/Workspace-Claude/game-decomps/xbox/OpenCE/source), CONFIRMED:
 *   - objects/objects.c:3947 object_new_from_scenario: vectors3d_from_euler_angles3d(&forward, &up, &scenario_object->rotation)
 *   - math/real_math.c:391 vectors3d_from_euler_angles3d -> math/matrix_math.c:656-686 matrix4x3_rotation_from_angles: forward = n[0], left = n[1], up = n[2],
 *       n = { { cy cp,  sy cr - cy sp sr,  cy sp cr + sy sr },
 *             { -sy cp, sy sp sr + cy cr,  cy sr - sy sp cr },
 *             { -sp,    -cp sr,            cp cr            } }
 *     which is the matrix Rx(roll) Ry(-pitch) Rz(yaw) transposed to axes-as-columns: yaw about z first, then pitch (positive = nose up) about y, then roll about x,
 *     all about the WORLD axes. level.c rotation() is Rz(yaw) Ry(pitch) Rx(roll) (pitch down positive), the same only when at most one angle is not zero; the cutscene
 *     camera hit the same gap (cinematic_camera_angles). Math: SH4ZAM XMTRX (shz_xmtrx_init_rotation_xyz), no hand-written trig. */
#ifndef HALO_EULER_CE_H
#define HALO_EULER_CE_H

#include <sh4zam/shz_sh4zam.h>

/* r[3 * row + column], the columns being forward, left, up. world_yaw: a further turn about the world's up axis, outermost (the map editor's OP_OFFSET yaw), 0 for none.
 * Overwrites XMTRX: call it outside a draw's matrix use (every draw loads its own matrix first). */
static inline void euler_ce_rotation(float yaw, float pitch, float roll, float world_yaw, float *r) {
    shz_mat3x3_t m;
    shz_xmtrx_init_rotation_z(world_yaw);
    shz_xmtrx_apply_rotation_x(roll);
    shz_xmtrx_apply_rotation_y(-pitch);
    shz_xmtrx_apply_rotation_z(yaw);   /* Rz(world_yaw) * Rx(roll) * Ry(-pitch) * Rz(yaw) */
    shz_xmtrx_store_3x3(&m);
    for (int row = 0; row < 3; row++)
        for (int column = 0; column < 3; column++) r[3 * row + column] = m.elem2D[column][row];
}

#endif
