/* Real-hardware crash and hang screen (#439, 2026-11-18 after the b6 x10 lock): the GDEMU has no serial, so the screen is the report she photographs.
 * Two ways in, one page. (1) A CPU exception no KOS handler takes (address error = unaligned load / store, illegal instruction, TLB miss, FPU): KOS irq.c hands it to
 * EXC_UNHANDLED_EXC, or EXC_DOUBLE_FAULT when it happened inside an interrupt. (2) A HANG with no exception (a TA / PVR wait that never ends, a spin): a vblank handler
 * counts vertical blanks with no PVR page flip (pvr_get_stats frame_count) and, after CRASH_HANG_VBLS (480: 8 s at 60 Hz, 9.6 s at 50), draws the page with "HANG" and
 * the PC / registers the main thread was stopped at (irq_get_context). Both halt on the page (redrawn each vblank, a render still in flight may land on the same VRAM).
 * Rows: EXPEVT or the quiet time, PC, PR, TEA, SP, SR, R0-RF, up to 8 return-address candidates from the stack, the scene / event the baked cutscene was at, the last
 * CRUMB (crash_crumb: SWAP_CRUMB, SPAWN CRUMB, the load stage), RAM / VRAM free at that crumb, the load stage and asset, the audio row (#492), the last 7 console rows (crash_log_row, level_printf's tap).
 * addr2line on the ELF of the same build names the PC / stack words. Runs inside the exception / interrupt: no printf, no bfont, no malloc; own 3 x 5 font x 3 into vram_s.
 * KOS path: irq_set_handler(EXC_UNHANDLED_EXC, EXC_DOUBLE_FAULT), vblank_handler_add, pvr_get_stats, irq_get_context, dbglog_set_level, vid_set_mode(DM_640x480, PM_RGB565),
 * vid_waitvbl. SH4: every read of a register block or the stack is a 4 byte word on a 4 byte address (the stack read checks sp & 3).
 * Cost (all images): text about 2.5 KB, bss about 0.8 KB (rows 8 x 48 B, crumb 48 B, words), RAM 0 at run time, VRAM 0 (the framebuffer is reused), AICA 0. Per frame: the
 * vblank handler is one pvr_get_stats copy and a compare (about 2 us), a console row costs one 47 byte copy (about 0.3 us), a crumb about 0.2 us. */
#ifndef CRASH_SCREEN_H
#define CRASH_SCREEN_H

#include <stdint.h>

#define CRASH_HANG_VBLS 480u   /* vertical blanks with no page flip before the HANG page; a load or a swap that draws one loading frame a step never gets close */

void crash_screen_init(void);   /* first thing in main(): the two exception handlers and the vblank watchdog */
/* The last step reached: what (47 characters kept) and the RAM / VRAM KB free at that point (0 = not known). Cheap, any thread. */
void crash_crumb(const char *what, uint32_t ram_kb, uint32_t vram_kb);
/* A baked scene's position: scene number and scene clock in ms (every frame), and the last event dispatched (cinematic_event_type_t) with its tag (each event). */
void crash_scene_tick(unsigned scene, uint32_t ms);
void crash_scene_event(unsigned event, uint32_t tag);
void crash_log_row(const char *row);   /* a console row (level_printf), the last 7 are on the page */
/* After every pvr_init (vram_dma_on): the TA error events are counted from here, and the
   loading screen draws start again at 0. Before every pvr_shutdown (vram_dma_off) the
   hook is taken off. */
void crash_pvr_start(void);
void crash_pvr_stop(void);
void crash_loading_draw(void);   /* a loading screen was drawn (two scenes) */
void crash_audio_row(const char *row); /* #492: the audio state (46 characters kept), its own line on the page; once a second (level.c) */

#endif
