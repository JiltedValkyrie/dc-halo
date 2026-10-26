/* Vehicle weapons: see vehweapon.h for the OpenCE trace and the Dreamcast departures. */
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "vehweapon.h"
#include "aim_line.h"

#define PI_F 3.14159265f
#define TWO_PI_F 6.28318531f

static float wrap_pi(float a) {
    while (a > PI_F) a -= TWO_PI_F;
    while (a < -PI_F) a += TWO_PI_F;
    return a;
}

/* world <- model: the columns of r are forward, left, up */
static shz_vec3_t to_world(const vehweapon_frame_t *f, const float v[3]) {
    const float *r = f->r;
    return shz_vec3_init(r[0] * v[0] + r[1] * v[1] + r[2] * v[2], r[3] * v[0] + r[4] * v[1] + r[5] * v[2], r[6] * v[0] + r[7] * v[1] + r[8] * v[2]);
}

static shz_vec3_t to_local(const vehweapon_frame_t *f, const float v[3]) {
    const float *r = f->r;
    return shz_vec3_init(r[0] * v[0] + r[3] * v[1] + r[6] * v[2], r[1] * v[0] + r[4] * v[1] + r[7] * v[2], r[2] * v[0] + r[5] * v[1] + r[8] * v[2]);
}

/* shz_atan2f is a fast approximation (host measured 0.010 rad worst): the aim goes vector -> angles -> vector every tick, so one Newton step on
 * the angle (tan(d) ~ d for the residual between (x, y) and the angle's direction, via shz_sincosf) brings it to float precision. */
static float atan2_refined(float y, float x) {
    float a = shz_atan2f(y, x);
    shz_sincos_t t = shz_sincosf(a);
    float along = x * t.cos + y * t.sin;
    return along > 1.0e-12f ? a + (y * t.cos - x * t.sin) / along : a;
}

/* euler_angles2d_from_vector3d: yaw about up from forward toward left, pitch up from the horizontal */
static void angles_of(shz_vec3_t l, float *yaw, float *pitch) {
    *yaw = atan2_refined(l.y, l.x);
    *pitch = atan2_refined(l.z, shz_sqrtf(l.x * l.x + l.y * l.y));
}

static shz_vec3_t vector_of(float yaw, float pitch) {   /* vector3d_from_euler_angles2d */
    shz_sincos_t y = shz_sincosf(yaw), p = shz_sincosf(pitch);
    return shz_vec3_init(y.cos * p.cos, y.sin * p.cos, p.sin);
}

static int screen(const wpn_mount_t *m) { return m && (m->flags & WPN_MOUNT_AIM_SCREEN); }
static int yaw_wraps(const wpn_mount_t *m) { return (m->yaw_hi - m->yaw_lo) - TWO_PI_F > -1.0e-4f; }   /* units.c:9745 */

void vehweapon_local_angles(const vehweapon_frame_t *f, const float v[3], float *yaw, float *pitch) { angles_of(to_local(f, v), yaw, pitch); }

void vehweapon_clip(const wpn_mount_t *m, const vehweapon_frame_t *f, const float in[3], float out[3]) {
    if (!screen(m)) { memcpy(out, in, 12); return; }
    float yaw, pitch;
    angles_of(to_local(f, in), &yaw, &pitch);
    if (!yaw_wraps(m)) yaw = shz_clampf(yaw, m->yaw_lo, m->yaw_hi);
    pitch = shz_clampf(pitch, m->pitch_lo, m->pitch_hi);
    shz_vec3_t l = vector_of(yaw, pitch);
    float lv[3] = { l.x, l.y, l.z };
    shz_vec3_t w = to_world(f, lv);
    out[0] = w.x; out[1] = w.y; out[2] = w.z;
}

