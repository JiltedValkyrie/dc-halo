/* Host harness for level.c's Banshee pilot trigger (vehicle_pilot_fire and its state): tests/test_banshee_pilot_fire.py copies those functions out of src/level.c
 * between the markers below into a generated file that #includes this one, so the real code runs against the real gameplay_t / wpn_ai_fire_t.
 * Scenarios tick the pilot 30 Hz with a fixed random stream and count bolts, rods and bursts. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gameplay.h"
#include "vehicle.h"
#include "weapon.h"
#include <sh4zam/shz_sh4zam.h>

static gameplay_t gameplay;
/* stubs: the real ones need the whole gameplay tables; Normal rows are 1.0, factions: the player's (GP_HUMAN) against everybody else */
int gameplay_factions_hostile(const gameplay_t *g, unsigned a, unsigned b) { (void)g; return a != b && (a == GP_HUMAN || b == GP_HUMAN); }
float wpn_difficulty_team(unsigned row, int difficulty, int enemy) { (void)row; (void)difficulty; (void)enemy; return 1.0f; }
static uint32_t rng_state = 12345u;
float gameplay_random_unit(gameplay_t *g) { (void)g; rng_state = rng_state * 1664525u + 1013904223u; return (float)(rng_state >> 8) / 16777216.0f; }
static int player_vehicle = -1;
#include PILOT_CODE   /* generated: the statics, vehicle_pilot_reset, vehicle_pilot_allow_special, vehicle_pilot_fire */

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static wpn_ai_fire_t banshee(void) {
    wpn_ai_fire_t p;
    memset(&p, 0, sizeof(p));
    p.rate_of_fire = 4.0f; p.weapon_damage_modifier = 0.5f; p.special_fire_mode = WPN_SPECIAL_SECONDARY_TRIGGER;
    p.burst_duration_lo = 1.0f; p.burst_duration_hi = 1.25f; p.burst_separation_lo = 0.6f; p.burst_separation_hi = 0.8f;
    p.new_target_pattern_time = 1.0f;
    p.new_target = (wpn_ai_pattern_t){ 0.75f, 1.5f, 1.0f, 2.0f };
    p.moving = (wpn_ai_pattern_t){ 0.75f, 1.0f, 0.0f, 2.0f };
    return p;
}

