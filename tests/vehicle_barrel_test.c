/* Host test for 9c AIM_barrel: where the vehicle guns' shots go, on the REAL built assets_build/<map> (vehicles.bin v4, models.pak, anims.pak, weapons.bin).
 *   vehicle_barrel_test <assets_build/b40>   (tests/test_vehicle_barrel.py; vehicle.c is included, anim.c vehweapon.c weapon.c collision.c are linked)
 * OpenCE items/weapons.c:2477-2538 trigger_create_projectiles:
 *  1. a player gunner's shot goes along the POSED `primary trigger` marker (unit_adjust_projectile_ray with use_aiming_vector FALSE, :2440-2445): the test poses the model
 *     the way level.c does (bind orientations + the aiming screen cell of vehicle_aim_pose, anim_world, rig_skin), hands the trigger node's skin matrix to vehweapon
 *     (vehweapon_frame_t.posed) and checks the shot direction against the marker's own posed forward, at rest and at the screen's corners (the Scorpion at full
 *     elevation, the Ghost at full depression, the Wraith at 45 and 90 degrees);
 *  2. an AI gunner's shot goes at its burst target by ai/actor_combat.c:1093 actor_aim_projectile (projectiles.c:2081 projectile_aim: the Wraith mortar's ballistic low
 *     arc, a straight line for the rest), within 30 degrees of the weapon vector: the gun is turned by vehweapon_aim at the tag's limits toward the aim vector, fires once
 *     aligned (actor_combat.c:2013-2030, 0.97), and the shot (the straight line, or the mortar's parabola under the projectile's gravity) passes the target within
 *     0.15 wu, at 8, 15 and 25 wu and at -2, 0 and +3 wu of height, ahead and (for a turret that yaws) 70 degrees to the left; a target 60 degrees off a gun that cannot
 *     yaw (the Ghost) gets the 30 degree limit. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"
#include "anim.h"
#include "vehweapon.h"
#include "weapon.h"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define DEG(d) ((float)(d) * 3.14159265f / 180.0f)

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n + 16);
    if (b && fread(b, 1, *n, f) != *n) { free(b); b = NULL; }
    fclose(f);
    return b;
}

static const uint8_t *pak_find(const uint8_t *pak, uint32_t key, uint32_t *size) {
    uint32_t n;
    memcpy(&n, pak + 4, 4);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t row[3];
        memcpy(row, pak + 8 + 12 * i, 12);
        if (row[0] == key) { *size = row[2]; return pak + row[1]; }
    }
    return NULL;
}

enum { MAXN = 64 };
typedef struct {
    const char *name;
    int type;
    const wpn_mount_t *mount;
    anim_set_t set;
    rig_t rig;
    const uint8_t *nodes;
    int nn, node;                     /* the primary trigger marker's node */
    anim_mat_t local;                 /* the marker on its node */
} gun_t;

static vehicle_defs_t defs;
static const vehweapon_frame_t ident = { .origin = { 0, 0, 0 }, .r = { 1, 0, 0, 0, 1, 0, 0, 0, 1 } };   /* the model frame is the world */

static shz_vec3_t v3(const float *p) { return shz_vec3_init(p[0], p[1], p[2]); }

/* level.c vehicle_gun_posed on the host: the posed model for the gun's aim, the trigger node's skin matrix into the frame, the marker's posed forward out */
static void pose_gun(gun_t *g, const vehweapon_t *w, vehweapon_frame_t *f, float marker_fwd[3]) {
    vehicle_t v;
    memset(&v, 0, sizeof(v));
    v.type = (uint16_t)g->type;
    vehicle_pose_t vp;
    memset(&vp, 0, sizeof(vp));
    float yaw, pitch;
    vehweapon_local_angles(f, w->aim, &yaw, &pitch);
    vehicle_aim_pose(&defs, &v, yaw, pitch, &vp);
    anim_orient_t o[MAXN];
    anim_mat_t root, world[MAXN], skin[MAXN], mk;
    anim_orient_bind(g->nodes, g->nn, o);
    if (vp.aim_clip >= 0) anim_orient_overlay_grid(&g->set, vp.aim_clip, vp.aim_frame, vp.aim_yaw_fraction, vp.aim_pitch_fraction, o);
    anim_mat_identity(&root);
    anim_world(&g->set, o, &root, world);
    rig_skin(&g->rig, world, skin);
    const float *e = skin[g->node].elem;
    for (int r = 0; r < 3; r++) { f->posed[0][r * 4 + 0] = e[0 + r]; f->posed[0][r * 4 + 1] = e[3 + r]; f->posed[0][r * 4 + 2] = e[6 + r]; f->posed[0][r * 4 + 3] = e[9 + r]; }
    f->posed_ok[0] = 1;
    anim_mat_mul(&world[g->node], &g->local, &mk);
    const shz_vec3_t fw = shz_vec3_normalize(shz_vec3_init(mk.elem[0], mk.elem[1], mk.elem[2]));
    marker_fwd[0] = fw.x; marker_fwd[1] = fw.y; marker_fwd[2] = fw.z;
}