void vehweapon_reset(vehweapon_t *w, uint32_t serial, unsigned kind, const float forward[3]) {
    memset(w, 0, sizeof(*w));
    w->serial = serial;
    w->seed = 0x2545F491u ^ serial;
    const wpn_def_t *d = weapon_def_any(kind);
    w->kind = d && kind >= WPN_TYPES ? (uint16_t)kind : 0xFFFFu;
    if (forward) memcpy(w->aim, forward, 12); else w->aim[0] = 1.0f;
    if (w->kind == 0xFFFFu) return;
    if (d->rounds_loaded_maximum > 0) {   /* weapons.c weapon_new: the magazine starts loaded (rounds total initial, at most the magazine) */
        int loaded = d->rounds_total_initial < d->rounds_loaded_maximum ? d->rounds_total_initial : d->rounds_loaded_maximum;
        w->rounds = (int16_t)(loaded > 0 ? loaded : d->rounds_loaded_maximum);
        w->mag_state = VEHWEAPON_MAG_IDLE;
    }
    w->idle[0] = w->idle[1] = 127;   /* weapons.c:875 weapon_new */
}

/* One axis of unit_euler_aiming_update's acceleration plan: approach `target` with |velocity| <= vmax and |change of velocity| <= accel per tick,
 * braking so that the axis stops on the target (v <= sqrt(2 a d)). */
static float approach(float current, float target, float *velocity, float vmax, float accel) {
    float err = target - current;
    if (accel <= 0.0f) {   /* no acceleration limit: the velocity limit alone */
        float step = vmax > 0.0f ? shz_clampf(err, -vmax, vmax) : err;
        *velocity = step;
        return current + step;
    }
    float d = shz_fabsf(err), brake = shz_sqrtf(2.0f * accel * d);
    float want = err >= 0.0f ? brake : -brake;
    if (vmax > 0.0f) want = shz_clampf(want, -vmax, vmax);
    float v = *velocity + shz_clampf(want - *velocity, -accel, accel);
    float next = current + v;
    if ((err >= 0.0f && next >= target) || (err < 0.0f && next <= target)) { *velocity = 0.0f; return target; }   /* arrived: no overshoot */
    *velocity = v;
    return next;
}

void vehweapon_aim(vehweapon_t *w, const wpn_mount_t *m, const vehweapon_frame_t *f, const float desired[3]) {
    if (!m || !desired) return;
    float l2 = desired[0] * desired[0] + desired[1] * desired[1] + desired[2] * desired[2];
    if (l2 < 1.0e-12f) return;
    if (m->flags & WPN_MOUNT_NO_AIMING) return;
    float yaw, pitch, want_yaw, want_pitch;
    angles_of(to_local(f, w->aim), &yaw, &pitch);
    angles_of(to_local(f, desired), &want_yaw, &want_pitch);
    if (screen(m)) {   /* units.c:9745-9780: the desired angles inside the bounds (a wrapping yaw keeps its value) */
        if (!yaw_wraps(m)) want_yaw = shz_clampf(want_yaw, m->yaw_lo, m->yaw_hi);
        want_pitch = shz_clampf(want_pitch, m->pitch_lo, m->pitch_hi);
    }
    if (m->aim_velocity == 0.0f && m->aim_accel == 0.0f) {   /* units.c:5840: aiming = desired, clipped */
        yaw = want_yaw; pitch = want_pitch; w->aim_vel[0] = w->aim_vel[1] = 0.0f;
    } else {
        float target = (screen(m) && !yaw_wraps(m)) ? want_yaw : yaw + wrap_pi(want_yaw - yaw);   /* bounded yaw never goes the short way round through the gap */
        yaw = approach(yaw, target, &w->aim_vel[0], m->aim_velocity, m->aim_accel);
        pitch = approach(pitch, want_pitch, &w->aim_vel[1], m->aim_velocity, m->aim_accel);
        yaw = wrap_pi(yaw);
    }
    shz_vec3_t lv = vector_of(yaw, pitch);
    float lf[3] = { lv.x, lv.y, lv.z };
    shz_vec3_t v = to_world(f, lf);
    w->aim[0] = v.x; w->aim[1] = v.y; w->aim[2] = v.z;
}

