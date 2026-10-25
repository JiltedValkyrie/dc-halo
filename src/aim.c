/* OpenCE aim assist, look curve, zoom. See aim.h for the source trace. */
#include <math.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "aim.h"

#define PI_F 3.14159265f
#define MAX_CANDIDATES 32

/* aim_assist.c:430 game_team_is_enemy(the weapon holder's team, the object's team): the player's team is GP_HUMAN in the port. The allegiance table gameplay.c
 * reads (gameplay_factions_hostile): Covenant, Flood and sentinel are enemies of the player until a script allies them (ai_allegiance), so an allied sentinel
 * draws no aim assist. */
static int hostile_to_player(const gameplay_t *g, unsigned faction) {
    return gameplay_factions_hostile(g, faction, GP_HUMAN);
}

static float rd_f(const uint8_t *b, uint32_t off) { float v; memcpy(&v, b + off, 4); return v; }
static uint32_t rd_u(const uint8_t *b, uint32_t off) { uint32_t v; memcpy(&v, b + off, 4); return v; }
static int rd_s(const uint8_t *b, uint32_t off) { int16_t v; memcpy(&v, b + off, 2); return v; }

int aim_weapon_from_tag(const uint8_t *b, uint32_t size, aim_weapon_t *out) {   /* weapon_definition offsets: weapon_definitions.h, halotags schema */
    if (!b || size < 0x3f8) return 0;
    out->only_zoomed = (rd_u(b, 0x308) >> 5) & 1;   /* _weapon_aim_assists_only_when_zoomed_bit */
    out->zoom_levels = rd_s(b, 0x3da);
    out->zoom_min = rd_f(b, 0x3dc);
    out->zoom_max = rd_f(b, 0x3e0);
    out->autoaim_angle = rd_f(b, 0x3e4);
    out->autoaim_distance = rd_f(b, 0x3e8);
    out->magnetism_angle = rd_f(b, 0x3ec);
    out->magnetism_distance = rd_f(b, 0x3f0);
    out->deviation_angle = rd_f(b, 0x3f4);
    return 1;
}

int aim_control_from_tag(const uint8_t *b, uint32_t size, aim_control_t *out) {   /* game_globals.h:213, globals block at 0x110 */
    if (!b || size < 0x120) return 0;
    uint32_t count = rd_u(b, 0x110), off = rd_u(b, 0x114);
    if (!count || !off || off + 0x80 > size) return 0;
    const uint8_t *c = b + off;
    out->magnetism_friction = rd_f(c, 0x00);
    out->magnetism_adhesion = rd_f(c, 0x04);
    out->inconsequential_scale = rd_f(c, 0x08);
    out->look_acceleration_time = rd_f(c, 0x40);
    out->look_acceleration_scale = rd_f(c, 0x44);
    out->look_peg_threshold = rd_f(c, 0x48);
    out->pitch_rate = rd_f(c, 0x4c);
    out->yaw_rate = rd_f(c, 0x50);
    out->autolevel_scale = rd_f(c, 0x54);
    out->autolevel_ticks = rd_s(c, 0x6e);
    uint32_t n = rd_u(c, 0x74), fo = rd_u(c, 0x78);
    out->look_count = 0;
    if (n >= 2 && n <= AIM_LOOK_POINTS && fo && fo + n * 4 <= size) {
        for (uint32_t i = 0; i < n; i++) out->look[i] = rd_f(b, fo + i * 4);
        out->look_count = (int)n;
    }
    return out->look_count >= 2;
}

float aim_zoom_magnification(const aim_weapon_t *w, int zoom_level) {   /* weapons.c:1218 */
    if (zoom_level < 0 || zoom_level >= w->zoom_levels) return 1.0f;
    float fraction = w->zoom_levels > 1 ? (float)zoom_level / (float)(w->zoom_levels - 1) : 0.0f;
    float lo = w->zoom_min > 0.0f ? w->zoom_min : 1.0f, hi = w->zoom_max > 0.0f ? w->zoom_max : 1.0f;
    /* The last answer is kept: this runs every frame for the same weapon and level, and SH4ZAM's shz_powf is a bit-trick approximation
     * (5-10% error), not a stand-in for a zoom factor, so the exact powf stays and is only called when the inputs change. */
    static float memo_lo, memo_hi, memo_fraction, memo_value;
    if (lo != memo_lo || hi != memo_hi || fraction != memo_fraction || memo_lo == 0.0f) {
        memo_value = powf(hi / lo, fraction) * lo;
        memo_lo = lo; memo_hi = hi; memo_fraction = fraction;
    }
    return memo_value;
}

