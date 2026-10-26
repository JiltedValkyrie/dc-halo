/* Host test for src/aim_line.h (the player's shot goes where the reticle is: OpenCE game/aim_assist.c player_aim_projectile :542-638), its wiring in
 * src/vehweapon.c (the player gunner) and src/gameplay.c gameplay_player_aim_point (what the camera ray strikes).
 *   gcc -std=gnu17 -O2 -ffast-math -Wall -Wextra -Werror -Isrc -Ithird_party/sh4zam/include tests/aim_line_test.c src/aim.c src/gameplay.c src/weapon.c src/collision.c
 *       src/vehweapon.c -Dmemalign(a,n)=malloc(n) -lm
 *   ./a.out [assets_build/b40/weapons.bin]   (the Warthog gunner part needs the b40 v6 weapons.bin; skipped without it)
 * A known camera and the reticle -> the camera ray -> its trace point -> the shot's direction from the muzzle, which must pass through that same world point at every range:
 * first person (the eye), third person (FIREFIGHT's shoulder camera), a Warthog passenger (the hand moved onto the seat camera's line) and the Warthog gunner (the posed
 * barrel), in 640x480, 320x240, 640x480 AA, 768x480 WIDE (16:10 and 16:9) and the 4:3 frame squeezed to 16:9. Prints the miss before (the port's old rule) and after. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aim.h"
#include "aim_line.h"
#include "gameplay.h"
#include "vehweapon.h"
#include "weapon.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define DEG(d) ((float)(d) * 3.14159265f / 180.0f)

static void forward_of(float yaw, float pitch, float f[3]) {   /* level.c set_camera */
    f[0] = cosf(pitch) * cosf(yaw); f[1] = cosf(pitch) * sinf(yaw); f[2] = sinf(pitch);
}

/* the shortest distance from point p to the ray o + t d (t >= 0), d unit */
static float ray_miss(const float o[3], const float d[3], const float p[3]) {
    float v[3] = { p[0] - o[0], p[1] - o[1], p[2] - o[2] };
    float t = v[0] * d[0] + v[1] * d[1] + v[2] * d[2];
    if (t < 0.0f) t = 0.0f;
    float m[3] = { v[0] - d[0] * t, v[1] - d[1] * t, v[2] - d[2] * t };
    return sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
}

/* ---- 1. the reticle is the camera's forward in every video mode ----
 * The formulas are level.c's (space_emit / the world's vertices: x = scr_mid + vx / vz * focal * xsq * rscale_x, y = (240 - vy / vz * focal) * rscale; video_setup_target:
 * scr_mid = 320 * rscale_x + scr_off, hud_off = scr_off, hud_scale_x = hud_scale * fsaa = rscale_x) and hud_game.c's (draw_pips / quad_verts: x = (320 + (px - 320) * squeeze)
 * * hud_scale_x + hud_off, y = py * hud_scale; hud_set_aspect(xsq) is the squeeze); hud_layout.c places a centre anchored crosshair at (320 + x, 240 + y) with the tag's
 * offset (0, 0 for every aim crosshair in the b40 tags) and centres the sprite on it (hud_bitmap_bounds). tests/test_aim_line.py pins these strings in level.c / hud_game.c. */
typedef struct { const char *name; float rscale, fsaa, scr_off, xsq; } mode_t_;
static const mode_t_ modes[] = {
    { "640x480", 1.0f, 1.0f, 0.0f, 1.0f },
    { "320x240", 0.5f, 1.0f, 0.0f, 1.0f },
    { "640x480 AA 2X", 1.0f, 2.0f, 0.0f, 1.0f },
    { "640x480 16:9", 1.0f, 1.0f, 0.0f, 0.75f },        /* menu.c video_xsq(1, 16:9) = 4 * 9 / (3 * 16) */
    { "768x480 WIDE 16:10", 1.0f, 1.0f, 64.0f, 1.0f },  /* video_xsq(2, 16:10) = 8 * 5 / (5 * 8) */
    { "768x480 WIDE 16:9", 1.0f, 1.0f, 64.0f, 0.9f },   /* video_xsq(2, 16:9) = 8 * 9 / (5 * 16) */
};
static void screen_centre(void) {
    const float focal = 320.0f / 0.70020753821f;   /* level.c: tan(35 degrees) */
    for (unsigned i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
        const mode_t_ *m = &modes[i];
        const float rscale_x = m->rscale * m->fsaa, hud_scale_x = m->rscale * m->fsaa, hud_off = m->scr_off, scr_mid = 320.0f * rscale_x + m->scr_off;
        /* the reticle's screen point */
        const float px = 320.0f + 0.0f, py = 240.0f + 0.0f;
        const float sx = (320.0f + (px - 320.0f) * m->xsq) * hud_scale_x + hud_off, sy = py * m->rscale;
        /* unprojected: the camera space direction of that pixel */
        const float vx = (sx - scr_mid) / (focal * m->xsq * rscale_x), vy = (240.0f - sy / m->rscale) / focal;
        CHECK(fabsf(vx) < 1e-6f && fabsf(vy) < 1e-6f, "%s: the reticle is the camera's forward (%g, %g)", m->name, vx, vy);
        /* and a HUD point off the centre lands where the world puts that direction: the HUD's squeeze is the world's (a 40 px offset, 25 px down) */
        const float hx = (320.0f + 40.0f * m->xsq) * hud_scale_x + hud_off, wx = scr_mid + (40.0f / focal) * focal * m->xsq * rscale_x;
        const float hy = (240.0f + 25.0f) * m->rscale, wy = (240.0f - (-25.0f / focal) * focal) * m->rscale;
        CHECK(fabsf(hx - wx) < 1e-3f && fabsf(hy - wy) < 1e-3f, "%s: the HUD and the world agree off the centre (%g/%g, %g/%g)", m->name, hx, wx, hy, wy);
    }
}

