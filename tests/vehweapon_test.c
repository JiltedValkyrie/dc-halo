/* Host test for src/vehweapon.c (CE fidelity G / V1) over the real b40 weapons.bin v6:
 *   gcc -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/vehweapon_test.c src/vehweapon.c src/weapon.c src/collision.c -lm
 *   ./vehweapon_test assets_build/b40/weapons.bin
 * OpenCE numbers (items/weapons.c, units/units.c) are the tag values export_weapons.py baked: the hog gun ramps 8 -> 15 rounds a second, the Banshee
 * bolts come out of two markers, the fuel rod and the tank cannon chamber 4 s after every shot, the ghost reloads 50 at once and chambers 0.3 s, the
 * turret fires from three markers, the Warthog gun's aim turns at most pi rad/s inside -15..+35 degrees of pitch. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "vehweapon.h"
#include "weapon.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, e) (fabsf((float)(a) - (float)(b)) < (e))
#define DEG(d) ((float)(d) * 3.14159265f / 180.0f)

static const vehweapon_frame_t ident = { .origin = { 10, 20, 0 }, .r = { 1, 0, 0, 0, 1, 0, 0, 0, 1 } };   /* model axes = world axes, origin (10, 20, 0); the bind pose markers */

static const wpn_mount_t *mount_of(uint32_t vehi) { return wpn_mount_for_vehi(vehi); }

static int hold(vehweapon_t *w, const wpn_mount_t *m, unsigned held, int ticks, int *first, int *last) {
    vehweapon_shot_t shots[VEHWEAPON_MAX_SHOTS];
    int pulls = 0;
    if (first) *first = -1;
    for (int i = 0; i < ticks; i++) {
        int n = vehweapon_tick(w, m, &ident, held, -1.0f, shots, VEHWEAPON_MAX_SHOTS);
        if (n) { pulls++; if (first && *first < 0) *first = i; if (last) *last = i; }
    }
    return pulls;
}