int aim_zoom_rotate(const aim_weapon_t *w, int zoom_level, int reloading) {   /* weapons.c:1200 */
    if (reloading) return zoom_level;
    if (zoom_level >= 0 && zoom_level < w->zoom_levels - 1) return zoom_level + 1;
    return zoom_level == w->zoom_levels - 1 ? -1 : 0;
}

float aim_field_of_view(const aim_weapon_t *w, float fov, int zoom_level) {   /* weapons.c:1241 */
    float magnification = aim_zoom_magnification(w, zoom_level);
    if (magnification != 1.0f) {
        float zoomed = fov / magnification;
        if (zoomed > PI_F / 100.0f && zoomed < PI_F - PI_F / 100.0f) return zoomed;
    }
    return fov;
}

int aim_parameters(const aim_weapon_t *w, int zoom_level, aim_params_t *out) {   /* aim_assist.c:170 */
    if (!w || (zoom_level < 0 && w->only_zoomed)) return 0;
    float magnification = aim_zoom_magnification(w, zoom_level), inverse = 1.0f / magnification;
    out->autoaim_angle = w->autoaim_angle * inverse;
    out->autoaim_distance = w->autoaim_distance * magnification;
    out->magnetism_angle = w->magnetism_angle * inverse;
    out->magnetism_distance = w->magnetism_distance * magnification;
    out->deviation_angle = (w->deviation_angle > w->autoaim_angle ? w->deviation_angle : w->autoaim_angle) * inverse;
    return 1;
}

float aim_attenuation(float variable, float maximum) {   /* aim_assist.c:142 */
    float half = maximum * 0.5f;
    if (variable >= maximum) return 0.0f;
    if (variable <= half) return 1.0f;
    return (maximum - variable) / (maximum - half);
}

float aim_composite_attenuation(float distance, float maximum_distance, float angle, float maximum_angle) {
    return aim_attenuation(distance, maximum_distance) * aim_attenuation(angle, maximum_angle);
}

static shz_vec3_t v3(const float p[3]) { return shz_vec3_init(p[0], p[1], p[2]); }
static void put(float out[3], shz_vec3_t v) { out[0] = v.x; out[1] = v.y; out[2] = v.z; }

/* object_compute_autoaim_target: closest point of the body axis to the aim line, pulled toward the line by at most the body width.
 * The axis is the actor capsule: pelvis at 30% of its height to the head at 85%, width its radius. */
static void autoaim_point(const gameplay_actor_t *a, shz_vec3_t position, shz_vec3_t dir, float out[3]) {
    shz_vec3_t base = shz_vec3_init(a->pos[0], a->pos[1], a->pos[2] + gameplay_actor_pill_height(a) * 0.30f);
    shz_vec3_t height = shz_vec3_init(0.0f, 0.0f, gameplay_actor_pill_height(a) * 0.55f);
    float width = a->autoaim_width;
    shz_vec3_t normal = shz_vec3_cross(height, dir);
    float nn = shz_vec3_dot(normal, normal);
    shz_vec3_t target = base;
    if (nn > 0.0f) {
        shz_vec3_t offset = shz_vec3_sub(position, base);
        shz_vec3_t cross = shz_vec3_cross(offset, dir);
        float t = shz_vec3_dot(cross, normal) / nn;
        t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
        target = shz_vec3_add(base, shz_vec3_scale(height, t));
    }
    shz_vec3_t offset = shz_vec3_sub(target, position);
    float projection = -shz_vec3_dot(offset, dir);
    shz_vec3_t perpendicular = shz_vec3_add(shz_vec3_scale(dir, projection), offset);
    float m2 = shz_vec3_dot(perpendicular, perpendicular);
    if (m2 > width * width && m2 > 0.0f) perpendicular = shz_vec3_scale(perpendicular, width * shz_inv_sqrtf(m2));   /* limit3d */
    put(out, shz_vec3_sub(target, perpendicular));
}

