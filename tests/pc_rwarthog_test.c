/* Host unit tests for src/pc_rwarthog.h: Rocket Warthog 3-rocket salvo cadence, 4.0 s
 * chamber reload audio & unoccupied chamber tick, OpenCE-exact HUD rounds/reserve state,
 * trigger rumble fade constants, and 16-bit Halo PC ScenarioVehicleMultiplayerSpawnFlags. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "objfunc.h"
#include "pc_rwarthog.h"

static int failures;
#define CHECK(c) do { \
    if (!(c)) { \
        failures++; \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
    } \
} while (0)

static void test_tag_constants(void) {
    CHECK(PC_RWARTHOG_MAG_CAPACITY == 3);
    CHECK(PC_RWARTHOG_ROUNDS_RELOADED == 3);
    CHECK(PC_RWARTHOG_ROUNDS_PER_SHOT == 1);
    CHECK(PC_RWARTHOG_SHOT_INTERVAL_TICKS == 25u);
    CHECK(PC_RWARTHOG_CHAMBER_TICKS == 120u);
    CHECK(PC_RWARTHOG_BURST_SPAN_TICKS == 50u);
    CHECK(PC_RWARTHOG_CYCLE_TICKS == 171u);
    CHECK(fabsf(PC_RWARTHOG_PROJ_V0 - 0.40f) < 1e-6f);
    CHECK(fabsf(PC_RWARTHOG_PROJ_VF - 0.33333334f) < 1e-6f);
    CHECK(fabsf(PC_RWARTHOG_BLAST_DMG_MIN - 80.0f) < 1e-6f);
    CHECK(fabsf(PC_RWARTHOG_BLAST_DMG_HI - 330.0f) < 1e-6f);
    CHECK(fabsf(PC_RWARTHOG_BLAST_IMPULSE - 6.0f) < 1e-6f);
    CHECK(PC_RWARTHOG_HUD_AIM_SEQ == 16u);
    CHECK(PC_RWARTHOG_HUD_RELOAD_SEQ == 9u);
    CHECK(PC_RWARTHOG_HUD_RELOAD_FRAMES == 5u);
    CHECK(PC_RWARTHOG_HUD_RESERVE == 9999);
    CHECK(PC_RWARTHOG_RUMBLE_LOW_FADE == OBJFUNC_TRANSITION_COSINE);
    CHECK(PC_RWARTHOG_RUMBLE_HIGH_FADE == OBJFUNC_TRANSITION_VERY_EARLY);
    CHECK(pc_rwarthog_is_vehicle_name("vehicles\\rwarthog\\rwarthog"));
    CHECK(!pc_rwarthog_is_vehicle_name("vehicles\\warthog\\mp_warthog"));
    CHECK(pc_rwarthog_mask_has(1u << 3, 3u));
    CHECK(!pc_rwarthog_mask_has(1u << 3, 2u));
    CHECK(!pc_rwarthog_mask_has(0xFFFFFFFFu, 32u));
    CHECK(pc_rwarthog_is_gun_name("vehicles\\rwarthog\\rwarthog_gun"));
    CHECK(!pc_rwarthog_is_gun_name("vehicles\\warthog\\warthog_gun"));
}

static void test_salvo_and_chamber_reload(void) {
    pc_rwarthog_burst_t b;
    pc_rwarthog_burst_reset(&b);
    CHECK(b.rounds == 3 && b.mag_state == PC_RWARTHOG_MAG_IDLE);

    int fire_ticks[8] = { 0 };
    int nfire = 0, reload_starts = 0, reload_dones = 0;
    int reload_start_tick = -1, reload_done_tick = -1;

    for (int t = 0; t <= 200; t++) {
        const uint8_t prev = b.mag_state;
        const unsigned ev = pc_rwarthog_burst_tick(&b, 1);
        if (ev & PC_RWARTHOG_EV_FIRED) {
            if (nfire < 8)
                fire_ticks[nfire] = t;
            nfire++;
        }
        if (ev & PC_RWARTHOG_EV_RELOAD_START) {
            reload_starts++;
            reload_start_tick = t;
            CHECK(pc_rwarthog_reload_started(prev, b.mag_state));
        } else {
            CHECK(!pc_rwarthog_reload_started(prev, b.mag_state));
        }
        if (ev & PC_RWARTHOG_EV_RELOAD_DONE) {
            reload_dones++;
            reload_done_tick = t;
        }
    }
    CHECK(nfire >= 5);
    CHECK(fire_ticks[0] == 0);
    CHECK(fire_ticks[1] == 25);
    CHECK(fire_ticks[2] == 50);
    CHECK(reload_starts == 1 && reload_start_tick == 51);
    CHECK(reload_dones == 1 && reload_done_tick == 171);
    CHECK(fire_ticks[3] == 171);
    CHECK(fire_ticks[4] == 196);
}

static void test_hud_and_unoccupied_chamber(void) {
    pc_rwarthog_pod_hud_t pod;
    int hmag = -1, hres = -1;

    /* 3 rockets idle: no low-ammo warning, no reload bar */
    pc_rwarthog_pod_hud(3, 3, PC_RWARTHOG_MAG_IDLE, 0u, 120u, 0, &pod);
    pc_rwarthog_hud_rounds(3, 3, PC_RWARTHOG_MAG_IDLE, 9999, &hmag, &hres);
    CHECK(pod.mag == 3 && !pod.reloading && pod.can_fire);
    CHECK(hmag == 3 && hres == 9999);
    CHECK(!(hres && hmag <= PC_RWARTHOG_HUD_LOADED_CUTOFF));
    CHECK(!pc_rwarthog_needs_chamber_tick(PC_RWARTHOG_MAG_IDLE, 3, 3));

    /* 1 rocket idle: XH_FLASH_AMMO (should reload) triggers because reserve == 9999 */
    pc_rwarthog_pod_hud(1, 3, PC_RWARTHOG_MAG_IDLE, 0u, 120u, 0, &pod);
    pc_rwarthog_hud_rounds(1, 3, PC_RWARTHOG_MAG_IDLE, 9999, &hmag, &hres);
    CHECK(pod.mag == 1 && !pod.reloading && pod.can_fire);
    CHECK(hmag == 1 && hres == 9999);
    CHECK(hres && hmag <= PC_RWARTHOG_HUD_LOADED_CUTOFF);
    CHECK(!pc_rwarthog_needs_chamber_tick(PC_RWARTHOG_MAG_IDLE, 1, 3));

    /* 0 rockets idle (just fired 3rd rocket, gunner exits before next tick): needs tick! */
    CHECK(pc_rwarthog_needs_chamber_tick(PC_RWARTHOG_MAG_IDLE, 0, 3));
    CHECK(!pc_rwarthog_needs_chamber_tick(PC_RWARTHOG_MAG_IDLE, 0, 0)); /* chain gun: mag_max 0 */

    /* Mid-chambering (60 of 120 ticks left): reloading=1, progress=0.5, hud rounds_loaded=3
     * so XH_FLASH_AMMO turns OFF and only XH_RELOAD (seq 9) renders (OpenCE parity). */
    pc_rwarthog_pod_hud(3, 3, PC_RWARTHOG_MAG_CHAMBERING, 60u, 120u, 0, &pod);
    pc_rwarthog_hud_rounds(3, 3, PC_RWARTHOG_MAG_CHAMBERING, 0, &hmag, &hres);
    CHECK(pod.mag == 0 && pod.reloading && !pod.can_fire && pod.reload_ticks == 60u);
    CHECK(fabsf(pod.reload_progress - 0.5f) < 1e-5f);
    CHECK(hmag == 3 && hres == PC_RWARTHOG_HUD_RESERVE);
    CHECK(!(hres && hmag <= PC_RWARTHOG_HUD_LOADED_CUTOFF));
    CHECK(pc_rwarthog_needs_chamber_tick(PC_RWARTHOG_MAG_CHAMBERING, 3, 3));
}