/* ---- 2. the camera trace and the bend (aim_line.h) against a stand-in world: a wall square to the camera ray at `wall` wu from the camera ---- */
static float plane_point(const float cam[3], const float dir[3], const float unit[3], float wall, float p[3]) {
    float start[3], end[3];
    aim_line_segment(cam, dir, unit, start, end);
    const float along = sqrtf((unit[0] - cam[0]) * (unit[0] - cam[0]) + (unit[1] - cam[1]) * (unit[1] - cam[1]) + (unit[2] - cam[2]) * (unit[2] - cam[2]));
    float t = wall - along;   /* the wall's distance from the segment's start */
    if (t < 0.0f || t > AIM_LINE_LENGTH) t = AIM_LINE_LENGTH;   /* behind the start or past the far end: nothing struck, the far end (collisions.c :692-697) */
    for (int k = 0; k < 3; k++) p[k] = start[k] + dir[k] * t;
    return along;
}

static const float ranges[] = { 1.5f, 3.0f, 6.0f, 12.0f, 25.0f, 50.0f, 100.0f };
#define RANGES ((int)(sizeof(ranges) / sizeof(ranges[0])))

static void first_person(void) {
    /* on foot the camera is the eye (first_person_camera_deterministic) and the cyborg fires from camera: the origin is on the eye ray, the shot is the eye's forward */
    const float eye[3] = { 3.0f, -2.0f, 0.62f }, feet[3] = { 3.0f, -2.0f, 0.0f };
    float f[3];
    forward_of(DEG(30), DEG(-8), f);
    const float marker[3] = { eye[0] + f[0] * 0.4f + 0.08f, eye[1] + f[1] * 0.4f - 0.05f, eye[2] + f[2] * 0.4f - 0.07f };   /* a weapon marker below and right of the eye */
    float origin[3];
    aim_line_origin_on_camera(eye, f, marker, origin);
    CHECK(ray_miss(eye, f, origin) < 1e-5f, "first person: the origin is moved onto the eye's line (units.c:4992-5002)");
    for (int i = 0; i < RANGES; i++) {
        float p[3], d[3];
        plane_point(eye, f, feet, ranges[i], p);
        aim_line_converge(origin, f, p, NULL, 0.0f, DEG(6), d);
        CHECK(ray_miss(origin, d, p) < 1e-3f, "first person %.1f wu: the shot meets the reticle's point (%.4f)", ranges[i], ray_miss(origin, d, p));
        CHECK(d[0] * f[0] + d[1] * f[1] + d[2] * f[2] > 0.99999f, "first person: no bend needed (the shot is the eye's forward)");
    }
}