static float random_unit(vehweapon_t *w) {   /* xorshift32, as weapon.c */
    uint32_t x = w->seed ? w->seed : 1u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    w->seed = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

static void marker_world(const wpn_mount_t *m, const vehweapon_frame_t *f, int trigger, int k, float pos[3], float fwd[3]) {
    const float *mk = m->marker[trigger][k];
    float posed[6];
    if (f->posed_ok[trigger]) {   /* 9c AIM: the marker on its posed node (model frame), then to the world */
        const float *q = f->posed[trigger];
        for (int r = 0; r < 3; r++) {
            const shz_vec3_t row = shz_vec3_init(q[r * 4], q[r * 4 + 1], q[r * 4 + 2]);
            posed[r] = shz_vec3_dot(row, shz_vec3_init(mk[0], mk[1], mk[2])) + q[r * 4 + 3];
            posed[3 + r] = shz_vec3_dot(row, shz_vec3_init(mk[3], mk[4], mk[5]));
        }
        mk = posed;
    }
    shz_vec3_t p = to_world(f, mk), d = to_world(f, mk + 3);
    pos[0] = f->origin[0] + p.x; pos[1] = f->origin[1] + p.y; pos[2] = f->origin[2] + p.z;
    fwd[0] = d.x; fwd[1] = d.y; fwd[2] = d.z;
}

int vehweapon_projectile_aim(unsigned kind, int trigger, const float origin[3], const float target[3], float gravity_scale, float out[3]) {
    const shz_vec3_t delta = shz_vec3_sub(shz_vec3_init(target[0], target[1], target[2]), shz_vec3_init(origin[0], origin[1], origin[2]));
    const wpn_trigger_def_t *t = weapon_trigger_any(kind, trigger);
    const wpn_projectile_def_t *pd = t && t->projectile_def != WPN_NO_PROJECTILE ? weapon_projectile(t->projectile_def) : NULL;
    const float acceleration = pd ? pd->grav_per_tick2 * (gravity_scale > 0.0f ? gravity_scale : 1.0f) : 0.0f;   /* global_gravity x air gravity scale (:1863) */
    const float c = shz_vec3_magnitude_sqr(delta);
    int result = 1;
    shz_vec3_t aim = delta;
    if (pd && (pd->flags & 2u) && acceleration > 0.0f && c > 1.0e-12f) {   /* :2083-2084 the ballistic aim flag and an air gravity scale above 0 */
        const float a = acceleration * acceleration * 0.25f, b = -shz_sqrtf(4.0f * a * c);
        const float t_max = shz_sqrtf(-b / (2.0f * a));
        const float height = acceleration * delta.z;
        const float v_min = height - b < 0.0f ? 0.0f : shz_sqrtf(height - b);
        const float v = pd->v0;                          /* no ballistic fraction, no forced velocity: v_desired = v_max (:796-799) */
        float ticks = t_max;
        int solution = 0;
        if (v >= v_min) {
            const float bd = height - v * v, disc = bd * bd - 4.0f * a * c;
            if (bd < 0.0f && disc >= 0.0f) {
                const float t2 = (-shz_sqrtf(disc) - bd) / (2.0f * a);   /* lob FALSE: the low arc (:838-840) */
                if (t2 > 0.0f) { ticks = shz_sqrtf(t2); solution = 1; }
            }
        }
        if (!solution) { result = 0; ticks = t_max; }    /* :847-852 */
        const float inv_t = shz_invf(ticks);
        aim = shz_vec3_init(delta.x * inv_t, delta.y * inv_t, delta.z * inv_t + ticks * acceleration * 0.5f);   /* :854-857 */
    }
    const float l2 = shz_vec3_magnitude_sqr(aim);
    if (!(l2 > 1.0e-12f)) { out[0] = 0.0f; out[1] = 0.0f; out[2] = 1.0f; return 0; }   /* :864-866 global_up3d */
    aim = shz_vec3_scale(aim, shz_inv_sqrtf(l2));
    out[0] = aim.x; out[1] = aim.y; out[2] = aim.z;
    return result;
}

/* ai/actor_combat.c:1145-1181: a burst vector more than 30 degrees off the weapon vector is the weapon vector turned 30 degrees toward it (rotate_vector_about_axis about
 * weapon x vector, sine 0.5, cosine 0.866: the axis is normal to the weapon vector, so the turn is wv cos + (axis x wv) sin) */
#define VEHWEAPON_AI_CONE_COS 0.8660254f   /* GRENADE_AIMING_ANGLE_COSINE (actor_combat.c:233) */
#define VEHWEAPON_AI_CONE_SIN 0.5f
static void ai_direction(const vehweapon_t *w, const wpn_mount_t *m, const vehweapon_frame_t *f, int trigger, const float origin[3], float out[3]) {
    float v[3], wvf[3];
    vehweapon_projectile_aim(w->kind, trigger, origin, f->ai_target, f->gravity_scale, v);
    if (m->flags & WPN_MOUNT_CANNOT_ROTATE) { wvf[0] = f->r[0]; wvf[1] = f->r[3]; wvf[2] = f->r[6]; }   /* :418-428 the vehicle's forward */
    else vehweapon_clip(m, f, w->aim, wvf);                                                             /* :432-434 the clipped aiming vector */
    shz_vec3_t wv = shz_vec3_init(wvf[0], wvf[1], wvf[2]), vec = shz_vec3_init(v[0], v[1], v[2]);
    const float wl2 = shz_vec3_magnitude_sqr(wv);
    if (wl2 > 1.0e-12f) {
        wv = shz_vec3_scale(wv, shz_inv_sqrtf(wl2));
        if (shz_vec3_dot(wv, vec) < VEHWEAPON_AI_CONE_COS) {
            shz_vec3_t axis = shz_vec3_cross(wv, vec);
            float al2 = shz_vec3_magnitude_sqr(axis);
            if (!(al2 > 1.0e-12f)) {                                                               /* :1157-1163 perpendicular3d */
                axis = shz_vec3_cross(wv, shz_fabsf(wv.z) < 0.9f ? shz_vec3_init(0.0f, 0.0f, 1.0f) : shz_vec3_init(1.0f, 0.0f, 0.0f));
                al2 = shz_vec3_magnitude_sqr(axis);
            }
            vec = wv;
            if (al2 > 1.0e-12f) {
                axis = shz_vec3_scale(axis, shz_inv_sqrtf(al2));
                vec = shz_vec3_add(shz_vec3_scale(wv, VEHWEAPON_AI_CONE_COS), shz_vec3_scale(shz_vec3_cross(axis, wv), VEHWEAPON_AI_CONE_SIN));
            }
        }
    }
    out[0] = vec.x; out[1] = vec.y; out[2] = vec.z;
}

static void direction(const vehweapon_t *w, const wpn_mount_t *m, const vehweapon_frame_t *f, int trigger, const float origin[3], const float marker_fwd[3], float out[3]) {
    if (f->ai) ai_direction(w, m, f, trigger, origin, out);                  /* actor_aim_projectile (weapons.c:2477) */
    else if (f->posed_ok[trigger & 1]) memcpy(out, marker_fwd, 12);         /* weapons.c:2440-2445: the posed barrel's forward */
    else if (screen(m)) vehweapon_clip(m, f, w->aim, out);                  /* no posed barrel: the clipped aim stands for it */
    else memcpy(out, marker_fwd, 12);                                        /* no aiming screen: the gun does not move (the Banshee) */
    const shz_vec3_t d = shz_vec3_init(out[0], out[1], out[2]);
    const float l2 = shz_vec3_magnitude_sqr(d);
    if (l2 < 1.0e-12f) { out[0] = f->r[0]; out[1] = f->r[3]; out[2] = f->r[6]; return; }
    const shz_vec3_t n = shz_vec3_scale(d, shz_inv_sqrtf(l2));
    out[0] = n.x; out[1] = n.y; out[2] = n.z;
    /* weapons.c:2476 -> aim_assist.c:542 player_aim_projectile: the gunner is a player, the barrel's direction bends toward what is under the reticle */
    if (!f->ai && f->player) {
        vehweapon_player_aim_t *a = f->player;
        if (!a->asked) { a->asked = 1; a->ok = (uint8_t)(a->resolve && a->resolve(a) != 0); }   /* the first round that fires: the level traces the camera ray now */
        if (a->ok) aim_line_converge(origin, out, a->point, a->has_target ? a->target : NULL, a->level, a->deviation, out);
    }
}

void vehweapon_muzzle(const vehweapon_t *w, const wpn_mount_t *m, const vehweapon_frame_t *f, float origin[3], float dir[3]) {
    float fwd[3] = { f->r[0], f->r[3], f->r[6] };
    memcpy(origin, f->origin, 12);
    if (m && m->marker_count[0]) marker_world(m, f, 0, 0, origin, fwd);
    direction(w, m, f, 0, origin, fwd, dir);
}

/* random_vector_in_cone3d around a unit vector: an angle between inner and error, a random roll */
static void cone(vehweapon_t *w, const float dir[3], float inner, float error, float out[3]) {
    shz_vec3_t forward = shz_vec3_init(dir[0], dir[1], dir[2]);
    shz_vec3_t helper = shz_fabsf(dir[2]) < 0.9f ? shz_vec3_init(0, 0, 1) : shz_vec3_init(1, 0, 0);
    shz_vec3_t u = shz_vec3_normalize(shz_vec3_cross(forward, helper)), v = shz_vec3_cross(forward, u);
    float angle = error > inner ? inner + (error - inner) * random_unit(w) : error;
    shz_sincos_t tilt = shz_sincosf(angle), around = shz_sincosf(TWO_PI_F * random_unit(w));
    shz_vec3_t side = shz_vec3_add(shz_vec3_scale(u, around.cos), shz_vec3_scale(v, around.sin));
    shz_vec3_t shot = shz_vec3_add(shz_vec3_scale(forward, tilt.cos), shz_vec3_scale(side, tilt.sin));
    out[0] = shot.x; out[1] = shot.y; out[2] = shot.z;
}

static void ramp(float *value, float per_tick) { *value = shz_clampf(*value + per_tick, 0.0f, 1.0f); }

int vehweapon_tick(vehweapon_t *w, const wpn_mount_t *m, const vehweapon_frame_t *f, unsigned held, float error_override,
                   vehweapon_shot_t *out, int max) {
    const wpn_def_t *d = w->kind != 0xFFFFu ? weapon_def_any(w->kind) : NULL;
    if (!d || !m) return 0;
    int made = 0;
    /* weapons.c:3067-3110 heat: falls every tick; overheated until it is below the recovery threshold */
    if (w->heat > 0.0f) {
        if (d->heat_overheated > 0.0f && w->heat >= d->heat_overheated) w->overheated = 1;
        w->heat -= d->heat_loss_per_second * (1.0f / 30.0f);
        if (w->heat < 0.0f) w->heat = 0.0f;
        if (w->overheated && w->heat < d->heat_recovery) w->overheated = 0;
    }
    /* the magazine (weapons.c:3195-3215): a chamber runs down; an empty magazine reloads at once (no first person reload animation: 0 ticks,
     * :1735; the reserve of a vehicle weapon is never spent, :1546) and is unchambered, which starts the chamber */
    if (w->mag_state == VEHWEAPON_MAG_CHAMBERING) {
        if (w->mag_timer > 0) w->mag_timer--;
        if (w->mag_timer == 0) w->mag_state = VEHWEAPON_MAG_IDLE;
    }
    if (w->mag_state == VEHWEAPON_MAG_IDLE && d->rounds_loaded_maximum > 0 && w->rounds <= 0) {
        int per = d->rounds_reloaded > 0 ? d->rounds_reloaded : d->rounds_loaded_maximum;
        w->rounds = (int16_t)(per < d->rounds_loaded_maximum ? per : d->rounds_loaded_maximum);
        w->mag_state = d->chamber_ticks ? VEHWEAPON_MAG_CHAMBERING : VEHWEAPON_MAG_IDLE;
        w->mag_timer = d->chamber_ticks;
    }
    for (unsigned ti = 0; ti < VEHWEAPON_TRIGGERS && ti < d->trigger_count; ti++) {
        const wpn_trigger_def_t *t = weapon_trigger_any(w->kind, ti);
        if (!t) continue;
        int down = (held >> ti) & 1u;
        ramp(&w->rate[ti], down ? t->rof_accel : -t->rof_decel);   /* weapons.c:3425 the ramps while the trigger is held */
        ramp(&w->error[ti], down ? t->error_accel : -t->error_decel);
        /* weapons.c:3291-3299: a trigger that is down and may fire again begins firing, else its idle ticks count up (to 127) */
        float rof = t->rof_initial + (t->rof_final - t->rof_initial) * w->rate[ti];
        float required = rof > 0.0001f ? 30.0f / rof : 0.0f;   /* weapon_trigger_can_fire_again: ticks_since_fire + 1 >= required */
        int magazine = t->magazine >= 0 && d->rounds_loaded_maximum > 0;
        int per_shot = t->rounds_per_shot > 0 ? t->rounds_per_shot : 0;
        int can = down && !w->overheated && (float)w->idle[ti] + 1.0f >= required &&
                  (!magazine || (w->mag_state == VEHWEAPON_MAG_IDLE && (w->rounds >= per_shot || (t->flags & WPN_TRIGGER_PARTIAL_AMMUNITION))));
        if (!can) { if (w->idle[ti] < 127) w->idle[ti]++; continue; }
        if (magazine) {
            w->rounds = (int16_t)(w->rounds - per_shot);
            if (w->rounds <= 0) w->rounds = 0;
            else if (d->magazine_flags & 2u) { w->mag_state = d->chamber_ticks ? VEHWEAPON_MAG_CHAMBERING : VEHWEAPON_MAG_IDLE; w->mag_timer = d->chamber_ticks; }   /* :2640 */
        }
        w->idle[ti] = 0;
        w->heat += t->heat_per_round;   /* :2779; a weapon that belongs to no player stops at the overheated threshold (:2784) */
        if (d->heat_overheated > 0.0f && w->heat > d->heat_overheated) w->heat = d->heat_overheated;
        if (w->heat > 1.0f) w->heat = 1.0f;
        /* trigger_create_projectiles: every marker with `uses weapon origin` (flag 5), else the first; none: the vehicle's origin */
        int markers = m->marker_count[ti];
        if (markers <= 0) markers = 1;
        if (!(t->flags & (1u << 5))) markers = 1;
        float error = error_override >= 0.0f ? error_override : t->error_lo + (t->error_hi - t->error_lo) * w->error[ti];
        int per = t->projectiles_per_shot > 0 ? t->projectiles_per_shot : 1;
        if (per > 4) per = 4;
        for (int k = 0; k < markers; k++) {
            float origin[3], fwd[3] = { f->r[0], f->r[3], f->r[6] }, dir[3];
            memcpy(origin, f->origin, 12);
            if (m->marker_count[ti]) marker_world(m, f, (int)ti, k, origin, fwd);
            direction(w, m, f, (int)ti, origin, fwd, dir);
            for (int p = 0; p < per && made < max; p++) {
                vehweapon_shot_t *s = &out[made++];
                memcpy(s->origin, origin, 12);
                cone(w, dir, t->error_inner, error, s->dir);
                s->projectile_def = t->projectile_def;
                s->trigger = (uint8_t)ti;
                s->hitscan = t->hitscan;
                s->fire_sound = (k == 0 && p == 0) ? t->effects[0].fire_sound : WPN_NONE;
            }
        }
    }
    w->held_last = (uint8_t)held;
    return made;
}
