/* 9c_hog_passenger_fire: src/seat_fire.h, the player's own weapon in a vehicle seat (run by tests/test_seat_fire.py, which prepends gameplay.c's gameplay_seat_clip_aim).
 * The seat rule (units.c:2390 / :8151 / :3105-3127), the aim clip (units.c:7543) and FIREFIGHT's unlimited ammo with the campaign's spending unchanged (weapons.c:1546, :2636, :2793). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "seat_fire.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* weapon kinds as weapon.h numbers them (WPN_*): only the bit positions matter here */
enum { K_PISTOL = 0, K_RIFLE = 1, K_PLASMA_PISTOL = 2, K_NEEDLER = 3, K_PLASMA_RIFLE = 4, K_SHOTGUN = 5, K_SNIPER = 6, K_ROCKET = 7 };
#define BIT(k) (uint16_t)(1u << (k))

static void seat_rule(void) {
    /* the cyborg's W-passenger lists 11 labels (every hand weapon of a30's palette); the marine's only ar sg sr ne pr; W-driver and W-gunner none */
    const uint16_t passenger = BIT(K_PISTOL) | BIT(K_RIFLE) | BIT(K_PLASMA_PISTOL) | BIT(K_NEEDLER) | BIT(K_PLASMA_RIFLE) | BIT(K_SHOTGUN) | BIT(K_SNIPER) | BIT(K_ROCKET);
    const uint16_t marine_passenger = BIT(K_RIFLE) | BIT(K_SHOTGUN) | BIT(K_SNIPER) | BIT(K_NEEDLER) | BIT(K_PLASMA_RIFLE);
    const uint16_t driver = 0, gunner = 0;
    CHECK(seat_fire_allowed(passenger, K_RIFLE, 0, 0, 1), "passenger seat, rifle: fires");
    CHECK(seat_fire_allowed(passenger, K_PISTOL, 0, 0, 1), "passenger seat, pistol: fires");
    CHECK(!seat_fire_allowed(marine_passenger, K_PISTOL, 0, 0, 1), "a seat whose classes do not list the pistol: no fire");
    CHECK(!seat_fire_allowed(driver, K_RIFLE, 1, 0, 1), "driver seat: no own weapon");
    CHECK(!seat_fire_allowed(passenger, K_RIFLE, 1, 0, 1), "at the wheel: no own weapon, whatever the row");
    CHECK(!seat_fire_allowed(gunner, K_RIFLE, 0, 1, 1), "gunner seat: the vehicle gun, not his own");
    CHECK(!seat_fire_allowed(passenger, K_RIFLE, 0, 1, 1), "on the gun: no own weapon, whatever the row");
    CHECK(!seat_fire_allowed(passenger, K_RIFLE, 0, 0, 0), "the enter / exit clip runs: busy (units.c:5998)");
    CHECK(!seat_fire_allowed(passenger, 16u, 0, 0, 1) && !seat_fire_can_use(0xffffu, 99u), "no weapon / out of range: no fire");
    /* unit_weapon_next_index at the seat */
    CHECK(seat_fire_ready(marine_passenger, K_RIFLE, K_PISTOL) == K_RIFLE, "the weapon in hand first when usable");
    CHECK(seat_fire_ready(marine_passenger, K_PISTOL, K_RIFLE) == K_RIFLE, "else the other carried one");
    CHECK(seat_fire_ready(marine_passenger, K_PISTOL, K_PLASMA_PISTOL) == -1, "none usable: put away");
    CHECK(seat_fire_ready(marine_passenger, K_PISTOL, -1) == -1, "one weapon, unusable: put away");
    CHECK(seat_fire_switch_ok(passenger, K_PISTOL) && !seat_fire_switch_ok(marine_passenger, K_PISTOL) && !seat_fire_switch_ok(passenger, -1), "a switch reaches a usable weapon only");
}