/* Angle between unit vectors. shz_acosf is NaN at +-1 and coarse near 1, atan2 of |cross| and dot is exact everywhere. */
static float angle_between(shz_vec3_t a, shz_vec3_t b) {
    shz_vec3_t c = shz_vec3_cross(a, b);
    float s2 = shz_vec3_dot(c, c);
    float s = s2 > 0.0f ? s2 * shz_inv_sqrtf(s2) : 0.0f;
    return shz_atan2f(s, shz_vec3_dot(a, b));
}

static int clear_line(const gameplay_world_t *world, const float a[3], const float b[3]) {   /* aim_assist_clear_line_of_sight :227 */
    if (!world || !world->trace) return 1;
    return world->trace(world->user, a, b, 0.0f) >= 0.999f;
}

int aim_find_c(const gameplay_t *g, const aim_control_t *c, const aim_params_t *p, const float eye[3], const float dir[3],
               const gameplay_world_t *world, aim_target_t *out) {
    float distance = p->autoaim_distance > p->magnetism_distance ? p->autoaim_distance : p->magnetism_distance;
    float angle = p->autoaim_angle > p->magnetism_angle ? p->autoaim_angle : p->magnetism_angle;
    if (distance <= 0.0f || angle <= 0.0f) return 0;
    shz_vec3_t position = v3(eye), direction = v3(dir);
    aim_target_t list[MAX_CANDIDATES];
    int count = 0;
    for (int i = 0; i < GP_MAX_ACTORS && count < MAX_CANDIDATES; i++) {
        const gameplay_actor_t *a = &g->actors[i];
        /* aim_assist :421-431. Every gameplay actor is a biped (_object_mask_biped includes hunters, so none is skipped), is never
         * invisible, and carries no active camouflage state (none of a10's hostile units uses it), so those tests have nothing to read. */
        if (!a->occupied || a->state == GP_DEAD || !hostile_to_player(g, a->faction) || (a->aim_flags & GP_AIM_IGNORED)) continue;
        aim_target_t t;
        memset(&t, 0, sizeof(t));
        t.actor = i;
        memcpy(t.actor_pos, a->pos, sizeof(t.actor_pos));
        autoaim_point(a, position, direction, t.position);
        shz_vec3_t vector = shz_vec3_sub(v3(t.position), position);
        put(t.vector, vector);
        float d2 = shz_vec3_dot(vector, vector);
        if (d2 <= 0.0f) continue;
        float inv = shz_inv_sqrtf(d2);
        t.distance = d2 * inv;
        t.angle = angle_between(direction, shz_vec3_scale(vector, inv));
        t.autoaim = aim_composite_attenuation(t.distance, p->autoaim_distance, t.angle, p->autoaim_angle);
        t.magnetism = aim_composite_attenuation(t.distance, p->magnetism_distance, t.angle, p->magnetism_angle);
        if (t.magnetism > 0.0f && c && (a->aim_flags & GP_AIM_INCONSEQUENTIAL)) t.magnetism *= c->inconsequential_scale;   /* :359-363 */
        if (t.autoaim > 0.0f || t.magnetism > 0.0f) list[count++] = t;
    }
    while (count > 0) {   /* compare_targets order, best first, until one has a clear line of sight */
        int best = 0;
        for (int i = 1; i < count; i++) {
            const aim_target_t *a = &list[i], *b = &list[best];
            int better = a->autoaim != b->autoaim ? a->autoaim > b->autoaim
                       : a->magnetism != b->magnetism ? a->magnetism > b->magnetism
                       : a->distance != b->distance ? a->distance < b->distance
                       : a->angle != b->angle ? a->angle < b->angle : a->actor < b->actor;
            if (better) best = i;
        }
        if (clear_line(world, eye, list[best].position)) { *out = list[best]; return 1; }
        list[best] = list[--count];
    }
    return 0;
}