static void third_person(void) {
    /* FIREFIGHT's shoulder camera (firefight_tp.h FF_TP_BACK 1.6, FF_TP_RIGHT 0.45, FF_TP_UP 0.22): the trace starts abreast of the eye, the shot leaves the eye */
    const float eye[3] = { 0.0f, 0.0f, 0.62f };
    float f[3];
    forward_of(DEG(0), DEG(5), f);
    const float r[3] = { 0.0f, -1.0f, 0.0f };
    float cam[3];
    for (int k = 0; k < 3; k++) cam[k] = eye[k] + r[k] * 0.45f - f[k] * 1.6f + (k == 2 ? 0.22f : 0.0f);
    float worst_before = 0.0f;
    for (int i = 0; i < RANGES; i++) {
        float p[3], d[3];
        const float wall = ranges[i] + 1.6f;   /* the wall's distance from the camera: ranges[i] ahead of the eye */
        const float along = plane_point(cam, f, eye, wall, p);
        CHECK(along > 1.6f, "third person: the trace starts abreast of the body (%.2f wu along the ray)", along);
        aim_line_converge(eye, f, p, NULL, 0.0f, DEG(25), d);   /* fftp_converge's cap is 25 degrees (FF_TP_BEND_COS 0.906) */
        const float miss = ray_miss(eye, d, p), before = ray_miss(eye, f, p);
        if (before > worst_before) worst_before = before;
        CHECK(miss < 1e-3f, "third person %.1f wu: the shot from the eye meets the reticle's point (%.4f; along the eye's forward it missed by %.3f)", ranges[i], miss, before);
    }
    printf("third person: the eye's forward misses the reticle's point by up to %.3f wu; the converged shot by 0\n", worst_before);
    /* the trace's start is abreast of the body: the point is never behind the eye, so the shot never turns back past the body */
    float start[3], end[3];
    aim_line_segment(cam, f, eye, start, end);
    const float ahead = (start[0] - eye[0]) * f[0] + (start[1] - eye[1]) * f[1] + (start[2] - eye[2]) * f[2];
    CHECK(ahead > -1e-3f, "third person: the trace starts level with the eye or ahead of it (%.3f wu)", ahead);
}

static void passenger(void) {
    /* a Warthog passenger: the seat's chase camera (b40 track 0 at pitch 0: 2.75 wu behind, 0.68 up from the seat's camera marker), the camera marker, the hand */
    const float marker[3] = { -0.30f, -0.45f, 1.25f }, hand[3] = { -0.05f, -0.62f, 0.95f }, unit[3] = { -0.30f, -0.45f, 1.0f };
    float f[3];
    forward_of(DEG(0), DEG(-3), f);
    float cam[3] = { marker[0] - 2.75f, marker[1], marker[2] + 0.68f };
    float origin[3];
    aim_line_origin_on_camera(marker, f, hand, origin);
    float worst_before = 0.0f;
    for (int i = 0; i < RANGES; i++) {
        float p[3], d[3];
        const float wall = ranges[i] + 2.9f;
        plane_point(cam, f, unit, wall, p);
        aim_line_converge(origin, f, p, NULL, 0.0f, DEG(6), d);   /* the assault rifle's cone: max(0 deviation, 6 autoaim) */
        const float miss = ray_miss(origin, d, p), before = ray_miss(hand, f, p);
        if (before > worst_before) worst_before = before;
        /* the bend the point needs from the origin: within 6 degrees it is met, beyond the cone the shot stops at its edge (OpenCE pin_normal_to_cone3d) */
        float v[3] = { p[0] - origin[0], p[1] - origin[1], p[2] - origin[2] };
        const float vl = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), c = (v[0] * f[0] + v[1] * f[1] + v[2] * f[2]) / vl;
        if (c >= cosf(DEG(6)) + 1e-5f) CHECK(miss < 1e-3f, "passenger %.1f wu: the shot meets the reticle's point (%.4f; the hand's parallel shot missed by %.3f)", ranges[i], miss, before);
        else CHECK(fabsf((d[0] * f[0] + d[1] * f[1] + d[2] * f[2]) - cosf(DEG(6))) < 1e-4f, "passenger %.1f wu: beyond the cone the shot is pinned at 6 degrees", ranges[i]);
    }
    printf("passenger: the hand's parallel shot (before) missed the reticle's point by up to %.3f wu\n", worst_before);
    /* deviation 0 (the rocket launcher): never bent */
    float p[3], d[3];
    plane_point(cam, f, unit, 20.0f, p);
    aim_line_converge(origin, f, p, NULL, 0.0f, 0.0f, d);
    CHECK(fabsf(d[0] - f[0]) < 1e-5f && fabsf(d[1] - f[1]) < 1e-5f && fabsf(d[2] - f[2]) < 1e-5f, "deviation 0: the weapon's own direction");
    /* nothing struck: the point is 128 wu down the ray from the start */
    plane_point(cam, f, unit, 1000.0f, p);
    float start[3], end[3];
    aim_line_segment(cam, f, unit, start, end);
    CHECK(fabsf(p[0] - end[0]) < 1e-4f && fabsf(p[1] - end[1]) < 1e-4f && fabsf(p[2] - end[2]) < 1e-4f, "nothing struck: the far end (aim_assist.c:607, 128 wu)");
    /* the autoaim target: level 1 aims at the target, inside the cone */
    const float target[3] = { origin[0] + 10.0f, origin[1] + 0.3f, origin[2] };
    plane_point(cam, f, unit, 40.0f, p);
    aim_line_converge(origin, f, p, target, 1.0f, DEG(6), d);
    CHECK(ray_miss(origin, d, target) < 1e-3f, "autoaim level 1: at the target");
}

