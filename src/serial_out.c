/* SERIAL LOG tier (serial_out.h, F-SERIAL-OFF). */
#include "serial_out.h"
#include "dce_mem.h"
#ifdef _arch_dreamcast
#include <kos/dbgio.h>
#else
static void dbgio_enable(void) {}
static void dbgio_disable(void) {}
#endif

static int serial_tier = SERIAL_BOOT;
static int serial_request = SERIAL_BOOT;
static int serial_floor = SERIAL_OFF;

/* The tier in force: the one asked for, never under the floor. */
static void serial_out_apply(void) {
    serial_tier = serial_request > serial_floor ? serial_request : serial_floor;
    if (serial_tier == SERIAL_OFF)
        dbgio_disable();
    else
        dbgio_enable();
}

void serial_out_set(int tier) {
    serial_request = tier;
    serial_out_apply();
}
void serial_out_floor(int tier) {
    serial_floor = tier;
    serial_out_apply();
}
int serial_out_tier(void) { return serial_tier; }
void serial_out_pause(void) { dbgio_disable(); }
void serial_out_resume(void) {
    if (serial_tier != SERIAL_OFF) dbgio_enable();
}
