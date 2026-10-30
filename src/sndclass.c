#include <string.h>
#include "sndclass.h"

static const char *const names[SNDCLASS_COUNT] = {
    "projectile_impact", "projectile_detonation", "", "", "weapon_fire", "weapon_ready", "weapon_reload", "weapon_empty", "weapon_charge", "weapon_overheat", "weapon_idle", "", "",
    "object_impacts", "particle_impacts", "slow_particle_impacts", "", "", "unit_footsteps", "unit_dialog", "", "", "vehicle_collision", "vehicle_engine", "", "", "device_door",
    "device_force_field", "device_machinery", "device_nature", "device_computers", "", "music", "ambient_nature", "ambient_machinery", "ambient_computers", "", "", "",
    "first_person_damage", "", "", "", "", "scripted_dialog_player", "scripted_effect", "scripted_dialog_other", "scripted_dialog_force_unspatialized", "", "", "game_event",
};
static float gain[SNDCLASS_COUNT], desired[SNDCLASS_COUNT];
static int left[SNDCLASS_COUNT];
static int ready;

void sndclass_reset(void) {
    for (int i = 0; i < SNDCLASS_COUNT; i++) { gain[i] = desired[i] = 1.0f; left[i] = 0; }
    ready = 1;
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

float sndclass_gain(unsigned cls) {
    if (!ready) sndclass_reset();
    return cls < SNDCLASS_COUNT ? gain[cls] : 1.0f;
}

const char *sndclass_name(unsigned cls) { return cls < SNDCLASS_COUNT ? names[cls] : ""; }