static void warthog(void) {
    const wpn_mount_t *m = mount_of(2251);
    CHECK(m && m->weapon == WPN_TYPES && (m->flags & WPN_MOUNT_AIM_SCREEN) && m->marker_count[0] == 1, "the hog gun mount");
    if (!m) return;
    CHECK(NEAR(m->pitch_lo, -DEG(15), 1e-4f) && NEAR(m->pitch_hi, DEG(35), 1e-4f) && NEAR(m->yaw_hi - m->yaw_lo, 2.0f * 3.14159265f, 1e-3f),
          "aim bounds: yaw all round, pitch -15..35 degrees (%.3f %.3f)", m->pitch_lo, m->pitch_hi);
    CHECK(NEAR(m->aim_velocity, 3.14159265f / 30.0f, 1e-5f) && NEAR(m->aim_accel, DEG(600) / 900.0f, 1e-5f), "aiming velocity pi rad/s, acceleration 600 deg/s^2");
    vehweapon_t w;
    const float fwd[3] = { 1, 0, 0 };
    vehweapon_reset(&w, 7, m->weapon, fwd);
    /* aim behind: the yaw turns at most aim_velocity a tick and arrives without overshoot */
    const float back[3] = { -1, 0.001f, 0 };
    float yaw, pitch, prev = 0.0f, worst = 0.0f;
    int ticks = 0;
    for (; ticks < 120; ticks++) {
        vehweapon_aim(&w, m, &ident, back);
        vehweapon_local_angles(&ident, w.aim, &yaw, &pitch);
        float step = fabsf(yaw - prev);
        if (step > 3.14159265f) step = 6.2831853f - step;
        if (step > worst) worst = step;
        prev = yaw;
        if (fabsf(fabsf(yaw) - 3.14059265f) < 0.01f && fabsf(w.aim_vel[0]) < 1e-6f) break;
    }
    CHECK(worst <= m->aim_velocity + 1e-5f, "the yaw step never passes the velocity limit (%.4f)", worst);
    CHECK(ticks > 25 && ticks < 60, "a half turn takes about a second (%d ticks)", ticks);
    /* a desired pitch above the screen stops at its top */
    const float up[3] = { 0.2f, 0, 1 };
    for (int i = 0; i < 90; i++) vehweapon_aim(&w, m, &ident, up);
    vehweapon_local_angles(&ident, w.aim, &yaw, &pitch);
    CHECK(NEAR(pitch, DEG(35), 1e-3f), "pitch clipped at +35 degrees (%.3f)", pitch);
    /* the fire cadence ramps 8 -> 15 a second while held (weapons.c:1947, rof_accel per tick) */
    vehweapon_reset(&w, 7, m->weapon, fwd);
    int pulls = hold(&w, m, 1, 30, NULL, NULL);
    int later = hold(&w, m, 1, 30, NULL, NULL);
    CHECK(pulls >= 8 && pulls <= 15 && later >= pulls && later <= 15, "first second %d rounds, the next %d (8..15)", pulls, later);
    vehweapon_shot_t s[VEHWEAPON_MAX_SHOTS];
    vehweapon_reset(&w, 7, m->weapon, fwd);
    int n = vehweapon_tick(&w, m, &ident, 1, -1.0f, s, VEHWEAPON_MAX_SHOTS);
    CHECK(n == 1 && s[0].hitscan && s[0].projectile_def != WPN_NO_PROJECTILE && s[0].fire_sound != WPN_NONE, "one hitscan bullet with its fire sound");
    CHECK(n == 1 && NEAR(s[0].origin[0], 10.0f + m->marker[0][0][0], 1e-4f) && NEAR(s[0].origin[2], m->marker[0][0][2], 1e-4f), "from the primary trigger marker");
    CHECK(n == 1 && s[0].dir[0] > cosf(DEG(3)), "along the aim, inside the error cone");
    /* 9c AIM: with the barrel posed (the trigger node's skin matrix: a quarter turn left about the model z axis through the origin) the shot leaves the turned marker */
    vehweapon_frame_t posed = ident;
    posed.posed_ok[0] = 1;
    static const float quarter[12] = { 0, -1, 0, 0,  1, 0, 0, 0,  0, 0, 1, 0 };   /* row major 3x4: x -> y */
    memcpy(posed.posed[0], quarter, sizeof(quarter));
    vehweapon_reset(&w, 7, m->weapon, fwd);
    n = vehweapon_tick(&w, m, &posed, 1, -1.0f, s, VEHWEAPON_MAX_SHOTS);
    CHECK(n == 1 && NEAR(s[0].origin[0], 10.0f - m->marker[0][0][1], 1e-4f) && NEAR(s[0].origin[1], 20.0f + m->marker[0][0][0], 1e-4f) &&
          NEAR(s[0].origin[2], m->marker[0][0][2], 1e-4f), "from the posed primary trigger marker (%.3f %.3f %.3f)", n ? s[0].origin[0] : 0.0f, n ? s[0].origin[1] : 0.0f,
          n ? s[0].origin[2] : 0.0f);
}

static void banshee(void) {
    const wpn_mount_t *m = mount_of(2377);
    CHECK(m && !(m->flags & WPN_MOUNT_AIM_SCREEN) && (m->flags & WPN_MOUNT_CANNOT_ROTATE) && m->marker_count[0] == 2 && m->marker_count[1] == 1, "the Banshee mount");
    if (!m) return;
    vehweapon_t w;
    const float fwd[3] = { 1, 0, 0 }, aside[3] = { 0, 1, 0 };
    vehweapon_reset(&w, 9, m->weapon, fwd);
    for (int i = 0; i < 30; i++) vehweapon_aim(&w, m, &ident, aside);
    vehweapon_shot_t s[VEHWEAPON_MAX_SHOTS];
    int n = vehweapon_tick(&w, m, &ident, 1, 0.0f, s, VEHWEAPON_MAX_SHOTS);
    CHECK(n == 2 && !s[0].hitscan && fabsf(s[0].origin[1] - s[1].origin[1]) > 0.3f, "two bolts, one from each gun (%d)", n);
    CHECK(n == 2 && s[0].dir[0] > 0.999f && s[1].dir[0] > 0.999f, "no aiming screen: straight along the hull, whatever the aim");
    /* the fuel rod: a shot, then the magazine reloads and chambers 4 s (chamber time 4.0, must be chambered every shot) */
    vehweapon_reset(&w, 9, m->weapon, fwd);
    int first, last;
    int rods = hold(&w, m, 2, 240, &first, &last);
    CHECK(rods == 2 && first == 0 && last >= 119 && last <= 122, "two fuel rods in 8 s, 4 s apart (%d, at %d and %d)", rods, first, last);
}

