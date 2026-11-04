#ifndef DCE_DIRECTORY_PLATFORM_H
#define DCE_DIRECTORY_PLATFORM_H
#include <stdint.h>
/* Worker-only; serialized VMU read/ratchet/write/readback. Returns DB_ERR_*.
 *64 private seeded bytes, consumes persistent state before success. Caller
 *must wipe output after feeding its audited DRBG. No game-thread VMU I/O. */
int directory_platform_seed(uint8_t out[64],uint32_t *utc);
/* Separate persistent HALONETK signing identity. Caller wipes secret64. */
int directory_platform_identity(uint8_t secret[64],uint8_t public_key[32]);
/* Free heap bytes; publisher gates its TLS transient on this. */
/* Allocatable bytes: free chunks inside the arena (mallinfo fordblks) plus what sbrk can still add. fordblks alone is only the arena. */
static inline uint32_t directory_heap_allocatable(uint32_t fordblks,uintptr_t heap_end,uintptr_t heap_top) {
    return fordblks+(heap_end<heap_top?(uint32_t)(heap_top-heap_end):0u);
}
uint32_t directory_platform_heap_free(void);
#endif