/* ---- 3. the Warthog gunner through vehweapon.c (the real b40 mount and weapon) ---- */
static void gunner(void) {
    const wpn_mount_t *m = wpn_mount_for_vehi(2251);   /* vehicles\warthog\warthog */
    if (!m || !weapon_def_any(m->weapon)) { printf("gunner: skipped (no b40 weapons.bin)\n"); return; }
    vehweapon_frame_t f;
    memset(&f, 0, sizeof(f));
    f.origin[0] = 5.0f; f.origin[1] = 7.0f; f.origin[2] = 0.4f;
    const float yaw = DEG(20);
    f.r[0] = cosf(yaw); f.r[1] = -sinf(yaw); f.r[2] = 0.0f;   /* columns forward, left, up */
    f.r[3] = sinf(yaw); f.r[4] = cosf(yaw);  f.r[5] = 0.0f;
    f.r[6] = 0.0f;      f.r[7] = 0.0f;       f.r[8] = 1.0f;
    const float com[3] = { f.origin[0], f.origin[1], f.origin[2] + 0.4f };
    /* the gunner's camera: the camera gunner marker region plus the b40 track at pitch 0 (2.75 back, 0.68 up), rotated with the hull */
    const float cam[3] = { com[0] - 3.1f * cosf(yaw), com[1] - 3.1f * sinf(yaw), com[2] + 1.9f };
    float worst_before = 0.0f;
    for (int i = 0; i < RANGES; i++) {
        float dir[3];
        forward_of(yaw + DEG(4), DEG(-6), dir);   /* the reticle a little left of the hull's forward, a little down */
        vehweapon_t w;
        vehweapon_reset(&w, 3, m->weapon, dir);
        for (int t = 0; t < 120; t++) vehweapon_aim(&w, m, &f, dir);   /* the barrel settles along the facing (units.c:5590) */
        float p[3];
        plane_point(cam, dir, com, ranges[i] + 3.2f, p);
        vehweapon_shot_t s[VEHWEAPON_MAX_SHOTS];
        f.player = 0;
        int n = vehweapon_tick(&w, m, &f, 1u, 0.0f, s, VEHWEAPON_MAX_SHOTS);   /* error 0: the cone of error is not the question here */
        CHECK(n >= 1, "gunner: a shot");
        const float before = n ? ray_miss(s[0].origin, s[0].dir, p) : 0.0f;
        if (before > worst_before) worst_before = before;
        vehweapon_reset(&w, 3, m->weapon, dir);
        for (int t = 0; t < 120; t++) vehweapon_aim(&w, m, &f, dir);
        f.player = 1; f.player_has_target = 0; f.player_level = 0.0f; f.player_deviation = DEG(10);   /* the Warthog gun: max(10 deviation, 6 autoaim) */
        memcpy(f.player_point, p, sizeof(p));
        n = vehweapon_tick(&w, m, &f, 1u, 0.0f, s, VEHWEAPON_MAX_SHOTS);
        CHECK(n >= 1, "gunner: a shot");
        if (!n) continue;
        float v[3] = { p[0] - s[0].origin[0], p[1] - s[0].origin[1], p[2] - s[0].origin[2] };
        const float vl = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        float barrel[3];
        vehweapon_clip(m, &f, w.aim, barrel);
        const float c = (v[0] * barrel[0] + v[1] * barrel[1] + v[2] * barrel[2]) / vl;
        const float miss = ray_miss(s[0].origin, s[0].dir, p);
        if (c >= cosf(DEG(10)) + 1e-5f) CHECK(miss < 2e-3f, "gunner %.1f wu: the round meets the reticle's point (%.4f; along the barrel it missed by %.3f)", ranges[i], miss, before);
        else CHECK(miss < before, "gunner %.1f wu: beyond the 10 degree cone the round still comes closer (%.3f < %.3f)", ranges[i], miss, before);
        printf("gunner %5.1f wu: along the barrel %.3f wu off the reticle, now %.4f\n", ranges[i], before, miss);
    }
    CHECK(worst_before > 0.3f, "gunner: the old rule (along the barrel) was off by the barrel's offset from the camera ray (%.3f)", worst_before);
}