static void test_pc_spawn_flags_and_custom_filter(void) {
    /* Vanilla Xbox/H2 msf == 0 passes through untouched */
    CHECK(pc_vehicle_placement_allowed(MP_VEH_SET_DEFAULT, MP_VEH_WARTHOG, 0, 0, 0u, MP_GT_SLAYER));
    CHECK(pc_vehicle_placement_allowed(MP_VEH_SET_DEFAULT, MP_VEH_WARTHOG, 0, 1, 0u, MP_GT_SLAYER));
    CHECK(!pc_vehicle_placement_allowed(MP_VEH_SET_NONE, MP_VEH_ROCKET_WARTHOG, 0, 1, 0x0F0Fu, MP_GT_SLAYER));

    /* Infinity Warthog / Rocket Warthog: default in CTF/King/Oddball (bits 1..3), allowed in all */
    const uint16_t inf_hog_msf = PC_VEH_MSF_CTF_DEFAULT | PC_VEH_MSF_KING_DEFAULT
        | PC_VEH_MSF_ODDBALL_DEFAULT | PC_VEH_MSF_ALLOWED_MASK;
    CHECK(!pc_vehicle_placement_allowed(MP_VEH_SET_DEFAULT, MP_VEH_ROCKET_WARTHOG, 0, 1, inf_hog_msf, MP_GT_SLAYER));
    CHECK(pc_vehicle_placement_allowed(MP_VEH_SET_DEFAULT, MP_VEH_ROCKET_WARTHOG, 0, 1, inf_hog_msf, MP_GT_CTF));
    CHECK(pc_vehicle_placement_allowed(MP_VEH_SET_DEFAULT, MP_VEH_ROCKET_WARTHOG, 0, 1, inf_hog_msf, MP_GT_KING));
    CHECK(pc_vehicle_placement_allowed(MP_VEH_SET_DEFAULT, MP_VEH_ROCKET_WARTHOG, 0, 1, inf_hog_msf, MP_GT_ODDBALL));

    /* Death Island extra CTF Scorpion (ctf_default + all allowed) */
    const uint16_t di_ctf_tank = PC_VEH_MSF_CTF_DEFAULT | PC_VEH_MSF_ALLOWED_MASK;
    CHECK(!pc_vehicle_placement_allowed(MP_VEH_SET_DEFAULT, MP_VEH_SCORPION, 0, 1, di_ctf_tank, MP_GT_SLAYER));
    CHECK(pc_vehicle_placement_allowed(MP_VEH_SET_DEFAULT, MP_VEH_SCORPION, 0, 1, di_ctf_tank, MP_GT_CTF));
    CHECK(pc_vehicle_placement_allowed(MP_VEH_SET_TANK, MP_VEH_SCORPION, 0, 1, di_ctf_tank, MP_GT_SLAYER));

    /* Timberland King: msf has slayer/ctf/oddball default, NO king default -> 0 in King */
    const uint16_t timb_msf = PC_VEH_MSF_SLAYER_DEFAULT | PC_VEH_MSF_CTF_DEFAULT
        | PC_VEH_MSF_ODDBALL_DEFAULT | PC_VEH_MSF_ALLOWED_MASK;
    CHECK(!pc_vehicle_placement_allowed(MP_VEH_SET_DEFAULT, MP_VEH_ROCKET_WARTHOG, 0, 1, timb_msf, MP_GT_KING));
    CHECK(pc_vehicle_placement_allowed(MP_VEH_SET_DEFAULT, MP_VEH_ROCKET_WARTHOG, 0, 1, timb_msf, MP_GT_SLAYER));

    /* Custom per-team vehicle filter picks default-flagged slots before allowed-only slots */
    const pc_vehicle_placement_info_t pl[4] = {
        { MP_VEH_ROCKET_WARTHOG, 0, PC_VEH_MSF_SLAYER_ALLOWED, 0u, 0u },
        { MP_VEH_ROCKET_WARTHOG, 0, PC_VEH_MSF_SLAYER_DEFAULT | PC_VEH_MSF_SLAYER_ALLOWED, 0u, 0u },
        { MP_VEH_ROCKET_WARTHOG, 1, PC_VEH_MSF_SLAYER_ALLOWED, 0u, 0u },
        { MP_VEH_ROCKET_WARTHOG, 1, PC_VEH_MSF_SLAYER_DEFAULT | PC_VEH_MSF_SLAYER_ALLOWED, 0u, 0u },
    };
    const uint8_t team_set[2] = { PC_VEH_SET_CUSTOM, PC_VEH_SET_CUSTOM };
    uint8_t counts[MP_VEH_TYPES] = { 0 };
    counts[MP_VEH_ROCKET_WARTHOG] = 1u;
    const uint64_t m1 = pc_vehicle_filter_placements(pl, 4u, MP_VEH_SET_DEFAULT, team_set, counts, 0, 1, MP_GT_SLAYER);
    CHECK(m1 == ((1ull << 1) | (1ull << 3))); /* default-flagged slots 1 & 3 picked first */
    counts[MP_VEH_ROCKET_WARTHOG] = 2u;
    const uint64_t m2 = pc_vehicle_filter_placements(pl, 4u, MP_VEH_SET_DEFAULT, team_set, counts, 0, 1, MP_GT_SLAYER);
    CHECK(m2 == 0xFull); /* all 4 slots filled when limit == 2 per team */
}

int main(void) {
    test_tag_constants();
    test_salvo_and_chamber_reload();
    test_hud_and_unoccupied_chamber();
    test_pc_spawn_flags_and_custom_filter();
    printf("pc_rwarthog_test: %d failures\n", failures);
    return failures != 0;
}
