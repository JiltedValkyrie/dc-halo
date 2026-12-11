#include <string.h>
#include "sndclass.h"
#include "dce_mem.h"

static const char *const names[SNDCLASS_COUNT] = {
    "projectile_impact", "projectile_detonation", "", "", "weapon_fire", "weapon_ready", "weapon_reload", "weapon_empty", "weapon_charge", "weapon_overheat", "weapon_idle", "", "",
    "object_impacts", "particle_impacts", "slow_particle_impacts", "", "", "unit_footsteps", "unit_dialog", "", "", "vehicle_collision", "vehicle_engine", "", "", "device_door",
    "device_force_field", "device_machinery", "device_nature", "device_computers", "", "music", "ambient_nature", "ambient_machinery", "ambient_computers", "", "", "",
    "first_person_damage", "", "", "", "", "scripted_dialog_player", "scripted_effect", "scripted_dialog_other", "scripted_dialog_force_unspatialized", "", "", "game_event",
};
static float gain[SNDCLASS_COUNT], desired[SNDCLASS_COUNT];
static int left[SNDCLASS_COUNT];
static int ready;
static float frame_acc;   // sndclass_frame: seconds not yet turned into ticks

void sndclass_reset(void) {
    for (int i = 0; i < SNDCLASS_COUNT; i++) { gain[i] = desired[i] = 1.0f; left[i] = 0; }
    ready = 1;
    frame_acc = 0.0f;
}

void sndclass_set_gain(const char *name, float g, int ticks) {
    if (!ready) sndclass_reset();
    if (!name) return;
    if (!(g > 0.0f)) g = 0.0f;
    if (g > 1.0f) g = 1.0f;
    for (int i = 0; i < SNDCLASS_COUNT; i++)
        if (names[i][0] && strstr(names[i], name)) { desired[i] = g; left[i] = ticks < 0 ? 0 : ticks; }
}

void sndclass_update(unsigned ticks) {
    if (!ready) sndclass_reset();
    if (!ticks) return;
    for (int i = 0; i < SNDCLASS_COUNT; i++) {
        if (left[i] > (int)ticks) {
            gain[i] += (float)ticks / (float)left[i] * (desired[i] - gain[i]);
            left[i] -= (int)ticks;
        } else {
            gain[i] = desired[i];
            left[i] = 0;
        }
    }
}

void sndclass_frame(float dt) {
    if (!(dt > 0.0f)) return;
    frame_acc += dt;
    unsigned steps = (unsigned)(frame_acc * 30.0f + 0.001f);
    if (!steps) return;
    frame_acc -= (float)steps / 30.0f;
    if (steps > 30u) { steps = 30u; frame_acc = 0.0f; }   // a stall of more than a second: one second of the ramp
    sndclass_update(steps);
}

void sndclass_save(float out[SNDCLASS_COUNT]) {
    if (!ready) sndclass_reset();
    for (int i = 0; i < SNDCLASS_COUNT; i++) out[i] = desired[i];
}

void sndclass_restore(const float in[SNDCLASS_COUNT], int ticks) {
    if (!ready) sndclass_reset();
    for (int i = 0; i < SNDCLASS_COUNT; i++) { desired[i] = in[i]; left[i] = ticks < 0 ? 0 : ticks; }
}

float sndclass_gain(unsigned cls) {
    if (!ready) sndclass_reset();
    return cls < SNDCLASS_COUNT ? gain[cls] : 1.0f;
}

const char *sndclass_name(unsigned cls) { return cls < SNDCLASS_COUNT ? names[cls] : ""; }