int main(void) {
    wpn_ai_fire_t p = banshee();
    vehicle_t v;
    memset(&v, 0, sizeof(v));
    vehicle_pilot_reset_all();
    gameplay.actors[3].occupied = 1; gameplay.actors[3].last_seen = 1.0f; gameplay.actors[3].target = -1;
    int rod_bursts = 0, last_rod = -100, bolts = 0, rods = 0, first_rod = -1, gap_min = 1000, last_bolt = -1000;
    /* a30 Normal: 60 s of a target in range and aligned, the Banshee strafing, the player in a Warthog (a vehicle: rods allowed) */
    player_vehicle = 2;
    for (int t = 0; t < 1800; t++) {
        const int held = vehicle_pilot_fire(0, &v, 3, &p, 1, t % 150 != 0);   /* a new strafing charge every 5 s */
        if (held & 1) { bolts++; if (t - last_bolt < gap_min && last_bolt >= 0) gap_min = t - last_bolt; last_bolt = t; }
        if (held & 2) { rods++; if (first_rod < 0) first_rod = t; if (t - last_rod > 1) rod_bursts++; last_rod = t; }
        CHECK(!((held & 1) && (held & 2)), "tick %d: both triggers", t);
    }
    printf("60 s strafing, player in a vehicle: %d rod bursts, %d bolt pulls, %d rod ticks, first rod at tick %d, shortest bolt gap %d\n", rod_bursts, bolts, rods, first_rod, gap_min);
    CHECK(gap_min >= 8 || gap_min == 1000, "bolt pulls are 8 ticks apart at least (%d)", gap_min);
    CHECK(rod_bursts >= 2 && rod_bursts <= 4, "rod bursts in 60 s: %d (10-11.5 s delay, 3 strafing charges of 5 s between rods: one per 15-20 s)", rod_bursts);
    CHECK(bolts > 100 && bolts < 170, "bolt pulls in 60 s: %d (about 1.8 s per burst cycle, 4-5 pulls of 8 ticks in a 33 tick burst)", bolts);
    CHECK(gameplay.actors[3].fire.damage_mod == 0.5f || gameplay.actors[3].fire.damage_mod == 0.0f, "damage modifier 0.5");
    /* the player on foot: no rod ever */
    vehicle_pilot_reset_all(); player_vehicle = -1; rods = 0;
    for (int t = 0; t < 1800; t++) if (vehicle_pilot_fire(0, &v, 3, &p, 1, 1) & 2) rods++;
    CHECK(rods == 0, "no fuel rod at a lone player on foot (%d)", rods);
    /* not strafing: no rod, bolts only */
    vehicle_pilot_reset_all(); player_vehicle = 2; rods = 0;
    for (int t = 0; t < 1800; t++) if (vehicle_pilot_fire(0, &v, 3, &p, 1, 0) & 2) rods++;
    CHECK(rods == 0, "no rod outside a strafing run (%d)", rods);
    /* the clocks run with no target: 400 ticks (13 s) with fire = 0 then a strafe: the delay is already spent */
    vehicle_pilot_reset_all(); player_vehicle = 2;
    vehicle_pilot_fire(0, &v, 3, &p, 1, 1);   /* the first call sets the delay (10-11.5 s) */
    for (int t = 0; t < 400; t++) vehicle_pilot_fire(0, &v, 3, &p, 0, 0);
    CHECK(vehicle_pilot_special[0] == 0, "the special fire delay ran out while the pilot had no target (%d)", vehicle_pilot_special[0]);
    /* after a rod: three strafing charges have to begin before the next */
    CHECK(vehicle_pilot_deny[0] == 3, "deny attempts 3 after the rod was chosen (%d)", vehicle_pilot_deny[0]);
    vehicle_pilot_fire(0, &v, 3, &p, 0, 1);
    CHECK(vehicle_pilot_deny[0] == 2, "a strafing charge began: 2 left (%d)", vehicle_pilot_deny[0]);
    /* a new vehicle in the slot */
    vehicle_pilot_reset(0);
    CHECK(vehicle_pilot_burst[0] == 0 && vehicle_pilot_special[0] == 0 && vehicle_pilot_sec[0] == 0 && vehicle_pilot_deny[0] == 0, "reset clears the state");
    /* patterns: the first second of a target uses the new target pattern (duration x0.75), a fast Banshee the moving one */
    vehicle_pilot_reset_all(); player_vehicle = 2;
    vehicle_pilot_fire(0, &v, 3, &p, 1, 0);
    CHECK(vehicle_pilot_pat[0] == 1, "a target younger than 1 s: the new target pattern (%d)", vehicle_pilot_pat[0]);
    CHECK(vehicle_pilot_burst[0] >= 20 && vehicle_pilot_burst[0] <= 28, "burst 1.0-1.25 s x0.75 = 22-28 ticks truncated (%d)", vehicle_pilot_burst[0]);
    vehicle_pilot_reset_all();
    for (int t = 0; t < 40; t++) vehicle_pilot_fire(0, &v, 3, &p, 0, 0);   /* the target exists but alignment fails: the clock still counts */
    v.vel[0] = 1.2f;   /* 1.44 > 1 wu per tick squared */
    vehicle_pilot_fire(0, &v, 3, &p, 1, 0);
    CHECK(vehicle_pilot_pat[0] == 2, "an old target and speed over 1 wu per tick: the moving pattern (%d)", vehicle_pilot_pat[0]);
    printf("%d failures\n", failures);
    return failures != 0;
}