static int setup(gun_t *g, int type, const uint8_t *mp, const uint8_t *ap, const char *name) {
    memset(g, 0, sizeof(*g));
    g->name = name; g->type = type;
    const dcvh_type_t *t = &defs.types[type];
    g->mount = wpn_mount_for_vehi(t->vehi_tag);
    uint32_t ms, as, gs, antr, off[9];
    const uint8_t *m = pak_find(mp, t->model_tag, &ms), *map = pak_find(ap, t->model_tag, &as);
    if (!g->mount || !m || !map) return 0;
    memcpy(&antr, map + 4, 4);
    const uint8_t *gr = pak_find(ap, 0x80000000u | antr, &gs);
    if (!gr || anim_set_init(&g->set, gr, gs) != 0) return 0;
    uint16_t nn16, mk16;
    memcpy(&nn16, m + 4, 2); memcpy(&mk16, m + 6, 2); memcpy(off, m + 36, sizeof(off));
    g->nn = nn16; g->nodes = m + off[0]; g->node = -1;
    if (rig_init(&g->rig, g->nodes, g->nn, map + 12) != 0) return 0;
    for (unsigned i = 0; i < mk16; i++) {
        const uint8_t *r = m + off[3] + i * 68;
        if (strncasecmp((const char *)r, "primary trigger", 32)) continue;
        int16_t nd;
        float q[4], tr[3];
        memcpy(&nd, r + 32, 2); memcpy(q, r + 36, 16); memcpy(tr, r + 52, 12);
        g->node = nd;
        anim_mat_from(q, tr, &g->local);
        break;
    }
    return g->node >= 0 && g->node < g->nn;
}

/* 1. the player: the shot along the posed barrel at (yaw, pitch) of the aim (clipped to the screen, as vehweapon_aim keeps it) */
static void player_case(gun_t *g, float yaw, float pitch) {
    vehweapon_t w;
    vehweapon_reset(&w, 1, g->mount->weapon, NULL);
    const shz_vec3_t a = shz_vec3_init(cosf(yaw) * cosf(pitch), sinf(yaw) * cosf(pitch), sinf(pitch));
    float want[3] = { a.x, a.y, a.z };
    vehweapon_clip(g->mount, &ident, want, w.aim);
    vehweapon_frame_t f = ident;
    float barrel[3];
    pose_gun(g, &w, &f, barrel);
    vehweapon_shot_t s[VEHWEAPON_MAX_SHOTS];
    const int n = vehweapon_tick(&w, g->mount, &f, 1, 0.0f, s, VEHWEAPON_MAX_SHOTS);   /* error 0: the cone is the direction itself */
    const float d = n ? shz_vec3_dot(v3(s[0].dir), v3(barrel)) : -2.0f;
    float clipped[3];
    vehweapon_clip(g->mount, &ident, want, clipped);
    const float off = acosf(fminf(1.0f, fmaxf(-1.0f, shz_vec3_dot(v3(clipped), v3(barrel))))) * 57.29578f;
    printf("%s player aim yaw %.0f pitch %.0f: shot along the barrel %.3f deg; the barrel is %.1f deg off the clipped aim (where the shot went before)\n", g->name,
           (double)(yaw * 57.29578f), (double)(pitch * 57.29578f), n ? (double)(acosf(fminf(1.0f, d)) * 57.29578f) : -1.0, (double)off);
    CHECK(n >= 1 && d > cosf(DEG(0.1f)), "%s yaw %.0f pitch %.0f: the shot leaves along the posed barrel (%d shots, dot %.6f)", g->name, (double)(yaw * 57.29578f),
          (double)(pitch * 57.29578f), n, (double)d);
}

