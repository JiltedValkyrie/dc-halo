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

void serial_out_set(int tier) {
    serial_tier = tier;
    if (tier == SERIAL_OFF) dbgio_disable();
    else dbgio_enable();
}
int serial_out_tier(void) { return serial_tier; }
void serial_out_pause(void) { dbgio_disable(); }
void serial_out_resume(void) {
    if (serial_tier != SERIAL_OFF) dbgio_enable();
}
