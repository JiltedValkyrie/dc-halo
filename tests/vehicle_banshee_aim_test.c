/* Host test for 9c BANSHEE_AIM: where the Banshee's bolts and fuel rod go, on the REAL built assets_build/<map> (vehicles.bin, weapons.bin).
 *   vehicle_banshee_aim_test <assets_build/b40>   (tests/test_vehicle_banshee_aim.py; vehicle.c is included, vehweapon.c weapon.c collision.c are linked)
 * OpenCE items/weapons.c:2477-2538 trigger_create_projectiles: the AI pilot is the vehicle's gunner actor, so its shot direction is ai/actor_combat.c:1093
 * actor_aim_projectile: from the trigger marker at the target (projectiles.c:2081 projectile_aim: the bolt and the fuel rod are linear: no ballistic aim flag),
 * held within 30 degrees (:233, :1145-1181) of the weapon vector, the hull's forward (`ai weapon cannot rotate`, :418-428). A player pilot keeps the marker's
 * forward (unit_adjust_projectile_ray, use_aiming_vector FALSE, :2440-2445): the Banshee has no aiming screen, so that is the bind pose marker.
 * Prints the misses now (actor_aim_projectile) and before (the marker's forward along the hull) at 10 / 25 / 50 wu, 0 / 6 / 12 degrees off the nose and 3 wu up,
 * checks the bolts pass the target, the 30 degree clip, and the player's rule. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"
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

static shz_vec3_t v3(const float *p) { return shz_vec3_init(p[0], p[1], p[2]); }
static const vehweapon_frame_t ident = { .origin = { 0, 0, 0 }, .r = { 1, 0, 0, 0, 1, 0, 0, 0, 1 } };   /* the Banshee at the origin, nose along +x */

/* the closest approach of the shot to the target under the port's projectile step (gameplay.c plan_step: the deceleration to the final speed, the speed floor of a
 * projectile below its final speed, gravity), straight for a projectile without gravity or deceleration */
static float miss(const vehweapon_shot_t *s, const float target[3]) {
    const wpn_projectile_def_t *pd = weapon_projectile(s->projectile_def);
    const shz_vec3_t tg = v3(target);
    shz_vec3_t p = v3(s->origin), vel = shz_vec3_scale(v3(s->dir), pd ? pd->v0 : 1.0f);
    float best = 1e9f, decel_timer = pd && pd->decel_timer_delta > 0.0f ? 0.0f : 1.0f;
    for (int t = 0; t < 900; t++) {
        shz_vec3_t avg = vel;
        const float speed = shz_sqrtf(shz_vec3_magnitude_sqr(vel));
        if (pd && decel_timer >= 1.0f) {
            if (speed > pd->vf && pd->decel != 0.0f) {
                const float fs = fmaxf(speed - pd->decel, pd->vf * 0.99f);
                const shz_vec3_t nv = shz_vec3_scale(vel, fs / speed);
                avg = shz_vec3_scale(shz_vec3_add(nv, vel), 0.5f);
                vel = nv;
            } else if (speed < pd->vf && speed > 0.0f) vel = shz_vec3_scale(vel, pd->vf / speed * 0.99f);
        }
        if (pd) decel_timer += pd->decel_timer_delta;
        const float g = pd ? pd->grav_per_tick2 : 0.0f;
        const shz_vec3_t next = shz_vec3_add(p, shz_vec3_add(avg, shz_vec3_init(0.0f, 0.0f, -0.5f * g)));
        const shz_vec3_t seg = shz_vec3_sub(next, p), to = shz_vec3_sub(tg, p);
        const float l2 = shz_vec3_magnitude_sqr(seg), u = l2 > 0.0f ? fminf(1.0f, fmaxf(0.0f, shz_vec3_dot(to, seg) / l2)) : 0.0f;
        const float d = shz_sqrtf(shz_vec3_magnitude_sqr(shz_vec3_sub(to, shz_vec3_scale(seg, u))));
        if (d < best) best = d;
        p = next;
        vel = shz_vec3_add(vel, shz_vec3_init(0.0f, 0.0f, -g));
        if (shz_vec3_magnitude_sqr(shz_vec3_sub(p, v3(s->origin))) > 120.0f * 120.0f) break;
    }
    return best;
}

