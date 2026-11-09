#ifndef DCE_DIRECTORY_PLATFORM_H
#define DCE_DIRECTORY_PLATFORM_H
#include <stdint.h>
/* Worker-only; serialized VMU read/ratchet/write/readback. Returns DB_ERR_*.
 *64 private seeded bytes, consumes persistent state before success. Caller
 *must wipe output after feeding its audited DRBG. No game-thread VMU I/O. */
int directory_platform_seed(uint8_t out[64],uint32_t *utc);
/* Separate persistent HALONETK signing identity. Caller wipes secret64. */
int directory_platform_identity(uint8_t secret[64],uint8_t public_key[32]);
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
/* Game thread, no worker running: forget this power-on's armed seed session, so the next check finds the card due a signed-time sync (RENEW on the ONLINE SETUP page). */
void directory_platform_disarm(void);
#endif
/* Free heap bytes; publisher gates its TLS transient on this. */
/* Allocatable bytes: free chunks inside the arena (mallinfo fordblks) plus what sbrk can still add. fordblks alone is only the arena. */
static inline uint32_t directory_heap_allocatable(uint32_t fordblks,uintptr_t heap_end,uintptr_t heap_top) {
    return fordblks+(heap_end<heap_top?(uint32_t)(heap_top-heap_end):0u);
}
uint32_t directory_platform_heap_free(void);
#if SERIAL_VERBOSE && defined(__DREAMCAST__)
/* Test images: each directory worker's deepest stack use, to confirm or rule out an overflow into the heap chunk below. */
#include <stdio.h>
#include <kos/thread.h>
#define DIRECTORY_STACK_PAINT 0x5AA5C33Cu
static inline void directory_stack_paint(void) {
    const kthread_t *t = thd_get_current();
    char here;
    uint32_t *w = (uint32_t *)t->stack;
    uint32_t *const stop = (uint32_t *)(((uintptr_t)&here - 256u) & ~(uintptr_t)3u);
    while (w < stop) *w++ = DIRECTORY_STACK_PAINT;
}
static inline void directory_stack_row(void) {
    const kthread_t *t = thd_get_current();
    const uint32_t *w = (const uint32_t *)t->stack;
    const uint32_t *const end = (const uint32_t *)((const char *)t->stack + t->stack_size);
    unsigned free_bytes = 0;
    while (w < end && *w++ == DIRECTORY_STACK_PAINT) free_bytes += 4u;
    printf("STACK %s size=%u free=%u\n", t->label, (unsigned)t->stack_size, free_bytes);
}
#else
#define directory_stack_paint() ((void)0)
#define directory_stack_row() ((void)0)
#endif
#endif
