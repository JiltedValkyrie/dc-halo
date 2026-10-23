#ifndef TA_WATCH_H
#define TA_WATCH_H
/* Serial diagnostics for the TA's memory trouble on REAL hardware (the tester's console, 2026-10-23: the HUD's on-screen messages never showed there). KOS only hooks the
 * PVR's out-of-memory interrupts under PVR_RENDER_DBG; this counts them always. ISP out of memory = the vertex buffer was full (the TA drops every vertex after that, and the HUD
 * is submitted last), OPB out of memory = a tile's object list overflowed (primitives dropped), input overflow = the vertex queue. An emulator may not raise them at all. */
void ta_watch_start(void);   /* after pvr_init: hooks the three events */
void ta_watch_frame(void);   /* once per submitted frame: one serial line per second at most, and only while an event fired */
#endif
