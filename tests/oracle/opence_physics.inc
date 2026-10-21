/* Appended to opence_oracle_main.c by the builder: biped_update_physics, compiled from units/bipeds.c, as the `P` case.
 *
 * P in_flags px py pz  fx fy fz  ax ay az  vx vy vz  crouch_velocity  mdx mdy mdz  penalty acc_max air_acc_max  height width  gtv_max gt_angle
 *   min_k dk0 dk1 dscale uk0 uk1 uscale  gnx gny gnz gd  existing_support  standing_height collision_radius player
 * ->  P out_flags support stick newpos(3) newvel(3) landing collision_velocity  gn(3) gd
 */
static void run_physics(const char *args) {
    struct biped_physics p;
    unsigned in_flags;
    long player = 0;
    memset(&p, 0, sizeof p);
    int got = sscanf(args, "%u %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %ld %f %f %ld", &in_flags,
                     &p.position.x, &p.position.y, &p.position.z, &p.forward.i, &p.forward.j, &p.forward.k, &p.aiming.i, &p.aiming.j, &p.aiming.k,
                     &p.velocity.i, &p.velocity.j, &p.velocity.k, &p.crouch_velocity, &p.movement_desired.i, &p.movement_desired.j, &p.movement_desired.k,
                     &p.movement_penalty, &p.acceleration_maximum, &p.airborne_acceleration_maximum, &p.height, &p.width, &p.ground_tangential_velocity_max,
                     &p.ground_tangential_angle, &p.minimum_normal_k, &p.downhill_k0, &p.downhill_k1, &p.downhill_velocity_scale, &p.uphill_k0, &p.uphill_k1,
                     &p.uphill_velocity_scale, &p.ground_plane.n.i, &p.ground_plane.n.j, &p.ground_plane.n.k, &p.ground_plane.d, &p.existing_support_surface_index,
                     &g_biped_definition.biped.collision_height_standing, &g_biped_definition.biped.collision_radius, &player);
    if (got != 39) { printf("P bad %d\n", got); return; }
    p.in_flags = (word)in_flags;
    p.biped_index = 0;
    g_biped.unit.player_index = player ? 0 : NONE;
    g_biped_definition.biped.flags = 0;
    p.stick_surface_index = NONE;
    p.support_surface_index = NONE;
    biped_update_physics(&p);
    printf("P %u %ld %ld %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n", (unsigned)p.out_flags, p.support_surface_index, p.stick_surface_index,
           p.new_position.x, p.new_position.y, p.new_position.z, p.new_velocity.i, p.new_velocity.j, p.new_velocity.k, p.landing_velocity, p.collision_velocity,
           p.ground_plane.n.i, p.ground_plane.n.j, p.ground_plane.n.k, p.ground_plane.d);
}