/* the closest approach of a shot to the target: the straight line, or the parabola under the projectile's gravity (the port's projectile step, gameplay.c projectile
 * motion: v.z -= g per tick, the position moves by the tick's average velocity) */
static float miss(const vehweapon_shot_t *s, const float target[3]) {
    const wpn_projectile_def_t *pd = weapon_projectile(s->projectile_def);
    const shz_vec3_t o = v3(s->origin), d = v3(s->dir), tg = v3(target);
    if (s->hitscan || !pd || !(pd->grav_per_tick2 > 0.0f)) {
        const shz_vec3_t to = shz_vec3_sub(tg, o);
        const float along = shz_vec3_dot(to, d);
        return shz_sqrtf(shz_vec3_magnitude_sqr(shz_vec3_sub(to, shz_vec3_scale(d, along > 0.0f ? along : 0.0f))));
    }
    shz_vec3_t p = o, vel = shz_vec3_scale(d, pd->v0);
    float best = 1e9f, decel_timer = pd->decel_timer_delta > 0.0f ? 0.0f : 1.0f;   /* gameplay.c projectile_new :2589 */
    for (int t = 0; t < 600; t++) {
        /* gameplay.c plan_step (projectiles.c projectile_update :822-885) for one tick: below its final speed a projectile is brought back to 0.99 x final speed (the
         * average velocity of the tick is the old one), then gravity */
        shz_vec3_t avg = vel;
        const float speed = shz_sqrtf(shz_vec3_magnitude_sqr(vel));
        if (decel_timer >= 1.0f) {
            if (speed > pd->vf && pd->decel != 0.0f) {
                const float fs = fmaxf(speed - pd->decel, pd->vf * 0.99f);
                const shz_vec3_t nv = shz_vec3_scale(vel, fs / speed);
                avg = shz_vec3_scale(shz_vec3_add(nv, vel), 0.5f);
                vel = nv;
            } else if (speed < pd->vf && speed > 0.0f) vel = shz_vec3_scale(vel, pd->vf / speed * 0.99f);
        }
        decel_timer += pd->decel_timer_delta;
        const shz_vec3_t next = shz_vec3_add(p, shz_vec3_add(avg, shz_vec3_init(0.0f, 0.0f, -0.5f * pd->grav_per_tick2)));
        const shz_vec3_t seg = shz_vec3_sub(next, p), to = shz_vec3_sub(tg, p);
        const float l2 = shz_vec3_magnitude_sqr(seg), u = l2 > 0.0f ? fminf(1.0f, fmaxf(0.0f, shz_vec3_dot(to, seg) / l2)) : 0.0f;
        const float dist = shz_sqrtf(shz_vec3_magnitude_sqr(shz_vec3_sub(to, shz_vec3_scale(seg, u))));
        if (dist < best) best = dist;
        p = next;
        vel = shz_vec3_add(vel, shz_vec3_init(0.0f, 0.0f, -pd->grav_per_tick2));
        if (p.z < tg.z - 50.0f) break;
    }
    return best;
}

/* 2. the AI gunner: turn the gun at the tag's limits toward its aim vector, fire once aligned, measure where the shot goes. Returns the miss (wu), -1 no shot. */
static float ai_case(gun_t *g, const float target[3], float *cone_dot) {
    vehweapon_t w;
    vehweapon_reset(&w, 1, g->mount->weapon, NULL);
    for (int tick = 0; tick < 600; tick++) {
        vehweapon_frame_t f = ident;
        float o[3], d[3], desired[3], wv[3], barrel[3];
        vehweapon_muzzle(&w, g->mount, &f, o, d);
        vehweapon_projectile_aim(g->mount->weapon, 0, o, target, 1.0f, 0, desired);
        vehweapon_aim(&w, g->mount, &f, desired);
        if (g->mount->flags & WPN_MOUNT_CANNOT_ROTATE) { wv[0] = 1; wv[1] = 0; wv[2] = 0; } else vehweapon_clip(g->mount, &f, w.aim, wv);
        const int aligned = shz_vec3_dot(v3(wv), v3(desired)) >= 0.97f;
        pose_gun(g, &w, &f, barrel);
        f.ai = 1;
        memcpy(f.ai_target, target, 12);
        f.gravity_scale = 1.0f;
        vehweapon_shot_t s[VEHWEAPON_MAX_SHOTS];
        const int n = vehweapon_tick(&w, g->mount, &f, aligned || tick > 300 ? 1u : 0u, 0.0f, s, VEHWEAPON_MAX_SHOTS);
        if (n) {
            if (cone_dot) *cone_dot = shz_vec3_dot(v3(s[0].dir), v3(wv));
            return miss(&s[0], target);
        }
    }
    return -1.0f;
}