static void scorpion_ghost_turret_wraith(void) {
    const wpn_mount_t *tank = mount_of(2430), *ghost = mount_of(2562), *turret = mount_of(2504), *wraith = mount_of(2595);
    CHECK(tank && ghost && turret && wraith, "mounts of the tank, ghost, turret and wraith");
    if (!tank || !ghost || !turret || !wraith) return;
    vehweapon_t w;
    const float fwd[3] = { 1, 0, 0 };
    int first, last;
    vehweapon_reset(&w, 1, tank->weapon, fwd);
    CHECK(hold(&w, tank, 1, 125, &first, &last) == 2 && last >= 119, "the tank cannon: a shell every 4 s (last at %d)", last);
    vehweapon_reset(&w, 1, tank->weapon, fwd);
    CHECK(hold(&w, tank, 2, 30, NULL, NULL) == 15, "the tank's machine gun: 15 a second, no magazine");
    vehweapon_reset(&w, 2, ghost->weapon, fwd);
    vehweapon_shot_t s[VEHWEAPON_MAX_SHOTS];
    CHECK(vehweapon_tick(&w, ghost, &ident, 1, 0.0f, s, VEHWEAPON_MAX_SHOTS) == 2, "the ghost fires both guns");
    vehweapon_reset(&w, 2, ghost->weapon, fwd);
    int pulls = hold(&w, ghost, 1, 30 * 12, NULL, NULL);
    CHECK(w.rounds >= 0 && w.rounds <= 50 && pulls > 50, "the ghost reloads its 50 at once and keeps firing (%d pulls in 12 s)", pulls);
    CHECK(ghost->pitch_lo < 0.0f && ghost->yaw_lo == 0.0f && ghost->yaw_hi == 0.0f, "the ghost guns pitch, never yaw");
    vehweapon_reset(&w, 3, turret->weapon, fwd);
    CHECK(vehweapon_tick(&w, turret, &ident, 1, 0.0f, s, VEHWEAPON_MAX_SHOTS) == 3, "the turret fires from its three markers");
    vehweapon_reset(&w, 4, wraith->weapon, fwd);
    pulls = hold(&w, wraith, 1, 30 * 30, &first, &last);
    CHECK(pulls >= 14 && pulls <= 16, "the mortar: 0.5 a second, a 0.3 s chamber every 10 (%d in 30 s)", pulls);
}

static void no_weapon(void) {
    vehweapon_t w;
    vehweapon_reset(&w, 1, WPN_PISTOL, NULL);
    vehweapon_shot_t s[4];
    CHECK(w.kind == 0xFFFF && vehweapon_tick(&w, wpn_mount_at(0), &ident, 3, -1.0f, s, 4) == 0, "a player kind is no vehicle weapon");
    vehweapon_reset(&w, 1, WPN_TYPES + 40, NULL);
    CHECK(w.kind == 0xFFFF, "a record past the table is none");
}

int main(int argc, char **argv) {
    if (argc < 2 || weapon_defs_load_file(argv[1]) != 0) {
        printf("FAIL: no v6 weapons.bin (%s)\n", argc > 1 ? argv[1] : "none");
        return 1;
    }
    CHECK(wpn_vehicle_weapon_count() == 6 && wpn_mount_count() == 7, "b40: six vehicle weapons, seven mounts (%u, %u)", wpn_vehicle_weapon_count(), wpn_mount_count());
    warthog();
    banshee();
    scorpion_ghost_turret_wraith();
    no_weapon();
    printf("%d checks\n%s\n", checks, failures ? "FAILED" : "ok");
    return failures != 0;
}