int aim_find(const gameplay_t *g, const aim_params_t *p, const float eye[3], const float dir[3], const gameplay_world_t *world,
             aim_target_t *out) {
    return aim_find_c(g, NULL, p, eye, dir, world, out);
}

void aim_projectile(const aim_params_t *p, const aim_target_t *target, const float origin[3], const float dir[3],
                    const float collision_point[3], float out[3]) {   /* aim_assist.c:542 */
    shz_vec3_t direction = v3(dir);
    shz_vec3_t target_dir = direction;
    float level = 0.0f;
    if (target) {
        shz_vec3_t d = shz_vec3_sub(v3(target->position), v3(origin));
        float m2 = shz_vec3_dot(d, d);
        if (m2 > 0.0f) { target_dir = shz_vec3_scale(d, shz_inv_sqrtf(m2)); level = target->autoaim; }
    }
    shz_vec3_t collision_dir = direction;
    {
        shz_vec3_t d = shz_vec3_sub(v3(collision_point), v3(origin));
        float m2 = shz_vec3_dot(d, d);
        if (m2 > 0.0f) collision_dir = shz_vec3_scale(d, shz_inv_sqrtf(m2));
    }
    shz_vec3_t desired = shz_vec3_add(shz_vec3_scale(target_dir, level), shz_vec3_scale(collision_dir, 1.0f - level));
    float m2 = shz_vec3_dot(desired, desired);
    desired = m2 > 0.0f ? shz_vec3_scale(desired, shz_inv_sqrtf(m2)) : direction;
    /* pin_normal_to_cone3d(desired, dir, sin dev, cos dev) */
    shz_sincos_t dev = shz_sincosf(p->deviation_angle);
    float sn = dev.sin, cs = dev.cos;
    if (shz_vec3_dot(desired, direction) >= cs) { put(out, desired); return; }
    shz_vec3_t axis = shz_vec3_cross(direction, desired);
    float a2 = shz_vec3_dot(axis, axis);
    if (a2 <= 0.0f) {   /* straight behind: any perpendicular */
        axis = fabsf(dir[0]) < 0.9f ? shz_vec3_cross(direction, shz_vec3_init(1, 0, 0)) : shz_vec3_cross(direction, shz_vec3_init(0, 1, 0));
        a2 = shz_vec3_dot(axis, axis);
    }
    axis = shz_vec3_scale(axis, shz_inv_sqrtf(a2));
    /* rotate dir about axis by the deviation angle: dir cos + (axis x dir) sin (axis is perpendicular to dir) */
    put(out, shz_vec3_add(shz_vec3_scale(direction, cs), shz_vec3_scale(shz_vec3_cross(axis, direction), sn)));
}

int numeric_counter(int limit, float value, int digit, int frames) {
    if (frames <= 0) return 0;
    int counter = (int)floorf((float)limit * value + 0.5f);
    counter = counter < 0 ? 0 : counter > limit ? limit : counter;
    for (int i = 0; i < digit; i++) counter /= frames;
    return counter % frames;
}

float aim_look_function(const aim_control_t *c, float input) {   /* player_control.c:567 */
    int count = c->look_count;
    if (count < 2) return input;
    int negate = input < 0.0f;
    float x = fabsf(input) * (float)(count - 1);
    x = x < 0.0f ? 0.0f : x > (float)(count - 1) ? (float)(count - 1) : x;
    int lo = (int)x;
    lo = lo < 0 ? 0 : lo > count - 1 ? count - 1 : lo;
    int hi = lo + 1 < count - 1 ? lo + 1 : count - 1;
    float result = (c->look[hi] - c->look[lo]) * (x - (float)lo) + c->look[lo];
    return negate ? -result : result;
}

float aim_look_rate(const aim_control_t *c, int axis, float input, float *accel_time, float dt) {   /* player_control.c:1192, 1256 */
    float rate = (axis == 0 ? c->yaw_rate : c->pitch_rate) * (PI_F / 180.0f) * (1.0f / 30.0f);
    float delta = aim_look_function(c, input) * rate;
    if (axis == 0 && accel_time) {
        if (fabsf(input) >= c->look_peg_threshold) {
            float t = c->look_acceleration_time > 0.0f ? *accel_time / c->look_acceleration_time : 1.0f;
            t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
            delta *= (c->look_acceleration_scale - 1.0f) * t + 1.0f;
            *accel_time += dt;
        } else {
            *accel_time = 0.0f;
        }
    }
    return delta;
}