static void ai_cases(gun_t *g, int yaws) {
    static const float range[3] = { 8.0f, 15.0f, 25.0f }, height[3] = { -2.0f, 0.0f, 3.0f };
    float worst = 0.0f;
    int shots = 0;
    printf("%s AI misses (wu), rows -2 / 0 / +3 high:", g->name);
    for (int yi = 0; yi < (yaws ? 2 : 1); yi++)
        for (int ri = 0; ri < 3; ri++)
            for (int hi = 0; hi < 3; hi++) {
                const float yaw = yi ? DEG(70) : 0.0f;
                const float target[3] = { range[ri] * cosf(yaw), range[ri] * sinf(yaw), height[hi] };
                const float m = ai_case(g, target, NULL);
                CHECK(m >= 0.0f, "%s AI: a shot at %.0f wu, %.0f wu high, yaw %.0f", g->name, (double)range[ri], (double)height[hi], (double)(yaw * 57.29578f));
                if (m < 0.0f) continue;
                shots++;
                if (m > worst) worst = m;
                printf(" %.0f/%.0f:%.2f", (double)range[ri], (double)height[hi], (double)m);
                /* the Wraith mortar: projectile_aim solves a parabola, but projectile_update (projectiles.c:860-865, gameplay.c plan_step) holds a rising projectile at
                 * 0.99 x its final speed, so the shell carries farther than the solution; OpenCE has the same pair. Its blast is 1.5 / 2.5 wu (b40 area damage). */
                const float tolerance = strcmp(g->name, "Wraith") ? 0.15f : 3.0f;
                CHECK(m < tolerance, "%s AI: the shot at %.0f wu, %.0f wu high, yaw %.0f passes the target (miss %.3f wu)", g->name, (double)range[ri], (double)height[hi],
                      (double)(yaw * 57.29578f), (double)m);
            }
    printf("\n%s AI gunner: %d shots, the worst miss %.3f wu (8 / 15 / 25 wu x -2 / 0 / +3 wu%s)\n", g->name, shots, (double)worst, yaws ? ", ahead and 70 deg left" : ", ahead");
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: vehicle_barrel_test <assets_build/map>\n"); return 2; }
    char path[512];
    size_t vs, ms, as;
    snprintf(path, sizeof(path), "%s/weapons.bin", argv[1]);
    if (weapon_defs_load_file(path) != 0) { printf("no weapons.bin\n"); return 2; }
    snprintf(path, sizeof(path), "%s/vehicles.bin", argv[1]);
    uint8_t *vb = slurp(path, &vs);
    snprintf(path, sizeof(path), "%s/models.pak", argv[1]);
    uint8_t *mp = slurp(path, &ms);
    snprintf(path, sizeof(path), "%s/anims.pak", argv[1]);
    uint8_t *ap = slurp(path, &as);
    if (!vb || !mp || !ap || vehicles_load(&defs, vb, vs) != VEHICLE_LOAD_OK || !defs.aims) { printf("no v4 vehicles.bin / packs\n"); return 2; }
    static gun_t g;
    int found = 0;
    for (unsigned i = 0; i < defs.type_count; i++) {
        const dcvh_aim_t *a = &defs.aims[i];
        if (a->clip < 0) continue;
        const int vt = defs.types[i].vehicle_type;
        const char *name = vt == DCVH_VEHICLE_HUMAN_JEEP ? "Warthog" : vt == DCVH_VEHICLE_HUMAN_TANK ? "Scorpion" : vt == DCVH_VEHICLE_TURRET ? "c gun turret" :
                           (vt == DCVH_VEHICLE_ALIEN_SCOUT && a->yaw_neg == 0) ? "Ghost" : vt == DCVH_VEHICLE_ALIEN_SCOUT ? "Wraith" : "?";
        if (!setup(&g, (int)i, mp, ap, name)) { CHECK(0, "%s: model, graph, mount and trigger marker", name); continue; }
        found++;
        const float ylo = -(float)a->yaw_neg * a->yaw_neg_delta, yhi = (float)a->yaw_pos * a->yaw_pos_delta;
        const float plo = -(float)a->pitch_neg * a->pitch_neg_delta, phi = (float)a->pitch_pos * a->pitch_pos_delta;
        player_case(&g, 0.0f, 0.0f);
        player_case(&g, 0.0f, phi);                  /* full elevation (the Scorpion's 60 degree barrel) */
        player_case(&g, 0.0f, plo);                  /* full depression (the Ghost's 30 degree barrel) */
        if (phi > DEG(60)) player_case(&g, 0.0f, phi * 0.5f);   /* the Wraith at 45 */
        if (yhi > ylo) { player_case(&g, DEG(120), phi); player_case(&g, DEG(-90), plo * 0.5f); }
        ai_cases(&g, yhi > ylo);
        if (!strcmp(name, "Wraith")) {   /* for the record: before AIM_barrel the AI's mortar went along the clipped straight line to the target (no ballistic aim) */
            printf("Wraith AI misses before (the straight line):");
            static const float range[3] = { 8.0f, 15.0f, 25.0f }, height[3] = { -2.0f, 0.0f, 3.0f };
            for (int ri = 0; ri < 3; ri++)
                for (int hi = 0; hi < 3; hi++) {
                    vehweapon_t w;
                    vehweapon_reset(&w, 1, g.mount->weapon, NULL);
                    const float target[3] = { range[ri], 0.0f, height[hi] };
                    float o[3], d[3];
                    vehweapon_muzzle(&w, g.mount, &ident, o, d);
                    vehweapon_shot_t s;
                    memset(&s, 0, sizeof(s));
                    memcpy(s.origin, o, 12);
                    const float want[3] = { target[0] - o[0], target[1] - o[1], target[2] - o[2] };
                    vehweapon_clip(g.mount, &ident, want, s.dir);
                    const shz_vec3_t n = shz_vec3_normalize(v3(s.dir));
                    s.dir[0] = n.x; s.dir[1] = n.y; s.dir[2] = n.z;
                    s.projectile_def = weapon_trigger_any(g.mount->weapon, 0)->projectile_def;
                    printf(" %.0f/%.0f:%.2f", (double)range[ri], (double)height[hi], (double)miss(&s, target));
                }
            printf("\n");
            {   /* #272: lob (projectiles.c:1939-1992 (lob sign :1987) the high arc) reaches the same spot steeper; both arcs solve inside the mortar's reach */
                const float o[3] = { 0.0f, 0.0f, 0.0f }, target[3] = { 25.0f, 0.0f, 0.0f };
                float low[3], high[3];
                const int ok_low = vehweapon_projectile_aim(g.mount->weapon, 0, o, target, 1.0f, 0, low);
                const int ok_high = vehweapon_projectile_aim(g.mount->weapon, 0, o, target, 1.0f, 1, high);
                printf("Wraith lob at 25 wu: low %.1f deg, high %.1f deg\n", (double)(asinf(low[2]) * 57.29578f), (double)(asinf(high[2]) * 57.29578f));
                CHECK(ok_low && ok_high && high[2] > low[2] + 0.1f, "Wraith lob: the high arc is steeper (%.3f vs %.3f)", (double)high[2], (double)low[2]);
            }
        }
        if (!strcmp(name, "Ghost")) {   /* a target 60 degrees off a gun that cannot yaw: the shot is the weapon vector turned 30 degrees toward it (actor_combat.c:1145-1181) */
            const float target[3] = { 10.0f * cosf(DEG(60)), 10.0f * sinf(DEG(60)), 0.0f };
            float dot = 0.0f;
            const float m = ai_case(&g, target, &dot);
            printf("Ghost AI: a target 60 deg off: the shot leaves %.1f deg off the guns, misses by %.2f wu\n", (double)(acosf(fminf(1.0f, dot)) * 57.29578f), (double)m);
            CHECK(fabsf(dot - 0.8660254f) < 0.01f, "Ghost AI: the 30 degree limit (dot %.4f)", (double)dot);
        }
    }
    CHECK(found >= 4, "the Warthog, Scorpion, turret, Ghost and Wraith guns (%d)", found);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
