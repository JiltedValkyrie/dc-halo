#include "vehicle_fx_density.h"
#include "dce_mem.h"

static int percent = VEHICLE_FX_PERCENT_MAX;

void vehicle_fx_set_percent(int p) {
    percent = p < VEHICLE_FX_PERCENT_MIN ? VEHICLE_FX_PERCENT_MIN : p > VEHICLE_FX_PERCENT_MAX ? VEHICLE_FX_PERCENT_MAX : p;
}

int vehicle_fx_percent(void) { return percent; }

float vehicle_fx_density(void) { return (float)percent * 0.01f; }

unsigned vehicle_fx_count(unsigned base, float density) {
    if (!base) return 0;
    if (density >= 1.0f) return base;
    unsigned n = (unsigned)((float)base * (density > 0.0f ? density : 0.0f) + 0.5f);
    if (n < 1) n = 1;
    return n > base ? base : n;
}

float vehicle_fx_period(float base, float density) {
    return density > 0.01f ? base / density : base * 100.0f;
}
