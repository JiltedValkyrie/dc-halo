/* SERIAL LOG tier (F-SERIAL-OFF, 2026-12-05: a campaign on hardware stalls on the cable's 87 us a byte, there is no cable detect, so a PARITYTEST / dev image boots with the serial OFF; Lead ruling: a tester / release image boots at ERRORS).
 * OFF: dbgio_disable (KOS kernel/debug/dbgio.c: every write returns before the UART, nothing is sent). ERRORS: the QUIET tier (serial_tier.h: errors and one-line summaries).
 * FULL: every row (SERIAL_VERBOSE's gate rows; FLOOD, a PARITYTEST image's 4th step, adds serial_tier.h's flood rows). The boot tier is SERIAL_BOOT (Makefile, from the name: tester 1, PARITYTEST / unnumbered 0;
 * `make SERIAL_BOOT=2` for a Flycast / Parity run). A dev image's DEBUG > SERIAL LOG changes it for the session. The crash page and MEMORY LOG / LOG ON SCREEN read every row whatever the tier. */
#ifndef SERIAL_OUT_H
#define SERIAL_OUT_H

#ifndef SERIAL_BOOT
#define SERIAL_BOOT 0
#endif

enum { SERIAL_OFF, SERIAL_ERRORS, SERIAL_FULL, SERIAL_FLOOD };

#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0
#endif
#define SERIAL_TIERS (SERIAL_VERBOSE ? 4 : 3)   /* FLOOD only on a PARITYTEST image */

/* video_t.debug_serial: 0 = the image's SERIAL_BOOT, else tier + 1 (this session only, settings.c never saves it) */
static inline int serial_menu_tier(int v) { return v > 0 && v <= SERIAL_TIERS ? v - 1 : SERIAL_BOOT; }
static inline int serial_menu_next(int v) { return (serial_menu_tier(v) + 1) % SERIAL_TIERS + 1; }

void serial_out_set(int tier);  /* OFF turns dbgio off, any other tier on */
/* The lowest tier in force whatever serial_out_set asks (the network log: OFF would stop
 * every dbgio device, not only the cable). SERIAL_OFF: no floor. */
void serial_out_floor(int tier);
int serial_out_tier(void);
void serial_out_pause(void);     /* a probe whose failed try prints (heap_probe_largest): no row, whatever the tier */
void serial_out_resume(void);    /* back to the tier: still off when it is OFF */

#endif