float aim_pitch_input(float held) {
    float v = 0.3f + 1.4f * held;
    return v > 1.0f ? 1.0f : v;
}

void aim_tracker_reset(aim_tracker_t *t) { memset(t, 0, sizeof(*t)); t->actor = -1; }

void aim_magnetism(const aim_control_t *c, aim_tracker_t *t, const aim_target_t *target, const float eye[3], float look[2], float dt) {
    if (!target || target->magnetism <= 0.0f) { t->valid = 0; return; }
    float yaw_v = 0.0f, pitch_v = 0.0f;
    float ticks = dt * 30.0f;
    /* Dreamcast adaptation (OpenCE reads the physics-step velocity, object_get_velocities, and has no frame diff to reject). level.c
     * clamps dt to 0.1, so dt cannot tell a stall or teleport from a frame; the displacement does: a player or actor moving more than
     * 0.25 wu per tick (run is ~0.053) jumped, and the sample counts as first sight. */
    int jumped = 0;
    if (t->valid) {
        shz_vec3_t de = shz_vec3_sub(v3(eye), v3(t->eye)), da = shz_vec3_sub(v3(target->actor_pos), v3(t->target));
        float lim = 0.25f * ticks;
        jumped = shz_vec3_dot(de, de) > lim * lim || shz_vec3_dot(da, da) > lim * lim;
    }
    if (t->valid && !jumped && t->actor == target->actor && ticks > 0.0f) {
        float rel_v[3];   /* local_player_aim_assist :674: the actor's own velocity minus the player's, per tick. The autoaim point
                           * is not tracked: it rides the aim ray, so its motion is the player's own look and would feed back. */
        for (int i = 0; i < 3; i++) rel_v[i] = ((target->actor_pos[i] - t->target[i]) - (eye[i] - t->eye[i])) / ticks;
        const float *rp = target->vector;
        float h2 = rp[0] * rp[0] + rp[1] * rp[1];
        if (h2 > 1.0e-8f) {
            float h = shz_sqrtf_fsrra(h2);
            yaw_v = (rp[0] * rel_v[1] - rp[1] * rel_v[0]) / h2;
            pitch_v = (h * rel_v[2] - rp[2] / h * (rp[0] * rel_v[0] + rp[1] * rel_v[1])) / (rp[2] * rp[2] + h2);
        }
    }
    t->actor = target->actor; t->valid = 1;
    memcpy(t->target, target->actor_pos, sizeof(t->target));
    memcpy(t->eye, eye, sizeof(t->eye));
    float friction = c->magnetism_friction < 0 ? 0 : c->magnetism_friction > 1 ? 1 : c->magnetism_friction;
    float adhesion = c->magnetism_adhesion < 0 ? 0 : c->magnetism_adhesion > 1 ? 1 : c->magnetism_adhesion;
    float input_scale = 1.0f - target->magnetism * friction, magnetism_scale = target->magnetism * adhesion;
    const float six = 6.0f * (PI_F / 180.0f), three = 3.0f * (PI_F / 180.0f);
    yaw_v = yaw_v < -six ? -six : yaw_v > six ? six : yaw_v;
    pitch_v = pitch_v < -three ? -three : pitch_v > three ? three : pitch_v;
    look[0] = yaw_v * magnetism_scale + look[0] * input_scale;
    look[1] = pitch_v * magnetism_scale + look[1] * input_scale;
}

float aim_autolevel(const aim_control_t *c, float *held, float pitch, float forward, int pitch_input, float magnetism, float speed, float dt) {
    if (fabsf(forward) > 0.5f && !pitch_input && magnetism < 0.0001f) {
        *held += dt * 30.0f;
        if (*held > (float)c->autolevel_ticks) {
            float error = fabsf(pitch) * 0.63661975f * dt * 30.0f;
            float f = error * c->autolevel_scale * speed;
            f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
            return pitch - pitch * f;
        }
    } else {
        *held = 0.0f;
    }
    return pitch;
}