/* ---- 4. gameplay_player_aim_point: what one of the player's shots would strike, his own vehicle skipped ---- */
static float wall_x = 1e9f;
static float wall_trace(void *user, const float a[3], const float b[3], float radius) {
    (void)user; (void)radius;
    if (!((a[0] < wall_x) && (b[0] >= wall_x))) return 1.0f;
    return (wall_x - a[0]) / (b[0] - a[0]);
}
static int own_vehicle = -1, seat_of_calls;
static int v_ray(void *user, const float from[3], const float dir[3], float max_dist, float radius, int skip, float *dist, float normal[3]) {
    (void)user; (void)from; (void)dir; (void)radius;
    if (skip == 0 || max_dist <= 0.0f) return -1;
    *dist = 0.0f;   /* the start is inside vehicle 0's hull sphere: vehicle_hull_ray's ray_sphere answers 0 */
    normal[0] = -1.0f; normal[1] = normal[2] = 0.0f;
    return 0;
}
static int v_info(void *user, int vehicle, gameplay_vehicle_info_t *out) { (void)user; memset(out, 0, sizeof(*out)); out->material = 0xFFFF; out->driver = -1; return vehicle == 0; }
static int v_damage(void *user, int vehicle, float fraction) { (void)user; (void)vehicle; (void)fraction; return 0; }
static int v_seat_of(void *user, int slot) { (void)user; seat_of_calls++; return slot == -1 ? own_vehicle : -1; }
static float v_distance(void *user, int vehicle, const float point[3]) { (void)user; (void)vehicle; (void)point; return -1.0f; }
static const gameplay_vehicle_ops_t vops = { v_ray, v_info, v_damage, v_seat_of, v_distance, 1, NULL };
static gameplay_t game;

static void aim_point(void) {
    gameplay_world_t world;
    memset(&world, 0, sizeof(world));
    world.trace = wall_trace;
    gameplay_init(&game, 1, 7);
    const float start[3] = { 0.0f, 0.0f, 0.6f }, end[3] = { 128.0f, 0.0f, 0.6f };
    float p[3];
    gameplay_player_aim_point(&game, start, end, &world, p);
    CHECK(fabsf(p[0] - 128.0f) < 1e-3f, "nothing struck: the far end (%.3f)", p[0]);
    wall_x = 20.0f;
    gameplay_player_aim_point(&game, start, end, &world, p);
    CHECK(fabsf(p[0] - 20.0f) < 1e-3f, "the wall (%.3f)", p[0]);
    const float pos[3] = { 10.0f, 0.0f, 0.0f };
    const int a = gameplay_spawn(&game, 1, 0, 0, GP_ELITE, GP_COVENANT, pos, 0.0f);
    CHECK(a >= 0, "an elite");
    gameplay_player_aim_point(&game, start, end, &world, p);
    CHECK(p[0] > 9.0f && p[0] < 10.0f, "the elite's body before the wall (%.3f)", p[0]);
    game.actors[a].state = GP_DEAD;
    gameplay_player_aim_point(&game, start, end, &world, p);
    CHECK(fabsf(p[0] - 20.0f) < 1e-3f, "a dead body is not struck (%.3f)", p[0]);
    /* the player's own vehicle (the shot starts inside its hull sphere): skipped, as projectiles.c:541 skips the owner's ultimate parent */
    gameplay_set_vehicle_ops(&vops);
    world.user = NULL;
    own_vehicle = -1;
    gameplay_player_aim_point(&game, start, end, &world, p);
    CHECK(fabsf(p[0] - 0.0f) < 1e-3f, "on foot a hull at the start is struck (%.3f)", p[0]);
    own_vehicle = 0;
    seat_of_calls = 0;
    gameplay_player_aim_point(&game, start, end, &world, p);
    CHECK(fabsf(p[0] - 20.0f) < 1e-3f && seat_of_calls > 0, "seated in it: his own vehicle is skipped (%.3f)", p[0]);
    gameplay_set_vehicle_ops(NULL);
    wall_x = 1e9f;
}

int main(int argc, char **argv) {
    screen_centre();
    first_person();
    third_person();
    passenger();
    if (argc > 1 && weapon_defs_load_file(argv[1]) == 0) gunner();
    else printf("gunner: skipped (no b40 weapons.bin given)\n");
    aim_point();
    printf("%d checks\n%s\n", checks, failures ? "aim_line_test: FAILED" : "aim_line_test: ok");
    return failures != 0;
}