/* one trigger pull of the Banshee: ai = actor_aim_projectile at target, else the player's / the old pilot's marker forward. Returns the shots. */
static int pull(const wpn_mount_t *m, unsigned trigger, int ai, const float target[3], vehweapon_shot_t *s) {
    vehweapon_t w;
    vehweapon_reset(&w, 1, m->weapon, NULL);
    vehweapon_frame_t f = ident;
    f.ai = (uint8_t)ai;
    if (ai) { memcpy(f.ai_target, target, 12); f.gravity_scale = 1.0f; }
    return vehweapon_tick(&w, m, &f, 1u << trigger, 0.0f, s, VEHWEAPON_MAX_SHOTS);   /* error 0: the cone is the direction itself */
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: vehicle_banshee_aim_test <assets_build/map>\n"); return 2; }
    char path[512];
    size_t vs;
    snprintf(path, sizeof(path), "%s/weapons.bin", argv[1]);
    if (weapon_defs_load_file(path) != 0) { printf("no weapons.bin\n"); return 2; }
    snprintf(path, sizeof(path), "%s/vehicles.bin", argv[1]);
    uint8_t *vb = slurp(path, &vs);
    static vehicle_defs_t defs;
    if (!vb || vehicles_load(&defs, vb, vs) != VEHICLE_LOAD_OK) { printf("no vehicles.bin\n"); return 2; }
    const wpn_mount_t *m = NULL;
    for (unsigned i = 0; i < defs.type_count && !m; i++)
        if (defs.types[i].vehicle_type == DCVH_VEHICLE_ALIEN_FIGHTER) m = wpn_mount_for_vehi(defs.types[i].vehi_tag);
    CHECK(m && (m->flags & WPN_MOUNT_CANNOT_ROTATE) && !(m->flags & WPN_MOUNT_AIM_SCREEN), "the Banshee mount: fixed guns, `ai weapon cannot rotate`");
    if (!m) { printf("%d checks, %d failures\n", checks, failures); return 1; }
    static const float range[3] = { 10.0f, 25.0f, 50.0f }, off[3] = { 0.0f, 6.0f, 12.0f };
    for (unsigned trigger = 0; trigger < 2; trigger++) {
        const char *name = trigger ? "fuel rod" : "bolts";
        float worst_now = 0.0f, worst_before = 0.0f;
        printf("Banshee %s misses (wu), now / before, range x degrees off the nose (3 wu up):", name);
        for (int ri = 0; ri < 3; ri++)
            for (int oi = 0; oi < 3; oi++) {
                const float a = DEG(off[oi]);
                const float target[3] = { range[ri] * cosf(a), range[ri] * sinf(a), 3.0f };
                vehweapon_shot_t now[VEHWEAPON_MAX_SHOTS], before[VEHWEAPON_MAX_SHOTS];
                const int nn = pull(m, trigger, 1, target, now), nb = pull(m, trigger, 0, target, before);
                CHECK(nn >= 1 && nb >= 1, "%s: shots (%d, %d)", name, nn, nb);
                if (nn < 1 || nb < 1) continue;
                float mn = 0.0f, mb = 0.0f;
                for (int k = 0; k < nn; k++) mn = fmaxf(mn, miss(&now[k], target));
                for (int k = 0; k < nb; k++) mb = fmaxf(mb, miss(&before[k], target));
                printf(" %.0f/%.0f:%.2f/%.2f", (double)range[ri], (double)off[oi], (double)mn, (double)mb);
                worst_now = fmaxf(worst_now, mn); worst_before = fmaxf(worst_before, mb);
                if (!trigger) CHECK(mn < 0.05f, "bolts at %.0f wu, %.0f deg: on target (miss %.3f)", (double)range[ri], (double)off[oi], (double)mn);
                for (int k = 0; k < nn; k++) {   /* every marker's shot aims at the target from its own origin */
                    const shz_vec3_t to = shz_vec3_normalize(shz_vec3_sub(v3(target), v3(now[k].origin)));
                    CHECK(shz_vec3_dot(to, v3(now[k].dir)) > 0.99999f, "%s marker %d: the shot points at the target", name, k);
                }
            }
        printf("\nBanshee %s: worst miss now %.2f wu, before %.2f wu\n", name, (double)worst_now, (double)worst_before);
    }
    /* the 30 degree clip: a target 60 degrees off the nose: the bolt leaves 30 degrees off the hull's forward toward it */
    {
        const float target[3] = { 20.0f * cosf(DEG(60)), 20.0f * sinf(DEG(60)), 0.0f };
        vehweapon_shot_t s[VEHWEAPON_MAX_SHOTS];
        const int n = pull(m, 0, 1, target, s);
        const float d = n ? shz_vec3_dot(v3(s[0].dir), shz_vec3_init(1, 0, 0)) : 0.0f;
        CHECK(n >= 1 && fabsf(d - 0.8660254f) < 1e-3f && s[0].dir[1] > 0.0f, "a target 60 deg off: the bolt leaves 30 deg off the nose toward it (dot %.4f)", (double)d);
        printf("a target 60 deg off: the bolt leaves %.1f deg off the nose\n", n ? (double)(acosf(fminf(1.0f, d)) * 57.29578f) : -1.0);
    }
    /* the player pilot: the marker's forward (no aiming screen, no posed barrel) */
    {
        const float target[3] = { 25.0f, 5.0f, 3.0f };
        vehweapon_shot_t s[VEHWEAPON_MAX_SHOTS];
        const int n = pull(m, 0, 0, target, s);
        for (int k = 0; k < n && k < m->marker_count[0]; k++) {
            const shz_vec3_t fw = shz_vec3_normalize(v3(m->marker[0][k] + 3));
            CHECK(shz_vec3_dot(fw, v3(s[k].dir)) > 0.99999f, "the player's bolt %d goes along the marker's forward", k);
        }
        CHECK(n >= 1, "the player's bolts");
    }
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
