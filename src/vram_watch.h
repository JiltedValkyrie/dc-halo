/* Checks that video memory is written only where it should be. Rows only: nothing here
   refuses a write or changes what a copy does. A PARITYTEST image (SERIAL_VERBOSE 1) only:
   a release image links none of it and the calls below compile to nothing.

   Live blocks: every pvr_mem_malloc and pvr_mem_free is noted (the link wraps pvr_mem_malloc
   in vram_watch.c and pvr_mem_free in vram_copy.c), and every texture write through
   vram_copy.c, pvr_txr_load or pvr_txr_load_ex is looked up. A write that does not lie inside
   one live block prints a "VRAM LIVE" row (at most 8 a PVR start).

   Watches: a picture that must stay intact (an effect sheet, a sky part) is registered once it
   is in video memory. A few of its words are kept and read again once a second after a load;
   a word that changed prints a "VRAM VERIFY" row naming the picture and the last CPU write
   over it (at most 8 a PVR start). */
#ifndef VRAM_WATCH_H
#define VRAM_WATCH_H
#include <stddef.h>
#include <stdint.h>

#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0
#endif

#if SERIAL_VERBOSE
/* The pool is empty again (after pvr_init): no block is live, no picture watched. */
void vram_live_reset(void);
/* A block the pool gave out (NULL: nothing). */
void vram_live_add(void *block, size_t bytes);
/* A block the pool took back; a picture watched in it is dropped. */
void vram_live_remove(void *block);
/* A write of bytes to dst: a row when it is not inside one live block. */
void vram_live_check(const void *dst, uint32_t bytes, void *caller);

/* The picture at vram (4-aligned), bytes long, is in video memory. name and index only label
   the rows. */
void vram_picture_watch(void *vram, uint32_t bytes, const char *name, unsigned index);
/* Reads every watched picture again. summary: also print the one summary row of a load. */
void vram_watch_pass(int summary);
/* A load is over: the first pass is a second away. A load begins: no pass until then. */
void vram_watch_arm(void);
void vram_watch_disarm(void);
/* A pass once a second at most while armed; cheap to call often. */
void vram_watch_tick(void);
#else
static inline void vram_live_reset(void) {}
static inline void vram_live_add(void *block, size_t bytes) { (void)block; (void)bytes; }
static inline void vram_live_remove(void *block) { (void)block; }
static inline void vram_live_check(const void *dst, uint32_t bytes, void *caller) {
    (void)dst;
    (void)bytes;
    (void)caller;
}
static inline void vram_picture_watch(void *vram, uint32_t bytes, const char *name,
                                      unsigned index) {
    (void)vram;
    (void)bytes;
    (void)name;
    (void)index;
}
static inline void vram_watch_pass(int summary) { (void)summary; }
static inline void vram_watch_arm(void) {}
static inline void vram_watch_disarm(void) {}
static inline void vram_watch_tick(void) {}
#endif
#endif