static void aim_clip(void) {
    gameplay_seat_fire_t s;
    memset(&s, 0, sizeof(s));
    s.forward[0] = 1.0f; s.left[1] = 1.0f; s.up[2] = 1.0f;
    s.bounds[0] = -1.5707963f; s.bounds[1] = 1.5707963f; s.bounds[2] = -0.3926991f; s.bounds[3] = 0.5235988f;   /* the W-passenger rifle class: yaw +-90, pitch -22.5 .. +30 */
    s.aim = 1;
    float in[3] = { 0.8f, 0.6f, 0.0f };
    CHECK(!seat_fire_clip_dir(&s, in) && in[0] == 0.8f && in[1] == 0.6f, "inside the aiming screen: the look direction unchanged");
    float back[3] = { -0.99995f, 0.01f, 0.0f };
    CHECK(seat_fire_clip_dir(&s, back) && fabsf(back[0]) < 1e-3f && fabsf(back[1] - 1.0f) < 1e-3f, "looking back: clipped to the left yaw bound (%.3f %.3f %.3f)", back[0], back[1], back[2]);
    float up[3] = { 0.70710678f, 0.0f, 0.70710678f };
    CHECK(seat_fire_clip_dir(&s, up) && fabsf(up[2] - 0.5f) < 1e-3f && fabsf(up[0] - 0.8660254f) < 1e-3f, "45 up: 30 up");
    float down[3] = { 0.70710678f, 0.0f, -0.70710678f };
    CHECK(seat_fire_clip_dir(&s, down) && fabsf(down[2] + 0.3826834f) < 1e-3f, "45 down: 22.5 down");
    CHECK(fabsf(down[0] * down[0] + down[1] * down[1] + down[2] * down[2] - 1.0f) < 1e-3f, "the clipped direction stays unit length");
    /* the seat turned 90 degrees left in the world (the hog faces +y): the screen turns with it */
    memset(&s.forward, 0, sizeof(s.forward)); memset(&s.left, 0, sizeof(s.left));
    s.forward[1] = 1.0f; s.left[0] = -1.0f;
    float world_back[3] = { 0.01f, -0.99995f, 0.0f };   /* behind the hog, a little to its right */
    CHECK(seat_fire_clip_dir(&s, world_back) && fabsf(world_back[0] - 1.0f) < 1e-3f && fabsf(world_back[1]) < 1e-3f, "in the seat frame: clipped to the right yaw bound (%.3f %.3f)", world_back[0], world_back[1]);
    s.aim = 0;
    float any[3] = { -1.0f, 0.0f, 0.0f };
    CHECK(!seat_fire_clip_dir(&s, any) && any[0] == -1.0f, "a class with no aiming screen: never clipped");
}

/* one trigger pull and one empty-magazine reload as weapon.c spends them, then what level.c keeps (seat_fire_unlimited -> seat_fire_keep_ammo) */
typedef struct { int mag, reserve; float age; } gun_t;
static gun_t frame(gun_t g, int firefight, int seated_fire, int fire, int reload) {
    const seat_fire_ammo_t before = { g.mag, g.reserve, g.age };
    if (fire && g.mag > 0) { g.mag--; g.age += 0.01f; }                  /* weapons.c:2636 rounds_loaded, :2793 a player's weapon ages */
    if (reload) { int n = g.reserve < 32 ? g.reserve : 32; g.reserve -= n - g.mag; g.mag = n; }   /* weapons.c:1546 rounds_total */
    if (seat_fire_unlimited(firefight, seated_fire)) seat_fire_keep_ammo(&before, &g.mag, &g.reserve, &g.age);
    return g;
}

static void ammo(void) {
    CHECK(seat_fire_unlimited(1, 1) && !seat_fire_unlimited(0, 1) && !seat_fire_unlimited(1, 0) && !seat_fire_unlimited(0, 0), "unlimited: FIREFIGHT passenger only");
    gun_t ff = { 32, 64, 0.2f }, camp = ff, foot = ff;
    for (int i = 0; i < 40; i++) { ff = frame(ff, 1, 1, 1, 0); camp = frame(camp, 0, 1, 1, 0); foot = frame(foot, 1, 0, 1, 0); }
    CHECK(ff.mag == 32 && ff.reserve == 64 && ff.age == 0.2f, "FIREFIGHT passenger: 40 pulls spend nothing (%d %d %.2f)", ff.mag, ff.reserve, ff.age);
    CHECK(camp.mag == 0 && camp.reserve == 64 && camp.age > 0.2f, "campaign passenger: the magazine and the battery are spent as OpenCE (%d %d)", camp.mag, camp.reserve);
    CHECK(foot.mag == 0, "FIREFIGHT on foot: spent as before");
    camp = frame(camp, 0, 1, 0, 1);
    CHECK(camp.mag == 32 && camp.reserve == 32, "campaign passenger: the reload takes the reserve (%d %d)", camp.mag, camp.reserve);
    gun_t empty = { 0, 64, 0.0f };
    empty = frame(empty, 1, 1, 0, 1);
    CHECK(empty.mag == 32 && empty.reserve == 64, "FIREFIGHT passenger, an empty magazine: the reload fills it and the reserve stays (%d %d)", empty.mag, empty.reserve);
}

int main(void) {
    seat_rule();
    aim_clip();
    ammo();
    if (failures) { printf("seat_fire_test: %d failed\n", failures); return 1; }
    printf("seat_fire_test: ok\n");
    return 0;
}
